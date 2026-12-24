#!/usr/bin/env python3
"""Check native and authored branch replay against independent world-coordinate expectations."""

import json
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))
from diagram_edits import SVG, branch, compare, render, replay  # noqa: E402


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def read(path):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def write(path, value):
    path.write_text(json.dumps(value), encoding="utf-8")
    return path


def by_id(records):
    return {record["id"]: record for record in records}


def point(node):
    return [node["x"], node["y"]]


def require_rejected(action, expected, output):
    try:
        action()
    except ValueError as error:
        require(expected in str(error), f"error mentions {expected!r}: {error}")
    else:
        raise AssertionError(f"expected a rejected request mentioning {expected!r}")
    require(not output.exists(), "failed request publishes no output directory")


def snapshot(directory):
    return {path.name: path.read_bytes() for path in directory.iterdir()}


def parcel_checks(source, work, vm):
    original = source.read_bytes()
    requested = {"edits": [
        {"op": "move", "id": "carrier", "dx": 37, "dy": 27},
        {"op": "rebind", "id": "release-carrier", "source_port": "east"},
        {"op": "spacing", "mode": "compact"},
    ]}
    selected = work / "parcel-branch"
    result = branch(source, requested, selected, *vm)
    baseline = read(result["baseline_geometry"])
    after = read(result["geometry"])
    delta = read(result["comparison"])
    require(point(by_id(baseline["nodes"])["carrier"]) == [320, 308], "native lane baseline coordinates")
    require(point(by_id(after["nodes"])["carrier"]) == [357, 335], "move applies exact world delta")
    moved = by_id(delta["objects"])
    require(set(moved) == {"carrier"}, "all and only the moved parcel box")
    require({(entry["owner"], entry["port"]) for entry in delta["ports"]} ==
            {("carrier", "east"), ("carrier", "west"), ("release", "east"), ("release", "to-carrier")},
            "port report includes both movement and binding changes")
    original_routes = by_id(read(source)["edges"])
    require(by_id(baseline["edges"]).keys() == original_routes.keys(), "preserve native parcel graph identities")
    routes = by_id(delta["edges"])
    require(routes.keys() == original_routes.keys() and len(routes) == 15, "all drawn parcel edges reported")
    link = routes["release-carrier"]
    require(link["binding_changed"] and link["path_changed"], "route comparison detects rebind and new path")
    require(link["before"]["source_port"] == "to-carrier" and link["after"]["source_port"] == "east",
            "same edge successfully bound to new source port")
    require(delta["spacing"] == {"before": "adaptive", "after": "compact"}, "spacing model state recorded")
    require(any(not edge["changed"] for edge in routes.values()), "ordinary connectors retained as comparison context")
    svg = ET.parse(result["overlay"]).getroot()
    drawn = {(item.get("data-id"), item.get("data-stage")) for item in svg.iter(SVG + "path") if item.get("data-id")}
    expected = {(edge_id, stage) for edge_id, edge in routes.items()
                for stage in (("before", "after") if edge["changed"] else ("unchanged",))}
    require(drawn == expected, "overlay draws both versions of changed routes and every unchanged route")

    direct_compare = compare(result["baseline_geometry"], result["geometry"], work / "direct-compare")
    require(read(direct_compare["comparison"]) == delta, "saved snapshots give the same structured comparison")
    require(Path(direct_compare["overlay"]).read_bytes() == Path(result["overlay"]).read_bytes(),
            "saved snapshots give the same overlay")
    after["nodes"][0]["label"] = "Different business object"
    mismatched = write(work / "unrelated.json", after)
    rejected = work / "rejected-compare"
    require_rejected(lambda: compare(result["baseline_geometry"], mismatched, rejected), "different model objects", rejected)

    independent = branch(source, {"edits": []}, work / "parcel-unchanged", *vm)
    require(point(by_id(read(independent["geometry"])["nodes"])["carrier"]) == [320, 308],
            "a sibling branch starts from the unchanged baseline")
    require(all(not edge["changed"] for edge in read(independent["comparison"])["edges"]), "no-op branches retain routes")

    saved = snapshot(selected)
    moved_bundle = work / "portable"
    shutil.move(selected, moved_bundle)
    replay(moved_bundle / "replay.json", work / "replayed", *vm)
    require(snapshot(work / "replayed") == saved, "moved branch bundle replays byte-for-byte")
    exported = render(moved_bundle / "editable.json", work / "edited-render", *vm)
    require(Path(exported["svg"]).read_bytes() == saved["diagram.svg"], "editable export rerenders selected artwork")
    baseline_copy = moved_bundle / "baseline.editable.json"
    baseline_copy.write_bytes(baseline_copy.read_bytes() + b" ")
    tampered = work / "tampered-replay"
    require_rejected(lambda: replay(moved_bundle / "replay.json", tampered, *vm), "recorded digest", tampered)

    invalid = {"edits": [requested["edits"][0],
                         {"op": "rebind", "id": "release-carrier", "source_port": "east", "target_port": "missing"}]}
    discarded = work / "discarded"
    require_rejected(lambda: branch(source, invalid, discarded, *vm), "unknown port on target endpoint", discarded)
    require(source.read_bytes() == original, "accepted and failed branches leave the native source untouched")
    existing = snapshot(work / "parcel-unchanged")
    try:
        branch(source, requested, work / "parcel-unchanged", *vm)
    except ValueError as error:
        require("absent or empty" in str(error), "reject an already populated output directory")
    else:
        raise AssertionError("expected rejection when output exists")
    require(snapshot(work / "parcel-unchanged") == existing, "existing output preserved")


