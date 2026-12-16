# Stage 0 compiles against projections of the unlinked inputs. Use a fresh
# import root so a previous build's linked package cannot shadow a member.
set(_stem "${CMAKE_CURRENT_BINARY_DIR}/llrxlink-cli")
set(_image "${CMAKE_CURRENT_BINARY_DIR}/llrxlink-linked.rxbin")
get_target_property(_members rxfnsl_linker_members CREXX_SEED_INPUTS)
get_target_property(_library library-unlinked CREXX_SEED_INPUTS)
set(_seed "${_stem}.rxbin" ${_members} "${_library}")
set(_root "${CMAKE_CURRENT_BINARY_DIR}/stage0-imports")
crexx_add_import_root(llrxlink_imports DIRECTORY "${_root}"
  OUTPUT_VARIABLE _imports FILES ${_members} "${_library}"
  DEPENDS rxfnsl_linker_members library-unlinked)
crexx_add_fixture_command(OUTPUT "${_stem}.rxbin"
  COMMAND $<TARGET_FILE:rxc> ${_ll_flags} -x --no-exe-import -i "${_root}"
    -o "${_stem}" "${CMAKE_CURRENT_SOURCE_DIR}/llrxlink-cli.crexx"
  COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${_stem}"
  DEPENDS rxc rxas llrxlink_imports ${_imports} "${CMAKE_CURRENT_SOURCE_DIR}/llrxlink-cli.crexx"
  VERBATIM)
add_custom_target(llrxlink_seed DEPENDS ${_seed})

# Load the complete unlinked closure explicitly, then pass those same files
# to the running linker. Neither VM lookup nor an installed linker is needed.
crexx_add_fixture_command(OUTPUT "${_image}"
  COMMAND $<TARGET_FILE:rxbvm> --no-autoload ${_seed} -a -s -o "${_image}" ${_seed}
  DEPENDS rxbvm llrxlink_seed ${_seed} VERBATIM)
add_custom_target(llrxlink_bytecode DEPENDS "${_image}")
include("${CMAKE_SOURCE_DIR}/cmake/CrexxPackExecutable.cmake")
crexx_add_packed_executable(llrxlink
  IMAGE_STEM "${CMAKE_CURRENT_BINARY_DIR}/llrxlink-linked"
  STEM "${CMAKE_CURRENT_BINARY_DIR}/llrxlink-launcher")
add_dependencies(llrxlink llrxlink_bytecode)
configure_linker_for_static_lib(llrxlink fs)
target_link_libraries(llrxlink rxvml rxpashim)
crexx_install_targets(llrxlink)

if(BUILD_TESTING)
  unset(CREXX_BOOTSTRAP_PRODUCERS)
  set(_packages "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin" "${CMAKE_BINARY_DIR}/bin/library.rxbin")
  set(_parity_stem "${CMAKE_CURRENT_BINARY_DIR}/check_llrxlink_parity")
  crexx_add_import_root(check_llrxlink_parity_imports
    DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/parity-imports"
    OUTPUT_VARIABLE _parity_imports
    FILES ${_packages} "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
    DEPENDS rxfnsl_rxas library compiler_exit_bin fs)
  crexx_add_fixture_command(OUTPUT "${_parity_stem}.rxbin"
    COMMAND $<TARGET_FILE:rxc> ${_ll_flags} --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/parity-imports"
      -o "${_parity_stem}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_llrxlink_parity.crexx"
    COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${_parity_stem}"
    DEPENDS rxc rxas check_llrxlink_parity_imports ${_parity_imports}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_llrxlink_parity.crexx"
    VERBATIM)
  add_custom_target(check_llrxlink_parity_bin DEPENDS "${_parity_stem}.rxbin")
  set(_test_vms --vm $<TARGET_FILE:rxbvm>)
  set(_test_prep check_llrxlink_parity_bin llrxlink rxc rxas rxlink rxdas rxbvm fs rxfnsl_analysis rxlanglib ts_llrxbin_opt ts_llrxi1_opt)
  if(TARGET rxtvm)
    list(APPEND _test_vms --vm $<TARGET_FILE:rxtvm>)
    list(APPEND _test_prep rxtvm)
  endif()
  add_test(NAME llrxlink_parity_rxbvm COMMAND $<TARGET_FILE:rxbvm>
    "${_parity_stem}.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin"
    "${CMAKE_BINARY_DIR}/bin/library.rxbin"
    $<TARGET_FILE:fs> -a
    --source "${CMAKE_SOURCE_DIR}" --build "${CMAKE_BINARY_DIR}" --cmake "${CMAKE_COMMAND}"
    --candidate $<TARGET_FILE:llrxlink> --rxc $<TARGET_FILE:rxc> --rxas $<TARGET_FILE:rxas>
    --rxlink $<TARGET_FILE:rxlink> --rxdas $<TARGET_FILE:rxdas> ${_test_vms}
    --library-control "${CMAKE_BINARY_DIR}/lib/rxfnsb/library_link_$<CONFIG>.ctl")
  set_tests_properties(llrxlink_parity_rxbvm PROPERTIES LABELS "level-l;linker;integration"
    TIMEOUT 1200 PASS_REGULAR_EXPRESSION "LLRXLINK_PARITY[|]PASS")
  crexx_register_test_prep_targets(TESTS llrxlink_parity_rxbvm TARGETS ${_test_prep})
  crexx_finalize_directory_qa_tiers()
endif()
