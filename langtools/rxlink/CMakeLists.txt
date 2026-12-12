# The host linker packages the alternate executable. Keep its unlinked CLI
# as a distinct build output for the direct multi-module Stage 0 check.
set(_stem "${CMAKE_CURRENT_BINARY_DIR}/llrxlink-cli")
set(_image "${CMAKE_CURRENT_BINARY_DIR}/llrxlink-linked.rxbin")
set(_packages "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin" "${CMAKE_BINARY_DIR}/bin/library.rxbin")
crexx_add_import_root(llrxlink_imports DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/imports"
  OUTPUT_VARIABLE _imports FILES ${_packages} DEPENDS rxfnsl_rxas library)
crexx_add_fixture_command(OUTPUT "${_stem}.rxbin"
  COMMAND $<TARGET_FILE:rxc> ${_ll_flags} -x --no-exe-import -i "${CMAKE_CURRENT_BINARY_DIR}/imports"
    -o "${_stem}" "${CMAKE_CURRENT_SOURCE_DIR}/llrxlink-cli.crexx"
  COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${_stem}"
  DEPENDS rxc rxas llrxlink_imports ${_imports} "${CMAKE_CURRENT_SOURCE_DIR}/llrxlink-cli.crexx"
  VERBATIM)
crexx_add_fixture_command(OUTPUT "${_image}"
  COMMAND $<TARGET_FILE:rxlink> -s -o "${_image}" "${_stem}.rxbin" ${_packages}
  DEPENDS rxlink "${_stem}.rxbin" ${_packages} VERBATIM)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/llrxlink-launcher.c"
  COMMAND $<TARGET_FILE:rxcpack> -o "${CMAKE_CURRENT_BINARY_DIR}/llrxlink-launcher"
    "${CMAKE_CURRENT_BINARY_DIR}/llrxlink-linked"
  DEPENDS rxcpack "${_image}" VERBATIM)
add_executable(llrxlink "${CMAKE_CURRENT_BINARY_DIR}/llrxlink-launcher.c")
configure_linker_for_static_lib(llrxlink fs)
target_link_libraries(llrxlink rxvml rxpashim)
crexx_install_targets(llrxlink)

if(BUILD_TESTING)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  set(_test_vms --vm $<TARGET_FILE:rxbvm>)
  set(_test_prep llrxlink rxc rxas rxlink rxdas rxbvm fs rxfnsl_analysis rxlanglib ts_llrxbin_opt ts_llrxi1_opt)
  if(TARGET rxtvm)
    list(APPEND _test_vms --vm $<TARGET_FILE:rxtvm>)
    list(APPEND _test_prep rxtvm)
  endif()
  add_test(NAME llrxlink_parity_rxbvm COMMAND ${Python3_EXECUTABLE}
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_llrxlink_parity.py"
    --source "${CMAKE_SOURCE_DIR}" --build "${CMAKE_BINARY_DIR}" --cmake "${CMAKE_COMMAND}"
    --candidate $<TARGET_FILE:llrxlink> --rxc $<TARGET_FILE:rxc> --rxas $<TARGET_FILE:rxas>
    --rxlink $<TARGET_FILE:rxlink> --rxdas $<TARGET_FILE:rxdas> ${_test_vms}
    --library-control "${CMAKE_BINARY_DIR}/lib/rxfnsb/library_link_$<CONFIG>.ctl")
  set_tests_properties(llrxlink_parity_rxbvm PROPERTIES LABELS "level-l;linker;integration"
    TIMEOUT 1200 PASS_REGULAR_EXPRESSION "LLRXLINK_PARITY[|]PASS")
  crexx_register_test_prep_targets(TESTS llrxlink_parity_rxbvm TARGETS ${_test_prep})
  crexx_finalize_directory_qa_tiers()
endif()
