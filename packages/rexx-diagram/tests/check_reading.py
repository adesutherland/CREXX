"""Check display-size reading reports and representative failure evidence."""

from copy import deepcopy
import json
from math import asinh, dist, isclose, sqrt
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))

from diagram_curve_geometry import split
from diagram_reading import Route, SVG, assess, read_json, trace_pair, validate_profile


def check_index(report):
    checks = {(item["metric"], item["id"]): item for item in report["checks"]}
    assert len(checks) == len(report["checks"])
    assert sum(report["counts"].values()) == len(checks)
    assert all(check.get("reason") for check in checks.values() if check["status"] == "unmeasured")
    return checks


def trace_geometry():
    def route(name, *points, dashed=False):
        return Route(name, "start", "end", list(zip(points, points[1:])), dashed, "filled")

    path = route("selected", (0, 10), (10, 10), (40, 10))
    transverse = trace_pair(path, route("cross", (10, 0), (10, 20)), 2)
    assert transverse["proper_crossings_pt"] == [(10, 10)]
    assert transverse["shared_runs"] == []
    assert not trace_pair(path, route("touch", (40, 10), (50, 20)), 2)["proper_crossings_pt"]
    coincident = trace_pair(path, route("shared", (20, 10), (40, 10)), 2)
    assert coincident["shared_runs"] == [
        {"from_pt": (20, 10), "to_pt": (40, 10), "segments": [1, 0], "length_px": 40}
    ]
    assert not coincident["proper_crossings_pt"]
    assert trace_pair(path, route("dash", (20, 10), (40, 10), dashed=True), 2)["dash_phase_unmeasured"]
    curve = Route("curve", "start", "end", [((9, 0), (9, 6), (11, 14), (11, 20))], False, "filled")
    crossing = trace_pair(path, curve, 2)
    assert len(crossing["proper_crossings_pt"]) == 1
    assert dist(crossing["proper_crossings_pt"][0], (10, 10)) < 1e-7
    assert not crossing["uncertain_curve_contacts"]


def flowing_geometry():
    def contact(a, b, *, dashed=False):
        return trace_pair(Route("a", "start", "end", a, False, "filled"),
                          Route("b", "start", "end", b, dashed, "filled"), 2)

    # Both curves have x(t)=t. The added cubic has roots .2, .5 and .8.
    parabola = ((0, 0), (1 / 3, 0), (2 / 3, 1 / 3), (1, 1))
    three = tuple((x, y + shift) for (x, y), shift in zip(parabola, (-.08, .14, -.14, .08)))
    pair = contact([parabola], [three])
    assert not pair["uncertain_curve_contacts"] and not pair["shared_runs"]
    points = sorted(pair["proper_crossings_pt"])
    assert len(points) == 3
    assert all(dist(point, (x, x * x)) < 1e-7 for point, x in zip(points, (.2, .5, .8)))

    # The same root at two cubic command joins is one crossing. A route
    # ending at the point has only one incident arm and is not counted.
    halves = split(parabola, .5)
    other_halves = split(three, .5)
    assert len(contact(halves, other_halves)["proper_crossings_pt"]) == 3
    endpoint = contact([halves[0]], [((.5, -1), (.5, 1))])
    assert not endpoint["proper_crossings_pt"] and not endpoint["uncertain_curve_contacts"]

    # y=(x-.5)^2 touches the line and its reflection once. A small offset
    # below the resolvable band preserves uncertainty without adding a crossing.
    upper = ((0, .25), (1 / 3, -1 / 12), (2 / 3, -1 / 12), (1, .25))
    lower = tuple((x, -y) for x, y in upper)
    for peer in [lower, ((0, 0), (1, 0)), tuple((x, y - .01) for x, y in lower)]:
        pair = contact([upper], [peer])
        assert not pair["proper_crossings_pt"] and not pair["shared_runs"]
        assert not pair["uncertain_curve_contacts"]
    for peer in [tuple((x, y - 1e-9) for x, y in lower), ((0, -1e-9), (1, -1e-9))]:
        pair = contact([upper], [peer])
        assert pair["uncertain_curve_contacts"]
        assert not pair["proper_crossings_pt"] and not pair["shared_runs"]

    # Near the native coordinate bound, rounding can hide the tangent gap.
    # The uncertainty must never turn into a set of spurious crossings.
    def far(points):
        return tuple((1e8 + 1e5 * x, 1e8 + 1e5 * y) for x, y in points)

    pair = contact([far(upper)], [far(lower)])
    assert not pair["proper_crossings_pt"] and not pair["shared_runs"]

    # Integral of sqrt(1 + 4t^2) for the full parabola and its last half.
    def integral(t):
        return t * sqrt(1 + 4 * t * t) / 2 + asinh(2 * t) / 4

    for peer, expected, run_count in [(halves, integral(1), 2),
                                      ([halves[1][::-1]], integral(1) - integral(.5), 1),
                                      ([parabola[::-1]], integral(1), 1)]:
        pair = contact([parabola], peer, dashed=True)
        assert not pair["proper_crossings_pt"] and not pair["uncertain_curve_contacts"]
        assert pair["dash_phase_unmeasured"] and len(pair["shared_runs"]) == run_count
        length = sum(run["length_px"] for run in pair["shared_runs"])
        error = sum(run["length_error_px"] for run in pair["shared_runs"])
        assert error <= .002 * run_count and abs(length - 2 * expected) <= error

    partial = contact([split(parabola, .75)[0]], [split(parabola, .25)[1]])
    assert not partial["proper_crossings_pt"] and not partial["uncertain_curve_contacts"]
    assert len(partial["shared_runs"]) == 1
    run = partial["shared_runs"][0]
    assert abs(run["length_px"] - 2 * (integral(.75) - integral(.25))) <= run["length_error_px"]

    collinear = contact([((0, 0), (.1, 0), (.6, 0), (1, 0))], [((.5, 0), (2, 0))])
    assert not collinear["proper_crossings_pt"] and not collinear["uncertain_curve_contacts"]
    assert collinear["shared_runs"][0]["length_px"] == 1

    oversized = tuple((x + 2e9, y) for x, y in parabola)
    pair = contact([oversized], [oversized])
    assert pair["uncertain_curve_contacts"] and not pair["shared_runs"]


