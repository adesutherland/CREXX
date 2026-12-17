set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_custom_target(reference_iterator_system ALL)
foreach(_crexx_runner IN ITEMS rxvm)
    crexx_add_rxas_opt_matrix(
            NAME reference_iterator_system_${_crexx_runner}
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/reference_iterator_system
            TARGET_GROUP reference_iterator_system
            RUNNER ${_crexx_runner}
            DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/reference_iterator_system.rxas rxas ${_crexx_runner} rxlink
            TEST_LABELS "reference;system;rxas"
    )
    foreach(_crexx_mode IN ITEMS noopt opt)
        set_tests_properties(reference_iterator_system_${_crexx_runner}_${_crexx_mode} PROPERTIES
                PASS_REGULAR_EXPRESSION "PASS: Reference Iterator Fixtures"
                FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
        )
    endforeach()
endforeach()

add_custom_target(reference_iterator_perf ALL)
foreach(_crexx_runner IN ITEMS rxvm)
    crexx_add_rxas_opt_matrix(
            NAME reference_iterator_perf_${_crexx_runner}
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/reference_iterator_perf
            TARGET_GROUP reference_iterator_perf
            RUNNER ${_crexx_runner}
            DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/reference_iterator_perf.rxas rxas ${_crexx_runner} rxlink
            TEST_LABELS "reference;performance;rxas"
    )
    foreach(_crexx_mode IN ITEMS noopt opt)
        set_tests_properties(reference_iterator_perf_${_crexx_runner}_${_crexx_mode} PROPERTIES
                PASS_REGULAR_EXPRESSION "PASS: Reference Iterator Performance Smoke"
                FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
        )
    endforeach()
endforeach()

# No source compiler participates in this hand-RXAS lane. The ordinary system
# pair retains assembler-mode correctness; routine timing uses one opt image.
set_property(TEST reference_iterator_perf_rxvm_opt APPEND PROPERTY LABELS performance-smoke)
set_property(GLOBAL APPEND PROPERTY CREXX_PERFORMANCE_SMOKE_TARGETS
        reference_iterator_perf_rxvm_opt_artifact rxvm rxlink)

add_custom_target(reference_generated_contract ALL)
set(_nested_vms "-DRXBVM=$<TARGET_FILE:rxbvm>")
if(TARGET rxtvm)
    list(APPEND _nested_vms "-DRXTVM=$<TARGET_FILE:rxtvm>")
endif()
add_test(NAME reference_nested_owner
    COMMAND ${CMAKE_COMMAND} "-DRXAS=$<TARGET_FILE:rxas>" "-DRXLINK=$<TARGET_FILE:rxlink>"
        "-DRXDAS=$<TARGET_FILE:rxdas>" ${_nested_vms}
        "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/nested_owner"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/nested_owner.cmake")
set_tests_properties(reference_nested_owner PROPERTIES LABELS "reference;rxas;optimizer;regression" TIMEOUT 90)
crexx_register_test_prep_targets(TESTS reference_nested_owner TARGETS rxas rxlink rxdas rxbvm)
if(TARGET rxtvm)
    crexx_register_test_prep_targets(TESTS reference_nested_owner TARGETS rxtvm)
endif()
foreach(_crexx_runner IN ITEMS rxvm)
    crexx_add_rxas_opt_matrix(
            NAME reference_generated_contract_${_crexx_runner}
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/reference_generated_contract
            TARGET_GROUP reference_generated_contract
            RUNNER ${_crexx_runner}
            DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/reference_generated_contract.rxas rxas ${_crexx_runner} rxlink
            TEST_LABELS "reference;system;rxas"
    )
    foreach(_crexx_mode IN ITEMS noopt opt)
        set_tests_properties(reference_generated_contract_${_crexx_runner}_${_crexx_mode} PROPERTIES
                PASS_REGULAR_EXPRESSION "PASS: Reference Generated Contract"
                FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
        )
    endforeach()
endforeach()
