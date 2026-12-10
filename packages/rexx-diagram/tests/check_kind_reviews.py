"""Replay the catalogue's visual decisions with the public command at 640 CSS pixels."""

import argparse
from collections import Counter
from html import escape
import json
from math import isclose
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

from check_c4 import CASES as C4_CASES, check as check_c4
from check_charts import CASES as CHART_CASES, EMBEDDED, check as check_charts


CASES = Path(__file__).with_name("kind-review")
sys.path.insert(0, str(CASES.parents[1] / "examples"))
from diagram_edits import check_schedule_positions


OWNERS = ("nodes", "containers")
ROUTES = ("edges", "spans")


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def invoke(tool, *args):
    process = subprocess.run([tool, *args], capture_output=True, text=True, timeout=90)
    if process.returncode:
        raise ValueError(f"{args[0]}: {process.stderr or process.stdout}")
    return json.loads(process.stdout)


def changed_source(source, edits):
    for edit in edits:
        assert source.count(edit["old"]) == 1 and edit["old"] != edit["new"], edit
        source = source.replace(edit["old"], edit["new"])
    return source


def model_facts(model):
    records = []
    for group in OWNERS + ROUTES:
        for obj in model.get(group, []):
            fields = ("id", "parent", "shape") if group in OWNERS else ("id", "source", "target", "line", "head", "label")
            records.append((group, *(obj.get(key) for key in fields)))
    return Counter(records)


def editable_facts(model):
    return {node["id"]: (node["label"], {(t["id"], t["text"]) for t in node.get("texts", [])})
            for node in model["nodes"]}


def business_facts(brief):
    # Compare data-bearing fields independent of row order, caption wording and generated coordinates.
    lengths = {"element": 3, "view": 2, "role": 2, "task": 4, "milestone": 3,
               "plot": 4, "item": 3, "option": 4, "lane": 2, "title": 1}
    result = []
    for entry in brief["source_evidence"]:
        tokens = entry["declaration"].split()
        result.append(tuple(tokens[:lengths.get(tokens[0], len(tokens))]))
    return Counter(result)


def portfolio_positions(model):
    nodes = {node["id"]: node for node in model["nodes"]}
    points = {t["text"]: t["point"] for t in nodes["@portfolio"]["texts"] if t["id"].startswith("@point-")}
    return {t["id"]: points[t["text"].split()[0]] for t in nodes["@portfolio-key"]["texts"] if not t["id"].startswith("@")}


def check_expected(expect, proofs):
    values = []
    for proof in proofs:
        if "metric" in expect:
            values.append(sum(f["status"] == "fail" and f["metric"] == expect["metric"]
                              for f in proof["hints"]["reading_findings"]))
        else:
            obj, = [v for v in proof["model"][expect["collection"]] if v["id"] == expect["id"]]
            for field in expect["field"]:
                obj = obj[field]
            values.append(obj)
    if "change" in expect:
        if expect["change"] in ("fewer", "decreases"):
            assert values[0] > values[1], (expect, values)
        else:
            assert expect["change"] in ("more", "increases") and values[0] < values[1], (expect, values)
    else:
        for actual, specified in zip(values, (expect["original"], expect["trial"])):
            if isinstance(specified, (int, float)):
                assert isclose(actual, specified, abs_tol=1e-6), (expect, values)
            else:
                assert actual == specified, (expect, values)
    return values


