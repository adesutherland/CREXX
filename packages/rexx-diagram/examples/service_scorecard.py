"""Score the two controlled Service comparisons with the executable Rexx profile."""

import argparse
import json
from math import ceil
from pathlib import Path
import xml.etree.ElementTree as ET

from authoring_gallery import SVG, NAMESPACE, SECONDARY, element, label, place
from diagram_scorecard import score_diagram


CASES = ("Compact", "Adaptive", "Daylight", "Midnight")
GROUPS = (("required", "Required constraints"), ("composition", "Composition"),
          ("traceability", "Traceability"), ("palette", "Palette coherence"))
MEASURES = (("track-clearance", "Connector stroke gap", "pt"),
            ("frame-clearance", "Cache / frame clearance", "pt"),
            ("separate-arrivals", "Database arrival separation", "pt"),
            ("label-contrast", "Lowest node-label contrast", ":1"))
CLEARANCES = (("track-clearance", "A", "Cache and Worker routes to Database"),
              ("frame-clearance", "B", "Cache route and Service east border"))
CLEARANCE_COLORS = {"Daylight": ("#59358E", "#99541E"), "Midnight": ("#D5BBFF", "#FFC282")}


def render_signature(svg, *, routing):
    """Only edge path coordinates or opaque RGB paint may vary within the respective pair."""
    def signature(node):
        ignored = {"d"} if routing and node.tag == SVG + "path" and "data-id" in node.attrib else set()
        attrs = tuple(sorted((key, value) for key, value in node.attrib.items() if key not in ignored
                             and (routing or key not in ("fill", "stroke") or not value.startswith("#"))))
        return node.tag, attrs, (node.text or "").strip(), tuple(signature(child) for child in node)
    return signature(svg)


def check_pair(drawings, models, *, routing):
    first, second = models
    edge_fields = ("id", "source", "source_port", "target", "target_port")
    endpoints = [[tuple(edge[key] for key in edge_fields) for edge in model["edges"]] for model in models]
    if endpoints[0] != endpoints[1] or any(first[k] != second[k] for k in ("bounds", "constraints", "containers")):
        raise ValueError("Comparison inputs must have the same attachments, viewport and constraints")
    if routing:
        if (first["nodes"] != second["nodes"] or first["connector_style"] != second["connector_style"]
                or [m["connector_spacing"] for m in models] != ["compact", "adaptive"]):
            raise ValueError("Expected compact/adaptive routing with fixed nodes")
    else:
        routes = [[{key: value for key, value in edge.items() if key != "stroke"}
                   for edge in model["edges"]] for model in models]
        if routes[0] != routes[1] or first.get("theme") == second.get("theme"):
            raise ValueError("Expected two different palettes on identical routes")
    if render_signature(drawings[0], routing=routing) != render_signature(drawings[1], routing=routing):
        raise ValueError("Rendered drawings also differ outside the intended comparison")


def group_text(summary):
    if summary["unmeasured"]:
        return f'{summary["passed"]}/{summary["total"]} ({summary["unmeasured"]} N/M)'
    return f'{summary["passed"]}/{summary["total"]}'


def measured_text(value, unit):
    if value is None:
        return "N/M"
    number = f"{value:.2f}".rstrip("0").rstrip(".")
    return number + (unit if unit == ":1" else " " + unit)


def write_svg(canvas, output):
    ET.register_namespace("", NAMESPACE)
    ET.ElementTree(canvas).write(output, encoding="utf-8", xml_declaration=True)


