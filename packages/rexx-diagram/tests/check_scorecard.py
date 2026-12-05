"""Check Service profile semantics against the four public diagram exports."""

import argparse
from copy import deepcopy
import json
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET

from check_connectors import parse_svg_path
from check_geometry import SVG_NS, equal_number, require

EXAMPLES = Path(__file__).resolve().parents[1] / "examples"
sys.path.insert(0, str(EXAMPLES))
from diagram_scorecard import score_diagram
from service_scorecard import generate


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def rule(report, name):
    return next(item for item in report["rules"] if item["id"] == name)


def check_cases(reports):
    # The two pairs use different port designs. Compare the spacing and the theme independently.
    expectations = {"Compact": (0, 2, 16.404313), "Adaptive": (2, 2, 16.404313),
                    "Daylight": (3, 3, 11.893811), "Midnight": (3, 3, 8.811648)}
    require(set(reports) == set(expectations), "all four rendered cases")
    for name, (trace, palette, minimum) in expectations.items():
        case = reports[name]
        for tag, passed, missing, total in (("required", 3, 0, 3), ("composition", 2, 0, 2),
                                           ("traceability", trace, 0, 3), ("palette", palette, 0, 3)):
            require(case["groups"][tag] == {"passed": passed, "unmeasured": missing,
                    "failed": total - passed - missing, "total": total}, f"{name} {tag} coverage")
        complexity = case["complexity"]
        require([complexity[k] for k in ("nodes", "edges", "containers", "max_fan_out", "max_nesting_depth")]
                == [6, 6, 1, 2, 1], f"{name} graph counts")
        contrast = rule(case, "label-contrast")
        equal_number(contrast["value"], minimum, f"{name} weakest rendered node-label contrast")
        ratio = next(v["contrast"] for v in contrast["evidence"]["readings"] if v["node_id"] == "db")
        equal_number(ratio, minimum, f"{name} actual Database contrast")
        themed = name in ("Daylight", "Midnight")
        equal_number(rule(case, "separate-arrivals")["value"], 24 if themed else 0, f"{name} arrival separation")
        if themed:
            # Cache's visible vertical run is x=495 from y=-108 to -60. Worker's is x=507
            # from -84 to 24. The east frame stroke is at x=480 and starts at y=-104.
            for key, gap, interval in (("track-clearance", 10.5, [-84, -60]),
                                       ("frame-clearance", 13.75, [-104, -60])):
                item = rule(case, key)
                equal_number(item["value"], gap, f"{name} {key} stroke gap")
                witness = item["evidence"]["limiting_run"]
                require(witness["interval"] == interval, f"{name} {key} visible interval after corner cutback")
                equal_number(witness["projected_length"], interval[1] - interval[0], f"{name} {key} run")
            frame = rule(case, "frame-clearance")["evidence"]["limiting_run"]
            require((frame["edge_id"], frame["frame_id"], frame["side"]) == ("cache-db", "service", "east"),
                    f"{name} measured the named enclosing frame")
            track = rule(case, "track-clearance")["evidence"]
            require(track["limiting_run"]["command_indices"] == [3, 3] and frame["command_index"] == 3,
                    f"{name} retained the original line command indices across rounded corners")
            require({(r["edge_ids"][0], r["command_indices"][0]) for r in track["local_bend_clearances"]} ==
                    {(edge, bend) for edge in ("cache-db", "worker-db") for bend in (2, 4)},
                    f"{name} measured both rendered bends on both incoming connectors")
    for name, track, frame in (("Compact", 2.5, -0.25), ("Adaptive", 4.5, 1.75)):
        equal_number(rule(reports[name], "track-clearance")["value"], track, f"{name} track gap")
        equal_number(rule(reports[name], "frame-clearance")["value"], frame, f"{name} frame gap")


def check_closeup(path):
    panels = ET.parse(path).findall(f".//{SVG_NS}g[@data-theme]")
    require([panel.attrib["data-theme"] for panel in panels] == ["daylight", "midnight"], "both theme overlays")
    for panel in panels:
        for name, bounds in (("track-clearance", (495.75, -84, 10.5, 24)),
                             ("frame-clearance", (480.5, -104, 13.75, 44))):
            group = panel.find(f"{SVG_NS}g[@data-rule='{name}']")
            rect = group.find(f"{SVG_NS}rect[@data-part='parallel-run']")
            require(tuple(float(rect.attrib[k]) for k in ("x", "y", "width", "height")) == bounds,
                    f"{name} highlights only the qualifying run between the stroke faces")
            x, y, width, height = bounds
            arrow = group.find(f"{SVG_NS}path[@data-part='stroke-gap']")
            require(parse_svg_path(arrow, name) == [("M", x, y + height / 2), ("L", x + width, y + height / 2)],
                    f"{name} dimension touches the two measured strokes")


