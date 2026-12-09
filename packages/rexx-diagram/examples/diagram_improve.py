"""Compare bounded edits to one baseline using an explicit reading task."""

import json
import math
import os
from pathlib import Path
import shutil
import tempfile
from collections import Counter, defaultdict
from itertools import combinations
import xml.etree.ElementTree as ET

import diagram_edits
import diagram_reading
import diagram_scan
from diagram_uml import validate_intent
from authoring_gallery import NAMESPACE, SVG, common_viewport, label, place
from refinement_gallery import crossings


METRICS = {"route_length": "length_pt", "routing_detour": "detour_pt", "arrival_separation": None}
EPS = 1e-5


def read(path):
    return diagram_edits.read_json(path)


def write(path, value):
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2, allow_nan=False) + "\n", encoding="utf-8")


def validate_task(spec):
    required = {"version", "task", "objective"}
    if not isinstance(spec, dict) or not required <= spec.keys() or spec.keys() - required - {"candidates", "protect_routes", "intent"}:
        raise ValueError("Expected version, task and objective, with optional intent, candidates and protect_routes")
    if type(spec["version"]) is not int or spec["version"] != 1 or not isinstance(spec["task"], str) or not spec["task"].strip():
        raise ValueError("Expected a version 1 reading task with a description")
    obj = spec["objective"]
    if (not isinstance(obj, dict) or obj.keys() != {"metric", "id"} or not isinstance(obj["id"], str)
            or not obj["id"] or not isinstance(obj["metric"], str) or obj["metric"] not in METRICS):
        raise ValueError("objective needs an id and one of " + ", ".join(METRICS))
    if "intent" in spec:
        validate_intent(spec["intent"], obj)
    limits = spec.get("protect_routes", {})
    if not isinstance(limits, dict):
        raise ValueError("protect_routes maps edge IDs to permitted length increases in points")
    for edge, allowance in limits.items():
        if diagram_edits.number(allowance, edge) < 0:
            raise ValueError(f"{edge} requires a non-negative growth allowance")
    if "candidates" in spec:
        candidates = spec["candidates"]
        if not isinstance(candidates, list) or len(candidates) > 16:
            raise ValueError("candidates must be a list of at most 16 edit requests")
        if any(not isinstance(item, dict) for item in candidates):
            raise ValueError("each candidate must be an edit request object")


def ports_for(node):
    # The native exporter represents node attachments as pairs and frame attachments as records.
    return {key: (value["point"] if isinstance(value, dict) else value) for key, value in node["ports"].items()}


def suggest(model, obj):
    owners = {node["id"]: node for k in ("nodes", "containers") for node in model.get(k, [])}
    edges = {edge["id"]: edge for edge in model["edges"]}
    if obj["metric"] == "arrival_separation":
        target = owners[obj["id"]]
        incoming = [edge for edge in edges.values() if edge["target"] == target["id"]]
        ports = ports_for(target)
        # Try one border at a time. Keep the order of approaching branches.
        # This prevents a high branch and a low branch from swapping at the port.
        choices = []
        for axis, border in ((0, target["x"]), (0, target["x"] + target["width"]),
                             (1, target["y"]), (1, target["y"] + target["height"])):
            available = {round(point[1-axis], 6): name for name, point in ports.items()
                         if abs(point[axis] - border) < EPS}
            keys = sorted(available)
            if len(keys) < len(incoming):
                continue
            ordered = sorted(incoming, key=lambda e: (e["points"][0][1-axis], e["id"]))
            edits = []
            for i, edge in enumerate(ordered):
                port = available[keys[round(i * (len(keys)-1) / (len(ordered)-1))]]
                if port != edge["target_port"]:
                    edits.append({"op": "rebind", "id": edge["id"], "target_port": port})
            if edits:
                choices.append({"layout": "reroute", "edits": edits})
        return choices
    edge = edges[obj["id"]]
    start, end = edge["points"][0], edge["points"][-1]
    target = owners[edge["target"]]
    candidates = []
    for port, _point in sorted(ports_for(target).items(), key=lambda item: math.dist(start, item[1])):
        if port != edge["target_port"]:
            candidates.append({"layout": "reroute", "edits": [{"op": "rebind", "id": edge["id"], "target_port": port}]})
    # Try moves independently of the port experiments, even when a node has many ports.
    moves = [{"layout": "reroute", "edits": [{"op": "move", "id": target["id"], "dx": dx, "dy": dy}]}
             for dx, dy in (((start[0]-end[0])/2, 0), (0, (start[1]-end[1])/2))
             if abs(dx) + abs(dy) > EPS]
    return moves + candidates


