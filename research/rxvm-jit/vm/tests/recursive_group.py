"""Require ordinary recursive RETs inside the generated PHI-style traversal."""

import csv
import os
from pathlib import Path
import sys
import tempfile

from hot_signals import execute, require, same_execution


EXPECTED = "PASS: two PHI results, five borrowed updates and branch unwind\n"
LEAF_RETURN_PC = 195


def callsites(row):
    counts = []
    for entry in row["recursive_callsite_counts"].split("|"):
        if not entry:
            continue
        call, outcome = entry.split("=")
        caller, callee = call.split(">")
        module, procedure, pc = map(int, caller.split(":"))
        callee_module, callee_pc = map(int, callee.split(":"))
        pushed, returned = map(int, outcome.split(":"))
        counts.append(((module, procedure, pc), (callee_module, callee_pc), pushed, returned))
    return counts


def check_return_rejoin(assembler, stock, jit, root, env):
    image = root / "return-rejoin.rxbin"
    source = Path(__file__).with_name("recursive_return_rejoin.rxas")
    assembled = execute([assembler, "-n", "-o", image, source], env)
    require(assembled.returncode == 0, assembled.stderr)
    reference = execute([stock, image], env)
    expected = "PASS: native returns, borrowed writes and signal unwind\n"
    require((reference.returncode, reference.stdout, reference.stderr) == (0, expected, ""), reference)
    profile = root / "returns.csv"
    options = dict(env, CREXX_RXVM_JIT="recursive", CREXX_RXVM_JIT_HOT_THRESHOLD="2",
                   CREXX_RXVM_JIT_RECURSIVE_DIRECT_ROOT="1",
                   CREXX_RXVM_JIT_RECURSIVE_PROCEDURE="walk",
                   CREXX_RXVM_JIT_RECURSIVE_SUPPORT="child", CREXX_RXVM_JIT_PROFILE=str(profile))
    same_execution(reference, execute([jit, image], options))
    with profile.open(newline="") as stream:
        control, = [row for row in csv.DictReader(stream) if row["compiled"] == "1"]
    require(len(callsites(control)) == 1 and callsites(control)[0][2:] == (0, 0), control)
    (mod, start, push_pc), _, _, _ = callsites(control)[0]
    # CALL2, its IADD continuation, then REFVALID. The returning handler
    # resumes at the same continuation but cannot complete the native stretch.
    points = (push_pc, push_pc + 5, push_pc + 9)
    options["CREXX_RXVM_JIT_RECURSIVE_STRETCH"] = f"{mod}:{start}:" + ",".join(map(str, points))
    options["CREXX_RXVM_JIT_RECURSIVE_REFERENCE_COMPARE"] = "1"
    same_execution(reference, execute([jit, image], options))
    with profile.open(newline="") as stream:
        rows = [row for row in csv.DictReader(stream) if row["compiled"] == "1"]
    require(len(rows) == 1, rows)
    row = rows[0]
    edges = callsites(row)
    require(len(edges) == 1, edges)
    (module, caller, call), (child_module, child), entered, direct = edges[0]
    require(entered >= 3 and entered - direct == 2, edges)
    require(row["recursive_stretch_checkpoints"] ==
            f"{module}:{caller}:{points[0]}={entered}|{points[1]}={direct}|{points[2]}={direct}", row)
    require(int(row["recursive_stretch_ops"]) == 6 * direct and
            row["recursive_stretch_min_ops"] == row["recursive_stretch_max_ops"] == "6", row)
    rejoined = row["recursive_rejoined_returns"].split("|")
    require(len(rejoined) == 1, rejoined)
    edge, count = rejoined[0].split("=")
    require(edge == f"{module}:{caller}:{call}>{child_module}:{child}@{call + 5}"
            and count == "1", rejoined)
    body_counts = dict(item.split("=") for item in row["recursive_body_counts"].split("|"))
    entries, operations, _, returns = map(int, body_counts[f"{child_module}:{child}"].split(":"))
    require(entries == entered + 1 and operations > entered and returns == direct + 1, body_counts)


def check_async(vm, image, root, env):
    from async_signal import with_signal

    expected = (0, f"External child origin={LEAF_RETURN_PC}\n{EXPECTED}", "")
    reference = with_signal(vm, image, env, native=False, pc=LEAF_RETURN_PC, visits=1)
    require(reference == expected, reference)
    profile = root / "async.csv"
    options = dict(env, CREXX_RXVM_JIT="recursive", CREXX_RXVM_JIT_HOT_THRESHOLD="2",
                   CREXX_RXVM_JIT_PROFILE=str(profile))
    result = with_signal(vm, image, options, native=True, pc=LEAF_RETURN_PC, visits=1)
    require(result == expected, result)
    with profile.open(newline="") as stream:
        compiled = [row for row in csv.DictReader(stream) if row["compiled"] == "1"]
    require(len(compiled) == 1 and compiled[0]["interrupts"] == "1"
            and compiled[0]["signals"] == "1"
            and any(item.startswith("poll@") and item.count(":") == 2
                    and item.endswith(f":{LEAF_RETURN_PC}=1")
                    for item in compiled[0]["general_exits_by_pc"].split("|")), compiled)


