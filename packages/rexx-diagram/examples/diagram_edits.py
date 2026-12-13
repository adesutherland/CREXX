#!/usr/bin/env python3
"""Render, branch and replay editable diagrams through the owning Rexx/RXPA consumer."""

import argparse
from collections import defaultdict
from contextlib import contextmanager
from decimal import Decimal
from hashlib import sha256
import json
import math
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET

from diagram_inspector import span_path

SOURCE_FORMAT = "crexx-diagram-editable-v1"
REPLAY_FORMAT = "crexx-diagram-replay-v1"
BASELINE_SOURCE = "baseline.editable.json"
SVG = "{http://www.w3.org/2000/svg}"

CONSTRAINTS = {
    "above": ("id", "upper", "lower", "gap"),
    "alignment": ("id", "axis", "first", "second"),
    "separation": ("id", "axis", "first", "second", "gap"),
    "edge-length": ("id", "edge", "length", "weight"),
}
EDIT_FIELDS = {
    **CONSTRAINTS,
    "move": ("id", "dx", "dy"),
    "pin": ("id", "x", "y"),
    "pin-axis": ("id", "axis", "value"),
    "unpin": ("id",),
    "unpin-axis": ("id", "axis"),
    "remove-constraint": ("id",),
    "movement-weight": ("id", "weight"),
    "span-stroke-width": ("id", "width"),
    "spacing": ("mode",),
}
THEME = ("canvas", "frame_fill", "frame_stroke", "connector", "text")
EDGE_COLOURS = ("accent", "muted", "warning")
PORT_SIDES = ("west", "east", "north", "south")
RECT = ("x", "y", "width", "height")
EDGE = ("id", "source", "source_port", "target", "target_port")
NODE = ("id", "label", "width", "height")
MARK = ("datum", "kind", "label", "unit", "value", "local", "outline", "fill", "stroke")
SPAN = ("id", "source", "source_offset", "target", "target_offset", "label", "line", "head")
SPAN_APPEARANCE = ("style", "axis", "caption_offset", "stroke_width")
BOX = ("id", "owner", "offset", "width", "height", "fill", "stroke")
NUMERIC_FIELDS = {"dx", "dy", "x", "y", "value", "gap", "length", "weight", "width"}


def parse_json(data):
    def unique_fields(pairs):
        result = {}
        for name, value in pairs:
            if name in result:
                raise ValueError(f"duplicate field {name!r}")
            result[name] = value
        return result

    return json.loads(data.decode("utf-8"), object_pairs_hook=unique_fields)


def read_json(path):
    try:
        return parse_json(Path(path).read_bytes())
    except (OSError, UnicodeError, ValueError) as error:
        raise ValueError(f"{path}: {error}") from error


def write_json(path, value):
    path.write_text(json.dumps(value, ensure_ascii=False, allow_nan=False, indent=2) + "\n", encoding="utf-8")


def fields(value, required=(), optional=(), name="record"):
    if not isinstance(value, dict):
        raise ValueError(f"{name} must be an object")
    missing = set(required) - value.keys()
    unknown = value.keys() - set(required) - set(optional)
    if missing:
        raise ValueError(f"{name} is missing {', '.join(sorted(missing))}")
    if unknown:
        raise ValueError(f"{name} contains unsupported fields: {', '.join(sorted(unknown))}")
    return value


def array(value, name, length=None):
    if not isinstance(value, list) or (length is not None and len(value) != length):
        suffix = "" if length is None else f" of length {length}"
        raise ValueError(f"{name} must be an array{suffix}")
    return value


def text(value, name, empty=False):
    if not isinstance(value, str) or (not value and not empty):
        raise ValueError(f"{name} must be a {'possibly empty' if empty else 'non-empty'} string")
    try:
        value.encode("utf-8")
    except UnicodeError as error:
        raise ValueError(f"{name} must contain valid UTF-8 text") from error
    return value


def number(value, name):
    try:
        if type(value) in (int, float) and math.isfinite(value):
            return value
    except OverflowError:
        pass
    raise ValueError(f"{name} must be a finite number")


def point(value, name):
    return [number(item, name) for item in array(value, name, 2)]


def equals(before, after):
    if isinstance(before, dict) and isinstance(after, dict):
        return before.keys() == after.keys() and all(equals(before[key], after[key]) for key in before)
    if isinstance(before, list) and isinstance(after, list):
        return len(before) == len(after) and all(equals(a, b) for a, b in zip(before, after))
    if type(before) in (int, float) and type(after) in (int, float):
        return math.isclose(before, after, rel_tol=0, abs_tol=1e-7)
    return before == after


def select(record, names):
    return {name: record[name] for name in names}


def path_string(path, fixed=False):
    size = {"M": 2, "L": 2, "C": 6, "Z": 0}
    commands = []
    for command in array(path, "path"):
        if not isinstance(command, list) or not command or not isinstance(command[0], str):
            raise ValueError("path commands must be arrays beginning with an operator")
        op, *coords = command
        if size.get(op) != len(coords):
            raise ValueError(f"unsupported path command {command!r}")
        tokens = [str(number(value, "path coordinate")) for value in coords]
        if fixed:
            tokens = [format(Decimal(value), "f") for value in tokens]
        commands.append(" ".join([op, *tokens]))
    return " ".join(commands)