def meaning(model):
    def keyed(items, fields):
        return {item["id"]: {key: item.get(key) for key in fields} for item in items}
    return {
        "nodes": keyed(model["nodes"], ("label", "parent", "shape", "drawing", "width", "height")),
        "containers": keyed(model.get("containers", []), ("label", "parent", "padding")),
        "edges": keyed(model["edges"], ("source", "target", "head", "routing_group")),
        "spans": keyed(model.get("spans", []), ("source", "target", "source_offset", "target_offset", "label", "line", "head")),
        "activations": keyed(model.get("anchored_boxes", []), ("owner", "offset", "width", "height", "fill", "stroke")),
        "theme": model.get("theme"),
    }


def evidence(directory, objective, profile):
    svg = directory / "diagram.svg"
    geom = directory / "diagram.json"
    model = read(geom)
    scan = diagram_scan.scan(svg, geom)
    routes = {r["id"]: r for r in scan["routes"]}
    junctions = defaultdict(list)
    spines = {}
    for edge in model["edges"]:
        points = edge["points"]
        for node, role, point in ((edge["source"], "out", points[0]), (edge["target"], "in", points[-1])):
            junctions[(node, role)].append((edge["id"], tuple(round(v, 6) for v in point)))
        spines[edge["id"]] = [("M", *points[0]), *(("L", *p) for p in points[1:])]
    target = objective["id"]
    if objective["metric"] == "arrival_separation":
        tips = [point for _, point in junctions.get((target, "in"), [])]
        if len(tips) < 2:
            raise ValueError(f"{target}: arrival_separation needs at least two incoming connectors")
        value = min(math.dist(a, b) for i, a in enumerate(tips) for b in tips[i + 1:])
    else:
        if target not in routes:
            raise ValueError(f"Unknown route: {target}")
        value = routes[target][METRICS[objective["metric"]]]
        if value is None:
            raise ValueError(f"{target}: cannot measure this objective on the supplied routing spine")
    reading = diagram_reading.assess(svg, geom, profile) if profile is not None else None
    if reading is not None:
        reading["inputs"] = {"svg": svg.name, "geometry": geom.name}
        write(directory / "reading.json", reading)
    write(directory / "scan.json", scan)
    shared = {(owner, role, *sorted((edge1, edge2))) for (owner, role), ends in junctions.items()
              for (edge1, p), (edge2, q) in combinations(ends, 2) if p == q}
    shared_lengths, shared_errors = Counter(), Counter()
    for run in scan["shared_runs"]:
        pair = tuple(sorted(run["edge_ids"]))
        shared_lengths[pair] += run["length_pt"]
        shared_errors[pair] += run.get("length_error_pt", 0)
    return {"value": value, "crossings": crossings(spines),
            "visible_crossings": Counter(tuple(sorted(c["edge_ids"])) for c in scan["crossings"]),
            "shared_lengths": shared_lengths, "shared_errors": shared_errors, "shared_ends": shared,
            "uncertain_pairs": {tuple(sorted(ids)) for ids in scan["coverage"]["uncertain_curve_pairs"]},
            "routes": {k: r["length_pt"] for k, r in routes.items()},
            "checks": {(c["metric"], c["id"]): c["status"] for c in reading["checks"]} if reading else {},
            "model": model}


