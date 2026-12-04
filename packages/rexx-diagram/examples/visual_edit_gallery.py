#!/usr/bin/env python3
"""Compare rendered Service diagrams at the same scale and report exact edits."""

import argparse
from html import escape
import json
from math import ceil
from pathlib import Path
import xml.etree.ElementTree as ET

from preference_gallery import (
    ROUTE_COLOUR, close, element, emphasize_changed_routes, same_path, signed, square_path, text,
)
from refinement_gallery import SVG_NAMESPACE, common_viewport, crossings, square_segments


SVG = f"{{{SVG_NAMESPACE}}}"
MOVED_COLOUR = "#684287"
CHILD_COLOUR = "#172638"
FRAME_COLOUR = "#a34414"
CASES = (
    ("edits-human", "Human edit", "Move Database 48 pt right to open up routing space."),
    ("edits-llm", "LLM edit", "Move Audit and Database 60 pt down to align with Worker and Cache."),
    ("frame-port", "Move the Service frame and its ports",
     "API enters Service.request on the frame. Worker still connects directly to Database from its own port."),
)
CUSTOM = ("edits-custom", "Custom edit", "Apply the supplied ID and coordinate deltas, then reroute.")


def read_snapshot(directory, stem):
    return json.loads((directory / f"{stem}.json").read_text(encoding="utf-8"))


def pair(stem):
    if stem == "frame-port":
        return "frame-port-before", "frame-port-after"
    return stem + "-baseline", stem


def movements(before, after):
    original = {item["id"]: item for item in before["containers"] + before["nodes"]}
    current = {item["id"]: item for item in after["containers"] + after["nodes"]}
    if original.keys() != current.keys():
        raise ValueError("Expected matching object IDs in both renders")
    moved = {}
    for key, item in original.items():
        dx = current[key]["x"] - item["x"]
        dy = current[key]["y"] - item["y"]
        if not (close(dx, 0) and close(dy, 0)):
            moved[key] = item["label"], dx, dy
    return moved


def connector_paths(snapshot):
    return {edge["id"]: square_path(edge["path"]) for edge in snapshot["edges"]}


def metrics(snapshot, paths):
    exported = snapshot["layout"]["metrics"]
    return crossings(paths), exported["bend_count"], exported["route_length"]


def closest_right_tracks(snapshot):
    """Centreline gap between overlapping vertical runs on the Service output side."""
    paths = connector_paths(snapshot)
    middle = square_segments(paths["worker-db"])[1]
    neighbours = square_segments(paths["cache-db"])[1] + square_segments(paths["worker-audit"])[1]
    return min(abs(x - other_x) for x, top, bottom in middle
               for other_x, other_top, other_bottom in neighbours
               if max(top, other_top) < min(bottom, other_bottom))


def draw_spacing(directory):
    cases = (("db", "Database moved right"), ("open", "Database and Audit moved right"))
    modes = ("compact", "adaptive")
    stems = [f"spacing-{case}-{mode}" for case, _ in cases for mode in modes]
    snapshots = {stem: read_snapshot(directory, stem) for stem in stems}
    # Crop to Service and its destinations. All four panels use identical world coordinates.
    boxes = [obj for snapshot in snapshots.values() for obj in snapshot["containers"] + snapshot["nodes"]
             if obj["id"] in ("service", "db", "audit")]
    left = min(box["x"] for box in boxes) - 5
    top = min(box["y"] for box in boxes) - 5
    width = max(box["x"] + box["width"] for box in boxes) + 5 - left
    height = max(box["y"] + box["height"] for box in boxes) + 5 - top
    plot_width = 390
    plot_height = ceil(height * plot_width / width)
    row_height = plot_height + 77
    canvas_height = 76 + 2 * row_height
    canvas = ET.Element(SVG + "svg", {
        "viewBox": f"0 0 840 {canvas_height}", "width": "840", "height": str(canvas_height),
        "role": "img", "aria-labelledby": "title description", "font-family": "system-ui, sans-serif",
        "fill": "#172638",
    })
    element(canvas, "title", {"id": "title"}, "Connector spacing beside Service")
    element(canvas, "desc", {"id": "description"},
            "Compact and adaptive spacing at two channel widths. Worker to Database is highlighted.")
    element(canvas, "rect", {"width": 840, "height": canvas_height, "fill": "white"})
    text(canvas, 18, 31, "Connector spacing beside Service", 25, bold=True)
    text(canvas, 18, 56, "Worker → Database is teal. Gaps are measured between parallel vertical lines.", 16)
    for row, (case, label) in enumerate(cases):
        y = 76 + row * row_height
        text(canvas, 18, y + 20, label, 19, bold=True)
        for column, mode in enumerate(modes):
            stem = f"spacing-{case}-{mode}"
            diagram = ET.parse(directory / f"{stem}.svg").getroot()
            emphasize_changed_routes(diagram, stem, {"worker-db"}, stroke_width="1.5")
            x = 18 + column * 414
            gap = closest_right_tracks(snapshots[stem])
            text(canvas, x, y + 46, f"{mode.capitalize()} · closest gap {gap:.3g} pt", 16)
            diagram.attrib.update({"x": str(x), "y": str(y + 54),
                                   "width": str(plot_width), "height": str(plot_height),
                                   "viewBox": f"{left} {top} {width} {height}", "overflow": "hidden"})
            canvas.append(diagram)
    ET.ElementTree(canvas).write(directory / "connector-spacing.svg", encoding="utf-8")


