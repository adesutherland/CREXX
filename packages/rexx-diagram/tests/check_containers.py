#!/usr/bin/env python3
"""Check containment, frame translation, named ports and routed paths in the emitted diagrams."""

import argparse
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

from check_connectors import (EDGES, NODES, parse_json_path, parse_svg_path, read_geometry,
                              segment_enters, segments)
from check_geometry import (CLEARANCE, SVG_NS, CheckError, check_artifacts, equal_number,
                            equal_point, require)
from check_positioning import coordinates
from check_refinement import RELATION, paths


def check_frames(directory, stem, expected):
    data = read_geometry(directory, stem)
    svg = ET.parse(directory / f"{stem}.svg").getroot()
    frames = {frame["id"]: frame for frame in data["containers"]}
    require(set(frames) == set(expected) and len(frames) == len(data["containers"]),
            f"{stem}: exact set of unique frames")
    groups = {g.get("data-id"): g for g in svg.iter(SVG_NS + "g")}
    for key, (owner, label, rectangle, padding) in expected.items():
        frame = frames[key]
        require((frame["parent"], frame["label"], frame["padding"]) == (owner, label, padding),
                f"{stem}: declared frame properties for {key}")
        group = groups[key]
        require(group.find(".//" + SVG_NS + "text").text == label, f"{stem}: visible frame label")
        drawn = group.find(SVG_NS + "rect")
        for attr, wanted in zip(("x", "y", "width", "height"), rectangle):
            equal_number(frame[attr], wanted, f"{stem}: measured {key} {attr}")
            equal_number(float(drawn.get(attr)), wanted, f"{stem}: rendered {key} {attr}")
        x, y, w, h = rectangle
        bx, by, bw, bh = data["bounds"]
        require(bx <= x <= x + w <= bx + bw and by <= y <= y + h <= by + bh,
                f"{stem}: whole frame is visible")
    for obj in data["containers"] + data["nodes"]:
        parent = obj["parent"]
        px, py = (frames[parent]["x"], frames[parent]["y"]) if parent else (0, 0)
        equal_point(obj["local"], (obj["x"] - px, obj["y"] - py), f"{stem}: local transform for {obj['id']}")
    return data


def check_service(directory):
    dot = read_geometry(directory, "compare-dot")
    original = coordinates(dot)
    children = {"worker", "cache"}
    variants = []
    for stem, dx, dy in (("container-before", 0, 0), ("container-after", 24, 60)):
        check_artifacts(directory, stem, NODES, EDGES, frame_ids=("service",))
        x, y = original["cache"]
        # 112x48 children, 36pt gap, 12pt padding and 20pt title.
        data = check_frames(directory, stem, {"service": (None, "Service", (x - 12 + dx, y - 32 + dy, 136, 176), 12)})
        require(data["constraints"] == [RELATION], f"{stem}: retains Cache above Worker")
        for node in data["nodes"]:
            key = node["id"]
            x0, y0 = original[key]
            inside = key in children
            require(node["parent"] == ("service" if inside else None), f"{stem}: membership for {key}")
            equal_point([node["x"], node["y"]], (x0 + dx, y0 + dy) if inside else (x0, y0),
                        f"{stem}: exact child translation and stationary neighbours")
            require(node["pinned"] == (key == "api"), f"{stem}: only API is pinned")
            if key == "api":
                equal_point(node["pin"], original[key], f"{stem}: API's original dot anchor")
        variants.append(data)
    before, after = variants
    require(after["layout"]["document_id"] == before["layout"]["document_id"] and
            after["layout"]["revision"] == before["layout"]["revision"] + 1,
            "one model edit moves the group")
    changed = {key for key, route in paths(after).items() if route != paths(before)[key]}
    require(changed == set(EDGES) - {"client-api"}, "five child routes change and Client to API stays fixed")