def regressions(before, after, protected):
    issues = []
    a, b = before["model"], after["model"]
    if meaning(a) != meaning(b):
        issues.append("A label, directed relationship, group, size or paint changed")
    existing = {c["id"]: c for c in b.get("constraints", [])}
    for constraint in a.get("constraints", []):
        if existing.get(constraint["id"]) != constraint:
            issues.append(f"Constraint {constraint['id']} changed")
    for old, new in zip(sorted(a["nodes"], key=lambda n: n["id"]), sorted(b["nodes"], key=lambda n: n["id"])):
        axes = old.get("pin_axes", 3 if old["pinned"] else 0)
        new_axes = new.get("pin_axes", 3 if new["pinned"] else 0)
        for index, axis in enumerate(("x", "y")):
            if axes & (1 << index) and (not new_axes & (1 << index) or abs(old[axis] - new[axis]) > EPS):
                issues.append(f"{old['id']}: baseline {axis} pin lost")
    if after["crossings"] > before["crossings"]:
        issues.append("More proper orthogonal spine crossings")
    for pair, count in sorted(after["visible_crossings"].items()):
        if count > before["visible_crossings"][pair]:
            issues.append(f"{pair[0]} / {pair[1]}: more crossings between drawn paths")
    for pair, length in sorted(after["shared_lengths"].items()):
        uncertainty = before["shared_errors"][pair] + after["shared_errors"][pair]
        if length - before["shared_lengths"][pair] > uncertainty + EPS:
            issues.append(f"{pair[0]} / {pair[1]}: longer shared stroke")
    for pair in sorted(after["uncertain_pairs"] - before["uncertain_pairs"]):
        issues.append(f"{pair[0]} / {pair[1]}: route contact became unresolved")
    for owner, role, left, right in sorted(after["shared_ends"] - before["shared_ends"]):
        issues.append(f"{owner}: {left} and {right} now share an {role} attachment")
    for edge, allowance in protected.items():
        if after["routes"].get(edge, math.inf) > before["routes"][edge] + allowance + EPS:
            issues.append(f"{edge}: exceeds protected route growth of {allowance:g} pt")
    for key, status in before["checks"].items():
        compared = after["checks"].get(key, "unmeasured")
        if (status == "pass" and compared != "pass") or (status == "fail" and compared == "unmeasured"):
            issues.append(f"{key[0]} / {key[1]}: {status} to {compared}")
    for key in after["checks"].keys() - before["checks"].keys():
        if after["checks"][key] == "fail":
            issues.append(f"{key[0]} / {key[1]}: new failing reading check")
    return issues


def comparison_sheet(stage, objective, first_value, last_value):
    directories = (stage / "baseline", stage / "selected")
    view = common_viewport([read(d / "diagram.json") for d in directories])
    # Stack the drawings in the same world viewport for reading at document width.
    width = 960
    scale = min((width - 48) / view[2], 540 / view[3])
    plot_width, plot_height = scale * view[2], scale * view[3]
    row_height = plot_height + 64
    height = 24 + 2 * row_height
    ET.register_namespace("", NAMESPACE)
    sheet = ET.Element(SVG + "svg", {"viewBox": f"0 0 {width} {height:g}", "width": str(width),
                                    "height": f"{height:g}", "role": "img", "aria-labelledby": "sheet-title",
                                    "font-family": "system-ui, sans-serif"})
    ET.SubElement(sheet, SVG + "title", {"id": "sheet-title"}).text = f"Comparison for {objective['id']}"
    ET.SubElement(sheet, SVG + "rect", {"width": "100%", "height": "100%", "fill": "#ffffff"})
    metric = objective["metric"].replace("_", " ")
    for i, (d, value) in enumerate(zip(directories, (first_value, last_value))):
        y = 32 + i * row_height
        label(sheet, 24, y, ("Original", "Selected")[i], 21, "#172b3b", 650)
        label(sheet, 140, y, f"{objective['id']}  ·  {metric}  {value:,.1f} pt", 15, "#466175", 500)
        place(sheet, ET.parse(d / "diagram.svg").getroot(), d.name, (width - plot_width) / 2, y + 12, plot_width, view)
    ET.ElementTree(sheet).write(stage / "comparison.svg", encoding="utf-8", xml_declaration=True)


