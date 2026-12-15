cmake_minimum_required(VERSION 3.24)
include("${CMAKE_SOURCE_DIR}/cmake/CrexxPackExecutable.cmake")

# The optional shared target-I/O image owns the algorithm composition. This
# optimizer command only reads/publishes text; native RXAS remains its external
# bridge. The separate rrxas command assembles through the physical L service.
set(_images
  "${RRXAS_PACKAGE_DIR}/rxfnsl-target-io.rxbin"
  "${RRXAS_PACKAGE_DIR}/rxfnsl-target.rxbin"
  "${RRXAS_PACKAGE_DIR}/rxfnsl-research-rxas.rxbin"
  "${RRXAS_PACKAGE_DIR}/rxfnsl-research-analysis.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llrxastext.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llfileoutput.rxbin"
  "${CMAKE_BINARY_DIR}/bin/library.rxbin")
crexx_add_import_root(rrxasopt_imports
  DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/imports" OUTPUT_VARIABLE _imports
  FILES ${_images} "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
  DEPENDS rxfnsl_target_io rxfnsl_target rrxas_constraints rrxas_analysis
    rxfnsl llrxastext llfileoutput library fs)
set(_stem "${CMAKE_CURRENT_BINARY_DIR}/rrxasopt-command")
crexx_add_fixture_command(OUTPUT "${_stem}-linked.rxbin"
  BYPRODUCTS "${_stem}.rxas" "${_stem}.rxbin"
  COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
    -i "${CMAKE_CURRENT_BINARY_DIR}/imports" -o "${_stem}"
    "${CMAKE_CURRENT_SOURCE_DIR}/rrxasopt-cli.crexx"
  COMMAND $<TARGET_FILE:rxas> "${_stem}"
  COMMAND $<TARGET_FILE:rxlink> -s -o "${_stem}-linked" "${_stem}.rxbin" ${_images}
  DEPENDS rxc rxas rxlink rrxasopt_imports ${_imports}
    "${CMAKE_CURRENT_SOURCE_DIR}/rrxasopt-cli.crexx" VERBATIM)
add_custom_target(rrxasopt_bytecode DEPENDS "${_stem}-linked.rxbin")
# Structural advisory command only: existing lexer spans, no optimizer
# run and no installed launcher/public library surface.
set(_warn_stem "${CMAKE_CURRENT_BINARY_DIR}/rrxaswarn-command")
crexx_add_fixture_command(OUTPUT "${_warn_stem}-linked.rxbin"
  BYPRODUCTS "${_warn_stem}.rxas" "${_warn_stem}.rxbin"
  COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
    -i "${CMAKE_CURRENT_BINARY_DIR}/imports" -o "${_warn_stem}"
    "${CMAKE_CURRENT_SOURCE_DIR}/rrxaswarn-cli.crexx"
  COMMAND $<TARGET_FILE:rxas> "${_warn_stem}"
  COMMAND $<TARGET_FILE:rxlink> -s -o "${_warn_stem}-linked" "${_warn_stem}.rxbin" ${_images}
  DEPENDS rxc rxas rxlink rrxasopt_imports ${_imports}
    "${CMAKE_CURRENT_SOURCE_DIR}/rrxaswarn-cli.crexx" VERBATIM)
add_custom_target(rrxaswarn_bytecode DEPENDS "${_warn_stem}-linked.rxbin")
if(BUILD_TESTING AND TARGET rxbvm)
  add_test(NAME rrxas_performance_warnings_rxbvm COMMAND ${CMAKE_COMMAND}
    "-DVM=$<TARGET_FILE:rxbvm>" "-DCOMMAND_IMAGE=${_warn_stem}-linked.rxbin"
    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/performance-warnings"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-perf-warnings.cmake")
  set_tests_properties(rrxas_performance_warnings_rxbvm PROPERTIES
    TIMEOUT 180 RUN_SERIAL TRUE LABELS "level-l;rxas;component"
    PASS_REGULAR_EXPRESSION "RXAS_PERF_WARNINGS[|]PASS")
  crexx_register_test_prep_targets(TESTS rrxas_performance_warnings_rxbvm
    TARGETS rrxaswarn_bytecode rxbvm)
endif()

crexx_add_packed_executable(rrxasopt
  IMAGE_STEM "${_stem}-linked"
  STEM "${_stem}-launcher")
