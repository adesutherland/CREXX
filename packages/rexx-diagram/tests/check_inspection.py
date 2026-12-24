#!/usr/bin/env python3
"""Check the Database inspection against the emitted comparison fixtures."""

import argparse
import base64
import json
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

from check_connectors import read_geometry
from check_geometry import CheckError, SVG_NS, equal_number, require

EXAMPLES = Path(__file__).resolve().parents[1] / "examples"
sys.path.insert(0, str(EXAMPLES))
from diagram_inspector import inspect_diagram
from diagram_curve_geometry import Primitive, nearest_approach

INCOMING = ("cache-db", "worker-db")
NEIGHBOURS = ("worker-audit", "worker-db")
EXPECTED = {"compact": (4, 2.5, 479), "adaptive": (6, 4.5, 477)}
DB_PORT = {"owner_id": "db", "owner_kind": "node", "port_id": "west", "point": [546, -108]}
XLINK_HREF = "{http://www.w3.org/1999/xlink}href"


def matching_overlap(overlaps, edges, kind, axis):
    runs = [run for run in overlaps
            if tuple(run["edge_ids"]) == edges and run["kind"] == kind and run["axis"] == axis]
    require(len(runs) == 1, f"expected one {kind} run of {edges} along {axis}")
    return runs[0]


def check_report(report, mode):
    gap, ink_gap, cache_track = EXPECTED[mode]
    require((report["units"], report["orientation"], report["connector_spacing"])
            == ("pt", "x-right-y-down", mode), f"{mode}: measurement coordinate system")
    require(report["target"] == {"id": "db", "kind": "node", "label": "Database",
                                 "bounds": [546, -132, 112, 48]}, f"{mode}: target identity and bounds")
    require(report["counts"] == {"nodes": 6, "containers": 1, "edges": 6, "spans": 0,
                                 "messages": 0, "guides": 0, "anchored_boxes": 0}, f"{mode}: graph counts")
    require(tuple(report["incoming_ids"]) == INCOMING, f"{mode}: two actual incoming edges")
    for edge, source, point in (("cache-db", "cache", [468, -48]), ("worker-db", "worker", [468, 36])):
        attachment = report["attachments"][edge]
        require(attachment["target"] == DB_PORT, f"{mode}: {edge} attaches at db.west")
        require(attachment["source"] == {"owner_id": source, "owner_kind": "node",
                                        "port_id": "east", "point": point}, f"{mode}: {edge} source identity")
        equal_number(attachment["stroke_width"], 1.5, f"{mode}: {edge} rendered stroke width")
    require(not report["unsupported_routes"], f"{mode}: all selected paths are orthogonal")

    parallel = matching_overlap(report["overlaps"], INCOMING, "parallel", "y")
    require(parallel["interval"] == [-108, -48], f"{mode}: common vertical interval")
    require(len(parallel["track_coordinates"]) == 2, f"{mode}: two rendered track coordinates")
    for actual, coordinate in zip(parallel["track_coordinates"], (cache_track, 483)):
        equal_number(actual, coordinate, f"{mode}: rendered track coordinate")
    equal_number(parallel["projected_length"], 60, f"{mode}: common vertical length")
    equal_number(parallel["centreline_distance"], gap, f"{mode}: centreline gap")
    equal_number(parallel["ink_gap"], ink_gap, f"{mode}: stroke-to-stroke gap")

    border = [run for run in report["frame_clearances"]
              if (run["edge_id"], run["frame_id"], run["side"]) == ("cache-db", "service", "east")]
    require(len(border) == 1, f"{mode}: Cache route alongside Service's east border")
    frame_gap, frame_ink_gap = (1, -0.25) if mode == "compact" else (3, 1.75)
    equal_number(border[0]["projected_length"], 56, f"{mode}: common route and frame length")
    equal_number(border[0]["centreline_distance"], frame_gap, f"{mode}: route to frame centreline gap")
    equal_number(border[0]["ink_gap"], frame_ink_gap, f"{mode}: signed route to frame stroke clearance")

    shared = matching_overlap(report["overlaps"], INCOMING, "shared_target_approach", "x")
    equal_number(shared["projected_length"], 63, f"{mode}: shared terminal length")
    equal_number(shared["centreline_distance"], 0, f"{mode}: coincident shared terminal")
    equal_number(shared["ink_gap"], -1.5, f"{mode}: overlapping strokes on the shared terminal")

    require(tuple(report["neighbour_ids"]) == ("worker-audit",), f"{mode}: Audit is a contextual route")
    require(all(tuple(run["edge_ids"]) == INCOMING for run in report["overlaps"]),
            f"{mode}: contextual routes stay outside the incoming measurements")
    endpoints = {(tuple(item["edge_ids"]), item["role"]): item["attachment"] for item in report["shared_endpoints"]}
    require(endpoints == {(INCOMING, "target"): DB_PORT,
                          (NEIGHBOURS, "source"): {"owner_id": "worker", "owner_kind": "node",
                                                    "port_id": "east", "point": [468, 36]}},
            f"{mode}: distinct shared Database destination and Worker source")
    separate_run = matching_overlap(report["neighbour_overlaps"], NEIGHBOURS, "parallel", "y")
    equal_number(separate_run["centreline_distance"], gap, f"{mode}: separate Audit track")
    equal_number(separate_run["projected_length"], 60, f"{mode}: common interval beside Audit")
    shared_source = matching_overlap(report["neighbour_overlaps"], NEIGHBOURS, "shared_source_departure", "x")
    equal_number(shared_source["projected_length"], 15, f"{mode}: common Worker source departure")
    return {"gap": parallel["centreline_distance"], "ink-gap": parallel["ink_gap"],
            "run-length": parallel["projected_length"], "shared-length": shared["projected_length"]}


