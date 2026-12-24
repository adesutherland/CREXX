"""Compare the LLM's whole-page Kubernetes designs at their documentation width."""

from html import escape
import json
from math import ceil
from shutil import copyfile
import xml.etree.ElementTree as ET

from authoring_gallery import SVG, element, label, place
from diagram_layout_aesthetics import polish_guide_review, resolve_polish_guides
from kubernetes_iterations import caption_measures, replay_trials


def comparison_plate(root, paths, filename):
    panels = [(root / path / "diagram.svg", title) for path, title in paths]
    canvas = ET.Element(SVG + "svg", {"width": "1328", "role": "img", "font-family": "system-ui, sans-serif"})
    element(canvas, "title", {}, " and ".join(title for _, title in paths) + " at 640 pixels each")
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
    ET.ElementTree(canvas).write(root / filename, encoding="utf-8", xml_declaration=True)


def polish_figure(root, path, score, title):
    model = json.loads((root / path / "diagram.json").read_text(encoding="utf-8"))
    nodes = {n["id"]: n for n in model["nodes"]}
    overlay = ET.Element(SVG + "svg", {"viewBox": " ".join(map(str, model["bounds"])),
                                        "class": "overlay", "aria-hidden": "true"})
    for guide in score["aesthetics"]["polish_guides"]["guides"]:
        marks = [nodes[guide["reference"]], *(nodes[m["id"]] for m in guide["members"])]
        axis = guide["axis"]
        walk, size = ("y", "height") if axis == "x" else ("x", "width")
        coordinate = str(guide["coordinate_pt"])
        element(overlay, "line", {axis + "1": coordinate, axis + "2": coordinate,
                walk + "1": str(min(n[walk] for n in marks) - 5),
                walk + "2": str(max(n[walk] + n[size] for n in marks) + 5)})
    return f'''<figure><figcaption><strong>{escape(title)}</strong></figcaption>
<div class="figure"><div class="proof"><img width="640" src="{path}/diagram.svg"
alt="{escape(title)} at documentation width">{ET.tostring(overlay, encoding="unicode")}</div></div></figure>'''


def polish_comparison(root, composition, final, scores):
    paths = [(composition, "Selected composition"), (final, "After final polish")]
    proofs = "".join(polish_figure(root, path, scores[path], title) for path, title in paths)
    before, after = (scores[path]["aesthetics"]["polish_guides"]["guides"] for path, _ in paths)
    rows = []
    for a, b in zip(before, after, strict=True):
        if a["id"] != b["id"]:
            raise ValueError("The polish comparison requires the same guides in both proofs")
        marks = ", ".join(m["id"] for m in a["members"])
        rows.append(f'<tr><th>{escape(a["id"].replace("-", " "))}</th><td>{escape(a["reference"])} '
                    f'({escape(a["anchor"])})</td><td>{escape(marks)}</td>'
                    f'<td>{a["maximum_deviation_px"]:.1f}</td><td>{b["maximum_deviation_px"]:.1f}</td></tr>')
    return f'''<input type="checkbox" id="show-guides"><label for="show-guides"> Show the designer’s alignment guides</label>
<div class="stages proofs">{proofs}</div>
<details><summary>Box alignment measurements at 640 pixels</summary><p>Each value is the largest distance from a
member’s named edge or centre to the reference guide, in CSS pixels.</p>
<div class="figure"><table><thead><tr><th>Guide</th><th>Reference</th><th>Members</th><th>Composition</th><th>Polished</th></tr></thead>
<tbody>{"".join(rows)}</tbody></table></div><p><a href="polish-guides.json">Editable guide definitions</a> ·
<a href="{composition}/hints-640.json">Composition measurements</a> ·
<a href="{final}/hints-640.json">Polished measurements</a></p></details>'''


def automatic_findings(root, control, final):
    reports = [json.loads((root / path / "automatic-hints-640.json").read_text()) for path in (control, final)]
    warnings = [[w for w in report["review_prompts"] if w["kind"] == "inferred-alignment"] for report in reports]
    model = json.loads((root / final / "diagram.json").read_text())
    spec = {"guides": [w["suggested_guide"] for w in warnings[0]]}
    (root / "inferred-guides.json").write_text(json.dumps(spec, indent=2) + "\n", encoding="utf-8")
    rows = []
    if spec["guides"]:
        rechecked = polish_guide_review(resolve_polish_guides(model, spec), reports[1]["display"]["scale"])
        for w, guide in zip(warnings[0], rechecked["guides"], strict=True):
            for before, after in zip(w["deviations"], guide["members"], strict=True):
                rows.append(f'<tr><th>{escape(before["node"])}</th><td>{escape(w["evidence"].replace("-", " "))}</td>'
                            f'<td>{escape(w["anchor"])} of {escape(guide["reference"])}</td>'
                            f'<td>{before["deviation_px"]:+.1f} px</td><td>{after["deviation_px"]:.1f} px</td></tr>')
    alternatives = []
    for note in reports[1]["review_prompts"]:
        for other in note.get("competing_alignments", []):
            movers, fixed = (escape(", ".join(other[key])) for key in ("moving", "fixed"))
            alternatives.append(f'<p>The near-guide check also considered the {escape(note["anchor"])} alignment of '
                                f'{movers}. That move would break its existing {escape(other["anchor"])} alignment with {fixed}.</p>')
    return f'''<h3>What the inspector spotted by itself</h3>
<p>Ordinary <code>assess --hints</code> inferred {len(warnings[0])} alignment warnings in the selected
composition, grouped into {len(reports[0]["alignment_review"]["edit_trials"])} edit trials.
It inferred {len(warnings[1])} after polish. Both proofs were frozen before this check was introduced.
Each run used only the reading profile, SVG and geometry.
The last column measures the original inferred guides again on the polished drawing.</p>
<div class="figure"><table><thead><tr><th>Box</th><th>Evidence</th><th>Reference</th><th>Offset before</th><th>Same guide after</th></tr></thead>
<tbody>{"".join(rows)}</tbody></table></div>
<p><a href="{control}/automatic-hints-640.json">Automatic warnings before polish</a> ·
<a href="{final}/automatic-hints-640.json">Automatic warnings after polish</a> ·
<a href="inferred-guides.json">Guides proposed by the inspector</a></p>{"".join(alternatives)}'''


