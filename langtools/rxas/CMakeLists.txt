cmake_minimum_required(VERSION 3.24)

# The optional shared target-I/O image owns the algorithm composition. This
# command only reads/publishes files; native RXAS remains an external bridge.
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
add_custom_command(OUTPUT "${_stem}-launcher.c"
  COMMAND $<TARGET_FILE:rxcpack> -o "${_stem}-launcher" "${_stem}-linked"
  DEPENDS rxcpack "${_stem}-linked.rxbin" VERBATIM)
add_executable(llrxasopt "${_stem}-launcher.c")
add_dependencies(llrxasopt llrxasopt_bytecode)
configure_linker_for_static_lib(llrxasopt fs)
target_link_libraries(llrxasopt rxvml rxpashim)
crexx_install_targets(llrxasopt)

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
  crexx_schedule_directory_qa_tier_finalization()
endif()
