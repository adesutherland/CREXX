#!/usr/bin/env python3
"""
Strategic RXVM Decimal & Numeric Context Regression Pack (GDA / IEEE-754 / Kahan / ANSI-X3.274).

Verifies exact known results (independently derived from Mike Cowlishaw's General Decimal
Arithmetic specification, IEEE 754-2008/2019, Kahan's Paranoia guard/cancellation identities,
Knuth TAOCP Vol. 2 Sec. 4.3.1 Base-10^18 Algorithm D boundaries, and ANSI X3.274 REXX numeric
inheritance) identically across:
  1. Pure interpreter (--no-jit)
  2. Live automatic LLVM ORC JIT (--jit, CREXX_RXVM_JIT_HOT_THRESHOLD=1)
  3. Standalone rxforge zero-LLVM native executable (zero runtime JIT batches)
  4. External ABI-3 plugin fallback (--p rxvm_db_decimal) on a forged
     rxforge executable, proving rt->is_builtin_mc == 0 routes inline fast-decimal diamonds
     cleanly to the dynamic plugin.
"""

import os
from pathlib import Path
import subprocess
import sys
import tempfile


DECIMAL_REGRESSION_RXAS = """\
.globals=0

main() .locals=8
    numsci 18, 1, 1
    call r1, sec1_inline_fast_alu()
    say r1
    call r2, sec2_inline_cmp_and_fuzz()
    say r2
    call r3, sec3_context_override_vs_inherit()
    say r3
    call r4, sec4_gda_ieee_kahan_wide()
    say r4
    call r5, sec5_deopt_signals()
    say r5
    ret 0

/* ---------------------------------------------------------------------------
 * Section 1: Inline 62-bit Tier-1 fast-decimal ALU, literals, DCOPY, ITOD/DTOI,
 *            mixed-exponent scaling, signed-zero GDA rules, and alias safety.
 * --------------------------------------------------------------------------- */
sec1_inline_fast_alu() .locals=16
    numsci 18, 1, 1
    load r1, 1
    load r15, ""
s1_loop:
    bgt s1_done, r1, 16

    /* Mixed-exponent inline DADD / DSUB + literal forms */
    load r2, 12345.67d
    dadd r3, r2, 0.125d
    dsub r4, r3, 0.005d
    /* Unary negation via 0 - x and signed-zero GDA rules */
    dsub r5, 0d, r4
    load r6, -0.0d
    dadd r7, r6, -0.0d
    /* Self-aliasing dadd r, r, r and dsub r, r, r */
    load r8, 42.375d
    dadd r8, r8, r8
    load r9, 99.95d
    dsub r9, r9, r9

    /* Inline DMULT exact 18-digit vs 9-digit rounding spillover to slow_bb */
    load r10, 999999999d
    dmult r11, r10, 999999999d
    dcopy r12, r11

    /* Inline ITOD (<=18 digits), Tier-2 ITOD (19 digits, INT64_MAX, INT64_MIN), and DTOI */
    load r13, -987654321012345678
    itod r13, r13
    dsub r13, 0d, r13
    dtoi r13, r13

    load r14, 1000000000000000000
    itod r14, r14
    dtoi r14, r14

    inc r1
    br s1_loop
s1_done:
    /* Also check INT64_MIN -> ITOD -> DTOI roundtrip and 9-digit DMULT spillover */
    load r2, -9223372036854775808
    itod r2, r2
    dtoi r2, r2
    itos r2, r2

    setnumdgts 9
    load r10, 999999999d
    dmult r6, r10, 999999999d
    dtos r6, r6
    setnumdgts 18

    dtos r4, r4
    dtos r5, r5
    dtos r7, r7
    dtos r8, r8
    dtos r9, r9
    dtos r12, r12
    itos r13, r13
    itos r14, r14

    concat r15, "S1|", r4
    concat r15, r15, "|"
    append r15, r5
    concat r15, r15, "|"
    append r15, r7
    concat r15, r15, "|"
    append r15, r8
    concat r15, r15, "|"
    append r15, r9
    concat r15, r15, "|"
    append r15, r12
    concat r15, r15, "|"
    append r15, r6
    concat r15, r15, "|"
    append r15, r13
    concat r15, r15, "|"
    append r15, r14
    concat r15, r15, "|"
    append r15, r2
    ret r15

/* ---------------------------------------------------------------------------
 * Section 2: Inline 62-bit comparisons (same-exp, quantum trailing zeros,
 *            adjusted-exponent, negative order, REG_LIT, LIT_REG, D*BR)
 *            and dynamic NUMERIC FUZZ > 0 fallback.
 * --------------------------------------------------------------------------- */
sec2_inline_cmp_and_fuzz() .locals=14
    numsci 9, 1, 1
    load r1, 1
    load r2, 0
s2_loop:
    bgt s2_done, r1, 20

    /* Quantum trailing-zero equality: 12.5 == 12.500 and -0.00 == 0.0 */
    load r3, 12.5d
    load r4, 12.500d
    deq r5, r3, r4
    iadd r2, r2, r5

    load r3, -0.00d
    deq r5, r3, 0.0d
    imult r5, r5, 2
    iadd r2, r2, r5

    /* Mixed adjusted-exponent & negative ordering */
    load r3, 12.34d
    dlt r5, r3, 1000d
    imult r5, r5, 4
    iadd r2, r2, r5

    load r3, -12.35d
    load r4, -12.34d
    dlt r5, r3, r4
    imult r5, r5, 8
    iadd r2, r2, r5

    /* LHS-literal comparisons: 12.50 <= 12.5 and 10.0 > 12.5 (false) */
    load r3, 12.5d
    dlte r5, 12.50d, r3
    imult r5, r5, 16
    iadd r2, r2, r5

    dgt r5, 10.0d, r3
    imult r5, r5, 32
    iadd r2, r2, r5

    /* Fused DGTBR / DLTBR / DEQBR */
    load r3, 12.500d
    load r4, 12.5d
    deqbr s2_b1_ok, r3, r4
    br s2_b1_end
s2_b1_ok:
    iadd r2, r2, 64
s2_b1_end:
    load r3, -0.001d
    load r4, 0.0d
    dltbr s2_b2_ok, r3, r4
    br s2_b2_end
s2_b2_ok:
    iadd r2, r2, 128
s2_b2_end:

    inc r1
    br s2_loop
s2_done:
    /* Dynamic NUMERIC FUZZ 1 vs FUZZ 0 at DIGITS 9 */
    load r6, 1.00000000d
    load r7, 1.00000001d
    deq r8, r6, r7
    setnumfuz 1
    deq r9, r6, r7
    setnumfuz 0
    deq r10, r6, r7

    itos r2, r2
    itos r8, r8
    itos r9, r9
    itos r10, r10
    concat r11, "S2|", r2
    concat r11, r11, "|f0="
    append r11, r8
    concat r11, r11, "|f1="
    append r11, r9
    concat r11, r11, "|f0b="
    append r11, r10
    ret r11

/* ---------------------------------------------------------------------------
 * Section 3: Step 1 overrides_num_ctx elision vs. ANSI X3.274 dynamic NUMERIC
 *            inheritance & caller restoration across nested AOT-to-AOT calls + ITOS flush.
 * --------------------------------------------------------------------------- */
callee_override_18() .locals=5
    checkinit a1
    numsci 18, 1, 1
    load r1, 1d
    ddiv r2, r1, 3d
    /* At DIGITS 18 COMMON (HALF_EVEN), 100000000000000002 + 0.5 -> 100000000000000002 */
    load r3, 100000000000000002d
    dadd r3, r3, 0.5d
    load r4, 100000000000000000d
    dsub r3, r3, r4
    dadd r0, r3, r2
    dtos r0, r0
    ret r0

callee_inherit_leaf() .locals=3
    /* No numsci: inherits caller's dynamic NUMERIC DIGITS 34! */
    load r1, 1d
    ddiv r2, r1, 3d
    ret r2

callee_inherit_mutate() .locals=5
    /* No numsci: inherits DIGITS 9, CLASSIC (HALF_UP) from sec3, then mutates to 34 COMMON! */
    load r1, 100000002d
    dadd r2, r1, 0.5d
    dsub r2, r2, 100000000d
    setnumdgts 34
    setnumstd 1
    call r4, callee_inherit_leaf()
    dadd r0, r2, r4
    dtos r0, r0
    ret r0

callee_inherit_verify_dec() .locals=4
    /* No numsci: must still observe sec3's restored DIGITS 9, CLASSIC (HALF_UP)! */
    load r1, 100000002d
    dadd r2, r1, 0.5d
    dsub r2, r2, 100000000d
    load r1, 1d
    ddiv r3, r1, 3d
    dadd r0, r2, r3
    dtos r0, r0
    ret r0

callee_inherit_verify_itos() .locals=2
    /* No numsci: must flush inherited DIGITS 9 before OP_ITOS so 10-digit int uses exponential form! */
    load r1, 1234567890
    itos r1, r1
    ret r1

sec3_context_override_vs_inherit() .locals=9
    numsci 9, 1, 2
    load r1, 1
    load r2, "ok"
s3_loop:
    bgt s3_done, r1, 16
    call1 r3, callee_override_18(), r2
    call r4, callee_inherit_mutate()
    call r5, callee_inherit_verify_dec()
    call r7, callee_inherit_verify_itos()
    inc r1
    br s3_loop
s3_done:
    concat r6, "S3|", r3
    concat r6, r6, "|"
    append r6, r4
    concat r6, r6, "|"
    append r6, r5
    concat r6, r6, "/"
    append r6, r7
    ret r6

/* ---------------------------------------------------------------------------
 * Section 4: Published GDA / IEEE-754 / Kahan / Knuth-D / ANSI-X3.274 vectors
 *            across 9, 18, 19, 34, and 54 digits in live VM / JIT / AOT.
 * --------------------------------------------------------------------------- */
sec4_gda_ieee_kahan_wide() .locals=14
    load r1, 1
s4_loop:
    bgt s4_done, r1, 12

    /* 1. COMMON (HALF_EVEN) vs CLASSIC (HALF_UP) negative midpoint tie-break at DIGITS 9 */
    numsci 9, 1, 1
    load r2, -100000002d
    dsub r3, r2, 0.5d
    load r2, -100000003d
    dsub r4, r2, 0.5d

    numsci 9, 1, 2
    load r2, -100000002d
    dsub r5, r2, 0.5d

    /* 2. 19-digit (Tier-1 -> Tier-2 seam) all-9s rollover & Kahan (1 + 10^-33) - 1 at DIGITS 34 */
    numsci 19, 1, 1
    load r2, "9999999999999999999"
    stod r2, r2
    dadd r6, r2, 0.5d

    numsci 34, 1, 1
    load r2, 1d
    load r7, "1e-33"
    stod r7, r7
    dadd r8, r2, r7
    dsub r8, r8, r2

    /* 3. Knuth D Step-D6 54-digit rare add-back trigger in VM/JIT/AOT */
    numsci 54, 1, 1
    load r2, "499999999999999999500000000000000001999999999999999997"
    stod r2, r2
    load r7, "500000000000000000000000000000000001999999999999999999"
    stod r7, r7
    ddiv r9, r2, r7

    /* 4. DIDIV, DMOD, DPOW, DEXTR, and NUMENG uppercase */
    numsci 18, 1, 1
    load r2, 17.5d
    didiv r10, r2, 3.2d
    dsub r2, 0d, r2
    dmod r11, r2, 3.2d
    load r2, 9d
    dpow r12, r2, 0.5d

    numeng 9, 2, 2
    load r13, "12345678e+10"
    stod r13, r13

    inc r1
    br s4_loop
s4_done:
    numsci 9, 1, 1
    dtos r3, r3
    dtos r4, r4
    dtos r5, r5
    numsci 19, 1, 1
    dtos r6, r6
    numsci 34, 1, 1
    dtos r8, r8
    numsci 54, 1, 1
    dtos r9, r9
    numsci 18, 1, 1
    dtos r10, r10
    dtos r11, r11
    dtos r12, r12
    numeng 9, 2, 2
    dtos r13, r13

    concat r0, "S4|", r3
    concat r0, r0, "|"
    append r0, r4
    concat r0, r0, "|"
    append r0, r5
    concat r0, r0, "|"
    append r0, r6
    concat r0, r0, "|"
    append r0, r8
    concat r0, r0, "|"
    append r0, r9
    concat r0, r0, "|"
    append r0, r10
    concat r0, r0, "|"
    append r0, r11
    concat r0, r0, "|"
    append r0, r12
    concat r0, r0, "|"
    append r0, r13
    ret r0

/* ---------------------------------------------------------------------------
 * Section 5: Catchable decimal signals across hot JIT/AOT deoptimization.
 *            Inner kernels have no entry sigbr so rxforge compiles them
 *            into native code and tests genuine AOT/JIT signal deopt + unwind.
 * --------------------------------------------------------------------------- */
hot_div_zero_kernel() .locals=5
    numsci 18, 1, 1
    load r1, 1
dz_loop:
    bgt dz_done, r1, 16
    load r3, 2d
    bne dz_ok, r1, 15
    load r3, 0d
dz_ok:
    ddiv r4, 12d, r3
    dadd a1, a1, r4
    inc r1
    br dz_loop
dz_done:
    ret 0

catch_div_zero() .locals=4
    numsci 18, 1, 1
    sigbr dz_caught, "DIVISION_BY_ZERO"
    load r2, 0d
    call1 r3, hot_div_zero_kernel(), r2
    ret "FAIL_DZ"
dz_caught:
    sighalt "DIVISION_BY_ZERO"
    dtos r2, r2
    ret r2

hot_bad_dtoi_kernel() .locals=5
    numsci 18, 1, 1
    load r1, 1
di_loop:
    bgt di_done, r1, 16
    load r3, 5d
    bne di_ok, r1, 15
    load r3, 5.25d
di_ok:
    dtoi r3, r3
    iadd a1, a1, r3
    inc r1
    br di_loop
di_done:
    ret 0

catch_bad_dtoi() .locals=4
    numsci 18, 1, 1
    sigbr di_caught, "CONVERSION_ERROR"
    load r2, 0
    call1 r3, hot_bad_dtoi_kernel(), r2
    ret "FAIL_DTOI"
di_caught:
    sighalt "CONVERSION_ERROR"
    itos r2, r2
    ret r2

hot_classic_frac_pow_kernel() .locals=5
    numsci 9, 1, 2
    load r1, 1
fp_loop:
    bgt fp_done, r1, 16
    load r3, 2d
    bne fp_ok, r1, 15
    load r3, 0.5d
fp_ok:
    dpow r4, 4d, r3
    dadd a1, a1, r4
    inc r1
    br fp_loop
fp_done:
    ret 0

catch_classic_frac_pow() .locals=4
    numsci 9, 1, 2
    sigbr fp_caught, "CONVERSION_ERROR"
    load r2, 0d
    call1 r3, hot_classic_frac_pow_kernel(), r2
    ret "FAIL_POW"
fp_caught:
    sighalt "CONVERSION_ERROR"
    dtos r2, r2
    ret r2

sec5_deopt_signals() .locals=5
    call r1, catch_div_zero()
    call r2, catch_bad_dtoi()
    call r3, catch_classic_frac_pow()
    concat r4, "S5|dz=", r1
    concat r4, r4, "|dtoi="
    append r4, r2
    concat r4, r4, "|cpow="
    append r4, r3
    ret r4
"""

