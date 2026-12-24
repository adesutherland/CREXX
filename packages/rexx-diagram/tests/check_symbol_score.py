"""Verify native ArchiMate symbols and the scope of intended contacts."""

from copy import deepcopy
import json
from math import atan2, cos, dist, isclose, radians, tan
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))

from diagram_inspector import SVG, collection, rendered_path, span_path
from diagram_reading import Route, route_parts, trace_pair
from diagram_symbols import audit_symbols, validate_relationships


DOT = "@dot-branch-assistant"
TRIANGLE = "@triangle-checkout-lending"
DECAGON_SIDE = 9.5 * tan(radians(18))


def routes_for(spans, svg=None):
    paths = {} if svg is None else {
        group.get("data-span-id"): group.find(SVG + "path")
        for group in svg.findall(SVG + "g") if group.get("data-span-id")
    }
    routes = {}
    for name, mark in spans.items():
        if mark["line"] == "guide":
            continue
        path = span_path(mark)
        if svg is not None:
            path = rendered_path(paths[name], path, name)
        routes[name] = Route(name, mark["source"], mark["target"], route_parts(path),
                             mark["line"] == "dashed", mark["head"])
    return routes


def fixture(folder, view):
    model = json.loads((folder / "diagram.json").read_text(encoding="utf-8"))
    nodes, spans = collection(model, "nodes"), collection(model, "spans")
    svg = ET.parse(folder / "diagram.svg").getroot()
    profile = json.loads((folder / "reading-profile.json").read_text(encoding="utf-8"))
    relationships = profile["archimate_relationships"]
    validate_relationships(relationships)
    expected = ({"branch-assistant", "assistant-checkout", "checkout-lending"} if view == "service-delivery"
                else {"release-circulation", "checkout-lending", "eligibility-checkout", "eligibility-circulation"})
    assert set(relationships) == expected
    audit = audit_symbols(nodes, spans, routes_for(spans, svg), relationships)
    assert all(group["valid"] for group in audit.groups.values()), audit.groups
    assert audit.groups == audit_symbols(nodes, spans, routes_for(spans, svg)).groups
    return nodes, spans, relationships, audit


def fails(nodes, spans, relationships, symbol, reason):
    audit = audit_symbols(nodes, spans, routes_for(spans), relationships)
    group = audit.groups[symbol]
    assert not group["valid"] and any(reason in issue for issue in group["issues"]), group
    return audit


def translate(mark, dx, dy):
    for point in [*mark["points"], mark["source_offset"], mark["target_offset"]]:
        point[0] += dx
        point[1] += dy


def set_points(mark, nodes, first, second):
    mark["points"] = [list(first), list(second)]
    for role, (x, y) in zip(("source", "target"), mark["points"]):
        node = nodes[mark[role]]
        mark[f"{role}_offset"] = [x - node["x"], y - node["y"]]


def stroke_corners(mark):
    first, second = mark["points"]
    scale = mark["stroke_width"] / (2 * dist(first, second))
    dx = (first[1] - second[1]) * scale
    dy = (second[0] - first[0]) * scale
    return [(x + sign * dx, y + sign * dy) for x, y in (first, second) for sign in (-1, 1)]


def check_assignment_versions(nodes, spans, relationships, members):
    parent = "branch-assistant"
    start, end = spans[parent]["points"]
    assert start[0] < end[0] and start[1] == end[1]
    for member in members:
        assert isclose(spans[member]["stroke_width"], DECAGON_SIDE)
        assert isclose(dist(*spans[member]["points"]), 9.5)
    vertices = {(round(x, 8), round(y, 8)) for member in members for x, y in stroke_corners(spans[member])}
    center = (start[0] + 6, start[1])
    ordered = sorted(vertices, key=lambda point: atan2(point[1] - center[1], point[0] - center[0]))
    assert len(vertices) == 10
    for first, second in zip(ordered, ordered[1:] + ordered[:1]):
        assert isclose(dist(first, center), 4.75 / cos(radians(18)), abs_tol=1e-8)
        assert isclose(dist(first, second), DECAGON_SIDE, abs_tol=1e-8)
    assert min(point[0] for point in vertices) - start[0] > 0.5

    legacy = deepcopy(spans)
    for offset, half_length in enumerate((1.5, 2, 2.5, 2, 1.5), -2):
        mark = legacy[f"{DOT}-{offset + 3}"]
        del mark["stroke_width"]
        x, y = start[0] + 3, start[1] + offset
        set_points(mark, nodes, (x - half_length, y), (x + half_length, y))
    old = audit_symbols(nodes, legacy, routes_for(legacy))
    assert all(group["valid"] for group in old.groups.values()), old.groups
    assert old.intended_contact(parent, f"{DOT}-3")
    assert not old.intended_contact(parent, f"{DOT}-2")

    mixed = deepcopy(spans)
    mixed[f"{DOT}-1"] = deepcopy(legacy[f"{DOT}-1"])
    invalid = fails(nodes, mixed, relationships, DOT, "width of one supported construction")
    assert not invalid.intended_contact(parent, f"{DOT}-3")
    assert not invalid.intended_contact(f"{DOT}-2", f"{DOT}-3")
    mixed[f"{DOT}-1"]["stroke_width"] = spans[f"{DOT}-1"]["stroke_width"]
    fails(nodes, mixed, relationships, DOT, "detached or distorted")

    for bad_width in (0, 2.5, str(DECAGON_SIDE), True, float("inf")):
        malformed = deepcopy(spans)
        malformed[f"{DOT}-3"]["stroke_width"] = bad_width
        fails(nodes, malformed, relationships, DOT, "width of one supported construction")


