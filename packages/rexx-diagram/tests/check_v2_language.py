"""Exercise named syntax, stable repairs and conversion through public readers."""

import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


EXAMPLES = Path(__file__).resolve().parents[1] / "examples"
PALETTE = (
    "service.diagram",
    "uml/object.objects",
    "uml/sequence.sequence",
    "uml/component.uml",
    "uml/activity.uml",
    "business/gantt.diagram",
    "business/archimate-library.diagram",
    "astronomy-shop/c4-dynamic.diagram",
    "astronomy-shop/charts/line.diagram",
)


def invoke(tool, *args, success=True):
    run = subprocess.run([tool, *args], capture_output=True, encoding="utf-8", timeout=45)
    assert (run.returncode == 0) == success, (args, run.returncode, run.stdout, run.stderr)
    return run.stdout if success else json.loads(run.stderr)


def draw(tool, source, directory):
    result = json.loads(invoke(tool, "draw", source, directory))
    return json.loads(Path(result["geometry"]).read_text(encoding="utf-8"))


def check_named_fields(tool, directory):
    model = directory / "shop.model"
    model.write_text('model 2 shop\ncomponent publisher label="Publication"\n', encoding="utf-8")
    source = directory / "view.diagram"
    quoted = r'desc="café \"été\" \\ // visible"'
    body = f'diagram 2 graph\nuse "shop.model"\nshow publisher {quoted} xx=111\n'
    source.write_text(body + '''show publisher y=1 y=2
show publisher desc="unfinished
// Recovery must continue to a later independent declaration.
show publisher another-field=2
''', encoding="utf-8")
    report = invoke(tool, "check", source, success=False)["diagnostics"]
    assert [item["line"] for item in report] == [3, 4, 5, 7], report
    typo, duplicate, quote, later = report
    line = body.splitlines()[2]
    assert (typo["code"], typo["token"], typo["repair"]) == ("UNKNOWN_FIELD", "xx", "x"), typo
    assert (typo["column"], typo["end_column"]) == (line.index("xx") + 1, line.index("xx") + 3), typo
    assert typo["path"] == str(source.resolve())
    assert duplicate["code"] == "DUPLICATE_FIELD" and duplicate["related"][0]["column"] == 16
    assert quote["code"] == "INVALID_DECLARATION" and later["code"] == "UNKNOWN_FIELD"
    source.write_text(body.replace("xx=111", "x=111"), encoding="utf-8")
    assert json.loads(invoke(tool, "check", source))["syntax"] == "valid"
    alternate = directory / "alternate.diagram"
    alternate.write_text(f'diagram 2 graph\nuse "shop.model"\nshow publisher x=111 {quoted}\n', encoding="utf-8")
    geometry = draw(tool, source, directory / "first")
    reordered = draw(tool, alternate, directory / "reordered")
    assert geometry["nodes"] == reordered["nodes"] and geometry["edges"] == reordered["edges"]

    palette = directory / "palette.diagram"
    palette.write_text("diagram 2 graph\nport publisher side=east fraction=0.3\n", encoding="utf-8")
    missing, = invoke(tool, "check", palette, success=False)["diagnostics"]
    assert (missing["code"], missing["expected"], missing["line"]) == ("MISSING_FIELD", "name=id", 2), missing

    mixed = directory / "mixed.diagram"
    mixed.write_text('diagram 2 graph\nhead emit type=filled\nuse "shop.model"\n', encoding="utf-8")
    problem, = invoke(tool, "check", mixed, success=False)["diagnostics"]
    assert (problem["code"], problem["token"], problem["line"]) == ("MIXED_GRAPH_SOURCE", "use", 3), problem


