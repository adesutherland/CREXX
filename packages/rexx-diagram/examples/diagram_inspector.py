#!/usr/bin/env python3
"""Inspect connector spacing in a matching cREXX SVG and geometry snapshot."""

import argparse
from dataclasses import dataclass
from itertools import combinations, product
import json
from math import isfinite
from pathlib import Path
import re
import xml.etree.ElementTree as ET


SVG = "{http://www.w3.org/2000/svg}"
PORT_TOLERANCE = 1e-6
FRAME_SEARCH_RADIUS = 12.0
COMMAND_ARITY = {"M": 2, "L": 2, "C": 6}
SVG_NUMBER = re.compile(r"[-+]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][-+]?[0-9]+)?")
VISIBILITY_ATTRIBUTES = {"display", "opacity", "stroke-opacity", "visibility"}
UNSUPPORTED_SVG_ATTRIBUTES = {"class", "clip-path", "display", "filter", "mask", "opacity",
                              "stroke-dasharray", "stroke-opacity", "style", "transform",
                              "vector-effect", "visibility"}


class InspectionError(ValueError):
    """The inputs cannot be inspected as a pair of cREXX artifacts."""


@dataclass(frozen=True)
class Segment:
    index: int
    axis: int
    track: float
    low: float
    high: float


def geometry_values(values, count, context):
    if (not isinstance(values, list) or len(values) != count
            or any(type(value) not in (int, float) for value in values)):
        raise InspectionError(f"{context} must contain {count} numbers")
    try:
        numbers = tuple(float(value) for value in values)
    except OverflowError as error:
        raise InspectionError(f"{context} must contain finite numbers") from error
    if not all(map(isfinite, numbers)):
        raise InspectionError(f"{context} must contain finite numbers")
    return numbers


def svg_values(values, count, context):
    if len(values) != count or any(not SVG_NUMBER.fullmatch(value) for value in values):
        raise InspectionError(f"{context} must contain {count} SVG numbers")
    numbers = tuple(map(float, values))
    if not all(map(isfinite, numbers)):
        raise InspectionError(f"{context} must contain finite numbers")
    return numbers


def indexed(items, context):
    index = {}
    for item_id, item in items:
        if not isinstance(item_id, str) or not item_id or item_id in index:
            raise InspectionError(f"{context} contains a missing or duplicate ID {item_id!r}")
        index[item_id] = item
    return index


def collection(geometry, name, *, required=False):
    items = geometry.get(name, None if required else [])
    if not isinstance(items, list) or any(not isinstance(item, dict) for item in items):
        raise InspectionError(f"Geometry {name} must be a list of objects")
    return indexed(((item.get("id"), item) for item in items), f"Geometry {name}")


def svg_collection(svg, tag, attribute, expected_ids):
    index = indexed(((item.get(attribute), item) for item in svg.findall(SVG + tag)
                     if attribute in item.attrib), f"SVG {attribute}")
    if index.keys() != expected_ids:
        difference = sorted(index.keys() ^ expected_ids)
        raise InspectionError(f"SVG and geometry IDs differ for {attribute}: {difference!r}")
    return index


def svg_frame_ports(svg):
    ports = {}
    for marker in svg.findall(SVG + "circle"):
        if "data-frame" not in marker.attrib:
            continue
        owner_id, port_id = marker.get("data-frame"), marker.get("data-port")
        if not owner_id or not port_id or (owner_id, port_id) in ports:
            raise InspectionError(f"SVG has a missing or duplicate container port ID {(owner_id, port_id)!r}")
        ports[owner_id, port_id] = marker
    return ports


def reject_svg_overrides(item, context, *, allowed=frozenset()):
    overrides = sorted((UNSUPPORTED_SVG_ATTRIBUTES - allowed) & item.attrib.keys())
    if overrides:
        raise InspectionError(f"{context}: unsupported SVG attributes {overrides!r}")


