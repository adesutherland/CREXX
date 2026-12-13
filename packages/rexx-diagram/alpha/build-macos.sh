#!/bin/bash
# Reproduce the standalone Mac alpha from the active CREXX checkout.
# The component itself stays offline. Only the packaging driver fetches sources.
set -euo pipefail
[[ $# == 1 && -d "$1" ]] || { echo 'Usage: build-macos.sh BUILD_DIRECTORY' >&2; exit 2; }
work=$(cd "$1" && pwd -P)
pkg=$(cd "$(dirname "$0")/.." && pwd -P)
root=$(cd "$pkg/../.." && pwd -P)
[[ $(uname -sm) == 'Darwin arm64' ]] || { echo 'Requires Apple Silicon macOS' >&2; exit 1; }
pin=840ebcff20dbba36ad03a2160edf7cbaf9859984
src="$work/adaptagrams"
if [[ ! -d "$src" ]]; then
    git init -q "$src"
    git -C "$src" fetch --depth=1 https://github.com/mjwybrow/adaptagrams.git "$pin"
    git -C "$src" checkout --quiet --detach "$pin"
fi
if [[ $(git -C "$src" rev-parse HEAD) != "$pin" || -n $(git -C "$src" status --porcelain --ignored) ]]; then
    echo 'Expected the clean pinned Adaptagrams revision' >&2
    exit 1
fi

common=(-G Ninja -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=26.0)
cmake -S "$pkg/alpha/routing" -B "$work/routing" "${common[@]}" \
    -DCMAKE_BUILD_TYPE=Release -DADAPTAGRAMS="$src"
cmake --build "$work/routing" -j 3
cmake -S "$root" -B "$work/core" "${common[@]}" -DCMAKE_BUILD_TYPE=Debug \
    -DCREXX_BUILD_RESEARCH_COMPILERS=OFF -DCREXX_ALLOW_NETWORK_DOWNLOADS=ON \
    -DENABLE_LLAMA=OFF -DCREXX_ENABLE_JIT=ON -DLLVM_DIR="$(brew --prefix llvm)/lib/cmake/llvm"
cmake --build "$work/core" -j 3 --target rxc rxas rxlink rxlang rxvm rxfnsg compiler_exit_bin rxvml rxstdlib_forge rxvm_jit_orc fs_static _hash _hash_static
cmake -S "$pkg" -B "$work/diagram" "${common[@]}" -DCMAKE_BUILD_TYPE=Debug \
    -DBUILD_TESTING=OFF -DREXX_DIAGRAM_BUILD_ALPHA=ON -DREXX_DIAGRAM_PYTHON_TOOLS=OFF \
    -DREXX_DIAGRAM_TOOLS_DIR="$work/core/bin" -DREXX_DIAGRAM_AVOID_INCLUDE_DIR="$src/cola" \
    -DREXX_DIAGRAM_AVOID_LIBRARY="$work/routing/libdiagram_avoid.a" \
    -DREXX_DIAGRAM_VPSC_LIBRARY="$work/routing/libdiagram_vpsc.a"
cmake --build "$work/diagram" -j 3 --target rexx_diagram_parity
