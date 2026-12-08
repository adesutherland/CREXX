"""Replay a fresh composition and polish review of the Kubernetes overview."""

from collections import Counter
from html import escape
import json
import re
from shutil import copyfile

from business_gallery import draw
from kubernetes_journey_findings import journey_findings
from kubernetes_publication import comparison_plate


PHASES = ("original", "composition", "polish")
ACTIONS = {"acted": "Acted on", "tried": "Tried", "left": "Left as drawn", "superseded": "Superseded"}


def check_lineage(record):
    stages = record["stages"]
    if {stage["phase"] for stage in stages} != set(PHASES) or stages[0]["phase"] != "original":
        raise ValueError("The journey needs an original followed by composition and polish trials")
    phases = {}
    previous_phase = 0
    for stage in stages:
        id_, parent, phase = (stage[key] for key in ("id", "parent", "phase"))
        if not re.fullmatch(r"[a-z0-9][a-z0-9_-]*", id_) or id_ in phases:
            raise ValueError(f"Invalid or duplicate journey stage ID {id_!r}")
        phase_index = PHASES.index(phase)
        if phase_index < previous_phase:
            raise ValueError(f"Journey stage {id_} breaks phase order")
        if phase == "original":
            if phases or parent is not None or stage["edits"]:
                raise ValueError(f"Journey stage {id_} must be the unedited original")
        elif parent not in phases:
            raise ValueError(f"Journey stage {id_} needs an earlier parent, found {parent!r}")
        elif phase == "polish" and parent != record["composition"] and phases[parent] != "polish":
            raise ValueError(f"Polish trial {id_} must descend from the selected composition")
        phases[id_] = phase
        previous_phase = phase_index
    if phases.get(record["composition"]) not in ("original", "composition"):
        raise ValueError("The selected composition must come from the first stage")
    if record["selected"] != record["composition"] and phases.get(record["selected"]) != "polish":
        raise ValueError("The final choice must be the selected composition or one of its polish trials")


def apply_edits(source, edits, stage_id):
    """Use physical line numbers in the parent, including for insertions and deletions."""
    original = source.splitlines()
    lines = original.copy()
    next_start = len(original) + 1
    for edit in sorted(edits, key=lambda edit: edit["line"], reverse=True):
        start = edit["line"] - 1
        old, new = edit["old"], edit["new"]
        end = start + len(old)
        location = f'Journey stage {stage_id}, parent line {edit["line"]}'
        if start < 0 or end > len(original):
            raise ValueError(f"{location}: edit falls outside the source")
        if max(start + 1, end) > next_start:
            raise ValueError(f"{location}: overlapping edits")
        if original[start:end] != old:
            raise ValueError(f"{location}: expected lines {old!r}, found {original[start:end]!r}")
        lines[start:end] = new
        next_start = start
    return "\n".join(lines) + ("\n" if lines and source.endswith("\n") else "")


def finding_responses(stage, findings):
    expected = {finding["key"] for finding in findings}
    responses = {}
    duplicates = set()
    for response in stage["responses"]:
        if response["action"] not in ACTIONS or not response["keys"] or not response["reason"].strip():
            raise ValueError(f'Journey stage {stage["id"]}: each response needs findings, an action and a reason')
        for key in response["keys"]:
            if key in responses:
                duplicates.add(key)
            responses[key] = response
    problems = []
    for issue, keys in (("unknown", responses.keys() - expected), ("missing", expected - responses.keys()),
                        ("duplicate", duplicates)):
        if keys:
            problems.append(f'{issue} finding responses: {", ".join(sorted(keys))}')
    if problems:
        raise ValueError(f'Journey stage {stage["id"]}: {"; ".join(problems)}')
    return responses


