"""Verify the authored strategy templates and projected ArchiMate model."""

import json
import math
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET


SVG = "{http://www.w3.org/2000/svg}"


def draw(tool, source, output, view=None):
    args = [str(tool), "draw", str(source), str(output)]
    if view is not None:
        args += ["--view", view]
    return subprocess.run(args, capture_output=True, text=True, check=False, timeout=45)


def render(tool, source, output, view=None):
    run = draw(tool, source, output, view)
    assert run.returncode == 0, (source.name, view, run.stdout, run.stderr)
    geometry = json.loads((output / "diagram.json").read_text(encoding="utf-8"))
    svg = ET.parse(output / "diagram.svg").getroot()
    assert svg.tag == SVG + "svg"
    for node in geometry["nodes"]:
        drawing = svg.find(f"./{SVG}g[@data-id='{node['id']}']")
        assert drawing is not None, node["id"]
        for text in node.get("texts", []):
            label = drawing.find(f".//{SVG}text[@data-text-id='{text['id']}']")
            assert label is not None and label.text == text["text"], text
    return (
        {node["id"]: node for node in geometry["nodes"]},
        {span["id"]: span for span in geometry.get("spans", [])},
        {box["id"]: box for box in geometry.get("anchored_boxes", [])},
    )


def check_strategy(tool, sources, scratch):
    source = sources / "strategy-comparison.diagram"
    rows, arrows, cells = render(tool, source, scratch / "comparison")
    assert set(rows) == {"@title", "@columns", "collection", "notice", "help"}
    assert [t["text"] for t in rows["@columns"]["texts"]] == ["Topic", "Current practice", "Proposed change"]
    assert rows["collection"]["y"] < rows["notice"]["y"] < rows["help"]["y"]
    assert rows["collection"]["height"] > rows["notice"]["height"]
    assert len(arrows) == 3 and len(cells) == 6
    for key in ("collection", "notice", "help"):
        before, after = cells["@current:" + key], cells["@proposed:" + key]
        assert before["owner"] == after["owner"] == key
        assert before["y"] == after["y"] == rows[key]["y"]
        assert before["height"] == after["height"] == rows[key]["height"]
        arrow = arrows["@change:" + key]
        start, end = arrow["points"]
        assert arrow["head"] == "filled" and start[1] == end[1] == before["y"] + before["height"] / 2
        assert before["x"] + before["width"] < start[0] < end[0] < after["x"]
    # Pair by identity even when the proposals are in reverse order.
    lines = source.read_text().splitlines()
    proposals = [line for line in lines if " proposed " in line and line.startswith("item ")]
    interleaved = scratch / "interleaved.diagram"
    interleaved.write_text("\n".join([line for line in lines if line not in proposals] + proposals[::-1]) + "\n")
    assert render(tool, interleaved, scratch / "interleaved") == (rows, arrows, cells)
    # A single verbose row prompts an editorial comparison, without changing
    # strict readability thresholds or flagging the following shorter row.
    verbose = scratch / "verbose.diagram"
    verbose.write_text(source.read_text().replace(proposals[0], "item collection proposed " +
                                                 "Readers can open a locker with their code. " * 4))
    folder = scratch / "verbose"
    render(tool, verbose, folder)
    hints = json.loads(subprocess.check_output([tool, "assess", folder / "reading-profile.json",
        folder / "diagram.svg", folder / "diagram.json", "--width", "640", "--hints"], text=True))
    prompt, = [p for p in hints["review_prompts"] if p["kind"] == "comparison-row-density"]
    assert prompt["id"] == "collection" and prompt["lines"]["proposed"] > 4
    for name, extra, message in (("duplicate", proposals[0], "duplicate proposed"),
                                 ("unknown", "item collection later Unclear", "expected comparison slot"),
                                 ("incomplete", "item fees topic Fees", "missing current")):
        invalid = scratch / f"{name}.diagram"
        invalid.write_text("\n".join([*lines, extra]) + "\n")
        failure = draw(tool, invalid, scratch / name)
        assert failure.returncode and message in failure.stderr and f":{len(lines)+1}:" in failure.stderr, failure
        assert not (scratch / name).exists()

    source = sources / "strategy-roadmap.diagram"
    rows, arrows, cells = render(tool, source, scratch / "roadmap")
    assert [t["text"] for t in rows["@columns"]["texts"]] == ["Workstream", "Now", "Next", "Later"]
    assert not arrows and len(cells) == 7
    assert "@later:notice" not in cells and "@now:help" not in cells
    assert rows["collection"]["height"] > rows["notice"]["height"]
    for key in ("collection", "notice", "help"):
        assert cells["@next:" + key]["x"] == cells["@next:collection"]["x"]
        assert cells["@next:" + key]["y"] == rows[key]["y"]
        assert cells["@next:" + key]["owner"] == key
    assert cells["@now:collection"]["x"] < cells["@next:notice"]["x"] < cells["@later:help"]["x"]
    folder = scratch / "roadmap"
    hints = json.loads(subprocess.check_output([tool, "assess", folder / "reading-profile.json",
        folder / "diagram.svg", folder / "diagram.json", "--width", "640", "--hints"], text=True))
    prompt, = [p for p in hints["review_prompts"] if p["kind"] == "roadmap-row-density"]
    assert prompt["id"] == "collection" and prompt["lines"]["now"] > 4
    for name, extra, message in (("repeat", "item help next Duplicate", "duplicate next"),
                                 ("wrong", "item help current Old", "expected roadmap slot"),
                                 ("unnamed", "item spare later Decide", "missing workstream"),
                                 ("empty", "item spare workstream Spare", "missing a now, next or later item")):
        invalid = scratch / f"{name}.diagram"
        invalid.write_text(source.read_text().rstrip() + "\n" + extra + "\n")
        failure = draw(tool, invalid, scratch / name)
        assert failure.returncode and message in failure.stderr, failure
        assert not (scratch / name).exists()

    swot, _, _ = render(tool, sources / "strategy-swot.diagram", scratch / "swot")
    strength = swot["@slot-strength"]
    weakness = swot["@slot-weakness"]
    opportunity = swot["@slot-opportunity"]
    threat = swot["@slot-threat"]
    assert strength["x"] == opportunity["x"] < weakness["x"] == threat["x"]
    assert strength["y"] == weakness["y"] < opportunity["y"] == threat["y"]
    assert [text["id"] for text in strength["texts"]] == ["@heading", "catalogue", "coaches"]
    assert [text["id"] for text in threat["texts"]] == ["@heading", "outages", "prices"]

    forces, arrows, _ = render(
        tool, sources / "strategy-five-forces.diagram", scratch / "forces"
    )
    middle = forces["@slot-rivalry"]
    assert forces["@slot-entrant"]["x"] == middle["x"] == forces["@slot-substitute"]["x"]
    assert forces["@slot-entrant"]["y"] < middle["y"] < forces["@slot-substitute"]["y"]
    assert forces["@slot-supplier"]["y"] == middle["y"] == forces["@slot-buyer"]["y"]
    assert forces["@slot-supplier"]["x"] < middle["x"] < forces["@slot-buyer"]["x"]
    assert {arrow["source"] for arrow in arrows.values()} == {
        "@slot-entrant", "@slot-substitute", "@slot-supplier", "@slot-buyer"
    }
    assert {arrow["target"] for arrow in arrows.values()} == {"@slot-rivalry"}

    pestle, _, _ = render(tool, sources / "strategy-pestle.diagram", scratch / "pestle")
    assert {key[6:] for key in pestle if key.startswith("@slot-")} == {
        "political", "economic", "social", "technological", "legal", "environmental"
    }
    assert pestle["@slot-legal"]["texts"][1]["id"] == "privacy"
    assert pestle["@slot-environmental"]["texts"][2]["id"] == "recycling"

    ansoff, _, _ = render(tool, sources / "strategy-ansoff.diagram", scratch / "ansoff")
    expected = {
        "penetration": "more-branches",
        "product-development": "mobile-loans",
        "market-development": "colleges",
        "diversification": "gear-lending",
    }
    for slot, entry in expected.items():
        assert ansoff["@slot-" + slot]["texts"][1]["id"] == entry
    assert ansoff["@slot-penetration"]["y"] < ansoff["@slot-market-development"]["y"]
    assert ansoff["@slot-market-development"]["x"] < ansoff["@slot-diversification"]["x"]
    assert {ansoff[f"@axis-{i}"]["label"] for i in range(1, 5)} == {
        "Existing products", "New products", "Existing markets", "New markets"
    }

    portfolio, _, points = render(tool, sources / "strategy-bcg.diagram", scratch / "bcg")
    plot = {text["id"]: text for text in portfolio["@portfolio"]["texts"]}
    x_zero = plot["@share-3"]["point"][0]
    x_parity = plot["@share-2"]["point"][0]
    y_threshold = plot["@growth-2"]["point"][1]
    y_top = plot["@growth-1"]["point"][1]
    assert math.isclose(float(plot["@growth-2"]["text"]), 10.0)
    assert "high to low" in plot["@share-axis"]["text"]
    top_growth = float(plot["@growth-1"]["text"])
    values = {
        "mobile-checkout": (1.6, 19.0, "Stars"),
        "equipment-loans": (0.52, 15.0, "Question marks"),
        "desk-lending": (2.4, 5.0, "Cash cows"),
        "locker-control": (0.3, -2.0, "Pets"),
    }
    key = {text["id"]: text["text"] for text in portfolio["@portfolio-key"]["texts"]}
    for index, (entry, (share, growth, quadrant)) in enumerate(values.items(), 1):
        mark = points[entry]
        expected_x = x_zero + share * (x_parity - x_zero)
        expected_y = y_threshold + (growth - 10.0) * (y_top - y_threshold) / (top_growth - 10.0)
        assert math.isclose(mark["x"] + mark["width"] / 2.0, expected_x, abs_tol=0.003)
        assert math.isclose(mark["y"] + mark["height"] / 2.0, expected_y, abs_tol=0.003)
        assert key[f"@values-{index}"].endswith(quadrant)


