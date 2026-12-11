#!/usr/bin/env python3
"""Regression check for rxbvm_audit sampling, census, and redundancy reporting."""

import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


PROGRAM = """\
.globals=0

pure_add() .locals=4
    iadd r0, a1, a2
    ret r0

sub() .locals=4
    load r1, 0
    load r2, 0
loop:
    bge done, r2, a1
    load r3, 7
    call2 r3, pure_add(), r3, r3
    iadd r1, r1, r3
    inc r2
    br loop
done:
    ret r1

main() .locals=3
    load r1, 1200
    call1 r2, sub(), r1
    ret 0
"""


def main() -> int:
    rxas, rxbvm_audit = sys.argv[1], sys.argv[2]
    report_py = Path(__file__).resolve().parents[1] / "audit_report.py"
    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = Path(tmp)
        src = tmp_dir / "prog.rxas"
        rxbin = tmp_dir / "prog"
        audit_json = tmp_dir / "audit.json"
        src.write_text(PROGRAM, encoding="utf-8")
        subprocess.check_call([rxas, "-o", str(rxbin), str(src)])

        env = os.environ.copy()
        env["CREXX_RXVM_AUDIT"] = str(audit_json)
        env["CREXX_RXVM_AUDIT_MODE"] = "census"
        env["CREXX_RXVM_AUDIT_ROOT"] = "sub"
        subprocess.check_call([rxbvm_audit, str(rxbin) + ".rxbin"], env=env)

        data = json.loads(audit_json.read_text(encoding="utf-8"))
        assert data["result"] == 0
        assert data["total_insns"] > 1000
        assert data["root_insns"] > 1000
        procs = {p["name"]: p for p in data["procedures"]}
        pure = next(v for k, v in procs.items() if k.endswith("pure_add"))
        assert pure["calls"] == 1200
        assert pure["root_calls"] == 1200
        assert pure["memo_same_res_hits"] == 1199, pure
        assert pure["memo_diff_res_hits"] == 0, pure

        out = subprocess.check_output(
            [sys.executable, "-B", str(report_py), str(audit_json)],
            text=True,
        )
        assert "ALGORITHMIC REDUNDANCY" in out, out
        assert "pure_add" in out, out
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
