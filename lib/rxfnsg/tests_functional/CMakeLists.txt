cmake_minimum_required(VERSION 3.24)

project(test_rxfnsg)

enable_testing()

include(${CMAKE_SOURCE_DIR}/cmake/CrexxTestModes.cmake)
include(${CMAKE_SOURCE_DIR}/cmake/CrexxSmokeTests.cmake)
include(${CMAKE_SOURCE_DIR}/cmake/CrexxConcurrencyTests.cmake)

set(REXXBINS
  ts_http_service_contract
  ts_llm_ollama
  ts_llm_providers
  ts_llm_common
  ts_rxsocket
  ts_socket_tls_live
  ts_regex
  ts_fmtmask
  ts_qlibrary
  ts_qwordlength
)

set(LIBRPATH ${CMAKE_BINARY_DIR}/bin/library)
set(RXFNSG_RPATH ${CMAKE_BINARY_DIR}/bin/rxfnsg)

add_custom_target(testrxfnsg ALL)

# One optimized product-VM contract. Existing HTTP/LLM consumers retain the
# mode/engine boundaries; this fixture owns private cleanup and alias cases.
# Compose the real implementation with its private control body, rather than
# adding public diagnostic exports or production failure-injection arguments.
set(_http_owner_source_dir "${CMAKE_CURRENT_BINARY_DIR}/http-owner-source")
file(MAKE_DIRECTORY "${_http_owner_source_dir}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/../rexx/http.crexx")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../rexx/http.crexx" HTTP_OWNER_IMPLEMENTATION)
configure_file(ts_http_owner_lifecycle.crexx.in
  "${_http_owner_source_dir}/ts_http_owner_lifecycle.crexx" @ONLY)
unset(HTTP_OWNER_IMPLEMENTATION)
set(_http_owner_program "${CMAKE_CURRENT_BINARY_DIR}/ts_http_owner_lifecycle")
get_target_property(_http_owner_stage_g_root rxfnsg BINARY_DIR)
set(_http_owner_stage_g_work "${_http_owner_stage_g_root}/stage-g/work")
set(_http_owner_rxsocket "${_http_owner_stage_g_work}/members/rxsocket/rxsocket.rxbin")
set(_http_owner_codec "${_http_owner_stage_g_work}/members/httpcodec/httpcodec.rxbin")
set(_http_owner_core "${_http_owner_stage_g_work}/members/httpcore/httpcore.rxbin")
# The Level G builder's scratch imports do not exist when QA restores its
# products. Stage the fixture's declarations from the same five link inputs.
set(_http_owner_import_dir "${CMAKE_CURRENT_BINARY_DIR}/http-owner-imports")
crexx_add_import_root(ts_http_owner_imports
  DIRECTORY "${_http_owner_import_dir}"
  OUTPUT_VARIABLE _http_owner_imports
  FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
    "${_http_owner_rxsocket}" "${_http_owner_codec}" "${_http_owner_core}"
  DEPENDS library classlib rxfnsg)
crexx_add_fixture_command(
  OUTPUT "${_http_owner_program}-linked.rxbin"
  BYPRODUCTS "${_http_owner_program}.rxas" "${_http_owner_program}.rxbin"
  COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
    -i "${_http_owner_import_dir}"
    -o "${_http_owner_program}" ts_http_owner_lifecycle.crexx
  COMMAND $<TARGET_FILE:rxas> -o "${_http_owner_program}" "${_http_owner_program}"
  COMMAND $<TARGET_FILE:rxlink> -o "${_http_owner_program}-linked" "${_http_owner_program}"
    "${LIBRPATH}" "${CMAKE_BINARY_DIR}/bin/classlib" "${_http_owner_rxsocket}" "${_http_owner_codec}" "${_http_owner_core}"
  DEPENDS rxc rxas rxlink compiler_exit_bin library classlib rxfnsg
    ts_http_owner_imports ${_http_owner_imports}
    "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
    "${CMAKE_BINARY_DIR}/bin/library.rxbin"
    "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
    "${_http_owner_rxsocket}" "${_http_owner_codec}" "${_http_owner_core}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../rexx/http.crexx"
    "${CMAKE_CURRENT_SOURCE_DIR}/ts_http_owner_lifecycle.crexx.in"
    "${_http_owner_source_dir}/ts_http_owner_lifecycle.crexx"
  WORKING_DIRECTORY "${_http_owner_source_dir}"
  VERBATIM)
add_custom_target(ts_http_owner_lifecycle_artifact
  DEPENDS "${_http_owner_program}-linked.rxbin")
add_dependencies(testrxfnsg ts_http_owner_lifecycle_artifact)
add_dependencies(ts_http_owner_lifecycle_artifact rxvm)
string(CONFIGURE [=[
execute_process(COMMAND [==[@CREXX_RXVM_EXECUTABLE@]==] [==[@_http_owner_program@-linked]==]
  WORKING_DIRECTORY [==[@CMAKE_CURRENT_BINARY_DIR@]==]
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result STREQUAL "0" OR NOT error STREQUAL "")
  message(FATAL_ERROR "HTTP lifecycle failed (${result}): ${output}${error}")
endif()
string(REPLACE "\r\n" "\n" output "${output}")
if(NOT output STREQUAL "PASS: HTTP stable controller lifecycle\n")
  message(FATAL_ERROR "HTTP lifecycle output mismatch: ${output}")
endif()
message(STATUS "PASS: HTTP stable controller lifecycle")
]=] _http_owner_runtime_content @ONLY)
set(_http_owner_runtime_script "${CMAKE_CURRENT_BINARY_DIR}/ts_http_owner_lifecycle_runtime.cmake")
file(GENERATE OUTPUT "${_http_owner_runtime_script}" CONTENT "${_http_owner_runtime_content}")
add_test(NAME ts_http_owner_lifecycle COMMAND ${CMAKE_COMMAND} -P "${_http_owner_runtime_script}")
set_tests_properties(ts_http_owner_lifecycle PROPERTIES
  LABELS "http;ownership;levelg;library" TIMEOUT 0
  CREXX_PREP_TARGETS "ts_http_owner_lifecycle_artifact;rxvm")