def check_conversion(tool, directory):
    for index, name in enumerate(PALETTE):
        original = EXAMPLES / name
        named = directory / f"named-{index}{original.suffix}"
        converted = invoke(tool, "convert", original)
        assert converted.startswith("diagram 2 "), name
        named.write_text(converted, encoding="utf-8")
        assert json.loads(invoke(tool, "check", named))["syntax"] == "valid", name
        expected = draw(tool, original, directory / f"v1-{index}")
        drawing = json.loads(invoke(tool, "draw", named, directory / f"v2-{index}"))
        assert json.loads(Path(drawing["geometry"]).read_text(encoding="utf-8")) == expected, name
        replay = json.loads(invoke(tool, "placed-replay", drawing["placed"], directory / f"replay-{index}"))
        for artifact in ("geometry", "svg", "placed"):
            assert Path(replay[artifact]).read_bytes() == Path(drawing[artifact]).read_bytes(), (name, artifact)

    literal = directory / "literal.sequence"
    literal.write_text(r'''sequence 1
participant shop The "Shop" \ cafe // Note
participant buyer Buyer
call order buyer shop Read "α" \ reports
''', encoding="utf-8")
    named = directory / "literal-v2.sequence"
    source = invoke(tool, "convert", literal)
    assert r'label="The \"Shop\" \\ cafe // Note"' in source
    assert r'label="Read \"α\" \\ reports" order=1' in source
    named.write_text(source, encoding="utf-8")
    assert draw(tool, literal, directory / "literal-v1") == draw(tool, named, directory / "literal-v2")



def check_remapped_notation_errors(tool, directory):
    c4 = directory / "bad-c4.diagram"
    endpoint = 'relationship purchase label="Café α" to=missing from-side=east from=shopper to-side=west'
    body = '\n'.join((
        'diagram 2 c4-context',
        'system shop label="Shop" // the lowered source carries the comment on its own line',
        'pin shop y=0 x=242',
        'description shop desc="Runs the shop"',
        'person shopper label="Shopper"',
        'pin shopper x=0 y=0',
        'description shopper desc="Buys telescopes"',
        '// The positional renderer reports a column in its own field order.',
        endpoint,
        '',
    ))
    c4.write_text(body, encoding="utf-8")
    checked, = invoke(tool, "check", c4, success=False)["diagnostics"]
    drawn, = invoke(tool, "draw", c4, directory / "invalid-c4", success=False)["diagnostics"]
    assert checked == drawn, (checked, drawn)
    assert checked["path"] == str(c4.resolve()) and checked["line"] == 9
    assert (checked["code"], checked["token"]) == ("D10_NOTATION_REFERENCE", "missing")
    assert (checked["column"], checked["end_column"]) == (endpoint.index("missing") + 1, endpoint.index("missing") + 8)

    sequence = directory / "bad-sequence.sequence"
    message = 'call request label="Café α" to=absent order=1 from=reader'
    sequence.write_text(f'diagram 2 sequence\nparticipant reader label="Reader"\n{message}\n', encoding="utf-8")
    problem, = invoke(tool, "check", sequence, success=False)["diagnostics"]
    column = message.index("absent") + 1
    assert (problem["code"], problem["line"], problem["column"], problem["end_column"]) == (
        "D10_NOTATION_REFERENCE", 3, column, column + len("absent"))



def check_guide(tool, directory):
    for kind in ("graph", "sequence", "gantt", "component", "chart-line", "model"):
        guide = json.loads(invoke(tool, "guide", "syntax", kind, "--version", "2", "--json"))
        assert guide["version"] == 2 and guide["declarations"]
        if kind != "model":
            assert guide["placed_export"]["artifact"] == "diagram.placed"
        example = directory / f"guide-{kind}.diagram"
        example.write_text(guide["example"]["source"], encoding="utf-8")
        assert json.loads(invoke(tool, "check", example))["syntax"] == "valid", kind
    gantt = directory / "guide-gantt.diagram"
    gantt.write_text(gantt.read_text(encoding="utf-8") + "pin release x=50\n", encoding="utf-8")
    problem, = invoke(tool, "check", gantt, success=False)["diagnostics"]
    assert problem["code"] == "D10_PROTECTED_AXIS" and "calendar dates" in problem["expected"]


if __name__ == "__main__":
    executable = Path(sys.argv[1]).resolve()
    with TemporaryDirectory() as scratch:
        directory = Path(scratch)
        check_named_fields(executable, directory)
        check_conversion(executable, directory)
        check_remapped_notation_errors(executable, directory)
        check_guide(executable, directory)
    print("RXDIAGRAM_V2_LANGUAGE_OK")
