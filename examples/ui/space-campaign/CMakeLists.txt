cmake_minimum_required(VERSION 3.24)
include(${CMAKE_SOURCE_DIR}/cmake/CrexxTestModes.cmake)

set(_campaign "${CMAKE_CURRENT_BINARY_DIR}/space_campaign.rxbin")
add_custom_command(OUTPUT "${_campaign}"
        COMMAND $<TARGET_FILE:rxc> --no-exe-import
                -i "${CMAKE_BINARY_DIR}/bin" -o space_campaign
                "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign.crexx"
        COMMAND $<TARGET_FILE:rxas> -o space_campaign space_campaign
        DEPENDS rxc rxas compiler_exit_bin
                "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign.crexx"
        BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/space_campaign.rxas"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
add_custom_target(example_ui_space_campaign DEPENDS "${_campaign}")

set(_campaign_ui "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_ui.rxbin")
add_custom_command(OUTPUT "${_campaign_ui}"
        COMMAND $<TARGET_FILE:rxc> --no-exe-import
                -i "${CMAKE_CURRENT_BINARY_DIR}" -i "${CMAKE_BINARY_DIR}/bin"
                -o space_campaign_ui "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_ui.crexx"
        COMMAND $<TARGET_FILE:rxas> -o space_campaign_ui space_campaign_ui
        DEPENDS rxc rxas compiler_exit_bin example_ui_space_campaign ui ui_contract
                "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_ui.crexx"
        BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_ui.rxas"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
add_custom_target(example_ui_space_campaign_ui DEPENDS "${_campaign_ui}")

if(UNIX)
    set(_campaign_ansi "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_ansi.rxbin")
    add_custom_command(OUTPUT "${_campaign_ansi}"
            COMMAND $<TARGET_FILE:rxc> --no-exe-import
                    -i "${CMAKE_CURRENT_BINARY_DIR}" -i "${CMAKE_BINARY_DIR}/bin"
                    -o space_campaign_ansi "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_ansi.crexx"
            COMMAND $<TARGET_FILE:rxas> -o space_campaign_ansi space_campaign_ansi
            DEPENDS rxc rxas compiler_exit_bin example_ui_space_campaign_ui ui_ansi
                    "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_ansi.crexx"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_ansi.rxas"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
    add_custom_target(example_ui_space_campaign_ansi DEPENDS "${_campaign_ansi}")
endif()

if(BUILD_TESTING)
    add_custom_target(example_ui_space_campaign_tests)
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign
            RUNTIME_ARGS ${_campaign} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: space campaign referee, fog and monitor deadline"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_session RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_ui.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_ui ui_contract ui
            RUNTIME_ARGS ${_campaign_ui} ${_campaign}
                    ${CMAKE_BINARY_DIR}/bin/ui_contract
                    ${CMAKE_BINARY_DIR}/bin/ui_catalog
                    ${CMAKE_BINARY_DIR}/bin/ui
                    ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: space campaign session"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    if(UNIX)
        find_package(Python3 COMPONENTS Interpreter REQUIRED)
        add_test(NAME ui_space_campaign_ansi_pty
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_ansi.py
                        --build ${CMAKE_BINARY_DIR} --source ${CMAKE_SOURCE_DIR})
        set_tests_properties(ui_space_campaign_ansi_pty PROPERTIES TIMEOUT 60
                LABELS "examples;ui;ansi;game;campaign"
                CREXX_PREP_TARGETS "example_ui_space_campaign_ansi;rxvm")
    endif()
endif()