# Exercise real HTTP requests against a private loopback listener.
add_custom_target(ts_llm_http_fixture)
add_dependencies(testrxfnsg ts_llm_http_fixture)
foreach(_llm_mode noopt opt)
  set(_llm_flags)
  if(_llm_mode STREQUAL "noopt")
    set(_llm_flags -n)
  endif()
  set(_llm_program "${CMAKE_CURRENT_BINARY_DIR}/llm_http_fixture_${_llm_mode}")
  crexx_add_tool_command(OUTPUT "${_llm_program}-linked.rxbin"
    COMMAND $<TARGET_FILE:rxc> --no-exe-import ${_llm_flags}
      -i "${CMAKE_BINARY_DIR}/bin" -o "${_llm_program}"
      "${CMAKE_CURRENT_SOURCE_DIR}/ts_llm_http_common.crexx"
    COMMAND $<TARGET_FILE:rxas> ${_llm_flags} -o "${_llm_program}" "${_llm_program}"
    COMMAND $<TARGET_FILE:rxlink> -o "${_llm_program}-linked" "${_llm_program}"
      "${LIBRPATH}" "${CMAKE_BINARY_DIR}/bin/classlib" "${RXFNSG_RPATH}"
    DEPENDS rxc rxas rxlink library classlib rxfnsg compiler_exit_bin
      "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin" "${CMAKE_CURRENT_SOURCE_DIR}/ts_llm_http_common.crexx"
    VERBATIM)
  add_custom_target(ts_llm_http_fixture_${_llm_mode} DEPENDS "${_llm_program}-linked.rxbin")
  add_dependencies(ts_llm_http_fixture ts_llm_http_fixture_${_llm_mode})
  crexx_add_driver_test(ts_llm_http_fixture_${_llm_mode} http_driver_fixture
      $<TARGET_FILE:rxbvm> "${_llm_program}-linked.rxbin")
  set_tests_properties(ts_llm_http_fixture_${_llm_mode} PROPERTIES
    LABELS "library;llm;http;levelg;smoke" RUN_SERIAL TRUE TIMEOUT 0
    PASS_REGULAR_EXPRESSION "PASS: all HTTP drivers"
    FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:")
  crexx_register_test_prep_targets(TESTS ts_llm_http_fixture_${_llm_mode}
    TARGETS ts_llm_http_fixture_${_llm_mode} rxbvm)
endforeach()

add_custom_target(ts_math_numeric)
add_dependencies(testrxfnsg ts_math_numeric)

set(_numeric_test_support_base
  "${CMAKE_CURRENT_BINARY_DIR}/numeric_test_support")
set(_numeric_test_support_rxbin
  "${_numeric_test_support_base}.rxbin")
set(_numeric_test_support_source
  "${CMAKE_SOURCE_DIR}/tests/support/numeric_test_support.crexx")
crexx_add_tool_command(
  OUTPUT "${_numeric_test_support_rxbin}"
  BYPRODUCTS "${_numeric_test_support_base}.rxas"
  COMMAND $<TARGET_FILE:rxc> -n
    -i "${CMAKE_BINARY_DIR}/bin"
    -o numeric_test_support
    "${_numeric_test_support_source}"
  COMMAND $<TARGET_FILE:rxas> -n
    -o numeric_test_support numeric_test_support
  DEPENDS rxc rxas compiler_exit_bin library
    "${_numeric_test_support_source}"
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
add_custom_target(rxfnsg_numeric_test_support
  DEPENDS "${_numeric_test_support_rxbin}")
add_dependencies(ts_math_numeric rxfnsg_numeric_test_support)

set(_math_numeric_runners rxbvm)
if(TARGET rxtvm)
  list(APPEND _math_numeric_runners rxtvm)
endif()

foreach(_math_numeric_runner IN LISTS _math_numeric_runners)
  crexx_add_rexx_opt_matrix(
    NAME "ts_math_numeric_${_math_numeric_runner}"
    SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/ts_math_numeric.crexx"
    TARGET_GROUP ts_math_numeric
    RUNNER "${_math_numeric_runner}"
    IMPORT_PATHS "${CMAKE_BINARY_DIR}/bin"
    RXC_FLAGS -x -s ${CMAKE_SOURCE_DIR}/tests/support
    DEPENDS library classlib rxfnsg rxfnsg_numeric_test_support
      "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
      "${CMAKE_CURRENT_SOURCE_DIR}/ts_math_numeric.crexx"
    RUNTIME_ARGS ${_numeric_test_support_base} ${LIBRPATH}
      ${CMAKE_BINARY_DIR}/bin/classlib ${RXFNSG_RPATH}
    TEST_LABELS "library;math;integer;decimal;levelg;${_math_numeric_runner}"
    REQUIRED_OUTPUT_REGEX "PASS: RCC-5C integer and decimal algorithms"
    FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
endforeach()

add_test(
  NAME rcc5c_math_contract_surface_coverage
  COMMAND ${CMAKE_COMMAND}
    -DINTEGER_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/../rexx/integer.crexx
    -DINTEGER_CONTRACT=${CMAKE_CURRENT_SOURCE_DIR}/ts_math_integer_contract.crexx
    -DDECIMAL_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/../rexx/decimal.crexx
    -DDECIMAL_CONTRACT=${CMAKE_CURRENT_SOURCE_DIR}/ts_math_decimal_contract.crexx
    -P ${CMAKE_CURRENT_SOURCE_DIR}/check_math_contract_surface.cmake)
set_tests_properties(rcc5c_math_contract_surface_coverage PROPERTIES
  LABELS "library;math;integer;decimal;levelg;contract;smoke")

foreach(_math_contract_suite IN ITEMS integer decimal)
  set(_math_contract_target "ts_math_${_math_contract_suite}_contract")
  set(_math_contract_source
    "${CMAKE_CURRENT_SOURCE_DIR}/${_math_contract_target}.crexx")
  if(_math_contract_suite STREQUAL "integer")
    set(_math_contract_output "PASS: RCC-5C exact integer contract")
  else()
    set(_math_contract_output "PASS: RCC-5C decimal mathematics contract")
  endif()

  add_custom_target("${_math_contract_target}")
  add_dependencies(testrxfnsg "${_math_contract_target}")
  add_dependencies("${_math_contract_target}" rxfnsg_numeric_test_support)

  foreach(_math_contract_runner IN LISTS _math_numeric_runners)
    crexx_add_rexx_opt_matrix(
      NAME "${_math_contract_target}_${_math_contract_runner}"
      SOURCE "${_math_contract_source}"
      TARGET_GROUP "${_math_contract_target}"
      RUNNER "${_math_contract_runner}"
      IMPORT_PATHS "${CMAKE_BINARY_DIR}/bin"
      RXC_FLAGS -x -s ${CMAKE_SOURCE_DIR}/tests/support
      DEPENDS library classlib rxfnsg rxfnsg_numeric_test_support
        "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
        "${_math_contract_source}"
      RUNTIME_ARGS ${_numeric_test_support_base} ${LIBRPATH}
        ${CMAKE_BINARY_DIR}/bin/classlib ${RXFNSG_RPATH}
      TEST_LABELS
        "library;math;${_math_contract_suite};levelg;contract;smoke;${_math_contract_runner}"
      REQUIRED_OUTPUT_REGEX "${_math_contract_output}"
      FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
  endforeach()
endforeach()

add_custom_target(ts_packed_numeric)
add_dependencies(testrxfnsg ts_packed_numeric)

foreach(_packed_numeric_runner IN LISTS _math_numeric_runners)
  crexx_add_rexx_opt_matrix(
    NAME "ts_packed_numeric_${_packed_numeric_runner}"
    SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/ts_packed_numeric.crexx"
    TARGET_GROUP ts_packed_numeric
    RUNNER "${_packed_numeric_runner}"
    IMPORT_PATHS "${CMAKE_BINARY_DIR}/bin"
    RXC_FLAGS -x
    DEPENDS library classlib rxfnsg
      "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
      "${CMAKE_CURRENT_SOURCE_DIR}/ts_packed_numeric.crexx"
    RUNTIME_ARGS ${LIBRPATH} ${CMAKE_BINARY_DIR}/bin/classlib ${RXFNSG_RPATH}
    TEST_LABELS
      "library;binary;packed;binary01;levelg;${_packed_numeric_runner}"
    REQUIRED_OUTPUT_REGEX "PASS: Level G packedfloat and packedint contract"
    FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
endforeach()

add_custom_target(ts_unicode_casefold)
add_dependencies(testrxfnsg ts_unicode_casefold)
get_filename_component(_rxunicode_casefold_table_dir
  "${RXUNICODE_CASEFOLD_TABLE_RXBIN}" DIRECTORY)

foreach(_unicode_casefold_runner IN LISTS _math_numeric_runners)
  crexx_add_rexx_opt_matrix(
    LINKED_ALL_MODES
    NAME "ts_unicode_casefold_${_unicode_casefold_runner}"
    SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/ts_unicode_casefold.crexx"
    TARGET_GROUP ts_unicode_casefold
    RUNNER "${_unicode_casefold_runner}"
    IMPORT_PATHS
      "${CMAKE_BINARY_DIR}/bin"
      "${_rxunicode_casefold_table_dir}"
    RXC_FLAGS -x
    DEPENDS
      library
      classlib
      rxfnsg
      rxunicode_casefold_source
      "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
      "${RXUNICODE_CASEFOLD_TABLE_RXBIN}"
      "${RXUNICODE_CASEFOLD_DATA}"
      "${CMAKE_CURRENT_SOURCE_DIR}/ts_unicode_casefold.crexx"
    RUNTIME_ARGS
      ${LIBRPATH}
      ${CMAKE_BINARY_DIR}/bin/classlib
      ${RXFNSG_RPATH}
      ${RXUNICODE_CASEFOLD_TABLE_RXBIN}
      -a ${RXUNICODE_CASEFOLD_DATA}
    TEST_LABELS
      "library;unicode;casefold;levelg;${_unicode_casefold_runner}"
    REQUIRED_OUTPUT_REGEX
      "PASS: rxunicode default full simple and Turkic case folding"
    FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
  set_tests_properties(
    "ts_unicode_casefold_${_unicode_casefold_runner}_noopt"
    "ts_unicode_casefold_${_unicode_casefold_runner}_opt"
    PROPERTIES TIMEOUT 0)
endforeach()

add_custom_target(ts_unicode_case_mapping)
add_dependencies(testrxfnsg ts_unicode_case_mapping)
get_filename_component(_rxunicode_case_mapping_table_dir
  "${RXUNICODE_CASE_MAPPING_TABLE_RXBIN}" DIRECTORY)

foreach(_unicode_case_mapping_runner IN LISTS _math_numeric_runners)
  crexx_add_rexx_opt_matrix(
    LINKED_ALL_MODES
    NAME "ts_unicode_case_mapping_${_unicode_case_mapping_runner}"
    SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/ts_unicode_case_mapping.crexx"
    TARGET_GROUP ts_unicode_case_mapping
    RUNNER "${_unicode_case_mapping_runner}"
    IMPORT_PATHS
      "${CMAKE_BINARY_DIR}/bin"
      "${_rxunicode_case_mapping_table_dir}"
    RXC_FLAGS -x
    DEPENDS
      library
      classlib
      rxfnsg
      rxunicode_case_mapping_source
      "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
      "${RXUNICODE_CASE_MAPPING_TABLE_RXBIN}"
      "${RXUNICODE_UNICODE_DATA}"
      "${RXUNICODE_SPECIAL_CASING_DATA}"
      "${RXUNICODE_DERIVED_CORE_DATA}"
      "${CMAKE_CURRENT_SOURCE_DIR}/ts_unicode_case_mapping.crexx"
    RUNTIME_ARGS
      ${LIBRPATH}
      ${CMAKE_BINARY_DIR}/bin/classlib
      ${RXFNSG_RPATH}
      ${RXUNICODE_CASE_MAPPING_TABLE_RXBIN}
      -a
      ${RXUNICODE_UNICODE_DATA}
      ${RXUNICODE_SPECIAL_CASING_DATA}
      ${RXUNICODE_DERIVED_CORE_DATA}
    TEST_LABELS
      "library;unicode;case;levelg;${_unicode_case_mapping_runner}"
    REQUIRED_OUTPUT_REGEX
      "PASS: rxunicode Unicode 17 default full upper and lower"
    FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
  set_tests_properties(
    "ts_unicode_case_mapping_${_unicode_case_mapping_runner}_noopt"
    "ts_unicode_case_mapping_${_unicode_case_mapping_runner}_opt"
    PROPERTIES TIMEOUT 0)
endforeach()

add_custom_target(ts_unicode_grapheme)
add_dependencies(testrxfnsg ts_unicode_grapheme)

foreach(_unicode_grapheme_runner IN LISTS _math_numeric_runners)
  crexx_add_rexx_opt_matrix(
    LINKED_ALL_MODES
    NAME "ts_unicode_grapheme_${_unicode_grapheme_runner}"
    SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/ts_unicode_grapheme.crexx"
    TARGET_GROUP ts_unicode_grapheme
    RUNNER "${_unicode_grapheme_runner}"
    IMPORT_PATHS "${CMAKE_BINARY_DIR}/bin"
    RXC_FLAGS -x
    DEPENDS
      library
      classlib
      rxfnsg
      "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
      "${RXUNICODE_GRAPHEME_TEST_DATA}"
      "${CMAKE_CURRENT_SOURCE_DIR}/ts_unicode_grapheme.crexx"
    RUNTIME_ARGS
      ${LIBRPATH}
      ${CMAKE_BINARY_DIR}/bin/classlib
      ${RXFNSG_RPATH}
      -a
      ${RXUNICODE_GRAPHEME_TEST_DATA}
    TEST_LABELS
      "library;unicode;grapheme;levelg;${_unicode_grapheme_runner}"
    REQUIRED_OUTPUT_REGEX
      "PASS: rxunicode Unicode 17 default extended graphemes"
    FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
  set_tests_properties(
    "ts_unicode_grapheme_${_unicode_grapheme_runner}_noopt"
    "ts_unicode_grapheme_${_unicode_grapheme_runner}_opt"
    PROPERTIES TIMEOUT 0)
endforeach()

add_custom_target(ts_unicode_codec)
add_dependencies(testrxfnsg ts_unicode_codec)

crexx_add_import_root(unicode_codec_test_imports
  DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/codec-imports" OUTPUT_VARIABLE _unicode_codec_imports
  FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
  DEPENDS library classlib rxfnsg)
set(_unicode_codec_data
  "${RXUNICODE_WINDOWS1252_DATA}" "${RXUNICODE_IBM437_DATA}"
  "${RXUNICODE_IBM850_DATA}" "${RXUNICODE_IBM1047_DATA}")
set(_unicode_codec_workload boundary)
if(CREXX_QA_AUDIT_NATIVE_SOURCES)
  set(_unicode_codec_workload full)
endif()
# Prepare each image once. CTests share it across engines and do no linking.
foreach(_unicode_codec_mode IN ITEMS noopt opt)
  set(_unicode_codec_flags)
  if(_unicode_codec_mode STREQUAL "noopt")
    set(_unicode_codec_flags -n)
  endif()
  set(_unicode_codec_base "${CMAKE_CURRENT_BINARY_DIR}/ts_unicode_codec_${_unicode_codec_mode}")
  crexx_add_fixture_command(OUTPUT "${_unicode_codec_base}-linked.rxbin"
    BYPRODUCTS "${_unicode_codec_base}.rxas" "${_unicode_codec_base}.rxbin"
    COMMAND $<TARGET_FILE:rxc> ${_unicode_codec_flags} -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/codec-imports" -o "${_unicode_codec_base}"
      "${CMAKE_CURRENT_SOURCE_DIR}/ts_unicode_codec.crexx"
    COMMAND $<TARGET_FILE:rxas> ${_unicode_codec_flags} "${_unicode_codec_base}"
    COMMAND $<TARGET_FILE:rxlink> -s -o "${_unicode_codec_base}-linked" "${_unicode_codec_base}"
      "${LIBRPATH}" "${CMAKE_BINARY_DIR}/bin/classlib" "${RXFNSG_RPATH}"
    DEPENDS rxc rxas rxlink compiler_exit_bin unicode_codec_test_imports ${_unicode_codec_imports}
      ${_unicode_codec_data} "${CMAKE_CURRENT_SOURCE_DIR}/ts_unicode_codec.crexx"
    VERBATIM)
  set(_unicode_codec_artifact "ts_unicode_codec_${_unicode_codec_mode}_artifact")
  add_custom_target(${_unicode_codec_artifact} DEPENDS "${_unicode_codec_base}-linked.rxbin")
  add_dependencies(ts_unicode_codec ${_unicode_codec_artifact})
  _crexx_register_linked_opt_artifact(${_unicode_codec_artifact})
  foreach(_unicode_codec_runner IN LISTS _math_numeric_runners)
    set(_unicode_codec_test "ts_unicode_codec_${_unicode_codec_runner}_${_unicode_codec_mode}")
    add_test(NAME ${_unicode_codec_test}
      COMMAND $<TARGET_FILE:${_unicode_codec_runner}>
        "${_unicode_codec_base}-linked.rxbin" -a ${_unicode_codec_data} ${_unicode_codec_workload})
    set_tests_properties(${_unicode_codec_test} PROPERTIES
      LABELS "library;unicode;codec;levelg;optimizer-parity;${_unicode_codec_runner}"
      TIMEOUT 0
      PASS_REGULAR_EXPRESSION "PASS: rxunicode strict and replacement Unicode legacy codecs ${_unicode_codec_workload}"
      FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:")
    crexx_register_test_prep_targets(TESTS ${_unicode_codec_test}
      TARGETS ${_unicode_codec_artifact} ${_unicode_codec_runner})
    add_dependencies(ts_unicode_codec ${_unicode_codec_runner})
  endforeach()
endforeach()
if(NOT CREXX_QA_AUDIT_NATIVE_SOURCES)
  add_test(NAME ts_unicode_codec_full
    COMMAND $<TARGET_FILE:${CREXX_DEFAULT_VM_TARGET}>
      "${CMAKE_CURRENT_BINARY_DIR}/ts_unicode_codec_opt-linked.rxbin" -a ${_unicode_codec_data} full)
  set_tests_properties(ts_unicode_codec_full PROPERTIES
    LABELS "library;unicode;codec;levelg;${CREXX_DEFAULT_VM_TARGET}"
    TIMEOUT 0
    PASS_REGULAR_EXPRESSION "PASS: rxunicode strict and replacement Unicode legacy codecs full scalars=1112064"
    FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:")
  crexx_register_test_prep_targets(TESTS ts_unicode_codec_full
    TARGETS ts_unicode_codec_opt_artifact ${CREXX_DEFAULT_VM_TARGET})
endif()

add_custom_target(ts_unicode_normalization)
add_dependencies(testrxfnsg ts_unicode_normalization)

foreach(_unicode_normalization_runner IN LISTS _math_numeric_runners)
  crexx_add_rexx_opt_matrix(
    LINKED_ALL_MODES
    NAME "ts_unicode_normalization_${_unicode_normalization_runner}"
    SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/ts_unicode_normalization.crexx"
    TARGET_GROUP ts_unicode_normalization
    RUNNER "${_unicode_normalization_runner}"
    IMPORT_PATHS "${CMAKE_BINARY_DIR}/bin"
    RXC_FLAGS -x
    DEPENDS
      library
      classlib
      rxfnsg
      "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
      "${RXUNICODE_NORMALIZATION_TEST_DATA}"
      "${CMAKE_CURRENT_SOURCE_DIR}/ts_unicode_normalization.crexx"
    RUNTIME_ARGS
      ${LIBRPATH}
      ${CMAKE_BINARY_DIR}/bin/classlib
      ${RXFNSG_RPATH}
      -a
      ${RXUNICODE_NORMALIZATION_TEST_DATA}
    TEST_LABELS
      "library;unicode;normalization;levelg;${_unicode_normalization_runner}"
    REQUIRED_OUTPUT_REGEX
      "PASS: rxunicode Unicode 17 four-form normalization"
    FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
  set_tests_properties(
    "ts_unicode_normalization_${_unicode_normalization_runner}_noopt"
    "ts_unicode_normalization_${_unicode_normalization_runner}_opt"
    PROPERTIES TIMEOUT 0)
  # Exercise the complete Unicode data set once per nightly platform.
  # The second engine still executes the other Unicode contracts nightly.
  if(_unicode_normalization_runner STREQUAL "rxtvm")
    set_property(TEST ts_unicode_normalization_rxtvm_opt PROPERTY CREXX_EXTENDED_QA alternate-vm)
  endif()
  if(CREXX_QA_AUDIT_NATIVE_SOURCES)
    # SAN-QA-020 requires isolation under instrumentation. Ordinary cells
    # read shared immutable inputs and use private process/link state.
    set_tests_properties(
      "ts_unicode_normalization_${_unicode_normalization_runner}_noopt"
      "ts_unicode_normalization_${_unicode_normalization_runner}_opt"
      PROPERTIES RUN_SERIAL TRUE)
  endif()
endforeach()

# CTest covers the full rxfnsg link as well as execution. Limit concurrent
# library links in packed Debug builds. Preserve explicit deadline tests
# and the serial rules for negative cases and instrumented runs.
set(_service_link_budget TIMEOUT 0)
if(NOT CREXX_QA_AUDIT_NATIVE_SOURCES)
  list(APPEND _service_link_budget PROCESSORS 6)
endif()
foreach(_binfile IN LISTS REXXBINS)
  get_filename_component(_basename "${_binfile}" NAME_WE)

  set(_rexx_file "${CMAKE_CURRENT_SOURCE_DIR}/${_basename}.crexx")

  add_custom_target("${_basename}")
  add_dependencies(testrxfnsg "${_basename}")
  crexx_add_rexx_opt_matrix(
    NAME "${_basename}"
    SOURCE "${_rexx_file}"
    TARGET_GROUP "${_basename}"
    IMPORT_PATHS "${CMAKE_BINARY_DIR}/bin"
    RXC_FLAGS -x
    DEPENDS library classlib rxfnsg "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin" "${_rexx_file}"
    RUNTIME_ARGS ${LIBRPATH} ${CMAKE_BINARY_DIR}/bin/classlib ${RXFNSG_RPATH}
  )
  set_tests_properties("${_basename}_opt" PROPERTIES ${_service_link_budget})
endforeach()

set_tests_properties(ts_llm_ollama_noopt ts_llm_ollama_opt
  PROPERTIES PASS_REGULAR_EXPRESSION "PASS: rxfnsg llm ollama helpers")
set_tests_properties(ts_llm_providers_noopt ts_llm_providers_opt
  PROPERTIES PASS_REGULAR_EXPRESSION "PASS: rxfnsg llm provider helpers")
set_tests_properties(ts_http_service_contract_noopt ts_http_service_contract_opt
  PROPERTIES PASS_REGULAR_EXPRESSION "PASS: Level G HTTP service interface supplies the canonical dispatch adapter")
set_tests_properties(ts_rxsocket_noopt ts_rxsocket_opt
  PROPERTIES PASS_REGULAR_EXPRESSION "PASS: rxsocket loopback")
set_tests_properties(ts_socket_tls_live_noopt ts_socket_tls_live_opt
  PROPERTIES PASS_REGULAR_EXPRESSION "PASS: rxsocket TLS live smoke")
set_tests_properties(ts_regex_noopt ts_regex_opt
  PROPERTIES PASS_REGULAR_EXPRESSION "ALL TESTS PASSED")
set_tests_properties(ts_fmtmask_noopt ts_fmtmask_opt
  PROPERTIES PASS_REGULAR_EXPRESSION "PASS: fmtmask")
set_tests_properties(ts_qlibrary_noopt ts_qlibrary_opt
  PROPERTIES PASS_REGULAR_EXPRESSION "PASS: quote-aware library")
set_tests_properties(ts_qwordlength_noopt ts_qwordlength_opt
  PROPERTIES PASS_REGULAR_EXPRESSION "PASS: qwordlength")
crexx_label_concurrency_tests(SP07
  ts_http_service_contract_noopt
  ts_http_service_contract_opt
  ts_llm_ollama_noopt
  ts_llm_ollama_opt
  ts_llm_providers_noopt
  ts_llm_providers_opt)

crexx_label_smoke_tests(
        ts_llm_providers_noopt
        ts_rxsocket_noopt
)

add_custom_target(ts_http_pooled)
add_dependencies(testrxfnsg ts_http_pooled)

set(_http_pooled_runners rxbvm)
if(TARGET rxtvm)
  list(APPEND _http_pooled_runners rxtvm)
endif()

add_custom_target(ts_http_server)
add_dependencies(testrxfnsg ts_http_server)

add_custom_target(ts_http_server_failures)
add_dependencies(testrxfnsg ts_http_server_failures)

foreach(_http_runner IN LISTS _http_pooled_runners)
  crexx_add_rexx_opt_matrix(
    LINKED_ALL_MODES
    NAME "ts_http_server_${_http_runner}"
    SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/ts_http_server.crexx"
    TARGET_GROUP ts_http_server
    RUNNER "${_http_runner}"
    IMPORT_PATHS "${CMAKE_BINARY_DIR}/bin"
    RXC_FLAGS -x
    DEPENDS library classlib rxfnsg "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin" "${CMAKE_CURRENT_SOURCE_DIR}/ts_http_server.crexx"
    RUNTIME_ARGS ${LIBRPATH} ${CMAKE_BINARY_DIR}/bin/classlib ${RXFNSG_RPATH}
    TEST_LABELS concurrency http server levelg library "${_http_runner}"
  )
  set_tests_properties(
    "ts_http_server_${_http_runner}_noopt"
    "ts_http_server_${_http_runner}_opt"
    PROPERTIES
      PASS_REGULAR_EXPRESSION "PASS: Level G HTTP server dispatched two bounded requests to task handlers"
      ${_service_link_budget}
  )
  # Protocol completion releases the gate even after a slow-client failure.
  # Six scheduling slots bound the nested pool topology, not actual threads.
  # Retain the existing instrumented scheduling policy.
  if(CREXX_QA_AUDIT_NATIVE_SOURCES)
    set_tests_properties(
      "ts_http_server_${_http_runner}_noopt"
      "ts_http_server_${_http_runner}_opt"
      PROPERTIES RUN_SERIAL TRUE)
  endif()
  crexx_label_concurrency_tests(SP07
    "ts_http_server_${_http_runner}_noopt"
    "ts_http_server_${_http_runner}_opt")
  crexx_label_concurrency_tests(SP08
    "ts_http_server_${_http_runner}_noopt"
    "ts_http_server_${_http_runner}_opt")
endforeach()

foreach(_http_runner IN LISTS _http_pooled_runners)
  crexx_add_rexx_opt_matrix(
    LINKED_ALL_MODES
    NAME "ts_http_server_failures_${_http_runner}"
    SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/ts_http_server_failures.crexx"
    TARGET_GROUP ts_http_server_failures
    RUNNER "${_http_runner}"
    IMPORT_PATHS "${CMAKE_BINARY_DIR}/bin"
    RXC_FLAGS -x
    DEPENDS library classlib rxfnsg "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin" "${CMAKE_CURRENT_SOURCE_DIR}/ts_http_server_failures.crexx"
    RUNTIME_ARGS ${LIBRPATH} ${CMAKE_BINARY_DIR}/bin/classlib ${RXFNSG_RPATH}
    TEST_LABELS concurrency http server failure levelg library "${_http_runner}"
  )
  set_tests_properties(
    "ts_http_server_failures_${_http_runner}_noopt"
    "ts_http_server_failures_${_http_runner}_opt"
    PROPERTIES
      PASS_REGULAR_EXPRESSION "PASS: Level G HTTP server bounds unusable and failed handlers"
      # Negative handler/deadline cases retain their existing serial policy.
      RUN_SERIAL TRUE
      TIMEOUT 0
  )
  crexx_label_concurrency_tests(SP07
    "ts_http_server_failures_${_http_runner}_noopt"
    "ts_http_server_failures_${_http_runner}_opt")
  crexx_label_concurrency_tests(SP08
    "ts_http_server_failures_${_http_runner}_noopt"
    "ts_http_server_failures_${_http_runner}_opt")
endforeach()

foreach(_http_runner IN LISTS _http_pooled_runners)
  crexx_add_rexx_opt_matrix(
    LINKED_ALL_MODES
    NAME "ts_http_pooled_${_http_runner}"
    SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/ts_http_pooled.crexx"
    TARGET_GROUP ts_http_pooled
    RUNNER "${_http_runner}"
    IMPORT_PATHS "${CMAKE_BINARY_DIR}/bin"
    RXC_FLAGS -x
    DEPENDS library classlib rxfnsg "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin" "${CMAKE_CURRENT_SOURCE_DIR}/ts_http_pooled.crexx"
    RUNTIME_ARGS ${LIBRPATH} ${CMAKE_BINARY_DIR}/bin/classlib ${RXFNSG_RPATH}
    TEST_LABELS gate_f f1g http levelg library "${_http_runner}"
  )
  set_tests_properties(
    "ts_http_pooled_${_http_runner}_noopt"
    "ts_http_pooled_${_http_runner}_opt"
    PROPERTIES
      PASS_REGULAR_EXPRESSION "PASS: rxfnsg pooled HTTP reused one owned connection for four task requests"
      ${_service_link_budget}
  )
  crexx_label_concurrency_tests(SP07
    "ts_http_pooled_${_http_runner}_noopt"
    "ts_http_pooled_${_http_runner}_opt")
endforeach()

add_custom_target(ts_http_streaming)
add_dependencies(testrxfnsg ts_http_streaming)

foreach(_http_runner IN LISTS _http_pooled_runners)
  crexx_add_rexx_opt_matrix(
    LINKED_ALL_MODES
    NAME "ts_http_streaming_${_http_runner}"
    SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/ts_http_streaming.crexx"
    TARGET_GROUP ts_http_streaming
    RUNNER "${_http_runner}"
    IMPORT_PATHS "${CMAKE_BINARY_DIR}/bin"
    RXC_FLAGS -x
    DEPENDS library classlib rxfnsg "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin" "${CMAKE_CURRENT_SOURCE_DIR}/ts_http_streaming.crexx"
    RUNTIME_ARGS ${LIBRPATH} ${CMAKE_BINARY_DIR}/bin/classlib ${RXFNSG_RPATH}
    TEST_LABELS gate_f f1g http streaming levelg library "${_http_runner}"
  )
  set_tests_properties(
    "ts_http_streaming_${_http_runner}_noopt"
    "ts_http_streaming_${_http_runner}_opt"
    PROPERTIES
      PASS_REGULAR_EXPRESSION "PASS: rxfnsg HTTP fixed and chunked request response streaming with bounded backpressure"
      ${_service_link_budget}
  )
  crexx_label_concurrency_tests(SP07
    "ts_http_streaming_${_http_runner}_noopt"
    "ts_http_streaming_${_http_runner}_opt")
  crexx_label_concurrency_tests(SP08
    "ts_http_streaming_${_http_runner}_noopt"
    "ts_http_streaming_${_http_runner}_opt")
endforeach()

add_custom_target(ts_http_crexx_rag)
add_dependencies(testrxfnsg ts_http_crexx_rag)

foreach(_http_runner IN LISTS _http_pooled_runners)
  crexx_add_rexx_opt_matrix(
    LINKED_ALL_MODES
    NAME "ts_http_crexx_rag_${_http_runner}"
    SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/ts_http_crexx_rag.crexx"
    TARGET_GROUP ts_http_crexx_rag
    RUNNER "${_http_runner}"
    IMPORT_PATHS "${CMAKE_BINARY_DIR}/bin"
    RXC_FLAGS -x
    DEPENDS library classlib rxfnsg "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin" "${CMAKE_CURRENT_SOURCE_DIR}/ts_http_crexx_rag.crexx"
    RUNTIME_ARGS ${LIBRPATH} ${CMAKE_BINARY_DIR}/bin/classlib ${RXFNSG_RPATH}
    TEST_LABELS gate_f f1g http compression crexx_rag levelg library "${_http_runner}"
  )
  set_tests_properties(
    "ts_http_crexx_rag_${_http_runner}_noopt"
    "ts_http_crexx_rag_${_http_runner}_opt"
    PROPERTIES
      PASS_REGULAR_EXPRESSION "PASS: rxfnsg concurrent crexx-rag generation embedding gzip deflate integration"
      ${_service_link_budget}
  )
  crexx_label_concurrency_tests(SP07
    "ts_http_crexx_rag_${_http_runner}_noopt"
    "ts_http_crexx_rag_${_http_runner}_opt")
endforeach()

add_custom_target(ts_http_tls_live)
add_dependencies(testrxfnsg ts_http_tls_live)

foreach(_http_runner IN LISTS _http_pooled_runners)
  crexx_add_rexx_opt_matrix(
    LINKED_ALL_MODES
    NAME "ts_http_tls_live_${_http_runner}"
    SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/ts_http_tls_live.crexx"
    TARGET_GROUP ts_http_tls_live
    RUNNER "${_http_runner}"
    IMPORT_PATHS "${CMAKE_BINARY_DIR}/bin"
    RXC_FLAGS -x
    DEPENDS library classlib rxfnsg "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin" "${CMAKE_CURRENT_SOURCE_DIR}/ts_http_tls_live.crexx"
    RUNTIME_ARGS ${LIBRPATH} ${CMAKE_BINARY_DIR}/bin/classlib ${RXFNSG_RPATH}
    TEST_LABELS gate_f f1g http tls levelg library "${_http_runner}"
  )
  set_tests_properties(
    "ts_http_tls_live_${_http_runner}_noopt"
    "ts_http_tls_live_${_http_runner}_opt"
    PROPERTIES
      PASS_REGULAR_EXPRESSION "PASS: rxfnsg HTTP TLS"
      ${_service_link_budget}
  )
  crexx_label_concurrency_tests(SP07
    "ts_http_tls_live_${_http_runner}_noopt"
    "ts_http_tls_live_${_http_runner}_opt")
endforeach()

add_custom_target(ts_http_policy)
add_dependencies(testrxfnsg ts_http_policy)

foreach(_http_runner IN LISTS _http_pooled_runners)
  crexx_add_rexx_opt_matrix(
    LINKED_ALL_MODES
    NAME "ts_http_policy_${_http_runner}"
    SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/ts_http_policy.crexx"
    TARGET_GROUP ts_http_policy
    RUNNER "${_http_runner}"
    IMPORT_PATHS "${CMAKE_BINARY_DIR}/bin"
    RXC_FLAGS -x
    DEPENDS library classlib rxfnsg "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin" "${CMAKE_CURRENT_SOURCE_DIR}/ts_http_policy.crexx"
    RUNTIME_ARGS ${LIBRPATH} ${CMAKE_BINARY_DIR}/bin/classlib ${RXFNSG_RPATH}
    TEST_LABELS gate_f f1g http policy levelg library "${_http_runner}"
  )
  set_tests_properties(
    "ts_http_policy_${_http_runner}_noopt"
    "ts_http_policy_${_http_runner}_opt"
    PROPERTIES
      PASS_REGULAR_EXPRESSION "PASS: rxfnsg HTTP policy headers redirects retries ambiguity deadlines and limits"
      ${_service_link_budget}
  )
  crexx_label_concurrency_tests(SP07
    "ts_http_policy_${_http_runner}_noopt"
    "ts_http_policy_${_http_runner}_opt")
  crexx_label_concurrency_tests(SP08
    "ts_http_policy_${_http_runner}_noopt"
    "ts_http_policy_${_http_runner}_opt")
endforeach()

crexx_add_driver_test(ts_http_policy_skipped_copy_reassignment_shape check_http_accept
    "${CMAKE_CURRENT_BINARY_DIR}/ts_http_policy_rxbvm_opt"
    "$<TARGET_FILE:rxlink>" "$<TARGET_FILE:rxdas>" "${CMAKE_BINARY_DIR}/bin"
    "${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(
  ts_http_policy_skipped_copy_reassignment_shape
  PROPERTIES
    LABELS "compiler;flow;regression;http;linked_opt"
)

add_custom_target(ts_http_codec)
add_dependencies(testrxfnsg ts_http_codec)

foreach(_http_runner IN LISTS _http_pooled_runners)
  crexx_add_rexx_opt_matrix(
    LINKED_ALL_MODES
    NAME "ts_http_codec_${_http_runner}"
    SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/ts_http_codec.crexx"
    TARGET_GROUP ts_http_codec
    RUNNER "${_http_runner}"
    IMPORT_PATHS "${CMAKE_BINARY_DIR}/bin"
    RXC_FLAGS -x
    DEPENDS library classlib rxfnsg "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin" "${CMAKE_CURRENT_SOURCE_DIR}/ts_http_codec.crexx"
    RUNTIME_ARGS ${LIBRPATH} ${CMAKE_BINARY_DIR}/bin/classlib ${RXFNSG_RPATH}
    TEST_LABELS gate_f f1g http compression levelg library "${_http_runner}"
  )
  set_tests_properties(
    "ts_http_codec_${_http_runner}_noopt"
    "ts_http_codec_${_http_runner}_opt"
    PROPERTIES
      PASS_REGULAR_EXPRESSION "PASS: rxfnsg HTTP gzip deflate bounded decoder"
      TIMEOUT 0
  )
  crexx_label_concurrency_tests(SP07
    "ts_http_codec_${_http_runner}_noopt"
    "ts_http_codec_${_http_runner}_opt")
endforeach()


crexx_register_test_prep_targets(
    TESTS ts_http_policy_skipped_copy_reassignment_shape
    TARGETS ts_http_policy_rxbvm_opt_artifact rxlink rxdas qa-driver-check_http_accept)

crexx_finalize_directory_qa_tiers()
