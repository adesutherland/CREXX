# cREXX License (MIT). Run from a private scratch directory, or pass
# -DSCRATCH_DIR=/path/to/scratch. An existing -DSMT_IMAGE=... skips compilation.
cmake_minimum_required(VERSION 3.24)

function(smt_build_step)
  execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${SCRATCH_DIR}"
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc STREQUAL "0" OR NOT err STREQUAL "" OR out MATCHES "[Ww]arning")
    message(FATAL_ERROR "SMT verifier build failed or emitted a diagnostic (rc=${rc})\n${out}${err}")
  endif()
endfunction()

function(smt_prepare)
  find_program(solver NAMES z3 HINTS /opt/homebrew/bin REQUIRED)
  cmake_path(GET solver PARENT_PATH solver_dir)
  cmake_path(CONVERT "$ENV{PATH}" TO_CMAKE_PATH_LIST search_path)
  list(PREPEND search_path "${solver_dir}")
  cmake_path(CONVERT "${search_path}" TO_NATIVE_PATH_LIST native_path)
  set(ENV{PATH} "${native_path}")
  file(MAKE_DIRECTORY "${SCRATCH_DIR}")
  if(DEFINED SMT_IMAGE)
    if(NOT EXISTS "${SMT_IMAGE}")
      message(FATAL_ERROR "Missing prepared SMT verifier: ${SMT_IMAGE}")
    endif()
  else()
    set(stem "${SCRATCH_DIR}/rxas_smt")
    smt_build_step("${BIN_DIR}/rxc" --no-exe-import -i "${BIN_DIR}"
      -o "${stem}" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/rxas_smt.rexx")
    smt_build_step("${BIN_DIR}/rxas" -o "${stem}" "${stem}.rxas")
    set(SMT_IMAGE "${stem}.rxbin" PARENT_SCOPE)
  endif()
endfunction()

# A timeout, a crashed VM or an unrelated UNKNOWN does not satisfy a refusal test.
function(smt_check label before after live_out expected_rc)
  set(verdicts "PROVED EQUIVALENT" "COUNTEREXAMPLE" "UNKNOWN")
  list(GET verdicts "${expected_rc}" verdict)
  execute_process(COMMAND "${BIN_DIR}/rxbvm" --no-autoload --provider-path "${BIN_DIR}/providers"
    "${SMT_IMAGE}" "${BIN_DIR}/library.rxbin" -a
    --before "${before}" --after "${after}" --live-out "${live_out}" --solver z3
    WORKING_DIRECTORY "${SCRATCH_DIR}" TIMEOUT 14
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  string(REGEX MATCH "(^|\n); (PROVED EQUIVALENT|COUNTEREXAMPLE|UNKNOWN)([ :(][^\r\n]*)?(\r?\n|$)" line "${out}")
  set(observed "${CMAKE_MATCH_2}")
  string(STRIP "${line}" line)
  if(NOT rc STREQUAL expected_rc OR NOT observed STREQUAL verdict OR NOT err STREQUAL "")
    if(NOT line)
      string(LENGTH "${out}" n)
      math(EXPR start "${n} - 600")
      if(start LESS 0)
        set(start 0)
      endif()
      string(SUBSTRING "${out}" ${start} -1 line)
    endif()
    message(FATAL_ERROR "${label} expected rc=${expected_rc} ${verdict}, got rc=${rc}\n${line}\n${err}")
  endif()
  if(ARGC GREATER 5)
    string(FIND "${line}" "${ARGV5}" pos)
    if(pos EQUAL -1)
      message(FATAL_ERROR "${label} expected diagnostic containing '${ARGV5}', got '${line}'")
    endif()
  endif()
  message(STATUS "${label} [${live_out}] rc=${rc} ${line}")
endfunction()

# The PoC-3 runner includes these helpers without running the component panel.
if(NOT CMAKE_CURRENT_LIST_FILE STREQUAL CMAKE_SCRIPT_MODE_FILE)
  return()
endif()

get_filename_component(repo "${CMAKE_CURRENT_LIST_DIR}/../../../../.." ABSOLUTE)
if(NOT DEFINED BUILD_DIR)
  set(BUILD_DIR "${repo}/cmake-build-release")
endif()
set(BIN_DIR "${BUILD_DIR}/bin")
if(NOT DEFINED SCRATCH_DIR)
  set(SCRATCH_DIR "${CMAKE_CURRENT_BINARY_DIR}")
  cmake_path(IS_PREFIX repo "${SCRATCH_DIR}" NORMALIZE in_checkout)
  if(in_checkout)
    message(FATAL_ERROR "Run in a private scratch directory or supply -DSCRATCH_DIR=/path/to/scratch")
  endif()
endif()
smt_prepare()

set(fixtures "${CMAKE_CURRENT_LIST_DIR}/smt-fixtures/components")
function(component_check label before after live_out expected_rc)
  smt_check("${label}" "${fixtures}/${before}.rxas" "${fixtures}/${after}.rxas" "${live_out}" "${expected_rc}")
endfunction()

component_check("Library flag survives LOAD" flag-load-branch one r0.int 0)
component_check("Lost library branch" flag-load-branch zero r0.int 1)
component_check("Independent flag bands" flag-bands flag-bands-together r0.flags 0)
component_check("Dropped band write" flag-bands flag-bands-lost r0.flags 1)
component_check("Band replacement and zero" flag-replacement one r0.int 0)
component_check("Forward integer length" length-copy length-forward r0.int 0)
component_check("Forwarding loses flags" length-copy length-forward r0.flags 1)
component_check("Read-only attribute demotion" attribute-link attribute-read r0.int,r0.float,r0.string 0)
component_check("Wrong attribute index" attribute-first-int attribute-wrong-index r0.int 1)
component_check("Independent child after COPY" attribute-copy attribute-first-int r0.int 0)
component_check("Both paths terminate OUT_OF_RANGE" terminal-link terminal-get r0.int 0)
component_check("Zero index always terminates" attribute-zero-index terminal-get r0.int 0)
component_check("Suppressed bounds failure" terminal-link zero r0.int 1)
component_check("Conditional link and base restoration" link-join link-join-direct r0.int,r2.int 0)
smt_check("Open binding differs at return" "${fixtures}/open-link.rxas"
  "${CMAKE_CURRENT_LIST_DIR}/smt-fixtures/return.rxas" r0.int 1)
component_check("Dead writes before NULL and zero count" null-count null-count-direct
  r0.int,r0.flags,r0.float,r0.string,r1.int 0)
component_check("String transfer, joins and character length" string-operations string-direct r0.string,r3.int 0)
component_check("String copy on opaque call continuation" opaque-string-copy opaque-string-copy-nop r0.string 0)
component_check("Binary64 copy" float-copy float-negative-zero r0.float 0)
component_check("Lost binary64 sign bit" float-copy float-positive-zero r0.float 1)
smt_check("Unknown component name" "${fixtures}/zero.rxas" "${fixtures}/zero.rxas"
  r0.flagz 2 "invalid --live-out")
smt_check("Overflow remains hazardous with only flags live"
  "${CMAKE_CURRENT_LIST_DIR}/smt-fixtures/overflow.rxas"
  "${CMAKE_CURRENT_LIST_DIR}/smt-fixtures/overflow.rxas" r0.flags 2 "safety not established")

# Each refusal starts with its own excluded operation. Sharing a single
# multi-op fragment would test only the first rejection. The bodies below are
# handwritten RXAS, materialized solely in the caller's scratch directory.
foreach(fragment IN ITEMS "move r0,r1" "attrseti r0,1,r1" "setattrs r0,1"
    "refmake r0,r1" "reflink r0,r1" "refexpire r0" "fadd r0,r1,r2"
    "dadd r0,r1,r2" "bappend r0,r1" "sigbr handler,\"NAME\"" "sigcatch handler,r1,\"NAME\"")
  string(REGEX MATCH "^[^ ]+" op "${fragment}")
  set(path "${SCRATCH_DIR}/smt-component-${op}.rxas")
  file(WRITE "${path}" "${fragment}\nret\nhandler:\nret\n")
  smt_check("Unsupported ${op}" "${path}" "${path}" r0.int 2 "${op}")
endforeach()
