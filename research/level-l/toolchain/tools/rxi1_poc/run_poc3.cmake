# cREXX License (MIT). End-to-End Profiling-Off Release Benchmark, POSTPERF-05 Non-Regression,
# Release Build-Cost Scaling vs Native C, & Optional rxas_smt Runner for PoC-3 (RXI1-STEP03).
#
# Usage:
#   cmake -P research/level-l/toolchain/tools/rxi1_poc/run_poc3.cmake
#   cmake -DPOC3_CD_AIRCRAFT=100 -P research/level-l/toolchain/tools/rxi1_poc/run_poc3.cmake
#   (Optional: -DBUILD_DIR=/path/to/cmake-build-release -DPOC3_RICHARDS_REPS=20)

cmake_minimum_required(VERSION 3.24)

get_filename_component(POC_DIR "${CMAKE_CURRENT_LIST_FILE}" DIRECTORY)
get_filename_component(REPO_ROOT "${POC_DIR}/../../../../.." ABSOLUTE)

if(NOT DEFINED BUILD_DIR)
  set(BUILD_DIR "${REPO_ROOT}/cmake-build-release")
endif()
if(NOT DEFINED POC3_RICHARDS_REPS)
  set(POC3_RICHARDS_REPS 20)
endif()
if(NOT DEFINED POC3_CD_AIRCRAFT)
  set(POC3_CD_AIRCRAFT 10)
endif()

set(BIN_DIR "${BUILD_DIR}/bin")
set(PROVIDERS_DIR "${BIN_DIR}/providers")
set(RXC "${BIN_DIR}/rxc")
set(RXAS "${BIN_DIR}/rxas")
set(RXLINK "${BIN_DIR}/rxlink")
set(RXVM "${BIN_DIR}/rxvm")
set(RXBVM "${BIN_DIR}/rxbvm")
set(RXFORGE "${BIN_DIR}/rxforge")
set(LIBRARY_RXBIN "${BIN_DIR}/library.rxbin")
set(CLASSLIB_RXBIN "${BIN_DIR}/classlib.rxbin")
set(RXFNSL_RXAS_RXBIN "${BIN_DIR}/rxfnsl-rxas.rxbin")

foreach(_req "${RXC}" "${RXAS}" "${RXLINK}" "${RXVM}" "${RXBVM}" "${RXFORGE}" "${LIBRARY_RXBIN}" "${CLASSLIB_RXBIN}" "${RXFNSL_RXAS_RXBIN}")
  if(NOT EXISTS "${_req}")
    message(FATAL_ERROR "Missing required prebuilt Release artifact: ${_req}")
  endif()
endforeach()

set(CAPSULE_SRC "${REPO_ROOT}/research/level-l/toolchain/lib/rxfnsl/rxas/llrxi1capsule.crexx")
set(SPLICE_SRC "${REPO_ROOT}/research/level-l/toolchain/lib/rxfnsl/rxas/llrxi1splice.crexx")
set(POC3_SRC "${POC_DIR}/rxi1_poc3.crexx")
set(FIXTURES3_DIR "${POC_DIR}/fixtures_poc3")
set(RICHARDS_SRC "${REPO_ROOT}/tests/benchmarks/awfy_richards.crexx")
set(CD_SRC "${REPO_ROOT}/tests/benchmarks/awfy_cd.crexx")
set(SCRATCH_DIR "${BUILD_DIR}/scratch/rxi1_poc3")

file(MAKE_DIRECTORY "${SCRATCH_DIR}")

function(run_checked label)
  execute_process(
    COMMAND ${ARGN}
    WORKING_DIRECTORY "${SCRATCH_DIR}"
    RESULT_VARIABLE _rc
    OUTPUT_VARIABLE _out
    ERROR_VARIABLE _err
  )
  if(_out)
    message(STATUS "[${label}]\n${_out}")
  endif()
  if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "[${label}] failed (rc=${_rc}):\n${_err}\n${_out}")
  endif()
  if(_err)
    message(FATAL_ERROR "[${label}] unexpected warning/diagnostic on stderr:\n${_err}")
  endif()
endfunction()

