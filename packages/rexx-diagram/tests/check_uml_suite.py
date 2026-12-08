"""Exercise purpose briefs, the fourteen readers and purpose-led improvement through the local command."""

import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

PACKAGE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PACKAGE / "examples"))
from diagram_edits import read_json
from diagram_reading import Drawing, connector_review, validate_profile
from diagram_curve_geometry import Primitive
from uml_views import VIEWS


def invoke(cli, *args, fails=False):
    run = subprocess.run([str(cli), *map(str, args)], text=True, capture_output=True, timeout=45)
    if fails:
        assert run.returncode and "error" in json.loads(run.stderr), (args, run)
        return
    if run.returncode:
        raise AssertionError(f"{args[0]} failed: {run.stderr}")
    return json.loads(run.stdout)


def check(directory):
    cli = directory.parent.parent / "bin/crexx-diagram"
    choices = invoke(cli, "brief", "--purpose", "Decide which view to draw for circulation staff")
    assert choices["available_views"] == invoke(cli, "guide", "kinds", "--json")["kinds"] and len(VIEWS) == 14
    assert len(set(choices["selection_questions"])) >= 3
    index = (directory / "index.html").read_text(encoding="utf-8")
    for kind in VIEWS:
        folder = directory / kind
        model = read_json(folder / "diagram.json")
        context = read_json(folder / "brief.json")
        source = next(folder.glob("source.*"))
        assert context == invoke(cli, "brief", "--source", source, "--geometry", folder / "diagram.json")
        assert context["kind"] == kind and context["purpose"] and context["audience"]
        assert len(set(context["reading_questions"])) >= 3 and context["source_evidence"]
        assert set(context["model"]["owners"]) == {obj["id"] for key in ("nodes","containers") for obj in model.get(key, [])}
        assert f'href="#{kind}"' in index and f'src="{kind}/diagram.svg"' in index
        profile = read_json(folder / "reading-profile.json")
        validate_profile(profile)
        drawing = Drawing(folder / "diagram.svg", folder / "diagram.json", profile)
        assert drawing.labels and profile["notation"] == kind
    with TemporaryDirectory() as tmp:
        scratch = Path(tmp)
        state = directory / "state-machine"
        crop = scratch / "withdraw.svg"
        detail = invoke(cli, "inspect", state / "diagram.svg", "--span", "withdraw", "--output", crop)
        assert detail["selection"]["span_ids"] == ["withdraw"] and crop.is_file()
        assert {owner["id"] for owner in detail["owners"]} == {"available", "retired"}
        assert detail["spans"][0]["label"] == "withdraw [damaged]"
        missing = scratch / "missing.svg"
        invoke(cli, "inspect", state / "diagram.svg", "--span", "unknown", "--output", missing, fails=True)
        assert not missing.exists()
        # The inspector, edits and browser reader must all follow the curved
        # transition; an endpoint-to-endpoint chord misses its midpoint.
        profile = read_json(state / "reading-profile.json")
        profile.update(path=["cancelled"], connector_preferences={"cancelled": "elbow"})
        validate_profile(profile)
        drawing = Drawing(state / "diagram.svg", state / "diagram.json", profile)
        advice, = connector_review(drawing, profile)
        assert advice["style"] == "curved" and advice["preference_match"] is False
        parts, = drawing.routes["cancelled"].parts
        assert len(parts) == 4
        px, py = Primitive(1, parts).point(.5)
        hit = invoke(cli, "inspect", state / "diagram.svg", "--rect", px-1, py-1, 2, 2, "--output", scratch / "curve.svg")
        assert "cancelled" in hit["selection"]["span_ids"]
        cx, cy = [(a + b)/2 for a, b in zip(parts[0], parts[-1])]
        miss = invoke(cli, "inspect", state / "diagram.svg", "--rect", cx-1, cy-1, 2, 2, "--output", scratch / "chord.svg")
        assert "cancelled" not in miss["selection"]["span_ids"]
        for kind in ("state-machine", "communication"):
            folder = directory / kind
            result_dir = scratch / kind
            invoke(cli, "render", folder / "diagram.json", result_dir)
            assert read_json(result_dir / "diagram.json")["spans"] == read_json(folder / "diagram.json")["spans"]
        communication = directory / "communication"
        profile = read_json(communication / "reading-profile.json")
        drawing = Drawing(communication / "diagram.svg", communication / "diagram.json", profile)
        spacing = {note["id"]: note for note in connector_review(drawing, profile)}
        assert {k: v["link"] for k,v in spacing.items()} == {
            "request":"counter", "receipt":"counter", "create":"record", "stored":"record"}
        assert all(0 < n["arrow_midpoint_to_link_line_pt"] < 15 for n in spacing.values())
        source = PACKAGE / "examples/print-proof.json"
        cases = (
            ("Explain how a cleared proof reaches the press", "production operator", "release-press"),
            ("Trace the archive copy of the checked artwork", "records auditor", "art-archive"),
        )
        for i, (purpose, audience, edge) in enumerate(cases):
            spec = {"version": 1, "task": purpose, "objective": {"metric": "route_length", "id": edge},
                    "intent": {"purpose": purpose, "audience": audience, "kind": "graph",
                               "rationale": f"The {audience} needs the handoff at the end of this route.",
                               "priority_path": [edge]}, "candidates": []}
            task = scratch / "task.json"
            task.write_text(json.dumps(spec), encoding="utf-8")
            report = invoke(cli, "improve", source, task, scratch / f"case-{i}")
            assert report["intent"] == spec["intent"] and report["selected_index"] == 0
        spec["intent"]["priority_path"] = ["release-press"]
        task.write_text(json.dumps(spec), encoding="utf-8")
        invoke(cli, "improve", source, task, scratch / "invalid", fails=True)
        assert not (scratch / "invalid").exists()
        invalid = scratch / "bad.uml"
        invalid.write_text("uml 1 class\nparticipant customer\n", encoding="utf-8")
        invoke(cli, "uml", invalid, scratch / "rejected", fails=True)
        assert not (scratch / "rejected").exists()
        invoke(cli, "brief", "--source", directory / "class/source.uml", "--kind", "timing", fails=True)
    print("RXDIAGRAM_UML_SUITE_OK")


if __name__ == "__main__":
    check(Path(sys.argv[1]).resolve())
