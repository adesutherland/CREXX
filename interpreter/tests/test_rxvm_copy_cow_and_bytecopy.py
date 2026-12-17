#!/usr/bin/env python3
"""
3-Tier Execution (Interpreter / Live --jit / rxforge AOT) & rxas Guarded
Byte-Copy Widening Regression Suite for Workstream 3 (VM-COPY-01a / VM-COPY-01b).

Covers:
  1. Intra-worker COW (>32B) string, binary, object-attribute (ATTRGETS/ATTRSETS),
     and native stem copying + detach-on-mutate isolation across pure interpreter,
     live --jit (HOT_THRESHOLD=1), and standalone rxforge AOT — specifically
     exercising inline native AUTO_OP_BSET, AUTO_OP_PSETI, AUTO_OP_PSETF, and
     AUTO_OP_BSETF cold COW-detach diamonds on shared binary buffers.
  2. Scalar byte-copy loops on the Rexx assembler and an independent executable
     wide-loop target for all three address forms. Exercise the retained link
     and cross-frame controls, register bounds, every byte value, facets and
     live-outs across all tiers. Automatic widening is an open quality goal
     under MB-STEP4B.14.
"""

import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile


# Independently handwritten target shape for guarded byte-copy widening:
# - No frame growth (zero synthetic scratch registers added)
# - Pre-header guard checks (`bne`/`blt`/`blen`/`isub`) branching to scalar header
# - First-byte scalar step (`bgetu8` + `bsetu8` + `inc`) followed by 8-byte wide
#   loop (`isub`, `blt ..., 9`, `bgeti64`, `bseti64`, `iadd ..., 8`, `br`)
# - Retained scalar tail loop (`igt`+`brt` when condition temp is live-out, or
#   fused `bgt` when condition temp is dead after the loop, followed by `bgetu8`,
#   `bsetu8`, `bctp`) handling sizes < 256, unaligned/short ranges, and final
#   1..8 tail bytes + live-outs.
HANDWRITTEN_WIDENED_UNFUSED_TAIL = (
    "bresize",
    "bne",
    "blt",
    "blen",
    "bgetu8",
    "bsetu8",
    "inc",
    "bgeti64",
    "bseti64",
    "igt",
    "brt",
    "bgetu8",
    "bsetu8",
    "bctp",
)
HANDWRITTEN_WIDENED_FUSED_TAIL = (
    "bresize",
    "bne",
    "blt",
    "blen",
    "bgetu8",
    "bsetu8",
    "inc",
    "bgeti64",
    "bseti64",
    "bgt",
    "bgetu8",
    "bsetu8",
    "bctp",
)


