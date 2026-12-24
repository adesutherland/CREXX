#!/usr/bin/env python3
"""Verify actual render and geometry pairs for the public Service edit example."""

import argparse
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

from check_connectors import EDGES, NODES, read_geometry
from check_geometry import (CLEARANCE, SVG_NS, TOLERANCE, CheckError, check_artifacts, enters_rectangle,
                            equal_number, equal_point, require, svg_points)
from check_refinement import paths


FRAME_EDGES = {key: edge for key, edge in EDGES.items() if key != "api-worker"}
FRAME_EDGES["api-service"] = ("api", "east", "service", "request")


def index(items):
    return {item["id"]: item for item in items}


def objects(geometry):
    return index(geometry["containers"] + geometry["nodes"])


def stable_geometry(geometry):
    result = dict(geometry)
    result["layout"] = {key: value for key, value in geometry["layout"].items()
                        if key not in ("document_id", "revision")}
    return result


def check_delta(before, after, edits, stem):
    original, current = objects(before), objects(after)
    require(original.keys() == current.keys(), f"{stem}: matching model objects")
    for key, old in original.items():
        new = current[key]
        dx, dy = edits.get(key, (0, 0))
        for prop in ("id", "label", "parent", "width", "height", "pinned", "pin"):
            require(new.get(prop) == old.get(prop), f"{stem}: preserve {key} {prop}")
        equal_point([new["x"], new["y"]], (old["x"] + dx, old["y"] + dy), f"{stem}: exact movement for {key}")
        parent_dx, parent_dy = edits.get(old["parent"], (0, 0))
        equal_point(new["local"], (old["local"][0] + dx - parent_dx, old["local"][1] + dy - parent_dy),
                    f"{stem}: correct local offset for {key}")
    require(before["constraints"] == after["constraints"], f"{stem}: preserve constraints")
    require(before["layout"]["document_id"] == after["layout"]["document_id"], f"{stem}: edit the same document")
    require(after["layout"]["algorithm"] == "reroute", f"{stem}: no positioning run after the edits")


def check_metrics(geometry, stem):
    length = 0
    bends = 0
    for edge in geometry["edges"]:
        route = edge["points"]
        require(edge["path"] == [["M" if i == 0 else "L", *p] for i, p in enumerate(route)],
                f"{stem}: points match square path commands")
        orientation = []
        for (x0, y0), (x1, y1) in zip(route, route[1:]):
            dx, dy = abs(x1 - x0), abs(y1 - y0)
            require((dx > TOLERANCE) != (dy > TOLERANCE), f"{stem}: nonzero orthogonal path segment")
            orientation.append(dx <= TOLERANCE)
            length += dx + dy
        bends += sum(before != after for before, after in zip(orientation, orientation[1:]))
    measured = geometry["layout"]["metrics"]
    equal_number(measured["route_length"], length, f"{stem}: route length")
    require(measured["bend_count"] == bends, f"{stem}: bend count")


def load_child_diagram(directory, stem):
    check_artifacts(directory, stem, NODES, EDGES, frame_ids=("service",))
    geometry = read_geometry(directory, stem)
    check_metrics(geometry, stem)
    return geometry


