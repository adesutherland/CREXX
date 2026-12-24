"""Exercise the layout observations with independently specified box geometry."""

from copy import deepcopy
from math import isclose
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))
from diagram_layout_aesthetics import layout_aesthetics


def box(id_, x, y, width=100, height=40, shape="rectangle", parent=None):
    return {"id": id_, "shape": shape, "parent": parent, "x": x, "y": y, "width": width, "height": height}


def geometry(nodes, *, bounds=(-20, -20, 760, 540), containers=()):
    return {"nodes": nodes, "bounds": list(bounds), "containers": list(containers)}


def alignment_checks():
    # The native overview's left column, including its wider displaced box.
    original = geometry([box("etcd", 0, 0, 178, 56), box("controller-manager", 20, 71, 242, 56),
                         box("kubectl", 0, 274, 178, 56), box("runtime", 0, 429, 194, 56)])
    scale = 640 / original["bounds"][2]
    result = layout_aesthetics(original, scale)
    left = next(guide for guide in result["alignment"]["guides"] if guide["anchor"] == "left"
                and guide["status"] == "near")
    manager = next(witness for witness in left["witnesses"] if witness["node"] == "controller-manager")
    assert left["reference_nodes"] == ["etcd", "kubectl", "runtime"]
    assert manager["coordinate_pt"] == manager["deviation_pt"] == left["spread_pt"] == 20
    assert isclose(manager["deviation_px"], 20 * scale)
    moves = [note for note in result["recommendations"] if note["kind"] == "alignment"]
    assert [(note["anchor"], note["nodes"]) for note in moves] == [("left", ["controller-manager"])]
    assert moves[0]["deviations"] == [{"node": "controller-manager", "deviation_pt": 20,
                                       "deviation_px": manager["deviation_px"]}]

    assert moves[0]["candidate_moves_pt"] == [{"id": "controller-manager", "dx": -20, "dy": 0}]

    gap = next(note for note in result["recommendations"] if note["kind"] == "gap")
    assert gap["equal_gap_pt"] == 87 and gap["candidate_moves_pt"] == [
        {"id": "controller-manager", "dx": 0, "dy": 72}, {"id": "kubectl", "dx": 0, "dy": 12}]
    proposed = deepcopy(original)
    proposed["nodes"][1]["x"] = 0
    result = layout_aesthetics(proposed, scale)
    guides = result["alignment"]["guides"]
    assert any(guide["anchor"] == "left" and guide["status"] == "aligned" and guide["nodes"] ==
               ["etcd", "controller-manager", "kubectl", "runtime"] for guide in guides)
    assert not any(note["kind"] == "alignment" for note in result["recommendations"])
    proposed["nodes"].reverse()
    assert layout_aesthetics(proposed, scale) == result

    chain = geometry([box(str(i), x, 90 * i, 200) for i, x in enumerate((0, 12, 24, 36))])
    guides = layout_aesthetics(chain, 1)["alignment"]["guides"]
    assert {guide["anchor"] for guide in guides} == {"left", "centre", "right"}
    assert all(guide["status"] == "near" and guide["spread_pt"] == 24 for guide in guides)
    assert all(guide["nodes"] == ["0", "1", "2"] for guide in guides)


