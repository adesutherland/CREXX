"""Check the editable Shop board export with a local Miro SDK stand-in."""

import argparse
import json
import math
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
from xml.etree import ElementTree as ET
from zipfile import ZipFile


SHOP = Path(__file__).resolve().parents[1] / "examples" / "astronomy-shop"
NODES = {"handler": "Order handler", "money": "Money arithmetic",
         "publisher": "Order publisher", "kafka": "Kafka"}
EDGES = {
    "dispatch": ("handler", "publisher", "Passes completed order", (1, 0.5), (0, 0.5)),
    "emit": ("publisher", "kafka", "Publishes event", (1, 0.5), (0, 0.5)),
    "price": ("handler", "money", "Totals prices", (0.5, 1), (0.5, 0)),
}
POINTS_TO_DP = 4 / 3


def command(tool, *args, reject=False):
    result = subprocess.run([tool, *args], capture_output=True, encoding="utf-8", timeout=60)
    assert (result.returncode != 0) == reject, (args, result.stdout, result.stderr)
    return json.loads(result.stderr if reject else result.stdout)


def snapshot(directory):
    return {path: path.read_bytes() for path in directory.rglob("*") if path.is_file()}


def check_editable_file(tool, source, scratch):
    drawing = scratch / "publish-event"
    command(tool, "draw", source, drawing)
    output = scratch / "publish-event.vsdx"
    command(tool, "miro-file", drawing, output)
    with ZipFile(output) as archive:
        assert archive.testzip() is None
        page = ET.fromstring(archive.read("visio/pages/page1.xml"))
        document = ET.fromstring(archive.read("visio/document.xml"))
        defaults = document.find("{*}DocumentSettings")
        styles = {style.attrib["ID"] for style in document.findall("./{*}StyleSheets/{*}StyleSheet")}
        assert all(defaults.attrib[key] in styles for key in ("DefaultLineStyle", "DefaultFillStyle", "DefaultTextStyle"))
        masters = {m.attrib["ID"]: m.attrib["NameU"] for m in
                   ET.fromstring(archive.read("visio/masters/masters.xml")).findall("{*}Master")}
        assert {masters[s.attrib["Master"]] for s in page.findall("./{*}Shapes/{*}Shape")} == {
            "Rectangle", "Dynamic connector"}
        assert not any(name.startswith("visio/media/") for name in archive.namelist())
    marks = {shape.attrib["ID"]: "".join(shape.find("{*}Text").itertext()).strip()
             for shape in page.findall("./{*}Shapes/{*}Shape")}
    assert sorted(marks.values()) == sorted(("Order publisher", "Publishes order event", "Kafka")), marks
    connections = {(marks[c.attrib["FromSheet"]], c.attrib["FromCell"], marks[c.attrib["ToSheet"]])
                   for c in page.findall("./{*}Connects/{*}Connect")}
    assert connections == {("Publishes order event", "BeginX", "Order publisher"),
                           ("Publishes order event", "EndX", "Kafka")}, connections


def read_json(path):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def check_geometry(drawing, scene):
    assert scene["version"] == 1 and scene["view"] == "checkout-paths", scene
    assert scene["revision"] == drawing["revision"], scene
    assert scene["sourceRevision"] == drawing["source_revision"], scene
    assert scene["pointsToDp"] == POINTS_TO_DP, scene
    geometry = read_json(drawing["geometry"])
    measured_nodes = {node["id"]: node for node in geometry["nodes"]}
    measured_edges = {edge["id"]: edge for edge in geometry["edges"]}
    assert len(scene["nodes"]) == len(NODES) and {node["id"] for node in scene["nodes"]} == NODES.keys(), scene
    assert len(scene["edges"]) == len(EDGES) and {edge["id"] for edge in scene["edges"]} == EDGES.keys(), scene
    for node in scene["nodes"]:
        mark = measured_nodes[node["id"]]
        assert node["label"] == NODES[node["id"]], node
        size = (mark["width"], mark["height"])
        center = (mark["x"] + size[0] / 2, mark["y"] + size[1] / 2)
        actual = (node["x"], node["y"], node["width"], node["height"])
        assert all(math.isclose(dp, points * POINTS_TO_DP) for dp, points in zip(actual, (*center, *size))), node
    for edge in scene["edges"]:
        source, target, label, start, end = EDGES[edge["id"]]
        assert (edge["source"], edge["target"], edge["label"], edge["shape"]) == (source, target, label, "straight"), edge
        measured = measured_edges[edge["id"]]["points"]
        for anchor, fraction, node_id, point in (("start", start, source, measured[0]),
                                                ("end", end, target, measured[-1])):
            assert edge[anchor] == dict(zip(("x", "y"), fraction)), edge
            node = measured_nodes[node_id]
            expected = (node["x"] + node["width"] * fraction[0], node["y"] + node["height"] * fraction[1])
            assert all(math.isclose(x, y, abs_tol=1e-5) for x, y in zip(point, expected)), (edge, point)