def draw_graph(plot, directory, stem, snapshot, moved, changed):
    diagram = ET.parse(directory / f"{stem}.svg").getroot()
    emphasize_changed_routes(diagram, stem, changed, stroke_width="2.4")
    for label in diagram.iter(SVG + "text"):
        label.set("font-size", "16")
    for group in diagram.findall(SVG + "g"):
        if group.get("data-id") in moved:
            box = group.find(SVG + "rect")
            box.attrib.update({"fill": "#f0e9f8", "stroke": MOVED_COLOUR, "stroke-width": "1.7"})
    for marker in diagram.iter(SVG + "circle"):
        if marker.get("data-frame"):
            marker.attrib.update({"r": "5", "fill": "#fff", "stroke": FRAME_COLOUR, "stroke-width": "2.5"})
    plot.extend(diagram)

    used_ports = {(edge[role], edge[f"{role}_port"]) for edge in snapshot["edges"] for role in ("source", "target")}
    for node in snapshot["nodes"]:
        if node["parent"] != "service":
            continue
        for name, (x, y) in node["ports"].items():
            if (node["id"], name) in used_ports:
                marker = element(plot, "circle", {"cx": x, "cy": y, "r": 3.4, "fill": CHILD_COLOUR,
                                                  "stroke": "white", "stroke-width": 1.1})
                element(marker, "title", {}, f"{node['label']}.{name}")


def draw_pair(directory, section, viewport, snapshots, moved, changed, counts):
    stem, title, intent = section
    left, top, width, height = map(float, viewport)
    scale = 712 / width
    card_height = height * scale + 60
    cards_top = 113
    card_gap = 12
    canvas_height = ceil(cards_top + 2 * card_height + card_gap + 12)
    canvas = ET.Element(SVG + "svg", {
        "viewBox": f"0 0 760 {canvas_height}", "width": "760", "height": str(canvas_height),
        "role": "img", "aria-labelledby": "title description",
        "font-family": "system-ui, sans-serif", "fill": "#172638",
    })
    element(canvas, "title", {"id": "title"}, title)
    element(canvas, "desc", {"id": "description"}, intent + " Before and after at the same scale. "
            "Boxes outlined in purple move. Teal lines are changed connector paths.")
    element(canvas, "rect", {"width": 760, "height": canvas_height, "fill": "#f1f5f9"})
    text(canvas, 24, 40, title, 30, bold=True)

    element(canvas, "rect", {"x": 24, "y": 73, "width": 21, "height": 15, "fill": "#f0e9f8",
                            "stroke": MOVED_COLOUR, "stroke-width": 1.7})
    text(canvas, 53, 86, "Moved object", 15)
    element(canvas, "line", {"x1": 170, "y1": 80, "x2": 194, "y2": 80,
                             "stroke": ROUTE_COLOUR, "stroke-width": 2.4})
    text(canvas, 202, 86, "Changed route", 15)
    element(canvas, "circle", {"cx": 346, "cy": 80, "r": 3.4, "fill": CHILD_COLOUR})
    text(canvas, 356, 86, "Child port", 15)
    if stem == "frame-port":
        element(canvas, "circle", {"cx": 462, "cy": 80, "r": 5, "fill": "white",
                                  "stroke": FRAME_COLOUR, "stroke-width": 2.5})
        text(canvas, 474, 86, "Service.request frame port", 15)

    for index, (phase, artifact) in enumerate(zip(("Before", "After"), pair(stem))):
        y = cards_top + index * (card_height + card_gap)
        element(canvas, "rect", {"x": 12, "y": y, "width": 736, "height": card_height,
                                "rx": 10, "fill": "#fff", "stroke": "#cbd5e1"})
        text(canvas, 28, y + 31, phase, 20, bold=True)
        crossing_count, bends, length = counts[index]
        text(canvas, 732, y + 31, f"Crossings {crossing_count}    ·    Bends {bends}    ·    Route length {length:g} pt",
             15, align="end")
        plot = element(canvas, "g", {"transform": f"translate(24 {y + 46}) scale({scale}) translate({-left} {-top})"})
        draw_graph(plot, directory, artifact, snapshots[artifact], moved, changed)
    return canvas