def size_and_gap_checks():
    row = [box("a", 0, 0), box("b", 110, 0, 150), box("c", 280, 0, 80, shape="interface")]
    column = [box("p", 480, 75), box("q", 480, 135), box("r", 480, 195)]
    frame = box("other-parent", 280, 100, 150, 200)
    other = box("d", 280, 160, 124, 56, parent="other-parent")
    result = layout_aesthetics(geometry(row + column + [other], containers=[frame]), 2)
    row_guides = [guide for guide in result["alignment"]["guides"] if guide["nodes"] == ["a", "b", "c"]]
    assert {guide["anchor"] for guide in row_guides} == {"top", "middle", "bottom"}
    assert all(guide["status"] == "aligned" for guide in row_guides)
    assert not any("d" in guide["nodes"] for guide in result["alignment"]["guides"])
    runs = result["gaps"]["runs"]
    assert len(runs) == 2
    row_run = next(run for run in runs if run["direction"] == "row")
    assert row_run["nodes"] == ["a", "b", "c"] and row_run["noticeable_variation"]
    assert [(gap["from"], gap["to"], gap["gap_pt"], gap["gap_px"]) for gap in row_run["gaps"]] == [
        ("a", "b", 10, 20), ("b", "c", 20, 40)]
    assert isclose(row_run["range_fraction_of_median"], 2 / 3)
    column_run = next(run for run in runs if run["direction"] == "column")
    assert column_run["nodes"] == ["p", "q", "r"] and not column_run["noticeable_variation"]

    root_rectangles = next(group for group in result["box_sizes"]["groups"]
                           if group["shape"] == "rectangle" and group["parent"] is None)
    assert root_rectangles["nodes"] == ["a", "b", "p", "q", "r"]
    assert root_rectangles["width"]["outliers"] == [{"node": "b", "deviation_pt": 50, "deviation_fraction": 0.5}]
    assert root_rectangles["width"]["range_fraction_of_median"] == 0.5
    assert root_rectangles["height"]["range_fraction_of_median"] == 0
    assert root_rectangles["aspect_ratios"]["b"] == 150 / 40
    assert all(group["status"] == "unmeasured" for group in result["box_sizes"]["groups"]
               if group is not root_rectangles)
    size_note = next(note for note in result["recommendations"] if note["kind"] == "box-size")
    assert size_note["median_pt"] == 100 and size_note["deviations"] == root_rectangles["width"]["outliers"]
    gap_note = next(note for note in result["recommendations"] if note["kind"] == "gap")
    assert gap_note["median_pt"] == 15 and gap_note["gaps"] == row_run["gaps"]

    assert gap_note["equal_gap_pt"] == 15 and gap_note["candidate_moves_pt"] == [{"id": "b", "dx": 5, "dy": 0}]

    # A decision between actions interrupts spacing evidence even when it shares their centre.
    decision = box("choice", 520, 118, 20, 14, shape="decision")
    interrupted = layout_aesthetics(geometry(column + [decision]), 1)
    assert interrupted["excluded"] == [{"id": "choice", "reason": "Notation marker"}]
    assert interrupted["gaps"]["status"] == "unmeasured"
    assert any(guide["nodes"] == ["p", "q", "r"] for guide in interrupted["alignment"]["guides"])


def composition_checks():
    # Two overlapping bounding boxes occupy a single 60 × 20 rectangle.
    input_geometry = geometry([box("a", 10, 20, 40, 20), box("b", 30, 20, 40, 20)], bounds=(0, 0, 100, 100))
    result = layout_aesthetics(input_geometry, 0.5)
    composition = result["composition"]
    assert result["alignment"]["status"] == "unmeasured"
    assert composition["canvas"] == {"bounds_pt": [0, 0, 100, 100], "width_px": 50, "height_px": 50,
                                     "aspect_ratio": 1}
    assert composition["box_bounds"] == {"bounds_pt": [10, 20, 60, 20], "aspect_ratio": 3}
    assert composition["box_coverage_fraction_of_canvas"] == 0.12
    assert composition["box_coverage_fraction_of_box_bounds"] == 1
    assert composition["balance"]["centroid_pt"] == [40, 30]
    assert all(isclose(offset, expected) for offset, expected in
               zip(composition["balance"]["offset_fraction_of_canvas"], (-0.1, -0.2)))

    result = layout_aesthetics(geometry([box("only", 10, 20)]), 1)
    for section in ("alignment", "box_sizes", "gaps"):
        assert result[section]["status"] == "unmeasured" and result[section]["reason"]
    assert result["composition"]["balance"]["status"] == "unmeasured"
    assert not result["recommendations"]
    empty = layout_aesthetics(geometry([box("start", 10, 20, shape="initial")]), 1)
    assert empty["composition"]["status"] == "unmeasured" and empty["composition"]["reason"]
    assert empty["composition"]["canvas"]["aspect_ratio"] == 760 / 540


if __name__ == "__main__":
    alignment_checks()
    size_and_gap_checks()
    composition_checks()
    print("Native box alignment, size, spacing and composition observations passed")
