"""Reload the exported caller in a fresh process, then change the input image."""

import csv
import os
import shutil
import sys
import tempfile
from pathlib import Path

from call_region import EXPECTED, NESTED_RETURN, SELECTOR
from hot_signals import execute, require, same_execution


def main():
    assembler, stock, jit = map(Path, sys.argv[1:4])
    asynchronous = sys.argv[4:] == ["async"]
    source = Path(__file__).with_name("call_region.rxas").read_text()
    linker = Path(__file__).resolve().parents[1] / "link_prebuilt.py"
    clean = {k: v for k, v in os.environ.items() if not k.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        fixture = root / "caller.rxas"
        image = root / "caller.rxbin"
        profile = root / "sites.csv"
        detached = root / jit.name
        shutil.copy2(jit, detached)
        settings = dict(clean, CREXX_RXVM_JIT="call-region", CREXX_RXVM_JIT_CALL_REGION=f"{SELECTOR}:3",
                        CREXX_RXVM_JIT_HOT_THRESHOLD="1", CREXX_RXVM_JIT_PROFILE=str(profile))

        def assemble(text):
            fixture.write_text(text)
            result = execute([assembler, "-n", "-o", image, fixture], clean)
            require(result.returncode == 0, result.stderr)
            return execute([stock, image], clean)

        def run(executable, mode, reference):
            profile.unlink(missing_ok=True)
            same_execution(reference, execute([executable, image], dict(settings, **{mode: str(root)})))
            with profile.open(newline="") as stream:
                rows = list(csv.DictReader(stream))
            require(len(rows) == 1, rows)
            return rows[0]

        reference = assemble(source)
        require((reference.returncode, reference.stdout, reference.stderr) == (0, EXPECTED, ""), reference)
        compiled = run(jit, "CREXX_RXVM_JIT_PREBUILT_EXPORT", reference)
        require(compiled["native_source"] == "orc" and int(compiled["entries"]) > 0, compiled)
        linked = execute([sys.executable, linker, root], clean)
        require(linked.returncode == 0, linked.stderr)

        # This exact copy has no adjacent LLVM backend. Successful native
        # entries here can only have come from the linked object.
        loaded = run(detached, "CREXX_RXVM_JIT_PREBUILT_DIR", reference)
        require(loaded["native_source"] == "prebuilt" and loaded["entries"] == compiled["entries"], loaded)
        require(loaded["general_nested_calls"] == loaded["general_nested_returns"] == "4", loaded)
        require(loaded["general_frame_counts"] == compiled["general_frame_counts"], loaded)
        if asynchronous:
            from async_signal import with_signal
            options = dict(settings, CREXX_RXVM_JIT_PREBUILT_DIR=str(root))
            interrupted = with_signal(detached, image, options, native=True, pc=NESTED_RETURN, visits=1)
            require(interrupted == (0, f"External origin={NESTED_RETURN}\n{EXPECTED}", ""), interrupted)
            return

        # Keep the selected PCs and graph. Change a string outside the region
        # so accepting an object from the previous input is observable.
        changed = assemble(source.replace("three accepted charges", "three charged calls"))
        require(changed.returncode == 0 and "three charged calls" in changed.stdout, changed)
        refused = run(detached, "CREXX_RXVM_JIT_PREBUILT_DIR", changed)
        require(refused["compiled"] == "0" and refused["entries"] == "0" and
                refused["reason"] == "compile-failed", refused)
        refreshed = run(jit, "CREXX_RXVM_JIT_PREBUILT_EXPORT", changed)
        require(refreshed["native_source"] == "orc", refreshed)
        relinked = execute([sys.executable, linker, root], clean)
        require(relinked.returncode == 0, relinked.stderr)
        require(run(detached, "CREXX_RXVM_JIT_PREBUILT_DIR", changed)["native_source"] == "prebuilt",
                "updated image did not enter the re-exported object")
    print("PASS: fresh-process native entry, precise signal and stale-image fallback")


if __name__ == "__main__":
    main()
