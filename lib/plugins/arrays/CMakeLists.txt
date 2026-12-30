cmake_minimum_required(VERSION 3.24)
project(arrays_plugin C)

set(CMAKE_C_STANDARD 99)

include(${CMAKE_SOURCE_DIR}/cmake/CrexxTestModes.cmake)

# Including RXPA Build System
include(${CMAKE_SOURCE_DIR}/rxpa/RXPluginFunction.cmake)

# Deprecated legacy plugin. Prefer the standard rxfnsb array BIFs, which are
# backed by VM bulk attribute instructions for insert/delete/move operations.
add_dynamic_plugin_target(_arrays arrays.c)
target_link_libraries(_arrays PRIVATE ${CREXX_MATH_LIBRARY})

add_custom_target(arrays_test ALL)
crexx_add_rexx_opt_matrix(
        NAME arrays_test
        SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/arrays_test.crexx
        TARGET_GROUP arrays_test
        IMPORT_PATHS ${CMAKE_BINARY_DIR}/bin ${CMAKE_CURRENT_BINARY_DIR}
        DEPENDS library _arrays
        RUNTIME_ARGS rx_arrays ${CMAKE_BINARY_DIR}/bin/library
        TEST_LABELS deprecated slow plugin_arrays
)
set_tests_properties(arrays_test_opt arrays_test_noopt PROPERTIES
        ENVIRONMENT "CREXX_PROVIDER_PATH=$<TARGET_FILE_DIR:_arrays>")

enable_testing()

crexx_install_targets(_arrays)