def check_replays(directory):
    original = load_child_diagram(directory, "container-after")
    original_svg = (directory / "container-after.svg").read_bytes()
    cases = (("edits-human", {"db": (48, 0)}, {"worker-db", "cache-db"}),
             ("edits-llm", {"db": (0, 60), "audit": (0, 60)}, {"worker-audit", "worker-db", "cache-db"}))
    for stem, edits, incident in cases:
        before = load_child_diagram(directory, stem + "-baseline")
        after = load_child_diagram(directory, stem)
        replay = load_child_diagram(directory, stem + "-replay")
        require(stable_geometry(before) == stable_geometry(original), f"{stem}: same measured baseline as STEP04.5")
        require((directory / f"{stem}-baseline.svg").read_bytes() == original_svg,
                f"{stem}: same rendered baseline as STEP04.5")
        check_delta(before, after, edits, stem)
        old_paths = paths(before)
        changed = {key for key, route in paths(after).items() if route != old_paths[key]}
        require(incident <= changed and "client-api" not in changed, f"{stem}: reroute incident edges")
        require(stable_geometry(replay) == stable_geometry(after), f"{stem}: replay reproduces geometry and routes")
        require((directory / f"{stem}.svg").read_bytes() == (directory / f"{stem}-replay.svg").read_bytes(),
                f"{stem}: replay reproduces rendered SVG")
        if stem == "edits-llm":
            nodes = index(after["nodes"])
            equal_number(nodes["db"]["y"], nodes["cache"]["y"], "Database and Cache share a row")
            equal_number(nodes["audit"]["y"], nodes["worker"]["y"], "Audit and Worker share a row")


def check_frame_render(directory, stem, original_stem):
    original = read_geometry(directory, original_stem)
    geometry = read_geometry(directory, stem)
    require(geometry["nodes"] == original["nodes"] and geometry["constraints"] == original["constraints"],
            f"{stem}: original contents, positions, pins and relations")
    frames = index(geometry["containers"])
    require(set(frames) == {"service"}, f"{stem}: Service frame")
    frame = frames["service"]
    require({key: value for key, value in frame.items() if key != "ports"} == original["containers"][0],
            f"{stem}: same fitted Service frame bounds")
    require(set(frame["ports"]) == {"request"}, f"{stem}: one declared frame port")
    port = frame["ports"]["request"]
    require(port["side"] == "west" and port["fraction"] == 0.5, f"{stem}: west midpoint")
    point = [frame["x"], frame["y"] + frame["height"] / 2]
    equal_point(port["point"], point, f"{stem}: resolved frame port coordinates")
    check_metrics(geometry, stem)

    svg = ET.parse(directory / f"{stem}.svg").getroot()
    markers = svg.findall(f".//{SVG_NS}circle[@data-frame='service'][@data-port='request']")
    require(len(markers) == 1, f"{stem}: one SVG marker for Service.request")
    equal_point([float(markers[0].get(key)) for key in ("cx", "cy")], point, f"{stem}: marker follows geometry")
    edges = index(geometry["edges"])
    rendered = {p.get("data-id"): p for p in svg.iter(SVG_NS + "path") if p.get("data-id")}
    require(edges.keys() == rendered.keys() == FRAME_EDGES.keys(), f"{stem}: unique expected connector IDs")
    owners = objects(geometry)
    for edge_id, (source, source_port, target, target_port) in FRAME_EDGES.items():
        edge = edges[edge_id]
        require((edge["source"], edge["source_port"], edge["target"], edge["target_port"])
                == (source, source_port, target, target_port), f"{stem}: declared endpoint identities for {edge_id}")
        route = edge["points"]
        require(svg_points(rendered[edge_id], stem) == [tuple(p) for p in route],
                f"{stem}: rendered connector path for {edge_id}")
        equal_point(route[0], owners[source]["ports"][source_port], f"{stem}: {edge_id} source attachment")
        endpoint = point if target == "service" else owners[target]["ports"][target_port]
        equal_point(route[-1], endpoint, f"{stem}: {edge_id} target attachment")

    incoming = edges["api-service"]["points"]
    equal_number(incoming[-2][1], point[1], f"{stem}: straight horizontal approach to the west boundary")
    require(incoming[-2][0] <= point[0] - CLEARANCE + TOLERANCE, f"{stem}: approach from the frame exterior")
    bounds = tuple(frame[key] for key in ("x", "y", "width", "height"))
    for start, end in zip(incoming, incoming[1:]):
        require(not enters_rectangle(start, end, bounds, 0), f"{stem}: incoming connector stays outside the frame")
    return geometry


