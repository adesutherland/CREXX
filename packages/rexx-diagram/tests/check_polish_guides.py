"""Verify reviewer-declared guides and their assessment output."""

from contextlib import redirect_stderr, redirect_stdout
from copy import deepcopy
from io import StringIO
import json
from math import isclose
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from unittest.mock import patch
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))

import diagram_reading
from diagram_layout_aesthetics import layout_aesthetics, polish_guide_review, resolve_polish_guides
from diagram_tool import main


def box(id_, x, y, width, height, **attributes):
    return {"id": id_, "label": id_, "x": x, "y": y, "width": width, "height": height, **attributes}


def geometry():
    return {"version": 1, "units": "pt", "orientation": "x-right-y-down",
            "bounds": [-220, -120, 600, 400], "edges": [], "nodes": [
                box("reference", -80, -40, 100, 40),
                box("left", -170, 20, 76, 30),
                box("right", 3, 95, 52, 20),
            ]}


def specification(**changes):
    return {"guides": [{"id": "reading-column", "anchor": "centre", "reference": "reference",
                        "members": ["left", "right"], **changes}]}


def measures(model, spec, scale=0.75):
    return polish_guide_review(resolve_polish_guides(model, spec), scale)


def check_measurements():
    model = geometry()
    assert not layout_aesthetics(model, 0.75)["alignment"]["guides"]
    expected = {
        "centre": ("x", -30, -102, 59), "left": ("x", -80, -90, 83), "right": ("x", 20, -114, 35),
        "middle": ("y", -20, 55, 125), "top": ("y", -40, 60, 135), "bottom": ("y", 0, 50, 115),
    }
    for anchor, (axis, coordinate, left, right) in expected.items():
        report = measures(model, specification(anchor=anchor))
        constrained = polish_guide_review(resolve_polish_guides(model, specification(anchor=anchor)), 0.75,
                                         position_constraint="Positions follow the source data.")
        measured, = constrained["guides"]
        assert measured["status"] == "misaligned" and measured["candidate_moves_pt"] == []
        assert measured["members"] == report["guides"][0]["members"]
        assert report["tolerance_pt"] == 0.002 and report["tolerance_px"] == 0.0015
        guide, = report["guides"]
        assert (guide["axis"], guide["coordinate_pt"], guide["parent"]) == (axis, coordinate, None)
        assert guide["status"] == "misaligned"
        assert guide["maximum_deviation_pt"] == max(abs(left), abs(right))
        assert guide["maximum_deviation_px"] == guide["maximum_deviation_pt"] * 0.75
        assert guide["members"] == [
            {"id": id_, "coordinate_pt": coordinate + delta, "deviation_pt": delta, "deviation_px": delta * 0.75}
            for id_, delta in (("left", left), ("right", right))
        ]
        assert guide["candidate_moves_pt"] == [
            {"id": id_, "dx": -delta if axis == "x" else 0, "dy": -delta if axis == "y" else 0}
            for id_, delta in (("left", left), ("right", right))
        ]

    model["nodes"][1]["x"] = -68.001
    model["nodes"][2]["x"] = -56
    guide, = measures(model, specification())["guides"]
    assert guide["status"] == "aligned" and guide["candidate_moves_pt"] == []
    assert isclose(guide["maximum_deviation_pt"], 0.001)

    for node in model["nodes"]:
        node["parent"] = "frame"
    model["containers"] = [box("frame", -210, -110, 500, 300)]
    guide, = measures(model, specification(members=["right"]))["guides"]
    assert guide["parent"] == "frame" and [m["id"] for m in guide["members"]] == ["right"]


def rejects(operation, expected):
    try:
        operation()
    except ValueError as error:
        assert expected in str(error), (expected, str(error))
    else:
        raise AssertionError(f"Expected error mentioning {expected!r}")


def check_rejections():
    model = geometry()
    model["containers"] = [box("frame", -210, -110, 500, 300)]
    model["nodes"].extend([box("child", 0, 0, 10, 10, parent="frame"),
                           box("marker", 0, 0, 10, 10, shape="decision")])
    valid = specification()
    invalid = (
        (None, "object"), ({"guides": []}, "at least one guide"),
        ({"guide": valid["guides"]}, "missing guides"), ({"guides": {}}, "array"),
        ({"guides": valid["guides"] * 2}, "duplicate ID"), (specification(id=""), "Guide ID"),
        (specification(anchor="center"), "anchor"), (specification(anchor=[]), "anchor"),
        (specification(members=[]), "distinct members"), (specification(members="left"), "array"),
        (specification(members=["left", "left"]), "distinct members"),
        (specification(members=["reference"]), "separate reference"), (specification(members=[1]), "member ID"),
        (specification(reference="frame"), "node box"), (specification(members=["Right"]), "node box"),
        (specification(members=["marker"]), "Notation marker"), (specification(members=["child"]), "parent"),
        (specification(memberz=["left"]), "unsupported fields"),
    )
    for spec, diagnostic in invalid:
        rejects(lambda: measures(model, spec), diagnostic)

    for key, value, diagnostic in (
            ("shape", [], "shape"), ("shape", "", "shape"), ("parent", "", "ancestry"),
            ("parent", {"id": "frame"}, "parent"), ("parent", "missing", "ancestry"),
            ("x", "1", "numbers"), ("x", float("nan"), "finite"), ("y", float("inf"), "finite"),
            ("width", 0, "positive size"), ("width", True, "numbers"),
    ):
        malformed = deepcopy(model)
        malformed["nodes"][0][key] = value
        rejects(lambda: measures(malformed, valid), diagnostic)
    for scale in (0, -1, float("inf"), float("nan")):
        rejects(lambda: measures(model, valid, scale), "display scale")
    rejects(lambda: measures(model, valid, 1e308), "finite anchor deviation")


