cmake_minimum_required(VERSION 3.24)

project(rxfloat_plugin C)

set(CMAKE_C_STANDARD 99)

# Remove exact artifacts published by superseded pre-release provider names.
# Otherwise an incremental build can discover rx_float before rxfloat and
# preserve the retired provider ID in newly compiled RXBIN metadata.
file(REMOVE
        "${CMAKE_BINARY_DIR}/bin/rx_float.rxplugin"
        "${CMAKE_BINARY_DIR}/bin/rx_float_static${CMAKE_STATIC_LIBRARY_SUFFIX}"
        "${CMAKE_BINARY_DIR}/bin/rx_rxmath_legacy.rxplugin"
        "${CMAKE_BINARY_DIR}/bin/rx_rxmath_legacy_static${CMAKE_STATIC_LIBRARY_SUFFIX}"
        "${CMAKE_BINARY_DIR}/bin/providers/rx_float.rxplugin"
        "${CMAKE_BINARY_DIR}/bin/providers/rx_float${CMAKE_STATIC_LIBRARY_SUFFIX}"
        "${CMAKE_BINARY_DIR}/bin/providers/rx_float_static${CMAKE_STATIC_LIBRARY_SUFFIX}"
        "${CMAKE_BINARY_DIR}/bin/providers/rx_rxmath_legacy.rxplugin"
        "${CMAKE_BINARY_DIR}/bin/providers/rx_rxmath_legacy${CMAKE_STATIC_LIBRARY_SUFFIX}"
        "${CMAKE_BINARY_DIR}/bin/providers/rx_rxmath_legacy_static${CMAKE_STATIC_LIBRARY_SUFFIX}")

include(${CMAKE_SOURCE_DIR}/cmake/CrexxTestModes.cmake)
include(${CMAKE_SOURCE_DIR}/rxpa/RXPluginFunction.cmake)

add_dynamic_plugin_target(float rxfloat.c)
target_link_libraries(float PRIVATE ${CREXX_MATH_LIBRARY})

add_static_plugin_target(float rxfloat.c)
target_link_libraries(float_static PRIVATE ${CREXX_MATH_LIBRARY})

add_rxpa_provider_package(float INSTALL)

# The canonical provider and archive names are rxfloat.  Preserve the
# historical artifacts as declaration-time compatibility inputs for existing
# source/build invocations; their embedded provider identity remains rxfloat.
add_custom_command(TARGET float POST_BUILD
        BYPRODUCTS "${CMAKE_BINARY_DIR}/bin/rx_rxmath.rxplugin"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:float>"
                "${CMAKE_BINARY_DIR}/bin/rx_rxmath.rxplugin"
        VERBATIM)
add_custom_command(TARGET float_static POST_BUILD
        BYPRODUCTS "${CMAKE_BINARY_DIR}/bin/rx_rxmath_static${CMAKE_STATIC_LIBRARY_SUFFIX}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:float_static>"
                "${CMAKE_BINARY_DIR}/bin/rx_rxmath_static${CMAKE_STATIC_LIBRARY_SUFFIX}"
        VERBATIM)
add_custom_target(_rxmath DEPENDS float)
add_custom_target(_rxmath_static DEPENDS float_static)

# The provider remains part of the default product build.  Keep it independent
# of targeted core-C compiler/VM builds so the bootstrap stage does not acquire
# a later Level B native-provider prerequisite.

if(BUILD_TESTING)
    add_custom_target(rxfloat_test ALL)
    set(_numeric_test_support_base
            "${CMAKE_CURRENT_BINARY_DIR}/numeric_test_support")
    set(_numeric_test_support_rxbin
            "${_numeric_test_support_base}.rxbin")
    set(_numeric_test_support_source
            "${CMAKE_SOURCE_DIR}/tests/support/numeric_test_support.crexx")
    crexx_add_tool_command(
            OUTPUT "${_numeric_test_support_rxbin}"
            BYPRODUCTS "${_numeric_test_support_base}.rxas"
            COMMAND $<TARGET_FILE:rxc> -n
                    -i "${CMAKE_BINARY_DIR}/bin"
                    -o numeric_test_support
                    "${_numeric_test_support_source}"
            COMMAND $<TARGET_FILE:rxas> -n
                    -o numeric_test_support numeric_test_support
            DEPENDS rxc rxas compiler_exit_bin library
                    "${_numeric_test_support_source}"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    add_custom_target(rxfloat_numeric_test_support
            DEPENDS "${_numeric_test_support_rxbin}")
    add_dependencies(rxfloat_test rxfloat_numeric_test_support)
    add_test(
            NAME rxfloat_contract_surface_coverage
            COMMAND ${CMAKE_COMMAND}
                    -DPROVIDER_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/rxfloat.c
                    -DCONTRACT_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/rxfloat_test.crexx
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/check_contract_surface.cmake)
    set_tests_properties(rxfloat_contract_surface_coverage PROPERTIES
            LABELS "library;plugins;rxpa;math;float;contract")
    set(_rxfloat_runners rxbvm)
    if(TARGET rxtvm)
        list(APPEND _rxfloat_runners rxtvm)
    endif()

    foreach(_rxfloat_runner IN LISTS _rxfloat_runners)
        crexx_add_rexx_opt_matrix(
                NAME rxfloat_${_rxfloat_runner}
                SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/rxfloat_test.crexx
                TARGET_GROUP rxfloat_test
                RUNNER ${_rxfloat_runner}
                IMPORT_PATHS ${CMAKE_BINARY_DIR}/bin
                RXC_FLAGS -s ${CMAKE_SOURCE_DIR}/tests/support
                DEPENDS library float float_static
                        rxfloat_numeric_test_support
                RUNTIME_ARGS ${_numeric_test_support_base}
                        ${CMAKE_BINARY_DIR}/bin/library
                TEST_LABELS "library;plugins;rxpa;math;float"
                REQUIRED_OUTPUT_REGEX "PASS: rxfloat mathematical contract and compatibility aliases"
                FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
    endforeach()
endif()

crexx_finalize_directory_qa_tiers()

crexx_install_targets(float float_static)
install(FILES "$<TARGET_FILE:float>" DESTINATION bin RENAME "rx_rxmath.rxplugin")
install(FILES "$<TARGET_FILE:float_static>" DESTINATION bin
        RENAME "rx_rxmath_static${CMAKE_STATIC_LIBRARY_SUFFIX}")
