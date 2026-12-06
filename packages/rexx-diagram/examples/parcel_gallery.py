#!/usr/bin/env python3
"""Compare the native parcel dispatch layouts and their connector attachments."""

import argparse
from copy import deepcopy
from dataclasses import dataclass
from html import escape
import json
from math import ceil
from pathlib import Path
import xml.etree.ElementTree as ET

from authoring_gallery import NAMESPACE, SVG, common_viewport, element, label, place
import diagram_inspector as inspector
from refinement_gallery import crossings


STAGES = (
    ("automatic", "Automatic layout", "Dot lays out the workflow left to right. The three checks share one arrival point."),
    ("lanes", "Folded layout", "The return row saves width. Its connectors still leave east and have to double back."),
    ("ports", "Named ports", "The nodes stay put. Facing ports shorten the return routes and separate the arrivals."),
)
JUNCTIONS = (("intake", "source", "departures", "Intake exit points"),
             ("release", "target", "arrivals", "Release entry points"))
BOX = ("x", "y", "width", "height")
WIDTH = 1440
MARGIN = 40
PLOT_WIDTH = WIDTH - 2 * MARGIN
INK = "#172b3b"
MUTED = "#466175"
ACCENT = "#087f72"
PAPER = "#f2f6f7"
TITLE = "Parcel dispatch"
SPINE_METHOD = ("Spine crossings and bends use the orthogonal routes before corner styling. "
                "A crossing counts when two connectors meet perpendicularly in both segment interiors.")
POINT_METHOD = "Attachment counts use distinct SVG path endpoints. The automatic view is centered separately."


@dataclass
class Export:
    svg: ET.Element
    bounds: tuple
    nodes: dict
    edges: dict
    elbows: int
    crossings: int
    attachments: dict


def read_export(directory, stem):
    geometry = json.loads((directory / f"{stem}.json").read_text(encoding="utf-8"))
    svg = ET.parse(directory / f"{stem}.svg").getroot()
    bounds = inspector.geometry_values(geometry["bounds"], 4, f"{stem} bounds")
    view_box = inspector.svg_values(svg.get("viewBox", "").split(), 4, f"{stem} viewBox")
    if svg.tag != SVG + "svg" or bounds != view_box or min(bounds[2:]) <= 0:
        raise ValueError(f"{stem}: mismatched SVG and geometry viewports")

    nodes = inspector.collection(geometry, "nodes", required=True)
    edges = inspector.collection(geometry, "edges", required=True)
    paths = inspector.svg_collection(svg, "path", "data-id", edges.keys())
    spines = {}
    attachments = {node_id: {} for node_id, _, _, _ in JUNCTIONS}
    for edge_id, edge in edges.items():
        commands = inspector.rendered_path(paths[edge_id], edge["path"], edge_id)
        start, *rest = edge["points"]
        spines[edge_id] = [("M", *start), *(("L", *point) for point in rest)]
        for node_id, role, _, _ in JUNCTIONS:
            if edge[role] == node_id:
                command = commands[0 if role == "source" else -1]
                attachments[node_id][edge_id] = command[-2:]
    if not all(attachments.values()):
        raise ValueError(f"{stem}: missing connectors at a comparison junction")

    return Export(svg, bounds, nodes, edges, geometry["layout"]["metrics"]["bend_count"],
                  crossings(spines), attachments)


def verify_model(exports):
    def signature(export):
        nodes = {key: node["label"] for key, node in export.nodes.items()}
        edges = {key: (edge["source"], edge["target"]) for key, edge in export.edges.items()}
        return nodes, edges

    automatic, lanes, ports = (exports[stem] for stem, _, _ in STAGES)
    if signature(automatic) != signature(lanes) or signature(lanes) != signature(ports):
        raise ValueError("All parcel iterations must have the same nodes and directed connectors")
    for node_id, lane_node in lanes.nodes.items():
        if any(lane_node[key] != ports.nodes[node_id][key] for key in BOX):
            raise ValueError(f"The lane and named-port views must use the same bounds for {node_id}")


def distinct_points(export, node_id):
    distinct = []
    for point in export.attachments[node_id].values():
        if not any(inspector.matches_point(point, other) for other in distinct):
            distinct.append(point)
    return distinct


def measurements(export):
    data = [("Spine crossings", export.crossings), ("Spine bends", export.elbows)]
    data.extend((name, len(distinct_points(export, node_id))) for node_id, _, _, name in JUNCTIONS)
    return data


def footprint(export):
    return f"{export.bounds[2]:,.0f} × {export.bounds[3]:,.0f} pt"