def build_cow_jit_aot_rxas() -> str:
    # 96-byte binary literal (all > 64B single-cache-line cutoff so COW activates)
    orig_bin = bytes((i * 37 + 11) % 256 for i in range(96))
    overlay = bytes([0xDE, 0xAD, 0xBE, 0xEF, 0xCA, 0xFE, 0xBA, 0xBE])
    long_str = "AlphaBetaGammaDelta_0123456789_COW_Shared_String_Payload_XYZ_CacheLine+"
    num_str = "000000000000000000000000000000000000000000000000000000000000000000012345"

    return f"""\
.globals=0

main() .locals=10
    numsci 18, 1, 1
    call r1, test_hot_binary_cow_jit()
    say r1
    call r2, test_hot_string_attr_stem_cow()
    say r2
    ret 0

/* Hot JIT/AOT kernel: no helper ops inside hot_bin_mutator so rxvm_jit_orc
 * compiles AUTO_OP_BSET (u8/i32/i64), AUTO_OP_PSETI, AUTO_OP_PSETF, and
 * AUTO_OP_BSETF directly to inline native machine code with COW detach diamonds! */
hot_bin_mutator() .locals=10
    load r1, 1
hbm_loop:
    bgt hbm_done, r1, 8
    /* Mutate a1..a4 in place via inline JIT/AOT binary writers while a1..a4
     * initially share backing with caller's r2 original via COW! */
    load r2, 0
    load r3, 255
    bsetu8 a1, r2, r3
    load r2, 8
    load r3, -123456789
    bseti32 a1, r2, r3
    load r2, 16
    load r3, 1234567890123456
    bseti64 a1, r2, r3

    load r2, 1
    load r3, -987654321098765
    pseti a2, r2, r3

    load r2, 2
    load r4, 6.25
    psetf a3, r2, r4

    load r2, 24
    load r4, -13.5
    bsetf64 a4, r2, r4

    inc r1
    br hbm_loop
hbm_done:
    bgetu8 r5, a1, r2
    load r2, 0
    bgetu8 r6, a1, r2
    ret r6

test_hot_binary_cow_jit() .locals=16
    load r2, 0x{orig_bin.hex()}
    load r1, 1
thb_outer:
    bgt thb_after_hot, r1, 6
    /* Create 4 COW-shared copies of r2 (64 bytes > 32B COW cutoff) */
    copy r3, r2
    bcopy r4, r2
    copy r5, r2
    bcopy r6, r2
    call4 r7, hot_bin_mutator(), r3, r4, r5, r6

    /* Verify r2 is 100% uncorrupted bit-for-bit! */
    bineq r0, r2, 0x{orig_bin.hex()}
    brf thb_fail_orig, r0

    /* Verify mutated copies detached and hold their distinct written values */
    ieq r0, r7, 255
    brf thb_fail_mut, r0
    load r8, 16
    bgeti64 r9, r3, r8
    ieq r0, r9, 1234567890123456
    brf thb_fail_mut, r0
    load r8, 1
    pgeti r9, r4, r8
    ieq r0, r9, -987654321098765
    brf thb_fail_mut, r0
    load r8, 2
    pgetf r10, r5, r8
    feq r0, r10, 6.25
    brf thb_fail_mut, r0
    load r8, 24
    bgetf64 r10, r6, r8
    feq r0, r10, -13.5
    brf thb_fail_mut, r0

    inc r1
    br thb_outer

thb_after_hot:
    /* Also test helper-backed binary mutators: bupdate, bmove, bmemmove, setbyte, bslice */
    load r11, 0x{overlay.hex()}
    copy r3, r2
    load r8, 4
    bupdate r3, r8, r11
    bineq r0, r2, 0x{orig_bin.hex()}
    brf thb_fail_orig, r0

    bcopy r4, r2
    load r8, 8
    icopy r4, r8
    load r8, 0
    icopy r11, r8
    load r9, 8
    bmove r4, r11, r9
    bineq r0, r2, 0x{orig_bin.hex()}
    brf thb_fail_orig, r0

    copy r5, r2
    load r8, 0
    icopy r5, r8
    load r8, 16
    load r9, 12
    bmemmove r5, r8, r9
    bineq r0, r2, 0x{orig_bin.hex()}
    brf thb_fail_orig, r0

    bcopy r6, r2
    load r8, 3
    load r9, 254
    setbyte r6, r8, r9
    bineq r0, r2, 0x{orig_bin.hex()}
    brf thb_fail_orig, r0

    /* In-place bslice on a COW-shared copy */
    copy r6, r2
    load r8, 4
    load r9, 16
    bslice r6, r6, r8, r9
    blen r12, r6
    ieq r0, r12, 16
    brf thb_fail_mut, r0
    bineq r0, r2, 0x{orig_bin.hex()}
    brf thb_fail_orig, r0

    ret "COW_BINARY_OK"
thb_fail_orig:
    ret "COW_BINARY_FAIL_ORIG_CORRUPTED"
thb_fail_mut:
    ret "COW_BINARY_FAIL_MUTATION"

test_hot_string_attr_stem_cow() .locals=16
    load r2, "{long_str}"
    load r1, 1
ths_loop:
    bgt ths_stem, r1, 6
    /* Copy via copy, scopy, attrsets/attrgets */
    copy r3, r2
    scopy r4, r2
    setattrs r5, 2
    attrsets r5, 1, r2
    attrgets r6, 1, r5

    /* Mutate r3 via append, r4 via strupper, r6 via strlower, r7 via in-place substring */
    load r8, "_TAIL"
    append r3, r8
    strupper r4, r4
    strlower r6, r6
    copy r7, r2
    load r9, 5
    load r10, 12
    substring r7, r7, r9, r10

    /* Original r2 and attribute 1 of r5 must remain completely unchanged! */
    seq r0, r2, "{long_str}"
    brf ths_fail_str, r0
    attrgets r11, 1, r5
    seq r0, r11, "{long_str}"
    brf ths_fail_str, r0
    seq r0, r7, "BetaGammaDel"
    brf ths_fail_str, r0

    /* stoi null-termination on COW string must not corrupt original */
    load r12, "{num_str}"
    copy r13, r12
    stoi r13
    ieq r0, r13, 12345
    brf ths_fail_str, r0
    seq r0, r12, "{num_str}"
    brf ths_fail_str, r0

    inc r1
    br ths_loop

ths_stem:
    /* Native stem COW copy + independent mutation & reset */
    steminit r3
    load r4, "long_cow_stem_key_0123456789_abcdefghijklmnopqrstuvwxyz_cacheline_64+"
    load r5, "long_cow_stem_val_0123456789_abcdefghijklmnopqrstuvwxyz_cacheline_64+"
    stemset r3, r4, r5
    copy r6, r3
    load r7, "mutated_cow_stem_val_9876543210_zyxwvutsrqponmlkjihgfedcba_cache_64+"
    stemset r6, r4, r7
    stemget r8, r3, r4
    seq r0, r8, "long_cow_stem_val_0123456789_abcdefghijklmnopqrstuvwxyz_cacheline_64+"
    brf ths_fail_stem, r0
    stemget r9, r6, r4
    seq r0, r9, "mutated_cow_stem_val_9876543210_zyxwvutsrqponmlkjihgfedcba_cache_64+"
    brf ths_fail_stem, r0
    load r10, "reset_default_0123456789_abcdefghijklmnopqrstuvwxyz_cacheline_64_plus"
    stemreset r6, r10
    stemget r8, r3, r4
    seq r0, r8, "long_cow_stem_val_0123456789_abcdefghijklmnopqrstuvwxyz_cacheline_64+"
    brf ths_fail_stem, r0

    ret "COW_STRING_ATTR_STEM_OK"
ths_fail_str:
    ret "COW_STRING_FAIL"
ths_fail_stem:
    ret "COW_STEM_FAIL"
"""


