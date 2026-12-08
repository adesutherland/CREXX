"""Compare the LLM's whole-page Kubernetes designs at their documentation width."""

from html import escape
import json
from math import ceil
import xml.etree.ElementTree as ET

from authoring_gallery import SVG, element, label, place
from kubernetes_iterations import caption_measures, replay_trials


def comparison_plate(root, paths):
    panels = [(root / path / "diagram.svg", title) for path, title in paths]
    canvas = ET.Element(SVG + "svg", {"width": "1328", "role": "img", "font-family": "system-ui, sans-serif"})
    element(canvas, "title", {}, "Kubernetes workload overview, original and publication layout at 640 pixels each")
    element(canvas, "rect", {"width": "100%", "height": "100%", "fill": "white"})
    height = 0
    for i, (file, title) in enumerate(panels):
        diagram = ET.parse(file).getroot()
        view = tuple(map(float, diagram.get("viewBox").split()))
        x = 16 + 656 * i
        label(canvas, x, 27, title, 17)
        height = max(height, place(canvas, diagram, f"figure-{i}", x, 42, 640, view))
    canvas.set("height", str(ceil(height + 16)))
    canvas.set("viewBox", f"0 0 1328 {canvas.get('height')}")
    ET.register_namespace("", SVG[1:-1])
    ET.ElementTree(canvas).write(root / "publication-comparison.svg", encoding="utf-8", xml_declaration=True)


def findings(path):
    hints = json.loads((path / "hints-640.json").read_text(encoding="utf-8"))
    rows = []
    for hint in hints["review_prompts"]:
        marks = hint.get("nodes") or [hint.get("relationship") or hint.get("label") or hint.get("role", "canvas")]
        rows.append((hint["kind"], ", ".join(marks), hint["suggestion"]))
    for item in hints["reading_findings"]:
        rows.append((item["metric"], item["id"], f'{item["status"]} · {item["value"]} {item["units"]}, threshold {item["threshold"]}'))
    for item in hints["appearance_advice"]:
        rows.append(("appearance", item.get("id", ""), str(item)))
    return rows


def finding_table(items, notes):
    rows = []
    for kind, marks, observation in items:
        key = f"{kind} / {marks}"
        response = next((note["response"] for note in notes if key in note["findings"]), None)
        rows.append(f'<tr><th scope="row">{escape(kind)}<br><code>{escape(marks)}</code></th>'
                    f'<td>{escape(observation)}</td><td>{escape(response or "New on this render. Review at publication width.")}</td></tr>')
    if not rows:
        return "<p>The current assessment has no outstanding findings or design prompts.</p>"
    return ('<table><thead><tr><th>Finding and marks</th><th>Inspector</th><th>Design decision</th></tr></thead>'
            f'<tbody>{"".join(rows)}</tbody></table>')


def publication_review(tool, root, examples, original_score, assess, style):
    record = json.loads((examples / "publication-edits.json").read_text(encoding="utf-8"))
    paths, scores = replay_trials(tool, root, record, "publication", original_score, assess)
    original = paths["original"]
    selected = paths[record["selected"]]
    comparison_plate(root, [(original, "Original"), (selected, "Publication layout")])
    stages = [{"id": "original", "title": "Original overview", "decision": "Starting point",
               "reason": record["first_read"]}, *record["trials"]]
    titles = {s["id"]: s["title"] for s in stages}
    cards = []
    positions = {}
    for stage in stages:
        path = paths[stage["id"]]
        model = json.loads((root / path / "diagram.json").read_text(encoding="utf-8"))
        current = {n["id"]: (n["x"], n["y"]) for n in model["nodes"]}
        positions[stage["id"]] = current
        parent = stage.get("parent")
        previous = positions[parent] if parent else current
        moved = [id_ for id_, xy in current.items() if xy != previous[id_]]
        movement = (f'{len(moved)} of {len(current)} boxes moved from {escape(titles[parent])}.' if parent else
                    f'{len(current)} boxes in the original drawing.')
        score = scores[path]
        caption_hits = caption_measures(score)["caption_contacts"]
        glyph = score["aesthetics"]["typography"]["glyph_height_px"]["minimum"]["value"]
        cards.append(f'''<section id="{escape(stage["id"])}"><h2>{escape(stage["title"])}</h2>
<p class="decision">{escape(stage["decision"])} · {movement}</p>
<div class="figure"><a href="{path}/diagram.svg"><img width="640" src="{path}/diagram.svg" alt="{escape(stage["title"])}"></a></div>
<p>{escape(stage["reason"])}</p><p>Smallest visible glyph {glyph:.1f} px · Captions touching a line {caption_hits}
 · Design hints {len(score["aesthetics"]["review_prompts"])} · Failed checks {score["counts"]["fail"]} · Unmeasured {score["counts"]["unmeasured"]}</p>
<p><a href="{path}/source.uml">Editable source</a> · <a href="{path}/hints-640.json">All hints</a>
 · <a href="{path}/score-640.json">Full assessment</a></p></section>''')
    notes = record["finding_responses"]
    starting_findings, final_findings = (findings(root / path) for path in (original, selected))
    page = f'''<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1"><title>Kubernetes · From first drawing to publication</title>
<style>{style}
body{{max-width:1416px}}.stages{{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,640px),1fr));gap:24px}}
.stages section{{min-width:0;border-top:2px solid #42697b;padding-top:12px}}.figure{{overflow-x:auto}}.figure img{{display:block;width:640px;max-width:none}}
.decision{{color:#455d6b}}p{{max-width:76ch}}section h2,p{{margin:.5em 0}}td,th{{padding:8px;text-align:left;border-bottom:1px solid #bacbd2;vertical-align:top}}
table{{border-collapse:collapse}}code{{overflow-wrap:anywhere}}article{{margin:28px 0}}</style></head><body>
<nav><strong>Kubernetes architecture</strong><a href="index.html">Read the publication layout</a>
<a href="iterations.html">Earlier caption study</a><a href="composition.html">Initial layout study</a></nav><header><h1>From first drawing to publication</h1>
<p class="lead">{escape(record["brief"])}</p></header>
<p>Each full drawing is shown and measured at 640 CSS pixels. The designer chose the edits after reading the original
and the inspector. This page replays the edits from their stated parents.</p>
<p><a href="publication-comparison.svg">Original and selected layout side by side</a> ·
<a href="#review">Blind reading and outstanding findings</a></p>
<div class="stages">{"".join(cards)}</div><article id="review"><h2>Independent reading</h2>
<p>{escape(record["blind_read"])}</p><h2>How the findings were handled</h2>
<p>{escape(record["measurement_note"])}</p>
<details><summary>Original drawing · {len(starting_findings)} current findings and prompts</summary>
{finding_table(starting_findings, notes)}</details>
<details open><summary>Publication layout · {len(final_findings)} current findings and prompts</summary>
{finding_table(final_findings, notes)}</details></article></body></html>'''
    (root / "publication.html").write_text(page, encoding="utf-8")
    return selected, scores[selected]