def draw_scorecard(results, drawings, models, output):
    width = 1060
    canvas = ET.Element(SVG + "svg", {"width": str(width), "height": "613", "viewBox": f"0 0 {width} 613",
                        "font-family": "system-ui,sans-serif", "role": "img", "aria-labelledby": "score-title"})
    element(canvas, "title", {"id": "score-title"}, "Service scorecard for routing and colour")
    element(canvas, "rect", {"width": "100%", "height": "100%", "fill": "#FFFFFF"})
    first = results[CASES[0]]
    stats = first["complexity"]
    label(canvas, 24, 42, "Service scorecard", 30)
    label(canvas, 840, 40, first["profile"], 17, "#53697A")
    label(canvas, 24, 72, f'{stats["nodes"]} nodes   ·   {stats["edges"]} connectors   ·   '
          f'{stats["containers"]} container   ·   maximum fan-out {stats["max_fan_out"]}   ·   '
          f'nesting depth {stats["max_nesting_depth"]}', 15, "#425A6A", 400)
    columns = [268, 464, 672, 868]
    for x, title in ((columns[0], "Routing"), (columns[2], "Colour")):
        label(canvas, x, 106, title, 16, "#2A6269")
        element(canvas, "line", {"x1": x, "x2": x + 364, "y1": 113, "y2": 113, "stroke": "#B4CCD0"})
    for i, name in enumerate(CASES):
        x = columns[i]
        label(canvas, x, 139, name, 19)
        # Routing previews include the two vertical tracks beside Service. The palette previews
        # show the Database paint role. Both crops are common within their comparison pair.
        node = next(n for n in models[i]["nodes"] if n["id"] == ("cache" if i < 2 else "db"))
        if i < 2:
            view = (node["x"] + node["width"] - 31, node["y"] + node["height"] / 2 - 29, 100, 44)
        else:
            view = (node["x"] - 10, node["y"] - 6, node["width"] + 20, node["height"] + 12)
        place(canvas, drawings[i], name.lower(), x, 150, 160, view)
    for index, (key, title) in enumerate(GROUPS):
        y = 260 + index * 32
        label(canvas, 24, y, title, 16)
        for x, name in zip(columns, CASES):
            group = results[name]["groups"][key]
            color = "#946323" if group["failed"] else "#1B5E56" if group["passed"] == group["total"] else "#466175"
            label(canvas, x, y, group_text(group), 17, color)
    element(canvas, "line", {"x1": 24, "x2": width - 24, "y1": 375, "y2": 375, "stroke": "#DCE5EA"})
    label(canvas, 24, 407, "Measurements", 18)
    for i, (rule_id, title, unit) in enumerate(MEASURES):
        y = 439 + i * 27
        label(canvas, 24, y, title, 15, "#425A6A", 400)
        for x, name in zip(columns, CASES):
            rule = next(row for row in results[name]["rules"] if row["id"] == rule_id)
            label(canvas, x, y, measured_text(rule["value"], unit), 16)
    label(canvas, 24, 562, "Scores count passing rules in each group. Compare within each pair.", 15, "#425A6A", 400)
    label(canvas, 24, 584, "N/M = unmeasured. Stroke gaps use straight parallel runs in both square and rounded routes.",
          14, "#425A6A", 400)
    write_svg(canvas, output)


def badge(canvas, x, y, key, fill, text_fill, radius):
    element(canvas, "circle", {"cx": x, "cy": y, "r": radius, "fill": fill})
    element(canvas, "text", {"x": x, "y": y + radius / 2, "text-anchor": "middle",
                             "font-size": radius * 1.4, "font-weight": 700, "fill": text_fill}, key)


def gap_marker(overlay, rule, key, color, badge_ink):
    run = rule["evidence"]["limiting_run"]
    widths = (run["stroke_widths"] if rule["id"] == "track-clearance"
              else (run["edge_stroke_width"], run["frame_stroke_width"]))
    (first_track, first_width), (second_track, second_width) = sorted(zip(run["track_coordinates"], widths))
    first, second = sorted((first_track + first_width / 2, second_track - second_width / 2))
    low, high = run["interval"]
    along, across = (low + high) / 2, (first + second) / 2

    def xy(across, along):
        return (across, along) if run["axis"] == "y" else (along, across)

    def path(*coordinates):
        return "M" + " L".join(f"{x:g} {y:g}" for x, y in (xy(*point) for point in coordinates))

    group = element(overlay, "g", {"data-rule": rule["id"]})
    x, y = xy(first, low)
    width, height = xy(second - first, high - low)
    element(group, "rect", {"data-part": "parallel-run", "x": x, "y": y, "width": width, "height": height,
                            "fill": color, "fill-opacity": 0.18})
    ends = " ".join(path((first, end), (second, end)) for end in (low, high))
    element(group, "path", {"d": ends, "stroke": color, "stroke-width": 0.8, "stroke-dasharray": "1.4 1.4"})

    # Put the badges at opposite ends, in the open space next to the measured runs.
    badge_at = (across - 2, high + 11) if key == "A" else (across, low - 11)
    element(group, "path", {"d": path((across, along), badge_at), "stroke": color, "stroke-width": 0.7})
    element(group, "path", {"data-part": "stroke-gap", "d": path((first, along), (second, along)),
                            "stroke": color, "stroke-width": 1.0})
    tip_length = min(3, (second - first) / 3)
    for face, stem in ((first, first + tip_length), (second, second - tip_length)):
        element(group, "path", {"d": path((face, along), (stem, along - 1.9), (stem, along + 1.9)) + " Z",
                                "fill": color})
    badge(group, *xy(*badge_at), key, color, badge_ink, 6)


