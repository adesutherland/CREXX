#!/usr/bin/env python3
"""Verify fitted ports and drawn connector approaches against the fixture coordinates."""

import argparse
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

from check_connectors import parse_json_path, parse_svg_path, read_geometry, segment_enters, segments
from check_geometry import CLEARANCE, SVG_NS, TOLERANCE, CheckError, equal_number, equal_point, require


PORTS = {
    "outer": {"west<&": ("west", 0), "top": ("north", 0.25),
              "exit": ("east", 0.55), "bottom": ("south", 1)},
    "inner": {"ceiling": ("north", 0.75), "slot": ("east", 0.5), "back": ("west", 0.75)},
}
EDGES = {
    "left-to-frame": ("left", "east", "outer", "west<&"),
    "north-to-frame": ("north", "east", "outer", "top"),
    "frame-to-right": ("outer", "exit", "right", "west"),
    "frame-to-south": ("outer", "bottom", "south", "west"),
    "descendant-frame": ("outer", "top", "inner", "ceiling"),
    "child-to-frame": ("leaf", "east", "inner", "slot"),
    "frame-to-child": ("inner", "back", "leaf", "west"),
    "flat": ("left", "east", "right", "west"),
}
ENCLOSING = {"descendant-frame": "outer", "child-to-frame": "inner", "frame-to-child": "inner"}
NORMALS = {"west": (-1, 0), "east": (1, 0), "north": (0, -1), "south": (0, 1)}


def port_point(rectangle, side, fraction):
    x, y, width, height = rectangle
    return {
        "west": (x, y + height * fraction), "east": (x + width, y + height * fraction),
        "north": (x + width * fraction, y), "south": (x + width * fraction, y + height),
    }[side]


def check_terminal(owner, port, start, neighbor, interior, rectangles, context):
    is_frame = owner in PORTS
    side, fraction = PORTS[owner][port] if is_frame else (port, 0.5)
    equal_point(list(start), port_point(rectangles[owner], side, fraction), context + " named port")
    dx, dy = neighbor[0] - start[0], neighbor[1] - start[1]
    nx, ny = NORMALS[side]
    if owner == interior:
        nx, ny = -nx, -ny
    equal_number(dx * ny - dy * nx, 0, context + " normal approach")
    run = dx * nx + dy * ny
    require(run > TOLERANCE and (not is_frame or run >= CLEARANCE - TOLERANCE),
            context + " approach direction and length")


def check_edges(data, svg, rectangles, style, context):
    edges = {edge["id"]: edge for edge in data["edges"]}
    paths = {path.get("data-id"): path for path in svg.iter(SVG_NS + "path") if path.get("data-id")}
    require(set(edges) == set(paths) == set(EDGES) and len(edges) == len(data["edges"]),
            context + " complete edge IDs")
    curved_frame_edge = False
    for key, (source, source_port, target, target_port) in EDGES.items():
        edge = edges[key]
        label = f"{context} {key}"
        require((edge["source"], edge["source_port"], edge["target"], edge["target_port"])
                == (source, source_port, target, target_port), label + " endpoint IDs")
        commands = parse_json_path(edge["path"], label)
        require(commands == parse_svg_path(paths[key], label), label + " same SVG and JSON paths")
        drawn = list(segments(commands))
        spine = [tuple(point) for point in edge["points"]]
        require(style != "square" or drawn == list(zip(spine, spine[1:])), label + " square path")
        interior = ENCLOSING.get(key)
        for parts in ([tuple(pair) for pair in zip(spine, spine[1:])], drawn):
            first, last = parts[0], parts[-1]
            require(len(first) == len(last) == 2, label + " straight terminal segments")
            check_terminal(source, source_port, *first, interior, rectangles, label + " source")
            check_terminal(target, target_port, *reversed(last), interior, rectangles, label + " target")
            blocked_frames = ["outer"] if interior is None else ["inner"] if interior == "outer" else []
            obstacles = {name: rect for name, rect in rectangles.items()
                         if name not in PORTS or name in blocked_frames}
            for index, controls in enumerate(parts):
                if interior:
                    x, y, w, h = rectangles[interior]
                    require(all(x - TOLERANCE <= px <= x + w + TOLERANCE
                                and y - TOLERANCE <= py <= y + h + TOLERANCE for px, py in controls),
                            label + " remains inside enclosing frame")
                for owner, rectangle in obstacles.items():
                    terminal = ((index == 0 and owner == source)
                                or (index == len(parts) - 1 and owner == target))
                    require(not segment_enters(controls, rectangle, 0 if terminal else CLEARANCE),
                            f"{label} segment {index + 1} clears {owner}")
        curved_frame_edge |= key != "flat" and any(command[0] == "C" for command in commands)
    if style != "square":
        require(curved_frame_edge, context + " a frame connector has a curved segment")


def check_result(directory, suffix, style, dx, dy):
    stem = "frame-ports-" + suffix
    data = read_geometry(directory, stem)
    svg = ET.parse(directory / f"{stem}.svg").getroot()
    require(data["connector_style"] == style, stem + " requested connector style")
    rectangles = {
        "inner": (164 + dx, 104 + dy, 112, 116), "outer": (132 + dx, 52 + dy, 176, 200),
        "leaf": (200 + dx, 160 + dy, 40, 24), "left": (0, 24, 40, 24), "right": (450, 135, 40, 24),
        "north": (200, -100, 40, 24), "south": (365, 340, 40, 24),
    }
    objects = {item["id"]: item for item in data["containers"] + data["nodes"]}
    require(set(objects) == set(rectangles), stem + " fixture object IDs")
    for owner, rectangle in rectangles.items():
        for field, coordinate in zip(("x", "y", "width", "height"), rectangle):
            equal_number(objects[owner][field], coordinate, f"{stem} {owner} {field}")

    markers = {(marker.get("data-frame"), marker.get("data-port")): marker
               for marker in svg.iter(SVG_NS + "circle")}
    require(set(markers) == {(owner, port) for owner, ports in PORTS.items() for port in ports},
            stem + " drawn frame port IDs")
    for owner, ports in PORTS.items():
        measured = objects[owner]["ports"]
        require(set(measured) == set(ports), f"{stem} {owner} declared port IDs")
        for port, (side, fraction) in ports.items():
            value = measured[port]
            label = f"{stem} {owner} {port}"
            require(value["side"] == side, label + " side")
            equal_number(value["fraction"], fraction, label + " fraction")
            expected = port_point(rectangles[owner], side, fraction)
            equal_point(value["point"], expected, label + " fitted port point")
            marker = markers[(owner, port)]
            equal_point([float(marker.get("cx")), float(marker.get("cy"))], expected, label + " drawn port")
            require(marker.find(SVG_NS + "title").text == port, label + " marker title")
    check_edges(data, svg, rectangles, style, stem)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixtures", type=Path)
    args = parser.parse_args()
    try:
        for variant in ("square", "rounded", "flowing"):
            check_result(args.fixtures, variant, variant, 0, 0)
        check_result(args.fixtures, "moved", "flowing", 24, 44)
    except (CheckError, KeyError, TypeError, ValueError, OSError, ET.ParseError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        sys.exit(1)
    print("RXDIAGRAM_FRAME_PORT_GEOMETRY_OK")
