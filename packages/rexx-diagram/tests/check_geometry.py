#!/usr/bin/env python3
"""Check maintained inputs against exported geometry and parsed SVG.

No Graphviz coordinates are prescribed: the oracle checks identities, supplied
sizes, named ports, orthogonality and obstacle clearance in the public frame.
"""

import argparse
import json
import math
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


TOLERANCE = 1e-6
CLEARANCE = 8.0
SVG_NS = "{http://www.w3.org/2000/svg}"
SOURCE_ID = 'source<&"\\'
EDGE_ID = 'edge<&"\\'
SOURCE_LABEL = 'Alpha <& "quoted" \\ café 中'


class CheckError(Exception):
    pass


def require(condition, message):
    if not condition:
        raise CheckError(message)


def scalar(value, context):
    require(type(value) in (int, float) and math.isfinite(value),
            f"{context}: expected finite number")
    return float(value)


def point(value, context):
    require(isinstance(value, list) and len(value) == 2,
            f"{context}: expected two coordinates")
    return tuple(scalar(v, context) for v in value)


def equal_number(actual, expected, context):
    require(abs(scalar(actual, context) - expected) <= TOLERANCE,
            f"{context}: {actual!r} differs from {expected!r}")


def equal_point(actual, expected, context):
    actual = point(actual, context)
    for coordinate, wanted in zip(actual, expected):
        equal_number(coordinate, wanted, context)


def enters_rectangle(start, end, rectangle, padding):
    """Clip a segment against the rectangle interior, with point tolerance.

    This works in both axes rather than depending on a particular route bend
    pattern. Touching the padded boundary is permitted by the contract.
    """
    x, y, width, height = rectangle
    low = (x - padding + TOLERANCE, y - padding + TOLERANCE)
    high = (x + width + padding - TOLERANCE,
            y + height + padding - TOLERANCE)
    interval_low, interval_high = 0.0, 1.0
    for axis in range(2):
        if low[axis] >= high[axis]:
            return False
        delta = end[axis] - start[axis]
        if abs(delta) <= TOLERANCE:
            if not low[axis] < start[axis] < high[axis]:
                return False
            continue
        first = (low[axis] - start[axis]) / delta
        second = (high[axis] - start[axis]) / delta
        interval_low = max(interval_low, min(first, second))
        interval_high = min(interval_high, max(first, second))
        if interval_low >= interval_high:
            return False
    return interval_low < interval_high


def svg_points(path, context):
    """Read the initial renderer's absolute move/line path geometry."""
    text = path.attrib.get("d", "")
    pattern = r"[ML]|[-+]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][-+]?\d+)?"
    tokens = re.findall(pattern, text)
    require(re.sub(pattern, "", text).strip(" ,\t\r\n") == "",
            f"{context}: unexpected SVG path syntax")
    require(len(tokens) >= 6 and len(tokens) % 3 == 0,
            f"{context}: incomplete SVG polyline")
    points = []
    for offset in range(0, len(tokens), 3):
        require(tokens[offset] == ("M" if offset == 0 else "L"),
                f"{context}: expected move then line commands")
        points.append((float(tokens[offset + 1]), float(tokens[offset + 2])))
    return points


