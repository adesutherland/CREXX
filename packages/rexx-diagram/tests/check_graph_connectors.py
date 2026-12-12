"""Independent graph corridor, trunk and facing-port detour regressions.

The analytic fixtures use the ordinary SVG/JSON reader and assessment. Browser
paint is supplied separately so these checks isolate geometry; the companion
source-consumer check exercises real shared-ink contrast in Chrome.
"""

from copy import deepcopy
import json
from math import isclose
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from unittest.mock import patch
import xml.etree.ElementTree as ET


sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))
import diagram_reading


def node(id_, x, centre_y, width=40, height=20):
    return {"id": id_, "label": id_, "x": x, "y": centre_y - height / 2,
            "width": width, "height": height, "parent": None,
            "ports": {"west": [x, centre_y], "east": [x + width, centre_y]}}


def edge(id_, source, target, points, **attributes):
    return {"id": id_, "source": source, "source_port": "east", "target": target,
            "target_port": "west", "head": "filled", "points": [list(p) for p in points],
            "path": [["M" if i == 0 else "L", *p] for i, p in enumerate(points)], **attributes}


def geometry(nodes, edges, **attributes):
    return {"version": 1, "units": "pt", "orientation": "x-right-y-down",
            "bounds": [0, 0, 640, 400], "connector_style": "square", "connector_spacing": "adaptive",
            "nodes": nodes, "containers": [], "edges": edges, **attributes}


def profile(notation="graph", scale=1):
    return {"version": 1, "id": "connector-contract", "notation": notation,
            "task": "Trace each directed relationship to its receiver.", "path": [],
            "viewport": {"width_px": int(640 * scale), "height_px": int(400 * scale)},
            "thresholds": {"min_glyph_height_px": 4, "min_arrow_extent_px": 4,
                           "min_text_contrast": 3, "min_graphic_contrast": 3,
                           "max_crossings": 0, "max_shared_stroke_px": 0}}


def write_drawing(folder, model):
    root = ET.Element(diagram_reading.SVG + "svg", viewBox=" ".join(map(str, model["bounds"])))
    ET.SubElement(root, diagram_reading.SVG + "rect", {
        "data-part": "canvas", "x": "0", "y": "0", "width": "640", "height": "400", "fill": "#FFFFFF"})
    definitions = ET.SubElement(root, diagram_reading.SVG + "defs")
    marker = ET.SubElement(definitions, diagram_reading.SVG + "marker", {"id": "arrow"})
    ET.SubElement(marker, diagram_reading.SVG + "path", {"d": "M 0 0 L 8 4 L 0 8 Z", "fill": "#223344"})
    for owner in [*model.get("containers", []), *model["nodes"]]:
        group = ET.SubElement(root, diagram_reading.SVG + "g", {"data-id": owner["id"]})
        ET.SubElement(group, diagram_reading.SVG + "rect", {
            **{key: str(owner[key]) for key in ("x", "y", "width", "height")},
            "fill": "#FFFFFF", "stroke": "#223344", "stroke-width": "1"})
        ET.SubElement(group, diagram_reading.SVG + "text", {
            "x": str(owner["x"] + 3), "y": str(owner["y"] + 14), "font-size": "12", "fill": "#112233"}).text = owner["label"]
    for route in model["edges"]:
        attributes = {"data-id": route["id"], "fill": "none", "stroke": "#223344", "stroke-width": "2",
                      "d": " ".join(" ".join(map(str, command)) for command in route["path"])}
        if route.get("head", "filled") != "none":
            attributes["marker-end"] = "url(#arrow)"
        for key in ("routing_group", "routing_kind", "reporting_group"):
            if key in route:
                attributes["data-" + key.replace("_", "-")] = route[key]
        ET.SubElement(root, diagram_reading.SVG + "path", attributes)
    svg, native = folder / "diagram.svg", folder / "diagram.json"
    ET.ElementTree(root).write(svg, encoding="utf-8")
    native.write_text(json.dumps(model), encoding="utf-8")
    return svg, native


