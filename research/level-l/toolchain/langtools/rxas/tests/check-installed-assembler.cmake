# Install only the packed promoted command owner; no native assembler, source
# compiler or library tree is present in this space-containing consumer prefix.
file(MAKE_DIRECTORY "${WORK}")
string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef nonce)
set(prefix "${WORK}/command prefix-${nonce}")
set(library_prefix "${WORK}/library prefix-${nonce}")
set(install_args --install "${COMMAND_BUILD}" --prefix "${prefix}")
if(NOT CONFIG STREQUAL "")
  list(APPEND install_args --config "${CONFIG}")
endif()
get_filename_component(command_name "${COMMAND_FILE}" NAME)
file(SHA256 "${COMMAND_FILE}" expected)
foreach(attempt RANGE 1 2)
  execute_process(COMMAND "${CMAKE_COMMAND}" ${install_args}
    RESULT_VARIABLE result OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr)
  if(NOT result EQUAL 0)
    message(FATAL_ERROR "promoted assembler install failed (${result}): ${stdout}\n${stderr}")
  endif()
  file(SHA256 "${prefix}/bin/${command_name}" actual)
  if(NOT expected STREQUAL actual)
    message(FATAL_ERROR "installed assembler differs from the prepared command")
  endif()
  execute_process(COMMAND "${VM}" "${CHECKER}" "${LIBRARY}" "${RXFS}" -a
      --root "${ROOT}" --build "${BUILD}" --here "${HERE}"
      --work "${WORK}/consumer" --installed "${prefix}"
    RESULT_VARIABLE result OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr)
  if(NOT result EQUAL 0 OR NOT stdout MATCHES "RXAS_OFF_INSTALLED[|]PASS")
    message(FATAL_ERROR "installed assembler consumer failed (${result}): ${stdout}\n${stderr}")
  endif()
  message("${stdout}")

  # Install the selected SDK/tool owners without building a product tree.
  # Bootstrap tools build the tiny client; every imported/linked image and
  # its dependencies come from this installed prefix.
  foreach(owner lib/rxfnsb lib/rxfnsl langtools/common)
    set(library_install --install "${BUILD}/${owner}" --prefix "${library_prefix}")
    if(NOT CONFIG STREQUAL "")
      list(APPEND library_install --config "${CONFIG}")
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" ${library_install}
      RESULT_VARIABLE result OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr)
    if(NOT result EQUAL 0)
      message(FATAL_ERROR "assembler library install failed (${result}): ${stdout}\n${stderr}")
    endif()
  endforeach()
  execute_process(COMMAND "${VM}" "${CHECKER}" "${LIBRARY}" "${RXFS}" -a
      --root "${ROOT}" --build "${BUILD}" --here "${HERE}"
      --work "${WORK}/consumer" --installed-library "${library_prefix}"
    RESULT_VARIABLE result OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr)
  if(NOT result EQUAL 0 OR NOT stdout MATCHES "RXAS_OFF_SERVICE_INSTALLED[|]PASS"
      OR NOT stdout MATCHES "RXAS_FAST_SERVICE_INSTALLED[|]PASS")
    message(FATAL_ERROR "installed assembler library consumer failed (${result}): ${stdout}\n${stderr}")
  endif()
  message("${stdout}")
endforeach()
file(REMOVE_RECURSE "${prefix}" "${library_prefix}")
message("RXAS_OFF_PANEL|PASS")
