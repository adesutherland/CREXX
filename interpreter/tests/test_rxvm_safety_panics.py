#!/usr/bin/env python3
"""
ISA-1.0-STEP07 (ISA-SAFETY-PROVE-01) 3-Tier Safety Panic & Provability Suite.

Verifies across pure interpreter (--no-jit), live --jit
(CREXX_RXVM_JIT_HOT_THRESHOLD=1), and standalone rxforge AOT:
  1. Mandatory bounds/range checks raise untrappable VM panics ("VM ERROR:" +
     non-zero exit) even when `sigignore` and `sigbr` are installed for
     OUT_OF_RANGE / INVALID_ARGUMENTS on:
       - BGETU8, BSETU16, PGETI, BFILL
       - ATTRGETI, ATTRSETF, ATTRLINK, SETATTRS (-1), MINATTRS (-1)
       - ISHL (64), ISHR (-1)
       - LINKARG (out-of-bounds argument index)
  2. Signal-handler frame isolation:
       - LINKPARENT inside a non-breakpoint resuming SIGTRAP handler panics
         untrappably ("VM ERROR:").
       - LINKPARENT inside a BREAKPOINT (BPON) handler succeeds (preserving
         TRACE / rxdb frame inspection) and ordinary non-interrupt helper calls
         succeed.
  3. Prover-friendly integer overflow:
       - Root default for OVERFLOW_UNDERFLOW is HALT (terminates with non-zero
         exit when unhandled).
       - Under SIGIGNORE / SIGTRAP, IADD / ISUB / IMULT / INC / DEC commit the
         deterministic 64-bit two's-complement wrapped result before signalling.
"""

import os
from pathlib import Path
import subprocess
import sys
import tempfile


