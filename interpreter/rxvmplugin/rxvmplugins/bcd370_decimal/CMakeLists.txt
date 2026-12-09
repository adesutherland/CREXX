cmake_minimum_required(VERSION 3.24)

project(bcd370_decimal C)

set(CMAKE_C_STANDARD 99)

include(${CMAKE_SOURCE_DIR}/interpreter/rxvmplugin/RxvmPluginFunction.cmake)

set(_bcd370_inc
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/interpreter
        ${CMAKE_SOURCE_DIR}/interpreter/rxvmplugin
        ${CMAKE_SOURCE_DIR}/interpreter/rxvmplugin/rxvmplugins/mc_decimal/decnumber
        ${CMAKE_SOURCE_DIR}/third_party/utf8
        ${CMAKE_SOURCE_DIR}/platform
        ${CMAKE_SOURCE_DIR}/binutils/include)

add_dynamic_rxvmplugin_target(bcd370_decimal_dynamic bcd370_decimal.c)
target_include_directories(bcd370_decimal_dynamic PRIVATE ${_bcd370_inc})
target_link_libraries(bcd370_decimal_dynamic decnumber ${CREXX_MATH_LIBRARY})
set_target_properties(bcd370_decimal_dynamic PROPERTIES OUTPUT_NAME bcd370_decimal)

add_static_rxvmplugin_target(bcd370_decimal_manual bcd370_decimal.c)
target_include_directories(bcd370_decimal_manual PRIVATE ${_bcd370_inc})
target_link_libraries(bcd370_decimal_manual decnumber ${CREXX_MATH_LIBRARY})
target_compile_definitions(bcd370_decimal_manual PRIVATE MANUAL_PLUGIN_LINK)

add_executable(bcd370_decimal_tests bcd370_decimal_tests.c)
set_target_properties(bcd370_decimal_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
target_include_directories(bcd370_decimal_tests PRIVATE ${_bcd370_inc})
target_link_libraries(bcd370_decimal_tests rxvmplugin bcd370_decimal_manual decnumber ${CREXX_MATH_LIBRARY})

enable_testing()

add_test(NAME bcd370_decimal_selftest COMMAND bcd370_decimal_tests)
add_test(NAME bcd370_decimal_full_tests
         COMMAND $<TARGET_FILE:mc_decimal_full_tests> rxvm_bcd370_decimal)
set_tests_properties(bcd370_decimal_full_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

crexx_register_test_prep_targets(TESTS bcd370_decimal_selftest TARGETS bcd370_decimal_tests)
crexx_register_test_prep_targets(TESTS bcd370_decimal_full_tests TARGETS mc_decimal_full_tests bcd370_decimal_dynamic)

crexx_finalize_directory_qa_tiers()

crexx_install_targets(bcd370_decimal_dynamic bcd370_decimal_manual)