def parcel_reading(parcel, profiles):
    profile = read_json(profiles / "reading-parcel.json")
    general = read_json(profiles / "reading-graph.json")
    validate_profile(general)
    assert not general["path"]
    for bad_ratio in ([4, 0], [True, 3], "4:3", [4]):
        try:
            validate_profile({**profile, "preferred_canvas_ratio": bad_ratio})
        except ValueError as error:
            assert "preferred_canvas_ratio" in str(error)
        else:
            raise AssertionError("Invalid ratio accepted")
    original = assess(parcel / "ports.svg", parcel / "ports.json", {**profile, "preferred_canvas_ratio": [4, 3]})
    canvas = original["aesthetics"]["layout"]["composition"]["canvas"]
    assert canvas["preferred_ratio"] == {"width": 4, "height": 3, "actual_minus_target": canvas["aspect_ratio"] - 4 / 3}
    ratio_hint, = [p for p in original["aesthetics"]["review_prompts"] if p["kind"] == "canvas-ratio"]
    assert ratio_hint["slot_height_px"] == canvas["width_px"] * 3 / 4
    assert ratio_hint["fitted_height_px"] == canvas["height_px"]
    index = check_index(original)
    assert original["eligible"]["path"] == profile["path"]
    assert len(original["eligible"]["labels"]) == 12
    assert original["display"]["width_px"] == 920
    assert index["glyph-clipped", "node:checkout"]["status"] == "pass"
    assert index["glyph-extent", "node:checkout"]["value"] > 0
    assert index["arrow-visible", "checkout-intake"]["status"] == "pass"
    assert index["arrow-extent", "checkout-intake"]["value"] > 4
    assert index["path-crossings", "checkout-intake"]["value"] == 0
    assert index["path-crossings", "checkout-intake"]["evidence"]["peer_count"] == 14

    invalid = deepcopy(profile)
    invalid["path"] = ["not-a-parcel-edge"]
    try:
        assess(parcel / "ports.svg", parcel / "ports.json", invalid)
    except ValueError as error:
        assert "Unknown reading path IDs" in str(error)
    else:
        raise AssertionError("Unknown route accepted")

    folded = deepcopy(profile)
    folded["path"] = ["carrier-dispatch"]
    report = assess(parcel / "lanes.svg", parcel / "lanes.json", folded)
    crossing = check_index(report)["path-crossings", "carrier-dispatch"]
    assert crossing["status"] == "fail" and crossing["value"] == 3
    curve = next(pair for pair in crossing["evidence"]["pairs"] if pair["peer"] == "dispatch-ledger")
    assert not curve["uncertain_curve_contacts"] and len(curve["proper_crossings_pt"]) == 1
    x, y = curve["proper_crossings_pt"][0]
    assert isclose(x, 295.2, abs_tol=1e-6) and 315 < y < 316

    # The native font can differ across installed systems. Use a contained
    # partial clip and a white stroke against the known light-colored canvas.
    xml = ET.parse(parcel / "ports.svg")
    root = xml.getroot()
    owner = root.find(f"{SVG}g[@data-id='checkout']")
    label = owner.find(f"{SVG}text")
    x = label.get("x")
    clip = ET.SubElement(root.find(f"{SVG}defs"), SVG + "clipPath", {"id": "test-half-label"})
    ET.SubElement(clip, SVG + "rect", {"x": x, "y": "-10000", "width": "10000", "height": "20000"})
    label.set("clip-path", "url(#test-half-label)")
    root.find(f"{SVG}defs/{SVG}marker[@id='arrow']/{SVG}path").set("fill", "none")
    line = root.find(f"{SVG}path[@data-id='checkout-intake']")
    line.set("stroke", "#FFFFFF")
    profile["path"] = ["checkout-intake"]
    profile["viewport"] = {"width_px": 400, "height_px": 240}
    with TemporaryDirectory() as scratch:
        modified = Path(scratch) / "parcel.svg"
        xml.write(modified, encoding="utf-8")
        changed = assess(modified, parcel / "ports.json", profile)
    assess_changed = check_index(changed)
    clip = assess_changed["glyph-clipped", "node:checkout"]
    assert clip["status"] == "fail"
    assert 0 < clip["evidence"]["clipped_bounds_px"][2] < clip["evidence"]["raw_bounds_px"][2]
    assert assess_changed["glyph-extent", "node:checkout"]["value"] < index["glyph-extent", "node:checkout"]["value"]
    assert assess_changed["stroke-contrast", "checkout-intake"]["status"] == "fail"
    assert assess_changed["stroke-contrast", "checkout-intake"]["evidence"]["weakest"]["ratio"] < 1.2
    assert assess_changed["arrow-visible", "checkout-intake"]["status"] == "fail"
    assert assess_changed["arrow-contrast", "checkout-intake"]["status"] == "unmeasured"
    assert isclose(changed["display"]["height_px"], 240)