SAFETY_RXAS = """\
.globals=1

main() .locals=10 .expose=global.main
    /* selector passed as first CLI arg: a1[1] */
    getattrs r0, a1
    igt r9, r0, 0
    brf bad_arg, r9
    attrgets r1, 1, a1

    seq r9, r1, "overflow_default_halt"
    brt case_overflow_default_halt, r9
    seq r9, r1, "overflow_sigignore_wrap"
    brt case_overflow_sigignore_wrap, r9
    seq r9, r1, "linkparent_bpon_ok"
    brt case_linkparent_bpon_ok, r9
    seq r9, r1, "linkparent_helper_ok"
    brt case_linkparent_helper_ok, r9
    seq r9, r1, "linkparent_sigtrap"
    brt case_linkparent_sigtrap, r9

    /* Install both sigignore and sigbr in helper to prove panics are untrappable */
    sigignore "OUT_OF_RANGE"
    sigignore "INVALID_ARGUMENTS"
    call1 r2, run_panic_case(), r1
    say "UNREACHABLE_MAIN"
    ret 0

case_overflow_default_halt:
    load r2, 9223372036854775807
    iadd r2, r2, 1
    say "UNREACHABLE_OVERFLOW_DEFAULT"
    ret 0

case_overflow_sigignore_wrap:
    sigignore "OVERFLOW_UNDERFLOW"
    call r2, check_wrapped_overflow()
    ieq r9, r2, 1
    brf wrap_fail, r9
    say "OVERFLOW_WRAP_OK"
    ret 0
wrap_fail:
    say "OVERFLOW_WRAP_FAIL"
    ret 2

case_linkparent_bpon_ok:
    load r3, 77
    load g0, 0
    sigcall bpon_inspect_handler(), "BREAKPOINT"
    bpon
    load r4, 1
    bpoff
    ieq r9, g0, 77
    brf bpon_fail, r9
    say "BPON_LINKPARENT_OK"
    ret 0
bpon_fail:
    say "BPON_LINKPARENT_FAIL"
    ret 3

case_linkparent_helper_ok:
    load r3, 88
    call r2, helper_inspect_caller()
    ieq r9, r2, 88
    brf helper_fail, r9
    say "HELPER_LINKPARENT_OK"
    ret 0
helper_fail:
    say "HELPER_LINKPARENT_FAIL"
    ret 4

case_linkparent_sigtrap:
    sigignore "INVALID_ARGUMENTS"
    sigignore "OUT_OF_RANGE"
    load r3, 99
    load r4, 5
    sigtrap illegal_sigtrap_parent_touch(), "OUT_OF_RANGE"
    ichkrng r4, 1, 2
    say "UNREACHABLE_SIGTRAP_LINKPARENT"
    ret 0

bad_arg:
    say "MISSING_SELECTOR"
    ret 9

bpon_inspect_handler() .locals=4
    bpoff
    load r1, 3
    linkparent r2, r1
    icopy g0, r2
    unlink r2
    ret

helper_inspect_caller() .locals=4
    load r1, 3
    linkparent r2, r1
    icopy r0, r2
    unlink r2
    ret r0

illegal_sigtrap_parent_touch() .locals=4
    sigignore "INVALID_ARGUMENTS"
    sigignore "OUT_OF_RANGE"
    load r1, 3
    linkparent r2, r1
    load r2, 12345
    unlink r2
    ret

check_wrapped_overflow() .locals=6
    load r1, 9223372036854775807
    iadd r2, r1, 1
    ieq r0, r2, -9223372036854775808
    brf wrap_bad, r0

    load r1, -9223372036854775808
    isub r2, r1, 1
    ieq r0, r2, 9223372036854775807
    brf wrap_bad, r0

    load r1, 9223372036854775807
    imult r2, r1, 2
    ieq r0, r2, -2
    brf wrap_bad, r0

    load r1, 9223372036854775807
    inc r1
    ieq r0, r1, -9223372036854775808
    brf wrap_bad, r0

    load r1, -9223372036854775808
    dec r1
    ieq r0, r1, 9223372036854775807
    brf wrap_bad, r0
    ret 1
wrap_bad:
    ret 0

run_panic_case() .locals=12
    sigbr trapped_unexpectedly, "OUT_OF_RANGE"
    sigbr trapped_unexpectedly, "INVALID_ARGUMENTS"

    seq r9, a1, "bgetu8_oob"
    brt do_bgetu8_oob, r9
    seq r9, a1, "bsetu16_oob"
    brt do_bsetu16_oob, r9
    seq r9, a1, "pgeti_oob"
    brt do_pgeti_oob, r9
    seq r9, a1, "bfill_oob"
    brt do_bfill_oob, r9
    seq r9, a1, "attrgeti_oob"
    brt do_attrgeti_oob, r9
    seq r9, a1, "attrsetf_oob"
    brt do_attrsetf_oob, r9
    seq r9, a1, "attrlink_oob"
    brt do_attrlink_oob, r9
    seq r9, a1, "setattrs_neg"
    brt do_setattrs_neg, r9
    seq r9, a1, "minattrs_neg"
    brt do_minattrs_neg, r9
    seq r9, a1, "ishl_oob"
    brt do_ishl_oob, r9
    seq r9, a1, "ishr_neg"
    brt do_ishr_neg, r9
    seq r9, a1, "linkarg_oob"
    brt do_linkarg_oob, r9
    seq r9, a1, "hexchar_oob"
    brt do_hexchar_oob, r9
    say "UNKNOWN_SELECTOR"
    ret 9

do_bgetu8_oob:
    load r1, 0x01020304
    load r2, 4
    bgetu8 r3, r1, r2
    say "UNREACHABLE"
    ret 0

do_bsetu16_oob:
    load r1, 0x01020304
    load r2, 3
    load r3, 258
    bsetu16 r1, r2, r3
    say "UNREACHABLE"
    ret 0

do_pgeti_oob:
    load r1, 0x0102030405060708
    load r2, 1
    pgeti r3, r1, r2
    say "UNREACHABLE"
    ret 0

do_bfill_oob:
    load r1, 0x01020304
    load r2, 256
    bfill r1, r2
    say "UNREACHABLE"
    ret 0

do_attrgeti_oob:
    setattrs r1, 1
    attrgeti r3, 2, r1
    say "UNREACHABLE"
    ret 0

do_attrsetf_oob:
    setattrs r1, 1
    load r2, 0
    attrsetf r1, r2, 1.5
    say "UNREACHABLE"
    ret 0

do_attrlink_oob:
    setattrs r1, 1
    attrlink r3, r1, 2
    say "UNREACHABLE"
    ret 0

do_setattrs_neg:
    load r2, -1
    setattrs r1, r2
    say "UNREACHABLE"
    ret 0

do_minattrs_neg:
    load r2, -1
    minattrs r1, r2
    say "UNREACHABLE"
    ret 0

do_ishl_oob:
    load r1, 1
    load r2, 64
    ishl r3, r1, r2
    say "UNREACHABLE"
    ret 0

do_ishr_neg:
    load r1, 16
    load r2, -1
    ishr r3, r1, r2
    say "UNREACHABLE"
    ret 0

do_linkarg_oob:
    linkarg r3, 5
    say "UNREACHABLE"
    ret 0

do_hexchar_oob:
    load r1, "🔥"
    load r2, 1
    load r3, ""
    hexchar r3, r1, r2
    say "UNREACHABLE"
    ret 0

trapped_unexpectedly:
    say "TRAPPED_UNEXPECTEDLY"
    ret 0
"""

PANIC_CASES = (
    "bgetu8_oob",
    "bsetu16_oob",
    "pgeti_oob",
    "bfill_oob",
    "attrgeti_oob",
    "attrsetf_oob",
    "attrlink_oob",
    "setattrs_neg",
    "minattrs_neg",
    "ishl_oob",
    "ishr_neg",
    "linkarg_oob",
    "hexchar_oob",
    "linkparent_sigtrap",
)


def require(cond: bool, msg: str) -> None:
    if not cond:
        print(f"FAIL: {msg}", file=sys.stderr)
        sys.exit(1)


def run_cmd(cmd, env):
    return subprocess.run(
        [str(x) for x in cmd],
        env=env,
        text=True,
        capture_output=True,
        timeout=30,
    )


