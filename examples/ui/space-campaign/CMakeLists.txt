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

function(_campaign_support_module module)
    set(_output "${CMAKE_CURRENT_BINARY_DIR}/${module}.rxbin")
    add_custom_command(OUTPUT "${_output}"
            COMMAND $<TARGET_FILE:rxc> --no-exe-import
                    -i "${CMAKE_CURRENT_BINARY_DIR}" -i "${CMAKE_BINARY_DIR}/bin"
                    -o "${module}" "${CMAKE_CURRENT_SOURCE_DIR}/${module}.crexx"
            COMMAND $<TARGET_FILE:rxas> -o "${module}" "${module}"
            DEPENDS rxc rxas compiler_exit_bin ${ARGN}
                    "${CMAKE_CURRENT_SOURCE_DIR}/${module}.crexx"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/${module}.rxas"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
    add_custom_target(example_ui_${module} DEPENDS "${_output}")
endfunction()

set(_frontier_directives "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_directives.rxbin")
_campaign_support_module(space_campaign_frontier_directives)
set(_frontier "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier.rxbin")
_campaign_support_module(space_campaign_frontier
        example_ui_space_campaign_frontier_directives "${_frontier_directives}")
set(_frontier_journal "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_journal.rxbin")
set(_frontier_store "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_store.rxbin")
set(_frontier_history "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_history.rxbin")
set(_frontier_proposals "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_proposals.rxbin")
set(_frontier_reports "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_reports.rxbin")
set(_frontier_conversation "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_conversation.rxbin")
set(_frontier_coordinator "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_coordinator.rxbin")
set(_frontier_control "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_control.rxbin")
_campaign_support_module(space_campaign_frontier_journal)
_campaign_support_module(space_campaign_frontier_store fs fs_static)
_campaign_support_module(space_campaign_frontier_history)
_campaign_support_module(space_campaign_frontier_proposals)
_campaign_support_module(space_campaign_frontier_conversation)
_campaign_support_module(space_campaign_frontier_reports)
_campaign_support_module(space_campaign_frontier_coordinator
        id id_static
        example_ui_space_campaign_frontier "${_frontier}"
        example_ui_space_campaign_frontier_journal "${_frontier_journal}"
        example_ui_space_campaign_frontier_history "${_frontier_history}"
        example_ui_space_campaign_frontier_proposals "${_frontier_proposals}"
        example_ui_space_campaign_frontier_conversation "${_frontier_conversation}"
        example_ui_space_campaign_frontier_reports "${_frontier_reports}")
_campaign_support_module(space_campaign_frontier_control
        example_ui_space_campaign_frontier_coordinator "${_frontier_coordinator}"
        example_ui_space_campaign_frontier_store "${_frontier_store}")

set(_frontier_ui "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_ui.rxbin")
add_custom_command(OUTPUT "${_frontier_ui}"
        COMMAND $<TARGET_FILE:rxc> --no-exe-import
                -i "${CMAKE_CURRENT_BINARY_DIR}" -i "${CMAKE_BINARY_DIR}/bin"
                -o space_campaign_frontier_ui "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_frontier_ui.crexx"
        COMMAND $<TARGET_FILE:rxas> -o space_campaign_frontier_ui space_campaign_frontier_ui
        DEPENDS rxc rxas compiler_exit_bin example_ui_space_campaign_frontier_control "${_frontier_control}" ui ui_contract
                "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_frontier_ui.crexx"
        BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_ui.rxas"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
add_custom_target(example_ui_space_campaign_frontier_ui DEPENDS "${_frontier_ui}")

set(_frontier_session_imports "${CMAKE_CURRENT_BINARY_DIR}/frontier-session-imports")
set(_frontier_session_modules
        "${_frontier_ui}" "${_frontier_control}" "${_frontier_store}"
        "${_frontier_reports}" "${_frontier_coordinator}" "${_frontier_journal}"
        "${_frontier_history}" "${_frontier_proposals}" "${_frontier_conversation}"
        "${_frontier_directives}" "${_frontier}")
set(_frontier_session_import_stamp "${_frontier_session_imports}/current.stamp")
add_custom_command(OUTPUT "${_frontier_session_import_stamp}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_frontier_session_imports}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_frontier_session_modules} "${_frontier_session_imports}/"
        COMMAND ${CMAKE_COMMAND} -E touch "${_frontier_session_import_stamp}"
        DEPENDS example_ui_space_campaign_frontier_ui ${_frontier_session_modules}
        VERBATIM)
add_custom_target(example_ui_space_campaign_frontier_session_imports DEPENDS "${_frontier_session_import_stamp}")

if(UNIX)
    set(_frontier_effects "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_effects.rxbin")
    add_custom_command(OUTPUT "${_frontier_effects}"
            COMMAND $<TARGET_FILE:rxc> --no-exe-import
                    -i "${CMAKE_CURRENT_BINARY_DIR}" -i "${CMAKE_BINARY_DIR}/bin"
                    -o space_campaign_frontier_effects "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_frontier_effects.crexx"
            COMMAND $<TARGET_FILE:rxas> -o space_campaign_frontier_effects space_campaign_frontier_effects
            DEPENDS rxc rxas compiler_exit_bin ui_ansi rxfnsg
                    "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_frontier_effects.crexx"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_effects.rxas"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
    add_custom_target(example_ui_space_campaign_frontier_effects DEPENDS "${_frontier_effects}")
    set(_frontier_effects_imports "${CMAKE_CURRENT_BINARY_DIR}/frontier-effects-imports")
    set(_frontier_effects_import_stamp "${_frontier_effects_imports}/current.stamp")
    add_custom_command(OUTPUT "${_frontier_effects_import_stamp}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${_frontier_effects_imports}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_frontier_effects}" "${_frontier_effects_imports}/"
            COMMAND ${CMAKE_COMMAND} -E touch "${_frontier_effects_import_stamp}"
            DEPENDS example_ui_space_campaign_frontier_effects "${_frontier_effects}"
            VERBATIM)
    add_custom_target(example_ui_space_campaign_frontier_effects_imports DEPENDS "${_frontier_effects_import_stamp}")

    set(_frontier_ansi "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_ansi.rxbin")
    set(_frontier_ansi_imports "${CMAKE_CURRENT_BINARY_DIR}/frontier-ansi-imports")
    set(_frontier_ansi_modules
            "${_frontier_ui}" "${_frontier_effects}" "${_frontier_control}"
            "${_frontier_store}" "${_frontier_reports}" "${_frontier_coordinator}"
            "${_frontier_journal}" "${_frontier_history}" "${_frontier_proposals}"
            "${_frontier_conversation}" "${_frontier_directives}" "${_frontier}")
    add_custom_command(OUTPUT "${_frontier_ansi}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${_frontier_ansi_imports}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_frontier_ansi_modules} "${_frontier_ansi_imports}/"
            COMMAND $<TARGET_FILE:rxc> --no-exe-import
                    -i "${_frontier_ansi_imports}" -i "${CMAKE_BINARY_DIR}/bin"
                    -o space_campaign_frontier_ansi "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_frontier_ansi.crexx"
            COMMAND $<TARGET_FILE:rxas> -o space_campaign_frontier_ansi space_campaign_frontier_ansi
            DEPENDS rxc rxas compiler_exit_bin example_ui_space_campaign_frontier_ui example_ui_space_campaign_frontier_effects id id_static
                    ${_frontier_ansi_modules} ui_ansi
                    "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_frontier_ansi.crexx"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_ansi.rxas"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
    add_custom_target(example_ui_space_campaign_frontier_ansi DEPENDS "${_frontier_ansi}")

    set(_frontier_game "${CMAKE_CURRENT_BINARY_DIR}/three_claims_game.rxbin")
    set(_frontier_link_inputs
            "${CMAKE_BINARY_DIR}/bin/ui_ansi.rxbin"
            "${CMAKE_BINARY_DIR}/bin/ui_dialogs.rxbin"
            "${CMAKE_BINARY_DIR}/bin/ui_terminal_view.rxbin"
            "${CMAKE_BINARY_DIR}/bin/ui_local_resources.rxbin"
            "${CMAKE_BINARY_DIR}/bin/ui_contract.rxbin"
            "${CMAKE_BINARY_DIR}/bin/ui_catalog.rxbin"
            "${CMAKE_BINARY_DIR}/bin/ui.rxbin"
            "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
            "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
            "${CMAKE_BINARY_DIR}/bin/library.rxbin")
    add_custom_command(OUTPUT "${_frontier_game}"
            COMMAND $<TARGET_FILE:rxlink> -o "${_frontier_game}"
                    "${_frontier_ansi}" "${_frontier_ui}" "${_frontier_effects}"
                    "${_frontier_control}" "${_frontier_store}" "${_frontier_reports}" "${_frontier_coordinator}" "${_frontier_journal}" "${_frontier_history}" "${_frontier_proposals}" "${_frontier_conversation}" "${_frontier_directives}" "${_frontier}"
                    ${_frontier_link_inputs}
            DEPENDS rxlink example_ui_space_campaign_frontier_ansi
                    "${_frontier_ansi}" "${_frontier_ui}" "${_frontier_effects}"
                    "${_frontier_control}" "${_frontier_store}" "${_frontier_reports}" "${_frontier_coordinator}" "${_frontier_journal}" "${_frontier_history}" "${_frontier_proposals}" "${_frontier_conversation}" "${_frontier_directives}" "${_frontier}" ${_frontier_link_inputs}
                    ui_ansi ui_dialogs ui_terminal_view ui_local_resources ui_contract ui_catalog ui rxfnsg classlib library fs fs_static id id_static
            VERBATIM)
    add_custom_target(example_ui_three_claims_game DEPENDS "${_frontier_game}")
endif()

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
    if(UNIX)
        crexx_add_rexx_opt_matrix(
                NAME ui_space_campaign_frontier_effects RUNNER rxvm
                SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_effects.crexx
                TARGET_GROUP example_ui_space_campaign_tests
                IMPORT_PATHS ${_frontier_effects_imports} ${CMAKE_BINARY_DIR}/bin
                RXC_FLAGS --no-exe-import
                DEPENDS example_ui_space_campaign_frontier_effects_imports "${_frontier_effects_import_stamp}"
                        "${_frontier_effects}" ${_frontier_link_inputs} ui_ansi rxfnsg fs fs_static
                RUNTIME_ARGS ${_frontier_effects} ${_frontier_link_inputs}
                TEST_LABELS "examples;ui;game;campaign;concurrency"
                REQUIRED_OUTPUT_REGEX "PASS: bounded model executor slots and correlated local outcomes"
                FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    endif()
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_store RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_store.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_store "${_frontier_store}" fs fs_static
            RUNTIME_ARGS ${_frontier_store} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign;filesystem"
            REQUIRED_OUTPUT_REGEX "PASS: framed journal deltas, recovery and exclusive writer"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_reports RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_reports.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_reports "${_frontier_reports}"
            RUNTIME_ARGS ${_frontier_reports} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: post reports, explicit handling, conditional expectations and alerts"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_report_integration RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_report_integration.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_coordinator "${_frontier_coordinator}" "${_frontier_reports}" "${_frontier_journal}" "${_frontier_history}" "${_frontier_proposals}" "${_frontier_conversation}" "${_frontier_directives}" "${_frontier}"
            RUNTIME_ARGS ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_frontier_directives} ${_frontier} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: explicit report handling, delivered expectations and safe attention pause"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_conversation RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_conversation.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_conversation "${_frontier_conversation}"
            RUNTIME_ARGS ${_frontier_conversation} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: exact chronological staff conversation and news identity"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_desk RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_desk.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_coordinator "${_frontier_coordinator}" "${_frontier_conversation}" "${_frontier_journal}" "${_frontier_history}" "${_frontier_proposals}" "${_frontier_directives}" "${_frontier}"
            RUNTIME_ARGS ${_frontier_reports} ${_frontier_coordinator} ${_frontier_conversation} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_directives} ${_frontier} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: persistent frozen headquarters conversation and news sources"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_directives RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_directives.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_directives "${_frontier_directives}"
            RUNTIME_ARGS ${_frontier_directives} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: typed HQ commands and sealed subordinate directives"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_proposals RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_proposals.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_proposals "${_frontier_proposals}"
            RUNTIME_ARGS ${_frontier_proposals} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: exact headquarters proposal records and lifecycle"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_command RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_command.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_coordinator "${_frontier_coordinator}" "${_frontier_journal}" "${_frontier_history}" "${_frontier_proposals}" "${_frontier_directives}" "${_frontier}"
            RUNTIME_ARGS ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_frontier_directives} ${_frontier} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: exact campaign proposals and disclosed command delegation"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_history RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_history.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_history "${_frontier_history}"
            RUNTIME_ARGS ${_frontier_history} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: role-bound complete campaign history"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_history_integration RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_history_integration.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_coordinator "${_frontier_coordinator}" "${_frontier_journal}" "${_frontier_history}" "${_frontier}"
            RUNTIME_ARGS ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_frontier_directives} ${_frontier} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: three claims captured frozen history integration"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_versions RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_versions.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier "${_frontier}"
            RUNTIME_ARGS ${_frontier} ${_frontier_directives} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: three claims delayed order version precedence"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_transport RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_transport.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier "${_frontier}"
            RUNTIME_ARGS ${_frontier} ${_frontier_directives} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: three claims physical copies custody and confirmation"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_coordinator RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_coordinator.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_coordinator "${_frontier_coordinator}" "${_frontier_journal}" "${_frontier}"
            RUNTIME_ARGS ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_frontier_directives} ${_frontier} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: three claims frozen coordinator and journal"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_boundary RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_boundary.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_coordinator "${_frontier_coordinator}" "${_frontier_journal}" "${_frontier_history}" "${_frontier}"
            RUNTIME_ARGS ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_frontier_directives} ${_frontier} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: hidden destination assignments and frozen history boundaries"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_hq_packets RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_hq_packets.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_coordinator "${_frontier_coordinator}" "${_frontier_proposals}" "${_frontier_journal}" "${_frontier_history}" "${_frontier}"
            RUNTIME_ARGS ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_frontier_directives} ${_frontier} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: exact HQ correspondence proposals and physical delivery"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_packets RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_packets.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_coordinator example_ui_space_campaign_frontier_store "${_frontier_coordinator}" "${_frontier_store}" fs fs_static id id_static
            RUNTIME_ARGS ${_frontier_store} ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_frontier_directives} ${_frontier}
                    ${CMAKE_BINARY_DIR}/bin/classlib ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign;filesystem"
            REQUIRED_OUTPUT_REGEX "PASS: journalled typed vessel packets, two couriers and restart"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier "${_frontier}"
            RUNTIME_ARGS ${_frontier} ${_frontier_directives} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: three claims frontier campaign"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_session RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_ui.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${_frontier_session_imports} ${CMAKE_BINARY_DIR}/bin
            RXC_FLAGS --no-exe-import
            DEPENDS example_ui_space_campaign_frontier_session_imports "${_frontier_session_import_stamp}" "${_frontier_ui}" "${_frontier}" ui ui_contract ui_terminal_view
            RUNTIME_ARGS ${_frontier_ui} ${_frontier_control} ${_frontier_store} ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_frontier_directives} ${_frontier}
                    ${CMAKE_BINARY_DIR}/bin/ui_contract
                    ${CMAKE_BINARY_DIR}/bin/ui_terminal_view
                    ${CMAKE_BINARY_DIR}/bin/ui_catalog
                    ${CMAKE_BINARY_DIR}/bin/ui
                    ${CMAKE_BINARY_DIR}/bin/classlib
                    ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: exact teletype desk, report handling, alert lifecycle and narrow terminal navigation"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_parallel RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_parallel.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${_frontier_session_imports} ${CMAKE_BINARY_DIR}/bin
            RXC_FLAGS --no-exe-import
            DEPENDS example_ui_space_campaign_frontier_session_imports "${_frontier_session_import_stamp}" "${_frontier_ui}" fs fs_static id id_static ui ui_contract
            RUNTIME_ARGS ${_frontier_session_modules}
                    ${CMAKE_BINARY_DIR}/bin/ui_contract ${CMAKE_BINARY_DIR}/bin/ui_catalog
                    ${CMAKE_BINARY_DIR}/bin/ui ${CMAKE_BINARY_DIR}/bin/classlib ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign;filesystem;concurrency"
            REQUIRED_OUTPUT_REGEX "PASS: bounded parallel officers, staff overlap and restart correlation"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_ui_recovery RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_ui_recovery.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${_frontier_session_imports} ${CMAKE_BINARY_DIR}/bin
            RXC_FLAGS --no-exe-import
            DEPENDS example_ui_space_campaign_frontier_session_imports "${_frontier_session_import_stamp}" "${_frontier_ui}" fs fs_static ui ui_contract ui_terminal_view
            RUNTIME_ARGS ${_frontier_ui} ${_frontier_control} ${_frontier_store} ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_frontier_directives} ${_frontier}
                    ${CMAKE_BINARY_DIR}/bin/ui_contract ${CMAKE_BINARY_DIR}/bin/ui_terminal_view
                    ${CMAKE_BINARY_DIR}/bin/ui_catalog ${CMAKE_BINARY_DIR}/bin/ui
                    ${CMAKE_BINARY_DIR}/bin/classlib ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign;filesystem"
            REQUIRED_OUTPUT_REGEX "PASS: durable UI restart, explicit retry and unarmed approval"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_recovery RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_recovery.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_control "${_frontier_control}" fs fs_static id id_static
            RUNTIME_ARGS ${_frontier_control} ${_frontier_store} ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_frontier_directives} ${_frontier}
                    ${CMAKE_BINARY_DIR}/bin/classlib ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign;filesystem"
            REQUIRED_OUTPUT_REGEX "PASS: durable campaign command boundaries and frozen restart recovery"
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