def bytecopy_kernel_offset(name: str, linked: bool = False) -> str:
    # Form A (base + offset + idx) migrated to RXAS 1.0 (copy + attrgeti/attrset*).
    link = "    link r14, r10\n" if linked else ""
    return f"""\
{name}() .locals=19
    copy r10, a1
    icopy r3, a2
    icopy r16, a3
    load r14, "destination"
    load r1, 873
    icopy r14, r1
    load r1, 9.5
    fcopy r14, r1
    load r4, -44
    load r17, -55
{link}    setattrs r14, 7
    bresize r14, r3
    blen r9, r14
    load r6, 0
    isub r15, r3, 1
{name}_loop:
    igt r12, r6, r15
    brt {name}_end, r12
    iadd r4, r16, 3
    iadd r4, r4, r6
    bgetu8 r17, r10, r4
    bsetu8 r14, r6, r17
    bctp {name}_loop, r6
{name}_end:
    attrgeti r1, 1, r10
    attrseti r14, 1, r6
    attrseti r14, 2, r12
    attrseti r14, 3, r4
    attrseti r14, 4, r17
    attrseti r14, 5, r10
    attrsetf r14, 6, r10
    attrsets r14, 6, r10
    attrseti r14, 7, r1
    ret r14
"""


def bytecopy_extra_kernels() -> str:
    # Form B (base + idx, direct AREG inputs, no blen) and Form C (direct idx)
    return """\
copy_base_only() .locals=9
    null r1
    bresize r1, a2
    load r4, 0
    isub r5, a2, 1
copy_base_only_loop:
    igt r6, r4, r5
    brt copy_base_only_end, r6
    iadd r7, a3, r4
    bgetu8 r8, a1, r7
    bsetu8 r1, r4, r8
    bctp copy_base_only_loop, r4
copy_base_only_end:
    ret r1

copy_direct_idx() .locals=7
    null r1
    bresize r1, a2
    load r3, 0
    isub r4, a2, 1
copy_direct_idx_loop:
    igt r5, r3, r4
    brt copy_direct_idx_end, r5
    bgetu8 r6, a1, r3
    bsetu8 r1, r3, r6
    bctp copy_direct_idx_loop, r3
copy_direct_idx_end:
    ret r1
"""