def svg_canvas(title, description, element_id, width, height):
    canvas = ET.Element(SVG + "svg", {
        "viewBox": f"0 0 {width} {height}", "width": str(width), "height": str(height),
        "role": "img", "aria-labelledby": f"{element_id}-title {element_id}-description",
        "font-family": "system-ui, sans-serif",
    })
    element(canvas, "title", {"id": f"{element_id}-title"}, title)
    element(canvas, "desc", {"id": f"{element_id}-description"}, description)
    return canvas


def draw_detail(canvas, export, stem, node_id, x, y, view, scale):
    diagram = deepcopy(export.svg)
    edges = export.attachments[node_id]
    for child in list(diagram):
        if (child.tag != SVG + "defs" and child.get("data-part") != "canvas"
                and child.get("data-id") not in {node_id, *edges}):
            diagram.remove(child)
    for px, py in distinct_points(export, node_id):
        element(diagram, "circle", {
            "cx": px, "cy": py, "r": 4, "fill": "none", "stroke": ACCENT, "stroke-width": 1.3,
        })
    return place(canvas, diagram, f"{stem}-{node_id}", x, y, view[2] * scale, view)


def draw_details(canvas, exports, y):
    label(canvas, MARGIN, y, "Where the connectors meet", 27, INK, 700)
    label(canvas, MARGIN, y + 26,
          "Rings mark the attachment points. The views of each junction share a crop and show the selected connectors.",
          15, MUTED, 450)
    # Lane and named-port geometry shares exact node positions. Use one crop
    # per junction for both passes, and one magnification for both junctions.
    nodes = exports["lanes"].nodes
    widest = max(nodes[node_id]["width"] for node_id, _, _, _ in JUNCTIONS)
    zoom = min(1.8, (PLOT_WIDTH / 2 - 112) / (widest + 116))
    bottom = y
    for index, (node_id, _, noun, _) in enumerate(JUNCTIONS):
        node = nodes[node_id]
        left, top, wide, high = (node[key] for key in BOX)
        view = (left - 58, top - 28, wide + 116, high + 56)
        x = MARGIN + index * (PLOT_WIDTH / 2 + 8)
        label(canvas, x, y + 66, f"{node['label']} {noun}", 19, INK, 650)
        for row, (stem, title, _) in enumerate(STAGES[1:]):
            chart_y = y + 84 + row * (view[3] * zoom + 16)
            label(canvas, x, chart_y + view[3] * zoom / 2 + 5, title, 14, MUTED, 600)
            bottom = max(bottom, draw_detail(canvas, exports[stem], stem, node_id, x + 102, chart_y, view, zoom))
    return bottom


def draw_overview(canvas, export, stage, view, scale, x, y, card_width):
    stem, title, description = stage
    narrow = card_width < PLOT_WIDTH
    plot_top = 155 if narrow else 108
    card_height = view[3] * scale + plot_top + 24
    element(canvas, "rect", {"x": x, "y": y, "width": card_width, "height": card_height,
                             "fill": "#ffffff", "stroke": "#dce5ea", "rx": 14})
    label(canvas, x + 24, y + 36, title, 25, INK, 700)
    label(canvas, x + 24, y + 62, description, 15, MUTED, 450)
    label(canvas, x + 24, y + 83, f"Export size  {footprint(export)}", 13, MUTED, 500)

    metric_left = x + (24 if narrow else 694)
    metric_width = (card_width - 48) / 4 if narrow else 160
    metric_top = y + (81 if narrow else 0)
    for index, (name, value) in enumerate(measurements(export)):
        column = metric_left + index * metric_width
        label(canvas, column, metric_top + 37, str(value), 23, ACCENT, 700)
        label(canvas, column, metric_top + 60, name, 13, MUTED, 500)
    wide = view[2] * scale
    place(canvas, export.svg, f"{stem}-overview", x + (card_width - wide) / 2, y + plot_top, wide, view)
    return y + card_height


