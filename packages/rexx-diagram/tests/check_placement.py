#!/usr/bin/env python3
"""Check placed snapshots and view edits against the normal Rexx renderer."""

from copy import deepcopy
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))
from diagram_placement import PlacementError, draw, edit, read_placed, replay  # noqa: E402


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def snapshot(result):
    return json.loads(Path(result["geometry"]).read_text(encoding="utf-8"))


def expect_error(action, code, message):
    try:
        action()
    except PlacementError as error:
        require(error.diagnostics[0]["code"] == code and message in str(error), str(error))
        return error.diagnostics[0]
    raise AssertionError(f"Expected {code}: {message}")


def checks(work, runtime):
    model = work / "shared.model"
    model.write_text('model 2 shared\nnode api\nnode db\n', encoding="utf-8")
    source = work / "view.diagram"
    content = ('diagram 2 graph\r\nuse "shared.model"\r\nshow api label="Échappé" x=20 // dial\r\n'
               'show db\r\npin api y=10 // time-independent anchor\r\n')
    source.write_bytes(content.encode("utf-8"))

    def span(line, first, last):
        return {"path": str(source), "line": line, "column": first, "end_column": last}

    projection = {
        "kind": "graph", "source": str(source), "view": "view", "models": ["shared"],
        "sources": [str(source), str(model)],
        "nodes": [{"id": "api", "label": "Échappé", "fields": {"x": "20", "style": "accent"},
                   "selection_source": span(3, 6, 9), "field_sources": {"x": span(3, 28, 30)}},
                  {"id": "db", "label": "Data", "fields": {}, "selection_source": span(4, 6, 8)}],
        "relationships": [{"id": "save", "from": "api", "to": "db", "label": 'Saves "order"',
                           "fields": {}, "members": ["save-1", "save-2"]}],
        "intent": [{"keyword": "pin", "id": "api", "fields": {"y": "10"}, "source": span(5, 5, 8)},
                   {"keyword": "prefer", "id": "db", "fields": {"x": "300", "weight": "3"}},
                   {"keyword": "gap", "id": "room", "fields": {"from": "api", "to": "db", "axis": "x", "gap": "60"}}],
    }
    automatic = deepcopy(projection)
    automatic["nodes"][0]["fields"].pop("x")
    automatic["intent"] = []
    seed_drawing = snapshot(draw(automatic, work / "automatic", **runtime))
    seed_a, seed_b = seed_drawing["nodes"]
    before = draw(projection, work / "before", **runtime)
    geometry = snapshot(before)
    a, b = geometry["nodes"]
    require(abs(a["x"] - (seed_a["x"] + 20) / 2) < 1e-6 and a["y"] == 10 and a["pin_axes"] == 2,
            "Soft x blends its target with the dot seed and only y is pinned")
    require(abs(b["x"] - (seed_b["x"] + 900) / 4) < 1e-6 and b["y"] == seed_b["y"] and not b["pinned"],
            "Independent weighted target and a free y axis")
    require(b["x"] - a["x"] - a["width"] >= 60, "The measured edge gap is feasible")
    require(geometry["edges"][0]["members"] == ["save-1", "save-2"], "Placed connector retains summary identities")
    require("Saves &quot;order&quot;" in Path(before["svg"]).read_text(encoding="utf-8"), "Rexx paints the relationship label")
    left, _top, width, _height = seed_drawing["edges"][0]["label_bounds"]
    require(seed_a["x"] + seed_a["width"] <= left and left + width <= seed_b["x"],
            "Dot reserves room for the caption")
    text = Path(before["placed"]).read_text(encoding="utf-8")
    require('\nnode "api" x=10 y=10 width=104 height=44 pin_y=10 ' in text, "Pin and measurements are readable syntax")
    require('\npreference "db" axis="x" target=300.0 weight=3.0 achieved=' in text,
            "Requested and achieved values are separate")
    identity, _settings, _preferences, parsed = read_placed(before["placed"])
    require(identity["revision"] == before["revision"] and parsed == geometry, "Placed parser returns inspector geometry")
    reproduced = replay(before["placed"], work / "replay", **runtime)
    for key in ("svg", "geometry", "placed"):
        require(Path(reproduced[key]).read_bytes() == Path(before[key]).read_bytes(), f"Exact replay of {key}")

    edited = deepcopy(projection)
    edited["nodes"][0]["fields"]["x"] = "40"
    rerouted = draw(edited, work / "reroute", mode="reroute", placed=before["placed"], **runtime)
    reflowed = draw(edited, work / "reflow", mode="reflow", placed=before["placed"], **runtime)
    require(snapshot(rerouted)["nodes"] == geometry["nodes"], "Reroute preserves every measured coordinate")
    require(snapshot(reflowed)["nodes"][0]["x"] == 20, "Reflow recomputes the free axis from its new soft target")

    compact = deepcopy(projection)
    compact["intent"] = [
        {"keyword": "pin", "id": "api", "fields": {"x": 0, "y": 0}},
        {"keyword": "pin", "id": "db", "fields": {"x": 136, "y": 0}},
    ]
    too_close = snapshot(draw(compact, work / "compact", **runtime))
    left, top, width, height = too_close["edges"][0]["label_bounds"]
    require(left < 104 and left + width > 136, "The fixed gap is too narrow for this caption")
    require(top + height < 0 or top > 44, "Caption moves into a free slot without moving the nodes")
    require([(node["x"], node["y"]) for node in too_close["nodes"]] == [(0, 0), (136, 0)],
            "Caption cannot move fixed node coordinates")

    conflict = deepcopy(projection)
    conflict["intent"].extend([
        {"keyword": "pin", "id": "db", "fields": {"y": 30}, "source": span(6, 5, 7)},
        {"keyword": "align", "id": "rail", "fields": {"from": "api", "to": "db", "axis": "y"},
         "source": span(7, 7, 11)},
    ])
    diagnostic = expect_error(lambda: draw(conflict, work / "conflict", **runtime), "D10_LAYOUT", "rail")
    require(diagnostic["related"] and not (work / "conflict").exists(), "Conflict identifies other sources before publishing")

    expected = content.replace("x=20 // dial", "x=5 // dial").encode("utf-8")

    def validate_candidate(path):
        require(path.parent == source.parent and path.read_bytes() == expected, "Parse actual edited UTF-8 bytes")
        candidate = deepcopy(projection)
        candidate["nodes"][0]["fields"]["x"] = "5"
        return candidate

    operation = lambda: edit(projection, before["placed"], op="nudge", id="api", dx=-5,
                             validate_candidate=validate_candidate, **runtime)
    result = operation()
    require(result["position"] == {"x": 5} and source.read_bytes() == expected,
            "Nudge resolves from the measured drawing once and preserves comments and CRLF")
    require('node api' in model.read_text(encoding="utf-8"), "The shared model is outside the edit")
    expect_error(operation, "D10_STALE_REVISION", result["source_revision"])
    require(source.read_bytes() == expected, "A stale edit changes no source bytes")


if __name__ == "__main__":
    with TemporaryDirectory(prefix="crexx-placement-") as directory:
        checks(Path(directory).resolve(), {"rxvm": sys.argv[1], "replay_image": sys.argv[2]} if len(sys.argv) == 3 else {})
    print("RXDIAGRAM_PLACEMENT_OK")