def build_bytecopy_fixture(cross_frame_forward: bool = False) -> str:
    # All 256 byte values, including sign bit 0x80..0xFF in every byte lane.
    source = bytes((i * 73 + 131) % 256 for i in range(280))
    lines = [".globals=1", ""]
    if cross_frame_forward:
        # Forward cross-frame branch into copy_sparrow_loop BEFORE copy_sparrow:
        # The loop may be entered without its preheader. Retain scalar code.
        lines.extend([
            "foreign_entry() .locals=3",
            "    br copy_sparrow_loop",
            "",
        ])
    lines.append("main() .locals=16")

    def emit(*instructions: str) -> None:
        lines.extend("    " + ins for ins in instructions)

    def equal(op: str, args: str, failure: str) -> None:
        emit(f"{op} r0, {args}", f"brf {failure}, r0")

    emit(
        'load r5, "source"',
        "load r6, -437",
        "load r7, -4.75",
        'sigcall bounds_response(), "OUT_OF_RANGE"',
    )
    # Explicit checked-boundary negative control
    emit(
        "load g0, 0",
        f"load r10, 0x{source[:270].hex()}",
        "load r11, 269",
        "load r12, 5",
        "load r8, -55",
        "bcheckrange r10, r12, r11",
    )
    equal("ieq", "g0, 1", "signals_fail")
    equal("ieq", "r8, -55", "live_fail")

    cases = (
        [("copy_sparrow", n, source, False) for n in (0, 1, 8, 9, 255, 256, 257, 258, 264, 265, 269)]
        + [("copy_sparrow", 265, source[:270], False), ("copy_mirror", 9, source, True)]
    )
    for proc, n, supplied, linked in cases:
        origin = 0 if linked else 5
        available = supplied[:n] if linked else supplied
        expected = available[origin : origin + n]
        assert len(expected) == n
        emit(
            "load g0, 0",
            f"load r10, 0x{supplied.hex()}",
            "scopy r10, r5",
            "icopy r10, r6",
            "fcopy r10, r7",
            "setattrs r10, 1",
            "attrseti r10, 1, 618",
            f"load r11, {n}",
            f"load r12, {origin - 3}",
            f"call3 r13, {proc}(), r10, r11, r12",
        )
        if n:
            equal("bineq", f"r13, 0x{expected.hex()}", "bytes_fail")
        else:
            emit("blen r8, r13")
            equal("ieq", "r8, 0", "bytes_fail")
        equal("ieq", "g0, 0", "signals_fail")
        equal("ieq", f"r13, {-437 if linked else 873}", "facets_fail")
        name = "source" if linked else "destination"
        equal("seq", f'r13, "{name}"', "facets_fail")
        equal("feq", f"r13, {-4.75 if linked else 9.5}", "facets_fail")
        live = (n, 1, origin + n - 1 if n else -44, expected[-1] if n else -55, -437)
        for field, val in enumerate(live, 1):
            emit(f"attrgeti r8, {field}, r13")
            equal("ieq", f"r8, {val}", "live_fail")
        emit("attrgetf r8, 6, r13")
        equal("feq", "r8, -4.75", "facets_fail")
        emit("attrgets r8, 6, r13")
        equal("seq", 'r8, "source"', "facets_fail")
        emit("attrgeti r8, 7, r13")
        equal("ieq", "r8, 618", "facets_fail")

    # Also test Form B (copy_base_only) and Form C (copy_direct_idx) at n = 0, 7, 256, 263, 264, 271
    for n in (0, 7, 256, 263, 264, 271):
        exp_b = source[5 : 5 + n]
        emit(
            f"load r10, 0x{source.hex()}",
            f"load r11, {n}",
            "load r12, 5",
            "call3 r13, copy_base_only(), r10, r11, r12",
        )
        if n:
            equal("bineq", f"r13, 0x{exp_b.hex()}", "bytes_fail")
        else:
            emit("blen r8, r13")
            equal("ieq", "r8, 0", "bytes_fail")

        exp_c = source[:n]
        emit(
            f"load r10, 0x{source.hex()}",
            f"load r11, {n}",
            "call2 r13, copy_direct_idx(), r10, r11",
        )
        if n:
            equal("bineq", f"r13, 0x{exp_c.hex()}", "bytes_fail")
        else:
            emit("blen r8, r13")
            equal("ieq", "r8, 0", "bytes_fail")

    emit('say "BYTECOPY_FACETS|PASS"', "ret 0")
    for failure in ("bytes", "signals", "facets", "live"):
        lines.append(f"{failure}_fail:")
        emit(f'say "BYTECOPY_FACETS|FAIL|{failure}"', "ret 1")
    lines.extend([
        "",
        "bounds_response() .locals=0",
        "    iadd g0, g0, 1",
        "    ret",
        "",
        bytecopy_kernel_offset("copy_sparrow", linked=False),
        bytecopy_kernel_offset("copy_mirror", linked=True),
        bytecopy_extra_kernels(),
    ])
    return "\n".join(lines)


