"""Verify reporting hierarchy and calendar scheduling through the public diagram command."""

import argparse
from datetime import date
import json
import math
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET


SVG = "{http://www.w3.org/2000/svg}"


def draw(tool, source, output):
    return subprocess.run([tool, "draw", source, output], capture_output=True, text=True, timeout=30)


def render(tool, source, output):
    result = draw(tool, source, output)
    assert result.returncode == 0, result
    geometry = json.loads((output / "diagram.json").read_bytes())
    svg = ET.parse(output / "diagram.svg").getroot()
    assert svg.tag == SVG + "svg"
    return geometry, svg


def branch(tool, source, output, edits):
    operations = output.with_suffix(".json")
    operations.write_text(json.dumps({"edits": edits, "layout": "reroute"}), encoding="utf-8")
    return subprocess.run([tool, "branch", source, operations, output], capture_output=True, text=True, timeout=30)


def indexed(geometry, part):
    records = geometry.get(part, [])
    by_id = {record["id"]: record for record in records}
    assert len(by_id) == len(records), part
    return by_id


def edge_attachment(edge, nodes, svg):
    for end, point in (("source", edge["points"][0]), ("target", edge["points"][-1])):
        expected = nodes[edge[end]]["ports"][edge[end + "_port"]]
        assert all(math.isclose(a, b, abs_tol=1e-7) for a, b in zip(point, expected)), edge
    path = svg.find(f"./{SVG}path[@data-id='{edge['id']}']")
    assert path is not None and "stroke-dasharray" not in path.attrib, edge
    assert ("marker-end" in path.attrib) == (edge.get("head") != "none"), edge


def midpoint(node):
    return node["x"] + node["width"] / 2


def org_chart(tool, source, work):
    geometry, svg = render(tool, source, work / "org-chart")
    nodes = indexed(geometry, "nodes")
    edges = indexed(geometry, "edges")
    assert set(nodes) == {"director", "access", "collections", "programmes", "archives", "digitisation", "trustees"}
    assert all(node["shape"] == "org-role" for node in nodes.values())
    assert nodes["director"]["y"] == nodes["trustees"]["y"]
    assert nodes["access"]["y"] == nodes["collections"]["y"] == nodes["programmes"]["y"]
    assert nodes["archives"]["y"] == nodes["digitisation"]["y"]
    assert midpoint(nodes["archives"]) < midpoint(nodes["collections"]) < midpoint(nodes["digitisation"])
    assert midpoint(nodes["access"]) < midpoint(nodes["director"]) < midpoint(nodes["programmes"])
    assert nodes["programmes"]["x"] + nodes["programmes"]["width"] < nodes["trustees"]["x"]
    assert len(edges) == 5
    for report, manager in (("access", "director"), ("collections", "director"), ("programmes", "director"),
                            ("archives", "collections"), ("digitisation", "collections")):
        edge = edges[report + "-line"]
        assert (edge["source"], edge["target"], edge["head"]) == (report, manager, "none"), edge
        assert nodes[report]["y"] > nodes[manager]["y"] + nodes[manager]["height"], edge
        edge_attachment(edge, nodes, svg)
    advice, = geometry["spans"]
    assert (advice["id"], advice["source"], advice["target"], advice["line"], advice["head"]) == (
        "programme-advice", "trustees", "programmes", "dashed", "open"
    )
    for end, (x, y) in zip(("source", "target"), advice["points"]):
        node = nodes[advice[end]]
        left, top = node["x"], node["y"]
        right, bottom = left + node["width"], top + node["height"]
        assert left <= x <= right and top <= y <= bottom
        assert any(math.isclose(coord, boundary) for coord, boundary in ((x, left), (x, right), (y, top), (y, bottom)))
    path = svg.find(f"./{SVG}g[@data-span-id='programme-advice']/{SVG}path")
    assert path is not None and "stroke-dasharray" in path.attrib and "marker-end" in path.attrib

    reduced = work / "org-primary.diagram"
    reduced.write_text("\n".join(line for line in source.read_text(encoding="utf-8").splitlines()
                                 if not line.startswith("advises ")) + "\n", encoding="utf-8")
    primary, _ = render(tool, reduced, work / "org-primary")
    assert primary["nodes"] == geometry["nodes"] and primary["edges"] == geometry["edges"]