# Independently derived expected output lines (never captured from VM output):
# - S1:
#   12345.67 + 0.125 - 0.005 = 12345.79; 0 - 12345.79 = -12345.79;
#   (-0.0) + (-0.0) -> "-0" (IEEE-754 / GDA signed negative zero under COMMON);
#   42.375 + 42.375 = 84.75; 99.95 - 99.95 = 0; 999999999^2 = 999999998000000001 (p=18)
#   and 9.99999998e+17 (p=9); -(-987654321012345678) = 987654321012345678;
#   10^18 roundtrip = 1000000000000000000; INT64_MIN roundtrip = -9223372036854775808.
# - S2:
#   Per iteration: 1 + 2 + 4 + 8 + 16 + 0 + 64 + 128 = 223; 20 * 223 = 4460.
#   FUZZ 0: 1.00000000 == 1.00000001 -> 0; FUZZ 1 -> 1; FUZZ 0 -> 0.
# - S3:
#   override_18: ((100000000000000002 + 0.5) - 10^17) + 1/3 at DIGITS 18 HALF_EVEN = "2.33333333333333333"
#   inherit_mutate: ((100000002 + 0.5) - 10^8) at inherited DIGITS 9 HALF_UP (= 3)
#                   + callee_inherit_leaf(1/3) after setnumdgts 34 = "3.333333333333333333333333333333333"
#   inherit_verify: restored DIGITS 9 HALF_UP (= "3.33333333") + ITOS 1234567890 (= "1.234567890e+9")
# - S4:
#   HALF_EVEN(-100000002 - 0.5) = -100000002; HALF_EVEN(-100000003 - 0.5) = -100000004;
#   HALF_UP(-100000002 - 0.5) = -100000003; 19-digit 999..9 + 0.5 = 1e+19;
#   Kahan (1 + 1e-33) - 1 = 1e-33; Knuth D6 p=54 = 0.999999999999999999;
#   17.5 % 3.2 = 5; -17.5 // 3.2 = -1.5; 9 ** 0.5 = 3; NUMENG 9 UPPER 12345678e+10 = 123.45678E+15.
# - S5:
#   14 valid native iterations before fault & deopt on iteration 15:
#   dz: 14 * (12 / 2) = 84; dtoi: 14 * 5 = 70; cpow: 14 * (4 ** 2) = 224.
EXPECTED_LINES = [
    "S1|12345.79|-12345.79|-0|84.75|0|999999998000000001|9.99999998e+17|987654321012345678|1000000000000000000|-9223372036854775808",
    "S2|4460|f0=0|f1=1|f0b=0",
    "S3|2.33333333333333333|3.333333333333333333333333333333333|3.33333333/1.234567890e+9",
    "S4|-100000002|-100000004|-100000003|1e+19|1e-33|0.999999999999999999|5|-1.5|3|123.45678E+15",
    "S5|dz=84|dtoi=70|cpow=224",
]

