"""Compare the same pair of incoming connectors on two cREXX renders."""

import argparse
from base64 import b64encode
import json
from pathlib import Path
import xml.etree.ElementTree as ET

from diagram_inspector import inspect_diagram
from preference_gallery import element, text
from refinement_gallery import SVG_NAMESPACE


XLINK = "http://www.w3.org/1999/xlink"
PANEL_WIDTH = 432
MARGIN = 20


def union(boxes):
    left = min(x for x, y, w, h in boxes)
    top = min(y for x, y, w, h in boxes)
    return (left, top, max(x + w for x, y, w, h in boxes) - left,
            max(y + h for x, y, w, h in boxes) - top)


def selected_runs(report, edge_ids):
    return [run for run in report["overlaps"] if set(run["edge_ids"]) == set(edge_ids)]


def parallel_pair(reports, edge_ids, segments):
    # Match by drawn segment identity so a change in length cannot silently switch the finding.
    candidates = []
    for report in reports:
        choices = {}
        for run in selected_runs(report, edge_ids):
            if run["kind"] != "parallel":
                continue
            indices = tuple(run["segment_indices"][run["edge_ids"].index(e)] for e in edge_ids)
            if segments is None or indices == tuple(segments):
                choices[(run["axis"], indices)] = run
        candidates.append(choices)
    shared = candidates[0].keys() & candidates[1].keys()
    if not shared:
        raise ValueError("the chosen routes have no matching separated parallel segments in both renders")
    key = max(sorted(shared), key=lambda k: min(c[k]["projected_length"] for c in candidates))
    return [c[key] for c in candidates]


def context_box(model, edge_ids):
    edges = [edge for edge in model["edges"] if edge["id"] in edge_ids]
    owners = {edge[role] for edge in edges for role in ("source", "target")}
    boxes = [tuple(obj[k] for k in ("x", "y", "width", "height"))
             for obj in model["nodes"] + model.get("containers", []) if obj["id"] in owners]
    # Include every selected bend, including detours outside the participating nodes.
    for edge in edges:
        boxes.extend((command[-2], command[-1], 0, 0) for command in edge["path"])
    return union(boxes)


def detail_box(runs):
    # Keep the nearby bend visible, where the two routes first become distinguishable.
    samples = []
    for run in runs:
        lo, hi = run["interval"]
        track1, track2 = sorted(run["track_coordinates"])
        along = hi - min(9, (hi - lo) / 2)
        if run["axis"] == "y":
            samples.append((track1, along, track2 - track1, 0))
        else:
            samples.append((along, track1, 0, track2 - track1))
    x, y, w, h = union(samples)
    width = max(90, w + 28, (h + 28) * 3)
    return (x + w / 2 - width / 2, y + h / 2 - width / 6, width, width / 3)


def intervening_frame(report, run, model):
    # Only describe a border actually running between the two selected tracks.
    owner_labels = {o["id"]: o["label"] for o in model["nodes"] + model.get("containers", [])}
    edge_segments = dict(zip(run["edge_ids"], run["segment_indices"]))
    low, high = sorted(run["track_coordinates"])
    matches = []
    for item in report["frame_clearances"]:
        if edge_segments.get(item["edge_id"]) != item["segment_index"]:
            continue
        lo, hi = item["interval"]
        if min(hi, run["interval"][1]) <= max(lo, run["interval"][0]):
            continue
        frame = next(f for f in model["containers"] if f["id"] == item["frame_id"])
        side = item["side"]
        if run["axis"] == "y":
            coordinate = frame["x"] + (frame["width"] if side == "east" else 0)
        else:
            coordinate = frame["y"] + (frame["height"] if side == "south" else 0)
        if low <= coordinate <= high:
            matches.append(item)
    if not matches:
        return None
    closest = min(matches, key=lambda item: item["ink_gap"])
    source = report["attachments"][closest["edge_id"]]["source"]["owner_id"]
    gap = closest["ink_gap"]
    relation = f"{abs(gap):g} pt overlap" if gap < 0 else f"{gap:g} pt clear"
    return f'{owner_labels[source]} route / {owner_labels[closest["frame_id"]]} border · {relation}'


def viewport(panel, kind, y, box, bounds, height, image):
    node = element(panel, "svg", {"data-view": kind, "x": 0, "y": y, "width": PANEL_WIDTH,
                   "height": height, "viewBox": " ".join(f"{v:.12g}" for v in box), "overflow": "hidden"})
    x, top, w, h = bounds
    element(node, "image", {"x": x, "y": top, "width": w, "height": h,
                            f"{{{XLINK}}}href": image})
    return node


