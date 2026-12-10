cmake_minimum_required(VERSION 3.24)

# Neutral analyses/transforms are separate: grammar bootstrap selects only core.
set(_modules llgraphobserve llirgraph llirssa llirssair llireffects llirinline)
set_property(GLOBAL PROPERTY RXFNSL_ANALYSIS_SELECTORS "${_modules}")
set(_imports "${CMAKE_CURRENT_BINARY_DIR}/imports")
crexx_add_import_root(rxfnsl_analysis_imports DIRECTORY "${_imports}"
  OUTPUT_VARIABLE _import_files
  FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
  DEPENDS library rxfnsl)
set(_flags)
if(CREXX_LEVEL_L_NOOPT)
  list(APPEND _flags -n)
endif()
set(_bins)
foreach(_module IN LISTS _modules)
  if(_module STREQUAL "llirinline")
    set(_source "${CMAKE_SOURCE_DIR}/lib/rxfnsl/analysis/llirinline.crexx")
  else()
    set(_source "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx")
  endif()
  set(_deps)
  if(_module STREQUAL "llirgraph")
    list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/llgraphobserve.rxbin")
  endif()
  if(_module STREQUAL "llireffects" OR _module STREQUAL "llirssa")
    list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/llirgraph.rxbin")
  endif()
  if(_module STREQUAL "llirssair")
    list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/llirgraph.rxbin" "${CMAKE_CURRENT_BINARY_DIR}/llirssa.rxbin")
  endif()
  crexx_add_fixture_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin"
    COMMAND $<TARGET_FILE:rxc> ${_flags} -x --no-exe-import
      -i "${_imports};${CMAKE_CURRENT_BINARY_DIR}" -o "${_module}" "${_source}"
    COMMAND $<TARGET_FILE:rxas> ${_flags} "${_module}"
    DEPENDS rxc rxas rxfnsl_analysis_imports ${_import_files} ${_deps} "${_source}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
  list(APPEND _bins "${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin")
endforeach()
set(_control "${CMAKE_CURRENT_BINARY_DIR}/analysis.ctl")
set(_link_root "${CMAKE_CURRENT_BINARY_DIR}/linked")
set(_link_image "${_link_root}/rxfnsl-analysis.rxbin")
set(_publish_image "${CMAKE_BINARY_DIR}/bin/rxfnsl-analysis.rxbin")
set(_publish_temp "${CMAKE_CURRENT_BINARY_DIR}/publish/rxfnsl-analysis.rxbin.tmp")
file(GENERATE OUTPUT "${_control}" CONTENT
  "INPUT ${CMAKE_CURRENT_BINARY_DIR}/llgraphobserve.rxbin\nINPUT ${CMAKE_CURRENT_BINARY_DIR}/llirgraph.rxbin\nINPUT ${CMAKE_CURRENT_BINARY_DIR}/llirssa.rxbin\nINPUT ${CMAKE_CURRENT_BINARY_DIR}/llirssair.rxbin\nINPUT ${CMAKE_CURRENT_BINARY_DIR}/llireffects.rxbin\nINPUT ${CMAKE_CURRENT_BINARY_DIR}/llirinline.rxbin\nINCLUDE llgraphobserve\nINCLUDE llirgraph\nINCLUDE llirssa\nINCLUDE llirssair\nINCLUDE llireffects\nINCLUDE llirinline\nPRESERVE INLINE\nOUTPUT ${_link_root}/rxfnsl-analysis\n")
crexx_add_fixture_command(OUTPUT "${_link_image}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${_link_root}"
  COMMAND $<TARGET_FILE:rxlink> -c "${_control}"
  DEPENDS rxlink ${_bins} "${_control}" VERBATIM)
add_custom_command(OUTPUT "${_publish_image}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/publish"
  COMMAND ${CMAKE_COMMAND} -E copy "${_link_image}" "${_publish_temp}"
  COMMAND ${CMAKE_COMMAND} -E rename "${_publish_temp}" "${_publish_image}"
  DEPENDS "${_link_image}" VERBATIM)
add_custom_target(rxfnsl_analysis ALL DEPENDS "${_publish_image}")
crexx_install_bytecode(rxfnsl_analysis "${_publish_image}")

if(BUILD_TESTING AND TARGET rxbvm)
  set(_policy_source "${CMAKE_CURRENT_SOURCE_DIR}/../../../langtools/tests/library/ts_llirssa_policy.crexx")
  set(_policy_stem "${CMAKE_CURRENT_BINARY_DIR}/ts_llirssa_policy")
  crexx_add_fixture_command(OUTPUT "${_policy_stem}.rxbin"
    BYPRODUCTS "${_policy_stem}.rxas"
    COMMAND $<TARGET_FILE:rxc> ${_flags} -x --no-exe-import
      -i "${_imports};${CMAKE_CURRENT_BINARY_DIR}" -o "${_policy_stem}" "${_policy_source}"
    COMMAND $<TARGET_FILE:rxas> ${_flags} "${_policy_stem}"
    DEPENDS rxc rxas rxfnsl_analysis_imports ${_import_files} ${_bins} "${_policy_source}" VERBATIM)
  add_custom_target(rxfnsl_persistent_policy_fixture DEPENDS "${_policy_stem}.rxbin")
  add_test(NAME llirssa_persistent_policy_rxbvm COMMAND ${CMAKE_COMMAND}
    "-DVM=$<TARGET_FILE:rxbvm>" "-DFIXTURE=${_policy_stem}.rxbin" "-DSOURCE=${_policy_source}"
    "-DANALYSIS=${_publish_image}" "-DCORE=${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
    "-DLIBRARY=${CMAKE_BINARY_DIR}/bin/library.rxbin"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/../../../langtools/tests/library/check-persistent-policy.cmake")
  set_tests_properties(llirssa_persistent_policy_rxbvm PROPERTIES
    TIMEOUT 30 LABELS "level-l;analysis;component")
  crexx_register_test_prep_targets(TESTS llirssa_persistent_policy_rxbvm
    TARGETS rxfnsl_persistent_policy_fixture rxfnsl_analysis rxbvm)
  crexx_finalize_directory_qa_tiers()
endif()