def guarded_target(source: str) -> str:
    """Install the independently written wide paths ahead of the scalar tails.

    The first and last steps are scalar to preserve the final byte and
    subscript. Check available space by subtraction, before adding offsets.
    The linked destination in copy_mirror must never take this path.
    """
    paths = {
        "copy_sparrow": """\
    bne copy_sparrow_loop, r6, 0
    blt copy_sparrow_loop, r3, 256
    blen r12, r10
    isub r12, r12, r3
    isub r12, r12, 3
    blt copy_sparrow_loop, r16, -3
    blt copy_sparrow_loop, r12, r16
    iadd r4, r16, 3
    bgetu8 r17, r10, r4
    bsetu8 r14, r6, r17
    inc r6
copy_sparrow_wide:
    isub r12, r3, r6
    blt copy_sparrow_loop, r12, 9
    iadd r4, r16, 3
    iadd r4, r4, r6
    bgeti64 r17, r10, r4
    bseti64 r14, r6, r17
    iadd r6, r6, 8
    br copy_sparrow_wide
""",
        "copy_base_only": """\
    bne copy_base_only_loop, r4, 0
    blt copy_base_only_loop, a2, 256
    blen r6, a1
    isub r6, r6, a2
    blt copy_base_only_loop, a3, 0
    blt copy_base_only_loop, r6, a3
    bgetu8 r8, a1, a3
    bsetu8 r1, r4, r8
    inc r4
copy_base_only_wide:
    isub r6, a2, r4
    blt copy_base_only_loop, r6, 9
    iadd r7, a3, r4
    bgeti64 r8, a1, r7
    bseti64 r1, r4, r8
    iadd r4, r4, 8
    br copy_base_only_wide
""",
        "copy_direct_idx": """\
    bne copy_direct_idx_loop, r3, 0
    blt copy_direct_idx_loop, a2, 256
    blen r5, a1
    blt copy_direct_idx_loop, r5, a2
    bgetu8 r6, a1, r3
    bsetu8 r1, r3, r6
    inc r3
copy_direct_idx_wide:
    isub r5, a2, r3
    blt copy_direct_idx_loop, r5, 9
    bgeti64 r6, a1, r3
    bseti64 r1, r3, r6
    iadd r3, r3, 8
    br copy_direct_idx_wide
""",
    }
    for name, path in paths.items():
        label = f"{name}_loop:"
        require(source.count(label) == 1, f"missing unique scalar tail for {name}")
        source = source.replace(label, path + label)
    return source