def owner_box(owner_id, owner, group):
    context = f"Owner {owner_id!r}"
    keys = ("x", "y", "width", "height")
    bounds = geometry_values([owner.get(key) for key in keys], 4, f"{context} bounds")
    if min(bounds[2:]) <= 0:
        raise InspectionError(f"{context} must have positive bounds")
    reject_svg_overrides(group, context, allowed=VISIBILITY_ATTRIBUTES)
    if "shape" in owner:
        if owner["shape"] != group.get("data-shape"):
            raise InspectionError(f"{context}: SVG and geometry shapes differ")
    else:
        rect = group.find(SVG + "rect")
        if rect is None:
            raise InspectionError(f"{context}: missing SVG rectangle")
        reject_svg_overrides(rect, context, allowed=VISIBILITY_ATTRIBUTES)
        drawn = svg_values([rect.get(key, "") for key in keys], 4, f"{context} SVG rectangle")
        if drawn != bounds:
            raise InspectionError(f"{context}: SVG rectangle differs from geometry bounds")
        return drawn
    return bounds


def rendered_path(element, expected, context):
    """Verify equivalent SVG and JSON commands without using the router's raw points."""
    prefix, *parts = re.split(r"([MLC])", element.get("d", ""))
    if prefix.strip() or not isinstance(expected, list) or len(parts) != 2 * len(expected):
        raise InspectionError(f"{context}: SVG path differs from geometry path")
    if len(expected) < 2:
        raise InspectionError(f"{context}: expected a move and at least one segment")
    commands = []
    for index, exported in enumerate(expected):
        command, arguments = parts[index * 2:index * 2 + 2]
        if (command == "M") != (index == 0):
            raise InspectionError(f"{context}: expected a single absolute SVG subpath")
        if not isinstance(exported, list) or not exported or command != exported[0]:
            raise InspectionError(f"{context}: SVG path differs from geometry path at command {index}")
        count = COMMAND_ARITY[command]
        values = svg_values(arguments.split(), count, f"{context} SVG path command {index}")
        if values != geometry_values(exported[1:], count, f"{context} geometry path command {index}"):
            raise InspectionError(f"{context}: SVG path differs from geometry path at command {index}")
        commands.append((command, *values))
    return commands


def matches_point(first, second):
    return all(abs(a - b) <= PORT_TOLERANCE for a, b in zip(first, second))


def attachment(edge, role, point, owners, groups, frame_ports):
    context = f"Edge {edge['id']!r} {role}"
    owner_id, port_id = edge.get(role), edge.get(role + "_port")
    if not isinstance(owner_id, str) or owner_id not in owners:
        raise InspectionError(f"{context}: unknown owner {owner_id!r}")
    kind, owner = owners[owner_id]
    ports = owner.get("ports")
    if not isinstance(ports, dict) or not isinstance(port_id, str) or port_id not in ports:
        raise InspectionError(f"{context}: unknown named port {port_id!r} on {owner_id!r}")
    port = ports[port_id]
    if kind == "container":
        if not isinstance(port, dict):
            raise InspectionError(f"{context}: invalid container port {port_id!r}")
        port = port.get("point")
    named_point = geometry_values(port, 2, f"{context} port point")
    if not matches_point(point, named_point):
        raise InspectionError(f"{context}: rendered endpoint does not meet {owner_id!r}.{port_id}")
    x, y, width, height = owner_box(owner_id, owner, groups[owner_id])
    px, py = named_point
    inside = (x - PORT_TOLERANCE <= px <= x + width + PORT_TOLERANCE
              and y - PORT_TOLERANCE <= py <= y + height + PORT_TOLERANCE)
    on_border = min(abs(px - x), abs(px - (x + width)), abs(py - y), abs(py - (y + height))) <= PORT_TOLERANCE
    if not (inside and on_border):
        raise InspectionError(f"{context}: named port {port_id!r} is outside its owner's boundary")
    if kind == "container":
        marker = frame_ports.get((owner_id, port_id))
        if marker is None:
            raise InspectionError(f"{context}: missing rendered marker for container port {port_id!r}")
        reject_svg_overrides(marker, f"{context} port marker")
        drawn = svg_values([marker.get("cx", ""), marker.get("cy", "")], 2, f"{context} SVG port marker")
        if drawn != named_point:
            raise InspectionError(f"{context}: SVG and geometry container port points differ")
    return {"owner_id": owner_id, "owner_kind": kind, "port_id": port_id, "point": list(point)}


