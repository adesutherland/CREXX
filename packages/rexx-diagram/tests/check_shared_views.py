"""Exercise a shared Shop model, view evidence and layout edits through the public CLI."""

from pathlib import Path
import argparse
import json
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory


EXAMPLES = Path(__file__).resolve().parents[1] / "examples"

sys.path.insert(0, str(EXAMPLES))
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


def by_id(objects):
    return {item["id"]: item for item in objects}


def check_source(span, path, keyword, id_):
    assert Path(span["path"]).resolve() == path.resolve(), span
    line = path.read_text(encoding="utf-8").splitlines()[span["line"] - 1]
    assert line.split()[:2] == [keyword, id_], (span, line)
    assert line[span["column"] - 1:span["end_column"] - 1] == id_, (span, line)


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
    assert Path(coarse["placed"]).is_file()
    assert command(tool, "check", Path(coarse["source"]))["syntax"] == "valid"
    replay = command(tool, "placed-replay", drawing["placed"], root / "replay")
    original = geometry(drawing)
    reproduced = geometry(replay)
    assert original["nodes"] == reproduced["nodes"]
    assert original["edges"] == reproduced["edges"]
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
    print("Shared Shop views, query, view evidence, placement, replay and guarded source edits passed")


if __name__ == "__main__":
    main()
