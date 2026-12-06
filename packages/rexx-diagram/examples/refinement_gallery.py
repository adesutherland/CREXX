#!/usr/bin/env python3
"""Render the paired square-connector refinement artifacts on one viewport."""

import argparse
from base64 import b64encode
from html import escape
from itertools import combinations
import json
from pathlib import Path
import xml.etree.ElementTree as ET


SVG_NAMESPACE = "http://www.w3.org/2000/svg"
TOLERANCE = 1e-6


def square_segments(path):
    """Return horizontal and vertical spans as (constant axis, lower, upper)."""
    if not path or path[0][0] != "M" or any(command[0] != "L" for command in path[1:]):
        raise ValueError("Expected an absolute square connector path")
    horizontal, vertical = [], []
    for (_, x0, y0), (_, x1, y1) in zip(path, path[1:]):
        if abs(y0 - y1) <= TOLERANCE:
            horizontal.append((y0, min(x0, x1), max(x0, x1)))
        elif abs(x0 - x1) <= TOLERANCE:
            vertical.append((x0, min(y0, y1), max(y0, y1)))
        else:
            raise ValueError("Expected an orthogonal segment")
    return horizontal, vertical


def crossings(paths):
    spans = [square_segments(path) for path in paths.values()]
    count = 0
    for (h1, v1), (h2, v2) in combinations(spans, 2):
        for horizontal, vertical in ((h1, v2), (h2, v1)):
            count += sum(
                left + TOLERANCE < x < right - TOLERANCE
                and top + TOLERANCE < y < bottom - TOLERANCE
                for y, left, right in horizontal
                for x, top, bottom in vertical
            )
    return count


def common_viewport(snapshots):
    boxes = [geometry["bounds"] for geometry in snapshots.values()]
    left = min(x for x, _, _, _ in boxes)
    top = min(y for _, y, _, _ in boxes)
    right = max(x + width for x, _, width, _ in boxes)
    bottom = max(y + height for _, y, _, height in boxes)
    return tuple(format(value, ".17g") for value in (left, top, right - left, bottom - top))


def figure(directory, viewport, stem, phase, label, spacing, *, highlight_cache):
    svg = ET.parse(directory / f"{stem}.svg").getroot()
    svg.set("viewBox", " ".join(viewport))
    svg.set("width", viewport[2])
    svg.set("height", viewport[3])
    description = escape(f"{label} — {phase.lower()} refinement")
    image_description = description
    if highlight_cache:
        cache_box = svg.find("s:g[@data-id='cache']/s:rect", {"s": SVG_NAMESPACE})
        if cache_box is None:
            raise ValueError(f"{stem}: expected a Cache node rectangle")
        cache_box.attrib.update({"fill": "#d8f1ed", "stroke": "#067968", "stroke-width": "2"})
        image_description += ". Cache is highlighted."

    gap, offset = spacing
    alignment = "Their centres are horizontally aligned"
    if abs(offset) > TOLERANCE:
        direction = "right" if offset > 0 else "left"
        alignment = f"Cache’s centre is {abs(offset):g} pt to the {direction} of Worker’s"

    # A separate image document keeps each SVG's arrow marker references local.
    data = b64encode(ET.tostring(svg, encoding="utf-8")).decode("ascii")
    return f"""<figure>
  <figcaption>{phase} refinement
    <span>Cache and Worker have a {gap:g} pt edge gap. {alignment}.</span>
  </figcaption>
  <img src="data:image/svg+xml;base64,{data}" alt="{image_description}">
  <div class="links">
    <a href="{stem}.svg" aria-label="Original SVG, {description}">Original SVG</a>
    <a href="{stem}.json" aria-label="Geometry JSON, {description}">Geometry JSON</a>
  </div>
</figure>"""


