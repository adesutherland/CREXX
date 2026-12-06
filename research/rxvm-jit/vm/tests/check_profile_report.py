"""Regression checks for the profile report's CSV and matched denominator."""

import csv
from pathlib import Path
import sys
import tempfile

from hot_signals import execute, require


def write_csv(path, columns, rows):
    with path.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, columns)
        writer.writeheader()
        writer.writerows(rows)
    return path


def check_profile_report(root, env):
    stock_fields = ("section", "name", "value", "id", "count", "status")
    summary = {"profile_mode": "counts", "result": "0", "counter_overflow": "0",
               "invalid_events": "0"}
    summary_rows = [dict(section="summary", name=key, value=value)
                    for key, value in summary.items()]
    status = dict(section="status", name="instructions", value="complete",
                  count=0, status="complete")
    instructions = [
        dict(section="instruction", name="LOAD_REG_INT", id=1, count=30),
        dict(section="instruction", name="RET_REG", id=49, count=10),
    ]
    stock = write_csv(root / "report-stock.csv", stock_fields, summary_rows + [status] + instructions)
    fields = ("module", "procedure", "region_kind", "entries", "exits", "header_pc")
    method = dict(zip(fields, ("module", "update", "method-trace", 3, 3, 10)))
    caller = dict(zip(fields, ("module", "main", "caller-loop", 1, 1, 14)))
    native_fields = fields + ("native_retired_by_exit", "native_retired_unknown")
    method = dict(method, native_retired_by_exit="normal@12:3=2|side@15:4=1",
                  native_retired_unknown=0)
    caller = dict(caller, native_retired_by_exit="normal@21:4=1", native_retired_unknown=0)
    profile = write_csv(root / "report-native.csv", native_fields, [method, caller])
    report = Path(__file__).resolve().parent.parent / "profile_report.py"

    def run(path, denominator=None, *additional):
        args = [sys.executable, "-B", report, path, *additional]
        if denominator is not None:
            args.extend(("--stock-profile", denominator))
        return execute(args, env)

    result = run(profile, stock)
    require(result.returncode == 0 and
            "coverage: 35.00% (14 / 40 stock instruction executions)" in result.stdout, result)
    require("Match the exact RXBIN, loaded modules, arguments, and canonical dispatch"
            in result.stdout, result)

    fused = dict(caller, region_kind="fused-loop", native_iterations=3, fused_operations=16,
                 fused_frame_materializations=1, fused_frame_reservations=1,
                 fused_max_unpolled=42)
    refused = dict(caller, entries=0, exits=0, decision="refused",
                   taken_backedges=22, reason="multiple-entry")
    fused_fields = tuple(dict.fromkeys((*native_fields, *fused, *refused)))
    profile_fused = write_csv(root / "report-fused.csv", fused_fields, [fused, refused])
    result = run(profile_fused, stock)
    require(result.returncode == 0 and "3.00 per native entry" in result.stdout
            and "1 materialized callee frames" in result.stdout
            and "22 observed backedges, multiple-entry" in result.stdout
            and "coverage: 40.00% (16 / 40" in result.stdout, result)
    invalid = write_csv(root / "report-invalid-fused.csv", fused_fields,
                        [dict(fused, fused_frame_materializations=2)])
    result = run(invalid)
    require(result.returncode == 1 and "inconsistent fused" in result.stderr, result)

    sweep = dict(fused, region_kind="fused-sweep", fused_sweep_completed=0,
                 fused_sweep_abs_exits=1, fused_frame_materializations=2,
                 fused_collided_balls=2, fused_corner_balls=1)
    sweep_fields = tuple(dict.fromkeys((*fused_fields, *sweep)))
    result = run(write_csv(root / "report-sweep.csv", sweep_fields, [sweep]), stock)
    require(result.returncode == 0 and "2 collided balls, 1 corners" in result.stdout
            and "coverage: 40.00%" in result.stdout, result)

    general = dict(caller, region_kind="general-loop", entries=2, exits=2,
                   general_direct_nodes=3, general_helper_nodes=2, general_exit_edges=1,
                   general_direct_operations=14, general_helper_operations=6,
                   native_iterations=3, general_max_iterations=2,
                   general_multi_iteration_entries=1, general_exits_by_pc="normal@21=2",
                   general_strlen_direct=4, general_strlen_fallback=1)
    general_fields = tuple(dict.fromkeys((*native_fields, *general)))
    result = run(write_csv(root / "general.csv", general_fields, [general]), stock)
    require(result.returncode == 0 and "3 direct nodes, 2 helper nodes" in result.stdout
            and "14 directly executed bytecodes, 6 helper bytecodes" in result.stdout
            and "maximum 2 per entry" in result.stdout and "normal@21=2" in result.stdout
            and "STRLEN ran directly 4 times and used its helper 1 times" in result.stdout
            and "coverage: 50.00% (20 / 40" in result.stdout, result)
    invalid = dict(general, general_multi_iteration_entries=3)
    result = run(write_csv(root / "general-invalid.csv", general_fields, [invalid]))
    require(result.returncode == 1 and "inconsistent general loop counts" in result.stderr, result)

    partial = write_csv(root / "report-partial.csv", native_fields, [
        dict(method, entries=4, exits=4, native_retired_unknown=1), caller,
        dict(caller, region_kind="attribute-prefix", native_retired_by_exit=""),
    ])
    result = run(partial, stock)
    require(result.returncode == 0 and "coverage (lower bound): 35.00%" in result.stdout
            and "1 transfers lack retired-length samples" in result.stdout
            and "Active region kinds without a census: attribute-prefix" in result.stdout, result)

    legacy = write_csv(root / "report-legacy.csv", fields,
                       [{key: method[key] for key in fields}])
    result = run(legacy)
    require(result.returncode == 0 and "3 native entries" in result.stdout, result)
    result = run(legacy, stock)
    require(result.returncode == 0 and "coverage: unavailable" in result.stdout, result)
    require(run(profile, stock, legacy).returncode == 2, "accepted two JIT inputs")

    bad_rows = [
        (summary_rows[1:] + [dict(summary_rows[0], value="timing"), status] + instructions,
         "profile_mode=counts"),
        ([summary_rows[0], dict(summary_rows[1], value="1"), *summary_rows[2:], status] + instructions,
         "result=0"),
        (summary_rows + [dict(status, status="overflowed")] + instructions,
         "instruction counters are incomplete"),
        (summary_rows + [status], "instruction count is zero"),
        (summary_rows + [status] + instructions + instructions[:1], "duplicate stock instruction count"),
        (summary_rows + [status, dict(instructions[0], count=0)], "invalid or duplicate"),
        (summary_rows + [status, dict(instructions[0], count=10)], "exceeds the stock instruction total"),
    ]
    for rows, diagnostic in bad_rows:
        invalid = write_csv(root / "report-invalid-stock.csv", stock_fields, rows)
        result = run(profile, invalid)
        require(result.returncode == 1 and diagnostic in result.stderr, result)

    bad_native = write_csv(root / "report-invalid-native.csv", native_fields,
                           [dict(method, native_retired_unknown=1)])
    result = run(bad_native, stock)
    require(result.returncode == 1 and "do not sum to transfers" in result.stderr, result)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="rxvm profile coverage ") as directory:
        check_profile_report(Path(directory), {})
