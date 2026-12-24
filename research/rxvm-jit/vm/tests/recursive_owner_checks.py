"""Require owner checks to complete inside their caller's generated invocation."""

import os
from pathlib import Path
import sys
import tempfile

from general_loop import assemble, rows
from hot_signals import execute, require, same_execution
from recursive_group import callsites


def main():
    assembler, stock, jit = sys.argv[1:4]
    table = sys.argv[4:] == ["jumpr"]
    env = {key: value for key, value in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory(prefix="rxvm owner checks ") as folder:
        root = Path(folder)
        image = root / "owner-checks.rxbin"
        source = Path(__file__).with_name("recursive_jumpr.rxas") if table else Path(__file__).with_suffix(".rxas")
        assemble(assembler, source, image, env)
        reference = execute([stock, image], env)
        expected = "PASS: native owner checks preserve objects and aliased references\n"
        if table:
            expected = "PASS: native jump table hits and misses\n"
        require((reference.returncode, reference.stdout, reference.stderr) == (0, expected, ""), reference)

        for enabled in ("0", "1"):
            profile = root / f"owner-checks-{enabled}.csv"
            options = dict(env, CREXX_RXVM_JIT="recursive", CREXX_RXVM_JIT_HOT_THRESHOLD="1",
                           CREXX_RXVM_JIT_RECURSIVE_DIRECT_ROOT="1",
                           CREXX_RXVM_JIT_RECURSIVE_PROCEDURE="choose" if table else "inspect",
                           CREXX_RXVM_JIT_RECURSIVE_SUPPORT="lookup" if table else "check_owner,limit_width",
                           CREXX_RXVM_JIT_RECURSIVE_OWNER_CHECKS=enabled,
                           CREXX_RXVM_JIT_PROFILE=str(profile))
            same_execution(reference, execute([jit, image], options))
            compiled = [row for row in rows(profile) if row["compiled"] == "1"]
            require(len(compiled) == 1, compiled)
            edges = callsites(compiled[0])
            require(len(edges) == (2 if enabled == "1" and not table else 1), edges)
            for _, _, calls, returns in edges:
                require(calls >= (6 if table else 1) and returns == (calls if enabled == "1" else 0), edges)


if __name__ == "__main__":
    main()