function(run_expect_rc label expected_rc)
  execute_process(
    COMMAND ${ARGN}
    WORKING_DIRECTORY "${SCRATCH_DIR}"
    RESULT_VARIABLE _rc
    OUTPUT_VARIABLE _out
    ERROR_VARIABLE _err
  )
  if(NOT _rc EQUAL expected_rc)
    message(FATAL_ERROR "[${label}] expected exit code ${expected_rc}, got ${_rc}:\n${_err}\n${_out}")
  endif()
  message(STATUS "[SMT PASS: ${label}] rc=${_rc} (expected ${expected_rc})")
endfunction()

# 0. Build deterministic manifest of all 144 rxfnsb + 53 classlib single-module .rxbin files.
file(GLOB _rxfnsb_bins "${BUILD_DIR}/lib/rxfnsb/rexx/*.rxbin" "${BUILD_DIR}/lib/rxfnsb/rxas/*.rxbin")
list(FILTER _rxfnsb_bins EXCLUDE REGEX "/library-(rexx|rxas)\\.rxbin$")
file(GLOB _classlib_bins "${BUILD_DIR}/lib/classlib/members/*/*.rxbin")
list(SORT _rxfnsb_bins)
list(SORT _classlib_bins)
list(LENGTH _rxfnsb_bins _n_rxfnsb)
list(LENGTH _classlib_bins _n_classlib)
set(_all_stdlib_bins ${_rxfnsb_bins} ${_classlib_bins})
string(JOIN "\n" _manifest_text ${_all_stdlib_bins})
set(STDLIB_MANIFEST "${SCRATCH_DIR}/stdlib_capsules_manifest.txt")
file(WRITE "${STDLIB_MANIFEST}" "${_manifest_text}\n")
message(STATUS "[Stdlib Manifest] rxfnsb=${_n_rxfnsb} + classlib=${_n_classlib} single-module .rxbin capsules written to ${STDLIB_MANIFEST}")

# 1. Compile & assemble llrxi1capsule.crexx, llrxi1splice.crexx, and rxi1_poc3.crexx with Release rxc + rxas (0 warnings enforced!).
if(NOT EXISTS "${SCRATCH_DIR}/llrxi1capsule.rxbin"
   OR "${CAPSULE_SRC}" IS_NEWER_THAN "${SCRATCH_DIR}/llrxi1capsule.rxbin")
  message(STATUS "Compiling llrxi1capsule.crexx (Release) -> ${SCRATCH_DIR}/llrxi1capsule.rxbin ...")
  run_checked("rxc llrxi1capsule"
    "${RXC}" -x --no-exe-import -i "${BIN_DIR}" -o llrxi1capsule "${CAPSULE_SRC}")
  run_checked("rxas llrxi1capsule"
    "${RXAS}" llrxi1capsule)
endif()

if(NOT EXISTS "${SCRATCH_DIR}/llrxi1splice.rxbin"
   OR "${SPLICE_SRC}" IS_NEWER_THAN "${SCRATCH_DIR}/llrxi1splice.rxbin"
   OR "${SCRATCH_DIR}/llrxi1capsule.rxbin" IS_NEWER_THAN "${SCRATCH_DIR}/llrxi1splice.rxbin")
  message(STATUS "Compiling llrxi1splice.crexx (Release) -> ${SCRATCH_DIR}/llrxi1splice.rxbin ...")
  run_checked("rxc llrxi1splice"
    "${RXC}" -x --no-exe-import -i "${BIN_DIR}\\;${SCRATCH_DIR}" -o llrxi1splice "${SPLICE_SRC}")
  run_checked("rxas llrxi1splice"
    "${RXAS}" llrxi1splice)
endif()

file(READ "${SCRATCH_DIR}/llrxi1splice.rxas" _splice_rxas)
string(TOLOWER "${_splice_rxas}" _splice_rxas_lc)
string(FIND "${_splice_rxas_lc}" "wordpos" _wp_pos)
if(NOT _wp_pos EQUAL -1)
  message(FATAL_ERROR "llrxi1splice.rxas contains forbidden wordpos call at offset ${_wp_pos}!")
endif()
message(STATUS "[RXAS Inspection] Release llrxi1splice.rxas verified: 0 warnings, 0 wordpos calls!")

