cmake_minimum_required(VERSION 3.24)
project(regex_plugin C)

set(CMAKE_C_STANDARD 90)

# Including RXPA Build System
include(${CMAKE_SOURCE_DIR}/rxpa/RXPluginFunction.cmake)

# Create dynamic plugin module
add_dynamic_plugin_target(_regex regex.c)

# Add regex library linkage
target_link_libraries(_regex PRIVATE regex)

# Build Test Rexx
crexx_add_tool_command(
        COMMAND $<TARGET_FILE:rxc>
        -i \"${CMAKE_BINARY_DIR}/bin\;${CMAKE_CURRENT_BINARY_DIR}\"
        -o regex_test \"${CMAKE_CURRENT_SOURCE_DIR}/regex_test\" &&
        $<TARGET_FILE:rxas> regex_test

        DEPENDS rxas rxc library compiler_exit_bin _regex ${CMAKE_CURRENT_SOURCE_DIR}/regex_test.crexx
        OUTPUT regex_test.rxbin
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)
add_custom_target(regex_test ALL
        DEPENDS regex_test.rxbin
        )

# Enable testing functionality
enable_testing()

# Basic test to run regex_test.rxbin with the regex plugin
add_test(NAME regex_test
        COMMAND ${CREXX_RXVM_EXECUTABLE} regex_test rx_regex ${CMAKE_BINARY_DIR}/bin/library
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        )
