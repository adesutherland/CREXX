"""Preserve reporting-line findings and the scope of shared-stroke exceptions."""

from pathlib import Path
import sys
from types import SimpleNamespace


sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))

from diagram_curve_geometry import Primitive, path_contacts
from diagram_reporting import reporting_review


def role(centre, top):
    return {"shape": "org-role", "x": centre - 20, "y": top, "width": 40, "height": 40}


def route(points, head="none", dashed=False):
    return SimpleNamespace(parts=list(zip(points, points[1:])), head=head, dashed=dashed)


def primary(report, manager, explicit=True):
    edge = {"source": report, "target": manager, "source_port": "manager", "target_port": "reports"}
    if explicit:
        edge["reporting_group"] = manager
    return edge


def contacts(routes, first, second):
    a, b = ([Primitive(index, part) for index, part in enumerate(routes[id_].parts)]
            for id_ in (first, second))
    crossings, runs, uncertain = path_contacts(a, b)
    assert not uncertain
    return crossings, runs


def assess(nodes, edges, routes):
    checks, groups = reporting_review(nodes, edges, routes, 0.5)
    return {(check["metric"], check["id"]): check for check in checks}, groups


def original_library():
    nodes = {"director": role(348, 0), "access": role(83.5, 92),
             "collections": role(335, 92), "programmes": role(599.5, 92)}
    edges = {name + "-line": primary(name, "director", explicit=False)
             for name in ("access", "collections", "programmes")}
    routes = {
        "access-line": route([(83.5, 92), (83.5, 64), (348, 64), (348, 40)]),
        "collections-line": route([(335, 92), (335, 68), (348, 68), (348, 40)]),
        "programmes-line": route([(599.5, 92), (599.5, 66), (348, 66), (348, 40)]),
    }
    checks, groups = assess(nodes, edges, routes)
    group = groups["director"]
    assert group.route_ids == ("access-line", "collections-line", "programmes-line")
    assert not group.common_bar
    assert checks["reporting-branch-shape", "director"]["status"] == "pass"

    split = checks["reporting-bar-split", "director"]
    assert split["status"] == "fail" and split["value"] == 2 and split["units"] == "css-px"
    assert split["evidence"]["separation_pt"] == 4
    assert split["evidence"]["bar_y_pt"] == {"access-line": 64, "collections-line": 68, "programmes-line": 66}
    jog = checks["reporting-central-jog", "collections-line"]
    assert jog["status"] == "fail" and jog["value"] == 6.5 and jog["units"] == "css-px"
    assert jog["evidence"]["jog_width_pt"] == 13 and jog["evidence"]["report"] == "collections"
    assert jog["evidence"]["manager_attachment_pt"] == [348, 40]
    thumbnail, _ = reporting_review(nodes, edges, routes, 0.05)
    assert all(c["status"] == "pass" for c in thumbnail)
    crossings, shared = contacts(routes, "access-line", "collections-line")
    assert not crossings and len(shared) == 1 and shared[0]["length_pt"] == 24
    assert group.intended_shared("access-line", "collections-line", shared[0])

    nodes["collections"] = role(348, 92)
    routes["collections-line"] = route([(348, 92), (348, 40)])
    routes["access-line"] = route([(83.5, 92), (83.5, 66), (348, 66), (348, 40)])
    checks, groups = assess(nodes, edges, routes)
    assert groups["director"].common_bar and all(check["status"] == "pass" for check in checks.values())
    crossings, shared = contacts(routes, "access-line", "collections-line")
    assert not crossings and len(shared) == 1 and shared[0]["length_pt"] == 26
    assert groups["director"].intended_shared("access-line", "collections-line", shared[0])


def asymmetric_family_and_unrelated_ink():
    nodes = {"director": role(140, 0), "first": role(30, 92), "second": role(85, 92),
             "third": role(220, 92), "fourth": role(370, 92)}
    edges = {id_: primary(id_, "director") for id_ in ("first", "second", "third", "fourth")}
    routes = {id_: route([(x, 92), (x, 66), (140, 66), (140, 40)])
              for id_, x in (("first", 30), ("second", 85), ("third", 220), ("fourth", 370))}
    for selected in (("first", "third"), tuple(edges)):
        checks, groups = assess(nodes, {id_: edges[id_] for id_ in selected}, routes)
        assert groups["director"].common_bar
        assert set(checks) == {("reporting-branch-shape", "director"), ("reporting-bar-split", "director")}
        assert all(check["status"] == "pass" for check in checks.values())

    routes["advice"] = route([(30, 66), (170, 66)], head="open", dashed=True)
    nodes.update({"other": role(140, 10), "analyst": role(114, 110), "support": role(203, 110)})
    edges.update({"analyst": primary("analyst", "other"), "support": primary("support", "other")})
    routes["analyst"] = route([(114, 110), (114, 80), (140, 80), (140, 50)])
    routes["support"] = route([(203, 110), (203, 80), (140, 80), (140, 50)])
    _, groups = assess(nodes, edges, routes)
    group = groups["director"]
    crossings, shared = contacts(routes, "first", "second")
    assert not crossings and {item["length_pt"] for item in shared} == {55, 26}
    assert all(group.intended_shared("first", "second", item) for item in shared)
    horizontal = next(item for item in shared if item["length_pt"] == 55)
    forged = {**horizontal, "from_pt": (20, 66)}
    assert not group.intended_shared("first", "second", forged)
    for peer in ("advice", "analyst"):
        _, shared = contacts(routes, "first", peer)
        assert shared and all(not group.intended_shared("first", peer, item) for item in shared)

    routes["fourth"] = route([(370, 92), (370, 70), (140, 70), (140, 40)])
    checks, groups = assess(nodes, edges, routes)
    assert checks["reporting-bar-split", "director"]["evidence"]["separation_pt"] == 4
    assert not groups["director"].intended_shared("first", "second", horizontal)


def malformed_route():
    nodes = {"director": role(100, 0), "left": role(40, 92), "right": role(200, 92)}
    edges = {id_: primary(id_, "director") for id_ in ("left", "right")}
    routes = {"left": route([(40, 92), (40, 75), (220, 75), (220, 66), (100, 66), (100, 40)]),
              "right": route([(200, 92), (200, 66), (100, 66), (100, 40)])}
    checks, groups = assess(nodes, edges, routes)
    group = groups["director"]
    shape = checks["reporting-branch-shape", "director"]
    assert shape["status"] == "fail" and shape["evidence"]["invalid_routes"] == ["left"]
    assert checks["reporting-bar-split", "director"]["status"] == "unmeasured"
    assert group.route_ids == ("left", "right") and not group.common_bar
    crossings, shared = contacts(routes, "left", "right")
    assert [item["point"] for item in crossings] == [(200, 75)]
    assert {item["length_pt"] for item in shared} == {100, 26}
    assert all(not group.intended_shared("left", "right", item) for item in shared)


if __name__ == "__main__":
    original_library()
    asymmetric_family_and_unrelated_ink()
    malformed_route()
    print("RXDIAGRAM_REPORTING_SCORE_OK")
