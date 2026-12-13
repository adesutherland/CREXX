"""Exercise a shared Shop model, view evidence and layout edits through the public CLI."""

from pathlib import Path
import argparse
import json
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET


EXAMPLES = Path(__file__).resolve().parents[1] / "examples"

sys.path.insert(0, str(EXAMPLES))
from diagram_edits import SVG
from diagram_placement import drawing_revision, read_placed, write_placed
from diagram_reading import Drawing, validate_profile


def check_reading_inputs(drawing, labels):
    profile = json.loads(Path(drawing["profile"]).read_text())
    validate_profile(profile)
    observed = Drawing(drawing["svg"], drawing["geometry"], profile)
    assert {entry["id"] for entry in observed.labels if entry["id"].startswith("edge-label:")} == labels
    return observed.model


def command(tool, *args, error=False):
    run = subprocess.run([tool, *args], capture_output=True, encoding="utf-8", timeout=60)
    assert (run.returncode != 0) == error, (args, run.stdout, run.stderr)
    return json.loads(run.stderr if error else run.stdout)


def geometry(drawing):
    return json.loads(Path(drawing["geometry"]).read_text())


def snapshot(root):
    return {path: path.read_bytes() if path.is_file() else None for path in root.rglob("*")}


def by_id(objects):
    return {item["id"]: item for item in objects}


def check_source(span, path, keyword, id_):
    assert Path(span["path"]).resolve() == path.resolve(), span
    line = path.read_text(encoding="utf-8").splitlines()[span["line"] - 1]
    assert line.split()[:2] == [keyword, id_], (span, line)
    assert line[span["column"] - 1:span["end_column"] - 1] == id_, (span, line)


def check_clearance_span(span, path, line, token):
    assert Path(span["path"]).resolve() == path.resolve() and span["line"] == line, span
    source = path.read_text().splitlines()[line - 1]
    assert source[span["column"] - 1:span["end_column"] - 1] == token, span


def check_clearance(tool, root):
    source = root / "clearance.diagram"
    base = '''diagram 2 graph
view clearance
component first width=60 height=40
component last width=60 height=40
component obstacle width=60 height=40
component lower-first width=60 height=40
component lower-last width=60 height=40
pin first x=0 y=0
pin last x=350 y=0
pin obstacle x=170 y=30
pin lower-first x=0 y=200
pin lower-last x=350 y=200
edge tested from=first to=last
edge ordinary from=lower-first to=lower-last
'''
    line = base.count("\n") + 1
    source.write_text(base)
    baseline = command(tool, "draw", source, root / "clearance-default")
    before = geometry(baseline)
    before_edges = by_id(before["edges"])
    assert "clearance" not in before_edges["tested"]
    assert before_edges["tested"]["points"] == [[60, 20], [350, 20]]

    for value in ("8", "512", "512.0", "+022.5"):
        source.write_text(base + f"show tested clearance={value}\n")
        projected = command(tool, "model", source, "--projection")
        edge = by_id(projected["relationships"])["tested"]
        assert edge["fields"]["clearance"] == value
        check_clearance_span(edge["field_sources"]["clearance"], source, line, value)
    source.write_text(base + "summary collective from=first to=last type=edge clearance=22.5\n")
    summary = by_id(command(tool, "model", source, "--projection")["relationships"])["collective"]
    assert summary["derived"] and summary["members"] == ["tested"] and summary["fields"]["clearance"] == "22.5"
    check_clearance_span(summary["field_sources"]["clearance"], source, line, "22.5")

    for target, value, code in (("tested", "NaN", "INVALID_FIELD_VALUE"),
                                ("tested", "7.99999999999999999", "INVALID_FIELD_VALUE"),
                                ("tested", "512.00000000000000001", "INVALID_FIELD_VALUE"),
                                ("first", "22.5", "D10_CLEARANCE_CONTEXT")):
        source.write_text(base + f"show {target} clearance={value}\n")
        issue, = command(tool, "check", source, error=True)["diagnostics"]
        assert issue["code"] == code and issue["token"] == value, issue
        check_clearance_span(issue, source, line, value)

    source.write_text(base + "show tested clearance=22.5\n")
    drawn = command(tool, "draw", source, root / "clearance-adjusted")
    after = geometry(drawn)
    after_edges = by_id(after["edges"])
    assert before["nodes"] == after["nodes"] and before_edges["ordinary"] == after_edges["ordinary"]
    assert after["edge_label_size"] == 12
    edge = after_edges["tested"]
    assert edge["clearance"] == 22.5 and edge["stroke_width"] == 1.5
    assert edge["points"][0] == [60, 20] and edge["points"][-1] == [350, 20]
    assert min(y for _, y in edge["points"]) <= 7.5
    replayed = command(tool, "placed-replay", drawn["placed"], root / "clearance-replayed")
    assert geometry(replayed) == after and Path(replayed["svg"]).read_bytes() == Path(drawn["svg"]).read_bytes()
    rendered = command(tool, "render", drawn["geometry"], root / "clearance-editable")
    editable = json.loads(Path(rendered["editable"]).read_text())
    assert by_id(editable["edges"])["tested"]["clearance"] == 22.5
    manifest = command(tool, "replay", rendered["manifest"], root / "clearance-editable-replayed")
    assert Path(manifest["svg"]).read_bytes() == Path(rendered["svg"]).read_bytes()
    compared = command(tool, "compare", baseline["geometry"], drawn["geometry"], root / "clearance-compared")
    edges = by_id(json.loads(Path(compared["comparison"]).read_text())["edges"])
    assert edges["tested"]["after"]["clearance"] == 22.5 and edges["tested"]["path_changed"]
    assert not edges["tested"]["binding_changed"] and not edges["ordinary"]["changed"]
    inspected = command(tool, "inspect", drawn["svg"], "--edge", "tested", "--output", root / "clearance-inspected.svg")
    assert inspected["routes"][0]["clearance"] == 22.5

    source.write_text(base + "show tested clearance=200\n")
    attempted = root / "clearance-blocked"
    issue, = command(tool, "draw", source, attempted, error=True)["diagnostics"]
    assert issue["code"] == "D10_LAYOUT" and issue["token"] == "tested" and "clearance" in issue["message"], issue
    check_clearance_span(issue, source, line, "200")
    assert not attempted.exists()


