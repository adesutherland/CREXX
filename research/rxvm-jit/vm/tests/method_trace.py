"""Exercise native field updates, branch exits and interruption after a store."""

import csv
import os
from pathlib import Path
import sys
import tempfile

from hot_signals import execute, require, same_execution


def site_row(path, procedure, kind):
    with path.open(newline="") as stream:
        rows = [row for row in csv.DictReader(stream)
                if row["procedure"] == procedure and row["region_kind"] == kind]
    require(len(rows) == 1, rows)
    return rows[0]


def method_row(path, procedure):
    return site_row(path, procedure, "method-trace")


def method_settings(env, path, mode="methods", threshold=1):
    return dict(env, CREXX_RXVM_JIT=mode, CREXX_RXVM_JIT_HOT_THRESHOLD=str(threshold),
                CREXX_RXVM_JIT_PROFILE=str(path))


def check_method_side_exits(row, expected):
    field = row["method_side_exits_by_pc"]
    entries = field.split("|") if field else []
    pairs = [entry.split("=") for entry in entries]
    counts = {int(pc): int(count) for pc, count in pairs}
    require(len(counts) == len(entries) and counts == expected
            and sum(counts.values()) == int(row["method_side_exits"]), row)


def check_retired_exits(row, expected):
    field = row["native_retired_by_exit"]
    entries = field.split("|") if field else []
    counts = {}
    for entry in entries:
        outcome, pc_and_count = entry.split("@")
        pc, retired_and_count = pc_and_count.split(":")
        retired, count = retired_and_count.split("=")
        counts[(outcome, int(pc), int(retired))] = int(count)
    require(len(counts) == len(entries) and counts == expected
            and row["native_retired_unknown"] == "0"
            and sum(counts.values()) == int(row["exits"]), row)


def check_fixture(root, env, args, asynchronous):
    assembler, stock, jit = args
    image = root / "method.rxbin"
    result = execute([assembler, "-n", "-o", image, Path(__file__).with_suffix(".rxas")], env)
    require(result.returncode == 0, result)
    expected = "PASS: method returns, forward exit and shared field\n"
    profile = root / "fixture.csv"
    settings = method_settings(env, profile)
    if asynchronous:
        from async_signal import with_signal

        # First instruction after ISETATTR1 in the unoptimized fixture.
        after_store = 0x60
        for native, mode in ((False, env), (True, settings)):
            result = with_signal(jit, image, mode, native, pc=after_store, visits=1)
            require(result == (0, f"interrupt at {after_store} after write 5\n" + expected, ""),
                    result)
    else:
        reference = execute([stock, image], env)
        require((reference.returncode, reference.stdout, reference.stderr) ==
                (0, expected, ""), reference)
        same_execution(reference, execute([jit, image], settings))
    row = method_row(profile, "advance")
    require(row["compiled"] == "1" and row["entries"] == "3" and
            row["method_side_exits"] == "1" and row["interrupts"] == str(int(asynchronous))
            and row["guards"] == row["runtime_guards"] == "0", row)
    # The BRF fallthrough after the fixture's method prefix.
    fallthrough = int(row["header_pc"]) + 35
    check_method_side_exits(row, {fallthrough: 1})
    retired = {("normal", int(row["exit_pc"]), 10): 1 if asynchronous else 2,
               ("side", fallthrough, 10): 1}
    if asynchronous:
        retired[("interrupt", after_store, 6)] = 1
    check_retired_exits(row, retired)


