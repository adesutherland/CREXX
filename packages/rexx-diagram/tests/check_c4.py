"""Check the seven public C4 views, their geometry and their shared identities."""

import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET


EXPECTED = {
    "c4-context": {"purchase": ("shopper", "shop"), "exercise": ("load", "shop")},
    "c4-container": {"enter": ("shopper", "proxy"), "serve": ("proxy", "frontend"),
                     "order": ("frontend", "checkout"), "charge": ("checkout", "payment"), "publish": ("checkout", "kafka")},
    "c4-component": {"price": ("handler", "money"), "dispatch": ("handler", "publisher"), "emit": ("publisher", "kafka")},
    "c4-code": {"debit": ("place-order", "charge-card"), "ship": ("place-order", "ship-order")},
    "c4-landscape": {"buy": ("shopper", "shop"), "exercise": ("load", "shop"), "export": ("shop", "observe"), "trace": ("operator", "observe")},
    "c4-dynamic": {"order": ("frontend", "checkout"), "charge": ("checkout", "payment"),
                   "ship": ("checkout", "shipping"), "publish": ("checkout", "kafka")},
    "c4-deployment": {"order": ("web-process", "order-process"), "charge": ("order-process", "pay-process")},
}
CASES = tuple(EXPECTED)
FOCUS = {"c4-context": ("shop", "Astronomy Shop"), "c4-container": ("shop", "Astronomy Shop"),
         "c4-component": ("checkout", "Checkout"), "c4-code": ("handler", "Order handler")}
MEMBERS = {"c4-container": {"proxy", "frontend", "checkout", "payment", "kafka"},
           "c4-component": {"handler", "money", "publisher"}, "c4-code": {"place-order", "charge-card", "ship-order"}}
SOURCES = Path(__file__).resolve().parents[1] / "examples" / "astronomy-shop"
SVG = "{http://www.w3.org/2000/svg}"


def invoke(tool, *args):
    result = subprocess.run([tool, *args], capture_output=True, text=True, timeout=45)
    assert result.returncode == 0, (args, result.stdout, result.stderr)
    return json.loads(result.stdout)


def verify_view(tool, work, kind):
    source = SOURCES / f"{kind}.diagram"
    directory = work / kind
    invoke(tool, "check", source)
    result = invoke(tool, "draw", source, directory)
    assert result["kind"] == kind
    assert Path(result["source"]).read_bytes() == source.read_bytes()
    geometry = json.loads(Path(result["geometry"]).read_text())
    svg = ET.parse(result["svg"]).getroot()
    nodes = {node["id"]: node for node in geometry["nodes"]}
    containers = {box["id"]: box for box in geometry.get("containers", [])}
    expected = EXPECTED[kind]
    assert set(nodes) == {id_ for endpoints in expected.values() for id_ in endpoints}
    if kind == "c4-context":
        assert not containers and any("checkout" in content.lower() for content in svg.itertext())
    if kind in MEMBERS:
        owner, _ = FOCUS[kind]
        assert set(containers) == {owner}
        assert {key for key, node in nodes.items() if node.get("parent") == owner} == MEMBERS[kind]
    spans = {span["id"]: span for span in geometry["spans"]}
    assert {key: (s["source"], s["target"]) for key, s in spans.items()} == expected
    for span in spans.values():
        assert span["head"] in {"open", "filled"} and span["label"] in set(svg.itertext()), span
    for node in nodes.values():
        mark = svg.find(f".//{SVG}g[@data-id='{node['id']}']")
        assert mark is not None
        visible = {t.get("data-text-id"): t.text for t in mark.iter(SVG + "text")}
        assert visible and all(visible.get(t["id"]) == t["text"] for t in node["texts"])
    brief = json.loads(Path(result["brief"]).read_text())
    assert brief["review_selector"] == kind and len(brief["reading_questions"]) >= 2
    score = invoke(tool, "assess", result["profile"], result["svg"], result["geometry"], "--width", "640")
    assert score["review"]["selector"] == kind
    scope = score["c4"]
    assert scope == brief["c4"]
    if kind in FOCUS:
        owner, title = FOCUS[kind]
        assert scope["focus"] == {"id": owner, "name": title, "mark": "card" if kind == "c4-context" else "boundary"}
    else:
        assert scope["focus"] is None
    assert [scope["primary_question"], scope["competing_question"]] == brief["reading_questions"][:2]
    crossings = {r["id"] for r in scope["relationships"] if r["crosses_boundary"]}
    assert crossings == {"c4-container": {"enter"}, "c4-component": {"emit"},
                         "c4-deployment": {"order", "charge"}}.get(kind, set())
    if kind == "c4-code":
        assert {(n["name"], n["role"]) for n in scope["members"]} == {
            ("PlaceOrder", "code-method"), ("chargeCard", "code-method"), ("shipOrder", "code-method")}
    assert all(c["status"] == "pass" for c in score["checks"] if c["metric"] == "c4-route-through-card")
    if kind == "c4-dynamic":
        assert [(r["order"], r["id"]) for r in scope["relationships"]] == list(enumerate(expected, 1))
    if kind == "c4-deployment":
        assert {(m["host"], m["logical_id"], m["logical_name"]) for m in scope["members"]} == {
            ("web-host", "frontend", "Frontend"), ("order-host", "checkout", "Checkout"), ("pay-host", "payment", "Payment")}
    if kind == "c4-container":
        # A centre attachment ran the incoming line through the boundary title.
        entry, = [c for c in score["checks"] if c["metric"] == "stroke-contrast" and c["id"] == "enter"]
        assert entry["status"] == "pass", entry
    score["inputs"] = {key: Path(path).name for key, path in score["inputs"].items()}
    (directory / "assessment-640.json").write_text(json.dumps(score, indent=2) + "\n")
    return scope