def findings(path):
    hints = json.loads((path / "hints-640.json").read_text(encoding="utf-8"))
    rows = []
    for hint in hints["review_prompts"]:
        marks = hint.get("nodes") or [hint.get("relationship") or hint.get("label") or hint.get("role", "canvas")]
        kind = hint["kind"]
        if kind == "inferred-alignment":
            kind = f'{kind} ({hint["evidence"]}, {hint["anchor"]})'
        rows.append((kind, ", ".join(marks), hint["suggestion"]))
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
    guide_file = root / "polish-guides.json"
    copyfile(examples / guide_file.name, guide_file)
    polish_ids = {t["id"] for t in record["trials"] if t.get("stage") == "polish"}

    def assess_trial(tool, directory):
        guided = directory.name == record["composition"] or directory.name in polish_ids
        return assess(tool, directory, guides=guide_file if guided else None,
                      save_automatic=directory.name in {record["composition"], record["selected"]})

    paths, scores = replay_trials(tool, root, record, "publication", original_score, assess_trial)
    original = paths["original"]
    composition = paths[record["composition"]]
    selected = paths[record["selected"]]
    comparison_plate(root, [(original, "Original"), (selected, "Publication layout")], "publication-comparison.svg")
    comparison_plate(root, [(composition, "Selected composition"), (selected, "After final polish")], "polish-comparison.svg")
    stages = [{"id": "original", "title": "Original overview", "decision": "Starting point",
               "reason": record["first_read"]}, *record["trials"]]
    titles = {s["id"]: s["title"] for s in stages}
    composition_cards, polish_cards = [], []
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
        cards = polish_cards if stage["id"] in polish_ids else composition_cards
        cards.append(f'''<section id="{escape(stage["id"])}"><h3>{escape(stage["title"])}</h3>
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
.proof{{position:relative;width:640px}}.proofs figure{{min-width:0}}.proofs figcaption{{margin:8px 0}}
.overlay{{position:absolute;inset:0;width:100%;height:100%;display:none;pointer-events:none}}
.overlay line{{stroke:#a83b62;stroke-width:1.2;stroke-dasharray:5 4}}#show-guides:checked~.proofs .overlay{{display:block}}
.decision{{color:#455d6b}}p{{max-width:76ch}}section h3,p{{margin:.5em 0}}td,th{{padding:8px;text-align:left;border-bottom:1px solid #bacbd2;vertical-align:top}}
table{{border-collapse:collapse}}code{{overflow-wrap:anywhere}}article{{margin:28px 0}}</style></head><body>
<nav><strong>Kubernetes architecture</strong><a href="index.html">Read the publication layout</a>
<a href="iterations.html">Earlier caption study</a><a href="composition.html">Initial layout study</a>
<a href="journey.html">Fresh design review</a></nav><header><h1>From first drawing to publication</h1>
<p class="lead">{escape(record["brief"])}</p></header>
<p>Each full drawing is shown and measured at 640 CSS pixels. The designer chose the edits after reading the original
and the inspector. This page replays the edits from their stated parents.</p>
<p><a href="#composition-trials">Composition trials</a> · <a href="#polish-trials">Polish trials</a> ·
<a href="publication-comparison.svg">Original and final</a> · <a href="polish-comparison.svg">Composition and polish</a></p>
<article id="polish"><h2>From selected composition to final polish</h2>
<p>{escape(record["polish_brief"])}</p>
{polish_comparison(root, composition, selected, scores)}
{automatic_findings(root, composition, selected)}
<p>{escape(record["polish_read"])}</p></article>
<h2 id="composition-trials">Stage 1 · Select the composition</h2><div class="stages">{"".join(composition_cards)}</div>
<p>{escape(record["blind_read"])}</p>
<h2 id="polish-trials">Stage 2 · Polish the selected composition</h2><div class="stages">{"".join(polish_cards)}</div>
<article id="review"><h2>How the findings were handled</h2>
<p>{escape(record["measurement_note"])}</p>
<details><summary>Original drawing · {len(starting_findings)} current findings and prompts</summary>
{finding_table(starting_findings, notes)}</details>
<details open><summary>Publication layout · {len(final_findings)} current findings and prompts</summary>
{finding_table(final_findings, notes)}</details></article></body></html>'''
    (root / "publication.html").write_text(page, encoding="utf-8")
    return selected, scores[selected]
