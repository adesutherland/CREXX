# Stage 0 compiles against projections of the unlinked inputs. Use a fresh
# import root so a previous build's linked package cannot shadow a member.
set(_stem "${CMAKE_CURRENT_BINARY_DIR}/llrxlink-cli")
set(_image "${CMAKE_CURRENT_BINARY_DIR}/llrxlink-linked.rxbin")
get_target_property(_members seed_rxfnsl_linker_members CREXX_SEED_INPUTS)
get_target_property(_library library-unlinked CREXX_SEED_INPUTS)
set(_publication "${CMAKE_BINARY_DIR}/langtools/common/llpublish.rxbin")
set(_seed "${_stem}.rxbin" "${_publication}" ${_members} "${_library}")
set(_root "${CMAKE_CURRENT_BINARY_DIR}/stage0-imports")
crexx_add_import_root(llrxlink_imports DIRECTORY "${_root}"
  OUTPUT_VARIABLE _imports FILES "${_publication}" ${_members} "${_library}"
  DEPENDS seed_rxfnsl_linker_members library-unlinked llpublish)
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
  COMMAND $<TARGET_FILE:rxbvm> --no-autoload ${_seed} $<TARGET_FILE:fs> -a -s -o "${_image}" ${_seed}
  DEPENDS rxbvm fs llrxlink_seed ${_seed} VERBATIM)
add_custom_target(llrxlink_bytecode DEPENDS "${_image}")
include("${CMAKE_SOURCE_DIR}/cmake/CrexxPackExecutable.cmake")
crexx_add_packed_executable(rxlink
  IMAGE_STEM "${CMAKE_CURRENT_BINARY_DIR}/llrxlink-linked"
  STEM "${CMAKE_CURRENT_BINARY_DIR}/llrxlink-launcher")
add_dependencies(rxlink llrxlink_bytecode)
configure_linker_for_static_lib(rxlink fs)
target_link_libraries(rxlink rxvml rxpashim)
crexx_install_targets(rxlink)

add_executable(llrxlink ALIAS rxlink)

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
  # Parity replays the original link recipes. A restored package supplies
  # the finished image without necessarily preparing its control-file inputs.
  set(_test_prep check_llrxlink_parity_bin rxc rxas rxlink rxdas rxbvm fs
    library-rexx library-rxas rxfnsl_rxas_members rxfnsl_analysis_members
    rxfnsl_analysis rxlanglib ts_llrxbin_opt ts_llrxi1_opt)
  if(TARGET rxtvm)
    list(APPEND _test_vms --vm $<TARGET_FILE:rxtvm>)
    list(APPEND _test_prep rxtvm)
  endif()
  set(_seed_args)
  foreach(_input IN LISTS _seed)
    list(APPEND _seed_args --seed-input "${_input}")
  endforeach()
  list(APPEND _seed_args --seed-input $<TARGET_FILE:fs>)
  add_test(NAME llrxlink_parity_rxbvm COMMAND $<TARGET_FILE:rxbvm>
    "${_parity_stem}.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin"
    "${CMAKE_BINARY_DIR}/bin/library.rxbin"
    $<TARGET_FILE:fs> -a
    --source "${CMAKE_SOURCE_DIR}" --build "${CMAKE_BINARY_DIR}" --cmake "${CMAKE_COMMAND}"
    --candidate $<TARGET_FILE:rxlink> --rxc $<TARGET_FILE:rxc> --rxas $<TARGET_FILE:rxas>
    --rxdas $<TARGET_FILE:rxdas> ${_test_vms} ${_seed_args}
    --library-control "${CMAKE_BINARY_DIR}/lib/rxfnsb/library_link_$<CONFIG>.ctl")
  set_tests_properties(llrxlink_parity_rxbvm PROPERTIES LABELS "level-l;linker;integration"
    TIMEOUT 0 PASS_REGULAR_EXPRESSION "LLRXLINK_PARITY[|]PASS")
  crexx_register_test_prep_targets(TESTS llrxlink_parity_rxbvm TARGETS ${_test_prep})

  set(_task_vms rxbvm)
  if(TARGET rxtvm)
    list(APPEND _task_vms rxtvm)
  endif()
  set(_task_vm_paths)
  foreach(_vm IN LISTS _task_vms)
    list(APPEND _task_vm_paths "$<TARGET_FILE:${_vm}>")
  endforeach()
  add_test(NAME llrxlink_gc_tasks COMMAND "${CMAKE_COMMAND}"
    "-DRXC=$<TARGET_FILE:rxc>" "-DRXAS=$<TARGET_FILE:rxas>"
    "-DRXLINK=$<TARGET_FILE:rxlink>" "-DRXDAS=$<TARGET_FILE:rxdas>"
    "-DVMS=${_task_vm_paths}" "-DBIN=${CMAKE_BINARY_DIR}/bin"
    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/gc-tasks"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_gc_tasks.cmake")
  set_tests_properties(llrxlink_gc_tasks PROPERTIES LABELS "level-l;linker;concurrency;regression")
  crexx_register_test_prep_targets(TESTS llrxlink_gc_tasks
    TARGETS rxc rxas rxlink rxdas ${_task_vms} library classlib compiler_exit_bin)
  crexx_finalize_directory_qa_tiers()
endif()
