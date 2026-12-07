"""Exercise purpose briefs, the fourteen readers and purpose-led improvement through the local command."""

import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

PACKAGE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PACKAGE / "examples"))
from diagram_edits import read_json
from diagram_reading import Drawing, validate_profile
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
    assert set(choices["available_views"]) == set(VIEWS) and len(VIEWS) == 14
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
