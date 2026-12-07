#!/usr/bin/env python3
"""Production RXVM automatic JIT (--jit) and precompiled AOT (.rxnative) checks."""

import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile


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
    linkattr1 r1, a1, a2
    icopy r1, a3
    unlink r1
    linkattr1 r2, a1, 1
    mkref r3, r2
    unlink r2
    linkref r4, r3
    icopy r5, r4
    unlink r4
    iadd r0, r5, a3
    ret r0

string_probe() .locals=6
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

    load r5, 3
    icopy r6, a2
    icopy r7, r4
    swap r6, r8
    call r9, grow_and_check(), r5
    swap r6, r8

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
        timeout=60,
    )


def assemble(rxas: Path, out_stem: Path, tag: str, env: dict[str, str]) -> Path:
    src = out_stem.with_suffix(".rxas")
    src.write_text(FIXTURE_TEMPLATE.format(tag=tag), encoding="utf-8")
    res = run_cmd([rxas, "-n", "-o", str(out_stem), str(src)], env)
    require(res.returncode == 0, f"rxas failed:\n{res.stdout}\n{res.stderr}")
    rxbin = out_stem.with_suffix(".rxbin")
    require(rxbin.is_file(), f"missing {rxbin}")
    return rxbin


def main() -> None:
    rxas, vm, backend = (Path(p).resolve() for p in sys.argv[1:4])
    require(rxas.is_file(), f"missing rxas: {rxas}")
    require(vm.is_file(), f"missing vm: {vm}")
    require(backend.is_file() and backend.parent == vm.parent,
            f"backend {backend} must exist adjacent to {vm}")

    base_env = {k: v for k, v in os.environ.items() if not k.startswith("CREXX_RXVM_JIT")}

    with tempfile.TemporaryDirectory(prefix="crexx-jit-aot-") as tmp:
        work = Path(tmp)
        cache_dir = work / "jit-cache"
        cache_dir.mkdir()

        stem = work / "fixture"
        rxbin = assemble(rxas, stem, "BASELINE_OK", base_env)

        # 1. Pure interpreter reference (--no-jit --no-native)
        ref_env = dict(base_env, CREXX_RXVM_JIT="auto", CREXX_RXVM_JIT_AUTO_STATS="1")
        ref = run_cmd([vm, "--no-jit", "--no-native", stem], ref_env)
        require(ref.returncode == 0, f"baseline failed: {ref.stderr}")
        require("BASELINE_OK:" in ref.stdout and "CONV_OK:1365" in ref.stdout, ref.stdout)
        require("[rxvm_jit_auto]" not in ref.stderr,
                f"--no-jit did not disable runtime JIT:\n{ref.stderr}")

        # 2. Runtime --jit execution & memoization/deopt parity
        jit_env = dict(
            base_env,
            CREXX_RXVM_JIT_HOT_THRESHOLD="1",
            CREXX_RXVM_JIT_CACHE=str(cache_dir),
            CREXX_RXVM_JIT_AUTO_STATS="1",
        )
        jit_run = run_cmd([vm, "--jit", stem], jit_env)
        require(jit_run.returncode == 0 and jit_run.stdout == ref.stdout,
                f"--jit mismatch:\nstdout={jit_run.stdout}\nstderr={jit_run.stderr}")
        jit_stats = parse_stats(jit_run.stderr)
        require(int(jit_stats.get("procs", "0")) >= 4, f"expected compiled procs: {jit_run.stderr}")
        require(int(jit_stats.get("root_calls", "0")) > 0, f"expected native calls: {jit_run.stderr}")
        require(int(jit_stats.get("memo_hits", "0")) > 0, f"expected fib memo hits: {jit_run.stderr}")

        # 3. Build-time AOT (--compile-aot) producing <stem>.rxnative
        aot_env = dict(base_env, CREXX_RXVM_JIT_AUTO_STATS="1")
        aot_build = run_cmd([vm, "--compile-aot", rxbin], aot_env)
        require(aot_build.returncode == 0,
                f"--compile-aot failed:\nstdout={aot_build.stdout}\nstderr={aot_build.stderr}")
        require("[rxvm_aot]" in aot_build.stderr, aot_build.stderr)
        sidecar = stem.with_suffix(".rxnative")
        require(sidecar.is_file() and sidecar.stat().st_size > 0, "missing sidecar .rxnative")

        # 4. Automatic sidecar discovery on ordinary VM launch (0 runtime batches!)
        sidecar_run = run_cmd([vm, stem], aot_env)
        require(sidecar_run.returncode == 0 and sidecar_run.stdout == ref.stdout,
                f"sidecar run mismatch:\nstdout={sidecar_run.stdout}\nstderr={sidecar_run.stderr}")
        sc_stats = parse_stats(sidecar_run.stderr)
        require(int(sc_stats.get("aot_procs", "0")) >= 5, f"expected aot_procs>=5: {sidecar_run.stderr}")
        require(int(sc_stats.get("batches", "99")) == 0, f"expected 0 runtime JIT batches: {sidecar_run.stderr}")
        require(int(sc_stats.get("root_calls", "0")) > 0, f"expected native root_calls: {sidecar_run.stderr}")

        # 5. --no-native skips automatic sidecar
        no_nat = run_cmd([vm, "--no-native", stem], aot_env)
        require(no_nat.returncode == 0 and no_nat.stdout == ref.stdout, no_nat.stderr)
        require("[rxvm_jit_auto]" not in no_nat.stderr,
                f"--no-native should skip sidecar:\n{no_nat.stderr}")

        # 6. Explicit --compile-aot=<path> and --native <path>
        custom_bundle = work / "custom_bundle.rxnative"
        aot_custom = run_cmd([vm, f"--compile-aot={custom_bundle}", stem], base_env)
        require(aot_custom.returncode == 0 and custom_bundle.is_file(), aot_custom.stderr)

        # 7. LLVM-free runtime execution & trusted-adjacent backend isolation
        iso = work / "isolated-no-llvm"
        iso.mkdir()
        iso_vm = iso / vm.name
        shutil.copy2(vm, iso_vm)
        shutil.copy2(rxbin, iso / rxbin.name)
        shutil.copy2(sidecar, iso / sidecar.name)
        require(not (iso / backend.name).exists(), "isolated dir must not have LLVM backend")

        # Run with cwd=vm.parent (which HAS backend) to prove loader never loads from cwd
        iso_exec = run_cmd([iso_vm, iso / "fixture"], aot_env, cwd=vm.parent)
        require(iso_exec.returncode == 0 and iso_exec.stdout == ref.stdout,
                f"LLVM-free .rxnative execution failed:\n{iso_exec.stdout}\n{iso_exec.stderr}")
        iso_stats = parse_stats(iso_exec.stderr)
        require(int(iso_stats.get("aot_procs", "0")) >= 5 and int(iso_stats.get("batches", "99")) == 0,
                f"expected pure AOT execution without LLVM:\n{iso_exec.stderr}")

        iso_compile = run_cmd(
            [iso_vm, f"--compile-aot={iso / 'should_fail.rxnative'}", iso / "fixture"],
            base_env,
            cwd=vm.parent,
        )
        require(iso_compile.returncode == 2 and "rxvm_jit_orc" in iso_compile.stderr,
                f"expected clean exit 2 without adjacent LLVM backend: {iso_compile}")

        # 8. Stale .rxnative rejection when bytecode changes
        assemble(rxas, stem, "MODIFIED_OK", base_env)
        stale_implicit = run_cmd([vm, stem], aot_env)
        require(stale_implicit.returncode == 0 and "MODIFIED_OK:" in stale_implicit.stdout,
                f"stale implicit sidecar failed fallback:\n{stale_implicit.stdout}\n{stale_implicit.stderr}")
        require("[rxvm_jit_auto]" not in stale_implicit.stderr,
                f"stale implicit sidecar should be ignored:\n{stale_implicit.stderr}")

        stale_explicit = run_cmd([vm, "--native", custom_bundle, stem], aot_env)
        require(stale_explicit.returncode == 2 and "out of date or incompatible" in stale_explicit.stderr,
                f"explicit stale --native must fail closed with exit 2: {stale_explicit}")

    print(f"RXVM_JIT_AOT_PASS|vm={vm.name}")


if __name__ == "__main__":
    main()
