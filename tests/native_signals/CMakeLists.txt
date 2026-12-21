cmake_minimum_required(VERSION 3.24)
project(sigtesttool C)
set(CMAKE_C_STANDARD 99) # enables inline keyword
include(${CMAKE_SOURCE_DIR}/cmake/CrexxSmokeTests.cmake)

# Set the binary tool binary output directory to /tools
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)
if(WIN32)
    # On Windows, we use sigtest-windows.c
    add_executable(signal_tester sigtest-windows.c)
else()
    # On POSIX systems, we use sigtest-posix.c
    add_executable(signal_tester sigtest-posix.c)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_link_libraries(signal_tester PRIVATE util)
    endif()
endif()

# Build the rxas test
crexx_add_tool_command(
        OUTPUT intr_test.rxbin
        COMMAND $<TARGET_FILE:rxas> -o intr_test ${CMAKE_CURRENT_SOURCE_DIR}/intr_test
        DEPENDS intr_test.rxas rxas
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "cREXX RXAS intr_test - Native Signal Test Harness ..."
)

# Create a custom target that depends on the custom command's output
add_custom_target(intr_test ALL DEPENDS intr_test.rxbin rxvm signal_tester)

function(crexx_add_native_signal_test SIGNAL_NAME SIGNAL_DESC EXPECTED_EXIT)
    add_test(
            NAME ${SIGNAL_NAME}
            COMMAND signal_tester ${SIGNAL_NAME} "${SIGNAL_DESC} Signal received" ${EXPECTED_EXIT}
                    ${CREXX_RXVM_EXECUTABLE} intr_test
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    )
endfunction()

crexx_add_native_signal_test(QUIT QUIT 1)
crexx_add_native_signal_test(TERM TERM 2)

# On Windows the harness uses GenerateConsoleCtrlEvent() to emulate native interrupts.
# CTRL_C_EVENT cannot be targeted to a specific process group, so in CI it can hit the
# harness/runner console rather than just the child under test. Keep TERM/QUIT coverage
# on Windows and only run the INT test on POSIX where the delivery semantics are reliable.
if(WIN32)
    message(STATUS "Skipping INT_SIGNAL native signal test on Windows")
else()
    crexx_add_native_signal_test(INT POSIX_INT 3)
endif()

set(_native_signal_tests QUIT TERM)
if(NOT WIN32)
    list(APPEND _native_signal_tests INT)
endif()

add_executable(signal_fixture signal_fixture.c)
add_test(NAME native_signal_protocol
        COMMAND "${CMAKE_COMMAND}" "-DTESTER=$<TARGET_FILE:signal_tester>"
                "-DFIXTURE=$<TARGET_FILE:signal_fixture>"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/test_signal_protocol.cmake")
set_tests_properties(${_native_signal_tests} native_signal_protocol PROPERTIES
        LABELS "native_signal"
        RUN_SERIAL TRUE
)

crexx_label_smoke_tests(QUIT INT PREP_TARGETS intr_test)

# Native owners must be known before their executables exist.
crexx_register_test_prep_targets(TESTS QUIT TERM INT TARGETS intr_test signal_tester)
crexx_register_test_prep_targets(TESTS native_signal_protocol TARGETS signal_tester signal_fixture)

crexx_finalize_directory_qa_tiers()
