execute_process(COMMAND "${CMAKE_COMMAND}" --install "${WORK}" --prefix "${WORK}/stage"
  COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "AE_LIB=${WORK}/stage/bin"
  "AE_WORK=${WORK}/consumer" "${SOURCE}/run.sh" "${SOURCE}/tests/smoke.crexx"
  COMMAND_ERROR_IS_FATAL ANY)
