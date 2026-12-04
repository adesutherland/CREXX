#!/usr/bin/env python3
"""Check the actual SVG/JSON connector paths before and after a node move."""

import argparse
import json
import math
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

from check_geometry import (CLEARANCE, SVG_NS, TOLERANCE, CheckError,
                            enters_rectangle, equal_number, require, scalar)
from check_positioning import coordinates, inspect, moved_only


STYLES = ("square", "rounded", "flowing")
NODES = {key: (label, 112.0, 48.0) for key, label in (
    ("client", "Client"), ("api", "API"), ("worker", "Worker"),
    ("cache", "Cache"), ("db", "Database"), ("audit", "Audit"),
)}
EDGES = {f"{source}-{target}": (source, "east", target, "west") for source, target in (
    ("client", "api"), ("api", "worker"), ("api", "cache"),
    ("worker", "db"), ("worker", "audit"), ("cache", "db"),
)}
OPERANDS = {"M": 2, "L": 2, "C": 6}
SVG_TOKEN = re.compile(r"[MLC]|[-+]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][-+]?\d+)?")


def read_geometry(directory, stem):
    return json.loads((directory / f"{stem}.json").read_text(encoding="utf-8"))


def parse_svg_path(path, context):
    raw = path.attrib["d"]
    tokens = SVG_TOKEN.findall(raw)
    require(SVG_TOKEN.sub("", raw).strip(" ,\t\r\n") == "", f"{context}: SVG path syntax")
    commands = []
    offset = 0
    while offset < len(tokens):
        command = tokens[offset]
        count = OPERANDS.get(command)
        require(count is not None and offset + count < len(tokens),
                f"{context}: incomplete or unsupported SVG path command")
        operands = tokens[offset + 1:offset + 1 + count]
        commands.append((command, *(float(value) for value in operands)))
        offset += count + 1
    return commands


def parse_json_path(raw, context):
    require(isinstance(raw, list) and len(raw) >= 2, f"{context}: path requires a move and a segment")
    commands = []
    for index, entry in enumerate(raw):
        require(isinstance(entry, list) and entry and isinstance(entry[0], str),
                f"{context}: path command array")
        name = entry[0]
        allowed = {"M"} if index == 0 else {"L", "C"}
        require(name in allowed and len(entry) == 1 + OPERANDS[name],
                f"{context}: absolute path command and arity")
        commands.append((name, *(scalar(value, context) for value in entry[1:])))
    return commands


def segments(commands):
    start = commands[0][1:]
    for _, *values in commands[1:]:
        controls = (start, *zip(values[::2], values[1::2]))
        yield controls
        start = controls[-1]


def bezier(values, t):
    """Evaluate one cubic axis in Bernstein form."""
    a, b, c, d = values
    u = 1 - t
    return math.fsum((u**3 * a, 3 * u**2 * t * b, 3 * u * t**2 * c, t**3 * d))


def extrema(values):
    """Return the interior roots of the cubic's quadratic derivative."""
    a, b, c, d = values
    first, second, third = b - a, c - b, d - c
    quadratic = first - 2 * second + third
    linear = 2 * (second - first)
    if quadratic == 0:
        roots = () if linear == 0 else (-first / linear,)
    else:
        discriminant = linear * linear - 4 * quadratic * first
        if discriminant < 0:
            return []
        numerator = -0.5 * (linear + math.copysign(math.sqrt(discriminant), linear))
        roots = (0.0,) if numerator == 0 else (numerator / quadratic, first / numerator)
    return sorted({root for root in roots if 0 < root < 1})


def boundary_parameters(values, levels):
    """Find boundary crossings on the monotone intervals between extrema."""
    cuts = [0.0, *extrema(values), 1.0]
    crossings = []
    for start, end in zip(cuts, cuts[1:]):
        first, last = bezier(values, start), bezier(values, end)
        increasing = first < last
        for level in levels:
            if not min(first, last) < level < max(first, last):
                continue
            low, high = start, end
            for _ in range(52):
                middle = (low + high) / 2
                if (bezier(values, middle) < level) == increasing:
                    low = middle
                else:
                    high = middle
            crossings.append((low + high) / 2)
    return cuts + crossings


def segment_enters(controls, rectangle, padding):
    if len(controls) == 2:
        return enters_rectangle(*controls, rectangle, padding)
    x, y, width, height = rectangle
    left, right = x - padding + TOLERANCE, x + width + padding - TOLERANCE
    top, bottom = y - padding + TOLERANCE, y + height + padding - TOLERANCE
    xs, ys = zip(*controls)
    cuts = sorted(set(boundary_parameters(xs, (left, right))
                      + boundary_parameters(ys, (top, bottom))))
    # Between consecutive crossings, membership in the open box is constant.
    for start, end in zip(cuts, cuts[1:]):
        middle = (start + end) / 2
        if left < bezier(xs, middle) < right and top < bezier(ys, middle) < bottom:
            return True
    return False


