#!/usr/bin/env python3
"""Independent positioning/edit oracles and descriptive layout metrics."""

import argparse
import json
import math
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

from check_geometry import (CheckError, TOLERANCE, check_artifacts, equal_number,
                            equal_point, require, scalar)


def coordinates(geometry):
    return {node["id"]: (node["x"], node["y"]) for node in geometry["nodes"]}


def metric(actual, expected, context):
    require(math.isclose(scalar(actual, context), expected, rel_tol=1e-12,
                         abs_tol=TOLERANCE), f"{context}: expected {expected}, got {actual}")


def inspect(directory, stem, nodes, edges, algorithm, capabilities, *, seed=None,
            use_previous=False, previous=None):
    check_artifacts(directory, stem, nodes, edges)
    geometry = json.loads((directory / f"{stem}.json").read_text(encoding="utf-8"))
    layout = geometry["layout"]
    require(layout["algorithm"] == algorithm and layout["capabilities"] == capabilities,
            f"{stem}: algorithm identity/capabilities")
    profile = ("neato-KK" if any(node["pinned"] for node in geometry["nodes"])
               else "neato-major") if algorithm == "neato" else algorithm
    require(layout["profile"] == profile, f"{stem}: explicit evaluated positioning profile")
    require(type(layout["seed"]) is int and 1 <= layout["seed"] <= 2147483647,
            f"{stem}: explicit seed")
    if seed is not None:
        require(layout["seed"] == seed, f"{stem}: captured seed preserved")
    require(layout["seed_used"] is bool(capabilities & 8), f"{stem}: truthful seed-used flag")
    require(layout["use_previous"] is use_previous, f"{stem}: previous-position setting")
    require(isinstance(layout["document_id"], str) and layout["document_id"],
            f"{stem}: document provenance")
    require(type(layout["revision"]) is int and layout["revision"] >= 0,
            f"{stem}: model revision")
    for node in geometry["nodes"]:
        require(abs(node["x"]) <= 100000000 and abs(node["y"]) <= 100000000,
                f"{stem}: bounded candidate coordinates")
        require(type(node["pinned"]) is bool, f"{stem}: pin state")
        equal_point(node["pin"], [node["x"], node["y"]] if node["pinned"] else [0, 0],
                    stem + " exact anchor")
    length = 0.0
    bends = 0
    for edge in geometry["edges"]:
        orientations = []
        for start, end in zip(edge["points"], edge["points"][1:]):
            dx, dy = abs(end[0] - start[0]), abs(end[1] - start[1])
            length += dx + dy
            orientations.append(dx <= TOLERANCE)
        bends += sum(first != second for first, second in zip(orientations, orientations[1:]))
    metrics = layout["metrics"]
    metric(metrics["bounds_area"], geometry["bounds"][2] * geometry["bounds"][3], stem + " area")
    metric(metrics["route_length"], length, stem + " route length")
    require(type(metrics["bend_count"]) is int and metrics["bend_count"] == bends,
            f"{stem}: independently counted bends")
    require(metrics["movement_available"] is (previous is not None), stem + " movement availability")
    if previous == "self":
        previous = coordinates(geometry)
    movement = 0.0
    if previous is not None:
        for node_id, (x, y) in coordinates(geometry).items():
            px, py = previous[node_id]
            movement += math.hypot(x - px, y - py)
    metric(metrics["movement_sum"], movement, stem + " movement")
    return geometry


def expected_positions(geometry, expected, context):
    actual = coordinates(geometry)
    require(set(actual) == set(expected), context + " exact position IDs")
    for node_id, wanted in expected.items():
        equal_point(list(actual[node_id]), wanted, context + " " + node_id)


def same_provenance(geometries, context):
    keys = ("document_id", "revision", "seed", "use_previous")
    first = tuple(geometries[0]["layout"][key] for key in keys)
    require(all(tuple(item["layout"][key] for key in keys) == first for item in geometries),
            context + ": same immutable input provenance/settings")


