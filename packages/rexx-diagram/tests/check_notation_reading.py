"""Exercise reporting, symbol and timing ink through native draw and browser assessment."""

import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))

from business_gallery import draw
from diagram_reading import SVG, assess, read_json


def check_result(folder, svg, model, *, width=None):
    ET.ElementTree(svg).write(folder / "test.svg", encoding="utf-8")
    (folder / "test.json").write_text(json.dumps(model), encoding="utf-8")
    profile = read_json(folder / "reading-profile.json")
    if width is not None:
        profile["viewport"]["width_px"] = width
    report = assess(folder / "test.svg", folder / "test.json", profile)
    return {(c["metric"], c["id"]): c for c in report["checks"]}


def check_org(folder, svg, model):
    role = next(n for n in model["nodes"] if n["id"] == "collections")
    bar = next(e for e in model["edges"] if e["id"] == "access-line")["points"][1][1]
    # The common stem is still visible, but the independent middle drop is hidden.
    ET.SubElement(svg, SVG + "rect", {
        "x": str(role["x"] + role["width"] / 2 - 2), "y": str(bar),
        "width": "4", "height": str(role["y"] - bar + 1), "fill": "#FFFFFF",
    })
    checks = check_result(folder, svg, model)
    family = checks["group-members-visible", "reporting:director"]
    assert family["status"] == "fail" and family["evidence"]["invisible_members"] == ["collections-line"], family
    assert checks["reporting-bar-split", "director"]["value"] == 0
    assert checks["reporting-central-jog", "collections-line"]["value"] == 0
    common = checks["path-shared-stroke", "access-line"]
    assert common["status"] == "pass" and any(p["intended_reporting_runs"] for p in common["evidence"]["pairs"])


def check_archimate(folder, svg, model):
    symbol = "@triangle-checkout-lending"
    for suffix in "abc":
        svg.find(f"{SVG}g[@data-span-id='{symbol}-{suffix}']/{SVG}path").set("stroke", "#FFFFFF")
    # Move the haloed caption back to the original position on the diagonal.
    mark = next(m for m in model["spans"] if m["id"] == "eligibility-circulation")
    (x1, y1), (x2, y2) = mark["points"]
    x, y = (x1 + x2) / 2, (y1 + y2) / 2 - 18
    mark["label_position"] = [x, y]
    svg.find(f"{SVG}g[@data-span-id='eligibility-circulation']/{SVG}text").attrib.update(x=str(x), y=str(y))
    checks = check_result(folder, svg, model)
    assert checks["symbol-structure", symbol]["status"] == "pass"
    contrast = checks["symbol-ink-contrast", symbol]
    assert contrast["status"] == "fail" and contrast["value"] == 1, contrast
    contact = checks["caption-on-shaft", "span:eligibility-circulation"]
    assert contact["status"] == "fail" and contact["evidence"]["route_contacts"][0]["route"] == mark["id"]


def check_documentation_width(tool, source, folder):
    draw(tool, source, folder, "service-delivery")
    profile = folder / "reading-profile.json"
    original = profile.read_bytes()
    svg, geometry = folder / "diagram.svg", folder / "diagram.json"
    for width, expected in ((640, "pass"), (320, "fail")):
        report = json.loads(subprocess.check_output([tool, "assess", profile, svg, geometry,
                                                     "--width", str(width)], timeout=70))
        assert abs(report["display"]["width_px"] - width) < 1e-6
        checks = {(c["metric"], c["id"]): c for c in report["checks"]}
        for symbol in ("@dot-branch-assistant", "@dot-assistant-checkout"):
            size = checks["symbol-ink-extent", symbol]
            assert size["status"] == expected and size["threshold"] == 4, size
            assert checks["symbol-structure", symbol]["status"] == "pass"
    assert profile.read_bytes() == original

    tree = ET.parse(svg)
    tree.find(f"{SVG}g[@data-span-id='@dot-branch-assistant-3']/{SVG}path").set("stroke-width", "1.5")
    tree.write(folder / "mismatched.svg", encoding="utf-8")
    try:
        assess(folder / "mismatched.svg", geometry, read_json(profile))
    except ValueError as error:
        assert "stroke width" in str(error), error
    else:
        raise AssertionError("Accepted a dot with different SVG and native stroke widths")


def check_timing(tool, source, folder):
    draw(tool, source, folder, None)
    svg = ET.parse(folder / "diagram.svg").getroot()
    model = read_json(folder / "diagram.json")
    checks = check_result(folder, svg, model, width=640)
    vertical_marks = [check for (metric, id_), check in checks.items()
                      if metric == "stroke-contrast" and id_.startswith(("uml-step-", "uml-tick-"))]
    assert len(vertical_marks) == 10
    for check in vertical_marks:
        assert check["status"] == "pass" and check["evidence"]["below_contrast_limit"] == 0, check

    # A faint step remains a contrast failure even when its joints are valid.
    step = svg.find(f"{SVG}g[@data-span-id='uml-step-dispatch']/{SVG}path")
    step.set("stroke", "#E0E0E0")

    # An unrelated stroke shares the axis owner and crosses a tick halfway down.
    # Place it behind the tick to test contrast against intervening ink.
    tick = next(span for span in model["spans"] if span["id"] == "uml-tick-8")
    (x, top), (_, bottom) = tick["points"]
    y = (top + bottom) / 2
    owner = next(node for node in model["nodes"] if node["id"] == tick["source"])
    points = [[x - 10, y], [x + 10, y]]
    id_ = "unrelated-crossing"
    model["spans"].append({
        "id": id_, "source": owner["id"], "target": owner["id"],
        "source_offset": [points[0][0] - owner["x"], y - owner["y"]],
        "target_offset": [points[1][0] - owner["x"], y - owner["y"]],
        "points": points, "label": "", "line": "solid", "head": "none",
    })
    crossing = ET.Element(SVG + "g", {"data-span-id": id_})
    ET.SubElement(crossing, SVG + "path", {
        "d": f"M{x - 10} {y} L{x + 10} {y}",
        "fill": "none", "stroke": "#38556E", "stroke-width": "1.5",
    })
    before = svg.find(f"{SVG}g[@data-span-id='uml-tick-8']")
    svg.insert(list(svg).index(before), crossing)

    checks = check_result(folder, svg, model, width=640)
    for id_ in ("uml-step-dispatch", "uml-tick-8"):
        check = checks["stroke-contrast", id_]
        assert check["status"] == "fail" and check["evidence"]["below_contrast_limit"] > 0, check
    assert checks["stroke-contrast", "uml-tick-10"]["status"] == "pass"


def main(tool, examples):
    with TemporaryDirectory() as directory:
        for name, view, check in (("org-chart", None, check_org),
                                  ("archimate-library", "application-support", check_archimate)):
            folder = Path(directory) / name
            draw(tool, examples / f"{name}.diagram", folder, view)
            check(folder, ET.parse(folder / "diagram.svg").getroot(), read_json(folder / "diagram.json"))
        check_documentation_width(tool, examples / "archimate-library.diagram", Path(directory) / "documentation")
        check_timing(tool, examples.parent / "uml" / "timing.uml", Path(directory) / "timing")
    print("RXDIAGRAM_NOTATION_READING_OK")


if __name__ == "__main__":
    main(*map(Path, sys.argv[1:]))