def check_oblique_assignment(nodes, spans, members):
    # Rotate the actual horizontal mark onto a 3-4-5 shaft. Its center stays
    # six points from the vertical outline and its unrotated size is retained.
    parent = "branch-assistant"
    source, target = "branch", "assistant"
    nodes = {name: deepcopy(nodes[name]) for name in (source, target)}
    original = spans[parent]["points"][0]
    oblique = {name: deepcopy(spans[name]) for name in (parent, *members)}
    x, y = original
    nodes[target].update(x=x + 80, y=y - 60 - nodes[target]["height"] / 2)
    set_points(oblique[parent], nodes, original, (x + 80, y - 60))

    def rotate(point):
        across, through = point[1] - y, point[0] - x - 6
        return (x + 6 + 0.8 * through + 0.6 * across,
                y - 4.5 - 0.6 * through + 0.8 * across)

    for member in members:
        mark = oblique[member]
        set_points(mark, nodes, *(rotate(point) for point in mark["points"]))
    audit = audit_symbols(nodes, oblique, routes_for(oblique))
    assert audit.groups[DOT]["valid"], audit.groups[DOT]
    assert all(audit.intended_contact(parent, member) for member in members)
    corners = [point for member in members for point in stroke_corners(oblique[member])]
    assert min(point[0] for point in corners) - x > 0.5
    assert isclose(max(0.8 * (p[0] - x) - 0.6 * (p[1] - y) for p in corners), 12.25)

    short_end = (x + 12.2 * 0.8, y - 12.2 * 0.6)
    nodes[target].update(x=short_end[0], y=short_end[1] - nodes[target]["height"] / 2)
    set_points(oblique[parent], nodes, original, short_end)
    failures = fails(nodes, oblique, None, DOT, "extends past the relationship shaft")
    assert not any(failures.intended_contact(parent, member) for member in members)


