"""Exercise the two public C4 views and the identity used to travel between them."""

import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET


CASES = ("c4-context", "c4-container")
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
    if kind == "c4-context":
        assert set(nodes) == {"shop", "shopper", "load"} and not containers
        focus = nodes["shop"]
        assert any("checkout" in content.lower() for content in svg.itertext())
        expected = {"purchase": ("shopper", "shop"), "exercise": ("load", "shop")}
    else:
        members = {"proxy", "frontend", "checkout", "payment", "kafka"}
        assert set(nodes) == members | {"shopper"}
        assert set(containers) == {"shop"}
        focus = containers["shop"]
        for member in members:
            assert nodes[member]["parent"] == "shop", member
        assert not nodes["shopper"].get("parent")
        expected = {"enter": ("shopper", "proxy"), "serve": ("proxy", "frontend"),
                    "order": ("frontend", "checkout"), "charge": ("checkout", "payment"),
                    "publish": ("checkout", "kafka")}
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
    assert scope["focus"] == {"id": "shop", "name": "Astronomy Shop",
                              "mark": "card" if kind == "c4-context" else "boundary"}
    assert [scope["primary_question"], scope["competing_question"]] == brief["reading_questions"][:2]
    crossings = {r["id"] for r in scope["relationships"] if r["crosses_boundary"]}
    assert crossings == ({"enter"} if kind == "c4-container" else set())
    if kind == "c4-container":
        # A centre attachment ran the incoming line through the boundary title.
        entry, = [c for c in score["checks"] if c["metric"] == "stroke-contrast" and c["id"] == "enter"]
        assert entry["status"] == "pass", entry
    score["inputs"] = {key: Path(path).name for key, path in score["inputs"].items()}
    (directory / "assessment-640.json").write_text(json.dumps(score, indent=2) + "\n")
    return focus["id"], focus["label"]


def check_errors(tool, work, kind):
    # A different system exercises both context-level scope and container ownership.
    if kind == "c4-context":
        body = "system archive 0 0 Archive\ndescription archive Preserves books\n"
        invalid = "container index 0 150 Index"
    else:
        body = ("system archive Archive\ncontainer index 0 150 Index\n"
                "description index Finds books\ntechnology index SQLite\n")
        invalid = "inside index missing"
    source = work / f"bad-{kind}.diagram"
    content = f"diagram 1 {kind}\n{body}{invalid}\n"
    source.write_text(content)
    output = work / f"rejected-{kind}"
    for args in [("check", source), ("draw", source, output)]:
        result = subprocess.run([tool, *args], capture_output=True, text=True, timeout=45)
        assert result.returncode != 0, args
        assert re.search(rf":{len(content.splitlines())}:\d+:", result.stderr), result.stderr
    assert not output.exists()


def check(tool, only=None, output=None):
    kinds = (only,) if only else CASES
    assert all(kind in CASES for kind in kinds)
    with TemporaryDirectory() as temp:
        work = Path(temp)
        focus = set()
        for kind in kinds:
            focus.add(verify_view(tool, work, kind))
            check_errors(tool, work, kind)
        assert focus == {("shop", "Astronomy Shop")}, focus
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
    print("RXDIAGRAM_C4_PAIR_OK")
