#!/usr/bin/env python3
"""Compare the actual service diagram before and after moving its container."""

import argparse
from html import escape
import json
from math import ceil
from pathlib import Path
import xml.etree.ElementTree as ET

from preference_gallery import (
    ROUTE_COLOUR, element, emphasize_changed_routes, guide, same_path, signed, square_path, text,
)
from refinement_gallery import SVG_NAMESPACE, common_viewport, crossings


PHASES = ("before", "after")
SERVICE = "service"
FRAME_COLOUR = "#1e5581"
FORMER_COLOUR = "#92400e"
FORMER_DASHES = "6 4"
PORT_COLOUR = "#172638"


def model_index(items):
    return {item["id"]: item for item in items}


def displacement(before, after):
    return after["x"] - before["x"], after["y"] - before["y"]


def graph(plot, directory, phase, frame, nodes, changed, former):
    diagram = ET.parse(directory / f"container-{phase}.svg").getroot()
    emphasize_changed_routes(diagram, phase, changed, stroke_width="2.5")
    for label in diagram.iter(f"{{{SVG_NAMESPACE}}}text"):
        label.set("font-size", "16")

    frame_group = diagram.find(f"{{{SVG_NAMESPACE}}}g[@data-id='{SERVICE}']")
    if frame_group is None:
        raise ValueError(f"container-{phase}.svg: missing Service frame")
    box = frame_group.find(f"{{{SVG_NAMESPACE}}}rect")
    box.attrib.update({"fill": "#e9f2fb", "stroke": FRAME_COLOUR, "stroke-width": "1.7"})
    for label in frame_group.iter(f"{{{SVG_NAMESPACE}}}text"):
        label.attrib.update({"font-size": "14", "font-weight": "700"})
    if former is not None:
        # Keep the former frame above the fill and behind paths and node boxes.
        outline = ET.Element(f"{{{SVG_NAMESPACE}}}rect", {
            key: str(former[key]) for key in ("x", "y", "width", "height")
        })
        outline.attrib.update({"fill": "none", "stroke": FORMER_COLOUR, "stroke-width": "1.6",
                               "stroke-dasharray": FORMER_DASHES})
        diagram.insert(list(diagram).index(frame_group) + 1, outline)
    plot.extend(diagram)

    for node in nodes.values():
        if node["parent"] != frame["id"]:
            continue
        for port, (x, y) in node["ports"].items():
            dot = element(plot, "circle", {
                "cx": x, "cy": y, "r": 3.4, "fill": PORT_COLOUR, "stroke": "#fff", "stroke-width": 1.2,
            })
            element(dot, "title", {}, f"{node['label']} · {port}")

    if former is not None:
        # Join the two top-left corners just outside the frame, with a white halo.
        start_x, start_y = former["x"] - 8, former["y"] + 2
        end_x, end_y = frame["x"] - 8, frame["y"] + 2
        path = f"M{start_x} {start_y} L{end_x} {end_y}"
        element(plot, "path", {"d": path, "fill": "none", "stroke": "#fff", "stroke-width": 5.4})
        element(plot, "path", {"d": path, "fill": "none", "stroke": FORMER_COLOUR, "stroke-width": 2.3,
                               "marker-end": "url(#move-arrow)"})