def check_rejection(svg_path, geometry_path, target, expected):
    try:
        inspect_diagram(svg_path, geometry_path, target)
    except ValueError as error:
        require(expected in str(error), f"{target}: relevant inspection error: {error}")
    else:
        raise CheckError(f"{target}: inspection accepted invalid input")


def check_bend_distance():
    # These mirror-image quarter turns approach most closely halfway around
    # their bends. Neither the endpoint chord nor the original router elbow
    # passes through that point. Evaluate the SVG cubic independently there.
    from math import dist, sqrt
    handle = 10 * 4 * (sqrt(2) - 1) / 3
    points = ((0, 10), (handle, 10), (10, handle), (10, 0))
    curve = Primitive(1, points)
    opposite = Primitive(3, tuple((20 - x, 20 - y) for x, y in points))
    line = Primitive(4, ((10, 10), (30, 10)))
    for candidate, expected in ((line, 10 * (sqrt(2) - 1)), (opposite, 20 * (sqrt(2) - 1))):
        other, parameters, witness = nearest_approach(curve, [candidate])
        require(other == candidate and abs(dist(*witness) - expected) <= 0.02,
                "interior bend closest approach meets the stated world-point accuracy")
        for primitive, t, point in zip((curve, other), parameters, witness):
            require(0 <= t <= 1, "closest point stays on the finite path")
            u = 1 - t
            weights = (u, t) if len(primitive.points) == 2 else (u**3, 3*u*u*t, 3*u*t*t, t**3)
            actual = [sum(weight * coords[axis] for weight, coords in zip(weights, primitive.points))
                      for axis in (0, 1)]
            require(dist(actual, point) < 1e-6, "witness lies on the rendered primitive at reported parameter")


def check_inputs(directory):
    stem = "spacing-db-compact"
    svg = directory / f"{stem}.svg"
    geometry = directory / f"{stem}.json"
    check_rejection(svg, geometry, "Database", "Database")

    root = ET.parse(svg).getroot()
    rendered = root.find(f"{SVG_NS}path[@data-id='worker-db']")
    cached = root.find(f"{SVG_NS}path[@data-id='cache-db']")
    with tempfile.TemporaryDirectory() as scratch:
        changed_svg = Path(scratch) / "changed.svg"
        changed_geometry = Path(scratch) / "changed.json"
        rendered.set("stroke-width", "7")
        cached.set("stroke-width", "3")
        ET.ElementTree(root).write(changed_svg, encoding="utf-8")
        report = inspect_diagram(changed_svg, geometry, "db")
        run = matching_overlap(report["overlaps"], INCOMING, "parallel", "y")
        equal_number(run["centreline_distance"], 4, "stroke changes preserve the centreline gap")
        equal_number(run["ink_gap"], -1, "different rendered stroke widths can produce a signed overlap")

        # Keep labels, IDs and attachments exactly as rendered, but shift one route.
        rendered.set("d", "M468 36 L484 36 L484 -108 L546 -108")
        ET.ElementTree(root).write(changed_svg, encoding="utf-8")
        check_rejection(changed_svg, geometry, "db", "worker-db")

        # Give both files the same visible curve while leaving the orthogonal routing spine intact.
        snapshot = read_geometry(directory, stem)
        snapshot["connector_style"] = "flowing"
        route = next(edge for edge in snapshot["edges"] if edge["id"] == "worker-db")
        route["path"] = [["M", 468, 36], ["L", 483, 36], ["C", 492, 0, 492, -72, 483, -108],
                         ["L", 546, -108]]
        changed_geometry.write_text(json.dumps(snapshot), encoding="utf-8")
        rendered.set("d", "M468 36 L483 36 C492 0 492 -72 483 -108 L546 -108")
        ET.ElementTree(root).write(changed_svg, encoding="utf-8")
        report = inspect_diagram(changed_svg, changed_geometry, "db")
        unsupported = report["unsupported_routes"]
        require(set(unsupported) == {"worker-db"} and unsupported["worker-db"],
                "the report explains why the curved route has no measurements")
        require(report["attachments"]["worker-db"]["target"] == DB_PORT, "the curve retains its endpoint identity")
        require(not report["overlaps"] and all("worker-db" not in run["edge_ids"]
                                               for run in report["neighbour_overlaps"]),
                "a curved route must yield no spacing measurements from its routing spine")

    cli = [sys.executable, str(EXAMPLES / "diagram_inspector.py"), str(svg), str(geometry)]
    success = subprocess.run([*cli, "db"], capture_output=True, text=True)
    require(success.returncode == 0, f"inspection CLI failed: {success.stderr}")
    require(json.loads(success.stdout)["incoming_ids"] == list(INCOMING), "inspection CLI returns JSON by stable ID")
    rejected = subprocess.run([*cli, "Database"], capture_output=True, text=True)
    require(rejected.returncode != 0 and "Database" in rejected.stderr and not rejected.stdout,
            "inspection CLI rejects a label used as a target ID")


