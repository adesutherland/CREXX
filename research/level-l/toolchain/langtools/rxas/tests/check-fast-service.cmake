cmake_minimum_required(VERSION 3.24)
foreach(_required IN ITEMS VM CLIENT WORKER PROVIDER COMMAND_FILE RXDAS WORK)
  if(NOT DEFINED ${_required} OR "${${_required}}" STREQUAL "")
    message(FATAL_ERROR "Missing ${_required}")
  endif()
endforeach()
file(MAKE_DIRECTORY "${WORK}")
function(require_resource_warning text)
  string(REPLACE "\r\n" "\n" _text "${text}")
  if(_text MATCHES ";")
    message(FATAL_ERROR "Unexpected resource-warning stderr: ${_text}")
  endif()
  string(REPLACE "\n" ";" _lines "${_text}")
  set(_seen FALSE)
  foreach(_line IN LISTS _lines)
    if(_line STREQUAL "")
      continue()
    endif()
    if(NOT _line MATCHES "^LL_RESOURCE_WARNING[|]phase_metric=[A-Za-z0-9._-]+[|]threshold=-?[0-9]+[|]used=[0-9]+[|]count=[0-9]+[|]width=[1-9][0-9]*[|]observed=[0-9]+[|]basis=owner_allowance[|]action=continue$")
      message(FATAL_ERROR "Unexpected resource-warning stderr: ${_line}")
    endif()
    set(_seen TRUE)
  endforeach()
  if(NOT _seen)
    message(FATAL_ERROR "Expected an advisory resource warning")
  endif()
