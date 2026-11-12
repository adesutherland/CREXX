# Selector usage errors must precede source I/O or generation. The deliberately
# absent source keeps these three argument controls independent of a grammar.
cmake_minimum_required(VERSION 3.24)
function(reject expected)
  execute_process(COMMAND "${LEVEL_L}" records-selector-unused.rxl ${ARGN}
    OUTPUT_VARIABLE output ERROR_VARIABLE error RESULT_VARIABLE result)
  if(NOT result STREQUAL "2")
    message(FATAL_ERROR "Record selector returned ${result}, expected 2: ${output}${error}")
  endif()
  string(FIND "${output}${error}" "${expected}" found)
  if(found LESS 0)
    message(FATAL_ERROR "Missing selector diagnostic ${expected}: ${output}${error}")
  endif()
endfunction()
reject("LL_USAGE: --records requires canonical or compact" --records)
reject("LL_USAGE: record profile must be canonical or compact" --records invalid)
reject("LL_USAGE: repeated --records" --records compact --records canonical)
message(STATUS "RECORDS_SELECTOR|PASS")
