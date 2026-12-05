"""End-to-end correctness and semantic-preservation suite for CREXX_RXVM_JIT=auto."""
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time


SEMANTICS_RXAS = """\
.globals=1
g0 .expose=test.global

main() .locals=8
    call r1, install_handlers()
    load r2, 0
    load g0, 10
    load r4, 1
loop:
    bgt done, r4, 40
    load r5, 2
    imult r6, r4, 3
    icopy r7, r4
    call r3, step_entry(), r5
    iadd r2, r2, r3
    inc r4
    br loop
done:
    itos r2
    say r2

    /* Verify STOI conversion signal unwinds cleanly from compiled callee */
    call r1, catch_bad_stoi()
    say r1

    /* Verify integer overflow signal unwinds with exact caller state */
    call r1, catch_overflow()
    say r1
    ret 0

install_handlers() .locals=2
    ret 0

leaf_add() .locals=3
    iadd r0, a1, a2
    iadd r0, r0, g0
    ret r0

grow_and_check() .locals=6
    /* Dynamic MINLINKATTR1 growth + short/non-numeric string checks + dead-local MKREF elision */
    minlinkattr1 r1, a1, a2, 0
    isetunlink r1, a3
    linkattr1 r2, a1, 1
    mkref r3, r2
    unlink r2
    linkref r4, r3
    igetunlink r5, r4
    iadd r0, r5, a3
    ret r0

string_probe() .locals=6
    load r1, "building"
    seq r2, a1, "ok"
    rne r3, a1, "building"
    req r4, a1, "007"
    strlen r5, a1
    iadd r0, r2, r3
    iadd r0, r0, r4
    iadd r0, r0, r5
    ret r0

step_entry() .locals=10
    null r8
    load r1, 2
    icopy r2, a1
    icopy r3, a2
    call r4, leaf_add(), r1

    /* SWAPCALL window preserving caller register after call */
    load r5, 3
    icopy r6, a2
    icopy r7, r4
    swapcall r9, grow_and_check(), r5, r8, r6

    /* String fast-path exercises both non-numeric and numeric REQ/SEQ */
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
    bgt s_fail, r3, 15
    beq trigger_bad, r3, 14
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

overflow_leaf() .locals=2
    iadd r0, a1, a2
    ret r0

overflow_mid() .locals=4
    load r1, 2
    icopy r2, a1
    icopy r3, a2
    call r0, overflow_leaf(), r1
    ret r0

catch_overflow() .locals=6
    sigbr ovf_caught, "OVERFLOW_UNDERFLOW"
    load r1, 0
    load r2, 100
    load r3, 25
o_loop:
    bgt o_fail, r1, 15
    beq trigger_ovf, r1, 14
    call2 r4, overflow_mid(), r2, r3
    iadd r2, r2, 1
    inc r1
    br o_loop
trigger_ovf:
    load r2, 9223372036854775807
    load r3, 1
    call2 r4, overflow_mid(), r2, r3
o_fail:
    ret "FAIL: missed overflow"
ovf_caught:
    itos r1
    concat r0, "OVF_OK:", r1
    ret r0
"""