def check_evidence_view(view, path, expected):
    assert Path(view["path"]).resolve() == path.resolve(), view
    items = by_id(view["items"])
    assert [item["id"] for item in view["items"]] == list(expected), view
    for id_, (status, marks) in expected.items():
        item = items[id_]
        observed = [(mark["id"], mark["kind"]) for mark in item["marks"]]
        assert item["status"] == status and sorted(observed) == sorted(marks.items()), item
    return items


def check_drawn_marks(items, drawn):
    nodes = by_id(drawn["nodes"])
    edges = by_id(drawn["edges"])
    for item in items.values():
        for mark in item["marks"]:
            id_ = mark["id"]
            if mark["kind"] == "node":
                assert mark["label"] == nodes[id_]["label"], mark
            else:
                edge = edges[id_]
                assert (mark["from"], mark["to"], mark["label"]) == (
                    edge["source"], edge["target"], edge["label"]), mark


def view_evidence(tool, overview, detail, model, coarse_drawing, detail_drawing):
    aliased = model.with_name("aliased.diagram")
    aliased.write_text('''diagram 2 graph
view aliased
use "shop.model" as=shop
show shop.publisher label="Publishing component"
show shop.kafka
show shop.emit label="Sends the order"
summary all-events from=shop.publisher to=shop.kafka type=shop.publishes label="Publication"
''', encoding="utf-8")
    unrelated = model.with_name("unrelated.diagram")
    unrelated.write_text('''diagram 2 graph
view unrelated
component publisher label="Another publisher"
data-store kafka label="Another Kafka"
component candidate-only
edge emit from=publisher to=kafka label="Another event"
summary other-events from=publisher to=kafka type=edge label="Other events"
''', encoding="utf-8")

    ids = ("publisher", "emit", "kafka")
    question = "Which component publishes the completed order to Kafka?"
    same_detail = detail.parent / ".." / detail.parent.name / detail.name
    report = command(tool, "view-evidence", overview, *ids, "--question", question, "--view-file", detail,
                     "--view-file", aliased, "--view-file", unrelated, "--view-file", overview,
                     "--view-file", same_detail)
    assert report["question"] == question
    targets = by_id(report["targets"])
    assert [item["id"] for item in report["targets"]] == list(ids), report
    for id_, keyword in zip(ids, ("component", "publishes", "data-store")):
        check_source(targets[id_]["source"], model, keyword, id_)

    views = by_id(report["views"])
    assert [view["id"] for view in report["views"]] == ["checkout-overview", "checkout-detail", "aliased", "unrelated"]
    overview_items = check_evidence_view(views["checkout-overview"], overview, {
        "publisher": ("absent", {}),
        "emit": ("summarized", {"order-events": "summary"}),
        "kafka": ("visible", {"kafka": "node"}),
    })
    detail_items = check_evidence_view(views["checkout-detail"], detail, {
        "publisher": ("visible", {"publisher": "node"}),
        "emit": ("visible", {"emit": "relationship"}),
        "kafka": ("visible", {"kafka": "node"}),
    })
    check_drawn_marks(overview_items, coarse_drawing)
    check_drawn_marks(detail_items, detail_drawing)
    check_source(overview_items["emit"]["marks"][0]["source"], overview, "summary", "order-events")
    for id_ in ids:
        check_source(detail_items[id_]["marks"][0]["source"], detail, "show", id_)

    alias_items = check_evidence_view(views["aliased"], aliased, {
        "publisher": ("visible", {"shop.publisher": "node"}),
        "emit": ("visible", {"shop.emit": "relationship", "all-events": "summary"}),
        "kafka": ("visible", {"shop.kafka": "node"}),
    })
    direct = by_id(alias_items["emit"]["marks"])["shop.emit"]
    assert (direct["from"], direct["to"], direct["label"]) == ("shop.publisher", "shop.kafka", "Sends the order")
    assert alias_items["publisher"]["marks"][0]["label"] == "Publishing component"
    check_source(direct["source"], aliased, "show", "shop.emit")
    check_evidence_view(views["unrelated"], unrelated, {id_: ("absent", {}) for id_ in ids})

    from_model = command(tool, "view-evidence", model, *ids, "--view-file", detail)
    assert from_model["views"] == [views["checkout-detail"]], from_model
    unknown = command(tool, "view-evidence", overview, "publisher", "candidate-only", "--view-file", unrelated,
                      error=True)["diagnostics"]
    assert [(issue["code"], issue["token"]) for issue in unknown] == [("D10_QUERY_ID", "candidate-only")], unknown
    missing = command(tool, "view-evidence", model, "emit", error=True)["diagnostics"]
    assert missing[0]["code"] == "D10_VIEW_EVIDENCE_VIEWS", missing
    wrong_kind = command(tool, "view-evidence", overview, "emit", "--view-file", model, error=True)["diagnostics"]
    assert wrong_kind[0]["code"] == "D10_VIEW_EVIDENCE_KIND", wrong_kind


