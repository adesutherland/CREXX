"""Check ITOS variants across genuine, borrowed VM call frames."""

import os
from pathlib import Path
import sys
import tempfile

from general_loop import assemble, rows
from hot_signals import execute, require, same_execution


def main():
    assembler, stock, jit = sys.argv[1:]
    env = {key: value for key, value in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    expected = (0, "PASS: ITOS integer limits, aliases and frame numeric context\n", "")
    with tempfile.TemporaryDirectory(prefix="rxvm integer formatting ") as folder:
        root = Path(folder)
        image = root / "itos.rxbin"
        assemble(assembler, Path(__file__).with_suffix(".rxas"), image, env)
        reference = execute([stock, image], env)
        require((reference.returncode, reference.stdout, reference.stderr) == expected, reference)

        variants = {"canonical": {}, "small": {"CREXX_RXVM_JIT_GENERAL_SMALL_ITOS": "1"},
                    "wide": {"CREXX_RXVM_JIT_GENERAL_WIDE_ITOS": "1"}}
        for mode, variant in variants.items():
            profile = root / f"itos-{mode}.csv"
            options = dict(env, **variant, CREXX_RXVM_JIT="recursive",
                           CREXX_RXVM_JIT_HOT_THRESHOLD="1", CREXX_RXVM_JIT_PROFILE=str(profile),
                           CREXX_RXVM_JIT_RECURSIVE_DIRECT_ROOT="1",
                           CREXX_RXVM_JIT_RECURSIVE_PROCEDURE="formats",
                           CREXX_RXVM_JIT_RECURSIVE_SUPPORT="scientific,engineering")
            same_execution(reference, execute([jit, image], options))
            compiled = [row for row in rows(profile) if row["compiled"] == "1"]
            require(len(compiled) == 1 and compiled[0]["procedure"] == "formats", compiled)
            row = compiled[0]
            require(int(row["general_helper_operations"]) >= 30 and row["signals"] == "0", row)
            require(len(row["recursive_procedures"].split("|")) == 3, row)
            calls = [int(edge.split("=")[1].split(":")[0])
                     for edge in row["recursive_callsite_counts"].split("|") if edge]
            require(len(calls) == 2 and min(calls) > 0, row)


if __name__ == "__main__":
    main()