def check_bounce(root, env, args):
    stock, jit, image, library = args
    workload = [image, library, "-a", "1"]
    reference = execute([stock, *workload], env)
    require(reference.returncode == 0 and "repetitions=1 result=1331" in reference.stdout
            and "PASS: AWFY Bounce" in reference.stdout, reference)
    path = root / "bounce.csv"
    same_execution(reference, execute([jit, *workload], method_settings(env, path)))
    row = method_row(path, "§awfy_bounce.bounceball.bounce")
    require(row["compiled"] == "1" and row["entries"] == row["method_visits"] == "5000"
            and row["normal_exits"] == "3669" and row["method_side_exits"] == "1331"
            and row["method_call_cache_hits"] == "4999"
            and row["taken_backedges"] == "0"
            and row["guards"] == row["runtime_guards"] == "0", row)
    header = int(row["header_pc"])
    # Counts of the first collision in source order from the seeded 100-ball,
    # 50-step workload. Offsets identify the corresponding BRF fallthroughs.
    check_method_side_exits(row, {
        header + 54: 358,
        header + 103: 354,
        header + 148: 312,
        header + 197: 307,
    })
    check_retired_exits(row, {
        ("normal", int(row["exit_pc"]), 27): 3669,
        ("side", header + 54, 15): 358,
        ("side", header + 103, 19): 354,
        ("side", header + 148, 23): 312,
        ("side", header + 197, 27): 307,
    })
    path = root / "bounce-side-path.csv"
    side = dict(env, CREXX_RXVM_JIT_SIDE_PATH="1")
    same_execution(reference, execute([jit, *workload], method_settings(side, path)))
    row = method_row(path, "§awfy_bounce.bounceball.bounce")
    require(row["entries"] == "5000" and row["normal_exits"] == "3669"
            and row["method_side_entries"] == row["method_side_completions"] == "358"
            and row["guards"] == row["runtime_guards"] == "0", row)
    check_method_side_exits(row, {
        header + 68: 358,
        header + 103: 354,
        header + 148: 312,
        header + 197: 307,
    })
    check_retired_exits(row, {
        ("normal", int(row["exit_pc"]), 27): 3669,
        ("side", header + 68, 19): 358,
        ("side", header + 103, 19): 354,
        ("side", header + 148, 23): 312,
        ("side", header + 197, 27): 307,
    })
    check_bounce_caller_loop(root, env, jit, workload, reference)


def caller_settings(env, path=None):
    settings = dict(env, CREXX_RXVM_JIT_CALLER_LOOP="1", CREXX_RXVM_JIT_HOT_THRESHOLD="1")
    if path is None:
        settings.pop("CREXX_RXVM_JIT_PROFILE", None)
    else:
        settings["CREXX_RXVM_JIT_PROFILE"] = str(path)
    return settings


def check_caller_profile(row, visits, links, around, operations, interrupts=0):
    normal = links + around
    expected = {
        "compiled": "1", "decision": "compiled", "reason": "eligible",
        "caller_visits": str(visits), "entries": str(normal + interrupts),
        "exits": str(normal + interrupts), "normal_exits": str(normal),
        "attribute_links": str(links), "around_exits": str(around),
        "caller_operations": str(operations), "interrupts": str(interrupts),
        "guards": "0", "runtime_guards": "0", "native_iterations": "0",
    }
    require(all(row[key] == value for key, value in expected.items()), row)


