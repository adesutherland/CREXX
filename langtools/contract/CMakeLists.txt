crexx_add_rxbin_tool(llcrexx-contract CLI llcrexx-contract)

if(BUILD_TESTING)
  unset(CREXX_BOOTSTRAP_PRODUCERS)
  set(_fixtures "${CMAKE_SOURCE_DIR}/contract/tests")
  set(_builder "${CMAKE_CURRENT_BINARY_DIR}/inheritance")
  set(_rxas_library "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin")
  set(_library "${CMAKE_BINARY_DIR}/bin/library.rxbin")
  crexx_add_import_root(contract_fixture_imports DIRECTORY "${_builder}-imports"
    OUTPUT_VARIABLE _imports FILES "${_rxas_library}" "${_library}" DEPENDS rxfnsl_rxas library)
  crexx_add_fixture_command(OUTPUT "${_builder}.rxbin"
    COMMAND $<TARGET_FILE:rxc> ${_ll_flags} -x --no-exe-import -i "${_builder}-imports"
      -o "${_builder}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/inheritance.crexx"
    COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${_builder}"
    DEPENDS rxc rxas contract_fixture_imports ${_imports} "${CMAKE_CURRENT_SOURCE_DIR}/tests/inheritance.crexx" VERBATIM)
  add_custom_target(contract_graph_fixture DEPENDS "${_builder}.rxbin")
  add_test(NAME llcrexx_contract_generation COMMAND "${CMAKE_COMMAND}"
    "-DRXC=$<TARGET_FILE:rxc>" "-DRXAS=$<TARGET_FILE:rxas>"
    "-DCONTRACT_TOOL=$<TARGET_FILE:llcrexx-contract>"
    "-DSOURCE=${_fixtures}/operation_contract.crexx" "-DINVALID_SOURCE=${_fixtures}/operation_contract_invalid.crexx"
    "-DAMBIGUOUS_RXAS=${_fixtures}/ambiguous_contract.rxas"
    "-DGOLDEN=${_fixtures}/operation_contract.rxcontract.json"
    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/generation" -P "${_fixtures}/contract_generation.cmake")
  add_test(NAME llcrexx_contract_parity COMMAND "${CMAKE_COMMAND}"
    "-DRXC=$<TARGET_FILE:rxc>" "-DRXAS=$<TARGET_FILE:rxas>"
    "-DNATIVE=$<TARGET_FILE:crexx-contract>" "-DCANDIDATE=$<TARGET_FILE:llcrexx-contract>"
    "-DBUILDER=${_builder}.rxbin" "-DRXAS_LIBRARY=${_rxas_library}" "-DLIBRARY=${_library}" "-DVM=$<TARGET_FILE:rxbvm>"
    "-DFIXTURES=${_fixtures}" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/parity"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/parity.cmake")
  set_tests_properties(llcrexx_contract_generation llcrexx_contract_parity PROPERTIES LABELS "contract;level-l")
  crexx_register_test_prep_targets(TESTS llcrexx_contract_generation llcrexx_contract_parity
    TARGETS rxc rxas crexx-contract llcrexx-contract)
  crexx_register_test_prep_targets(TESTS llcrexx_contract_parity TARGETS contract_graph_fixture rxbvm)
  crexx_finalize_directory_qa_tiers()
endif()
