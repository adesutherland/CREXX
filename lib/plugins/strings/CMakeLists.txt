cmake_minimum_required(VERSION 3.24)
project(strings_plugin C)

set(CMAKE_C_STANDARD 99)

include(${CMAKE_SOURCE_DIR}/cmake/CrexxTestModes.cmake)
include(${CMAKE_SOURCE_DIR}/cmake/CrexxSmokeTests.cmake)

# Including RXPA Build System
include(${CMAKE_SOURCE_DIR}/rxpa/RXPluginFunction.cmake)

# Create dynamic plugin module
add_dynamic_plugin_target(_strings strings.c)
target_link_libraries(_strings PRIVATE ${CREXX_MATH_LIBRARY})

add_custom_target(strings_test ALL)
crexx_add_rexx_opt_matrix(
        NAME strings_test
        SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/strings_test.crexx
        TARGET_GROUP strings_test
        IMPORT_PATHS ${CMAKE_BINARY_DIR}/bin ${CMAKE_CURRENT_BINARY_DIR}
        DEPENDS library _strings
        RUNTIME_ARGS rx_strings ${CMAKE_BINARY_DIR}/bin/library
)

enable_testing()
set_tests_properties(strings_test_noopt strings_test_opt PROPERTIES
        PASS_REGULAR_EXPRESSION "STRING_PLUGIN_OK"
        FAIL_REGULAR_EXPRESSION "PANIC:|CMake Error")
crexx_label_smoke_tests(strings_test_noopt)

crexx_install_targets(_strings)