def assessment(model, notation="graph", scale=1):
    config = profile(notation, scale)

    def paint(drawing, _profile):
        ink = {"visible": True, "clipped": False, "extent_px": 8, "contrast": 8}
        return {"scale": scale, "width_px": 640 * scale, "height_px": 400 * scale,
                "sampling_per_px": 4, "browser": "analytic-geometry-fixture",
                "labels": {label["id"]: dict(ink) for label in drawing.labels},
                "routes": {id_: {"stroke": dict(ink), "arrow": dict(ink)} for id_ in drawing.path},
                "groups": {id_: {**ink, "invisible_members": []} for id_ in drawing.ink_groups}}

    with TemporaryDirectory(prefix="diagram-connector-geometry-") as temporary:
        svg, native = write_drawing(Path(temporary), model)
        with patch.object(diagram_reading, "measure", side_effect=paint):
            return diagram_reading.assess(svg, native, config)


def checks(report, metric):
    return {check["id"]: check for check in report["checks"] if check["metric"] == metric}


def tracks(coordinates=(120, 124, 128)):
    nodes, edges = [], []
    for index, x in enumerate(coordinates):
        y = 80 + index * 20
        source, target, id_ = f"source-{index}", f"target-{index}", f"lane-{index}"
        nodes.extend([node(source, 20, y), node(target, 400, y + 160)])
        edges.append(edge(id_, source, target, [(60, y), (x, y), (x, y + 160), (400, y + 160)]))
    return geometry(nodes, edges)


def check_grouping():
    crowded = assessment(tracks())
    review = crowded["graph_connector_review"]
    assert review["status"] == "assessed" and review["scope"]
    group, = [g for g in review["groups"] if set(g["edge_ids"]) == {"lane-0", "lane-1", "lane-2"}]
    assert group["location"]["axis"] == "vertical"
    assert group["clear_gaps_px"] == [2, 2] and group["min_clear_gap_px"] == 2
    assert group["gap_spread_px"] == 0 and group["sustained_length_px"] >= 120
    assert {tuple(t["edge_ids"]) for t in group["tracks"]} == {("lane-0",), ("lane-1",), ("lane-2",)}
    assert {t["track_pt"] for t in group["tracks"]} == {120, 124, 128}
    assert group["issues"] and group["suggested_alternative"] and group["applicability"]
    assert checks(crowded, "connector-corridor")[group["id"]]["status"] == "fail"
    hints = diagram_reading.reading_hints(crowded)
    assert hints["graph_connector_review"] == review
    finding, = [f for f in hints["reading_findings"] if f["id"] == group["id"] and f["metric"] == "connector-corridor"]
    assert set(finding["evidence"]["edge_ids"]) == {"lane-0", "lane-1", "lane-2"}

    # The same number of independent routes is quiet when their ink has room.
    separated = assessment(tracks((120, 132, 144)))
    assert not separated["graph_connector_review"]["groups"]
    assert not checks(separated, "connector-corridor")

    uneven = assessment(tracks((120, 124, 134)))
    group, = [g for g in uneven["graph_connector_review"]["groups"] if len(g["edge_ids"]) == 3]
    assert group["clear_gaps_px"] == [2, 8] and group["gap_spread_px"] == 6
    assert checks(uneven, "connector-spacing-unevenness")[group["id"]]["status"] == "fail"
    half = assessment(tracks(), scale=0.5)
    half_group, = [g for g in half["graph_connector_review"]["groups"] if len(g["edge_ids"]) == 3]
    assert half_group["min_clear_gap_px"] == 1
    assert isclose(half_group["sustained_length_px"], group_length(review, {"lane-0", "lane-1", "lane-2"}) / 2)


def group_length(review, members):
    group, = [g for g in review["groups"] if set(g["edge_ids"]) == members]
    return group["sustained_length_px"]