def check_strategy_suite(tool, sources, scratch):
    matrix = sources / "strategy-matrix.diagram"
    rows, arrows, cells = render(tool, matrix, scratch / "matrix")
    assert not arrows and len(cells) == 8
    assert [t["text"] for t in rows["@columns"]["texts"]] == [
        "Option", "Reader access", "What it needs", "Open question"]
    assert cells["@access:locker"]["x"] == cells["@access:desk"]["x"]
    assert rows["locker"]["height"] > rows["desk"]["height"]
    # Slot names can be prefixes of each other. Textual zero and an
    # unreported cost mean different things. Do not slide later values left.
    custom = scratch / "custom.diagram"
    custom.write_text("""diagram 2 strategy
template matrix
title label="Choose a trial"
item columns slot=id label="Option"
item columns slot=cost label="Cost"
item columns slot=cost-1 label="First year cost"
item columns slot=owner label="Owner"
item columns slot=test label="Test"
item a slot=cost-1 label="0"
item b slot=id label="Trial B"
item b slot=cost label="Unknown"
item a slot=id label="Trial A"
item a slot=owner label="Library"
""")
    rows, _, cells = render(tool, custom, scratch / "custom")
    assert rows["a"]["y"] < rows["b"]["y"] and "@cost:a" not in cells
    assert cells["@cost:b"]["x"] < cells["@cost-1:a"]["x"] < cells["@owner:a"]["x"]
    assert any(t["text"] == "0" for t in rows["a"]["texts"])
    # A 256-byte rendered cell ID has room for the two separators.
    long_id = "a" * 240
    boundary = scratch / "boundary.diagram"
    boundary.write_text(custom.read_text().replace("item a ", f"item {long_id} ")
                        .replace("slot=cost-1", "slot=firstyearcoins"))
    _, _, cells = render(tool, boundary, scratch / "boundary")
    assert f"@firstyearcoins:{long_id}" in cells
    boundary.write_text(boundary.read_text().replace("slot=firstyearcoins", "slot=firstyearcoins2"))
    rejected = scratch / "overflow"
    failure = draw(tool, boundary, rejected)
    assert failure.returncode and "254 characters combined" in failure.stderr and not rejected.exists(), failure
    case = sources / "strategy-outside-in.diagram"
    hypothesis = scratch / "hypothesis.diagram"
    hypothesis.write_text("\n".join(line for line in case.read_text().splitlines()
                                    if not line.startswith("item hours action ")) + "\n")
    rows, arrows, cells = render(tool, hypothesis, scratch / "hypothesis")
    assert not arrows and "@action:hours" not in cells and "@action:notices" in cells
    assert cells["@observation:hours"]["x"] < cells["@hypothesis:hours"]["x"] < cells["@test:hours"]["x"]

    journey = sources / "strategy-transformation.diagram"
    rows, arrows, cells = render(tool, journey, scratch / "transformation")
    assert not arrows and not cells
    assert rows["@destination"]["x"] > rows["@today"]["x"]
    assert rows["@destination"]["y"] < rows["@today"]["y"]
    assert rows["@destination"]["label"] == "Collect books after closing"
    assert {name for name, row in rows.items() if row["shape"] == "transformation-milestone"} == {
        "@now:collection", "@next:collection", "@later:collection", "@now:notice",
        "@next:notice", "@next:help", "@later:help"}
    assert len({rows[key]["drawing"]["stroke"] for key in ("collection", "notice", "help")}) == 3
    # Reconstruct the actual marker and connection coordinates from normalised
    # curves. Each segment starts on the previous one, even without a dot.
    arrival = rows["@arrival"]
    curves = arrival["drawing"]["detail"]
    ends = [p[1]*arrival["width"] for p in curves if p[0] == "L"]
    assert len(ends) == 3 and min(b-a for a, b in zip(ends, ends[1:])) > 10
    for i, stream in enumerate(("collection", "notice", "help")):
        previous = rows[stream]
        for phase in ("now", "next", "later"):
            key = phase + ":" + stream
            node = rows.get("@" + key) or rows["@guide-" + key]
            path = node["drawing"]["detail"]
            assert node["x"] == previous["x"] + previous["width"]
            prior = previous["drawing"]["detail"][-1]
            assert prior[0] == "C" and path[0][0] == "M"
            assert math.isclose(previous["y"] + prior[-1]*previous["height"],
                                node["y"] + path[0][-1]*node["height"], abs_tol=1e-5)
            if node["shape"] == "transformation-milestone":
                dot = node["drawing"]["outline"]
                assert sum(p[0] == "C" for p in dot) == 4
                assert dot[0][2]*node["height"] + node["y"] - node["texts"][-1]["point"][1] > 13
            else:
                assert node["label"] == "" and not node.get("texts")
            previous = node
        assert math.isclose(arrival["y"] + curves[3*i][2]*arrival["height"],
                            previous["y"] + path[-1][-1]*previous["height"], abs_tol=1e-5)

    for num, (base, extra, error) in enumerate((
            ("template matrix", "item a value X", "at least two matrix columns"),
            ("template matrix\nitem columns id Option", "item columns id Title", "duplicate matrix column"),
            ("template matrix\nitem columns id Option\nitem columns qty Qty", "item a price Extra", "expected matrix slot"),
            ("template matrix\nitem columns id Option\nitem columns qty Qty\nitem a id New", "item columns b Late", "before the first row"),
            ("template outside-in\nitem a observation Symptom", "item a hypothesis Maybe", "missing test"),
            ("template transformation\nitem a workstream Trial", "item a now Start", "slot destination"),
            ("template transformation\nitem goal destination Goal", "item goal destination Again", "duplicate destination"),
            ("template transformation\nitem goal destination Goal\n" + "\n".join(
                f"item {s} workstream {s}\nitem {s} now Start" for s in "abcd"), "item e workstream Fifth", "up to four"))):
        source = scratch / f"wrong-{num}.diagram"
        source.write_text(f"diagram 1 strategy\ntitle Trial\n{base}\n{extra}\n")
        target = source.with_suffix("")
        failure = draw(tool, source, target)
        assert failure.returncode and error in failure.stderr and not target.exists(), failure


