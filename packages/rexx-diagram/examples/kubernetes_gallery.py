"""Build a linked Kubernetes component overview and scheduler activity with the public diagram tools."""

from html import escape
import json
from pathlib import Path
import os
import subprocess
import sys
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET

from business_gallery import draw
from diagram_reading import reading_hints
from kubernetes_iterations import render_review
from kubernetes_journey import journey_review
from kubernetes_publication import publication_review


SVG = "{http://www.w3.org/2000/svg}"
COMPONENT = "scheduler"
COMPONENT_MANAGER = "controller-manager"
FORWARD = "scheduler.html#placement"
BACK = f"index.html#{COMPONENT}"
WIDTH = 640
KUBE = "https://kubernetes.io/docs/concepts/"


def assessment_output(tool, directory, *options):
    command = [tool, "assess", "reading-profile.json", "diagram.svg", "diagram.json", *options]
    result = subprocess.run(command, cwd=directory, capture_output=True, text=True, timeout=120)
    if result.returncode:
        raise ValueError(result.stderr or result.stdout)
    return result.stdout


def assess_column(tool, directory, *, guides=None, save_automatic=False):
    profile = directory / "reading-profile.json"
    reading = json.loads(profile.read_text(encoding="utf-8"))
    # The published column scrolls vertically. Fit the SVG to its width.
    reading["viewport"] = {"width_px": WIDTH, "height_px": 4096}
    profile.write_text(json.dumps(reading, indent=2) + "\n", encoding="utf-8")
    options = ["--guides", guides.resolve()] if guides is not None else []
    output = assessment_output(tool, directory, *options)
    score = json.loads(output)
    (directory / "score-640.json").write_text(output, encoding="utf-8")
    (directory / "hints-640.json").write_text(json.dumps(reading_hints(score), indent=2) + "\n", encoding="utf-8")
    if save_automatic:
        (directory / "automatic-hints-640.json").write_text(assessment_output(tool, directory, "--hints"), encoding="utf-8")
    return score


def linked_overview(path):
    root = ET.parse(path).getroot()
    nodes = [node for node in root if node.get("data-id") == COMPONENT]
    if len(nodes) != 1:
        raise ValueError(f"Expected one {COMPONENT} in the rendered overview, found {len(nodes)}")
    node = nodes[0]
    link = ET.Element(SVG + "a", {
        "id": COMPONENT, "href": FORWARD, "tabindex": "0",
        "aria-label": "Open kube-scheduler placement detail",
    })
    ET.SubElement(link, SVG + "title").text = "Open kube-scheduler placement detail"
    root.insert(list(root).index(node), link)
    root.remove(node)
    link.append(node)
    root.set("aria-label", "Kubernetes workload placement components. Select kube-scheduler for its activity diagram.")
    ET.register_namespace("", SVG[1:-1])
    return ET.tostring(root, encoding="unicode")


STYLE = """
*{box-sizing:border-box}
html{background:#f5f7f8;color:#142c40;font:16px/1.55 system-ui,sans-serif}
body{max-width:1088px;margin:auto;padding:24px clamp(16px,3vw,34px) 56px}
nav,footer{display:flex;align-items:baseline;flex-wrap:wrap;gap:8px 22px}
nav{border-bottom:1px solid #bfcfd4;padding-bottom:14px}
nav strong{margin-right:auto}a{color:#15576c;text-underline-offset:3px}
a:focus-visible{outline:3px solid #14748b;outline-offset:3px}
h1{font-size:clamp(1.8rem,4vw,3.2rem);letter-spacing:-.045em;line-height:1.08;margin:32px 0 8px}
.lead{max-width:70ch;font-size:1.08rem;margin:0 0 26px}
main{display:grid;grid-template-columns:minmax(0,640px) minmax(200px,1fr);gap:clamp(20px,3vw,42px);align-items:start}
figure{margin:0}figure>svg,figure>img{display:block;width:100%;height:auto;background:white}
svg a [data-part=outline]{stroke:#17677a;stroke-width:2.5}
svg a:hover [data-part=outline],svg a:focus [data-part=outline],svg a:target [data-part=outline]{fill:#c6e9ec;stroke-width:3.5}
figcaption{margin-top:10px;color:#354e62;font-size:.92rem}
aside{border-top:3px solid #247387;padding-top:13px}
h2{font-size:1.12rem;margin:0 0 5px}aside p{margin:0 0 17px}
details{margin-top:18px;font-size:.92rem}summary{cursor:pointer}details p{max-width:76ch}
footer{border-top:1px solid #bfcfd4;margin-top:24px;padding-top:14px;font-size:.92rem}
@media(max-width:950px){body{max-width:704px}main{grid-template-columns:minmax(0,640px)}}
"""


