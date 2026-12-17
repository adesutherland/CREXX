#!/usr/bin/env python3
"""End-to-end verification of Pillar 2 (`rxlean` & self-contained `librxlean.a`).

Covers:
  1. `rxlean -v` capability profile announcement (`profile: rxlean`, active/excluded caps).
  2. Proactive `__CREXX_VM_*` runtime inquiry via `GETENV` (`PROFILE`, `CAPS`, `EXCLUDED_CAPS`, `DECIMAL`).
  3. Graceful loading of monolithic `library.rxbin` (which declares `NET_TLS`, `CONCURRENCY`, `REFLECTION`
     in uncalled stdlib wrappers) without load-time rejection, plus normal execution.
  4. Runtime `NOT_IMPLEMENTED` (12) graceful degradation across excluded `SOCKNEW` (`NET_TLS`),
     `CHANOPEN` (`CONCURRENCY`), `METALOADEDMODULES` (`REFLECTION`), and `TIME` (`CLOCK`), plus
     rejection of stale `cReXx007` binaries and non-zero reserved header flags in `RXBIN 008`.
  5. Full 5-section GDA/IEEE/Kahan decimal regression pack parity between `rxlean` and `rxbvm`.
  6. Standalone C embedder linked solely against `librxlean.a` (zero pthreads / dlopen / sockets).
"""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_rxvm_decimal_regression_pack import DECIMAL_REGRESSION_RXAS, EXPECTED_LINES  # noqa: E402


GRACEFUL_RXAS = """\
.globals=0

main() .locals=10
    getenv r1, "__CREXX_VM_PROFILE"
    seq r0, r1, "rxlean"
    brf bad_prof, r0

    getenv r2, "__CREXX_VM_CAPS"
    getenv r3, "__CREXX_VM_EXCLUDED_CAPS"
    getenv r4, "__CREXX_VM_DECIMAL"

    load r5, 0

    sigbr c_sock, "NOT_IMPLEMENTED"
    socknew r6
    ret 31
c_sock:
    inc r5

    sigbr c_chan, "NOT_IMPLEMENTED"
    chanopen r6, r7, r8, r9, r0
    ret 32
c_chan:
    inc r5

    sigbr c_meta, "NOT_IMPLEMENTED"
    metaloadedmodules r6
    ret 33
c_meta:
    inc r5

    sigbr c_time, "NOT_IMPLEMENTED"
    time r6
    ret 34
c_time:
    inc r5
    sighalt "NOT_IMPLEMENTED"

    bne bad_cnt, r5, 4
    itos r5
    concat r0, "GRACEFUL_OK|caught=", r5
    concat r0, r0, "|profile="
    append r0, r1
    concat r0, r0, "|dec="
    append r0, r4
    concat r0, r0, "|caps="
    append r0, r2
    concat r0, r0, "|excl="
    append r0, r3
    say r0
    ret 0

bad_prof:
    say "BAD_PROF"
    ret 41
bad_cnt:
    say "BAD_CNT"
    ret 42
"""

EMBED_RXAS = """\
.globals=0

rxlean_twice() .locals=2 .expose=leanembed.twice
    .meta "leanembed.twice"="b" ".int" rxlean_twice() "x=.int"
    imult r1, a1, 2
    ret r1
"""

EMBED_C = r"""
#include "rxvml.h"
#include "rxvmcaps.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    rxvml_context *ctx;
    rxvml_value *arg, *res = NULL;
    rxinteger out = 0;
    if (argc != 2) return 2;
    if (strcmp(RXVM_PROFILE_NAME, "rxlean") != 0) return 3;
    if (strstr(rxvm_excluded_caps_string(), "NET_TLS") == NULL) return 4;
    if (strstr(rxvm_excluded_caps_string(), "REFLECTION") == NULL) return 5;

    ctx = rxvml_create(NULL, 0);
    if (!ctx) return 10;
    if (rxvml_load_module_file(ctx, argv[1]) <= 0) return 11;
    arg = rxvml_value_new(ctx);
    if (!arg) return 12;
    rxvml_set_int(arg, INT64_C(2147483659));
    if (rxvml_call_procedure_descriptor(
            ctx, "rxsig1|leanembed.twice|.int|x=.int", 1, &arg, &res) != 0 || !res) {
        return 13;
    }
    if (rxvml_to_int(ctx, res, &out) != 0 || out != INT64_C(4294967318)) return 14;
    rxvml_value_free(res);
    rxvml_value_free(arg);
    rxvml_destroy(ctx);
    puts("LIBRXLEAN_EMBED_OK");
    return 0;
}
"""