def check_archimate(tool, sources, scratch):
    model = sources / "archimate-library.diagram"
    default, default_spans, _ = render(tool, model, scratch / "service-delivery")
    support, support_spans, _ = render(
        tool, model, scratch / "application-support", "application-support"
    )
    for view in ("service-delivery", "application-support"):
        target = scratch / view
        saved = json.loads((target / "brief.json").read_text(encoding="utf-8"))
        assert saved["selected_view"] == view and len(saved["reading_questions"]) == 3
        lookup = subprocess.run([tool, "brief", "--source", model, "--view", view, "--geometry", target / "diagram.json"],
                                text=True, capture_output=True, check=True)
        assert json.loads(lookup.stdout) == saved
    service_questions = json.loads((scratch / "service-delivery/brief.json").read_text())["reading_questions"]
    support_questions = json.loads((scratch / "application-support/brief.json").read_text())["reading_questions"]
    assert len(set(service_questions) & set(support_questions)) == 1
    assert set(default) == {"service-delivery", "branch", "assistant", "checkout", "lending"}
    assert set(support) == {
        "application-support", "eligibility", "release", "circulation", "checkout", "lending"
    }
    for shared in ("checkout", "lending"):
        assert (default[shared]["shape"], default[shared]["label"]) == (
            support[shared]["shape"], support[shared]["label"]
        )
    expected = (
        (default_spans, {
            "branch-assistant": ("branch", "assistant", "assigns", "solid", "filled"),
            "assistant-checkout": ("assistant", "checkout", "assigns", "solid", "filled"),
            "checkout-lending": ("checkout", "lending", "realizes", "dashed", "none"),
        }),
        (support_spans, {
            "checkout-lending": ("checkout", "lending", "realizes", "dashed", "none"),
            "release-circulation": ("release", "circulation", "realizes", "dashed", "none"),
            "eligibility-checkout": ("eligibility", "checkout", "serves", "solid", "open"),
            "eligibility-circulation": ("eligibility", "circulation", "serves", "solid", "open"),
        }),
    )
    for spans, relationships in expected:
        assert {key for key in spans if not key.startswith("@")} == set(relationships)
        for id_, attributes in relationships.items():
            span = spans[id_]
            assert tuple(span[key] for key in ("source", "target", "label", "line", "head")) == attributes
            if span["label"] == "realizes":
                first, second, base = [spans[f"@triangle-{id_}-{part}"]["points"] for part in "abc"]
                assert first[1] == second[0] and second[1] == base[0] and base[1] == first[0]
    for id_ in ("branch-assistant", "assistant-checkout"):
        source, target = default_spans[id_]["points"]
        assert source[1] == target[1], (id_, source, target)
    serving = support_spans["eligibility-circulation"]["target_offset"]
    realizing = support_spans["release-circulation"]["target_offset"]
    assert serving[1] < realizing[1], (serving, realizing)
    explicit = render(tool, model, scratch / "explicit-default", "service-delivery")
    assert explicit[:2] == (default, default_spans)


