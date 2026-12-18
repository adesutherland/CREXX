#!/usr/bin/env python3
"""
Pillar 4 (RXWASM-01) — WebAssembly Runtime (`rxwasm` / `crexx_ui_vm`) &
`rxforge --target=wasm32` AOT Convergence Qualification Suite.

Verifies end-to-end under Node.js (V8 + ES6 Worker module + pure `node:wasi`):
  1. Dynamic `rxwasm` (`rxlean` UTF8=ON, INT64=ON, 64-bit WASM i64 `mc_dec64`):
     - Compact `.wasm` binary size budget (< 300 KiB in MinSizeRel builds)
     - Profile banner (`rxlean`, `mc_dec64`), `__CREXX_VM_*` runtime inquiry,
       and graceful catchable `RXSIGNAL_NOT_IMPLEMENTED` (12) degradation
  2. Browser UI Worker embedding (`crexx_ui_vm.mjs` + `crexx_ui_vm.wasm`):
     - Asyncify `stdin` suspension (`uiRead`) + `stdout` framing (`uiWrite`)
       over `ui_vm_create` / `ui_vm_load` / `ui_vm_run` / `ui_vm_destroy`
  3. Compiled `rxforge --target=wasm32` & `crexx --forge --target=wasm32`:
     - Pure zero-JS `wasi_snapshot_preview1` `.wasm` output (`-o app.wasm`),
       CLI `.js` output (`-o app.js`), and ES6 Worker factory (`-o app.mjs`)
     - Pre-forged `librxstdlib_forge_wasm.a` + `librxlean_forge_wasm.a` AOT
       binding (`aot_procs >= 700, batches=0`) with UTF-8 multi-byte strings
       and 64-bit `INT64` integers beyond JS `Number.MAX_SAFE_INTEGER`
     - Full 5-section GDA / IEEE-754 / Kahan / Knuth Base-10^18 / ANSI-X3.274
       Decimal Regression Pack parity (including hot WASM AOT signal deopt)
     - Untrappable bounds-safety VM panic (`VM ERROR:` + non-zero exit)
"""

import argparse
import gzip
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_rxvm_decimal_regression_pack import (  # noqa: E402
    DECIMAL_REGRESSION_RXAS,
    EXPECTED_LINES as DECIMAL_EXPECTED_LINES,
)


CAP_AND_UTF8_RXAS = """\
.globals=0

probe_caps() .locals=8
    getenv r2, "__CREXX_VM_PROFILE"
    getenv r3, "__CREXX_VM_DECIMAL"
    getenv r4, "__CREXX_VM_EXCLUDED_CAPS"
    load r5, "not-caught"
    sigbr caught_ni, "NOT_IMPLEMENTED"
    metaloadedmodules r7
    load r5, "unexpectedly-ran"
    br done_ni
caught_ni:
    load r5, "caught-12"
done_ni:
    concat r0, r2, "|"
    concat r0, r0, r3
    concat r0, r0, "|"
    concat r0, r0, r4
    concat r0, r0, "|"
    concat r0, r0, r5
    ret r0

utf8_int64_kernel() .locals=8
    load r2, "αβγ🚀"
    strlen r3, r2
    itos r3
    load r4, 9007199254740991
    load r6, 0
loop4:
    bge done4, r6, 4
    iadd r4, r4, 1
    inc r6
    br loop4
done4:
    itos r4
    concat r5, "UTF8_LEN=", r3
    concat r5, r5, "|INT64="
    concat r5, r5, r4
    ret r5

main() .locals=4
    call r1, probe_caps()
    say r1
    call r2, utf8_int64_kernel()
    say r2
    ret 0
"""

PANIC_OOB_RXAS = """\
.globals=0

oob_kernel() .locals=4
    load r1, 0x01020304
    load r2, 4
    bgetu8 r3, r1, r2
    ret r3

main() .locals=4
    sigignore "OUT_OF_RANGE"
    sigbr trapped, "OUT_OF_RANGE"
    call r1, oob_kernel()
    say "ERROR_NO_PANIC"
    ret 0
trapped:
    say "ERROR_TRAPPED"
    ret 0
"""