endfunction()
set(_image "${WORK}/service.rxbin")
execute_process(COMMAND "${VM}" --no-autoload "${CLIENT}" "${PROVIDER}" -a "${_image}"
  RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
string(REPLACE "\r\n" "\n" _out "${_out}")
if(NOT _status STREQUAL "0" OR NOT _out STREQUAL "RXAS_OFF_SERVICE_INSTALLED|PASS\nRXAS_FAST_SERVICE_INSTALLED|PASS\n")
  message(FATAL_ERROR "Public assembly service failed (${_status})\n${_out}\n${_err}")
endif()
execute_process(COMMAND "${VM}" --no-autoload "${_image}"
  RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
string(REPLACE "\r\n" "\n" _out "${_out}")
if(NOT _status STREQUAL "0" OR NOT _out STREQUAL "42\n")
  message(FATAL_ERROR "Independent service output failed (${_status})\n${_out}\n${_err}")
endif()

# Invalid selectors must be diagnosed before nonexistent input is opened, and
# every refusal must preserve the already published destination.
set(_destination "${WORK}/last-good.rxbin")
file(WRITE "${_destination}" "last-good")
foreach(_options IN ITEMS "--opt-level;3" "--opt-level;1;-n" "--opt-work;0" "--opt-bytes;0")
  execute_process(COMMAND "${COMMAND_FILE}" ${_options} -o "${_destination}" "${WORK}/missing.rxas"
    RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  file(READ "${_destination}" _retained)
  if(NOT _status STREQUAL "2" OR NOT _out MATCHES "LL_RXAS_OPTIONS:" OR NOT _retained STREQUAL "last-good")
    message(FATAL_ERROR "Invalid options did not refuse atomically: ${_options}\n${_status}\n${_out}\n${_err}")
  endif()
endforeach()
set(_source "${WORK}/source.rxas")
file(WRITE "${_source}" "main() .locals=1\nload r0,42\nitos r0\nsay r0\nret 0\n")
execute_process(COMMAND "${COMMAND_FILE}" --opt-level 1 --opt-work 1 -o "${_destination}" "${_source}"
  RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
if(NOT _status STREQUAL "0")
  message(FATAL_ERROR "CLI advisory optimization did not complete\n${_status}\n${_out}\n${_err}")
endif()
require_resource_warning("${_err}")
execute_process(COMMAND "${VM}" --no-autoload "${_destination}"
  RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
string(REPLACE "\r\n" "\n" _out "${_out}")
if(NOT _status STREQUAL "0" OR NOT _out STREQUAL "42\n")
  message(FATAL_ERROR "CLI advisory optimization changed the independent value42\n${_status}\n${_out}\n${_err}")
endif()
# The optional worker checkpoint preserves the complete rich text before OFF
# encoding. Its path keeps the source basename and uses a separate directory.
string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef _checkpoint_nonce)
set(_checkpoint_root "${WORK}/checkpoint-${_checkpoint_nonce}")
file(MAKE_DIRECTORY "${_checkpoint_root}/rich")
set(_checkpoint "${_checkpoint_root}/rich/source.rxas")
set(_checkpoint_binary "${_checkpoint_root}/checkpoint.rxbin")
get_filename_component(_provider_dir "${PROVIDER}" DIRECTORY)
set(_worker_command "${VM}" --no-autoload --provider-path "${_provider_dir}" "${WORKER}" "${PROVIDER}" -a)
set(_shared_options shared "layout dead copies assign" 1000000 67108864 5000000)
execute_process(COMMAND ${_worker_command} "${_source}" "${_checkpoint_root}/plain.rxbin" ${_shared_options}
  RESULT_VARIABLE _status OUTPUT_VARIABLE _plain_report ERROR_VARIABLE _err)
if(NOT _status STREQUAL "0" OR NOT _plain_report MATCHES "SELFASSEMBLE[|]PASS" OR NOT _err STREQUAL "")
  message(FATAL_ERROR "Plain shared worker failed\n${_status}\n${_plain_report}\n${_err}")
endif()
execute_process(COMMAND ${_worker_command} "${_source}" "${_checkpoint_binary}" ${_shared_options} --checkpoint "${_checkpoint}"
  RESULT_VARIABLE _status OUTPUT_VARIABLE _checkpoint_report ERROR_VARIABLE _err)
if(NOT _status STREQUAL "0" OR NOT _checkpoint_report MATCHES "SELFASSEMBLE[|]PASS" OR NOT _err STREQUAL "" OR NOT EXISTS "${_checkpoint}")
  message(FATAL_ERROR "Checkpoint shared worker failed\n${_status}\n${_checkpoint_report}\n${_err}")
endif()
foreach(_report IN ITEMS _plain_report _checkpoint_report)
  string(REPLACE "\r\n" "\n" _normalized "${${_report}}")
  string(REGEX MATCHALL "[^\n]+" _rows "${_normalized}")
  list(LENGTH _rows _row_count)
  if(NOT _row_count EQUAL 9)
    message(FATAL_ERROR "Worker receipt row count changed\n${_normalized}")
  endif()
  string(REGEX REPLACE "SELFASSEMBLE_SHARED_TIMING[^\n]*\n" "" _normalized "${_normalized}")
  string(REGEX REPLACE "SELFASSEMBLE_ENCODING_TIMING[^\n]*\n" "" _normalized "${_normalized}")
  set(${_report}_normalized "${_normalized}")
endforeach()
if(NOT _plain_report_normalized STREQUAL _checkpoint_report_normalized)
  message(FATAL_ERROR "Checkpoint changed non-timing worker receipts\n${_plain_report}\n${_checkpoint_report}")
endif()
file(SHA256 "${_checkpoint_root}/plain.rxbin" _plain_hash)
file(SHA256 "${_checkpoint_binary}" _checkpoint_binary_hash)
if(NOT _plain_hash STREQUAL _checkpoint_binary_hash)
  message(FATAL_ERROR "Checkpoint changed the shared worker image")
endif()
execute_process(COMMAND ${_worker_command} "${_checkpoint}" "${_checkpoint_root}/resumed.rxbin" 0
  RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
if(NOT _status STREQUAL "0" OR NOT _out MATCHES "SELFASSEMBLE[|]PASS" OR NOT _err STREQUAL "")
  message(FATAL_ERROR "Explicit checkpoint OFF assembly failed\n${_status}\n${_out}\n${_err}")
endif()
file(SHA256 "${_checkpoint_root}/resumed.rxbin" _resumed_hash)
if(NOT _resumed_hash STREQUAL _checkpoint_binary_hash)
  message(FATAL_ERROR "Explicit OFF recovery changed the same-name checkpoint image")
endif()
execute_process(COMMAND "${VM}" --no-autoload "${_checkpoint_root}/resumed.rxbin"
  RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
string(REPLACE "\r\n" "\n" _out "${_out}")
if(NOT _status STREQUAL "0" OR NOT _out STREQUAL "42\n" OR NOT _err STREQUAL "")
  message(FATAL_ERROR "Checkpoint recovery changed the independent value42\n${_status}\n${_out}\n${_err}")
endif()
file(SHA256 "${_checkpoint}" _checkpoint_hash)
file(MAKE_DIRECTORY "${_checkpoint}.llrxc-stage")
file(WRITE "${_checkpoint}.llrxc-stage/other-owner" "owned elsewhere")
execute_process(COMMAND ${_worker_command} "${_source}" "${_checkpoint_binary}" ${_shared_options} --checkpoint "${_checkpoint}"
  RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
file(SHA256 "${_checkpoint}" _retained_checkpoint_hash)
file(SHA256 "${_checkpoint_binary}" _retained_binary_hash)
file(READ "${_checkpoint}.llrxc-stage/other-owner" _stage_owner)
if(NOT _status STREQUAL "1" OR NOT _out MATCHES "FAIL[|]checkpoint[|]LL_COMPILER_OUTPUT:" OR
    _out MATCHES "SELFASSEMBLE_ENCODING_TIMING|SELFASSEMBLE_RESULT|SELFASSEMBLE[|]PASS" OR
    NOT _checkpoint_hash STREQUAL _retained_checkpoint_hash OR
    NOT _checkpoint_binary_hash STREQUAL _retained_binary_hash OR NOT _stage_owner STREQUAL "owned elsewhere")
  message(FATAL_ERROR "Checkpoint refusal did not preserve both last-good outputs before encoding\n${_status}\n${_out}\n${_err}")
endif()
file(REMOVE "${_checkpoint}.llrxc-stage/other-owner")
file(REMOVE_RECURSE "${_checkpoint}.llrxc-stage")

# The all-capability composition retains the same logical source name and
# produces the same complete image as separate rich cleanup and physical L2.
file(MAKE_DIRECTORY "${_checkpoint_root}/all-rich")
set(_all_checkpoint "${_checkpoint_root}/all-rich/source.rxas")
set(_all_options all 1000000 67108864 5000000)
set(_all_combined "${_checkpoint_root}/all-combined.rxbin")
set(_all_split "${_checkpoint_root}/all-split.rxbin")
execute_process(COMMAND ${_worker_command} "${_source}" "${_checkpoint_root}/all-off.rxbin" shared ${_all_options} --checkpoint "${_all_checkpoint}"
  RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
if(NOT _status STREQUAL "0" OR NOT _out MATCHES "SELFASSEMBLE[|]PASS" OR NOT _err STREQUAL "" OR NOT EXISTS "${_all_checkpoint}")
  message(FATAL_ERROR "All-capability checkpoint failed\n${_status}\n${_out}\n${_err}")
endif()
execute_process(COMMAND ${_worker_command} "${_source}" "${_all_combined}" shared2 ${_all_options}
  RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
if(NOT _status STREQUAL "0" OR NOT _out MATCHES "SELFASSEMBLE[|]PASS" OR NOT _err STREQUAL "" OR
    NOT _out MATCHES "SELFASSEMBLE_SHARED_LIMITS[|]engine=current[|]capabilities=all[|][^\n]*encoding.level=2" OR
    NOT _out MATCHES "SELFASSEMBLE_ENCODING_TIMING[|]physical_level2_receive_us=" OR
    NOT _out MATCHES "[|]optimization_work=[1-9][0-9]*[|]")
  message(FATAL_ERROR "Combined rich cleanup and physical level 2 failed\n${_status}\n${_out}\n${_err}")
endif()
execute_process(COMMAND ${_worker_command} "${_all_checkpoint}" "${_all_split}" 2
  RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
if(NOT _status STREQUAL "0" OR NOT _out MATCHES "SELFASSEMBLE[|]PASS" OR NOT _err STREQUAL "")
  message(FATAL_ERROR "Separate physical level 2 failed\n${_status}\n${_out}\n${_err}")
endif()
file(SHA256 "${_all_combined}" _all_combined_hash)
file(SHA256 "${_all_split}" _all_split_hash)
if(NOT _all_combined_hash STREQUAL _all_split_hash)
  message(FATAL_ERROR "All-capability composition changed the same-name level 2 image")
endif()
execute_process(COMMAND "${VM}" --no-autoload "${_all_combined}"
  RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
string(REPLACE "\r\n" "\n" _out "${_out}")
if(NOT _status STREQUAL "0" OR NOT _out STREQUAL "42\n" OR NOT _err STREQUAL "")
  message(FATAL_ERROR "All-capability composition changed the independent value 42\n${_status}\n${_out}\n${_err}")
endif()
# The research worker shares one cumulative effort grant. The source can
# always run with zero optional work, and a complete grant matches shared2.
set(_bounded_high "${_checkpoint_root}/bounded-high.rxbin")
set(_bounded_low "${_checkpoint_root}/bounded-low.rxbin")
execute_process(COMMAND ${_worker_command} "${_source}" "${_bounded_high}" bounded2
  2000000 268435456 1000000 134217728 5000000
  RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
if(NOT _status STREQUAL "0" OR NOT _out MATCHES "SELFASSEMBLE[|]PASS" OR NOT _err STREQUAL "" OR
    NOT _out MATCHES "SELFASSEMBLE_EFFORT_PHYSICAL[|][^\n]*[|]status=complete" OR
    NOT _out MATCHES "SELFASSEMBLE_EFFORT_RESULT[|][^\n]*[|]status=complete")
  message(FATAL_ERROR "Complete optional effort did not qualify\n${_status}\n${_out}\n${_err}")
endif()
file(SHA256 "${_bounded_high}" _bounded_high_hash)
if(NOT _bounded_high_hash STREQUAL _all_combined_hash)
  message(FATAL_ERROR "Complete optional effort changed the independently checked all-group level-2 image")
endif()
execute_process(COMMAND ${_worker_command} "${_source}" "${_bounded_low}" bounded2 0 0 0 0 5000000
  RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
if(NOT _status STREQUAL "0" OR NOT _out MATCHES "SELFASSEMBLE[|]PASS" OR NOT _err STREQUAL "" OR
    NOT _out MATCHES "SELFASSEMBLE_EFFORT_RICH[|][^\n]*[|]status=partial[|]stop=work[|]edits=0" OR
    NOT _out MATCHES "SELFASSEMBLE_EFFORT_PHYSICAL[|][^\n]*[|]status=partial-work[|]edits=0[|]grant.work=0[|]grant.bytes=0" OR
    NOT _out MATCHES "SELFASSEMBLE_EFFORT_RESULT[|][^\n]*[|]status=partial[|]work=0[|]bytes=0")
  message(FATAL_ERROR "Zero optional effort failed to disclose its two stops\n${_status}\n${_out}\n${_err}")
endif()
execute_process(COMMAND "${VM}" --no-autoload "${_bounded_low}"
  RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
string(REPLACE "\r\n" "\n" _out "${_out}")
if(NOT _status STREQUAL "0" OR NOT _out STREQUAL "42\n" OR NOT _err STREQUAL "")
  message(FATAL_ERROR "Zero optional effort changed the independent value 42\n${_status}\n${_out}\n${_err}")
endif()
# Invalid input remains a real refusal, even with an advisory work threshold.
file(SHA256 "${_destination}" _before_invalid)
file(WRITE "${_source}" "main() .locals=0\nmadeup\n")
execute_process(COMMAND "${COMMAND_FILE}" --opt-level 1 --opt-work 1 -o "${_destination}" "${_source}"
  RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
file(SHA256 "${_destination}" _after_invalid)
if(NOT _status STREQUAL "1" OR NOT _before_invalid STREQUAL _after_invalid)
  message(FATAL_ERROR "Invalid input did not preserve the last complete image\n${_status}\n${_out}\n${_err}")
endif()
# Diagnostic-only r0 never creates a proof use. OFF retains its event; optional
# physical levels omit it while keeping source position and ordinary SAY7.
# Unused literal-pool entries are permitted, so whole-image equality is not an
# oracle for metadata omission.
set(_trace_source "${WORK}/trace-policy.rxas")
file(WRITE "${_trace_source}" "main() .locals=2\n.srcstep 1 1 17 \"trace.crexx\" 1 1 8 \"say 7\"\nload r0,99\n.traceevent \"V\" 4 \"R\" \"I\" \"r\" 0 1 1 0 \"diagnostic\" \"\"\nload r1,7\nitos r1\nsay r1\nret 0\n")
foreach(_level RANGE 0 2)
  set(_trace_image "${WORK}/trace-policy-${_level}.rxbin")
  execute_process(COMMAND "${COMMAND_FILE}" --opt-level "${_level}" -o "${_trace_image}" "${_trace_source}"
    RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  if(NOT _status STREQUAL "0")
    message(FATAL_ERROR "TRACE policy assembly level ${_level} failed\n${_out}\n${_err}")
  endif()
  set(_trace_dump "${WORK}/trace-policy-${_level}.rxas")
  execute_process(COMMAND "${RXDAS}" -p -o "${_trace_dump}" "${_trace_image}"
    RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  if(NOT _status STREQUAL "0")
    message(FATAL_ERROR "TRACE policy disassembly failed\n${_out}\n${_err}")
  endif()
  file(READ "${_trace_dump}" _text)
  if(NOT _text MATCHES "\\.srcstep[ \t]+" OR NOT _text MATCHES "say[ \t]+r[0-9]+" OR
      (_level EQUAL 0 AND NOT _text MATCHES "\\.traceevent[ \t]+") OR
      (_level GREATER 0 AND _text MATCHES "\\.traceevent[ \t]+"))
    message(FATAL_ERROR "TRACE policy/source provenance level ${_level}\n${_text}")
  endif()
  execute_process(COMMAND "${VM}" --no-autoload "${_trace_image}"
    RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  string(REPLACE "\r\n" "\n" _out "${_out}")
  if(NOT _status STREQUAL "0" OR NOT _out STREQUAL "7\n")
    message(FATAL_ERROR "TRACE policy ordinary output level ${_level}\n${_status}\n${_out}\n${_err}")
  endif()
endforeach()
message(STATUS "RXAS_FAST_SERVICE|PASS")
