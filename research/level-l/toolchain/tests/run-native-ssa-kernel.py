#!/usr/bin/env python3
"""One fixed native/L SSA kernel control; timings are reported, never gated.

The caller supplies prepared binaries and their build/VM context. For example:
  run-native-ssa-kernel.py --native C_CONTROL --vm RXBVM --image L_CONTROL.rxbin
Add --runtime IMAGE for each unlinked runtime image when needed. This does not
build tools, amplify the trace, or qualify the seven-case cleanup pipeline.
"""

import argparse
from pathlib import Path
import subprocess
import sys


# Fixed ENTRY/LOAD/LINK/HEAD/BACK trace and its independent retained-row oracle.
# Each program also checks shared BASE r0, I=3, stable IDs, and no repeat growth.
EXPECTED = {
    "states": 5,
    "locations": 2,
    "map.updates": 1,
    "value.updates": 1,
    "queries": 8,
    "storages": 4,
    "values": 3,
    "storage.cache": 8,
    "value.cache": 4,
    "storage.phis": 2,
    "value.phis": 2,
    "cache.buckets": 2048,
    "shared.base": 1,
    "constant": 3,
    "failures": 0,
}


def run_control(command, engine):
    result = subprocess.run(command, capture_output=True, text=True,
                            timeout=120, check=False)
    if result.returncode or result.stderr:
        raise RuntimeError(
            f"{engine} control exit={result.returncode}\n"
            f"{result.stdout}{result.stderr}")
    rows = [line for line in result.stdout.splitlines() if line.strip()]
    if len(rows) != 1 or not rows[0].startswith("SSA_KERNEL|"):
        raise RuntimeError(f"{engine} expected only one result row\n{result.stdout}")
    row = rows[0]
    fields = {}
    for item in row.split("|")[1:]:
        key, value = item.split("=", 1)
        if key in fields:
            raise RuntimeError(f"{engine} repeated result field: {key}")
        fields[key] = value
    if fields.get("engine") != engine or fields.get("status") != "ok":
        raise RuntimeError(f"{engine} unavailable or failed result: {row}")
    for key, expected in EXPECTED.items():
        if int(fields[key]) != expected:
            raise RuntimeError(f"{engine} {key}: {fields[key]} != {expected}")
    return row, fields


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--native", required=True, type=Path)
    parser.add_argument("--vm", required=True, type=Path)
    parser.add_argument("--image", required=True, type=Path)
    parser.add_argument("--runtime", action="append", type=Path, default=[])
    parser.add_argument("--context", default="caller-supplied binaries")
    args = parser.parse_args()
    native_row, native = run_control([str(args.native.resolve())], "C")
    level_l_row, level_l = run_control(
        [str(args.vm.resolve()), str(args.image.resolve()),
         *[str(path.resolve()) for path in args.runtime]], "L")
    for key in EXPECTED:
        if native[key] != level_l[key]:
            raise RuntimeError(f"C/L count mismatch for {key}")
    print(native_row)
    print(level_l_row)
    context = args.context.replace("\n", " ").replace("\r", " ")
    print(f"SSA_KERNEL_PARITY|status=ok|queries=8|failures=0|context={context}")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError, RuntimeError,
            subprocess.TimeoutExpired) as problem:
        print(f"FAIL: SSA kernel control: {problem}", file=sys.stderr)
        sys.exit(1)
