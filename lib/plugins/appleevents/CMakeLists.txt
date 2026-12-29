cmake_minimum_required(VERSION 3.24)
project(rxappleevents LANGUAGES NONE)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Darwin")
  return()
endif()
set(work "${CMAKE_CURRENT_BINARY_DIR}")
set(bin "${CMAKE_BINARY_DIR}/bin")
if(PROJECT_IS_TOP_LEVEL)
  enable_language(C OBJC)
  include(CTest)
  get_filename_component(root "../../.." ABSOLUTE)
  find_program(compiler rxc REQUIRED)
  get_filename_component(tools "${compiler}" DIRECTORY)
  get_filename_component(build "${tools}" DIRECTORY)
  include("${root}/rxpa/RXPluginFunction.cmake")
  include("${root}/cmake/CrexxInstall.cmake")
  add_library(crexx_rxpa_sdk INTERFACE)
  target_include_directories(crexx_rxpa_sdk INTERFACE "${root}/rxpa" "${root}" "${build}/generated")
  add_executable(rxpa-contract IMPORTED)
  set_target_properties(rxpa-contract PROPERTIES IMPORTED_LOCATION "${tools}/rxpa-contract")
else()
  set(tools "${bin}")
endif()

add_dynamic_plugin_target(appleevents provider.c engine.m)
add_static_plugin_target(appleevents provider.c engine.m)
# Clang records framework dependencies in the archive for crexx -native.
set_source_files_properties(engine.m PROPERTIES COMPILE_OPTIONS
  "-fobjc-arc;-fmodules;-fmodules-cache-path=${work}/objc-cache")
foreach(t appleevents appleevents_static)
  target_link_libraries(${t} PRIVATE "-framework Foundation" "-framework AppKit")
  target_compile_options(${t} PRIVATE -Wall -Wextra)
endforeach()
add_rxpa_provider_package(appleevents INSTALL
  SYSTEM_LIBS "-framework Foundation" "-framework AppKit")

set(module "${bin}/rxappleevents_address")
set(source "${CMAKE_CURRENT_SOURCE_DIR}/rexx/rxappleevents_address.crexx")
if(PROJECT_IS_TOP_LEVEL)
  add_custom_command(OUTPUT "${module}.rxbin"
    COMMAND "${compiler}" -i "${bin}" -o "${module}" "${source}"
    COMMAND "${tools}/rxas" -o "${module}" "${module}"
    DEPENDS appleevents "${source}" VERBATIM)
else()
  set(imports "${work}/address-imports")
  crexx_add_import_root(rxappleevents_imports DIRECTORY "${imports}"
    OUTPUT_VARIABLE import_files
    FILES "${bin}/library.rxbin" "${bin}/classlib.rxbin" "${bin}/rxcexits.rxbin"
          "${bin}/rxappleevents.rxplugin"
    DEPENDS library classlib compiler_exit_bin appleevents
    COMMENT "Staging Apple Events ADDRESS imports")
  crexx_add_tool_command(OUTPUT "${module}.rxbin"
    COMMAND $<TARGET_FILE:rxc> --no-exe-import -i "${imports}" -o "${module}" "${source}"
    COMMAND $<TARGET_FILE:rxas> -o "${module}" "${module}"
    DEPENDS rxc rxas rxappleevents_imports ${import_files} "${source}"
    VERBATIM)
endif()
add_custom_target(rxappleevents_address ALL DEPENDS "${module}.rxbin")
crexx_install_targets(appleevents appleevents_static)
crexx_install_bytecode(rxappleevents_address "${module}.rxbin")

option(APPLEEVENTS_LIVE "Send Apple Events to Finder and Keynote" OFF)
if(NOT BUILD_TESTING)
  return()
endif()

# Keep the target-free test provider out of the product and install directories.
set(CREXX_RXPA_PLUGIN_OUTPUT_DIRECTORY "${work}/test-provider/providers")
add_dynamic_plugin_target(appleevents_test NO_CONTRACT PROVIDER_ID rxappleevents provider.c engine.m)
target_compile_definitions(appleevents_test PRIVATE RXAE_TEST)
target_link_libraries(appleevents_test PRIVATE "-framework Foundation" "-framework AppKit")
add_executable(appleevents_session tests/session.m engine.m)
target_compile_options(appleevents_session PRIVATE -fobjc-arc)
target_compile_definitions(appleevents_session PRIVATE RXAE_TEST)
target_link_libraries(appleevents_session PRIVATE "-framework Foundation" "-framework AppKit")

set(runner_src "${CMAKE_CURRENT_SOURCE_DIR}/tests/run.crexx")
set(runner_bin "${work}/appleevents_runner")
if(PROJECT_IS_TOP_LEVEL)
  add_custom_command(OUTPUT "${runner_bin}.rxbin"
    COMMAND "${compiler}" -i "${bin};${tools}" -o "${runner_bin}" "${runner_src}"
    COMMAND "${tools}/rxas" -o "${runner_bin}" "${runner_bin}"
    COMMAND "${tools}/rxlink" -o "${runner_bin}" "${runner_bin}" "${tools}/library" "${tools}/classlib"
    DEPENDS "${runner_src}" VERBATIM)
  set(runner_vm "${tools}/rxvm")