if(NOT EXISTS "${SCRATCH_DIR}/rxi1_poc3.rxbin"
   OR "${POC3_SRC}" IS_NEWER_THAN "${SCRATCH_DIR}/rxi1_poc3.rxbin"
   OR "${SCRATCH_DIR}/llrxi1splice.rxbin" IS_NEWER_THAN "${SCRATCH_DIR}/rxi1_poc3.rxbin")
  message(STATUS "Compiling rxi1_poc3.crexx (Release) -> ${SCRATCH_DIR}/rxi1_poc3.rxbin ...")
  run_checked("rxc rxi1_poc3"
    "${RXC}" --no-exe-import -i "${BIN_DIR}\\;${SCRATCH_DIR}" -o rxi1_poc3 "${POC3_SRC}")
  run_checked("rxas rxi1_poc3"
    "${RXAS}" rxi1_poc3)
endif()

# 2. Assemble / Compile `off` Baseline Modules (ALL assembled with Release `rxas` default optimise=1!).
run_checked("rxas meta_optional_provider_off"
  "${RXAS}" -o "${SCRATCH_DIR}/meta_optional_provider_off" "${FIXTURES3_DIR}/meta_optional_provider.rxas")

run_checked("rxc -n meta_factory_provider_off"
  "${RXC}" -n -i "${BIN_DIR}" -o "${SCRATCH_DIR}/meta_factory_provider_off" "${FIXTURES3_DIR}/meta_factory_provider.crexx")
run_checked("rxas meta_factory_provider_off"
  "${RXAS}" -o "${SCRATCH_DIR}/meta_factory_provider_off" "${SCRATCH_DIR}/meta_factory_provider_off.rxas")

run_checked("rxas bench_bifs_oop_off"
  "${RXAS}" -o "${SCRATCH_DIR}/bench_bifs_oop_off" "${FIXTURES3_DIR}/bench_bifs_oop.rxas")

run_checked("rxas bench_cap28_vs_32_off"
  "${RXAS}" -o "${SCRATCH_DIR}/bench_cap28_vs_32_off" "${FIXTURES3_DIR}/bench_cap28_vs_32.rxas")

run_checked("rxc richards_off"
  "${RXC}" -i "${BIN_DIR}" -o "${SCRATCH_DIR}/richards_off" "${RICHARDS_SRC}")
run_checked("rxas richards_off"
  "${RXAS}" -o "${SCRATCH_DIR}/richards_off" "${SCRATCH_DIR}/richards_off.rxas")

run_checked("rxc cd_off"
  "${RXC}" -i "${BIN_DIR}" -o "${SCRATCH_DIR}/cd_off" "${CD_SRC}")
run_checked("rxas cd_off"
  "${RXAS}" -o "${SCRATCH_DIR}/cd_off" "${SCRATCH_DIR}/cd_off.rxas")

# 3. Run Pure-Rexx RXI1 Metadata Completeness Checks & Splice All Benchmark Modules.
run_checked("PoC-3 Metadata Completeness & Benchmark Splicing"
  "${RXVM}"
  "${SCRATCH_DIR}/rxi1_poc3.rxbin"
  "${SCRATCH_DIR}/llrxi1splice.rxbin"
  "${SCRATCH_DIR}/llrxi1capsule.rxbin"
  "${RXFNSL_RXAS_RXBIN}"
  "${LIBRARY_RXBIN}"
  -a --prep-bench "${BUILD_DIR}" "${SCRATCH_DIR}" "${STDLIB_MANIFEST}")

# Assemble every spliced `on` module with Release `rxas` (default optimise=1, matched with `off`!).
foreach(_m meta_optional_provider_on meta_factory_provider_on bench_bifs_oop_on bench_cap28_vs_32_cap28 bench_cap28_vs_32_cap32 richards_on cd_on)
  run_checked("rxas ${_m}"
    "${RXAS}" -o "${SCRATCH_DIR}/${_m}" "${SCRATCH_DIR}/${_m}.rxas")
endforeach()

# 4. Forge Standalone `rxforge -O2` Native Binaries (Enforcing Matched -O2 Callee Fairness Rule!).
set(SAL_RXBIN "${BUILD_DIR}/lib/classlib/members/StringArrayList/StringArrayList.rxbin")
set(LEN_RXBIN "${BUILD_DIR}/lib/rxfnsb/rexx/length.rxbin")
set(C2D_RXBIN "${BUILD_DIR}/lib/rxfnsb/rexx/c2d.rxbin")
set(POS_RXBIN "${BUILD_DIR}/lib/rxfnsb/rexx/pos.rxbin")
set(INS_RXBIN "${BUILD_DIR}/lib/rxfnsb/rexx/arrayinsert.rxbin")

