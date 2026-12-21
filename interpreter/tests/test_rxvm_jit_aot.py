#!/usr/bin/env python3
"""RXVM Frontier automatic JIT (--jit) and rxforge zero-LLVM native/wasm32 AOT suite."""

import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time


FIXTURE_TEMPLATE = """\
.globals=1
g0 .expose=prod.global

main() .locals=10
    load g0, 10
    load r2, 0
    load r4, 1
loop:
    bgt done, r4, 32
    load r5, 2
    imult r6, r4, 3
    icopy r7, r4
    call r3, step_entry(), r5
    iadd r2, r2, r3
    inc r4
    br loop
done:
    load r8, 12
    call1 r9, fib(), r8
    iadd r2, r2, r9
    itos r2
    concat r1, "{tag}:", r2
    say r1
    call r1, catch_bad_stoi()
    say r1
    ret 0

fib() .locals=4
    ble base, a1, 1
    isub r1, a1, 1
    call1 r2, fib(), r1
    isub r1, a1, 2
    call1 r3, fib(), r1
    iadd r0, r2, r3
    ret r0
base:
    ret a1

leaf_add() .locals=3
    iadd r0, a1, a2
    iadd r0, r0, g0
    ret r0

grow_and_check() .locals=6
    minattrs a1, a2, 0
    attrlink r1, a1, a2
    icopy r1, a3
    unlink r1
    attrlink r2, a1, 1
    refmake r3, r2
    unlink r2
    reflink r4, r3
    icopy r5, r4
    unlink r4
    iadd r0, r5, a3
    ret r0

string_probe() .locals=8
    seq r2, a1, "ok"
    rne r3, a1, "building"
    req r4, a1, "007"
    strlen r5, a1
    load r6, 0
    strchar r7, a1, r6
    iadd r0, r2, r3
    iadd r0, r0, r4
    iadd r0, r0, r5
    iadd r0, r0, r7
    ret r0

step_entry() .locals=11
    null r10
    load r1, 2
    icopy r2, a1
    icopy r3, a2
    call r4, leaf_add(), r1

    load r5, 3
    link r6, r10
    icopy r7, r4
    icopy r8, a2
    call r9, grow_and_check(), r5
    unlink r6

    load r1, "ok"
    beq str_call, a2, 5
    load r1, "7"
str_call:
    call1 r2, string_probe(), r1
    iadd r0, r9, r2
    ret r0

bad_stoi_leaf() .locals=3
    stoi r1, a1
    ret r1

catch_bad_stoi() .locals=5
    sigbr conv_caught, "CONVERSION_ERROR"
    load r1, 12
    load r2, "123"
    load r3, 0
s_loop:
    bgt s_fail, r3, 12
    beq trigger_bad, r3, 11
    call1 r4, bad_stoi_leaf(), r2
    iadd r1, r1, r4
    inc r3
    br s_loop
trigger_bad:
    load r2, "not_an_int"
    call1 r4, bad_stoi_leaf(), r2
s_fail:
    ret "FAIL: missed conversion error"
conv_caught:
    itos r1
    concat r0, "CONV_OK:", r1
    ret r0
"""

STDLIB_REXX_SOURCE = """\
options levelb
import rxfnsb

main: procedure = .int
  sum = 0
  do i = 1 to 250
    sum = sum + length(reverse("forge-" || i))
  end
  say "FORGE_STDLIB_OK=" || sum
  return 0
"""


def require(cond: bool, msg) -> None:
    if not cond:
        raise AssertionError(str(msg))


def parse_prefixed_kv(stderr: str, prefix: str) -> dict[str, str]:
    for line in stderr.splitlines():
        if line.startswith(prefix):
            out: dict[str, str] = {}
            for tok in line[len(prefix):].split():
                if "=" in tok:
                    k, v = tok.split("=", 1)
                    out[k] = v
            return out
    return {}


def parse_stats(stderr: str) -> dict[str, str]:
    return parse_prefixed_kv(stderr, "[rxvm_jit_auto] ")


def parse_forge_stats(stderr: str) -> dict[str, str]:
    return parse_prefixed_kv(stderr, "[rxforge] ")


def run_cmd(cmd, env, cwd=None):
    return subprocess.run(
        [str(c) for c in cmd],
        env=env,
        cwd=str(cwd) if cwd else None,
        capture_output=True,
        text=True,
        timeout=90,
    )


def assemble(rxas: Path, out_stem: Path, tag: str, env: dict[str, str]) -> Path:
    src = out_stem.with_suffix(".rxas")
    src.write_text(FIXTURE_TEMPLATE.format(tag=tag), encoding="utf-8")
    res = run_cmd([rxas, "-n", "-o", str(out_stem), str(src)], env)
    require(res.returncode == 0, f"rxas failed:\n{res.stdout}\n{res.stderr}")
    rxbin = out_stem.with_suffix(".rxbin")
    require(rxbin.is_file(), f"missing {rxbin}")
    return rxbin


def extract_gnu_ar_members(archive_path: Path) -> list[tuple[str, bytes]]:
    data = archive_path.read_bytes()
    require(data.startswith(b"!<arch>\n"), f"{archive_path} is not a Unix/GNU archive")
    pos = 8
    long_names = b""
    members: list[tuple[str, bytes]] = []
    while pos + 60 <= len(data):
        hdr = data[pos : pos + 60]
        require(hdr[58:60] == b"`\n", f"corrupt archive header at {pos}")
        raw_name = hdr[0:16].decode("latin1").rstrip(" ")
        size = int(hdr[48:58].decode("ascii").strip())
        body_start = pos + 60
        body = data[body_start : body_start + size]
        pos = body_start + size + (size & 1)
        if raw_name in ("/", "/SYM64/"):
            continue
        if raw_name == "//":
            long_names = body
            continue
        if raw_name.startswith("/") and raw_name[1:].isdigit() and long_names:
            off = int(raw_name[1:])
            end = long_names.find(b"/", off)
            nl = long_names.find(b"\n", off)
            if end == -1 or (nl != -1 and nl < end):
                end = nl if nl != -1 else len(long_names)
            name = long_names[off:end].decode("utf-8", errors="replace")
        elif raw_name.startswith("#1/") and raw_name[3:].isdigit():
            nlen = int(raw_name[3:])
            name = body[:nlen].rstrip(b"\x00").decode("utf-8", errors="replace")
            body = body[nlen:]
        else:
            name = raw_name.rstrip("/")
        members.append((name, body))
    return members


def find_node_binary() -> str | None:
    found = shutil.which("node")
    if found:
        return found
    for cand in ("/opt/homebrew/bin/node", "/usr/local/bin/node", "/usr/bin/node"):
        if os.path.isfile(cand) and os.access(cand, os.X_OK):
            return cand
    return None


def exe_path(stem: Path) -> Path:
    return stem.with_suffix(".exe") if os.name == "nt" else stem


def assemble_witness(rxas, source, work, env):
    rxbin = work / (source.stem + ".rxbin")
    asm = run_cmd([rxas, "-n", "-o", rxbin, source], env)
    require(asm.returncode == 0 and rxbin.is_file(), f"{source.name} assembly failed:\n{asm.stderr}")
    return rxbin


def run_forged_witness(rxforge, rxbin, flags, expected, iso, env):
    executable = exe_path(iso / (rxbin.stem + ("_stripped" if flags else "_full")))
    build = run_cmd([rxforge, "-O2", *flags, "--no-stdlib", "-o", executable, rxbin], env)
    require(build.returncode == 0, f"{rxbin.name} rxforge {flags}:\n{build.stderr}")
    run = run_cmd([executable], env, cwd=iso)
    require(run.returncode == 0 and run.stdout.splitlines() == expected,
            f"{rxbin.name} rxforge {flags}: expected {expected}, got {run.stdout!r}\n{run.stderr}")
    return executable, build, run


def check_core_providers(rxas, rxforge, work, env):
    for name, symbol, provider, result, args, error in [
        ("core_parse", "rxparse.cursor.next", "rxparse", ".int", "", None),
        ("core_invoke", "rxinvoke.integer", "rxinvoke", ".rxinvoke..scalar", "value=.int", None),
        ("result_conflict", "rxparse.cursor.next", "rxparse", ".string", "",
         "rxparse does not supply compatible callable rxparse.cursor.next"),
        ("argument_conflict", "rxinvoke.integer", "rxinvoke", ".rxinvoke..scalar", "value=.string",
         "rxinvoke does not supply compatible callable rxinvoke.integer"),
        ("identity_conflict", "rxparse.cursor.next", "rxinvoke", ".int", "",
         "rxinvoke does not supply compatible callable rxparse.cursor.next"),
        ("external", "other.call", "absent_test_provider", ".int", "",
         "required RXPA provider absent_test_provider"),
    ]:
        source = work / f"provider_{name}.rxas"
        source.write_text(f""".globals=0
binding() .expose={symbol}
    .meta "{symbol}"="b" "{result}" binding() "{args}"
    .meta "{symbol}"=".provider" "{provider}"
main() .locals=1
    say "READY"
    ret 0
""", encoding="utf-8")
        rxbin = assemble_witness(rxas, source, work, env)
        output = exe_path(work / source.stem)
        build = run_cmd([rxforge, "--no-stdlib", "-o", output, rxbin], env)
        if error:
            require(build.returncode == 2 and error in build.stderr and not output.exists(),
                    f"{name}: expected {error!r}, got exit {build.returncode}\n{build.stderr}")
        else:
            require(build.returncode == 0 and output.is_file(), f"{name}: {build.stderr}")
            run = run_cmd([output], env, cwd=work)
            require(run.returncode == 0 and run.stdout.splitlines() == ["READY"],
                    f"{name}: standalone startup failed\n{run.stdout}\n{run.stderr}")