def orthogonal_segments(commands):
    if any(command[0] == "C" for command in commands):
        return [], "Rendered path contains a cubic curve"
    segments = []
    for index, (previous, current) in enumerate(zip(commands, commands[1:])):
        start, end = previous[-2:], current[-2:]
        if start == end:
            continue
        if start[1] == end[1]:
            axis = 0
        elif start[0] == end[0]:
            axis = 1
        else:
            return [], "Rendered path contains a non-orthogonal line"
        low, high = sorted((start[axis], end[axis]))
        segments.append(Segment(index, axis, start[1 - axis], low, high))
    return (segments, None) if segments else ([], "Rendered path has no positive-length segments")


def same_port(first, second):
    return (first["owner_id"] == second["owner_id"] and first["port_id"] == second["port_id"]
            and matches_point(first["point"], second["point"]))


def compare_pair(edge_ids, attachments, segments):
    first, second = edge_ids
    a, b = attachments[first], attachments[second]
    a_segments, b_segments = segments[first], segments[second]
    shared = {role for role in ("source", "target") if same_port(a[role], b[role])}
    endpoints = [{"edge_ids": list(edge_ids), "role": role, "attachment": a[role]}
                 for role in sorted(shared)]
    overlaps = []
    for left, right in product(a_segments, b_segments):
        low, high = max(left.low, right.low), min(left.high, right.high)
        if left.axis != right.axis or high <= low:
            continue
        distance = abs(left.track - right.track)
        length = high - low
        kind = "parallel"
        if distance == 0:
            kind = "collinear"
            if "target" in shared and left == a_segments[-1] and right == b_segments[-1]:
                kind = "shared_target_approach"
            elif "source" in shared and left == a_segments[0] and right == b_segments[0]:
                kind = "shared_source_departure"
        track_min = min(left.track, right.track)
        bounds = ([low, track_min, length, distance] if left.axis == 0
                  else [track_min, low, distance, length])
        overlaps.append({
            "edge_ids": list(edge_ids), "segment_indices": [left.index, right.index],
            "kind": kind, "axis": "xy"[left.axis], "interval": [low, high],
            "track_coordinates": [left.track, right.track], "bounds": bounds,
            "projected_length": length, "centreline_distance": distance,
            "ink_gap": distance - a["stroke_width"] / 2 - b["stroke_width"] / 2,
        })
    return overlaps, endpoints


def enclosing_frames(owner_id, owners, containers):
    parents = set()
    parent = owners[owner_id][1].get("parent")
    while parent is not None:
        if not isinstance(parent, str) or parent not in containers or parent in parents:
            raise InspectionError(f"Owner {owner_id!r} has invalid container ancestry")
        parents.add(parent)
        parent = containers[parent].get("parent")
    return parents


def frame_stroke_width(svg, group, rect, context):
    """Resolve plain presentation attributes on the renderer's direct frame group."""
    family = (rect, group, svg)

    def attribute(name, default):
        return next((item.attrib[name] for item in family if name in item.attrib), default).strip().lower()

    def opacity(value):
        value = value.strip()
        return svg_values([value[:-1] if value.endswith("%") else value], 1, f"{context} opacity")[0]

    if (attribute("stroke", "none") in ("", "none", "transparent")
            or attribute("visibility", "visible") in ("hidden", "collapse")
            or any(item.get("display", "").strip().lower() == "none" for item in family)
            or any(opacity(item.get("opacity", "1")) <= 0 for item in family)
            or opacity(attribute("stroke-opacity", "1")) <= 0):
        return 0.0
    width, = svg_values([attribute("stroke-width", "1")], 1, f"{context} SVG stroke-width")
    if width < 0:
        raise InspectionError(f"{context} must have a nonnegative SVG stroke width")
    return width