def render_page(slug, directory, score):
    overview = slug != "scheduler"
    if overview:
        title = "From a Deployment to a running Pod"
        lead = "Which parts of Kubernetes turn a workload declaration into containers on a worker?"
        drawing = linked_overview(directory / slug / "diagram.svg")
        caption = ('Read each dependency toward the interface. An open arrow means “uses”. '
                   'A hollow triangle identifies the component that provides the interface.')
        notes = f"""<h2>Follow one workload</h2>
<p><strong>Declare.</strong> kubectl submits a Deployment through the Kubernetes API. The API server persists cluster state in etcd.</p>
<p><strong>Reconcile.</strong> The Deployment controller creates a ReplicaSet. The ReplicaSet controller creates the Pods.
Both run in kube-controller-manager.</p>
<p><strong>Place.</strong> kube-scheduler watches for an unbound Pod, chooses a node and records its choice through the API.
<a href="{FORWARD}">Follow one scheduling attempt →</a></p>
<p><strong>Run.</strong> The kubelet on the assigned worker sees the Pod via the API and asks its local container runtime to run it over CRI.</p>
<p><a href="{KUBE}overview/components/">Kubernetes components</a> · <a href="{KUBE}workloads/controllers/deployment/">Deployments</a> · <a href="{KUBE}containers/cri/">CRI</a></p>"""
    else:
        title = "How kube-scheduler places one Pod"
        lead = "What happens between seeing an unbound Pod and recording a node assignment?"
        drawing = '<img src="scheduler/diagram.svg" alt="Scheduling activity with a successful binding, a no-fit retry and cleanup after a failed placement.">'
        caption = "Read downward for successful placement. Follow each condition to the right to see where the attempt ends and why the Pod can return to the queue."
        notes = f"""<h2>Read the branches</h2>
<p><strong>Fit, then rank.</strong> Filter plugins establish which nodes can run the Pod. If several fit, scores guide the choice.
One feasible node can be selected directly.</p>
<p><strong>No fit.</strong> Enabled PostFilter plugins can try to make a later attempt possible, for example through preemption. This attempt ends with the Pod unbound.</p>
<p><strong>Before binding.</strong> Reserve runs before Permit. A Permit plugin may approve, deny or ask to wait. A timeout counts as a denial.</p>
<p><strong>Assignment.</strong> After PreBind succeeds, the default binder submits the chosen node to the API server.
A failed attempt after reservation runs Unreserve callbacks before retry. Queue events and backoff govern when a Pod can be tried again.</p>
<p><a href="{KUBE}scheduling-eviction/kube-scheduler/">Kubernetes scheduler</a> · <a href="{KUBE}scheduling-eviction/scheduling-framework/">Scheduling framework</a></p>
<a href="{BACK}">← Return to kube-scheduler in the overview</a>"""
    links = [("source.uml", "Editable source"), ("diagram.svg", "Full-size SVG"),
             ("diagram.json", "Geometry"), ("brief.json", "Reader questions"), ("hints-640.json", "LLM review hints"),
             ("score-640.json", f"{WIDTH} px scorecard")]
    artifacts = " ".join(f'<a href="{slug}/{escape(name)}">{text}</a>' for name, text in links)
    if abs(score["display"]["width_px"] - WIDTH) > 1:
        raise ValueError(f"{slug} did not fit the {WIDTH} px documentation column")
    nav = (f'<span aria-current="page">System overview</span><a href="{FORWARD}">Scheduler detail →</a>'
           if overview else f'<a href="{BACK}">← System overview</a><span aria-current="page">Scheduler detail</span>')
    counts = score["counts"]
    status = (f'{WIDTH} px reading check · {counts["pass"]} passed · {counts["fail"]} flagged'
              f' · {counts["unmeasured"]} unmeasured')
    inspection = ('The scorecard measures visible labels, arrows, crossings and shared strokes at the figure width. '
                  'Scroll down to follow the full activity.')
    if overview:
        inspection = 'The scorecard checks glyphs, arrows, paths and the visible strokes of component relationships at this width.'
        nav += '<a href="publication.html">See the design iterations</a>'
        nav += '<a href="journey.html">Fresh design review</a>'
    heading = "overview" if overview else "placement"
    return f'''<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1"><title>{title} · Kubernetes</title><style>{STYLE}</style></head>
<body><nav aria-label="Architecture views"><strong>Kubernetes architecture</strong>{nav}</nav>
<header><h1 id="{heading}" tabindex="-1">{title}</h1><p class="lead">{lead}</p></header>
<main><figure>{drawing}<figcaption>{caption}</figcaption></figure><aside>{notes}</aside></main>
<details><summary>{status}</summary><p>{inspection}</p></details>
<footer aria-label="Diagram files">{artifacts}</footer></body></html>'''