# Standalone Tier-1 decimal kernel to prove forged rxforge executables fall back cleanly
# when launched under an external ABI-3 decimal plugin (--p rxvm_db_decimal).
DB_FALLBACK_RXAS = """\
.globals=0

main() .locals=6
    numsci 9, 1, 2
    call r1, db_kernel()
    say r1
    ret 0

db_kernel() .locals=8
    numsci 9, 1, 2
    load r1, 1
    load r2, 100.25d
db_loop:
    bgt db_done, r1, 20
    dadd r2, r2, 1.5d
    dsub r2, r2, 0.25d
    load r4, 3
    itod r4, r4
    dadd r2, r2, r4
    dsub r2, r2, 3d
    dlt r5, r2, 1000d
    brf db_bad, r5
    inc r1
    br db_loop
db_bad:
    ret "DB_BAD"
db_done:
    dtos r2, r2
    concat r0, "DB_OK|", r2
    ret r0
"""


def require(cond: bool, msg) -> None:
    if not cond:
        raise AssertionError(str(msg))


def parse_stats(stderr: str) -> dict[str, str]:
    for line in stderr.splitlines():
        if line.startswith("[rxvm_jit_auto] "):
            out: dict[str, str] = {}
            for tok in line[len("[rxvm_jit_auto] "):].split():
                if "=" in tok:
                    k, v = tok.split("=", 1)
                    out[k] = v
            return out
    return {}


