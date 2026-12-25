cmake_minimum_required(VERSION 3.24)

# Neutral analyses/transforms are separate: grammar bootstrap selects only core.
include("${CMAKE_CURRENT_LIST_DIR}/../Selectors.cmake")
get_property(_modules GLOBAL PROPERTY RXFNSL_ANALYSIS_SELECTORS)
set(_imports "${CMAKE_CURRENT_BINARY_DIR}/imports")
crexx_add_import_root(${_stage_prefix}rxfnsl_analysis_imports DIRECTORY "${_imports}"
  OUTPUT_VARIABLE _import_files
  FILES "${_stage_bin}/library.rxbin" "${_stage_bin}/rxfnsl.rxbin"
  DEPENDS ${_stage_prefix}library ${_stage_prefix}rxfnsl)
set(_flags)
if(CREXX_LEVEL_L_NOOPT)
  list(APPEND _flags -n)
endif()
set(_bins)
set(_control_inputs "")
set(_control_includes "")
foreach(_module IN LISTS _modules)
  set(_source "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx")
  set(_deps)
  set(_include "${_imports}")
  if(_module STREQUAL "llireffects")
    list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/llirgraph.rxbin")
  endif()
  crexx_member_imports(${_stage_prefix}rxfnsl_analysis _include _deps)
  crexx_add_fixture_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin"
    COMMAND $<TARGET_FILE:rxc-b> ${_flags} -x --no-exe-import
      -i "${_include}" -o "${_module}" "${_source}"
    COMMAND $<TARGET_FILE:rxas> ${_flags} "${_module}"
    DEPENDS rxc-b rxas ${_stage_prefix}rxfnsl_analysis_imports ${_import_files} ${_deps} "${_source}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
  list(APPEND _bins "${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin")
  string(APPEND _control_inputs "INPUT ${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin\n")
  string(APPEND _control_includes "INCLUDE ${_module}\n")
endforeach()
set(_control "${CMAKE_CURRENT_BINARY_DIR}/analysis.ctl")
set(_link_root "${CMAKE_CURRENT_BINARY_DIR}/linked")
set(_link_image "${_link_root}/rxfnsl-analysis.rxbin")
set(_publish_image "${_stage_bin}/rxfnsl-analysis.rxbin")
set(_publish_temp "${_publish_image}.tmp-$<CONFIG>")
file(GENERATE OUTPUT "${_control}" CONTENT
  "${_control_inputs}${_control_includes}PRESERVE INLINE\nOUTPUT ${_link_root}/rxfnsl-analysis\n")
crexx_add_fixture_command(OUTPUT "${_link_image}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${_link_root}"
  COMMAND $<TARGET_FILE:rxlink> -c "${_control}"
  DEPENDS rxlink ${_bins} "${_control}" VERBATIM)
add_custom_command(OUTPUT "${_publish_image}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${_stage_bin}"
  COMMAND ${CMAKE_COMMAND} -E copy "${_link_image}" "${_publish_temp}"
  COMMAND ${CMAKE_COMMAND} "-DINPUT=${_publish_temp}" "-DOUTPUT=${_publish_image}"
    -P "${CREXX_PUBLISH_SCRIPT}"
  DEPENDS "${_link_image}" "${CREXX_PUBLISH_SCRIPT}" VERBATIM)
add_custom_target(${_stage_prefix}rxfnsl_analysis ALL DEPENDS "${_publish_image}")
if(NOT CREXX_BOOTSTRAP_PRODUCERS)
  add_custom_target(rxfnsl_analysis_members DEPENDS ${_bins})
  add_dependencies(rxfnsl_analysis_members rxfnsl_analysis)
  crexx_install_bytecode(${_stage_prefix}rxfnsl_analysis "${_publish_image}")
endif()
