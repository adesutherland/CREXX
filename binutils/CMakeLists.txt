cmake_minimum_required(VERSION 3.24)

project(RXBIN C)

set(CMAKE_C_STANDARD 99)

include(${CMAKE_SOURCE_DIR}/cmake/CrexxConcurrencyTests.cmake)

add_library(rxbin STATIC
        rxbin.c
        rxbin007.c
        rxinline_recipe.c
        rxsignature.c
        rxcore_bindings.c
        rxcore_parse_decl.c
        rxcore_invoke_decl.c
        rxcontract.c
        rxjtable.c
        rxsha256.c
        rxgraph.c
        include/rxsignature.h
        include/rxcontract.h
        include/rxjtable.h
        include/rxsha256.h
        include/rxgraph.h
        include/rxbin.h)
target_sources(rxbin PRIVATE include/rxinline_recipe.h)
target_include_directories(rxbin
        PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform)
set_target_properties(rxbin PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(BUILD_TESTING)
    add_executable(test_rxjtable tests/test_rxjtable.c)
    target_link_libraries(test_rxjtable PRIVATE rxbin)
    add_test(NAME jump_table_acph_enumeration COMMAND test_rxjtable)
    set_tests_properties(jump_table_acph_enumeration PROPERTIES
        LABELS "unit;binutils;jump-table;regression" TIMEOUT 30
        CREXX_PREP_TARGETS test_rxjtable)

    add_executable(test_inline_exits tests/test_inline_exits.c)
    target_link_libraries(test_inline_exits PRIVATE rxbin)
    add_test(NAME inline_exit_records COMMAND test_inline_exits)
    set_tests_properties(inline_exit_records PROPERTIES
        LABELS "unit;binutils;metadata;inline;regression" TIMEOUT 30
        CREXX_PREP_TARGETS test_inline_exits)

    add_executable(test_entry_state tests/test_entry_state.c)
    target_link_libraries(test_entry_state PRIVATE rxbin)
    add_test(NAME program_entry_records COMMAND test_entry_state)
    set_tests_properties(program_entry_records PROPERTIES
        LABELS "unit;binutils;metadata;entry;regression" TIMEOUT 30
        CREXX_PREP_TARGETS test_entry_state)

    add_executable(test_inlined_private tests/test_inlined_private.c)
    target_link_libraries(test_inlined_private PRIVATE rxbin)
    add_test(NAME inlined_private_records COMMAND test_inlined_private)
    set_tests_properties(inlined_private_records PROPERTIES
        LABELS "unit;binutils;metadata;inline;regression" TIMEOUT 30
        CREXX_PREP_TARGETS test_inlined_private)

    add_executable(test_inline_diagnostics tests/test_inline_diagnostics.c)
    target_link_libraries(test_inline_diagnostics PRIVATE rxbin)
    add_test(NAME inline_diagnostic_records COMMAND test_inline_diagnostics)
    set_tests_properties(inline_diagnostic_records PROPERTIES
        LABELS "unit;binutils;metadata;inline;regression" TIMEOUT 30
        CREXX_PREP_TARGETS test_inline_diagnostics)

    add_executable(test_rxinline_recipe tests/test_rxinline_recipe.c)
    target_link_libraries(test_rxinline_recipe PRIVATE rxbin)
    add_test(NAME inline_typed_recipe COMMAND test_rxinline_recipe)
    set_tests_properties(inline_typed_recipe PROPERTIES
        LABELS "unit;binutils;inline;native;regression" TIMEOUT 30
        CREXX_PREP_TARGETS test_rxinline_recipe)

    add_executable(test_rxcore_bindings tests/test_rxcore_bindings.c)
    target_link_libraries(test_rxcore_bindings PRIVATE rxbin)
    add_test(NAME core_native_binding_catalogue COMMAND test_rxcore_bindings)
    set_tests_properties(core_native_binding_catalogue PROPERTIES
        LABELS "unit;binutils;metadata;native;regression" TIMEOUT 30
        CREXX_PREP_TARGETS test_rxcore_bindings)

    add_executable(test_rxcontract tests/test_rxcontract.c)
    target_link_libraries(test_rxcontract PRIVATE rxbin)
    add_test(NAME metadata_contract_conformance COMMAND test_rxcontract)
    set_tests_properties(metadata_contract_conformance PROPERTIES
        LABELS "unit;binutils;imports;smoke" TIMEOUT 60
        CREXX_PREP_TARGETS test_rxcontract)

    add_executable(test_record_allocation tests/test_record_allocation.c)
    target_link_libraries(test_record_allocation PRIVATE rxbin)
    add_test(NAME record_allocation_failure COMMAND test_record_allocation)
    set_tests_properties(record_allocation_failure PROPERTIES
            LABELS "unit;binutils;allocation" TIMEOUT 30
            CREXX_PREP_TARGETS test_record_allocation)

    add_executable(test_compression_workspace tests/test_compression_workspace.c)
    target_link_libraries(test_compression_workspace PRIVATE rxbin)
    add_test(NAME compression_workspace COMMAND test_compression_workspace)
    set_tests_properties(compression_workspace PROPERTIES
            LABELS "unit;binutils;allocation" TIMEOUT 30
            CREXX_PREP_TARGETS test_compression_workspace)

    add_executable(test_rxsha256 tests/test_rxsha256.c)
    target_link_libraries(test_rxsha256 PRIVATE rxbin)
    add_test(NAME rxsha256_unit COMMAND test_rxsha256)
    set_tests_properties(rxsha256_unit PROPERTIES
            LABELS "unit;library;hash;sha256;file")
    set_property(TEST rxsha256_unit APPEND PROPERTY
            CREXX_PREP_TARGETS test_rxsha256)

    add_executable(test_rxgraph tests/test_rxgraph.c)
    target_link_libraries(test_rxgraph PRIVATE rxbin)
    add_test(NAME rxgraph_unit COMMAND test_rxgraph)
    crexx_label_concurrency_tests(SP03 rxgraph_unit)

    add_executable(rxgraph_bench EXCLUDE_FROM_ALL tools/rxgraph_bench.c)
    target_link_libraries(rxgraph_bench PRIVATE rxbin)
endif()

# Native owners must be known before their executables exist.
crexx_register_test_prep_targets(TESTS rxgraph_unit TARGETS test_rxgraph)

crexx_finalize_directory_qa_tiers()

# Published products owned by this component.
crexx_install_targets(rxbin)
