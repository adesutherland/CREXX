cmake_minimum_required(VERSION 3.24)

# Neutral analyses/transforms are separate: grammar bootstrap selects only core.
set(_modules llgraphobserve llirgraph llirssa llirssair)
set(_imports "${CMAKE_CURRENT_BINARY_DIR}/imports")
crexx_add_import_root(rrxas_analysis_imports DIRECTORY "${_imports}"
  OUTPUT_VARIABLE _import_files
  FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
  DEPENDS library rxfnsl)
set(_flags)
if(CREXX_LEVEL_L_NOOPT)
  list(APPEND _flags -n)
endif()
set(_bins)
foreach(_module IN LISTS _modules)
  set(_source "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx")
  set(_deps)
  if(_module STREQUAL "llirgraph")
    list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/llgraphobserve.rxbin")
  endif()
  if(_module STREQUAL "llirssa")
    list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/llirgraph.rxbin")
  endif()
  if(_module STREQUAL "llirssair")
    list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/llirgraph.rxbin" "${CMAKE_CURRENT_BINARY_DIR}/llirssa.rxbin")
  endif()
  crexx_add_fixture_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin"
    COMMAND $<TARGET_FILE:rxc> ${_flags} -x --no-exe-import
      -i "${_imports};${CMAKE_CURRENT_BINARY_DIR}" -o "${_module}" "${_source}"
    COMMAND $<TARGET_FILE:rxas> ${_flags} "${_module}"
    DEPENDS rxc rxas rrxas_analysis_imports ${_import_files} ${_deps} "${_source}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
  list(APPEND _bins "${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin")
endforeach()
# These two production modules use the common graph interface.
list(APPEND _bins
  "${CMAKE_BINARY_DIR}/lib/rxfnsl/analysis/llireffects.rxbin"
  "${CMAKE_BINARY_DIR}/lib/rxfnsl/analysis/llirinline.rxbin")
rrxas_link_package(rrxas_analysis rxfnsl-research-analysis ${_bins})
add_dependencies(rrxas_analysis rxfnsl_analysis)

if(BUILD_TESTING AND TARGET rxbvm)
  set(_policy_source "${CMAKE_CURRENT_SOURCE_DIR}/../../../langtools/tests/library/ts_llirssa_policy.crexx")
  set(_policy_stem "${CMAKE_CURRENT_BINARY_DIR}/ts_llirssa_policy")
  crexx_add_fixture_command(OUTPUT "${_policy_stem}.rxbin"
    BYPRODUCTS "${_policy_stem}.rxas"
    COMMAND $<TARGET_FILE:rxc> ${_flags} -x --no-exe-import
      -i "${_imports};${CMAKE_CURRENT_BINARY_DIR}" -o "${_policy_stem}" "${_policy_source}"
    COMMAND $<TARGET_FILE:rxas> ${_flags} "${_policy_stem}"
    DEPENDS rxc rxas rrxas_analysis_imports ${_import_files} ${_bins} "${_policy_source}" VERBATIM)
  add_custom_target(rxfnsl_persistent_policy_fixture DEPENDS "${_policy_stem}.rxbin")
  add_test(NAME llirssa_persistent_policy_rxbvm COMMAND ${CMAKE_COMMAND}
    "-DVM=$<TARGET_FILE:rxbvm>" "-DFIXTURE=${_policy_stem}.rxbin" "-DSOURCE=${_policy_source}"
    "-DANALYSIS=${RRXAS_PACKAGE_DIR}/rxfnsl-research-analysis.rxbin" "-DCORE=${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
    "-DLIBRARY=${CMAKE_BINARY_DIR}/bin/library.rxbin"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/../../../langtools/tests/library/check-persistent-policy.cmake")
  set_tests_properties(llirssa_persistent_policy_rxbvm PROPERTIES
    TIMEOUT 30 LABELS "level-l;analysis;component")
  crexx_register_test_prep_targets(TESTS llirssa_persistent_policy_rxbvm
    TARGETS rxfnsl_persistent_policy_fixture rrxas_analysis rxbvm)
  crexx_finalize_directory_qa_tiers()
endif()
