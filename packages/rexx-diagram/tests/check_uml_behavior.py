"""Check native SVG and geometry from the editable Rexx behavioral UML sources."""

import argparse
import json
import math
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET


SVG = "{http://www.w3.org/2000/svg}"


def run(vm, image, source, output):
    output.mkdir()
    return subprocess.run(
        [str(vm), str(image), "-a", str(source), str(output)],
        capture_output=True,
        text=True,
        check=False,
    )


def artifacts(path):
    geometry = json.loads((path / "diagram.json").read_text(encoding="utf-8"))
    svg = ET.parse(path / "diagram.svg").getroot()
    nodes = {node["id"]: node for node in geometry["nodes"]}
    spans = {span["id"]: span for span in geometry["spans"]}
    assert len(nodes) == len(geometry["nodes"])
    assert len(spans) == len(geometry["spans"])
    assert svg.tag == SVG + "svg"
    assert not geometry["edges"]
    for id_, node in nodes.items():
        group = svg.find(f"./{SVG}g[@data-id='{id_}']")
        assert group is not None and group.attrib["data-shape"] == node["shape"]
    for id_, span in spans.items():
        group = svg.find(f"./{SVG}g[@data-span-id='{id_}']")
        assert group is not None
        path_element = group.find(SVG + "path")
        assert ("marker-end" in path_element.attrib) == (span["head"] != "none")
        assert ("stroke-dasharray" in path_element.attrib) == (span["line"] != "solid")
        label = group.find(SVG + "text")
        assert (label.text if label is not None else "") == span["label"]
    return geometry, svg, nodes, spans


def relation(span, source, target, label, line="solid", head="filled"):
    assert (span["source"], span["target"], span["label"], span["line"], span["head"]) == (
        source, target, label, line, head
    ), span


def check_use_case(geometry, svg, nodes, spans):
    frame, = geometry["containers"]
    assert (frame["id"], frame["label"]) == ("lending", "Library lending")
    frame_svg = svg.find(f"./{SVG}g[@data-id='lending']")
    assert frame_svg.find(SVG + "title").text == "Library lending"
    for name in ("member", "librarian"):
        actor = nodes[name]
        assert actor["shape"] == "actor"
        assert actor["parent"] is None and len(actor["drawing"]["detail"]) >= 6
        assert actor["texts"][0]["text"] == actor["label"]
    for name in ("borrow", "check", "hold", "return"):
        use_case = nodes[name]
        assert use_case["shape"] == "use-case"
        assert use_case["parent"] == "lending"
        assert [part[0] for part in use_case["drawing"]["outline"]] == ["M", "C", "C", "C", "C", "Z"]
        assert frame["x"] < use_case["x"] < use_case["x"] + use_case["width"] < frame["x"] + frame["width"]
    relation(spans["request-borrow"], "member", "borrow", "", head="none")
    relation(spans["verify-member"], "borrow", "check", "«include»", "dashed", "open")
    relation(spans["copy-unavailable"], "hold", "borrow", "«extend» [copy unavailable]", "dashed", "open")


def check_flow_controls(nodes, spans, decision, successful, denied):
    assert nodes["start"]["shape"] == "initial"
    assert nodes["end"]["shape"] == "final"
    assert [part[0] for part in nodes["end"]["drawing"]["outline"]].count("M") == 3
    for id_, shape in ((decision, "decision"), ("finish", "merge")):
        assert nodes[id_]["shape"] == shape
        assert nodes[id_]["drawing"]["outline"] == [
            ["M", 0.5, 0], ["L", 1, 0.5], ["L", 0.5, 1], ["L", 0, 0.5], ["Z"]
        ]
    assert spans[successful]["label"] == "[eligible]"
    assert spans[denied]["label"] == "[restricted]"
    relation(spans["complete"], "finish", "end", "")


def check_activity(_geometry, _svg, nodes, spans):
    check_flow_controls(nodes, spans, "eligible", "can-borrow", "cannot-borrow")
    assert nodes["scan"]["shape"] == "action"
    relation(spans["read-card"], "scan", "eligible", "")
    relation(spans["cannot-borrow"], "eligible", "explain", "[restricted]")
    relation(spans["issued"], "issue", "finish", "")
    relation(spans["explained"], "explain", "finish", "")


