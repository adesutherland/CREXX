#!/usr/bin/env python3
"""Show how two weights move the same service diagram toward one target."""

import argparse
from copy import deepcopy
from html import escape
import json
from math import hypot, isclose
from pathlib import Path
import xml.etree.ElementTree as ET

from refinement_gallery import SVG_NAMESPACE, TOLERANCE, common_viewport, crossings


CASES = ("original", "weak", "strong")
ORIGIN_COLOUR = "#475569"
TARGET_COLOUR = "#92400e"
ROUTE_COLOUR = "#0b7667"
ORIGIN_DASHES = "6 4"
TARGET_DASHES = "1 4"


def close(a, b):
    return isclose(a, b, rel_tol=0, abs_tol=TOLERANCE)


def square_path(path):
    """Keep endpoints and bends, omitting redundant points on straight runs."""
    points = []
    for index, (command, x, y) in enumerate(path):
        if command != ("L" if index else "M"):
            raise ValueError("Expected an absolute square connector path")
        if points and close(points[-1][0], x) and close(points[-1][1], y):
            continue
        if len(points) >= 2:
            (ax, ay), (bx, by) = points[-2:]
            horizontal = close(ay, by) and close(by, y) and min(ax, x) <= bx <= max(ax, x)
            vertical = close(ax, bx) and close(bx, x) and min(ay, y) <= by <= max(ay, y)
            if horizontal or vertical:
                points.pop()
        points.append((x, y))
    return [("L" if index else "M", x, y) for index, (x, y) in enumerate(points)]


def same_path(before, after):
    return len(before) == len(after) and all(
        close(x0, x1) and close(y0, y1)
        for (_, x0, y0), (_, x1, y1) in zip(before, after)
    )


def element(parent, name, attributes, content=None):
    child = ET.SubElement(parent, f"{{{SVG_NAMESPACE}}}{name}", {
        key: str(value) for key, value in attributes.items()
    })
    child.text = content
    return child


def text(parent, x, y, content, size=16, *, bold=False, align="start"):
    element(parent, "text", {
        "x": x, "y": y, "font-size": size, "font-weight": "600" if bold else "400",
        "text-anchor": align,
    }, content)


def guide(parent, x1, y1, x2, y2, colour, dashes):
    element(parent, "line", {
        "x1": x1, "y1": y1, "x2": x2, "y2": y2, "stroke": colour,
        "stroke-width": 1.6, "stroke-dasharray": dashes, "stroke-linecap": "round",
    })


def case_label(case, layouts):
    if case == "original":
        return "Original dot"
    return f"{case.capitalize()} · Weight {layouts[case]['preference']['weight']:g}"


def signed(value):
    return "0" if close(value, 0) else f"{value:+g}"


def emphasize_changed_routes(diagram, case, changed, *, stroke_width="2"):
    """Keep marker references local to this panel and emphasize its changed routes."""
    if changed:
        defs = diagram.find(f"{{{SVG_NAMESPACE}}}defs")
        arrow = deepcopy(defs.find(f"{{{SVG_NAMESPACE}}}marker[@id='arrow']"))
        arrow.set("id", "changed-arrow")
        arrow.find(f"{{{SVG_NAMESPACE}}}path").set("fill", ROUTE_COLOUR)
        defs.append(arrow)
    for item in diagram.iter():
        item_id = item.get("id")
        if item_id:
            item.set("id", f"{case}-{item_id}")
        marker = item.get("marker-end")
        if marker:
            item.set("marker-end", marker.replace("url(#", f"url(#{case}-"))
        if item.tag == f"{{{SVG_NAMESPACE}}}path" and item.get("data-id") in changed:
            item.attrib.update({"stroke": ROUTE_COLOUR, "stroke-width": stroke_width,
                                "marker-end": f"url(#{case}-changed-arrow)"})


