# Narrow opt-in production-owner diagnostic closure. Never depend on the complete
# target package: this experiment needs only catalog, records and transfers.
set(_real_dir "${CMAKE_CURRENT_BINARY_DIR}/ownership-real")
set(_real_source "${CMAKE_SOURCE_DIR}/lib/rxfnsl")
set(_real_runtime "${CMAKE_BINARY_DIR}/bin/library.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-analysis.rxbin")
file(MAKE_DIRECTORY "${_real_dir}/support" "${_real_dir}/plain" "${_real_dir}/diagnostic")
get_property(_real_catalog_inputs GLOBAL PROPERTY CREXX_RXAS_CATALOG_INPUTS)
add_custom_command(OUTPUT "${_real_dir}/support/llrxascatalog.crexx"
  COMMAND $<TARGET_FILE:llrxascataloggen> "${_real_dir}/support/llrxascatalog.crexx"
  DEPENDS llrxascataloggen ${_real_catalog_inputs} VERBATIM)
crexx_add_fixture_command(OUTPUT "${_real_dir}/support/_rxlinkinline.rxbin"
  COMMAND $<TARGET_FILE:rxas> -o "${_real_dir}/support/_rxlinkinline"
    "${_real_source}/target/_rxlinkinline.rxas"
  DEPENDS rxas "${_real_source}/target/_rxlinkinline.rxas" VERBATIM)

# Each stage sees exactly its predecessors; ordinary and diagnostic namespace
# definitions are never staged together. Native declarations are import-only.
function(_levell_real_module name stem source)
  crexx_add_import_root(${name}_imports DIRECTORY "${stem}-imports"
    OUTPUT_VARIABLE _files FILES ${ARGN}
    DEPENDS library rxfnsl rxfnsl_analysis)
  crexx_add_fixture_command(OUTPUT "${stem}.rxbin" BYPRODUCTS "${stem}.rxas"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import -i "${stem}-imports"
      -o "${stem}" "${source}"
    COMMAND $<TARGET_FILE:rxas> "${stem}"
    DEPENDS rxc rxas ${name}_imports ${_files} "${source}" VERBATIM)
endfunction()
set(_real_images ${_real_runtime})
foreach(_module IN ITEMS llrxascatalog llrxas lltarget)
  if(_module STREQUAL "llrxascatalog")
    set(_source "${_real_dir}/support/llrxascatalog.crexx")
  elseif(_module STREQUAL "llrxas")
    set(_source "${_real_source}/rxas/llrxas.crexx")
  else()
    set(_source "${_real_source}/target/lltarget.crexx")
  endif()
  _levell_real_module(levell_ownership_real_${_module}
    "${_real_dir}/support/${_module}" "${_source}" ${_real_images})
  list(APPEND _real_images "${_real_dir}/support/${_module}.rxbin")
endforeach()
set(_real_generator "${_ownership_experiments}/common/prepare-ownership-real.cmake")
set(_real_template "${_ownership_experiments}/rexx/ownership-real.crexx.in")
set(_real_transfer "${_real_source}/target/lltargettransfer.crexx")
add_custom_command(OUTPUT "${_real_dir}/diagnostic/lltargettransfer.crexx"
    "${_real_dir}/plain/ownership-real.crexx" "${_real_dir}/diagnostic/ownership-real.crexx"
  COMMAND "${CMAKE_COMMAND}" "-DINPUT=${_real_transfer}"
    "-DDRIVER_INPUT=${_real_template}"
    "-DTRANSFER_OUTPUT=${_real_dir}/diagnostic/lltargettransfer.crexx"
    "-DPLAIN_OUTPUT=${_real_dir}/plain/ownership-real.crexx"
    "-DDIAGNOSTIC_OUTPUT=${_real_dir}/diagnostic/ownership-real.crexx"
    -P "${_real_generator}"
  DEPENDS "${_real_transfer}" "${_real_template}" "${_real_generator}" VERBATIM)
foreach(_variant IN ITEMS plain diagnostic)
  set(_variant_dir "${_real_dir}/${_variant}")
  set(_source "${_real_transfer}")
  set(_native 0)
  set(_provider_deps)
  set(_provider_import)
  if(_variant STREQUAL "diagnostic")
    set(_source "${_variant_dir}/lltargettransfer.crexx")
    set(_native 1)
    set(_provider_deps levell_ownership_rxpa)
    set(_provider_import "${_ownership_rxpa_dir}/rxrperfownership.rxplugin")
  endif()
  _levell_real_module(levell_ownership_real_${_variant}_transfer
    "${_variant_dir}/lltargettransfer" "${_source}"
    ${_real_images} "${_real_dir}/support/_rxlinkinline.rxbin")
  set(_variant_images ${_real_images} "${_variant_dir}/lltargettransfer.rxbin")
  crexx_add_import_root(levell_ownership_real_${_variant}_imports
    DIRECTORY "${_variant_dir}/imports" OUTPUT_VARIABLE _driver_imports
    FILES ${_variant_images} ${_provider_import}
    DEPENDS library rxfnsl rxfnsl_analysis ${_provider_deps})
  set(_linked "${_variant_dir}/ownership-real-linked.rxbin")
  crexx_add_fixture_command(OUTPUT "${_linked}"
    BYPRODUCTS "${_variant_dir}/ownership-real.rxas" "${_variant_dir}/ownership-real.rxbin"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import -i "${_variant_dir}/imports"
      -o "${_variant_dir}/ownership-real" "${_variant_dir}/ownership-real.crexx"
    COMMAND $<TARGET_FILE:rxas> "${_variant_dir}/ownership-real"
    COMMAND $<TARGET_FILE:rxlink> -s -o "${_variant_dir}/ownership-real-linked"
      "${_variant_dir}/ownership-real.rxbin" ${_variant_images}
    DEPENDS rxc rxas rxlink levell_ownership_real_${_variant}_imports ${_driver_imports}
      "${_variant_dir}/ownership-real.crexx" VERBATIM)
  add_custom_target(levell_ownership_real_${_variant}_prep DEPENDS "${_linked}")
  foreach(_case IN ITEMS coalescing scalar mkref linked-copy)
    set(_test "levell_ownership_real_${_variant}_${_case}")
    add_test(NAME ${_test}
      COMMAND $<TARGET_FILE:rxbvm> --no-autoload --provider-path "${_variant_dir}/imports"
        "${_linked}" -a --case ${_case} --iterations 1 --ticks 0 --native ${_native})
    set_tests_properties(${_test} PROPERTIES
      PASS_REGULAR_EXPRESSION "OWNERSHIP_REAL[|].*failures=0"
      FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:" TIMEOUT 120
      LABELS "level-l;research;ownership;component")
    crexx_register_test_prep_targets(TESTS ${_test}
      TARGETS levell_ownership_real_${_variant}_prep rxbvm)
  endforeach()
endforeach()