def check_state_machine(_geometry, _svg, nodes, spans):
    assert nodes["available"]["shape"] == nodes["borrowed"]["shape"] == "state"
    relation(spans["catalogued"], "start", "available", "")
    relation(spans["checkout"], "available", "borrowed", "checkout [eligible] / set due date")
    relation(spans["returned"], "borrowed", "awaiting", "check in [hold exists] / notify member")
    relation(spans["withdraw"], "available", "retired", "withdraw [damaged]")
    relation(spans["remove"], "retired", "end", "remove record")


def check_communication(_geometry, _svg, nodes, spans):
    assert all(node["shape"] == "participant" for node in nodes.values())
    assert nodes["desk"]["texts"][0]["style"] == "underline"
    relation(spans["counter"], "member", "desk", "", head="none")
    relation(spans["record"], "desk", "ledger", "", head="none")
    relation(spans["request"], "member", "desk", "1: request loan", head="open")
    relation(spans["create"], "desk", "ledger", "1.1: record checkout", head="open")
    relation(spans["stored"], "ledger", "desk", "1.2: confirm loan", head="open")
    relation(spans["receipt"], "desk", "member", "2: issue receipt", head="open")
    assert spans["create"]["points"][0][1] < spans["record"]["points"][0][1] < spans["stored"]["points"][0][1]
    assert spans["create"]["points"][0][0] < spans["create"]["points"][1][0]
    assert spans["stored"]["points"][0][0] > spans["stored"]["points"][1][0]


def check_interaction_overview(_geometry, _svg, nodes, spans):
    check_flow_controls(nodes, spans, "result", "eligible", "restricted")
    for id_ in ("eligibility", "checkout", "explain"):
        node = nodes[id_]
        assert node["shape"] == "interaction"
        assert len(node["drawing"]["detail"]) == 4
        assert [part["text"] for part in node["texts"]] == ["ref", node["label"]]
    relation(spans["begin"], "start", "eligibility", "")
    relation(spans["eligible"], "result", "checkout", "[eligible]")
    relation(spans["restricted"], "result", "explain", "[restricted]")


def check_timing(_geometry, _svg, nodes, spans, dispatch=8):
    axis = nodes["time"]
    assert axis["shape"] == "timing-axis"
    assert [text["text"] for text in axis["texts"]] == ["Time (days)", "0", "2", str(dispatch), "10", "12"]
    relation(spans["uml-axis-time"], "time", "time", "", head="open")
    assert nodes["copy"]["shape"] == nodes["reminder"]["shape"] == "timing-lifeline"
    assert [text["text"] for text in nodes["copy"]["texts"]] == ["Copy status", "On loan", "Available"]
    assert [text["text"] for text in nodes["reminder"]["texts"]] == ["Reminder status", "Sent", "Queued", "Idle"]
    origin = spans["uml-tick-0"]["points"][0][0]
    end = spans["uml-tick-12"]["points"][0][0]

    def time_x(day):
        return origin + day * (end - origin) / 12

    for id_, owner, level, start, finish in (
        ("copy-start", "copy", "available", 0, 2),
        ("checkout", "copy", "loan", 2, 10),
        ("checkin", "copy", "available", 10, 12),
        ("reminder-start", "reminder", "idle", 0, 2),
        ("schedule", "reminder", "queued", 2, dispatch),
        ("dispatch", "reminder", "sent", dispatch, 10),
        ("reset", "reminder", "idle", 10, 12),
    ):
        span = spans[id_]
        relation(span, owner, owner, "", head="none")
        (x1, y1), (x2, y2) = span["points"]
        assert math.isclose(x1, time_x(start)) and math.isclose(x2, time_x(finish))
        assert y1 == y2 == spans[level]["points"][0][1]
        if start:
            step = spans[f"uml-step-{id_}"]
            assert step["points"][0][0] == step["points"][1][0] == x1
            assert step["points"][0][1] != step["points"][1][1] == y1