def run_cmd(cmd, env):
    result = subprocess.run(
        [str(c) for c in cmd],
        capture_output=True,
        text=True,
        env=env,
        timeout=45,
    )
    for stream in (result.stdout, result.stderr):
        if "AddressSanitizer" in stream or "LeakSanitizer" in stream:
            raise AssertionError(stream)
    return result


def require(cond: bool, msg: str) -> None:
    if not cond:
        raise AssertionError(msg)


def parse_stats(stderr: str) -> dict:
    for line in stderr.splitlines():
        if line.startswith("[rxvm_jit_auto] ") or line.startswith("RXVM_JIT_AUTO_STATS "):
            out = {}
            for tok in line.split()[1:]:
                if "=" in tok:
                    k, v = tok.split("=", 1)
                    out[k] = v
            return out
    return {}


def extract_proc(disassembly: str, name: str):
    m = re.search(
        rf"^{name}\(\)[ \t]+\.locals=(\d+)[^\n]*\n(.*?)(?=^\w+\(\)|\*\*\*\*\*|\Z)",
        disassembly,
        re.M | re.S,
    )
    require(m is not None, f"missing procedure {name} in disassembly")
    return int(m.group(1)), m.group(2)


def extract_mnemonics(body: str) -> list:
    out = []
    for raw in body.splitlines():
        line = raw.split("*", 1)[0].strip()
        if not line or line.startswith("."):
            continue
        if ":" in line:
            line = line.split(":", 1)[1].strip()
            if not line or line.startswith("."):
                continue
        tok = line.split()[0].lower()
        out.append(tok)
    return out


def check_widened_shape(body: str, proc: str, expect_widened: bool) -> None:
    ops = extract_mnemonics(body)
    op_set = set(ops)
    require({"bgetu8", "bsetu8", "bctp"} <= op_set, f"{proc} lost scalar tail ops:\n{body}")
    wide = {"bgeti64", "bseti64"}
    if expect_widened:
        require(wide <= op_set, f"{proc} was not widened with bgeti64/bseti64:\n{body}")
        def matches_subseq(seq):
            pos = 0
            for target_op in seq:
                while pos < len(ops) and ops[pos] != target_op:
                    pos += 1
                if pos >= len(ops):
                    return False
                pos += 1
            return True

        require(
            matches_subseq(HANDWRITTEN_WIDENED_UNFUSED_TAIL)
            or matches_subseq(HANDWRITTEN_WIDENED_FUSED_TAIL),
            f"{proc} widened op sequence {ops} did not match handwritten target subsequence:\n{body}",
        )
    else:
        require(
            not (wide & op_set),
            f"{proc} must retain scalar-only shape but contained wide ops:\n{body}",
        )


