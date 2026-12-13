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

from diagram_curve_geometry import DISTANCE_MAX_ERROR, Primitive, distance_between, nearest_approach


SVG = "{http://www.w3.org/2000/svg}"
PORT_TOLERANCE = 1e-6
FRAME_SEARCH_RADIUS = 12.0
ROUNDED_RADIUS = 12.0
QUARTER_CIRCLE_HANDLE = 0.5522847498307934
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
    command_index: int
    axis: int
    track: float
    low: float
    high: float

    @property
    def index(self):
        # Existing reports number drawable commands after the initial move.
        return self.command_index - 1


@dataclass(frozen=True)
class Frame:
    id: str
    bounds: tuple
    stroke_width: float

    def sides(self):
        x, y, width, height = self.bounds
        right, bottom = x + width, y + height
        yield "north", ((x, y), (right, y))
        yield "south", ((x, bottom), (right, bottom))
        yield "west", ((x, y), (x, bottom))
        yield "east", ((right, y), (right, bottom))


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


def span_path(span):
    """Read the authored commands, including legacy straight and self-call spans."""
    context = f"Span {span.get('id')!r}"
    points = span.get("points")
    if not isinstance(points, list) or len(points) < 2:
        raise InspectionError(f"{context}: expected two or more span points")
    endpoints = [geometry_values(p, 2, context) for p in points]
    if not any(k in span for k in ("path", "style", "axis")):
        return [["M" if i == 0 else "L", *p] for i, p in enumerate(endpoints)]
    style = span.get("style")
    if style not in ("straight", "elbow", "curved") or span.get("axis") not in ("horizontal", "vertical"):
        raise InspectionError(f"{context}: unknown span style or axis")
    path = span.get("path")
    if not isinstance(path, list) or len(path) != len(endpoints):
        raise InspectionError(f"{context}: path must match span points")
    ops = []
    for command, end in zip(path, endpoints):
        if not isinstance(command, list) or not command or command[0] not in ("M", "L", "C"):
            raise InspectionError(f"{context}: invalid path command")
        op = command[0]
        values = geometry_values(command[1:], COMMAND_ARITY[op], context)
        if tuple(values[-2:]) != tuple(end):
            raise InspectionError(f"{context}: path endpoint differs from span points")
        ops.append(op)
    if ops != ["M", "L"] and not (style == "elbow" and ops == ["M", "L", "L"]
                                  or style == "curved" and ops == ["M", "C"]):
        raise InspectionError(f"{context}: commands do not match the stated span style")
    return path


def check_span_width(element, span, context):
    default = 1.0 if span.get("line") == "guide" else 1.5
    width, = geometry_values([span.get("stroke_width", default)], 1, f"{context} stroke width")
    drawn, = svg_values([element.get("stroke-width", "")], 1, f"{context} SVG stroke width")
    if not 0 < width <= 1000 or drawn != width:
        raise InspectionError(f"{context}: SVG and native span must have the same supported stroke width")


def rendered_path(element, expected, context, *, allow_subpaths=False):
    """Verify equivalent SVG and JSON commands without using the router's raw points."""
    prefix, *parts = re.split(r"([MLCZ])" if allow_subpaths else r"([MLC])", element.get("d", ""))
    if prefix.strip() or not isinstance(expected, list) or len(parts) != 2 * len(expected):
        raise InspectionError(f"{context}: SVG path differs from geometry path")
    if len(expected) < 2:
        raise InspectionError(f"{context}: expected a move and at least one segment")
    commands = []
    for index, exported in enumerate(expected):
        command, arguments = parts[index * 2:index * 2 + 2]
        previous = commands[-1][0] if commands else None
        if not allow_subpaths and (command == "M") != (index == 0):
            raise InspectionError(f"{context}: expected a single absolute SVG subpath")
        if previous in (None, "Z") and command != "M":
            raise InspectionError(f"{context}: expected an absolute move to begin the SVG subpath")
        if not isinstance(exported, list) or not exported or command != exported[0]:
            raise InspectionError(f"{context}: SVG path differs from geometry path at command {index}")
        if (command == "M" and index == len(expected) - 1) or (previous == "M" and command in ("M", "Z")):
            raise InspectionError(f"{context}: expected a drawn segment after a move")
        count = 0 if command == "Z" else COMMAND_ARITY[command]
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


def rounded_elbow(points):
    """Recognize the quarter-circle approximation used by rounded_corner."""
    start, first, second, end = points
    if start[1] == first[1] and second[0] == end[0]:
        axis = 0
    elif start[0] == first[0] and second[1] == end[1]:
        axis = 1
    else:
        return False
    other = 1 - axis
    dx, dy = end[axis] - start[axis], end[other] - start[other]
    first_handle = first[axis] - start[axis]
    second_handle = end[other] - second[other]
    return (abs(dx) > PORT_TOLERANCE and abs(dy) > PORT_TOLERANCE
            and max(abs(dx), abs(dy)) <= ROUNDED_RADIUS + PORT_TOLERANCE
            and abs(abs(dx) - abs(dy)) <= PORT_TOLERANCE
            and first_handle * dx > 0 and second_handle * dy > 0
            and abs(first_handle - QUARTER_CIRCLE_HANDLE * dx) <= PORT_TOLERANCE
            and abs(second_handle - QUARTER_CIRCLE_HANDLE * dy) <= PORT_TOLERANCE)