def check_view_comparison(tool, root, previous, current):
    rejected = root / "strict-comparison"
    error = command(tool, "compare", previous["geometry"], current["geometry"], rejected, error=True)
    assert "branch changed stable objects inventory" in error["error"] and not rejected.exists(), error

    for first, second, change, present, absent in ((previous, current, "added", "after", "before"),
                                                   (current, previous, "removed", "before", "after")):
        comparison = command(tool, "compare", first["geometry"], second["geometry"], root / change, "--view-edit")
        delta = json.loads(Path(comparison["comparison"]).read_text(encoding="utf-8"))
        objects, edges = by_id(delta["objects"]), by_id(delta["edges"])
        port, = [entry for entry in delta["ports"] if (entry["owner"], entry["port"]) == ("publisher", "publisher")]
        for entry in (objects["handler"], edges["dispatch"], port):
            assert entry["change"] == change and entry[absent] is None and entry[present] is not None, entry
        assert edges["dispatch"]["changed"] and edges["dispatch"]["path_changed"] is None, edges["dispatch"]
        assert edges["dispatch"]["binding_changed"] is None, edges["dispatch"]
        assert edges["emit"]["binding_changed"] and edges["emit"][present]["source_port"] == "publisher", edges["emit"]
        assert objects["kafka"][absent]["label"] == "Kafka", objects["kafka"]
        assert objects["kafka"][present]["label"] == "Order event log", objects["kafka"]

        overlay = ET.parse(comparison["overlay"])
        for tag, attribute, identifier in (("rect", "data-id", "handler"), ("path", "data-id", "dispatch"),
                                           ("circle", "data-port", "publisher")):
            mark, = [mark for mark in overlay.iter(SVG + tag) if mark.get(attribute) == identifier]
            assert mark.get("data-stage") == present and mark.findtext(SVG + "title").startswith(change.capitalize())