def record(command, *values):
    def serialize(value):
        if type(value) in (int, float):
            return str(value)
        return value.encode("utf-8").hex() or "-"

    return " ".join((command, *(serialize(value) for value in values)))


def typed_record(command, source, names):
    values = []
    for name in names:
        value = source[name]
        values.append(number(value, name) if name in NUMERIC_FIELDS else text(value, name))
    return record(command, *values)


def operations_records(request):
    fields(request, ("edits",), ("layout",), "operations")
    mode = request.get("layout", "reroute")
    if mode not in ("reroute", "refine", "reflow"):
        raise ValueError("layout must be reroute, refine or reflow")
    edits = array(request["edits"], "edits")
    for index, edit in enumerate(edits, 1):
        try:
            if not isinstance(edit, dict):
                raise ValueError("expected an object")
            command = text(edit.get("op"), "op")
            if command == "rebind":
                fields(edit, ("op", "id"), ("source_port", "target_port"), "rebind")
                ports = [text(edit[name], name) if name in edit else "" for name in ("source_port", "target_port")]
                if not any(ports):
                    raise ValueError("rebind requires source_port or target_port")
                yield record(command, text(edit["id"], "id"), *ports)
            elif command in EDIT_FIELDS:
                names = EDIT_FIELDS[command]
                fields(edit, ("op", *names), name=command)
                yield typed_record(command, edit, names)
            else:
                raise ValueError(f"unsupported operation {command!r}")
        except ValueError as error:
            raise ValueError(f"edit {index}: {error}") from error


def infer_node_ports(node):
    """Recover legacy interior port definitions. A corner has two possible normals."""
    ports = {}
    left, top, width, height = (number(node[name], name) for name in RECT)
    for name, pair in node["ports"].items():
        if name in ("east", "west"):
            continue
        x, y = point(pair, f"{node['id']}.{name}")
        sides = [(side, fraction) for side, side_matches, fraction in (
            ("west", equals(x, left), (y - top) / height),
            ("east", equals(x, left + width), (y - top) / height),
            ("north", equals(y, top), (x - left) / width),
            ("south", equals(y, top + height), (x - left) / width),
        ) if side_matches and 0 <= fraction <= 1]
        if len(sides) != 1:
            raise ValueError(f"cannot recover the side of node port {node['id']}.{name}; supply editable port metadata")
        side, fraction = sides[0]
        ports[name] = {"side": side, "fraction": fraction}
    return ports


def model_from_geometry(geometry, template=None):
    """Convert concrete world positions into a complete editable model."""
    result = {"format": SOURCE_FORMAT, **select(geometry, ("connector_style", "connector_spacing"))}
    if "theme" in geometry:
        result["theme"] = select(geometry["theme"], THEME)
    if "edge_palette" in geometry:
        result["edge_palette"] = select(geometry["edge_palette"], EDGE_COLOURS)
    result["seed"] = geometry["layout"]["seed"]
    supplied_ports = {node["id"]: node.get("ports", {}) for node in template["nodes"]} if template else {}
    result["nodes"] = []
    for node in geometry["nodes"]:
        item = select(node, (*NODE, "x", "y"))
        if template:
            item["ports"] = supplied_ports[node["id"]]
        elif "port_definitions" in node:
            item["ports"] = {name: definition for name, definition in node["port_definitions"].items()
                             if name not in ("east", "west")}
        else:
            item["ports"] = infer_node_ports(node)
        for name in ("parent", "shape", "drawing", "movement_weight"):
            if name in node:
                item[name] = node[name]
        if node.get("pinned"):
            item["pin"] = dict(zip(("x", "y"), node["pin"]))
        elif node.get("pin_axes"):
            item["pin"] = {axis: node["pin"][index] for index, axis in enumerate("xy")
                           if node["pin_axes"] & (1 << index)}
        if node.get("texts"):
            item["texts"] = [select(run, ("id", "text", "anchor", "align", "style")) for run in node["texts"]]
        if node.get("marks"):
            item["marks"] = [select(mark, (*MARK, "share") if "share" in mark else MARK) for mark in node["marks"]]
        result["nodes"].append(item)
    result["containers"] = []
    for frame in geometry.get("containers", []):
        item = select(frame, ("id", "label", "padding", "parent"))
        item["ports"] = {name: select(port, ("side", "fraction")) for name, port in frame.get("ports", {}).items()}
        if "minimum_extent" in frame:
            item["minimum_extent"] = frame["minimum_extent"]
        result["containers"].append(item)
    result["edges"] = []
    for edge in geometry["edges"]:
        item = {**select(edge, EDGE), "head": edge.get("head", "filled")}
        if edge.get("style", "default") != "default":
            item["style"] = edge["style"]
        if "label" in edge:
            item["label"] = edge["label"]
        if "reporting_group" in edge:
            item["reporting_group"] = edge["reporting_group"]
        if "clearance" in edge:
            item["clearance"] = edge["clearance"]
        result["edges"].append(item)
    if geometry.get("routing_groups"):
        result["routing_groups"] = [select(group, ("id", "kind", "edges"))
                                    for group in geometry["routing_groups"]]
    result["constraints"] = []
    for constraint in geometry["constraints"]:
        kind = constraint["kind"]
        if not isinstance(kind, str) or kind not in CONSTRAINTS:
            raise ValueError(f"unsupported native constraint {kind!r}")
        result["constraints"].append(select(constraint, ("kind", *CONSTRAINTS[kind])))
    loop_reaches = {span["id"]: span["reach"] for span in template.get("spans", []) if "reach" in span} if template else {}
    result["spans"] = []
    for span in geometry.get("spans", []):
        item = select(span, SPAN)
        for key in SPAN_APPEARANCE:
            if key in span:
                item[key] = span[key]
        if span["source"] == span["target"] and len(span["points"]) == 4:
            if span["id"] in loop_reaches:
                item["reach"] = loop_reaches[span["id"]]
            else:
                start, turn, _, end = array(span["points"], "loop span points", 4)
                item["reach"] = turn[0] - max(start[0], end[0])
        result["spans"].append(item)
    result["anchored_boxes"] = [select(box, BOX) for box in geometry.get("anchored_boxes", [])]
    return result


