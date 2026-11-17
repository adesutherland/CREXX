cmake_minimum_required(VERSION 3.24)
foreach(_required IN ITEMS VM CLIENT PROVIDER COMMAND_FILE RXDAS WORK)
  if(NOT DEFINED ${_required} OR "${${_required}}" STREQUAL "")
    message(FATAL_ERROR "Missing ${_required}")
  endif()
endforeach()
file(MAKE_DIRECTORY "${WORK}")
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
file(READ "${_destination}" _retained)
if(NOT _status STREQUAL "1" OR NOT _out MATCHES ": limit[|]" OR NOT _retained STREQUAL "last-good")
  message(FATAL_ERROR "CLI optimizer refusal did not preserve last-good output\n${_status}\n${_out}\n${_err}")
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
