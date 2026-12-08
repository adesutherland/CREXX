"""Check the architecture relationships, scheduling outcomes and links in the rendered example."""

from collections import Counter
from html import escape
from html.parser import HTMLParser
import json
from math import dist, isclose
from pathlib import Path
import sys
from urllib.parse import urlsplit
import xml.etree.ElementTree as ET

EXAMPLES = Path(__file__).resolve().parents[1] / "examples"
sys.path.insert(0, str(EXAMPLES))
from kubernetes_journey import ACTIONS, apply_edits, check_lineage, finding_responses
from kubernetes_journey_findings import journey_findings


def require(condition, message):
    if not condition:
        raise ValueError(message)


class Page(HTMLParser):
    def __init__(self, filename):
        super().__init__()
        self.links = []
        self.ids = set()
        self.scheduler_link = None
        self.current_link = None
        self.feed(filename.read_text(encoding="utf-8"))

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if "id" in attrs:
            self.ids.add(attrs["id"])
        if tag == "a":
            self.current_link = attrs
            self.links.append(attrs["href"])
        if tag == "g" and attrs.get("data-id") == "scheduler":
            self.scheduler_link = self.current_link

    def handle_endtag(self, tag):
        if tag == "a":
            self.current_link = None


def check_links(root):
    pages = {name: Page(root / name) for name in ("index.html", "scheduler.html", "composition.html",
                                                  "iterations.html", "publication.html", "journey.html")}
    link = pages["index.html"].scheduler_link
    require(link and link.get("href") == "scheduler.html#placement" and link.get("aria-label")
            and link.get("tabindex") == "0", "The drawn scheduler must be an accessible link to its detail")
    require("index.html#scheduler" in pages["scheduler.html"].links, "Missing return link to the component")
    for name in ("index.html", "publication.html"):
        require("journey.html" in pages[name].links, f"Missing journey link from {name}")
    for filename, page in pages.items():
        for href in page.links:
            url = urlsplit(href)
            if not url.scheme:
                target = url.path or filename
                require((root / target).is_file(), f"Missing local file {href}")
                if url.fragment:
                    require(target in pages and url.fragment in pages[target].ids, f"Missing location {href}")


def geometry(root, slug):
    return json.loads((root / slug / "diagram.json").read_text(encoding="utf-8"))


def check_overview(root, slug="overview"):
    spans = geometry(root, slug)["spans"]
    dependencies = {(s["source"], s["target"]) for s in spans if s["source"] != s["target"]}
    expected = {
        ("kubectl", "kubernetes-api"), ("controller-manager", "kubernetes-api"),
        ("scheduler", "kubernetes-api"), ("kubelet", "kubernetes-api"),
        ("api-server", "kubernetes-api"), ("api-server", "etcd-api"), ("etcd", "etcd-api"),
        ("kubelet", "cri"), ("runtime", "cri"),
    }
    require(dependencies == expected, "Component dependencies must preserve the API, storage and CRI boundaries")
    by_id = {s["id"]: s for s in spans}
    tips = [by_id[name]["points"][-1] for name in
            ("submit-deployment", "reconcile-workload", "bind-pods", "watch-pods")]
    tips.append(by_id["serve-kubernetes-api/tip-left"]["points"][0])
    require(len({tuple(point) for point in tips}) == len(tips), "Two arrow tips meet at the Kubernetes API")


def check_activity(root):
    spans = geometry(root, "scheduler")["spans"]
    successors = {}
    for span in spans:
        successors.setdefault(span["source"], set()).add(span["target"])
    # Check each alternative, including the difference between no fit and an aborted reservation.
    for decision, outcomes in {
        "feasible": {"postfilter", "select"}, "cleared": {"bind", "failure"},
        "recorded": {"assigned", "failure"},
    }.items():
        require(successors[decision] == outcomes, f"Incorrect outcomes for {decision}")
        require(all(s["label"].startswith("[") for s in spans if s["source"] == decision),
                f"Decision {decision} needs a guard on every outcome")
    for route in (
        ("start", "dequeue", "filter", "feasible"),
        ("postfilter", "no-fit", "no-fit-end"),
        ("select", "reserve-permit", "permit-wait", "cleared"),
        ("bind", "recorded"), ("assigned", "bound-end"), ("failure", "cleanup", "retry-end"),
    ):
        for source, target in zip(route, route[1:]):
            require(successors.get(source) == {target}, f"Broken or ambiguous scheduling path at {source}")


