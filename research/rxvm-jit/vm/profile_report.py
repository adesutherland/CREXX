#!/usr/bin/env python3
"""Read one or more CREXX_RXVM_JIT_PROFILE CSVs and report native region work."""

import argparse
import csv
from pathlib import Path
import re


BIN = re.compile(r"(normal|side|interrupt|guard)@(\d+):(\d+)=(\d+)")
FUSED_KINDS = {"fused-loop", "fused-sweep"}
KINDS = {"method-trace", "caller-loop", "general-loop"} | FUSED_KINDS


def parse_bins(field):
    bins = {}
    for item in field.split("|") if field else ():
        match = BIN.fullmatch(item)
        if match is None:
            raise ValueError(f"invalid retired-exit bin {item!r}")
        kind, pc, retired, count = match.groups()
        key = (kind, int(pc), int(retired))
        if key in bins or int(count) < 1:
            raise ValueError(f"duplicate or empty retired-exit bin {item!r}")
        bins[key] = int(count)
    return bins


def stock_instruction_total(path):
    required_summary = {
        "profile_mode": "counts", "result": "0",
        "counter_overflow": "0", "invalid_events": "0",
    }
    summary = {}
    instruction_status = None
    counts = {}
    with path.open(encoding="utf-8", newline="") as stream:
        reader = csv.DictReader(stream)
        if not {"section", "name", "value", "id", "count", "status"} <= set(reader.fieldnames or ()):
            raise ValueError("expected a stock RXVM profile CSV")
        for row in reader:
            section, name = row["section"], row["name"]
            if section == "summary" and name in required_summary:
                if name in summary:
                    raise ValueError(f"duplicate stock summary row {name!r}")
                summary[name] = row["value"]
            elif section == "status" and name == "instructions":
                if instruction_status is not None:
                    raise ValueError("duplicate stock instruction status")
                instruction_status = (row["value"], row["status"], int(row["count"]))
            elif section == "instruction":
                opcode, count = int(row["id"]), int(row["count"])
                if opcode < 0 or count <= 0 or opcode in counts:
                    raise ValueError(f"invalid or duplicate stock instruction count for {name!r}")
                counts[opcode] = count

    for name, expected in required_summary.items():
        if summary.get(name) != expected:
            raise ValueError(f"stock profile requires {name}={expected}")
    if instruction_status != ("complete", "complete", 0):
        raise ValueError("stock instruction counters are incomplete")
    if not counts:
        raise ValueError("stock instruction count is zero")
    return sum(counts.values())


