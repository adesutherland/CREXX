#!/usr/bin/env bash
# Use the producer environment for both CMake ABI detection and replay.
set -euo pipefail
root="$RUNNER_TEMP"
if [ "${RUNNER_OS:-}" = Windows ]; then
  root="$(cygpath -am "$RUNNER_TEMP")"
  # Freeze the same text before both cache validation and cold construction.
  if [ "${GITHUB_ACTIONS:-}" = true ]; then
    bash scripts/crexx-qa.sh scripts/qa_portable.crexx prepare
    if [ "${BOOTSTRAP:-false}" = false ]; then
      bash scripts/crexx-qa.sh scripts/qa_generation_inputs.crexx
    fi
  fi
fi
seed="$root/compiler-g0"
first="$root/toolchain-g1"
second="$root/toolchain-g2"
build="$root/generation-build"
generate=(bash scripts/crexx-qa.sh scripts/qa_generations.crexx)
prepare_build() {
  local flags=(-DCMAKE_BUILD_TYPE=Release -DCREXX_NATIVE_QA=ON -DENABLE_LLAMA=OFF
    -DCREXX_ENABLE_JIT=OFF -DENABLE_PARSER_MODE=OFF)
  case "$CREXX_QA_PROFILE" in
    windows-msvc) flags+=(-DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl -DCMAKE_EXPORT_COMPILE_COMMANDS=ON) ;;
    windows-mingw) flags+=(-DCREXX_FORCE_SYSTEM_OPENSSL=ON) ;;
    macos-*) flags+=("-DCMAKE_OSX_ARCHITECTURES=${CREXX_QA_PROFILE#macos-}") ;;
  esac
  cmake -S . -B "$build" -G Ninja "${flags[@]}" "$@"
  if [ "$CREXX_QA_PROFILE" = windows-msvc ]; then
    bash scripts/crexx-qa.sh scripts/ci_matrix.crexx msvc-atomics "$build"
  fi
}
if [ "${BOOTSTRAP:-false}" = true ]; then
  prepare_build -DCREXX_BUILD_RESEARCH_COMPILERS=OFF
  cmake --build "$build" --target stage-1-toolchain rxlang_bootstrap test_rxc_boot seed_library library-unlinked library --parallel 4
  for name in rxc_boot_regressions rxc_boot_address test_rxas_05_boot_diagnostics rxas_boot_parity; do
    ctest --test-dir "$build" --no-tests=error --output-on-failure -R "^${name}$"
  done
  echo "Stage-0 pair, Stage-0 bootstrap library, production Level L convergence and bootstrap consumers passed." >> "$GITHUB_STEP_SUMMARY"
  exit 0
fi
prepare_build -DCREXX_BUILD_RESEARCH_COMPILERS=ON -DCREXX_RESEARCH_LANGUAGES=B \
  -DCREXX_PREPARE_LEVELB_GENERATIONS=ON
cmake --build "$build" --target llcompiler_b_generations_prepare --parallel 4
"${generate[@]}" --generation G0 --build "$build" --output "$seed"
if [ "$CREXX_QA_PROFILE" != windows-msvc ]; then
  "${generate[@]}" --generation G2 --build "$seed" --fresh --g1-output "$first" --output "$second"
  echo "Fresh G1 and G2 byte comparison and dual-VM SDK consumer passed." >> "$GITHUB_STEP_SUMMARY"
else
  "${generate[@]}" --generation G1 --build "$seed" --output "$first"
fi