def moved_only(before, after, moved_id, dx, dy, context, *, pinned_ids=None):
    expected = coordinates(before)
    x, y = expected[moved_id]
    expected[moved_id] = (x + dx, y + dy)
    expected_positions(after, expected, context)
    require(after["layout"]["document_id"] == before["layout"]["document_id"]
            and after["layout"]["revision"] > before["layout"]["revision"],
            context + ": edit revision/provenance")
    require({node["id"] for node in after["nodes"] if node["pinned"]}
            == (pinned_ids if pinned_ids is not None else {moved_id}),
            context + ": selected node frozen")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("example_directory", type=Path)
    parser.add_argument("fixture_directory", type=Path)
    args = parser.parse_args()
    labels = {"client": "Client", "api": "API", "worker": "Worker", "cache": "Cache",
              "db": "Database", "audit": "Audit"}
    example_nodes = {node_id: (label, 112.0, 48.0) for node_id, label in labels.items()}
    links = [("client", "api"), ("api", "worker"), ("api", "cache"),
             ("worker", "db"), ("worker", "audit"), ("cache", "db")]
    example_edges = {f"{source}-{target}": (source, "east", target, "west")
                     for source, target in links}
    compared = []
    for suffix, algorithm, flags in (("dot", "dot", 1), ("neato", "neato", 15),
                                      ("rexx", "rexx-layered", 0)):
        compared.append(inspect(args.example_directory, "compare-" + suffix,
                                example_nodes, example_edges, algorithm, flags, seed=17))
    same_provenance(compared, "three real positioners")
    expected_positions(compared[2], {"client": (0, 0), "api": (184, 0), "worker": (368, 0),
                                     "cache": (368, 84), "db": (552, 0), "audit": (552, 84)},
                       "Rexx service DAG ranks and measured spacing")
    edited = inspect(args.example_directory, "edited-reroute", example_nodes, example_edges,
                     "reroute", 7, use_previous=True, previous="self")
    moved_only(compared[2], edited, "audit", 72, 72, "manual example edit")
    reflowed = inspect(args.example_directory, "edited-reflow", example_nodes, example_edges,
                       "neato", 15, seed=17, use_previous=True, previous=coordinates(edited))
    equal_point(list(coordinates(reflowed)["audit"]), coordinates(edited)["audit"],
                "neato preserves example anchor")
    require(reflowed["layout"]["document_id"] == edited["layout"]["document_id"]
            and reflowed["layout"]["revision"] == edited["layout"]["revision"],
            "positioning does not advance model revision")

    dag_nodes = {"a": ("A", 100.0, 40.0), "b": ("B", 80.0, 30.0),
                 "c": ("C", 120.0, 50.0), "d": ("D", 90.0, 40.0)}
    dag_links = [("a", "b"), ("a", "c"), ("b", "d"), ("c", "d")]
    dag_edges = {f"{source}-{target}": (source, "east", target, "west")
                 for source, target in dag_links}
    rexx = inspect(args.fixture_directory, "oracle-rexx", dag_nodes, dag_edges,
                   "rexx-layered", 0, seed=23)
    expected_positions(rexx, {"a": (0, 0), "b": (172, 0), "c": (172, 66), "d": (364, 0)},
                       "measured longest-path DAG oracle")
    manual = inspect(args.fixture_directory, "oracle-manual", dag_nodes, dag_edges,
                     "fixture-linear", 0, seed=23)
    expected_positions(manual, {"a": (0, 0), "b": (172, 0), "c": (324, 0), "d": (516, 0)},
                       "independent third-party positioner")
    same_provenance([rexx, manual], "Rexx and third-party candidate sources")
    moved = inspect(args.fixture_directory, "oracle-moved", dag_nodes, dag_edges,
                    "reroute", 7, use_previous=True, previous="self")
    moved_only(manual, moved, "d", 0, 160, "fixture exact move", pinned_ids=set())
    seeded = inspect(args.fixture_directory, "oracle-reflow", dag_nodes, dag_edges,
                     "neato", 15, seed=23, use_previous=True, previous=coordinates(moved))
    require({node["id"] for node in seeded["nodes"] if node["pinned"]} == {"a", "d"},
            "both noninteger hard anchors recorded")
    equal_point(list(coordinates(seeded)["d"]), (516.25, 160.75),
                "neato honors noninteger moved-node anchor")
    equal_point(list(coordinates(seeded)["a"]), (0.125, 0.5),
                "neato honors independent noninteger anchor")
    initial = inspect(args.fixture_directory, "oracle-initial-pin", {"p": ("Pinned", 80.0, 40.0)},
                      {}, "neato", 15, seed=23)
    expected_positions(initial, {"p": (320, 160)}, "pin before first working geometry")
    require(initial["nodes"][0]["pinned"], "initial hard pin recorded")

    print("Descriptive metrics for the same input (no ranking):")
    for geometry in compared:
        layout = geometry["layout"]
        metrics = layout["metrics"]
        print(f"{layout['algorithm']}: area={metrics['bounds_area']:.3f} "
              f"route_length={metrics['route_length']:.3f} bends={metrics['bend_count']}")
    print("RXDIAGRAM_POSITIONING_GEOMETRY_OK")


if __name__ == "__main__":
    try:
        main()
    except (CheckError, KeyError, TypeError, ValueError, OSError, ET.ParseError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        sys.exit(1)