# Exercises:
# 1. Synchronous cold-call bridge + re-entrant JIT -> cold -> JIT without shadow-stack deopt
# 2. Escaping signal from inside cold callee caught by outer SIGBR (full stack reconstruction)
# 3. VM-MEMO-01 proved-pure scalar fib(24), read-only object-attribute check + mutation invalidation,
#    read-only reference check + ENDLIFE invalidation, and impure reserve-like counter never memoized!
BASELINE_FEATURES_RXAS = """\
main() .locals=10
    /* 1. Pure scalar recursive fib(20) = 6765 */
    load r1, 20
    call1 r2, pure_fib(), r1
    itos r2
    say r2

    /* 2. Read-only object method memoization + immediate attribute-mutation invalidation */
    null r3
    setattrs r3, 4
    linkattr1 r4, r3, 1
    load r4, 101
    unlink r4
    linkattr1 r4, r3, 2
    load r4, 202
    unlink r4
    linkattr1 r4, r3, 4
    load r4, 0
    unlink r4

    load r5, 0
    load r6, 1
ro_loop:
    bgt ro_mut, r6, 20
    /* Mutate unrelated attribute 4 via impure_charge (like reserve) while ro_stamp reads 1 & 2 */
    load r7, 3
    call2 r8, impure_charge(), r3, r7
    load r7, 101
    load r9, 202
    call3 r8, ro_stamp(), r3, r7, r9
    iadd r5, r5, r8
    inc r6
    br ro_loop

ro_mut:
    /* Now mutate attribute 2 on r3 -> MUST invalidate ro_stamp immediately! */
    call1 r8, mutate_attr2(), r3
    load r7, 101
    load r9, 202
    call3 r8, ro_stamp(), r3, r7, r9
    iadd r5, r5, r8
    /* Also verify impure_charge accumulated all 20 * 3 = 60 charges without being memoized! */
    linkattr1 r4, r3, 4
    igetunlink r8, r4
    itos r5
    say r5
    itos r8
    say r8

    /* 3. Reference validity memoization + immediate ENDLIFE invalidation */
    call r8, test_ref_invalidation()
    itos r8
    say r8

    /* 4. Synchronous cold-call trampoline (JIT -> cold -> JIT) + escaping signal from cold */
    call r8, test_cold_bridge_and_signal()
    say r8
    ret 0

pure_fib() .locals=4
    bgt fib_rec, a1, 1
    ret a1
fib_rec:
    isub r1, a1, 1
    call1 r2, pure_fib(), r1
    isub r1, a1, 2
    call1 r3, pure_fib(), r1
    iadd r0, r2, r3
    ret r0

ro_leaf_b() .locals=3
    linkattr1 r1, a1, 2
    igetunlink r2, r1
    ieq r0, r2, a2
    ret r0

ro_stamp() .locals=4
    linkattr1 r1, a1, 1
    igetunlink r2, r1
    bne ro_no, r2, a2
    call2 r0, ro_leaf_b(), a1, a3
    ret r0
ro_no:
    ret 0

impure_charge() .locals=4
    linkattr1 r1, a1, 4
    igetunlink r2, r1
    iadd r2, r2, a2
    isetattr1 a1, 4, r2
    ret 1

mutate_attr2() .locals=2
    load r1, 999
    isetattr1 a1, 2, r1
    ret 1

ro_ref_alive() .locals=4
    linkattr1 r1, a1, 1
    refvalid r2, r1
    unlink r1
    beq ref_dead, r2, 0
    /* Pad body >20 instructions so memoization attaches to ro_ref_alive */
    load r3, 1
    iadd r3, r3, 1
    iadd r3, r3, 1
    iadd r3, r3, 1
    iadd r3, r3, 1
    iadd r3, r3, 1
    iadd r3, r3, 1
    iadd r3, r3, 1
    iadd r3, r3, 1
    iadd r3, r3, 1
    iadd r3, r3, 1
    iadd r3, r3, 1
    iadd r3, r3, 1
    iadd r3, r3, 1
    iadd r3, r3, 1
    iadd r3, r3, 1
    iadd r3, r3, 1
    ret r3
ref_dead:
    ret 0

test_ref_invalidation() .locals=6
    null r1
    setattrs r1, 1
    null r2
    setattrs r2, 1
    linkattr1 r3, r2, 1
    load r3, 55
    linkattr1 r4, r1, 1
    mkref r4, r3
    unlink r3
    unlink r4

    load r5, 0
    load r0, 1
rf_loop:
    bgt rf_expire, r0, 10
    call1 r3, ro_ref_alive(), r1
    iadd r5, r5, r3
    inc r0
    br rf_loop
rf_expire:
    endlife r2
    call1 r3, ro_ref_alive(), r1
    iadd r5, r5, r3
    ret r5

hot_leaf_mul() .locals=2
    imult r0, a1, 3
    iadd r0, r0, 1
    ret r0

/* Rejected from JIT because of SIGBR, forcing cb_call_cold synchronous execution! */
cold_worker() .locals=4
    sigbr cold_local_caught, "CONVERSION_ERROR"
    beq cold_local_stoi, a1, 5
    beq cold_escape_ovf, a1, 18
    /* Re-enter compiled JIT callee from inside cold interpreted procedure! */
    call1 r0, hot_leaf_mul(), a1
    ret r0
cold_local_stoi:
    load r2, "bad_num"
    stoi r3, r2
    ret -999
cold_local_caught:
    /* Caught locally inside cold_worker without unwinding outer JIT caller! */
    ret 77
cold_escape_ovf:
    /* Unhandled in cold_worker -> must unwind JIT caller jit_loop_driver cleanly to test_cold_bridge_and_signal! */
    load r2, 9223372036854775807
    iadd r2, r2, 1
    ret r2

jit_loop_driver() .locals=4
    load r1, 0
    load r2, 1
jd_loop:
    bgt jd_done, r2, a1
    call1 r3, cold_worker(), r2
    iadd r1, r1, r3
    inc r2
    br jd_loop
jd_done:
    ret r1

test_cold_bridge_and_signal() .locals=5
    /* Warm up hot_leaf_mul and jit_loop_driver without triggering overflow (a1=12) */
    load r1, 12
    call1 r2, jit_loop_driver(), r1
    call1 r2, jit_loop_driver(), r1
    call1 r2, jit_loop_driver(), r1

    /* Now run jit_loop_driver(20) in native code; at i=18 cold_worker raises OVERFLOW_UNDERFLOW! */
    sigbr outer_caught, "OVERFLOW_UNDERFLOW"
    load r1, 20
    call1 r3, jit_loop_driver(), r1
    ret "FAIL: missed cold overflow"
outer_caught:
    itos r2
    concat r0, "COLD_OK:", r2
    ret r0
"""


