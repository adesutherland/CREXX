cmake_minimum_required(VERSION 3.24)

# Extract the owning native metadata once at build time, never in a request.
set_property(GLOBAL PROPERTY RXFNSL_RXAS_SELECTORS "llrxascatalog;llrxas;llrxbin;llrxgraph;llrxi1capsule;llrxi1splice;llrxlink")
if(NOT CREXX_BOOTSTRAP_PRODUCERS)
  add_executable(llrxascataloggen EXCLUDE_FROM_ALL
    "${CMAKE_SOURCE_DIR}/tools/generate-rxas-catalog.c"
    "${CMAKE_SOURCE_DIR}/binutils/include/opdata.c"
    "${CMAKE_SOURCE_DIR}/binutils/rxopmeta.c")
  target_include_directories(llrxascataloggen PRIVATE
    "${CMAKE_SOURCE_DIR}/binutils/include" "${CMAKE_SOURCE_DIR}/interpreter")
  target_link_libraries(llrxascataloggen PRIVATE rxbin)
  include("${CMAKE_SOURCE_DIR}/cmake/CrexxRxasCatalog.cmake")
  get_property(_catalog_inputs GLOBAL PROPERTY CREXX_RXAS_CATALOG_INPUTS)
  get_property(_fingerprint GLOBAL PROPERTY CREXX_RXAS_CATALOG_FINGERPRINT)
  target_compile_definitions(llrxascataloggen PRIVATE LL_RXAS_CATALOG_FINGERPRINT="${_fingerprint}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_catalog_inputs})
  if(BUILD_TESTING)
    add_executable(test_llrxascataloggen_no_tmpfile EXCLUDE_FROM_ALL
      "${CMAKE_SOURCE_DIR}/tools/tests/generate_rxas_catalog_no_tmpfile.c"
      "${CMAKE_SOURCE_DIR}/binutils/include/opdata.c"
      "${CMAKE_SOURCE_DIR}/binutils/rxopmeta.c")
    target_include_directories(test_llrxascataloggen_no_tmpfile PRIVATE
      "${CMAKE_SOURCE_DIR}/binutils/include" "${CMAKE_SOURCE_DIR}/interpreter")
    target_link_libraries(test_llrxascataloggen_no_tmpfile PRIVATE rxbin)
    target_compile_definitions(test_llrxascataloggen_no_tmpfile PRIVATE
      LL_RXAS_CATALOG_FINGERPRINT="${_fingerprint}")
    add_test(NAME llrxascataloggen_scratch
      COMMAND ${CMAKE_COMMAND}
        "-DGENERATOR=$<TARGET_FILE:llrxascataloggen>"
        "-DDENIED_GENERATOR=$<TARGET_FILE:test_llrxascataloggen_no_tmpfile>"
        "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/catalog scratch test"
        -P "${CMAKE_SOURCE_DIR}/tools/tests/check_rxas_catalog_scratch.cmake")
    set_tests_properties(llrxascataloggen_scratch PROPERTIES
      LABELS "unit;build;rxas;smoke" TIMEOUT 30)
    crexx_register_test_prep_targets(TESTS llrxascataloggen_scratch
      TARGETS llrxascataloggen test_llrxascataloggen_no_tmpfile)
    crexx_finalize_directory_qa_tiers()
  endif()
endif()
get_property(_catalog_inputs GLOBAL PROPERTY CREXX_RXAS_CATALOG_INPUTS)
set(_catalog "${CMAKE_CURRENT_BINARY_DIR}/llrxascatalog.crexx")
crexx_add_tool_command(OUTPUT "${_catalog}"
  COMMAND $<TARGET_FILE:llrxascataloggen> "${_catalog}"
  DEPENDS llrxascataloggen ${_catalog_inputs} VERBATIM)
if(CREXX_BOOTSTRAP_PRODUCERS)
  get_target_property(_library library-unlinked CREXX_SEED_INPUTS)
  set(_library_target library-unlinked)
else()
  set(_library "${_stage_bin}/library.rxbin")
  set(_library_target ${_stage_prefix}library)
endif()
set(_imports "${CMAKE_CURRENT_BINARY_DIR}/stage0-imports")
crexx_add_import_root(${_stage_prefix}rxfnsl_rxas_imports DIRECTORY "${_imports}"
  OUTPUT_VARIABLE _import_files FILES "${_library}" DEPENDS ${_library_target})
set(_flags)
if(CREXX_LEVEL_L_NOOPT)
  list(APPEND _flags -n)
endif()
set(_bins)
get_property(_modules GLOBAL PROPERTY RXFNSL_RXAS_SELECTORS)
foreach(_module IN LISTS _modules)
  set(_source "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx")
  set(_deps)
  set(_include "${_imports}")
  if(_module STREQUAL "llrxascatalog")
    set(_source "${_catalog}")
  else()
    list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/llrxascatalog.rxbin")
    if(_module STREQUAL "llrxbin")
      # The codec uses VM byte primitives and the generated catalogue.
      set(_include)
    elseif(_module STREQUAL "llrxgraph")
      set(_include)
      list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/llrxbin.rxbin")
    elseif(_module STREQUAL "llrxlink")
      list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/llrxbin.rxbin"
        "${CMAKE_CURRENT_BINARY_DIR}/llrxgraph.rxbin"
        "${CMAKE_CURRENT_BINARY_DIR}/llrxi1splice.rxbin")
    elseif(_module MATCHES "^llrxi1(capsule|splice)$")
      list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/llrxbin.rxbin")
      if(_module STREQUAL "llrxi1splice")
        list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/llrxi1capsule.rxbin"
          "${CMAKE_CURRENT_BINARY_DIR}/llrxgraph.rxbin")
      endif()
    endif()
  endif()
  crexx_member_imports(${_stage_prefix}rxfnsl_rxas _include _deps)
  crexx_add_fixture_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin"
    COMMAND $<TARGET_FILE:rxc-b> ${_flags} -x --no-exe-import
      -i "${_include}" -o "${_module}" "${_source}"
    COMMAND $<TARGET_FILE:rxas> ${_flags} "${_module}"
    DEPENDS rxc-b rxas ${_stage_prefix}rxfnsl_rxas_imports ${_import_files} ${_deps} "${_source}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
  list(APPEND _bins "${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin")