def check_path(commands, edge, rectangles, bounds, context):
    spine = [tuple(point) for point in edge["points"]]
    drawn = list(segments(commands))
    require(drawn[0][0] == spine[0] and drawn[-1][-1] == spine[-1],
            f"{context}: drawn endpoints match named ports")
    for terminal, endpoint, side in ((drawn[0], spine[0], edge["source_port"]),
                                     (drawn[-1], spine[-1], edge["target_port"])):
        require(len(terminal) == 2, f"{context}: straight segment at the port")
        adjacent = terminal[1] if terminal[0] == endpoint else terminal[0]
        equal_number(adjacent[1], endpoint[1], f"{context}: horizontal port direction")
        direction = 1 if side == "east" else -1
        require(direction * (adjacent[0] - endpoint[0]) > TOLERANCE,
                f"{context}: outward port direction")

    for index, controls in enumerate(drawn):
        dx, dy = (end - start for start, end in zip(controls[0], controls[-1]))
        require(math.hypot(dx, dy) > TOLERANCE,
                f"{context}: nonzero drawn segment")
        if len(controls) == 2:
            require(min(abs(dx), abs(dy)) <= TOLERANCE, f"{context}: orthogonal line command")
        for axis, values in enumerate(zip(*controls)):
            endpoints = (values[0], values[-1])
            extremes = endpoints if len(controls) == 2 else (
                *endpoints, *(bezier(values, t) for t in extrema(values)))
            require(min(extremes) >= bounds[axis] - TOLERANCE
                    and max(extremes) <= bounds[axis] + bounds[axis + 2] + TOLERANCE,
                    f"{context}: entire segment inside exported bounds")
        for node_id, rectangle in rectangles.items():
            exit_segment = index == 0 and node_id == edge["source"]
            entry_segment = index == len(drawn) - 1 and node_id == edge["target"]
            padding = 0 if exit_segment or entry_segment else CLEARANCE
            require(not segment_enters(controls, rectangle, padding),
                    f"{context}: drawn segment {index + 1} violates clearance at {node_id}")

    for first, second in zip(drawn, drawn[1:]):
        if len(first) == len(second) == 2:
            continue
        x, y = (end - start for start, end in zip(first[-2], first[-1]))
        dx, dy = (end - start for start, end in zip(second[0], second[1]))
        scale = math.hypot(x, y) * math.hypot(dx, dy)
        require(x * dx + y * dy > 0 and abs(x * dy - y * dx) <= TOLERANCE * scale,
                f"{context}: forward tangent at a cubic join")

    if all(point[1] == spine[0][1] for point in spine):
        require(all(len(part) == 2 and part[-1][1] == spine[0][1] for part in drawn),
                f"{context}: a straight route remains straight")


def has_off_spine_curve(commands, points):
    for controls in segments(commands):
        if len(controls) != 4:
            continue
        xs, ys = zip(*controls)
        for t in (0.25, 0.5, 0.75):
            x, y = bezier(xs, t), bezier(ys, t)
            if not any(min(start[0], end[0]) - TOLERANCE <= x <= max(start[0], end[0]) + TOLERANCE
                       and min(start[1], end[1]) - TOLERANCE <= y <= max(start[1], end[1]) + TOLERANCE
                       for start, end in zip(points, points[1:])):
                return True
    return False