def node(identifier, label, x, y):
    return {"id": identifier, "label": label, "x": x, "y": y, "width": 40, "height": 24}


def edge(identifier, source, target, source_port="east", target_port="west"):
    return {"id": identifier, "source": source, "target": target, "source_port": source_port, "target_port": target_port}


def authored_checks(work, vm):
    authored = {"format": "crexx-diagram-editable-v1", "connector_style": "rounded",
                "containers": [{"id": "room", "label": "Room", "padding": 12,
                                "ports": {"entry": {"side": "west", "fraction": 0.5},
                                          "entry upper": {"side": "west", "fraction": 0.25},
                                          "exit": {"side": "east", "fraction": 0.5}}}],
                "nodes": [node("outside", "Entrée & dépôt", 0, 0),
                          {**node("inside", "Inside", 170, 28), "parent": "room",
                           "ports": {"ne corner": {"side": "east", "fraction": 0}}},
                          node("sink", "Sink", 390, 45)],
                "edges": [edge("in", "outside", "room", target_port="entry"),
                          {**edge("out", "room", "sink", source_port="exit"), "head": "open"}],
                "spans": [{"id": "guide", "source": "inside", "source_offset": [20, 2], "target": "inside",
                           "target_offset": [20, 23], "label": "", "line": "guide", "head": "none"},
                          {"id": "loop", "source": "inside", "source_offset": [38, 6], "target": "inside",
                           "target_offset": [38, 18], "reach": 24, "label": "Retry", "line": "solid", "head": "open"}],
                "anchored_boxes": [{"id": "inside", "owner": "inside", "offset": [18, 1], "width": 4, "height": 24,
                                    "fill": "#FFFFFF", "stroke": "#557799"}]}
    source = write(work / "authored.json", authored)
    before = source.read_bytes()
    result = branch(source, {"edits": [{"op": "rebind", "id": "in", "target_port": "entry upper"},
                                       {"op": "move", "id": "room", "dx": 24, "dy": 16}]}, work / "authored-branch", *vm)
    geometry = read(result["geometry"])
    frame = geometry["containers"][0]
    require(point(frame) == [182, 12], "frame follows descendants with 12-point padding and 20-point title")
    require(point(by_id(geometry["nodes"])["inside"]) == [194, 44], "frame move preserves child offset")
    require(by_id(geometry["nodes"])["outside"]["label"] == "Entrée & dépôt", "label survives transport as UTF-8")
    require(by_id(geometry["nodes"])["inside"]["ports"]["ne corner"] == [234, 44],
            "authored corner port retains explicit side")
    require(by_id(geometry["edges"])["out"]["head"] == "open", "edge head preserved")
    delta = read(result["comparison"])
    require({(item["id"], item["after"]["kind"]) for item in delta["objects"]} ==
            {("room", "frame"), ("inside", "node"), ("inside", "box")},
            "record frame, child and anchored box movements even when two kinds share an ID")
    require(by_id(delta["edges"])["in"]["binding_changed"], "target port changed on same frame")
    require(by_id(delta["edges"])["guide"]["path_changed"] and by_id(delta["edges"])["loop"]["path_changed"],
            "every drawn connector includes both direct and loop spans")
    recovered = render(result["editable"], work / "authored-rerender", *vm)
    require(Path(recovered["svg"]).read_bytes() == Path(result["svg"]).read_bytes(),
            "authored rectangular graph and corner port round-trip from editable source")

    native = render(result["geometry"], work / "native-corner", *vm)
    require(Path(native["svg"]).read_bytes() == Path(result["svg"]).read_bytes(),
            "current native geometry retains the authored side of the corner port")
    legacy = read(result["geometry"])
    by_id(legacy["nodes"])["inside"].pop("port_definitions")
    missing_side = write(work / "legacy-corner.json", legacy)
    rejected = work / "rejected-native-corner"
    require_rejected(lambda: render(missing_side, rejected, *vm), "cannot recover the side", rejected)
    authored["constraints"] = [{"id": "alien", "kind": "undeclared"}]
    invalid = write(work / "invalid-authored.json", authored)
    rejected = work / "rejected-constraint"
    require_rejected(lambda: render(invalid, rejected, *vm), "unsupported constraint", rejected)
    require(source.read_bytes() == before, "authored source remains unchanged")