else()
  set(runner_imports "${work}/runner-imports")
  crexx_add_import_root(rxappleevents_runner_imports DIRECTORY "${runner_imports}"
    OUTPUT_VARIABLE runner_import_files
    FILES "${bin}/library.rxbin" "${bin}/classlib.rxbin" "${bin}/rxcexits.rxbin"
          "${bin}/rxfs.rxplugin"
    DEPENDS library classlib compiler_exit_bin fs
    COMMENT "Staging Apple Events test runner imports")
  crexx_add_tool_command(OUTPUT "${runner_bin}.rxbin"
    COMMAND $<TARGET_FILE:rxc> --no-exe-import -i "${runner_imports}" -o "${runner_bin}" "${runner_src}"
    COMMAND $<TARGET_FILE:rxas> -o "${runner_bin}" "${runner_bin}"
    COMMAND $<TARGET_FILE:rxlink> -o "${runner_bin}" "${runner_bin}" "${bin}/library" "${bin}/classlib"
    DEPENDS rxc rxas rxlink rxappleevents_runner_imports ${runner_import_files} "${runner_src}"
    VERBATIM)
  set(runner_vm "${CREXX_RXVM_EXECUTABLE}")
endif()
add_custom_target(appleevents_runner ALL DEPENDS "${runner_bin}.rxbin")

set(runner_cmd "${runner_vm}" --provider-path "${tools}/providers" "${runner_bin}" -a)
set(test_env "AE_TOOLS=${tools};AE_LIB=${bin};AE_NATIVE=0;AE_CC=${CMAKE_C_COMPILER}")
add_test(NAME rxappleevents_session COMMAND appleevents_session)
add_test(NAME rxappleevents_address COMMAND ${runner_cmd} "${CMAKE_CURRENT_SOURCE_DIR}/tests/address.crexx")
set_tests_properties(rxappleevents_address PROPERTIES ENVIRONMENT
  "${test_env};AE_WORK=${work}/address;AE_PROVIDERS=${CREXX_RXPA_PLUGIN_OUTPUT_DIRECTORY}")
foreach(mode 0 1)
  add_test(NAME rxappleevents_smoke_native_${mode} COMMAND ${runner_cmd} "${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke.crexx")
  set_tests_properties(rxappleevents_smoke_native_${mode} PROPERTIES ENVIRONMENT
    "AE_TOOLS=${tools};AE_LIB=${bin};AE_NATIVE=${mode};AE_CC=${CMAKE_C_COMPILER};AE_WORK=${work}/smoke-${mode}")
endforeach()
if(PROJECT_IS_TOP_LEVEL OR (TARGET rxforge AND TARGET rxvm_jit_orc))
  add_test(NAME rxappleevents_smoke_forge COMMAND ${runner_cmd} "${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke.crexx")
  set_tests_properties(rxappleevents_smoke_forge PROPERTIES ENVIRONMENT
    "AE_TOOLS=${tools};AE_LIB=${bin};AE_NATIVE=2;AE_CC=${CMAKE_C_COMPILER};AE_WORK=${work}/smoke-forge")
endif()
add_test(NAME rxappleevents_installed COMMAND "${CMAKE_COMMAND}" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}"
  "-DWORK=${work}" "-DRUNNER_VM=${runner_vm}" "-DRUNNER_BIN=${runner_bin}"
  "-DTOOLS=${tools}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/installed.cmake")
set_tests_properties(rxappleevents_installed PROPERTIES ENVIRONMENT "${test_env}")

if(APPLEEVENTS_LIVE)
  add_test(NAME rxappleevents_finder COMMAND ${runner_cmd} "${CMAKE_CURRENT_SOURCE_DIR}/tests/finder.crexx")
  foreach(edition classic studio)
    add_test(NAME rxappleevents_keynote_${edition} COMMAND "${CMAKE_COMMAND}" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}"
      "-DWORK=${work}" "-DEDITION=${edition}" "-DRUNNER_VM=${runner_vm}" "-DRUNNER_BIN=${runner_bin}"
      "-DTOOLS=${tools}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/keynote.cmake")
  endforeach()
  set_tests_properties(rxappleevents_finder rxappleevents_keynote_classic rxappleevents_keynote_studio
    PROPERTIES LABELS interactive RUN_SERIAL TRUE ENVIRONMENT "${test_env};AE_WORK=${work}/live")
endif()

if(NOT PROJECT_IS_TOP_LEVEL)
  crexx_register_test_prep_targets(TESTS rxappleevents_session TARGETS appleevents_session)
  crexx_register_test_prep_targets(TESTS rxappleevents_address TARGETS appleevents_test)
  set(_ae_core_tests rxappleevents_address rxappleevents_smoke_native_0
    rxappleevents_smoke_native_1 rxappleevents_installed rxappleevents_finder
    rxappleevents_keynote_classic rxappleevents_keynote_studio)
  if(TEST rxappleevents_smoke_forge)
    list(APPEND _ae_core_tests rxappleevents_smoke_forge)
    crexx_register_test_prep_targets(TESTS rxappleevents_smoke_forge TARGETS
      rxforge rxvm_jit_orc rxvml rxpashim rxvmplugin rxvmref rxvmmemory rxbin platform
      mc_decimal_manual decnumber avl_tree rxpa)
  endif()
  crexx_register_test_prep_targets(TESTS ${_ae_core_tests}
    TARGETS rxappleevents_address appleevents appleevents_static appleevents_provider_package
            appleevents_runtime_package appleevents_runner rxc rxas rxlink rxvm fs fs_static)
  crexx_register_test_prep_targets(TESTS rxappleevents_smoke_native_1 TARGETS
    rxcpack rxvml rxpashim rxvmplugin rxvmref rxvmmemory rxbin platform mc_decimal_manual decnumber avl_tree rxpa)
  crexx_finalize_directory_qa_tiers()
endif()
