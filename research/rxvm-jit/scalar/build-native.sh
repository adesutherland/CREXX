#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"

llvm_config=${LLVM_CONFIG:-llvm-config}
llvm_bin=$("$llvm_config" --bindir)
clang_c=${CLANG_C:-"$llvm_bin/clang"}
clang_cxx=${CLANG_CXX:-"$llvm_bin/clang++"}

# llvm-config's values are whitespace-separated compiler and linker flags.
read -r -a cxx_flags <<< "$("$llvm_config" --cxxflags)"
read -r -a link_flags <<< "$("$llvm_config" --ldflags)"
read -r -a libraries <<< "$("$llvm_config" --libs orcjit native irreader passes)"
sys_output=$("$llvm_config" --system-libs)
read -r -a sys_libraries <<< "$sys_output"

case $(uname -m) in
    arm64|aarch64) cpu_flag=-mcpu=native ;;
    x86_64) cpu_flag=-march=native ;;
    *) echo "This control was prepared for AArch64 and x86-64" >&2; exit 2 ;;
esac

flags=(-O3 "$cpu_flag" -fno-lto -fno-stack-protector)
for source in random bounce; do
    "$clang_c" "${flags[@]}" -c "$source.c" -o "$source.o"
    "$clang_c" "${flags[@]}" -Xclang -disable-llvm-passes -S -emit-llvm \
        "$source.c" -o "$source.ll"
done
"$clang_cxx" "${cxx_flags[@]}" -O3 jit_loops.cc random.o bounce.o \
    -o jit_loops "${link_flags[@]}" "-Wl,-rpath,$("$llvm_config" --libdir)" \
    "${libraries[@]}" ${sys_libraries[@]+"${sys_libraries[@]}"}