def check_composition(root):
    variants = ("overview-before", "overview-centred", "overview")
    before, centred, revised = [geometry(root, name) for name in variants]
    hints = [json.loads((root / name / "hints-640.json").read_text())["review_prompts"] for name in variants]
    old = {n["id"]: n for n in before["nodes"]}
    final = {n["id"]: n for n in revised["nodes"]}
    assert old.keys() == final.keys() and all(old[id_]["label"] == node["label"] for id_, node in final.items())
    assert {(s["id"], s["source"], s["target"], s["label"]) for s in before["spans"]} == {
        (s["id"], s["source"], s["target"], s["label"]) for s in revised["spans"]}
    # Reproduce the left column edits directly from the original inspector prompts.
    align = next(p for p in hints[0] if p["kind"] == "alignment" and p["nodes"] == ["controller-manager"])
    rhythm = next(p for p in hints[0] if p["kind"] == "gap" and p["direction"] == "column"
                  and "controller-manager" in p["nodes"])
    for move in align["candidate_moves_pt"]:
        assert old[move["id"]]["x"] + move["dx"] == final[move["id"]]["x"]
    for move in rhythm["candidate_moves_pt"]:
        assert old[move["id"]]["y"] + move["dy"] == final[move["id"]]["y"]
    assert not any(p["kind"] == "alignment" and p["nodes"] == ["controller-manager"] for p in hints[2])
    # The separate trial has no coordinates of its own. Every changed coordinate comes from a hint.
    trial = geometry(root, "overview-box-trial")
    expected = {id_: [n["x"], n["y"]] for id_, n in old.items()}
    for prompt in hints[0]:
        if prompt["kind"] not in {"alignment", "gap"}:
            continue
        for move in prompt.get("candidate_moves_pt", []):
            for i, (axis, delta) in enumerate((("x", "dx"), ("y", "dy"))):
                if move[delta]:
                    expected[move["id"]][i] = round(old[move["id"]][axis] + move[delta])
    assert {n["id"]: [n["x"], n["y"]] for n in trial["nodes"]} == expected
    trial_hints = json.loads((root / "overview-box-trial" / "hints-640.json").read_text())["review_prompts"]
    assert any(p["kind"] == "obscured-type" and p["visible_ink_fraction"] < .90 for p in trial_hints)
    # Isolate the connector edit. All boxes and every other anchored span must compare equal.
    assert centred["nodes"] == revised["nodes"]
    original_spans, new_spans = [{s["id"]: s for s in model["spans"]} for model in (centred, revised)]
    assert original_spans.keys() == new_spans.keys()
    assert all(span == new_spans[id_] for id_, span in original_spans.items() if id_ != "watch-pods")
    candidates = [p for p in hints[1] if p["kind"] == "interface-arrival" and p["relationship"] == "watch-pods"]
    hint, = candidates
    prior, moved = original_spans["watch-pods"]["points"], new_spans["watch-pods"]["points"]
    assert prior[0] == moved[0] and moved[-1][0] > prior[-1][0] and moved[-1][1] == prior[-1][1]
    assert isclose(dist(hint["candidate_point_pt"], moved[-1]), 0, abs_tol=1e-8)
    assert isclose(hint["candidate_length_pt"], dist(*moved))
    assert not any(p["kind"] == "interface-arrival" and p["relationship"] == "watch-pods" for p in hints[2])


