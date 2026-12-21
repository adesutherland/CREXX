if(NOT DEFINED RXAS_SOURCE OR NOT EXISTS "${RXAS_SOURCE}")
  message(FATAL_ERROR "optimized HTTP policy RXAS was not provided")
endif()

function(check_accepted_client image definition)
  file(READ "${image}" rxas)
  string(FIND "${rxas}" "if _scenario = 2 then do" scenario_start)
  string(FIND "${rxas}" "if _scenario = 3 then do" scenario_end)
  if(scenario_start LESS 0 OR scenario_end LESS_EQUAL scenario_start)
    message(FATAL_ERROR "could not isolate the scenario-2 reassignment proof in ${image}")
  endif()

  math(EXPR scenario_length "${scenario_end} - ${scenario_start}")
  string(SUBSTRING "${rxas}" ${scenario_start} ${scenario_length} scenario_body)
  string(REGEX MATCH "[\r\n][ \t]+${definition}" accept_match "${scenario_body}")
  if(NOT accept_match)
    message(FATAL_ERROR "scenario-2 socket reassignment lost its accept result in ${image}")
  endif()
  set(accepted_client "${CMAKE_MATCH_1}")

  if(NOT scenario_body MATCHES
     "call[0-9]*[ \t]+[^\n]*read_request\\(\\),${accepted_client}([\r\n]|$)")
    message(FATAL_ERROR
      "read_request did not consume the reaching source ${accepted_client}:\n${scenario_body}")
  endif()
  message(STATUS "read_request consumes the accepted client ${accepted_client} in ${image}")
endfunction()

# Check the actual HTTP policy build, then exercise the skipped-copy
# fixed point that occurs only when SOCKETACCEPT has a C inline body.
check_accepted_client("${RXAS_SOURCE}" "call1[ \t]+(r[0-9]+),rxsocket\\.socketaccept\\(\\),")
include("${CMAKE_CURRENT_LIST_DIR}/LegacyInlineFixture.cmake")
crexx_legacy_inline_imports(inline_imports
  MODULES rxfnsb/rexx/rxsocket
  LIBRARIES "${IMPORT_DIR}/library.rxbin" "${IMPORT_DIR}/classlib.rxbin"
            "${IMPORT_DIR}/rxfnsg.rxbin")
execute_process(
  COMMAND "${RXC}" -x --no-exe-import -i "${inline_imports}"
          -o "${WORK}/policy" "${SOURCE}"
  WORKING_DIRECTORY "${WORK}"
  COMMAND_ERROR_IS_FATAL ANY)
check_accepted_client("${WORK}/policy.rxas" "sockaccept[ \t]+(r[0-9]+),")
