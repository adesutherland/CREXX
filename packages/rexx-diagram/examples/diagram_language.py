"""Expose the Rexx diagram source vocabulary and version conversion."""

import json
import re
import subprocess
from pathlib import Path

from diagram_edits import runtime_path


class LanguageError(ValueError):
    """A source failure with the same details as the Rexx reader."""

    def __init__(self, details):
        self.details = details
        reports = details.get("diagnostics", [])
        self.diagnostics = reports
        if reports:
            text = "\n".join(
                f"{item['path']}:{item['line']}:{item['column']}: [{item['code']}] {item['message']}"
                for item in reports
            )
        else:
            text = details.get("error", "Diagram source could not be read")
        super().__init__(text)


def run(action, argument, *, report_errors=True):
    vm = runtime_path(None, "DIAGRAM_RXVM")
    image = runtime_path(None, "DIAGRAM_UML_IMAGE_DIR") / "diagram_v2_tool-linked.rxbin"
    try:
        result = subprocess.run([vm, image, "-a", action, str(argument)], capture_output=True,
                                encoding="utf-8", timeout=90)
    except subprocess.TimeoutExpired as exc:
        raise ValueError(f"Rexx diagram {action} timed out while reading {argument}") from exc
    if result.returncode:
        try:
            details = json.loads(result.stdout)
        except json.JSONDecodeError:
            reason = result.stderr.strip() or result.stdout.strip()
            raise ValueError(reason or f"Rexx diagram {action} failed with exit status {result.returncode}") from None
        if report_errors:
            raise LanguageError(details)
    return result.stdout


def convert(path):
    return run("convert", Path(path).resolve())


def route(path):
    return run("route", Path(path).resolve()).strip()


def lower(path):
    return run("lower", Path(path).resolve())


def lower_with_spans(path):
    return json.loads(run("lower-map", Path(path).resolve()))


def remap_notation_error(error, lowered_path, source, mapping):
    """Report the original named field that produced a positional renderer error."""
    path = str(Path(lowered_path).resolve())
    match = re.search(rf"{re.escape(path)}:(\d+):(?:(\d+):)?[ 	]*(.*)", str(error))
    if match is None:
        return error
    line = int(match[1])
    records = mapping["lines"]
    if line < 1 or line > len(records) or not records[line - 1]:
        return error
    fields = records[line - 1]["fields"]
    message = match[3]
    field = fields[0]
    if match[2]:
        column = int(match[2])
        field = next((item for item in fields if item["column"] <= column < item["end_column"]), field)
    else:
        quoted = [item for item in fields[1:] if item["token"] and f"'{item['token']}'" in message]
        if len(quoted) == 1:
            field = quoted[0]

    source = str(Path(source).resolve())
    token = field["token"]
    diagnostic = {"code": "D10_NOTATION", "path": source, **field["origin"], "token": token,
                  "expected": "a valid declaration for this notation", "repair": "", "message": message}
    if message.lower().startswith("unknown "):
        diagnostic.update(code="D10_NOTATION_REFERENCE", expected="a declared reference",
                          repair=f"Declare or correct {token}")
    elif message.lower().startswith("duplicate "):
        diagnostic.update(code="D10_NOTATION_DUPLICATE", expected="one declaration per ID",
                          repair=f"Distinguish or remove the repeated {token}")
        for record in reversed(records[:line - 1]):
            if not record or record["fields"][0]["token"] != fields[0]["token"]:
                continue
            previous = next((item for item in record["fields"][1:]
                             if item["field"] == field["field"] and item["token"] == token), None)
            if previous:
                diagnostic["related"] = [{"path": source, **previous["origin"]}]
                break
    elif message.lower().startswith("expected "):
        diagnostic["expected"] = message[len("expected "):].partition(";")[0]
    return LanguageError({"diagnostics": [diagnostic]})


def diagnostics(path):
    return json.loads(run("check", Path(path).resolve(), report_errors=False))


def schema(kind):
    return json.loads(run("schema", kind))


def bind(commands):
    command = commands.add_parser("convert", help="Convert a version 1 diagram to canonical named version 2 source.")
    command.add_argument("source", type=Path)
    command.set_defaults(handler=lambda args: convert(args.source))