def load_source(source):
    if not isinstance(source, dict):
        raise ValueError("diagram source must be an object")
    if "format" in source:
        if source["format"] != SOURCE_FORMAT:
            raise ValueError(f"unsupported diagram source format {source['format']!r}")
        return source, None
    if source.get("version") != 1 or source.get("units") != "pt" or source.get("orientation") != "x-right-y-down":
        raise ValueError(f"expected {SOURCE_FORMAT} or native diagram geometry")
    try:
        fields(source, ("version", "units", "orientation", "connector_style", "connector_spacing",
                       "bounds", "nodes", "edges", "constraints", "layout"),
               ("theme", "edge_palette", "containers", "spans", "anchored_boxes", "routing_groups", "edge_label_size"),
               "native geometry")
        if source["layout"].get("preference"):
            raise ValueError("native preferred-positioner goals require explicit editable source")
        return model_from_geometry(source), source
    except (AttributeError, IndexError, KeyError, TypeError, ZeroDivisionError) as error:
        raise ValueError(f"invalid native geometry: {error}") from error


def objects(source, key, required, optional=()):
    for value in array(source.get(key, []), key):
        yield fields(value, required, optional, key)


def source_records(source):
    fields(source, ("format", "nodes", "edges"),
           ("connector_style", "connector_spacing", "theme", "edge_palette", "seed", "containers", "constraints",
            "spans", "anchored_boxes", "routing_groups"), "editable diagram")
    nodes = list(objects(source, "nodes", NODE,
                         ("x", "y", "parent", "shape", "drawing", "ports", "texts", "marks", "pin", "movement_weight")))
    frames = list(objects(source, "containers", ("id", "label", "padding"), ("parent", "ports", "minimum_extent")))
    if not nodes:
        raise ValueError("editable diagram has no nodes")
    placement = [node for node in nodes if "x" in node or "y" in node]
    if placement and (len(placement) != len(nodes) or any(not {"x", "y"} <= node.keys() for node in nodes)):
        raise ValueError("provide both x and y for every node, or omit all node positions")
    seed = source.get("seed", 17)
    if type(seed) is not int or not 1 <= seed <= 2147483647:
        raise ValueError("seed must be an integer between 1 and 2147483647")
    yield f"RXDIAGRAM1 {'fixed' if placement else 'auto'} {seed}"
    if "theme" in source:
        theme = fields(source["theme"], THEME, name="theme")
        yield record("theme", *(text(theme[name], name) for name in THEME))
    if "edge_palette" in source:
        palette = fields(source["edge_palette"], EDGE_COLOURS, name="edge palette")
        yield record("edge-palette", *(text(palette[role], "edge colour") for role in EDGE_COLOURS))
    yield record("style", text(source.get("connector_style", "square"), "connector_style"))
    yield record("spacing", text(source.get("connector_spacing", "compact"), "connector_spacing"))

    for node in nodes:
        node_id = text(node["id"], "node ID")
        yield record("node", node_id, text(node["label"], "node label", empty=True),
                     number(node["width"], "width"), number(node["height"], "height"))
        if "drawing" in node or "shape" in node:
            shape = text(node.get("shape"), "shape")
            drawing = fields(node.get("drawing"), ("outline", "fill", "stroke"), ("detail",), f"{node_id} drawing")
            yield record("drawing", node_id, shape, path_string(drawing["outline"], fixed=True),
                         path_string(drawing.get("detail", []), fixed=True),
                         text(drawing["fill"], "fill"), text(drawing["stroke"], "stroke"))
        for run in objects(node, "texts", ("id", "text", "anchor", "align", "style")):
            yield record("text", node_id, text(run["id"], "text ID"), text(run["text"], "text"),
                         *point(run["anchor"], "text anchor"), text(run["align"], "align"), text(run["style"], "style"))
        for mark in objects(node, "marks", MARK, ("share",)):
            yield record("mark", node_id, *(text(mark[key], key) for key in ("datum", "kind", "label", "unit")),
                         number(mark["value"], "value"), number(mark.get("share", -1), "share"),
                         *point(mark["local"], "mark anchor"), path_string(mark["outline"], fixed=True),
                         text(mark["fill"], "fill"), text(mark["stroke"], "stroke"))
    for frame in frames:
        yield record("frame", text(frame["id"], "frame ID"), text(frame["label"], "frame label", empty=True),
                     number(frame["padding"], "frame padding"))
        if "minimum_extent" in frame:
            extent = array(frame["minimum_extent"], "frame minimum extent", 4)
            yield record("frame-extent", frame["id"], *(number(value, "frame minimum extent") for value in extent))
    for owner in (*nodes, *frames):
        if owner.get("parent") is not None:
            yield record("parent", owner["id"], text(owner["parent"], "parent ID"))
        ports = owner.get("ports", {})
        if not isinstance(ports, dict):
            raise ValueError(f"{owner['id']} ports must be an object")
        for name, definition in ports.items():
            port = fields(definition, ("side", "fraction"), name=f"{owner['id']}.{name}")
            side = text(port["side"], "port side")
            fraction = number(port["fraction"], "port fraction")
            if side not in PORT_SIDES or not 0 <= fraction <= 1:
                raise ValueError(f"{owner['id']}.{name} needs a standard side and a fraction in 0..1")
            yield record("port", owner["id"], text(name, "port name"), side, fraction)
    for edge in objects(source, "edges", EDGE, ("head", "reporting_group", "label", "style", "clearance")):
        values = tuple(text(edge[name], name) for name in EDGE)
        if "reporting_group" in edge:
            identifier, source_id, source_port, target_id, target_port = values
            if (edge["reporting_group"], source_port, target_port, edge.get("head", "none")) != (
                    target_id, "manager", "reports", "none"):
                raise ValueError(f"{identifier}: reporting group must name the manager and use manager and reports ports without an arrowhead")
            yield record("reporting-edge", identifier, source_id, target_id)
        else:
            yield record("edge", *values)
            if "head" in edge:
                yield record("head", edge["id"], text(edge["head"], "head"))
        if "label" in edge:
            yield record("edge-label", edge["id"], text(edge["label"], "edge label", empty=True))
        if "style" in edge:
            yield record("edge-style", edge["id"], text(edge["style"], "edge style"))
        if "clearance" in edge:
            clearance = number(edge["clearance"], "edge clearance")
            if not 8 <= clearance <= 512:
                raise ValueError(f"{edge['id']}: edge clearance must be in 8..512 points")
            yield record("edge-clearance", edge["id"], clearance)
    for group in objects(source, "routing_groups", ("id", "kind", "edges")):
        if group["kind"] != "trunk":
            raise ValueError(f"Unknown routing group kind {group['kind']!r}")
        members = [text(member, "trunk edge ID") for member in array(group["edges"], "trunk edges")]
        yield record("trunk", text(group["id"], "trunk ID"), *members)
    for span in objects(source, "spans", SPAN, ("reach", *SPAN_APPEARANCE)):
        identifier, source_id, target_id = (text(span[name], name) for name in ("id", "source", "target"))
        start = point(span["source_offset"], "source_offset")
        end = point(span["target_offset"], "target_offset")
        appearance = (text(span[name], name, empty=name == "label") for name in ("label", "line", "head"))
        if "reach" in span and source_id == target_id:
            yield record("loop", identifier, source_id, *start, *end, number(span.get("reach"), "reach"), *appearance)
        elif "reach" in span:
            raise ValueError(f"reach is only supported for a loop span: {identifier}")
        else:
            yield record("span", identifier, source_id, *start, target_id, *end, *appearance)
        if "style" in span or "axis" in span:
            if (span.get("style") not in ("straight", "elbow", "curved")
                    or span.get("axis") not in ("horizontal", "vertical")):
                raise ValueError(f"{identifier}: expected a span style and first-leg axis")
            yield record("span-style", identifier, span["style"], span["axis"])
        if "caption_offset" in span:
            yield record("span-caption-offset", identifier, *point(span["caption_offset"], "caption_offset"))
        if "stroke_width" in span:
            yield record("span-stroke-width", identifier, number(span["stroke_width"], "stroke_width"))
    for box in objects(source, "anchored_boxes", BOX):
        yield record("box", text(box["id"], "box ID"), text(box["owner"], "owner ID"), *point(box["offset"], "offset"),
                     number(box["width"], "width"), number(box["height"], "height"),
                     text(box["fill"], "fill"), text(box["stroke"], "stroke"))
    for node in placement:
        yield record("position", node["id"], number(node["x"], "x"), number(node["y"], "y"))
    yield "CONSTRAINTS"
    for node in nodes:
        if "pin" in node:
            pin = fields(node["pin"], (), ("x", "y"), "pin")
            if not pin:
                raise ValueError(f"{node['id']} pin must specify x or y")
            if len(pin) == 2:
                yield record("pin", node["id"], number(pin["x"], "pin x"), number(pin["y"], "pin y"))
            else:
                axis, value = next(iter(pin.items()))
                yield record("pin-axis", node["id"], axis, number(value, "pin position"))
        if "movement_weight" in node:
            yield record("movement-weight", node["id"], number(node["movement_weight"], "movement_weight"))
    for constraint in array(source.get("constraints", []), "constraints"):
        if not isinstance(constraint, dict):
            raise ValueError("constraint must be an object")
        kind = text(constraint.get("kind"), "constraint kind")
        if kind not in CONSTRAINTS:
            raise ValueError(f"unsupported constraint {kind!r}")
        names = CONSTRAINTS[kind]
        fields(constraint, ("kind", *names), name=kind)
        yield typed_record(kind, constraint, names)