run_checked("rxforge -O2 meta_factory_forge_off"
  "${RXFORGE}" -O2 -l "${BIN_DIR}" --provider-path "${PROVIDERS_DIR}"
  -o "${SCRATCH_DIR}/meta_factory_forge_off" "${SCRATCH_DIR}/meta_factory_provider_off.rxbin" "${LEN_RXBIN}")
run_checked("rxforge -O2 meta_factory_forge_on"
  "${RXFORGE}" -O2 -l "${BIN_DIR}" --provider-path "${PROVIDERS_DIR}"
  -o "${SCRATCH_DIR}/meta_factory_forge_on" "${SCRATCH_DIR}/meta_factory_provider_on.rxbin")

run_checked("rxforge -O2 bench_bifs_oop_forge_off (matched -O2 callees)"
  "${RXFORGE}" -O2 -l "${BIN_DIR}" --provider-path "${PROVIDERS_DIR}"
  -o "${SCRATCH_DIR}/bench_bifs_oop_forge_off"
  "${SCRATCH_DIR}/bench_bifs_oop_off.rxbin" "${SAL_RXBIN}" "${LEN_RXBIN}" "${C2D_RXBIN}" "${POS_RXBIN}")
run_checked("rxforge -O2 bench_bifs_oop_forge_on"
  "${RXFORGE}" -O2 -l "${BIN_DIR}" --provider-path "${PROVIDERS_DIR}"
  -o "${SCRATCH_DIR}/bench_bifs_oop_forge_on" "${SCRATCH_DIR}/bench_bifs_oop_on.rxbin")

run_checked("rxforge -O2 bench_cap_forge_off (matched -O2 callees)"
  "${RXFORGE}" -O2 -l "${BIN_DIR}" --provider-path "${PROVIDERS_DIR}"
  -o "${SCRATCH_DIR}/bench_cap_forge_off"
  "${SCRATCH_DIR}/bench_cap28_vs_32_off.rxbin" "${SAL_RXBIN}" "${INS_RXBIN}" "${LEN_RXBIN}")
run_checked("rxforge -O2 bench_cap_forge_28 (matched -O2 retained callees)"
  "${RXFORGE}" -O2 -l "${BIN_DIR}" --provider-path "${PROVIDERS_DIR}"
  -o "${SCRATCH_DIR}/bench_cap_forge_28"
  "${SCRATCH_DIR}/bench_cap28_vs_32_cap28.rxbin" "${SAL_RXBIN}" "${INS_RXBIN}")
run_checked("rxforge -O2 bench_cap_forge_32"
  "${RXFORGE}" -O2 -l "${BIN_DIR}" --provider-path "${PROVIDERS_DIR}"
  -o "${SCRATCH_DIR}/bench_cap_forge_32" "${SCRATCH_DIR}/bench_cap28_vs_32_cap32.rxbin")

run_checked("rxforge -O2 richards_forge_off"
  "${RXFORGE}" -O2 -l "${BIN_DIR}" --provider-path "${PROVIDERS_DIR}"
  -o "${SCRATCH_DIR}/richards_forge_off" "${SCRATCH_DIR}/richards_off.rxbin")
run_checked("rxforge -O2 richards_forge_on"
  "${RXFORGE}" -O2 -l "${BIN_DIR}" --provider-path "${PROVIDERS_DIR}"
  -o "${SCRATCH_DIR}/richards_forge_on" "${SCRATCH_DIR}/richards_on.rxbin")

# Note: NO `-p rxfloat` flag passed — verifies `rxforge` auto-discovers `rxfloat` from preserved META_PROVIDER!
run_checked("rxforge -O2 cd_forge_off (auto-discovered rxfloat)"
  "${RXFORGE}" -O2 -l "${BIN_DIR}" --provider-path "${PROVIDERS_DIR}"
  -o "${SCRATCH_DIR}/cd_forge_off" "${SCRATCH_DIR}/cd_off.rxbin")
