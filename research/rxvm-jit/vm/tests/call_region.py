"""Check a selected caller, its child, and their interpreter continuations."""

import csv
import os
from pathlib import Path
import sys
import tempfile

from hot_signals import execute, require, same_execution


FAULT = 185
REFUSAL_CALL = 194
NESTED_RETURN = 229
SELECTOR = "main:64:70:82"
EXPECTED = (f"Range origin={FAULT}\n"
            "PASS: three accepted charges, committed signal, limit, parent digits 12\n")


def main():
    mode, assembler, stock, jit = sys.argv[1:]
    env = {key: value for key, value in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory(prefix="rxvm caller region ") as directory:
        root = Path(directory)
        image = root / "call_region.rxbin"
        profile = root / "site.csv"
        assembled = execute([assembler, "-n", "-o", image, Path(__file__).with_suffix(".rxas")], env)
        require(assembled.returncode == 0, assembled.stderr)
        options = dict(env, CREXX_RXVM_JIT="call-region", CREXX_RXVM_JIT_CALL_REGION=SELECTOR,
                       CREXX_RXVM_JIT_HOT_THRESHOLD="1", CREXX_RXVM_JIT_PROFILE=str(profile))

        if mode == "async":
            from async_signal import with_signal

            expected = (0, f"External origin={FAULT}\n{EXPECTED}", "")
            reference = with_signal(jit, image, env, native=False, pc=FAULT, visits=1)
            require(reference == expected, reference)
            signals, interrupts = "0", "1"
        else:
            reference = execute([stock, image], env)
            require((reference.returncode, reference.stdout, reference.stderr) == (0, EXPECTED, ""),
                    reference)
            signals, interrupts = "1", "0"

        for depth in (1, 3):
            profile.unlink(missing_ok=True)
            options["CREXX_RXVM_JIT_CALL_REGION"] = SELECTOR if depth == 1 else f"{SELECTOR}:{depth}"
            if mode == "async":
                result = with_signal(jit, image, options, native=True, pc=FAULT, visits=1)
                require(result == expected, result)
            else:
                same_execution(reference, execute([jit, image], options))

            with profile.open(newline="") as stream:
                rows = list(csv.DictReader(stream))
            require(len(rows) == 1, rows)
            site = rows[0]
            expected_fields = {
                "region_kind": "general-call", "procedure": "main", "compiled": "1",
                "caller_visits": "1", "entries": "4", "exits": "4", "general_installations": "1",
                "general_calls": "4" if depth == 1 else "8",
                "general_returns": "2" if depth == 1 else "7",
                "general_nested_calls": "0" if depth == 1 else "4",
                "general_nested_returns": "0" if depth == 1 else "4",
                "general_call_guards": "0", "signals": signals, "interrupts": interrupts,
            }
            require(all(site[key] == value for key, value in expected_fields.items()), site)
            require((f":{REFUSAL_CALL}=1" in site["general_exits_by_pc"]) == (depth == 1), site)
            counts = [tuple(map(int, frame.split("=")[1].split(":")))
                      for frame in site["general_frame_counts"].split("|")]
            require(counts == ([(4, 2)] if depth == 1 else [(4, 3), (2, 2), (2, 2)]), site)

        if mode == "async":
            profile.unlink(missing_ok=True)
            expected = (0, f"External origin={NESTED_RETURN}\n{EXPECTED}", "")
            reference = with_signal(jit, image, env, native=False, pc=NESTED_RETURN, visits=2)
            require(reference == expected, reference)
            result = with_signal(jit, image, options, native=True, pc=NESTED_RETURN, visits=1)
            require(result == expected, result)
            with profile.open(newline="") as stream:
                rows = list(csv.DictReader(stream))
            require(len(rows) == 1 and rows[0]["general_nested_calls"] == "2" and
                    rows[0]["general_nested_returns"] == "0" and rows[0]["interrupts"] == "1" and
                    f":{NESTED_RETURN}=1" in rows[0]["general_exits_by_pc"], rows)


if __name__ == "__main__":
    main()