def check_errors(tool, sources, scratch):
    invalid = (
        ("strategy-swot", "item catalogue strength", "item catalogue internal", "internal", "swot slot"),
        ("strategy-ansoff", "option colleges existing new", "option colleges existing mature", "mature",
         "expected existing or new market"),
        ("strategy-bcg", "plot locker-control 0.3 -2", "plot locker-control -0.3 -2", "-0.3",
         "relative market share"),
        ("strategy-bcg", "plot locker-control 0.3 -2", "plot locker-control 0.3 -101", "-101",
         "market growth percentage"),
        ("archimate-library", "relationship checkout-lending realization checkout lending",
         "relationship checkout-lending realization lending checkout", "realization",
         "unsupported ArchiMate triple service realization process"),
        ("archimate-library", "relationship eligibility-checkout serving eligibility checkout",
         "relationship eligibility-checkout assignment circulation checkout", "assignment",
         "unsupported ArchiMate triple application-component assignment process"),
        ("archimate-library", "show application-support release",
         "show application-support eligibility", "eligibility", "duplicate view member"),
        ("archimate-library", "show application-support circulation\n", "", "release-circulation",
         "must show both endpoint elements"),
    )
    for index, (example, old, new, field, message) in enumerate(invalid):
        code = (sources / (example + ".diagram")).read_text(encoding="utf-8")
        offset = code.index(old)
        code = code.replace(old, new, 1)
        source = scratch / f"invalid-{index}.diagram"
        source.write_text(code, encoding="utf-8")
        if not new:
            offset = code.index(f"show application-support {field}")
        line = code.count("\n", 0, offset) + 1
        column = code.splitlines()[line - 1].index(field) + 1
        output = scratch / f"rejected-{index}"
        run = draw(tool, source, output)
        assert run.returncode and f":{line}:{column}: " in run.stderr and message in run.stderr, run
        assert not (output / "diagram.svg").exists() and not (output / "diagram.json").exists()

    run = draw(
        tool, sources / "archimate-library.diagram", scratch / "unknown-view", "service-deliver"
    )
    assert run.returncode and "unknown ArchiMate view 'service-deliver'" in run.stderr, run


def main():
    tool, package, scratch = (Path(value).resolve() for value in sys.argv[1:])
    scratch.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=scratch) as temporary:
        sources = package / "examples" / "business"
        check_strategy(tool, sources, Path(temporary))
        check_strategy_suite(tool, sources, Path(temporary))
        check_archimate(tool, sources, Path(temporary))
        check_errors(tool, sources, Path(temporary))
    print("RXDIAGRAM_STRATEGY_ARCHIMATE_OK")


if __name__ == "__main__":
    main()