def sequence_reading(sequence, profiles):
    profile = read_json(profiles / "reading-cache-miss.json")
    svg, geom = sequence / "sequence.svg", sequence / "sequence.json"
    report = assess(svg, geom, profile)
    index = check_index(report)
    assert report["eligible"]["path"] == profile["path"]
    assert len(report["eligible"]["labels"]) == 14
    assert len(report["eligible"]["arrows"]) == 10
    assert report["nested_activations"] == [
        {"outer": "activation-request", "inner": "activation-assemble", "participant": "api"}
    ]
    assert index["activation-obscures-label", "message:populate"]["status"] == "pass"
    assert index["activation-obscures-label", "message:populate"]["evidence"]["closest_activation"]["gap_px"] > 0
    assert index["arrow-extent", "miss"]["status"] == "pass"
    assert index["arrow-visible", "miss"]["status"] == "pass"
    assert index["path-crossings", "lookup"]["value"] == 0

    # Place an opaque activation above the request label in paint order. It
    # covers the label's glyphs and leaves the intended API nesting in place.
    xml = ET.parse(svg)
    root = xml.getroot()
    bar_id = "activation-lookup"
    bar = root.find(f"{SVG}rect[@data-box-id='{bar_id}']")
    new_box = {"x": 100, "y": 60, "width": 60, "height": 18}
    bar.attrib.update({name: str(value) for name, value in new_box.items()})
    root.remove(bar)
    root.append(bar)
    model = read_json(geom)
    next(box for box in model["anchored_boxes"] if box["id"] == bar_id).update(new_box)
    profile["path"] = ["request"]
    with TemporaryDirectory() as scratch:
        modified, geometry = Path(scratch) / "sequence.svg", Path(scratch) / "sequence.json"
        xml.write(modified, encoding="utf-8")
        geometry.write_text(json.dumps(model), encoding="utf-8")
        changed = assess(modified, geometry, profile)
    check = check_index(changed)["activation-obscures-label", "message:request"]
    assert check["status"] == "fail"
    assert check["evidence"]["obscuring_activations"] == [bar_id]
    assert check["evidence"]["painted_fraction"] < 1
    assert changed["nested_activations"] == report["nested_activations"]


def main():
    if len(sys.argv) != 4:
        raise SystemExit("Usage: check_reading.py PARCEL_DIR UML_DIR PROFILE_DIR")
    parcel, sequence, profiles = map(Path, sys.argv[1:])
    trace_geometry()
    flowing_geometry()
    parcel_reading(parcel, profiles)
    sequence_reading(sequence, profiles)
    print("RXDIAGRAM_READING_OK")


if __name__ == "__main__":
    main()