def gantt_chart(tool, source, work):
    geometry, svg = render(tool, source, work / "gantt")
    nodes = indexed(geometry, "nodes")
    ticks = indexed(geometry, "spans")
    axis = nodes["gantt:axis"]
    dates = [date.fromisoformat(text["text"]) for text in axis["texts"]]
    first, last = dates[0], dates[-1]
    assert (first.isoformat(), last.isoformat()) == ("2028-02-24", "2028-03-13")
    origin = ticks[f"gantt:date:{first}"]["points"][0][0]
    endpoint = ticks[f"gantt:date:{last}"]["points"][0][0]
    points_per_day = (endpoint - origin) / (last - first).days
    assert points_per_day > 0

    def time_x(day):
        return origin + (date.fromisoformat(day) - first).days * points_per_day

    for day, label in zip(dates, axis["texts"]):
        line = ticks[f"gantt:date:{day}"]
        assert line["line"] == "guide"
        assert all(math.isclose(x, time_x(str(day))) for x, _ in line["points"])
        assert math.isclose(label["point"][0], time_x(str(day)))

    for id_, start, end in (("inventory", "2028-02-24", "2028-02-28"),
                            ("mapping", "2028-02-26", "2028-03-02"),
                            ("copy", "2028-02-28", "2028-03-05"),
                            ("verification", "2028-03-05", "2028-03-10"),
                            ("monitor", "2028-03-11", "2028-03-13")):
        node = nodes[id_]
        assert node["shape"] == "gantt-task"
        assert math.isclose(node["x"], time_x(start))
        assert math.isclose(node["x"] + node["width"], time_x(end))
    for id_ in ("handover", "go-live"):
        node = nodes[id_]
        assert node["shape"] == "gantt-milestone"
        assert math.isclose(midpoint(node), time_x("2028-03-10"))
        assert node["drawing"]["outline"] == [["M", 0.5, 0], ["L", 1, 0.5], ["L", 0.5, 1], ["L", 0, 0.5], ["Z"]]

    expected_order = ["inventory", "mapping", "copy", "verification", "handover", "go-live", "monitor"]
    labels = nodes["gantt:labels"]["texts"][1:]
    assert [label["id"] for label in labels] == expected_order
    for label in labels:
        node = nodes[label["id"]]
        assert math.isclose(label["point"][1], node["y"] + node["height"] / 2)
        assert svg.find(f".//{SVG}text[@data-text-id='{label['id']}']").text == label["text"]
    for edge in geometry["edges"]:
        source_port = "finish" if nodes[edge["source"]]["shape"] == "gantt-milestone" else "east"
        target_port = "start" if nodes[edge["target"]]["shape"] == "gantt-milestone" else "west"
        if edge["target"] == "verification":
            target_port = {"mapping": "start-1", "copy": "start-2"}[edge["source"]]
        assert (edge["source_port"], edge["target_port"]) == (source_port, target_port), edge
        edge_attachment(edge, nodes, svg)
    edges = indexed(geometry, "edges")
    upper, lower = (edges[id_]["points"][-1] for id_ in ("verify-after-mapping", "verify-after-copy"))
    assert math.isclose(upper[0], time_x("2028-03-05")) and math.isclose(lower[0], upper[0])
    assert lower[1] - upper[1] >= 8
    verification = nodes["verification"]
    assert math.isclose((upper[1] + lower[1]) / 2, verification["y"] + verification["height"] / 2)
    assert {(edge["source"], edge["target"]) for edge in geometry["edges"]} == {
        ("inventory", "copy"), ("copy", "verification"), ("mapping", "verification"),
        ("verification", "handover"), ("handover", "go-live"), ("go-live", "monitor"),
    }

    header, *body = source.read_text(encoding="utf-8").splitlines()
    reversed_source = work / "gantt-reordered.diagram"
    reversed_source.write_text("\n".join([header, *reversed(body), ""]), encoding="utf-8")
    render(tool, reversed_source, work / "gantt-reordered")
    for name in ("diagram.json", "diagram.svg"):
        assert (work / "gantt" / name).read_bytes() == (work / "gantt-reordered" / name).read_bytes(), name

    single = work / "gantt-single.diagram"
    single.write_text("diagram 1 gantt\nmilestone launch 2000-02-29 Café  東京 // mémoire\n", encoding="utf-8")
    result, svg = render(tool, single, work / "gantt-single")
    assert "Café  東京 // mémoire" in set(svg.itertext())
    assert {span["id"] for span in result["spans"]} == {"gantt:calendar", "gantt:date:2000-02-29"}