def check_comparison(directory, measurements):
    path = directory / "database-inspection.svg"
    require(path.is_file(), "missing database-inspection.svg comparison")
    root = ET.parse(path).getroot()
    panels = root.findall(f".//{SVG_NS}g[@data-inspection-panel]")
    require([panel.get("data-inspection-panel") for panel in panels] == ["0", "1"], "two comparison panels")
    viewports = {}
    for panel, (mode, values) in zip(panels, measurements.items()):
        panel_text = " ".join("".join(label.itertext()) for label in panel.iter(SVG_NS + "text"))
        for name, expected in values.items():
            equal_number(float(panel.attrib[f"data-{name}"]), expected, f"{mode}: displayed {name}")
            require(f"{expected:g} pt" in panel_text, f"{mode}: panel displays its measured {name} in pt")

        stem = f"spacing-db-{mode}"
        original = (directory / f"{stem}.svg").read_bytes()
        original_bounds = read_geometry(directory, stem)["bounds"]
        for name in ("context", "detail"):
            views = panel.findall(f".//{SVG_NS}svg[@data-view='{name}']")
            require(len(views) == 1, f"{mode}: one {name} view")
            view = views[0]
            bounds = tuple(map(float, view.attrib["viewBox"].split()))
            size = float(view.attrib["width"]), float(view.attrib["height"])
            require(len(bounds) == 4 and min(*bounds[2:], *size) > 0, f"{mode}: valid {name} dimensions")
            equal_number(size[0] / bounds[2], size[1] / bounds[3], f"{mode}: uniform {name} scale")
            viewport = bounds, size
            require(viewport == viewports.setdefault(name, viewport), f"{name}: same viewport and size in both panels")

            image = view.find(f".//{SVG_NS}image")
            require(image is not None, f"{mode}: embedded SVG in {name} view")
            require([float(image.attrib[key]) for key in ("x", "y", "width", "height")] == original_bounds,
                    f"{mode}: preserve the original drawing coordinates in {name}")
            encoding, _, content = image.attrib[XLINK_HREF].partition(",")
            require(encoding == "data:image/svg+xml;base64" and base64.b64decode(content, validate=True) == original,
                    f"{mode}: {name} embeds the original SVG")

    x, y, w, h = viewports["context"][0]
    dx, dy, dw, dh = viewports["detail"][0]
    require(x < dx < dx + dw < x + w and y < dy < dy + dh < y + h, "detail crops within the context")
    require(dx < 468 < 483 < dx + dw and dy < -48 < dy + dh,
            "detail includes the Cache source and both tracks beside its bend")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compare_directory", type=Path)
    directory = parser.parse_args().compare_directory
    check_bend_distance()
    snapshots = {mode: read_geometry(directory, f"spacing-db-{mode}") for mode in EXPECTED}
    for key in ("nodes", "containers"):
        require(snapshots["compact"][key] == snapshots["adaptive"][key], f"unchanged {key} geometry and identity")
    measurements = {}
    for mode in EXPECTED:
        stem = f"spacing-db-{mode}"
        report = inspect_diagram(directory / f"{stem}.svg", directory / f"{stem}.json", "db")
        measurements[mode] = check_report(report, mode)
    check_inputs(directory)
    check_comparison(directory, measurements)
    print("RXDIAGRAM_INSPECTION_OK")


if __name__ == "__main__":
    try:
        main()
    except (CheckError, KeyError, TypeError, ValueError, OSError, ET.ParseError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        sys.exit(1)