def compare(svg_paths, labels, target, edges, segments, output):
    json_paths = [p.with_suffix(".json") for p in svg_paths]
    if output.resolve() in {p.resolve() for p in [*svg_paths, *json_paths]}:
        raise ValueError("choose an output path separate from the input drawings")
    reports = [inspect_diagram(s, g, target) for s, g in zip(svg_paths, json_paths)]
    if edges is None:
        edges = reports[0]["incoming_ids"]
        if len(edges) != 2 or set(edges) != set(reports[1]["incoming_ids"]):
            raise ValueError("choose the same two incoming connector IDs with --edges")
    if len(set(edges)) != 2 or not all(set(edges) <= set(r["incoming_ids"]) for r in reports):
        raise ValueError("the chosen pair must arrive at the target in both renders")
    for eid in edges:
        ends = [r["attachments"][eid] for r in reports]
        for role in ("source", "target"):
            if any(ends[0][role][k] != ends[1][role][k] for k in ("owner_id", "port_id")):
                raise ValueError(f"connector {eid} has different {role} attachments")
    runs = parallel_pair(reports, edges, segments)
    detail = detail_box(runs)
    models = [json.loads(p.read_text(encoding="utf-8")) for p in json_paths]
    x, y, w, h = union([context_box(m, edges) for m in models] + [detail])
    context = (x - 12, y - 12, w + 24, h + 24)
    context_height = PANEL_WIDTH * context[3] / context[2]
    detail_y = 94 + context_height
    detail_height = PANEL_WIDTH / 3
    metrics_y = detail_y + detail_height + 30
    border_notes = [intervening_frame(report, run, model) for report, run, model in zip(reports, runs, models)]
    canvas_width = 2 * PANEL_WIDTH + 3 * MARGIN
    canvas_height = metrics_y + 62 + (22 if any(border_notes) else 0)
    ET.register_namespace("", SVG_NAMESPACE)
    ET.register_namespace("xlink", XLINK)
    svg = ET.Element(f"{{{SVG_NAMESPACE}}}svg", {"width": str(canvas_width), "height": str(canvas_height),
                     "viewBox": f"0 0 {canvas_width} {canvas_height}", "font-family": "system-ui,sans-serif",
                     "fill": "#173347"})
    element(svg, "title", {}, f"Incoming routes to {reports[0]['target']['label']} at matched scales")
    element(svg, "rect", {"width": "100%", "height": "100%", "fill": "#ffffff"})
    for i, (path, report, run, model) in enumerate(zip(svg_paths, reports, runs, models)):
        # The final segment shared by these two paths, if any, has one terminal interval.
        shared = sum(r["projected_length"] for r in selected_runs(report, edges)
                     if r["kind"] == "shared_target_approach")
        panel = element(svg, "g", {"data-inspection-panel": i, "transform": f"translate({MARGIN + i*(PANEL_WIDTH+MARGIN)},0)",
                        "data-gap": run["centreline_distance"], "data-ink-gap": run["ink_gap"],
                        "data-run-length": run["projected_length"], "data-shared-length": shared})
        text(panel, 0, 30, labels[i], 21, bold=True)
        image = "data:image/svg+xml;base64," + b64encode(path.read_bytes()).decode("ascii")
        overview = viewport(panel, "context", 43, context, model["bounds"], context_height, image)
        element(overview, "rect", {"x": detail[0], "y": detail[1], "width": detail[2], "height": detail[3],
                "fill": "none", "stroke": "#966319", "stroke-width": "1.2", "stroke-dasharray": "4 3"})
        text(panel, 0, detail_y - 12, "Routing detail", 15, bold=True)
        viewport(panel, "detail", detail_y, detail, model["bounds"], detail_height, image)
        element(panel, "rect", {"x": 0, "y": detail_y, "width": PANEL_WIDTH, "height": detail_height,
                                "fill": "none", "stroke": "#d1bd97"})
        text(panel, 0, metrics_y, f'{run["centreline_distance"]:g} pt between centres', 19, bold=True)
        text(panel, 0, metrics_y + 23,
             f'{run["ink_gap"]:g} pt between strokes over a {run["projected_length"]:g} pt run', 15)
        text(panel, 0, metrics_y + 45, f'{shared:g} pt of shared final approach', 15)
        if border_notes[i]:
            text(panel, 0, metrics_y + 67, border_notes[i], 15)
    ET.ElementTree(svg).write(output, encoding="utf-8", xml_declaration=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("left", type=Path, help="first SVG, beside its matching .json")
    parser.add_argument("right", type=Path, help="second SVG, beside its matching .json")
    parser.add_argument("--target", required=True, help="incoming routes to this node or container ID")
    parser.add_argument("--labels", nargs=2, metavar=("LEFT", "RIGHT"))
    parser.add_argument("--edges", nargs=2, metavar=("FIRST", "SECOND"))
    parser.add_argument("--segments", nargs=2, type=int, help="zero-based segment of each specified edge")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if args.segments and not args.edges:
        parser.error("--segments requires --edges")
    try:
        compare([args.left, args.right], args.labels or [args.left.stem, args.right.stem],
                args.target, args.edges, args.segments, args.output)
    except (OSError, ET.ParseError, ValueError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")


if __name__ == "__main__":
    main()