def stage_card(stage, path, titles, findings, responses, record):
    id_, parent = stage["id"], stage["parent"]
    roles = []
    if stage["phase"] == "original":
        roles.append("Starting drawing")
    if id_ == record["composition"]:
        roles.append("Selected composition and polish control")
    if id_ == record["selected"]:
        roles.append("Final choice")
    if parent is not None:
        roles.append(f'From <a href="#stage-{parent}">{escape(titles[parent])}</a>')
    rows = []
    for finding in findings:
        key = finding["key"]
        response = responses[key]
        rows.append(f'''<li data-finding="{escape(key)}"><h4>{escape(finding["title"])}</h4>
<p class="category">{escape(finding["category"])}</p><p>{escape(finding["message"])}</p>
<p><strong>{ACTIONS[response["action"]]}.</strong> {escape(response["reason"])}</p></li>''')
    ledger = f'<ul class="ledger">{"".join(rows)}</ul>' if rows else '<p>No findings or advice at this width.</p>'
    title = escape(stage["title"])
    return f'''<article id="stage-{id_}"><h3>{title}</h3>
<p class="roles">{" · ".join(roles)}</p><p>{escape(stage["intent"])}</p>
<figure><div class="proof" role="region" aria-label="{title} at 640 CSS pixels" tabindex="0">
<img width="640" src="{path}/diagram.svg" alt="Kubernetes workload placement diagram"></div>
<figcaption>{escape(stage["observation"])}</figcaption></figure>
<p><strong>Decision.</strong> {escape(stage["decision"])}</p>
<p class="files"><a href="{path}/source.uml">Editable source</a> · <a href="{path}/diagram.svg">SVG</a> ·
<a href="{path}/hints-640.json">Full findings</a> · <a href="{path}/score-640.json">Full assessment</a></p>
<details><summary>Decisions on inspector findings ({len(rows)})</summary>{ledger}</details></article>'''


def journey_page(record, paths, findings, style):
    titles = {stage["id"]: stage["title"] for stage in record["stages"]}
    cards = {phase: [] for phase in PHASES}
    overview = []
    headings = "".join(f'<th scope="col">{label}</th>' for label in ACTIONS.values())
    for stage in record["stages"]:
        id_ = stage["id"]
        responses = finding_responses(stage, findings[id_])
        cards[stage["phase"]].append(stage_card(stage, paths[id_], titles, findings[id_], responses, record))
        counts = Counter(response["action"] for response in responses.values())
        cells = "".join(f"<td>{counts[action]}</td>" for action in ACTIONS)
        overview.append(f'<tr><th scope="row"><a href="#stage-{id_}">{escape(titles[id_])}</a></th>{cells}</tr>')
    return f'''<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Kubernetes · A fresh design review</title><style>{style}
body{{max-width:820px}}main{{display:block}}p{{max-width:72ch}}
.skip{{position:absolute;transform:translateY(-200%)}}.skip:focus{{position:static;transform:none}}
.jump{{padding:0 0 14px}}section{{margin-top:40px}}article{{border-top:1px solid #bfcfd4;margin:20px 0 32px;padding-top:14px}}
h2{{font-size:1.42rem}}h3,h4{{margin:0 0 6px}}.roles,.category{{color:#354e62;margin-top:0}}
.proof,.summary-table{{overflow-x:auto}}.proof img{{display:block;background:#fff;width:640px;max-width:none;height:auto}}
.proof:focus-visible,.summary-table:focus-visible,summary:focus-visible{{outline:3px solid #14748b;outline-offset:3px}}
.summary-table table{{min-width:29rem;border-collapse:collapse;font-size:.92rem;font-variant-numeric:tabular-nums}}
.summary-table caption{{font-size:1rem;text-align:left;font-weight:600;margin:12px 0 4px}}
.summary-table th,.summary-table td{{border-bottom:1px solid #bfcfd4;padding:6px 10px;text-align:center}}
.summary-table th:first-child{{text-align:left;padding-left:0}}
.files{{font-size:.92rem}}.ledger{{list-style:none;padding-left:0;overflow-wrap:anywhere}}
.ledger li{{border-top:1px solid #bfcfd4;padding:10px 0}}.ledger p{{margin:4px 0}}
blockquote{{max-width:72ch;margin:12px 0;border-left:3px solid #247387;padding-left:16px}}
</style></head><body><a class="skip" href="#review">Skip to the design review</a>
<nav aria-label="Kubernetes views"><strong>Kubernetes architecture</strong><a href="index.html">Workload overview</a>
<a href="publication.html">Earlier design review</a></nav>
<header><h1>A fresh review of the Kubernetes overview</h1>
<p class="lead">How does a layout help readers follow a Deployment from the Kubernetes API to containers on a worker?</p></header>
<nav class="jump" aria-label="Jump to a review stage"><a href="#original">Original</a>
<a href="#composition-trials">Composition trials</a><a href="#stage-{record["composition"]}">Selected composition</a>
<a href="#polish-trials">Polish trials</a><a href="#stage-{record["selected"]}">Final choice</a>
<a href="#blind-reading">Blind reading</a><a href="journey-comparison.svg">Original and final at 640 px each</a>
<a href="journey.json">Replay record (JSON)</a></nav>
<main id="review" tabindex="-1"><div class="summary-table" role="region" aria-label="Findings by drawing" tabindex="0">
<table><caption>How the designer handled the findings</caption><thead><tr><th scope="col">Drawing</th>{headings}</tr></thead>
<tbody>{"".join(overview)}</tbody></table></div>
<section id="original"><h2>Reading the original drawing</h2>
<p>{escape(record["designer"])} began with the original drawing and the public inspector. Earlier designs were withheld.
The gallery replays each recorded edit from its named parent and uses the same reading profile at 640 CSS pixels.</p>
<p><strong>Commission.</strong> {escape(record["commission"])}</p>
<blockquote>{escape(record["initial_read"])}</blockquote>{"".join(cards["original"])}</section>
<section id="composition-trials"><h2>Stage 1 · Choose the composition</h2>{"".join(cards["composition"])}</section>
<section id="polish-trials"><h2>Stage 2 · Polish the selected composition</h2>
<p><a href="#stage-{record["composition"]}">{escape(titles[record["composition"]])}</a> served as the frozen control.</p>
{"".join(cards["polish"])}</section>
<section id="blind-reading"><h2>Blind reading</h2>
<p>A separate reader received the frozen composition and the final candidate in random order. The reader saw only
the two anonymous unannotated drawings at 640 CSS pixels each and the three reading questions.</p>
<p>{escape(record["blind_read"])}</p>
<h3>After the blind reading</h3><p>{escape(record["after_review"]["observation"])}</p>
</section></main></body></html>'''


