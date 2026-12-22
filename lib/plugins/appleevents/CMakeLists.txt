cmake_minimum_required(VERSION 3.24)
project(rxappleevents LANGUAGES NONE)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Darwin")
  return()
endif()
enable_language(C)
enable_language(OBJC)
include(CTest)
get_filename_component(root "../../.." ABSOLUTE)
find_program(compiler rxc REQUIRED)
get_filename_component(tools "${compiler}" DIRECTORY)
get_filename_component(build "${tools}" DIRECTORY)
include("${root}/rxpa/RXPluginFunction.cmake")
add_library(crexx_rxpa_sdk INTERFACE)
target_include_directories(crexx_rxpa_sdk INTERFACE "${root}/rxpa" "${root}" "${build}/generated")
add_executable(rxpa-contract IMPORTED)
set_target_properties(rxpa-contract PROPERTIES IMPORTED_LOCATION "${tools}/rxpa-contract")
add_dynamic_plugin_target(appleevents provider.c engine.m)
add_static_plugin_target(appleevents provider.c engine.m)
set_source_files_properties(engine.m PROPERTIES COMPILE_OPTIONS -fobjc-arc)
foreach(t appleevents appleevents_static)
  target_link_libraries(${t} PRIVATE "-framework Foundation" "-framework AppKit")
  target_compile_options(${t} PRIVATE -Wall -Wextra)
endforeach()
add_rxpa_provider_package(appleevents INSTALL)
set(module "${CMAKE_BINARY_DIR}/bin/rxappleevents_address")
add_custom_command(OUTPUT "${module}.rxbin"
  COMMAND "${compiler}" -i "${CMAKE_BINARY_DIR}/bin" -o "${module}" "${CMAKE_CURRENT_SOURCE_DIR}/rexx/rxappleevents_address.crexx"
  COMMAND "${tools}/rxas" -o "${module}" "${module}"
  DEPENDS appleevents rexx/rxappleevents_address.crexx VERBATIM)
add_custom_target(facade ALL DEPENDS "${module}.rxbin")
install(FILES "${module}.rxbin" DESTINATION bin)
install(TARGETS appleevents LIBRARY DESTINATION bin)
if(BUILD_TESTING)
  set(CREXX_RXPA_PLUGIN_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/test-provider/providers")
  add_dynamic_plugin_target(appleevents_test NO_CONTRACT PROVIDER_ID rxappleevents provider.c engine.m)
  target_compile_definitions(appleevents_test PRIVATE RXAE_TEST)
  target_link_libraries(appleevents_test PRIVATE "-framework Foundation" "-framework AppKit")
  add_test(NAME address COMMAND "${CMAKE_COMMAND}" -E env
    "AE_LIB=${CMAKE_BINARY_DIR}/bin" "AE_WORK=${CMAKE_BINARY_DIR}/address"
    "AE_PROVIDERS=${CREXX_RXPA_PLUGIN_OUTPUT_DIRECTORY}"
    "${CMAKE_CURRENT_SOURCE_DIR}/run.sh" "${CMAKE_CURRENT_SOURCE_DIR}/tests/address.crexx")
  add_executable(session tests/session.m engine.m)
  target_compile_options(session PRIVATE -fobjc-arc)
  target_compile_definitions(session PRIVATE RXAE_TEST)
  target_link_libraries(session PRIVATE "-framework Foundation" "-framework AppKit")
  add_test(NAME session COMMAND session)
  foreach(mode 0 1)
    add_test(NAME smoke_native_${mode} COMMAND "${CMAKE_COMMAND}" -E env
      "AE_NATIVE=${mode}" "AE_LIB=${CMAKE_BINARY_DIR}/bin" "AE_WORK=${CMAKE_BINARY_DIR}/smoke-${mode}"
      "${CMAKE_CURRENT_SOURCE_DIR}/run.sh" "${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke.crexx")
  endforeach()
endif()

option(APPLEEVENTS_LIVE "Send Apple Events to Finder and Keynote" OFF)
if(BUILD_TESTING AND APPLEEVENTS_LIVE)
  add_test(NAME finder COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/run.sh"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/finder.crexx")
  foreach(edition classic studio)
    add_test(NAME keynote_${edition} COMMAND "${CMAKE_COMMAND}" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}"
      "-DWORK=${CMAKE_BINARY_DIR}" "-DEDITION=${edition}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/keynote.cmake")
  endforeach()
  set_tests_properties(finder keynote_classic keynote_studio PROPERTIES LABELS interactive RUN_SERIAL TRUE
    ENVIRONMENT "AE_LIB=${CMAKE_BINARY_DIR}/bin;AE_WORK=${CMAKE_BINARY_DIR}/live")
endif()
if(BUILD_TESTING)
  add_test(NAME installed COMMAND "${CMAKE_COMMAND}" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}"
    "-DWORK=${CMAKE_BINARY_DIR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/installed.cmake")
endif()
