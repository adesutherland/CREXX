"""Check incoming interpreted CALLs, bailout, and cache lifetime."""
import csv
import os
from pathlib import Path
import sys
import tempfile

from async_signal import with_signal
from hot_signals import execute, require, same_execution


FIXED_CALL, COUNTED_CALL, SWAP_CALL = 46, 228, 243
OVERFLOW = 290
OUTPUT = (f"overflow origin={OVERFLOW}\n"
          "PASS: interpreted direct calls preserve aliases, returns and numeric context\n")


def census(path):
    with path.open(newline="") as stream:
        total, *sites = csv.DictReader(stream)
    require(total["row"] == "total" and total["published"] == "1" and total["omitted"] == "0", total)
    result = {int(row["call_pc"]): row for row in sites}
    require(len(result) == len(sites), sites)
    for row in sites:
        require(row["caller_module"] == row["target_module"] == row["root_module"] == "1"
                and row["target_pc"] == "257" and row["root_pc"] == "197"
                and row["membership"] == "outside", row)
    for column in ("unsupported", "arguments", "state", "spare", "probe",
                   "returned", "guard", "interrupt", "invalid", "frames_materialized"):
        require(int(total[column]) == sum(int(row[column]) for row in sites), (column, total, sites))
    require(all(total[column] == "0" for column in ("arguments", "state", "spare", "invalid")), total)
    return result


def main():
    mode, assembler, stock, jit = sys.argv[1:]
    env = {key: value for key, value in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory(prefix="rxvm CALL entry ") as directory:
        root = Path(directory)
        source = Path(__file__).with_suffix(".rxas")
        image, report = root / "call.rxbin", root / "entry.csv"
        result = execute([assembler, "-n", "-o", image, source], env)
        require(result.returncode == 0 and not result.stderr, result)
        recursive = dict(env, CREXX_RXVM_JIT="recursive", CREXX_RXVM_JIT_HOT_THRESHOLD="2",
                         CREXX_RXVM_JIT_RECURSIVE_PROCEDURE="project",
                         CREXX_RXVM_JIT_RECURSIVE_ENTRIES="cycle",
                         CREXX_RXVM_JIT_RECURSIVE_STACK="1")
        enabled = dict(recursive, CREXX_RXVM_JIT_RECURSIVE_CALL_ENTRY="1",
                       CREXX_RXVM_JIT_RECURSIVE_CALL_ENTRY_REPORT=str(report))
        exact = dict(enabled, CREXX_RXVM_JIT_RECURSIVE_CALL_ENTRY_SITE=f"1:{COUNTED_CALL}")
        if mode == "async":
            expected = (0, f"OS origin={OVERFLOW}\n" + OUTPUT, "")
            reference = with_signal(jit, image, env, native=False, pc=OVERFLOW, visits=1)
            require(reference == expected, reference)
            actual = with_signal(jit, image, exact, native=True, pc=OVERFLOW, visits=1)
            require(actual == expected, actual)
            sites = census(report)
            require(set(sites) == {COUNTED_CALL}, sites)
            row = sites[COUNTED_CALL]
            require(row["interrupt"] == row["frames_materialized"] == "1" and row["guard"] == "0", row)
            return

        reference = execute([stock, image], env)
        require((reference.returncode, reference.stdout, reference.stderr) == (0, OUTPUT, ""), reference)
        same_execution(reference, execute([jit, image], recursive))
        same_execution(reference, execute([jit, image], enabled))
        sites = census(report)
        require(set(sites) == {FIXED_CALL, COUNTED_CALL, SWAP_CALL}, sites)
        fixed, counted, swapped = (sites[pc] for pc in (FIXED_CALL, COUNTED_CALL, SWAP_CALL))
        require(fixed["opcode"] == "402" and fixed["returned"] == "1"
                and fixed["frames_materialized"] == "0", fixed)
        require(counted["opcode"] == "46" and counted["guard"] == counted["frames_materialized"] == "1",
                counted)
        require(swapped["opcode"] == "280" and swapped["unsupported"] == "1"
                and swapped["frames_materialized"] == "0", swapped)

        probe = dict(exact, CREXX_RXVM_JIT_RECURSIVE_CALL_ENTRY_PROBE="1")
        same_execution(reference, execute([jit, image], probe))
        sites = census(report)
        require(set(sites) == {COUNTED_CALL} and sites[COUNTED_CALL]["probe"] == "1"
                and sites[COUNTED_CALL]["frames_materialized"] == "0", sites)

        late_source = root / "late.rxas"
        late_source.write_text(".globals=0\n\nlate_marker() .locals=0\n    ret 0\n")
        late_image = late_source.with_suffix(".rxbin")
        result = execute([assembler, "-n", "-o", late_image, late_source], env)
        require(result.returncode == 0 and not result.stderr, result)
        reference = execute([stock, image, "-a", late_image], env)
        require((reference.returncode, reference.stdout, reference.stderr) == (0, OUTPUT, ""), reference)
        same_execution(reference, execute([jit, image, "-a", late_image], exact))
        sites = census(report)
        require(set(sites) == {COUNTED_CALL} and sites[COUNTED_CALL]["guard"] == "1"
                and sites[COUNTED_CALL]["returned"] == "0", sites)


if __name__ == "__main__":
    main()
