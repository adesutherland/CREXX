"""Publish the checked Astronomy Shop drawings at their review width."""

import argparse
from html import escape
import json
from pathlib import Path


VIEWS = [
    ("c4-context", "System context", "Who uses the Shop?"),
    ("c4-container", "Containers", "Where does checkout happen?"),
    ("c4-component", "Inside Checkout", "Which parts handle the order, total its price and publish the result?"),
    ("c4-code", "Inside the order handler", "Which Go method takes the request, and what stops it from shipping?"),
    ("c4-landscape", "System landscape", "Where do orders enter and where does telemetry go?"),
    ("c4-dynamic", "A successful order", "In what order does Checkout charge, ship and publish?"),
    ("c4-deployment", "Compose deployment", "Which running instance receives a charge request?"),
]
CHARTS = [
    ("chart-pie", "Pie chart", "Share of a total"),
    ("chart-bar", "Bar chart", "Category comparison"),
    ("chart-line", "Line chart", "Change over time"),
    ("chart-embedded", "Charts inside a graph", "The same data objects in a parent diagram"),
]
NAV = {"c4-context": "context", "c4-container": "containers"}
UPSTREAM = "https://github.com/open-telemetry/opentelemetry-demo/blob/449b6a4a4761e71848a6e70230a30022c48c7d09"


def gallery(root, charts):
    items = VIEWS + (CHARTS if charts else [])
    nav = []
    sections = []
    for i, (key, title, question) in enumerate(items):
        folder = root / key
        brief = json.loads((folder / "brief.json").read_text())
        for name in ["diagram.svg", "source.diagram", "assessment-640.json"]:
            if not (folder / name).is_file():
                raise ValueError(f"Missing published {key}/{name}")
        anchor = NAV.get(key, key)
        nav.append(f'<a href="#{anchor}">{escape(title)}</a>')
        next_key, next_title, _ = items[(i + 1) % len(items)]
        next_link = f'<a href="#{NAV.get(next_key, next_key)}">{escape(next_title)} →</a>'
        alt = escape(brief.get("purpose") or question, quote=True)
        sections.append(f'''<section id="{anchor}"><h2>{escape(title)}</h2><p>{escape(question)}</p>
<figure><img src="{key}/diagram.svg" width="640" alt="{alt}"></figure>
<p class="links"><a href="{key}/source.diagram">Source</a> · <a href="{key}/assessment-640.json">640 px assessment</a> · {next_link}</p></section>''')
    title = "Astronomy Shop · " + ("Diagram palette" if charts else "C4 views")
    sample = "<p>Charts use labelled example data.</p>" if charts else ""
    html = f'''<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>{title}</title><style>
*{{box-sizing:border-box}}html{{background:#f6f8fa;color:#163146;font:16px/1.5 system-ui,sans-serif}}
body{{max-width:720px;margin:auto;padding:24px 16px 60px}}h1,h2{{line-height:1.15}}h2{{margin:0}}
nav,.links{{display:flex;flex-wrap:wrap;gap:4px 12px}}section{{margin:48px 0}}section>p{{margin:10px 0}}
figure{{margin:0;overflow-x:auto}}figure img{{display:block;width:640px;background:white}}
a{{color:#155d76;text-underline-offset:3px}}footer{{border-top:1px solid #bbc9d0;padding-top:12px}}
</style><main><h1>{title}</h1><nav>{' '.join(nav)}</nav>
{''.join(sections)}</main><footer>{sample}Architecture drawn from the OpenTelemetry demo.
<a href="{UPSTREAM}/src/checkout/main.go">Checkout source</a> · <a href="{UPSTREAM}/compose.yaml">Compose configuration</a></footer></html>'''
    (root / ("palette.html" if charts else "index.html")).write_text(html, encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--charts", action="store_true")
    args = parser.parse_args()
    gallery(args.directory, args.charts)
