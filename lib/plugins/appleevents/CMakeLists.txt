cmake_minimum_required(VERSION 3.24)
project(rxappleevents LANGUAGES NONE)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Darwin")
  return()
endif()
set(work "${CMAKE_CURRENT_BINARY_DIR}")
set(bin "${CMAKE_BINARY_DIR}/bin")
if(PROJECT_IS_TOP_LEVEL)
  enable_language(C)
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

enable_language(OBJC)
add_dynamic_plugin_target(appleevents provider.c engine.m)
add_static_plugin_target(appleevents provider.c engine.m)
# Clang records framework dependencies in the archive for crexx -native.
set_source_files_properties(engine.m PROPERTIES COMPILE_OPTIONS
  "-fobjc-arc;-fmodules;-fmodules-cache-path=${work}/objc-cache")
foreach(t appleevents appleevents_static)
  target_link_libraries(${t} PRIVATE "-framework Foundation" "-framework AppKit")
  target_compile_options(${t} PRIVATE -Wall -Wextra)
endforeach()
add_rxpa_provider_package(appleevents INSTALL)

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

set(runner "${CMAKE_CURRENT_SOURCE_DIR}/run.sh")
set(test_env "AE_TOOLS=${tools};AE_LIB=${bin};AE_NATIVE=0")
add_test(NAME rxappleevents_session COMMAND appleevents_session)
add_test(NAME rxappleevents_address COMMAND "${runner}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/address.crexx")
set_tests_properties(rxappleevents_address PROPERTIES ENVIRONMENT
  "${test_env};AE_WORK=${work}/address;AE_PROVIDERS=${CREXX_RXPA_PLUGIN_OUTPUT_DIRECTORY}")
foreach(mode 0 1)
  add_test(NAME rxappleevents_smoke_native_${mode} COMMAND "${runner}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke.crexx")
  set_tests_properties(rxappleevents_smoke_native_${mode} PROPERTIES ENVIRONMENT
    "AE_TOOLS=${tools};AE_LIB=${bin};AE_NATIVE=${mode};AE_WORK=${work}/smoke-${mode}")
endforeach()
add_test(NAME rxappleevents_installed COMMAND "${CMAKE_COMMAND}" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}"
  "-DWORK=${work}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/installed.cmake")
set_tests_properties(rxappleevents_installed PROPERTIES ENVIRONMENT "${test_env}")

if(APPLEEVENTS_LIVE)
  add_test(NAME rxappleevents_finder COMMAND "${runner}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/finder.crexx")
  foreach(edition classic studio)
    add_test(NAME rxappleevents_keynote_${edition} COMMAND "${CMAKE_COMMAND}" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}"
      "-DWORK=${work}" "-DEDITION=${edition}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/keynote.cmake")
  endforeach()
  set_tests_properties(rxappleevents_finder rxappleevents_keynote_classic rxappleevents_keynote_studio
    PROPERTIES LABELS interactive RUN_SERIAL TRUE ENVIRONMENT "${test_env};AE_WORK=${work}/live")
endif()

if(NOT PROJECT_IS_TOP_LEVEL)
  crexx_register_test_prep_targets(TESTS rxappleevents_session TARGETS appleevents_session)
  crexx_register_test_prep_targets(TESTS rxappleevents_address TARGETS appleevents_test)
  crexx_register_test_prep_targets(TESTS rxappleevents_address rxappleevents_smoke_native_0
    rxappleevents_smoke_native_1 rxappleevents_installed rxappleevents_finder
    rxappleevents_keynote_classic rxappleevents_keynote_studio
    TARGETS rxappleevents_address appleevents_static rxlink rxvm fs)
  crexx_register_test_prep_targets(TESTS rxappleevents_smoke_native_1 TARGETS
    rxcpack rxvml rxpashim rxvmplugin rxvmref rxvmmemory rxbin platform mc_decimal_manual decnumber avl_tree rxpa)
  crexx_finalize_directory_qa_tiers()
endif()