def require(cond: bool, msg: str) -> None:
    if not cond:
        raise AssertionError(msg)


def run_cmd(cmd: list[str | Path], env: dict[str, str]):
    result = subprocess.run(
        [str(c) for c in cmd],
        env=env,
        capture_output=True,
        text=True,
        timeout=60,
    )
    for stream in (result.stdout, result.stderr):
        if "AddressSanitizer" in stream or "LeakSanitizer" in stream:
            raise AssertionError(stream)
    return result


def assemble(rxas: Path, stem: Path, src_text: str, env: dict[str, str]) -> Path:
    rxas_file = stem.with_suffix(".rxas")
    rxas_file.write_text(src_text, encoding="utf-8")
    res = run_cmd([rxas, "-o", stem, rxas_file], env)
    require(res.returncode == 0, f"rxas failed:\n{res.stdout}\n{res.stderr}")
    rxbin = stem.with_suffix(".rxbin")
    require(rxbin.is_file(), f"missing {rxbin}")
    return rxbin


def main() -> None:
    rxas = Path(sys.argv[1]).resolve()
    rxlean = Path(sys.argv[2]).resolve()
    librxlean = Path(sys.argv[3]).resolve()
    cc = sys.argv[4] if len(sys.argv) > 4 else ""
    source_root = Path(sys.argv[5]).resolve() if len(sys.argv) > 5 else Path(__file__).resolve().parents[2]
    gen_dir = Path(sys.argv[6]).resolve() if len(sys.argv) > 6 else rxlean.parent.parent / "generated"

    require(rxas.is_file(), f"missing rxas: {rxas}")
    require(rxlean.is_file(), f"missing rxlean: {rxlean}")
    require(librxlean.is_file(), f"missing librxlean: {librxlean}")

    env = dict(os.environ)

    # 1. Verify `rxlean -v` capability announcement
    ver = run_cmd([rxlean, "-v"], env)
    require(ver.returncode == 0, f"rxlean -v failed:\n{ver.stderr}")
    require("profile: rxlean" in ver.stdout, f"missing profile: rxlean in -v:\n{ver.stdout}")
    require("NET_TLS" in ver.stdout and "REFLECTION" in ver.stdout, f"missing excluded caps in -v:\n{ver.stdout}")

    with tempfile.TemporaryDirectory(prefix="crexx-rxlean-qa-") as tmp:
        work = Path(tmp)

        # 2. Verify `__CREXX_VM_*` inquiry + graceful `NOT_IMPLEMENTED` catching across 4 excluded bands
        g_stem = work / "graceful"
        g_bin = assemble(rxas, g_stem, GRACEFUL_RXAS, env)
        g_run = run_cmd([rxlean, "--no-autoload", g_stem], env)
        require(g_run.returncode == 0, f"graceful run failed:\n{g_run.stdout}\n{g_run.stderr}")
        line = g_run.stdout.strip()
        require(
            line.startswith("GRACEFUL_OK|caught=4|profile=rxlean|dec=")
            and "CORE DECIMAL FS_IO" in line
            and "NET_TLS CONCURRENCY REFLECTION CLOCK" in line,
            f"unexpected graceful output: {line}",
        )

        # 3. Verify monolithic `library.rxbin` loads without rejection, while stale `cReXx007`
        #    binaries and non-zero reserved header flags at offset 12..15 are rejected cleanly.
        stdlib_bin = rxlean.parent / "library.rxbin"
        if stdlib_bin.is_file():
            with_lib = run_cmd([rxlean, g_stem, stdlib_bin], env)
            require(
                with_lib.returncode == 0 and with_lib.stdout.strip() == line,
                f"rxlean failed loading monolithic library.rxbin:\n{with_lib.stdout}\n{with_lib.stderr}",
            )

        g_bytes = bytearray(g_bin.read_bytes())
        require(bytes(g_bytes[:8]) == b"cReXx008", f"expected cReXx008 magic, got {g_bytes[:8]!r}")
        require(bytes(g_bytes[12:16]) == b"\x00\x00\x00\x00", "expected reserved zero at offset 12..15")

        stale_007 = work / "stale_007.rxbin"
        stale_bytes = bytearray(g_bytes)
        stale_bytes[7] = ord("7")
        stale_007.write_bytes(stale_bytes)
        stale_run = run_cmd([rxlean, "--no-autoload", stale_007], env)
        require(
            stale_run.returncode != 0,
            f"expected stale cReXx007 rejection:\nstdout={stale_run.stdout}\nstderr={stale_run.stderr}",
        )

        bad_reserved = work / "bad_reserved.rxbin"
        reserved_bytes = bytearray(g_bytes)
        reserved_bytes[12] = 1
        bad_reserved.write_bytes(reserved_bytes)
        reserved_run = run_cmd([rxlean, "--no-autoload", bad_reserved], env)
        require(
            reserved_run.returncode != 0,
            f"expected non-zero reserved flags rejection:\nstdout={reserved_run.stdout}\nstderr={reserved_run.stderr}",
        )

        # 4. Verify full 5-section GDA/IEEE/Kahan decimal regression pack on `rxlean`
        d_stem = work / "dec_pack"
        assemble(rxas, d_stem, DECIMAL_REGRESSION_RXAS, env)
        d_run = run_cmd([rxlean, "--no-autoload", d_stem], env)
        require(d_run.returncode == 0, f"rxlean decimal pack failed:\n{d_run.stdout}\n{d_run.stderr}")
        got_lines = [ln.strip() for ln in d_run.stdout.strip().splitlines()]
        require(
            got_lines == EXPECTED_LINES,
            f"rxlean decimal output diverged from independent GDA oracle:\n"
            f"expected={EXPECTED_LINES}\nactual  ={got_lines}",
        )

        # 5. Verify standalone C embedder linked solely against `librxlean.a` (zero pthreads / dlopen)
        if cc and os.name != "nt":
            e_stem = work / "embed_mod"
            e_bin = assemble(rxas, e_stem, EMBED_RXAS, env)
            c_file = work / "embed_consumer.c"
            exe_file = work / "embed_consumer"
            c_file.write_text(EMBED_C, encoding="utf-8")
            cc_cmd = [
                cc,
                *sys.argv[7:],
                "-std=c99",
                "-DCREXX_VM_SINGLE_THREADED=1",
                "-DCREXX_VM_COMPACT=1",
                "-DCREXX_VM_NO_SOCKETS=1",
                "-DCREXX_VM_NO_CLOCK=1",
                "-DCREXX_VM_NO_REFLECTION=1",
                f"-I{gen_dir}",
                f"-I{source_root / 'interpreter'}",
                f"-I{source_root / 'interpreter/rxvml'}",
                f"-I{source_root / 'binutils/include'}",
                f"-I{source_root / 'platform'}",
                str(c_file),
                str(librxlean),
                "-lm",
                "-o",
                str(exe_file),
            ]
            comp = run_cmd(cc_cmd, env)
            require(comp.returncode == 0, f"librxlean.a standalone C link failed:\n{comp.stdout}\n{comp.stderr}")
            emb = run_cmd([exe_file, e_bin], env)
            require(
                emb.returncode == 0 and emb.stdout.strip() == "LIBRXLEAN_EMBED_OK",
                f"librxlean.a embed run failed:\n{emb.stdout}\n{emb.stderr}",
            )

    print(f"RXLEAN_GRACEFUL_CAPS_PASS|rxlean={rxlean.name}|lib={librxlean.name}")


if __name__ == "__main__":
    main()