run_checked("rxforge -O2 cd_forge_on (auto-discovered rxfloat from spliced META_PROVIDER)"
  "${RXFORGE}" -O2 -l "${BIN_DIR}" --provider-path "${PROVIDERS_DIR}"
  -o "${SCRATCH_DIR}/cd_forge_on" "${SCRATCH_DIR}/cd_on.rxbin")

# 5. Execute Paired Interleaved Benchmarks (Workloads A & B + POSTPERF-05 Richards & CD on rxvm & rxforge -O2).
run_checked("PoC-3 Execution Benchmarks (RXI1-AC04 & POSTPERF-05)"
  "${RXVM}"
  "${SCRATCH_DIR}/rxi1_poc3.rxbin"
  "${SCRATCH_DIR}/llrxi1splice.rxbin"
  "${SCRATCH_DIR}/llrxi1capsule.rxbin"
  "${RXFNSL_RXAS_RXBIN}"
  "${LIBRARY_RXBIN}"
  -a --run-bench "${BUILD_DIR}" "${SCRATCH_DIR}" "${POC3_RICHARDS_REPS}" "${POC3_CD_AIRCRAFT}")

# 6. Generate & Assemble 5-Point Release Build-Cost Scaling Ladder (N in {64, 128, 256, 512, 1024}).
run_checked("Generate PoC-3 Scale & Pre-Expanded C-Denominator Ladders"
  "${RXVM}"
  "${SCRATCH_DIR}/rxi1_poc3.rxbin"
  "${SCRATCH_DIR}/llrxi1splice.rxbin"
  "${SCRATCH_DIR}/llrxi1capsule.rxbin"
  "${RXFNSL_RXAS_RXBIN}"
  "${LIBRARY_RXBIN}"
  -a --gen-scale "${SCRATCH_DIR}")

foreach(_n 64 128 256 512 1024)
  run_checked("rxas -n scale_splice_${_n}"
    "${RXAS}" -n -o "${SCRATCH_DIR}/scale_splice_${_n}" "${SCRATCH_DIR}/scale_splice_${_n}.rxas")
endforeach()

# Run Release `rxvm` R=20 Scaling & Native C Denominator Comparison (`RXI1-AC05`).
run_checked("PoC-3 Release Scaling & Comparable-C Denominator (RXI1-AC05)"
  "${RXVM}"
  "${SCRATCH_DIR}/rxi1_poc3.rxbin"
  "${SCRATCH_DIR}/llrxi1splice.rxbin"
  "${SCRATCH_DIR}/llrxi1capsule.rxbin"
  "${RXFNSL_RXAS_RXBIN}"
  "${LIBRARY_RXBIN}"
  -a --run-scale "${BUILD_DIR}" "${SCRATCH_DIR}")

# Supplementary Datapoint: Forge `rxi1_poc3` itself as a standalone `rxforge -O2` native binary and run R=20 scaling!
run_checked("rxforge -O2 rxi1_poc3_forge"
  "${RXFORGE}" -O2 -l "${BIN_DIR}" --provider-path "${PROVIDERS_DIR}"
  -o "${SCRATCH_DIR}/rxi1_poc3_forge"
  "${SCRATCH_DIR}/rxi1_poc3.rxbin"
  "${SCRATCH_DIR}/llrxi1splice.rxbin"
  "${SCRATCH_DIR}/llrxi1capsule.rxbin"
  "${RXFNSL_RXAS_RXBIN}")

run_checked("PoC-3 Supplementary Forged Native Splicer Datapoint"
  "${SCRATCH_DIR}/rxi1_poc3_forge"
  --run-scale "${BUILD_DIR}" "${SCRATCH_DIR}" --kernel-only)

# 7. Optional `rxas_smt` Bounded Scalar Equivalence Verification Hook (if peer smt_poc3 fixtures & z3 exist).
set(SMT_POC3_DIR "${POC_DIR}/smt_poc3")
set(OPT_VERIFY_DIR "${REPO_ROOT}/research/level-l/toolchain/tools/opt_verify")
find_program(Z3_EXE NAMES z3 PATHS /opt/homebrew/bin /usr/local/bin)

