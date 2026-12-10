"""Compare live DSLSH edits to crexx-diagram check on the Astronomy Shop detail."""

import argparse
from dataclasses import dataclass, replace
import json
import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory
from typing import Optional


PACKAGE = Path(__file__).resolve().parents[1]
SHOP = PACKAGE / "examples/astronomy-shop/shared"
ORIGINAL = 'show publisher desc="Encodes the completed order"'
DESCRIPTION = '"Encode la commande café 東京 🔭"'
LABEL = '"Order publisher"'
HEALTHY = f"show publisher desc={DESCRIPTION} x=111 label={LABEL}"
ERROR = 51  # DSLSH CB_ERROR is the printable character '3'.
NODE = re.compile(
    r'^ *Node: type=\d+ \(([^)]+)\), pos=(\d+), len=(\d+), sev=(\d+)'
    r'(?:, text="(.*?)")?\n(?: +Message: ([^\n]*)\n)?',
    flags=re.MULTILINE | re.DOTALL,
)


@dataclass(frozen=True)
class Node:
    category: str
    position: int
    length: int
    severity: int
    text: Optional[str]
    message: Optional[str]


def editor_session(tester, tool, source, edits):
    commands = ["STATUS", "DUMP_AST"]
    for edit in edits:
        commands.extend((edit, "STATUS", "DUMP_AST"))
    commands.append("QUIT")
    env = os.environ.copy()
    # The tester adds -d --syntaxhighlight and accepts a bare executable name.
    env["PATH"] = os.pathsep.join((str(tool.parent), env.get("PATH", os.defpath)))
    run = subprocess.run(
        [tester, "-p", tool.name, "-s", source.name], cwd=source.parent, env=env,
        input="\n".join(commands) + "\n", capture_output=True, encoding="utf-8", timeout=45,
    )
    assert run.returncode == 0, (run.returncode, run.stdout[-2000:], run.stderr[-3000:])
    sections = re.split(r"^STATUS: (\w+)\n", run.stdout, flags=re.MULTILINE)[1:]
    assert sections[::2] == ["ACTIVE"] * (len(edits) + 1), (sections[::2], run.stderr[-3000:])
    snapshots = []
    for dump in sections[1::2]:
        nodes = []
        for match in NODE.finditer(dump):
            kind, pos, size, severity, text, message = match.groups()
            nodes.append(Node(kind, int(pos), int(size), int(severity), text, message))
        assert nodes, dump[:2000]
        snapshots.append(nodes)
    return snapshots


def cli_check(tool, source, valid):
    run = subprocess.run([tool, "check", source], capture_output=True, encoding="utf-8", timeout=30)
    if valid:
        assert run.returncode == 0, run
        result = json.loads(run.stdout)
        assert (result["syntax"], result["version"]) == ("valid", 2), result
        return None
    assert run.returncode == 1, run
    diagnostic, = json.loads(run.stderr)["diagnostics"]
    assert diagnostic.pop("path") == str(source.resolve()), diagnostic
    return diagnostic


def line_tokens(nodes, source, line, expected):
    lines = source.splitlines(keepends=True)
    start = sum(map(len, lines[:line]))
    column = 0
    observed = []
    for kind, spelling in expected:
        column = lines[line].index(spelling, column)
        end = column + len(spelling)
        matches = [node for node in nodes if (node.position, node.length, node.text) ==
                   (start + column, len(spelling), spelling)]
        assert len(matches) == 1, (line + 1, column + 1, kind, spelling, matches)
        node = matches[0]
        assert node.category == kind, (line + 1, column + 1, kind, node)
        observed.append({"category": node.category, "text": node.text, "position": node.position,
                         "line": line + 1, "column": column + 1, "end_column": end + 1,
                         "severity": node.severity})
        column = end
    return observed


def check_diagnostic(nodes, source, path, cli):
    # DSLSH displays the severity on the leaf that owns the highlighted source.
    marked = [node for node in nodes if node.severity == ERROR]
    assert not any(node.category == "INTERNAL_ERROR" for node in nodes), nodes
    if cli is None:
        assert not marked, marked
        return None
    assert len(marked) == 1, marked
    error = marked[0]
    line_start = sum(map(len, source.splitlines(keepends=True)[:cli["line"] - 1]))
    start = line_start + cli["column"] - 1
    size = cli["end_column"] - cli["column"]
    assert (error.position, error.length, error.text) == (start, size, cli["token"]), (error, cli)
    assert source[start:start + size] == error.text, (source[start:start + size], error)
    editor = json.loads(error.message)
    assert editor.pop("path") == path.name, editor
    assert editor == cli, (editor, cli)
    return {"editor": {"category": error.category, "position": error.position, "length": error.length,
                       "severity": error.severity, "diagnostic": editor}, "cli": cli}


