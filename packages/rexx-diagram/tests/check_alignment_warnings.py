"""Check relationship-supported alignments, clearances and ambiguous cases."""

from copy import deepcopy
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))
from diagram_alignment_warnings import relationship_alignment_warnings


def box(id_, x, y, shape="part", **properties):
    return {"id": id_, "x": x, "y": y, "width": 40, "height": 40, "shape": shape, **properties}


def link(id_, source, target, **properties):
    return {"id": id_, "source": source, "target": target, **properties}


def continuation():
    return {
        "nodes": [box("north", -35, 0, width=70), box("centre", -35, 106, "interface", width=70),
                  box("south", -5, 215, width=70)],
        "edges": [link("submit", "north", "centre"), link("receive", "south", "centre"),
                  link("same-neighbour", "south", "centre")],
    }


def parallel():
    return {
        "nodes": [box("service-a", 0, 144), box("api-a", 0, 80, "interface"),
                  box("service-b", 180, 118), box("api-b", 180, 52, "interface"),
                  box("client", 90, 80, "client")],
        "spans": [
            link("provide-a", "service-a", "api-a", line="dashed", head="none"),
            link("provide-b", "service-b", "api-b", line="dashed", head="none"),
            link("provide-b/outline", "api-b", "api-b", line="solid", head="none"),
            link("use-a", "client", "api-a", line="dashed", head="open"),
            link("use-b", "client", "api-b", line="dashed", head="open"),
        ],
    }


def terminal_stagger():
    model = parallel()
    levels = {"api-a": (130, 56), "client": (130, 56), "service-a": (241, 56),
              "api-b": (73, 56), "service-b": (181, 57)}
    for node in model["nodes"]:
        node["y"], node["height"] = levels[node["id"]]
    return model


def rotated(model):
    model = deepcopy(model)
    for node in model["nodes"]:
        node["x"], node["y"] = node["y"], node["x"]
        node["width"], node["height"] = node["height"], node["width"]
    return model


def check_continuation():
    model = continuation()
    note, = relationship_alignment_warnings(model, 0.75)
    assert note["kind"] == "inferred-alignment" and note["evidence"] == "connected-continuation"
    assert (note["axis"], note["anchor"], note["coordinate_pt"]) == ("x", "centre", 0)
    assert note["nodes"] == ["south"] and note["reference_nodes"] == ["centre", "north"]
    assert note["deviations"] == [{"node": "south", "deviation_pt": 30, "deviation_px": 22.5}]
    assert note["candidate_moves_pt"] == [{"id": "south", "dx": -30, "dy": 0}]
    assert note["relationships"] == ["receive", "same-neighbour", "submit"]
    opposite = rotated(model)
    opposite["nodes"][-1]["y"] = -60
    adjusted, = relationship_alignment_warnings(opposite, 0.75)
    assert adjusted["axis"] == "y" and adjusted["anchor"] == "middle"
    assert adjusted["candidate_moves_pt"] == [{"id": "south", "dx": 0, "dy": 25}]
    assert adjusted["deviations"][0]["deviation_px"] == -18.75
    assert not relationship_alignment_warnings(model, 0.10)
    model["nodes"][-1]["x"] = -35
    assert not relationship_alignment_warnings(model, 0.75)


def check_parallel():
    model = parallel()
    notes = relationship_alignment_warnings(model, 1.5)
    assert len(notes) == 2
    moves = [{"id": "service-b", "dx": 0, "dy": 26}, {"id": "api-b", "dx": 0, "dy": 28}]
    for note, member, coordinate, reference, drift in (
            (notes[0], "api-b", 100, ["api-a", "client"], -28),
            (notes[1], "service-b", 164, ["service-a"], -26),
    ):
        assert note["evidence"] == "parallel-branches" and note["nodes"] == [member]
        assert (note["axis"], note["anchor"], note["coordinate_pt"]) == ("y", "middle", coordinate)
        assert note["reference_nodes"] == reference and note["candidate_moves_pt"] == moves
        assert note["deviations"] == [{"node": member, "deviation_pt": drift, "deviation_px": drift * 1.5}]
        assert note["relationships"] == ["provide-a", "provide-b"]
        assert "service-b, then api-b" in note["suggestion"]

    rotation = relationship_alignment_warnings(rotated(model), 1.5)
    assert len(rotation) == 2
    assert all(note["axis"] == "x" and note["anchor"] == "centre" for note in rotation)
    assert rotation[0]["candidate_moves_pt"] == [
        {"id": "service-b", "dx": 26, "dy": 0}, {"id": "api-b", "dx": 28, "dy": 0},
    ]
    model["nodes"].reverse()
    model["spans"].reverse()
    assert relationship_alignment_warnings(model, 1.5) == notes
    nodes = {node["id"]: node for node in model["nodes"]}
    for move in moves:
        nodes[move["id"]]["y"] += move["dy"]
    assert not relationship_alignment_warnings(model, 1.5)
    nodes["service-b"]["y"] -= 10
    note, = relationship_alignment_warnings(model, 1.5)
    assert note["nodes"] == ["service-b"]
    assert note["candidate_moves_pt"] == [{"id": "service-b", "dx": 0, "dy": 10}]


