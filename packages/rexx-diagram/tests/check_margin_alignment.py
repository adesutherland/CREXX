"""Check inferred outer-edge moves without a supplied alignment guide."""

from math import isclose
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))
from diagram_margin_alignment import margin_alignment_warnings


def box(id_, x, y, width, height=40, **attributes):
    return {"id": id_, "x": x, "y": y, "width": width, "height": height, **attributes}


def warnings(nodes, scale=1, containers=(), anchored_boxes=()):
    return margin_alignment_warnings({"nodes": nodes, "containers": list(containers),
                                      "anchored_boxes": list(anchored_boxes)}, scale)


def evidence_checks():
    nodes = [box("entry", 10, 0, 150), box("interface", 0, 100, 100), box("provider", -15, 170, 130)]
    result, = warnings(nodes, scale=0.8)
    assert (result["kind"], result["evidence"], result["axis"], result["anchor"]) == (
        "inferred-alignment", "outer-edge", "x", "left")
    assert result["nodes"] == ["entry"] and result["reference_nodes"] == ["interface"]
    assert result["supporting_nodes"] == ["provider"] and result["coordinate_pt"] == 0
    assert result["deviations"] == [{"node": "entry", "deviation_pt": 10, "deviation_px": 8}]
    assert result["candidate_moves_pt"] == [{"id": "entry", "dx": -10, "dy": 0}]
    assert warnings(list(reversed(nodes)), scale=0.8) == [result]
    assert not warnings([{**nodes[0], "x": 0}, *nodes[1:]])

    transposed = [box(node["id"], node["y"], node["x"], node["height"], node["width"]) for node in nodes]
    vertical, = warnings(transposed)
    assert (vertical["axis"], vertical["anchor"]) == ("y", "top")
    assert vertical["candidate_moves_pt"] == [{"id": "entry", "dx": 0, "dy": -10}]
    flipped = [{**node, "x": -node["x"] - node["width"]} for node in nodes]
    right, = warnings(flipped, scale=0.35)
    assert right["anchor"] == "right" and isclose(right["deviations"][0]["deviation_px"], -3.5)
    assert right["candidate_moves_pt"] == [{"id": "entry", "dx": 10, "dy": 0}]
    assert warnings([{**nodes[0], "pin_axes": 2}, *nodes[1:]], scale=0.8) == [result]
    assert warnings([{**transposed[0], "pin_axes": 1}, *transposed[1:]]) == [vertical]


def negative_checks():
    entry = box("entry", 10, 0, 150)
    interface = box("interface", 0, 100, 100)
    provider = box("provider", -15, 170, 130)
    nodes = [entry, interface, provider]
    assert not warnings(nodes[:2])
    assert not warnings([entry, interface, {**provider, "x": -17}])
    assert not warnings([entry, interface, {**provider, "parent": "detached"}])
    assert not warnings([{**entry, "pinned": True}, *nodes[1:]])
    assert not warnings([{**entry, "pin_axes": 1}, *nodes[1:]])
    assert not warnings([{**entry, "shape": "participant"}, *nodes[1:]])
    assert not warnings([{**entry, "x": 1}, *nodes[1:]])
    assert not warnings([{**entry, "x": 11}, *nodes[1:]])
    assert not warnings(nodes, scale=0.1)
    assert not warnings([{**entry, "x": 10, "width": 80}, *nodes[1:]])
    assert not warnings([*nodes, box("other-guide", 10, 245, 190)])
    assert not warnings([*nodes, box("farther-out", -120, 2, 50)])
    assert not warnings([*nodes, box("intervening", 25, 55, 30, 20, shape="decision")])
    assert not warnings([*nodes, box("separating-witness", 25, 146, 30, 20, shape="decision")])


def collision_checks():
    entry = box("entry", 0, 0, 130)
    interface = box("interface", 6, 100, 100)
    provider = box("provider", 16, 170, 80)
    nodes = [entry, interface, provider]
    assert warnings(nodes)[0]["candidate_moves_pt"] == [{"id": "entry", "dx": 6, "dy": 0}]
    obstruction = box("obstruction", 133, 7, 30, 22)
    assert not warnings([*nodes, obstruction])
    assert not warnings(nodes, containers=[obstruction])

    children = [{**node, "parent": "frame"} for node in nodes]
    assert not warnings(children, containers=[box("frame", -20, -20, 152, 250)])
    frame = box("frame", -20, -20, 180, 250)
    assert warnings(children, containers=[frame])
    mark = {**obstruction, "owner": "entry"}
    assert not warnings(children, containers=[frame], anchored_boxes=[mark])


if __name__ == "__main__":
    evidence_checks()
    negative_checks()
    collision_checks()
    print("Native inferred outer-edge alignment warnings passed")
