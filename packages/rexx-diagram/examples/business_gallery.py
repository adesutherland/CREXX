"""Render the library's business views through the public command, including a common-scale checkout pair."""

from html import escape
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET

from authoring_gallery import SVG, element, label, place


def draw(tool, source, output, view=None):
    result = subprocess.run([tool, "draw", source, output, *(["--view", view] if view else [])],
                            text=True, capture_output=True, timeout=60)
    if result.returncode:
        raise ValueError(result.stderr or result.stdout)
    return json.loads(result.stdout)


def comparison(directory):
    panels = []
    for slug, title in (("checkout-plain", "Plain activity"), ("checkout-lanes", "Activity with swimlanes")):
        image = ET.parse(directory / slug / "diagram.svg").getroot()
        viewport = tuple(map(float, image.get("viewBox").split()))
        panels.append((image, viewport, title))
    gap = 20
    margin = 20
    width = sum(view[2] for _, view, _ in panels) + gap + 2 * margin
    height = max(view[3] for _, view, _ in panels) + 100
    canvas = ET.Element(SVG + "svg", {"viewBox": f"0 0 {width} {height}", "width": str(width),
                                     "height": str(height), "role": "img", "font-family": "system-ui, sans-serif"})
    element(canvas, "title", {}, "Library checkout, plain activity and swimlanes at the same scale")
    element(canvas, "rect", {"width": width, "height": height, "fill": "#F3F5F4"})
    label(canvas, margin, 32, "Library checkout", 22, "#193B39", 680)
    x = margin
    for i, (image, viewport, title) in enumerate(panels):
        label(canvas, x + 5, 65, title, 16, "#294947")
        place(canvas, image, f"checkout-{i}", x, 77, viewport[2], viewport)
        x += viewport[2] + gap
    ET.register_namespace("", SVG[1:-1])
    ET.ElementTree(canvas).write(directory / "checkout-comparison.svg", encoding="utf-8", xml_declaration=True)


def links(slug, artifacts):
    return " · ".join(f'<a href="{slug}/{Path(artifacts[k]).name}">{label}</a>'
                      for k, label in (("svg", "SVG"), ("source", "Source"), ("geometry", "Geometry"), ("brief", "Reading brief")))


def generate(tool, examples, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=target.parent) as temporary:
        directory = Path(temporary) / "gallery"
        directory.mkdir()
        sources = examples / "business"
        plain = draw(tool, examples / "uml/activity.uml", directory / "checkout-plain")
        lanes = draw(tool, sources / "checkout-lanes.diagram", directory / "checkout-lanes")
        comparison(directory)
        cards = []
        navigation = ['<a href="#checkout">Checkout</a>']
        titles = {"org-chart": "Library organisation", "gantt": "Catalogue migration",
                  "strategy-comparison": "Strategic comparison",
                  "strategy-roadmap": "Strategic roadmap",
                  "strategy-transformation": "Transformation map",
                  "strategy-outside-in": "Outside-in assessment",
                  "strategy-matrix": "Strategy matrix",
                  "strategy-swot": "SWOT", "strategy-five-forces": "Five Forces",
                  "strategy-pestle": "PESTLE", "strategy-ansoff": "Ansoff matrix",
                  "strategy-bcg": "BCG growth-share matrix"}
        cases = [(path.stem, path, None) for path in sorted(sources.glob("*.diagram"))
                 if path.stem != "checkout-lanes"]
        cases.append(("archimate-application", sources / "archimate-library.diagram", "application-support"))
        for slug, path, view in cases:
            out = draw(tool, path, directory / slug, view)
            context = json.loads(Path(out["brief"]).read_text(encoding="utf-8"))
            if context["kind"] == "archimate":
                title = "ArchiMate · " + context["selected_view"].replace("-", " ").capitalize()
            else:
                title = titles[slug]
            navigation.append(f'<a href="#{slug}">{escape(title)}</a>')
            cards.append(f'<article id="{slug}"><h2>{escape(title)}</h2>'
                         f'<a href="{slug}/diagram.svg"><img src="{slug}/diagram.svg" alt="{escape(title)}"></a>'
                         f'<p>{links(slug, out)}</p></article>')
        (directory / "index.html").write_text(f'''<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1"><title>Library diagrams</title>
<style>
*{{box-sizing:border-box}}body{{margin:0 auto;max-width:1280px;padding:clamp(1rem,4vw,3rem);background:#f4f6f5;color:#173431;font:16px/1.5 system-ui,sans-serif}}
h1,h2{{line-height:1.16;letter-spacing:-.025em}}h1{{font-size:clamp(2rem,5vw,3.4rem)}}h2{{font-size:1.3rem}}a{{color:#1d6262}}
nav{{display:flex;flex-wrap:wrap;gap:.35rem 1rem;max-width:60rem}}img{{display:block;width:100%;height:auto}}article{{background:white;border:1px solid #d6e1dc;border-radius:14px;padding:1.2rem;min-width:0}}
section{{margin:1.7rem 0}}main{{display:grid;gap:1rem}}main img{{max-height:75vh;object-fit:contain;object-position:left center}}
</style><h1>Library diagrams</h1><nav aria-label="Diagrams">{"".join(navigation)}</nav>
<section id="checkout"><a href="checkout-comparison.svg"><img src="checkout-comparison.svg" alt="The same seven checkout steps, with and without responsibility lanes"></a>
<p>Plain activity · {links("checkout-plain", plain)}<br>Swimlanes · {links("checkout-lanes", lanes)}</p></section>
<main>{"".join(cards)}</main></html>''', encoding="utf-8")
        # Preserve unrelated files in the build tree, and replace only this gallery's products.
        target.mkdir(exist_ok=True)
        for item in directory.iterdir():
            dest = target / item.name
            if item.is_dir() and dest.exists():
                shutil.rmtree(dest)
            os.replace(item, dest)


if __name__ == "__main__":
    generate(*map(Path, sys.argv[1:]))
