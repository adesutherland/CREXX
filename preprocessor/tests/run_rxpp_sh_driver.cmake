# Exercise the real editor transport. A parser that dies after accepting the
# initial request must fail the driver before it can print a placeholder AST.
file(MAKE_DIRECTORY "${WORK}")
file(WRITE "${WORK}/input.rxpp" "say 1\n")
file(WRITE "${WORK}/probe" "")
file(WRITE "${WORK}/broken" [=[#!/usr/bin/env node
const fs = require('node:fs')
function read(n) {
  const buf=Buffer.alloc(n)
  for(let at=0; at<n;){
    const count=fs.readSync(0,buf,at,n-at,null)
    if(!count)process.exit(4)
    at+=count
  }
  return buf.toString()
}
function request(){
  return read(parseInt(read(8),16))
}
if(request()!=='C|EP')process.exit(2)
fs.writeSync(1,'00000002C|')
if(!request().startsWith('I|'))process.exit(3)
fs.writeFileSync('probe','request received')
process.exit(7)
]=])
file(CHMOD "${WORK}/broken" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
execute_process(
    COMMAND "${PARSER_TESTER_BIN}" -q -p "${WORK}/broken" -s "${WORK}/input.rxpp" "${DUMP_AST_FILE}"
    WORKING_DIRECTORY "${WORK}"
    OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE result)
file(READ "${WORK}/probe" probe)
if(NOT probe STREQUAL "request received" OR NOT result STREQUAL "1" OR
   NOT err MATCHES "Parser failed before completing the editor request" OR out MATCHES "Node: type=")
    message(FATAL_ERROR "Lost parser was not handled correctly (${probe}, ${result}):\n${out}\n${err}")
endif()

# Delay RXPP inside a real request, after the editor handshake. This crosses
# both former deadlines (10s per request and the 20s Unix alarm). The same
# token assertions must still pass. The marker prevents a skipped delay.
file(WRITE "${WORK}/delayed" [=[#!/bin/sh
set -e
sleep 21
printf ready > "$RXPP_PROBE"
exec "$REAL_RXPP" "$@"
]=])
file(CHMOD "${WORK}/delayed" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
set(ENV{REAL_RXPP} "${RXPP_BIN}")
set(ENV{RXPP_PROBE} "${WORK}/probe")
set(RXPP_BIN "${WORK}/delayed")
include("${CMAKE_CURRENT_LIST_DIR}/run_rxpp_sh_tokens.cmake")
file(READ "${WORK}/probe" probe)
if(NOT probe STREQUAL "ready")
    message(FATAL_ERROR "Delayed RXPP was not invoked")
endif()