def check_bounce_caller_loop(root, env, jit, workload, reference):
    import re
    import subprocess

    for combined in (False, True):
        path = root / ("bounce-caller-and-handoff.csv" if combined else "bounce-caller.csv")
        settings = caller_settings(env, path)
        code_map = None
        if combined:
            settings.update(CREXX_RXVM_JIT="methods", CREXX_RXVM_JIT_CALL_HANDOFF="1")
            if sys.platform in ("darwin", "linux"):
                code_map = root / "bounce-regions.map"
        command = [jit, *workload]
        if code_map is None:
            result = execute(command, settings)
        else:
            settings["CREXX_RXVM_JIT_CODE_MAP"] = str(code_map)
            with subprocess.Popen(command, env=settings, stdout=subprocess.PIPE,
                                  stderr=subprocess.PIPE, text=True) as process:
                pid = process.pid
                try:
                    stdout, stderr = process.communicate(timeout=30)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.communicate()
                    raise
                result = subprocess.CompletedProcess(command, process.returncode, stdout, stderr)
        same_execution(reference, result)
        row = site_row(path, "§awfy_bounce.bouncebenchmark.run", "caller-loop")
        # Each of 5,000 returns executes BRF, BCTP, IGT and BRT. The 1,331
        # true results also count, and 4,950 nonfinal trips link the next ball.
        check_caller_profile(row, visits=5000, links=4950, around=50,
                             operations=4 * 5000 + 1331 + 4950)
        # The independent seeded workload counts eleven true returns on
        # the last ball of a step. The other 1,320 true returns link again.
        mkref, done = int(row["exit_pc"]), int(row["taken_pc"])
        check_retired_exits(row, {
            ("normal", mkref, 5): 3630, ("normal", mkref, 6): 1320,
            ("normal", done, 4): 39, ("normal", done, 5): 11,
        })
        if combined:
            method = method_row(path, "§awfy_bounce.bounceball.bounce")
            require(method["entries"] == "5000" and method["method_call_handoffs"] == "4999",
                    method)
        if code_map is not None:
            expected_labels = {f"rxvm_method_pc_{method['header_pc']}_pid_{pid}",
                               f"rxvm_caller_pc_{row['header_pc']}_pid_{pid}"}
            records = code_map.read_text(encoding="utf-8").splitlines()
            require(len(records) == 2, records)
            ranges = []
            for record in records:
                match = re.fullmatch(r"([0-9a-f]+) ([0-9a-f]+) (\S+)", record)
                require(match is not None and match[3] in expected_labels, record)
                expected_labels.remove(match[3])
                start, size = int(match[1], 16), int(match[2], 16)
                require(0 < start < start + size < (1 << 64), record)
                ranges.append((start, start + size))
            ranges.sort()
            require(ranges[0][1] <= ranges[1][0], ranges)

            failed_path = root / "missing-map-directory" / "regions.map"
            failed_profile = root / "bounce-code-map-failure.csv"
            failed = execute(command, dict(settings, CREXX_RXVM_JIT_CODE_MAP=str(failed_path),
                                           CREXX_RXVM_JIT_PROFILE=str(failed_profile)))
            diagnostics = failed.stderr.splitlines()
            require(failed.returncode == reference.returncode and failed.stdout == reference.stdout
                    and len(diagnostics) == 2
                    and all(line.startswith(f"RXVM JIT code map {failed_path}:")
                            for line in diagnostics), failed)
            for region in (row, method):
                observed = site_row(failed_profile, region["procedure"], region["region_kind"])
                require(observed["compiled"] == "1" and observed["entries"] == "5000",
                        observed)


def check_caller_loop_signal(root, env, args):
    from async_signal import with_signal

    assembler, stock, jit = args
    image = root / "caller-loop-signal.rxbin"
    source = Path(__file__).with_name("caller_loop_signal.rxas")
    assembled = execute([assembler, "-n", "-o", image, source], env)
    require(assembled.returncode == 0, assembled)
    plain = "PASS: caller continuation kept returned result and live state\n"
    reference = execute([stock, image], env)
    require((reference.returncode, reference.stdout, reference.stderr) ==
            (0, plain, ""), reference)

    path = root / "caller-loop-reference.csv"
    same_execution(reference, execute([jit, image], caller_settings(env, path)))
    row = site_row(path, "main", "caller-loop")
    check_caller_profile(row, visits=3, links=2, around=1, operations=16)
    mkref, done = int(row["exit_pc"]), int(row["taken_pc"])
    check_retired_exits(row, {
        ("normal", mkref, 5): 1, ("normal", mkref, 6): 1, ("normal", done, 5): 1,
    })
    # The prefix before MINLINKATTR1 is IGT (four words), then BRT (three).
    pc = int(row["attribute_pc"]) - 7
    expected = (0, f"caller interrupt at {pc} count=1 index=2 calls=1\n" + plain, "")
    observed = with_signal(jit, image, env, native=False, pc=pc, visits=2)
    require(observed == expected, observed)
    path = root / "caller-loop-interrupt.csv"
    observed = with_signal(jit, image, caller_settings(env, path), native=True, pc=pc, visits=1)
    require(observed == expected, observed)
    row = site_row(path, "main", "caller-loop")
    # Before the first IGT the native BRF, IADD and BCTP have retired.
    check_caller_profile(row, visits=3, links=1, around=1, operations=3 + 5 + 5,
                         interrupts=1)
    check_retired_exits(row, {
        ("interrupt", pc, 3): 1, ("normal", mkref, 5): 1, ("normal", done, 5): 1,
    })