def report(path, stock_total=None):
    with path.open(encoding="utf-8", newline="") as stream:
        sites = list(csv.DictReader(stream))
    active = [row for row in sites if int(row["entries"])]
    rows = [row for row in active if row["region_kind"] in KINDS]
    other_kinds = {row["region_kind"] for row in active if row["region_kind"] not in KINDS}
    native_total = known_total = unknown_total = 0
    print(path)
    for row in sorted(rows, key=lambda row: -int(row["entries"])):
        entries = int(row["entries"])
        transfers = int(row["exits"])
        label = f'{row["module"]} / {row["procedure"]} [{row["region_kind"]}]'
        if stock_total is not None and (entries < 1 or entries != transfers):
            raise ValueError(f"{label}: native entry and transfer counts differ")
        print(f'  {label}, entry word {row["header_pc"]}')
        print(f"    {entries:,} native entries, {transfers:,} native-to-VM transfers")
        if row["region_kind"] == "general-loop":
            direct = int(row["general_direct_operations"])
            helpers = int(row["general_helper_operations"])
            trips = int(row["native_iterations"])
            multi = int(row["general_multi_iteration_entries"])
            longest = int(row["general_max_iterations"])
            if entries != transfers or min(direct, helpers, trips, multi, longest) < 0 or multi > entries:
                raise ValueError(f"{label}: inconsistent general loop counts")
            print(f'    Graph has {row["general_direct_nodes"]} direct nodes, '
                  f'{row["general_helper_nodes"]} helper nodes and {row["general_exit_edges"]} exit edges')
            print(f"    {direct:,} directly executed bytecodes, {helpers:,} helper bytecodes")
            if row.get("general_strlen_direct") or row.get("general_strlen_fallback"):
                hits = int(row["general_strlen_direct"])
                fallbacks = int(row["general_strlen_fallback"])
                if not 0 <= hits <= direct or fallbacks < 0:
                    raise ValueError(f"{label}: inconsistent STRLEN counts")
                if hits or fallbacks:
                    print(f"    STRLEN ran directly {hits:,} times and used its helper {fallbacks:,} times")
            print(f"    {trips:,} native backedges, maximum {longest:,} per entry; "
                  f"{multi:,} entries took multiple backedges")
            print(f'    Exits by reason and PC: {row["general_exits_by_pc"]}')
            native_total += direct + helpers
            known_total += transfers
            continue
        if row["region_kind"] in FUSED_KINDS:
            if entries != transfers:
                raise ValueError(f"{label}: native entry and transfer counts differ")
            total = int(row["fused_operations"])
            completed = int(row["native_iterations"])
            frames = int(row["fused_frame_materializations"])
            reserved = int(row["fused_frame_reservations"])
            nested_exits = int(row.get("fused_sweep_abs_exits") or 0)
            if not (0 <= completed <= total and reserved == entries
                    and 0 <= nested_exits <= entries and 0 <= frames <= reserved + nested_exits):
                raise ValueError(f"{label}: inconsistent fused instruction or frame counts")
            if row["region_kind"] == "fused-sweep":
                sweeps = int(row["fused_sweep_completed"])
                balls = int(row["fused_collided_balls"])
                corners = int(row["fused_corner_balls"])
                if not (0 <= sweeps <= entries and 0 <= corners <= balls <= completed):
                    raise ValueError(f"{label}: inconsistent sweep counts")
                print(f"    {sweeps:,} sweep-end exits, {balls:,} collided balls, {corners:,} corners")
            print(f"    {completed:,} inlined returns, {completed / entries:.2f} per native entry")
            print(f"    {total:,} retired RXVM bytecodes, {total / entries:.2f} per native entry")
            print(f"    {reserved:,} frame reservations, {frames:,} materialized callee frames")
            print(f'    Maximum graph-proved polling gap: {int(row["fused_max_unpolled"])} bytecodes')
            native_total += total
            known_total += transfers
            continue
        bins = parse_bins(row.get("native_retired_by_exit"))
        unknown = int(row.get("native_retired_unknown", transfers))
        known = sum(bins.values())
        if unknown < 0 or known + unknown != transfers:
            raise ValueError(f"{label}: retired-exit counts do not sum to transfers")
        total = sum(retired * count for (_, _, retired), count in bins.items())
        native_total += total
        known_total += known
        unknown_total += unknown

        if known:
            mean = total / known
            print(f"    {total:,} retired RXVM bytecodes, mean {mean:.2f} "
                  f"per transfer with a known length ({known:,})")
            print(f"    {'Transfers':>10}  {'Outcome':<9}  {'Resume word':>11}  {'Retired bytecodes':>17}")
            for (kind, pc, retired), count in sorted(bins.items(),
                                                    key=lambda item: (-item[1], item[0])):
                print(f"    {count:10,}  {kind:<9}  {pc:11}  {retired:17}")
        if unknown:
            print(f"    {unknown:,} transfers have no retired-length sample")
    if not rows:
        print("  No profiled method, caller, fused or general region entered native code.")
    guarded = [row for row in sites if row["region_kind"] in FUSED_KINDS
               and int(row.get("runtime_guards") or 0)]
    for row in sorted(guarded, key=lambda row: -int(row["runtime_guards"])):
        print(f'  {row["module"]} / {row["procedure"]} word {row["header_pc"]}: '
              f'{row["runtime_guards"]} rejected entries before native execution')
        if row.get("fused_runtime_guards_by_reason"):
            print(f'    {row["fused_runtime_guards_by_reason"]}')
    refused = sorted((row for row in sites if row.get("decision") == "refused"),
                     key=lambda row: -int(row["taken_backedges"] or 0))
    if refused:
        print(f"  Hottest refused sites ({min(10, len(refused))} of {len(refused)})")
        for row in refused[:10]:
            target = row.get("blocked_target_pc")
            location = f" at word {target}" if target else ""
            print(f'    {row["module"]} / {row["procedure"]} word {row["header_pc"]}: '
                  f'{row["taken_backedges"]} observed backedges, {row["reason"]}{location}')

    if stock_total is not None:
        if native_total > stock_total:
            raise ValueError("native retired count exceeds the stock instruction total; "
                             "check that the profiles match")
        incomplete = unknown_total or other_kinds
        if incomplete and not known_total:
            print("  Native retired bytecode coverage: unavailable")
        else:
            qualifier = " (lower bound)" if incomplete else ""
            print(f"  Native retired bytecode coverage{qualifier}: "
                  f"{100 * native_total / stock_total:.2f}% "
                  f"({native_total:,} / {stock_total:,} stock instruction executions)")
        if unknown_total:
            print(f"    {unknown_total:,} transfers lack retired-length samples")
        if other_kinds:
            print(f'    Active region kinds without a census: {", ".join(sorted(other_kinds))}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", type=Path, nargs="+")
    parser.add_argument("--stock-profile", type=Path,
                        help="matched stock --profile=counts CSV for one site profile")
    args = parser.parse_args()
    stock_total = None
    if args.stock_profile:
        if len(args.profile) != 1:
            parser.error("--stock-profile requires exactly one JIT site profile")
        try:
            stock_total = stock_instruction_total(args.stock_profile)
        except (OSError, ValueError, KeyError) as error:
            parser.exit(1, f"{args.stock_profile}: {error}\n")
    try:
        for path in args.profile:
            report(path, stock_total)
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f"{path}: {error}\n")
    print("Counts cover generated regions. Elapsed-time attribution needs timing data.")
    if stock_total is None:
        print("Whole-program coverage needs a matched stock bytecode profile.")
    else:
        print("Match the exact RXBIN, loaded modules, arguments, and canonical dispatch "
              "across the stock and JIT runs.")


if __name__ == "__main__":
    main()