def guarded_view_edit(tool, root, detail):
    source = detail.with_name("trial.diagram")
    # The destination basename supplies the view ID, and its directory supplies the imports.
    original = b"".join(line for line in detail.read_bytes().splitlines(keepends=True)
                        if not line.startswith(b"view ") and line not in (b"show handler\n", b"show dispatch\n"))
    source.write_bytes(original)
    previous = command(tool, "draw", source, root / "trial-original")
    assert by_id(geometry(previous)["edges"])["emit"]["label"] == "Publishes order"

    proposals = root / "proposals"
    proposals.mkdir()
    candidate, revert, invalid = (proposals / name for name in ("edit.diagram", "revert.diagram", "invalid.diagram"))
    added = ['show kafka label="Order event log"', 'show emit label="Sends the order to Kafka" from-port=publisher',
             "show handler", "show dispatch", "port publisher side=east fraction=0.3"]
    revised = original.replace(b"show kafka\nshow emit\n", ("\n".join(added) + "\n").encode("utf-8"))
    candidate.write_bytes(revised)
    revert.write_bytes(original)
    invalid.write_bytes(revised + b"show missing-publisher\n")
    other_view = proposals / "other-view.diagram"
    other_view.write_bytes(revised.replace(b"diagram 2 graph\n", b"diagram 2 graph\nview other-view\n"))
    invalid_utf8 = proposals / "encoding.diagram"
    invalid_utf8.write_bytes(revised + b"// caf\xc3\xa9 \xff\n")

    expected = snapshot(root)
    accepted = command(tool, "view-edit", source, previous["placed"], candidate)
    assert accepted["changed"] and accepted["view"] == source.stem, accepted
    assert Path(accepted["source"]).resolve() == source.resolve(), accepted
    assert accepted["revision"] == accepted["source_revision"], accepted
    diff = accepted["diff"].splitlines()
    assert [line for line in diff[2:] if line.startswith(("-", "+"))] == [
        "-show kafka", "-show emit", *("+" + line for line in added)], diff
    expected[source] = revised
    assert snapshot(root) == expected

    current = command(tool, "draw", source, root / "trial-updated")
    assert current["source_revision"] == accepted["source_revision"] != previous["source_revision"]
    edge = by_id(geometry(current)["edges"])["emit"]
    assert (edge["source"], edge["target"], edge["label"]) == ("publisher", "kafka", "Sends the order to Kafka")
    replay = command(tool, "placed-replay", current["placed"], root / "trial-replay")
    assert replay["revision"] == current["revision"]
    assert geometry(replay) == geometry(current)
    check_view_comparison(tool, root, previous, current)

    expected = snapshot(root)
    stale, = command(tool, "view-edit", source, previous["placed"], revert, error=True)["diagnostics"]
    assert stale["code"] == "D10_STALE_REVISION" and Path(stale["path"]).resolve() == source.resolve(), stale
    assert snapshot(root) == expected
    rejected, = command(tool, "view-edit", source, current["placed"], invalid, error=True)["diagnostics"]
    assert rejected["code"] == "D10_UNKNOWN_SELECTION", rejected
    check_source(rejected, invalid, "show", "missing-publisher")
    assert snapshot(root) == expected
    wrong_view, = command(tool, "view-edit", source, current["placed"], other_view, error=True)["diagnostics"]
    assert wrong_view["code"] == "D10_VIEW_EDIT_IDENTITY", wrong_view
    assert Path(wrong_view["path"]).resolve() == other_view.resolve(), wrong_view
    assert snapshot(root) == expected
    encoding, = command(tool, "view-edit", source, current["placed"], invalid_utf8, error=True)["diagnostics"]
    assert (encoding["code"], Path(encoding["path"]).resolve(), encoding["line"], encoding["column"]) == (
        "SOURCE_READ", invalid_utf8.resolve(), revised.count(b"\n") + 1, 9)
    assert snapshot(root) == expected