def check_caller_loop_retirement(root, env, args, late_image):
    assembler, stock, jit = args
    image = root / "caller-loop-retirement.rxbin"
    source = Path(__file__).with_name("caller_loop_signal.rxas")
    assembled = execute([assembler, "-n", "-o", image, source], env)
    require(assembled.returncode == 0, assembled)
    invocation = [image, "-a", late_image]
    reference = execute([stock, *invocation], env)
    require((reference.returncode, reference.stdout, reference.stderr) ==
            (0, "PASS: retired caller cache after loading a module inside the callee\n", ""),
            reference)
    # The first RET populates the unprofiled cache. The second callee relinks
    # before its RET, so the cached continuation must no longer be used.
    same_execution(reference, execute([jit, *invocation], caller_settings(env)))

    path = root / "caller-loop-retirement.csv"
    same_execution(reference, execute([jit, *invocation], caller_settings(env, path)))
    row = site_row(path, "main", "caller-loop")
    check_caller_profile(row, visits=1, links=1, around=0, operations=6)


def check_call_cache(root, env, args):
    assembler, stock, jit = args
    image = root / "call-cache.rxbin"
    source = Path(__file__).with_name("method_call_cache.rxas")
    result = execute([assembler, "-n", "-o", image, source], env)
    require(result.returncode == 0, result)
    reference = execute([stock, image], env)
    require((reference.returncode, reference.stdout, reference.stderr) ==
            (0, "PASS: alternating method call sites\n", ""), reference)

    for mode, hits in (("methods", "3"), ("methods-uncached", "0")):
        path = root / f"{mode}.csv"
        same_execution(reference, execute([jit, image], method_settings(env, path, mode, 2)))
        row = method_row(path, "advance")
        # A is cold, B reaches the shared threshold, and A still needs to
        # populate its cache entry. The next three calls hit only in methods.
        require(row["compiled"] == row["normal_exits"] == "1"
                and row["method_visits"] == "6"
                and row["entries"] == row["exits"] == "5"
                and row["method_side_exits"] == "4"
                and row["guards"] == row["runtime_guards"] == "0"
                and row["method_call_cache_hits"] == hits, row)
        check_method_side_exits(row, {int(row["header_pc"]) + 35: 4})

    cold_path = root / "call-cache-cold.csv"
    same_execution(reference, execute([jit, image], method_settings(env, cold_path, threshold=7)))
    cold = method_row(cold_path, "advance")
    require(cold["decision"] == "cold" and cold["method_visits"] == "6"
            and cold["compiled"] == cold["entries"] == cold["method_call_cache_hits"] == "0",
            cold)
    check_method_side_exits(cold, {})


def check_call_cache_retirement(root, env, args):
    assembler, stock, jit = args
    image = root / "cache-retirement.rxbin"
    source = Path(__file__).with_name("method_cache_retirement.rxas")
    late_source = root / "cache-retirement-late.rxas"
    late_image = late_source.with_suffix(".rxbin")
    late_source.write_text(".globals=0\n\ncache_retirement_marker() .locals=0\n    ret 0\n")
    for source_path, image_path in ((source, image), (late_source, late_image)):
        result = execute([assembler, "-n", "-o", image_path, source_path], env)
        require(result.returncode == 0, result)

    invocation = [image, "-a", late_image]
    reference = execute([stock, *invocation], env)
    require((reference.returncode, reference.stdout, reference.stderr) ==
            (0, "PASS: retired method cache after loading a module\n", ""), reference)

    profile = root / "cache-retirement.csv"
    enabled = dict(env, CREXX_RXVM_JIT_CALL_HANDOFF="1")
    same_execution(reference, execute([jit, *invocation], method_settings(enabled, profile)))
    row = method_row(profile, "advance")
    # The first call compiles and the second uses the handoff. Three more
    # calls from that CALL1 execute after the load retires the method site.
    require(row["compiled"] == row["method_call_cache_hits"] == row["method_call_handoffs"] == "1"
            and row["method_visits"] == row["entries"] == row["exits"] == row["normal_exits"] == "2"
            and row["method_side_exits"] == row["guards"] == row["runtime_guards"] == "0", row)
    return late_image