def layout_checks(work, vm):
    source = write(work / "constraints.json", {
        "format": "crexx-diagram-editable-v1",
        "nodes": [node("a", "A", 0, 10), node("b", "B", 160, 40)],
        "edges": [edge("link", "a", "b")],
    })
    edits = [{"op": "pin", "id": "a", "x": 5, "y": 25.125},
             {"op": "pin-axis", "id": "b", "axis": "x", "value": 160},
             {"op": "alignment", "id": "row", "axis": "y", "first": "a", "second": "b"},
             {"op": "separation", "id": "gap", "axis": "x", "first": "a", "second": "b", "gap": 30},
             {"op": "movement-weight", "id": "b", "weight": 4}]
    result = branch(source, {"edits": edits, "layout": "refine"}, work / "refined", *vm)
    geometry = read(result["geometry"])
    nodes = by_id(geometry["nodes"])
    require(point(nodes["a"]) == [5, 25.125] and nodes["a"]["pinned"], "refine applies exact full pin")
    require(point(nodes["b"]) == [160, 25.125] and nodes["b"]["pin_axes"] == 1, "refine respects axis pin and alignment")
    require(nodes["b"]["movement_weight"] == 4, "preserve movement weight")
    require({constraint["id"] for constraint in geometry["constraints"]} == {"row", "gap"}, "persist named constraints")
    released = branch(result["editable"], {"edits": [{"op": "unpin", "id": "a"},
                                                       {"op": "unpin-axis", "id": "b", "axis": "x"},
                                                       {"op": "remove-constraint", "id": "gap"},
                                                       {"op": "move", "id": "a", "dx": 12, "dy": 0}]}, work / "released", *vm)
    latest = read(released["geometry"])
    require(point(by_id(latest["nodes"])["a"]) == [17, 25.125], "unpin and move from selected editable state")
    require(by_id(latest["nodes"])["b"].get("pin_axes", 0) == 0, "unpin-axis clears the partial pin")
    require([constraint["id"] for constraint in latest["constraints"]] == ["row"], "remove only the named constraint")
    reject = work / "contradiction"
    conflicting = [*edits, {"op": "alignment", "id": "same-column", "axis": "x", "first": "a", "second": "b"}]
    require_rejected(lambda: branch(source, {"edits": conflicting, "layout": "refine"}, reject, *vm), "same-column", reject)

    reflowed = branch(source, {"edits": [], "layout": "reflow"}, work / "reflowed", *vm)
    fresh = read(reflowed["geometry"])
    require(fresh["layout"]["algorithm"] == "dot" and point(by_id(fresh["nodes"])["b"]) != [160, 40],
            "reflow invokes native dot placement rather than reroute or refine")


