# cREXX License (MIT). End-to-End Build, Verification & Scaling Runner for PoC-1 (RXI1-STEP01).
#
# Usage:
#   cmake -P research/level-l/toolchain/tools/rxi1_poc/run_poc1.cmake
#   (Optional: -DBUILD_DIR=/path/to/cmake-build-debug)

cmake_minimum_required(VERSION 3.24)

get_filename_component(POC_DIR "${CMAKE_CURRENT_LIST_FILE}" DIRECTORY)
get_filename_component(REPO_ROOT "${POC_DIR}/../../../../.." ABSOLUTE)

if(NOT DEFINED BUILD_DIR)
  set(BUILD_DIR "${REPO_ROOT}/cmake-build-debug")
endif()

set(BIN_DIR "${BUILD_DIR}/bin")
set(RXC "${BIN_DIR}/rxc")
set(RXAS "${BIN_DIR}/rxas")
set(RXBVM "${BIN_DIR}/rxbvm")
set(LIBRARY_RXBIN "${BIN_DIR}/library.rxbin")
set(RXFNSL_RXAS_RXBIN "${BIN_DIR}/rxfnsl-rxas.rxbin")

foreach(_req "${RXC}" "${RXAS}" "${RXBVM}" "${LIBRARY_RXBIN}" "${RXFNSL_RXAS_RXBIN}")
  if(NOT EXISTS "${_req}")
    message(FATAL_ERROR "Missing required prebuilt artifact: ${_req}")
  endif()
endforeach()

set(CAPSULE_SRC "${REPO_ROOT}/research/level-l/toolchain/lib/rxfnsl/rxas/llrxi1capsule.crexx")
set(POC_SRC "${POC_DIR}/rxi1_poc.crexx")
set(FIXTURES_DIR "${POC_DIR}/fixtures")
set(SCRATCH_DIR "${BUILD_DIR}/scratch/rxi1_poc")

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
    message(WARNING "[${label}] stderr:\n${_err}")
  endif()
endfunction()

# 1. Compile & assemble llrxi1capsule.crexx (reuse if already up-to-date).
if(NOT EXISTS "${SCRATCH_DIR}/llrxi1capsule.rxbin"
   OR "${CAPSULE_SRC}" IS_NEWER_THAN "${SCRATCH_DIR}/llrxi1capsule.rxbin")
  message(STATUS "Compiling llrxi1capsule.crexx -> ${SCRATCH_DIR}/llrxi1capsule.rxbin ...")
  run_checked("rxc llrxi1capsule"
    "${RXC}" -x --no-exe-import -i "${BIN_DIR}" -o llrxi1capsule "${CAPSULE_SRC}")
  run_checked("rxas llrxi1capsule"
    "${RXAS}" llrxi1capsule)
endif()

# 2. Compile & assemble rxi1_poc.crexx.
if(NOT EXISTS "${SCRATCH_DIR}/rxi1_poc.rxbin"
   OR "${POC_SRC}" IS_NEWER_THAN "${SCRATCH_DIR}/rxi1_poc.rxbin"
   OR "${SCRATCH_DIR}/llrxi1capsule.rxbin" IS_NEWER_THAN "${SCRATCH_DIR}/rxi1_poc.rxbin")
  message(STATUS "Compiling rxi1_poc.crexx -> ${SCRATCH_DIR}/rxi1_poc.rxbin ...")
  run_checked("rxc rxi1_poc"
    "${RXC}" --no-exe-import -i "${BIN_DIR}\\;${SCRATCH_DIR}" -o rxi1_poc "${POC_SRC}")
  run_checked("rxas rxi1_poc"
    "${RXAS}" rxi1_poc)
endif()

# 3. Run Real Corpus Analysis & RXI1 vs Legacy I6 Size Benchmark.
run_checked("PoC-1 Real Corpus Suite"
  "${RXBVM}"
  "${SCRATCH_DIR}/rxi1_poc.rxbin"
  "${SCRATCH_DIR}/llrxi1capsule.rxbin"
  "${RXFNSL_RXAS_RXBIN}"
  "${LIBRARY_RXBIN}"
  -a --corpus "${BUILD_DIR}")

# 4. Assemble synthetic fixtures with rxas -n so exact authored shapes are preserved.
foreach(_fx unbracketed_sigbr balanced_signal_block negative_signal_cases implicit_norm_multiret duty_edge_cases)
  run_checked("rxas -n ${_fx}"
    "${RXAS}" -n -o "${SCRATCH_DIR}/${_fx}" "${FIXTURES_DIR}/${_fx}.rxas")
endforeach()

# 5. Analyze fixtures, verify handwritten witness, and generate spliced caller harnesses.
run_checked("PoC-1 Synthetic Fixtures & Witness Suite"
  "${RXBVM}"
  "${SCRATCH_DIR}/rxi1_poc.rxbin"
  "${SCRATCH_DIR}/llrxi1capsule.rxbin"
  "${RXFNSL_RXAS_RXBIN}"
  "${LIBRARY_RXBIN}"
  -a --fixtures "${FIXTURES_DIR}" "${SCRATCH_DIR}")

# 6. Assemble & execute the 4 spliced caller harnesses AND standalone witness on rxbvm!
foreach(_h harness_unbracketed_sigbr harness_balanced_sigblock harness_implicit_norm harness_duty_edges)
  run_checked("rxas -n ${_h}"
    "${RXAS}" -n -o "${SCRATCH_DIR}/${_h}" "${SCRATCH_DIR}/${_h}.rxas")
  run_checked("rxbvm ${_h}"
    "${RXBVM}" "${SCRATCH_DIR}/${_h}.rxbin")
endforeach()

run_checked("rxas -n actual_step_adjust_witness"
  "${RXAS}" -n -o "${SCRATCH_DIR}/actual_step_adjust_witness" "${SCRATCH_DIR}/actual_step_adjust_witness.rxas")

# 7. Generate, assemble, and run Intra-Proc & Inter-Proc Scaling Probe (N = 64..1024).
run_checked("Generate Scale Ladders"
  "${RXBVM}"
  "${SCRATCH_DIR}/rxi1_poc.rxbin"
  "${SCRATCH_DIR}/llrxi1capsule.rxbin"
  "${RXFNSL_RXAS_RXBIN}"
  "${LIBRARY_RXBIN}"
  -a --gen-scale "${SCRATCH_DIR}")

foreach(_n 64 128 256 512 1024)
  run_checked("rxas -n scale_intra_${_n}"
    "${RXAS}" -n -o "${SCRATCH_DIR}/scale_intra_${_n}" "${SCRATCH_DIR}/scale_intra_${_n}.rxas")
  run_checked("rxas -n scale_inter_${_n}"
    "${RXAS}" -n -o "${SCRATCH_DIR}/scale_inter_${_n}" "${SCRATCH_DIR}/scale_inter_${_n}.rxas")
endforeach()

run_checked("PoC-1 Scaling Probe (N=64..1024)"
  "${RXBVM}"
  "${SCRATCH_DIR}/rxi1_poc.rxbin"
  "${SCRATCH_DIR}/llrxi1capsule.rxbin"
  "${RXFNSL_RXAS_RXBIN}"
  "${LIBRARY_RXBIN}"
  -a --run-scale "${SCRATCH_DIR}")

message(STATUS "=== ALL PoC-1 (RXI1-STEP01) VERIFICATION & SCALING GATES PASSED ===")