def measure_frame_clearances(svg, incoming_ids, attachments, segments, owners, containers, groups):
    clearances = []
    for edge_id in incoming_ids:
        if not segments[edge_id]:
            continue
        edge = attachments[edge_id]
        enclosing = enclosing_frames(edge["source"]["owner_id"], owners, containers)
        enclosing.update(enclosing_frames(edge["target"]["owner_id"], owners, containers))
        for frame_id in sorted(enclosing):
            group = groups[frame_id]
            x, y, width, height = owner_box(frame_id, containers[frame_id], group)
            rect = group.find(SVG + "rect")
            context = f"Frame {frame_id!r}"
            stroke = frame_stroke_width(svg, group, rect, context)
            if stroke <= 0:
                continue
            if "rx" in rect.attrib or "ry" in rect.attrib:
                raise InspectionError(f"{context} has an unsupported rounded SVG rectangle")
            for segment in segments[edge_id]:
                if segment.axis == 0:
                    sides, frame_low, frame_high = (("north", y), ("south", y + height)), x, x + width
                else:
                    sides, frame_low, frame_high = (("west", x), ("east", x + width)), y, y + height
                side, track = min(sides, key=lambda item: abs(item[1] - segment.track))
                distance = abs(track - segment.track)
                low, high = max(frame_low, segment.low), min(frame_high, segment.high)
                if distance > FRAME_SEARCH_RADIUS or high <= low:
                    continue
                length, track_min = high - low, min(track, segment.track)
                bounds = ([low, track_min, length, distance] if segment.axis == 0
                          else [track_min, low, distance, length])
                clearances.append({
                    "edge_id": edge_id, "frame_id": frame_id, "side": side, "segment_index": segment.index,
                    "centreline_distance": distance, "ink_gap": distance - edge["stroke_width"] / 2 - stroke / 2,
                    "projected_length": length, "interval": [low, high], "bounds": bounds,
                    "frame_stroke_width": stroke,
                })
    return clearances


