cmake_minimum_required(VERSION 3.24)

# The optional shared target-I/O image owns the algorithm composition. This
# optimizer command only reads/publishes text; native RXAS remains its external
# bridge. The separate llrxas command assembles through the physical L service.
set(_images
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-target-io.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-target.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-analysis.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llrxastext.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llfileoutput.rxbin"
  "${CMAKE_BINARY_DIR}/bin/library.rxbin")
crexx_add_import_root(llrxasopt_imports
  DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/imports" OUTPUT_VARIABLE _imports
  FILES ${_images} "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
  DEPENDS rxfnsl_target_io rxfnsl_target rxfnsl_rxas rxfnsl_analysis
    rxfnsl llrxastext llfileoutput library fs)
set(_stem "${CMAKE_CURRENT_BINARY_DIR}/llrxasopt-command")
crexx_add_fixture_command(OUTPUT "${_stem}-linked.rxbin"
  BYPRODUCTS "${_stem}.rxas" "${_stem}.rxbin"
  COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
    -i "${CMAKE_CURRENT_BINARY_DIR}/imports" -o "${_stem}"
    "${CMAKE_CURRENT_SOURCE_DIR}/llrxasopt-cli.crexx"
  COMMAND $<TARGET_FILE:rxas> "${_stem}"
  COMMAND $<TARGET_FILE:rxlink> -s -o "${_stem}-linked" "${_stem}.rxbin" ${_images}
  DEPENDS rxc rxas rxlink llrxasopt_imports ${_imports}
    "${CMAKE_CURRENT_SOURCE_DIR}/llrxasopt-cli.crexx" VERBATIM)
add_custom_target(llrxasopt_bytecode DEPENDS "${_stem}-linked.rxbin")
# Structural advisory command only: existing lexer spans, no optimizer
# run and no installed launcher/public library surface.
set(_warn_stem "${CMAKE_CURRENT_BINARY_DIR}/llrxaswarn-command")
crexx_add_fixture_command(OUTPUT "${_warn_stem}-linked.rxbin"
  BYPRODUCTS "${_warn_stem}.rxas" "${_warn_stem}.rxbin"
  COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
    -i "${CMAKE_CURRENT_BINARY_DIR}/imports" -o "${_warn_stem}"
    "${CMAKE_CURRENT_SOURCE_DIR}/llrxaswarn-cli.crexx"
  COMMAND $<TARGET_FILE:rxas> "${_warn_stem}"
  COMMAND $<TARGET_FILE:rxlink> -s -o "${_warn_stem}-linked" "${_warn_stem}.rxbin" ${_images}
  DEPENDS rxc rxas rxlink llrxasopt_imports ${_imports}
    "${CMAKE_CURRENT_SOURCE_DIR}/llrxaswarn-cli.crexx" VERBATIM)
add_custom_target(llrxaswarn_bytecode DEPENDS "${_warn_stem}-linked.rxbin")
if(BUILD_TESTING AND TARGET rxbvm)
  add_test(NAME llrxas_performance_warnings_rxbvm COMMAND ${CMAKE_COMMAND}
    "-DVM=$<TARGET_FILE:rxbvm>" "-DCOMMAND_IMAGE=${_warn_stem}-linked.rxbin"
    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/performance-warnings"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-perf-warnings.cmake")
  set_tests_properties(llrxas_performance_warnings_rxbvm PROPERTIES
    TIMEOUT 180 RUN_SERIAL TRUE LABELS "level-l;rxas;component"
    PASS_REGULAR_EXPRESSION "RXAS_PERF_WARNINGS[|]PASS")
  crexx_register_test_prep_targets(TESTS llrxas_performance_warnings_rxbvm
    TARGETS llrxaswarn_bytecode rxbvm)
endif()

add_custom_command(OUTPUT "${_stem}-launcher.c"
  COMMAND $<TARGET_FILE:rxcpack> -o "${_stem}-launcher" "${_stem}-linked"
  DEPENDS rxcpack "${_stem}-linked.rxbin" VERBATIM)
add_executable(llrxasopt "${_stem}-launcher.c")
add_dependencies(llrxasopt llrxasopt_bytecode)
configure_linker_for_static_lib(llrxasopt fs)
target_link_libraries(llrxasopt rxvml rxpashim)
crexx_install_targets(llrxasopt)

# Narrow research post-link consumer. It composes shared L cleanup with a
# separate mechanical native snapshot/replacement helper, selected explicitly.
set(_post_stem "${CMAKE_CURRENT_BINARY_DIR}/llrxaspost-command")
crexx_add_import_root(llrxaspost_command_imports
  DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/postlink-imports"
  OUTPUT_VARIABLE _post_imports
  FILES ${_imports} "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
  DEPENDS llrxasopt_imports compiler_exit_bin)