add_dependencies(rrxasopt rrxasopt_bytecode)
configure_linker_for_static_lib(rrxasopt fs)
target_link_libraries(rrxasopt rxvml rxpashim)
install(TARGETS rrxasopt RUNTIME DESTINATION bin COMPONENT ResearchRxas EXCLUDE_FROM_ALL)

# Explicit post-link controls apply the Rexx cleanup to staged module inputs.
set(_post_stem "${CMAKE_CURRENT_BINARY_DIR}/rrxaspost-command")
crexx_add_fixture_command(OUTPUT "${_post_stem}-linked.rxbin"
  BYPRODUCTS "${_post_stem}.rxas" "${_post_stem}.rxbin"
  COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
    -i "${CMAKE_CURRENT_BINARY_DIR}/imports" -o "${_post_stem}"
    "${CMAKE_CURRENT_SOURCE_DIR}/rrxaspost-cli.crexx"
  COMMAND $<TARGET_FILE:rxas> "${_post_stem}"
  COMMAND $<TARGET_FILE:rxlink> -s -o "${_post_stem}-linked" "${_post_stem}.rxbin" ${_images}
  DEPENDS rxc rxas rxlink rrxasopt_imports ${_imports}
    "${CMAKE_CURRENT_SOURCE_DIR}/rrxaspost-cli.crexx" VERBATIM)
