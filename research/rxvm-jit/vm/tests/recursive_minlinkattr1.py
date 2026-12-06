"""Check direct MINLINKATTR1 and its boxed growth and fault fallback."""

import csv
import os
from pathlib import Path
import sys
import tempfile

from hot_signals import execute, require, same_execution


def main():
    assembler, stock, jit = sys.argv[1:]
    env = {key: value for key, value in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    expected = "PASS: MINLINKATTR1 growth, aliases and fault continuation\n"
    with tempfile.TemporaryDirectory(prefix="rxvm minlinkattr1 ") as directory:
        image = Path(directory) / "minlinkattr1.rxbin"
        source = Path(__file__).with_suffix(".rxas")
        assembled = execute([assembler, "-n", "-o", image, source], env)
        require(assembled.returncode == 0, assembled)
        reference = execute([stock, image], env)
        profile = image.with_suffix(".csv")

        for enabled in (False, True):
            options = dict(env, CREXX_RXVM_JIT="recursive", CREXX_RXVM_JIT_HOT_THRESHOLD="2",
                           CREXX_RXVM_JIT_RECURSIVE_PROCEDURE="walk",
                           CREXX_RXVM_JIT_RECURSIVE_DIRECT_ROOT="1",
                           CREXX_RXVM_JIT_PROFILE=str(profile))
            if enabled:
                options["CREXX_RXVM_JIT_RECURSIVE_MINLINKATTR1"] = "1"
            same_execution(reference, execute([jit, image], options))
            with profile.open(newline="") as stream:
                sites = [row for row in csv.DictReader(stream) if row["compiled"] == "1"]
            require(len(sites) == 1 and sites[0]["procedure"] == "walk"
                    and int(sites[0]["entries"]) > 0, sites)
            row = sites[0]
            walk = int(row["procedure_pc"])
            standard, shared = walk + 7, walk + 16
            require((reference.returncode, reference.stdout, reference.stderr) ==
                    (0, f"range origin={standard}\n{expected}", ""), reference)
            exits = dict(entry.split("=") for entry in row["general_exits_by_pc"].split("|"))
            if enabled:
                # The helper counter includes boxed RETs in this leaf body.
                returns = int(row["general_returns"])
                growth = int(row["general_helper_operations"]) - returns
                require(row["general_helper_nodes"] == "2"
                        and returns == 4 and growth == 3
                        and row["signals"] == "2"
                        and exits == {f"helper-signal@{standard}": "2"}, row)
            else:
                require(row["general_helper_nodes"] == row["signals"] == "0"
                        and exits == {f"layout@{standard}": "3", f"layout@{shared}": "1",
                                      f"overflow@{standard}": "1"}, row)


if __name__ == "__main__":
    main()