def draw_comparison(directory, exports, views, scale):
    summary = ". ".join(f"{title} has " + ", ".join(f"{value} {name.lower()}" for name, value in measurements(exports[stem]))
                        for stem, title, _ in STAGES)
    canvas = svg_canvas(TITLE, f"Three layouts of the same parcel workflow at the same scale. {summary}.",
                        "parcel", WIDTH, 1)
    element(canvas, "rect", {"width": "100%", "height": "100%", "fill": PAPER})
    element(canvas, "rect", {"x": MARGIN, "y": 31, "width": 32, "height": 4, "rx": 2, "fill": ACCENT})
    label(canvas, MARGIN, 80, TITLE, 41, INK, 730)
    model = exports["automatic"]
    label(canvas, MARGIN, 110, f"{len(model.nodes)} steps  ·  {len(model.edges)} connectors  ·  Matched scale across layouts",
          16, MUTED, 500)
    y = draw_overview(canvas, model, STAGES[0], views["automatic"], scale, MARGIN, 139, PLOT_WIDTH) + 18
    half = (PLOT_WIDTH - 18) / 2
    # The export already includes diagram padding, so a narrow card only needs
    # 8 pixels of additional space on each side of its viewport.
    if views["lanes"][2] * scale <= half - 16:
        draw_overview(canvas, exports["lanes"], STAGES[1], views["lanes"], scale, MARGIN, y, half)
        y = draw_overview(canvas, exports["ports"], STAGES[2], views["ports"], scale, MARGIN + half + 18, y, half)
    else:
        for stage in STAGES[1:]:
            stem = stage[0]
            y = draw_overview(canvas, exports[stem], stage, views[stem], scale, MARGIN, y, PLOT_WIDTH) + 18

    y = draw_details(canvas, exports, y + 54)
    label(canvas, MARGIN, y + 32, SPINE_METHOD, 14, MUTED, 450)
    label(canvas, MARGIN, y + 52, POINT_METHOD, 14, MUTED, 450)
    height = ceil(y + 77)
    canvas.set("viewBox", f"0 0 {WIDTH} {height}")
    canvas.set("height", str(height))
    ET.ElementTree(canvas).write(directory / "parcel-iterations.svg", encoding="utf-8", xml_declaration=True)


def panel(export, stem, title, description, view, stage_size):
    wide, high = stage_size
    chart = svg_canvas(title, description, f"{stem}-view", wide, high)
    left = (wide - view[2]) / 2
    chart.set("data-fit-view-box", f"{left} 0 {view[2]} {view[3]}")
    place(chart, export.svg, f"{stem}-html", left, 0, view[2], view)
    diagram = ET.tostring(chart, encoding="unicode")
    readings = "\n".join(f"<div><dt>{escape(name)}</dt><dd>{value}</dd></div>"
                         for name, value in measurements(export))
    return f"""<section id="{stem}" aria-labelledby="{stem}-heading">
  <h2 id="{stem}-heading">{title}</h2>
  <p>{description}</p>
  <p class="footprint">Export size {footprint(export)}</p>
  <dl>{readings}</dl>
  <div class="diagram" tabindex="0" role="region" aria-label="Scrollable {title.lower()} diagram">{diagram}</div>
  <p class="originals"><a href="{stem}.svg">Original SVG</a><a href="{stem}.json">Geometry JSON</a></p>
</section>"""