CASES = {
    "use-case": (
        check_use_case,
        ("[copy unavailable]", "[no circulating copy]"),
        ("copy-unavailable", "«extend» [no circulating copy]"),
        ("include verify-member borrow check", "include verify-member member check", "must connect two use cases"),
    ),
    "activity": (
        check_activity,
        ("[restricted]", "[requires renewal]"),
        ("cannot-borrow", "[requires renewal]"),
        ("eligible explain [restricted]", "eligible explain restricted", "needs a [guard]"),
    ),
    "state-machine": (
        check_state_machine,
        ("[eligible] / set due date", "[eligible] / schedule return"),
        ("checkout", "checkout [eligible] / schedule return"),
        ("withdraw available retired", "withdraw available start", "initial cannot have incoming arrows"),
    ),
    "communication": (
        check_communication,
        ("1.1 record desk", "1.3 record desk"),
        ("create", "1.3: record checkout"),
        ("1.1 record desk", "1.1 record member", "sender must be an endpoint"),
    ),
    "interaction-overview": (
        check_interaction_overview,
        ("0 3 Check out a copy", "0 3 Confirm checkout"),
        ("checkout", "Confirm checkout"),
        ("eligible result checkout", "eligible result missing", "unknown node 'missing'"),
    ),
    "timing": (
        check_timing,
        ("dispatch reminder 8 sent", "dispatch reminder 7 sent"),
        None,
        ("dispatch reminder 8 sent", "dispatch reminder 8 loan", "belongs to a different lifeline"),
    ),
}


def render_success(vm, image, source, output):
    process = run(vm, image, source, output)
    assert process.returncode == 0 and "RXDIAGRAM_UML_OK" in process.stdout, process
    return artifacts(output)


def check_cases(source_root, vm, image, existing):
    with tempfile.TemporaryDirectory(prefix="crexx-uml-behavior-") as temporary:
        work = Path(temporary)
        for kind, (check, edit, expected, invalid) in CASES.items():
            source = source_root / "examples" / "uml" / f"{kind}.uml"
            original = (
                artifacts(existing / kind) if existing
                else render_success(vm, image, source, work / kind)
            )
            check(*original)
            content = source.read_text(encoding="utf-8")
            old, new = edit
            assert content.count(old) == 1
            edited = work / f"{kind}-edited.uml"
            edited.write_text(content.replace(old, new), encoding="utf-8")
            changed = render_success(vm, image, edited, work / f"{kind}-edited")
            assert original[2].keys() == changed[2].keys()
            assert {id_ for id_ in original[3] if not id_.startswith("uml-tick-")} == {
                id_ for id_ in changed[3] if not id_.startswith("uml-tick-")
            }
            assert original[0] != changed[0]
            if kind == "timing":
                check(*changed, dispatch=7)
            elif kind == "interaction-overview":
                id_, label = expected
                assert changed[2][id_]["texts"][1]["text"] == label
            else:
                id_, label = expected
                assert changed[3][id_]["label"] == label

            old, new, diagnostic = invalid
            assert content.count(old) == 1
            failed = work / f"{kind}-invalid.uml"
            failed.write_text(content.replace(old, new), encoding="utf-8")
            line = content[:content.index(old)].count("\n") + 1
            output = work / f"{kind}-invalid"
            process = run(vm, image, failed, output)
            assert process.returncode != 0 and "RXDIAGRAM_UML_OK" not in process.stdout, process
            assert f"{failed}:{line}: " in process.stdout and diagnostic in process.stdout, process
            assert list(output.iterdir()) == []


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source_root", type=Path, help="rexx-diagram package directory")
    parser.add_argument("rxvm", type=Path)
    parser.add_argument("linked_image", type=Path)
    parser.add_argument("artifacts", nargs="?", type=Path, help="optional gallery root")
    args = parser.parse_args()
    check_cases(args.source_root, args.rxvm, args.linked_image, args.artifacts)
    print("RXDIAGRAM_UML_BEHAVIOR_CHECK_OK")


if __name__ == "__main__":
    main()
