"""Check usable arrival hints, their geometric limits and their stability."""

from copy import deepcopy
from math import atan2, degrees, hypot, isclose
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))
from diagram_arrival_aesthetics import arrival_review


def box(id_, x, y, width, height, shape="rectangle"):
    return {"id": id_, "x": x, "y": y, "width": width, "height": height, "shape": shape}


def route(id_, source, target, start, end, *, usage=False):
    return {"id": id_, "source": source, "target": target, "points": [start, end],
            "head": "open" if usage else "none", "line": "dashed" if usage else "solid",
            "label": "«use» Check stock" if usage else ""}


def fixture(source_x=270, source_y=180):
    return {"nodes": [box("buyer", source_x - 50, source_y, 100, 40, "uml-component"),
                      box("catalogue", 0, 0, 140, 40, "uml-interface")],
            "spans": [route("check-stock", "buyer", "catalogue", [source_x, source_y], [70, 40], usage=True)]}


def measurable_saving():
    centred = fixture()
    before = deepcopy(centred)
    candidate, = arrival_review(centred, 0.8)
    assert centred == before
    assert (candidate["kind"], candidate["relationship"], candidate["target"]) == (
        "interface-arrival", "check-stock", "catalogue")
    assert (candidate["side"], candidate["candidate_side"]) == ("south", "south@70")
    assert (candidate["current_fraction"], candidate["candidate_fraction"]) == (0.5, 0.7)
    assert candidate["candidate_point_pt"] == [98, 40] and candidate["current_point_pt"] == [70, 40]
    assert candidate["source_point_pt"] == [270, 180]
    assert isclose(candidate["current_length_pt"], hypot(200, 140))
    assert isclose(candidate["candidate_length_pt"], hypot(172, 140))
    assert isclose(candidate["savings_css_px"], (hypot(200, 140) - hypot(172, 140)) * 0.8)
    assert isclose(candidate["current_approach_angle_deg"], degrees(atan2(200, 140)))
    assert isclose(candidate["candidate_approach_angle_deg"], degrees(atan2(172, 140)))
    assert not arrival_review(centred, 0.1)

    centred["spans"][0]["points"][-1] = [98, 40]
    assert not arrival_review(centred, 0.8)
    assert arrival_review(fixture(-130), 0.8)[0]["candidate_side"] == "south@30"
    assert arrival_review(fixture(86.6, 80), 2)[0]["candidate_side"] == "south@62"

    # Long, shallow arrivals can gain several visible pixels with a small change in angle.
    shallow, = arrival_review(fixture(400, 90), 0.8)
    assert 0 < shallow["current_approach_angle_deg"] - shallow["candidate_approach_angle_deg"] < 2
    assert shallow["savings_css_px"] > 20 and shallow["candidate_side"] == "south@70"


def protected_arrivals():
    fanned = fixture()
    fanned["nodes"].append(box("warehouse", -270, 180, 100, 40, "uml-component"))
    fanned["spans"].append(route("availability", "warehouse", "catalogue", [-220, 180], [56, 40], usage=True))
    assert not arrival_review(fanned, 1)

    realized = fixture()
    # The shaft stops away from the side. The visible tip is the self-owned common vertex.
    realized["nodes"].append(box("service", -70, 130, 100, 40, "uml-component"))
    realized["spans"] += [route("provide", "service", "catalogue", [-20, 130], [64, 53]),
                          route("provide/tip-left", "catalogue", "catalogue", [64, 40], [58, 53]),
                          route("provide/tip-base", "catalogue", "catalogue", [58, 53], [70, 53]),
                          route("provide/tip-right", "catalogue", "catalogue", [70, 53], [64, 40])]
    assert not arrival_review(realized, 1)

    ineligible = fixture()
    ineligible["spans"][0]["label"] = "«access» Check stock"
    assert not arrival_review(ineligible, 1)
    ineligible = fixture()
    ineligible["spans"][0].update({"style": "elbow", "axis": "vertical",
                                   "path": [["M", 270, 180], ["L", 270, 40], ["L", 70, 40]],
                                   "points": [[270, 180], [270, 40], [70, 40]]})
    assert not arrival_review(ineligible, 1)


def obstruction_checks():
    obstructed = fixture()
    obstructed["nodes"].append(box("note", 181, 108, 7, 4))
    assert not arrival_review(obstructed, 1)

    wrong_side = fixture(270, -60)
    wrong_side["nodes"][0]["y"] = -100
    assert not arrival_review(wrong_side, 1)

    crossing = fixture()
    crossing["nodes"] += [box("upper", 183, 103, 6, 4), box("lower", 183, 115, 6, 4)]
    assert arrival_review(crossing, 1)
    peer = route("another-transfer", "upper", "lower", [186, 107], [186, 115])
    crossing["spans"].append(peer)
    assert not arrival_review(crossing, 1)
    peer.update({"style": "curved", "axis": "vertical", "path": [["M", 186, 107],
                 ["C", 182, 109, 190, 113, 186, 115]]})
    assert not arrival_review(crossing, 1)

    shared = fixture()
    shared["spans"].append(route("return", "catalogue", "buyer", [98, 40], [270, 180]))
    assert not arrival_review(shared, 1)


if __name__ == "__main__":
    measurable_saving()
    protected_arrivals()
    obstruction_checks()
    print("Interface arrival hints, geometry protection and no-churn checks passed")