def inventory(geometry):
    objects = {}
    ports = {}
    attached = defaultdict(list)
    edges = {}
    default_stroke = geometry.get("theme", {}).get("connector", "#475569")
    for edge in geometry["edges"]:
        if edge["id"] in edges:
            raise ValueError(f"duplicate connector ID {edge['id']!r}")
        state = {**select(edge, ("source", "source_port", "target", "target_port", "path")),
                 "head": edge.get("head", "filled"), "style": edge.get("style", "default"),
                 "stroke": edge.get("stroke", default_stroke), "stroke_width": edge.get("stroke_width", 1.5)}
        for key in ("label", "label_position", "clearance"):
            if key in edge:
                state[key] = edge[key]
        if "reporting_group" in edge:
            state["reporting_group"] = edge["reporting_group"]
        if "routing_group" in edge:
            state["routing_group"] = edge["routing_group"]
        edges[edge["id"]] = {"kind": "edge", **state}
        for role in ("source", "target"):
            attached[edge[role], edge[f"{role}_port"]].append({"edge": edge["id"], "role": role})
    for span in geometry.get("spans", []):
        if span["id"] in edges:
            raise ValueError(f"duplicate connector ID {span['id']!r}")
        edges[span["id"]] = {"kind": "span", **select(span, ("source", "target", "head", "line", "label")),
                             "path": span_path(span)}
        for key in SPAN_APPEARANCE:
            if key in span:
                edges[span["id"]][key] = span[key]
        if "label_position" in span:
            edges[span["id"]]["label_position"] = span["label_position"]
    for key, kind in (("containers", "frame"), ("nodes", "node"), ("anchored_boxes", "box")):
        for item in geometry.get(key, []):
            identity = ("box" if kind == "box" else "object", item["id"])
            if identity in objects:
                raise ValueError(f"duplicate {kind} ID {item['id']!r}")
            state = select(item, RECT)
            state["owner"] = item["owner"] if kind == "box" else item.get("parent")
            if kind == "node":
                state["pin"] = item["pin"] if item.get("pinned") or item.get("pin_axes") else None
                state["pin_axes"] = 3 if item.get("pinned") else item.get("pin_axes", 0)
            objects[identity] = {"kind": kind, "label": item.get("label", item["id"]), **state}
            for name, port in item.get("ports", {}).items():
                ports[item["id"], name] = {"point": port["point"] if isinstance(port, dict) else port,
                                           "edges": sorted(attached[item["id"], name],
                                                           key=lambda link: (link["edge"], link["role"]))}
    return objects, ports, edges


