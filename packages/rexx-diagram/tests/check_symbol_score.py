"""Verify native ArchiMate symbols and the scope of intended contacts."""

from copy import deepcopy
import json
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))

from diagram_inspector import SVG, collection, rendered_path, span_path
from diagram_reading import Route, route_parts, trace_pair
from diagram_symbols import audit_symbols, validate_relationships


DOT = "@dot-branch-assistant"
TRIANGLE = "@triangle-checkout-lending"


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


def check_service(folder):
    nodes, spans, relationships, audit = fixture(folder, "service-delivery")
    assert set(audit.groups) == {DOT, "@dot-assistant-checkout", TRIANGLE}
    assert audit.groups[DOT]["owner"] == "branch"
    assert audit.groups[TRIANGLE]["owner"] == "lending"
    assert audit.intended_contact("branch-assistant", f"{DOT}-3")
    assert audit.intended_contact("checkout-lending", f"{TRIANGLE}-c")
    assert audit.intended_contact(f"{TRIANGLE}-a", f"{TRIANGLE}-b")
    assert not audit.intended_contact("branch-assistant", f"{DOT}-2")
    assert not audit.intended_contact("checkout-lending", f"{TRIANGLE}-a")
    assert not audit.intended_contact("assistant-checkout", f"{DOT}-3")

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

    # A third-party shaft shares the assignment dot's center band and
    # crosses all its geometry without gaining any intended contacts.
    routes = routes_for(spans)
    band = routes[f"{DOT}-3"]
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
