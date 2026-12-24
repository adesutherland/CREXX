"""Check reusable chart definitions, data marks and graph movement through the CLI."""

import argparse
import json
from math import isclose
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET


SOURCES = Path(__file__).resolve().parents[1] / "examples" / "astronomy-shop" / "charts"
SVG = "{http://www.w3.org/2000/svg}"
FIXTURES = {
    "chart-pie": ("outcomes", "slice", "attempts", (("confirmed", "Confirmed", 72),
                                                  ("declined", "Declined", 18),
                                                  ("abandoned", "Abandoned", 10))),
    "chart-bar": ("scenarios", "bar", "cases", (("payment", "Payment", 24), ("shipping", "Shipping", 16),
                                              ("catalogue", "Catalogue", 12), ("cart", "Cart", 8))),
    "chart-line": ("runs", "point", "runs", (("monday", "Mon", 12), ("tuesday", "Tue", 19),
                                             ("wednesday", "Wed", 15), ("thursday", "Thu", 23))),
}
CASES = tuple(FIXTURES)
EMBEDDED = "chart-embedded"
FACTS = ("id", "kind", "label", "unit", "value", "share")


def invoke(tool, *args):
    result = subprocess.run([tool, *args], capture_output=True, text=True, timeout=45)
    assert result.returncode == 0, (args, result.stdout, result.stderr)
    return json.loads(result.stdout)


def read(path):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def write(path, value):
    path.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")


def facts(mark):
    return {key: mark[key] for key in FACTS if key in mark}


def nodes(model):
    return {node["id"]: node for node in model["nodes"]}


def assert_pair(before, after, delta):
    assert len(after) == len(before) == len(delta)
    assert all(isclose(a + d, b, abs_tol=1e-7, rel_tol=0) for a, b, d in zip(before, after, delta)), (before, after, delta)


