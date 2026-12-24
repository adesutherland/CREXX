#!/usr/bin/env python3
"""Apply a version 1 scorecard profile to matching cREXX SVG and geometry artifacts."""

import argparse
from collections import Counter
from dataclasses import dataclass
import json
from math import hypot, isfinite
from operator import eq, ge, le
from pathlib import Path
import re
import xml.etree.ElementTree as ET

import diagram_inspector as inspector


SVG = inspector.SVG
GROUPS = ("required", "composition", "traceability", "palette")
OPERATORS = {"eq": eq, "ge": ge, "le": le}
PROFILE_FIELDS = {"version", "id", "roles", "rules"}
RULE_FIELDS = {"id", "group", "metric", "args", "op", "threshold"}
RGB_HEX = re.compile(r"#[0-9a-f]{6}", re.IGNORECASE)
OUTLINE_ARITY = {**inspector.COMMAND_ARITY, "Z": 0}
PAINT_OVERRIDES = {"color-interpolation", "isolation", "mix-blend-mode", "paint-order"}


class ProfileError(ValueError):
    """The profile does not describe a supported scorecard."""


@dataclass(frozen=True)
class Measurement:
    value: object
    evidence: dict
    reason: str = ""
    constraint_met: bool = True


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ProfileError(f"Duplicate JSON member {key!r}")
        result[key] = value
    return result


def identifier(value):
    return isinstance(value, str) and bool(value.strip())


def finite_number(value):
    try:
        return type(value) in (int, float) and isfinite(value)
    except OverflowError:
        return False


def validate_profile(profile):
    if not isinstance(profile, dict) or profile.keys() != PROFILE_FIELDS:
        raise ProfileError(f"Profile fields must be {', '.join(sorted(PROFILE_FIELDS))}")
    if type(profile["version"]) is not int or profile["version"] != 1:
        raise ProfileError("Expected scorecard profile version 1")
    if not identifier(profile["id"]):
        raise ProfileError("Profile ID must be a nonempty string")
    roles = profile["roles"]
    if not isinstance(roles, dict):
        raise ProfileError("Profile roles must map names to node ID lists")
    assigned_roles = {}
    for role, nodes in roles.items():
        if not identifier(role) or role == "*":
            raise ProfileError(f"Invalid paint role {role!r}")
        if not isinstance(nodes, list) or not nodes or not all(map(identifier, nodes)):
            raise ProfileError(f"Role {role!r} must contain a nonempty list of node IDs")
        for node in nodes:
            if node in assigned_roles:
                raise ProfileError(f"Node {node!r} is repeated in roles {assigned_roles[node]!r} and {role!r}")
            assigned_roles[node] = role
    if not isinstance(profile["rules"], list) or not profile["rules"]:
        raise ProfileError("Profile rules must be a nonempty list")
    rule_ids = set()
    for rule in profile["rules"]:
        if not isinstance(rule, dict) or rule.keys() != RULE_FIELDS:
            raise ProfileError(f"Rule fields must be {', '.join(sorted(RULE_FIELDS))}")
        rule_id = rule["id"]
        if not identifier(rule_id) or rule_id in rule_ids:
            raise ProfileError(f"Missing or duplicate rule ID {rule_id!r}")
        rule_ids.add(rule_id)
        context = f"Rule {rule_id!r}"
        if rule["group"] not in GROUPS:
            raise ProfileError(f"{context}: unknown group {rule['group']!r}")
        metric, op = rule["metric"], rule["op"]
        if not identifier(metric) or metric not in METRICS:
            raise ProfileError(f"{context}: unknown metric {metric!r}")
        if not identifier(op) or op not in OPERATORS:
            raise ProfileError(f"{context}: unknown operator {op!r}")
        if not finite_number(rule["threshold"]):
            raise ProfileError(f"{context}: threshold must be a finite number")
        _, signature, _ = METRICS[metric]
        args = rule["args"]
        if not isinstance(args, list) or len(args) != len(signature):
            raise ProfileError(f"{context}: {metric} takes arguments {signature}")
        for index, (argument, kind) in enumerate(zip(args, signature), 1):
            if kind == "number":
                valid = finite_number(argument)
            elif kind == "run length":
                valid = finite_number(argument) and argument >= 0
            elif kind == "role":
                valid = identifier(argument) and (argument in roles or
                                                   (metric == "min_label_contrast" and argument == "*"))
            else:
                valid = identifier(argument)
            if not valid:
                raise ProfileError(f"{context}: argument {index} must be a valid {kind}, got {argument!r}")
        if metric in ("arrival_distance", "route_ink_gap") and args[1] == args[2]:
            raise ProfileError(f"{context}: {metric} needs two distinct edge IDs")


