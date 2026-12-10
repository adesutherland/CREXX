# cREXX License (MIT). End-to-End Build, Witness, Differential rxbvm & Scaling Runner for PoC-2 (RXI1-STEP02).
#
# Usage:
#   cmake -P research/level-l/toolchain/tools/rxi1_poc/run_poc2.cmake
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
set(SPLICE_SRC "${REPO_ROOT}/research/level-l/toolchain/lib/rxfnsl/rxas/llrxi1splice.crexx")
set(POC2_SRC "${POC_DIR}/rxi1_poc2.crexx")
set(FIXTURES1_DIR "${POC_DIR}/fixtures")
set(FIXTURES2_DIR "${POC_DIR}/fixtures_poc2")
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
    message(FATAL_ERROR "[${label}] unexpected compiler/assembler warning on stderr:\n${_err}")
  endif()
endfunction()

function(run_diff_pair label off_cmd_list on_cmd_list)
  execute_process(
    COMMAND ${off_cmd_list}
    WORKING_DIRECTORY "${SCRATCH_DIR}"
    RESULT_VARIABLE _rc_off
    OUTPUT_VARIABLE _out_off
    ERROR_VARIABLE _err_off
  )
  execute_process(
    COMMAND ${on_cmd_list}
    WORKING_DIRECTORY "${SCRATCH_DIR}"
    RESULT_VARIABLE _rc_on
    OUTPUT_VARIABLE _out_on
    ERROR_VARIABLE _err_on
  )
  if(NOT _rc_off EQUAL 0 OR NOT _rc_on EQUAL 0)
    message(FATAL_ERROR "[${label}] non-zero exit (rc_off=${_rc_off}, rc_on=${_rc_on})\nOFF stderr: ${_err_off}\nON stderr: ${_err_on}")
  endif()
  if(NOT "${_out_off}" STREQUAL "${_out_on}")
    message(FATAL_ERROR "[${label}] DIFFERENTIAL MISMATCH!\n--- OFF ---\n${_out_off}\n--- ON ---\n${_out_on}")
  endif()
  string(STRIP "${_out_on}" _clean_out)
  message(STATUS "[DIFF PASS: ${label}] off === on -> ${_clean_out}")
endfunction()

# 1. Compile & assemble llrxi1capsule.crexx (reuse if up-to-date, zero warnings enforced!).
if(NOT EXISTS "${SCRATCH_DIR}/llrxi1capsule.rxbin"
   OR "${CAPSULE_SRC}" IS_NEWER_THAN "${SCRATCH_DIR}/llrxi1capsule.rxbin")
  message(STATUS "Compiling llrxi1capsule.crexx -> ${SCRATCH_DIR}/llrxi1capsule.rxbin ...")
  run_checked("rxc llrxi1capsule"
    "${RXC}" -x --no-exe-import -i "${BIN_DIR}" -o llrxi1capsule "${CAPSULE_SRC}")
  run_checked("rxas llrxi1capsule"
    "${RXAS}" llrxi1capsule)
endif()

# 2. Compile & assemble llrxi1splice.crexx (reuse if up-to-date, zero warnings & 0 wordpos enforced!).
if(NOT EXISTS "${SCRATCH_DIR}/llrxi1splice.rxbin"
   OR "${SPLICE_SRC}" IS_NEWER_THAN "${SCRATCH_DIR}/llrxi1splice.rxbin"
   OR "${SCRATCH_DIR}/llrxi1capsule.rxbin" IS_NEWER_THAN "${SCRATCH_DIR}/llrxi1splice.rxbin")
  message(STATUS "Compiling llrxi1splice.crexx -> ${SCRATCH_DIR}/llrxi1splice.rxbin ...")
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
message(STATUS "[RXAS Inspection] llrxi1splice.rxas verified: 0 warnings, 0 wordpos calls!")

# 3. Compile & assemble rxi1_poc2.crexx (zero warnings enforced!).
if(NOT EXISTS "${SCRATCH_DIR}/rxi1_poc2.rxbin"
   OR "${POC2_SRC}" IS_NEWER_THAN "${SCRATCH_DIR}/rxi1_poc2.rxbin"
   OR "${SCRATCH_DIR}/llrxi1splice.rxbin" IS_NEWER_THAN "${SCRATCH_DIR}/rxi1_poc2.rxbin")
  message(STATUS "Compiling rxi1_poc2.crexx -> ${SCRATCH_DIR}/rxi1_poc2.rxbin ...")
  run_checked("rxc rxi1_poc2"
    "${RXC}" --no-exe-import -i "${BIN_DIR}\\;${SCRATCH_DIR}" -o rxi1_poc2 "${POC2_SRC}")
  run_checked("rxas rxi1_poc2"
    "${RXAS}" rxi1_poc2)
endif()

# 4. Assemble the 5 caller witness inputs with `rxas -n` (zero C optimizer help!).
foreach(_w witness_length witness_pos_omitted witness_ten_calls witness_borrow_ref witness_retained_controls)
  run_checked("rxas -n ${_w}"
    "${RXAS}" -n -o "${SCRATCH_DIR}/${_w}" "${FIXTURES2_DIR}/${_w}.rxas")
endforeach()

# 5. Run Witness Verification Suite (compares all 5 spliced+cleaned RXAS outputs against handwritten targets!).
run_checked("PoC-2 5 Handwritten RXAS Witnesses"
  "${RXBVM}"
  "${SCRATCH_DIR}/rxi1_poc2.rxbin"
  "${SCRATCH_DIR}/llrxi1splice.rxbin"
  "${SCRATCH_DIR}/llrxi1capsule.rxbin"
  "${RXFNSL_RXAS_RXBIN}"
  "${LIBRARY_RXBIN}"
  -a --witnesses "${BUILD_DIR}" "${FIXTURES2_DIR}" "${SCRATCH_DIR}")

