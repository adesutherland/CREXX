"""Exercise a shared Shop model and targeted layout edits through the public CLI."""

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


def command(tool, *args, error=False):
    run = subprocess.run([tool, *args], capture_output=True, encoding="utf-8", timeout=60)
    assert (run.returncode != 0) == error, (args, run.stdout, run.stderr)
    return json.loads(run.stderr if error else run.stdout)


def geometry(drawing):
    return json.loads(Path(drawing["geometry"]).read_text())


def by_id(objects):
    return {item["id"]: item for item in objects}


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
    check_reading_inputs(coarse, {"edge-label:order-events"})
    check_reading_inputs(drawing, {"edge-label:dispatch", "edge-label:emit"})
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
    print("Shared Shop views, query, placement, replay and guarded source edits passed")


if __name__ == "__main__":
    main()
