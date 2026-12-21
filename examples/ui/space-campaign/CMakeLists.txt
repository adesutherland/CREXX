cmake_minimum_required(VERSION 3.24)
include(${CMAKE_SOURCE_DIR}/cmake/CrexxTestModes.cmake)

option(CREXX_ENABLE_SPACE_CAMPAIGN_TESTS
       "Register work-in-progress Space Campaign example tests" OFF)

set(_campaign "${CMAKE_CURRENT_BINARY_DIR}/space_campaign.rxbin")
crexx_add_tool_command(OUTPUT "${_campaign}"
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
crexx_add_tool_command(OUTPUT "${_simulation}"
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
crexx_add_tool_command(OUTPUT "${_playtest}"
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
    set(_import_root "${CMAKE_BINARY_DIR}/bin")
    set(_import_deps)
    set(_import_variable "_campaign_imports_${module}")
    if(DEFINED ${_import_variable})
        set(_import_root "${${_import_variable}}")
    else()
        set(_metadata_inputs)
        foreach(_dependency IN LISTS ARGN)
            if(_dependency MATCHES "[.]rxbin$")
                list(APPEND _metadata_inputs "${_dependency}")
            endif()
        endforeach()
        list(REMOVE_DUPLICATES _metadata_inputs)
        if(_metadata_inputs)
            set(_import_root "${CMAKE_CURRENT_BINARY_DIR}/${module}-imports")
            set(_import_target "example_ui_${module}_imports")
            crexx_add_import_root(${_import_target}
                    DIRECTORY "${_import_root}"
                    FILES ${_metadata_inputs} DEPENDS ${ARGN}
                    OUTPUT_VARIABLE _import_files)
            list(APPEND _import_deps ${_import_target} ${_import_files})
        endif()
    endif()
    set(_output "${CMAKE_CURRENT_BINARY_DIR}/${module}.rxbin")
    crexx_add_tool_command(OUTPUT "${_output}"
            COMMAND $<TARGET_FILE:rxc> --no-exe-import
                    -i "${_import_root}" -i "${CMAKE_BINARY_DIR}/bin"
                    -o "${module}" "${CMAKE_CURRENT_SOURCE_DIR}/${module}.crexx"
            COMMAND $<TARGET_FILE:rxas> -o "${module}" "${module}"
            DEPENDS rxc rxas compiler_exit_bin ${ARGN} ${_import_deps}
                    "${CMAKE_CURRENT_SOURCE_DIR}/${module}.crexx"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/${module}.rxas"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
    add_custom_target(example_ui_${module} DEPENDS "${_output}")
endfunction()

set(_campaign_scenario_contract "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_scenario_contract.rxbin")
_campaign_support_module(space_campaign_scenario_contract library)
set(_campaign_scenario "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_scenario.rxbin")
_campaign_support_module(space_campaign_scenario
        example_ui_space_campaign_scenario_contract "${_campaign_scenario_contract}"
        rexxscript1 rxfnsl rxfnsc rxfnsg classlib)

set(_frontier_model "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_model.rxbin")
_campaign_support_module(space_campaign_frontier_model rxfnsg)
set(_frontier_wire "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_wire.rxbin")
_campaign_support_module(space_campaign_frontier_wire library)
set(_frontier_client "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_client.rxbin")
_campaign_support_module(space_campaign_frontier_client
        example_ui_space_campaign_frontier_wire "${_frontier_wire}" id id_static)
set(_frontier_staff_client "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_staff_client.rxbin")
_campaign_support_module(space_campaign_frontier_staff_client
        example_ui_space_campaign_frontier_client "${_frontier_client}"
        example_ui_space_campaign_frontier_model "${_frontier_model}")

set(_frontier_directives "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_directives.rxbin")
_campaign_support_module(space_campaign_frontier_directives
        example_ui_space_campaign_scenario_contract "${_campaign_scenario_contract}")
set(_frontier "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier.rxbin")
_campaign_support_module(space_campaign_frontier
        example_ui_space_campaign_scenario_contract "${_campaign_scenario_contract}"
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
        example_ui_space_campaign_frontier_directives "${_frontier_directives}"
        example_ui_space_campaign_scenario_contract "${_campaign_scenario_contract}"
        id id_static
        example_ui_space_campaign_frontier "${_frontier}"
        example_ui_space_campaign_frontier_journal "${_frontier_journal}"
        example_ui_space_campaign_frontier_history "${_frontier_history}"
        example_ui_space_campaign_frontier_proposals "${_frontier_proposals}"
        example_ui_space_campaign_frontier_conversation "${_frontier_conversation}"
        example_ui_space_campaign_frontier_reports "${_frontier_reports}")
# Never import coordinator metadata from linked old games in the broad output
# directory. Its constructor and private layout must come from current modules.
set(_frontier_control_import_dir "${CMAKE_CURRENT_BINARY_DIR}/frontier-control-imports")
set(_frontier_control_import_modules
        "${_frontier_coordinator}" "${_frontier_store}" "${_frontier}"
        "${_frontier_directives}" "${_campaign_scenario_contract}"
        "${_frontier_journal}" "${_frontier_history}" "${_frontier_proposals}"
        "${_frontier_conversation}" "${_frontier_reports}")
crexx_add_import_root(example_ui_frontier_control_imports
        DIRECTORY "${_frontier_control_import_dir}"
        FILES ${_frontier_control_import_modules}
        DEPENDS example_ui_space_campaign_frontier_coordinator example_ui_space_campaign_frontier_store
        OUTPUT_VARIABLE _frontier_control_import_files)
set(_campaign_imports_space_campaign_frontier_control "${_frontier_control_import_dir}")
_campaign_support_module(space_campaign_frontier_control
        example_ui_frontier_control_imports ${_frontier_control_import_files}
        example_ui_space_campaign_frontier_coordinator "${_frontier_coordinator}"
        example_ui_space_campaign_frontier_store "${_frontier_store}")

set(_frontier_ui "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_ui.rxbin")
crexx_add_tool_command(OUTPUT "${_frontier_ui}"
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
        "${_frontier_directives}" "${_frontier}" "${_campaign_scenario_contract}")
set(_frontier_session_import_stamp "${_frontier_session_imports}/current.stamp")
add_custom_command(OUTPUT "${_frontier_session_import_stamp}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_frontier_session_imports}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_frontier_session_modules} "${_frontier_session_imports}/"
        COMMAND ${CMAKE_COMMAND} -E touch "${_frontier_session_import_stamp}"
        DEPENDS example_ui_space_campaign_frontier_ui ${_frontier_session_modules}
        VERBATIM)
add_custom_target(example_ui_space_campaign_frontier_session_imports DEPENDS "${_frontier_session_import_stamp}")

set(_frontier_client_ui "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_client_ui.rxbin")
_campaign_support_module(space_campaign_frontier_client_ui
        example_ui_space_campaign_frontier_client "${_frontier_client}"
        example_ui_space_campaign_frontier_staff_client "${_frontier_staff_client}" ui ui_contract)

if(UNIX)
    set(_frontier_effects "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_effects.rxbin")
    set(_frontier_effect_model_import_dir "${CMAKE_CURRENT_BINARY_DIR}/frontier-effect-model-imports")
    crexx_add_import_root(example_ui_frontier_effect_model_imports
            DIRECTORY "${_frontier_effect_model_import_dir}"
            FILES "${_frontier_model}" "${_frontier_client}" "${_frontier_staff_client}" "${_frontier_wire}"
            DEPENDS example_ui_space_campaign_frontier_model example_ui_space_campaign_frontier_client example_ui_space_campaign_frontier_staff_client
            OUTPUT_VARIABLE _frontier_effect_model_import_files)
    crexx_add_tool_command(OUTPUT "${_frontier_effects}"
            COMMAND $<TARGET_FILE:rxc> --no-exe-import
                    -i "${_frontier_effect_model_import_dir}" -i "${CMAKE_BINARY_DIR}/bin"
                    -o space_campaign_frontier_effects "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_frontier_effects.crexx"
            COMMAND $<TARGET_FILE:rxas> -o space_campaign_frontier_effects space_campaign_frontier_effects
            DEPENDS rxc rxas compiler_exit_bin example_ui_frontier_effect_model_imports ${_frontier_effect_model_import_files} ui_ansi rxfnsg example_ui_space_campaign_frontier_model "${_frontier_model}" "${_frontier_client}" "${_frontier_staff_client}"
                    "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_frontier_effects.crexx"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_effects.rxas"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
    add_custom_target(example_ui_space_campaign_frontier_effects DEPENDS "${_frontier_effects}")
    set(_frontier_effects_imports "${CMAKE_CURRENT_BINARY_DIR}/frontier-effects-imports")
    set(_frontier_effects_import_stamp "${_frontier_effects_imports}/current.stamp")
    add_custom_command(OUTPUT "${_frontier_effects_import_stamp}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${_frontier_effects_imports}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_frontier_effects}" "${_frontier_model}" "${_frontier_client}" "${_frontier_staff_client}" "${_frontier_wire}" "${_frontier_effects_imports}/"
            COMMAND ${CMAKE_COMMAND} -E touch "${_frontier_effects_import_stamp}"
            DEPENDS example_ui_space_campaign_frontier_effects "${_frontier_effects}" "${_frontier_model}" "${_frontier_client}" "${_frontier_staff_client}" "${_frontier_wire}"
            VERBATIM)
    add_custom_target(example_ui_space_campaign_frontier_effects_imports DEPENDS "${_frontier_effects_import_stamp}")

    set(_frontier_ansi "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_client_ansi.rxbin")
    set(_frontier_ansi_imports "${CMAKE_CURRENT_BINARY_DIR}/frontier-ansi-imports")
    set(_frontier_ansi_modules
            "${_frontier_model}" "${_frontier_client}" "${_frontier_staff_client}"
            "${_frontier_client_ui}" "${_frontier_effects}")
    crexx_add_tool_command(OUTPUT "${_frontier_ansi}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${_frontier_ansi_imports}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_frontier_ansi_modules} "${_frontier_wire}" "${_frontier_ansi_imports}/"
            COMMAND $<TARGET_FILE:rxc> --no-exe-import
                    -i "${_frontier_ansi_imports}" -i "${CMAKE_BINARY_DIR}/bin"
                    -o space_campaign_frontier_client_ansi "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_frontier_client_ansi.crexx"
            COMMAND $<TARGET_FILE:rxas> -o space_campaign_frontier_client_ansi space_campaign_frontier_client_ansi
            DEPENDS rxc rxas compiler_exit_bin example_ui_space_campaign_frontier_client_ui example_ui_space_campaign_frontier_effects id id_static
                    ${_frontier_ansi_modules} "${_frontier_wire}" ui_ansi
                    "${CMAKE_CURRENT_SOURCE_DIR}/space_campaign_frontier_client_ansi.crexx"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_client_ansi.rxas"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
    add_custom_target(example_ui_space_campaign_frontier_ansi DEPENDS "${_frontier_ansi}")

    set(_frontier_game "${CMAKE_CURRENT_BINARY_DIR}/three_claims_game.rxbin")
    set(_frontier_link_inputs
            "${_frontier_wire}"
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
    crexx_add_tool_command(OUTPUT "${_frontier_game}"
            COMMAND $<TARGET_FILE:rxlink> -o "${_frontier_game}"
                    "${_frontier_ansi}" ${_frontier_ansi_modules} ${_frontier_link_inputs}
            DEPENDS rxlink example_ui_space_campaign_frontier_ansi
                    "${_frontier_ansi}" ${_frontier_ansi_modules} ${_frontier_link_inputs}
                    ui_ansi ui_dialogs ui_terminal_view ui_local_resources ui_contract ui_catalog ui rxfnsg classlib library id id_static
            VERBATIM)
    add_custom_target(example_ui_three_claims_game DEPENDS "${_frontier_game}")
endif()

set(_frontier_playtest "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_playtest.rxbin")
crexx_add_tool_command(OUTPUT "${_frontier_playtest}"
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
crexx_add_tool_command(OUTPUT "${_campaign_ui}"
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
    crexx_add_tool_command(OUTPUT "${_campaign_ansi}"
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

if(BUILD_TESTING AND CREXX_ENABLE_SPACE_CAMPAIGN_TESTS)
    add_custom_target(example_ui_space_campaign_tests)
    if(UNIX)
        crexx_add_rexx_opt_matrix(
                NAME ui_space_campaign_frontier_client_ui RUNNER rxvm
                SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_client_ui.crexx
                TARGET_GROUP example_ui_space_campaign_tests
                IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
                RXC_FLAGS --no-exe-import
                DEPENDS example_ui_space_campaign_frontier_client_ui "${_frontier_client_ui}" "${_frontier_client}" "${_frontier_staff_client}" ui ui_contract
                RUNTIME_ARGS ${_frontier_client_ui} ${_frontier_client} ${_frontier_staff_client} ${_frontier_link_inputs}
                TEST_LABELS "examples;ui;game;campaign;concurrency"
                REQUIRED_OUTPUT_REGEX "PASS: side UI schedules network and staff work without blocking the editor"
                FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
        crexx_add_rexx_opt_matrix(
                NAME ui_space_campaign_frontier_effects RUNNER rxvm
                SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_effects.crexx
                TARGET_GROUP example_ui_space_campaign_tests
                IMPORT_PATHS ${_frontier_effects_imports} ${CMAKE_BINARY_DIR}/bin
                RXC_FLAGS --no-exe-import
                DEPENDS example_ui_space_campaign_frontier_effects_imports "${_frontier_effects_import_stamp}"
                        "${_frontier_effects}" ${_frontier_link_inputs} ui_ansi rxfnsg fs fs_static
                RUNTIME_ARGS ${_frontier_effects} ${_frontier_model} ${_frontier_client} ${_frontier_staff_client} ${_frontier_link_inputs}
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
            RUNTIME_ARGS ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_campaign_scenario_contract} ${_frontier_directives} ${_frontier} ${CMAKE_BINARY_DIR}/bin/library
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
            RUNTIME_ARGS ${_frontier_reports} ${_frontier_coordinator} ${_frontier_conversation} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_campaign_scenario_contract} ${_frontier_directives} ${_frontier} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: persistent frozen headquarters conversation and news sources"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_directives RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_directives.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_directives "${_frontier_directives}"
            RUNTIME_ARGS ${_campaign_scenario_contract} ${_frontier_directives} ${CMAKE_BINARY_DIR}/bin/library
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
            RUNTIME_ARGS ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_campaign_scenario_contract} ${_frontier_directives} ${_frontier} ${CMAKE_BINARY_DIR}/bin/library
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
            RUNTIME_ARGS ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_campaign_scenario_contract} ${_frontier_directives} ${_frontier} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: three claims captured frozen history integration"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_versions RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_versions.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier "${_frontier}"
            RUNTIME_ARGS ${_frontier} ${_campaign_scenario_contract} ${_frontier_directives} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: three claims delayed order version precedence"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_transport RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_transport.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier "${_frontier}"
            RUNTIME_ARGS ${_frontier} ${_campaign_scenario_contract} ${_frontier_directives} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: three claims physical copies custody and confirmation"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_coordinator RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_coordinator.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_coordinator "${_frontier_coordinator}" "${_frontier_journal}" "${_frontier}"
            RUNTIME_ARGS ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_campaign_scenario_contract} ${_frontier_directives} ${_frontier} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: three claims frozen coordinator and journal"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_order_handling RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_order_handling.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_coordinator "${_frontier_coordinator}"
            RUNTIME_ARGS ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_campaign_scenario_contract} ${_frontier_directives} ${_frontier} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: local tactical correction and delayed nonfreezing order handling"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_boundary RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_boundary.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_coordinator "${_frontier_coordinator}" "${_frontier_journal}" "${_frontier_history}" "${_frontier}"
            RUNTIME_ARGS ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_campaign_scenario_contract} ${_frontier_directives} ${_frontier} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: hidden destination assignments and frozen history boundaries"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_hq_packets RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_hq_packets.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_coordinator "${_frontier_coordinator}" "${_frontier_proposals}" "${_frontier_journal}" "${_frontier_history}" "${_frontier}"
            RUNTIME_ARGS ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_campaign_scenario_contract} ${_frontier_directives} ${_frontier} ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign"
            REQUIRED_OUTPUT_REGEX "PASS: exact HQ correspondence proposals and physical delivery"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_packets RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_packets.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            DEPENDS example_ui_space_campaign_frontier_coordinator example_ui_space_campaign_frontier_store "${_frontier_coordinator}" "${_frontier_store}" fs fs_static id id_static
            RUNTIME_ARGS ${_frontier_store} ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_campaign_scenario_contract} ${_frontier_directives} ${_frontier}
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
            RUNTIME_ARGS ${_frontier} ${_campaign_scenario_contract} ${_frontier_directives} ${CMAKE_BINARY_DIR}/bin/library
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
            RUNTIME_ARGS ${_frontier_ui} ${_frontier_control} ${_frontier_store} ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_campaign_scenario_contract} ${_frontier_directives} ${_frontier}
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
            RUNTIME_ARGS ${_frontier_ui} ${_frontier_control} ${_frontier_store} ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_campaign_scenario_contract} ${_frontier_directives} ${_frontier}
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
            RUNTIME_ARGS ${_frontier_control} ${_frontier_store} ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history} ${_frontier_proposals} ${_frontier_conversation} ${_campaign_scenario_contract} ${_frontier_directives} ${_frontier}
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
        if(CREXX_NATIVE_QA)
        crexx_developer_test_runtime()
    else()
        find_package(Python3 COMPONENTS Interpreter REQUIRED)
    endif()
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

