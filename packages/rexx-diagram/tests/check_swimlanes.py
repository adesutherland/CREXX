"""Check native swimlane geometry, checkout meaning and source-located errors."""

import argparse
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET

from check_connectors import parse_json_path, parse_svg_path, segment_enters, segments
from check_geometry import SVG_NS

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))
from diagram_reading import Drawing


MEMBERS = {
    "start": "desk",
    "scan": "desk",
    "eligible": "lending-service",
    "issue": "lending-service",
    "explain": "desk",
    "finish": "lending-service",
    "end": "lending-service",
}
FLOW = {
    "begin": ("start", "scan", ""),
    "read-card": ("scan", "eligible", ""),
    "can-borrow": ("eligible", "issue", "[eligible]"),
    "cannot-borrow": ("eligible", "explain", "[restricted]"),
    "issued": ("issue", "finish", ""),
    "explained": ("explain", "finish", ""),
    "complete": ("finish", "end", ""),
}
RECT = ("x", "y", "width", "height")


def run(tool, *args, success=True):
    response = subprocess.run([tool, *args], capture_output=True, text=True, encoding="utf-8", timeout=30)
    output = response.stdout + response.stderr
    assert (response.returncode == 0) is success, output
    return output


def indexed(geometry, key):
    entries = geometry[key]
    by_id = {entry["id"]: entry for entry in entries}
    assert len(entries) == len(by_id), key
    return by_id


def geometry(output):
    return json.loads((output / "diagram.json").read_text(encoding="utf-8"))


def center(obj, axis):
    return obj[axis] + obj[{"x": "width", "y": "height"}[axis]] / 2


def check_checkout(tool, package, work):
    plain = work / "plain"
    lanes = work / "lanes"
    run(tool, "draw", package / "examples/uml/activity.uml", plain)
    run(tool, "draw", package / "examples/business/checkout-lanes.diagram", lanes)
    ordinary = geometry(plain)
    partitioned = geometry(lanes)
    profile = json.loads((lanes / "reading-profile.json").read_text())
    drawing = Drawing(lanes / "diagram.svg", lanes / "diagram.json", profile)
    assert "cannot-borrow" in drawing.routes
    frames = indexed(partitioned, "containers")
    nodes = indexed(partitioned, "nodes")
    spans = indexed(partitioned, "spans")
    original_nodes = indexed(ordinary, "nodes")
    assert set(nodes) == set(original_nodes) == set(MEMBERS)
    for key, node in nodes.items():
        before = original_nodes[key]
        assert tuple(node[name] for name in ("label", "shape", "width", "height")) == tuple(
            before[name] for name in ("label", "shape", "width", "height")
        )
    for version in (ordinary, partitioned):
        assert not version["edges"]
        assert {
            flow["id"]: (flow["source"], flow["target"], flow["label"]) for flow in version["spans"]
        } == FLOW

    assert partitioned["layout"]["algorithm"] == "rexx-activity-auto"
    assert list(frames) == ["desk", "lending-service"]
    desk, service = frames.values()
    assert (desk["label"], service["label"]) == ("Desk", "Lending service")
    assert desk["y"] == service["y"] and desk["height"] == service["height"]
    assert desk["x"] + desk["width"] == service["x"]
    for frame in frames.values():
        assert [frame[key] for key in RECT] == frame["minimum_extent"]
    for key, node in nodes.items():
        frame = frames[MEMBERS[key]]
        assert node["parent"] == frame["id"]
        assert node["x"] >= frame["x"] + frame["padding"]
        assert node["x"] + node["width"] <= frame["x"] + frame["width"] - frame["padding"]
        assert node["y"] >= frame["y"] + frame["padding"] + 20
        assert node["y"] + node["height"] <= frame["y"] + frame["height"] - frame["padding"]
        assert center(node, "x") == center(frame, "x")
    assert center(nodes["issue"], "y") == center(nodes["explain"], "y")
    assert all(center(nodes[a], "y") < center(nodes[b], "y") for a, b, _ in FLOW.values())

    svg = ET.parse(lanes / "diagram.svg").getroot()
    for frame in frames.values():
        group = svg.find(f".//*[@data-id='{frame['id']}']")
        assert group.find(".//" + SVG_NS + "text").text == frame["label"]
        assert group.find(SVG_NS + "line") is not None
    for key, span in spans.items():
        group = svg.find(f".//*[@data-span-id='{key}']")
        path = group.find(SVG_NS + "path")
        assert path.get("marker-end")
        commands = parse_json_path(span["path"], key)
        assert commands == parse_svg_path(path, key)
        for node in nodes.values():
            rectangle = tuple(node[field] for field in RECT)
            assert not any(segment_enters(segment, rectangle, 0) for segment in segments(commands)), (key, node["id"])
        if span["label"]:
            assert group.find(SVG_NS + "text").text == span["label"]
    boundary = service["x"]
    restricted, returning = (spans[key] for key in ("cannot-borrow", "explained"))
    assert restricted["points"][0][0] > boundary > restricted["points"][-1][0]
    guard_x, _ = restricted["label_position"]
    assert guard_x == (restricted["points"][0][0] + boundary) / 2
    assert guard_x - 4 * len(restricted["label"]) > boundary + 2
    assert returning["points"][0][0] < boundary < returning["points"][-1][0]
    assert (returning["style"], returning["axis"]) == ("elbow", "vertical")
    start, bend, finish = returning["points"]
    assert start[0] == bend[0] and bend[1] == finish[1] and start[1] < bend[1]
    return lanes