def check_short_contacts():
    model = geometry([node("source-a", 20, 80), node("source-b", 20, 100),
                      node("target-a", 400, 124), node("target-b", 400, 104)], [
        edge("a", "source-a", "target-a", [(60, 80), (120, 80), (120, 124), (400, 124)]),
        edge("b", "source-b", "target-b", [(60, 100), (124, 100), (124, 104), (400, 104)]),
    ])
    assert not assessment(model)["graph_connector_review"]["groups"], "A 4px overlap is not a sustained corridor"
    joint = geometry([node("hub", 20, 200), node("up", 400, 100), node("down", 400, 300)], [
        edge("up", "hub", "up", [(60, 200), (64, 200), (64, 100), (400, 100)]),
        edge("down", "hub", "down", [(60, 200), (64, 200), (64, 300), (400, 300)]),
    ])
    assert not assessment(joint)["graph_connector_review"]["groups"], "A tiny shared port joint is not a crowded departure"


def trunk():
    members = ("upper", "middle", "lower")
    nodes = [node("hub", 20, 200), *(node(id_, 400, y) for id_, y in zip(members, (100, 200, 300)))]
    edges = []
    for id_, y in zip(members, (100, 200, 300)):
        points = [(60, 200), (220, 200)]
        if y != 200:
            points.append((220, y))
        points.append((400, y))
        edges.append(edge(id_, "hub", id_, points, routing_group="broadcast", routing_kind="trunk"))
    return geometry(nodes, edges, routing_groups=[{
        "id": "broadcast", "kind": "trunk", "edges": list(members),
        "stem": [[60, 200], [220, 200]], "bus": [[220, 100], [220, 300]],
    }])


def check_directed_trunks():
    model = trunk()
    report = assessment(model)
    verified, = report["graph_connector_review"]["shared_trunks"]
    assert verified["id"] == "broadcast" and verified["verified"] and not verified["issues"]
    assert set(verified["edge_ids"]) == {"upper", "middle", "lower"}
    assert verified["shared_prefix_length_px"] == 160 and verified["shared_segments_pt"]
    assert checks(report, "shared-trunk-structure")["broadcast"]["status"] == "pass"
    assert all(check["status"] == "pass" and check["value"] == 0
               for check in checks(report, "path-shared-stroke").values())

    undeclared = deepcopy(model)
    del undeclared["routing_groups"]
    for route in undeclared["edges"]:
        del route["routing_group"], route["routing_kind"]
    assert any(c["status"] == "fail" for c in checks(assessment(undeclared), "path-shared-stroke").values()), (
        "Coincident independent routes do not acquire intent from geometry alone")

    unrelated = deepcopy(model)
    unrelated["nodes"].extend([node("other-source", 80, 200), node("other-target", 280, 200)])
    unrelated["edges"].append(edge("other", "other-source", "other-target", [(120, 200), (280, 200)]))
    shared = checks(assessment(unrelated), "path-shared-stroke")
    assert shared["other"]["status"] == "fail" and shared["other"]["value"] > 0
    assert shared["upper"]["status"] == "fail", "Verified members still retain unrelated shared-ink findings"

    conflicting = deepcopy(model)
    conflicting["routing_groups"].append({**deepcopy(conflicting["routing_groups"][0]), "id": "other-group"})
    conflict_report = assessment(conflicting)
    assert all(not group["verified"] for group in conflict_report["graph_connector_review"]["shared_trunks"])
    assert any(c["status"] == "fail" for c in checks(conflict_report, "path-shared-stroke").values()), (
        "Conflicting declarations cannot selectively acquire a shared-ink exemption")

    # Changing an endpoint owner or direction must invalidate the same group tag.
    for corruption in ("source", "reversed", "loop"):
        invalid = deepcopy(model)
        route = invalid["edges"][0]
        if corruption == "source":
            invalid["nodes"].append(node("other-hub", 20, 200))
            route["source"] = "other-hub"
        elif corruption == "reversed":
            route["source"], route["target"] = route["target"], route["source"]
            route["source_port"], route["target_port"] = "west", "east"
            points = list(reversed(route["points"]))
            route["points"] = points
            route["path"] = [["M" if i == 0 else "L", *p] for i, p in enumerate(points)]
        else:
            points = [(60, 200), (220, 200), (220, 80), (250, 80), (250, 100), (400, 100)]
            route["points"] = [list(p) for p in points]
            route["path"] = [["M" if i == 0 else "L", *p] for i, p in enumerate(points)]
        changed = assessment(invalid)
        group, = changed["graph_connector_review"]["shared_trunks"]
        assert not group["verified"] and group["issues"], corruption
        assert checks(changed, "shared-trunk-structure")["broadcast"]["status"] == "fail", corruption
        assert any(c["status"] == "fail" for c in checks(changed, "path-shared-stroke").values()), corruption


