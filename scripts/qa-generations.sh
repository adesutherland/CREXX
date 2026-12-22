#!/usr/bin/env bash
# Use the producer environment for both CMake ABI detection and replay.
set -euo pipefail
root="$RUNNER_TEMP"
NODE_EXE=${NODE_EXE:-node}
if [ "$RUNNER_OS" = Windows ]; then
  root="$(cygpath -am "$RUNNER_TEMP")"
  if [ "$NODE_EXE" != node ]; then NODE_EXE="$(cygpath -u "$NODE_EXE")"; fi
  # Freeze the same text before both cache validation and cold construction.
  if [ "${GITHUB_ACTIONS:-}" = true ]; then
    "$NODE_EXE" scripts/qa-portable.mjs prepare
    if [ "${BOOTSTRAP:-false}" = false ]; then "$NODE_EXE" scripts/qa-generation-inputs.cjs; fi
  fi
fi
seed="$root/compiler-g0"
first="$root/toolchain-g1"
second="$root/toolchain-g2"
build="$root/generation-build"
generate=("$NODE_EXE" scripts/qa-generations.cjs)
replayed=""
if [ "$FRESH" = true ]; then
  test "$CREXX_QA_SEED_MODE" = candidate && test "$REQUIRE_HITS" = false && test -z "$HITS" || exit 1
else
  test "$CREXX_QA_SEED_MODE" = approved
fi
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
    "$NODE_EXE" scripts/ci-msvc-atomics-preflight.cjs "$build"
  fi
}
if [ "${BOOTSTRAP:-false}" = true ]; then
  test "$FRESH" = true && test "$KINDS" = "bootstrap-tools bootstrap-library" || exit 1
  prepare_build -DCREXX_BUILD_RESEARCH_COMPILERS=OFF
  cmake --build "$build" --target stage-1-toolchain rxlang_bootstrap test_rxc_boot seed_library library-unlinked library --parallel 4
  for name in rxc_boot_regressions rxc_boot_address test_rxas_05_boot_diagnostics rxas_boot_parity; do
    ctest --test-dir "$build" --no-tests=error --output-on-failure -R "^${name}$"
  done
  mkdir "$root/gen-packages"
  echo disabled > "$root/gen-packages/parser-revision"
  for seed_kind in bootstrap-tools bootstrap-library; do
    "$NODE_EXE" scripts/qa-seed.cjs export --kind "$seed_kind" --profile "$CREXX_QA_PROFILE" \
      --build "$build" --output "$root/gen-packages"
  done
  echo "Stage-0 pair, Stage-0 bootstrap library, production Level L convergence and bootstrap consumers passed." >> "$GITHUB_STEP_SUMMARY"
  exit 0
fi
selected=$("$NODE_EXE" scripts/qa-seed.cjs select --kind compiler-g0 --profile "$CREXX_QA_PROFILE")
if [ "$selected" != unselected ]; then
  # A registry outage or a rejected pin cannot silently select current G0.
  "$NODE_EXE" -e 'if (JSON.parse(process.argv[1] || "{}")["compiler-g0"] !== process.argv[2])
    throw Error("Approved G0 was not restored at its reviewed digest")' "$DIGESTS" "$selected"
  echo "Using reviewed compiler-g0 at $selected" >> "$GITHUB_STEP_SUMMARY"
fi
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
  if [ "$selected" != unselected ]; then
    echo "::error::Approved G0 was rejected. Candidate substitution is disabled."
    exit 1
  fi
  prepare_build -DCREXX_BUILD_RESEARCH_COMPILERS=ON -DCREXX_RESEARCH_LANGUAGES=B \
    -DCREXX_PREPARE_LEVELB_GENERATIONS=ON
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
  "$NODE_EXE" scripts/qa-package.cjs pack "$kind" "$root/gen-packages/$kind.tar.gz" "$root/$kind"
done