def check_reader_iterations(root):
    record = json.loads((Path(__file__).resolve().parents[1] / "examples/kubernetes/reader-edits.json").read_text())
    original = geometry(root, "overview-before")
    selected = geometry(root, "reader/" + record["selected"])
    baseline = json.loads((root / "overview-before/score-640.json").read_text())
    original_ink = next(c["evidence"] for c in baseline["checks"]
                        if c["id"] == "span:watch-pods" and c["metric"] == "glyph-visible")
    assert any(hit["route"] == "watch-pods" for hit in original_ink["route_contacts"])
    for trial in record["trials"]:
        slug = "reader/" + trial["id"]
        layout = geometry(root, slug)
        for kind, keys in (("nodes", ("id", "shape", "label")),
                           ("spans", ("id", "source", "target", "line", "head", "label"))):
            assert [[row[k] for k in keys] for row in layout[kind]] == [[row[k] for k in keys] for row in original[kind]]
        score = json.loads((root / slug / "score-640.json").read_text())
        assert score["display"]["width_px"] == 640 and score["profile"] == baseline["profile"]
        if trial["id"] == record["selected"]:
            labels = [c["evidence"] for c in score["checks"] if c["id"].startswith("span:") and c["metric"] == "glyph-visible"]
            assert labels and all(detail["route_contacts"] == [] and detail["painted_fraction"] == 1 for detail in labels)
    assert original["nodes"] == selected["nodes"]
    for a, b in zip(original["spans"], selected["spans"]):
        assert {k: v for k, v in a.items() if k not in ("label_position", "caption_offset")} == {
            k: v for k, v in b.items() if k not in ("label_position", "caption_offset")}


def check_publication(root):
    examples = Path(__file__).resolve().parents[1] / "examples/kubernetes"
    record = json.loads((examples / "publication-edits.json").read_text())
    original = geometry(root, "overview-before")
    profile = json.loads((root / "overview-before/reading-profile.json").read_text())
    name = "publication/" + record["selected"]
    ids = {n["id"]: n for n in original["nodes"]}
    for trial in record["trials"]:
        folder = root / "publication" / trial["id"]
        candidate = json.loads((folder / "diagram.json").read_text())
        for kind, keys in (("nodes", ("id", "shape", "label")), ("spans", ("id", "source", "target", "head", "line", "label"))):
            assert {tuple(item[k] for k in keys) for item in candidate[kind]} == {
                tuple(item[k] for k in keys) for item in original[kind]}
        assert json.loads((folder / "reading-profile.json").read_text()) == profile
    final = geometry(root, name)
    assert any((n["x"], n["y"]) != (ids[n["id"]]["x"], ids[n["id"]]["y"]) for n in final["nodes"])
    report = json.loads((root / name / "score-640.json").read_text())
    assert report["display"]["width_px"] == 640 and report["counts"]["fail"] == report["counts"]["unmeasured"] == 0
    assert all(c["evidence"]["route_contacts"] == [] and c["evidence"]["painted_fraction"] == 1
               for c in report["checks"] if c["metric"] == "glyph-visible" and c["id"].startswith("span:"))
    assert name + "/source.uml" in Page(root / "index.html").links
    check_overview(root, name)

    control = "publication/" + record["composition"]
    controls = geometry(root, control)
    assert any(t.get("stage") == "polish" and t["parent"] == record["composition"] for t in record["trials"])
    assert {n["id"]: (n["width"], n["height"]) for n in final["nodes"]} == {
        n["id"]: (n["width"], n["height"]) for n in controls["nodes"]}
    assert all((root / filename).is_file() for filename in ("polish-guides.json", "polish-comparison.svg"))
    assert "New on this render" not in (root / "publication.html").read_text()
    observed = []
    for slug in (control, name):
        hints = json.loads((root / slug / "hints-640.json").read_text())
        guides = {g["id"]: g for g in hints["polish_guides"]["guides"]}
        observed.append(guides)
        assert not hints["reading_findings"] and hints["display"]["width_px"] == 640
    rough, polished = observed
    assert rough.keys() == polished.keys()
    for key in ("client-worker-column", "worker-storage-row", "provider-row"):
        assert rough[key]["maximum_deviation_px"] > 25
        assert polished[key]["status"] == "aligned" and polished[key]["maximum_deviation_px"] == 0
    # The guide can be satisfied after moving the entire row. Check the actual watch and provider endpoints too.
    spans = {s["id"]: s for s in final["spans"]}
    for key in ("watch-pods", "serve-cri", "serve-etcd-api"):
        start, end = spans[key]["points"]
        assert start[0] == end[0] and start[1] > end[1]
    assert not any(h["kind"] in ("caption-on-connector", "caption-association", "obscured-type")
                   for h in report["aesthetics"]["review_prompts"])

    ordinary = []
    for slug in (control, name):
        hints = json.loads((root / slug / "automatic-hints-640.json").read_text())
        guided = json.loads((root / slug / "hints-640.json").read_text())
        assert "polish_guides" not in hints and hints["review_prompts"] == guided["review_prompts"]
        inferred = [w for w in hints["review_prompts"] if w["kind"] == "inferred-alignment"]
        assert hints["alignment_review"]["inferred_warnings"] == len(inferred)
        ordinary.append(inferred)
    before, after = ordinary
    assert not after
    assert {(w["evidence"], item["node"], item["deviation_pt"]) for w in before for item in w["deviations"]} == {
        ("connected-continuation", "kubelet", 31), ("parallel-branches", "etcd-api", -46),
        ("parallel-branches", "etcd", -44), ("outer-edge", "controller-manager", 11)}
    spec = json.loads((root / "inferred-guides.json").read_text())
    assert spec["guides"] == [w["suggested_guide"] for w in before]
    control_hints = json.loads((root / control / "automatic-hints-640.json").read_text())
    trials = control_hints["alignment_review"]["edit_trials"]
    assert len(trials) == 3
    branch, = [t for t in trials if len(t["guide_ids"]) == 2]
    assert [(m["id"], m["dy"]) for m in branch["candidate_moves_pt"]] == [("etcd", 44), ("etcd-api", 46)]
    assert any(a["kind"] == "gap" and a["id"] == "etcd-api" and a["axis"] == "y"
               and a["alternative_delta_pt"] < 0 for a in branch["alternatives"])
    assert any(n["kind"] == "alignment" and n["nodes"] == ["runtime"] and
               {"anchor": "centre", "moving": ["runtime"], "fixed": ["cri"]} in n["competing_alignments"]
               for n in report["aesthetics"]["review_prompts"])


