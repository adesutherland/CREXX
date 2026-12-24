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


def check_stagger_lineage(record, stagger):
    control = stagger["control"]
    if control != record["selected"]:
        raise ValueError("The provider follow-up must start from the prior final drawing")
    history = {stage["id"] for stage in record["stages"]}
    parents = {control}
    for trial in stagger["trials"]:
        id_, parent = trial["id"], trial["parent"]
        if not re.fullmatch(r"[a-z0-9][a-z0-9_-]*", id_) or id_ in history or id_ in parents:
            raise ValueError(f"Invalid or duplicate provider trial ID {id_!r}")
        if parent not in parents:
            raise ValueError(f"Provider trial {id_} needs an earlier follow-up parent, found {parent!r}")
        parents.add(id_)
    if stagger["comparison_trial"] not in parents - {control}:
        raise ValueError("The provider comparison must show an actual trial next to the prior final")
    if stagger["selected"] not in (control, stagger["comparison_trial"]):
        raise ValueError("The provider comparison must show the selected trial when it replaces the prior final")
    if stagger["later_findings"].keys() - history:
        raise ValueError("Later findings must name historical journey stages")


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


def historical_findings(stage, findings, later_keys):
    later = set(later_keys)
    if len(later) != len(later_keys):
        raise ValueError(f'Journey stage {stage["id"]}: duplicate later finding keys')
    unknown = later - {finding["key"] for finding in findings}
    if unknown:
        raise ValueError(f'Journey stage {stage["id"]}: unknown later findings {", ".join(sorted(unknown))}')
    return ([finding for finding in findings if finding["key"] not in later],
            [finding for finding in findings if finding["key"] in later])


def drawing(path, title, caption):
    return f'''<figure><div class="proof" role="region" aria-label="{title} at 640 CSS pixels" tabindex="0">
<img width="640" src="{path}/diagram.svg" alt="Kubernetes workload placement diagram"></div>
<figcaption>{escape(caption)}</figcaption></figure>'''


def drawing_files(path):
    return f'''<p class="files"><a href="{path}/source.uml">Editable source</a> · <a href="{path}/diagram.svg">SVG</a> ·
<a href="{path}/hints-640.json">Full findings</a> · <a href="{path}/score-640.json">Full assessment</a></p>'''


def finding_rows(findings, responses=None):
    rows = []
    for finding in findings:
        key = finding["key"]
        decision = ""
        if responses is not None:
            response = responses[key]
            decision = f'<p><strong>{ACTIONS[response["action"]]}.</strong> {escape(response["reason"])}</p>'
        rows.append(f'''<li data-finding="{escape(key)}"><h4>{escape(finding["title"])}</h4>
<p class="category">{escape(finding["category"])}</p><p>{escape(finding["message"])}</p>{decision}</li>''')
    return f'<ul class="ledger">{"".join(rows)}</ul>' if rows else '<p>No findings or advice at this width.</p>'


def stage_card(stage, path, titles, findings, later, responses, record):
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
    ledger = finding_rows(findings, responses)
    reassessment = (f'<details><summary>First surfaced on reassessment ({len(later)})</summary>{finding_rows(later)}</details>'
                    if later else "")
    title = escape(stage["title"])
    return f'''<article id="stage-{id_}"><h3>{title}</h3>
<p class="roles">{" · ".join(roles)}</p><p>{escape(stage["intent"])}</p>
{drawing(path, title, stage["observation"])}
<p><strong>Decision.</strong> {escape(stage["decision"])}</p>
{drawing_files(path)}
<details><summary>Decisions on inspector findings ({len(findings)})</summary>{ledger}</details>{reassessment}</article>'''


