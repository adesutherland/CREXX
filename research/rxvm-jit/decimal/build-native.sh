#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"

: "${CREXX_REPO:?Set an absolute path to the cREXX checkout}"
decimal_headers="$CREXX_REPO/interpreter/rxvmplugin/rxvmplugins/mc_decimal/decnumber"
llvm_config=${LLVM_CONFIG:-llvm-config}
llvm_bin=$("$llvm_config" --bindir)
clang_c=${CLANG_C:-"$llvm_bin/clang"}
clang_cxx=${CLANG_CXX:-"$llvm_bin/clang++"}

read -r -a cxx_flags <<< "$("$llvm_config" --cxxflags)"
read -r -a link_flags <<< "$("$llvm_config" --ldflags)"
read -r -a libraries <<< "$("$llvm_config" --libs orcjit native irreader passes)"
read -r -a system_libraries <<< "$("$llvm_config" --system-libs)"

case $(uname -m) in
    arm64|aarch64) cpu_flag=-mcpu=native ;;
    x86_64) cpu_flag=-march=native ;;
    *) echo "This control was prepared for AArch64 and x86-64" >&2; exit 2 ;;
esac

flags=(-I"$decimal_headers" -O3 "$cpu_flag" -fno-lto -fno-stack-protector)
if [[ -n ${DECNUMBER_LIB:-} ]]; then
    decimal_objects=("$DECNUMBER_LIB")
else
    "$clang_c" "${flags[@]}" -c "$decimal_headers/decNumber.c" -o decNumber.o
    "$clang_c" "${flags[@]}" -c "$decimal_headers/decContext.c" -o decContext.o
    decimal_objects=(decNumber.o decContext.o)
fi

"$clang_c" "${flags[@]}" -c decimal_kernel.c -o decimal_kernel.o
"$clang_c" "${flags[@]}" -Xclang -disable-llvm-passes -emit-llvm \
    -c decimal_kernel.c -o decimal_kernel.bc
"$clang_cxx" "${cxx_flags[@]}" "${flags[@]}" decimal_jit.cc decimal_kernel.o \
    "${decimal_objects[@]}" -o decimal_jit "${link_flags[@]}" \
    "-Wl,-rpath,$("$llvm_config" --libdir)" "${libraries[@]}" \
    ${system_libraries[@]+"${system_libraries[@]}"}