def linear_srgb(color):
    """Decode a six-digit sRGB swatch to its three linear-light channels."""
    rgb = [int(color[start:start + 2], 16) / 255 for start in (1, 3, 5)]
    return [value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055)**2.4 for value in rgb]


def luminance(color):
    # WCAG 2.2 relative luminance for opaque sRGB colors.
    return sum(value * weight for value, weight in zip(linear_srgb(color), (0.2126, 0.7152, 0.0722)))


def presentation(family, attribute, default):
    return next((item.get(attribute).strip().lower() for item in family if attribute in item.attrib), default)


def paint(family, attribute, context, *, text_wrapper=None):
    for item in family:
        allowed = inspector.VISIBILITY_ATTRIBUTES | ({"clip-path"} if item is text_wrapper else set())
        inspector.reject_svg_overrides(item, context, allowed=allowed)
        overrides = sorted(PAINT_OVERRIDES & item.attrib.keys())
        if overrides:
            raise inspector.InspectionError(f"{context}: unsupported SVG attributes {overrides!r}")
        for opacity in ("opacity", f"{attribute}-opacity"):
            value = item.get(opacity, "1").strip()
            number = value[:-1] if value.endswith("%") else value
            amount, = inspector.svg_values([number], 1, f"{context} {opacity}")
            if amount != (100 if value.endswith("%") else 1):
                raise inspector.InspectionError(f"{context}: measured {attribute} must be fully opaque ({opacity})")
        if (item.get("display", "inline").strip().lower() not in ("inline", "block")
                or item.get("visibility", "visible").strip().lower() != "visible"):
            raise inspector.InspectionError(f"{context}: measured {attribute} must be visible")
    color = presentation(family, attribute, "")
    if not RGB_HEX.fullmatch(color):
        raise inspector.InspectionError(f"{context}: expected opaque #RRGGBB for {attribute}, got {color!r}")
    return color


def check_outline(id_, element, drawing, bounds):
    """Check the renderer's normalized shape outline against the SVG world coordinates."""
    context = f"Node {id_!r} SVG outline"
    prefix, *parts = re.split(r"([MLCZ])", element.get("d", ""))
    outline = drawing.get("outline") if isinstance(drawing, dict) else None
    if prefix.strip() or not isinstance(outline, list) or not outline or len(parts) != 2 * len(outline):
        raise inspector.InspectionError(f"{context} differs from geometry")
    for op, values, expected in zip(parts[::2], parts[1::2], outline):
        if not isinstance(expected, list) or not expected or op != expected[0]:
            raise inspector.InspectionError(f"{context} differs from geometry commands")
        count = OUTLINE_ARITY[op]
        drawn = inspector.svg_values(values.split(), count, context)
        local = inspector.geometry_values(expected[1:], count, context)
        world = tuple(bounds[i % 2] + value * bounds[i % 2 + 2] for i, value in enumerate(local))
        if not inspector.matches_point(drawn, world):
            raise inspector.InspectionError(f"{context} differs from geometry coordinates")


def minimum_run(runs, min_run, evidence):
    qualifying = [run for run in runs if run["projected_length"] >= min_run]
    evidence["min_projected_length"] = min_run
    evidence["qualifying_runs"] = len(qualifying)
    if not qualifying:
        return Measurement(None, evidence, "No supported run meets the minimum projected length")
    run = min(qualifying, key=lambda item: item["ink_gap"])
    evidence["limiting_run"] = run
    return Measurement(run["ink_gap"], evidence)