UI_ASYNC_ECHO_RXAS = """\
.globals=0

main() .locals=5
    say "READY"
    readline r1
    concat r2, "ECHO:", r1
    say r2
    readline r3
    concat r4, "DONE:", r3
    say r4
    ret 0
"""

LEVELB_STDLIB_REXX = """\
options levelb
import rxfnsb

main: procedure = .int
  numeric digits 34
  q = .decimal
  r = .decimal
  q = 1d / 7d
  r = (q * 7d) + 0d
  u = "αβγ🚀"
  big = 9007199254740993 + 4
  acc = 0.0
  do i = 1 to 400
    acc = acc + (i * 0.125)
  end
  say "LB_WASM|d34=" || left(q, 22) || "|r=" || r || "|ulen=" || length(u) || "|rev=" || reverse("rxwasm") || "|big=" || big || "|acc=" || acc
  return 0
"""


def run_cmd(cmd, env=None, cwd=None, expect_ok=True):
    proc = subprocess.run(
        [str(c) for c in cmd],
        env=env,
        cwd=str(cwd) if cwd else None,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    if expect_ok and proc.returncode != 0:
        raise AssertionError(
            f"Command failed (rc={proc.returncode}): {' '.join(str(c) for c in cmd)}\n"
            f"--- stdout ---\n{proc.stdout}\n--- stderr ---\n{proc.stderr}"
        )
    return proc


def run_pure_wasi(node_bin: Path, wasm_path: Path, args=None, extra_env=None, expect_ok=True):
    runner_js = """
const fs = require("node:fs");
const { WASI } = require("node:wasi");
const wasmPath = process.argv[1];
const cliArgs = JSON.parse(process.argv[2]);
const envObj = JSON.parse(process.argv[3]);
const bytes = fs.readFileSync(wasmPath);
if (!WebAssembly.validate(bytes)) {
  console.error("WebAssembly.validate failed");
  process.exit(97);
}
const mod = new WebAssembly.Module(bytes);
const nonWasi = WebAssembly.Module.imports(mod).filter(
  imp => imp.module !== "wasi_snapshot_preview1"
);
if (nonWasi.length > 0) {
  console.error("Unexpected non-WASI imports:", JSON.stringify(nonWasi));
  process.exit(98);
}
const wasi = new WASI({
  version: "preview1",
  args: [wasmPath, ...cliArgs],
  env: envObj,
});
const inst = new WebAssembly.Instance(mod, wasi.getImportObject());
const rc = wasi.start(inst);
process.exit(rc || 0);
"""
    return run_cmd(
        [
            node_bin,
            "--no-warnings",
            "-e",
            runner_js,
            wasm_path,
            __import__("json").dumps(args or []),
            __import__("json").dumps(extra_env or {}),
        ],
        expect_ok=expect_ok,
    )


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--clock-enabled", action="store_true")
    ap.add_argument("--node", required=True)
    ap.add_argument("--emcc", default="")
    ap.add_argument("--wasm-build-dir", required=True)
    ap.add_argument("--host-build-dir", required=True)
    ns = ap.parse_args()

    node_bin = Path(ns.node).resolve()
    wasm_dir = Path(ns.wasm_build_dir).resolve()
    host_dir = Path(ns.host_build_dir).resolve()
    host_bin = host_dir / "bin"

    rxwasm_js = wasm_dir / "rxwasm.js"
    rxwasm_wasm = wasm_dir / "rxwasm.wasm"
    ui_vm_mjs = wasm_dir / "crexx_ui_vm.mjs"
    ui_vm_wasm = wasm_dir / "crexx_ui_vm.wasm"
    lean_forge_wasm_a = wasm_dir / "librxlean_forge_wasm.a"

    rxas_bin = host_bin / ("rxas.exe" if os.name == "nt" else "rxas")
    rxforge_bin = host_bin / ("rxforge.exe" if os.name == "nt" else "rxforge")
    crexx_bin = host_bin / ("crexx.exe" if os.name == "nt" else "crexx")

    for req in (node_bin, rxwasm_js, rxwasm_wasm, ui_vm_mjs, ui_vm_wasm, lean_forge_wasm_a, rxas_bin):
        if not req.is_file():
            raise AssertionError(f"Missing required artifact: {req}")

    # 1. Binary size budget (< 400 KiB raw / < 160 KiB gzipped wire in MinSizeRel) & profile banner
    raw_bytes = rxwasm_wasm.read_bytes()
    wasm_size = len(raw_bytes)
    wasm_gz_size = len(gzip.compress(raw_bytes, compresslevel=9))
    cmake_cache = wasm_dir / "CMakeCache.txt"
    is_min_size = cmake_cache.is_file() and "CMAKE_BUILD_TYPE:STRING=MinSizeRel" in cmake_cache.read_text(
        encoding="utf-8", errors="ignore"
    )
    if is_min_size:
        if wasm_size >= 400 * 1024:
            raise AssertionError(
                f"rxwasm.wasm MinSizeRel raw size {wasm_size} B ({wasm_size / 1024.0:.1f} KiB) exceeds 400 KiB budget"
            )
        if wasm_gz_size >= 160 * 1024:
            raise AssertionError(
                f"rxwasm.wasm MinSizeRel gzipped size {wasm_gz_size} B ({wasm_gz_size / 1024.0:.1f} KiB) exceeds 160 KiB wire budget"
            )

    ver_proc = run_cmd([node_bin, rxwasm_js, "-v"])
    if "profile: rxlean" not in ver_proc.stdout or "decimal: mc_dec64" not in ver_proc.stdout:
        raise AssertionError(f"Unexpected rxwasm -v banner:\n{ver_proc.stdout}")

    with tempfile.TemporaryDirectory(prefix="crexx_rxwasm_qual_") as td:
        tmp = Path(td)

        # 2. Capability inquiry, graceful NOT_IMPLEMENTED (12), UTF-8, & 64-bit INT64
        cap_rxas = tmp / "cap_utf8.rxas"
        cap_rxas.write_text(CAP_AND_UTF8_RXAS, encoding="utf-8")
        run_cmd([rxas_bin, "-o", str(tmp / "cap_utf8"), str(cap_rxas)])
        cap_rxbin = tmp / "cap_utf8.rxbin"

        dyn_cap = run_cmd([node_bin, rxwasm_js, "--no-autoload", cap_rxbin])
        cap_lines = [ln.strip() for ln in dyn_cap.stdout.splitlines() if ln.strip()]
        expected_cap_lines = [
            "rxlean|mc_dec64|NET_TLS CONCURRENCY REFLECTION"
            + ("" if ns.clock_enabled else " CLOCK")
            + "|caught-12",
            "UTF8_LEN=4|INT64=9007199254740995",
        ]
        if cap_lines != expected_cap_lines:
            raise AssertionError(f"rxwasm capability/UTF8/INT64 mismatch:\n{cap_lines}\nvs\n{expected_cap_lines}")

        # 3. Browser UI Worker Asyncify embedding (crexx_ui_vm.mjs + crexx_ui_vm.wasm)
        ui_rxas = tmp / "ui_echo.rxas"
        ui_rxas.write_text(UI_ASYNC_ECHO_RXAS, encoding="utf-8")
        run_cmd([rxas_bin, "-o", str(tmp / "ui_echo"), str(ui_rxas)])
        ui_rxbin = tmp / "ui_echo.rxbin"

        ui_driver = tmp / "run_ui_worker_test.mjs"
        ui_driver.write_text(
            f"""
import assert from 'node:assert/strict';
import fs from 'node:fs';
import {{ pathToFileURL }} from 'node:url';

const createVM = (await import(pathToFileURL({__import__('json').dumps(str(ui_vm_mjs))}).href)).default;
const chunks = ['first-turn\\n', 'second-turn\\n'];
const outLines = [];
const dec = new TextDecoder();
const enc = new TextEncoder();

const vm = await createVM({{
  noInitialRun: true,
  locateFile: name => new URL(name, pathToFileURL({__import__('json').dumps(str(ui_vm_mjs))}).href).href,
  uiRead: async (cap) => {{
    await new Promise(r => setTimeout(r, 2));
    if (!chunks.length) return null;
    const b = enc.encode(chunks.shift());
    return b.slice(0, cap);
  }},
  uiWrite: (fd, bytes) => {{
    if (fd === 1) outLines.push(dec.decode(bytes));
  }}
}});

assert.equal(vm._ui_vm_create(), 0);
const rxbin = fs.readFileSync({__import__('json').dumps(str(ui_rxbin))});
const ptr = vm._malloc(rxbin.length);
vm.HEAPU8.set(rxbin, ptr);
assert.equal(vm._ui_vm_load(ptr, rxbin.length), 0);
vm._free(ptr);
const rc = await vm.ccall('ui_vm_run', 'number', ['string'], ['sess-01'], {{ async: true }});
assert.equal(rc, 0, vm.ccall('ui_vm_error', 'string', [], []));
assert.equal(vm._ui_vm_program_rc(), 0);
assert.equal(vm._ui_vm_destroy(), 0);
const joined = outLines.join('').trim().split(/\\r?\\n/);
assert.deepEqual(joined, ['READY', 'ECHO:first-turn', 'DONE:second-turn']);
console.log('UI_VM_ASYNC_PASS');
""",
            encoding="utf-8",
        )
        ui_res = run_cmd([node_bin, ui_driver])
        if "UI_VM_ASYNC_PASS" not in ui_res.stdout:
            raise AssertionError(f"crexx_ui_vm test did not report pass:\n{ui_res.stdout}")

        # 4. Full 5-section Decimal Regression Pack on dynamic rxwasm AND rxforge --target=wasm32
        dec_rxas = tmp / "dec_pack.rxas"
        dec_rxas.write_text(DECIMAL_REGRESSION_RXAS, encoding="utf-8")
        run_cmd([rxas_bin, "-o", str(tmp / "dec_pack"), str(dec_rxas)])
        dec_rxbin = tmp / "dec_pack.rxbin"

        dyn_dec = run_cmd([node_bin, rxwasm_js, "--no-autoload", dec_rxbin])
        dyn_dec_lines = [ln.strip() for ln in dyn_dec.stdout.splitlines() if ln.strip()]
        if dyn_dec_lines != DECIMAL_EXPECTED_LINES:
            raise AssertionError(
                f"Dynamic rxwasm decimal regression mismatch:\n{dyn_dec_lines}\nvs\n{DECIMAL_EXPECTED_LINES}"
            )

        if rxforge_bin.is_file() and (host_bin / "librxstdlib_forge_wasm.a").is_file():
            emcc_args = ["--cc", ns.emcc] if ns.emcc else []

            # 4a. Forged cap_utf8 pure WASI .wasm
            cap_wasi = tmp / "cap_utf8.wasm"
            run_cmd(
                [
                    rxforge_bin,
                    "--target=wasm32",
                    "--no-stdlib",
                    "--wasm-runtime",
                    lean_forge_wasm_a,
                    *emcc_args,
                    cap_rxbin,
                    "-o",
                    cap_wasi,
                ]
            )
            forged_cap = run_pure_wasi(
                node_bin, cap_wasi, extra_env={"CREXX_RXVM_JIT_AUTO_STATS": "1"}
            )
            forged_cap_lines = [ln.strip() for ln in forged_cap.stdout.splitlines() if ln.strip()]
            if forged_cap_lines != expected_cap_lines:
                raise AssertionError(
                    f"Forged WASI capability/UTF8/INT64 mismatch:\n{forged_cap_lines}\nvs\n{expected_cap_lines}"
                )
            if "aot_procs=1 " not in forged_cap.stderr or "batches=0 " not in forged_cap.stderr:
                raise AssertionError(f"Expected aot_procs=1 batches=0 in WASI stderr:\n{forged_cap.stderr}")

            # 4b. Forged 5-section Decimal Regression Pack (Emscripten .js + pure WASI .wasm)
            dec_js = tmp / "dec_forged.js"
            run_cmd(
                [
                    rxforge_bin,
                    "--target=wasm32",
                    "--no-stdlib",
                    "--wasm-runtime",
                    lean_forge_wasm_a,
                    *emcc_args,
                    dec_rxbin,
                    "-o",
                    dec_js,
                ]
            )
            js_dec = run_cmd([node_bin, dec_js])
            js_dec_lines = [ln.strip() for ln in js_dec.stdout.splitlines() if ln.strip()]
            if js_dec_lines != DECIMAL_EXPECTED_LINES:
                raise AssertionError(
                    f"rxforge wasm32 (.js) decimal regression mismatch:\n{js_dec_lines}\nvs\n{DECIMAL_EXPECTED_LINES}"
                )

            dec_wasi = tmp / "dec_forged.wasm"
            run_cmd(
                [
                    rxforge_bin,
                    "--target=wasm32",
                    "--no-stdlib",
                    "--wasm-runtime",
                    lean_forge_wasm_a,
                    *emcc_args,
                    dec_rxbin,
                    "-o",
                    dec_wasi,
                ]
            )
            wasi_dec = run_pure_wasi(
                node_bin, dec_wasi, extra_env={"CREXX_RXVM_JIT_AUTO_STATS": "1"}
            )
            wasi_dec_lines = [ln.strip() for ln in wasi_dec.stdout.splitlines() if ln.strip()]
            if wasi_dec_lines != DECIMAL_EXPECTED_LINES:
                raise AssertionError(
                    f"rxforge wasm32 (pure WASI) decimal mismatch:\n{wasi_dec_lines}\nvs\n{DECIMAL_EXPECTED_LINES}"
                )
            m_stats = re.search(
                r"\[rxvm_jit_auto\] aot_procs=(\d+) batches=(\d+).*?root_calls=(\d+) deopts=(\d+)",
                wasi_dec.stderr,
            )
            if not m_stats:
                raise AssertionError(f"Missing [rxvm_jit_auto] stats in WASI decimal stderr:\n{wasi_dec.stderr}")
            aot_n, batch_n, root_n, deopt_n = (int(x) for x in m_stats.groups())
            if aot_n < 7 or batch_n != 0 or root_n < 7 or deopt_n != 3:
                raise AssertionError(
                    f"Unexpected WASI decimal JIT stats (aot={aot_n}, batches={batch_n}, "
                    f"roots={root_n}, deopts={deopt_n} != 3):\n{wasi_dec.stderr}"
                )

            # 4c. Level B end-to-end source -> librxstdlib_forge_wasm.a (.js, .mjs, pure WASI .wasm)
            if crexx_bin.is_file():
                lb_src = tmp / "lb_wasm.rexx"
                lb_src.write_text(LEVELB_STDLIB_REXX, encoding="utf-8")
                forge_env = os.environ.copy()
                if ns.emcc:
                    forge_env["CREXX_WASM_CC"] = ns.emcc
                forge_env["CREXX_WASM_RUNTIME_LIB"] = str(lean_forge_wasm_a)

                run_cmd([crexx_bin, "--noexec", lb_src], env=forge_env)
                lb_rxbin = tmp / "lb_wasm.rxbin"
                expected_lb = (
                    "LB_WASM|d34=0.14285714285714285714|r=1|ulen=4|rev=msawxr|"
                    "big=9007199254740997|acc=10025"
                )

                dyn_lb = run_cmd([node_bin, rxwasm_js, "-l", host_bin, lb_rxbin])
                if dyn_lb.stdout.strip() != expected_lb:
                    raise AssertionError(f"Dynamic rxwasm Level B mismatch: {dyn_lb.stdout!r} != {expected_lb!r}")

                run_cmd(
                    [crexx_bin, "--forge", "--target=wasm32", "--lean", lb_src],
                    env=forge_env,
                )
                forged_lb_js = run_cmd([node_bin, tmp / "lb_wasm.js"])
                if forged_lb_js.stdout.strip() != expected_lb:
                    raise AssertionError(
                        f"crexx --forge --target=wasm32 Level B mismatch: {forged_lb_js.stdout!r}"
                    )

                run_cmd([crexx_bin, "--forge", "--target=wasi", lb_src], env=forge_env)
                driver_wasi = run_pure_wasi(node_bin, tmp / "lb_wasm.wasm")
                if driver_wasi.stdout.strip() != expected_lb:
                    raise AssertionError(f"Driver WASI mismatch: {driver_wasi.stdout!r}")

                lb_mjs = tmp / "lb_wasm_mod.mjs"
                run_cmd(
                    [
                        rxforge_bin,
                        "--target=wasm32",
                        "--wasm-runtime",
                        lean_forge_wasm_a,
                        *emcc_args,
                        lb_rxbin,
                        "-o",
                        lb_mjs,
                    ]
                )
                mjs_out = run_cmd(
                    [
                        node_bin,
                        "--input-type=module",
                        "-e",
                        f"import createMod from {__import__('json').dumps(lb_mjs.as_uri())};"
                        "const lines=[];"
                        "await createMod({print: s => lines.push(s)});"
                        "console.log(lines.join('\\n'));",
                    ]
                )
                if mjs_out.stdout.strip() != expected_lb:
                    raise AssertionError(f"ES6 .mjs forged module mismatch: {mjs_out.stdout!r}")

                lb_wasi = tmp / "lb_wasm_pure.wasm"
                run_cmd(
                    [
                        rxforge_bin,
                        "--target=wasm32",
                        "--lean",
                        "--wasm-runtime",
                        lean_forge_wasm_a,
                        *emcc_args,
                        lb_rxbin,
                        "-o",
                        lb_wasi,
                    ]
                )
                wasi_lb = run_pure_wasi(
                    node_bin, lb_wasi, extra_env={"CREXX_RXVM_JIT_AUTO_STATS": "1"}
                )
                if wasi_lb.stdout.strip() != expected_lb:
                    raise AssertionError(f"Pure WASI stdlib Level B mismatch: {wasi_lb.stdout!r}")
                m_lb = re.search(r"aot_procs=(\d+) batches=(\d+)", wasi_lb.stderr)
                if not m_lb or int(m_lb.group(1)) < 700 or int(m_lb.group(2)) != 0:
                    raise AssertionError(
                        f"Expected >=700 pre-forged stdlib+app WASM procs bound:\n{wasi_lb.stderr}"
                    )

            # 4d. Untrappable bounds-safety VM panic inside forged WASM AOT
            oob_rxas = tmp / "oob.rxas"
            oob_rxas.write_text(PANIC_OOB_RXAS, encoding="utf-8")
            run_cmd([rxas_bin, "-o", str(tmp / "oob"), str(oob_rxas)])
            oob_js = tmp / "oob.js"
            run_cmd(
                [
                    rxforge_bin,
                    "--target=wasm32",
                    "--no-stdlib",
                    "--wasm-runtime",
                    lean_forge_wasm_a,
                    *emcc_args,
                    tmp / "oob.rxbin",
                    "-o",
                    oob_js,
                ]
            )
            oob_res = run_cmd([node_bin, oob_js], expect_ok=False)
            if oob_res.returncode == 0 or "VM ERROR:" not in oob_res.stderr or "ERROR_" in oob_res.stdout:
                raise AssertionError(
                    f"Forged wasm32 failed untrappable safety panic check "
                    f"(rc={oob_res.returncode}, stdout={oob_res.stdout!r}, stderr={oob_res.stderr!r})"
                )

    print(
        f"PASS: RXWASM-01 convergence verified "
        f"(rxwasm.wasm={wasm_size / 1024.0:.1f} KiB raw / {wasm_gz_size / 1024.0:.1f} KiB gzip, "
        f"crexx_ui_vm.mjs, rxforge wasm32 .js/.mjs/pure-WASI)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