COLD_EXIT_RXAS = """\
main() .locals=4
    load r1, 1
    call1 r2, jit_caller(), r1
    call1 r2, jit_caller(), r1
    call1 r2, jit_caller(), r1
    load r1, 2
    call1 r2, jit_caller(), r1
    say "FAIL_AFTER_EXIT"
    ret 0

jit_caller() .locals=3
    call1 r0, cold_exiter(), a1
    ret r0

cold_exiter() .locals=2
    sigignore "CONVERSION_ERROR"
    beq do_exit, a1, 2
    ret 10
do_exit:
    say "BEFORE_COLD_EXIT"
    exit 42
"""


def run_cmd(cmd, env):
    return subprocess.run(cmd, env=env, capture_output=True, text=True, check=False)


def require(cond, detail):
    if not cond:
        raise AssertionError(f"auto_jit check failed: {detail}")


def parse_stats(stderr_text):
    lines = []
    stats = None
    for line in stderr_text.splitlines():
        if line.startswith("[rxvm_jit_auto] "):
            stats = {}
            for kv in line[len("[rxvm_jit_auto] "):].split():
                k, v = kv.split("=", 1)
                stats[k] = float(v) if "." in v else int(v)
        else:
            lines.append(line)
    return "\n".join(lines) + ("\n" if lines and stderr_text.endswith("\n") else ""), stats


def verify_fixture(rxas, stock, vm, rxas_path, base_env, min_procs=1, extra_env=None):
    with tempfile.TemporaryDirectory(prefix="rxvm-auto-fix-") as tmp:
        out_bin = Path(tmp) / "prog.rxbin"
        asm = run_cmd([rxas, "-n", "-o", str(out_bin), str(rxas_path)], base_env)
        require(asm.returncode == 0 and not asm.stderr, asm)

        ref = run_cmd([stock, str(out_bin)], base_env)
        jit_env = dict(
            base_env,
            CREXX_RXVM_JIT="auto",
            CREXX_RXVM_JIT_HOT_THRESHOLD="2",
            CREXX_RXVM_JIT_AUTO_EPOCH="2",
            CREXX_RXVM_JIT_CACHE=str(Path(tmp) / "cache"),
            CREXX_RXVM_JIT_AUTO_STATS="1",
        )
        if extra_env:
            jit_env.update(extra_env)
        got = run_cmd([vm, str(out_bin)], jit_env)
        clean_err, stats = parse_stats(got.stderr)
        require(got.returncode == ref.returncode, (got.returncode, ref.returncode, got.stderr))
        require(got.stdout == ref.stdout, (got.stdout, ref.stdout))
        require(clean_err == ref.stderr, (clean_err, ref.stderr))
        require(stats is not None and stats["procs"] >= min_procs and stats["root_calls"] >= 1, stats)
        return stats