add_custom_target(rrxaspost_bytecode DEPENDS "${_post_stem}-linked.rxbin")
if(BUILD_TESTING)
  set(_post_owner "${CMAKE_CURRENT_BINARY_DIR}/postlink-owner")
  crexx_add_fixture_command(OUTPUT "${_post_owner}-linked.rxbin"
    BYPRODUCTS "${_post_owner}.rxas" "${_post_owner}.rxbin"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/imports" -o "${_post_owner}"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/postlink/cohort-owner.crexx"
    COMMAND $<TARGET_FILE:rxas> "${_post_owner}"
    COMMAND $<TARGET_FILE:rxlink> -s -o "${_post_owner}-linked" "${_post_owner}.rxbin" ${_images}
    DEPENDS rxc rxas rxlink rrxasopt_imports ${_imports}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/postlink/cohort-owner.crexx" VERBATIM)
  add_custom_target(rrxaspost_owner DEPENDS "${_post_owner}-linked.rxbin")
  if(TARGET rxbvm)
    set(_llrxas_cli_image "${CMAKE_BINARY_DIR}/langtools/rxas/llrxas-linked.rxbin")
    add_test(NAME rrxaspost_controls_rxbvm COMMAND ${CMAKE_COMMAND}
      "-DVM=$<TARGET_FILE:rxbvm>" "-DASSEMBLER=$<TARGET_FILE:rxas>"
      "-DLINKER=$<TARGET_FILE:rxlink>" "-DRXDAS=$<TARGET_FILE:rxdas>"
      "-DASSEMBLER_IMAGE=${_llrxas_cli_image}" "-DCOMMAND_IMAGE=${_post_stem}-linked.rxbin"
      "-DOWNER_IMAGE=${_post_owner}-linked.rxbin"
      "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/postlink"
      "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/postlink"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/postlink/check.cmake")
    set_tests_properties(rrxaspost_controls_rxbvm PROPERTIES
      PASS_REGULAR_EXPRESSION "RXAS_POSTLINK[|]PASS"
      TIMEOUT 300 RUN_SERIAL TRUE LABELS "level-l;target;component")
    crexx_register_test_prep_targets(TESTS rrxaspost_controls_rxbvm
      TARGETS llrxas_bytecode rrxaspost_bytecode rrxaspost_owner rxdas rxbvm rxas rxlink)
    add_test(NAME rrxaspost_shrug_rxbvm COMMAND ${CMAKE_COMMAND}
      "-DVM=$<TARGET_FILE:rxbvm>" "-DASSEMBLER=$<TARGET_FILE:rxas>"
      "-DLINKER=$<TARGET_FILE:rxlink>" "-DRXDAS=$<TARGET_FILE:rxdas>"
      "-DASSEMBLER_IMAGE=${_llrxas_cli_image}" "-DCOMMAND_IMAGE=${_post_stem}-linked.rxbin"
      "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/postlink"
      "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/postlink-shrug"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/postlink/shrug.cmake")
    set_tests_properties(rrxaspost_shrug_rxbvm PROPERTIES
      PASS_REGULAR_EXPRESSION "RXAS_POSTLINK_SHRUG[|]PASS"
      TIMEOUT 300 RUN_SERIAL TRUE LABELS "level-l;target;component")
    crexx_register_test_prep_targets(TESTS rrxaspost_shrug_rxbvm
      TARGETS llrxas_bytecode rrxaspost_bytecode rxdas rxbvm rxas rxlink)
  endif()
endif()

set(_assembler_images
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas-assemble.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llrxastext.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llfileoutput.rxbin"
  "${CMAKE_BINARY_DIR}/bin/library.rxbin")
crexx_add_import_root(rrxas_command_imports
  DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/assembler-imports"
  OUTPUT_VARIABLE _assembler_imports
  FILES ${_assembler_images} "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
  DEPENDS rxfnsl_rxas_assemble rxfnsl_rxas rxfnsl llrxastext llfileoutput library fs)

set(_research_assembler_images "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas-assemble.rxbin" ${_images})
crexx_add_import_root(rrxas_worker_imports
  DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/worker-imports"
  OUTPUT_VARIABLE _worker_imports
  FILES ${_research_assembler_images} "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
  DEPENDS rxfnsl_rxas_assemble rxfnsl_target_io rxfnsl_target rrxas_constraints
    rrxas_analysis rxfnsl llrxastext llfileoutput library fs)

# Maintained one-module driver; the coordinator owns corpus/generation runs.
# This target only prepares the public-service client and never launches it.
set(_self_assemble "${CMAKE_CURRENT_BINARY_DIR}/self-assemble")
crexx_add_fixture_command(OUTPUT "${_self_assemble}-linked.rxbin"
  BYPRODUCTS "${_self_assemble}.rxas" "${_self_assemble}.rxbin"
  COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
    -i "${CMAKE_CURRENT_BINARY_DIR}/worker-imports" -o "${_self_assemble}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/self-assemble.crexx"
  COMMAND $<TARGET_FILE:rxas> "${_self_assemble}"
  COMMAND $<TARGET_FILE:rxlink> -s -o "${_self_assemble}-linked"
    "${_self_assemble}.rxbin" ${_research_assembler_images}
  DEPENDS rxc rxas rxlink rrxas_worker_imports ${_worker_imports}
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/self-assemble.crexx" VERBATIM)
add_custom_target(rrxas_self_assemble DEPENDS "${_self_assemble}-linked.rxbin")

# Optional bounded public-service census client, never auto-run.
set(_aggregate_observe "${CMAKE_CURRENT_BINARY_DIR}/aggregate-observe")
crexx_add_fixture_command(OUTPUT "${_aggregate_observe}-linked.rxbin"
  BYPRODUCTS "${_aggregate_observe}.rxas" "${_aggregate_observe}.rxbin"
  COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
    -i "${CMAKE_CURRENT_BINARY_DIR}/worker-imports" -o "${_aggregate_observe}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/aggregate-observe.crexx"
  COMMAND $<TARGET_FILE:rxas> "${_aggregate_observe}"
  COMMAND $<TARGET_FILE:rxlink> -s -o "${_aggregate_observe}-linked"
    "${_aggregate_observe}.rxbin" ${_research_assembler_images}
  DEPENDS rxc rxas rxlink rrxas_worker_imports ${_worker_imports}
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/aggregate-observe.crexx" VERBATIM)
add_custom_target(rrxas_aggregate_observe DEPENDS "${_aggregate_observe}-linked.rxbin")

if(BUILD_TESTING AND TARGET rxbvm)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  set(_service "${CMAKE_CURRENT_BINARY_DIR}/optimizer-service")
  crexx_add_fixture_command(OUTPUT "${_service}-linked.rxbin"
    BYPRODUCTS "${_service}.rxas" "${_service}.rxbin"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/imports" -o "${_service}"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/optimizer-service.crexx"
    COMMAND $<TARGET_FILE:rxas> "${_service}"
    COMMAND $<TARGET_FILE:rxlink> -s -o "${_service}-linked" "${_service}.rxbin" ${_images}
    DEPENDS rxc rxas rxlink rrxasopt_imports ${_imports}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/optimizer-service.crexx" VERBATIM)
  add_custom_target(rrxasopt_service DEPENDS "${_service}-linked.rxbin")
  add_test(NAME rrxasopt_service_rxbvm COMMAND $<TARGET_FILE:rxbvm> "${_service}-linked.rxbin")
  set_tests_properties(rrxasopt_service_rxbvm PROPERTIES
    PASS_REGULAR_EXPRESSION "RXAS_OPT_SERVICE[|]checks=[0-9]+[|]failures=0"
    TIMEOUT 300 RUN_SERIAL TRUE LABELS "level-l;target;component")
  crexx_register_test_prep_targets(TESTS rrxasopt_service_rxbvm
    TARGETS rrxasopt_service rxbvm)

  add_test(NAME rrxasopt_installed_rxbvm COMMAND ${CMAKE_COMMAND}
    "-DCOMMAND_BUILD=${CMAKE_CURRENT_BINARY_DIR}" "-DCOMMAND_FILE=$<TARGET_FILE:rrxasopt>"
    "-DCONFIG=$<CONFIG>" "-DPYTHON=${Python3_EXECUTABLE}"
    "-DCHECKER=${CMAKE_CURRENT_SOURCE_DIR}/tests/check-optimizer.py"
    "-DBUILD=${CMAKE_BINARY_DIR}" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/installed"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-installed.cmake")
  set_tests_properties(rrxasopt_installed_rxbvm PROPERTIES
    PASS_REGULAR_EXPRESSION "RXAS_OPT_INSTALLED[|]PASS"
    TIMEOUT 300 RUN_SERIAL TRUE LABELS "level-l;target;component;install")
  crexx_register_test_prep_targets(TESTS rrxasopt_installed_rxbvm
    TARGETS rrxasopt library rxas rxlink rxbvm)

  set(_classic_rxi1_stem "${CMAKE_CURRENT_BINARY_DIR}/check_classic_rxi1")
  crexx_add_import_root(rrxas_classic_rxi1_imports
    DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/classic-rxi1-imports"
    OUTPUT_VARIABLE _classic_rxi1_imports
    FILES
      "${CMAKE_BINARY_DIR}/bin/library.rxbin"
      "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
      "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
    DEPENDS library compiler_exit_bin fs)
  crexx_add_fixture_command(
    OUTPUT "${_classic_rxi1_stem}.rxbin"
    BYPRODUCTS "${_classic_rxi1_stem}.rxas"
    COMMAND $<TARGET_FILE:rxc> --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/classic-rxi1-imports"
      -o "${_classic_rxi1_stem}"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_classic_rxi1.crexx"
    COMMAND $<TARGET_FILE:rxas> -o "${_classic_rxi1_stem}"
      "${_classic_rxi1_stem}"
    DEPENDS rxc rxas rrxas_classic_rxi1_imports ${_classic_rxi1_imports}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_classic_rxi1.crexx"
    VERBATIM)
  add_custom_target(rrxas_classic_rxi1_driver DEPENDS "${_classic_rxi1_stem}.rxbin")
  add_test(NAME rrxas_classic_rxi1_rxbvm
    COMMAND $<TARGET_FILE:rxbvm>
      "${_classic_rxi1_stem}.rxbin"
      "${CMAKE_BINARY_DIR}/bin/library.rxbin"
      $<TARGET_FILE:fs>
      -a
      --rrxas "$<TARGET_FILE:llrxas>"
      --rxc "$<TARGET_FILE:rxc>"
      --rxas "$<TARGET_FILE:rxas>"
      --rxlink "$<TARGET_FILE:rxlink>"
      --rxdas "$<TARGET_FILE:rxdas>"
      --vm "$<TARGET_FILE:rxbvm>"
      --root "${CMAKE_SOURCE_DIR}"
      --build "${CMAKE_BINARY_DIR}")
  set_tests_properties(rrxas_classic_rxi1_rxbvm PROPERTIES
    PASS_REGULAR_EXPRESSION "RRXAS_CLASSIC_RXI1[|]PASS"
    TIMEOUT 300 RUN_SERIAL TRUE LABELS "level-l;research;rxas;component")
  crexx_register_test_prep_targets(TESTS rrxas_classic_rxi1_rxbvm
    TARGETS rrxas_classic_rxi1_driver llrxas rxc rxas rxlink rxdas rxbvm library rxfnsl_rxas fs)

  set(_check_assembler_stem "${CMAKE_CURRENT_BINARY_DIR}/check_assembler")
  crexx_add_fixture_command(
    OUTPUT "${_check_assembler_stem}.rxbin"
    BYPRODUCTS "${_check_assembler_stem}.rxas"
    COMMAND $<TARGET_FILE:rxc> --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/classic-rxi1-imports"
      -o "${_check_assembler_stem}"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_assembler.crexx"
    COMMAND $<TARGET_FILE:rxas> -o "${_check_assembler_stem}"
      "${_check_assembler_stem}"
    DEPENDS rxc rxas rrxas_classic_rxi1_imports ${_classic_rxi1_imports}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_assembler.crexx"
    VERBATIM)
  add_custom_target(rrxas_check_assembler_driver DEPENDS "${_check_assembler_stem}.rxbin")

  set(_assembler_panel_args)
  set(_assembler_has_g FALSE)
  if(CREXX_BUILD_RESEARCH_COMPILERS)
    foreach(_assembler_language IN LISTS CREXX_RESEARCH_LANGUAGES)
      string(TOLOWER "${_assembler_language}" _assembler_language)
      if(_assembler_language STREQUAL "g")
        set(_assembler_has_g TRUE)
      endif()
    endforeach()
  endif()
  if(NOT _assembler_has_g)
    list(APPEND _assembler_panel_args --without-source-consumers)
  endif()
  add_test(NAME rrxas_off_panel_rxbvm
    COMMAND $<TARGET_FILE:rxbvm>
      "${_check_assembler_stem}.rxbin"
      "${CMAKE_BINARY_DIR}/bin/library.rxbin"
      $<TARGET_FILE:fs>
      -a
      --root "${CMAKE_SOURCE_DIR}"
      --build "${CMAKE_BINARY_DIR}"
      --here "${CMAKE_CURRENT_SOURCE_DIR}/tests"
      --command "$<TARGET_FILE:llrxas>"
      --work "${CMAKE_CURRENT_BINARY_DIR}/checks/assembler"
      ${_assembler_panel_args})
  set_tests_properties(rrxas_off_panel_rxbvm PROPERTIES
    PASS_REGULAR_EXPRESSION "RXAS_OFF_PANEL[|]PASS"
    TIMEOUT 600 RUN_SERIAL TRUE LABELS "level-l;research;rxas;component")
  set(_assembler_panel_prep rrxas_check_assembler_driver llrxas rxdas rxas rxlink rxbvm library fs)
  if(_assembler_has_g)
    list(APPEND _assembler_panel_prep llcompiler_llrxc-g_opt)
  endif()
  crexx_register_test_prep_targets(TESTS rrxas_off_panel_rxbvm
    TARGETS ${_assembler_panel_prep})

  # Minimum service/frontier control is reusable before the early Release
  # checkpoint. The eight curated family groups are the later finite panel.
  set(_fast_service "${CMAKE_CURRENT_BINARY_DIR}/assembly-service")
  crexx_add_fixture_command(OUTPUT "${_fast_service}-linked.rxbin"
    BYPRODUCTS "${_fast_service}.rxas" "${_fast_service}.rxbin"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/assembler-imports" -o "${_fast_service}"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/assembler-installed.crexx"
    COMMAND $<TARGET_FILE:rxas> "${_fast_service}"
    COMMAND $<TARGET_FILE:rxlink> -o "${_fast_service}-linked"
      "${_fast_service}.rxbin" ${_assembler_images}
    DEPENDS rxc rxas rxlink rrxas_command_imports ${_assembler_imports}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/assembler-installed.crexx" VERBATIM)
  add_custom_target(rrxas_assembly_service DEPENDS "${_fast_service}-linked.rxbin")
  add_test(NAME rrxas_fast_service_rxbvm COMMAND ${CMAKE_COMMAND}
    "-DVM=$<TARGET_FILE:rxbvm>" "-DCLIENT=${_fast_service}-linked.rxbin"
    "-DWORKER=${_self_assemble}-linked.rxbin"
    "-DCOMMAND_FILE=$<TARGET_FILE:llrxas>" "-DRXDAS=$<TARGET_FILE:rxdas>"
    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/fast-service"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-fast-service.cmake")
  set_tests_properties(rrxas_fast_service_rxbvm PROPERTIES
    TIMEOUT 300 RUN_SERIAL TRUE LABELS "level-l;research;rxas;fast;component")
  crexx_register_test_prep_targets(TESTS rrxas_fast_service_rxbvm
    TARGETS rrxas_assembly_service rrxas_self_assemble llrxas rxdas rxbvm)
  add_test(NAME rrxas_generated_quality_rxbvm COMMAND ${CMAKE_COMMAND}
    "-DVM=$<TARGET_FILE:rxbvm>" "-DWORKER=${_self_assemble}-linked.rxbin"
    "-DRXLINK=$<TARGET_FILE:rxlink>" "-DRXDAS=$<TARGET_FILE:rxdas>"
    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/generated-quality"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-generated-quality.cmake")
  set_tests_properties(rrxas_generated_quality_rxbvm PROPERTIES
    TIMEOUT 45 PASS_REGULAR_EXPRESSION "RXAS_GENERATED_QUALITY[|]PASS"
    LABELS "level-l;research;rxas;component")
  crexx_register_test_prep_targets(TESTS rrxas_generated_quality_rxbvm
    TARGETS rrxas_self_assemble llrxas rxbvm rxlink rxdas)
  add_test(NAME rrxas_aggregate_copy_rxbvm COMMAND ${CMAKE_COMMAND}
    "-DRXAS=$<TARGET_FILE:llrxas>" "-DRXDAS=$<TARGET_FILE:rxdas>"
    "-DRXLINK=$<TARGET_FILE:rxlink>" "-DVM=$<TARGET_FILE:rxbvm>"
    "-DLIBRARY=${CMAKE_BINARY_DIR}/bin/library.rxbin"
    "-DSOURCE_ROOT=${CMAKE_CURRENT_SOURCE_DIR}/tests/aggregate-copy"
    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/aggregate-copy"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-aggregate-copy.cmake")
  set_tests_properties(rrxas_aggregate_copy_rxbvm PROPERTIES
    PASS_REGULAR_EXPRESSION "RXAS_AGGREGATE_COPY[|]PASS"
    TIMEOUT 600 RUN_SERIAL TRUE LABELS "level-l;research;rxas;aggregate;component")
  crexx_register_test_prep_targets(TESTS rrxas_aggregate_copy_rxbvm
    TARGETS llrxas rxdas rxlink rxbvm library)
  set(_bytecopy_driver "${CMAKE_CURRENT_BINARY_DIR}/bytecopy-driver")
  crexx_add_fixture_command(OUTPUT "${_bytecopy_driver}-linked.rxbin"
    BYPRODUCTS "${_bytecopy_driver}.rxas" "${_bytecopy_driver}.rxbin"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/assembler-imports" -o "${_bytecopy_driver}"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/bytecopy-driver.crexx"
    COMMAND $<TARGET_FILE:rxas> "${_bytecopy_driver}"
    COMMAND $<TARGET_FILE:rxlink> -s -o "${_bytecopy_driver}-linked"
      "${_bytecopy_driver}.rxbin" ${_assembler_images}
    DEPENDS rxc rxas rxlink rrxas_command_imports ${_assembler_imports}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/bytecopy-driver.crexx" VERBATIM)
  add_custom_target(rrxas_bytecopy_driver DEPENDS "${_bytecopy_driver}-linked.rxbin")
  add_test(NAME rrxas_bytecopy_rxbvm COMMAND ${CMAKE_COMMAND}
    "-DRXAS=$<TARGET_FILE:llrxas>" "-DRXDAS=$<TARGET_FILE:rxdas>"
    "-DVM=$<TARGET_FILE:rxbvm>" "-DGENERATOR=${_bytecopy_driver}-linked.rxbin"
    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/bytecopy"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-bytecopy.cmake")
  set_tests_properties(rrxas_bytecopy_rxbvm PROPERTIES
    PASS_REGULAR_EXPRESSION "RXAS_BYTECOPY[|]PASS"
    TIMEOUT 120 RUN_SERIAL TRUE LABELS "level-l;research;rxas;fast;component")
  crexx_register_test_prep_targets(TESTS rrxas_bytecopy_rxbvm
    TARGETS rrxas_bytecopy_driver llrxas rxdas rxbvm)

  foreach(_fast_group IN ITEMS local control storage components comparison mapping guards joined)
    set(_fast_test "rrxas_fast_${_fast_group}_rxbvm")
    add_test(NAME "${_fast_test}" COMMAND ${CMAKE_COMMAND}
      "-DRXAS=$<TARGET_FILE:llrxas>" "-DRXDAS=$<TARGET_FILE:rxdas>"
      "-DRXLINK=$<TARGET_FILE:rxlink>" "-DVM=$<TARGET_FILE:rxbvm>"
      "-DLIBRARY=${CMAKE_BINARY_DIR}/bin/library.rxbin"
      "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}/tests/rxas_optimizer"
      "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/fast/${_fast_group}"
      "-DGROUP=${_fast_group}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-fast-families.cmake")
    set_tests_properties("${_fast_test}" PROPERTIES
      PASS_REGULAR_EXPRESSION "RXAS_FAST_FAMILIES[|]${_fast_group}[|]PASS"
      TIMEOUT 600 RUN_SERIAL TRUE LABELS "level-l;research;rxas;fast;component")
    crexx_register_test_prep_targets(TESTS "${_fast_test}"
      TARGETS llrxas rxdas rxlink rxbvm library)
  endforeach()

  set(_scaling_driver "${CMAKE_CURRENT_BINARY_DIR}/scaling-driver")
  crexx_add_fixture_command(OUTPUT "${_scaling_driver}-linked.rxbin"
    BYPRODUCTS "${_scaling_driver}.rxas" "${_scaling_driver}.rxbin"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/assembler-imports" -o "${_scaling_driver}"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/scaling-driver.crexx"
    COMMAND $<TARGET_FILE:rxas> "${_scaling_driver}"
    COMMAND $<TARGET_FILE:rxlink> -s -o "${_scaling_driver}-linked"
      "${_scaling_driver}.rxbin" ${_assembler_images}
    DEPENDS rxc rxas rxlink rrxas_command_imports ${_assembler_imports}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/scaling-driver.crexx" VERBATIM)
  add_custom_target(rrxas_scaling_driver DEPENDS "${_scaling_driver}-linked.rxbin")
  add_test(NAME rrxas_fast_scaling_rxbvm COMMAND ${CMAKE_COMMAND}
    "-DVM=$<TARGET_FILE:rxbvm>" "-DDRIVER=${_scaling_driver}-linked.rxbin"
    "-DRXAS=$<TARGET_FILE:llrxas>" "-DRXFS=${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
    "-DLLBSYMBOLS=${CMAKE_BINARY_DIR}/research/level-l/compilers/levelb/opt/llbsymbols.rxas"
    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/fast/scaling"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-fast-scaling.cmake")
  set_tests_properties(rrxas_fast_scaling_rxbvm PROPERTIES
    PASS_REGULAR_EXPRESSION "RXAS_FAST_SCALING_GATE[|]PASS"
    TIMEOUT 180 RUN_SERIAL TRUE LABELS "level-l;research;rxas;fast;component")
  crexx_register_test_prep_targets(TESTS rrxas_fast_scaling_rxbvm
    TARGETS rrxas_scaling_driver llrxas rxbvm fs)

  add_test(NAME rrxas_off_installed_rxbvm COMMAND ${CMAKE_COMMAND}
    "-DCOMMAND_BUILD=${CMAKE_BINARY_DIR}/langtools/rxas"
    "-DCOMMAND_FILE=$<TARGET_FILE:llrxas>"
    "-DCONFIG=$<CONFIG>"
    "-DVM=$<TARGET_FILE:rxbvm>"
    "-DLIBRARY=${CMAKE_BINARY_DIR}/bin/library.rxbin"
    "-DRXFS=$<TARGET_FILE:fs>"
    "-DCHECKER=${_check_assembler_stem}.rxbin"
    "-DROOT=${CMAKE_SOURCE_DIR}"
    "-DBUILD=${CMAKE_BINARY_DIR}"
    "-DHERE=${CMAKE_CURRENT_SOURCE_DIR}/tests"
    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/assembler-installed"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-installed-assembler.cmake")
  set_tests_properties(rrxas_off_installed_rxbvm PROPERTIES
    PASS_REGULAR_EXPRESSION "RXAS_OFF_PANEL[|]PASS"
    TIMEOUT 300 RUN_SERIAL TRUE LABELS "level-l;research;rxas;component;install")
  crexx_register_test_prep_targets(TESTS rrxas_off_installed_rxbvm
    TARGETS rrxas_check_assembler_driver llrxas rxc rxas rxlink rxbvm
      library rxfnsl rxfnsl_analysis rxfnsl_rxas rxfnsl_rxas_assemble rxfnsl_execute
      llrxastext llfileoutput llbinmeta fs)
  crexx_schedule_directory_qa_tier_finalization()
endif()