def graph(tool, root):
    directory = root / "inputs"
    shutil.copytree(EXAMPLES / "astronomy-shop/shared", directory)
    overview, detail, model = (directory / name for name in ("overview.diagram", "detail.diagram", "shop.model"))
    for path in (overview, detail, model):
        assert command(tool, "check", path)["syntax"] == "valid"

    projection = command(tool, "model", overview, "--projection")
    assert set(by_id(projection["nodes"])) == {"checkout", "kafka"}
    summary, = projection["relationships"]
    assert (summary["id"], summary["from"], summary["to"]) == ("order-events", "checkout", "kafka")
    assert summary["members"] == ["emit"]
    assert summary["evidence"][0]["from"] == "publisher"
    assert projection["metadata"]["audience"] == "Service maintainers"
    queried = command(tool, "query", overview, "between", "checkout", "kafka")
    assert '"emit"' in json.dumps(queried) and '"publishes"' in json.dumps(queried)

    coarse = command(tool, "draw", overview, root / "overview")
    drawing = command(tool, "draw", detail, root / "detail")
    assert set(by_id(geometry(coarse)["nodes"])) == {"checkout", "kafka"}
    assert set(by_id(geometry(drawing)["edges"])) == {"dispatch", "emit"}
    coarse_drawing = check_reading_inputs(coarse, {"edge-label:order-events"})
    detail_drawing = check_reading_inputs(drawing, {"edge-label:dispatch", "edge-label:emit"})
    view_evidence(tool, overview, detail, model, coarse_drawing, detail_drawing)
    guarded_view_edit(tool, root, detail)
    assert Path(coarse["placed"]).is_file()
    assert command(tool, "check", Path(coarse["source"]))["syntax"] == "valid"
    replay = command(tool, "placed-replay", drawing["placed"], root / "replay")
    original = geometry(drawing)
    reproduced = geometry(replay)
    assert original["nodes"] == reproduced["nodes"]
    assert original["edges"] == reproduced["edges"]
    identity, settings, preferences, legacy = read_placed(drawing["placed"])
    legacy.pop("edge_palette")
    legacy.pop("edge_label_size")
    for edge in legacy["edges"]:
        edge.pop("style")
        edge.pop("stroke")
        edge.pop("stroke_width")
    identity["revision"] = drawing_revision(identity, settings, preferences, legacy)
    legacy_placed = root / "legacy.placed"
    write_placed(legacy_placed, identity, settings, preferences, legacy)
    legacy_replay = command(tool, "placed-replay", legacy_placed, root / "legacy-replay")
    assert Path(drawing["svg"]).read_bytes() == Path(legacy_replay["svg"]).read_bytes()

    warning_source = directory / "warning.diagram"
    warning_source.write_text(detail.read_text().replace("show emit\n", "show emit style=warning\n"))
    warning = command(tool, "draw", warning_source, root / "warning")
    ordinary, highlighted = sorted(geometry(warning)["edges"], key=lambda edge: edge["id"])
    assert (ordinary["id"], ordinary["style"], ordinary["stroke"]) == ("dispatch", "default", "#475569")
    assert (highlighted["id"], highlighted["style"], highlighted["stroke"]) == ("emit", "warning", "#92400e")
    pictured = ET.parse(warning["svg"]).find(f"{SVG}path[@data-id='emit']")
    assert (pictured.get("stroke"), pictured.get("marker-end")) == ("#92400e", "url(#arrow-warning)")
    warning_replay = command(tool, "placed-replay", warning["placed"], root / "warning-replay")
    assert Path(warning["svg"]).read_bytes() == Path(warning_replay["svg"]).read_bytes()
    paint_change = command(tool, "compare", drawing["geometry"], warning["geometry"], root / "paint-change")
    paint_delta = by_id(json.loads(Path(paint_change["comparison"]).read_text())["edges"])
    assert paint_delta["emit"]["changed"] and not paint_delta["emit"]["path_changed"]
    assert not paint_delta["emit"]["binding_changed"] and not paint_delta["dispatch"]["changed"]
    fixed = command(tool, "draw", detail, root / "rerouted", "--layout", "reroute", "--placed", drawing["placed"])
    assert geometry(fixed)["nodes"] == original["nodes"]

    view_before = detail.read_bytes()
    shared_before = model.read_bytes()
    coarse_before = overview.read_bytes()
    command(tool, "place-edit", detail, drawing["placed"], "nudge", "publisher", "--dx", "30", "--pin")
    assert model.read_bytes() == shared_before and overview.read_bytes() == coarse_before
    assert detail.read_bytes() != view_before
    assert b"// The publisher's wording is specific to this view." in detail.read_bytes()
    changed = command(tool, "draw", detail, root / "adjusted")
    new_x = by_id(geometry(changed)["nodes"])["publisher"]["x"]
    old_x = by_id(original["nodes"])["publisher"]["x"]
    assert abs(new_x - old_x - 30) < 1e-5
    assert command(tool, "place-edit", detail, drawing["placed"], "nudge", "publisher", "--dx", "30",
                   error=True)["error"]
    command(tool, "place-edit", detail, changed["placed"], "adopt", "handler", "--axis", "y", "--pin")

    model.write_text(model.read_text().replace('label="Kafka"', 'label="Order event log"'))
    for view in (overview, detail):
        result = command(tool, "model", view, "--projection")
        assert by_id(result["nodes"])["kafka"]["label"] == "Order event log"
    invalid = directory / "invalid.diagram"
    invalid.write_text('diagram 2 graph\nuse "shop.model"\nshow publisher xx=111\n')
    error = command(tool, "check", invalid, error=True)
    assert "xx" in json.dumps(error) and "diagnostics" in error


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("tool", type=Path)
    args = parser.parse_args()
    with TemporaryDirectory() as temp:
        graph(args.tool.resolve(), Path(temp))
        check_clearance(args.tool.resolve(), Path(temp))
    print("Shared views, query, view evidence, clearance, placement, replay and guarded view edits passed")


if __name__ == "__main__":
    main()