def verify_cache_and_async(rxas, stock, vm, base_env):
    with tempfile.TemporaryDirectory(prefix="rxvm-auto-cache-") as tmp:
        src = Path(tmp) / "features.rxas"
        out_bin = Path(tmp) / "features.rxbin"
        cache_dir = Path(tmp) / "obj-cache"
        src.write_text(BASELINE_FEATURES_RXAS, encoding="utf-8")
        asm = run_cmd([rxas, "-n", "-o", str(out_bin), str(src)], base_env)
        require(asm.returncode == 0 and not asm.stderr, asm)

        ref = run_cmd([stock, str(out_bin)], base_env)
        require(ref.returncode == 0, ref)

        # Run 1: Cold cache + VM-MEMO-01 enabled + synchronous cold calls
        env1 = dict(
            base_env,
            CREXX_RXVM_JIT="auto",
            CREXX_RXVM_JIT_HOT_THRESHOLD="2",
            CREXX_RXVM_JIT_AUTO_EPOCH="2",
            CREXX_RXVM_JIT_CACHE=str(cache_dir),
            CREXX_RXVM_JIT_MEMO="1",
            CREXX_RXVM_JIT_AUTO_STATS="1",
        )
        r1 = run_cmd([vm, str(out_bin)], env1)
        err1, st1 = parse_stats(r1.stderr)
        require(r1.returncode == 0 and r1.stdout == ref.stdout and err1 == ref.stderr, (r1, ref))
        require(st1["cache_hits"] == 0 and st1["batches"] >= 1, st1)
        require(st1["sync_cold"] >= 10, f"expected synchronous cold calls without deopt: {st1}")
        require(st1["memo_procs"] >= 3 and st1["memo_hits"] >= 15, f"expected VM-MEMO-01 hits: {st1}")

        # Run 2: Warm disk object cache + async background ORC worker enabled!
        env2 = dict(env1, CREXX_RXVM_JIT_ASYNC="1")
        r2 = run_cmd([vm, str(out_bin)], env2)
        err2, st2 = parse_stats(r2.stderr)
        require(r2.returncode == 0 and r2.stdout == ref.stdout and err2 == ref.stderr, (r2, ref))
        require(st2["cache_hits"] >= 1, f"expected persistent object cache hit: {st2}")

        # Run 3: MEMO=0 same-binary control matches stock identically with zero memo tables
        env3 = dict(env1, CREXX_RXVM_JIT_MEMO="0")
        r3 = run_cmd([vm, str(out_bin)], env3)
        err3, st3 = parse_stats(r3.stderr)
        require(r3.returncode == 0 and r3.stdout == ref.stdout and err3 == ref.stderr, (r3, ref))
        require(st3["memo_procs"] == 0 and st3["memo_hits"] == 0, st3)

        # Run 4: Verify Rexx EXIT inside synchronous cold callee unwinds cleanly with exact rc=42
        exit_src = Path(tmp) / "cold_exit.rxas"
        exit_bin = Path(tmp) / "cold_exit.rxbin"
        exit_src.write_text(COLD_EXIT_RXAS, encoding="utf-8")
        asm_e = run_cmd([rxas, "-n", "-o", str(exit_bin), str(exit_src)], base_env)
        require(asm_e.returncode == 0, asm_e)
        ref_e = run_cmd([stock, str(exit_bin)], base_env)
        got_e = run_cmd([vm, str(exit_bin)], env1)
        err_e, st_e = parse_stats(got_e.stderr)
        require(ref_e.returncode == 42 and got_e.returncode == 42, (ref_e, got_e))
        require(got_e.stdout == ref_e.stdout and err_e == ref_e.stderr, (got_e, ref_e))
        require(st_e["sync_cold"] >= 2 and st_e["deopts"] >= 1, st_e)


