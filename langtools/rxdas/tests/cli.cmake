# CLI, graph, constant pool and code listings against handwritten inputs.
cmake_minimum_required(VERSION 3.24)
file(MAKE_DIRECTORY "${WORK}/search")

function(run_ok var)
  execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${WORK}"
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE diagnostic)
  if(NOT status EQUAL 0 OR NOT diagnostic STREQUAL "")
    message(FATAL_ERROR "${ARGN} returned ${status} ${diagnostic}")
  endif()
  set(${var} "${output}" PARENT_SCOPE)
endfunction()

function(expect_error pattern)
  execute_process(COMMAND "${CANDIDATE}" ${ARGN} WORKING_DIRECTORY "${WORK}"
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE diagnostic)
  if(status EQUAL 0 OR NOT output STREQUAL "" OR NOT diagnostic MATCHES "^ERROR: .*${pattern}")
    message(FATAL_ERROR "${ARGN} returned ${status} ${diagnostic}")
  endif()
endfunction()

foreach(flag -h -? --help -c --license -v --version)
  run_ok(text "${CANDIDATE}" "${flag}")
  if(NOT text MATCHES "cREXX|crexx-")
    message(FATAL_ERROR "Missing identification for ${flag}")
  endif()
endforeach()
expect_error("Invalid argument" --unknown)
expect_error("Missing input file" -g)
expect_error("after -l" -l)
expect_error("after -o" -o)
expect_error("encoding" -E unknown)
expect_error("Unexpected Arguments" a b)
expect_error("opening file" nonexistent)
file(WRITE "${WORK}/empty.rxbin" "")
file(WRITE "${WORK}/bad.rxbin" "cReXx008")
file(WRITE "${WORK}/truncated.rxbin" "cReXx009")
expect_error("empty file" empty)
expect_error("reading file" bad)
expect_error("reading file" truncated)

# Halfway binary64 values round to an even final digit on either side.
file(WRITE "${WORK}/ties.rxas" [=[.globals=0
main() .locals=2
  load r1,140737488355328.125
  load r1,140737488355328.375
  load r1,-0.0
  ret 0
]=])
run_ok(text "${RXAS}" -n -o search/ties ties.rxas)
run_ok(text "${CANDIDATE}" -l "search" -E UTF-8 -o result ties)
file(READ "${WORK}/result.rxas" result)
foreach(number 140737488355328.12 140737488355328.38 -0.0)
  string(FIND "${result}" "load r1,${number} " at)
  if(at LESS 0)
    message(FATAL_ERROR "Missing exact binary64 rendering ${number}")
  endif()
endforeach()

run_ok(text "${RXAS}" -n -o features "${CMAKE_CURRENT_LIST_DIR}/../../../assembler/tests/features.rxas")
function(expect_listing image)
  run_ok(actual "${CANDIDATE}" -p -g "${image}.rxbin")
  foreach(fragment IN LISTS ARGN)
    string(FIND "${actual}" "${fragment}" at)
    if(at LESS 0)
      message(FATAL_ERROR "Missing ${fragment} in listing of ${image}")
    endif()
  endforeach()
endfunction()
expect_listing("${FIXTURES}/tests_disassembler_roundtrip"
    "RXBIN 009 GRAPH" [=[STRING "hello"]=] [=[DECIMAL "12.5"]=] "FLOAT 1.5"
    "EXPOSED-REG g0 <-> as disassembler_roundtrip.shared"
    "EXPOSED-PROC helper() --> as disassembler_roundtrip.helper"
    "META-INLINE" [=[.meta "disassembler_roundtrip.helper"=".inline" "I4]=]
    [=[.srcstep 1 1 17 "tests_disassembler_roundtrip.rexx"]=]
    [=[.meta "disassembler_roundtrip.box.value"="b" ".string" .attr 1]=]
    [=[.meta "disassembler_roundtrip.shape"="method" "describe" ".string" "" .member]=]
    [=[.meta "disassembler_roundtrip.box"="disassembler_roundtrip.shape" .implements]=]
    [=[.meta "disassembler_roundtrip.main.answer"="b" ".string" "forty-two"]=])
expect_listing("${FIXTURES}/tests_disassembler_imported"
    "EXPOSED-PROC word() <-- as rxfnsb.word" "word() .expose=rxfnsb.word" ".provider.optional")
expect_listing("${FIXTURES}/tests_jump_table_rexx_strings" ".jtable " ".jcase " " jumpr " " jumpn ")
expect_listing("${WORK}/search/ties" "FLOAT 140737488355328.12" "FLOAT -0.0")

# Concat is an RXBIN wire property. A later bad header must not publish the
# already decoded prefix, either to a file or to standard output.
foreach(tail features bad)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E cat search/ties.rxbin "${tail}.rxbin"
    WORKING_DIRECTORY "${WORK}" OUTPUT_FILE "${WORK}/multiple.rxbin" COMMAND_ERROR_IS_FATAL ANY)
  if(tail STREQUAL "bad")
    expect_error("reading file" multiple)
    expect_error("reading file" -o result.rxas multiple)
    file(READ "${WORK}/result.rxas" after)
    if(NOT after STREQUAL result)
      message(FATAL_ERROR "Failed decode replaced the previous result")
    endif()
  else()
    run_ok(text "${CANDIDATE}" multiple)
    if(NOT text MATCHES "140737488355328.12" OR NOT text MATCHES "nan\\(fff8000000001234\\)")
      message(FATAL_ERROR "Concatenated image or NaN payload differs")
    endif()
  endif()
endforeach()