def translated_mark(before, after, delta):
    assert {k: v for k, v in after.items() if k not in ("anchor", "path")} == {
        k: v for k, v in before.items() if k not in ("anchor", "path")}
    assert_pair(before["anchor"], after["anchor"], delta)
    assert len(after["path"]) == len(before["path"])
    for old, new in zip(before["path"], after["path"]):
        assert len(old) == len(new) and old[0] == new[0]
        assert_pair(old[1:], new[1:], delta * ((len(old) - 1) // 2))


def verify_marks(selector, model, svg):
    owner, kind, unit, expected = FIXTURES[selector]
    chart = nodes(model)[owner]
    assert chart["shape"] == selector
    marks = chart["marks"]
    assert [(m["datum"], m["label"], m["value"]) for m in marks] == list(expected)
    group = svg.find(f"{SVG}g[@data-id='{owner}']")
    assert group is not None
    visible = [item.text for item in group.iter(SVG + "text")]
    assert unit in visible and any(t.startswith("Example ") for t in visible)
    paths = group.findall(f"{SVG}path[@data-mark]")
    assert len(paths) == len(marks)
    total = sum(value for _, _, value in expected)
    for mark, element in zip(marks, paths):
        assert mark["id"] == f"{owner}:{mark['datum']}" == element.attrib["data-mark"]
        assert mark["kind"] == kind == element.attrib["data-mark-kind"] and mark["unit"] == unit
        assert element.attrib["fill"] != "none" and element.attrib["d"] and element.findtext(SVG + "title") == mark["label"]
        value_text = visible[visible.index(mark["label"]) + 1]
        assert float(value_text.split()[0]) == mark["value"]
        if kind == "slice":
            share = mark["value"] / total
            assert isclose(mark["share"], share, abs_tol=1e-12)
            percent = re.search(r"([\d.]+)%", value_text)
            assert percent and isclose(float(percent[1]), share * 100, abs_tol=0.05)
        else:
            assert "share" not in mark
    return chart


def inspect_mark(tool, drawing, mark, output):
    result = invoke(tool, "inspect", drawing["svg"], drawing["geometry"], "--mark", mark["id"], "--output", output)
    assert result["selection"]["mark"] == mark
    selected = ET.parse(output).getroot().find(f".//{SVG}path[@data-mark='{mark['id']}']")
    assert selected is not None and selected.get("opacity") is None
    assert selected.get("d") == ET.parse(drawing["svg"]).getroot().find(
        f".//{SVG}path[@data-mark='{mark['id']}']").get("d")
    assert ET.parse(output).getroot().find(f".//{SVG}path[@stroke='#d77e20']") is not None


def draw(tool, source, output, selector):
    assert invoke(tool, "check", source)["syntax"] == "valid"
    drawing = invoke(tool, "draw", source, output)
    review_selector = "graph" if selector == EMBEDDED else selector
    assert drawing["kind"] == ("graph" if selector == EMBEDDED else "chart")
    brief = read(drawing["brief"])
    guide = invoke(tool, "guide", "review", review_selector, "--json")
    assert brief["review_selector"] == review_selector and len(brief["reading_questions"]) >= 2
    assessment = invoke(tool, "assess", drawing["profile"], drawing["svg"], drawing["geometry"], "--width", "640")
    assert isclose(assessment["display"]["width_px"], 640)
    assert assessment["review"] == {key: guide[key] for key in ("selector", "composition", "polish", "preserve")}
    assert assessment["profile"]["task"].startswith(brief["purpose"])
    tiny_labels = [check for check in assessment["checks"]
                   if check["metric"] == "glyph-extent" and check["status"] != "pass"]
    assert not tiny_labels, tiny_labels
    if selector != EMBEDDED:
        assert assessment["aesthetics"]["layout"]["alignment"]["automatic_review"]["status"] == "notation-constrained"
    model = read(drawing["geometry"])
    assert assessment["chart_marks"] == [facts(mark) for node in model["nodes"] for mark in node.get("marks", [])]
    assessment["inputs"] = {key: Path(path).name for key, path in assessment["inputs"].items()}
    write(output / "assessment-640.json", assessment)
    return drawing, model, ET.parse(drawing["svg"]).getroot()


def route_clearance(model):
    nearby = nodes(model)
    assert len(model["edges"]) >= 2
    for edge in model["edges"]:
        assert edge["points"][0] == nearby[edge["source"]]["ports"][edge["source_port"]]
        assert edge["points"][-1] == nearby[edge["target"]]["ports"][edge["target_port"]]
        for node in nearby.values():
            if not node.get("marks"):
                continue
            left, top = node["x"] + 1e-5, node["y"] + 1e-5
            right, bottom = node["x"] + node["width"] - 1e-5, node["y"] + node["height"] - 1e-5
            for (x, y), (xx, yy) in zip(edge["points"], edge["points"][1:]):
                assert x == xx or y == yy, edge
                enters = (left < x < right and min(y, yy) < bottom and max(y, yy) > top) if x == xx else (
                    top < y < bottom and min(x, xx) < right and max(x, xx) > left)
                assert not enters, (edge["id"], node["id"], (x, y), (xx, yy))


def embedded(tool, work, standalone):
    source = SOURCES / "embedded.diagram"
    drawing, model, svg = draw(tool, source, work / EMBEDDED, EMBEDDED)
    frame, = model["containers"]
    assert frame["id"] == "fixture"
    route_clearance(model)
    for selector in CASES:
        chart = verify_marks(selector, model, svg)
        assert chart["parent"] == frame["id"]
        original = standalone[selector]
        delta = (chart["x"] - original["x"], chart["y"] - original["y"])
        for old, new in zip(original["marks"], chart["marks"]):
            translated_mark(old, new, delta)

    exported = invoke(tool, "draw", drawing["source"], work / "exported")
    for key in ("svg", "geometry"):
        assert Path(exported[key]).read_bytes() == Path(drawing[key]).read_bytes()

    # Two instances of one definition must still refer to one editable file after export.
    shared_source = work / "shared-source"
    shutil.copytree(SOURCES, shared_source)
    graph = shared_source / "embedded.diagram"
    graph.write_text(graph.read_text().replace("chart runs line.diagram", "chart runs pie.diagram"))
    shared = invoke(tool, "draw", graph, work / "shared")
    refs = {line.split()[1]: line.split()[2] for line in Path(shared["source"]).read_text().splitlines()
            if line.startswith("chart ")}
    assert refs["outcomes"] == refs["runs"] and refs["scenarios"] != refs["runs"], refs

    delta = (0, 38)
    operations = work / "move.json"
    write(operations, {"layout": "reroute", "edits": [{"op": "move", "id": frame["id"], "dx": delta[0], "dy": delta[1]}]})
    moved = invoke(tool, "branch", drawing["geometry"], operations, work / "moved")
    moved_model = read(moved["geometry"])
    route_clearance(moved_model)
    moved_frame, = moved_model["containers"]
    assert_pair([frame["x"], frame["y"]], [moved_frame["x"], moved_frame["y"]], delta)
    assert all(edge["path_changed"] for edge in read(moved["comparison"])["edges"])
    for chart in nodes(model).values():
        if "marks" not in chart:
            continue
        after = nodes(moved_model)[chart["id"]]
        assert_pair([chart["x"], chart["y"]], [after["x"], after["y"]], delta)
        for old, new in zip(chart["marks"], after["marks"]):
            translated_mark(old, new, delta)
    inspect_mark(tool, moved, nodes(moved_model)["outcomes"]["marks"][1], work / "moved-mark.svg")
    replayed = invoke(tool, "replay", moved["manifest"], work / "replayed")
    assert Path(replayed["svg"]).read_bytes() == Path(moved["svg"]).read_bytes()
    assert Path(replayed["geometry"]).read_bytes() == Path(moved["geometry"]).read_bytes()


def rejected(tool, source, destination, message, line=None):
    for command in (("check", source), ("draw", source, destination)):
        result = subprocess.run([tool, *command], capture_output=True, text=True, timeout=30)
        assert result.returncode != 0 and not result.stdout
        error = json.loads(result.stderr)["error"]
        assert source.name in error and message in error.lower(), error
        if line is not None:
            assert f":{line}:" in error, error
    assert not destination.exists(), destination


def invalid_pies(tool, work):
    header = "diagram 1 chart\nchart sample pie Example breakdown\nunit attempts\n"
    for id_, records, message in (
        ("negative", "datum good 12 Good\ndatum bad -1 Bad\n", "negative"),
        ("zero", "datum first 0 First\ndatum second 0 Second\n", "positive"),
    ):
        source = work / f"{id_}.diagram"
        source.write_text(header + records, encoding="utf-8")
        rejected(tool, source, work / f"rejected-{id_}", message, 5 if id_ == "negative" else None)
    zero = work / "zero-part.diagram"
    zero.write_text(header + "datum good 12 Good\ndatum none 0 None\n", encoding="utf-8")
    assert invoke(tool, "check", zero)["syntax"] == "valid"
    drawing = invoke(tool, "draw", zero, work / "zero-part")
    mark = nodes(read(drawing["geometry"]))["sample"]["marks"][1]
    assert mark["share"] == 0 and mark["value"] == 0
    inspect_mark(tool, drawing, mark, work / "zero-mark.svg")


def check(tool, only=None, output=None):
    with TemporaryDirectory() as scratch:
        work = Path(scratch)
        standalone = {}
        for selector in CASES:
            if only is not None and only not in (selector, EMBEDDED):
                continue
            source = SOURCES / f"{selector.removeprefix('chart-')}.diagram"
            drawing, model, svg = draw(tool, source, work / selector, selector)
            chart = standalone[selector] = verify_marks(selector, model, svg)
            assert set(nodes(model)) == {chart["id"]} and not model["edges"] and not model.get("containers")
            inspect_mark(tool, drawing, chart["marks"][1], work / f"{selector}-mark.svg")
        if only is None or only == "chart-pie":
            invalid_pies(tool, work)
        if only is None or only == EMBEDDED:
            embedded(tool, work, standalone)
        if output is not None:
            for selector in (only,) if only else (*CASES, EMBEDDED):
                shutil.copytree(work / selector, output / selector, dirs_exist_ok=True)
    print("RXDIAGRAM_CHARTS_OK")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tool", type=Path)
    parser.add_argument("--case", choices=(*CASES, EMBEDDED))
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    check(args.tool.resolve(), only=args.case, output=args.output.absolute() if args.output else None)