def check_fields(tool, source, work):
    fixture = work / "utf8.diagram"
    caption = "Café  東京 // lecteur"
    updated = source.replace("lane desk Desk", "  lane desk Équipe  d’accueil\nlane future Future rôle").replace(
        "action scan Scan membership card", f"  action scan {caption}"
    )
    fixture.write_bytes(("// Blank line, then native activity\n\n" + updated).replace("\n", "\r\n").encode("utf-8"))
    output = work / "utf8"
    run(tool, "draw", fixture, output)
    data = geometry(output)
    frames = indexed(data, "containers")
    assert indexed(data, "nodes")["scan"]["label"] == caption
    assert frames["desk"]["label"] == "Équipe  d’accueil"
    assert frames["future"]["label"] == "Future rôle" and frames["future"]["height"] == frames["desk"]["height"]
    assert all(node["parent"] != "future" for node in data["nodes"])
    assert caption in set(ET.parse(output / "diagram.svg").getroot().itertext())


def check_rejections(tool, source, work):
    cases = (
        ("duplicate", "inside scan desk", "inside scan desk\n  inside scan lending-service", 2, "scan", "duplicate lane assignment"),
        ("unknown-node", "inside scan desk", "  inside missing desk", 1, "missing", "unknown activity node"),
        ("unknown-lane", "inside scan desk", "  inside scan missing", 1, "missing", "unknown lane"),
        ("missing-membership", "inside scan desk", "// scan is unassigned", 1, None, "has no lane assignment"),
        ("unknown-flow-target", "flow begin start scan", "  flow begin start missing", 1, "missing", "unknown flow target"),
        ("missing-guard", "flow can-borrow eligible issue [eligible]",
         "  flow can-borrow eligible issue", 1, "issue", "needs a [guard]"),
    )
    for name, before, after, line_offset, token, message in cases:
        text = source.replace(before, after)
        fixture = work / f"{name}.diagram"
        fixture.write_text(text, encoding="utf-8")
        output = work / name
        diagnostic = run(tool, "draw", fixture, output, success=False)
        if token is None:
            target_line = "action scan Scan membership card"
            line = text[:text.index(target_line)].count("\n") + 1
            column = target_line.index("scan") + 1
        else:
            line = source[:source.index(before)].count("\n") + line_offset
            column = after.splitlines()[line_offset - 1].index(token) + 1
        assert f"{fixture}:{line}:{column}: " in diagnostic and message in diagnostic, diagnostic
        assert not output.exists()


def check_replay(tool, lanes, work):
    rendered = work / "rendered"
    run(tool, "render", lanes / "diagram.json", rendered)
    assert (rendered / "diagram.svg").read_bytes() == (lanes / "diagram.svg").read_bytes()

    edits = work / "edits.json"
    edits.write_text(json.dumps({"edits": [{"op": "move", "id": "desk", "dx": -28, "dy": 36}]}), encoding="utf-8")
    moved = work / "moved"
    run(tool, "branch", lanes / "diagram.json", edits, moved)
    original = geometry(lanes)
    modified = geometry(moved)
    before_frames = indexed(original, "containers")
    after_frames = indexed(modified, "containers")
    after_nodes = indexed(modified, "nodes")
    x, y, width, height = before_frames["desk"]["minimum_extent"]
    assert after_frames["desk"]["minimum_extent"] == [x - 28, y + 36, width, height]
    assert after_frames["lending-service"] == before_frames["lending-service"]
    for key, node in indexed(original, "nodes").items():
        placed = after_nodes[key]
        dx, dy = (-28, 36) if MEMBERS[key] == "desk" else (0, 0)
        assert (placed["x"], placed["y"]) == (node["x"] + dx, node["y"] + dy)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tool", type=Path)
    parser.add_argument("source_dir", type=Path)
    parser.add_argument("scratch", type=Path)
    args = parser.parse_args()
    args.scratch.mkdir(parents=True, exist_ok=True)
    source = (args.source_dir / "examples/business/checkout-lanes.diagram").read_text(encoding="utf-8")
    with TemporaryDirectory(prefix="checkout-lanes-", dir=args.scratch) as directory:
        work = Path(directory)
        lanes = check_checkout(args.tool, args.source_dir, work)
        check_fields(args.tool, source, work)
        check_rejections(args.tool, source, work)
        check_replay(args.tool, lanes, work)
    print("RXDIAGRAM_SWIMLANES_OK")


if __name__ == "__main__":
    main()