def write_viewer(directory, exports, views):
    stage_size = tuple(max(view[axis] for view in views.values()) for axis in (2, 3))
    tabs = "\n".join(f'<button type="button" id="tab-{stem}" data-panel="{stem}">{title}</button>'
                     for stem, title, _ in STAGES)
    panels = "\n".join(panel(exports[stem], stem, title, description, views[stem], stage_size)
                       for stem, title, description in STAGES)
    model = exports["automatic"]
    page = f"""<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{TITLE}</title>
<style>
  * {{ box-sizing: border-box }}
  :root {{ color-scheme: light; font: 1rem/1.5 system-ui, sans-serif; color: {INK}; background: {PAPER} }}
  body {{ margin: 0 auto; max-width: 96rem; padding: clamp(1rem, 3vw, 3rem) }}
  h1, h2, p, dl, dd {{ margin: 0 }}
  h1 {{ font-size: clamp(2rem, 4vw, 3rem); letter-spacing: -.035em }}
  h1::before {{ content: ""; display: block; width: 2rem; height: .25rem; background: {ACCENT}; border-radius: 1rem }}
  h2 {{ font-size: 1.5rem }}
  p, dt {{ color: {MUTED} }}
  nav, .originals {{ display: flex; flex-wrap: wrap; gap: .5rem 1rem }}
  nav {{ gap: .5rem }}
  .controls {{ display: flex; flex-wrap: wrap; gap: .75rem 1.5rem; align-items: center; margin-top: 1.25rem }}
  .controls[hidden] {{ display: none }}
  button {{ font: inherit; font-weight: 650; color: {INK}; background: white; border: 1px solid #c3d3db;
            border-radius: 2rem; padding: .42rem .9rem; cursor: pointer }}
  button[aria-selected="true"] {{ background: {INK}; color: white; border-color: {INK} }}
  :focus-visible {{ outline: 3px solid {ACCENT}; outline-offset: 3px }}
  section {{ background: white; border: 1px solid #dce5ea; border-radius: 1rem; padding: 1.25rem;
             margin-top: 1rem }}
  dl {{ display: grid; grid-template-columns: repeat(4, minmax(0, 1fr)); gap: .75rem; margin: 1rem 0 }}
  dl div {{ display: flex; flex-direction: column-reverse; border-top: 1px solid #dce5ea; padding-top: .35rem }}
  dt {{ font-size: .875rem }}
  dd {{ color: {ACCENT}; font-size: 1.5rem; font-weight: 700; font-variant-numeric: tabular-nums }}
  .footprint {{ margin-top: .25rem; font-size: .875rem; font-variant-numeric: tabular-nums }}
  .diagram {{ overflow: auto }}
  .diagram > svg {{ display: block; width: 100%; min-width: min(60rem, {stage_size[0]:g}px); height: auto }}
  .diagram > svg.fitted {{ min-width: 0 }}
  .originals {{ margin-top: .75rem; font-size: .875rem }}
  a {{ color: #155773; text-underline-offset: .18em }}
  footer {{ margin-top: 1.25rem; font-size: .875rem }}
  footer p {{ margin-top: .4rem }}
  @media (max-width: 36rem) {{ dl {{ grid-template-columns: repeat(2, minmax(0, 1fr)) }} }}
</style>
<main>
  <h1>{TITLE}</h1>
  <p>{len(model.nodes)} steps · {len(model.edges)} connectors</p>
  <div class="controls" hidden>
    <nav role="tablist" aria-label="Layout iterations">{tabs}</nav>
    <label><input type="checkbox" id="fit-diagrams"> Fit each layout to width</label>
  </div>
  {panels}
  <footer>
    <a href="parcel-iterations.svg">Comparison with junction close-ups (SVG)</a>
    <p>{SPINE_METHOD}</p>
    <p>{POINT_METHOD}</p>
  </footer>
</main>
<script>
  const navigation = document.querySelector('nav');
  const tabs = Array.from(navigation.querySelectorAll('button'));
  const panels = tabs.map(tab => document.getElementById(tab.dataset.panel));
  function select(index) {{
    tabs.forEach((tab, position) => {{
      const active = position === index;
      tab.setAttribute('aria-selected', String(active));
      tab.tabIndex = active ? 0 : -1;
      panels[position].hidden = !active;
    }});
  }}
  tabs.forEach((tab, index) => {{
    tab.setAttribute('role', 'tab');
    tab.setAttribute('aria-controls', panels[index].id);
    panels[index].setAttribute('role', 'tabpanel');
    panels[index].setAttribute('aria-labelledby', tab.id);
    tab.addEventListener('click', () => select(index));
    tab.addEventListener('keydown', event => {{
      const next = {{ ArrowLeft: (index + tabs.length - 1) % tabs.length,
                     ArrowRight: (index + 1) % tabs.length, Home: 0, End: tabs.length - 1 }}[event.key];
      if (next === undefined) return;
      event.preventDefault();
      select(next);
      tabs[next].focus();
    }});
  }});
  select(0);
  const fit = document.getElementById('fit-diagrams');
  const diagrams = Array.from(document.querySelectorAll('[data-fit-view-box]'), svg => ({{
    svg, matched: svg.getAttribute('viewBox'), fitted: svg.dataset.fitViewBox
  }}));
  fit.checked = false;
  fit.addEventListener('change', () => {{
    diagrams.forEach(({{ svg, matched, fitted }}) => {{
      const view = fit.checked ? fitted : matched;
      const [, , width, height] = view.split(' ');
      svg.setAttribute('viewBox', view);
      svg.setAttribute('width', width);
      svg.setAttribute('height', height);
      svg.classList.toggle('fitted', fit.checked);
    }});
  }});
  document.querySelector('.controls').hidden = false;
</script>
</html>
"""
    (directory / "parcel-iterations.html").write_text(page, encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="directory with automatic, lanes and ports SVG/JSON pairs")
    directory = parser.parse_args().directory
    ET.register_namespace("", NAMESPACE)
    exports = {stem: read_export(directory, stem) for stem, _, _ in STAGES}
    verify_model(exports)
    authored_view = common_viewport([{"bounds": exports[stem].bounds} for stem in ("lanes", "ports")])
    views = {"automatic": exports["automatic"].bounds, "lanes": authored_view, "ports": authored_view}
    scale = (PLOT_WIDTH - 32) / max(view[2] for view in views.values())
    draw_comparison(directory, exports, views, scale)
    write_viewer(directory, exports, views)


if __name__ == "__main__":
    main()