def check_errors(tool, work, kind):
    body = (SOURCES / f"{kind}.diagram").read_text()
    invalid = {
        "c4-context": "container index 0 150 Index",
        "c4-container": "inside checkout missing",
        "c4-component": "inside kafka checkout",
        "c4-code": "code-element stray 500 300 banana Unknown",
        "c4-landscape": "inside load shop",
        "c4-dynamic": "interaction again 2 checkout south payment north Charges again",
        "c4-deployment": "instance ghost 400 400 missing Unknown",
    }[kind]
    source = work / f"bad-{kind}.diagram"
    content = f"{body.rstrip()}\n{invalid}\n"
    source.write_text(content)
    output = work / f"rejected-{kind}"
    for args in [("check", source), ("draw", source, output)]:
        result = subprocess.run([tool, *args], capture_output=True, text=True, timeout=45)
        assert result.returncode != 0, args
        assert re.search(rf":{len(content.splitlines())}:\d+:", result.stderr), result.stderr
    assert not output.exists()


def check_interaction_edits(tool, work):
    source = SOURCES / "c4-dynamic.diagram"
    original = source.read_text()
    steps = [line for line in original.splitlines() if line.startswith("interaction ")]
    other_lines = [line for line in original.splitlines() if not line.startswith("interaction ")]
    # A later call between the same pair has its own number and its own attachment.
    steps.append("interaction again 5 frontend south@88 checkout north@88 Requests status")
    edit = work / "edited.diagram"
    edit.write_text("\n".join(other_lines + steps[::-1]) + "\n")
    files = invoke(tool, "draw", edit, work / "reordered")
    prior = json.loads(Path(files["brief"]).read_text())["c4"]["relationships"]
    assert [r["id"] for r in prior] == ["order", "charge", "ship", "publish", "again"]

    edit.write_text(original.replace("3 checkout east shipping west", "3 payment east shipping west"))
    files = invoke(tool, "draw", edit, work / "obstructed")
    score = invoke(tool, "assess", files["profile"], files["svg"], files["geometry"], "--width", "640", "--hints")
    assert any(c["metric"] == "c4-route-through-card" and c["id"] == "ship" and
               c["status"] == "fail" and c["evidence"]["card_ids"] == ["checkout"] for c in score["reading_findings"]), score["reading_findings"]


def check(tool, only=None, output=None):
    kinds = (only,) if only else CASES
    assert all(kind in CASES for kind in kinds)
    with TemporaryDirectory() as temp:
        work = Path(temp)
        views = {}
        for kind in kinds:
            views[kind] = verify_view(tool, work, kind)
            check_errors(tool, work, kind)
        if "c4-dynamic" in kinds:
            check_interaction_edits(tool, work)
        if not only:
            for parent, child in (("c4-container", "c4-component"), ("c4-component", "c4-code")):
                target = views[child]["focus"]
                assert (target["id"], target["name"]) in {(n["id"], n["name"]) for n in views[parent]["members"]}
        if output:
            # Publish only the successfully checked versions; allow repeat gallery builds.
            for kind in kinds:
                shutil.copytree(work / kind, output / kind, dirs_exist_ok=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tool", type=Path)
    parser.add_argument("--only", choices=CASES)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    check(args.tool, args.only, args.output)
    print("RXDIAGRAM_C4_VIEWS_OK")