class JourneyPage(Page):
    def __init__(self, filename):
        self.stage = None
        self.stages = {}
        super().__init__(filename)

    def handle_starttag(self, tag, attrs):
        super().handle_starttag(tag, attrs)
        attrs = dict(attrs)
        if tag == "article":
            self.stage = attrs["id"]
            require(self.stage not in self.stages, f"Duplicate drawing section {self.stage}")
            self.stages[self.stage] = {"a": [], "img": [], "li": []}
        elif self.stage is not None and tag in self.stages[self.stage]:
            self.stages[self.stage][tag].append(attrs)

    def handle_endtag(self, tag):
        super().handle_endtag(tag)
        if tag == "article":
            self.stage = None


def check_journey_validation():
    parent = "one\ntwo\nthree\nfour\n"
    edits = [{"line": 2, "old": ["two"], "new": ["two A", "two B"]},
             {"line": 5, "old": [], "new": ["last"]}, {"line": 4, "old": ["four"], "new": []}]
    assert apply_edits(parent, edits, "trial") == "one\ntwo A\ntwo B\nthree\nlast\n"
    try:
        apply_edits(parent, [{"line": 2, "old": ["one"], "new": ["wrong"]}], "trial")
    except ValueError as error:
        assert "Journey stage trial, parent line 2: expected lines ['one'], found ['two']" in str(error)
    else:
        raise ValueError("A journey edit accepted the wrong parent line")

    findings = [{"key": "design/first"}, {"key": "reading/second"}]
    trial = {"id": "trial", "responses": [{"keys": ["design/first", "design/first", "appearance/unrelated"],
                                           "action": "left", "reason": "Keep the placement."}]}
    try:
        finding_responses(trial, findings)
    except ValueError as error:
        for diagnostic in ("unknown finding responses: appearance/unrelated", "missing finding responses: reading/second",
                           "duplicate finding responses: design/first"):
            assert diagnostic in str(error)
    else:
        raise ValueError("A journey ledger accepted unknown, missing and duplicate finding responses")


def check_journey_comparison(root, selected):
    svg = "{http://www.w3.org/2000/svg}"
    comparison = ET.parse(root / "journey-comparison.svg").getroot()
    panels = comparison.findall(f"{svg}g/{svg}svg")
    assert len(panels) == 2
    for panel, path in zip(panels, ("overview-before", selected), strict=True):
        image = ET.parse(root / path / "diagram.svg").getroot()
        view = tuple(map(float, image.get("viewBox").split()))
        assert tuple(map(float, panel.get("viewBox").split())) == view
        assert float(panel.get("width")) == 640 and isclose(float(panel.get("height")), 640 * view[3] / view[2])
    first, last = panels
    assert first.get("y") == last.get("y") and float(first.get("x")) + 640 <= float(last.get("x"))