def main() -> None:
    require(
        len(sys.argv) >= 5,
        "usage: test_rxvm_copy_cow_and_bytecopy.py <rxas> <rxdas> <vm> <rxvm_jit_orc> [<rxforge>]",
    )
    rxas = Path(sys.argv[1]).resolve()
    rxdas = Path(sys.argv[2]).resolve()
    vm = Path(sys.argv[3]).resolve()
    jit_backend = Path(sys.argv[4]).resolve()
    exe_suf = ".exe" if os.name == "nt" else ""
    rxforge = (
        Path(sys.argv[5]).resolve()
        if len(sys.argv) >= 6
        else (vm.parent / f"rxforge{exe_suf}").resolve()
    )
    forge_options = ["--no-stdlib"] if "--no-stdlib" in sys.argv[6:] else []
    require(rxforge.is_file(), f"missing rxforge: {rxforge}")

    base_env = dict(os.environ, CREXX_RXVM_JIT_BACKEND=str(jit_backend))

    with tempfile.TemporaryDirectory(prefix="rxvm-copy-cow-") as tmp:
        work = Path(tmp)
        cache_dir = work / "jit-cache"
        cache_dir.mkdir()

        # -----------------------------------------------------------------
        # Part 1: COW String, Binary, Object Attribute & Stem 3-Tier Parity
        # -----------------------------------------------------------------
        cow_stem = work / "cow_jit"
        cow_rxas = cow_stem.with_suffix(".rxas")
        cow_rxbin = cow_stem.with_suffix(".rxbin")
        cow_rxas.write_text(build_cow_jit_aot_rxas(), encoding="utf-8")

        asm = run_cmd([rxas, "-o", cow_stem, cow_rxas], base_env)
        require(asm.returncode == 0, f"rxas failed on cow_jit:\n{asm.stdout}\n{asm.stderr}")

        expected_cow = "COW_BINARY_OK\nCOW_STRING_ATTR_STEM_OK\n"
        interp = run_cmd([vm, "--no-jit", "--no-autoload", cow_stem], base_env)
        require(
            interp.returncode == 0 and interp.stdout == expected_cow,
            f"interpreter COW test failed:\nstdout={interp.stdout}\nstderr={interp.stderr}",
        )

        jit_env = dict(
            base_env,
            CREXX_RXVM_JIT_HOT_THRESHOLD="1",
            CREXX_RXVM_JIT_CACHE=str(cache_dir),
            CREXX_RXVM_JIT_AUTO_STATS="1",
        )
        jit_run = run_cmd([vm, "--jit", "--no-autoload", cow_stem], jit_env)
        require(
            jit_run.returncode == 0 and jit_run.stdout == expected_cow,
            f"--jit COW test failed:\nstdout={jit_run.stdout}\nstderr={jit_run.stderr}",
        )
        jit_stats = parse_stats(jit_run.stderr)
        require(int(jit_stats.get("root_calls", "0")) > 0, f"no JIT entry: {jit_run.stderr}")
        require(int(jit_stats.get("procs", "0")) >= 1, f"expected JIT compile of hot_bin_mutator:\n{jit_run.stderr}")

        aot_env = dict(base_env, CREXX_RXVM_JIT_AUTO_STATS="1")
        cow_exe = work / f"cow_forged{exe_suf}"
        aot_build = run_cmd([rxforge, *forge_options, "-o", cow_exe, cow_rxbin], aot_env)
        require(aot_build.returncode == 0 and cow_exe.is_file(), f"rxforge failed:\n{aot_build.stderr}")
        aot_run = run_cmd([cow_exe], aot_env)
        require(
            aot_run.returncode == 0 and aot_run.stdout == expected_cow,
            f"rxforge AOT COW test failed:\nstdout={aot_run.stdout}\nstderr={aot_run.stderr}",
        )
        aot_stats = parse_stats(aot_run.stderr)
        require(int(aot_stats.get("root_calls", "0")) > 0, f"no AOT entry: {aot_run.stderr}")
        require(int(aot_stats.get("aot_procs", "0")) >= 1, f"expected AOT execution:\n{aot_run.stderr}")
        require(int(aot_stats.get("batches", "99")) == 0, f"expected 0 runtime JIT batches:\n{aot_run.stderr}")

        # -----------------------------------------------------------------
        # Part 2: rxas Guarded Byte-Copy Widening Shape & 3-Tier Execution
        # -----------------------------------------------------------------
        ordinary_src = build_bytecopy_fixture(cross_frame_forward=False)
        foreign_src = build_bytecopy_fixture(cross_frame_forward=True)
        noopt_locals = {}

        for mode_name, extra_flags, src_text, expect_widened in (
            ("noopt", ["-n"], ordinary_src, False),
            ("opt", [], ordinary_src, False),
            ("opt_foreign", [], foreign_src, False),
            ("wide_target", ["-n"], guarded_target(ordinary_src), True),
        ):
            b_stem = work / f"bytecopy_{mode_name}"
            b_rxas = b_stem.with_suffix(".rxas")
            b_rxbin = b_stem.with_suffix(".rxbin")
            b_rxas.write_text(src_text, encoding="utf-8")

            res_asm = run_cmd([rxas, *extra_flags, "-o", b_stem, b_rxas], base_env)
            require(
                res_asm.returncode == 0,
                f"rxas failed for {mode_name}:\n{res_asm.stdout}\n{res_asm.stderr}",
            )
            res_dis = run_cmd([rxdas, b_rxbin], base_env)
            require(res_dis.returncode == 0, f"rxdas failed for {mode_name}:\n{res_dis.stderr}")

            for proc_name in ("copy_sparrow", "copy_base_only", "copy_direct_idx", "copy_mirror"):
                locs, body = extract_proc(res_dis.stdout, proc_name)
                if mode_name == "noopt":
                    noopt_locals[proc_name] = locs
                require(
                    locs <= noopt_locals[proc_name],
                    f"{mode_name} grew {proc_name} frame to {locs} from {noopt_locals[proc_name]}",
                )
                # Exclude disassembler comments such as a1 /* aka r20 */.
                code = re.sub(r"/\*.*?\*/|\*.*$", "", body, flags=re.M)
                registers = [int(n) for n in re.findall(r"\br(\d+)\b", code)]
                require(registers and max(registers) < locs, f"{proc_name} exceeds its frame:\n{body}")
                check_widened_shape(body, f"{mode_name}:{proc_name}",
                                    expect_widened=expect_widened and proc_name != "copy_mirror")

            # Execute across interpreter, --jit, and rxforge standalone AOT!
            r_int = run_cmd([vm, "--no-jit", "--no-autoload", b_stem], base_env)
            require(
                r_int.returncode == 0 and r_int.stdout == "BYTECOPY_FACETS|PASS\n",
                f"interpreter bytecopy failed ({mode_name}):\n{r_int.stdout}\n{r_int.stderr}",
            )
            if mode_name in ("opt", "wide_target"):
                r_jit = run_cmd([vm, "--jit", "--no-autoload", b_stem], jit_env)
                require(
                    r_jit.returncode == 0 and r_jit.stdout == "BYTECOPY_FACETS|PASS\n",
                    f"--jit bytecopy failed ({mode_name}):\n{r_jit.stdout}\n{r_jit.stderr}",
                )
                b_exe = work / f"bytecopy_{mode_name}_forged{exe_suf}"
                b_aot = run_cmd([rxforge, *forge_options, "-o", b_exe, b_rxbin], aot_env)
                require(b_aot.returncode == 0 and b_exe.is_file(), f"rxforge bytecopy failed:\n{b_aot.stderr}")
                r_aot = run_cmd([b_exe], aot_env)
                require(
                    r_aot.returncode == 0 and r_aot.stdout == "BYTECOPY_FACETS|PASS\n",
                    f"rxforge AOT bytecopy failed ({mode_name}):\n{r_aot.stdout}\n{r_aot.stderr}",
                )

    print(f"RXVM_COPY_COW_AND_BYTECOPY_PASS|vm={vm.name}")


if __name__ == "__main__":
    main()