def check_changes(profile, compare, authoring, scratch):
    adaptive = compare / "spacing-db-adaptive.svg"
    changed = deepcopy(profile)
    rule(changed, "track-clearance")["threshold"] = 5
    case = score_diagram(changed, adaptive, adaptive.with_suffix(".json"))
    require(case["groups"]["traceability"]["passed"] == 1 and rule(case, "track-clearance")["status"] == "fail",
            "a stricter author threshold must change the score")
    equal_number(rule(case, "track-clearance")["value"], 4.5, "changing policy preserves the measured gap")

    # Position can accidentally remain correct even after the required pin is removed.
    geometry = read(adaptive.with_suffix(".json"))
    api = next(node for node in geometry["nodes"] if node["id"] == "api")
    api["pinned"] = False
    api.pop("pin", None)
    no_pin = scratch / "unpinned.json"
    no_pin.write_text(json.dumps(geometry), encoding="utf-8")
    pin = rule(score_diagram(profile, adaptive, no_pin), "api-pin")
    require(pin["status"] == "fail" and pin["value"] == 0, "a coincident unpinned position fails the required pin")

    # Make one label the same colour as its body while preserving the graph and theme metadata.
    daylight = authoring / "service-daylight.svg"
    for length, expected in ((25, 22.5), (500, None)):
        changed = deepcopy(profile)
        rule(changed, "track-clearance")["args"][-1] = length
        track = rule(score_diagram(changed, daylight, daylight.with_suffix(".json")), "track-clearance")
        require(track["value"] == expected, "raising the minimum length excludes the shorter vertical run")
        if expected is None:
            require(track["status"] == "unmeasured" and track["evidence"]["local_bend_clearances"],
                    "isolated bend proximity cannot substitute for a qualifying parallel run")
    inspector = [sys.executable, str(EXAMPLES / "diagram_inspector.py"), str(daylight),
                 str(daylight.with_suffix(".json")), "db", "--frame"]
    output = subprocess.run([*inspector, "cache-db", "service"], capture_output=True, text=True, check=True)
    require(any(run["ink_gap"] == 13.75 for run in json.loads(output.stdout)["frame_clearances"]),
            "public inspector can locate the named frame beyond its normal proximity radius")
    rejected = subprocess.run([*inspector, "worker-audit", "service"], capture_output=True, text=True)
    require(rejected.returncode != 0 and "worker-audit" in rejected.stderr and not rejected.stdout,
            "public inspector diagnoses an edge outside the chosen target")

    svg = ET.parse(daylight)
    group = svg.getroot().find(f"{SVG_NS}g[@data-id='db']")
    group.find(SVG_NS + "text").set("fill", group.find(f"{SVG_NS}path[@data-part='outline']").get("fill"))
    degraded = scratch / "faint.svg"
    svg.write(degraded, encoding="utf-8")
    case = score_diagram(profile, degraded, daylight.with_suffix(".json"))
    contrast = rule(case, "label-contrast")
    require(contrast["value"] == 1 and contrast["status"] == "fail" and
            contrast["evidence"]["limiting_node_id"] == "db", "diagnose the actual low-contrast Database label")

    invalid = deepcopy(profile)
    invalid["rules"].append(deepcopy(invalid["rules"][0]))
    try:
        score_diagram(invalid, adaptive, adaptive.with_suffix(".json"))
    except ValueError:
        pass
    else:
        raise AssertionError("duplicate rule IDs accepted")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("compare", "authoring", "scorecard"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    profile_file = args.scorecard / "service-profile.json"
    comparison = read(args.scorecard / "service-scorecard.json")
    require(comparison["profile"] == "service-v1" and comparison["pairs"] ==
            [["Compact", "Adaptive"], ["Daylight", "Midnight"]], "matched comparisons")
    check_cases(comparison["cases"])
    check_closeup(args.scorecard / "database-rounded-clearance.svg")
    with TemporaryDirectory() as directory:
        scratch = Path(directory)
        check_changes(read(profile_file), args.compare, args.authoring, scratch)
        shutil.copyfile(profile_file, scratch / profile_file.name)
        generate(args.compare, args.authoring, scratch)
        for name in ("service-scorecard.json", "service-scorecard.svg", "database-rounded-clearance.svg"):
            require((scratch / name).read_bytes() == (args.scorecard / name).read_bytes(),
                    f"deterministic {name} on identical inputs")
        strict = read(profile_file)
        rule(strict, "track-clearance")["args"][-1] = 500
        (scratch / profile_file.name).write_text(json.dumps(strict), encoding="utf-8")
        generate(args.compare, args.authoring, scratch)
        detail = ET.parse(scratch / "database-rounded-clearance.svg")
        require(not detail.findall(f".//{SVG_NS}g[@data-rule='track-clearance']") and
                len(detail.findall(f".//{SVG_NS}g[@data-rule='frame-clearance']")) == 2 and
                "No measurable parallel run" in "".join(detail.getroot().itertext()),
                "the close-up explains an unmeasured rule and draws only available witnesses")
    print("RXDIAGRAM_SCORECARD_OK")


if __name__ == "__main__":
    main()