def gantt_edits(tool, work):
    source = work / "gantt" / "diagram.json"
    baseline = json.loads(source.read_bytes())
    nodes = indexed(baseline, "nodes")

    for tag, id_, dx, dy, message in (("date", "copy", 12, 0, "Gantt date"),
                                      ("row", "gantt:labels", 0, 12, "Gantt row")):
        output = work / f"gantt-rejected-{tag}"
        result = branch(tool, source, output, [{"op": "move", "id": id_, "dx": dx, "dy": dy}])
        assert result.returncode != 0 and message in result.stderr + result.stdout, result
        assert not output.exists()

    output = work / "gantt-rejected-dependency"
    result = branch(tool, source, output, [{"op": "rebind", "id": "copy-after-inventory", "source_port": "west"}])
    assert result.returncode != 0 and "Gantt dependency" in result.stderr + result.stdout, result
    assert not output.exists()
    output = work / "gantt-rejected-arrival-port"
    result = branch(tool, source, output, [{"op": "rebind", "id": "verify-after-copy", "target_port": "start-1"}])
    assert result.returncode != 0 and "Gantt dependency" in result.stderr + result.stdout, result
    assert not output.exists()

    for tag, edits, dy in (("routes", [], 0),
                            ("translated", [{"op": "move", "id": id_, "dx": 0, "dy": 6} for id_ in nodes], 6)):
        output = work / f"gantt-{tag}"
        result = branch(tool, source, output, edits)
        assert result.returncode == 0, result
        moved = json.loads((output / "diagram.json").read_bytes())
        for id_, node in indexed(moved, "nodes").items():
            before = nodes[id_]
            assert (node["x"], node["y"]) == (before["x"], before["y"] + dy), id_
            texts, originals = node.get("texts", []), before.get("texts", [])
            assert len(texts) == len(originals)
            for text, original in zip(texts, originals):
                assert text["id"] == original["id"] and text["text"] == original["text"]
                assert math.isclose(text["point"][0], original["point"][0])
                assert math.isclose(text["point"][1], original["point"][1] + dy)
        spans = indexed(baseline, "spans")
        for id_, span in indexed(moved, "spans").items():
            assert len(span["points"]) == len(spans[id_]["points"])
            for (x, y), (original_x, original_y) in zip(span["points"], spans[id_]["points"]):
                assert math.isclose(x, original_x) and math.isclose(y, original_y + dy), id_


def rejects(tool, work, kind, tag, body, line, token, message):
    source = work / f"{kind}-{tag}.diagram"
    lines = [f"diagram 1 {kind}", "// A physical line before the declarations.", "", *body]
    source.write_text("\n".join([*lines, ""]), encoding="utf-8")
    output = work / f"{kind}-{tag}"
    result = draw(tool, source, output)
    assert result.returncode != 0 and not (output / "diagram.svg").exists() and not (output / "diagram.json").exists(), result
    declaration = lines[line - 1]
    column = declaration.rindex(token) + 1
    assert f"{source.resolve()}:{line}:{column}: {message}" in result.stderr + result.stdout, result


def rejection_cases(tool, work):
    roles = ["role a Director", "role b Coordinator", "role c Reviewer"]
    rejects(tool, work, "org-chart", "double-manager", [*roles, "reports-to z b a", "  reports-to y b c"],
            8, "b ", "role 'b' already has a primary manager")
    rejects(tool, work, "org-chart", "cycle", [*roles, "reports-to y a b", "reports-to z b a"],
            8, "a", "primary reporting cycle")
    rejects(tool, work, "org-chart", "missing-adviser", [*roles, "  advises y missing a"],
            7, "missing", "unknown role 'missing'")
    rejects(tool, work, "gantt", "century-date", ["  milestone a 1900-02-29 Start"],
            4, "1900-02-29", "expected a valid Gregorian date")
    rejects(tool, work, "gantt", "reversed-task", ["task a 2028-03-02 2028-03-01 Start"],
            4, "2028-03-01", "task finish must be after its start")
    rejects(tool, work, "gantt", "same-day-task", ["task a 2028-03-02 2028-03-02 Start"],
            4, "2028-03-02", "task finish must be after its start")
    rows = ["task draft 2028-02-28 2028-03-02 Draft", "task review 2028-03-01 2028-03-05 Review"]
    rejects(tool, work, "gantt", "inconsistent-dep", [*rows, "   depends needs-draft draft review"],
            6, "review", "finish-to-start dependency requires")
    rejects(tool, work, "gantt", "unknown-dep", [*rows, "depends bb missing review"],
            6, "missing", "unknown task or milestone 'missing'")
    rejects(tool, work, "gantt", "same-day-cycle", ["milestone a 2028-03-01 A", "milestone b 2028-03-01 B",
                                                   "depends aa a b", "depends bb b a"],
            6, "b", "dependency cycle among same-day milestones")
    rejects(tool, work, "gantt", "cycle-with-successor", ["milestone b 2028-03-01 B", "milestone c 2028-03-01 C",
                                                          "task a 2028-03-02 2028-03-03 A", "depends aa b a",
                                                          "depends bb b c", "depends cc c b"],
            8, "c", "dependency cycle among same-day milestones")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tool", type=Path)
    parser.add_argument("source_dir", type=Path)
    parser.add_argument("scratch", type=Path)
    args = parser.parse_args()
    examples = args.source_dir.resolve() / "examples" / "business"
    scratch = args.scratch.resolve()
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="org-gantt-", dir=scratch) as path:
        work = Path(path)
        org_chart(args.tool, examples / "org-chart.diagram", work)
        gantt_chart(args.tool, examples / "gantt.diagram", work)
        rejection_cases(args.tool, work)
        gantt_edits(args.tool, work)
    print("RXDIAGRAM_ORG_GANTT_OK")


if __name__ == "__main__":
    main()