def inspect_diagram(svg_path, geometry_path, target_id):
    """Report named endpoints and overlapping runs in original SVG world coordinates.

    Measurements cover fully orthogonal incoming routes and, separately, routes
    sharing one of their departure ports. Ink gap uses the two stroke bodies.
    Frame clearances cover visible parallel sides of the incoming endpoints'
    enclosing containers within 12 points of the route centreline.
    The pair must be the original cREXX renderer's version 1 artifacts.
    """
    try:
        geometry = json.loads(Path(geometry_path).read_text(encoding="utf-8"))
        svg = ET.parse(svg_path).getroot()
    except (OSError, UnicodeError, json.JSONDecodeError, ET.ParseError) as error:
        raise InspectionError(f"Could not read diagram artifacts: {error}") from error
    if (not isinstance(geometry, dict) or type(geometry.get("version")) is not int or geometry["version"] != 1
            or geometry.get("units") != "pt" or geometry.get("orientation") != "x-right-y-down"):
        raise InspectionError("Expected version 1 cREXX geometry in points with x-right-y-down orientation")
    if svg.tag != SVG + "svg" or svg.find(".//" + SVG + "style") is not None:
        raise InspectionError("Expected an original cREXX SVG without stylesheet overrides")
    reject_svg_overrides(svg, "SVG root")
    bounds = geometry_values(geometry.get("bounds"), 4, "Geometry bounds")
    if min(bounds[2:]) <= 0 or svg_values(svg.get("viewBox", "").split(), 4, "SVG viewBox") != bounds:
        raise InspectionError("SVG viewBox and geometry bounds differ or are empty")

    nodes = collection(geometry, "nodes", required=True)
    containers = collection(geometry, "containers")
    edges = collection(geometry, "edges", required=True)
    spans = collection(geometry, "spans")
    anchored_boxes = collection(geometry, "anchored_boxes")
    if nodes.keys() & containers.keys():
        raise InspectionError("Geometry nodes and containers use some of the same IDs")
    owners = {item_id: (kind, item) for kind, items in (("node", nodes), ("container", containers))
              for item_id, item in items.items()}
    if not isinstance(target_id, str) or target_id not in owners:
        raise InspectionError(f"Unknown target ID {target_id!r}; expected a node or container ID")
    groups = svg_collection(svg, "g", "data-id", owners.keys())
    rendered_edges = svg_collection(svg, "path", "data-id", edges.keys())
    svg_collection(svg, "g", "data-span-id", spans.keys())
    svg_collection(svg, "rect", "data-box-id", anchored_boxes.keys())
    frame_ports = svg_frame_ports(svg)

    target_kind, target = owners[target_id]
    target_bounds = owner_box(target_id, target, groups[target_id])
    for edge_id, edge in edges.items():
        for field in ("source", "source_port", "target", "target_port"):
            if not isinstance(edge.get(field), str) or not edge[field]:
                raise InspectionError(f"Edge {edge_id!r}: expected a named {field}")
    incoming_ids = sorted(edge_id for edge_id, edge in edges.items() if edge.get("target") == target_id)
    source_ports = {(edges[edge_id]["source"], edges[edge_id]["source_port"])
                    for edge_id in incoming_ids}
    neighbour_ids = sorted(edge_id for edge_id, edge in edges.items()
                           if edge["target"] != target_id and (edge["source"], edge["source_port"]) in source_ports)
    attachments, segments, unsupported_routes = {}, {}, {}
    for edge_id in sorted(incoming_ids + neighbour_ids):
        edge, drawn = edges[edge_id], rendered_edges[edge_id]
        context = f"Edge {edge_id!r}"
        reject_svg_overrides(drawn, context)
        stroke = drawn.get("stroke", "").strip().lower()
        width, = svg_values([drawn.get("stroke-width", "")], 1, f"{context} SVG stroke-width")
        if width <= 0 or stroke in ("", "none", "transparent"):
            raise InspectionError(f"{context}: expected a visible SVG stroke with positive width")
        commands = rendered_path(drawn, edge.get("path"), context)
        attachments[edge_id] = {
            "source": attachment(edge, "source", commands[0][-2:], owners, groups, frame_ports),
            "target": attachment(edge, "target", commands[-1][-2:], owners, groups, frame_ports),
            "stroke_width": width,
        }
        segments[edge_id], unsupported = orthogonal_segments(commands)
        if unsupported:
            unsupported_routes[edge_id] = unsupported

    overlaps, neighbour_overlaps, shared_endpoints = [], [], []
    for edge_ids in combinations(incoming_ids, 2):
        intervals, endpoints = compare_pair(edge_ids, attachments, segments)
        overlaps.extend(intervals)
        shared_endpoints.extend(endpoints)
    for edge_ids in product(incoming_ids, neighbour_ids):
        intervals, endpoints = compare_pair(sorted(edge_ids), attachments, segments)
        neighbour_overlaps.extend(intervals)
        shared_endpoints.extend(endpoints)

    guides = sum(span.get("line") == "guide" for span in spans.values())
    frame_clearances = measure_frame_clearances(svg, incoming_ids, attachments, segments, owners, containers, groups)
    return {
        "units": geometry["units"], "orientation": geometry["orientation"],
        "connector_spacing": geometry.get("connector_spacing"),
        "target": {"id": target_id, "kind": target_kind, "label": target.get("label"),
                   "bounds": list(target_bounds)},
        "counts": {"nodes": len(nodes), "containers": len(containers), "edges": len(edges),
                   "spans": len(spans), "guides": guides, "messages": 0 if len(spans) == guides else None,
                   "anchored_boxes": len(anchored_boxes)},
        "incoming_ids": incoming_ids, "neighbour_ids": neighbour_ids, "attachments": attachments,
        "shared_endpoints": shared_endpoints, "overlaps": overlaps, "neighbour_overlaps": neighbour_overlaps,
        "frame_search_radius": FRAME_SEARCH_RADIUS, "frame_clearances": frame_clearances,
        "unsupported_routes": unsupported_routes,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("svg", type=Path)
    parser.add_argument("geometry", type=Path)
    parser.add_argument("target_id")
    args = parser.parse_args()
    try:
        report = inspect_diagram(args.svg, args.geometry, args.target_id)
    except InspectionError as error:
        parser.error(str(error))
    print(json.dumps(report, indent=2, ensure_ascii=False, allow_nan=False))


if __name__ == "__main__":
    main()