def check_native_baseline(original, resolved):
    try:
        before = inventory(original)
    except (AttributeError, IndexError, KeyError, TypeError) as error:
        raise ValueError(f"invalid native geometry: {error}") from error
    after = inventory(resolved)
    if any(not equals(old, new) for old, new in zip(before, after)):
        raise ValueError("native geometry could not be reconstructed with matching objects, ports and paths")
    # The router's exact coordinates can vary by a small floating-point amount.
    # Verify persistent state as well as drawn geometry.
    old_model = model_from_geometry(original)
    new_model = model_from_geometry(resolved, template=old_model)
    if not equals(old_model, new_model):
        raise ValueError("native geometry contains model state that could not be reconstructed")


def comparison(before, after, *, view_edit=False):
    left, top = (min(before["bounds"][axis], after["bounds"][axis]) for axis in (0, 1))
    right, bottom = (max(before["bounds"][axis] + before["bounds"][axis + 2],
                         after["bounds"][axis] + after["bounds"][axis + 2]) for axis in (0, 1))
    old, new = inventory(before), inventory(after)
    result = {
        "units": "pt", "bounds": [left, top, right - left, bottom - top],
        "spacing": {"before": before["connector_spacing"], "after": after["connector_spacing"]},
    }
    for name, original, revised in zip(("objects", "ports", "edges"), old, new):
        if not view_edit and original.keys() != revised.keys():
            raise ValueError(f"branch changed stable {name} inventory")
        entries = []
        stable = {"objects": ("kind", "label", "owner"), "ports": (), "edges": ("kind", "source", "target")}[name]
        if view_edit:
            stable = tuple(field for field in stable if field == "kind")
        for key in original | revised:
            item, current = original.get(key), revised.get(key)
            retained = item is not None and current is not None
            if retained and any(item[field] != current[field] for field in stable):
                raise ValueError(f"{name} identifier {key!r} refers to different model objects")
            if name != "edges" and item == current:
                continue
            if name == "ports":
                identity = {"owner": key[0], "port": key[1]}
            else:
                identity = {"id": key[1] if name == "objects" else key}
            entry = {**identity, "before": item, "after": current}
            if not retained:
                entry["change"] = "added" if item is None else "removed"
            if name == "edges":
                entry["path_changed"] = item["path"] != current["path"] if retained else None
                entry["binding_changed"] = (any(item.get(field) != current.get(field) for field in EDGE[1:])
                                            if retained else None)
                entry["changed"] = item != current
            entries.append(entry)
        result[name] = entries
    return result


