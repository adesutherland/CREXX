#!/usr/bin/env bash
# Use the producer environment for both CMake ABI detection and replay.
set -euo pipefail
root="$RUNNER_TEMP"
if [ "$RUNNER_OS" = Windows ]; then
  root="$(cygpath -am "$RUNNER_TEMP")"
  PYTHON_EXE="$(cygpath -u "$PYTHON_EXE")"
  # Freeze the same text before both cache validation and cold construction.
  if [ "${GITHUB_ACTIONS:-}" = true ]; then
    "$PYTHON_EXE" scripts/qa-generation-inputs.py
  fi
fi
seed="$root/compiler-g0"
first="$root/toolchain-g1"
second="$root/toolchain-g2"
build="$root/generation-build"
generate=("$PYTHON_EXE" scripts/qa-generations.py)
replayed=""
# A stale predecessor is a cache miss. Never recover from a compiler,
# comparison or consumer failure by switching to a different input.
replay_generation() {
  local kind="$1" rc
  shift
  if [[ " $HITS " != *" $kind "* ]]; then
    if [ "$REQUIRE_HITS" = true ]; then exit 1; fi
    return 1
  fi
  if "${generate[@]}" "$@" --reuse "$root/prior/$kind"; then
    replayed="$replayed $kind"
    echo "Replayed $kind" >> "$GITHUB_STEP_SUMMARY"
    return 0
  else
    rc=$?
    if [ "$rc" != 3 ] || [ "$REQUIRE_HITS" = true ]; then exit "$rc"; fi
    return 1
  fi
}
if ! replay_generation compiler-g0 --generation G0 --build "$build" --output "$seed"; then
  flags=(-DCMAKE_BUILD_TYPE=Release)
  case "$CREXX_QA_PROFILE" in
    windows-msvc) flags+=(-DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl -DCMAKE_EXPORT_COMPILE_COMMANDS=ON) ;;
    windows-mingw) flags+=(-DCREXX_FORCE_SYSTEM_OPENSSL=ON) ;;
    macos-*) flags+=("-DCMAKE_OSX_ARCHITECTURES=${CREXX_QA_PROFILE#macos-}") ;;
  esac
  cmake -S . -B "$build" -G Ninja \
    -DCREXX_BUILD_RESEARCH_COMPILERS=ON -DCREXX_RESEARCH_LANGUAGES=B \
    -DCREXX_PREPARE_LEVELB_GENERATIONS=ON -DENABLE_LLAMA=OFF \
    -DCREXX_ENABLE_JIT=OFF -DENABLE_PARSER_MODE=OFF "${flags[@]}"
  if [ "$CREXX_QA_PROFILE" = windows-msvc ]; then
    "$PYTHON_EXE" scripts/ci-msvc-atomics-preflight.py "$build"
  fi
  cmake --build "$build" --target llcompiler_b_generations_prepare --parallel 4
  "${generate[@]}" --generation G0 --build "$build" --output "$seed"
fi
if [ "$FRESH" = true ] && [ "$CREXX_QA_PROFILE" != windows-msvc ]; then
  "${generate[@]}" --generation G2 --build "$seed" --fresh --g1-output "$first" --output "$second"
  echo "Fresh G1 and G2 byte comparison and dual-VM SDK consumer passed." >> "$GITHUB_STEP_SUMMARY"
else
  if ! replay_generation toolchain-g1 --generation G1 --build "$seed" --output "$first"; then
    "${generate[@]}" --generation G1 --build "$seed" --output "$first"
  fi
  if [ "$CREXX_QA_PROFILE" = windows-msvc ]; then
    echo "MSVC has rxbvm only. G0 and G1 checked. Full GEN-01 remains unqualified." >> "$GITHUB_STEP_SUMMARY"
  elif ! replay_generation toolchain-g2 --generation G2 --build "$seed" --g1 "$first" --output "$second"; then
    "${generate[@]}" --generation G2 --build "$seed" --g1 "$first" --output "$second"
  fi
fi
mkdir "$root/gen-packages"
echo disabled > "$root/gen-packages/parser-revision"
for kind in $KINDS; do
  if [[ " $replayed " = *" $kind "* ]]; then continue; fi
  "$PYTHON_EXE" scripts/qa-package.py pack "$kind" "$root/gen-packages/$kind.tar.gz" "$root/$kind"
done