def check_service(folder):
    nodes, spans, relationships, audit = fixture(folder, "service-delivery")
    assert set(audit.groups) == {DOT, "@dot-assistant-checkout", TRIANGLE}
    assert audit.groups[DOT]["owner"] == "branch"
    assert audit.groups[TRIANGLE]["owner"] == "lending"
    assert audit.intended_contact("checkout-lending", f"{TRIANGLE}-c")
    assert audit.intended_contact(f"{TRIANGLE}-a", f"{TRIANGLE}-b")
    assert not audit.intended_contact("checkout-lending", f"{TRIANGLE}-a")
    assert not audit.intended_contact("assistant-checkout", f"{DOT}-3")
    for member in audit.groups["@dot-assistant-checkout"]["member_ids"]:
        assert isclose(spans[member]["stroke_width"], DECAGON_SIDE)
    members = audit.groups[DOT]["member_ids"]
    assert all(audit.intended_contact("branch-assistant", member) for member in members)
    check_assignment_versions(nodes, spans, relationships, members)
    check_oblique_assignment(nodes, spans, members)

    # Loss of the entire mark still produces a structural failure.
    altered = {name: mark for name, mark in spans.items() if name not in audit.groups[DOT]["member_ids"]}
    missing = fails(nodes, altered, relationships, DOT, "Missing symbol members")
    assert not missing.groups[DOT]["member_ids"]
    fails(nodes, altered, None, DOT, "Missing symbol members")
    altered = {name: mark for name, mark in spans.items() if name != "checkout-lending"}
    fails(nodes, altered, relationships, TRIANGLE, "shaft is missing")

    altered = deepcopy(spans)
    altered[f"{TRIANGLE}-b"]["line"] = "dashed"
    fails(nodes, altered, relationships, TRIANGLE, "one solid straight unmarked stroke")
    altered = deepcopy(spans)
    altered[f"{DOT}-1"]["line"] = "guide"
    fails(nodes, altered, relationships, DOT, "one solid straight unmarked stroke")
    altered = deepcopy(spans)
    altered["checkout-lending"]["line"] = "solid"
    fails(nodes, altered, relationships, TRIANGLE, "shaft must be dashed")

    altered = deepcopy(spans)
    altered[f"{TRIANGLE}-a"]["source"] = "checkout"
    fails(nodes, altered, relationships, TRIANGLE, "must be a stroke owned by 'lending'")
    altered = deepcopy(spans)
    altered["branch-assistant"]["source"], altered["branch-assistant"]["target"] = "assistant", "branch"
    fails(nodes, altered, relationships, DOT, "endpoint ownership or direction")

    altered = deepcopy(spans)
    for name in audit.groups[DOT]["member_ids"]:
        translate(altered[name], 12, 0)
    detached = fails(nodes, altered, relationships, DOT, "detached or distorted")
    assert not detached.intended_contact("branch-assistant", f"{DOT}-3")
    altered = deepcopy(spans)
    altered[f"{TRIANGLE}-a"]["points"][0][0] -= 3
    altered[f"{TRIANGLE}-a"]["source_offset"][0] -= 3
    fails(nodes, altered, relationships, TRIANGLE, "detached or distorted")
    altered = deepcopy(spans)
    for name in [*audit.groups[TRIANGLE]["member_ids"], "checkout-lending"]:
        translate(altered[name], -3, 0)
    fails(nodes, altered, relationships, TRIANGLE, "does not meet the target boundary")

    altered = deepcopy(spans)
    altered[f"{DOT}-garbage"] = deepcopy(altered[f"{DOT}-3"])
    altered[f"{DOT}-garbage"]["id"] = f"{DOT}-garbage"
    fails(nodes, altered, relationships, DOT, "Unexpected symbol members")
    altered = deepcopy(spans)
    altered["@dot-orphan-3"] = deepcopy(altered[f"{DOT}-3"])
    altered["@dot-orphan-3"]["id"] = "@dot-orphan-3"
    fails(nodes, altered, relationships, "@dot-orphan", "no matching assignment relationship")

    # Reserved names belong to a precise relationship, including when
    # another authored ID looks like the text of a member suffix.
    altered = deepcopy(spans)
    altered["branch-assistant-1"] = altered.pop("assistant-checkout")
    altered["branch-assistant-1"]["id"] = "branch-assistant-1"
    candidate = audit_symbols(nodes, altered, routes_for(altered))
    assert candidate.groups[DOT]["valid"]

    # A third-party shaft shares one of the assignment dot's strokes and
    # crosses all its geometry without gaining any intended contacts.
    routes = routes_for(spans)
    band = routes[f"{DOT}-2"]
    shared = Route("unrelated-shared", "branch", "assistant", band.parts, False, "none")
    start, end = band.parts[0]
    x = (start[0] + end[0]) / 2
    crossing = Route("unrelated-crossing", "branch", "assistant",
                     [((x, start[1] - 10), (x, start[1] + 10))], False, "none")
    assert not audit.intended_contact(band.id, shared.id)
    assert not audit.intended_contact(band.id, crossing.id)
    assert trace_pair(band, shared, 1)["shared_runs"]
    assert trace_pair(band, crossing, 1)["proper_crossings_pt"]


def check_application(folder):
    _, _, relationships, audit = fixture(folder, "application-support")
    assert set(audit.groups) == {TRIANGLE, "@triangle-release-circulation"}
    assert relationships["eligibility-circulation"]["kind"] == "serving"
    diagonal = audit.groups[TRIANGLE]
    assert all(anchor > base for anchor, base in zip(diagonal["anchor_pt"], diagonal["shaft_contact_pt"]))
    assert not audit.intended_contact("eligibility-circulation", "@triangle-release-circulation-c")


if __name__ == "__main__":
    service, application = map(Path, sys.argv[1:])
    check_service(service)
    check_application(application)
    print("RXDIAGRAM_SYMBOL_SCORE_OK")