def check_doglegs():
    # A pin on each top-left corner can still leave centre ports misaligned.
    def horizontal(step, **attributes):
        return geometry([node("a", 20, 100, height=40), node("b", 400, 100 + step, height=40)],
                        [edge("ab", "a", "b", [(60, 100), (230, 100), (230, 100 + step),
                                                (400, 100 + step)], **attributes)])

    for style, curve in [
        ("square", None),
        ("rounded", [["L", 226, 100], ["C", 228, 100, 230, 102, 230, 104],
                     ["C", 230, 106, 232, 108, 234, 108]]),
        ("flowing", [["L", 222, 100], ["C", 229, 100, 231, 108, 238, 108]]),
    ]:
        model = horizontal(8)
        model["connector_style"] = style
        if curve:
            model["edges"][0]["path"][1:-1] = curve
        hints = diagram_reading.reading_hints(assessment(model))
        finding, = hints["graph_connector_review"]["doglegs"]
        assert finding in hints["review_prompts"] and finding["kind"] == "connector-dogleg"
        assert hints["review_prompt_count"] == len(hints["review_prompts"])
        assert finding["style"] == style and finding["curved_ink"] == bool(curve)
        assert finding["axis"] == "y" and finding["trial_centres_pt"] == [100, 108]
        assert finding["offset_px"] == 8 and finding["status"] == "compare"
    stacked = geometry([node("a", 40, 40, 104), node("b", 40, 200, 128)],
                       [edge("ab", "a", "b", [(92, 50), (92, 120), (104, 120), (104, 190)],
                             source_port="south", target_port="north")])
    finding, = assessment(stacked, scale=0.5)["graph_connector_review"]["doglegs"]
    assert finding["axis"] == "x" and finding["offset_pt"] == 12 and finding["offset_px"] == 6
    assert not assessment(stacked, scale=0.125)["graph_connector_review"]["doglegs"]
    assert not assessment(horizontal(11))["graph_connector_review"]["doglegs"]
    off_centre = horizontal(8)
    off_centre["nodes"][0]["y"] -= 5
    assert not assessment(off_centre)["graph_connector_review"]["doglegs"]
    blocked = horizontal(8)
    blocked["nodes"].append(node("c", 100, 108, height=4))
    one, = assessment(blocked)["graph_connector_review"]["doglegs"]
    assert one["trial_centres_pt"] == [100]
    blocked["nodes"].append(node("d", 320, 100, height=4))
    assert not assessment(blocked)["graph_connector_review"]["doglegs"]
    crossing = horizontal(8)
    crossing["nodes"].extend([node("c", 180, 40), node("d", 180, 220)])
    crossing["edges"].append(edge("cd", "c", "d", [(200, 50), (200, 210)],
                                  source_port="south", target_port="north"))
    assert not assessment(crossing)["graph_connector_review"]["doglegs"]
    reverse = horizontal(8)
    reverse["edges"] = [edge("ba", "b", "a", [(400, 108), (230, 108), (230, 100), (60, 100)],
                             source_port="west", target_port="east")]
    back, = assessment(reverse)["graph_connector_review"]["doglegs"]
    assert back["nodes"] == ["b", "a"] and back["trial_centres_pt"] == [108, 100]
    assert not assessment(tracks())["graph_connector_review"]["doglegs"]
    assert not assessment(trunk())["graph_connector_review"]["doglegs"]


