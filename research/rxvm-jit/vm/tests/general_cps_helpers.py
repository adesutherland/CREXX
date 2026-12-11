"""Check the outlined operations used by the canonical RexxCPS loop."""

import os
from pathlib import Path
import sys
import tempfile

from general_loop import assemble, rows, settings
from hot_signals import execute, require, same_execution


def main():
    assembler, stock, jit = sys.argv[1:]
    env = {key: val for key, val in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    expected = (0, "PASS: RexxCPS helpers preserved aliased strings, decimals, and stems\n", "")
    with tempfile.TemporaryDirectory(prefix="rxvm cps helpers ") as folder:
        root = Path(folder)
        image = root / "cps-helpers.rxbin"
        assemble(assembler, Path(__file__).with_suffix(".rxas"), image, env)
        reference = execute([stock, image], env)
        require((reference.returncode, reference.stdout, reference.stderr) == expected, reference)
        same_execution(reference, execute([jit, image], env))

        # The two-digit arm still declines the three-digit value. Both fast
        # arms leave the first write to the cold r25 buffer to canonical ITOS.
        variants = {"canonical": {}, "small": {"CREXX_RXVM_JIT_GENERAL_SMALL_ITOS": "1"},
                    "wide": {"CREXX_RXVM_JIT_GENERAL_WIDE_ITOS": "1"}}
        for mode, variant in variants.items():
            profile = root / f"cps-helpers-{mode}.csv"
            options = dict(settings(env, profile), **variant)
            same_execution(reference, execute([jit, image], options))
            matches = [row for row in rows(profile) if row["region_kind"] == "general-loop"
                       and row["procedure"] == "main"]
            require(len(matches) == 1, matches)
            row = matches[0]
            require(row["compiled"] == row["entries"] == row["exits"] == "1"
                    and row["general_max_iterations"] == "2"
                    and int(row["general_helper_operations"]) >= 42
                    and row["guards"] == row["signals"] == "0", row)


if __name__ == "__main__":
    main()