class Diagram:
    """Retain the parsed artifacts and reuse connector inspections by target ID."""

    def __init__(self, svg_path, geometry_path, roles, *, rules=()):
        self.svg_path, self.geometry_path, self.roles = svg_path, geometry_path, roles
        try:
            geometry = json.loads(Path(geometry_path).read_text(encoding="utf-8"))
            self.svg = ET.parse(svg_path).getroot()
        except (OSError, UnicodeError, json.JSONDecodeError, ET.ParseError) as error:
            raise inspector.InspectionError(f"Could not read diagram artifacts: {error}") from error
        if (not isinstance(geometry, dict) or type(geometry.get("version")) is not int
                or geometry["version"] != 1 or geometry.get("units") != "pt"
                or geometry.get("orientation") != "x-right-y-down"):
            raise inspector.InspectionError("Expected version 1 geometry in points with x-right-y-down orientation")
        if self.svg.tag != SVG + "svg" or self.svg.find(".//" + SVG + "style") is not None:
            raise inspector.InspectionError("Expected an original cREXX SVG without stylesheet overrides")
        inspector.reject_svg_overrides(self.svg, "SVG root")
        bounds = inspector.geometry_values(geometry.get("bounds"), 4, "Geometry bounds")
        view_box = inspector.svg_values(self.svg.get("viewBox", "").split(), 4, "SVG viewBox")
        if min(bounds[2:]) <= 0 or bounds != view_box:
            raise inspector.InspectionError("SVG viewBox and geometry bounds differ or are empty")
        self.nodes = inspector.collection(geometry, "nodes", required=True)
        self.edges = inspector.collection(geometry, "edges", required=True)
        self.containers = inspector.collection(geometry, "containers")
        if self.nodes.keys() & self.containers.keys():
            raise inspector.InspectionError("Geometry nodes and containers use some of the same IDs")
        self.owners = {id_: (kind, item) for kind, items in (("node", self.nodes), ("container", self.containers))
                       for id_, item in items.items()}
        self.groups = inspector.svg_collection(self.svg, "g", "data-id", self.owners.keys())
        self.paths = inspector.svg_collection(self.svg, "path", "data-id", self.edges.keys())
        self.inspections = {}
        self.frame_targets = {}
        for rule in rules:
            if rule["metric"] == "frame_ink_gap":
                target, edge_id, frame, _ = rule["args"]
                edge = self.edges.get(edge_id, {})
                source = edge.get("source")
                if (edge.get("target") == target and target in self.owners and identifier(source)
                        and source in self.owners and frame in inspector.route_frames(edge, self.owners, self.containers)):
                    self.frame_targets.setdefault(target, set()).add((edge_id, frame))

    def complexity(self):
        fan_out = Counter()
        for edge_id, edge in self.edges.items():
            for field in ("source", "target"):
                owner = edge.get(field)
                if not identifier(owner) or owner not in self.owners:
                    raise inspector.InspectionError(f"Edge {edge_id!r}: unknown {field} owner {owner!r}")
            fan_out[edge["source"]] += 1
        depths = [len(inspector.enclosing_frames(id_, self.owners, self.containers)) + (kind == "container")
                  for id_, (kind, _) in self.owners.items()]
        return {"nodes": len(self.nodes), "edges": len(self.edges), "containers": len(self.containers),
                "max_fan_out": max(fan_out.values(), default=0),
                "max_nesting_depth": max(depths, default=0)}

    def node(self, id_):
        if id_ not in self.nodes:
            raise inspector.InspectionError(f"Unknown node ID {id_!r}")
        return self.nodes[id_]

    def box(self, id_):
        if id_ not in self.owners:
            raise inspector.InspectionError(f"Unknown node or container ID {id_!r}")
        _, owner = self.owners[id_]
        group = self.groups[id_]
        bounds = inspector.owner_box(id_, owner, group)
        shape = "shape" in owner
        selector = "path[@data-part='outline']" if shape else "rect"
        bodies = group.findall(SVG + selector)
        if len(bodies) != 1 or len(bodies[0]):
            raise inspector.InspectionError(f"Owner {id_!r}: expected one SVG body outline")
        body = bodies[0]
        if shape:
            inspector.reject_svg_overrides(body, f"Owner {id_!r}", allowed=inspector.VISIBILITY_ATTRIBUTES)
            check_outline(id_, body, owner.get("drawing"), bounds)
        return bounds, body

    def frame(self, id_):
        if id_ not in self.containers:
            raise inspector.InspectionError(f"Unknown container ID {id_!r}")
        return self.box(id_)

    def pin_error(self, id_, x, y):
        node = self.node(id_)
        bounds, _ = self.box(id_)
        position = bounds[:2]
        expected = (x, y)
        pinned = node.get("pinned")
        if type(pinned) is not bool:
            raise inspector.InspectionError(f"Node {id_!r}: expected a boolean pinned flag")
        anchor = node.get("pin")
        if pinned or anchor is not None:
            anchor = inspector.geometry_values(anchor, 2, f"Node {id_!r} pin anchor")
        pin_axes = node.get("pin_axes", 3 if pinned else 0)
        if type(pin_axes) is not int or pin_axes not in range(4):
            raise inspector.InspectionError(f"Node {id_!r}: invalid pin_axes {pin_axes!r}")
        meets_anchor = pinned and pin_axes == 3 and anchor == expected
        evidence = {"node_id": id_, "position": position, "pin": anchor, "expected_pin": expected,
                    "pinned": pinned, "pin_axes": pin_axes}
        reason = "" if meets_anchor else "Node lacks the specified two-axis pin"
        return Measurement(max(abs(a - b) for a, b in zip(position, expected)), evidence, reason, meets_anchor)

    def parent_matches(self, child, parent):
        self.box(child)
        self.frame(parent)
        observed = self.owners[child][1].get("parent")
        return Measurement(int(observed == parent),
                           {"child_id": child, "expected_parent_id": parent, "parent_id": observed})

    def centre_x_difference(self, first, second):
        bounds = [self.box(id_)[0] for id_ in (first, second)]
        centres = [box[0] + box[2] / 2 for box in bounds]
        return Measurement(abs(centres[0] - centres[1]),
                           {"owner_ids": [first, second], "bounds": bounds, "centre_x": centres})

    def vertical_gap_error(self, upper, lower, ideal):
        a, b = self.box(upper)[0], self.box(lower)[0]
        gap = b[1] - (a[1] + a[3])
        return Measurement(abs(gap - ideal),
                           {"upper_id": upper, "lower_id": lower, "bounds": [a, b],
                            "gap": gap, "ideal_gap": ideal})

    def inspect_routes(self, target, edge_ids, *, frame_target=None):
        self.box(target)
        for edge in edge_ids:
            if edge not in self.edges:
                raise inspector.InspectionError(f"Unknown edge ID {edge!r}")
            if self.edges[edge]["target"] != target:
                raise inspector.InspectionError(f"Edge {edge!r} does not arrive at {target!r}")
            paint((self.paths[edge], self.svg), "stroke", f"Edge {edge!r}")
        frame_targets = self.frame_targets.get(target, set())
        selected = frame_targets if frame_target is None else frame_targets | {frame_target}
        if target not in self.inspections or selected != frame_targets:
            self.inspections[target] = inspector.inspect_diagram(self.svg_path, self.geometry_path, target,
                                                                frame_targets=selected)
            self.frame_targets[target] = selected
        return self.inspections[target]

    def route_ink_gap(self, target, first, second, min_run):
        edges = [first, second]
        pair = sorted(edges)
        report = self.inspect_routes(target, edges)
        evidence = {"target_id": target, "edge_ids": edges}
        unsupported = {edge: report["unsupported_routes"][edge] for edge in edges
                       if edge in report["unsupported_routes"]}
        if unsupported:
            evidence["unsupported_routes"] = unsupported
            return Measurement(None, evidence, "Rendered route does not support parallel stroke measurement")
        local = [reading for bend in report.get("rounded_bends", ()) for reading in bend["closest_incoming"]
                 if sorted(reading["edge_ids"]) == pair]
        if local:
            evidence["local_bend_clearances"] = local
            evidence["curve_distance_max_error"] = report["curve_distance_max_error"]
        runs = (run for run in report["overlaps"]
                if run["edge_ids"] == pair and run["kind"] in ("parallel", "collinear"))
        return minimum_run(runs, min_run, evidence)

    def frame_ink_gap(self, target, edge, frame, min_run):
        _, rect = self.frame(frame)
        report = self.inspect_routes(target, [edge], frame_target=(edge, frame))
        evidence = {"target_id": target, "edge_id": edge, "frame_id": frame, "frame_search_radius": None}
        if edge in report["unsupported_routes"]:
            return Measurement(None, evidence, report["unsupported_routes"][edge])
        paint((rect, self.groups[frame], self.svg), "stroke", f"Frame {frame!r}")
        local = [reading for bend in report.get("rounded_bends", ()) if bend["edge_id"] == edge
                 for reading in bend["closest_frame_sides"] if reading["frame_id"] == frame]
        if local:
            evidence["local_bend_clearances"] = local
            evidence["curve_distance_max_error"] = report["curve_distance_max_error"]
        runs = (run for run in report["frame_clearances"] if run["edge_id"] == edge and run["frame_id"] == frame)
        return minimum_run(runs, min_run, evidence)

    def arrival_distance(self, target, first, second):
        edges = [first, second]
        report = self.inspect_routes(target, edges)
        arrivals = [{"edge_id": edge, **report["attachments"][edge]["target"]} for edge in edges]
        a, b = (arrival["point"] for arrival in arrivals)
        return Measurement(hypot(a[0] - b[0], a[1] - b[1]),
                           {"target_id": target, "edge_ids": edges, "arrivals": arrivals})

    def body_paint(self, id_, attribute):
        _, body = self.box(id_)
        family = (body, self.groups[id_], self.svg)
        context = f"Node {id_!r} body"
        color = paint(family, attribute, context)
        if attribute == "stroke":
            width, = inspector.svg_values([presentation(family, "stroke-width", "1")], 1, f"{context} stroke width")
            if width <= 0:
                raise inspector.InspectionError(f"{context}: expected a positive stroke width")
        return color

    def label_contrast(self, id_):
        group, node = self.groups[id_], self.node(id_)
        body_fill = self.body_paint(id_, "fill")
        context = f"Node {id_!r} label"
        wrapper = None
        if "texts" in node:
            wrapper = group.find(SVG + "g")
            clip = group.find(SVG + "clipPath")
            if (wrapper is None or clip is None or not re.fullmatch(r"text-clip-[0-9]+", clip.get("id", ""))
                    or wrapper.get("clip-path") != "url(#" + clip.get("id") + ")"):
                raise inspector.InspectionError(f"{context}: unsupported SVG text group")
            labels = wrapper.findall(SVG + "text")
            expected = [(item["id"], item["text"]) for item in inspector.collection(node, "texts", required=True).values()
                        if "text" in item]
        else:
            labels = group.findall(SVG + "text")
            expected = [(None, node.get("label"))]
        if (not labels or list(group.iter(SVG + "text")) != labels
                or [(label.get("data-text-id"), label.text) for label in labels] != expected):
            raise inspector.InspectionError(f"{context}: SVG text does not match geometry")
        readings = []
        for label in labels:
            if len(label) or not identifier(label.text):
                raise inspector.InspectionError(f"{context}: expected visible plain SVG text")
            family = (label, group, self.svg) if wrapper is None else (label, wrapper, group, self.svg)
            label_fill = paint(family, "fill", context, text_wrapper=wrapper)
            if presentation(family, "stroke", "none") != "none":
                raise inspector.InspectionError(f"{context}: unsupported SVG text stroke")
            dark, light = sorted((luminance(label_fill), luminance(body_fill)))
            reading = {"label_fill": label_fill, "body_fill": body_fill, "contrast": (light + 0.05) / (dark + 0.05)}
            if wrapper is not None:
                reading["text_id"] = label.get("data-text-id")
            readings.append(reading)
        result = {"node_id": id_, **min(readings, key=lambda item: item["contrast"])}
        if wrapper is not None:
            result["texts"] = readings
        return result

    def role_readings(self, role, read):
        node_ids = sorted(self.nodes if role == "*" else self.roles[role])
        readings, unavailable = [], {}
        for id_ in node_ids:
            try:
                self.node(id_)
                readings.append(read(id_))
            except inspector.InspectionError as error:
                unavailable[id_] = str(error)
        return {"role": role, "node_ids": node_ids, "readings": readings, "unavailable_nodes": unavailable}

    def min_label_contrast(self, role):
        evidence = self.role_readings(role, self.label_contrast)
        if evidence["unavailable_nodes"] or not evidence["readings"]:
            return Measurement(None, evidence, "Could not measure every selected node label")
        limiting = min(evidence["readings"], key=lambda item: item["contrast"])
        evidence["limiting_node_id"] = limiting["node_id"]
        return Measurement(limiting["contrast"], evidence)

    def role_paint_variants(self, role):
        evidence = self.role_readings(role, lambda id_: {"node_id": id_, "fill": self.body_paint(id_, "fill"),
                                                         "stroke": self.body_paint(id_, "stroke")})
        if evidence["unavailable_nodes"]:
            return Measurement(None, evidence, "Could not measure every selected node paint pair")
        variants = sorted({(item["fill"], item["stroke"]) for item in evidence["readings"]})
        evidence["variants"] = [{"fill": fill, "stroke": stroke} for fill, stroke in variants]
        return Measurement(len(variants), evidence)

    def role_fill_difference(self, first, second):
        roles = [self.role_readings(role, lambda id_: {"node_id": id_, "fill": self.body_paint(id_, "fill")})
                 for role in (first, second)]
        evidence = {"roles": roles}
        if any(role["unavailable_nodes"] for role in roles):
            return Measurement(None, evidence, "Could not measure every selected node fill")
        for role in roles:
            role["fills"] = sorted({item["fill"] for item in role["readings"]})
        shared = sorted(set(roles[0]["fills"]).intersection(roles[1]["fills"]))
        evidence["shared_fills"] = shared
        return Measurement(int(not shared), evidence)