def render(tool, directory, case, sourcefile, guide):
    view = ["--view", case["view"]] if "view" in case else []
    assert invoke(tool, "check", sourcefile)["syntax"] == "valid"
    files = invoke(tool, "draw", sourcefile, directory, "--purpose", case["purpose"], *view)
    brief = read(Path(files["brief"]))
    profile = read(Path(files["profile"]))
    assert brief["review_selector"] == case["selector"] and files["kind"] == guide["source_kind"]
    assert brief["purpose"] == case["purpose"] and brief["reading_questions"]
    assert profile["task"].startswith(case["purpose"]) and all(q in profile["task"] for q in brief["reading_questions"])
    assert brief.get("selected_view") == case.get("view") and profile["path"] == []
    hints = invoke(tool, "assess", files["profile"], files["svg"], files["geometry"], "--width", "640", "--hints")
    assert hints["review"] == {k: guide[k] for k in ("selector", "composition", "polish", "preserve")}
    assert isclose(hints["display"]["width_px"], 640)
    counts = Counter(f["status"] for f in hints["reading_findings"])
    assert all(hints["counts"][k] == counts[k] for k in ("fail", "unmeasured"))
    assert all(f.get("reason") for f in hints["reading_findings"] if f["status"] == "unmeasured")
    if case["selector"] in {"sequence", "timing", "gantt", "org-chart", "archimate", "swimlane"} or case["selector"].startswith("strategy-"):
        assert hints["alignment_review"]["status"] == "notation-constrained"
        assert not hints["alignment_review"]["edit_trials"]
        assert not any(p["kind"] in {"gap", "inferred-alignment", "alignment", "box-size"} for p in hints["review_prompts"])
    (directory / "hints-640.json").write_text(json.dumps(hints, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    return {"brief": brief, "profile": profile, "hints": hints, "model": read(Path(files["geometry"])),
            "source": Path(files["source"]).name}


STYLE = """
*{box-sizing:border-box}html{color:#183448;background:#f4f7f9;font:16px/1.55 system-ui,sans-serif}
body{margin:auto;padding:24px clamp(12px,3vw,48px) 48px;max-width:1480px}a{color:#105b77}
h1,h2,h3{line-height:1.2}h1{font-size:clamp(1.6rem,3vw,2.5rem)}p{max-width:90ch}
.pair{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,650px),1fr));gap:14px}
figure{min-width:0;margin:0;background:white;border:1px solid #c6d2da;border-radius:8px;padding:8px}
.scroll{overflow:auto}figure img{display:block;width:640px;max-width:none}figcaption{padding:6px 3px}
table{width:100%;border-collapse:collapse;background:white}td,th{text-align:left;padding:9px 12px;border-bottom:1px solid #d7e1e6}
tr:hover{background:#edf4f6}details{margin:16px 0;border-top:1px solid #c6d2da;padding-top:10px}
"""


def page(title, body):
    return (f'<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" '
            f'content="width=device-width, initial-scale=1"><title>{escape(title)}</title><style>{STYLE}</style>'
            f'<main><h1>{escape(title)}</h1>{body}</main></html>')


def write_comparison(folder, case, title, guide, proofs, effect):
    figures = []
    final = case.get("after_read", case)["selected"]
    for name, proof in zip(("original", "trial"), proofs):
        hints = proof["hints"]
        counts = hints["counts"]
        label = name.title() + (" · recommended" if name == final else "")
        figures.append(f'<figure><figcaption><strong>{label}</strong></figcaption><div class="scroll">'
                       f'<a href="{name}/diagram.svg"><img width="640" src="{name}/diagram.svg" '
                       f'alt="{escape(title)} {name} proof at 640 CSS pixels"></a></div><figcaption>'
                       f'{counts["pass"]} passed · {counts["fail"]} failed · {counts["unmeasured"]} unmeasured<br>'
                       f'<a href="{name}/{proof["source"]}">Editable source</a> · '
                       f'<a href="{name}/hints-640.json">Inspector findings</a> · <a href="{name}/brief.json">Brief</a>'
                       '</figcaption></figure>')
    choice = case["purpose_choice"]
    blind = case["visual_read"]
    body = (f'<a href="../index.html">All diagram types</a><p>{escape(case["purpose"])}</p>'
            f'<div class="pair">{"".join(figures)}</div><h2>Designer’s first choice · {case["selected"].title()}</h2><p>{escape(case["reason"])}</p>'
            f'<p><strong>Reading check.</strong> {escape(case["answer"])}</p>'
            f'<h3>Independent visual read · {escape(blind["selected"].title())}</h3>'
            f'<p>The reader saw the {escape(blind["proof_a"])} as A and the '
            f'{"trial" if blind["proof_a"] == "original" else "original"} as B. {escape(blind["reason"])}</p>'
            f'<p>{escape(blind["question"])} {escape(blind["answer"])}</p>')
    if "first_read" in blind:
        first = blind["first_read"]
        body += (f'<p>On the first read the secondary question led the reader to choose '
                 f'<strong>{escape(first["selected"])}</strong>. {escape(first["reason"])}</p>')
    if "after_read" in case:
        body += f'<h3>Decision after the blind read · {final.title()}</h3><p>{escape(case["after_read"]["reason"])}</p>'
    body += (f'<h2>Why this view</h2><p>{escape(case["why_kind"])} The alternative considered was '
            f'<code>{escape(case["alternative"])}</code>.</p><p>An independent reader given only the purpose chose '
            f'<strong>{escape(choice["selector"])}</strong>. {escape(choice["why"])}</p>'
            '<details><summary>Review guidance and tested edit</summary>')
    for key in ("composition", "polish", "preserve"):
        body += f'<p><strong>{key.title()}.</strong> {escape(guide[key])}</p>'
    body += (f'<p>Measured change for <code>{escape(str(case["expect"].get("metric") or case["expect"]["id"]))}</code>'
             f' from {escape(str(effect[0]))} to {escape(str(effect[1]))}.</p>'
             f'<pre class="scroll">{escape(json.dumps(case["edits"], ensure_ascii=False, indent=2))}</pre></details>')
    (folder / "index.html").write_text(page(title, body), encoding="utf-8")


def replay(tool, folder, case, guide):
    folder.mkdir()
    syntax = invoke(tool, "guide", "syntax", case["selector"], "--json")
    original = syntax["example"]["source"]
    proofs = []
    source = folder / Path(syntax["example"]["path"]).name
    for side, text in (("original", original), ("trial", changed_source(original, case["edits"]))):
        source.write_text(text, encoding="utf-8")
        proofs.append(render(tool, folder / side, case, source, guide))
    source.unlink()
    before, after = proofs
    assert before["profile"] == after["profile"]
    assert (folder / "original/diagram.svg").read_bytes() != (folder / "trial/diagram.svg").read_bytes()
    for side, expected in case.get("caption_contacts", {}).items():
        hints = {"original": before, "trial": after}[side]["hints"]
        contacts = {w["label"]: sorted(hit["route"] for hit in w["contacts"])
                    for w in hints["review_prompts"] if w["kind"] == "caption-on-connector"}
        assert contacts == expected, (side, contacts)
    assert model_facts(before["model"]) == model_facts(after["model"]), "owner or relationship change"
    if guide["source_kind"] in ("org-chart", "gantt", "strategy", "archimate"):
        assert business_facts(before["brief"]) == business_facts(after["brief"]), "data or projection change"
    else:
        assert editable_facts(before["model"]) == editable_facts(after["model"]), "node or compartment text change"
    if case["selector"] == "gantt":
        check_schedule_positions(before["model"], after["model"])
    if case["selector"] == "strategy-bcg":
        assert portfolio_positions(before["model"]) == portfolio_positions(after["model"])
    assert any(obj["id"] == case["witness"] for group in OWNERS + ROUTES for obj in before["model"].get(group, []))
    assert case["selected"] in ("original", "trial") and case["answer"] and case["reason"]
    assert case.get("after_read", case)["selected"] in ("original", "trial")
    assert case["visual_read"]["selected"] in ("original", "trial", "tie") and case["visual_read"]["answer"]
    title = guide["title"] + (" · " + case["view"].replace("-", " ").capitalize() if "view" in case else "")
    write_comparison(folder, case, title, guide, proofs, check_expected(case["expect"], proofs))
    return title


def case_id(case):
    return case["selector"] + ("-" + case["view"] if "view" in case else "")


def check(tool, destination, only=None):
    cases = [case for file in sorted(CASES.glob("*.json")) for case in read(file)]
    kinds = invoke(tool, "guide", "kinds", "--json")["kinds"]
    assert invoke(tool, "brief", "--purpose", "Choose the evidence needed by the reader")["available_views"] == kinds
    assert Counter([*(c["selector"] for c in cases), *C4_CASES, *CHART_CASES]) == Counter(
        [*(k for k in kinds if k != "strategy"), "archimate"])
    assert {c["view"] for c in cases if c["selector"] == "archimate"} == {"service-delivery", "application-support"}
    if only:
        if only in C4_CASES:
            check_c4(tool, only=only)
            print(f"Passed 640 px review: {only}")
            return
        if only in (*CHART_CASES, EMBEDDED):
            check_charts(tool, only=only)
            print(f"Passed 640 px review: {only}")
            return
        matches = [case for case in cases if case_id(case) == only or case["selector"] == only]
        if not matches:
            raise ValueError(f"Unknown review case {only!r}")
        with TemporaryDirectory() as scratch:
            for case in matches:
                guide = invoke(tool, "guide", "review", case["selector"], "--json")
                replay(tool, Path(scratch) / case_id(case), case, guide)
                print(f"Passed 640 px review: {case_id(case)}")
        return
    assert destination.name == "kind-reviews" and not destination.is_symlink()
    check_c4(tool)
    check_charts(tool)
    destination.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=destination.parent) as scratch:
        gallery = Path(scratch) / "kind-reviews"
        gallery.mkdir()
        rows = []
        matched = 0
        agreement = 0
        ties = 0
        for case in cases:
            selector = case["selector"]
            assert case["alternative"] in kinds and case["alternative"] != selector
            assert case["purpose_choice"]["selector"] in kinds
            matched += case["purpose_choice"]["selector"] == selector
            agreement += case["visual_read"]["selected"] == case["selected"]
            ties += case["visual_read"]["selected"] == "tie"
            guide = invoke(tool, "guide", "review", selector, "--json")
            slug = case_id(case)
            try:
                title = replay(tool, gallery / slug, case, guide)
            except Exception as exc:
                raise AssertionError(f"{slug}: {exc}") from exc
            rows.append(f'<tr><th scope="row"><a href="{slug}/index.html">{escape(title)}</a></th>'
                        f'<td>{escape(case["purpose"])}</td><td>{case["selected"].title()}</td><td>{case["visual_read"]["selected"].title()}</td>'
                        f'<td>{case.get("after_read", case)["selected"].title()}</td></tr>')
        intro = (f'<p>Each pair uses the same reader question and reading thresholds at 640 CSS pixels. '
                 f'The independent selector chose the same view from the purpose alone in {matched} of {len(cases)} cases.'
                 f' Readers who saw anonymous pairs preferred the designer’s first choice in {agreement}, selected the other drawing in '
                 f'{len(cases)-agreement-ties} and found {ties} tied. Each page links the editable drawings and inspector findings.</p>')
        intro += ('<p>The Astronomy Shop C4 views, standalone charts and the graph containing the same charts '
                  'also have publication-width checks.</p>')
        table = '<table><thead><tr><th>View</th><th>Reader’s decision</th><th>First choice</th><th>Blind reader</th><th>Recommended</th></tr></thead>'
        (gallery / "index.html").write_text(page("Reviewing each diagram type", intro + table + "<tbody>" + "".join(rows) + "</tbody></table>"), encoding="utf-8")
        previous = Path(scratch) / "previous"
        if destination.exists():
            index = destination / "index.html"
            if not index.is_file() or "<title>Reviewing each diagram type</title>" not in index.read_text(encoding="utf-8"):
                raise ValueError(f"Expected a generated gallery at {destination}")
            destination.rename(previous)
        try:
            gallery.rename(destination)
        except OSError:
            if previous.exists():
                previous.rename(destination)
            raise
    print(f"Reviewed {len(cases)} pairs at 640 CSS pixels. Gallery: {destination / 'index.html'}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tool", type=Path)
    parser.add_argument("destination", nargs="?", type=Path, help="Output kind-reviews gallery directory for the full replay")
    parser.add_argument("--case", help="Test a single selector or named ArchiMate projection in a temporary directory")
    args = parser.parse_args()
    if (args.case is None) == (args.destination is None):
        parser.error("Supply a gallery directory for all cases or --case for a focused check")
    check(args.tool.resolve(), args.destination.absolute() if args.destination else None, args.case)