def check_shop(tester, tool, work):
    example = SHOP / "detail.diagram"
    model = SHOP / "shop.model"
    example_bytes, model_bytes = example.read_bytes(), model.read_bytes()
    original = example_bytes.decode("utf-8")
    assert original.count(ORIGINAL) == 1, example
    valid = original.replace(ORIGINAL, HEALTHY)
    source = work / example.name
    source.write_bytes(valid.encode("utf-8"))
    (work / model.name).write_bytes(model_bytes)

    lines = valid.splitlines()
    row = lines.index(HEALTHY)
    field = HEALTHY.index("x=111")
    quote = HEALTHY.rindex('"')
    typo = HEALTHY[:field] + "x" + HEALTHY[field:]
    unfinished = HEALTHY[:quote] + HEALTHY[quote + 1:]
    edits = (f"INSERT {row} {field} x", f"DELETE {row} {field} 1",
             f"DELETE {row} {quote} 1", f'INSERT {row} {quote} "')
    snapshots = editor_session(tester, tool, source, edits)
    # parser_tester looks up leaf text in the editor's line buffer for DUMP_AST.
    # A physical LF has no stored line text. Compare its actual parser metadata
    # and range, and compare both metadata and displayed text on all other nodes.
    def restored_tree(nodes):
        return [replace(node, text=None) if node.category == "LEXER_WHITESPACE"
                and valid[node.position:node.position + node.length] == "\n" else node for node in nodes]

    assert restored_tree(snapshots[0]) == restored_tree(snapshots[2]) == restored_tree(snapshots[4]), (
        "valid AST changed after correcting an edit")
    assert source.read_bytes() == valid.encode("utf-8"), "the editor modified the disk source"

    comment_line = next(i for i, line in enumerate(lines) if line.startswith("//"))
    import_line = lines.index('use "shop.model"')
    following_line = lines.index("show kafka")
    states = []
    for index, (state, text, nodes) in enumerate(zip(
        ("initial", "unknown_field", "field_corrected", "unfinished_string", "string_corrected"),
        (HEALTHY, typo, HEALTHY, unfinished, HEALTHY), snapshots,
    )):
        current = valid.replace(HEALTHY, text)
        cli_source = work / f"{state}.diagram"
        cli_source.write_bytes(current.encode("utf-8"))
        diagnostic = cli_check(tool, cli_source, valid=text == HEALTHY)
        if text != HEALTHY:
            if text == typo:
                expected = ("UNKNOWN_FIELD", field + 1, field + 3, "xx", "x",
                            "unknown field xx on show. Use x=111")
            else:
                opening_quote = HEALTHY.index(LABEL)
                expected = ("INVALID_DECLARATION", opening_quote + 1, opening_quote + 2, '"', "",
                            "close the quoted value and escape literal quotes and backslashes")
            assert diagnostic["line"] == row + 1, diagnostic
            keys = ("code", "column", "end_column", "token", "repair", "message")
            assert tuple(diagnostic[key] for key in keys) == expected, diagnostic

        tokens = line_tokens(nodes, current, row, (
            ("LEXER_KEYWORD", "show"), ("LEXER_IDENTIFIER", "publisher"),
            ("LEXER_CONSTANT_IDENTIFIER", "desc"), ("LEXER_OPERATOR_ASSIGN", "="),
            ("LEXER_STRING_LITERAL", DESCRIPTION),
            ("LEXER_CONSTANT_IDENTIFIER", "xx" if text == typo else "x"),
            ("LEXER_OPERATOR_ASSIGN", "="), ("LEXER_NUMBER_LITERAL", "111"),
            ("LEXER_CONSTANT_IDENTIFIER", "label"), ("LEXER_OPERATOR_ASSIGN", "="),
            ("LEXER_UNKNOWN", '"') if text == unfinished else ("LEXER_STRING_LITERAL", LABEL),
        ))
        comment, = line_tokens(nodes, current, comment_line, (("LEXER_COMMENT", lines[comment_line]),))
        line_tokens(nodes, current, import_line, (("LEXER_KEYWORD", "use"), ("LEXER_STRING_LITERAL", '"shop.model"')))
        following = line_tokens(nodes, current, following_line, (
            ("LEXER_KEYWORD", "show"), ("LEXER_IDENTIFIER", "kafka"),
        ))
        states.append({"state": state, "edit": edits[index - 1] if index else None, "status": "ACTIVE",
                       "line": row + 1, "source_line": text, "tokens": tokens, "comment": comment,
                       "following_declaration": following,
                       "diagnostic": check_diagnostic(nodes, current, source, diagnostic)})

    assert (work / model.name).read_bytes() == model_bytes, "the editor modified the imported model"
    assert (example.read_bytes(), model.read_bytes()) == (example_bytes, model_bytes), "the example changed"
    return {"fixture": example.relative_to(PACKAGE).as_posix(), "states": states,
            "source_and_model_unchanged": True}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("parser_tester", type=Path, help="external DSLSH parser_tester executable")
    parser.add_argument("tool", type=Path, help="configured crexx-diagram executable")
    parser.add_argument("--json", action="store_true", help="show verified token ranges and diagnostics")
    args = parser.parse_args()
    with TemporaryDirectory(prefix="crexx-diagram-dslsh-") as temporary:
        evidence = check_shop(args.parser_tester.resolve(), args.tool.resolve(), Path(temporary))
    if args.json:
        print(json.dumps(evidence, ensure_ascii=False, indent=2))
    else:
        print("RXDIAGRAM_DSLSH_OK")


if __name__ == "__main__":
    main()