def overview(directory, snapshots, layouts, nodes, movements, target, residuals, gap, changed):
    left, top, width, height = map(float, common_viewport(snapshots))
    canvas_width = 760
    scale = 712 / width
    graph_height = scale * height
    card_height = graph_height + 54
    canvas_height = round(120 + len(CASES) * (card_height + 12))
    canvas = ET.Element(f"{{{SVG_NAMESPACE}}}svg", {
        "viewBox": f"0 0 {canvas_width} {canvas_height}",
        "width": str(canvas_width), "height": str(canvas_height),
        "role": "img", "aria-labelledby": "title description",
        "font-family": "system-ui, sans-serif", "fill": "#172638",
    })
    element(canvas, "title", {"id": "title"}, "A soft target for Worker")
    element(canvas, "desc", {"id": "description"},
            "Original dot and two preference-weight layouts on a shared coordinate scale. "
            "Cache and Worker are highlighted. The dashed line marks their original left edge. "
            "The dotted line marks the target for Worker's left edge. Teal connectors changed path. "
            + " ".join(
                f"{case_label(case, layouts)} moves Worker {signed(movements[case]['worker'][0])} "
                f"points horizontally, leaving {residuals[case]:g} points to the target." for case in CASES
            ))
    element(canvas, "rect", {"width": canvas_width, "height": canvas_height, "fill": "#f1f5f9"})
    text(canvas, 24, 42, "A soft target for Worker", 30, bold=True)
    text(canvas, 24, 70, f"Cache follows Worker with a {gap:g} pt gap. API stays pinned.")
    guide(canvas, 24, 96, 51, 96, ORIGIN_COLOUR, ORIGIN_DASHES)
    text(canvas, 60, 101, "Original left edge")
    guide(canvas, 223, 96, 250, 96, TARGET_COLOUR, TARGET_DASHES)
    text(canvas, 259, 101, "Target left edge")
    element(canvas, "line", {"x1": 421, "y1": 96, "x2": 448, "y2": 96,
                             "stroke": ROUTE_COLOUR, "stroke-width": 2})
    text(canvas, 457, 101, "Changed route")

    original_x = nodes["original"]["worker"]["x"]
    guide_top = min(group["cache"]["y"] for group in nodes.values()) - 9
    guide_bottom = max(group["worker"]["y"] + group["worker"]["height"] for group in nodes.values()) + 9
    for index, case in enumerate(CASES):
        y = 116 + index * (card_height + 12)
        element(canvas, "rect", {
            "x": 12, "y": y, "width": 736, "height": card_height,
            "rx": 12, "fill": "#ffffff", "stroke": "#cbd5e1",
        })
        text(canvas, 26, y + 29, case_label(case, layouts), 20, bold=True)
        dx = movements[case]["worker"][0]
        text(canvas, 734, y + 29, f"Worker Δx {signed(dx)} pt  ·  {residuals[case]:g} pt from target",
             align="end")

        diagram = ET.parse(directory / f"preference-{case}.svg").getroot()
        plot = element(canvas, "g", {
            "transform": f"translate(24 {y + 42}) scale({scale}) translate({-left} {-top})",
        })
        guide(plot, original_x, guide_top, original_x, guide_bottom, ORIGIN_COLOUR, ORIGIN_DASHES)
        guide(plot, target[0], guide_top, target[0], guide_bottom, TARGET_COLOUR, TARGET_DASHES)
        emphasize_changed_routes(diagram, case, changed[case])
        for item in diagram.iter():
            if item.tag == f"{{{SVG_NAMESPACE}}}text":
                item.set("font-size", "16")
            if item.tag == f"{{{SVG_NAMESPACE}}}g" and item.get("data-id") in ("worker", "cache"):
                box = item.find(f"{{{SVG_NAMESPACE}}}rect")
                box.attrib.update({"fill": "#d6f4ee", "stroke": "#0f766e", "stroke-width": "2"})
        plot.extend(diagram)
    return canvas