def svg_element(parent, name, attributes, content=None):
    element = ET.SubElement(parent, SVG + name, {key: str(value) for key, value in attributes.items()})
    element.text = content
    return element


def overlay(path, delta, current, *, view_edit=False):
    ET.register_namespace("", SVG[1:-1])
    left, top, diagram_width, height = delta["bounds"]
    width = max(diagram_width, 340)
    heading = 26
    svg = ET.Element(SVG + "svg", {"viewBox": f"{left} {top - heading} {width} {height + heading}",
                                  "width": f"{width}pt", "height": f"{height + heading}pt",
                                  "role": "img", "aria-labelledby": "overlay-title overlay-description"})
    svg_element(svg, "title", {"id": "overlay-title"},
                "Authored view comparison" if view_edit else "Diagram branch comparison")
    description = ("Before geometry is blue and dashed. After geometry is orange. Unchanged routes are gray. "
                   "See comparison.json for changed labels, bindings and other drawing state." if view_edit else
                   "Baseline geometry is blue and dashed. Branch geometry is orange. Unchanged routes are gray.")
    svg_element(svg, "desc", {"id": "overlay-description"},
                description)
    svg_element(svg, "rect", {"x": left, "y": top - heading, "width": width, "height": height + heading,
                              "fill": "#ffffff"})
    colors = {"before": "#176084", "after": "#a04419", "unchanged": "#697686"}
    defs = svg_element(svg, "defs", {})
    for stage, color in colors.items():
        for head in ("filled", "open"):
            marker = svg_element(defs, "marker", {"id": f"{stage}-{head}", "viewBox": "-1 -1 10 10",
                                                 "refX": 8, "refY": 4, "markerWidth": 9, "markerHeight": 9,
                                                 "markerUnits": "userSpaceOnUse", "orient": "auto"})
            svg_element(marker, "path", {"d": "M 0 0 L 8 4 L 0 8" + (" Z" if head == "filled" else ""),
                                         "fill": color if head == "filled" else "none", "stroke": color})
    svg_element(svg, "text", {"x": left + 8, "y": top - 8, "fill": "#223344",
                              "font-family": "system-ui, sans-serif", "font-size": 12},
                "Before dashed blue · After orange · Unchanged gray" if view_edit else
                "Baseline dashed blue · Branch orange · Unchanged gray")

    objects, _, _ = inventory(current)
    changes = {(item["after"]["kind"], item["id"]): item for item in delta["objects"] if item["after"] is not None}
    for (_, object_id), state in objects.items():
        change = changes.get((state["kind"], object_id))
        box = svg_element(svg, "rect", {**select(state, RECT), "data-id": object_id, "data-stage": "after",
                                        "data-kind": state["kind"],
                                        "fill": "none", "stroke": colors["after"] if change else "#a5adb6"})
        if change and change.get("change") == "added":
            svg_element(box, "title", {}, f"Added {state['label']}")
    for entry in delta["objects"]:
        state = entry["before"]
        if state is None:
            continue
        box = svg_element(svg, "rect", {**select(state, RECT), "data-id": entry["id"], "data-stage": "before",
                                        "data-kind": state["kind"], "fill": "none", "stroke": colors["before"],
                                        "stroke-dasharray": "4 3"})
        if entry.get("change") == "removed":
            svg_element(box, "title", {}, f"Removed {state['label']}")
    for entry in delta["edges"]:
        states = ("before", "after") if entry["changed"] else ("unchanged",)
        for stage in states:
            state = entry["before" if stage == "before" else "after"]
            if state is None:
                continue
            attributes = {"d": path_string(state["path"]), "fill": "none", "stroke": colors[stage],
                          "stroke-width": 1.5, "data-id": entry["id"], "data-stage": stage,
                          "data-kind": state["kind"]}
            if stage == "before":
                attributes["stroke-width"] = 2.8
            if stage == "before" or state.get("line") in ("guide", "dashed"):
                attributes["stroke-dasharray"] = "4 3"
            if state["head"] != "none":
                attributes["marker-end"] = f"url(#{stage}-{state['head']})"
            route = svg_element(svg, "path", attributes)
            svg_element(route, "title", {}, f"{entry.get('change', stage).capitalize()} {entry['id']}")
    for entry in delta["ports"]:
        for stage in ("before", "after"):
            state = entry[stage]
            if state is None:
                continue
            x, y = state["point"]
            marker = svg_element(svg, "circle", {"cx": x, "cy": y, "r": 5 if stage == "before" else 3,
                                                  "fill": "none" if stage == "before" else "#fff",
                                                  "stroke": colors[stage], "data-owner": entry["owner"],
                                                  "data-port": entry["port"], "data-stage": stage})
            svg_element(marker, "title", {}, f"{entry.get('change', stage).capitalize()} {entry['owner']}.{entry['port']}")
    for state in objects.values():
        if state["kind"] != "box":
            svg_element(svg, "text", {"x": state["x"] + state["width"] / 2,
                                      "y": state["y"] + (13 if state["kind"] == "frame" else state["height"] / 2),
                                      "text-anchor": "middle", "dominant-baseline": "middle", "fill": "#172638",
                                      "font-family": "system-ui, sans-serif", "font-size": 12}, state["label"])
    ET.ElementTree(svg).write(path, encoding="utf-8", xml_declaration=True)


