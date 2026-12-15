#!/usr/bin/env python3
"""RXVM Frontier automatic JIT (--jit) and rxforge zero-LLVM native/wasm32 AOT suite."""

import os
from pathlib import Path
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

            c_forge = run_cmd([crexx_drv, "--forge", "--nokeep", rexx_src], base_env)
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

        # 7. Multi-module rxlink shared constant-pool startup & AOT memoization check
        rxlink = (vm.parent / f"rxlink{exe_suf}").resolve()
        if rxlink.is_file():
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

    print(f"RXVM_JIT_AOT_PASS|vm={vm.name}")


if __name__ == "__main__":
    main()