def provider_stagger(root, stagger, paths, scores, findings):
    control, selected, comparison = (stagger[key] for key in ("control", "selected", "comparison_trial"))
    reference, member = (stagger[key] for key in ("reference", "member"))
    kept_control = selected == control
    titles = {control: "Prior final (retained)" if kept_control else "Prior final"}
    titles.update({trial["id"]: trial["title"] for trial in stagger["trials"]})
    anchors = {id_: f"stagger-{id_}" for id_ in titles}
    anchors[control] = f"stage-{control}"
    comparison_plate(root, [(paths[control], titles[control]), (paths[comparison],
                     "Trial set aside" if kept_control else "Follow-up choice")], "journey-stagger.svg")
    cards = []
    measures = []
    for id_, title in titles.items():
        path = paths[id_]
        model = json.loads((root / path / "diagram.json").read_text(encoding="utf-8"))
        bottoms = {node["id"]: node["y"] + node["height"] for node in model["nodes"]}
        score = scores[id_]
        offset = (bottoms[member] - bottoms[reference]) * score["display"]["scale"]
        crossings = sum(check["value"] is not None and check["value"] > 0 for check in score["checks"]
                        if check["metric"] == "path-crossings")
        counts = score["counts"]
        cells = (f"{offset:+.1f} px", counts["fail"], counts["unmeasured"], crossings,
                 len(score["aesthetics"]["review_prompts"]), len(score["appearance_advice"]))
        columns = "".join(f"<td>{cell}</td>" for cell in cells)
        measures.append(f'<tr><th scope="row"><a href="#{anchors[id_]}">{escape(title)}</a></th>{columns}</tr>')
    for trial in stagger["trials"]:
        id_, parent = trial["id"], trial["parent"]
        title = escape(titles[id_])
        decision = "Selected in the follow-up" if id_ == selected else "Trial set aside"
        cards.append(f'''<article id="{anchors[id_]}"><h3>{title}</h3>
<p class="roles">{decision} · From <a href="#{anchors[parent]}">{escape(titles[parent])}</a></p>
{drawing(paths[id_], title, trial["reason"])}{drawing_files(paths[id_])}
<details><summary>Inspector findings ({len(findings[id_])})</summary>{finding_rows(findings[id_])}</details></article>''')
    return f'''<section id="provider-stagger"><h2>Revisiting the provider baselines</h2>
<p>The designer revisited the prior final drawing after the ordinary inspector called out the stagger between
<code>{escape(reference)}</code> and <code>{escape(member)}</code>. Each proof uses the same profile at 640 CSS pixels.</p>
<p><strong>Designer’s decision.</strong> {escape(stagger["decision"])}</p>
<p><strong>Blind reading.</strong> {escape(stagger["blind_read"])}</p>
<p><a href="journey-stagger.svg">Provider comparison at 640 px each</a> · <a href="stagger.json">Follow-up replay record (JSON)</a></p>
<p>The offset is the bottom edge of <code>{escape(member)}</code> minus the bottom edge of <code>{escape(reference)}</code>.
A positive value places <code>{escape(member)}</code> lower on the page.</p>
<div class="summary-table" role="region" aria-label="Provider trial measurements" tabindex="0">
<table><caption>Provider baseline and reading checks</caption><thead><tr><th scope="col">Drawing</th>
<th scope="col">Bottom offset</th><th scope="col">Failed checks</th><th scope="col">Unmeasured checks</th>
<th scope="col">Paths with crossings</th><th scope="col">Design advice</th><th scope="col">Appearance advice</th></tr></thead>
<tbody>{"".join(measures)}</tbody></table></div>{"".join(cards)}</section>'''


def journey_page(record, paths, findings, style, later_findings, follow_up):
    titles = {stage["id"]: stage["title"] for stage in record["stages"]}
    cards = {phase: [] for phase in PHASES}
    overview = []
    headings = "".join(f'<th scope="col">{label}</th>' for label in ACTIONS.values())
    for stage in record["stages"]:
        id_ = stage["id"]
        historical, later = historical_findings(stage, findings[id_], later_findings.get(id_, []))
        responses = finding_responses(stage, historical)
        cards[stage["phase"]].append(stage_card(stage, paths[id_], titles, historical, later, responses, record))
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
<p class="lead">How does a layout help readers follow a Deployment from the Kubernetes API to containers on a worker?</p>
<p><strong><a href="#provider-stagger">Follow-up on the provider baselines</a></strong></p></header>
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
</section>{follow_up}</main></body></html>'''


def journey_review(tool, root, examples, original_score, assess, style):
    record_file = examples / "journey.json"
    record = json.loads(record_file.read_text(encoding="utf-8"))
    check_lineage(record)
    stagger_file = examples / "stagger.json"
    stagger = json.loads(stagger_file.read_text(encoding="utf-8"))
    check_stagger_lineage(record, stagger)
    stage_ids = [stage["id"] for stage in record["stages"]]
    original = "overview-before"
    paths = {id_: f"journey/{id_}" for id_ in stage_ids}
    paths[stage_ids[0]] = original
    paths.update({trial["id"]: f'journey/stagger/{trial["id"]}' for trial in stagger["trials"]})
    original_profile = root / original / "reading-profile.json"
    rows = {}
    scores = {}
    source = root / "journey-trial.diagram"
    for stage in [*record["stages"], *stagger["trials"]]:
        id_ = stage["id"]
        folder = root / paths[id_]
        score = original_score
        if stage["parent"] is not None:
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
        scores[id_] = score
    source.unlink()
    follow_up = provider_stagger(root, stagger, paths, scores, rows)
    page = journey_page(record, paths, rows, style, stagger["later_findings"], follow_up)
    comparison_plate(root, [(original, "Original"), (paths[record["selected"]], "Final choice")], "journey-comparison.svg")
    (root / "journey.html").write_text(page, encoding="utf-8")
    copyfile(record_file, root / record_file.name)
    copyfile(stagger_file, root / stagger_file.name)