def check_artifacts(directory, stem, expected_nodes, expected_edges, *, long=False, frame_ids=()):
    context = stem
    geometry = json.loads((directory / f"{stem}.json").read_text(encoding="utf-8"))
    svg_bytes = (directory / f"{stem}.svg").read_bytes()
    svg = ET.fromstring(svg_bytes)
    require(geometry.get("version") == 1 and geometry.get("units") == "pt"
            and geometry.get("orientation") == "x-right-y-down",
            f"{context}: geometry schema/frame")
    require(svg.tag == SVG_NS + "svg", f"{context}: SVG root/namespace")
    bounds = geometry["bounds"]
    require(isinstance(bounds, list) and len(bounds) == 4,
            f"{context}: four bounds coordinates")
    bounds = tuple(scalar(v, context + " bounds") for v in bounds)
    require(bounds[2] > 0 and bounds[3] > 0, f"{context}: positive bounds")
    view_box = [float(v) for v in svg.attrib["viewBox"].split()]
    require(len(view_box) == 4, f"{context}: SVG viewBox")
    for actual, wanted in zip(view_box, bounds):
        equal_number(actual, wanted, context + " viewBox matches geometry")

    def inside_bounds(p):
        return (bounds[0] - TOLERANCE <= p[0] <= bounds[0] + bounds[2] + TOLERANCE
                and bounds[1] - TOLERANCE <= p[1] <= bounds[1] + bounds[3] + TOLERANCE)

    nodes = geometry["nodes"]
    edges = geometry["edges"]
    require(len(nodes) == len(expected_nodes), f"{context}: exact node count")
    require(len(edges) == len(expected_edges), f"{context}: exact edge count")
    node_map = {node["id"]: node for node in nodes}
    edge_map = {edge["id"]: edge for edge in edges}
    require(set(node_map) == set(expected_nodes) and len(node_map) == len(nodes),
            f"{context}: stable unique node IDs")
    require(set(edge_map) == set(expected_edges) and len(edge_map) == len(edges),
            f"{context}: stable unique edge IDs")
    rectangles = {}
    for node_id, node in node_map.items():
        label, width, height = expected_nodes[node_id]
        require(node["label"] == label, f"{context}: complete label {node_id!r}")
        equal_number(node["width"], width, context + " supplied width")
        equal_number(node["height"], height, context + " supplied height")
        x = scalar(node["x"], context + " node x")
        y = scalar(node["y"], context + " node y")
        require(width > 0 and height > 0, f"{context}: positive box size")
        rectangles[node_id] = (x, y, width, height)
        require(inside_bounds((x, y)) and inside_bounds((x + width, y + height)),
                f"{context}: node {node_id!r} inside exported bounds")
        require(set(node["ports"]) == {"west", "east"}, f"{context}: standard named ports")
        equal_point(node["ports"]["west"], (x, y + height / 2), context + " west port")
        equal_point(node["ports"]["east"], (x + width, y + height / 2), context + " east port")
    rectangle_items = list(rectangles.items())
    for index, (node_id, (x, y, width, height)) in enumerate(rectangle_items):
        for other_id, (ox, oy, ow, oh) in rectangle_items[index + 1:]:
            overlap_x = min(x + width, ox + ow) - max(x, ox)
            overlap_y = min(y + height, oy + oh) - max(y, oy)
            require(overlap_x <= TOLERANCE or overlap_y <= TOLERANCE,
                    f"{context}: boxes overlap: {node_id!r}, {other_id!r}")

    for edge_id, edge in edge_map.items():
        source, source_port, target, target_port = expected_edges[edge_id]
        require((edge["source"], edge["source_port"], edge["target"], edge["target_port"])
                == (source, source_port, target, target_port),
                f"{context}: endpoint identities for {edge_id!r}")
        route = [point(p, context + " route point") for p in edge["points"]]
        require(len(route) >= 2, f"{context}: usable route for {edge_id!r}")
        equal_point(list(route[0]), node_map[source]["ports"][source_port], context + " source endpoint")
        equal_point(list(route[-1]), node_map[target]["ports"][target_port], context + " target endpoint")
        for endpoint, adjacent, side in ((route[0], route[1], source_port),
                                          (route[-1], route[-2], target_port)):
            equal_number(adjacent[1], endpoint[1], context + " horizontal terminal segment")
            direction = 1 if side == "east" else -1
            require(direction * (adjacent[0] - endpoint[0]) > TOLERANCE,
                    f"{context}: outward terminal half-plane for {edge_id!r}")
        for index, (start, end) in enumerate(zip(route, route[1:])):
            dx, dy = abs(end[0] - start[0]), abs(end[1] - start[1])
            require((dx <= TOLERANCE or dy <= TOLERANCE)
                    and max(dx, dy) > TOLERANCE,
                    f"{context}: nonzero orthogonal segment for {edge_id!r}")
            require(inside_bounds(start) and inside_bounds(end),
                    f"{context}: route inside exported bounds")
            for node_id, rectangle in rectangles.items():
                require(not enters_rectangle(start, end, rectangle, 0),
                        f"{context}: route {edge_id!r} enters node {node_id!r}")
                terminal_exception = ((node_id == source and index == 0)
                                      or (node_id == target and index == len(route) - 2))
                if not terminal_exception:
                    require(not enters_rectangle(start, end, rectangle, CLEARANCE),
                            f"{context}: route {edge_id!r} lacks clearance at {node_id!r}")

    xml_ids = [element.attrib["id"] for element in svg.iter() if "id" in element.attrib]
    require(len(xml_ids) == len(set(xml_ids)), f"{context}: unique generated SVG IDs")
    groups = [element for element in svg.iter(SVG_NS + "g") if "data-id" in element.attrib]
    frames = [group for group in groups if group.get("data-id") in frame_ids]
    require(len(frames) == len(frame_ids) and {g.get("data-id") for g in frames} == set(frame_ids),
            f"{context}: expected SVG containers")
    groups = [group for group in groups if group.get("data-id") not in frame_ids]
    paths = [element for element in svg.iter(SVG_NS + "path") if "data-id" in element.attrib]
    require(len(groups) == len(expected_nodes) and len(paths) == len(expected_edges),
            f"{context}: SVG object counts")
    groups_by_id = {element.attrib["data-id"]: element for element in groups}
    paths_by_id = {element.attrib["data-id"]: element for element in paths}
    require(set(groups_by_id) == set(expected_nodes) and set(paths_by_id) == set(expected_edges),
            f"{context}: escaped SVG application identities")
    for node_id, group in groups_by_id.items():
        texts = list(group.iter(SVG_NS + "text"))
        require(len(texts) == 1 and len(texts[0]) == 0,
                f"{context}: one literal text label per node")
        require("".join(texts[0].itertext()) == expected_nodes[node_id][0],
                f"{context}: parsed SVG preserves full label {node_id!r}")
        rects = list(group.iter(SVG_NS + "rect"))
        require(len(rects) == 1, f"{context}: one node rectangle")
        for name, wanted in zip(("x", "y", "width", "height"), rectangles[node_id]):
            equal_number(float(rects[0].attrib[name]), wanted, context + " SVG rectangle")
    for edge_id, path in paths_by_id.items():
        drawn = svg_points(path, context + " " + edge_id)
        exported = edge_map[edge_id]["points"]
        require(len(drawn) == len(exported), f"{context}: SVG/geometry route point count")
        for actual, wanted in zip(drawn, exported):
            equal_point(list(actual), wanted, context + " SVG route matches geometry")
        require(path.attrib.get("marker-end", "").startswith("url(#"),
                f"{context}: directed edge arrow")
    if long:
        require(len(svg_bytes) > 1048576, f"{context}: counted SVG exceeds one MiB")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output_directory", type=Path)
    directory = parser.parse_args().output_directory
    valid_nodes = {
        SOURCE_ID: (SOURCE_LABEL, 280.0, 48.0),
        "middle": ("Beta's label", 160.0, 48.0),
        "target": ("Gamma", 120.0, 48.0),
    }
    valid_edges = {
        EDGE_ID: (SOURCE_ID, "east", "middle", "west"),
        "middle-target": ("middle", "east", "target", "west"),
        "source-target": (SOURCE_ID, "east", "target", "west"),
    }
    check_artifacts(directory, "valid", valid_nodes, valid_edges)
    long_nodes = {f"long{i}": ("&" * 4096, 50000.0, 24.0) for i in range(1, 65)}
    check_artifacts(directory, "long", long_nodes, {}, long=True)
    if (directory / "diagram.json").exists():
        labels = {"client": "Client", "api": "API", "worker": "Worker",
                  "cache": "Cache", "db": "Database", "audit": "Audit"}
        example_nodes = {node_id: (label, 112.0, 48.0) for node_id, label in labels.items()}
        links = [("client", "api"), ("api", "worker"), ("api", "cache"),
                 ("worker", "db"), ("worker", "audit"), ("cache", "db")]
        example_edges = {f"{source}-{target}": (source, "east", target, "west")
                         for source, target in links}
        check_artifacts(directory, "diagram", example_nodes, example_edges)
    print("RXDIAGRAM_GEOMETRY_OK")


if __name__ == "__main__":
    try:
        main()
    except (CheckError, KeyError, TypeError, ValueError, OSError, ET.ParseError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        sys.exit(1)