def run_cmd(cmd, env, cwd=None):
    return subprocess.run(
        [str(c) for c in cmd],
        env=env,
        cwd=str(cwd) if cwd else None,
        capture_output=True,
        text=True,
    )


def assemble(rxas: Path, out_stem: Path, source_text: str, env: dict[str, str]) -> Path:
    src = out_stem.with_suffix(".rxas")
    src.write_text(source_text, encoding="utf-8")
    res = run_cmd([rxas, "-n", "-o", str(out_stem), str(src)], env)
    require(res.returncode == 0, f"rxas failed:\n{res.stdout}\n{res.stderr}")
    rxbin = out_stem.with_suffix(".rxbin")
    require(rxbin.is_file(), f"missing {rxbin}")
    return rxbin


def main() -> None:
    rxas, vm, backend = (Path(p).resolve() for p in sys.argv[1:4])
    db_plugin_dir = Path(sys.argv[4]).resolve() if len(sys.argv) > 4 else None
    exe_suf = ".exe" if os.name == "nt" else ""
    rxforge = (
        Path(sys.argv[5]).resolve()
        if len(sys.argv) > 5
        else (vm.parent / f"rxforge{exe_suf}").resolve()
    )
    require(rxas.is_file(), f"missing rxas: {rxas}")
    require(vm.is_file(), f"missing vm: {vm}")
    require(backend.is_file(), f"missing backend: {backend}")
    require(rxforge.is_file(), f"missing rxforge: {rxforge}")

    base_env = {
        k: v
        for k, v in os.environ.items()
        if not k.startswith("CREXX_RXVM_JIT") and k != "CREXX_DECIMAL_PLUGIN"
    }

    with tempfile.TemporaryDirectory(prefix="crexx-dec-regpack-") as tmp:
        work = Path(tmp)
        cache_dir = work / "jit-cache"
        cache_dir.mkdir()

        stem = work / "dec_pack"
        rxbin = assemble(rxas, stem, DECIMAL_REGRESSION_RXAS, base_env)

        # 1. Pure interpreter verification against independently derived GDA/IEEE/Kahan oracle
        interp = run_cmd([vm, "--no-jit", "--no-autoload", stem], base_env)
        require(interp.returncode == 0, f"interpreter run failed:\n{interp.stdout}\n{interp.stderr}")
        got_lines = [ln.strip() for ln in interp.stdout.strip().splitlines()]
        require(
            got_lines == EXPECTED_LINES,
            f"interpreter output diverged from independent GDA oracle:\n"
            f"expected={EXPECTED_LINES}\nactual  ={got_lines}",
        )

        # 2. Live automatic --jit execution (threshold=1 so all hot loops & inline diamonds compile)
        jit_env = dict(
            base_env,
            CREXX_RXVM_JIT_HOT_THRESHOLD="1",
            CREXX_RXVM_JIT_CACHE=str(cache_dir),
            CREXX_RXVM_JIT_AUTO_STATS="1",
        )
        jit_run = run_cmd([vm, "--jit", "--no-autoload", stem], jit_env)
        require(
            jit_run.returncode == 0 and jit_run.stdout == interp.stdout,
            f"--jit output diverged from independent oracle:\nstdout={jit_run.stdout}\nstderr={jit_run.stderr}",
        )
        jit_stats = parse_stats(jit_run.stderr)
        require(int(jit_stats.get("procs", "0")) >= 7, f"expected >=7 JIT procs:\n{jit_run.stderr}")
        require(int(jit_stats.get("root_calls", "0")) > 0, f"expected native root_calls:\n{jit_run.stderr}")

        # 3. Standalone zero-LLVM rxforge executable (0 runtime JIT batches)
        aot_env = dict(base_env, CREXX_RXVM_JIT_AUTO_STATS="1")
        dec_exe = work / f"dec_pack_forged{exe_suf}"
        aot_build = run_cmd([rxforge, "-o", dec_exe, rxbin], aot_env)
        require(aot_build.returncode == 0 and dec_exe.is_file(), f"rxforge failed:\n{aot_build.stderr}")

        aot_run = run_cmd([dec_exe], aot_env)
        require(
            aot_run.returncode == 0 and aot_run.stdout == interp.stdout,
            f"rxforge executable output diverged from independent oracle:\nstdout={aot_run.stdout}\nstderr={aot_run.stderr}",
        )
        aot_stats = parse_stats(aot_run.stderr)
        require(int(aot_stats.get("aot_procs", "0")) >= 11, f"expected >=11 AOT procs:\n{aot_run.stderr}")
        require(int(aot_stats.get("deopts", "0")) == 3, f"expected 3 AOT signal deopts:\n{aot_run.stderr}")
        require(int(aot_stats.get("batches", "99")) == 0, f"expected 0 runtime batches:\n{aot_run.stderr}")

        # 4. External db_decimal plugin fallback (--p rxvm_db_decimal) on a forged executable
        eff_plugin_dir = db_plugin_dir if (db_plugin_dir and db_plugin_dir.is_dir()) else vm.parent
        db_candidates = list(eff_plugin_dir.glob("*rxvm_db_decimal*"))
        require(len(db_candidates) > 0, f"expected rxvm_db_decimal dynamic plugin in {eff_plugin_dir}")
        db_stem = work / "db_fallback"
        db_rxbin = assemble(rxas, db_stem, DB_FALLBACK_RXAS, base_env)
        db_exe = work / f"db_fallback_forged{exe_suf}"
        db_aot = run_cmd([rxforge, "-o", db_exe, db_rxbin], base_env)
        require(db_aot.returncode == 0 and db_exe.is_file(), f"db_fallback rxforge failed:\n{db_aot.stderr}")

        # 100.25 + 20 * (1.5 - 0.25) = 100.25 + 25.00 = 125.25
        db_run = run_cmd([db_exe, "--l", eff_plugin_dir, "--p", "rxvm_db_decimal"], aot_env, cwd=eff_plugin_dir)
        require(
            db_run.returncode == 0 and db_run.stdout.strip() == "DB_OK|125.25",
            f"forged executable under external --p rxvm_db_decimal failed:\nstdout={db_run.stdout}\nstderr={db_run.stderr}",
        )
        db_stats = parse_stats(db_run.stderr)
        require(int(db_stats.get("aot_procs", "0")) >= 1, f"expected AOT execution under db_decimal:\n{db_run.stderr}")

        # 5. Full 5-section GDA/IEEE/Kahan decimal regression pack under S/370 Packed BCD
        #    (rxvm_bcd370_decimal) and IEEE 754-2008 DFP (rxvm_dfp128_decimal) across
        #    both pure interpreter and standalone rxforge AOT execution!
        for plugin_name in ("rxvm_bcd370_decimal", "rxvm_dfp128_decimal"):
            candidates = list(eff_plugin_dir.glob(f"*{plugin_name}*"))
            require(len(candidates) > 0, f"expected {plugin_name} dynamic plugin in {eff_plugin_dir}")

            p_interp = run_cmd([vm, "--no-jit", "--no-autoload", "-p", plugin_name, stem], base_env, cwd=eff_plugin_dir)
            require(
                p_interp.returncode == 0,
                f"{plugin_name} interpreter run failed:\n{p_interp.stdout}\n{p_interp.stderr}",
            )
            p_lines = [ln.strip() for ln in p_interp.stdout.strip().splitlines()]
            require(
                p_lines == EXPECTED_LINES,
                f"{plugin_name} interpreter output diverged from independent GDA oracle:\n"
                f"expected={EXPECTED_LINES}\nactual  ={p_lines}",
            )

            p_aot = run_cmd([dec_exe, "--l", eff_plugin_dir, "--p", plugin_name], aot_env, cwd=eff_plugin_dir)
            require(
                p_aot.returncode == 0 and p_aot.stdout == interp.stdout,
                f"{plugin_name} rxforge AOT output diverged from independent oracle:\n"
                f"stdout={p_aot.stdout}\nstderr={p_aot.stderr}",
            )
            p_stats = parse_stats(p_aot.stderr)
            require(
                int(p_stats.get("aot_procs", "0")) >= 11,
                f"{plugin_name} expected >=11 AOT procs:\n{p_aot.stderr}",
            )
            require(
                int(p_stats.get("deopts", "0")) == 3,
                f"{plugin_name} expected 3 AOT signal deopts:\n{p_aot.stderr}",
            )
            require(
                int(p_stats.get("batches", "99")) == 0,
                f"{plugin_name} expected 0 runtime batches:\n{p_aot.stderr}",
            )

    print(f"RXVM_DECIMAL_REGRESSION_PACK_PASS|vm={vm.name}")


if __name__ == "__main__":
    main()