def check_call_handoff(root, env, args, asynchronous):
    assembler, stock, jit = args
    image = root / "method-handoff.rxbin"
    source = Path(__file__).with_name("method_handoff.rxas")
    assembled = execute([assembler, "-n", "-o", image, source], env)
    require(assembled.returncode == 0, assembled)
    enabled = dict(env, CREXX_RXVM_JIT_CALL_HANDOFF="1")
    plain = "PASS: warmed call returned all field updates\n"
    reference = execute([stock, image], env)
    require((reference.returncode, reference.stdout, reference.stderr) == (0, plain, ""), reference)

    profile = root / "handoff-plain.csv"
    same_execution(reference, execute([jit, image], method_settings(enabled, profile)))
    row = method_row(profile, "advance")
    require(row["method_call_handoffs"] == "2"
            and row["entries"] == row["normal_exits"] == "3", row)
    body_pc = int(row["header_pc"])

    if asynchronous:
        from async_signal import with_signal

        # ASSERTINITIALIZED is two words and NUMSCI four words. Compare the
        # second visit at each boundary, after the first CALL1 filled its site.
        for name, pc, native in (("assert", body_pc - 6, False),
                                 ("numsci", body_pc - 4, False),
                                 ("body", body_pc, True)):
            profile = root / f"handoff-{name}.csv"
            expected = (0, f"handoff interrupt at {pc} after write 5\n" + plain, "")
            stock_signal = with_signal(jit, image, env, native=False, pc=pc, visits=2)
            require(stock_signal == expected, stock_signal)
            result = with_signal(jit, image, method_settings(enabled, profile),
                                 native=native, pc=pc, visits=2)
            require(result == expected, result)
            row = method_row(profile, "advance")
            require(row["method_call_handoffs"] == ("2" if native else "1")
                    and row["interrupts"] == str(int(native)), row)
        return

    expected_modes = {
        "uninitialized": ("PASS: warmed call rejected an uninitialized receiver\n", "1", "0", "0"),
        "overflow": (f"handoff overflow at {body_pc + 26}\n"
                     "PASS: warmed call preserved the earlier write on overflow\n",
                     "3", "2", "1"),
    }
    for name, (output, entries, handoffs, guards) in expected_modes.items():
        invocation = [image, "-a", name]
        reference = execute([stock, *invocation], env)
        require((reference.returncode, reference.stdout, reference.stderr) ==
                (0, output, ""), reference)
        profile = root / f"handoff-{name}.csv"
        same_execution(reference, execute([jit, *invocation], method_settings(enabled, profile)))
        row = method_row(profile, "advance")
        require((row["entries"], row["method_call_handoffs"], row["guards"]) ==
                (entries, handoffs, guards), row)


def check_overflow(root, env, args):
    assembler, stock, jit = args
    image = root / "overflow.rxbin"
    source = Path(__file__).with_name("method_overflow.rxas")
    result = execute([assembler, "-n", "-o", image, source], env)
    require(result.returncode == 0, result)
    reference = execute([stock, image], env)
    # Word 78 is the second IADD. The handler skips that instruction.
    require((reference.returncode, reference.stdout, reference.stderr) ==
            (0, "overflow at 78\nPASS: checked add preserved destination and earlier write\n", ""),
            reference)
    path = root / "overflow.csv"
    same_execution(reference, execute([jit, image], method_settings(env, path)))
    row = method_row(path, "update")
    require(row["entries"] == row["guards"] == "1" and
            row["runtime_guards"] == row["normal_exits"] == row["signals"] == "0", row)
    check_method_side_exits(row, {})
    check_retired_exits(row, {("guard", 78, 7): 1})