def controller_guide(layout):
    candidates = [g for g in layout["alignment"]["guides"]
                  if g["axis"] == "x" and COMPONENT_MANAGER in g["nodes"] and len(g["nodes"]) >= 3]
    if not candidates:
        return None
    return max(candidates, key=lambda g: (g["status"] == "aligned", len(g["reference_nodes"]),
                                          len(g["nodes"]), g["anchor"] == "left", g["anchor"] == "centre"))


def comparison_panel(slug, title, score, geometry):
    layout = score["aesthetics"]["layout"]
    guide = controller_guide(layout)
    overlay = ""
    caption = "No shared column guide was inferred for the controller."
    if guide:
        nodes = {node["id"]: node for node in geometry["nodes"]}
        peers = [nodes[id_] for id_ in guide["nodes"]]
        top = min(node["y"] for node in peers)
        bottom = max(node["y"] + node["height"] for node in peers)
        coordinate = guide["coordinate_pt"]
        witness = next(w for w in guide["witnesses"] if w["node"] == COMPONENT_MANAGER)
        node = nodes[COMPONENT_MANAGER]
        middle = node["y"] + node["height"] / 2
        view = " ".join(str(v) for v in geometry["bounds"])
        overlay = f'''<svg class="guide" viewBox="{view}" aria-hidden="true">
<line x1="{coordinate}" y1="{top}" x2="{coordinate}" y2="{bottom}" stroke="#9c4412" stroke-width="2" stroke-dasharray="5 3"/>
<line x1="{coordinate}" y1="{middle}" x2="{witness['coordinate_pt']}" y2="{middle}" stroke="#9c4412" stroke-width="3"/>
<circle cx="{witness['coordinate_pt']}" cy="{middle}" r="4" fill="#9c4412"/></svg>'''
        deviation = abs(witness["deviation_px"])
        anchor = escape(guide["anchor"])
        caption = (f"The controller shares the {anchor} guide with {len(peers) - 1} other boxes."
                   if guide["status"] == "aligned" else
                   f"The controller is {deviation:.1f} px from the {anchor} guide at this width.")
    return f'''<section><h2>{title}</h2><div class="plate">
<img src="{slug}/diagram.svg" alt="{title} Kubernetes workload overview"/>{overlay}</div>
<p>{caption} <a href="{slug}/score-640.json">Measurements</a> · <a href="{slug}/source.uml">Source</a></p></section>'''


def comparison_measures(score):
    evidence = score["aesthetics"]
    layout = evidence["layout"]
    axes = {axis: set() for axis in "xy"}
    for guide in layout["alignment"]["guides"]:
        if guide["status"] == "aligned":
            axes[guide["axis"]].update(guide["nodes"])
    def row_gaps(ids):
        for run in layout["gaps"]["runs"]:
            if run["direction"] == "row" and run["nodes"] == ids:
                return " / ".join(f"{g['gap_px']:.1f}" for g in run["gaps"]) + " px"
        return "No continuous aligned row"

    left_column = next(run for run in layout["gaps"]["runs"] if run["direction"] == "column"
                       and set(run["nodes"]) == {"etcd", "controller-manager", "kubectl", "runtime"})
    component_size = next(group for group in layout["box_sizes"]["groups"] if group["shape"] == "uml-component")
    widths = component_size["width"]
    palette = evidence["palette"]["roles"]
    checks = score["checks"]
    return {
        "Boxes on both a row and a column guide": f'{len(axes["x"] & axes["y"])} of {len(layout["eligible"])}',
        "Left column gaps, top to bottom": " / ".join(f"{gap['gap_px']:.1f}" for gap in left_column["gaps"]) + " px",
        "Storage row gaps, left to right": row_gaps(["etcd", "etcd-api", "api-server"]),
        "Worker row gaps, left to right": row_gaps(["runtime", "cri", "kubelet"]),
        "Controller width / median component width": f'{widths["values_pt"][COMPONENT_MANAGER]:.0f} / {widths["median_pt"]:.0f} pt',
        "Canvas width ÷ height": f'{layout["composition"]["canvas"]["aspect_ratio"]:.2f}',
        "Canvas occupied by box footprints": f'{layout["composition"]["box_coverage_fraction_of_canvas"]:.0%}',
        "Smallest visible label": f'{evidence["typography"]["glyph_height_px"]["minimum"]["value"]:.1f} px',
        "Weakest measured text contrast": f'{min(c["value"] for c in checks if c["metric"] == "glyph-contrast" and c["value"] is not None):.1f}∶1',
        "Paint uses differing from their role majority": str(sum(len(role["deviation_ids"]) for role in palette)),
        "Paths with a measured crossing": str(sum(c["value"] > 0 for c in checks if c["metric"] == "path-crossings")),
    }


