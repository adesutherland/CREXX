"""An eligible site interprets unchanged when its adjacent backend is absent."""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from hot_signals import execute, require, same_execution
from method_trace import method_row, method_settings


def main():
    assembler, stock, jit, backend = (Path(path).resolve() for path in sys.argv[1:])
    require(backend.is_file() and backend.parent == jit.parent,
            "Built backend must be adjacent to the research VM")
    env = {key: value for key, value in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory(prefix="rxvm missing backend ") as scratch:
        root = Path(scratch)
        alone = root / jit.name
        shutil.copy2(jit, alone)
        require(not (root / backend.name).exists(), "Detached VM unexpectedly has a backend")

        image = root / "method.rxbin"
        source = Path(__file__).resolve().with_name("method_trace.rxas")
        assembled = execute([assembler, "-n", "-o", image, source], env)
        require(assembled.returncode == 0, assembled.stdout + assembled.stderr)
        reference = execute([stock, image], env)
        require(reference.returncode == 0 and not reference.stderr and
                "PASS: method returns, forward exit and shared field" in reference.stdout,
                reference)

        profile = root / "missing.csv"
        settings = method_settings(env, profile)
        # A valid backend is present in the working directory. The detached
        # executable must resolve only its own adjacent build artifact.
        fallback = subprocess.run([alone, image], cwd=backend.parent, env=settings,
                                  capture_output=True, text=True, timeout=30)
        same_execution(reference, fallback)
        row = method_row(profile, "advance")
        require((row["decision"], row["reason"], row["compiled"], row["entries"]) ==
                ("refused", "compile-failed", "0", "0"), row)
    print("PASS: missing adjacent backend falls back to stock interpretation")


if __name__ == "__main__":
    main()