METRICS = {
    "pin_error": (Diagram.pin_error, ("node ID", "number", "number"), "pt"),
    "parent_matches": (Diagram.parent_matches, ("child ID", "container ID"), "boolean"),
    "centre_x_difference": (Diagram.centre_x_difference, ("owner ID", "owner ID"), "pt"),
    "vertical_gap_error": (Diagram.vertical_gap_error, ("upper owner ID", "lower owner ID", "number"), "pt"),
    "route_ink_gap": (Diagram.route_ink_gap, ("target ID", "edge ID", "edge ID", "run length"), "pt"),
    "frame_ink_gap": (Diagram.frame_ink_gap, ("target ID", "edge ID", "container ID", "run length"), "pt"),
    "arrival_distance": (Diagram.arrival_distance, ("target ID", "edge ID", "edge ID"), "pt"),
    "min_label_contrast": (Diagram.min_label_contrast, ("role",), "ratio"),
    "role_paint_variants": (Diagram.role_paint_variants, ("role",), "count"),
    "role_fill_difference": (Diagram.role_fill_difference, ("role", "role"), "boolean"),
}


def evaluate(rule, diagram):
    measure, _, unit = METRICS[rule["metric"]]
    try:
        result = measure(diagram, *rule["args"])
    except inspector.InspectionError as error:
        result = Measurement(None, {}, str(error))
    value, reason = result.value, result.reason
    if value is not None and not finite_number(value):
        value, reason = None, "Measured value is not finite"
        result = Measurement(value, {}, reason)
    if value is None:
        status = "unmeasured"
    else:
        passed = result.constraint_met and OPERATORS[rule["op"]](value, rule["threshold"])
        status = "pass" if passed else "fail"
    return {**rule, "status": status, "value": value, "unit": unit, "evidence": result.evidence,
            **({"reason": reason} if reason else {})}