def section_html(section, moved, changed):
    stem, title, intent = section
    rows = "".join(
        f'<tr><th scope="row">{escape(label)} <code>{escape(key)}</code></th>'
        f'<td>{signed(dx)}</td><td>{signed(dy)}</td></tr>' for key, (label, dx, dy) in moved.items()
    )
    movement = f"""<table>
        <caption>Movement in points</caption>
        <thead><tr><th scope="col">Object · ID</th><th scope="col">Δx</th><th scope="col">Δy</th></tr></thead>
        <tbody>{rows}</tbody>
      </table>""" if rows else "<p>Object positions stayed the same.</p>"
    route_ids = ", ".join(f"<code>{escape(edge)}</code>" for edge in changed) or "None"
    before, after = pair(stem)
    return f"""<section aria-labelledby="{stem}">
      <h2 id="{stem}">{escape(title)}</h2>
      <p>{escape(intent)}</p>
      <figure>
        <img src="{stem}-comparison.svg" alt="{escape(title)}. Before and after at one scale with route metrics.">
        <figcaption><a href="{stem}-comparison.svg">Full-size comparison SVG</a></figcaption>
      </figure>
      {movement}
      <p><strong>Changed connector IDs</strong> {route_ids}</p>
      <ul class="outputs">
        <li>Before · <a href="{before}.svg" aria-label="{escape(title)} before SVG">SVG</a> ·
          <a href="{before}.json" aria-label="{escape(title)} before geometry JSON">JSON</a></li>
        <li>After · <a href="{after}.svg" aria-label="{escape(title)} after SVG">SVG</a> ·
          <a href="{after}.json" aria-label="{escape(title)} after geometry JSON">JSON</a></li>
      </ul>
    </section>"""


def page(sections, custom):
    title = "Service layout edits"
    summary = ("The edit list starts from the moved Service layout. " if custom else
               "The human and LLM edits each start from the same moved Service layout. "
               "The separate frame-port pair follows Service.request and its child ports as Service moves. ")
    return f"""<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{title}</title>
<style>
  body {{ max-width: 52rem; margin: 0 auto; padding: 1.25rem; color: #172638; font: 1rem/1.5 system-ui, sans-serif }}
  h1, h2 {{ line-height: 1.2 }}
  section {{ border-top: 1px solid #cbd5e1; margin-top: 1.75rem }}
  figure {{ margin: 1rem 0 }}
  img {{ display: block; width: 100%; height: auto }}
  figcaption {{ margin-top: .5rem }}
  a {{ color: #164e90 }}
  .outputs {{ display: flex; flex-wrap: wrap; gap: .5rem 1.25rem; padding: 0; list-style: none }}
  table {{ width: 100%; margin: 1rem 0; border-collapse: collapse; font-variant-numeric: tabular-nums }}
  caption {{ text-align: left; font-weight: 600 }}
  th, td {{ padding: .3rem .4rem; border-bottom: 1px solid #cbd5e1; text-align: right }}
  th:first-child {{ text-align: left }}
</style>
<main>
  <h1>{title}</h1>
  <p>{summary}All diagrams use one scale. Positive movement is right and down.</p>
  {''.join(sections)}
  <p>A crossing counts where two perpendicular segments of different connectors intersect in both interiors.
  Bends count direction changes and route length sums the orthogonal segments.</p>
</main>
</html>
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compare_directory", type=Path)
    parser.add_argument("--custom", action="store_true", help="show the user-supplied edit pair")
    args = parser.parse_args()
    directory = args.compare_directory
    cases = (CUSTOM,) if args.custom else CASES
    snapshots = {artifact: read_snapshot(directory, artifact) for stem, _, _ in cases for artifact in pair(stem)}
    viewport = common_viewport(snapshots)
    ET.register_namespace("", SVG_NAMESPACE)
    sections = []
    for case in cases:
        stem, _, _ = case
        before, after = (snapshots[artifact] for artifact in pair(stem))
        moved = movements(before, after)
        before_paths, after_paths = map(connector_paths, (before, after))
        if before_paths.keys() != after_paths.keys():
            raise ValueError(f"{stem}: expected matching connector IDs in both renders")
        changed = [key for key in before_paths if not same_path(before_paths[key], after_paths[key])]
        counts = metrics(before, before_paths), metrics(after, after_paths)
        svg = draw_pair(directory, case, viewport, snapshots, moved, changed, counts)
        ET.ElementTree(svg).write(directory / f"{stem}-comparison.svg", encoding="utf-8")
        sections.append(section_html(case, moved, changed))
    if not args.custom:
        draw_spacing(directory)
        sections.append('<p><a href="connector-spacing.svg">Compare compact and adaptive connector spacing</a></p>')
    name = "edits-custom-comparison" if args.custom else "visual-edit-comparison"
    (directory / f"{name}.html").write_text(page(sections, args.custom), encoding="utf-8")


if __name__ == "__main__":
    main()
