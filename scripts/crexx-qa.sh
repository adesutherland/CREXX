#!/usr/bin/env bash
# Cross-platform zero-Node, zero-Python Stage-0 bootstrap wrapper for pure-Rexx
# CI, replay, preflight, portable RXBIN, and sanitizer tools (`AGENTS.md`, W2A-3).
#
# Compiles the single-file ISO C99 Stage-0 bootstrap (`tools/bootstrap/crexx_dev_boot.c`)
# once per runner/temp root and immediately hands control to pure Level B Rexx on `rxbvm`.
set -euo pipefail

script_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$script_dir/.." && pwd)
boot_src="$repo_root/tools/bootstrap/crexx_dev_boot.c"

tmp_root="${RUNNER_TEMP:-${TMPDIR:-${TEMP:-${TMP:-/tmp}}}}"
if command -v cygpath >/dev/null 2>&1; then
    tmp_posix=$(cygpath -u "$tmp_root")
else
    tmp_posix="${tmp_root%/}"
fi

# On Windows MinGW lanes (`msys2/setup-msys2@v2` under `$RUNNER_TEMP/msys64`, or
# explicit `CREXX_QA_PROFILE=windows-mingw`), Git for Windows `shell: bash`
# prepends `/mingw64/bin` ahead of `$GITHUB_PATH`, shadowing MSYS2 runtime DLLs.
# Keep MSYS2's `mingw64/bin` first on `PATH` without touching Windows MSVC lanes.
if [[ -x "$tmp_posix/msys64/mingw64/bin/gcc.exe" ]] && ! command -v cl.exe >/dev/null 2>&1; then
    export PATH="$tmp_posix/msys64/mingw64/bin:$PATH"
    export CC="${CC:-$tmp_posix/msys64/mingw64/bin/gcc.exe}"
    export CXX="${CXX:-$tmp_posix/msys64/mingw64/bin/g++.exe}"
elif [[ "${CREXX_QA_PROFILE:-}" == "windows-mingw" ]]; then
    for mdir in "${MINGW_PREFIX:+$MINGW_PREFIX/bin}" "$tmp_posix/msys64/mingw64/bin" "/c/msys64/mingw64/bin"; do
        if [[ -n "$mdir" && -x "$mdir/gcc.exe" ]]; then
            export PATH="$mdir:$PATH"
            export CC="${CC:-$mdir/gcc.exe}"
            export CXX="${CXX:-$mdir/g++.exe}"
            break
        fi
    done
fi

bin_dir="$tmp_posix/crexx-qa-bin"
exe_ext=""
case "$(uname -s 2>/dev/null || echo unknown)" in
    MINGW*|MSYS*|CYGWIN*|Windows_NT) exe_ext=".exe" ;;
esac
if [[ "${RUNNER_OS:-}" == "Windows" ]]; then
    exe_ext=".exe"
fi

boot_bin="$bin_dir/crexx-qa${exe_ext}"

if [[ ! -x "$boot_bin" || "$boot_src" -nt "$boot_bin" ]]; then
    mkdir -p "$bin_dir"
    tmp_bin="$bin_dir/crexx-qa.$$${exe_ext}"
    if [[ -n "${CC:-}" ]] && command -v "$CC" >/dev/null 2>&1 && [[ "$(basename "$CC")" != cl* ]]; then
        "$CC" -std=c99 -O2 "$boot_src" -o "$tmp_bin"
    elif command -v cc >/dev/null 2>&1; then
        cc -std=c99 -O2 "$boot_src" -o "$tmp_bin"
    elif command -v gcc >/dev/null 2>&1; then
        gcc -std=c99 -O2 "$boot_src" -o "$tmp_bin"
    elif command -v clang >/dev/null 2>&1; then
        clang -std=c99 -O2 "$boot_src" -o "$tmp_bin"
    elif command -v cl.exe >/dev/null 2>&1; then
        src_win="$boot_src"
        out_win="$tmp_bin"
        obj_win="$bin_dir/crexx_dev_boot.$$.obj"
        if command -v cygpath >/dev/null 2>&1; then
            src_win=$(cygpath -aw "$boot_src")
            out_win=$(cygpath -aw "$tmp_bin")
            obj_win=$(cygpath -aw "$obj_win")
        fi
        # Paths are already native. Git Bash must leave MSVC's /flags alone.
        MSYS2_ARG_CONV_EXCL='*' MSYS_NO_PATHCONV=1 cl.exe /nologo /O2 "$src_win" "/Fe:$out_win" "/Fo:$obj_win" >&2
        if [[ -f "$bin_dir/crexx_dev_boot.$$.obj" ]]; then
            rm "$bin_dir/crexx_dev_boot.$$.obj"
        fi
    else
        echo "crexx-qa: error: no C99 compiler (cc, gcc, clang, or cl.exe) found on PATH" >&2
        exit 2
    fi
    mv -f "$tmp_bin" "$boot_bin"
fi

export CREXX_REPO_ROOT="$repo_root"
exec "$boot_bin" "$@"