def improve(source, spec, output, rxvm, replay_image, *, limit=6, profile=None):
    validate_task(spec)
    if not 1 <= limit <= 16:
        raise ValueError("Candidate limit must be between 1 and 16")
    output = Path(output)
    if output.exists():
        raise ValueError(f"Choose a new output directory: {output}")
    output.parent.mkdir(exist_ok=True, parents=True)
    objective = spec["objective"]
    bigger = objective["metric"] == "arrival_separation"
    with tempfile.TemporaryDirectory(dir=output.parent) as scratch:
        stage = Path(scratch) / "result"
        stage.mkdir()
        baseline = stage / "baseline"
        diagram_edits.render(source, baseline, rxvm, replay_image)
        first = evidence(baseline, objective, profile)
        if "intent" in spec:
            validate_intent(spec["intent"], objective, first["model"])
        protected = spec.get("protect_routes", {})
        if protected.keys() - first["routes"].keys():
            raise ValueError("Unknown protected route")
        requests = spec["candidates"] if "candidates" in spec else suggest(first["model"], objective)
        winner, value, results = baseline, first["value"], []
        for index, request in enumerate(requests[:limit], 1):
            directory = Path(scratch) / f"candidate-{index}"
            result = {"index": index, "request": request}
            try:
                diagram_edits.branch(baseline / "editable.json", request, directory, rxvm, replay_image)
                measured = evidence(directory, objective, profile)
                reasons = regressions(first, measured, protected)
                result.update(value_pt=measured["value"], spine_crossings=measured["crossings"], regressions=reasons,
                              protected_lengths_pt={key: measured["routes"][key] for key in protected})
                change = measured["value"] - value if bigger else value - measured["value"]
                if not reasons and change > EPS:
                    winner, value = directory, measured["value"]
            except ValueError as exc:
                result["error"] = str(exc)
            results.append(result)
        selected = 0 if winner == baseline else int(winner.name.split("-")[-1])
        shutil.copytree(winner, stage / "selected")
        comparison_sheet(stage, objective, first["value"], value)
        if not bigger:
            for directory in (baseline, stage / "selected"):
                diagram_scan.inspect(directory / "diagram.svg", directory / "diagram.json",
                                     edge=objective["id"], output=directory / "trace.svg")
        report = {"version": 1, "task": spec["task"], "objective": objective,
                  "units": "pt", "direction": "maximise" if bigger else "minimise",
                  "baseline_value_pt": first["value"], "selected_value_pt": value,
                  "selected_index": selected, "baseline_spine_crossings": first["crossings"],
                  "baseline_protected_lengths_pt": {k: first["routes"][k] for k in protected},
                  "candidate_limit": limit, "available_candidates": len(requests), "candidates": results,
                  "selected": "selected/diagram.svg", "comparison": "comparison.svg",
                  "editable": "selected/editable.json", "replay": "selected/replay.json"}
        if "intent" in spec:
            report["intent"] = spec["intent"]
        write(stage / "decision.json", report)
        stage.rename(output)
    return report


def bind(commands):
    p = commands.add_parser("improve", help="Try bounded edits for a reading task; keep the baseline on a tie.")
    p.add_argument("source", type=Path, help="Editable v1 source or supported native geometry")
    p.add_argument("task", type=Path, help="JSON: version 1, task, objective {metric,id}, optional candidates/protect_routes")
    p.add_argument("output", type=Path, help="New directory for baseline, selected source, replay and decision.json")
    p.add_argument("--profile", type=Path, help="Display-size reading profile; preserve the baseline's passing checks")
    p.add_argument("--limit", type=int, default=6, help="Maximum candidate branches (1–16, default 6)")
    p.add_argument("--rxvm", type=Path, default=os.environ.get("DIAGRAM_RXVM"))
    p.add_argument("--replay-image", type=Path, default=os.environ.get("DIAGRAM_REPLAY_IMAGE"))
    def run(args):
        if not args.rxvm or not args.replay_image:
            raise ValueError("Set DIAGRAM_RXVM and DIAGRAM_REPLAY_IMAGE or use the configured crexx-diagram command")
        return improve(args.source, read(args.task), args.output, args.rxvm, args.replay_image,
                       limit=args.limit, profile=read(args.profile) if args.profile else None)
    p.set_defaults(handler=run)