def overview(directory, snapshots, frames, nodes, changed, counts, gap):
    left, top, width, height = map(float, common_viewport(snapshots))
    canvas_width = 760
    scale = 712 / width
    card_height = height * scale + 52
    cards_top = 122
    card_gap = 12
    footer_top = cards_top + 2 * card_height + card_gap
    canvas_height = ceil(footer_top + 68)
    dx, dy = (signed(value) for value in displacement(frames["before"], frames["after"]))
    title = "Moving the Service container"
    route_labels = ", ".join(changed) or "None"
    canvas = ET.Element(f"{{{SVG_NAMESPACE}}}svg", {
        "viewBox": f"0 0 {canvas_width} {canvas_height}",
        "width": str(canvas_width), "height": str(canvas_height),
        "role": "img", "aria-labelledby": "title description",
        "font-family": "system-ui, sans-serif", "fill": "#172638",
    })
    element(canvas, "title", {"id": "title"}, title)
    element(canvas, "desc", {"id": "description"},
            f"Two views of the same service graph at the same scale. Service, Cache and Worker move "
            f"by {dx} points along x and {dy} along y. API stays pinned. "
            "The dashed outline marks the former Service frame, and dots mark child ports. "
            f"The number of proper crossings changes from {counts['before']} to {counts['after']}. "
            f"Changed connector IDs are {route_labels}.")
    defs = element(canvas, "defs", {})
    marker = element(defs, "marker", {"id": "move-arrow", "viewBox": "0 0 8 8", "refX": 8, "refY": 4,
                                     "markerWidth": 8, "markerHeight": 8, "orient": "auto",
                                     "markerUnits": "userSpaceOnUse"})
    element(marker, "path", {"d": "M0 0 L8 4 L0 8 Z", "fill": FORMER_COLOUR})
    element(canvas, "rect", {"width": canvas_width, "height": canvas_height, "fill": "#f1f5f9"})
    text(canvas, 24, 43, title, 30, bold=True)
    text(canvas, 24, 70, f"API stays pinned. Cache stays centred {gap:g} pt above Worker.")
    guide(canvas, 24, 95, 52, 95, FORMER_COLOUR, FORMER_DASHES)
    text(canvas, 60, 100, "Former Service frame")
    element(canvas, "line", {"x1": 259, "y1": 95, "x2": 287, "y2": 95,
                             "stroke": ROUTE_COLOUR, "stroke-width": 2.5})
    text(canvas, 295, 100, "Changed route")
    element(canvas, "circle", {"cx": 460, "cy": 95, "r": 3.4, "fill": PORT_COLOUR})
    text(canvas, 472, 100, "Child port")

    for index, phase in enumerate(PHASES):
        y = cards_top + index * (card_height + card_gap)
        element(canvas, "rect", {"x": 12, "y": y, "width": 736, "height": card_height, "rx": 12,
                                 "fill": "#fff", "stroke": "#cbd5e1"})
        text(canvas, 28, y + 30, f"{phase.capitalize()} move", 21, bold=True)
        if phase == "after":
            text(canvas, 162, y + 30, f"Service, Cache and Worker  Δx {dx} · Δy {dy} pt")
        count = counts[phase]
        text(canvas, 732, y + 30, f"Proper crossings  {count}", align="end")
        plot = element(canvas, "g", {"transform": f"translate(24 {y + 42}) scale({scale}) translate({-left} {-top})"})
        former = frames["before"] if phase == "after" else None
        graph(plot, directory, phase, frames[phase], nodes[phase], changed, former)

    text(canvas, 24, footer_top + 27, "Changed connector paths", bold=True)
    text(canvas, 24, footer_top + 50, route_labels)
    return canvas


def point(values):
    return f"({values[0]:g}, {values[1]:g})"