def page(layouts, nodes, movements, changed, counts, gap, residuals):
    labels = {case: case_label(case, layouts) for case in CASES}
    headings = "".join(
        f'<th scope="colgroup" colspan="2">{labels[case]}</th>' for case in CASES
    )
    movement_rows = []
    for node, info in nodes["original"].items():
        values = "".join(f"<td>{signed(delta)}</td>" for case in CASES for delta in movements[case][node])
        label = escape(info["label"]) + (" (pinned)" if info["pinned"] else "")
        movement_rows.append(f'<tr><th scope="row">{label}</th>{values}</tr>')
    route_rows = []
    for case in CASES:
        routes = ", ".join(f"<code>{escape(name)}</code>" for name in changed[case])
        route_rows.append(f'<tr><th scope="row">{labels[case]}</th>'
                          f'<td>{routes or "None"}</td><td>{counts[case]}</td></tr>')
    links = "".join(
        f'<li>{label} <a href="preference-{case}.svg" aria-label="{label} SVG">SVG</a> '
        f'<a href="preference-{case}.json" aria-label="{label} JSON">JSON</a></li>'
        for case, label in labels.items()
    )
    outcome = " ".join(f"{labels[case]}, Worker x movement {signed(movements[case]['worker'][0])} "
                       f"points and {residuals[case]:g} points from target." for case in CASES)
    return f"""<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>A soft target for Worker</title>
<style>
  body {{ max-width: 54rem; margin: 0 auto; padding: 1.25rem; color: #172638; font: 1rem/1.5 system-ui, sans-serif }}
  h1 {{ line-height: 1.2 }}
  img {{ display: block; width: 100%; height: auto }}
  figure {{ margin: 1.25rem 0 }}
  figcaption {{ margin-top: .5rem }}
  a {{ color: #164e90 }}
  table {{ width: 100%; margin: 1.25rem 0; border-collapse: collapse; font-variant-numeric: tabular-nums }}
  caption {{ text-align: left; font-size: 1.2rem; font-weight: 600; margin-bottom: .4rem }}
  th, td {{ text-align: left; padding: .35rem .4rem; border-bottom: 1px solid #cbd5e1 }}
  .move td {{ text-align: right }}
  .move thead th {{ text-align: center }}
  a + a {{ margin-left: .5rem }}
</style>
<main>
  <h1>A soft target for Worker</h1>
  <p>Both weights start from the same dot layout. The requested position is
  {residuals["original"]:g} points to the right of Worker. API is pinned, and Cache and Worker
  stay horizontally aligned with a {gap:g}-point edge gap.</p>
  <figure>
    <img src="preference-comparison.svg" alt="Three layouts on a shared coordinate scale. The dashed line shows the
    original left edge, the dotted line shows the target, and the highlighted boxes show Cache and Worker.
    Teal connectors changed path. {outcome}">
    <figcaption><a href="preference-comparison.svg">Open the full-size comparison SVG</a></figcaption>
  </figure>
  <table class="move">
    <caption>Movement from original dot, in points</caption>
    <colgroup></colgroup><colgroup span="2"></colgroup><colgroup span="2"></colgroup><colgroup span="2"></colgroup>
    <thead><tr><th scope="col" rowspan="2">Node</th>{headings}</tr>
    <tr>{'<th scope="col">Δx</th><th scope="col">Δy</th>' * len(CASES)}</tr></thead>
    <tbody>{''.join(movement_rows)}</tbody>
  </table>
  <p>Positive Δx is right. Positive Δy is down.</p>
  <table>
    <caption>Connector paths</caption>
    <thead><tr><th scope="col">Layout</th><th scope="col">Changed from original</th>
    <th scope="col">Proper crossings</th></tr></thead>
    <tbody>{''.join(route_rows)}</tbody>
  </table>
  <p>A proper crossing is strictly inside two perpendicular segments of different connectors.</p>
  <h2>Source diagrams and geometry</h2>
  <ul>{links}</ul>
</main>
</html>
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compare_directory", type=Path)
    directory = parser.parse_args().compare_directory
    snapshots = {case: json.loads((directory / f"preference-{case}.json").read_text(encoding="utf-8"))
                 for case in CASES}
    layouts = {case: snapshot["layout"] for case, snapshot in snapshots.items()}
    nodes = {case: {node["id"]: node for node in snapshot["nodes"]} for case, snapshot in snapshots.items()}
    paths = {case: {edge["id"]: square_path(edge["path"]) for edge in snapshot["edges"]}
             for case, snapshot in snapshots.items()}
    reference = layouts["original"]
    target = layouts["weak"]["preference"]["target"]
    for case in CASES:
        if (any(layouts[case][key] != reference[key] for key in ("document_id", "revision", "seed", "use_previous"))
                or not reference["use_previous"] or nodes[case].keys() != nodes["original"].keys()
                or paths[case].keys() != paths["original"].keys()):
            raise ValueError(f"{case}: expected the same document revision, previous-position settings and graph")
        if case != "original" and (layouts[case]["preference"]["node"] != "worker"
                                   or layouts[case]["preference"]["target"] != target):
            raise ValueError(f"{case}: expected one shared target for Worker")

    movements = {}
    for case, current in nodes.items():
        movements[case] = {
            node: (current[node]["x"] - before["x"], current[node]["y"] - before["y"])
            for node, before in nodes["original"].items()
        }
    original = nodes["original"]["worker"]
    residuals = {case: layouts[case]["preference"]["residual"] for case in CASES[1:]}
    residuals["original"] = hypot(target[0] - original["x"], target[1] - original["y"])
    changed = {case: [edge for edge, path in paths[case].items()
                      if not same_path(paths["original"][edge], path)] for case in CASES}
    counts = {case: crossings(paths[case]) for case in CASES}
    gap = next(relation["gap"] for relation in snapshots["original"]["constraints"]
               if relation["upper"] == "cache" and relation["lower"] == "worker")
    ET.register_namespace("", SVG_NAMESPACE)
    svg = overview(directory, snapshots, layouts, nodes, movements, target, residuals, gap, changed)
    ET.ElementTree(svg).write(directory / "preference-comparison.svg", encoding="utf-8")
    (directory / "preference-comparison.html").write_text(
        page(layouts, nodes, movements, changed, counts, gap, residuals), encoding="utf-8",
    )


if __name__ == "__main__":
    main()