def span_width_checks(work, vm):
    source = write(work / "span-width.json", {
        "format": "crexx-diagram-editable-v1",
        "nodes": [node("a", "A", 0, 0), node("b", "B", 150, 0)],
        "edges": [],
        "spans": [
            {"id": "line", "source": "a", "source_offset": [10, -40], "target": "b", "target_offset": [15, -40],
             "label": "", "line": "solid", "head": "none"},
            {"id": "loop", "source": "b", "source_offset": [40, 4], "target": "b", "target_offset": [40, 20],
             "reach": 24, "label": "", "line": "solid", "head": "none", "stroke_width": 16},
            {"id": "guide", "source": "a", "source_offset": [20, 5], "target": "a", "target_offset": [20, 18],
             "label": "", "line": "guide", "head": "none"},
        ],
    })
    edit = {"op": "span-stroke-width", "id": "line", "width": 18.5}
    selected = work / "wide-span"
    result = branch(source, {"edits": [edit]}, selected, *vm)
    baseline = read(result["baseline_geometry"])
    current = read(result["geometry"])
    spans = by_id(current["spans"])
    require("stroke_width" not in by_id(baseline["spans"])["line"], "legacy solid width is implicit")
    require(spans["line"]["stroke_width"] == 18.5 and spans["loop"]["stroke_width"] == 16,
            "geometry retains edited straight and authored loop widths")
    require("stroke_width" not in spans["guide"], "legacy guide width is implicit")
    svg = ET.parse(result["svg"]).getroot()
    for identifier, expected in (("line", 18.5), ("loop", 16), ("guide", 1)):
        path = svg.find(f"./{SVG}g[@data-span-id='{identifier}']/{SVG}path")
        require(float(path.get("stroke-width")) == expected, f"SVG stroke width for {identifier}")
    # Straight stroke outer y is -40 - 9.25; loop miters reach x=214+8 and y=20+8.
    # The canvas includes 16 points of padding beyond the union of the ink and nodes.
    require(current["bounds"] == [-16, -65.25, 254, 109.25], "bounds include width and the loop's outer miters")
    require(list(map(float, svg.get("viewBox").split())) == current["bounds"], "geometry and SVG share widened bounds")
    delta = by_id(read(result["comparison"])["edges"])
    require(delta["line"]["changed"] and not delta["line"]["path_changed"] and not delta["loop"]["changed"],
            "comparison reports a width-only edit on the chosen span")
    replay(result["manifest"], work / "replayed-span-width", *vm)
    require(snapshot(work / "replayed-span-width") == snapshot(selected), "stroke width edit replays byte-for-byte")
    for kind in ("editable", "geometry"):
        recovered = render(result[kind], work / f"wide-span-from-{kind}", *vm)
        require(Path(recovered["svg"]).read_bytes() == Path(result["svg"]).read_bytes(),
                f"custom span widths round-trip from {kind}")

    reset = branch(result["editable"], {"edits": [{**edit, "width": 1.5}]}, work / "reset-width", *vm)
    require(Path(reset["svg"]).read_bytes() == Path(result["baseline_svg"]).read_bytes(),
            "resetting a width reproduces the legacy SVG")
    require("stroke_width" not in by_id(read(reset["geometry"])["spans"])["line"], "restored default stays implicit")

    for invalid, expected in (({"id": "missing"}, "unknown span ID"), ({"width": 0}, "stroke width"),
                              ({"width": float("inf")}, "finite number")):
        output = work / "rejected-span-width"
        require_rejected(lambda: branch(source, {"edits": [edit, {**edit, **invalid}]}, output, *vm), expected, output)


def main(source, rxvm, replay_image):
    with TemporaryDirectory(prefix="crexx-diagram-edits-") as directory:
        work = Path(directory)
        vm = Path(rxvm), Path(replay_image)
        parcel_checks(Path(source), work, vm)
        authored_checks(work, vm)
        layout_checks(work, vm)
        span_width_checks(work, vm)
    print("RXDIAGRAM_EDITS_OK")


if __name__ == "__main__":
    main(*sys.argv[1:])
