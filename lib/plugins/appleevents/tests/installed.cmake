execute_process(COMMAND "${CMAKE_COMMAND}" --install "${WORK}" --prefix "${WORK}/stage"
  COMMAND_ERROR_IS_FATAL ANY)
foreach(artifact rxappleevents_address.rxbin rxappleevents.rxplugin contracts/rxappleevents.rxbin
    providers/rxappleevents.rxplugin providers/rxappleevents.a providers/rxappleevents.native.json)
  if(NOT EXISTS "${WORK}/stage/bin/${artifact}")
    message(FATAL_ERROR "Missing installed Apple Events file: ${artifact}")
  endif()
endforeach()
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "AE_PROVIDERS=${WORK}/stage/bin/providers" "AE_LIB=${WORK}/stage/bin"
  "AE_WORK=${WORK}/consumer" "${RUNNER_VM}" --provider-path "${TOOLS}/providers"
  "${RUNNER_BIN}" -a "${SOURCE}/tests/smoke.crexx"
  COMMAND_ERROR_IS_FATAL ANY)
