#!/usr/bin/env python3
"""Verify named leaf attachment geometry, endpoint directions and drawn routes."""

import argparse
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

from check_connectors import parse_json_path, parse_svg_path, read_geometry, segment_enters, segments
from check_frame_ports import NORMALS, port_point
from check_geometry import CLEARANCE, SVG_NS, TOLERANCE, CheckError, equal_number, equal_point, require


RECTANGLES = {"hub": (140, 140, 80, 48), "north": (140, 0, 40, 20),
              "south": (180, 310, 44, 24), "west": (0, 150, 40, 32), "east": (320, 196, 50, 30)}
DEFAULT_PORTS = {"west": ("west", 0.5), "east": ("east", 0.5)}
PORTS = {"hub": {"intake": ("north", 0.375), "drop": ("south", 0.75),
                 "left<&": ("west", 0.75), "arrival": ("east", 0)},
         "north": {"outlet": ("south", 0.25)}, "south": {"intake": ("north", 0.75)}}
EDGES = {"north-to-hub": ("north", "outlet", "hub", "intake"),
         "hub-to-south": ("hub", "drop", "south", "intake"),
         "hub-to-west": ("hub", "left<&", "west", "east"),
         "east-to-hub": ("east", "west", "hub", "arrival")}


def check_terminal(terminal, rectangle, port, context):
    require(len(terminal) == 2, context + " straight terminal segment")
    tip, neighbor = terminal
    side, fraction = port
    equal_point(list(tip), port_point(rectangle, side, fraction), context + " named port")
    dx, dy = neighbor[0] - tip[0], neighbor[1] - tip[1]
    nx, ny = NORMALS[side]
    equal_number(dx * ny - dy * nx, 0, context + " axial approach")
    require(dx * nx + dy * ny > TOLERANCE, context + " outward approach")


def check_result(directory, style):
    stem = "node-ports-" + style
    data = read_geometry(directory, stem)
    require(data["connector_style"] == style, stem + " connector style")
    svg = ET.parse(directory / f"{stem}.svg").getroot()
    rectangles = dict(RECTANGLES)
    ports = {key: {**DEFAULT_PORTS, **PORTS.get(key, {})} for key in rectangles}
    if style != "square":
        ports["hub"]["later"] = ("south", 1)
    if style == "flowing":
        rectangles["hub"] = (160, 158, 80, 48)
    nodes = {node["id"]: node for node in data["nodes"]}
    require(set(nodes) == set(rectangles) and len(nodes) == len(data["nodes"]), stem + " node IDs")
    for key, rectangle in rectangles.items():
        node = nodes[key]
        for field, coordinate in zip(("x", "y", "width", "height"), rectangle):
            equal_number(node[field], coordinate, f"{stem} {key} {field}")
        require(set(node["ports"]) == set(ports[key]), f"{stem} {key} port names")
        for name, (side, fraction) in ports[key].items():
            equal_point(node["ports"][name], port_point(rectangle, side, fraction), f"{stem} {key} {name}")

    edges = {edge["id"]: edge for edge in data["edges"]}
    paths = {path.get("data-id"): path for path in svg.iter(SVG_NS + "path") if path.get("data-id")}
    require(set(edges) == set(paths) == set(EDGES) and len(edges) == len(data["edges"]), stem + " edge IDs")
    has_curve = False
    for key, (source, source_port, target, target_port) in EDGES.items():
        edge = edges[key]
        context = f"{stem} {key}"
        require((edge["source"], edge["source_port"], edge["target"], edge["target_port"])
                == EDGES[key], context + " endpoint IDs")
        commands = parse_json_path(edge["path"], context)
        require(commands == parse_svg_path(paths[key], context), context + " SVG path matches geometry")
        drawn = list(segments(commands))
        points = [tuple(point) for point in edge["points"]]
        spine = list(zip(points, points[1:]))
        require(style != "square" or drawn == spine, context + " square route")
        has_curve |= any(command[0] == "C" for command in commands)
        for route in (spine, drawn):
            check_terminal(route[0], rectangles[source], ports[source][source_port], context + " source")
            check_terminal(tuple(reversed(route[-1])), rectangles[target], ports[target][target_port],
                           context + " target")
            for index, controls in enumerate(route):
                for owner, rectangle in rectangles.items():
                    terminal = (index == 0 and owner == source) or (index == len(route) - 1 and owner == target)
                    require(not segment_enters(controls, rectangle, 0 if terminal else CLEARANCE),
                            f"{context} segment {index + 1} clears {owner}")
    require(style == "square" or has_curve, stem + " routed bend draws a curve")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixtures", type=Path)
    args = parser.parse_args()
    try:
        for style in ("square", "rounded", "flowing"):
            check_result(args.fixtures, style)
    except (CheckError, KeyError, TypeError, ValueError, OSError, ET.ParseError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        sys.exit(1)
    print("RXDIAGRAM_NODE_PORT_GEOMETRY_OK")