def compare_layouts(directory, scores, hint):
    panels = []
    columns = []
    for slug, title in (("overview-before", "Original"), ("overview", "Revised")):
        geometry = json.loads((directory / slug / "diagram.json").read_text(encoding="utf-8"))
        panels.append(comparison_panel(slug, title, scores[slug], geometry))
        columns.append(comparison_measures(scores[slug]))
    evidence = scores["overview-before"]["aesthetics"]["review_prompts"]
    align = next(p for p in evidence if p["kind"] == "alignment" and p["nodes"] == [COMPONENT_MANAGER])
    rhythm = next(p for p in evidence if p["kind"] == "gap" and p["direction"] == "column" and COMPONENT_MANAGER in p["nodes"])
    trial_prompts = scores["overview-box-trial"]["aesthetics"]["review_prompts"]
    ink_losses = [f'<code>{escape(p["label"])}</code> ({1 - p["visible_ink_fraction"]:.0%} covered)'
                  for p in trial_prompts if p["kind"] == "obscured-type"]
    rows = "".join(f"<tr><th scope='row'>{label}</th><td>{first}</td><td>{columns[1][label]}</td></tr>"
                   for label, first in columns[0].items())
    return f'''<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Kubernetes overview · Layout comparison</title><style>{STYLE}
body{{max-width:1408px}}.pair{{display:grid;grid-template-columns:repeat(2,minmax(0,640px));gap:28px;margin:14px 0}}
.plate{{position:relative}}.plate img,.guide{{display:block;width:100%;height:auto}}.guide{{position:absolute;inset:0;pointer-events:none;display:none}}
#guides:checked~.pair .guide{{display:block}}.pair p{{font-size:.92rem;color:#354e62}}
table{{border-collapse:collapse;font-variant-numeric:tabular-nums}}th,td{{padding:7px 14px;border-bottom:1px solid #c6d3d9;text-align:right}}
th:first-child{{text-align:left;padding-left:0}}input{{accent-color:#15576c}}header p{{max-width:76ch}}
@media(max-width:1375px){{.pair{{grid-template-columns:minmax(0,640px)}}}}
</style></head><body><nav><strong>Kubernetes architecture</strong><a href="index.html">Workload overview</a>
<a href="{FORWARD}">Scheduler detail</a></nav><header><h1>Aligning the workload overview</h1>
<p>Follow the controller’s connector into the Kubernetes API. Then scan across the storage and worker rows.
Both drawings use the same ten boxes and nine relationships. Each scorecard measures its figure at 640 CSS pixels.</p></header>
<input type="checkbox" id="guides"><label for="guides"> Show the controller’s column guide</label>
<div class="pair">{"".join(panels)}</div>
<p>The original report suggests moving the controller {abs(align["candidate_moves_pt"][0]["dx"]):.0f} pt left.
It also suggests keeping the first and last boxes in that column fixed and leaving {rhythm["equal_gap_pt"]:.0f} pt
between neighbours. The revised figure applies both suggestions, opens more space across the three columns
and sends the kubectl connector from its right edge. The controller keeps its longer name.
<a href="overview-before/hints-640.json">Read the original edit hints</a>.</p>
<h2>What if we apply every near-guide and gap suggestion?</h2>
<p>This trial reproduces the original near-guide and gap study. It rounds each suggested offset to the nearest authored point.
The next assessment reports covered glyph ink for {", ".join(ink_losses) or "no labels"}.
<a href="overview-box-trial/diagram.svg">View the trial</a> · <a href="overview-box-trial/hints-640.json">Read its feedback</a>.</p>
<h2>Measured at documentation width</h2>
<table><thead><tr><th scope="col">Measure</th><th scope="col">Original</th><th scope="col">Revised</th></tr></thead>
<tbody>{rows}</tbody></table><h2>Why move the watch connector?</h2>
<p>With the revised boxes fixed, the inspector proposed <code>{escape(hint["candidate_side"])}</code> for
<code>watch-pods</code>. This moves the tip {hint["displacement_css_px"]:.1f} px along the lower edge of the API
and saves {hint["savings_css_px"]:.1f} px of connector at this size. The gallery renders that proposed edit.</p>
<p><a href="overview-centred/diagram.svg">Centred arrival</a> · <a href="overview-centred/hints-640.json">Hints before the edit</a> ·
<a href="overview/diagram.svg">Accepted arrival</a> · <a href="overview/hints-640.json">Hints after the edit</a></p></body></html>'''


