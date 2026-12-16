# Pure-Rexx optimising RXAS assembler CLI, packed for Debug, forged for Release when available.
set(_stem "${CMAKE_CURRENT_BINARY_DIR}/llrxas-cli")
set(_image "${CMAKE_CURRENT_BINARY_DIR}/llrxas-linked.rxbin")
set(_packages
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas-assemble.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llfileoutput.rxbin"
  "${CMAKE_BINARY_DIR}/bin/library.rxbin")
crexx_add_import_root(llrxas_imports DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/imports"
  OUTPUT_VARIABLE _imports
  FILES ${_packages} "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
  DEPENDS rxfnsl_rxas_assemble rxfnsl_rxas rxfnsl llfileoutput library fs)
crexx_add_fixture_command(OUTPUT "${_stem}.rxbin"
  COMMAND $<TARGET_FILE:rxc> ${_ll_flags} -x --no-exe-import
    -i "${CMAKE_CURRENT_BINARY_DIR}/imports"
    -o "${_stem}" "${CMAKE_CURRENT_SOURCE_DIR}/llrxas-cli.crexx"
  COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${_stem}"
  DEPENDS rxc rxas llrxas_imports ${_imports}
    "${CMAKE_CURRENT_SOURCE_DIR}/llrxas-cli.crexx"
  VERBATIM)
crexx_add_fixture_command(OUTPUT "${_image}"
  COMMAND $<TARGET_FILE:rxlink> -s -o "${_image}" "${_stem}.rxbin" ${_packages}
  DEPENDS rxlink "${_stem}.rxbin" ${_packages}
    rxfnsl_rxas_assemble rxfnsl_rxas rxfnsl llfileoutput library
  VERBATIM)
add_custom_target(llrxas_bytecode DEPENDS "${_image}")
include("${CMAKE_SOURCE_DIR}/cmake/CrexxPackExecutable.cmake")
crexx_add_packed_executable(llrxas
  FORGE_BY_DEFAULT
  IMAGE_STEM "${CMAKE_CURRENT_BINARY_DIR}/llrxas-linked"
  STEM "${CMAKE_CURRENT_BINARY_DIR}/llrxas-launcher")
add_dependencies(llrxas llrxas_bytecode)
configure_linker_for_static_lib(llrxas fs)
target_link_libraries(llrxas rxvml rxpashim)
crexx_install_targets(llrxas)

if(BUILD_TESTING)
  unset(CREXX_BOOTSTRAP_PRODUCERS)
  set(_parity_stem "${CMAKE_CURRENT_BINARY_DIR}/check_llrxas_parity")
  crexx_add_import_root(check_llrxas_parity_imports
    DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/parity-imports"
    OUTPUT_VARIABLE _parity_imports
    FILES
      "${CMAKE_BINARY_DIR}/bin/library.rxbin"
      "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
      "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
    DEPENDS library compiler_exit_bin fs)
  crexx_add_fixture_command(OUTPUT "${_parity_stem}.rxbin"
    COMMAND $<TARGET_FILE:rxc> ${_ll_flags} --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/parity-imports"
      -o "${_parity_stem}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_llrxas_parity.crexx"
    COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${_parity_stem}"
    DEPENDS rxc rxas check_llrxas_parity_imports ${_parity_imports}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_llrxas_parity.crexx"
    VERBATIM)
  add_custom_target(check_llrxas_parity_bin DEPENDS "${_parity_stem}.rxbin")
  set(_test_vms --vm $<TARGET_FILE:rxbvm>)
  set(_test_prep check_llrxas_parity_bin llrxas llrxas_bytecode llrxlink rxc rxdas rxbvm fs library rxfnsl rxfnsl_rxas rxfnsl_rxas_assemble)
  if(TARGET rxtvm)
    list(APPEND _test_vms --vm $<TARGET_FILE:rxtvm>)
    list(APPEND _test_prep rxtvm)
  endif()
  add_test(NAME llrxas_parity_rxbvm COMMAND $<TARGET_FILE:rxbvm>
    "${_parity_stem}.rxbin"
    "${CMAKE_BINARY_DIR}/bin/library.rxbin"
    $<TARGET_FILE:fs> -a
    --source "${CMAKE_SOURCE_DIR}" --build "${CMAKE_BINARY_DIR}"
    --llrxas $<TARGET_FILE:llrxas> --llrxas-image "${_image}"
    --fs $<TARGET_FILE:fs>
    --llrxlink $<TARGET_FILE:llrxlink> --rxc $<TARGET_FILE:rxc>
    --rxdas $<TARGET_FILE:rxdas> ${_test_vms})
  set_tests_properties(llrxas_parity_rxbvm PROPERTIES
    LABELS "level-l;rxas;component"
    TIMEOUT 300
    PASS_REGULAR_EXPRESSION "LLRXAS_PARITY[|]PASS"
    FAIL_REGULAR_EXPRESSION "LLRXAS_PARITY[|]FAIL|PANIC:")
  crexx_register_test_prep_targets(TESTS llrxas_parity_rxbvm TARGETS ${_test_prep})
  crexx_finalize_directory_qa_tiers()
endif()
