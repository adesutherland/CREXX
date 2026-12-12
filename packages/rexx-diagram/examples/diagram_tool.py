#!/usr/bin/env python3
"""Author, inspect and revise cREXX diagrams locally. Use guide for authoring and review instructions."""

import argparse
import json
import subprocess
import sys

import diagram_edits
import diagram_export
import diagram_guide
import diagram_language
import diagram_miro
import diagram_shared
import diagram_improve
import diagram_reading
import diagram_scan
import diagram_uml
from uml_views import CHART_VIEWS


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    if argv and argv[0] in diagram_shared.PROOF_COMMANDS:
        try:
            return subprocess.run(diagram_shared.portable_command(*argv)).returncode
        except (OSError, ValueError) as error:
            print(json.dumps({"error": str(error)}, ensure_ascii=False), file=sys.stderr)
            return 1

    parser = argparse.ArgumentParser(description=__doc__, prog="crexx-diagram",
                                     epilog="Use crexx-diagram --syntaxhighlight for the optional v2 DSLSH parser.")
    commands = parser.add_subparsers(dest="command", required=True)
    for module in (diagram_scan, diagram_edits, diagram_reading, diagram_improve, diagram_uml, diagram_export,
                   diagram_guide, diagram_language, diagram_shared, diagram_miro):
        module.bind(commands)
    describe = commands.add_parser("discover", help="List commands, parameters and edit examples as JSON.")

    def discover(_args):
        return {
            "version": 1,
            "coordinates": "world points, x right, y down; display measurements in CSS pixels",
            "commands": {name: command.format_help() for name, command in commands.choices.items()},
            "edit_fields": {**diagram_edits.EDIT_FIELDS, "rebind": ["id", "source_port and/or target_port"]},
            "source_versions": {"1": "positional declarations", "2": "named fields, models and view selection"},
            "editor_parser": {"command": "crexx-diagram --syntaxhighlight", "source_version": 2,
                              "build_target": "rexx_diagram_highlight"},
            "versioned_help": "crexx-diagram guide syntax KIND --version 2 --json",
            "layout_modes": {"reroute": "keep working positions", "refine": "apply pins, relations and preferences",
                             "reflow": "compute fresh automatic placement"},
            "objectives": list(diagram_improve.METRICS),
            "uml_kinds": list(diagram_uml.VIEWS),
            "business_kinds": list(diagram_uml.BUSINESS_VIEWS),
            "chart_kinds": list(CHART_VIEWS),
            "c4_kinds": list(diagram_uml.C4_VIEWS),
            "edit_example": {"edits": [{"op": "move", "id": "ledger", "dx": 36, "dy": 0}], "layout": "reroute"},
            "polish_guides_example": {
                "guides": [{"id": "left-column", "anchor": "left", "reference": "ledger", "members": ["dispatch"]}],
            },
            "improvement_example": {
                "version": 1, "task": "Follow the two incoming lines separately.",
                "objective": {"metric": "arrival_separation", "id": "ledger"},
                "intent": {"kind": "graph", "purpose": "Trace how a released order reaches the ledger.",
                           "priority_path": ["release-ledger"], "rationale": "The reader is auditing the release event."},
                "protect_routes": {"dispatch-ledger": 24},
            },
        }
    describe.set_defaults(handler=discover)
    args = parser.parse_args(argv)
    try:
        result = args.handler(args)
        if isinstance(result, str):
            sys.stdout.write(result)
        else:
            print(json.dumps(result, ensure_ascii=False, indent=2, allow_nan=False))
    except (OSError, ValueError) as exc:
        report = {"error": str(exc)}
        if getattr(exc, "diagnostics", None):
            report["diagnostics"] = exc.diagnostics
        print(json.dumps(report, ensure_ascii=False), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