def check_command_status(rxas, vm, rxforge, work, iso, env):
    # Successful initializer entry must not count as entering main.
    source = work / "library_only.rxas"
    source.write_text(""".globals=0
boot() .locals=1 .expose=fixture.boot
    .meta "fixture.boot"="b" ".void" boot() ""
    .meta "fixture.boot"=".initializer" ".void" boot() ""
    ret
helper() .locals=1 .expose=fixture.helper
    say "unexpected helper entry"
    ret 0
""", encoding="utf-8")
    rxbin = assemble_witness(rxas, source, work, env)
    executable = exe_path(iso / source.stem)
    build = run_cmd([rxforge, "--no-stdlib", "-o", executable, rxbin], env)
    require(build.returncode == 0 and executable.is_file(), build.stderr)
    for command in ([vm, "--no-autoload", rxbin], [executable], [executable, "--no-jit"]):
        run = run_cmd(command, env, cwd=iso)
        require(run.returncode == 2 and "main() not found" in run.stderr and not run.stdout,
                f"{command[0].name} running a library without main: {run}")

    # The wide RETURN narrows to the same C int as the missing-main error.
    source = work / "signed_result.rxas"
    source.write_text(""".globals=0
main() .locals=1
    getattrs r0,a1,0
    bne with_arg,r0,0
    load r0,9223372036854775807
    ret r0
with_arg:
    exit -7
""", encoding="utf-8")
    rxbin = assemble_witness(rxas, source, work, env)
    executable = exe_path(iso / source.stem)
    build = run_cmd([rxforge, "--no-stdlib", "-o", executable, rxbin], env)
    require(build.returncode == 0 and executable.is_file(), build.stderr)
    mask = 0xffffffff if os.name == "nt" else 0xff
    for command, args in (([vm, "--no-autoload", rxbin], ["-a", "arg"]),
                          ([executable], ["arg"]), ([executable, "--no-jit"], ["arg"])):
        for extra, expected in (([], -1), (args, -7)):
            run = run_cmd(command + extra, env, cwd=iso)
            require(run.returncode == (expected & mask) and not run.stdout,
                    f"{command + extra} expected process result {expected}: {run}")


def check_xtime(rxas, vm, rxforge, work, iso, env):
    source = work / "forge_xtime.rxas"
    source.write_text(""".globals=0
main() .locals=3
    xtime r0,"U"
    xtime r1,"Z"
    mtime r2
    itos r0
    itos r1
    itos r2
    say r0
    say r1
    say r2
    ret 0
""", encoding="utf-8")
    rxbin = assemble_witness(rxas, source, work, env)
    executable = exe_path(iso / source.stem)
    build = run_cmd([rxforge, "--no-stdlib", "-o", executable, rxbin], env)
    require(build.returncode == 0 and executable.is_file(), f"{source.name}: {build.stderr}")

    if os.name == "nt":
        # Use the CRT's fixed-offset TZ form and allow clock sampling granularity.
        local_tz, local_west = "EST5", 5 * 3600
        precision_us = 20_000
    else:
        # Overlapping rules put the current date well inside daylight time.
        if 4 <= time.gmtime().tm_mon <= 10:
            local_tz = "EST5EDT,M3.1.0,M12.1.0"
        else:
            local_tz = "EST5EDT,M9.1.0,M6.1.0"
        local_west = 4 * 3600
        precision_us = 0

    day_us = 24 * 3600 * 1_000_000
    for tz, standard_west, wall_clock_west in [("UTC0", 0, 0), (local_tz, 5 * 3600, local_west)]:
        for command in ([vm, "--no-jit", "--no-autoload", rxbin], [executable]):
            label = f"{command[0].name} with TZ={tz}"
            before = time.time_ns() // 1_000 - precision_us
            run = run_cmd(command, dict(env, TZ=tz), cwd=iso)
            after = time.time_ns() // 1_000 + precision_us
            values = run.stdout.splitlines()
            require(run.returncode == 0 and len(values) == 3,
                    f"{label}: expected three clock values, got {run.stdout!r}\n{run.stderr}")
            utc, zone, local = map(int, values)
            require(zone == standard_west, f"{label}: XTIME Z expected {standard_west}, got {zone}")
            # Compare time-of-day values modulo one day so midnight can fall inside the window.
            for selector, elapsed, offset in [("XTIME U", utc, 0), ("MTIME", local, wall_clock_west)]:
                earliest = before - offset * 1_000_000
                require(0 <= elapsed < day_us and (elapsed - earliest) % day_us <= after - before,
                        f"{label}: {selector} {elapsed} is outside the sampled wall-clock interval")


def check_native_rxpa(rxas, vm, rxforge, work, iso, jit_env, aot_env):
    (iso / "entries").mkdir()
    (iso / "entries" / "only.entry").touch()
    witnesses = {
        "forge_native_rxpa": ["160"],  # 32 * (two listings + match + one listing + match)
        "forge_native_rxpa_signal": [
            "INVALID_ARGUMENTS", "RXFS.LISTDIR expects a path and exposed array", "6", "2", "2",
        ],
        "forge_native_rxpa_child": ["complete", "41", "complete", "42", "2"],
    }
    for name, expected in witnesses.items():
        source = Path(__file__).with_name("rxas") / f"{name}.rxas"
        rxbin = assemble_witness(rxas, source, work, aot_env)
        for mode, env in [("--no-jit", aot_env), ("--jit", jit_env)]:
            run = run_cmd([vm, mode, rxbin], env, cwd=iso)
            require(
                run.returncode == 0 and run.stdout.splitlines() == expected,
                f"{name} {mode}: expected {expected}, got {run.stdout!r}\n{run.stderr}",
            )
            if mode == "--jit" and name == "forge_native_rxpa":
                stats = parse_stats(run.stderr)
                require(int(stats.get("root_calls", 0)) > 0 and stats.get("deopts") == "0",
                        f"RXPA hot loop did not stay native:\n{run.stderr}")

        code_words = []
        for flags in ([], ["-s"]):
            _, build, run = run_forged_witness(rxforge, rxbin, flags, expected, iso, aot_env)
            if name == "forge_native_rxpa":
                stats = parse_stats(run.stderr)
                # main has SAY. Both leaves and their separate loops run in AOT.
                require(stats.get("aot_procs") == "4" and int(stats.get("root_calls", 0)) > 0
                        and stats.get("deopts") == "0" and stats.get("sync_cold") == "0",
                        f"{name} rxforge {flags} did not use all four native bodies:\n{run.stderr}")
                words = parse_forge_stats(build.stderr).get("snap_code_words")
                require(words is not None and int(words) > 0, build.stderr)
                code_words.append(int(words))
            elif name == "forge_native_rxpa_signal":
                require(int(parse_stats(run.stderr).get("root_calls", 0)) > 0,
                        f"native signal never crossed an AOT frame:\n{run.stderr}")

        if code_words:
            # The fixed path (26 words) plus the known counted call (16)
            # and its loop (21) use two anchors. The dynamic chain stays intact.
            require(code_words[0] - code_words[1] == 26 + 16 + 21 - 2,
                    f"native caller leaf did not compact: snapshot words {code_words}")


def check_stripped_pool(rxas, vm, rxforge, rxlink, work, iso, aot_env):
    sources = Path(__file__).parent
    # The native leaf embeds 32 KiB of text and 32 KiB of binary data.
    # Its unobserved source row owns a third 32 KiB payload.
    text_literal = "forged string--/" * 2048
    binary_literal = bytes(range(256)) * 128
    source_line = "unused source++/" * 2048
    leaf = work / "forge_pool_leaf.rxas"
    template = (sources / "rxas" / "forge_pool_leaf.rxas.in").read_text(encoding="utf-8")
    leaf.write_text(template.replace("@TEXT@", text_literal)
                            .replace("@BINARY@", binary_literal.hex())
                            .replace("@SOURCE@", source_line), encoding="utf-8")
    main = assemble_witness(rxas, sources / "rxas" / "forge_pool_main.rxas", work, aot_env)
    member = assemble_witness(rxas, leaf, work, aot_env)
    shared = work / "forge_pool_linked.rxbin"
    link = run_cmd([rxlink, "-o", shared, main, member], aot_env)
    require(link.returncode == 0, f"pool witness link failed:\n{link.stderr}")

    fixtures = [
        (shared, ["65539", "live fallback text"]),
        (assemble_witness(rxas, sources / "tests_selector_descriptors.rxas", work, aot_env),
         ["PASS: Descriptor Selector Contracts"]),
        (assemble_witness(rxas, sources / "tests_breakpoint_address.rxas", work, aot_env),
         ["bp-source: say 'target'", "bp-event: 86", "bp-symbol: target",
          "breakpoint-tests-passed", "target"]),
    ]
    for rxbin, expected in fixtures:
        ref = run_cmd([vm, "--no-jit", "--no-autoload", rxbin], aot_env)
        require(ref.returncode == 0 and ref.stdout.splitlines() == expected,
                f"{rxbin.name} interpreter: expected {expected}, got {ref.stdout!r}\n{ref.stderr}")
        pool_sizes = []
        file_sizes = []
        for flags in ([], ["-s"]):
            executable, build, run = run_forged_witness(rxforge, rxbin, flags, expected, iso, aot_env)
            if rxbin == shared:
                stats = parse_forge_stats(build.stderr)
                require(stats.get("modules") == "2" and stats.get("cpool_scans") == "1",
                        f"expected a single shared pool for both modules:\n{build.stderr}")
                pool = stats.get("snap_pool_bytes")
                require(pool is not None and int(pool) > 0, build.stderr)
                pool_sizes.append(int(pool))
                file_sizes.append(executable.stat().st_size)
                stats = parse_stats(run.stderr)
                require(stats.get("aot_procs") == "2" and int(stats.get("root_calls", 0)) > 0
                        and stats.get("deopts") == "0" and stats.get("sync_cold") == "0",
                        f"pool literal leaf did not run in AOT:\n{run.stderr}")

        if rxbin == shared:
            payload_bytes = len(text_literal) + len(binary_literal) + len(source_line)
            require(pool_sizes[0] - pool_sizes[1] >= payload_bytes
                    and pool_sizes[1] < len(binary_literal),
                    f"stripped snapshot retained a large literal or dead source: {pool_sizes}")
            require(file_sizes[0] - file_sizes[1] >= payload_bytes,
                    f"stripped executable retained duplicated payload: {file_sizes}")


