cmake_minimum_required(VERSION 3.24)
include(${CMAKE_SOURCE_DIR}/cmake/CrexxTestModes.cmake)

option(CREXX_ENABLE_SPACE_CAMPAIGN_TESTS
       "Register Space Campaign example tests in CTest" OFF)

function(_sc_add_module module)
    set(_output "${CMAKE_CURRENT_BINARY_DIR}/${module}.rxbin")
    crexx_add_tool_command(OUTPUT "${_output}"
            COMMAND $<TARGET_FILE:rxc> --no-exe-import
                    -i "${CMAKE_CURRENT_BINARY_DIR}"
                    -i "${CMAKE_BINARY_DIR}/bin"
                    -o "${module}" "${CMAKE_CURRENT_SOURCE_DIR}/${module}.crexx"
            COMMAND $<TARGET_FILE:rxas> -o "${module}" "${module}"
            DEPENDS rxc rxas compiler_exit_bin library rxfnsg rxfnsc classlib classlib_native rexxscript
                    ${ARGN}
                    "${CMAKE_CURRENT_SOURCE_DIR}/${module}.crexx"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/${module}.rxas"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
    add_custom_target(example_ui_${module} DEPENDS "${_output}")
endfunction()

_sc_add_module(sc_universe)
_sc_add_module(sc_language
        example_ui_sc_universe "${CMAKE_CURRENT_BINARY_DIR}/sc_universe.rxbin")
_sc_add_module(sc_protocol
        example_ui_sc_universe "${CMAKE_CURRENT_BINARY_DIR}/sc_universe.rxbin"
        example_ui_sc_language "${CMAKE_CURRENT_BINARY_DIR}/sc_language.rxbin")
_sc_add_module(sc_scenario
        example_ui_sc_universe "${CMAKE_CURRENT_BINARY_DIR}/sc_universe.rxbin"
        example_ui_sc_protocol "${CMAKE_CURRENT_BINARY_DIR}/sc_protocol.rxbin")
_sc_add_module(sc_store sqlite)
_sc_add_module(sc_llm_adapter)
_sc_add_module(sc_platform
        example_ui_sc_universe "${CMAKE_CURRENT_BINARY_DIR}/sc_universe.rxbin"
        example_ui_sc_language "${CMAKE_CURRENT_BINARY_DIR}/sc_language.rxbin"
        example_ui_sc_protocol "${CMAKE_CURRENT_BINARY_DIR}/sc_protocol.rxbin"
        example_ui_sc_scenario "${CMAKE_CURRENT_BINARY_DIR}/sc_scenario.rxbin"
        example_ui_sc_store "${CMAKE_CURRENT_BINARY_DIR}/sc_store.rxbin"
        example_ui_sc_llm_adapter "${CMAKE_CURRENT_BINARY_DIR}/sc_llm_adapter.rxbin")
_sc_add_module(sc_ui_ansi
        ui ui_contract ui_tui ui_ansi
        example_ui_sc_platform "${CMAKE_CURRENT_BINARY_DIR}/sc_platform.rxbin"
        example_ui_sc_universe "${CMAKE_CURRENT_BINARY_DIR}/sc_universe.rxbin"
        example_ui_sc_language "${CMAKE_CURRENT_BINARY_DIR}/sc_language.rxbin"
        example_ui_sc_protocol "${CMAKE_CURRENT_BINARY_DIR}/sc_protocol.rxbin"
        example_ui_sc_scenario "${CMAKE_CURRENT_BINARY_DIR}/sc_scenario.rxbin"
        example_ui_sc_store "${CMAKE_CURRENT_BINARY_DIR}/sc_store.rxbin"
        example_ui_sc_llm_adapter "${CMAKE_CURRENT_BINARY_DIR}/sc_llm_adapter.rxbin")

_sc_add_module(test_sc_universe
        example_ui_sc_universe "${CMAKE_CURRENT_BINARY_DIR}/sc_universe.rxbin"
        example_ui_sc_language "${CMAKE_CURRENT_BINARY_DIR}/sc_language.rxbin"
        example_ui_sc_protocol "${CMAKE_CURRENT_BINARY_DIR}/sc_protocol.rxbin"
        example_ui_sc_scenario "${CMAKE_CURRENT_BINARY_DIR}/sc_scenario.rxbin")
_sc_add_module(test_sc_language
        example_ui_sc_universe "${CMAKE_CURRENT_BINARY_DIR}/sc_universe.rxbin"
        example_ui_sc_language "${CMAKE_CURRENT_BINARY_DIR}/sc_language.rxbin"
        example_ui_sc_protocol "${CMAKE_CURRENT_BINARY_DIR}/sc_protocol.rxbin"
        example_ui_sc_scenario "${CMAKE_CURRENT_BINARY_DIR}/sc_scenario.rxbin")
_sc_add_module(test_sc_protocol
        example_ui_sc_universe "${CMAKE_CURRENT_BINARY_DIR}/sc_universe.rxbin"
        example_ui_sc_language "${CMAKE_CURRENT_BINARY_DIR}/sc_language.rxbin"
        example_ui_sc_protocol "${CMAKE_CURRENT_BINARY_DIR}/sc_protocol.rxbin"
        example_ui_sc_scenario "${CMAKE_CURRENT_BINARY_DIR}/sc_scenario.rxbin")
_sc_add_module(test_sc_platform_replay
        example_ui_sc_platform "${CMAKE_CURRENT_BINARY_DIR}/sc_platform.rxbin"
        example_ui_sc_universe "${CMAKE_CURRENT_BINARY_DIR}/sc_universe.rxbin"
        example_ui_sc_language "${CMAKE_CURRENT_BINARY_DIR}/sc_language.rxbin"
        example_ui_sc_protocol "${CMAKE_CURRENT_BINARY_DIR}/sc_protocol.rxbin"
        example_ui_sc_scenario "${CMAKE_CURRENT_BINARY_DIR}/sc_scenario.rxbin"
        example_ui_sc_store "${CMAKE_CURRENT_BINARY_DIR}/sc_store.rxbin"
        example_ui_sc_llm_adapter "${CMAKE_CURRENT_BINARY_DIR}/sc_llm_adapter.rxbin")
_sc_add_module(test_sc_scenarios
        ui ui_contract ui_tui
        example_ui_sc_ui_ansi "${CMAKE_CURRENT_BINARY_DIR}/sc_ui_ansi.rxbin"
        example_ui_sc_platform "${CMAKE_CURRENT_BINARY_DIR}/sc_platform.rxbin"
        example_ui_sc_universe "${CMAKE_CURRENT_BINARY_DIR}/sc_universe.rxbin"
        example_ui_sc_language "${CMAKE_CURRENT_BINARY_DIR}/sc_language.rxbin"
        example_ui_sc_protocol "${CMAKE_CURRENT_BINARY_DIR}/sc_protocol.rxbin"
        example_ui_sc_scenario "${CMAKE_CURRENT_BINARY_DIR}/sc_scenario.rxbin"
        example_ui_sc_store "${CMAKE_CURRENT_BINARY_DIR}/sc_store.rxbin"
        example_ui_sc_llm_adapter "${CMAKE_CURRENT_BINARY_DIR}/sc_llm_adapter.rxbin")

add_custom_target(example_ui_space_campaign
        DEPENDS example_ui_sc_universe
                example_ui_sc_language
                example_ui_sc_protocol
                example_ui_sc_scenario
                example_ui_sc_store
                example_ui_sc_llm_adapter
                example_ui_sc_platform
                example_ui_sc_ui_ansi
                example_ui_test_sc_universe
                example_ui_test_sc_language
                example_ui_test_sc_protocol
                example_ui_test_sc_platform_replay
                example_ui_test_sc_scenarios)

# The tests load the native class, stream, and console adapters even when their
# bytecode came from a prebuilt library and no adapter was compiled here.
add_dependencies(example_ui_space_campaign cstream fs id _keyaccess _platform console)

set(_sc_base_rxbins
        "${CMAKE_BINARY_DIR}/bin/rexxscript.rxbin"
        "${CMAKE_BINARY_DIR}/bin/rxfnsc.rxbin"
        "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
        "${CMAKE_BINARY_DIR}/bin/classlib_native.rxbin"
        "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
        "${CMAKE_BINARY_DIR}/bin/library.rxbin")

set(_sc_ui_rxbins
        "${CMAKE_BINARY_DIR}/bin/ui_ansi.rxbin"
        "${CMAKE_BINARY_DIR}/bin/ui_tui.rxbin"
        "${CMAKE_BINARY_DIR}/bin/ui_dialogs.rxbin"
        "${CMAKE_BINARY_DIR}/bin/ui_terminal_view.rxbin"
        "${CMAKE_BINARY_DIR}/bin/ui_local_resources.rxbin"
        "${CMAKE_BINARY_DIR}/bin/ui_contract.rxbin"
        "${CMAKE_BINARY_DIR}/bin/ui_catalog.rxbin"
        "${CMAKE_BINARY_DIR}/bin/ui.rxbin")

if(BUILD_TESTING AND CREXX_ENABLE_SPACE_CAMPAIGN_TESTS)
    foreach(_suite IN ITEMS test_sc_universe test_sc_language test_sc_protocol)
        add_test(NAME sc_${_suite}
                COMMAND "${CREXX_RXVM_EXECUTABLE}"
                        "${CMAKE_CURRENT_BINARY_DIR}/${_suite}.rxbin"
                        "${CMAKE_CURRENT_BINARY_DIR}/sc_scenario.rxbin"
                        "${CMAKE_CURRENT_BINARY_DIR}/sc_protocol.rxbin"
                        "${CMAKE_CURRENT_BINARY_DIR}/sc_language.rxbin"
                        "${CMAKE_CURRENT_BINARY_DIR}/sc_universe.rxbin"
                        ${_sc_base_rxbins}
                        -a "${CMAKE_CURRENT_SOURCE_DIR}")
        set_tests_properties(sc_${_suite} PROPERTIES
                WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
                ENVIRONMENT "CREXX_PROVIDER_PATH=${CMAKE_BINARY_DIR}/bin"
                LABELS "examples;ui;space-campaign;qa-applications"
                CREXX_PREP_TARGETS "example_ui_space_campaign;${CREXX_TEST_VM_TARGET}")
    endforeach()

    add_test(NAME sc_test_sc_platform_replay
            COMMAND "${CREXX_RXVM_EXECUTABLE}"
                    "${CMAKE_CURRENT_BINARY_DIR}/test_sc_platform_replay.rxbin"
                    "${CMAKE_CURRENT_BINARY_DIR}/sc_platform.rxbin"
                    "${CMAKE_CURRENT_BINARY_DIR}/sc_store.rxbin"
                    "${CMAKE_CURRENT_BINARY_DIR}/sc_llm_adapter.rxbin"
                    "${CMAKE_CURRENT_BINARY_DIR}/sc_scenario.rxbin"
                    "${CMAKE_CURRENT_BINARY_DIR}/sc_protocol.rxbin"
                    "${CMAKE_CURRENT_BINARY_DIR}/sc_language.rxbin"
                    "${CMAKE_CURRENT_BINARY_DIR}/sc_universe.rxbin"
                    ${_sc_base_rxbins}
                    -a "${CMAKE_CURRENT_SOURCE_DIR}")
    set_tests_properties(sc_test_sc_platform_replay PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            ENVIRONMENT "CREXX_PROVIDER_PATH=${CMAKE_BINARY_DIR}/bin"
            LABELS "examples;ui;space-campaign;qa-applications"
            CREXX_PREP_TARGETS "example_ui_space_campaign;${CREXX_TEST_VM_TARGET}")

    add_test(NAME sc_test_sc_scenarios
            COMMAND "${CREXX_RXVM_EXECUTABLE}"
                    "${CMAKE_CURRENT_BINARY_DIR}/test_sc_scenarios.rxbin"
                    "${CMAKE_CURRENT_BINARY_DIR}/sc_ui_ansi.rxbin"
                    "${CMAKE_CURRENT_BINARY_DIR}/sc_platform.rxbin"
                    "${CMAKE_CURRENT_BINARY_DIR}/sc_store.rxbin"
                    "${CMAKE_CURRENT_BINARY_DIR}/sc_llm_adapter.rxbin"
                    "${CMAKE_CURRENT_BINARY_DIR}/sc_scenario.rxbin"
                    "${CMAKE_CURRENT_BINARY_DIR}/sc_protocol.rxbin"
                    "${CMAKE_CURRENT_BINARY_DIR}/sc_language.rxbin"
                    "${CMAKE_CURRENT_BINARY_DIR}/sc_universe.rxbin"
                    ${_sc_ui_rxbins}
                    ${_sc_base_rxbins}
                    -a "${CMAKE_CURRENT_SOURCE_DIR}")
    set_tests_properties(sc_test_sc_scenarios PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            ENVIRONMENT "CREXX_PROVIDER_PATH=${CMAKE_BINARY_DIR}/bin"
            LABELS "examples;ui;space-campaign;qa-applications"
            CREXX_PREP_TARGETS "example_ui_space_campaign;${CREXX_TEST_VM_TARGET}")
endif()