def check_nested(directory):
    nodes = {"left": ("Left", 40, 20), "right": ("Right", 40, 20), "leaf": ("Leaf", 20, 20)}
    edges = {"external": ("left", "east", "right", "west"), "outgoing": ("leaf", "east", "right", "west")}
    for suffix, dx, dy in (("before", 0, 0), ("flowing", 0, 0), ("after", 10, 50)):
        stem = "container-nested-" + suffix
        if suffix != "flowing":
            check_artifacts(directory, stem, nodes, edges, frame_ids=("inner", "outer"))
        outer = (124 + dx, -19 + dy, 62, 102)
        data = check_frames(directory, stem, {
            "inner": ("outer", "Inner", (133 + dx, 10 + dy, 44, 64), 12),
            "outer": (None, "Outer", outer, 9),
        })
        leaf = next(n for n in data["nodes"] if n["id"] == "leaf")
        require(leaf["parent"] == "inner", f"{stem}: nested leaf parent")
        equal_point(leaf["local"], (12, 32), f"{stem}: fixed leaf offset from inner frame")
        svg = ET.parse(directory / f"{stem}.svg")
        edge = next(e for e in data["edges"] if e["id"] == "external")
        path = parse_json_path(edge["path"], stem)
        require(path == parse_svg_path(svg.find(".//*[@data-id='external']"), stem), f"{stem}: external SVG path")
        for segment in segments(path):
            require(not segment_enters(segment, outer, CLEARANCE), f"{stem}: external connector clears whole frame")
        detour = any(abs(p[1] - 10) > 0.000001 for p in edge["points"])
        require(detour == (suffix != "after"), f"{stem}: frame alone forces a detour until the move")


def check_compound(directory):
    data = read_geometry(directory, "compound")
    require(data["layout"]["profile"] == "dot-clusters" and not data["layout"]["use_previous"],
            "nested frames positioned by fresh dot")
    nodes = {node["id"]: node for node in data["nodes"]}
    frames = {frame["id"]: frame for frame in data["containers"]}
    objects = {**nodes, **frames}
    require({k: n["parent"] for k, n in nodes.items()} ==
            {"client": None, "worker": "core", "cache": "service", "db": "store"},
            "dot preserves all memberships")
    expected = {}
    for key, label, parent, members, pad in (
            ("core", "Core", "service", ("worker",), 15),
            ("service", "Service", None, ("core", "cache"), 20),
            ("store", "Storage", None, ("db",), 18)):
        children = [objects[m] for m in members]
        left = min(c["x"] for c in children) - pad
        top = min(c["y"] for c in children) - pad - 20
        right = max(c["x"] + c["width"] for c in children) + pad
        bottom = max(c["y"] + c["height"] for c in children) + pad
        expected[key] = (parent, label, (left, top, right - left, bottom - top), pad)
    check_frames(directory, "compound", expected)
    for a, b in (("core", "cache"), ("service", "store"), ("service", "client"), ("store", "client")):
        p, q = objects[a], objects[b]
        require(any(p[k] + p[extent] <= q[k] or q[k] + q[extent] <= p[k]
                    for k, extent in (("x", "width"), ("y", "height"))), f"compound: separated {a} and {b}")
    edges = {e["id"]: e for e in data["edges"]}
    for eid, source, target in (("enter", "client", "service"), ("internal", "worker", "cache"),
                                ("deliver", "service", "store")):
        e = edges[eid]
        require((e["source"], e["target"]) == (source, target), "owned endpoint identities survive dot")
        for owner, port, point in ((source, e["source_port"], e["points"][0]),
                                   (target, e["target_port"], e["points"][-1])):
            ref = objects[owner]["ports"][port]
            equal_point(point, ref["point"] if owner in frames else ref, f"{eid} meets {owner}.{port}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compare", type=Path)
    parser.add_argument("fixtures", type=Path)
    args = parser.parse_args()
    try:
        check_service(args.compare)
        check_nested(args.fixtures)
        check_compound(args.fixtures)
    except (CheckError, KeyError, TypeError, ValueError, OSError, ET.ParseError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        sys.exit(1)
    print("RXDIAGRAM_CONTAINERS_OK")