def check_side_path(root, env, args, asynchronous):
    assembler, stock, jit = args
    image = root / "method-side-path.rxbin"
    source = Path(__file__).with_name("method_side_path.rxas")
    result = execute([assembler, "-n", "-o", image, source], env)
    require(result.returncode == 0, result)
    expected = "PASS: side clamp, opposite branch, live alias and fallback\n"
    profile = root / "side-path.csv"
    settings = method_settings(dict(env, CREXX_RXVM_JIT_SIDE_PATH="1"), profile)
    if asynchronous:
        from async_signal import with_signal

        # The first instruction after the side path's ISETATTR1.
        after_clamp = 0x87
        for native, mode in ((False, env), (True, settings)):
            result = with_signal(jit, image, mode, native, pc=after_clamp, visits=1)
            require(result == (0, f"side interrupt at {after_clamp} after clamp 10\n"
                                  + expected, ""), result)
    else:
        reference = execute([stock, image], env)
        require((reference.returncode, reference.stdout, reference.stderr) ==
                (0, expected, ""), reference)
        same_execution(reference, execute([jit, image], settings))

    selected = method_row(profile, "clamp")
    require(selected["compiled"] == "1" and selected["entries"] == "2"
            and selected["normal_exits"] == "1"
            and selected["method_side_entries"] == "1"
            and selected["method_side_completions"] == str(int(not asynchronous))
            and selected["interrupts"] == str(int(asynchronous))
            and selected["guards"] == selected["runtime_guards"] == "0", selected)
    # The resumed PC is SWAPCALL even though the original cold exit is LOAD.
    check_method_side_exits(
        selected, {} if asynchronous else {int(selected["header_pc"]) + 47: 1})
    # The branch retires at nine. Only the main path executes the LOAD
    # after it. Count two side operations before the interrupt or four
    # before the side resume, rather than adding them to main trace length.
    retired = {("normal", int(selected["exit_pc"]), 10): 1}
    if asynchronous:
        retired[("interrupt", after_clamp, 11)] = 1
    else:
        retired[("side", int(selected["header_pc"]) + 47, 13)] = 1
    check_retired_exits(selected, retired)
    unsupported = method_row(profile, "unfused_call")
    require(unsupported["compiled"] == unsupported["entries"] == "1"
            and unsupported["method_side_entries"] == "0"
            and unsupported["method_side_completions"] == "0", unsupported)
    check_method_side_exits(unsupported, {int(unsupported["header_pc"]) + 29: 1})


if __name__ == "__main__":
    mode, *args = sys.argv[1:]
    env = {k: v for k, v in os.environ.items() if not k.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory(prefix="rxvm method ") as directory:
        if mode == "bounce":
            check_bounce(Path(directory), env, args)
        else:
            check_fixture(Path(directory), env, args, mode == "signal")
            cold_interrupts = dict(env, CREXX_RXVM_JIT_COLD_INTERRUPTS="1")
            private_temp = dict(env, CREXX_RXVM_JIT_PRIVATE_TEMP="1")
            check_fixture(Path(directory), private_temp, args, mode == "signal")
            if mode == "fixture":
                from check_profile_report import check_profile_report

                check_profile_report(Path(directory), env)
                check_overflow(Path(directory), env, args)
                check_overflow(Path(directory), cold_interrupts, args)
                check_overflow(Path(directory), private_temp, args)
                check_call_cache(Path(directory), env, args)
                late_image = check_call_cache_retirement(Path(directory), env, args)
                check_caller_loop_retirement(Path(directory), env, args, late_image)
                check_side_path(Path(directory), env, args, False)
                check_side_path(Path(directory), private_temp, args, False)
                check_call_handoff(Path(directory), env, args, False)
            elif mode == "signal":
                check_fixture(Path(directory), cold_interrupts, args, True)
                check_side_path(Path(directory), private_temp, args, True)
                check_call_handoff(Path(directory), env, args, True)
                check_caller_loop_signal(Path(directory), env, args)