def check_vm_helpers(rxas, vm, rxforge, work, iso, jit_env, env):
    sources = Path(__file__).with_name("rxas")
    for name, expected, procs in [
        ("forge_helper_replay", ["42"], 3),
        ("forge_helper_stem", ["42"], 3),
        ("forge_helper_values", ["84"], 2),
        ("forge_helper_tables", ["27", "18", "41", "-1", "23", "32"], 6),
    ]:
        rxbin = assemble_witness(rxas, sources / f"{name}.rxas", work, env)
        for mode, run_env in [("--no-jit", env), ("--jit", jit_env)]:
            command = [vm, mode, "--no-autoload", rxbin]
            ref = run_cmd(command, run_env, cwd=iso)
            require(ref.returncode == 0 and ref.stdout.splitlines() == expected,
                    f"{name} {mode}: expected {expected}, got {ref.stdout!r}\n{ref.stderr}")
            if mode == "--jit" and name != "forge_helper_stem":
                stats = parse_stats(ref.stderr)
                require(int(stats.get("root_calls", 0)) > 0 and stats.get("deopts") == "0",
                        f"{name} did not stay in JIT code:\n{ref.stderr}")
            if name == "forge_helper_values":
                fault = run_cmd([*command, "-a", "bad"], run_env, cwd=iso)
                require(fault.returncode == 0 and fault.stdout.splitlines() == ["caught conversion"],
                        f"{mode} conversion error: {fault.stdout!r}\n{fault.stderr}")

        words = []
        for flags in ([], ["-s"]):
            exe, build, run = run_forged_witness(rxforge, rxbin, flags, expected, iso, env)
            code_words = parse_forge_stats(build.stderr).get("snap_code_words")
            require(code_words is not None and int(code_words) > 0, build.stderr)
            words.append(int(code_words))
            stats = parse_stats(run.stderr)
            require(stats.get("aot_procs") == str(procs) and int(stats.get("root_calls", 0)) > 0,
                    f"{name} {flags} native entries:\n{run.stderr}")
            if name == "forge_helper_stem":
                require(int(stats.get("deopts", 0)) > 0,
                        f"STEMINIT did not replay its valid reference destination:\n{run.stderr}")
            else:
                require(stats.get("deopts") == "0" and stats.get("sync_cold") == "0",
                        f"{name} {flags} left native execution:\n{run.stderr}")
            if name == "forge_helper_values":
                fault = run_cmd([exe, "--", "bad"], env, cwd=iso)
                require(fault.returncode == 0 and fault.stdout.splitlines() == ["caught conversion"]
                        and int(parse_stats(fault.stderr).get("deopts", 0)) > 0,
                        f"bad STOI did not reach its outer handler: {fault.stdout!r}\n{fault.stderr}")

        if name == "forge_helper_replay":
            # sum has 21 words, bridge has 9 and typed has 37. Keep three anchors,
            # SETATTRS (3), OBJTYPE (3) and both ISTYPE instructions (4 each).
            require(words[0] - words[1] == 21 + 9 + 37 - 3 - 14,
                    f"populated ISTYPE leaf and bridge did not compact: {words}")
        elif name == "forge_helper_stem":
            require(words[0] == words[1], f"stem replay lost its continuation: {words}")
        elif name == "forge_helper_tables":
            # total (30 words) and the early, middle and late arithmetic
            # leaves (6, 6 and 10) reduce to four anchors. The retained table
            # owners keep working at their new addresses.
            require(words[0] - words[1] == 30 + 6 + 6 + 10 - 4,
                    f"arithmetic bodies or relocated table owners have the wrong size: {words}")
        else:
            # The leaf can drop at least sixteen four-word branches,
            # in addition to the 22-word driver becoming one anchor.
            require(words[0] - words[1] >= 64 + 22 - 1, f"value helper leaf did not compact: {words}")


def witness_runners(vm, rxforge, rxbin, iso, env, removed):
    """Run the interpreter first, then compare full and stripped code sizes."""
    yield None, [vm, "--no-jit", "--no-autoload", rxbin, "-a"]
    words = []
    for flags in ([], ["-s"]):
        exe = exe_path(iso / (rxbin.stem + ("_stripped" if flags else "_full")))
        build = run_cmd([rxforge, "-O2", *flags, "--no-stdlib", "-o", exe, rxbin], env)
        require(build.returncode == 0, f"{rxbin.name} rxforge {flags}:\n{build.stderr}")
        count = parse_forge_stats(build.stderr).get("snap_code_words")
        require(count is not None and int(count) > 0, build.stderr)
        words.append(int(count))
        yield flags, [exe, "--"]
    require(words[0] - words[1] == removed,
            f"{rxbin.name} expected {removed} words removed: {words}")


# Reachable resuming handlers keep the interpreter continuation. Use a
# separate program so that the stripped bridge test still requires compaction.
COLD_CALL_HANDLERS = """\
.globals=0
main() .locals=2
    attrgets r1,1,a1
    call1 r0,bridge(),r1
    itos r0
    say r0
    ret 0
bridge() .locals=2
    load r1,2
warm:
    dec r1
    bgt warm,r1,0
    call1 r0,cold(),a1
    inc r0
    ret r0
cold() .locals=60
    seq r0,a1,"branch"
    brt branch,r0
    seq r0,a1,"trap"
    brt trap,r0
    sigcall handler(),"OTHER"
    br raise
trap:
    sigtrap handler(),"OTHER"
    br raise
branch:
    sigcallbr caught,handler(),"OTHER"
raise:
    call inner()
    ret 63
caught:
    ret 41
inner() .locals=1
    signal "OTHER","payload"
    say "resumed"
    ret 0
handler() .locals=1
    attrgets r0,5,a1
    say r0
    ret "__rxsignal_skip"
"""


def check_cold_signals(rxas, vm, rxforge, work, iso, env):
    source = Path(__file__).with_name("rxas") / "forge_cold_signal.rxas"
    controls = work / "forge_cold_calls.rxas"
    controls.write_text(COLD_CALL_HANDLERS, encoding="utf-8")
    # Mode, exit, output, native entries, deoptimisations, synchronous returns.
    # The guard leaves bounded() only. A relay must leave bridge() exactly once.
    signals = [
        ("local", 0, ["42"], 1, 0, 1),
        ("guard", 0, ["73"], 2, 1, 1),
        ("relay", 30, ["payload", "FAILURE", "payload"], 1, 1, 0),
        ("deep", 0, ["1"], 131, 0, 131),
    ]
    calls = [
        ("branch", 0, ["payload", "42"], 1, 0, 1),
        ("call", 0, ["payload", "resumed", "64"], 1, 1, 0),
        ("trap", 0, ["payload", "resumed", "64"], 1, 1, 0),
    ]
    # LOAD, DEC, BGT, CALL1, INC, RET shrink to one diagnostic anchor.
    bridge_saved = (3 + 2 + 4 + 4 + 2 + 2) - 1
    # bounded() retains ICHKRNG and an anchor in place of its two-word RET.
    for path, cases, removed in [(source, signals, bridge_saved + 1), (controls, calls, 0)]:
        rxbin = assemble_witness(rxas, path, work, env)
        for flags, runner in witness_runners(vm, rxforge, rxbin, iso, env, removed):
            check_cold_cases(runner, flags, iso, env, cases, bridge_saved)


def check_cold_cases(runner, flags, iso, env, cases, bridge_saved):
    for mode, rc, output, roots, deopts, sync in cases:
        run = run_cmd([*runner, mode], env, cwd=iso)
        require(run.returncode == rc and run.stdout.splitlines() == output,
                f"{runner} {mode}: expected {rc}, {output}, got {run.returncode}, "
                f"{run.stdout!r}\n{run.stderr}")
        if mode == "relay":
            # SIGNAL in raise_inner, then the last CALL words in cold,
            # bridge and main. Only bridge (at 42) shrinks before SIGNAL.
            shift = bridge_saved if flags else 0
            sites = [int(pc) for pc in re.findall(r"at module 1 \([^\n]*\) address (\d+) ", run.stderr)]
            expected = [145 - shift, 91 - shift, 42 if flags else 54, 11]
            require("PANIC: payload (SIGNAL OTHER)" in run.stderr and sites == expected,
                    f"{runner} lost signal origin or callers, expected {expected}:\n{run.stderr}")
        if flags is not None:
            stats = parse_stats(run.stderr)
            actual = tuple(stats.get(k) for k in ("root_calls", "deopts", "sync_cold"))
            require(actual == (str(roots), str(deopts), str(sync)),
                    f"{runner} {mode} expected {(roots, deopts, sync)}:\n{run.stderr}")


def check_forged_root_entries(rxas, vm, rxforge, work, iso, env):
    sources = Path(__file__).with_name("rxas")
    # Only hot() can compact in the initializer module (20 words).
    # In the counted module, known (31 words), bounded (eight loads,
    # CALL, DEC, BGT, IADD, RET) and outer (LOAD, CALL, DEC, BGT, INC,
    # RET) each become one anchor. The two unproven callers stay intact.
    bounded_words = 8 * 3 + 4 + 2 + 4 + 4 + 2
    outer_words = 3 + 3 + 2 + 4 + 2 + 2
    # An exact metadata lookup needs the caller's original return PC.
    for name, cases, removed in [
        ("forge_root_init", [([], ["12", "0", "73", "1", "2"], 2)], 20 - 1),
        ("forge_root_metadata", [([], ["6", "return"], 1)], 0),
        ("forge_root_cold", [([], ["42"], 1)], 0),
        ("forge_root_omitted", [([], ["15", "73", "10"], 2)], 18 - 1),
        ("forge_root_counted", [
            ([], ["36", "16", "69", "59", "59", "61", "28", "61", "40", "66", "16", "43"], 5),
            (["short"], ["36", "16", "69", "59", "31", "61", "28", "33", "40", "66", "17", "43"], 7),
        ], 31 + bounded_words + outer_words - 3),
    ]:
        rxbin = assemble_witness(rxas, sources / f"{name}.rxas", work, env)
        for flags, runner in witness_runners(vm, rxforge, rxbin, iso, env, removed):
            for args, wanted, root_calls in cases:
                run = run_cmd([*runner, *args], env, cwd=iso)
                require(run.returncode == 0 and run.stdout.splitlines() == wanted,
                        f"{name} {runner} {args}: expected {wanted}, got {run.stdout!r}\n{run.stderr}")
                if flags is not None:
                    stats = parse_stats(run.stderr)
                    exits = "1" if name in ("forge_root_omitted", "forge_root_cold", "forge_root_counted") else "0"
                    require(stats.get("root_calls") == str(root_calls) and stats.get("deopts") == exits,
                            f"{name} {args} unexpected native entry or exit:\n{run.stderr}")
                    if name == "forge_root_counted":
                        # Five and 32 args fit, while 33 and 35 enter the VM.
                        # Both branch and table joins receive five under "short".
                        # Three additional native entries. Only oversized
                        # deoptimizes and executes its post-call increment.
                        require(stats.get("aot_procs") == "10", run.stderr)
            if flags == ["-s"] and name == "forge_root_init":
                off = run_cmd(runner, dict(env, CREXX_RXVM_JIT="off"), cwd=iso)
                require(off.returncode == 0 and off.stdout.splitlines() == cases[0][1]
                        and parse_stats(off.stderr).get("root_calls") == "2",
                        f"stripped entries with JIT disabled: {off.stdout!r}\n{off.stderr}")


