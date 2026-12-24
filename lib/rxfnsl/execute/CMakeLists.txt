cmake_minimum_required(VERSION 3.24)

# Execution is optional and absent from grammar bootstrap/static targets.
set_property(GLOBAL PROPERTY RXFNSL_EXECUTE_SELECTORS llirexecute)
set(_imports "${CMAKE_CURRENT_BINARY_DIR}/imports")
crexx_add_import_root(rxfnsl_execute_imports DIRECTORY "${_imports}"
  OUTPUT_VARIABLE _import_files
  FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl-analysis.rxbin"
  DEPENDS library rxfnsl rxfnsl_analysis)
set(_flags)
if(CREXX_LEVEL_L_NOOPT)
  list(APPEND _flags -n)
endif()
crexx_add_fixture_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/llirexecute.rxbin"
  COMMAND $<TARGET_FILE:rxc-b> ${_flags} -x --no-exe-import -i "${_imports}"
    -o llirexecute "${CMAKE_CURRENT_SOURCE_DIR}/llirexecute.crexx"
  COMMAND $<TARGET_FILE:rxas> ${_flags} llirexecute
  DEPENDS rxc-b rxas rxfnsl_execute_imports ${_import_files}
    "${CMAKE_CURRENT_SOURCE_DIR}/llirexecute.crexx"
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
set(_control "${CMAKE_CURRENT_BINARY_DIR}/execute.ctl")
set(_link_root "${CMAKE_CURRENT_BINARY_DIR}/linked")
set(_link_image "${_link_root}/rxfnsl-execute.rxbin")
set(_publish_image "${CMAKE_BINARY_DIR}/bin/rxfnsl-execute.rxbin")
set(_publish_temp "${_publish_image}.tmp-$<CONFIG>")
file(GENERATE OUTPUT "${_control}" CONTENT
  "INPUT ${CMAKE_CURRENT_BINARY_DIR}/llirexecute.rxbin\nINCLUDE llirexecute\nPRESERVE INLINE\nOUTPUT ${_link_root}/rxfnsl-execute\n")
crexx_add_fixture_command(OUTPUT "${_link_image}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${_link_root}"
  COMMAND $<TARGET_FILE:rxlink> -c "${_control}"
  DEPENDS rxlink "${CMAKE_CURRENT_BINARY_DIR}/llirexecute.rxbin" "${_control}" VERBATIM)
# Binary discovery can hold an older image open while this package rebuilds.
# Mirror the Classic/classlib publication owner: finish privately, then rename
# a non-importable stage so readers and failed producers retain a whole image.
add_custom_command(OUTPUT "${_publish_image}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin"
  COMMAND ${CMAKE_COMMAND} -E copy "${_link_image}" "${_publish_temp}"
  COMMAND ${CMAKE_COMMAND} "-DINPUT=${_publish_temp}" "-DOUTPUT=${_publish_image}"
    -P "${CREXX_PUBLISH_SCRIPT}"
  DEPENDS "${_link_image}" "${CREXX_PUBLISH_SCRIPT}" VERBATIM)
add_custom_target(rxfnsl_execute ALL DEPENDS "${_publish_image}")
add_custom_target(rxfnsl_execute_members DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/llirexecute.rxbin")
add_dependencies(rxfnsl_execute_members rxfnsl_execute)
crexx_install_bytecode(rxfnsl_execute "${_publish_image}")