# Independent trusted server; the client transport target has no referee imports.
set(_frontier_service "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_service.rxbin")
_campaign_support_module(space_campaign_frontier_service
        example_ui_space_campaign_frontier_wire "${_frontier_wire}"
        example_ui_space_campaign_frontier_control "${_frontier_control}"
        example_ui_space_campaign_frontier_model "${_frontier_model}")
set(_frontier_socket "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_socket.rxbin")
_campaign_support_module(space_campaign_frontier_socket library)
set(_frontier_server "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_server.rxbin")
_campaign_support_module(space_campaign_frontier_server
        example_ui_space_campaign_scenario "${_campaign_scenario}"
        example_ui_space_campaign_frontier_socket "${_frontier_socket}"
        rexxscript1 rxfnsl rxfnsc rxfnsg classlib
        example_ui_space_campaign_frontier_service "${_frontier_service}"
        example_ui_space_campaign_frontier_model "${_frontier_model}")
set(_three_claims_server "${CMAKE_CURRENT_BINARY_DIR}/three_claims_server.rxbin")
set(_frontier_server_modules
        "${_frontier_server}" "${_frontier_service}" "${_frontier_model}" "${_frontier_socket}" "${_frontier_wire}"
        "${_frontier_control}" "${_frontier_store}" "${_frontier_coordinator}"
        "${_frontier_journal}" "${_frontier_history}" "${_frontier_proposals}"
        "${_frontier_conversation}" "${_frontier_reports}" "${_frontier_directives}" "${_frontier}"
        "${_campaign_scenario}" "${_campaign_scenario_contract}")