@contextmanager
def stage_output(output):
    output = Path(output).absolute()
    if output.is_symlink() or (output.exists() and (not output.is_dir() or any(output.iterdir()))):
        raise ValueError(f"output directory must be absent or empty: {output}")
    output.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix=".diagram-", dir=output.parent) as scratch:
        temporary = Path(scratch)
        delivery = temporary / "output"
        delivery.mkdir()
        yield delivery, temporary
        # Rename publishes the entire branch at once. It cannot replace a nonempty
        # directory, including output from a concurrent successful render.
        try:
            delivery.rename(output)
        except OSError as error:
            raise ValueError(f"could not publish diagram output: {error}") from error


def runtime_path(explicit, name):
    value = explicit if explicit is not None else os.environ.get(name)
    if not value:
        raise ValueError(f"provide {name} or the corresponding command option")
    return Path(value).expanduser().resolve()


def check_schedule_positions(before, after):
    """Keep calendar positions and row-label associations intact when branching a native schedule."""
    previous = {node["id"]: node for node in before["nodes"]}
    axis, labels = previous.get("gantt:axis"), previous.get("gantt:labels")
    if not axis or axis.get("shape") != "gantt-axis" or not labels or labels.get("shape") != "gantt-labels":
        return
    current = {node["id"]: node for node in after["nodes"]}
    previous_edges = {edge["id"]: edge for edge in before["edges"]}
    for edge in after["edges"]:
        old = previous_edges[edge["id"]]
        if any(edge[key] != old[key] for key in ("source", "source_port", "target", "target_port")):
            raise ValueError(f"Gantt dependency changed for {edge['id']!r}; edit the schedule source")
    for node in previous.values():
        if node.get("shape") not in ("gantt-task", "gantt-milestone"):
            continue
        for anchor, dimension, meaning in ((axis, "x", "date"), (labels, "y", "row")):
            original_offset = node[dimension] - anchor[dimension]
            new_offset = current[node["id"]][dimension] - current[anchor["id"]][dimension]
            if not math.isclose(original_offset, new_offset, abs_tol=1e-6, rel_tol=0):
                raise ValueError(f"Gantt {meaning} changed for {node['id']!r}; edit the schedule source")


def render_request(source, operations, output, rxvm, replay_image):
    model, legacy_geometry = load_source(source)
    records = list(source_records(model))
    edits = [] if operations is None else list(operations_records(operations))
    mode = "render" if operations is None else operations.get("layout", "reroute")
    records.extend([f"EDITS {mode}", *edits])
    rxvm = runtime_path(rxvm, "DIAGRAM_RXVM")
    replay_image = runtime_path(replay_image, "DIAGRAM_REPLAY_IMAGE")
    with stage_output(output) as (delivery, temporary):
        records_file = temporary / "records"
        records_file.write_text("\n".join(records) + "\n", encoding="ascii")
        try:
            process = subprocess.run([str(rxvm), str(replay_image), "-a", str(records_file), str(delivery / "diagram")],
                                     capture_output=True, text=True, encoding="utf-8", errors="replace",
                                     timeout=30, check=False)
        except (OSError, subprocess.TimeoutExpired) as error:
            raise ValueError(f"Rexx diagram replay could not run: {error}") from error
        if process.returncode != 0 or "RXDIAGRAM_REPLAY_OK" not in process.stdout.splitlines():
            message = (process.stdout + process.stderr).strip()
            raise ValueError(f"Rexx diagram replay failed ({process.returncode}): {message or 'no diagnostic'}")
        current = read_json(delivery / "diagram.json")
        original = current if operations is None else read_json(delivery / "diagram-baseline.json")
        if operations is not None:
            check_schedule_positions(original, current)
        if legacy_geometry is not None:
            check_native_baseline(legacy_geometry, original)
        write_json(delivery / "editable.json", model_from_geometry(current, template=model))
        write_json(delivery / BASELINE_SOURCE, model)
        write_json(delivery / "replay.json", {
            "format": REPLAY_FORMAT, "baseline": BASELINE_SOURCE,
            "baseline_sha256": sha256((delivery / BASELINE_SOURCE).read_bytes()).hexdigest(),
            "operations": operations,
        })
        response = {name: str(Path(output) / filename) for name, filename in (
            ("svg", "diagram.svg"), ("geometry", "diagram.json"), ("editable", "editable.json"),
            ("manifest", "replay.json"),
        )}
        if operations is not None:
            delta = comparison(original, current)
            write_json(delivery / "comparison.json", delta)
            overlay(delivery / "comparison.svg", delta, current)
            response.update({name: str(Path(output) / filename) for name, filename in (
                ("baseline_svg", "diagram-baseline.svg"), ("baseline_geometry", "diagram-baseline.json"),
                ("comparison", "comparison.json"), ("overlay", "comparison.svg"),
            )})
        return response