def inspect_style(directory, phase, style, square):
    stem = f"connectors-{style}-{phase}"
    geometry = square if style == "square" else read_geometry(directory, stem)
    require(geometry["connector_style"] == style, f"{stem}: requested style metadata")
    for key in ("version", "units", "orientation", "nodes"):
        require(geometry[key] == square[key], f"{stem}: consistent {key}")
    for key, value in square["layout"].items():
        if key != "metrics":
            require(geometry["layout"][key] == value, f"{stem}: consistent layout {key}")
    edge_map = {edge["id"]: edge for edge in geometry["edges"]}
    require(len(geometry["edges"]) == len(EDGES) and set(edge_map) == set(EDGES),
            f"{stem}: exact connection identities")
    for edge in square["edges"]:
        for key, value in edge.items():
            if key != "path":
                require(edge_map[edge["id"]][key] == value, f"{stem}: unchanged edge {edge['id']} {key}")
    bounds = geometry["bounds"]
    require(len(bounds) == 4, f"{stem}: bounds dimensions")
    bounds = [scalar(value, f"{stem}: bounds") for value in bounds]
    metrics = geometry["layout"]["metrics"]
    equal_number(metrics["bounds_area"], bounds[2] * bounds[3], f"{stem}: bounds area")
    for key, value in square["layout"]["metrics"].items():
        if key != "bounds_area":
            require(metrics[key] == value, f"{stem}: unchanged {key}")
    svg = ET.parse(directory / f"{stem}.svg").getroot()
    require(svg.tag == SVG_NS + "svg", f"{stem}: SVG root/namespace")
    require([float(value) for value in svg.attrib["viewBox"].split()] == bounds,
            f"{stem}: matching SVG and JSON bounds")
    svg_paths = [path for path in svg.iter(SVG_NS + "path") if "data-id" in path.attrib]
    paths = {path.attrib["data-id"]: path for path in svg_paths}
    require(len(svg_paths) == len(EDGES) and set(paths) == set(EDGES), f"{stem}: SVG edge identities")
    rectangles = {node["id"]: tuple(node[key] for key in ("x", "y", "width", "height"))
                  for node in geometry["nodes"]}
    groups = [group for group in svg.iter(SVG_NS + "g") if "data-id" in group.attrib]
    require(len(groups) == len(NODES) and {group.attrib["data-id"] for group in groups} == set(NODES),
            f"{stem}: SVG node identities")
    for group in groups:
        node_id = group.attrib["data-id"]
        boxes = list(group.iter(SVG_NS + "rect"))
        require(len(boxes) == 1, f"{stem}: SVG rectangle for {node_id}")
        box = tuple(float(boxes[0].attrib[key]) for key in ("x", "y", "width", "height"))
        require(box == rectangles[node_id], f"{stem}: SVG and JSON positions agree for {node_id}")
    drawn = {}
    curved = set()
    for edge_id, edge in edge_map.items():
        context = f"{stem} {edge_id}"
        commands = parse_json_path(edge["path"], context)
        require(parse_svg_path(paths[edge_id], context) == commands, f"{context}: SVG matches JSON commands")
        require(paths[edge_id].attrib.get("marker-end", "").startswith("url(#"), f"{context}: directed arrow")
        check_path(commands, edge, rectangles, bounds, context)
        points = edge["points"]
        if style == "square":
            require(commands == [("M" if i == 0 else "L", *point) for i, point in enumerate(points)],
                    f"{context}: square style draws the routing waypoints")
        elif has_off_spine_curve(commands, points):
            curved.add(edge_id)
        drawn[edge_id] = commands
    return drawn, curved


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output_directory", type=Path)
    directory = parser.parse_args().output_directory
    original = read_geometry(directory, "compare-dot")
    previous = coordinates(read_geometry(directory, "edited-reflow"))
    before = inspect(directory, "connectors-square-before", NODES, EDGES,
                     "dot", 1, seed=17, previous=previous)
    after = inspect(directory, "connectors-square-after", NODES, EDGES,
                    "reroute", 7, seed=1, use_previous=True, previous="self")
    require(before["nodes"] == original["nodes"] and before["edges"] == original["edges"],
            "the connector comparison starts with the original dot geometry")

    positions = coordinates(before)
    moved_x = positions["worker"][0] + NODES["worker"][1] + 20
    moved_y = positions["worker"][1] + NODES["worker"][2] / 2 - 40
    moved_only(before, after, "audit", moved_x - positions["audit"][0],
               moved_y - positions["audit"][1], "obstruction edit", pinned_ids={"worker"})
    require(after["layout"]["revision"] == before["layout"]["revision"] + 2,
            "only the pin and move advance the model revision")
    obstacle = (moved_x, moved_y, *NODES["audit"][1:])
    obstructed = "worker-db"
    paths_before = {}
    for phase, square in (("before", before), ("after", after)):
        paths = {}
        evidence = {}
        for style in STYLES:
            paths[style], evidence[style] = inspect_style(directory, phase, style, square)
        require(evidence["rounded"] and evidence["flowing"], f"{phase}: both styles draw real curves")
        require(any(paths["rounded"][edge] != paths["flowing"][edge]
                    for edge in evidence["rounded"] & evidence["flowing"]),
                f"{phase}: rounded and flowing differ on a common bent route")
        if phase == "before":
            for style in STYLES:
                paths_before[style] = paths[style][obstructed]
                require(any(segment_enters(controls, obstacle, 0) for controls in segments(paths_before[style])),
                        f"{style}: the old Worker–Database path enters the moved Audit box")
        else:
            for style in STYLES:
                route = paths[style][obstructed]
                require(route != paths_before[style], f"{style}: Worker–Database path changes after the move")
                require(not any(segment_enters(controls, obstacle, CLEARANCE) for controls in segments(route)),
                        f"{style}: the new Worker–Database path clears the moved Audit box")
                if style != "square":
                    require(len(route) > 2 and route[1] == paths["square"][obstructed][1]
                            and route[2][0] == "L" and route[2][1] == route[1][1],
                            f"{style}: the tight turn out of Worker remains square")
                    require(obstructed in evidence[style],
                            f"{style}: the safe Worker–Database bend still curves after the move")
    print("RXDIAGRAM_CONNECTORS_OK")


if __name__ == "__main__":
    try:
        main()
    except (CheckError, KeyError, TypeError, ValueError, OSError, ET.ParseError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        sys.exit(1)