crexx_add_tool_command(OUTPUT "${_three_claims_server}"
        COMMAND $<TARGET_FILE:rxlink> -o "${_three_claims_server}"
                ${_frontier_server_modules}
                "${CMAKE_BINARY_DIR}/bin/rexxscript1.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxfnsc.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
                "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
                "${CMAKE_BINARY_DIR}/bin/library.rxbin"
        DEPENDS rxlink example_ui_space_campaign_frontier_server ${_frontier_server_modules}
                "${CMAKE_BINARY_DIR}/bin/rexxscript1.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxfnsc.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
                "${CMAKE_BINARY_DIR}/bin/classlib.rxbin" "${CMAKE_BINARY_DIR}/bin/library.rxbin"
                rexxscript1 rxfnsl rxfnsc rxfnsg classlib library fs fs_static cstream cstream_static id id_static
        VERBATIM)
add_custom_target(example_ui_three_claims_server DEPENDS "${_three_claims_server}")

# Offline trusted witness export reads a closed save under its writer lock.
# It is deliberately absent from the side client and live server protocol.
set(_frontier_export "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_export.rxbin")
_campaign_support_module(space_campaign_frontier_export
        example_ui_space_campaign_frontier_store "${_frontier_store}"
        example_ui_space_campaign_frontier_coordinator "${_frontier_coordinator}"
        fs fs_static)