def check_matched_suffix(vm, image, root, env, reference):
    selection = None
    has_object_capture = sys.platform in ("darwin", "linux")
    for clock in (("0", "1") if has_object_capture else ("0",)):
        objects = []
        for mode in ("interpret", "native"):
            report = root / f"comparison-{clock}-{mode}.csv"
            options = dict(env, CREXX_RXVM_JIT="recursive", CREXX_RXVM_JIT_HOT_THRESHOLD="2",
                           CREXX_RXVM_JIT_RECURSIVE_PROCEDURE="project",
                           CREXX_RXVM_JIT_RECURSIVE_COMPARE=mode,
                           CREXX_RXVM_JIT_RECURSIVE_COMPARE_OUTPUT=str(report),
                           CREXX_RXVM_JIT_RECURSIVE_COMPARE_CLOCK=clock)
            if has_object_capture and clock == "0":
                object_path = report.with_suffix(".o")
                objects.append(object_path)
                options["CREXX_RXVM_JIT_GENERAL_OBJECT"] = str(object_path)
                if mode == "native":
                    code_map = report.with_suffix(".map")
                    options["CREXX_RXVM_JIT_CODE_MAP"] = str(code_map)
            same_execution(reference, execute([vm, image], options))
            with report.open(newline="") as stream:
                rows = list(csv.DictReader(stream))
            require(len(rows) == 1, rows)
            row = rows[0]
            require(row["mode"] == mode and row["clock"] == clock
                    and row["decision"] == "compiled" and row["compiled"] == "1"
                    and row["heat"] == row["threshold"] == "2" and row["members"] == "2"
                    and row["retired_early"] == row["rc"] == "0", row)
            if "CREXX_RXVM_JIT_CODE_MAP" in options:
                check_recursive_code_map(code_map, row)
            expected_native = mode == "native"
            require((int(row["patches"]) > 0) == expected_native
                    and row["entered"] == str(int(expected_native)), row)
            current = tuple(row[key] for key in
                            ("module", "procedure_pc", "call_module", "call_pc", "members", "bodies"))
            if selection is None:
                selection = current
            require(current == selection, (selection, current))
            times = [int(row[key]) for key in ("prefix_ns", "compile_ns", "setup_ns",
                     "suffix_ns", "retirement_ns", "suffix_with_cleanup_ns")]
            if clock == "0":
                require(not any(times), row)
            else:
                prefix, compilation, _, suffix, retire, inclusive = times
                require(prefix > 0 and compilation > 0 and suffix > 0
                        and inclusive >= suffix + retire, row)
        if objects:
            first, second = (path.read_bytes() for path in objects)
            require(bool(first) and first == second, "matched recursive object changed between arms")


def check_recursive_code_map(path, comparison):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
    from sample_report import read_code_map

    contents = path.read_text(encoding="utf-8")
    pid = int(contents.splitlines()[0].rsplit("_pid_", 1)[1])
    group = comparison["procedure_pc"]
    ranges = read_code_map(contents, pid)
    # The two recursive procedures and their supported leaf are emitted as
    # separate functions, including the member selected at the wrapper PC.
    expected = {f"rxvm_general_pc_{group}_pid_{pid}"}
    expected.update(f"rxvm_procedure_{pc}_group_{group}_pid_{pid}" for pc in (142, 148, 197))
    require(len(ranges) == len(expected) and {label for _, _, label in ranges} == expected, ranges)


def check_call_windows(assembler, stock, jit, root, env, asynchronous):
    image = root / "recursive_call_window.rxbin"
    source = Path(__file__).with_name("recursive_call_window.rxas")
    assembled = execute([assembler, "-n", "-o", image, source], env)
    require(assembled.returncode == 0, assembled.stderr)
    reference = execute([stock, image], env)
    expected = "PASS: mapped call windows preserve aliases and native returns\n"
    require((reference.returncode, reference.stdout, reference.stderr) == (0, expected, ""),
            reference)
    profile = root / "call-windows.csv"
    options = dict(env, CREXX_RXVM_JIT="recursive", CREXX_RXVM_JIT_HOT_THRESHOLD="2",
                   CREXX_RXVM_JIT_RECURSIVE_PROCEDURE="walk",
                   CREXX_RXVM_JIT_RECURSIVE_DIRECT_ROOT="1",
                   CREXX_RXVM_JIT_RECURSIVE_SUPPORT="lookup,hash",
                   CREXX_RXVM_JIT_RECURSIVE_ENTRIES="cycle", CREXX_RXVM_JIT_PROFILE=str(profile))
    same_execution(reference, execute([jit, image], options))
    with profile.open(newline="") as stream:
        rows = [row for row in csv.DictReader(stream) if row["compiled"] == "1"]
    require(len(rows) == 1 and rows[0]["procedure"] == "walk", rows)
    row = rows[0]
    edges = callsites(row)
    require(len(edges) == 2 and all(0 < returned == pushed
                                   for _, _, pushed, returned in edges), edges)
    require({caller[:2] for caller, _, _, _ in edges} &
            {callee for _, callee, _, _ in edges}, edges)
    require(sum(item.startswith("call-guard@") and item.endswith("=1")
                for item in row["general_exits_by_pc"].split("|")) == 1, row)
    if asynchronous:
        from async_signal import with_signal

        (module, entry), = (callee for caller, callee, _, _ in edges
                            if caller[1] == int(row["procedure_pc"]))
        interrupted = (0, f"External mapped child origin={entry}\n{expected}", "")
        require(with_signal(jit, image, env, native=False, pc=entry, visits=2) == interrupted,
                "Interpreter did not resume the mapped child")
        require(with_signal(jit, image, options, native=True, pc=entry) == interrupted,
                "Native poll did not resume the mapped child")
        with profile.open(newline="") as stream:
            row, = [row for row in csv.DictReader(stream) if row["compiled"] == "1"]
        require(row["interrupts"] == "1" and
                f"poll@{module}:{entry}:{entry}=1" in row["general_exits_by_pc"].split("|"),
                row)