def render(source, output, rxvm=None, replay_image=None):
    """Render native or authored editable JSON, retaining a reusable resolved source."""
    return render_request(read_json(source), None, output, rxvm, replay_image)


def branch(source, operations, output, rxvm=None, replay_image=None):
    """Apply ordered edits to a fresh document made from the given baseline."""
    if not isinstance(operations, dict):
        raise ValueError("operations must be an object")
    return render_request(read_json(source), operations, output, rxvm, replay_image)


def replay(manifest, output, rxvm=None, replay_image=None):
    """Reproduce a render or branch using the baseline alongside its manifest."""
    manifest = Path(manifest)
    saved = fields(read_json(manifest), ("format", "baseline", "baseline_sha256", "operations"), name="manifest")
    if saved["format"] != REPLAY_FORMAT or saved["baseline"] != BASELINE_SOURCE:
        raise ValueError("unsupported replay manifest")
    source = manifest.parent / BASELINE_SOURCE
    try:
        data = source.read_bytes()
    except OSError as error:
        raise ValueError(f"cannot read replay baseline: {error}") from error
    if sha256(data).hexdigest() != saved["baseline_sha256"]:
        raise ValueError("replay baseline does not match its recorded digest")
    operations = saved["operations"]
    if operations is not None and not isinstance(operations, dict):
        raise ValueError("manifest operations must be an object or null")
    return render_request(parse_json(data), operations, output, rxvm, replay_image)


def compare(before, after, output, *, view_edit=False):
    """Overlay saved geometry snapshots, optionally allowing changes to the view inventory."""
    original, current = read_json(before), read_json(after)
    for geometry in (original, current):
        if (not isinstance(geometry, dict) or geometry.get("version") != 1
                or geometry.get("units") != "pt" or geometry.get("orientation") != "x-right-y-down"):
            raise ValueError("comparison requires two native world-coordinate geometry snapshots")
    try:
        delta = comparison(original, current, view_edit=view_edit)
        with stage_output(output) as (delivery, _):
            write_json(delivery / "comparison.json", delta)
            overlay(delivery / "comparison.svg", delta, current, view_edit=view_edit)
    except (AttributeError, IndexError, KeyError, TypeError) as error:
        raise ValueError(f"invalid geometry for comparison: {error}") from error
    return {"comparison": str(Path(output) / "comparison.json"), "overlay": str(Path(output) / "comparison.svg")}


def bind(subparsers):
    """Add render, branch and replay commands to the common diagram entrypoint."""
    for command, help_text in (
        ("render", "render an editable source or native geometry snapshot"),
        ("branch", "apply an ordered edit file and compare the result with the baseline"),
        ("replay", "reproduce a render or branch from its portable manifest"),
        ("compare", "compare two saved native geometry snapshots"),
    ):
        parser = subparsers.add_parser(command, help=help_text)
        if command == "compare":
            parser.add_argument("before", type=Path)
            parser.add_argument("after", type=Path)
            parser.add_argument("output", type=Path)
            parser.add_argument("--view-edit", action="store_true",
                                help="Compare revisions of one authored view, including added and removed marks")
            parser.set_defaults(handler=run_cli, edit_command=command)
            continue
        parser.add_argument("source", type=Path, metavar="MANIFEST" if command == "replay" else "SOURCE")
        if command == "branch":
            parser.add_argument("operations", type=Path)
        parser.add_argument("output", type=Path)
        parser.add_argument("--rxvm", type=Path, help="RXVM executable (default DIAGRAM_RXVM)")
        parser.add_argument("--replay-image", type=Path, help="linked Rexx replay image (default DIAGRAM_REPLAY_IMAGE)")
        parser.set_defaults(handler=run_cli, edit_command=command)


def run_cli(args):
    if args.edit_command == "compare":
        return compare(args.before, args.after, args.output, view_edit=args.view_edit)
    if args.edit_command == "branch":
        return branch(args.source, read_json(args.operations), args.output, args.rxvm, args.replay_image)
    action = replay if args.edit_command == "replay" else render
    return action(args.source, args.output, args.rxvm, args.replay_image)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    bind(parser.add_subparsers(required=True))
    arguments = parser.parse_args()
    try:
        print(json.dumps(arguments.handler(arguments), indent=2))
    except (OSError, ValueError) as error:
        parser.error(str(error))