set(_three_claims_export "${CMAKE_CURRENT_BINARY_DIR}/three_claims_export.rxbin")
crexx_add_tool_command(OUTPUT "${_three_claims_export}"
        COMMAND $<TARGET_FILE:rxlink> -o "${_three_claims_export}"
                "${_frontier_export}" "${_frontier_control}" "${_frontier_store}"
                "${_frontier_coordinator}" "${_frontier_journal}" "${_frontier_history}"
                "${_frontier_proposals}" "${_frontier_conversation}" "${_frontier_reports}"
                "${_frontier_directives}" "${_frontier}" "${_campaign_scenario_contract}"
                "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
                "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
                "${CMAKE_BINARY_DIR}/bin/library.rxbin"
        DEPENDS rxlink example_ui_space_campaign_frontier_export
                "${_frontier_export}" "${_frontier_control}" "${_frontier_store}"
                "${_frontier_coordinator}" "${_frontier_journal}" "${_frontier_history}"
                "${_frontier_proposals}" "${_frontier_conversation}" "${_frontier_reports}"
                "${_frontier_directives}" "${_frontier}" "${_campaign_scenario_contract}"
                rxfnsg classlib library fs fs_static
        VERBATIM)
add_custom_target(example_ui_three_claims_export DEPENDS "${_three_claims_export}")