def page(frames, nodes, edges, changed, counts):
    before, after = ({SERVICE: frames[phase], **nodes[phase]} for phase in PHASES)
    movement_rows = []
    for model_id, item in before.items():
        dx, dy = displacement(item, after[model_id])
        local = f"{point(item['local'])} → {point(after[model_id]['local'])}" if item["parent"] else "—"
        label = item["label"] + (" (pinned)" if item.get("pinned") else "")
        movement_rows.append(f'<tr><th scope="row">{escape(label)}</th>'
                             f'<td>{signed(dx)}</td><td>{signed(dy)}</td><td>{local}</td></tr>')

    port_rows = []
    for node_id, item in nodes["before"].items():
        if item["parent"] != SERVICE:
            continue
        current = nodes["after"][node_id]
        for port, position in item["ports"].items():
            port_rows.append(f'<tr><th scope="row">{escape(item["label"])} · {escape(port)}</th>'
                             f'<td>{point(position)}</td><td>{point(current["ports"][port])}</td></tr>')

    route_rows = []
    for edge_id in changed:
        edge = edges["before"][edge_id]
        source = nodes["before"][edge["source"]]["label"]
        target = nodes["before"][edge["target"]]["label"]
        route_rows.append(f'<tr><th scope="row">{escape(edge_id)}</th><td>{escape(source)} · '
                          f'{escape(edge["source_port"])}</td><td>{escape(target)} · '
                          f'{escape(edge["target_port"])}</td></tr>')
    return f"""<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Moving the Service container</title>
<style>
  body {{ max-width: 52rem; margin: 0 auto; padding: 1.25rem; color: #172638; font: 1rem/1.5 system-ui, sans-serif }}
  h1 {{ line-height: 1.2 }}
  figure {{ margin: 1.25rem 0 }}
  img {{ display: block; width: 100%; height: auto }}
  figcaption {{ margin-top: .5rem }}
  a {{ color: #164e90 }}
  table {{ width: 100%; margin: 1.25rem 0; border-collapse: collapse; font-variant-numeric: tabular-nums }}
  caption {{ text-align: left; font-size: 1.2rem; font-weight: 600; margin-bottom: .4rem }}
  th, td {{ text-align: left; padding: .35rem .4rem; border-bottom: 1px solid #cbd5e1 }}
</style>
<main>
  <h1>Moving the Service container</h1>
  <figure>
    <img src="container-comparison.svg" alt="Before and after on a common scale. A dashed outline marks
    the former Service frame, teal strokes mark changed routes and dots mark Cache and Worker ports.">
    <figcaption><a href="container-comparison.svg">Open the full-size comparison SVG</a></figcaption>
  </figure>
  <table>
    <caption>Movement in points</caption>
    <thead><tr><th scope="col">Object</th><th scope="col">Δx</th><th scope="col">Δy</th>
    <th scope="col">Service-relative position</th></tr></thead>
    <tbody>{''.join(movement_rows)}</tbody>
  </table>
  <table>
    <caption>Child ports in world coordinates</caption>
    <thead><tr><th scope="col">Port</th><th scope="col">Before</th><th scope="col">After</th></tr></thead>
    <tbody>{''.join(port_rows)}</tbody>
  </table>
  <table>
    <caption>Changed connector paths</caption>
    <thead><tr><th scope="col">ID</th><th scope="col">Source port</th><th scope="col">Target port</th></tr></thead>
    <tbody>{''.join(route_rows)}</tbody>
  </table>
  <p>Proper crossings went from {counts['before']} to {counts['after']}. A proper crossing is strictly inside
  two perpendicular segments of different connectors.</p>
  <h2>Source diagrams and geometry</h2>
  <ul>
    <li>Before move <a href="container-before.svg" aria-label="Before move SVG">SVG</a>
    <a href="container-before.json" aria-label="Before move JSON">JSON</a></li>
    <li>After move <a href="container-after.svg" aria-label="After move SVG">SVG</a>
    <a href="container-after.json" aria-label="After move JSON">JSON</a></li>
  </ul>
</main>
</html>
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compare_directory", type=Path)
    directory = parser.parse_args().compare_directory
    snapshots = {phase: json.loads((directory / f"container-{phase}.json").read_text(encoding="utf-8"))
                 for phase in PHASES}
    before, after = (snapshots[phase] for phase in PHASES)
    nodes = {phase: model_index(snapshot["nodes"]) for phase, snapshot in snapshots.items()}
    containers = {phase: model_index(snapshot["containers"]) for phase, snapshot in snapshots.items()}
    edges = {phase: model_index(snapshot["edges"]) for phase, snapshot in snapshots.items()}
    if (before["layout"]["document_id"] != after["layout"]["document_id"]
            or any(index["before"].keys() != index["after"].keys() for index in (nodes, containers, edges))):
        raise ValueError("Expected one document with matching objects and connectors")

    frames = {phase: containers[phase][SERVICE] for phase in PHASES}
    paths = {phase: {edge_id: square_path(edge["path"]) for edge_id, edge in index.items()}
             for phase, index in edges.items()}
    changed = [edge_id for edge_id, path in paths["before"].items() if not same_path(path, paths["after"][edge_id])]
    counts = {phase: crossings(index) for phase, index in paths.items()}
    gap = next(relation["gap"] for relation in before["constraints"] if relation["id"] == "cache-above-worker")
    ET.register_namespace("", SVG_NAMESPACE)
    svg = overview(directory, snapshots, frames, nodes, changed, counts, gap)
    ET.ElementTree(svg).write(directory / "container-comparison.svg", encoding="utf-8")
    (directory / "container-comparison.html").write_text(
        page(frames, nodes, edges, changed, counts), encoding="utf-8",
    )


if __name__ == "__main__":
    main()
