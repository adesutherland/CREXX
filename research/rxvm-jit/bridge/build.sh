#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 3 ]]; then
    echo "usage: $0 CREXX_SOURCE CREXX_TOOL_BIN_DIR CREXX_GENERATED_DIR" >&2
    exit 2
fi

src=$1
tools=$2
generated=$3
here=$(cd "$(dirname "$0")" && pwd)
out="$here/out"
mkdir -p "$out/providers" "$out/imports"

if [[ -z ${LLVM_CONFIG:-} ]]; then
    if [[ $(uname -s) == Darwin ]]; then
        LLVM_CONFIG="$(brew --prefix llvm@23)/bin/llvm-config"
    else
        LLVM_CONFIG=llvm-config-21
    fi
fi

llvm_bin=$("$LLVM_CONFIG" --bindir)
llvm_lib=$("$LLVM_CONFIG" --libdir)
clang="$llvm_bin/clang"
llc="$llvm_bin/llc"
read -r -a cflags <<< "$("$LLVM_CONFIG" --cflags)"
read -r -a ldflags <<< "$("$LLVM_CONFIG" --ldflags)"
read -r -a libs <<< "$("$LLVM_CONFIG" --link-shared --libs orcjit native bitreader)"
read -r -a system_libs <<< "$("$LLVM_CONFIG" --link-shared --system-libs orcjit native bitreader)"

if [[ $(uname -s) == Darwin ]]; then
    module_flags=(-bundle)
else
    module_flags=(-shared)
fi

# Tune both paths through the same function attributes and feed the exact same
# optimized module to LLJIT and llc. llc codegen level 2 matches LLJIT's default.
"$clang" -std=c11 -Wall -Wextra -Werror -O3 -march=native -fPIC -fno-stack-protector \
    -emit-llvm -c "$here/bounce_kernel.c" -o "$out/bounce_kernel.bc"
"$llc" -O=2 -filetype=obj -relocation-model=pic "$out/bounce_kernel.bc" \
    -o "$out/bounce_kernel.o"
"$llvm_bin/llvm-dis" "$out/bounce_kernel.bc" -o "$out/bounce_kernel.ll"
"$clang" -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -O3 -fPIC \
    -DBUILD_DLL -DPLUGIN_ID=rx_bounce_experiment -I"$src/rxpa" -I"$generated" \
    "${cflags[@]}" "${module_flags[@]}" "$here/bounce_provider.c" "$out/bounce_kernel.o" \
    "${ldflags[@]}" "${libs[@]}" ${system_libs[@]+"${system_libs[@]}"} \
    -Wl,-rpath,"$llvm_lib" -o "$out/providers/rx_bounce_experiment.rxplugin"

ln -sf "$src/tests/benchmarks/LICENSE-SOM-MIT.txt" "$here/LICENSE-SOM-MIT.txt"
if [[ ${CREXX_BOUNCE_NATIVE_ONLY:-0} == 1 ]]; then
    exit 0
fi
ln -sf "$tools/library.rxbin" "$out/imports/library.rxbin"
ln -sf "$tools/rxcexits.rxbin" "$out/imports/rxcexits.rxbin"
ln -sf "$out/providers/rx_bounce_experiment.rxplugin" "$out/imports/rx_bounce_experiment.rxplugin"
cd "$out"
"$tools/rxc" --no-exe-import -i "$out/imports" -o bounce_bridge "$here/bounce_bridge.crexx"
"$tools/rxas" -o bounce_bridge bounce_bridge
"$tools/rxlink" -o bounce_linked -p bounce.providers bounce_bridge.rxbin "$tools/library.rxbin"