if(BUILD_TESTING AND CREXX_ENABLE_SPACE_CAMPAIGN_TESTS)
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_frontier_service RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_service.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR}/bin
            RXC_FLAGS --no-exe-import
            DEPENDS example_ui_space_campaign_frontier_service "${_frontier_service}" fs fs_static id id_static
            RUNTIME_ARGS ${_frontier_service} ${_frontier_model} ${_frontier_control} ${_frontier_store} ${_frontier_wire}
                    ${_frontier_reports} ${_frontier_coordinator} ${_frontier_journal} ${_frontier_history}
                    ${_frontier_proposals} ${_frontier_conversation} ${_campaign_scenario_contract} ${_frontier_directives} ${_frontier}
                    ${CMAKE_BINARY_DIR}/bin/rxfnsg ${CMAKE_BINARY_DIR}/bin/classlib ${CMAKE_BINARY_DIR}/bin/library
            TEST_LABELS "examples;ui;game;campaign;filesystem;concurrency"
            REQUIRED_OUTPUT_REGEX "PASS: side-bound service, durable receipts, private chat and reconnect"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
endif()

if(BUILD_TESTING AND CREXX_ENABLE_SPACE_CAMPAIGN_TESTS)
    set(_frontier_socket_witness "${CMAKE_CURRENT_BINARY_DIR}/test_space_campaign_frontier_socket.rxbin")
    _campaign_support_module(test_space_campaign_frontier_socket
            example_ui_space_campaign_frontier_client "${_frontier_client}")

    set(_frontier_accept_name ui_space_campaign_frontier_accept_noopt)
    set(_frontier_accept_artifact "${CMAKE_CURRENT_BINARY_DIR}/${_frontier_accept_name}.rxbin")
    set(_frontier_accept_runtime "${_frontier_socket}" "${CMAKE_BINARY_DIR}/bin/library.rxbin")
    set(_frontier_accept_import_dir "${CMAKE_CURRENT_BINARY_DIR}/frontier-accept-imports")
    crexx_add_import_root(example_ui_frontier_accept_imports
            DIRECTORY "${_frontier_accept_import_dir}" FILES ${_frontier_accept_runtime}
            DEPENDS example_ui_space_campaign_frontier_socket library
            OUTPUT_VARIABLE _frontier_accept_import_files)
    crexx_add_fixture_command(
            OUTPUT "${_frontier_accept_artifact}"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/${_frontier_accept_name}.rxas"
            COMMAND $<TARGET_FILE:rxc> -n --no-exe-import
                    -i "${_frontier_accept_import_dir}" -i "${CMAKE_BINARY_DIR}/bin"
                    -o "${_frontier_accept_name}" "${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_accept.crexx"
            COMMAND $<TARGET_FILE:rxas> -n -o "${_frontier_accept_name}" "${_frontier_accept_name}"
            DEPENDS rxc rxas compiler_exit_bin _platform _platform_static example_ui_frontier_accept_imports
                    ${_frontier_accept_import_files} ${_frontier_accept_runtime}
                    "${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_accept.crexx"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
    add_custom_target(${_frontier_accept_name}_artifact DEPENDS "${_frontier_accept_artifact}")
    add_dependencies(example_ui_space_campaign_tests ${_frontier_accept_name}_artifact rxvm)
    _crexx_register_linked_opt_artifact(${_frontier_accept_name}_artifact)
    _crexx_register_runtime_test(
            NAME ${_frontier_accept_name} RUNNER rxvm PROGRAM ${_frontier_accept_name}
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            RUNTIME_ARGS ${_frontier_accept_runtime}
            PREP_TARGETS ${_frontier_accept_name}_artifact rxvm
            TEST_LABELS "examples;ui;game;campaign;socket"
            REQUIRED_OUTPUT_REGEX "PASS: game accept rejects idle status and preserves real peers and listener"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    set_tests_properties(${_frontier_accept_name} PROPERTIES TIMEOUT 30)
endif()


set(_frontier_opponent "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_opponent.rxbin")
_campaign_support_module(space_campaign_frontier_opponent
        example_ui_space_campaign_frontier_client "${_frontier_client}"
        example_ui_space_campaign_frontier_staff_client "${_frontier_staff_client}"
        example_ui_space_campaign_frontier_model "${_frontier_model}" rxfnsg _platform _platform_static)
set(_three_claims_opponent "${CMAKE_CURRENT_BINARY_DIR}/three_claims_opponent.rxbin")
crexx_add_tool_command(OUTPUT "${_three_claims_opponent}"
        COMMAND $<TARGET_FILE:rxlink> -o "${_three_claims_opponent}"
                "${_frontier_opponent}" "${_frontier_client}" "${_frontier_staff_client}" "${_frontier_model}" "${_frontier_wire}"
                "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin" "${CMAKE_BINARY_DIR}/bin/classlib.rxbin" "${CMAKE_BINARY_DIR}/bin/library.rxbin"
        DEPENDS rxlink example_ui_space_campaign_frontier_opponent
                "${_frontier_opponent}" "${_frontier_client}" "${_frontier_staff_client}" "${_frontier_model}" "${_frontier_wire}"
                rxfnsg classlib library id id_static _platform _platform_static
        VERBATIM)
add_custom_target(example_ui_three_claims_opponent DEPENDS "${_three_claims_opponent}")

set(_frontier_test_player "${CMAKE_CURRENT_BINARY_DIR}/space_campaign_frontier_test_player.rxbin")
_campaign_support_module(space_campaign_frontier_test_player
        example_ui_space_campaign_frontier_client "${_frontier_client}"
        example_ui_space_campaign_frontier_staff_client "${_frontier_staff_client}"
        example_ui_space_campaign_frontier_model "${_frontier_model}" rxfnsg _platform _platform_static)
set(_three_claims_test_player "${CMAKE_CURRENT_BINARY_DIR}/three_claims_test_player.rxbin")
crexx_add_tool_command(OUTPUT "${_three_claims_test_player}"
        COMMAND $<TARGET_FILE:rxlink> -o "${_three_claims_test_player}"
                "${_frontier_test_player}" "${_frontier_client}" "${_frontier_staff_client}" "${_frontier_model}" "${_frontier_wire}"
                "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin" "${CMAKE_BINARY_DIR}/bin/classlib.rxbin" "${CMAKE_BINARY_DIR}/bin/library.rxbin"
        DEPENDS rxlink example_ui_space_campaign_frontier_test_player
                "${_frontier_test_player}" "${_frontier_client}" "${_frontier_staff_client}" "${_frontier_model}" "${_frontier_wire}"
                rxfnsg classlib library id id_static _platform _platform_static
        VERBATIM)
add_custom_target(example_ui_three_claims_test_player DEPENDS "${_three_claims_test_player}")

if(BUILD_TESTING AND CREXX_ENABLE_SPACE_CAMPAIGN_TESTS)
    # One ordinary producer cell checks the live runner's pure clock boundary.
    set(_player_closed_name ui_space_campaign_frontier_test_player_closed_noopt)
    set(_player_closed_artifact "${CMAKE_CURRENT_BINARY_DIR}/${_player_closed_name}.rxbin")
    set(_player_closed_runtime "${_frontier_test_player}" "${_frontier_client}"
            "${_frontier_staff_client}" "${_frontier_model}" "${_frontier_wire}"
            "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin" "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
            "${CMAKE_BINARY_DIR}/bin/library.rxbin")
    set(_player_closed_import_dir "${CMAKE_CURRENT_BINARY_DIR}/test-player-closed-imports")
    crexx_add_import_root(example_ui_test_player_closed_imports
            DIRECTORY "${_player_closed_import_dir}" FILES ${_player_closed_runtime}
            DEPENDS example_ui_space_campaign_frontier_test_player
            OUTPUT_VARIABLE _player_closed_import_files)
    crexx_add_fixture_command(
            OUTPUT "${_player_closed_artifact}"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/${_player_closed_name}.rxas"
            COMMAND $<TARGET_FILE:rxc> -n --no-exe-import
                    -i "${_player_closed_import_dir}" -i "${CMAKE_BINARY_DIR}/bin"
                    -o "${_player_closed_name}" "${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_test_player_closed.crexx"
            COMMAND $<TARGET_FILE:rxas> -n -o "${_player_closed_name}" "${_player_closed_name}"
            DEPENDS rxc rxas compiler_exit_bin example_ui_test_player_closed_imports
                    ${_player_closed_import_files} ${_player_closed_runtime}
                    "${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_test_player_closed.crexx"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
    add_custom_target(${_player_closed_name}_artifact DEPENDS "${_player_closed_artifact}")
    add_dependencies(example_ui_space_campaign_tests ${_player_closed_name}_artifact rxvm)
    _crexx_register_linked_opt_artifact(${_player_closed_name}_artifact)
    _crexx_register_runtime_test(
            NAME ${_player_closed_name} RUNNER rxvm PROGRAM ${_player_closed_name}
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            RUNTIME_ARGS ${_player_closed_runtime}
            PREP_TARGETS ${_player_closed_name}_artifact rxvm
            TEST_LABELS "examples;ui;game;campaign;client"
            REQUIRED_OUTPUT_REGEX "PASS: maintained player counts only closed unqueued turns"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")

    set(_staff_evidence_name ui_space_campaign_frontier_staff_evidence_noopt)
    set(_staff_evidence_artifact "${CMAKE_CURRENT_BINARY_DIR}/${_staff_evidence_name}.rxbin")
    crexx_add_fixture_command(
            OUTPUT "${_staff_evidence_artifact}"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/${_staff_evidence_name}.rxas"
            COMMAND $<TARGET_FILE:rxc> -n --no-exe-import
                    -i "${_player_closed_import_dir}" -i "${CMAKE_BINARY_DIR}/bin"
                    -o "${_staff_evidence_name}" "${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_staff_evidence.crexx"
            COMMAND $<TARGET_FILE:rxas> -n -o "${_staff_evidence_name}" "${_staff_evidence_name}"
            DEPENDS rxc rxas compiler_exit_bin example_ui_test_player_closed_imports
                    ${_player_closed_import_files} ${_player_closed_runtime}
                    "${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_staff_evidence.crexx"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
    add_custom_target(${_staff_evidence_name}_artifact DEPENDS "${_staff_evidence_artifact}")
    add_dependencies(example_ui_space_campaign_tests ${_staff_evidence_name}_artifact rxvm)
    _crexx_register_linked_opt_artifact(${_staff_evidence_name}_artifact)
    _crexx_register_runtime_test(
            NAME ${_staff_evidence_name} RUNNER rxvm PROGRAM ${_staff_evidence_name}
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            RUNTIME_ARGS ${_player_closed_runtime}
            PREP_TARGETS ${_staff_evidence_name}_artifact rxvm
            TEST_LABELS "examples;ui;game;campaign;client;concurrency"
            REQUIRED_OUTPUT_REGEX "PASS: current staff evidence, real history reserve and bounded clock revision retry"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    set_tests_properties(${_staff_evidence_name} PROPERTIES TIMEOUT 60)

    set(_scenario_bootstrap_import_dir "${CMAKE_CURRENT_BINARY_DIR}/scenario-bootstrap-imports")
    set(_scenario_bootstrap_runtime
            "${_campaign_scenario}" "${_campaign_scenario_contract}"
            "${CMAKE_BINARY_DIR}/bin/rexxscript1.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
            "${CMAKE_BINARY_DIR}/bin/rxfnsc.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
            "${CMAKE_BINARY_DIR}/bin/classlib.rxbin" "${CMAKE_BINARY_DIR}/bin/library.rxbin")
    crexx_add_import_root(example_ui_scenario_bootstrap_imports
            DIRECTORY "${_scenario_bootstrap_import_dir}"
            FILES ${_scenario_bootstrap_runtime}
            DEPENDS example_ui_space_campaign_scenario
            OUTPUT_VARIABLE _scenario_bootstrap_import_files)
    crexx_add_rexx_opt_matrix(
            NAME ui_space_campaign_scenario RUNNER rxvm
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_scenario.crexx
            TARGET_GROUP example_ui_space_campaign_tests
            IMPORT_PATHS ${_scenario_bootstrap_import_dir} ${CMAKE_BINARY_DIR}/bin
            RXC_FLAGS --no-exe-import
            DEPENDS example_ui_scenario_bootstrap_imports ${_scenario_bootstrap_import_files} example_ui_space_campaign_scenario "${_campaign_scenario}" "${_campaign_scenario_contract}" rexxscript1 rxfnsl rxfnsc rxfnsg classlib
            RUNTIME_ARGS ${_campaign_scenario} ${_campaign_scenario_contract} ${CMAKE_BINARY_DIR}/bin/rexxscript1
                    ${CMAKE_BINARY_DIR}/bin/rxfnsl ${CMAKE_BINARY_DIR}/bin/rxfnsc
                    ${CMAKE_BINARY_DIR}/bin/rxfnsg ${CMAKE_BINARY_DIR}/bin/classlib ${CMAKE_BINARY_DIR}/bin/library
                    -a "${CMAKE_CURRENT_SOURCE_DIR}/scenarios/three-claims.rxs"
                    "${CMAKE_CURRENT_SOURCE_DIR}/scenarios/courier-crossing.rxs"
            TEST_LABELS "examples;ui;game;campaign;rexxscript"
            REQUIRED_OUTPUT_REGEX "PASS: restricted deterministic scenario bootstrap and atomic manifest validation"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
endif()

# One ordinary noopt VM cell is the selected integration witness. It reads
# maintained scenario inputs at runtime; editing data need not recompile it.
if(BUILD_TESTING AND CREXX_ENABLE_SPACE_CAMPAIGN_TESTS)
    set(_scenario_engine_name ui_space_campaign_scenario_engine_noopt)
    set(_scenario_engine_artifact "${CMAKE_CURRENT_BINARY_DIR}/${_scenario_engine_name}.rxbin")
    set(_scenario_engine_runtime
            "${_campaign_scenario}" "${_campaign_scenario_contract}"
            "${_frontier_coordinator}" "${_frontier_reports}" "${_frontier_journal}"
            "${_frontier_history}" "${_frontier_proposals}" "${_frontier_conversation}"
            "${_frontier_directives}" "${_frontier}"
            "${CMAKE_BINARY_DIR}/bin/rexxscript1.rxbin"
            "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfnsc.rxbin"
            "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin" "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
            "${CMAKE_BINARY_DIR}/bin/library.rxbin")
    set(_scenario_engine_import_dir "${CMAKE_CURRENT_BINARY_DIR}/scenario-engine-imports")
    crexx_add_import_root(example_ui_scenario_engine_imports
            DIRECTORY "${_scenario_engine_import_dir}"
            FILES ${_scenario_engine_runtime}
            DEPENDS example_ui_space_campaign_scenario example_ui_space_campaign_frontier_coordinator
            OUTPUT_VARIABLE _scenario_engine_import_files)
    crexx_add_fixture_command(
            OUTPUT "${_scenario_engine_artifact}"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/${_scenario_engine_name}.rxas"
            COMMAND $<TARGET_FILE:rxc> -n --no-exe-import
                    -i "${_scenario_engine_import_dir}" -i "${CMAKE_BINARY_DIR}/bin"
                    -o "${_scenario_engine_name}" "${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_scenario_engine.crexx"
            COMMAND $<TARGET_FILE:rxas> -n -o "${_scenario_engine_name}" "${_scenario_engine_name}"
            DEPENDS rxc rxas compiler_exit_bin example_ui_scenario_engine_imports ${_scenario_engine_import_files}
                    example_ui_space_campaign_scenario example_ui_space_campaign_frontier_coordinator
                    ${_scenario_engine_runtime}
                    "${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_scenario_engine.crexx"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
    add_custom_target(${_scenario_engine_name}_artifact DEPENDS "${_scenario_engine_artifact}")
    add_dependencies(example_ui_space_campaign_tests ${_scenario_engine_name}_artifact rxvm)
    _crexx_register_linked_opt_artifact(${_scenario_engine_name}_artifact)
    _crexx_register_runtime_test(
            NAME ${_scenario_engine_name} RUNNER rxvm PROGRAM ${_scenario_engine_name}
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            RUNTIME_ARGS ${_scenario_engine_runtime}
                    -a "${CMAKE_CURRENT_SOURCE_DIR}/scenarios/three-claims.rxs"
                    "${CMAKE_CURRENT_SOURCE_DIR}/scenarios/courier-crossing.rxs"
            PREP_TARGETS ${_scenario_engine_name}_artifact rxvm
            TEST_LABELS "examples;ui;game;campaign;rexxscript"
            REQUIRED_OUTPUT_REGEX "PASS: one engine executes two explicit scenario shapes and replays"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    set_tests_properties(${_scenario_engine_name} PROPERTIES TIMEOUT 300)

    set(_support_name ui_space_campaign_frontier_support_noopt)
    set(_support_artifact "${CMAKE_CURRENT_BINARY_DIR}/${_support_name}.rxbin")
    crexx_add_fixture_command(
            OUTPUT "${_support_artifact}"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/${_support_name}.rxas"
            COMMAND $<TARGET_FILE:rxc> -n --no-exe-import
                    -i "${_scenario_engine_import_dir}" -i "${CMAKE_BINARY_DIR}/bin"
                    -o "${_support_name}" "${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_support.crexx"
            COMMAND $<TARGET_FILE:rxas> -n -o "${_support_name}" "${_support_name}"
            DEPENDS rxc rxas compiler_exit_bin example_ui_scenario_engine_imports ${_scenario_engine_import_files}
                    example_ui_space_campaign_scenario example_ui_space_campaign_frontier_coordinator
                    ${_scenario_engine_runtime}
                    "${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_frontier_support.crexx"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
    add_custom_target(${_support_name}_artifact DEPENDS "${_support_artifact}")
    add_dependencies(example_ui_space_campaign_tests ${_support_name}_artifact rxvm)
    _crexx_register_linked_opt_artifact(${_support_name}_artifact)
    _crexx_register_runtime_test(
            NAME ${_support_name} RUNNER rxvm PROGRAM ${_support_name}
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            RUNTIME_ARGS ${_scenario_engine_runtime}
                    -a "${CMAKE_CURRENT_SOURCE_DIR}/scenarios/three-claims.rxs"
            PREP_TARGETS ${_support_name}_artifact rxvm
            TEST_LABELS "examples;ui;game;campaign;rexxscript"
            REQUIRED_OUTPUT_REGEX "PASS: packet priority, express travel, finite support and dated headquarters view"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    set_tests_properties(${_support_name} PROPERTIES TIMEOUT 120)

    # Handover has its own short regression so a role-table repair does not
    # require repeating the unchanged movement/history journey.
    set(_scenario_handover_name ui_space_campaign_scenario_handover_noopt)
    set(_scenario_handover_artifact "${CMAKE_CURRENT_BINARY_DIR}/${_scenario_handover_name}.rxbin")
    crexx_add_fixture_command(
            OUTPUT "${_scenario_handover_artifact}"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/${_scenario_handover_name}.rxas"
            COMMAND $<TARGET_FILE:rxc> -n --no-exe-import
                    -i "${_scenario_engine_import_dir}" -i "${CMAKE_BINARY_DIR}/bin"
                    -o "${_scenario_handover_name}" "${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_scenario_handover.crexx"
            COMMAND $<TARGET_FILE:rxas> -n -o "${_scenario_handover_name}" "${_scenario_handover_name}"
            DEPENDS rxc rxas compiler_exit_bin example_ui_scenario_engine_imports ${_scenario_engine_import_files}
                    example_ui_space_campaign_scenario example_ui_space_campaign_frontier_coordinator
                    ${_scenario_engine_runtime}
                    "${CMAKE_CURRENT_SOURCE_DIR}/test_space_campaign_scenario_handover.crexx"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
    add_custom_target(${_scenario_handover_name}_artifact DEPENDS "${_scenario_handover_artifact}")
    add_dependencies(example_ui_space_campaign_tests ${_scenario_handover_name}_artifact rxvm)
    _crexx_register_linked_opt_artifact(${_scenario_handover_name}_artifact)
    _crexx_register_runtime_test(
            NAME ${_scenario_handover_name} RUNNER rxvm PROGRAM ${_scenario_handover_name}
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            RUNTIME_ARGS ${_scenario_engine_runtime}
                    -a "${CMAKE_CURRENT_SOURCE_DIR}/scenarios/courier-crossing.rxs"
            PREP_TARGETS ${_scenario_handover_name}_artifact rxvm
            TEST_LABELS "examples;ui;game;campaign;rexxscript"
            REQUIRED_OUTPUT_REGEX "PASS: stable scenario handover, active posts, side authority and replay"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    set_tests_properties(${_scenario_handover_name} PROPERTIES TIMEOUT 120)
endif()
