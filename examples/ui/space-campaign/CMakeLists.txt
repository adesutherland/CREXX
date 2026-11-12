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

set(_simulation "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_simulation.rxbin")
add_custom_command(OUTPUT "${_simulation}"
        COMMAND $<TARGET_FILE:rxc> --no-exe-import
                -i "${CMAKE_CURRENT_BINARY_DIR}" -i "${CMAKE_BINARY_DIR}/bin"
                -o space_campaign_simulation "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_simulation.crexx"
        COMMAND $<TARGET_FILE:rxas> -o space_campaign_simulation space_campaign_simulation
        DEPENDS rxc rxas compiler_exit_bin example_ui_space_campaign "${_campaign}"
                "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_simulation.crexx"
        BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_simulation.rxas"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
add_custom_target(example_ui_space_campaign_simulation DEPENDS "${_simulation}")

set(_playtest "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_playtest.rxbin")
add_custom_command(OUTPUT "${_playtest}"
        COMMAND $<TARGET_FILE:rxc> --no-exe-import
                -i "${CMAKE_CURRENT_BINARY_DIR}" -i "${CMAKE_BINARY_DIR}/bin"
                -o space_campaign_playtest "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_playtest.crexx"
        COMMAND $<TARGET_FILE:rxas> -o space_campaign_playtest space_campaign_playtest
        DEPENDS rxc rxas compiler_exit_bin example_ui_space_campaign_simulation "${_simulation}"
                "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_playtest.crexx"
        BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_playtest.rxas"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
add_custom_target(example_ui_space_campaign_playtest DEPENDS "${_playtest}")

set(_frontier "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier.rxbin")
add_custom_command(OUTPUT "${_frontier}"
        COMMAND $<TARGET_FILE:rxc> --no-exe-import
                -i "${CMAKE_BINARY_DIR}/bin" -o space_campaign_frontier
                "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_frontier.crexx"
        COMMAND $<TARGET_FILE:rxas> -o space_campaign_frontier space_campaign_frontier
        DEPENDS rxc rxas compiler_exit_bin
                "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_frontier.crexx"
        BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier.rxas"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
add_custom_target(example_ui_space_campaign_frontier DEPENDS "${_frontier}")

set(_frontier_playtest "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_playtest.rxbin")
add_custom_command(OUTPUT "${_frontier_playtest}"
        COMMAND $<TARGET_FILE:rxc> --no-exe-import
                -i "${CMAKE_CURRENT_BINARY_DIR}" -i "${CMAKE_BINARY_DIR}/bin"
                -o space_campaign_frontier_playtest "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_frontier_playtest.crexx"
        COMMAND $<TARGET_FILE:rxas> -o space_campaign_frontier_playtest space_campaign_frontier_playtest
        DEPENDS rxc rxas compiler_exit_bin example_ui_space_campaign_frontier "${_frontier}"
                "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_frontier_playtest.crexx"
        BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_playtest.rxas"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
add_custom_target(example_ui_space_campaign_frontier_playtest DEPENDS "${_frontier_playtest}")

set(_campaign_ui "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_ui.rxbin")
add_custom_command(OUTPUT "${_campaign_ui}"
        COMMAND $<TARGET_FILE:rxc> --no-exe-import
                -i "${CMAKE_CURRENT_BINARY_DIR}" -i "${CMAKE_BINARY_DIR}/bin"
                -o space_campaign_ui "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_ui.crexx"
        COMMAND $<TARGET_FILE:rxas> -o space_campaign_ui space_campaign_ui
        DEPENDS rxc rxas compiler_exit_bin example_ui_space_campaign_simulation "${_simulation}" ui ui_contract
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
            DEPENDS rxc rxas compiler_exit_bin example_ui_space_campaign_ui "${_campaign_ui}" ui_ansi
                    "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_ansi.crexx"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_ansi.rxas"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
    add_custom_target(example_ui_space_campaign_ansi DEPENDS "${_campaign_ansi}")
endif()

if(BUILD_TESTING)
    add_custom_target(example_ui_space_campaign_tests)
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier "${_frontier}"
            RUNTIME_ARGS ${_frontier} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: three claims frontier campaign"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign "${_campaign}"
            RUNTIME_ARGS ${_campaign} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: space campaign referee, fog and monitor deadline"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_command RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_command.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign "${_campaign}"
            RUNTIME_ARGS ${_campaign} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: mobile squadron command and delayed report chain"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_simulation RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_simulation.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_simulation "${_simulation}" "${_campaign}"
            RUNTIME_ARGS ${_simulation} ${_campaign} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: space campaign simulation"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_session RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_ui.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_ui "${_campaign_ui}" "${_simulation}" "${_campaign}" ui_contract ui
            RUNTIME_ARGS ${_campaign_ui} ${_simulation} ${_campaign}
                    ${CMAKE_BINARY_DIR}/bin/ui_contract
                    ${CMAKE_BINARY_DIR}/bin/ui_catalog
                    ${CMAKE_BINARY_DIR}/bin/ui
                    ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: space campaign session"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    if(UNIX)
        find_package(Python3 COMPONENTS Interpreter REQUIRED)
        add_test(NAME ui_space_campaign_playtest_protocol
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/playtest_llm.py
                        --build ${CMAKE_BINARY_DIR} --smoke)
        set_tests_properties(ui_space_campaign_playtest_protocol PROPERTIES TIMEOUT 30
                LABELS "examples;game;campaign"
                CREXX_PREP_TARGETS "example_ui_space_campaign_playtest;rxvm")
        add_test(NAME ui_space_campaign_player_view
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_player_view.py)
        set_tests_properties(ui_space_campaign_player_view PROPERTIES TIMEOUT 10
                LABELS "examples;game;campaign")
        add_test(NAME ui_space_campaign_frontier_session
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_frontier_session.py)
        set_tests_properties(ui_space_campaign_frontier_session PROPERTIES TIMEOUT 120
                LABELS "examples;game;campaign"
                ENVIRONMENT "SPACE_CAMPAIGN_TEST_BUILD=${CMAKE_BINARY_DIR}"
                CREXX_PREP_TARGETS "example_ui_space_campaign_frontier_playtest;rxvm")
        add_test(NAME ui_space_campaign_frontier_chronicle
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_frontier_chronicle.py)
        set_tests_properties(ui_space_campaign_frontier_chronicle PROPERTIES TIMEOUT 15
                LABELS "examples;game;campaign")
        add_test(NAME ui_space_campaign_history_review
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_historical_review.py)
        set_tests_properties(ui_space_campaign_history_review PROPERTIES TIMEOUT 10
                LABELS "examples;game;campaign")
        add_test(NAME ui_space_campaign_chronicle
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_campaign_chronicle.py)
        set_tests_properties(ui_space_campaign_chronicle PROPERTIES TIMEOUT 10
                LABELS "examples;game;campaign")
        add_test(NAME ui_space_campaign_model_session
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_model_session.py)
        set_tests_properties(ui_space_campaign_model_session PROPERTIES TIMEOUT 20
                LABELS "examples;game;campaign"
                ENVIRONMENT "SPACE_CAMPAIGN_TEST_BUILD=${CMAKE_BINARY_DIR}"
                CREXX_PREP_TARGETS "example_ui_space_campaign_playtest;rxvm")
        add_test(NAME ui_space_campaign_ansi_pty
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_ansi.py
                        --build ${CMAKE_BINARY_DIR} --source ${CMAKE_SOURCE_DIR})
        set_tests_properties(ui_space_campaign_ansi_pty PROPERTIES TIMEOUT 60
                LABELS "examples;ui;ansi;game;campaign"
                CREXX_PREP_TARGETS "example_ui_space_campaign_ansi;rxvm")
    endif()
endif()
