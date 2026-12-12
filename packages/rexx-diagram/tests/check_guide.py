"""Check that the configured command teaches diagram selection and source authoring."""

import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


def check(tool, scratch):
    def invoke(*args):
        return subprocess.run([tool, *args], cwd=scratch, check=True, capture_output=True, text=True, timeout=20).stdout

    assert "guide" in invoke("--help")
    discovery = json.loads(invoke("discover"))
    assert discovery["version"] == 1 and "edit_fields" in discovery
    assert all(topic in discovery["commands"]["guide"] for topic in ("skill", "kinds", "suite", "review", "syntax"))

    guide = json.loads(invoke("guide", "--json"))
    entries = guide["kinds"]
    catalogue = json.loads(invoke("guide", "kinds", "--json"))
    assert json.loads(invoke("guide", "--json", "kinds")) == catalogue
    assert entries == catalogue["kinds"] and catalogue["selection_questions"]
    skill = invoke("guide", "skill")
    assert skill == guide["skill"]["markdown"] and "name: crexx-diagram-review" in skill
    assert "crexx-diagram brief" in skill and "intended size" in skill
    assert skill in invoke("guide")
    assert "crexx-diagram guide suite [CASE]" in guide["commands"]
    suite = json.loads(invoke("guide", "suite", "--json"))
    assert suite["case"] is None and suite["markdown"] == invoke("guide", "suite")
    assert suite["cases"] == ["current", "diligence", "investment", "rollout", "delivery", "external", "alternatives"]
    assert "## diligence" not in suite["markdown"] and "`diligence`" in suite["markdown"]
    rollout = invoke("guide", "suite", "rollout")
    assert "Now, Next and Later" in suite["markdown"]
    assert "Referral/roadmap.diagram" in rollout and "blank phases" in rollout
    assert "Combine cases" in suite["markdown"]
    assert "relative share" in invoke("guide", "suite", "alternatives")
    assert "Five Forces" in invoke("guide", "suite", "external")
    diligence = json.loads(invoke("guide", "--json", "suite", "diligence"))
    assert diligence["case"] == "diligence" and diligence["markdown"] == invoke("guide", "suite", "diligence")
    assert diligence["markdown"].startswith("## diligence\n")
    assert "### Cases" not in diligence["markdown"] and "## alternatives" not in diligence["markdown"]
    assert "Referral/strategy-gaps.model" in diligence["markdown"]
    templates = {"swot", "five-forces", "pestle", "ansoff", "bcg", "comparison", "roadmap",
                 "matrix", "outside-in"}
    assert discovery["c4_kinds"] == ["c4-context", "c4-container", "c4-component", "c4-code",
                                      "c4-landscape", "c4-dynamic", "c4-deployment"]
    assert discovery["chart_kinds"] == ["chart-pie", "chart-bar", "chart-line"]
    assert "--mark" in discovery["commands"]["inspect"]
    expected = {*discovery["uml_kinds"], *discovery["business_kinds"], *discovery["c4_kinds"],
                *discovery["chart_kinds"], "graph", "swimlane",
                *(f"strategy-{template}" for template in templates)}
    assert set(entries) == expected
    known_review = json.loads(invoke("guide", "--json", "review", "strategy"))
    assert known_review["selector"] == "strategy" and known_review["preserve"]
    catalogue_text = invoke("guide", "kinds")
    for selector, entry in entries.items():
        review = json.loads(invoke("guide", "review", selector, "--json"))
        assert "every title, label, message and caption" in review["polish"]
        assert "conditions, exceptions, quantities and outcomes" in review["polish"]
        if selector == "graph":
            assert "dogleg" in review["polish"] and "same connector style" in review["polish"]
        assert f"`{selector}`" in catalogue_text and entry["choose_when"] in catalogue_text
        guide_for_kind = json.loads(invoke("guide", "syntax", selector, "--json"))
        source = guide_for_kind["example"]["source"]
        lines = source.splitlines()
        kind = entry["source_kind"]
        assert guide_for_kind["selector"] == selector and guide_for_kind["source_kind"] == kind
        assert lines[0] == guide_for_kind["header"] == f"diagram 1 {kind}"
        assert guide_for_kind["reference"]["markdown"].strip()
        assert "Source conventions" in guide_for_kind["conventions"]["markdown"]
        if "template" in entry:
            assert f"template {entry['template']}" in lines
        if selector == "swimlane":
            assert "layout auto" in lines and any(line.startswith("lane ") for line in lines)

    text = invoke("guide", "syntax", "swimlane")
    assert "inside NODE LANE" in text and "## Working example" in text
    sample = invoke("guide", "syntax", "swimlane", "--example")
    assert sample.rstrip() in text
    source_path = scratch / "checkout.diagram"
    source_path.write_text(sample, encoding="utf-8")
    assert json.loads(invoke("check", source_path))["syntax"] == "valid"
    drawing = json.loads(invoke("draw", source_path, "rendered"))
    assert drawing["kind"] == "activity" and (scratch / drawing["svg"]).is_file()
    selected = json.loads(invoke("brief", "--kind", "swimlane", "--source", source_path))
    assert selected["review_selector"] == "swimlane" and selected["review_command"].endswith("review swimlane")
    assert json.loads(invoke("brief", "--kind", "strategy-bcg"))["reading_questions"] == entries["strategy-bcg"]["questions"]

    for args, message in (((), "required"), (("unsupported",), "Unknown diagram kind")):
        result = subprocess.run([tool, "guide", "syntax", *args], cwd=scratch, capture_output=True, text=True, timeout=20)
        assert result.returncode and message in result.stderr and not result.stdout
    for args in (("guide", "review", "unsupported"), ("guide", "suite", "unsupported"),
                 ("brief", "--kind", "strategy-ansoff", "--source", source_path)):
        result = subprocess.run([tool, *args], cwd=scratch, capture_output=True, text=True, timeout=20)
        assert result.returncode and "error" in json.loads(result.stderr) and not result.stdout


if __name__ == "__main__":
    tool = Path(sys.argv[1]).resolve()
    with TemporaryDirectory() as work:
        check(tool, Path(work))
    print("RXDIAGRAM_GUIDE_OK")
