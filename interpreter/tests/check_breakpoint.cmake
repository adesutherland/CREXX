cmake_minimum_required(VERSION 3.24)

# The breakpoint handler sees the next PC, runs once, and resumes the SAY.
# METALOADDATA returns event kinds as character codes (86 = variable read V).
if(MODE STREQUAL "n")
    set(event "bp-event: 86\nbp-symbol: target")
elseif(MODE STREQUAL "O1")
    set(event "bp-event: none")
else()
    message(FATAL_ERROR "Unknown breakpoint assembly mode ${MODE}")
endif()
set(expected "bp-source: say 'target'\n${event}\nbreakpoint-tests-passed\ntarget\n")
execute_process(COMMAND "${VM}" --no-autoload "${IMAGE}"
    RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 15)
string(REPLACE "\r\n" "\n" out "${out}")
if(NOT status STREQUAL "0" OR NOT out STREQUAL expected OR NOT err STREQUAL "")
    message(FATAL_ERROR "${MODE} breakpoint result ${status}\nExpected:\n${expected}Observed:\n${out}${err}")
endif()