def journey_review(tool, root, examples, original_score, assess, style):
    record_file = examples / "journey.json"
    record = json.loads(record_file.read_text(encoding="utf-8"))
    check_lineage(record)
    stage_ids = [stage["id"] for stage in record["stages"]]
    original = "overview-before"
    paths = {id_: f"journey/{id_}" for id_ in stage_ids}
    paths[stage_ids[0]] = original
    original_profile = root / original / "reading-profile.json"
    rows = {}
    source = root / "journey-trial.diagram"
    for stage in record["stages"]:
        id_ = stage["id"]
        folder = root / paths[id_]
        score = original_score
        if stage["phase"] != "original":
            parent = root / paths[stage["parent"]] / "source.uml"
            source.write_text(apply_edits(parent.read_text(encoding="utf-8"), stage["edits"], id_), encoding="utf-8")
            draw(tool, source, folder)
            copyfile(original_profile, folder / original_profile.name)
            score = assess(tool, folder)
            if score["profile"] != original_score["profile"]:
                raise ValueError(f"Journey stage {id_} changed the original reading profile")
        if score["display"]["width_px"] != 640:
            raise ValueError(f"Journey stage {id_} did not render at 640 CSS pixels")
        hints = json.loads((folder / "hints-640.json").read_text(encoding="utf-8"))
        rows[id_] = journey_findings(hints)
    source.unlink()
    page = journey_page(record, paths, rows, style)
    comparison_plate(root, [(original, "Original"), (paths[record["selected"]], "Final choice")], "journey-comparison.svg")
    (root / "journey.html").write_text(page, encoding="utf-8")
    copyfile(record_file, root / record_file.name)