def check_assess(folder):
    model = geometry()
    svg = folder / "diagram.svg"
    geometry_path = folder / "diagram.json"
    guides_path = folder / "guides.json"
    profile_path = folder / "profile.json"
    model["nodes"][0].update(
        shape="box", drawing={"outline": [["M", 0, 0], ["L", 1, 0], ["L", 1, 1], ["L", 0, 1], ["Z"]]},
    )
    root = ET.Element(diagram_reading.SVG + "svg", viewBox=" ".join(map(str, model["bounds"])))
    for node in model["nodes"]:
        group = ET.SubElement(root, diagram_reading.SVG + "g", {"data-id": node["id"]})
        if node["id"] == "reference":
            group.set("data-shape", "box")
            ET.SubElement(group, diagram_reading.SVG + "path",
                          {"data-part": "outline", "d": "M -80 -40 L 20 -40 L 20 0 L -80 0 Z"})
        else:
            ET.SubElement(group, diagram_reading.SVG + "rect",
                          {key: str(node[key]) for key in ("x", "y", "width", "height")})
        ET.SubElement(group, diagram_reading.SVG + "text").text = node["label"]
    ET.ElementTree(root).write(svg, encoding="utf-8")
    geometry_path.write_text(json.dumps(model), encoding="utf-8")
    guides_path.write_text(json.dumps(specification()), encoding="utf-8")
    profile_path.write_text(json.dumps({
        "version": 1, "id": "proof", "notation": "graph", "task": "Read the boxes", "path": [],
        "viewport": {"width_px": 320, "height_px": 300},
        "thresholds": {"min_glyph_height_px": 4, "min_arrow_extent_px": 4, "min_text_contrast": 3,
                       "min_graphic_contrast": 3, "max_crossings": 0, "max_shared_stroke_px": 0},
    }), encoding="utf-8")

    def invoke(*args):
        out, errors = StringIO(), StringIO()
        with redirect_stdout(out), redirect_stderr(errors):
            status = main(list(map(str, args)))
        if status:
            assert not out.getvalue()
            return {"error": json.loads(errors.getvalue())["error"]}
        assert not errors.getvalue()
        return json.loads(out.getvalue())

    def browser(drawing, profile):
        # The height limit wins at width 640. Use the display scale in the guide report.
        assert profile["viewport"] == {"width_px": 640, "height_px": 300}
        return {"scale": 0.75, "width_px": 450, "height_px": 300, "sampling_per_px": 4, "browser": "fixture",
                "labels": {label["id"]: {"visible": True, "clipped": False, "extent_px": 5, "contrast": 4}
                           for label in drawing.labels}, "routes": {}, "groups": {}}

    args = ("assess", profile_path, svg, geometry_path, "--width", 640)
    with patch.object(diagram_reading, "measure", side_effect=browser) as measure:
        baseline = invoke(*args)
        assert "polish_guides" not in baseline["aesthetics"]
        assert "polish_guides" not in invoke(*args, "--hints")
        full = invoke(*args, "--guides", guides_path)
        report = full["aesthetics"].pop("polish_guides")
        assert full == baseline and full["counts"]["pass"] == 12
        assert report["guides"][0]["maximum_deviation_px"] == 76.5
        assert invoke(*args, "--guides", guides_path, "--hints")["polish_guides"] == report
        assert invoke(*args, "--guides", guides_path, "--aesthetics")["aesthetics"]["polish_guides"] == report
        assert measure.call_count == 5
        guides_path.write_text('{"guides": [], "guides": []}', encoding="utf-8")
        assert "duplicate field" in invoke(*args, "--guides", guides_path)["error"]
        guides_path.write_text(json.dumps(specification(members=["mismatch"])), encoding="utf-8")
        assert "mismatch" in invoke(*args, "--guides", guides_path)["error"]
        guides_path.write_text(json.dumps(specification()), encoding="utf-8")
        model["nodes"][0]["x"] = -81
        geometry_path.write_text(json.dumps(model), encoding="utf-8")
        assert "outline differs from geometry coordinates" in invoke(*args, "--guides", guides_path)["error"]
        geometry_path.write_text(json.dumps({**model, "orientation": "x-right-y-up"}), encoding="utf-8")
        assert "x-right-y-down" in invoke(*args, "--guides", guides_path)["error"]
        assert measure.call_count == 5

    discovery = invoke("discover")
    assert "--guides FILE" in discovery["commands"]["assess"]
    assert discovery["polish_guides_example"]["guides"]


if __name__ == "__main__":
    check_measurements()
    check_rejections()
    with TemporaryDirectory() as scratch:
        check_assess(Path(scratch))
    print("RXDIAGRAM_POLISH_GUIDES_OK")