endforeach()
if(CREXX_BOOTSTRAP_PRODUCERS)
  # The CLI needs the linker's dependencies before any package can be linked.
  # The RXAS builder is an independent consumer of the same catalogue.
  set(_linker_members ${_bins})
  list(REMOVE_ITEM _linker_members "${CMAKE_CURRENT_BINARY_DIR}/llrxas.rxbin")
  add_custom_target(${_stage_prefix}rxfnsl_linker_members DEPENDS ${_linker_members})
  set_property(TARGET ${_stage_prefix}rxfnsl_linker_members PROPERTY CREXX_SEED_INPUTS "${_linker_members}")
endif()
set(_control "${CMAKE_CURRENT_BINARY_DIR}/rxas.ctl")
set(_link_root "${CMAKE_CURRENT_BINARY_DIR}/linked")
set(_link_image "${_link_root}/rxfnsl-rxas.rxbin")
set(_publish_image "${_stage_bin}/rxfnsl-rxas.rxbin")
set(_publish_temp "${_publish_image}.tmp-$<CONFIG>")
set(_inputs "")
set(_includes "")
foreach(_module IN LISTS _modules)
  string(APPEND _inputs "INPUT ${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin\n")
  string(APPEND _includes "INCLUDE ${_module}\n")
endforeach()
file(GENERATE OUTPUT "${_control}" CONTENT
  "${_inputs}${_includes}PRESERVE INLINE\nOUTPUT ${_link_root}/rxfnsl-rxas\n")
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
add_custom_target(${_stage_prefix}rxfnsl_rxas ALL DEPENDS "${_publish_image}")
# Serialize Make consumers of the same members even with a pinned host linker.
if(CREXX_BOOTSTRAP_PRODUCERS)
  add_dependencies(${_stage_prefix}rxfnsl_rxas ${_stage_prefix}rxfnsl_linker_members)
endif()
if(NOT CREXX_BOOTSTRAP_PRODUCERS)
  # The catalogue fingerprint is checked even when all members are restored.
  add_custom_target(rxfnsl_rxas_members DEPENDS ${_bins} "${_catalog}")
  add_dependencies(rxfnsl_rxas_members rxfnsl_rxas)
  crexx_install_bytecode(${_stage_prefix}rxfnsl_rxas "${_publish_image}")
endif()
