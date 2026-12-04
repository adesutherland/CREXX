#!/usr/bin/env python3
"""Verify the public dot refinement example from the emitted SVG and JSON."""

import argparse
import math
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

from check_connectors import EDGES, NODES, read_geometry
from check_geometry import CheckError, check_artifacts, equal_number, equal_point, require
from check_positioning import coordinates, expected_positions

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))
from refinement_gallery import crossings


RELATION = {"id": "cache-above-worker", "kind": "above", "upper": "cache",
            "lower": "worker", "gap": 36}


def load(directory, stem):
    check_artifacts(directory, stem, NODES, EDGES)
    geometry = read_geometry(directory, stem)
    require(geometry["connector_style"] == "square", f"{stem}: common connector style")
    for edge in geometry["edges"]:
        expected = [["M" if i == 0 else "L", *p] for i, p in enumerate(edge["points"])]
        require(edge["path"] == expected, f"{stem}: drawn path agrees with routed points")
    return geometry


def paths(geometry):
    return {edge["id"]: edge["path"] for edge in geometry["edges"]}


def check_solution(before, after, original):
    baseline = coordinates(original)
    previous = coordinates(before)
    nodes = {node["id"]: node for node in after["nodes"]}
    worker, cache = nodes["worker"], nodes["cache"]
    wanted = previous.copy()
    wanted["cache"] = (previous["worker"][0] + (worker["width"] - cache["width"]) / 2,
                       previous["worker"][1] - cache["height"] - RELATION["gap"])
    expected_positions(after, wanted, "constraint solution and stationary neighbours")
    require(after["constraints"] == [RELATION], "named equality survives refinement")
    require({key for key, node in nodes.items() if node["pinned"]} == {"api"}, "only API pinned")
    equal_point(nodes["api"]["pin"], baseline["api"], "API anchor")
    require(wanted["api"] == baseline["api"], "API remains at its original dot position")
    equal_number(worker["y"] - (cache["y"] + cache["height"]), 36, "edge-to-edge gap")
    equal_number(cache["x"] + cache["width"] / 2, worker["x"] + worker["width"] / 2, "horizontal centres")
    layout = after["layout"]
    require(layout["algorithm"] == "refine" and layout["use_previous"], "refinement provenance")
    require(layout["document_id"] == before["layout"]["document_id"] and
            layout["revision"] > before["layout"]["revision"], "same document after constraint edit")
    metrics = layout["metrics"]
    require(metrics["movement_available"], "movement measured against working positions")
    equal_number(metrics["movement_sum"], sum(math.dist(wanted[k], previous[k]) for k in wanted),
                 "total node movement")


def check_preferences(directory, dot):
    original = load(directory, "preference-original")
    base = coordinates(original)
    require(base == coordinates(dot) and paths(original) == paths(dot), "preferences start from dot")
    require("preference" not in original["layout"], "original has no soft target")
    require(original["constraints"] == [RELATION], "original has the exact Cache relation")
    require({n["id"] for n in original["nodes"] if n["pinned"]} == {"api"}, "original API pin")
    wx, wy = base["worker"]
    previous_paths = paths(original)
    for variant, weight, dx in (("weak", 1, 10), ("strong", 8, 24)):
        stem = "preference-" + variant
        geometry = load(directory, stem)
        layout = geometry["layout"]
        for key in ("document_id", "revision"):
            require(layout[key] == original["layout"][key], f"{stem}: same model and hard constraints")
        require(layout["algorithm"] == "preferred-position" and layout["use_previous"], f"{stem}: preference positioner")
        pref = layout["preference"]
        require(pref["node"] == "worker" and pref["weight"] == weight, f"{stem}: requested node and weight")
        equal_point(pref["target"], (wx + 30, wy), f"{stem}: shared absolute target")
        wanted = base.copy()
        for node in ("worker", "cache"):
            wanted[node] = (base[node][0] + dx, base[node][1])
        expected_positions(geometry, wanted, f"{stem}: exact group displacement and stationary neighbours")
        require(geometry["constraints"] == [RELATION], f"{stem}: above relation retained")
        nodes = {n["id"]: n for n in geometry["nodes"]}
        require({i for i, n in nodes.items() if n["pinned"]} == {"api"}, f"{stem}: pinned API only")
        equal_point(nodes["api"]["pin"], base["api"], f"{stem}: original API anchor")
        equal_number(nodes["worker"]["y"] - nodes["cache"]["y"] - nodes["cache"]["height"], 36, f"{stem}: edge gap")
        equal_number(pref["residual"], 30 - dx, f"{stem}: Worker distance from target")
        require(layout["metrics"]["movement_available"], f"{stem}: movement recorded")
        equal_number(layout["metrics"]["movement_sum"], 2 * dx, f"{stem}: movement relative to original")
        drawn = paths(geometry)
        require({key for key in drawn if drawn[key] != previous_paths[key]} == set(EDGES) - {"client-api"},
                f"{stem}: five routes follow the group and Client–API stays fixed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    directory = parser.parse_args().directory
    original = read_geometry(directory, "compare-dot")
    baseline = load(directory, "refine-dot-before")
    solved = load(directory, "refine-dot-after")
    nudged = load(directory, "refine-nudged-before")
    restored = load(directory, "refine-nudged-after")
    require(baseline["nodes"] == original["nodes"] and paths(baseline) == paths(original),
            "before is the unmodified dot example")
    require(baseline["constraints"] == nudged["constraints"] == [], "before snapshots precede the relation")
    require(nudged["layout"]["document_id"] == baseline["layout"]["document_id"], "same edited document")
    check_solution(baseline, solved, original)
    require(coordinates(solved) == coordinates(baseline) and paths(solved) == paths(baseline),
            "the original satisfied relation leaves all six nodes and routes in place")
    displaced = coordinates(solved)
    x, y = displaced["cache"]
    displaced["cache"] = (x + 24, y - 24)
    expected_positions(nudged, displaced, "deliberate Cache-only nudge")
    check_solution(nudged, restored, original)
    require(restored["nodes"] == solved["nodes"] and paths(restored) == paths(solved),
            "refinement restores the constrained layout and routes")
    changed = {key for key, path in paths(nudged).items() if path != paths(restored)[key]}
    require({"api-cache", "cache-db"} <= changed, "moved ports cause both incident edges to reroute")

    # Both real pairs have zero proper crossings. Check the distinction the
    # gallery makes between an interior crossing, a shared run and a T-junction.
    routes = {"trunk": [["M", 0, 5], ["L", 10, 5]],
              "cross": [["M", 4, 0], ["L", 4, 10]],
              "shared": [["M", 6, 5], ["L", 10, 5]],
              "touch": [["M", 8, 5], ["L", 8, 9]]}
    require(crossings(routes) == 1, "gallery counts only proper connector crossings")
    check_preferences(directory, original)
    print("RXDIAGRAM_REFINEMENT_OK")


if __name__ == "__main__":
    try:
        main()
    except (CheckError, KeyError, TypeError, ValueError, OSError, ET.ParseError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        sys.exit(1)