def check_terminal_stagger():
    model = terminal_stagger()
    note, = relationship_alignment_warnings(model, 0.75)
    assert note["evidence"] == "parallel-terminal-branches"
    assert (note["axis"], note["anchor"], note["coordinate_pt"]) == ("y", "bottom", 297)
    assert note["nodes"] == ["service-b"] and note["reference_nodes"] == ["service-a"]
    assert note["relationships"] == ["provide-a", "provide-b"]
    assert note["deviations"] == [{"node": "service-b", "deviation_pt": -59, "deviation_px": -44.25}]
    moves = [{"id": "service-b", "dx": 0, "dy": 59}, {"id": "api-b", "dx": 0, "dy": 57}]
    assert note["candidate_moves_pt"] == moves
    assert "service-b, then api-b" in note["suggestion"]

    rotated_model = rotated(model)
    renamed = {node["id"]: f"node-{i}" for i, node in enumerate(reversed(model["nodes"]))}
    for node in rotated_model["nodes"]:
        node["id"] = renamed[node["id"]]
    for i, span in enumerate(rotated_model["spans"]):
        span.update(id=f"wire-{i}", source=renamed[span["source"]], target=renamed[span["target"]])
    right, = relationship_alignment_warnings(rotated_model, 0.75)
    assert (right["axis"], right["anchor"], right["coordinate_pt"]) == ("x", "right", 297)
    assert right["nodes"] == [renamed["service-b"]] and right["reference_nodes"] == [renamed["service-a"]]
    assert right["relationships"] == ["wire-0", "wire-1"]
    assert right["candidate_moves_pt"] == [
        {"id": renamed[move["id"]], "dx": move["dy"], "dy": 0} for move in moves
    ]

    mirrored = deepcopy(model)
    for node in mirrored["nodes"]:
        node["y"] = -node["y"] - node["height"]
    upper, = relationship_alignment_warnings(mirrored, 0.75)
    assert (upper["axis"], upper["anchor"], upper["coordinate_pt"]) == ("y", "top", -297)
    assert upper["candidate_moves_pt"] == [{**m, "dy": -m["dy"]} for m in moves]
    assert upper["deviations"][0]["deviation_pt"] == 59

    nodes = {node["id"]: node for node in model["nodes"]}
    for move in moves:
        nodes[move["id"]]["y"] += move["dy"]
    assert nodes["service-b"]["y"] + nodes["service-b"]["height"] == 297
    assert not relationship_alignment_warnings(model, 0.75)


def check_terminal_exclusions():
    model = terminal_stagger()
    assert not relationship_alignment_warnings(model, 0.06)
    disconnected = deepcopy(model)
    disconnected["spans"].pop()
    assert not relationship_alignment_warnings(disconnected, 1)
    different_role = deepcopy(model)
    different_role["spans"][1]["head"] = "open"
    assert not relationship_alignment_warnings(different_role, 1)

    for changes in (
            {"service-b": {"y": 196}},  # An unmatched interval.
            {"service-b": {"y": 152}, "api-b": {"y": 44}},  # Comparable interval in a different rank.
            {"service-b": {"pinned": True}},
            {"api-b": {"pin_axes": 2}},
    ):
        changed = deepcopy(model)
        for node in changed["nodes"]:
            node.update(changes.get(node["id"], {}))
        assert not relationship_alignment_warnings(changed, 1)

    collided = deepcopy(model)
    collided["nodes"].append(box("blocks-terminal", 184, 253, width=15, height=18))
    assert not relationship_alignment_warnings(collided, 1)
    nonterminal = deepcopy(model)
    nonterminal["nodes"].append(box("decision", 270, 245, "decision", width=12, height=12))
    nonterminal["spans"].append(link("another-association", "service-b", "decision", line="dashed", head="open"))
    assert not relationship_alignment_warnings(nonterminal, 1)

    ambiguous = deepcopy(model)
    ambiguous["nodes"].extend([box("api-c", 360, 187, "interface", height=56),
                               box("service-c", 360, 300, height=56)])
    ambiguous["spans"].extend([link("provide-c", "service-c", "api-c", line="dashed", head="none"),
                               link("use-c", "client", "api-c", line="dashed", head="open")])
    assert not relationship_alignment_warnings(ambiguous, 1)


def check_exclusions():
    for blocker in (
            box("breaks-ray", -7, 64, "decision", width=14, height=12),
            box("blocks-move", -18, 224, width=8, height=10),
    ):
        model = continuation()
        model["nodes"].append(blocker)
        assert not relationship_alignment_warnings(model, 1)

    model = continuation()
    model["nodes"][-1]["x"] = 65
    assert not relationship_alignment_warnings(model, 1)
    model["nodes"][-1]["x"] = -5
    for properties in ({"parent": "frame"}, {"shape": "gantt-task"}, {"shape": "participant"},
                       {"pinned": True}, {"pin_axes": 1}):
        changed = deepcopy(model)
        if "parent" in properties:
            changed["containers"] = [box("frame", -6, 206, width=85, height=59)]
        changed["nodes"][-1].update(properties)
        assert not relationship_alignment_warnings(changed, 1)
    outward = deepcopy(model)
    for edge in outward["edges"]:
        edge["source"], edge["target"] = edge["target"], edge["source"]
    assert not relationship_alignment_warnings(outward, 1)
    model["nodes"].append(box("sibling", -60, 330, width=65))
    model["edges"].append(link("second-south", "sibling", "centre"))
    assert not relationship_alignment_warnings(model, 1)

    model = parallel()
    model["spans"].pop()
    assert not relationship_alignment_warnings(model, 1)
    model = parallel()
    model["spans"][1].update(source="api-b", target="service-b")
    assert not relationship_alignment_warnings(model, 1)
    model["spans"][1].update(source="service-b", target="api-b", line="guide")
    assert not relationship_alignment_warnings(model, 1)
    model = parallel()
    model["nodes"].append(box("blocks-companion", 184, 162, width=10, height=15))
    assert not relationship_alignment_warnings(model, 1)


if __name__ == "__main__":
    check_continuation()
    check_parallel()
    check_terminal_stagger()
    check_terminal_exclusions()
    check_exclusions()
    print("RXDIAGRAM_ALIGNMENT_WARNINGS_OK")
