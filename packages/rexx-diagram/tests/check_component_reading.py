"""Check hollow UML triangle junctions against actual ink at documentation width."""

import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))

from business_gallery import draw
from diagram_reading import SVG, assess, read_json


def check_index(report):
    return {(check["metric"], check["id"]): check for check in report["checks"]}


def stroke(svg, id_):
    return svg.find(f"{SVG}g[@data-span-id='{id_}']/{SVG}path")


def check_class_generalization(tool, source, folder):
    draw(tool, source, folder)
    svg_path, model_path = folder / "diagram.svg", folder / "diagram.json"
    profile = read_json(folder / "reading-profile.json")
    profile["viewport"] = {"width_px": 640, "height_px": 4096}
    shaft = "student-member"
    baseline = check_index(assess(svg_path, model_path, profile))
    assert baseline["symbol-structure", shaft]["status"] == "pass"
    assert ("symbol-structure", "takes-loan") not in baseline
    assert ("symbol-structure", "identifies-copy") not in baseline
    for suffix in ("", "/tip-left", "/tip-base", "/tip-right"):
        check = baseline["stroke-contrast", shaft + suffix]
        assert check["status"] == "pass" and check["value"] > 6, check

    model = read_json(model_path)
    svg = ET.parse(svg_path).getroot()
    faint = shaft + "/tip-right"
    stroke(svg, faint).set("stroke", model["theme"]["canvas"])
    # Unrelated ink at the very same join must still count as backing ink.
    x, y = next(span["points"][-1] for span in model["spans"] if span["id"] == shaft)
    base = svg.find(f"{SVG}g[@data-span-id='{shaft}/tip-base']")
    svg.insert(list(svg).index(base), ET.Element(SVG + "line", {
        "x1": str(x - 6), "y1": str(y), "x2": str(x + 6), "y2": str(y),
        "stroke": stroke(svg, shaft).get("stroke"), "stroke-width": "4",
    }))
    changed_svg = folder / "changed.svg"
    ET.ElementTree(svg).write(changed_svg, encoding="utf-8")

    report = assess(changed_svg, model_path, {**profile, "path": [shaft]})
    checks = check_index(report)
    assert checks["symbol-structure", shaft]["status"] == "pass"
    for id_ in (faint, shaft):
        check = checks["stroke-contrast", id_]
        assert check["status"] == "fail" and check["value"] == 1, check
    collision = checks["stroke-contrast", shaft]
    left, top, _, _ = model["bounds"]
    scale = report["display"]["scale"]
    px, py = collision["evidence"]["weakest"]["point_px"]
    assert abs(px / scale + left - x) <= 2 and abs(py / scale + top - y) <= 2, collision


def main(tool, source, class_source):
    with TemporaryDirectory() as scratch:
        folder = Path(scratch)
        native = folder / "native"
        draw(tool, source, native)
        profile = read_json(native / "reading-profile.json")
        profile["viewport"] = {"width_px": 640, "height_px": 4096}
        model = read_json(native / "diagram.json")
        svg = ET.parse(native / "diagram.svg").getroot()

        baseline = check_index(assess(native / "diagram.svg", native / "diagram.json", profile))
        parents = ("serve-kubernetes-api", "serve-etcd-api", "serve-cri")
        for shaft in parents:
            assert baseline["symbol-structure", shaft]["status"] == "pass", shaft
            for suffix in ("", "/tip-left", "/tip-base", "/tip-right"):
                contrast = baseline["stroke-contrast", shaft + suffix]
                assert contrast["status"] == "pass" and contrast["value"] > 6, contrast

        hidden = "serve-kubernetes-api/tip-left"
        stroke(svg, hidden).set("display", "none")
        faded = "serve-etcd-api/tip-base"
        stroke(svg, faded).set("stroke", model["theme"]["canvas"])

        spans = {span["id"]: span for span in model["spans"]}
        detached = "serve-cri/tip-right"
        fragment = spans[detached]
        for point in (*fragment["points"], fragment["source_offset"], fragment["target_offset"]):
            point[1] += 8
        (x1, y1), (x2, y2) = fragment["points"]
        stroke(svg, detached).set("d", f"M{x1} {y1} L{x2} {y2}")

        # Put unrelated ink behind the shaft at its own base join. A blind
        # exclusion by point or radius would miss this genuine collision.
        x, y = spans[parents[0]]["points"][-1]
        triangle = svg.find(f"{SVG}g[@data-span-id='{hidden}']")
        svg.insert(list(svg).index(triangle), ET.Element(SVG + "line", {
            "x1": str(x - 6), "y1": str(y), "x2": str(x + 6), "y2": str(y),
            "stroke": stroke(svg, parents[0]).get("stroke"), "stroke-width": "4",
        }))
        changed_svg, changed_geometry = folder / "changed.svg", folder / "changed.json"
        ET.ElementTree(svg).write(changed_svg, encoding="utf-8")
        changed_geometry.write_text(json.dumps(model), encoding="utf-8")

        report = assess(changed_svg, changed_geometry, profile)
        checks = check_index(report)
        assert checks["stroke-visible", hidden]["status"] == "fail"
        faint = checks["stroke-contrast", faded]
        assert faint["status"] == "fail" and faint["value"] == 1, faint
        structure = checks["symbol-structure", "serve-cri"]
        assert structure["status"] == "fail" and structure["value"] == 1, structure
        assert detached in structure["evidence"]["issues"][0], structure

        collision = checks["stroke-contrast", parents[0]]
        assert collision["status"] == "fail" and collision["value"] == 1, collision
        left, top, _, _ = model["bounds"]
        scale = report["display"]["scale"]
        px, py = collision["evidence"]["weakest"]["point_px"]
        assert abs(px / scale + left - x) <= 6 and abs(py / scale + top - y) <= 2, collision

        selected = check_index(assess(changed_svg, changed_geometry, {**profile, "path": [parents[0]]}))
        assert selected["stroke-visible", hidden]["status"] == "fail"
        assert ("symbol-structure", "serve-cri") not in selected

        check_class_generalization(tool, class_source, folder / "class")

    print("RXDIAGRAM_COMPONENT_READING_OK")


if __name__ == "__main__":
    main(*map(Path, sys.argv[1:]))
