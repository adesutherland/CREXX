crexx_add_rxbin_tool(llrxdas
  MODULES lldabytes lldaliterals lldatables lldapool lldameta llrxdas
  CLI llrxdas-cli)

if(BUILD_TESTING)
  add_test(NAME llrxdas_cli COMMAND "${CMAKE_COMMAND}"
    "-DRXDAS=$<TARGET_FILE:rxdas>" "-DCANDIDATE=$<TARGET_FILE:llrxdas>"
    "-DRXAS=$<TARGET_FILE:rxas>" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/cli"
    "-DFIXTURES=${CMAKE_BINARY_DIR}/disassembler"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli.cmake")
  set_tests_properties(llrxdas_cli PROPERTIES LABELS "disassembler;level-l" TIMEOUT 90)
  crexx_register_test_prep_targets(TESTS llrxdas_cli TARGETS llrxdas rxas rxdas
    rxdas_roundtrip_metadata_artifact rxdas_roundtrip_interfaces_artifact
    rxdas_roundtrip_jtable_rexx_strings_artifact rxdas_roundtrip_imported_artifact)

  add_test(NAME rxfnsg_llrxdas_inline_preserve_roundtrip COMMAND "${CMAKE_COMMAND}"
    "-DRXDAS=$<TARGET_FILE:llrxdas>" "-DRXAS=$<TARGET_FILE:rxas>"
    "-DRXAS_BOOT=$<TARGET_FILE:rxas-boot>" "-DLLRXAS=$<TARGET_FILE:llrxas>"
    "-DRXLINK=$<TARGET_FILE:rxlink>" "-DRXBVM=$<TARGET_FILE:rxbvm>"
    "-DRXTVM=$<$<TARGET_EXISTS:rxtvm>:$<TARGET_FILE:rxtvm>>"
    "-DINPUT_RXBIN=${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
    "-DWORKING_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/inline_library.cmake")
  set(_prep llrxdas rxas rxas-boot llrxas rxlink rxbvm rxfnsg)
  if(TARGET rxtvm)
    list(APPEND _prep rxtvm)
  endif()
  crexx_register_test_prep_targets(TESTS rxfnsg_llrxdas_inline_preserve_roundtrip TARGETS ${_prep})
  set_tests_properties(rxfnsg_llrxdas_inline_preserve_roundtrip PROPERTIES
    LABELS "disassembler;level-l;inline" TIMEOUT 1200 RESOURCE_LOCK levell_large_tools)
  crexx_finalize_directory_qa_tiers()
endif()