def main():
    mode, assembler, stock, jit = sys.argv[1:]
    env = {key: value for key, value in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory(prefix="rxvm recursion ") as directory:
        root = Path(directory)
        if mode == "return-rejoin":
            check_return_rejoin(assembler, stock, jit, root, env)
            return
        if mode in ("call-windows", "call-windows-async"):
            check_call_windows(assembler, stock, jit, root, env, mode == "call-windows-async")
            return
        image = root / "recursive_group.rxbin"
        assembled = execute([assembler, "-n", "-o", image, Path(__file__).with_suffix(".rxas")], env)
        require(assembled.returncode == 0, assembled.stderr)
        if mode == "async":
            check_async(jit, image, root, env)
            return
        reference = execute([stock, image], env)
        require((reference.returncode, reference.stdout, reference.stderr) == (0, EXPECTED, ""),
                reference)
        same_execution(reference, execute([jit, image], env))
        check_matched_suffix(jit, image, root, env, reference)

        standard = None
        for threshold, backedges, cycle_entries in (
                (2, False, False), (1000, False, False), (2, True, False), (2, False, True)):
            profile = root / f"sites-{threshold}-{backedges}-{cycle_entries}.csv"
            options = dict(env, CREXX_RXVM_JIT="recursive",
                           CREXX_RXVM_JIT_HOT_THRESHOLD=str(threshold),
                           CREXX_RXVM_JIT_PROFILE=str(profile))
            if backedges:
                options["CREXX_RXVM_JIT_RECURSIVE_BACKEDGES"] = "1"
            if cycle_entries:
                options["CREXX_RXVM_JIT_RECURSIVE_ENTRIES"] = "cycle"
            same_execution(reference, execute([jit, image], options))
            with profile.open(newline="") as stream:
                rows = list(csv.DictReader(stream))
            loops = [row for row in rows if row["region_kind"] == "general-loop"]
            require(bool(loops) == backedges, rows)
            if backedges:
                require(len(loops) == 1 and loops[0]["procedure"] == "main"
                        and loops[0]["compiled"] == "1" and int(loops[0]["entries"]) > 0, loops)
            recursive = [row for row in rows if row["region_kind"] == "general-recursive"]
            require(recursive and len(recursive) + len(loops) == len(rows)
                    and all(row["procedure"] in ("project", "project_body")
                            and row["taken_backedges"] == "0" for row in recursive), rows)
            compiled = [row for row in recursive if row["compiled"] == "1"]
            if threshold == 1000:
                require(not compiled and all(row["decision"] == "cold" for row in recursive), rows)
                continue
            require(len(compiled) == 1, rows)
            site = compiled[0]
            require(site["recursive_reentries"] == "2" and site["recursive_members"] == "2"
                    and site["recursive_peak_depth"] == "128" and site["signals"] == "1"
                    and int(site["recursive_depth_bailouts"]) > 0
                    and "helper-signal@" in site["general_exits_by_pc"], site)
            edges = callsites(site)
            require(len(edges) == 4 and len({edge[0] for edge in edges}) == 4, edges)
            require(all(0 < returned <= pushed and caller[:2] != callee
                        for caller, callee, pushed, returned in edges), edges)
            require(sum(edge[2] for edge in edges) == int(site["general_calls"])
                    and sum(edge[3] for edge in edges) <= int(site["general_returns"]), site)
            require(sum(pushed - returned for _, _, pushed, returned in edges) > 0, edges)
            installations = int(site["general_installations"])
            if cycle_entries:
                expected_edges, standard_installations = standard
                require(edges == expected_edges and installations < standard_installations, site)
            elif not backedges:
                standard = edges, installations


if __name__ == "__main__":
    main()