ASYNC_AUTO_RXAS = """\
.globals=1
g0 .expose=async.stop

main() .locals=4
    load g0, 0
    sigcall on_usr1(), "POSIX_USR1"
    /* Warm up spin_worker with 4 bounded runs so auto JIT compiles it */
    load r1, 1
    call1 r2, spin_worker(), r1
    call1 r2, spin_worker(), r1
    call1 r2, spin_worker(), r1
    call1 r2, spin_worker(), r1
    say "READY"
    /* Enter compiled spin_worker(0): spins in native code until SIGUSR1 sets g0=1 */
    load r1, 0
    call1 r2, spin_worker(), r1
    bne bad, g0, 1
    ble bad, r2, 0
    say "ASYNC_AUTO_OK"
    ret 0
bad:
    say "ASYNC_AUTO_FAIL"
    ret 1

spin_worker() .locals=3
    load r1, 0
    bne bounded, a1, 0
spin_loop:
    inc r1
    beq spin_loop, g0, 0
    ret r1
bounded:
    inc r1
    blt bounded, r1, 5
    ret r1

on_usr1() .locals=2
    load g0, 1
    ret 0
"""


def verify_async_usr1(rxas, vm, base_env):
    with tempfile.TemporaryDirectory(prefix="rxvm-auto-async-") as tmp:
        src = Path(tmp) / "async_auto.rxas"
        img = Path(tmp) / "async_auto.rxbin"
        src.write_text(ASYNC_AUTO_RXAS, encoding="utf-8")
        asm = run_cmd([rxas, "-n", "-o", str(img), str(src)], base_env)
        require(asm.returncode == 0 and not asm.stderr, asm)

        jit_env = dict(
            base_env,
            CREXX_RXVM_JIT="auto",
            CREXX_RXVM_JIT_HOT_THRESHOLD="2",
            CREXX_RXVM_JIT_AUTO_EPOCH="2",
            CREXX_RXVM_JIT_CACHE=str(Path(tmp) / "cache"),
            CREXX_RXVM_JIT_AUTO_STATS="1",
        )
        with subprocess.Popen(
            [vm, str(img)],
            env=jit_env,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        ) as child:
            line = child.stdout.readline()
            require(line.strip() == "READY", f"unexpected handshake: {line!r}")
            time.sleep(0.02)
            os.kill(child.pid, signal.SIGUSR1)
            out, err = child.communicate(timeout=10)
            clean_err, stats = parse_stats(err)
            require(child.returncode == 0, (child.returncode, out, err))
            require(out.strip() == "ASYNC_AUTO_OK" and clean_err == "", (out, clean_err))
            require(stats is not None and stats["procs"] >= 1 and stats["deopts"] >= 1, stats)


def main():
    if len(sys.argv) != 4:
        raise SystemExit("usage: auto_jit.py <rxas> <rxbvm> <rxbvm_jit>")
    rxas, stock, vm = sys.argv[1:4]
    base_env = {k: v for k, v in os.environ.items() if not k.startswith("CREXX_RXVM_JIT")}

    with tempfile.TemporaryDirectory(prefix="rxvm-auto-jit-") as tmp:
        src = Path(tmp) / "semantics.rxas"
        src.write_text(SEMANTICS_RXAS, encoding="utf-8")
        st_main = verify_fixture(rxas, stock, vm, src, base_env, min_procs=5)
        require(st_main["batches"] >= 1 and st_main["deopts"] >= 2, st_main)

    verify_cache_and_async(rxas, stock, vm, base_env)

    here = Path(__file__).resolve().parent
    verify_fixture(rxas, stock, vm, here / "owner_frames.rxas", base_env, min_procs=4)
    verify_fixture(rxas, stock, vm, here / "owner_inline_alias.rxas", base_env, min_procs=4)

    if os.name == "posix" and hasattr(signal, "SIGUSR1"):
        verify_async_usr1(rxas, vm, base_env)


if __name__ == "__main__":
    main()
