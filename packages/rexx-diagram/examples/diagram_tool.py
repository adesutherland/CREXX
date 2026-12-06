#!/usr/bin/env python3
"""Read, inspect and revise cREXX diagrams locally. Commands write JSON to stdout."""

import argparse
import json
import sys

import diagram_edits
import diagram_improve
import diagram_reading
import diagram_scan


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, prog="crexx-diagram")
    commands = parser.add_subparsers(dest="command", required=True)
    for module in (diagram_scan, diagram_edits, diagram_reading, diagram_improve):
        module.bind(commands)
    describe = commands.add_parser("discover", help="List commands, parameters and edit examples as JSON.")

    def discover(_args):
        return {
            "version": 1,
            "coordinates": "world points, x right, y down; display measurements in CSS pixels",
            "commands": {name: command.format_help() for name, command in commands.choices.items()},
            "edit_fields": {**diagram_edits.EDIT_FIELDS, "rebind": ["id", "source_port and/or target_port"]},
            "layout_modes": {"reroute": "keep working positions", "refine": "apply pins, relations and preferences",
                             "reflow": "compute fresh automatic placement"},
            "objectives": list(diagram_improve.METRICS),
            "edit_example": {"edits": [{"op": "move", "id": "ledger", "dx": 36, "dy": 0}], "layout": "reroute"},
            "improvement_example": {
                "version": 1, "task": "Follow the two incoming lines separately.",
                "objective": {"metric": "arrival_separation", "id": "ledger"},
                "protect_routes": {"dispatch-ledger": 24},
            },
        }
    describe.set_defaults(handler=discover)
    args = parser.parse_args(argv)
    try:
        result = args.handler(args)
        print(json.dumps(result, ensure_ascii=False, indent=2, allow_nan=False))
    except (OSError, ValueError) as exc:
        print(json.dumps({"error": str(exc)}, ensure_ascii=False), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