crexx_add_fixture_command(OUTPUT "${_post_stem}-linked.rxbin"
  BYPRODUCTS "${_post_stem}.rxas" "${_post_stem}.rxbin"
  COMMAND $<TARGET_FILE:rxc> --no-exe-import
    -i "${CMAKE_CURRENT_BINARY_DIR}/postlink-imports" -o "${_post_stem}"
    "${CMAKE_CURRENT_SOURCE_DIR}/llrxaspost-cli.crexx"
  COMMAND $<TARGET_FILE:rxas> "${_post_stem}"
  COMMAND $<TARGET_FILE:rxlink> -s -o "${_post_stem}-linked" "${_post_stem}.rxbin" ${_images}
  DEPENDS rxc rxas rxlink llrxaspost_command_imports ${_post_imports}
    compiler_exit_bin "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
    "${CMAKE_CURRENT_SOURCE_DIR}/llrxaspost-cli.crexx" VERBATIM)
add_custom_target(llrxaspost_bytecode DEPENDS "${_post_stem}-linked.rxbin")
if(BUILD_TESTING)
  set(_post_owner "${CMAKE_CURRENT_BINARY_DIR}/postlink-owner")
  crexx_add_fixture_command(OUTPUT "${_post_owner}-linked.rxbin"
    BYPRODUCTS "${_post_owner}.rxas" "${_post_owner}.rxbin"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/imports" -o "${_post_owner}"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/postlink/cohort-owner.crexx"
    COMMAND $<TARGET_FILE:rxas> "${_post_owner}"
    COMMAND $<TARGET_FILE:rxlink> -s -o "${_post_owner}-linked" "${_post_owner}.rxbin" ${_images}
    DEPENDS rxc rxas rxlink llrxasopt_imports ${_imports}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/postlink/cohort-owner.crexx" VERBATIM)
  add_custom_target(llrxaspost_owner DEPENDS "${_post_owner}-linked.rxbin")
  if(TARGET rxbvm)
    add_test(NAME llrxaspost_controls_rxbvm COMMAND ${CMAKE_COMMAND}
      "-DVM=$<TARGET_FILE:rxbvm>" "-DASSEMBLER=$<TARGET_FILE:rxas>"
      "-DLINKER=$<TARGET_FILE:rxlink>" "-DHELPER=$<TARGET_FILE:llrxaspost-image>"
      "-DCOMMAND_IMAGE=${_post_stem}-linked.rxbin"
      "-DOWNER_IMAGE=${_post_owner}-linked.rxbin"
      "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/postlink"
      "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/postlink"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/postlink/check.cmake")
    set_tests_properties(llrxaspost_controls_rxbvm PROPERTIES
      PASS_REGULAR_EXPRESSION "RXAS_POSTLINK[|]PASS"
      TIMEOUT 300 RUN_SERIAL TRUE LABELS "level-l;target;component")
    crexx_register_test_prep_targets(TESTS llrxaspost_controls_rxbvm
      TARGETS llrxaspost_bytecode llrxaspost_owner llrxaspost-image rxbvm rxas rxlink)
    add_test(NAME llrxaspost_shrug_rxbvm COMMAND ${CMAKE_COMMAND}
      "-DVM=$<TARGET_FILE:rxbvm>" "-DASSEMBLER=$<TARGET_FILE:rxas>"
      "-DLINKER=$<TARGET_FILE:rxlink>" "-DHELPER=$<TARGET_FILE:llrxaspost-image>"
      "-DCOMMAND_IMAGE=${_post_stem}-linked.rxbin"
      "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/postlink"
      "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/postlink-shrug"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/postlink/shrug.cmake")
    set_tests_properties(llrxaspost_shrug_rxbvm PROPERTIES
      PASS_REGULAR_EXPRESSION "RXAS_POSTLINK_SHRUG[|]PASS"
      TIMEOUT 300 RUN_SERIAL TRUE LABELS "level-l;target;component")
    crexx_register_test_prep_targets(TESTS llrxaspost_shrug_rxbvm
      TARGETS llrxaspost_bytecode llrxaspost-image rxbvm rxas rxlink)
  endif()
endif()

set(_assembler_images "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas-assemble.rxbin" ${_images})
crexx_add_import_root(llrxas_command_imports
  DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/assembler-imports"
  OUTPUT_VARIABLE _assembler_imports
  FILES ${_assembler_images} "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
  DEPENDS rxfnsl_rxas_assemble rxfnsl_target_io rxfnsl_target rxfnsl_rxas
    rxfnsl_analysis rxfnsl llrxastext llfileoutput library fs)
set(_assembler_stem "${CMAKE_CURRENT_BINARY_DIR}/llrxas-command")
crexx_add_fixture_command(OUTPUT "${_assembler_stem}-linked.rxbin"
  BYPRODUCTS "${_assembler_stem}.rxas" "${_assembler_stem}.rxbin"
  COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
    -i "${CMAKE_CURRENT_BINARY_DIR}/assembler-imports" -o "${_assembler_stem}"
    "${CMAKE_CURRENT_SOURCE_DIR}/llrxas-cli.crexx"
  COMMAND $<TARGET_FILE:rxas> "${_assembler_stem}"
  COMMAND $<TARGET_FILE:rxlink> -s -o "${_assembler_stem}-linked"
    "${_assembler_stem}.rxbin" ${_assembler_images}
  DEPENDS rxc rxas rxlink llrxas_command_imports ${_assembler_imports}
    "${CMAKE_CURRENT_SOURCE_DIR}/llrxas-cli.crexx" VERBATIM)
add_custom_target(llrxas_bytecode DEPENDS "${_assembler_stem}-linked.rxbin")
add_custom_command(OUTPUT "${_assembler_stem}-launcher.c"
  COMMAND $<TARGET_FILE:rxcpack> -o "${_assembler_stem}-launcher"
    "${_assembler_stem}-linked"
  DEPENDS rxcpack "${_assembler_stem}-linked.rxbin" VERBATIM)
add_executable(llrxas "${_assembler_stem}-launcher.c")
add_dependencies(llrxas llrxas_bytecode)
configure_linker_for_static_lib(llrxas fs)
configure_linker_for_static_lib(llrxas llrxbin_codec PROVIDER_ID rxllbincodec)
target_link_libraries(llrxas rxvml rxpashim rxbin)
crexx_install_targets(llrxas)

# Maintained one-module driver; the coordinator owns corpus/generation runs.
# This target only prepares the public-service client and never launches it.
set(_self_assemble "${CMAKE_CURRENT_BINARY_DIR}/self-assemble")
crexx_add_fixture_command(OUTPUT "${_self_assemble}-linked.rxbin"
  BYPRODUCTS "${_self_assemble}.rxas" "${_self_assemble}.rxbin"
  COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
    -i "${CMAKE_CURRENT_BINARY_DIR}/assembler-imports" -o "${_self_assemble}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/self-assemble.crexx"
  COMMAND $<TARGET_FILE:rxas> "${_self_assemble}"
  COMMAND $<TARGET_FILE:rxlink> -s -o "${_self_assemble}-linked"
    "${_self_assemble}.rxbin" ${_assembler_images}
  DEPENDS rxc rxas rxlink llrxas_command_imports ${_assembler_imports}
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/self-assemble.crexx" VERBATIM)
add_custom_target(llrxas_self_assemble DEPENDS "${_self_assemble}-linked.rxbin")

# Optional bounded public-service census client, never auto-run.
set(_aggregate_observe "${CMAKE_CURRENT_BINARY_DIR}/aggregate-observe")
crexx_add_fixture_command(OUTPUT "${_aggregate_observe}-linked.rxbin"
  BYPRODUCTS "${_aggregate_observe}.rxas" "${_aggregate_observe}.rxbin"
  COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
    -i "${CMAKE_CURRENT_BINARY_DIR}/assembler-imports" -o "${_aggregate_observe}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/aggregate-observe.crexx"
  COMMAND $<TARGET_FILE:rxas> "${_aggregate_observe}"
  COMMAND $<TARGET_FILE:rxlink> -s -o "${_aggregate_observe}-linked"
    "${_aggregate_observe}.rxbin" ${_assembler_images}
  DEPENDS rxc rxas rxlink llrxas_command_imports ${_assembler_imports}
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/aggregate-observe.crexx" VERBATIM)
add_custom_target(llrxas_aggregate_observe DEPENDS "${_aggregate_observe}-linked.rxbin")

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
    DEPENDS rxc rxas rxlink llrxasopt_imports ${_imports}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/optimizer-service.crexx" VERBATIM)
  add_custom_target(llrxasopt_service DEPENDS "${_service}-linked.rxbin")
  add_test(NAME llrxasopt_service_rxbvm COMMAND $<TARGET_FILE:rxbvm> "${_service}-linked.rxbin")
  set_tests_properties(llrxasopt_service_rxbvm PROPERTIES
    PASS_REGULAR_EXPRESSION "RXAS_OPT_SERVICE[|]checks=[0-9]+[|]failures=0"
    TIMEOUT 300 RUN_SERIAL TRUE LABELS "level-l;target;component")
  crexx_register_test_prep_targets(TESTS llrxasopt_service_rxbvm
    TARGETS llrxasopt_service rxbvm)

  add_test(NAME llrxasopt_installed_rxbvm COMMAND ${CMAKE_COMMAND}
    "-DCOMMAND_BUILD=${CMAKE_CURRENT_BINARY_DIR}" "-DCOMMAND_FILE=$<TARGET_FILE:llrxasopt>"
    "-DCONFIG=$<CONFIG>" "-DPYTHON=${Python3_EXECUTABLE}"
    "-DCHECKER=${CMAKE_CURRENT_SOURCE_DIR}/tests/check-optimizer.py"
    "-DBUILD=${CMAKE_BINARY_DIR}" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/installed"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-installed.cmake")
  set_tests_properties(llrxasopt_installed_rxbvm PROPERTIES
    PASS_REGULAR_EXPRESSION "RXAS_OPT_INSTALLED[|]PASS"
    TIMEOUT 300 RUN_SERIAL TRUE LABELS "level-l;target;component;install")
  crexx_register_test_prep_targets(TESTS llrxasopt_installed_rxbvm
    TARGETS llrxasopt library rxas rxlink rxbvm)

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
  add_test(NAME llrxas_off_panel_rxbvm
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-assembler.py"
      --build "${CMAKE_BINARY_DIR}" --work "${CMAKE_CURRENT_BINARY_DIR}/checks/assembler"
      ${_assembler_panel_args})
  set_tests_properties(llrxas_off_panel_rxbvm PROPERTIES
    PASS_REGULAR_EXPRESSION "RXAS_OFF_PANEL[|]PASS"
    TIMEOUT 600 RUN_SERIAL TRUE LABELS "level-l;research;rxas;component")
  set(_assembler_panel_prep llrxas rxdas rxas rxlink rxbvm library)
  if(_assembler_has_g)
    list(APPEND _assembler_panel_prep llcompiler_llrxc-g_opt)
  endif()
  crexx_register_test_prep_targets(TESTS llrxas_off_panel_rxbvm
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
    DEPENDS rxc rxas rxlink llrxas_command_imports ${_assembler_imports}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/assembler-installed.crexx" VERBATIM)
  add_custom_target(llrxas_assembly_service DEPENDS "${_fast_service}-linked.rxbin")
  add_test(NAME llrxas_fast_service_rxbvm COMMAND ${CMAKE_COMMAND}
    "-DVM=$<TARGET_FILE:rxbvm>" "-DCLIENT=${_fast_service}-linked.rxbin"
    "-DWORKER=${_self_assemble}-linked.rxbin"
    "-DPROVIDER=${CMAKE_BINARY_DIR}/bin/providers/rxllbincodec.rxplugin"
    "-DCOMMAND_FILE=$<TARGET_FILE:llrxas>" "-DRXDAS=$<TARGET_FILE:rxdas>"
    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/fast-service"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-fast-service.cmake")
  set_tests_properties(llrxas_fast_service_rxbvm PROPERTIES
    TIMEOUT 300 RUN_SERIAL TRUE LABELS "level-l;research;rxas;fast;component")
  crexx_register_test_prep_targets(TESTS llrxas_fast_service_rxbvm
    TARGETS llrxas_assembly_service llrxas_self_assemble llrxas rxdas rxbvm)
  add_test(NAME llrxas_generated_quality_rxbvm COMMAND ${CMAKE_COMMAND}
    "-DVM=$<TARGET_FILE:rxbvm>" "-DWORKER=${_self_assemble}-linked.rxbin"
    "-DPROVIDER=${CMAKE_BINARY_DIR}/bin/providers/rxllbincodec.rxplugin"
    "-DRXLINK=$<TARGET_FILE:rxlink>" "-DRXDAS=$<TARGET_FILE:rxdas>"
    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/generated-quality"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-generated-quality.cmake")
  set_tests_properties(llrxas_generated_quality_rxbvm PROPERTIES
    TIMEOUT 45 PASS_REGULAR_EXPRESSION "RXAS_GENERATED_QUALITY[|]PASS"
    LABELS "level-l;research;rxas;component")
  crexx_register_test_prep_targets(TESTS llrxas_generated_quality_rxbvm
    TARGETS llrxas_self_assemble llrxas rxbvm rxlink rxdas)
  add_test(NAME llrxas_aggregate_copy_rxbvm COMMAND ${CMAKE_COMMAND}
    "-DRXAS=$<TARGET_FILE:llrxas>" "-DRXDAS=$<TARGET_FILE:rxdas>"
    "-DRXLINK=$<TARGET_FILE:rxlink>" "-DVM=$<TARGET_FILE:rxbvm>"
    "-DLIBRARY=${CMAKE_BINARY_DIR}/bin/library.rxbin"
    "-DSOURCE_ROOT=${CMAKE_CURRENT_SOURCE_DIR}/tests/aggregate-copy"
    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/aggregate-copy"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-aggregate-copy.cmake")
  set_tests_properties(llrxas_aggregate_copy_rxbvm PROPERTIES
    PASS_REGULAR_EXPRESSION "RXAS_AGGREGATE_COPY[|]PASS"
    TIMEOUT 600 RUN_SERIAL TRUE LABELS "level-l;research;rxas;aggregate;component")
  crexx_register_test_prep_targets(TESTS llrxas_aggregate_copy_rxbvm
    TARGETS llrxas rxdas rxlink rxbvm library)
  add_test(NAME llrxas_bytecopy_rxbvm COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-bytecopy.py"
    "$<TARGET_FILE:llrxas>" "$<TARGET_FILE:rxdas>" "$<TARGET_FILE:rxbvm>"
    "${CMAKE_CURRENT_BINARY_DIR}/checks/bytecopy")
  set_tests_properties(llrxas_bytecopy_rxbvm PROPERTIES
    TIMEOUT 90 RUN_SERIAL TRUE LABELS "level-l;research;rxas;fast;component")
  crexx_register_test_prep_targets(TESTS llrxas_bytecopy_rxbvm TARGETS llrxas rxdas rxbvm)
  foreach(_fast_group IN ITEMS local control storage components comparison mapping guards joined)
    set(_fast_test "llrxas_fast_${_fast_group}_rxbvm")
    set(_fast_extra_args)
    set(_fast_extra_prep)
    if(_fast_group STREQUAL "storage" OR _fast_group STREQUAL "comparison")
      list(APPEND _fast_extra_args "-DCOUNTER_OBSERVER=${_aggregate_observe}-linked.rxbin"
        "-DPROVIDER=${CMAKE_BINARY_DIR}/bin/providers/rxllbincodec.rxplugin")
      list(APPEND _fast_extra_prep llrxas_aggregate_observe)
    endif()
    add_test(NAME "${_fast_test}" COMMAND ${CMAKE_COMMAND}
      "-DRXAS=$<TARGET_FILE:llrxas>" "-DRXDAS=$<TARGET_FILE:rxdas>"
      "-DRXLINK=$<TARGET_FILE:rxlink>" "-DVM=$<TARGET_FILE:rxbvm>"
      "-DLIBRARY=${CMAKE_BINARY_DIR}/bin/library.rxbin"
      "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}/tests/rxas_optimizer"
      "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/fast/${_fast_group}"
      "-DGROUP=${_fast_group}" ${_fast_extra_args} -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-fast-families.cmake")
    set_tests_properties("${_fast_test}" PROPERTIES
      TIMEOUT 600 RUN_SERIAL TRUE LABELS "level-l;research;rxas;fast;component")
    crexx_register_test_prep_targets(TESTS "${_fast_test}"
      TARGETS llrxas rxdas rxlink rxbvm library ${_fast_extra_prep})
  endforeach()

  add_test(NAME llrxas_off_installed_rxbvm COMMAND ${CMAKE_COMMAND}
    "-DCOMMAND_BUILD=${CMAKE_CURRENT_BINARY_DIR}" "-DCOMMAND_FILE=$<TARGET_FILE:llrxas>"
    "-DCONFIG=$<CONFIG>" "-DPYTHON=${Python3_EXECUTABLE}"
    "-DCHECKER=${CMAKE_CURRENT_SOURCE_DIR}/tests/check-assembler.py"
    "-DBUILD=${CMAKE_BINARY_DIR}" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/checks/assembler-installed"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-installed-assembler.cmake")
  set_tests_properties(llrxas_off_installed_rxbvm PROPERTIES
    TIMEOUT 300 RUN_SERIAL TRUE LABELS "level-l;research;rxas;component;install")
  crexx_register_test_prep_targets(TESTS llrxas_off_installed_rxbvm
    TARGETS llrxas llrxasopt library rxlink rxbvm rxfnsl_execute llbinmeta)
  crexx_schedule_directory_qa_tier_finalization()
endif()
