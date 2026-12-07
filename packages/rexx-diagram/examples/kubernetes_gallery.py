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


SVG = "{http://www.w3.org/2000/svg}"
COMPONENT = "scheduler"
FORWARD = "scheduler.html#placement"
BACK = f"index.html#{COMPONENT}"
WIDTH = 640
KUBE = "https://kubernetes.io/docs/concepts/"


def assess_column(tool, directory):
    profile = directory / "reading-profile.json"
    reading = json.loads(profile.read_text(encoding="utf-8"))
    # The published column scrolls vertically. Fit the SVG to its width.
    reading["viewport"] = {"width_px": WIDTH, "height_px": 4096}
    profile.write_text(json.dumps(reading, indent=2) + "\n", encoding="utf-8")
    result = subprocess.run(
        [tool, "assess", profile.name, "diagram.svg", "diagram.json"],
        cwd=directory, capture_output=True, text=True, timeout=120,
    )
    if result.returncode:
        raise ValueError(result.stderr or result.stdout)
    score = json.loads(result.stdout)
    (directory / "score-640.json").write_text(result.stdout, encoding="utf-8")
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


def render_page(slug, directory, outputs, score):
    overview = slug == "overview"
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
    links = [(Path(outputs["source"]).name, "Editable source"), ("diagram.svg", "Full-size SVG"),
             ("diagram.json", "Geometry"), ("brief.json", "Reader questions"), ("score-640.json", f"{WIDTH} px scorecard")]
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
        inspection = ('The component notation draws each hollow provider triangle with three strokes. '
                      'Check stroke-contrast findings against the visible triangle where its sides and shaft meet.')
    heading = "overview" if overview else "placement"
    return f'''<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1"><title>{title} · Kubernetes</title><style>{STYLE}</style></head>
<body><nav aria-label="Architecture views"><strong>Kubernetes architecture</strong>{nav}</nav>
<header><h1 id="{heading}" tabindex="-1">{title}</h1><p class="lead">{lead}</p></header>
<main><figure>{drawing}<figcaption>{caption}</figcaption></figure><aside>{notes}</aside></main>
<details><summary>{status}</summary><p>{inspection}</p></details>
<footer aria-label="Diagram files">{artifacts}</footer></body></html>'''


def generate(tool, target):
    tool = tool.resolve()
    sources = Path(__file__).with_name("kubernetes")
    target.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=target.parent) as temporary:
        directory = Path(temporary)
        for slug, page in (("overview", "index.html"), ("scheduler", "scheduler.html")):
            outputs = draw(tool, sources / f"{slug}.diagram", directory / slug)
            score = assess_column(tool, directory / slug)
            (directory / page).write_text(render_page(slug, directory, outputs, score), encoding="utf-8")
        for path in directory.rglob("*"):
            if path.is_file():
                destination = target / path.relative_to(directory)
                destination.parent.mkdir(parents=True, exist_ok=True)
                os.replace(path, destination)


if __name__ == "__main__":
    generate(*map(Path, sys.argv[1:]))