# Assemble every spliced+cleaned witness output directly with `rxas -n` (0 C optimizer help!).
foreach(_w witness_length witness_pos_omitted witness_ten_calls witness_borrow_ref witness_retained_controls)
  run_checked("rxas -n ${_w}_on"
    "${RXAS}" -n -o "${SCRATCH_DIR}/${_w}_on" "${SCRATCH_DIR}/${_w}_on.rxas")
endforeach()

# 6. Differential `off` vs `on` Execution on rxbvm (`RXI1-AC03`)!
foreach(_helper unbracketed_sigbr balanced_signal_block duty_edge_cases)
  run_checked("rxas -n ${_helper}"
    "${RXAS}" -n -o "${SCRATCH_DIR}/${_helper}" "${FIXTURES1_DIR}/${_helper}.rxas")
endforeach()

foreach(_d diff_bifs_signals diff_arrayinsert_alias diff_stringarraylist diff_signal_helpers)
  run_checked("rxas -n ${_d}_off"
    "${RXAS}" -n -o "${SCRATCH_DIR}/${_d}_off" "${FIXTURES2_DIR}/${_d}.rxas")
endforeach()

run_checked("PoC-2 Prepare Differential Spliced Modules"
  "${RXBVM}"
  "${SCRATCH_DIR}/rxi1_poc2.rxbin"
  "${SCRATCH_DIR}/llrxi1splice.rxbin"
  "${SCRATCH_DIR}/llrxi1capsule.rxbin"
  "${RXFNSL_RXAS_RXBIN}"
  "${LIBRARY_RXBIN}"
  -a --prep-diff "${BUILD_DIR}" "${SCRATCH_DIR}")

foreach(_d diff_bifs_signals diff_arrayinsert_alias diff_stringarraylist diff_signal_helpers)
  run_checked("rxas -n ${_d}_on"
    "${RXAS}" -n -o "${SCRATCH_DIR}/${_d}_on" "${SCRATCH_DIR}/${_d}_on.rxas")
endforeach()

# Execute & compare off vs on (`on` runs standalone WITHOUT external callee .rxbin modules!).
run_diff_pair("BIFs (length, pos, c2d DIGITS 50, ctx_mode=2)"
  "${RXBVM};${SCRATCH_DIR}/diff_bifs_signals_off.rxbin;${LIBRARY_RXBIN}"
  "${RXBVM};${SCRATCH_DIR}/diff_bifs_signals_on.rxbin")

run_diff_pair("arrayinsert@32 expose mutation + aliased call1 r0,f(),r0"
  "${RXBVM};${SCRATCH_DIR}/diff_arrayinsert_alias_off.rxbin;${LIBRARY_RXBIN}"
  "${RXBVM};${SCRATCH_DIR}/diff_arrayinsert_alias_on.rxbin")

set(SAL_RXBIN "${BUILD_DIR}/lib/classlib/members/StringArrayList/StringArrayList.rxbin")
run_diff_pair("StringArrayList 9/16 cross-module OOP workout"
  "${RXBVM};${SCRATCH_DIR}/diff_stringarraylist_off.rxbin;${SAL_RXBIN};${LIBRARY_RXBIN}"
  "${RXBVM};${SCRATCH_DIR}/diff_stringarraylist_on.rxbin")

run_diff_pair("Unbracketed sigbr + Balanced SIGNAL_BLOCK outer sigcatch"
  "${RXBVM};${SCRATCH_DIR}/diff_signal_helpers_off.rxbin;${SCRATCH_DIR}/unbracketed_sigbr.rxbin;${SCRATCH_DIR}/balanced_signal_block.rxbin"
  "${RXBVM};${SCRATCH_DIR}/diff_signal_helpers_on.rxbin")

# 7. Scaling Probe (N in {64, 128, 256, 512, 1024}) enforcing max(ticks_alpha) <= 1.1500 & unmodified_cleanup_ticks == 0!
run_checked("Generate PoC-2 Scale Ladders"
  "${RXBVM}"
  "${SCRATCH_DIR}/rxi1_poc2.rxbin"
  "${SCRATCH_DIR}/llrxi1splice.rxbin"
  "${SCRATCH_DIR}/llrxi1capsule.rxbin"
  "${RXFNSL_RXAS_RXBIN}"
  "${LIBRARY_RXBIN}"
  -a --gen-scale "${SCRATCH_DIR}")

foreach(_n 64 128 256 512 1024)
  run_checked("rxas -n scale_splice_${_n}"
    "${RXAS}" -n -o "${SCRATCH_DIR}/scale_splice_${_n}" "${SCRATCH_DIR}/scale_splice_${_n}.rxas")
endforeach()

run_checked("PoC-2 Scaling Probe (N=64..1024)"
  "${RXBVM}"
  "${SCRATCH_DIR}/rxi1_poc2.rxbin"
  "${SCRATCH_DIR}/llrxi1splice.rxbin"
  "${SCRATCH_DIR}/llrxi1capsule.rxbin"
  "${RXFNSL_RXAS_RXBIN}"
  "${LIBRARY_RXBIN}"
  -a --run-scale "${BUILD_DIR}" "${SCRATCH_DIR}")

message(STATUS "=== ALL PoC-2 (RXI1-STEP02) WITNESS, DIFFERENTIAL & SCALING GATES PASSED ===")