def comparison(directory, snapshots, viewport, case, label):
    before_stem, after_stem = f"refine-{case}-before", f"refine-{case}-after"
    before, after = snapshots[before_stem], snapshots[after_stem]
    previous_nodes = {node["id"]: node for node in before["nodes"]}
    current_nodes = {node["id"]: node for node in after["nodes"]}
    previous_paths = {edge["id"]: edge["path"] for edge in before["edges"]}
    current_paths = {edge["id"]: edge["path"] for edge in after["edges"]}
    if (before["layout"]["document_id"] != after["layout"]["document_id"]
            or previous_nodes.keys() != current_nodes.keys()
            or previous_paths.keys() != current_paths.keys()):
        raise ValueError(f"{label}: expected matching documents, nodes and connectors")

    movement = []
    for node_id, node in previous_nodes.items():
        current = current_nodes[node_id]
        movement.append((node_id, current["x"] - node["x"], current["y"] - node["y"]))
    rows = "".join(
        f'<tr><th scope="row">{escape(node_id)}</th><td>{dx:+g}</td><td>{dy:+g}</td></tr>'
        for node_id, dx, dy in movement
    )
    changed = ", ".join(
        f"<code>{escape(edge_id)}</code>" for edge_id, path in previous_paths.items()
        if path != current_paths[edge_id]
    )

    def spacing(nodes):
        cache, worker = nodes["cache"], nodes["worker"]
        gap = worker["y"] - (cache["y"] + cache["height"])
        offset = cache["x"] + cache["width"] / 2 - (worker["x"] + worker["width"] / 2)
        return gap, offset

    highlight_cache = case == "nudged"
    outcome = ""
    if case == "dot":
        positions = "changed" if any(dx or dy for _, dx, dy in movement) else "stayed the same"
        routes = "changed" if changed else "stayed the same"
        outcome = f"<p>Node positions {positions}. Connector paths {routes}.</p>"
    before_figure = figure(
        directory, viewport, before_stem, "Before", label, spacing(previous_nodes),
        highlight_cache=highlight_cache,
    )
    after_figure = figure(
        directory, viewport, after_stem, "After", label, spacing(current_nodes),
        highlight_cache=highlight_cache,
    )
    return f"""{outcome}
  <div class="pair">
    {before_figure}
    {after_figure}
  </div>
  <p><strong>Changed connector paths.</strong> {changed or "None"}</p>
  <p><strong>Proper crossings.</strong> Before {crossings(previous_paths)}, after {crossings(current_paths)}.</p>
  <table>
    <caption>Node movement in points</caption>
    <thead><tr><th scope="col">Node ID</th><th scope="col">Δx</th><th scope="col">Δy</th></tr></thead>
    <tbody>{rows}</tbody>
  </table>"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compare_directory", type=Path)
    directory = parser.parse_args().compare_directory
    ET.register_namespace("", SVG_NAMESPACE)
    snapshots = {}
    for case in ("nudged", "dot"):
        for phase in ("before", "after"):
            stem = f"refine-{case}-{phase}"
            snapshots[stem] = json.loads((directory / f"{stem}.json").read_text(encoding="utf-8"))
    viewport = common_viewport(snapshots)
    nudged = comparison(directory, snapshots, viewport, "nudged", "Nudged layout")
    baseline = comparison(directory, snapshots, viewport, "dot", "Original dot placement")
    page = f"""<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Dot layout refinement</title>
<style>
  * {{ box-sizing: border-box }}
  body {{ max-width: 96rem; margin: 0 auto; padding: 1.5rem; background: #f5f7f9; color: #172638; font: 1rem/1.5 system-ui, sans-serif }}
  h1, h2, p, figure {{ margin: 0 }}
  h2 {{ margin: 1.5rem 0 .5rem }}
  section > p, details > p {{ margin: .5rem 0 }}
  details {{ margin-top: 1.5rem }}
  summary {{ cursor: pointer; font-weight: 600 }}
  main > p:last-child {{ margin-top: 1rem }}
  .pair {{ display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: .75rem }}
  figure {{ padding: .75rem; background: white; border: 1px solid #cbd5df }}
  figcaption, caption {{ font-weight: 600 }}
  figcaption span {{ display: block; font-weight: 400 }}
  img {{ display: block; width: 100%; height: auto }}
  .links {{ display: flex; flex-wrap: wrap; gap: .75rem; font-size: .875rem }}
  a {{ color: #164e90 }}
  table {{ border-collapse: collapse; font-variant-numeric: tabular-nums }}
  caption {{ text-align: left }}
  th, td {{ padding: .2rem .75rem; border-bottom: 1px solid #cbd5df }}
  th:first-child {{ text-align: left }}
  td {{ text-align: right }}
  @media (max-width: 60rem) {{ .pair {{ grid-template-columns: 1fr }} }}
</style>
<main>
  <h1>Dot layout refinement</h1>
  <p>Refinement aims to align Cache above Worker with a 36-point edge gap while keeping API pinned at its dot position.
  The diagrams share a viewport. Positive movement is right for Δx and down for Δy.</p>
  <section aria-labelledby="nudged-layout">
    <h2 id="nudged-layout">Correcting a deliberate Cache nudge</h2>
    {nudged}
  </section>
  <details>
    <summary>Baseline from the original dot placement</summary>
    <p>The same refinement starts from the original Graphviz dot placement.</p>
    {baseline}
  </details>
  <p>A proper crossing is an intersection strictly inside both a horizontal and a vertical segment
  from different connectors. Each intersecting segment pair counts once. The count excludes
  coincident stretches, endpoint touches and shared ports.</p>
</main>
</html>
"""
    (directory / "refine-comparison.html").write_text(page, encoding="utf-8")


if __name__ == "__main__":
    main()
