"""Replay and display the source edits chosen in the independent Kubernetes reading."""

from html import escape
import json
import xml.etree.ElementTree as ET

from authoring_gallery import SVG, element, label, place
from business_gallery import draw


WATCH = "span:watch-pods"


def edited_source(parent, declarations):
    """Replace matching authored declarations, appending newly introduced caption offsets."""
    lines = parent.splitlines()
    for declaration in declarations:
        key = declaration.split()[:2]
        rows = [i for i, line in enumerate(lines) if line.split()[:2] == key]
        if len(rows) == 1:
            lines[rows[0]] = declaration
        elif not rows and key[0] == "caption-offset":
            lines.append(declaration)
        else:
            raise ValueError(f"Expected one original declaration for {declaration}")
    return "\n".join(lines) + "\n"


def caption_measures(score):
    visible = [c for c in score["checks"] if c["metric"] == "glyph-visible"]
    ink = next(c["evidence"] for c in visible if c["id"] == WATCH)
    hits = ink["route_contacts"]
    return {
        "watch_overlap": sum(hit["overlap_px2"] for hit in hits if hit["route"] == "watch-pods"),
        "watch_fraction": ink["painted_fraction"],
        "caption_contacts": sum(bool(c["evidence"]["route_contacts"]) for c in visible if c["id"].startswith("span:")),
        "covered": [(c["id"].removeprefix("span:"), c["evidence"]["painted_fraction"])
                    for c in visible if c["id"].startswith("span:") and c["evidence"]["painted_fraction"] < 1],
    }


def caption_comparison(root, stages, scores):
    """Use the native SVG, at twice its fitted scale, centred on each selected caption."""
    width = 392 * len(stages) + 8
    canvas = ET.Element(SVG + "svg", {"viewBox": f"0 0 {width} 170", "width": str(width), "height": "170",
                                       "role": "img", "font-family": "system-ui, sans-serif"})
    element(canvas, "title", {}, "Watch assigned Pods, original and both caption placements at equal magnification")
    element(canvas, "rect", {"width": "100%", "height": "100%", "fill": "white"})
    for index, (title, path) in enumerate(stages):
        score = scores[path]
        model = json.loads((root / path / "diagram.json").read_text(encoding="utf-8"))
        span = next(s for s in model["spans"] if s["id"] == "watch-pods")
        x, y = span["label_position"]
        scale = score["display"]["scale"] * 2
        crop_width, crop_height = 376 / scale, 116 / scale
        left = 12 + 392 * index
        label(canvas, left, 25, title, 16)
        place(canvas, ET.parse(root / path / "diagram.svg").getroot(), f"caption-{index}",
              left, 40, 376, (x - crop_width / 2, y - crop_height / 2, crop_width, crop_height))
    ET.register_namespace("", SVG[1:-1])
    ET.ElementTree(canvas).write(root / "watch-captions.svg", encoding="utf-8", xml_declaration=True)


def replay_trials(tool, root, record, prefix, original_score, assess):
    original = "overview-before"
    paths = {"original": original}
    scores = {original: original_score}
    source = root / f"{prefix}-trial.diagram"
    for trial in record["trials"]:
        path = prefix + "/" + trial["id"]
        parent = root / paths[trial["parent"]] / "source.uml"
        source.write_text(edited_source(parent.read_text(encoding="utf-8"), trial["declarations"]), encoding="utf-8")
        draw(tool, source, root / path)
        scores[path] = assess(tool, root / path)
        if scores[path]["profile"] != original_score["profile"]:
            raise ValueError(f'{trial["id"]} changed the original reading profile')
        paths[trial["id"]] = path
    source.unlink()
    return paths, scores


def render_review(tool, root, examples, original_score, assess, style):
    record = json.loads((examples / "reader-edits.json").read_text(encoding="utf-8"))
    paths, scores = replay_trials(tool, root, record, "reader", original_score, assess)
    original = paths["original"]
    selected = paths[record["selected"]]
    caption_comparison(root, [("Original", original), ("Above the line · kept", selected),
                              ("Below the line · set aside", paths[record["caption_alternative"]])], scores)
    stages = [{"id": "original", "title": "Original overview", "decision": "Starting drawing",
               "reason": record["first_read"]}, *record["trials"]]
    titles = {s["id"]: s["title"] for s in stages}
    cards = []
    for stage in stages:
        path = paths[stage["id"]]
        score = scores[path]
        measures = caption_measures(score)
        origin = f' · From {escape(titles[stage["parent"]])}' if "parent" in stage else ""
        covered = ", ".join(f'{escape(id_)} ({1-frac:.0%} covered)' for id_, frac in measures["covered"])
        covered = f"<p>Boxes cover caption ink on {covered}.</p>" if covered else ""
        edits = "\n".join(escape(line) for line in stage.get("declarations", []))
        edits = f"<details><summary>Source edits</summary><pre>{edits}</pre></details>" if edits else ""
        cards.append(f'''<section id="{escape(stage['id'])}"><h2>{escape(stage["title"])}</h2>
<p class="status">{escape(stage["decision"])}{origin}</p>
<div class="figure"><img width="640" src="{path}/diagram.svg" alt="{escape(stage["title"])} at 640 CSS pixels"></div>
<p>{escape(stage["reason"])}</p><p>Watch caption overlap with its own line <strong>{measures["watch_overlap"]:.2f} px²</strong>.
Captions touching a connector <strong>{measures["caption_contacts"]}</strong>.</p>{covered}{edits}
<p><a href="{path}/source.uml">Source</a> · <a href="{path}/diagram.svg">SVG</a> ·
<a href="{path}/hints-640.json">Inspector hints</a> · <a href="{path}/score-640.json">Measurements</a></p></section>''')
    page = f'''<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>LLM review · Kubernetes</title><style>{style}
body{{max-width:1396px}}.iterations{{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,640px),1fr));gap:26px}}
section{{min-width:0;border-top:2px solid #526b75;padding-top:10px}}.figure{{overflow-x:auto}}.figure img{{display:block;width:640px;max-width:none}}
.status{{color:#455d6b;margin:2px 0 8px}}section p{{max-width:70ch}}.closeup{{width:min(100%,1184px);height:auto}}pre{{overflow:auto}}
</style></head><body><nav><strong>Kubernetes architecture</strong><a href="index.html">System overview</a>
<a href="publication.html">Whole-page design review</a>
<a href="composition.html">Earlier layout comparison</a></nav><header><h1>How an LLM revised the captions</h1>
<p class="lead">{escape(record["task"])}</p></header><p>A fresh reviewer saw the original drawing first and then used the inspector.
Each figure is 640 CSS pixels wide. The gallery replays the reviewer’s authored edits and measures them again at that width.</p>
<p><a href="#{escape(record["selected"])}">Go to the selected drawing</a></p>
<img class="closeup" src="watch-captions.svg" alt="Original, upper and lower watch captions, at equal magnification">
<div class="iterations">{"".join(cards)}</div>
<footer>{escape(record["secondary_read"])}</footer></body></html>'''
    (root / "iterations.html").write_text(page, encoding="utf-8")