if(EXISTS "${SMT_POC3_DIR}/smt1_const_branch_before.rxas" AND Z3_EXE)
  get_filename_component(_z3_dir "${Z3_EXE}" DIRECTORY)
  set(ENV{PATH} "${_z3_dir}:$ENV{PATH}")
  message(STATUS "[rxas_smt] Found peer SMT fixtures and Z3 (${Z3_EXE}); running Calibration C + smt1..smt5 ...")

  if(NOT EXISTS "${SCRATCH_DIR}/rxas_smt.rxbin"
     OR "${OPT_VERIFY_DIR}/rxas_smt.rexx" IS_NEWER_THAN "${SCRATCH_DIR}/rxas_smt.rxbin")
    run_checked("rxc rxas_smt"
      "${RXC}" --no-exe-import -i "${BIN_DIR}" -o "${SCRATCH_DIR}/rxas_smt" "${OPT_VERIFY_DIR}/rxas_smt.rexx")
    run_checked("rxas rxas_smt"
      "${RXAS}" -o "${SCRATCH_DIR}/rxas_smt" "${SCRATCH_DIR}/rxas_smt.rxas")
  endif()

  run_expect_rc("Calibration C (valid -> 0)" 0
    "${RXVM}" "${SCRATCH_DIR}/rxas_smt.rxbin" "${LIBRARY_RXBIN}" -a
    --before "${OPT_VERIFY_DIR}/smt-fixtures/calibration-before.rxas"
    --after  "${OPT_VERIFY_DIR}/smt-fixtures/calibration-valid.rxas"
    --live-out r0 --solver z3)

  run_expect_rc("Calibration C (invalid -> 1)" 1
    "${RXVM}" "${SCRATCH_DIR}/rxas_smt.rxbin" "${LIBRARY_RXBIN}" -a
    --before "${OPT_VERIFY_DIR}/smt-fixtures/calibration-before.rxas"
    --after  "${OPT_VERIFY_DIR}/smt-fixtures/calibration-invalid.rxas"
    --live-out r0 --solver z3)

  run_expect_rc("smt1_const_branch (0 PROVED EQUIVALENT)" 0
    "${RXVM}" "${SCRATCH_DIR}/rxas_smt.rxbin" "${LIBRARY_RXBIN}" -a
    --before "${SMT_POC3_DIR}/smt1_const_branch_before.rxas"
    --after  "${SMT_POC3_DIR}/smt1_const_branch_after.rxas"
    --live-out r0 --solver z3)

  run_expect_rc("smt2_seam_forward (0 PROVED EQUIVALENT)" 0
    "${RXVM}" "${SCRATCH_DIR}/rxas_smt.rxbin" "${LIBRARY_RXBIN}" -a
    --before "${SMT_POC3_DIR}/smt2_seam_forward_before.rxas"
    --after  "${SMT_POC3_DIR}/smt2_seam_forward_after.rxas"
    --live-out r0 --solver z3)

  run_expect_rc("smt3_reg_compact (0 PROVED EQUIVALENT)" 0
    "${RXVM}" "${SCRATCH_DIR}/rxas_smt.rxbin" "${LIBRARY_RXBIN}" -a
    --before "${SMT_POC3_DIR}/smt3_reg_compact_before.rxas"
    --after  "${SMT_POC3_DIR}/smt3_reg_compact_after.rxas"
    --live-out r0 --solver z3)

  run_expect_rc("smt4_bad_compact_fault (1 COUNTEREXAMPLE)" 1
    "${RXVM}" "${SCRATCH_DIR}/rxas_smt.rxbin" "${LIBRARY_RXBIN}" -a
    --before "${SMT_POC3_DIR}/smt3_reg_compact_before.rxas"
    --after  "${SMT_POC3_DIR}/smt4_bad_compact_fault.rxas"
    --live-out r0 --solver z3)

  run_expect_rc("smt5_nonscalar_unknown (2 UNKNOWN)" 2
    "${RXVM}" "${SCRATCH_DIR}/rxas_smt.rxbin" "${LIBRARY_RXBIN}" -a
    --before "${SMT_POC3_DIR}/smt5_nonscalar_unknown.rxas"
    --after  "${SMT_POC3_DIR}/smt5_nonscalar_unknown.rxas"
    --live-out r0 --solver z3)
endif()

message(STATUS "=== ALL PoC-3 (RXI1-STEP03 / RXI1-AC04 / RXI1-AC05 / POSTPERF-05) GATES PASSED ===")