def check_proposal(tool, source, drawing, report, scratch):
    authored = snapshot(source.parent)
    review = read_json(report)
    placed = drawing["placed"]
    candidate = scratch / "miro-candidate.diagram"
    proposed = command(tool, "miro-propose", source, placed, report, candidate)
    expected = authored[source].replace(b'"Publishes event"', b'"Publishes order event"').replace(
        b"pin publisher x=288 y=0", b"pin publisher x=324 y=0")
    assert candidate.read_bytes() == expected
    assert Path(proposed["candidate"]).resolve() == candidate.resolve() and proposed["view"] == review["view"], proposed
    assert proposed["revision"] == review["revision"] and proposed["source_revision"] == review["sourceRevision"]
    assert '+show emit label="Publishes order event"' in proposed["diff"], proposed
    assert "+pin publisher x=324 y=0" in proposed["diff"], proposed

    occupied = scratch / "existing-candidate.diagram"
    existing = b"An existing proposal\n"
    occupied.write_bytes(existing)
    command(tool, "miro-propose", source, placed, report, occupied, reject=True)
    assert occupied.read_bytes() == existing

    rejected_report = scratch / "rejected-review.json"
    rejected_candidate = scratch / "rejected-candidate.diagram"
    rejections = (
        ({"revision": "0" * 64}, "revision"),
        ({"issues": [{"code": "copy", "id": "publisher", "message": "Found a copy"}]}, "issue"),
        ({"changes": [{"op": "caption", "id": "emit", "label": "one\ntwo"}]}, "caption"),
    )
    for change, diagnostic in rejections:
        rejected_report.write_text(json.dumps({**review, **change}), encoding="utf-8")
        failure = command(tool, "miro-propose", source, placed, rejected_report, rejected_candidate, reject=True)
        assert diagnostic in failure["error"].lower(), failure
        assert not rejected_candidate.exists(), rejected_candidate

    quoted = r'Publishes "order" \ event'
    quoted_report = scratch / "quoted-review.json"
    quoted_report.write_text(json.dumps({**review, "changes": [{"op": "caption", "id": "emit", "label": quoted}]}),
                             encoding="utf-8")
    quoted_candidate = source.with_name("quoted-candidate.diagram")
    command(tool, "miro-propose", source, placed, quoted_report, quoted_candidate)
    projection = command(tool, "model", quoted_candidate, "--projection")
    emit, = (edge for edge in projection["relationships"] if edge["id"] == "emit")
    assert emit["label"] == quoted, emit
    quoted_candidate.unlink()
    assert snapshot(source.parent) == authored

    accepted = command(tool, "view-edit", source, placed, candidate)
    assert accepted["changed"] and accepted["view"] == review["view"], accepted
    assert snapshot(source.parent) == {**authored, source: expected}
    current = command(tool, "draw", source, scratch / "updated-checkout")
    assert current["source_revision"] == accepted["source_revision"] != drawing["source_revision"]
    before, after = (read_json(result["geometry"]) for result in (drawing, current))
    previous_nodes, current_nodes = ({node["id"]: node for node in state["nodes"]} for state in (before, after))
    old_publisher = previous_nodes.pop("publisher")
    publisher = current_nodes.pop("publisher")
    assert previous_nodes == current_nodes
    assert publisher["x"] == old_publisher["x"] + 36 and publisher["pin"] == [324, 0], publisher
    assert all(publisher[key] == old_publisher[key] for key in ("y", "width", "height", "label")), publisher
    previous_edges, current_edges = ({edge["id"]: edge for edge in state["edges"]} for state in (before, after))
    assert current_edges.keys() == previous_edges.keys() and current_edges["price"] == previous_edges["price"]
    assert (current_edges["emit"]["source"], current_edges["emit"]["target"], current_edges["emit"]["label"]) == (
        "publisher", "kafka", "Publishes order event")

    failure = command(tool, "miro-propose", source, placed, report, rejected_candidate, reject=True)
    assert "revision" in failure["error"].lower() and not rejected_candidate.exists(), failure
    assert snapshot(source.parent) == {**authored, source: expected}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tool", type=Path, help="built crexx-diagram command")
    parser.add_argument("--output", type=Path, help="write the Checkout app and test report in this scratch directory")
    args = parser.parse_args()
    node = shutil.which("node")
    if not node:
        parser.error("Node is required to exercise the exported Miro SDK app")
    with TemporaryDirectory(prefix="crexx-diagram-miro-") as directory:
        scratch = Path(directory)
        tool = args.tool.resolve()
        output = args.output.resolve() if args.output else scratch
        if args.output:
            output.mkdir(parents=True, exist_ok=True)
        authored = snapshot(SHOP / "shared") | snapshot(SHOP / "charts")
        inputs = scratch / "inputs"
        shutil.copytree(SHOP / "shared", inputs)
        check_editable_file(tool, inputs / "publish-event.diagram", scratch)
        source = inputs / "checkout-paths-revised.diagram"
        checkout = scratch / "checkout"
        drawing = command(tool, "draw", source, checkout)
        original = snapshot(checkout)
        bundle = output / "miro-app"
        command(tool, "miro-export", checkout, bundle)
        assert all((bundle / filename).is_file() for filename in ("index.html", "panel.html", "board.mjs")), bundle
        scene = read_json(bundle / "scene.json")
        check_geometry(drawing, scene)

        tampered = scratch / "tampered"
        tampered.mkdir()
        for filename in ("diagram.placed", "diagram.json", "diagram.svg"):
            shutil.copyfile(checkout / filename, tampered / filename)
        svg = tampered / "diagram.svg"
        original_svg = svg.read_text(encoding="utf-8")
        svg.write_text(original_svg.replace(">Publishes event</text>", ">Changed caption</text>"), encoding="utf-8")
        assert svg.read_text(encoding="utf-8") != original_svg, "Expected a Shop caption in the SVG"
        rejected = scratch / "mismatched-miro-app"
        failure = command(tool, "miro-export", tampered, rejected, reject=True)
        assert "SVG caption differs from geometry" in failure["error"], failure
        assert not rejected.exists(), rejected

        charts = scratch / "charts"
        command(tool, "draw", SHOP / "charts/embedded.diagram", charts)
        original_charts = snapshot(charts)
        rejected = scratch / "unsupported-miro-app"
        failure = command(tool, "miro-export", charts, rejected, reject=True)
        assert "requires a resolved shared-model graph view" in failure["error"], failure
        assert not rejected.exists(), rejected

        report = subprocess.run([node, Path(__file__).with_name("check_miro_board.mjs"), bundle],
                                capture_output=True, encoding="utf-8", timeout=30)
        assert report.returncode == 0, report.stderr
        review = output / "mock-board-review.json"
        review.write_text(report.stdout, encoding="utf-8")
        check_proposal(tool, source, drawing, review, scratch)
        assert snapshot(checkout) == original and snapshot(charts) == original_charts
        assert (snapshot(SHOP / "shared") | snapshot(SHOP / "charts")) == authored
    print("RXDIAGRAM_MIRO_OK")


if __name__ == "__main__":
    main()