def check_gallery(directory):
    page = (directory / "visual-edit-comparison.html").read_text(encoding="utf-8")
    scales = set()
    for stem in ("edits-human", "edits-llm", "frame-port"):
        svg_name = f"{stem}-comparison.svg"
        require(f'src="{svg_name}"' in page, f"{stem}: HTML points to the comparison SVG")
        svg = ET.parse(directory / svg_name).getroot()
        plots = [group.attrib["transform"] for group in svg.findall(SVG_NS + "g")]
        require(len(plots) == 2, f"{stem}: two rendered panels")
        for transform in plots:
            scales.add(re.search(r"scale\(([^)]+)\)", transform)[1])
        frame_markers = svg.findall(f".//{SVG_NS}circle[@data-frame='service'][@data-port='request']")
        require(len(frame_markers) == (2 if stem == "frame-port" else 0), f"{stem}: frame ports only in the port pair")
    require(len(scales) == 1, "all gallery panels use the same scale")


def parallel_gap(edges, spine, neighbour):
    """Sample two vertical runs midway between the neighbour's port heights."""
    points = edges[neighbour]["points"]
    y = (points[0][1] + points[-1][1]) / 2

    def x_at(edge):
        xs = [a[0] for a, b in zip(edge["points"], edge["points"][1:])
              if abs(a[0] - b[0]) < TOLERANCE and min(a[1], b[1]) < y < max(a[1], b[1])]
        require(len(xs) == 1, f"{edge['id']}: expected one vertical track at {y}")
        return xs[0]

    return abs(x_at(edges[spine]) - x_at(edges[neighbour]))


def check_spacing(directory):
    narrow = None
    for case in ("db", "open"):
        modes = {}
        for mode in ("compact", "adaptive"):
            stem = f"spacing-{case}-{mode}"
            snapshot = load_child_diagram(directory, stem)
            require(snapshot["connector_spacing"] == mode, f"{stem}: selected spacing")
            modes[mode] = snapshot
        compact, adaptive = modes["compact"], modes["adaptive"]
        check_delta(compact, adaptive, {}, case)
        require(compact["nodes"] == adaptive["nodes"] and compact["containers"] == adaptive["containers"],
                f"{case}: same nodes, pins, ports and frames in both modes")
        compact_edges, adaptive_edges = index(compact["edges"]), index(adaptive["edges"])
        neighbours = ("cache-db", "worker-audit")
        for neighbour in neighbours:
            equal_number(parallel_gap(compact_edges, "worker-db", neighbour), 4.0, f"{case}: original compact tracks")
        adaptive_gaps = [parallel_gap(adaptive_edges, "worker-db", neighbour) for neighbour in neighbours]
        equal_number(parallel_gap(adaptive_edges, "api-worker", "api-cache"), 12.0,
                     f"{case}: separate API channel has room for full spacing in the same diagram")
        if case == "db":
            narrow = adaptive
            require(all(4 + TOLERANCE < gap < 12 - TOLERANCE for gap in adaptive_gaps),
                    "Audit constrains both neighbouring adaptive tracks")
            old = read_geometry(directory, "edits-human")
            require(old["nodes"] == compact["nodes"] and old["edges"] == compact["edges"],
                    "compact reproduces the original Database edit")
        else:
            check_delta(narrow, adaptive, {"audit": (48, 0)}, case)
            for gap in adaptive_gaps:
                equal_number(gap, 12.0, "opened space accommodates the full target")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compare_directory", type=Path)
    directory = parser.parse_args().compare_directory
    check_replays(directory)
    before = check_frame_render(directory, "frame-port-before", "container-before")
    after = check_frame_render(directory, "frame-port-after", "container-after")
    check_delta(before, after, dict.fromkeys(("service", "worker", "cache"), (24, 60)), "frame-port")
    check_gallery(directory)
    check_spacing(directory)
    print("RXDIAGRAM_VISUAL_EDITS_OK")


if __name__ == "__main__":
    try:
        main()
    except (CheckError, IndexError, KeyError, TypeError, ValueError, OSError, ET.ParseError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        sys.exit(1)
