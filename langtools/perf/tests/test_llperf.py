#!/usr/bin/env python3
"""Smoke test for the packaged Level L Performance Toolkit (rxbvm_audit + llperf)."""

import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile


SAMPLE_CREXX = """options levelb
namespace perf_smoke expose box helper
import rxfnsb

box: class
  items = .int[]
  *: factory
    items[1] = 10
    items[2] = 20
    return

  sum_ro: method = .int
    arg other = .box, tag = .string, ref_only = reference .box, limit = 0
    if tag = "ok" then do
      w = word("alpha beta", 2)
      k = w || ":" || limit
      if k == "beta:0" then return other.get(1) + other.get(2)
    end
    return 0

  get: method = .int
    arg idx = .int
    return items[idx]

helper: procedure = .int
  arg n = .int
  total = 0
  do i = 1 to n
    do j = 1 to n
      total = total + i + j
    end
  end
  return total

main: procedure = .int
  arg argv = .string[]
  n = 8
  if argv[0] >= 1 then n = argv[1]
  b = .box()
  r = b.sum_ro(b, "ok", reference b) + helper(n)
  say "RES=" || r
  return 0
"""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--rxc", required=True)
    ap.add_argument("--rxas", required=True)
    ap.add_argument("--audit-vm", required=True)
    ap.add_argument("--llperf", required=True)
    ap.add_argument("--library", required=True)
    args = ap.parse_args()

    py = sys.executable
    lib_dir = str(Path(args.library).resolve().parent)

    with tempfile.TemporaryDirectory(prefix="llperf-test-") as td:
        tp = Path(td)
        src = tp / "smoke.crexx"
        src.write_text(SAMPLE_CREXX, encoding="utf-8")

        # 1. Verify static scanner detects safe-expose-arg, loose-str-cmp, word-bif, composite-str-key
        scan_json = tp / "scan.json"
        r_scan = subprocess.run(
            [py, args.llperf, "scan", str(src), "--json-out", str(scan_json)],
            capture_output=True, text=True, check=True,
        )
        sd = json.loads(scan_json.read_text(encoding="utf-8"))
        totals = sd["totals"]
        # Exactly 2 safe-expose-arg (other = .box and argv = .string[]), NOT ref_only or limit = 0
        assert totals.get("safe-expose-arg", 0) == 2, f"unexpected safe-expose-arg count: {totals}"
        assert totals.get("loose-str-cmp", 0) >= 1, f"missing loose-str-cmp: {totals}"
        assert totals.get("word-bif", 0) >= 1, f"missing word-bif: {totals}"
        assert totals.get("composite-str-key", 0) >= 1, f"missing composite-str-key: {totals}"

        rxas_sample = tp / "copy_hazard.rxas"
        rxas_sample.write_text(
            "§demo.cls.hot() .locals=4\n"
            "   copy r2,a1\n"
            "   copy a1,r2\n"
            "   linkattr1 r1,a1,3\n"
            "   copy r3,r1\n"
            "   ret\n",
            encoding="utf-8",
        )
        rxas_json = tp / "rxas_scan.json"
        subprocess.run(
            [py, args.llperf, "scan", str(rxas_sample), "--json-out", str(rxas_json)],
            capture_output=True, text=True, check=True,
        )
        rd = json.loads(rxas_json.read_text(encoding="utf-8"))
        assert rd["totals"].get("inlined-self-copy", 0) == 2, rd["totals"]
        assert rd["totals"].get("inlined-member-copy", 0) == 1, rd["totals"]

        # 2. Compile and run llperf profile + llperf scale via rxbvm_audit
        stem = tp / "smoke"
        subprocess.run([args.rxc, "-i", lib_dir, "-o", str(stem), str(src)], check=True)
        subprocess.run([args.rxas, str(stem)], check=True)
        rxbin = str(tp / "smoke.rxbin")

        r_prof = subprocess.run(
            [py, args.llperf, "profile", "--audit-vm", args.audit_vm, "--", rxbin, args.library, "-a", "16"],
            capture_output=True, text=True, check=True,
        )
        assert "WHOLE-COMMAND & SUBTREE OVERVIEW" in r_prof.stdout, r_prof.stdout
        assert "helper" in r_prof.stdout, r_prof.stdout

        r_scale = subprocess.run(
            [py, args.llperf, "scale", "--audit-vm", args.audit_vm, "--sizes", "16,32,64",
             "--root", "helper", "--", rxbin, args.library, "-a", "{N}"],
            capture_output=True, text=True, check=True,
        )
        assert "MAX_INSNS_ALPHA=" in r_scale.stdout, r_scale.stdout
        alpha_line = [ln for ln in r_scale.stdout.splitlines() if ln.startswith("MAX_INSNS_ALPHA=")][0]
        alpha_val = float(alpha_line.split("=", 1)[1])
        assert 1.7 <= alpha_val <= 2.2, f"expected quadratic helper alpha ~2.0, got {alpha_val}"

    print("LLPERF_TOOLKIT|PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