def orthogonal_route(commands):
    segments, primitives = [], []
    for index, (previous, current) in enumerate(zip(commands, commands[1:]), 1):
        start, end = previous[-2:], current[-2:]
        if current[0] == "C":
            points = (start, current[1:3], current[3:5], end)
            if not rounded_elbow(points):
                return [], [], f"Rendered cubic at command {index} is not a supported rounded orthogonal elbow"
            primitives.append(Primitive(index, points))
            continue
        primitives.append(Primitive(index, (start, end)))
        if start == end:
            continue
        if start[1] == end[1]:
            axis = 0
        elif start[0] == end[0]:
            axis = 1
        else:
            return [], [], f"Rendered path contains a non-orthogonal line at command {index}"
        low, high = sorted((start[axis], end[axis]))
        segments.append(Segment(index, axis, start[1 - axis], low, high))
    if not segments and all(len(item.points) == 2 for item in primitives):
        return [], [], "Rendered path has no positive-length segments"
    return segments, primitives, None


def same_port(first, second):
    return (first["owner_id"] == second["owner_id"] and first["port_id"] == second["port_id"]
            and matches_point(first["point"], second["point"]))


def compare_pair(edge_ids, attachments, segments, routes):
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
            if ("target" in shared and left.command_index == routes[first][-1].command_index
                    and right.command_index == routes[second][-1].command_index):
                kind = "shared_target_approach"
            elif "source" in shared and left.command_index == right.command_index == 1:
                kind = "shared_source_departure"
        track_min = min(left.track, right.track)
        bounds = ([low, track_min, length, distance] if left.axis == 0
                  else [track_min, low, distance, length])
        overlaps.append({
            "edge_ids": list(edge_ids), "segment_indices": [left.index, right.index],
            "command_indices": [left.command_index, right.command_index],
            "kind": kind, "axis": "xy"[left.axis], "interval": [low, high],
            "track_coordinates": [left.track, right.track], "bounds": bounds,
            "projected_length": length, "centreline_distance": distance,
            "stroke_widths": [a["stroke_width"], b["stroke_width"]],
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


def route_frames(edge, owners, containers):
    return (enclosing_frames(edge["source"], owners, containers)
            | enclosing_frames(edge["target"], owners, containers))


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


def enclosing_frame_boxes(svg, edge, owners, containers, groups):
    for frame_id in sorted(route_frames(edge, owners, containers)):
        group = groups[frame_id]
        bounds = owner_box(frame_id, containers[frame_id], group)
        rect = group.find(SVG + "rect")
        context = f"Frame {frame_id!r}"
        stroke = frame_stroke_width(svg, group, rect, context)
        if stroke <= 0:
            continue
        if "rx" in rect.attrib or "ry" in rect.attrib:
            raise InspectionError(f"{context} has an unsupported rounded SVG rectangle")
        yield Frame(frame_id, bounds, stroke)


def measure_frame_clearances(attachments, segments, frames, frame_targets):
    clearances = []
    for edge_id, boxes in frames.items():
        edge_width = attachments[edge_id]["stroke_width"]
        for frame in boxes:
            x, y, width, height = frame.bounds
            targeted = (edge_id, frame.id) in frame_targets
            for segment in segments[edge_id]:
                if segment.axis == 0:
                    sides, frame_low, frame_high = (("north", y), ("south", y + height)), x, x + width
                else:
                    sides, frame_low, frame_high = (("west", x), ("east", x + width)), y, y + height
                side, track = min(sides, key=lambda item: abs(item[1] - segment.track))
                distance = abs(track - segment.track)
                low, high = max(frame_low, segment.low), min(frame_high, segment.high)
                if high <= low or (not targeted and distance > FRAME_SEARCH_RADIUS):
                    continue
                length, track_min = high - low, min(track, segment.track)
                bounds = ([low, track_min, length, distance] if segment.axis == 0
                          else [track_min, low, distance, length])
                clearances.append({
                    "edge_id": edge_id, "frame_id": frame.id, "side": side, "segment_index": segment.index,
                    "command_index": segment.command_index, "axis": "xy"[segment.axis],
                    "track_coordinates": [segment.track, track], "centreline_distance": distance,
                    "ink_gap": distance - edge_width / 2 - frame.stroke_width / 2,
                    "projected_length": length, "interval": [low, high], "bounds": bounds,
                    "edge_stroke_width": edge_width, "frame_stroke_width": frame.stroke_width,
                })
    return clearances


def bend_clearance(curve, others, first_width, second_width):
    other, parameters, points = nearest_approach(curve, others)
    distance = distance_between(*points)
    return other, {"parameters": parameters, "points": points, "centreline_distance": distance,
                   "stroke_widths": [first_width, second_width],
                   "ink_gap": distance - first_width / 2 - second_width / 2}


def measure_rounded_bends(incoming_ids, attachments, routes, frames):
    bends = []
    for edge_id in incoming_ids:
        edge_width = attachments[edge_id]["stroke_width"]
        for curve in routes[edge_id]:
            if len(curve.points) == 2:
                continue
            incident, borders = [], []
            index = curve.command_index
            try:
                for peer in incoming_ids:
                    if peer == edge_id or not routes[peer]:
                        continue
                    other, reading = bend_clearance(curve, routes[peer], edge_width, attachments[peer]["stroke_width"])
                    incident.append({"edge_ids": [edge_id, peer], "command_indices": [index, other.command_index],
                                     **reading})
                for frame in frames[edge_id]:
                    for side, points in frame.sides():
                        _, reading = bend_clearance(curve, (Primitive(0, points),), edge_width, frame.stroke_width)
                        borders.append({"edge_id": edge_id, "command_index": index, "frame_id": frame.id,
                                        "side": side, "frame_stroke_width": frame.stroke_width, **reading})
            except ValueError as error:
                raise InspectionError(f"Edge {edge_id!r}, rounded command {index}: {error}") from error
            bends.append({"edge_id": edge_id, "command_index": index, "segment_index": index - 1,
                          "start": curve.points[0], "control_points": curve.points[1:3], "end": curve.points[3],
                          "closest_incoming": incident, "closest_frame_sides": borders})
    return bends


def inspect_diagram(svg_path, geometry_path, target_id, *, frame_targets=()):
    """Report named endpoints and overlapping runs in original SVG world coordinates.

    Sustained measurements use the straight parts of square or rounded
    orthogonal routes, with departure-port neighbours reported separately.
    Local bend distances use Bézier witnesses and stroke half-widths. These
    distances describe the path strokes without arrowheads or join extensions.
    Frame clearances cover visible parallel sides of the incoming endpoints'
    enclosing containers within 12 points of the route centreline, or at any
    distance for named (edge ID, frame ID) pairs in frame_targets. Each named
    frame must be an ancestor of one of the incoming edge's endpoint owners.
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
    attachments, segments, routes, unsupported_routes = {}, {}, {}, {}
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
        if "clearance" in edge:
            attachments[edge_id]["clearance"] = edge["clearance"]
        segments[edge_id], routes[edge_id], unsupported = orthogonal_route(commands)
        if unsupported:
            unsupported_routes[edge_id] = unsupported

    frame_targets = set(frame_targets)
    for edge_id, frame_id in sorted(frame_targets):
        if edge_id not in incoming_ids:
            raise InspectionError(f"Edge {edge_id!r} does not arrive at {target_id!r}")
        if frame_id not in containers:
            raise InspectionError(f"Unknown container ID {frame_id!r}")
        if frame_id not in route_frames(edges[edge_id], owners, containers):
            raise InspectionError(f"Frame {frame_id!r} does not enclose an endpoint owner of edge {edge_id!r}")

    overlaps, neighbour_overlaps, shared_endpoints = [], [], []
    for edge_ids in combinations(incoming_ids, 2):
        intervals, endpoints = compare_pair(edge_ids, attachments, segments, routes)
        overlaps.extend(intervals)
        shared_endpoints.extend(endpoints)
    for edge_ids in product(incoming_ids, neighbour_ids):
        intervals, endpoints = compare_pair(sorted(edge_ids), attachments, segments, routes)
        neighbour_overlaps.extend(intervals)
        shared_endpoints.extend(endpoints)

    guides = sum(span.get("line") == "guide" for span in spans.values())
    frames = {edge_id: tuple(enclosing_frame_boxes(svg, edges[edge_id], owners, containers, groups))
              for edge_id in incoming_ids if routes[edge_id]}
    frame_clearances = measure_frame_clearances(attachments, segments, frames, frame_targets)
    bends = measure_rounded_bends(incoming_ids, attachments, routes, frames)
    rounded = {"curve_distance_max_error": DISTANCE_MAX_ERROR, "rounded_bends": bends} if bends else {}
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
        "unsupported_routes": unsupported_routes, **rounded,
        **({"unbounded_frame_targets": sorted(frame_targets)} if frame_targets else {}),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("svg", type=Path)
    parser.add_argument("geometry", type=Path)
    parser.add_argument("target_id")
    parser.add_argument("--frame", nargs=2, action="append", type=str, default=[], metavar=("EDGE_ID", "FRAME_ID"),
                        help="search all distances for an incoming edge and an ancestor frame of either endpoint owner")
    args = parser.parse_args()
    try:
        report = inspect_diagram(args.svg, args.geometry, args.target_id, frame_targets=map(tuple, args.frame))
    except InspectionError as error:
        parser.error(str(error))
    print(json.dumps(report, indent=2, ensure_ascii=False, allow_nan=False))


if __name__ == "__main__":
    main()