def main() -> None:
    if len(sys.argv) < 3:
        print(
            "usage: test_rxvm_safety_panics.py <rxas> <rxvm> [<rxvm_jit_orc>]",
            file=sys.stderr,
        )
        sys.exit(2)

    rxas = Path(sys.argv[1]).resolve()
    vm = Path(sys.argv[2]).resolve()
    jit_backend = Path(sys.argv[3]).resolve() if len(sys.argv) >= 4 else None
    exe_suf = ".exe" if os.name == "nt" else ""
    rxforge = (
        Path(sys.argv[4]).resolve()
        if len(sys.argv) >= 5
        else (vm.parent / f"rxforge{exe_suf}").resolve()
    )

    base_env = dict(os.environ)
    for k in list(base_env):
        if k.startswith("CREXX_RXVM_JIT") or k.startswith("CREXX_RXVM_AOT"):
            del base_env[k]

    with tempfile.TemporaryDirectory(prefix="rxvm_step07_panics_") as td:
        work = Path(td)
        stem = work / "safety_panics"
        rxas_file = stem.with_suffix(".rxas")
        rxbin_file = stem.with_suffix(".rxbin")
        rxas_file.write_text(SAFETY_RXAS, encoding="utf-8")

        asm = run_cmd([rxas, "-o", stem, rxas_file], base_env)
        require(asm.returncode == 0, f"rxas failed:\n{asm.stdout}\n{asm.stderr}")

        runners: list[tuple[str, list, dict]] = [
            ("interp", [vm, "--no-jit", "--no-autoload", stem, "-a"], base_env),
        ]
        if jit_backend is not None and jit_backend.exists():
            jit_env = dict(base_env)
            jit_env["CREXX_RXVM_JIT_BACKEND"] = str(jit_backend)
            jit_env["CREXX_RXVM_JIT_HOT_THRESHOLD"] = "1"
            runners.append(("jit", [vm, "--jit", "--no-autoload", stem, "-a"], jit_env))

            if rxforge.is_file():
                forged_exe = work / f"safety_panics_forged{exe_suf}"
                aot_compile = run_cmd([rxforge, "-o", forged_exe, rxbin_file], base_env)
                require(
                    aot_compile.returncode == 0 and forged_exe.is_file(),
                    f"rxforge failed:\n{aot_compile.stdout}\n{aot_compile.stderr}",
                )
                runners.append(("rxforge_aot", [forged_exe], base_env))

        for tier_name, cmd_prefix, tier_env in runners:
            for case in PANIC_CASES:
                res = run_cmd([*cmd_prefix, case], tier_env)
                require(
                    res.returncode != 0,
                    f"{tier_name}:{case} exited 0 instead of panicking!\nstdout={res.stdout}\nstderr={res.stderr}",
                )
                require(
                    "UNREACHABLE" not in res.stdout and "TRAPPED_UNEXPECTEDLY" not in res.stdout,
                    f"{tier_name}:{case} continued or trapped after panic!\nstdout={res.stdout}\nstderr={res.stderr}",
                )
                require(
                    "VM ERROR:" in res.stderr or "VM ERROR:" in res.stdout,
                    f"{tier_name}:{case} missing 'VM ERROR:' diagnostic!\nstdout={res.stdout}\nstderr={res.stderr}",
                )

            # Default OVERFLOW_UNDERFLOW root response is now HALT
            ov_halt = run_cmd([*cmd_prefix, "overflow_default_halt"], tier_env)
            require(
                ov_halt.returncode != 0 and "UNREACHABLE_OVERFLOW_DEFAULT" not in ov_halt.stdout,
                f"{tier_name}:overflow_default_halt did not halt!\nstdout={ov_halt.stdout}\nstderr={ov_halt.stderr}",
            )

            # Under sigignore, integer arithmetic commits deterministic 2's-complement wrap
            ov_wrap = run_cmd([*cmd_prefix, "overflow_sigignore_wrap"], tier_env)
            require(
                ov_wrap.returncode == 0 and "OVERFLOW_WRAP_OK" in ov_wrap.stdout,
                f"{tier_name}:overflow_sigignore_wrap failed!\nstdout={ov_wrap.stdout}\nstderr={ov_wrap.stderr}",
            )

            # LINKPARENT remains permitted in BREAKPOINT (BPON) handlers and ordinary helper calls
            bpon_ok = run_cmd([*cmd_prefix, "linkparent_bpon_ok"], tier_env)
            require(
                bpon_ok.returncode == 0 and "BPON_LINKPARENT_OK" in bpon_ok.stdout,
                f"{tier_name}:linkparent_bpon_ok failed!\nstdout={bpon_ok.stdout}\nstderr={bpon_ok.stderr}",
            )

            helper_ok = run_cmd([*cmd_prefix, "linkparent_helper_ok"], tier_env)
            require(
                helper_ok.returncode == 0 and "HELPER_LINKPARENT_OK" in helper_ok.stdout,
                f"{tier_name}:linkparent_helper_ok failed!\nstdout={helper_ok.stdout}\nstderr={helper_ok.stderr}",
            )

    print(f"RXVM_SAFETY_PANICS_PASS|vm={vm.name}|tiers={len(runners)}|cases={len(PANIC_CASES)}")


if __name__ == "__main__":
    main()