def check_journey(root):
    check_journey_validation()
    record_file = EXAMPLES / "kubernetes/journey.json"
    assert (root / record_file.name).read_bytes() == record_file.read_bytes()
    record = json.loads(record_file.read_text(encoding="utf-8"))
    check_lineage(record)
    stages = record["stages"]
    original = "overview-before"
    paths = {stage["id"]: f'journey/{stage["id"]}' for stage in stages}
    paths[stages[0]["id"]] = original
    baseline = geometry(root, original)
    profile = (root / original / "reading-profile.json").read_bytes()
    page_file = root / "journey.html"
    html = page_file.read_text(encoding="utf-8")
    page = JourneyPage(page_file)
    assert list(page.stages) == [f'stage-{stage["id"]}' for stage in stages]
    for key, label in (("composition", "Selected composition"), ("selected", "Final choice")):
        assert f'<a href="#stage-{record[key]}">{label}</a>' in html
    assert {"#review", "#blind-reading", "journey-comparison.svg", record_file.name} <= set(page.links)
    assert (root / original / "source.uml").read_bytes() == (EXAMPLES / "kubernetes/overview-before.diagram").read_bytes()
    for stage in stages:
        id_, parent = stage["id"], stage["parent"]
        slug = paths[id_]
        files = root / slug
        article = page.stages[f"stage-{id_}"]
        drawing, = article["img"]
        assert drawing["src"] == f"{slug}/diagram.svg" and drawing["width"] == "640"
        links = {item["href"] for item in article["a"]}
        assert {f"{slug}/{name}" for name in ("source.uml", "diagram.svg", "hints-640.json", "score-640.json")} <= links
        if parent is not None:
            assert f"#stage-{parent}" in links
            parent_source = (root / paths[parent] / "source.uml").read_text(encoding="utf-8")
            assert apply_edits(parent_source, stage["edits"], id_) == (files / "source.uml").read_text(encoding="utf-8")
        layout = geometry(root, slug)
        for kind, keys in (("nodes", ("id", "shape", "label")),
                           ("spans", ("id", "source", "target", "head", "line", "label"))):
            assert Counter(tuple(item[key] for key in keys) for item in layout[kind]) == Counter(
                tuple(item[key] for key in keys) for item in baseline[kind]), f"{id_} changed {kind} semantics"
        assert (files / "reading-profile.json").read_bytes() == profile, f"{id_} changed the profile"
        score = json.loads((files / "score-640.json").read_text(encoding="utf-8"))
        hints = json.loads((files / "hints-640.json").read_text(encoding="utf-8"))
        assert score["display"]["width_px"] == hints["display"]["width_px"] == 640
        findings = journey_findings(hints)
        assert len(findings) == sum(len(hints[k]) for k in ("review_prompts", "reading_findings", "appearance_advice"))
        responses = finding_responses(stage, findings)
        assert [item["data-finding"] for item in article["li"]] == [item["key"] for item in findings]
        totals = Counter(response["action"] for response in responses.values())
        cells = "".join(f"<td>{totals[action]}</td>" for action in ACTIONS)
        assert f'<tr><th scope="row"><a href="#stage-{id_}">{escape(stage["title"])}</a></th>{cells}</tr>' in html
    check_journey_comparison(root, paths[record["selected"]])
    print("Kubernetes journey lineage, equal-width renders, preserved semantics and all finding decisions passed")


def check_display(root):
    for slug in ("overview-before", "overview-centred", "overview", "scheduler"):
        score = json.loads((root / slug / "score-640.json").read_text(encoding="utf-8"))
        require(abs(score["display"]["width_px"] - 640) < 1, f"{slug} did not render at 640 CSS px")
        for check in score["checks"]:
            if check["metric"] in {"glyph-clipped", "glyph-visible", "glyph-extent", "path-crossings", "path-shared-stroke"}:
                require(check["status"] == "pass", f"{slug}: {check['id']} {check['metric']}")
    print("Kubernetes overview, scheduling outcomes, component links and 640 px reading checks passed")


if __name__ == "__main__":
    target = Path(sys.argv[1])
    check_overview(target)
    check_activity(target)
    check_links(target)
    check_composition(target)
    check_reader_iterations(target)
    check_publication(target)
    check_journey(target)
    check_display(target)