def draw_rounded_clearance(results, drawings, model, output):
    width, margin, panel_width = 1060, 24, 496
    columns = (margin, width - margin - panel_width)
    frame = next(box for box in model["containers"] if box["id"] == "service")
    db = next(node for node in model["nodes"] if node["id"] == "db")
    left, top = frame["x"] - 12, db["y"] - 12
    view = (left, top, db["x"] + db["width"] + 14 - left, frame["y"] + frame["height"] + 10 - top)

    rules = {theme: {rule["id"]: rule for rule in results[theme]["rules"]} for theme in CASES[2:]}
    readings = {}
    for rule_id, _, _ in CLEARANCES:
        rule = rules["Daylight"][rule_id]
        run = rule["evidence"].get("limiting_run")
        if run is None:
            readings[rule_id] = "N/M · No measurable parallel run"
        else:
            gap = measured_text(rule["value"], "pt")
            length = measured_text(run["projected_length"], "pt")
            readings[rule_id] = f"{gap} stroke gap over a {length} parallel run"

    canvas = ET.Element(SVG + "svg", {"font-family": "system-ui,sans-serif", "role": "img",
                                       "aria-labelledby": "rounded-title", "aria-describedby": "rounded-description"})
    title = "Clearance on rounded Database routes"
    element(canvas, "title", {"id": "rounded-title"}, title)
    descriptions = " ".join(f"{key}. {subject}. {readings[rule_id]}." for rule_id, key, subject in CLEARANCES)
    element(canvas, "desc", {"id": "rounded-description"},
            f"The same Service diagram crop and scale in Daylight and Midnight. {descriptions} "
            "The shaded bands show the lengths of the parallel runs.")
    element(canvas, "rect", {"width": "100%", "height": "100%", "fill": "#FFFFFF"})
    label(canvas, margin, 43, title, 30, weight=700)
    label(canvas, margin, 72, "Measured between the edges of the strokes on straight parallel runs.", 16, SECONDARY, 400)

    for x, theme, drawing in zip(columns, CASES[2:], drawings):
        label(canvas, x, 110, theme, 18)
        overlay = ET.Element(SVG + "g", {"data-theme": theme.lower()})
        for (rule_id, key, _), color in zip(CLEARANCES, CLEARANCE_COLORS[theme]):
            rule = rules[theme][rule_id]
            if "limiting_run" in rule["evidence"]:
                gap_marker(overlay, rule, key, color, "#FFFFFF" if theme == "Daylight" else "#101D2A")
        bottom = place(canvas, drawing, f"{theme.lower()}-clearance", x, 122, panel_width, view, overlay=overlay)

    for x, (rule_id, key, subject), color in zip(columns, CLEARANCES, CLEARANCE_COLORS["Daylight"]):
        badge(canvas, x + 10, bottom + 31, key, color, "#FFFFFF", 10)
        label(canvas, x + 30, bottom + 36, subject, 17)
        label(canvas, x + 30, bottom + 60, readings[rule_id], 16, SECONDARY, 400)

    label(canvas, margin, bottom + 91, "Shading shows each run’s length. Clearance at a rounded bend is measured separately.",
          14, SECONDARY, 400)
    height = ceil(bottom + 110)
    canvas.attrib.update({"width": str(width), "height": str(height), "viewBox": f"0 0 {width} {height}"})
    write_svg(canvas, output)


def generate(compare_directory, authoring_directory, output_directory):
    profile = json.loads((output_directory / "service-profile.json").read_text(encoding="utf-8"))
    stems = [compare_directory / f"spacing-db-{name.lower()}" for name in CASES[:2]]
    stems.extend(authoring_directory / f"service-{name.lower()}" for name in CASES[2:])
    drawings = [ET.parse(stem.with_suffix(".svg")).getroot() for stem in stems]
    models = [json.loads(stem.with_suffix(".json").read_text(encoding="utf-8")) for stem in stems]
    check_pair(drawings[:2], models[:2], routing=True)
    check_pair(drawings[2:], models[2:], routing=False)
    results = {name: score_diagram(profile, stem.with_suffix(".svg"), stem.with_suffix(".json"))
               for name, stem in zip(CASES, stems)}
    if any(report["complexity"] != results["Compact"]["complexity"] for report in results.values()):
        raise ValueError("The four Service cases must have the same structural complexity")
    draw_scorecard(results, drawings, models, output_directory / "service-scorecard.svg")
    draw_rounded_clearance(results, drawings[2:], models[2], output_directory / "database-rounded-clearance.svg")
    output = {"profile": profile["id"], "pairs": [list(CASES[:2]), list(CASES[2:])], "cases": results}
    (output_directory / "service-scorecard.json").write_text(
        json.dumps(output, indent=2, allow_nan=False, ensure_ascii=False) + "\n", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("compare_directory", "authoring_directory", "output_directory"):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    try:
        generate(args.compare_directory, args.authoring_directory, args.output_directory)
    except (OSError, ValueError, ET.ParseError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")
