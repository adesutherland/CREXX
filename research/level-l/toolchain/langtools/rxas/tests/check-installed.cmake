# Install only this optional command owner, then exercise its packed closure.
# Native encoding/linking/execution remain ordinary prepared build tools.
file(MAKE_DIRECTORY "${WORK}")
set(prefix "${WORK}/prefix")
set(install_args --install "${COMMAND_BUILD}" --component ResearchRxas --prefix "${prefix}")
if(NOT CONFIG STREQUAL "")
  list(APPEND install_args --config "${CONFIG}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" ${install_args}
  RESULT_VARIABLE result OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "optional command install failed (${result}): ${stdout}\n${stderr}")
endif()
get_filename_component(command_name "${COMMAND_FILE}" NAME)
file(SHA256 "${COMMAND_FILE}" expected)
file(SHA256 "${prefix}/bin/${command_name}" actual)
if(NOT expected STREQUAL actual)
  message(FATAL_ERROR "installed optimizer differs from the prepared command")
endif()
execute_process(COMMAND "${PYTHON}" "${CHECKER}" --build "${BUILD}"
    --work "${WORK}/consumer" --installed "${prefix}"
  RESULT_VARIABLE result OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "installed optimizer consumer failed (${result}): ${stdout}\n${stderr}")
endif()
message("${stdout}")