def score_diagram(profile, svg_path, geometry_path):
    """Return independent rule outcomes and counts in profile order."""
    validate_profile(profile)
    diagram = Diagram(svg_path, geometry_path, profile["roles"], rules=profile["rules"])
    complexity = diagram.complexity()
    rules = [evaluate(rule, diagram) for rule in profile["rules"]]
    groups = {}
    for group in GROUPS:
        counts = Counter(rule["status"] for rule in rules if rule["group"] == group)
        groups[group] = {"passed": counts["pass"], "failed": counts["fail"], "unmeasured": counts["unmeasured"],
                         "total": sum(counts.values())}
    return {"profile": profile["id"], "complexity": complexity, "groups": groups, "rules": rules}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", type=Path)
    parser.add_argument("svg", type=Path)
    parser.add_argument("geometry", type=Path)
    args = parser.parse_args()
    try:
        profile = json.loads(args.profile.read_text(encoding="utf-8"), object_pairs_hook=unique_object)
        report = score_diagram(profile, args.svg, args.geometry)
    except (OSError, UnicodeError, json.JSONDecodeError, ProfileError, inspector.InspectionError) as error:
        parser.error(str(error))
    print(json.dumps(report, indent=2, ensure_ascii=False, allow_nan=False))


if __name__ == "__main__":
    main()