def replay_watch_hint(tool, source, directory):
    """Recreate the selected edit by asking assess about the centred version at the final box positions."""
    lines = source.read_text(encoding="utf-8").splitlines()
    row, = [i for i, line in enumerate(lines) if line.split()[:2] == ["usage", "watch-pods"]]
    words = lines[row].split()
    accepted = words[5]
    words[5] = accepted.partition("@")[0]
    lines[row] = " ".join(words)
    trial = directory / "centred.diagram"
    trial.write_text("\n".join(lines) + "\n", encoding="utf-8")
    draw(tool, trial, directory / "overview-centred")
    score = assess_column(tool, directory / "overview-centred")
    candidates = [p for p in score["aesthetics"]["review_prompts"]
                  if p["kind"] == "interface-arrival" and p["relationship"] == "watch-pods"]
    if len(candidates) != 1 or candidates[0]["candidate_side"] != accepted:
        raise ValueError("Expected the measured watch arrival hint to reproduce the accepted editable source")
    words[5] = candidates[0]["candidate_side"]
    lines[row] = " ".join(words)
    trial.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return trial, candidates[0]


def replay_box_hints(tool, source, score, directory):
    """Try the inspector's offsets together so the reader can see their side effects."""
    offsets = {}
    for prompt in score["aesthetics"]["review_prompts"]:
        if prompt["kind"] not in {"alignment", "gap"}:
            continue
        for move in prompt.get("candidate_moves_pt", []):
            for axis in ("dx", "dy"):
                if move[axis]:
                    key = (move["id"], axis)
                    if key in offsets and offsets[key] != move[axis]:
                        raise ValueError(f"Conflicting box suggestions for {key}")
                    offsets[key] = move[axis]
    lines = []
    for line in source.read_text(encoding="utf-8").splitlines():
        words = line.split()
        if words and words[0] in ("component", "interface"):
            for i, axis in enumerate(("dx", "dy"), start=2):
                words[i] = str(round(int(words[i]) + offsets.get((words[1], axis), 0)))
            line = " ".join(words)
        lines.append(line)
    trial = directory / "box-trial.diagram"
    trial.write_text("\n".join(lines) + "\n", encoding="utf-8")
    output = directory / "overview-box-trial"
    draw(tool, trial, output)
    trial.unlink()
    return assess_column(tool, output)


def generate(tool, target):
    tool = tool.resolve()
    sources = Path(__file__).with_name("kubernetes")
    target.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=target.parent) as temporary:
        directory = Path(temporary)
        scores = {}
        accepted_source, hint = replay_watch_hint(tool, sources / "overview.diagram", directory)
        for slug in ("overview-before", "overview", "scheduler"):
            source = accepted_source if slug == "overview" else sources / f"{slug}.diagram"
            draw(tool, source, directory / slug)
            scores[slug] = assess_column(tool, directory / slug)
            if slug == "overview-before":
                scores["overview-box-trial"] = replay_box_hints(tool, source, scores[slug], directory)
            elif slug == "scheduler":
                (directory / "scheduler.html").write_text(render_page(slug, directory, scores[slug]), encoding="utf-8")
        accepted_source.unlink()
        (directory / "composition.html").write_text(compare_layouts(directory, scores, hint), encoding="utf-8")
        render_review(tool, directory, sources, scores["overview-before"], assess_column, STYLE)
        selected, score = publication_review(tool, directory, sources, scores["overview-before"], assess_column, STYLE)
        journey_review(tool, directory, sources, scores["overview-before"], assess_column, STYLE)
        (directory / "index.html").write_text(render_page(selected, directory, score), encoding="utf-8")
        for path in directory.rglob("*"):
            if path.is_file():
                destination = target / path.relative_to(directory)
                destination.parent.mkdir(parents=True, exist_ok=True)
                os.replace(path, destination)


if __name__ == "__main__":
    generate(*map(Path, sys.argv[1:]))
