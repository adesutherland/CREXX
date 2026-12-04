"""Compare both outlined STOI helpers with the stock handler and its exits."""

import csv
import os
from pathlib import Path
import sys
import tempfile

from hot_signals import execute, require, same_execution


EXPECTED = (0, "PASS: STOI values, aliases, components and conversion errors\n", "")


def main():
    assembler, stock, jit = sys.argv[1:]
    env = {key: value for key, value in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory(prefix="rxvm stoi ") as directory:
        image = Path(directory) / "stoi.rxbin"
        source = Path(__file__).with_suffix(".rxas")
        assembled = execute([assembler, "-n", "-o", image, source], env)
        require(assembled.returncode == 0, assembled)
        reference = execute([stock, image], env)
        require((reference.returncode, reference.stdout, reference.stderr) == EXPECTED,
                reference)

        for mode in (None, "canonical", "fast"):
            profile = image.with_suffix(".csv")
            options = dict(env, CREXX_RXVM_JIT="recursive", CREXX_RXVM_JIT_HOT_THRESHOLD="2",
                           CREXX_RXVM_JIT_RECURSIVE_PROCEDURE="convert",
                           CREXX_RXVM_JIT_RECURSIVE_DIRECT_ROOT="1",
                           CREXX_RXVM_JIT_PROFILE=str(profile))
            if mode:
                options["CREXX_RXVM_JIT_GENERAL_STOI"] = mode
            same_execution(reference, execute([jit, image], options))
            with profile.open(newline="") as stream:
                sites = [row for row in csv.DictReader(stream) if row["compiled"] == "1"]
            require(len(sites) == 1 and sites[0]["procedure"] == "convert"
                    and int(sites[0]["entries"]) > 0, sites)
            row = sites[0]
            root = int(row["procedure_pc"])
            exits = dict(entry.split("=") for entry in row["general_exits_by_pc"].split("|"))
            if mode:
                # Every invalid input runs through all three forms. The
                # two-register fault site also covers the aliased call.
                require(row["general_helper_nodes"] == "2" and row["signals"] == "18"
                        and exits == {f"helper-signal@{root + 4}": "12",
                                      f"helper-signal@{root + 9}": "6"}, row)
            else:
                require(row["general_helper_nodes"] == row["signals"] == "0"
                        and set(exits) == {f"unsupported@{root + 4}",
                                           f"unsupported@{root + 9}"}, row)


if __name__ == "__main__":
    main()