def check_reachable_forged_calls(rxas, vm, rxlink, rxforge, work, iso, env):
    sources = Path(__file__).with_name("rxas")
    alias = assemble_witness(rxas, sources / "forge_root_table_alias.rxas", work, env)
    task = assemble_witness(rxas, sources / "forge_root_task.rxas", work, env)
    dispatch = assemble_witness(rxas, sources / "forge_dispatch_reach.rxas", work, env)
    main = assemble_witness(rxas, sources / "forge_fault_signals.rxas", work, env)
    chain = assemble_witness(rxas, sources / "forge_fault_chain.rxas", work, env)
    resume = assemble_witness(rxas, sources / "forge_fault_resume.rxas", work, env)
    for stem, modules in [("table_alias", [alias]), ("task_roots", [task]),
                          ("dispatch_reach", [dispatch]),
                          ("fault_reach", [main, chain]),
                          ("fault_resume", [resume, chain])]:
        rxbin = work / (stem + ".rxbin")
        link = run_cmd([rxlink, "-o", rxbin, *modules], env)
        require(link.returncode == 0, f"{stem} link failed:\n{link.stderr}")
        if stem in ("table_alias", "task_roots"):
            dump = run_cmd([exe_path(rxas.parent / "rxdas"), "-p", rxbin], env, cwd=iso)
            require(dump.returncode == 0, dump.stderr)
        if stem == "task_roots":
            # A sealed kind-2 RXTB includes a nonzero one-based auxiliary
            # callable. Without it, this fixture would only test the method.
            bindings = re.findall(r"BINARY 0x(525854420102[0-9a-fA-F]{148})\b", dump.stdout)
            require(len(bindings) == 1 and int(bindings[0][-8:], 16) != 0,
                    f"expected one task binding with a receiver factory: {bindings}")
        elif stem == "table_alias":
            # Header, one linear entry and "k". main occupies 30 words, hot
            # occupies 18 and the matching RET is 8 words into lookup.
            raw = "01000c0001000000010000001800000001000000380000006b"
            entries = [line for line in dump.stdout.splitlines() if line.endswith("BINARY 0x" + raw)]
            require(len(entries) == 1,
                    f"linked raw value and jump table must share one pool entry: {entries}\n{dump.stderr}")
        runners = [[vm, "--no-jit", "--no-autoload", rxbin, "-a"]]
        words = []
        for flags in ([], ["-s"]):
            exe = exe_path(iso / (stem + ("_stripped" if flags else "_full")))
            build = run_cmd([rxforge, "-O2", *flags, "--no-stdlib", "-o", exe, rxbin], env)
            require(build.returncode == 0, f"{stem} rxforge {flags}:\n{build.stderr}")
            code_words = parse_forge_stats(build.stderr).get("snap_code_words")
            require(code_words is not None and int(code_words) > 0, build.stderr)
            words.append(int(code_words))
            runners.append([exe, "--"])

        if stem in ("table_alias", "task_roots"):
            # Both witnesses remove one 18-word loop. The alias target moves
            # from 56 to 39 while the raw LOAD still reads 56. In the task
            # case all three loops compile but only the sibling compacts.
            wanted = ["6", "71", "56"] if stem == "table_alias" else ["6"]
            for index, runner in enumerate(runners):
                run = run_cmd(runner, env, cwd=iso)
                require(run.returncode == 0 and run.stdout.splitlines() == wanted,
                        f"{stem} with {runner}: {run.stdout!r}\n{run.stderr}")
                if index and stem == "task_roots":
                    require(parse_stats(run.stderr).get("aot_procs") == "3", run.stderr)
            require(words[0] - words[1] == 18 - 1, f"{stem} unexpected packed sizes: {words}")
            continue

        if stem == "fault_resume":
            # The same checked range now resumes inside the leaf. It and
            # every caller need a complete interpreter continuation.
            require(words[0] == words[1], f"resuming chain lost code: {words}")
            for index, runner in enumerate(runners):
                run = run_cmd(runner, env, cwd=iso)
                require(run.returncode == 0 and run.stdout.splitlines() == ["5"],
                        f"ignored range with {runner}:\n{run.stdout}\n{run.stderr}")
                if index:
                    require(parse_stats(run.stderr).get("deopts") == "3", run.stderr)
            continue

        for index, runner in enumerate(runners):
            if stem == "dispatch_reach":
                run = run_cmd(runner, env, cwd=iso)
                require(run.returncode == 0 and run.stdout.splitlines() == ["538"],
                        f"dispatch result with {runner}:\n{run.stdout}\n{run.stderr}")
                if index:
                    stats = parse_stats(run.stderr)
                    # Nine method calls (no callees) plus one direct loop entry.
                    require(stats.get("root_calls") == "10" and stats.get("sync_cold") == "0"
                            and stats.get("deopts") == "0", run.stderr)
            else:
                check_forged_faults(runner, index != 0, index == 2, iso, env)

        if stem == "dispatch_reach":
            # ordinary_leaf can drop LOAD, BLEN, NULL, three four-word
            # arithmetic ops and RET. Its 22-word loop also compacts.
            # One anchor per body still leaves a required saving in the leaf.
            minimum_removed = 3 + 3 + 2 + 12 + 2 + 22 - 2
        else:
            # driver (26 words), bridge (11) and leaf (49) need one anchor
            # each and only the four-word ICHKRNG for replay.
            minimum_removed = 26 + 11 + 49 - 3 - 4
        require(words[0] - words[1] >= minimum_removed,
                f"{stem} removed fewer than {minimum_removed} snapshot words: {words}")


def check_forged_faults(runner, forged, stripped, iso, env):
    safe = run_cmd([*runner, "catch", "safe"], env, cwd=iso)
    require(safe.returncode == 0 and safe.stdout.splitlines() == ["38"],
            f"safe chain with {runner}:\n{safe.stdout}\n{safe.stderr}")
    if forged:
        stats = parse_stats(safe.stderr)
        require(stats.get("root_calls") == "1" and stats.get("deopts") == "0"
                and stats.get("sync_cold") == "0", safe.stderr)

    for kind, signal in [("range", "OUT_OF_RANGE"), ("overflow", "OVERFLOW_UNDERFLOW")]:
        result = "-29" if kind == "range" else "-9223372036854775808"
        for mode, expected in [("catch", [signal, result]), ("branch", [kind + " branch"])]:
            run = run_cmd([*runner, mode, kind], env, cwd=iso)
            require(run.returncode == 0 and run.stdout.splitlines() == expected,
                    f"{mode} {kind} with {runner}:\n{run.stdout}\n{run.stderr}")
            if forged:
                stats = parse_stats(run.stderr)
                # CATCH also calls state() to observe the committed value.
                roots, deopts = ("130", "130") if mode == "branch" else ("2", "1")
                require(stats.get("root_calls") == roots and stats.get("deopts") == deopts,
                        run.stderr)
        halt = run_cmd([*runner, "halt", kind], env, cwd=iso)
        require(halt.returncode != 0 and not halt.stdout and f"(SIGNAL {signal})" in halt.stderr,
                f"unhandled {kind} with {runner}:\n{halt.stdout}\n{halt.stderr}")
        # In module 2, driver occupies the first 26 words. The CALL2s in
        # driver and bridge end at 13 and 30. Stripping leaves the two
        # anchors at 0 and 1. Main keeps its CALL1 at word 81.
        callers = re.findall(r"called from:\n\s+at module (\d+) \([^\n]*\) address (\d+) ",
                             halt.stderr)
        expected_callers = [("2", "1" if stripped else "30"),
                            ("2", "0" if stripped else "13"), ("1", "81")]
        require(callers == expected_callers,
                f"expected bridge, driver, main at {expected_callers}:\n{halt.stderr}")

    panic = run_cmd([*runner, "catch", "primitive"], env, cwd=iso)
    require(panic.returncode != 0 and not panic.stdout and "VM ERROR:" in panic.stderr
            and "(OUT_OF_RANGE)" in panic.stderr,
            f"protected primitive bounds check with {runner}:\n{panic.stdout}\n{panic.stderr}")


