#!/usr/bin/env python3
"""Syntax-check the compiler-selected RXVM core with the all-inline panel."""

import argparse
import json
from pathlib import Path
import shlex
import subprocess


def syntax_command(build):
    cache = (build / "CMakeCache.txt").read_text()
    key = "CREXX_DEFAULT_VM_CORE_OBJECT_TARGET:INTERNAL="
    target = next((line[len(key):] for line in cache.splitlines() if line.startswith(key)), "")
    if target not in {"rxbvm_core_objects", "rxtvm_core_objects"}:
        raise ValueError("CMake did not record a compiler-selected VM core")

    entries = json.loads((build / "compile_commands.json").read_text())
    matches = []
    for entry in entries:
        if Path(entry["file"]).name != "rxvmintp.c":
            continue
        command = entry.get("arguments") or shlex.split(entry["command"])
        if "-o" in command and f"{target}.dir" in Path(command[command.index("-o") + 1]).parts:
            matches.append((command, entry["directory"]))
    if len(matches) != 1:
        raise ValueError("expected one VM core compile command from a single-config GNU-style build")

    command, directory = matches[0]
    panel = "-DCREXX_VM_HANDLER_PANEL="
    if sum(arg.startswith(panel) for arg in command) != 1 or "-c" not in command:
        raise ValueError("compile command has no unambiguous cREXX handler panel")
    syntax_only = []
    args = iter(command)
    for arg in args:
        if arg in {"-o", "-MF", "-MT", "-MQ"}:
            next(args)
        elif arg.startswith(panel):
            syntax_only.append(panel + "0")
        elif arg not in {"-c", "-MD", "-MMD", "-MP"}:
            syntax_only.append(arg)
    return [*syntax_only, "-fsyntax-only"], directory


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="single-config CMake build with compile commands exported")
    args = parser.parse_args()
    try:
        command, directory = syntax_command(args.build)
        result = subprocess.run(command, cwd=directory, check=False)
    except (OSError, ValueError) as error:
        parser.exit(2, f"{error}\n")
    if result.returncode == 0:
        print("PASS: compiler-selected RXVM core syntax with all handlers inline")
    return result.returncode


if __name__ == "__main__":
    raise SystemExit(main())