def check_detours_and_scope():
    simple = geometry([node("from", 20, 160), node("to", 400, 160)], [
        edge("handoff", "from", "to", [(60, 160), (100, 160), (100, 100), (360, 100), (360, 160), (400, 160)]),
    ])
    report = assessment(simple)
    detour, = report["graph_connector_review"]["detours"]
    assert detour["id"] == "handoff" and detour["saving_px"] == 120
    assert checks(report, "connector-detour")["handoff"]["status"] == "fail"
    blocked = deepcopy(simple)
    blocked["nodes"].append(node("obstruction", 210, 160, width=40, height=40))
    assert not checks(assessment(blocked), "connector-detour"), "A blocked direct alternative is not an avoidable detour"
    straight = deepcopy(simple)
    straight["edges"] = [edge("handoff", "from", "to", [(60, 160), (400, 160)])]
    assert not checks(assessment(straight), "connector-detour")

    # The vertically stacked Accounting case starts with only east/west ports.
    stacked = geometry([node("from", 20, 100), node("to", 20, 280)], [
        edge("accounting", "from", "to", [(60, 100), (200, 100), (200, 280), (60, 280)], target_port="east"),
    ])
    assert all(set(owner["ports"]) == {"east", "west"} for owner in stacked["nodes"])
    alternative, = assessment(stacked)["graph_connector_review"]["detours"]
    assert alternative["id"] == "accounting" and alternative["saving_px"] == 300
    assert alternative["rebind"] == {"source_port": "review-south", "target_port": "review-north"}
    assert alternative["port_additions"] == [
        {"owner": "from", "id": "review-south", "side": "south", "fraction": 0.5},
        {"owner": "to", "id": "review-north", "side": "north", "fraction": 0.5},
    ], "The suggestion includes source declarations a graph author can actually replay"
    blocked_stack = deepcopy(stacked)
    blocked_stack["nodes"].append(node("obstruction", 25, 190, width=30, height=30))
    assert not checks(assessment(blocked_stack), "connector-detour"), "A blocked stack gap suppresses the facing-port proposal"

    nested = deepcopy(stacked)
    nested["containers"] = [
        {"id": "outer", "label": "Outer", "x": 5, "y": 5, "width": 620, "height": 380, "parent": None},
        {"id": "inner", "label": "Inner", "x": 10, "y": 50, "width": 300, "height": 300, "parent": "outer"},
    ]
    for owner in nested["nodes"]:
        owner["parent"] = "inner"
    nested_alternative, = assessment(nested)["graph_connector_review"]["detours"]
    assert nested_alternative["rebind"] == alternative["rebind"], "Common ancestor interiors permit the clear stacked corridor"
    boundary = deepcopy(nested)
    boundary["containers"].append({"id": "source-frame", "label": "Source frame", "x": 10, "y": 60,
                                   "width": 80, "height": 90, "parent": "inner"})
    boundary["nodes"][0]["parent"] = "source-frame"
    assert not checks(assessment(boundary), "connector-detour"), "A candidate cannot silently change a frame boundary crossing"
    for notation in ("object", "activity", "communication", "gantt"):
        scoped = assessment(tracks(), notation=notation)
        assert "graph_connector_review" not in scoped, notation
        assert "graph_connector_review" not in diagram_reading.reading_hints(scoped), notation
        assert not checks(scoped, "connector-corridor") and not checks(scoped, "connector-detour"), notation


if __name__ == "__main__":
    check_grouping()
    check_short_contacts()
    check_directed_trunks()
    check_doglegs()
    check_detours_and_scope()
    print("RXDIAGRAM_GRAPH_CONNECTORS_OK")