def main() -> None:
    rxas, vm, backend = (Path(p).resolve() for p in sys.argv[1:4])
    exe_suf = ".exe" if os.name == "nt" else ""
    rxforge = (
        Path(sys.argv[4]).resolve()
        if len(sys.argv) >= 5
        else (vm.parent / f"rxforge{exe_suf}").resolve()
    )
    rxvme = (
        Path(sys.argv[5]).resolve()
        if len(sys.argv) >= 6
        else (vm.parent / f"rxvme{exe_suf}").resolve()
    )
    crexx_drv = (
        Path(sys.argv[6]).resolve()
        if len(sys.argv) >= 7
        else (vm.parent / f"crexx{exe_suf}").resolve()
    )

    require(rxas.is_file(), f"missing rxas: {rxas}")
    require(vm.is_file(), f"missing vm: {vm}")
    require(rxforge.is_file(), f"missing rxforge: {rxforge}")
    require(
        backend.is_file() and backend.parent == vm.parent,
        f"backend {backend} must exist adjacent to {vm}",
    )

    base_env = {k: v for k, v in os.environ.items() if not k.startswith("CREXX_RXVM_JIT")}

    with tempfile.TemporaryDirectory(prefix="crexx-jit-forge-") as tmp:
        work = Path(tmp)
        cache_dir = work / "jit-cache"
        cache_dir.mkdir()

        stem = work / "fixture"
        rxbin = assemble(rxas, stem, "BASELINE_OK", base_env)

        # 1. Pure interpreter reference (--no-jit) & retired .rxnative flag rejection
        ref_env = dict(base_env, CREXX_RXVM_JIT="auto", CREXX_RXVM_JIT_AUTO_STATS="1")
        ref = run_cmd([vm, "--no-jit", "--no-autoload", stem], ref_env)
        require(ref.returncode == 0, f"baseline failed: {ref.stderr}")
        require("BASELINE_OK:" in ref.stdout and "CONV_OK:1365" in ref.stdout, ref.stdout)
        require(
            "[rxvm_jit_auto]" not in ref.stderr,
            f"--no-jit did not disable runtime JIT:\n{ref.stderr}",
        )

        for retired_flag in ("--compile-aot", "--no-native", "--native"):
            ret_chk = run_cmd([vm, retired_flag, stem], base_env)
            require(
                ret_chk.returncode == 2,
                f"retired sidecar option {retired_flag} must be rejected by rxvm: {ret_chk}",
            )

        # 2. Runtime --jit execution & memoization/deopt parity
        jit_env = dict(
            base_env,
            CREXX_RXVM_JIT_HOT_THRESHOLD="1",
            CREXX_RXVM_JIT_CACHE=str(cache_dir),
            CREXX_RXVM_JIT_AUTO_STATS="1",
        )
        jit_run = run_cmd([vm, "--jit", "--no-autoload", stem], jit_env)
        require(
            jit_run.returncode == 0 and jit_run.stdout == ref.stdout,
            f"--jit mismatch:\nstdout={jit_run.stdout}\nstderr={jit_run.stderr}",
        )
        jit_stats = parse_stats(jit_run.stderr)
        require(int(jit_stats.get("procs", "0")) >= 4, f"expected compiled procs: {jit_run.stderr}")
        require(int(jit_stats.get("root_calls", "0")) > 0, f"expected native calls: {jit_run.stderr}")
        require(int(jit_stats.get("memo_hits", "0")) > 0, f"expected fib memo hits: {jit_run.stderr}")

        # 3. rxforge standalone zero-LLVM native executable (no .rxbin or .rxnative sidecars!)
        aot_env = dict(base_env, CREXX_RXVM_JIT_AUTO_STATS="1")
        forged_exe = exe_path(work / "fixture_forged")
        forge_build = run_cmd([rxforge, "-o", forged_exe, rxbin], aot_env)
        require(
            forge_build.returncode == 0 and forged_exe.is_file(),
            f"rxforge failed:\nstdout={forge_build.stdout}\nstderr={forge_build.stderr}",
        )
        require("[rxforge]" in forge_build.stderr, forge_build.stderr)
        require(
            not stem.with_suffix(".rxnative").exists(),
            "retired .rxnative sidecar must never be produced",
        )

        # Move standalone executable to a completely empty isolated directory (no .rxbin, no LLVM!)
        iso = work / "isolated-no-llvm"
        iso.mkdir()
        iso_exe = iso / forged_exe.name
        shutil.move(str(forged_exe), str(iso_exe))
        require(not (iso / backend.name).exists(), "isolated dir must not have LLVM backend")
        require(not any(iso.glob("*.rxbin")), "isolated dir must not contain .rxbin files")

        iso_exec = run_cmd([iso_exe], aot_env, cwd=iso)
        require(
            iso_exec.returncode == 0 and iso_exec.stdout == ref.stdout,
            f"isolated zero-LLVM rxforge binary failed:\n{iso_exec.stdout}\n{iso_exec.stderr}",
        )
        iso_stats = parse_stats(iso_exec.stderr)
        require(
            int(iso_stats.get("aot_procs", "0")) >= 5 and int(iso_stats.get("batches", "99")) == 0,
            f"expected pure forged execution without LLVM:\n{iso_exec.stderr}",
        )
        require(int(iso_stats.get("root_calls", "0")) > 0, iso_exec.stderr)

        check_core_providers(rxas, rxforge, work, aot_env)
        check_native_rxpa(rxas, vm, rxforge, work, iso, jit_env, aot_env)
        check_command_status(rxas, vm, rxforge, work, iso, aot_env)
        check_xtime(rxas, vm, rxforge, work, iso, aot_env)

        # Wrapper --no-jit forces embedded RXBIN interpreter fallback even in forged executable
        iso_nojit = run_cmd([iso_exe, "--no-jit"], aot_env, cwd=iso)
        require(
            iso_nojit.returncode == 0 and iso_nojit.stdout == ref.stdout,
            f"forged --no-jit fallback failed:\n{iso_nojit.stderr}",
        )
        require("[rxvm_jit_auto]" not in iso_nojit.stderr, iso_nojit.stderr)

        # Trusted-adjacent LLVM plugin check on rxforge itself
        iso_forge = iso / rxforge.name
        shutil.copy2(rxforge, iso_forge)
        iso_compile = run_cmd(
            [iso_forge, "-o", iso / "should_fail", rxbin],
            base_env,
            cwd=vm.parent,
        )
        require(
            iso_compile.returncode == 2 and "rxvm_jit_orc" in iso_compile.stderr,
            f"expected clean exit 2 without adjacent LLVM backend: {iso_compile}",
        )

        # Genuine dynamic-loader failure diagnostic when an adjacent plugin file is corrupt
        iso_bad = work / "isolated-corrupt-backend"
        iso_bad.mkdir()
        iso_bad_forge = iso_bad / rxforge.name
        shutil.copy2(rxforge, iso_bad_forge)
        (iso_bad / backend.name).write_bytes(b"not-a-valid-shared-object")
        iso_bad_compile = run_cmd(
            [iso_bad_forge, "--emit-obj", "-o", iso_bad / "bad.o", rxbin],
            base_env,
            cwd=iso_bad,
        )
        require(
            iso_bad_compile.returncode == 2
            and ("dlopen(" in iso_bad_compile.stderr or "LoadLibrary(" in iso_bad_compile.stderr),
            f"expected genuine loader diagnostic on corrupt adjacent backend: {iso_bad_compile}",
        )

        # Session-free offline object & static archive emission + genuine write-error diagnostic
        native_obj = work / "fixture_native.o"
        obj_build = run_cmd([rxforge, "--emit-obj", "-O1", "-o", native_obj, rxbin], aot_env)
        require(
            obj_build.returncode == 0
            and native_obj.is_file()
            and native_obj.stat().st_size > 0,
            f"rxforge --emit-obj failed:\n{obj_build.stdout}\n{obj_build.stderr}",
        )
        # Without -o, use the input basename and write in the caller's directory.
        default_dir = work / "default output"
        default_dir.mkdir()
        default_obj = default_dir / "fixture.o"
        default_build = run_cmd([rxforge, "--emit-obj", "-O1", rxbin], aot_env, cwd=default_dir)
        require(
            default_build.returncode == 0 and default_obj.is_file() and default_obj.stat().st_size > 0,
            f"rxforge default object name failed: {default_build}",
        )
        native_lib = work / "libfixture_native.a"
        lib_build = run_cmd([rxforge, "--emit-lib", "-O1", "-o", native_lib, rxbin], aot_env)
        require(
            lib_build.returncode == 0
            and native_lib.is_file()
            and native_lib.stat().st_size > 0,
            f"rxforge --emit-lib failed:\n{lib_build.stdout}\n{lib_build.stderr}",
        )
        blocker_file = work / "blocker_file"
        blocker_file.write_text("regular-file", encoding="utf-8")
        bad_write = run_cmd(
            [rxforge, "--emit-obj", "-o", blocker_file / "impossible.o", rxbin],
            base_env,
        )
        require(
            bad_write.returncode == 2 and "ERROR: rxforge failed writing '" in bad_write.stderr,
            f"expected genuine object-write failure diagnostic: {bad_write}",
        )

        # 4. rxforge --lean minimal single-threaded zero-LLVM executable
        lean_arc = (
            (vm.parent / "rxlean_forge.lib")
            if (vm.parent / "rxlean_forge.lib").is_file()
            else (vm.parent / "librxlean_forge.a")
        )
        if lean_arc.is_file():
            lean_exe = exe_path(iso / "fixture_lean")
            lean_build = run_cmd([rxforge, "--lean", "-o", lean_exe, rxbin], base_env)
            require(
                lean_build.returncode == 0 and lean_exe.is_file(),
                f"rxforge --lean failed:\n{lean_build.stdout}\n{lean_build.stderr}",
            )
            lean_exec = run_cmd([lean_exe], aot_env, cwd=iso)
            require(
                lean_exec.returncode == 0 and lean_exec.stdout == ref.stdout,
                f"rxforge --lean execution failed:\n{lean_exec.stdout}\n{lean_exec.stderr}",
            )
            lean_stats = parse_stats(lean_exec.stderr)
            require(
                int(lean_stats.get("aot_procs", "0")) >= 5
                and int(lean_stats.get("batches", "99")) == 0,
                f"expected forged native execution under --lean:\n{lean_exec.stderr}",
            )

        # 5. Pre-forged standard library (librxstdlib_forge.a), rxvme, and crexx --forge
        stdlib_arc = (
            (vm.parent / "rxstdlib_forge.lib")
            if (vm.parent / "rxstdlib_forge.lib").is_file()
            else (vm.parent / "librxstdlib_forge.a")
        )
        if stdlib_arc.is_file() and rxvme.is_file() and crexx_drv.is_file():
            rexx_src = work / "stdlib_forge_app.rexx"
            rexx_src.write_text(STDLIB_REXX_SOURCE, encoding="utf-8")

            c_noexec = run_cmd([crexx_drv, "--noexec", rexx_src], base_env)
            require(
                c_noexec.returncode == 0,
                f"crexx --noexec failed:\n{c_noexec.stdout}\n{c_noexec.stderr}",
            )
            app_rxbin = work / "stdlib_forge_app.rxbin"
            require(app_rxbin.is_file(), "missing stdlib_forge_app.rxbin")

            vme_run = run_cmd([rxvme, app_rxbin], aot_env)
            require(
                vme_run.returncode == 0 and vme_run.stdout.splitlines() == ["FORGE_STDLIB_OK=2142"],
                f"rxvme pre-forged stdlib exited {vme_run.returncode}:\n{vme_run.stdout}\n{vme_run.stderr}",
            )
            vme_stats = parse_stats(vme_run.stderr)
            require(
                int(vme_stats.get("aot_procs", "0")) >= 2000
                and int(vme_stats.get("batches", "99")) == 0
                and int(vme_stats.get("root_calls", "0")) >= 250
                and int(vme_stats.get("cpool_scans", "99")) == 0
                and int(vme_stats.get("modules_digested", "99")) == 0,
                f"expected rxvme pre-forged stdlib execution with 0 startup cpool scans:\n{vme_run.stderr}",
            )

            # Request the exact package even when the B compiler emits no
            # autoload hint. The standalone link must still strip unused members.
            c_forge = run_cmd([crexx_drv, "--forge", "--nokeep", "-l",
                               vm.parent / "library.rxbin", rexx_src], base_env)
            require(
                c_forge.returncode == 0,
                f"crexx --forge failed:\n{c_forge.stdout}\n{c_forge.stderr}",
            )
            c_exe = exe_path(work / "stdlib_forge_app")
            require(c_exe.is_file() and not app_rxbin.exists(), "crexx --forge --nokeep cleanup failed")

            iso_c_exe = iso / c_exe.name
            shutil.move(str(c_exe), str(iso_c_exe))
            c_run = run_cmd([iso_c_exe], aot_env, cwd=iso)
            require(
                c_run.returncode == 0 and c_run.stdout == vme_run.stdout,
                f"crexx --forge standalone binary failed:\n{c_run.stdout}\n{c_run.stderr}",
            )
            c_stats = parse_stats(c_run.stderr)
            # Linker dead-strips unused rxfnsc/rxfnsg/rxfnsl/rexxscript archive members!
            aot_cnt = int(c_stats.get("aot_procs", "0"))
            require(
                400 <= aot_cnt < 1500
                and int(c_stats.get("batches", "99")) == 0
                and int(c_stats.get("root_calls", "0")) >= 250
                and int(c_stats.get("cpool_scans", "99")) == 0
                and int(c_stats.get("modules_digested", "99")) == 0,
                f"expected dead-stripped librxstdlib_forge.a native execution with 0 startup cpool scans:\n{c_run.stderr}",
            )

        # 6. rxforge --target=wasm32 --emit-obj & librxstdlib_forge_wasm.a V8 verification
        wasm_stdlib = vm.parent / "librxstdlib_forge_wasm.a"
        if wasm_stdlib.is_file():
            wasm_obj = work / "fixture.wasm.o"
            w_build = run_cmd(
                [rxforge, "--target=wasm32", "--emit-obj", "-o", wasm_obj, rxbin],
                aot_env,
            )
            require(
                w_build.returncode == 0 and wasm_obj.is_file(),
                f"rxforge --target=wasm32 --emit-obj failed:\n{w_build.stdout}\n{w_build.stderr}",
            )
            w_bytes = wasm_obj.read_bytes()
            require(w_bytes[:8] == b"\x00asm\x01\x00\x00\x00", "invalid Wasm binary header on fixture.wasm.o")

            members = extract_gnu_ar_members(wasm_stdlib)
            require(
                len(members) == 7,
                f"expected 7 stdlib Wasm archive members, got {[m[0] for m in members]}",
            )
            wasm_dir = work / "wasm_members"
            wasm_dir.mkdir()
            wasm_files = [wasm_obj]
            for mname, mbody in members:
                require(
                    mbody[:8] == b"\x00asm\x01\x00\x00\x00",
                    f"stdlib member {mname} does not start with Wasm binary magic",
                )
                mp = wasm_dir / os.path.basename(mname)
                mp.write_bytes(mbody)
                wasm_files.append(mp)

            node_bin = find_node_binary()
            if node_bin:
                js = (
                    "const fs=require('fs');"
                    "(async()=>{"
                    "for(const p of process.argv.slice(1)){"
                    "const b=fs.readFileSync(p);"
                    "if(!WebAssembly.validate(b)){console.error('INVALID:',p);process.exit(1);}"
                    "const m=await WebAssembly.compile(b);"
                    "if(WebAssembly.Module.imports(m).length===0){console.error('NO_IMPORTS:',p);process.exit(1);}"
                    "}"
                    "})().catch(e=>{console.error(e);process.exit(1);});"
                )
                v8_chk = run_cmd([node_bin, "-e", js, *wasm_files], base_env)
                require(
                    v8_chk.returncode == 0,
                    f"Node.js V8 WebAssembly.validate/compile failed:\n{v8_chk.stdout}\n{v8_chk.stderr}",
                )

        check_vm_helpers(rxas, vm, rxforge, work, iso, jit_env, aot_env)
        check_cold_signals(rxas, vm, rxforge, work, iso, aot_env)
        check_forged_root_entries(rxas, vm, rxforge, work, iso, aot_env)

        # 7. Multi-module rxlink shared constant-pool startup & AOT memoization check
        rxlink = (vm.parent / f"rxlink{exe_suf}").resolve()
        if rxlink.is_file():
            check_stripped_pool(rxas, vm, rxforge, rxlink, work, iso, aot_env)
            check_reachable_forged_calls(rxas, vm, rxlink, rxforge, work, iso, aot_env)
            shared_dir = work / "shared_pool_8mod"
            shared_dir.mkdir()
            member_bins: list[Path] = []
            for idx in range(1, 8):
                msrc = shared_dir / f"sp_m{idx}.rxas"
                msrc.write_text(
                    f".globals=0\n"
                    f"sp_fn{idx}() .locals=6 .expose=sp.fn{idx}\n"
                    f"    load r1, 0\n"
                    f"    load r2, 1\n"
                    f"L{idx}:\n"
                    f"    bgt D{idx}, r2, 4\n"
                    f"    load r4, \"shared_const_payload_{idx}\"\n"
                    f"    strlen r3, r4\n"
                    f"    iadd r1, r1, r3\n"
                    f"    iadd r1, r1, a1\n"
                    f"    inc r2\n"
                    f"    br L{idx}\n"
                    f"D{idx}:\n"
                    f"    ret r1\n",
                    encoding="utf-8",
                )
                mstem = shared_dir / f"sp_m{idx}"
                mres = run_cmd([rxas, "-n", "-o", str(mstem), str(msrc)], base_env)
                require(mres.returncode == 0, f"rxas failed on sp_m{idx}:\n{mres.stderr}")
                member_bins.append(mstem.with_suffix(".rxbin"))

            decls = "\n".join(f"sp_fn{idx}() .expose=sp.fn{idx}" for idx in range(1, 8))
            calls = "\n".join(
                f"    load r4, 1\n    icopy r5, r2\n    call r3, sp_fn{idx}(), r4\n    iadd r1, r1, r3"
                for idx in range(1, 8)
            )
            root_src = shared_dir / "sp_root.rxas"
            root_src.write_text(
                f".globals=0\n{decls}\n\n"
                f"main() .locals=7\n"
                f"    load r1, 0\n"
                f"    load r2, 1\n"
                f"rloop:\n"
                f"    bgt rdone, r2, 20\n"
                f"{calls}\n"
                f"    inc r2\n"
                f"    br rloop\n"
                f"rdone:\n"
                f"    itos r1\n"
                f"    concat r6, \"SHARED_8MOD_OK=\", r1\n"
                f"    say r6\n"
                f"    ret 0\n",
                encoding="utf-8",
            )
            root_stem = shared_dir / "sp_root"
            rres = run_cmd([rxas, "-n", "-o", str(root_stem), str(root_src)], base_env)
            require(rres.returncode == 0, f"rxas failed on sp_root:\n{rres.stderr}")

            linked_shared = shared_dir / "shared8.rxbin"
            lres = run_cmd(
                [rxlink, "-o", str(linked_shared), str(root_stem.with_suffix(".rxbin")), *member_bins],
                base_env,
            )
            require(
                lres.returncode == 0 and linked_shared.is_file(),
                f"rxlink failed on shared8:\n{lres.stdout}\n{lres.stderr}",
            )

            sp_ref = run_cmd([vm, "--no-jit", "--no-autoload", str(linked_shared)], base_env)
            require(
                sp_ref.returncode == 0 and sp_ref.stdout.startswith("SHARED_8MOD_OK="),
                f"shared8 baseline failed:\n{sp_ref.stdout}\n{sp_ref.stderr}",
            )

            # Normal VM (--jit) on un-forged 8-module shared-pool .rxbin: 0 cpool scans at startup
            sp_jit = run_cmd([vm, "--jit", "--no-autoload", str(linked_shared)], jit_env)
            require(
                sp_jit.returncode == 0 and sp_jit.stdout == sp_ref.stdout,
                f"shared8 --jit failed:\n{sp_jit.stdout}\n{sp_jit.stderr}",
            )
            sp_jit_stats = parse_stats(sp_jit.stderr)
            require(
                int(sp_jit_stats.get("cpool_scans", "99")) == 0
                and int(sp_jit_stats.get("modules_digested", "99")) == 0,
                f"un-forged shared8 --jit must incur 0 startup cpool scans:\n{sp_jit.stderr}",
            )

            # rxvme (pre-forged stdlib_pkgs registered) on un-forged 8-module shared-pool .rxbin: 0 cpool scans
            if stdlib_arc.is_file() and rxvme.is_file():
                sp_vme = run_cmd([rxvme, "--no-autoload", str(linked_shared)], aot_env)
                require(
                    sp_vme.returncode == 0 and sp_vme.stdout == sp_ref.stdout,
                    f"rxvme shared8 failed:\n{sp_vme.stdout}\n{sp_vme.stderr}",
                )
                sp_vme_stats = parse_stats(sp_vme.stderr)
                require(
                    int(sp_vme_stats.get("cpool_scans", "99")) == 0
                    and int(sp_vme_stats.get("modules_digested", "99")) == 0,
                    f"rxvme running un-forged shared8 must incur 0 startup cpool scans:\n{sp_vme.stderr}",
                )

            # rxforge compile time: 8 modules sharing one pool must scan the shared pool ONCE (cpool_scans=1)
            sp_forged = exe_path(iso / "shared8_forged")
            sp_build = run_cmd([rxforge, "--no-stdlib", "-o", str(sp_forged), str(linked_shared)], aot_env)
            require(
                sp_build.returncode == 0 and sp_forged.is_file(),
                f"rxforge shared8 failed:\n{sp_build.stdout}\n{sp_build.stderr}",
            )
            sp_forge_stats = parse_forge_stats(sp_build.stderr)
            require(
                int(sp_forge_stats.get("modules", "0")) == 8
                and int(sp_forge_stats.get("modules_digested", "0")) == 8
                and int(sp_forge_stats.get("cpool_scans", "99")) == 1,
                f"rxforge must scan 8-module shared constant pool once (cpool_scans=1):\n{sp_build.stderr}",
            )

            # Standalone forged executable startup: direct [0, 8) snapshot binding with 0 cpool scans & 0 modules digested
            sp_exec = run_cmd([sp_forged], aot_env, cwd=iso)
            require(
                sp_exec.returncode == 0 and sp_exec.stdout == sp_ref.stdout,
                f"forged shared8 execution failed:\n{sp_exec.stdout}\n{sp_exec.stderr}",
            )
            sp_exec_stats = parse_stats(sp_exec.stderr)
            require(
                int(sp_exec_stats.get("aot_procs", "0")) >= 7
                and int(sp_exec_stats.get("root_calls", "0")) == 140
                and int(sp_exec_stats.get("batches", "99")) == 0
                and int(sp_exec_stats.get("cpool_scans", "99")) == 0
                and int(sp_exec_stats.get("modules_digested", "99")) == 0,
                f"forged shared8 startup must do 0 cpool scans and 0 module digests:\n{sp_exec.stderr}",
            )

            # Dynamic --autoload flag exercises fallback from closed-world snapshot to rxldmodm/rxvm_link
            sp_autoload_exec = run_cmd([sp_forged, "--autoload"], aot_env, cwd=iso)
            require(
                sp_autoload_exec.returncode == 0 and sp_autoload_exec.stdout == sp_ref.stdout,
                f"forged shared8 --autoload fallback failed:\n{sp_autoload_exec.stdout}\n{sp_autoload_exec.stderr}",
            )

        # 8. Lifted >4500-word AOT span budget & non-LINKARG loop-callee synchronous cold-call retention
        cliff_src = work / "span_cliff.rxas"
        big_body = "\n".join("    iadd r1, r1, 3" for _ in range(1300))  # 1300 * 4 = 5200 bytecode words (>4500)
        cliff_src.write_text(
            f".globals=0\n\n"
            f"main() .locals=4\n"
            f"    load r1, 1\n"
            f"    load r2, 5\n"
            f"    call r3, loop_driver(), r1\n"
            f"    itos r3\n"
            f"    concat r2, \"CLIFF_OK=\", r3\n"
            f"    say r2\n"
            f"    ret 0\n\n"
            f"cold_io_helper() .locals=3\n"
            f"    say \"COLD_STEP\"\n"
            f"    iadd r0, a1, 10\n"
            f"    ret r0\n\n"
            f"big_span_worker() .locals=5\n"
            f"    load r1, 0\n"
            f"    load r2, 1\n"
            f"bw_loop:\n"
            f"    bgt bw_done, r2, 2\n"
            f"{big_body}\n"
            f"    inc r2\n"
            f"    br bw_loop\n"
            f"bw_done:\n"
            f"    iadd r0, r1, a1\n"
            f"    ret r0\n\n"
            f"loop_driver() .locals=6\n"
            f"    load r1, 0\n"
            f"    load r2, 1\n"
            f"ld_loop:\n"
            f"    bgt ld_done, r2, a1\n"
            f"    call1 r3, cold_io_helper(), r2\n"
            f"    call1 r4, big_span_worker(), r3\n"
            f"    iadd r1, r1, r4\n"
            f"    inc r2\n"
            f"    br ld_loop\n"
            f"ld_done:\n"
            f"    ret r1\n",
            encoding="utf-8",
        )
        cliff_stem = work / "span_cliff"
        cliff_asm = run_cmd([rxas, "-n", "-o", str(cliff_stem), str(cliff_src)], base_env)
        require(cliff_asm.returncode == 0, f"rxas failed on span_cliff:\n{cliff_asm.stderr}")
        cliff_rxbin = cliff_stem.with_suffix(".rxbin")

        cliff_ref = run_cmd([vm, "--no-jit", "--no-autoload", str(cliff_rxbin)], base_env)
        require(
            cliff_ref.returncode == 0 and "CLIFF_OK=39065" in cliff_ref.stdout,
            f"span_cliff baseline failed:\n{cliff_ref.stdout}\n{cliff_ref.stderr}",
        )

        cliff_exe = exe_path(iso / "span_cliff_forged")
        cliff_build = run_cmd([rxforge, "--no-stdlib", "-o", str(cliff_exe), str(cliff_rxbin)], aot_env)
        require(
            cliff_build.returncode == 0 and cliff_exe.is_file(),
            f"rxforge failed on span_cliff:\n{cliff_build.stdout}\n{cliff_build.stderr}",
        )
        cliff_exec = run_cmd([cliff_exe], aot_env, cwd=iso)
        require(
            cliff_exec.returncode == 0 and cliff_exec.stdout == cliff_ref.stdout,
            f"forged span_cliff failed:\n{cliff_exec.stdout}\n{cliff_exec.stderr}",
        )
        cliff_stats = parse_stats(cliff_exec.stderr)
        require(
            int(cliff_stats.get("aot_procs", "0")) >= 2
            and int(cliff_stats.get("sync_cold", "0")) == 5
            and int(cliff_stats.get("deopts", "99")) == 0,
            f"expected >4500-word big_span_worker and loop_driver retained in AOT with sync_cold=5, deopts=0:\n{cliff_exec.stderr}",
        )

        # 10. rxforge -s/--strip four-layer stripping & rxforge/rxvmlib CLI coherence
        help_q = run_cmd([rxforge, "-?"], base_env)
        require(
            help_q.returncode == 0
            and "-s, --strip" in help_q.stdout
            and "Build & Packaging Options :" in help_q.stdout,
            f"rxforge -? failed or missing -s/--strip help:\n{help_q.stdout}\n{help_q.stderr}",
        )

        cliff_strip_exe = exe_path(iso / "span_cliff_stripped")
        cliff_strip_build = run_cmd(
            [rxforge, "-O2", "-s", "--no-stdlib", "-o", str(cliff_strip_exe), "--", str(cliff_rxbin)],
            aot_env,
        )
        require(
            cliff_strip_build.returncode == 0 and cliff_strip_exe.is_file(),
            f"rxforge -s --no-stdlib failed on span_cliff:\n{cliff_strip_build.stdout}\n{cliff_strip_build.stderr}",
        )
        unstripped_sz = cliff_exe.stat().st_size
        stripped_sz = cliff_strip_exe.stat().st_size
        require(
            stripped_sz < unstripped_sz,
            f"expected stripped binary ({stripped_sz} B) < unstripped ({unstripped_sz} B)",
        )
        cliff_strip_exec = run_cmd([cliff_strip_exe, "--", "-user-arg"], aot_env, cwd=iso)
        require(
            cliff_strip_exec.returncode == 0 and cliff_strip_exec.stdout == cliff_ref.stdout,
            f"stripped span_cliff execution failed:\n{cliff_strip_exec.stdout}\n{cliff_strip_exec.stderr}",
        )
        cliff_strip_stats = parse_stats(cliff_strip_exec.stderr)
        require(
            int(cliff_strip_stats.get("aot_procs", "0")) >= 2
            and int(cliff_strip_stats.get("sync_cold", "0")) == 5
            and int(cliff_strip_stats.get("deopts", "99")) == 0,
            f"unexpected stats on stripped span_cliff:\n{cliff_strip_exec.stderr}",
        )

        # Verify --strip also handles mixed module with explicit-deopt & recursive procedures (fixture)
        fix_unstripped_exe = exe_path(iso / "fixture_nostdlib_unstripped")
        fix_stripped_exe = exe_path(iso / "fixture_nostdlib_stripped")
        fu_res = run_cmd([rxforge, "-O2", "--no-stdlib", "-o", str(fix_unstripped_exe), str(rxbin)], aot_env)
        fs_res = run_cmd([rxforge, "-O2", "--strip", "--no-stdlib", "-o", str(fix_stripped_exe), str(rxbin)], aot_env)
        require(
            fu_res.returncode == 0 and fs_res.returncode == 0
            and fix_stripped_exe.stat().st_size < fix_unstripped_exe.stat().st_size,
            f"fixture --strip build/size check failed:\n{fu_res.stderr}\n{fs_res.stderr}",
        )
        fs_exec = run_cmd([fix_stripped_exe], aot_env, cwd=iso)
        require(
            fs_exec.returncode == 0 and fs_exec.stdout == ref.stdout,
            f"fixture --strip execution mismatch:\n{fs_exec.stdout}\n{fs_exec.stderr}",
        )

        # Verify --autoload, --no-jit, and --p exit 2 with clean diagnostic on --strip binary
        for bad_wrap in (["--autoload"], ["--no-jit"], ["--p", "dummy_plugin"]):
            bad_run = run_cmd([cliff_strip_exe, *bad_wrap], base_env, cwd=iso)
            require(
                bad_run.returncode == 2 and "built with --strip" in bad_run.stderr,
                f"expected exit 2 '--strip' diagnostic for {bad_wrap}, got rc={bad_run.returncode}:\n{bad_run.stderr}",
            )

        # Verify META_INITIALIZER cross-module call into an AOT loop callee works under rxforge -s
        if rxlink.is_file():
            init_dir = work / "init_strip_2mod"
            init_dir.mkdir()
            init_callee_src = init_dir / "init_callee.rxas"
            init_callee_src.write_text(
                ".globals=0\n"
                "init_loop_sum() .locals=4 .expose=init.loop_sum\n"
                "    .meta \"init.loop_sum\"=\"b\" \".int\" init_loop_sum() \"n=.int\"\n"
                "    load r1, 0\n"
                "    load r2, 1\n"
                "il_top:\n"
                "    bgt il_done, r2, a1\n"
                "    iadd r1, r1, r2\n"
                "    inc r2\n"
                "    br il_top\n"
                "il_done:\n"
                "    ret r1\n",
                encoding="utf-8",
            )
            init_root_src = init_dir / "init_root.rxas"
            init_root_src.write_text(
                ".globals=1\n"
                "g0 .expose=init.state\n"
                "init_loop_sum() .expose=init.loop_sum\n"
                "    .meta \"init.loop_sum\"=\"b\" \".int\" init_loop_sum() \"n=.int\"\n\n"
                "mod_init() .locals=4 .expose=init.mod_init\n"
                "    .meta \"init.mod_init\"=\"b\" \".void\" mod_init() \"\"\n"
                "    .meta \"init.mod_init\"=\".initializer\" \".void\" mod_init() \"\"\n"
                "    load r1, 10\n"
                "    call1 g0, init_loop_sum(), r1\n"
                "    ret\n\n"
                "main() .locals=5\n"
                "    load r1, 20\n"
                "    call1 r2, init_loop_sum(), r1\n"
                "    iadd r3, g0, r2\n"
                "    itos r3\n"
                "    say r3\n"
                "    ret 0\n",
                encoding="utf-8",
            )
            ic_stem = init_dir / "init_callee"
            ir_stem = init_dir / "init_root"
            require(run_cmd([rxas, "-n", "-o", str(ic_stem), str(init_callee_src)], base_env).returncode == 0, "rxas init_callee failed")
            require(run_cmd([rxas, "-n", "-o", str(ir_stem), str(init_root_src)], base_env).returncode == 0, "rxas init_root failed")
            init_linked_stem = init_dir / "init_linked"
            il_res = run_cmd(
                [rxlink, "-o", str(init_linked_stem), str(ir_stem.with_suffix(".rxbin")), str(ic_stem.with_suffix(".rxbin"))],
                base_env,
            )
            require(il_res.returncode == 0, f"rxlink init_linked failed:\n{il_res.stderr}")
            init_strip_exe = exe_path(iso / "init_strip_forged")
            is_res = run_cmd(
                [rxforge, "-O2", "-s", "--no-stdlib", "-o", str(init_strip_exe), str(init_linked_stem.with_suffix(".rxbin"))],
                aot_env,
            )
            require(is_res.returncode == 0 and init_strip_exe.is_file(), f"rxforge -s init_linked failed:\n{is_res.stderr}")
            is_exec = run_cmd([init_strip_exe], aot_env, cwd=iso)
            require(
                is_exec.returncode == 0 and is_exec.stdout.splitlines() == ["265"],
                f"stripped META_INITIALIZER cross-module exe failed (expected 55+210=265):\n{is_exec.stdout}\n{is_exec.stderr}",
            )

        # Verify >16384-word non-AOT interpreted caller calling a 0-arg object-returning AOT
        # factory repeatedly into the same result_reg (result_reg->num_attributes > 0 on iter >= 2)
        # works cleanly under rxforge -s and stays on the native AOT fast path!
        huge_src = work / "huge_interp_0arg_factory.rxas"
        huge_pad = "\n".join(["    load r5, 1\n    iadd r4, r4, r5" for _ in range(3300)])
        huge_src.write_text(
            ".globals=0\n"
            "main() .locals=4\n"
            "    call r1, huge_interp_caller()\n"
            "    itos r1\n"
            "    say r1\n"
            "    ret 0\n\n"
            "box_factory() .locals=4\n"
            "    null r0\n"
            "    minattrs r0, 2, 0\n"
            "    attrlink r1, r0, 1\n"
            "    load r1, 77\n"
            "    unlink r1\n"
            "    attrlink r1, r0, 2\n"
            "    load r1, 23\n"
            "    unlink r1\n"
            "    ret r0\n\n"
            "huge_interp_caller() .locals=8\n"
            "    load r1, 0\n"
            "    load r2, 1\n"
            "    load r4, 0\n"
            f"{huge_pad}\n"
            "hc_loop:\n"
            "    bgt hc_done, r2, 6\n"
            "    call r3, box_factory()\n"
            "    attrlink r6, r3, 1\n"
            "    attrlink r7, r3, 2\n"
            "    iadd r1, r1, r6\n"
            "    iadd r1, r1, r7\n"
            "    unlink r6\n"
            "    unlink r7\n"
            "    inc r2\n"
            "    br hc_loop\n"
            "hc_done:\n"
            "    iadd r1, r1, r4\n"
            "    ret r1\n",
            encoding="utf-8",
        )
        huge_stem = work / "huge_interp_0arg_factory"
        huge_asm = run_cmd([rxas, "-n", "-o", str(huge_stem), str(huge_src)], base_env)
        require(huge_asm.returncode == 0, f"rxas failed on huge_interp_0arg_factory:\n{huge_asm.stderr}")
        huge_exe = exe_path(iso / "huge_interp_0arg_stripped")
        huge_build = run_cmd(
            [rxforge, "-O2", "-s", "--no-stdlib", "-o", str(huge_exe), str(huge_stem.with_suffix(".rxbin"))],
            aot_env,
        )
        require(huge_build.returncode == 0 and huge_exe.is_file(), f"rxforge -s huge_interp_0arg failed:\n{huge_build.stderr}")
        huge_run = run_cmd([huge_exe], aot_env, cwd=iso)
        require(
            huge_run.returncode == 0 and huge_run.stdout.splitlines() == ["3900"],
            f"huge_interp_0arg_stripped failed (expected 6*100 + 3300 = 3900):\n{huge_run.stdout}\n{huge_run.stderr}",
        )
        huge_stats = parse_stats(huge_run.stderr)
        require(
            int(huge_stats.get("root_calls", "0")) >= 6 and int(huge_stats.get("deopts", "99")) == 0,
            f"expected all 6 0-arg box_factory() calls to enter AOT even with num_attributes>0:\n{huge_run.stderr}",
        )

        # Verify rxcpack (rxvmlib.c) accepts --no-autoload --a and -- without leaking into Rexx argv
        arg_src = work / "pack_arg_check.rxas"
        arg_src.write_text(
            ".globals=0\n"
            "main() .locals=4\n"
            "    itos a0\n"
            "    say a0\n"
            "    beq done, a0, 0\n"
            "    attrlink r1, a1, 1\n"
            "    say r1\n"
            "    unlink r1\n"
            "done:\n"
            "    ret 0\n",
            encoding="utf-8",
        )
        arg_stem = work / "pack_arg_check"
        arg_asm = run_cmd([rxas, "-n", "-o", str(arg_stem), str(arg_src)], base_env)
        require(arg_asm.returncode == 0, f"rxas failed on pack_arg_check:\n{arg_asm.stderr}")

        rxcpack_bin = (vm.parent / f"rxcpack{exe_suf}").resolve()
        cfg_cc_file = vm.parent / "crexx_native_compiler"
        cfg_style_file = vm.parent / "crexx_native_compiler_style"
        if rxcpack_bin.is_file() and cfg_cc_file.is_file() and os.name != "nt":
            cc_drv = cfg_cc_file.read_text(encoding="utf-8").splitlines()[0].strip()
            cc_style = (
                cfg_style_file.read_text(encoding="utf-8").splitlines()[0].strip()
                if cfg_style_file.is_file()
                else ""
            )
            if cc_drv and cc_style != "MSVC" and (vm.parent / "librxvml.a").is_file():
                pack_c_base = work / "pack_arg_check_c"
                p_res = run_cmd([rxcpack_bin, "-o", str(pack_c_base), str(arg_stem)], base_env)
                require(p_res.returncode == 0, f"rxcpack failed:\n{p_res.stderr}")
                pack_c = pack_c_base.with_suffix(".c")
                pack_exe = exe_path(iso / "pack_arg_check_exe")
                dec_archives = sorted(vm.parent.glob("*decimal_manual.a"))
                extra_ldflags = []
                ldflags_file = vm.parent / "crexx_native_ldflags"
                if ldflags_file.is_file():
                    extra_ldflags.extend(ldflags_file.read_text(encoding="utf-8").split())
                libs_file = vm.parent / "crexx_native_libs"
                if libs_file.is_file():
                    extra_ldflags.extend(libs_file.read_text(encoding="utf-8").split())
                cc_cmd = [
                    cc_drv,
                    str(pack_c),
                    "-o",
                    str(pack_exe),
                    f"-L{vm.parent}",
                    "-lrxvml",
                    "-lrxpashim",
                    "-lrxvmplugin",
                    "-lrxvmref",
                    "-lrxvmmemory",
                    "-lrxbin",
                    "-lplatform",
                    *(str(a) for a in dec_archives),
                    "-ldecnumber",
                    "-lavl_tree",
                    "-lrxpa",
                    "-lm",
                    *extra_ldflags,
                ]
                cc_res = run_cmd(cc_cmd, base_env)
                require(
                    cc_res.returncode == 0 and pack_exe.is_file(),
                    f"linking rxcpack test exe failed:\n{cc_res.stdout}\n{cc_res.stderr}",
                )
                for delim in ("--a", "--"):
                    pr = run_cmd([pack_exe, "--no-autoload", delim, "--flag-for-rexx"], base_env, cwd=iso)
                    require(
                        pr.returncode == 0 and pr.stdout.splitlines() == ["1", "--flag-for-rexx"],
                        f"rxvmlib wrapper '{delim}' failed (leaked or rejected):\nstdout={pr.stdout}\nstderr={pr.stderr}",
                    )
        if crexx_drv.is_file():
            cd_chk = run_cmd([crexx_drv, "--no-autoload", "--a", "--version"], base_env)
            require(
                cd_chk.returncode == 0,
                f"crexx packed driver rejected --no-autoload --a:\n{cd_chk.stdout}\n{cd_chk.stderr}",
            )

    print(f"RXVM_JIT_AOT_PASS|vm={vm.name}")


if __name__ == "__main__":
    main()
