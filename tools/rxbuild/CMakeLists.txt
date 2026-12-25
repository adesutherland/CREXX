cmake_minimum_required(VERSION 3.24)

# Legacy compatibility command for .build definitions. The build definition
# remains a runtime input; only the grammar and reader are packaged into the
# separately named rxbuild-legacy executable.
set(_crexx_rxbuild_root "${CMAKE_CURRENT_BINARY_DIR}/rxbuild")
set(_crexx_rxbuild_grammar_rxas "${_crexx_rxbuild_root}/rxbuildgrammar.rxas")
set(_crexx_rxbuild_grammar_rxbin "${_crexx_rxbuild_root}/rxbuildgrammar.rxbin")
set(_crexx_rxbuild_reader_rxas "${_crexx_rxbuild_root}/rxbuild.rxas")
set(_crexx_rxbuild_reader_rxbin "${_crexx_rxbuild_root}/rxbuild.rxbin")
set(_crexx_rxbuild_linked_rxbin "${_crexx_rxbuild_root}/rxbuild-linked.rxbin")
set(_crexx_rxbuild_source "${CMAKE_CURRENT_SOURCE_DIR}/build_reader.crexx")
set(_crexx_rxbuild_spec "${CMAKE_CURRENT_SOURCE_DIR}/grammar/build.levell")
set(_crexx_rxbuild_demo_source "${CMAKE_CURRENT_SOURCE_DIR}/build_demo.crexx")
set(_crexx_rxbuild_demo_rxas "${CMAKE_BINARY_DIR}/build/build_demo.rxas")
set(_crexx_rxbuild_demo_rxbin "${CMAKE_BINARY_DIR}/build/build_demo.rxbin")
crexx_add_tool_command(
        OUTPUT ${_crexx_rxbuild_grammar_rxbin}
        BYPRODUCTS ${_crexx_rxbuild_grammar_rxas}
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_crexx_rxbuild_root}"
        COMMAND ${CMAKE_COMMAND}
                -DLEVEL_L=$<TARGET_FILE:rxlang>
                -DSPEC=${_crexx_rxbuild_spec}
                -DOUTPUT=${_crexx_rxbuild_grammar_rxas}
                -DFORMAT=rxas
                -DLEXER_WORKERS=${CREXX_LEVEL_L_LEXER_WORKERS}
                -P "${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake"
        COMMAND $<TARGET_FILE:rxas> -o "${_crexx_rxbuild_root}/rxbuildgrammar"
                "${_crexx_rxbuild_grammar_rxas}"
        DEPENDS rxlang rxas "${_crexx_rxbuild_spec}"
                "${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake"
        VERBATIM)
set(_crexx_rxbuild_import_root "${_crexx_rxbuild_root}/imports")
crexx_add_import_root(rxbuild_reader_imports
        DIRECTORY "${_crexx_rxbuild_import_root}" OUTPUT_VARIABLE _rxbuild_imports
        FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin"
                "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
                "${_crexx_rxbuild_grammar_rxbin}"
        DEPENDS library classlib compiler_exit_bin rxfnsl fs)
set(CREXX_DISTRIBUTION_B "${CREXX_DISTRIBUTION_ROOT}")
crexx_add_tool_command(
        OUTPUT ${_crexx_rxbuild_reader_rxbin}
        BYPRODUCTS ${_crexx_rxbuild_reader_rxas}
        COMMAND $<TARGET_FILE:rxc>
                --no-exe-import
                -i "${_crexx_rxbuild_import_root}"
                -o "${_crexx_rxbuild_root}/rxbuild"
                "${_crexx_rxbuild_source}"
        COMMAND $<TARGET_FILE:rxas>
                -o "${_crexx_rxbuild_root}/rxbuild"
                "${_crexx_rxbuild_reader_rxas}"
        DEPENDS rxc rxas rxbuild_reader_imports ${_rxbuild_imports}
                "${_crexx_rxbuild_source}"
        VERBATIM)
# The compiler rewrites RXAS on every refresh. Use that as Make's primary
# output because the assembler preserves the timestamp of identical RXBIN.
crexx_add_tool_command(
        OUTPUT ${_crexx_rxbuild_demo_rxas} ${_crexx_rxbuild_demo_rxbin}
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/build"
        COMMAND $<TARGET_FILE:rxc>
                --no-exe-import
                -i "${CMAKE_BINARY_DIR}/bin"
                -o "${CMAKE_BINARY_DIR}/build/build_demo"
                "${_crexx_rxbuild_demo_source}"
        COMMAND $<TARGET_FILE:rxas>
                -o "${CMAKE_BINARY_DIR}/build/build_demo"
                "${_crexx_rxbuild_demo_rxas}"
        # Ordinary compilation loads the library and certified exits. Order
        # both producers and track their images for incremental recompilation.
        DEPENDS rxc rxas library compiler_exit_bin
                "${CMAKE_BINARY_DIR}/bin/library.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
                "${_crexx_rxbuild_demo_source}"
        VERBATIM)
crexx_add_tool_command(
        OUTPUT ${_crexx_rxbuild_linked_rxbin}
        COMMAND $<TARGET_FILE:rxlink> -s -o "${_crexx_rxbuild_root}/rxbuild-linked"
                "${_crexx_rxbuild_reader_rxbin}"
                "${_crexx_rxbuild_grammar_rxbin}"
                "${CMAKE_BINARY_DIR}/bin/library.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
        DEPENDS rxlink ${_crexx_rxbuild_reader_rxbin}
                ${_crexx_rxbuild_grammar_rxbin}
                library rxfnsl
                "${CMAKE_BINARY_DIR}/bin/library.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
        VERBATIM)
crexx_add_tool_command(
        OUTPUT "${_crexx_rxbuild_root}/rxbuild.c"
        COMMAND $<TARGET_FILE:rxcpack> -o "${_crexx_rxbuild_root}/rxbuild"
                "${_crexx_rxbuild_root}/rxbuild-linked"
        DEPENDS rxcpack ${_crexx_rxbuild_linked_rxbin}
        VERBATIM)
add_executable(rxbuild_legacy "${_crexx_rxbuild_root}/rxbuild.c")
set_target_properties(rxbuild_legacy PROPERTIES OUTPUT_NAME "rxbuild-legacy")
configure_linker_for_static_lib(rxbuild_legacy fs)
configure_linker_for_static_lib(rxbuild_legacy _platform PROVIDER_ID rxplatform)
configure_linker_for_static_lib(rxbuild_legacy _hash)
target_link_libraries(rxbuild_legacy rxvml rxpashim)
add_dependencies(rxbuild_legacy fs fs_static _platform _platform_static _hash _hash_static)
add_custom_target(rxbuild_example DEPENDS ${_crexx_rxbuild_demo_rxbin})
if(NOT CREXX_DISTRIBUTION_ROOT OR CREXX_BUILD_EXAMPLES)
    add_dependencies(rxbuild_legacy rxbuild_example)
endif()


# Published products owned by this component.
crexx_install_targets(rxbuild_legacy)

if(BUILD_TESTING)
    crexx_developer_test_runtime()
    if(UNIX AND CMAKE_GENERATOR MATCHES "^(Ninja|Unix Makefiles)$")
        set(_rxbuild_order_command "${CREXX_NODE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-demo-build.cjs"
            --source "${CMAKE_SOURCE_DIR}" --bin "$<TARGET_FILE_DIR:rxc>"
            --cmake "${CMAKE_COMMAND}" --generator "${CMAKE_GENERATOR}"
            --make-program "${CMAKE_MAKE_PROGRAM}")
        # Measure with already prepared tools, without timing their rebuild.
        add_custom_target(rxbuild_demo_order_measure
            COMMAND ${_rxbuild_order_command} VERBATIM)
        # Isolated fixture: Debug/Ninja 6s, prepared Apple-ASan/Make tools 17s.
        # Serialize nested builds so the jobs do not compete for the same tools.
        add_test(NAME rxbuild_demo_build_order COMMAND ${_rxbuild_order_command})
        set_tests_properties(rxbuild_demo_build_order PROPERTIES
            PASS_REGULAR_EXPRESSION "RXBUILD_DEMO_BUILD[|]PASS"
            RUN_SERIAL TRUE TIMEOUT 0 LABELS "tools;rxbuild;cmake;essential"
            CREXX_PREP_TARGETS "rxc;rxas;rxbvm;library;compiler_exit_bin")
    endif()
    foreach(_case missing blocked)
        add_test(NAME rxbuild_directory_${_case}
            COMMAND "${CREXX_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-cases.cjs"
                --rxbuild $<TARGET_FILE:rxbuild_legacy> --case ${_case})
        set_tests_properties(rxbuild_directory_${_case} PROPERTIES
            LABELS "tools;rxbuild;negative" TIMEOUT 0
            CREXX_PREP_TARGETS "rxbuild_legacy;crexx")
    endforeach()
endif()

# Canonical graph build reader.  The legacy reader remains available as the
# separately named rxbuild-legacy compatibility executable.
set(_crexx_rxgraph_root "${CMAKE_CURRENT_BINARY_DIR}/rxgraphbuild")
set(_crexx_rxgraph_grammar_rxas "${_crexx_rxgraph_root}/graphgrammar.rxas")
set(_crexx_rxgraph_grammar_rxbin "${_crexx_rxgraph_root}/graphgrammar.rxbin")
set(_crexx_rxgraph_reader_rxas "${_crexx_rxgraph_root}/graph_reader.rxas")
set(_crexx_rxgraph_reader_rxbin "${_crexx_rxgraph_root}/graph_reader.rxbin")
set(_crexx_rxgraph_worker_rxas "${_crexx_rxgraph_root}/rxbuild_graph_worker.rxas")
set(_crexx_rxgraph_worker_rxbin "${_crexx_rxgraph_root}/rxbuild_graph_worker.rxbin")
set(_crexx_rxgraph_import_root "${_crexx_rxgraph_root}/reader-imports")
set(_crexx_rxgraph_linked_rxbin "${_crexx_rxgraph_root}/graph_reader-linked.rxbin")
set(_crexx_rxgraph_source "${CMAKE_CURRENT_SOURCE_DIR}/graph/graph_reader.crexx")
set(_crexx_rxgraph_worker_source "${CMAKE_CURRENT_SOURCE_DIR}/graph/graph_worker.crexx")
set(_crexx_rxgraph_spec "${CMAKE_CURRENT_SOURCE_DIR}/graph/graph.levell")

crexx_add_tool_command(
        OUTPUT ${_crexx_rxgraph_grammar_rxbin}
        BYPRODUCTS ${_crexx_rxgraph_grammar_rxas}
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_crexx_rxgraph_root}"
        COMMAND ${CMAKE_COMMAND}
                -DLEVEL_L=$<TARGET_FILE:rxlang>
                -DSPEC=${_crexx_rxgraph_spec}
                -DOUTPUT=${_crexx_rxgraph_grammar_rxas}
                -DFORMAT=rxas
                -DLEXER_WORKERS=${CREXX_LEVEL_L_LEXER_WORKERS}
                -P "${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake"
        COMMAND $<TARGET_FILE:rxas> -o "${_crexx_rxgraph_root}/graphgrammar"
                "${_crexx_rxgraph_grammar_rxas}"
        DEPENDS rxlang rxas "${_crexx_rxgraph_spec}"
                "${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake"
        VERBATIM)

crexx_add_import_root(rxgraph_reader_imports
        DIRECTORY "${_crexx_rxgraph_import_root}" OUTPUT_VARIABLE _rxgraph_imports
        FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin"
                "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
                "${CMAKE_BINARY_DIR}/bin/rx_hash.rxplugin"
                "${_crexx_rxgraph_grammar_rxbin}" "${_crexx_rxgraph_worker_rxbin}"
        DEPENDS library classlib compiler_exit_bin rxfnsl fs _hash)
crexx_add_tool_command(
        OUTPUT ${_crexx_rxgraph_reader_rxbin}
        BYPRODUCTS ${_crexx_rxgraph_reader_rxas}
        COMMAND $<TARGET_FILE:rxc>
                --no-exe-import
                -i "${_crexx_rxgraph_import_root}"
                -o "${_crexx_rxgraph_root}/graph_reader"
                "${_crexx_rxgraph_source}"
        COMMAND $<TARGET_FILE:rxas>
                -o "${_crexx_rxgraph_root}/graph_reader"
                "${_crexx_rxgraph_reader_rxas}"
        DEPENDS rxc rxas rxgraph_reader_imports ${_rxgraph_imports}
                "${_crexx_rxgraph_source}"
        VERBATIM)

# Only the worker uses Level G syntax.
unset(CREXX_DISTRIBUTION_B)
crexx_add_tool_command(
        OUTPUT ${_crexx_rxgraph_worker_rxbin}
        BYPRODUCTS ${_crexx_rxgraph_worker_rxas}
        COMMAND $<TARGET_FILE:rxc>
                --no-exe-import
                -i "${CMAKE_BINARY_DIR}/bin;${_crexx_rxgraph_root}"
                -o "${_crexx_rxgraph_root}/rxbuild_graph_worker"
                "${_crexx_rxgraph_worker_source}"
        COMMAND $<TARGET_FILE:rxas>
                -o "${_crexx_rxgraph_root}/rxbuild_graph_worker"
                "${_crexx_rxgraph_worker_rxas}"
        DEPENDS rxc rxas library compiler_exit_bin
                "${CMAKE_BINARY_DIR}/bin/library.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
                "${_crexx_rxgraph_worker_source}"
        VERBATIM)

crexx_add_tool_command(
        OUTPUT ${_crexx_rxgraph_linked_rxbin}
        COMMAND $<TARGET_FILE:rxlink> -s -o "${_crexx_rxgraph_root}/graph_reader-linked"
                ${_crexx_rxgraph_reader_rxbin}
                ${_crexx_rxgraph_worker_rxbin}
                ${_crexx_rxgraph_grammar_rxbin}
                "${CMAKE_BINARY_DIR}/bin/library.rxbin"
                "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
        DEPENDS rxlink classlib ${_crexx_rxgraph_reader_rxbin}
                ${_crexx_rxgraph_worker_rxbin}
                ${_crexx_rxgraph_grammar_rxbin}
                library rxfnsl
                "${CMAKE_BINARY_DIR}/bin/library.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
                "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
        VERBATIM)

crexx_add_tool_command(
        OUTPUT "${_crexx_rxgraph_root}/rxgraphbuild.c"
        COMMAND $<TARGET_FILE:rxcpack> -o "${_crexx_rxgraph_root}/rxgraphbuild"
                "${_crexx_rxgraph_root}/graph_reader-linked"
        DEPENDS rxcpack ${_crexx_rxgraph_linked_rxbin}
        VERBATIM)

add_executable(rxbuild "${_crexx_rxgraph_root}/rxgraphbuild.c")
configure_linker_for_static_lib(rxbuild fs)
configure_linker_for_static_lib(rxbuild _platform PROVIDER_ID rxplatform)
configure_linker_for_static_lib(rxbuild _hash)
target_link_libraries(rxbuild rxvml rxpashim)
add_dependencies(rxbuild fs fs_static _platform _platform_static _hash _hash_static)
if(TARGET crexx)
    add_dependencies(crexx rxbuild)
endif()
crexx_install_targets(rxbuild)

add_custom_target(rxbuild_graph_example
        COMMAND $<TARGET_FILE:rxbuild>
                "${CMAKE_CURRENT_SOURCE_DIR}/graph/example.graph.build"
        DEPENDS rxbuild
        VERBATIM)

if(BUILD_TESTING)
    set(_crexx_rxgraph_test_dir "${_crexx_rxgraph_root}/rexx-tests")
    set(_crexx_rxgraph_test_imports "${_crexx_rxgraph_test_dir}/imports")
    set(_crexx_rxgraph_test_common_rxas "${_crexx_rxgraph_test_dir}/qa_common.rxas")
    set(_crexx_rxgraph_test_common_rxbin "${_crexx_rxgraph_test_dir}/qa_common.rxbin")
    set(_crexx_rxgraph_test_rxas "${_crexx_rxgraph_test_dir}/test_rxbuild_graph.rxas")
    set(_crexx_rxgraph_test_rxbin "${_crexx_rxgraph_test_dir}/test_rxbuild_graph.rxbin")
    crexx_add_import_root(rxgraph_rexx_test_imports
        DIRECTORY "${_crexx_rxgraph_test_imports}" OUTPUT_VARIABLE _rxgraph_test_import_files
        FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin"
              "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
              "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
              "${CMAKE_BINARY_DIR}/bin/rx_hash.rxplugin"
        DEPENDS library compiler_exit_bin fs _hash)
    crexx_add_tool_command(
        OUTPUT "${_crexx_rxgraph_test_rxbin}" "${_crexx_rxgraph_test_common_rxbin}"
        BYPRODUCTS "${_crexx_rxgraph_test_rxas}" "${_crexx_rxgraph_test_common_rxas}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_crexx_rxgraph_test_dir}"
        COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
                -i "${_crexx_rxgraph_test_imports}"
                -o "${_crexx_rxgraph_test_dir}/qa_common"
                "${CMAKE_SOURCE_DIR}/scripts/lib/qa_common.crexx"
        COMMAND $<TARGET_FILE:rxas>
                -o "${_crexx_rxgraph_test_dir}/qa_common"
                "${_crexx_rxgraph_test_common_rxas}"
        COMMAND $<TARGET_FILE:rxc> --no-exe-import
                -i "${_crexx_rxgraph_test_imports};${_crexx_rxgraph_test_dir}"
                -o "${_crexx_rxgraph_test_dir}/test_rxbuild_graph"
                "${CMAKE_CURRENT_SOURCE_DIR}/graph/tests/test_rxbuild_graph.crexx"
        COMMAND $<TARGET_FILE:rxas>
                -o "${_crexx_rxgraph_test_dir}/test_rxbuild_graph"
                "${_crexx_rxgraph_test_rxas}"
        DEPENDS rxc rxas rxgraph_rexx_test_imports ${_rxgraph_test_import_files}
                "${CMAKE_SOURCE_DIR}/scripts/lib/qa_common.crexx"
                "${CMAKE_CURRENT_SOURCE_DIR}/graph/tests/test_rxbuild_graph.crexx"
        VERBATIM)
    add_custom_target(rxbuild_graph_rexx_test_bin
        DEPENDS "${_crexx_rxgraph_test_rxbin}" "${_crexx_rxgraph_test_common_rxbin}")
    add_test(NAME rxbuild_graph_rexx
        COMMAND ${CREXX_RXVM_EXECUTABLE} --no-autoload
                "${_crexx_rxgraph_test_rxbin}"
                "${_crexx_rxgraph_test_common_rxbin}"
                "${CMAKE_BINARY_DIR}/bin/library.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
                "${CMAKE_BINARY_DIR}/bin/rx_hash.rxplugin"
                -a --rxbuild $<TARGET_FILE:rxbuild>
                   --crexx $<TARGET_FILE:crexx>
                   --source "${CMAKE_SOURCE_DIR}")
    set_tests_properties(rxbuild_graph_rexx PROPERTIES
        PASS_REGULAR_EXPRESSION "RXBUILD_REXX_TEST[|]PASS"
        LABELS "tools;rxbuild;essential" TIMEOUT 0 RUN_SERIAL TRUE
        CREXX_PREP_TARGETS "rxbuild_graph_rexx_test_bin;rxbuild;crexx;${CREXX_DEFAULT_VM_TARGET};rxc;rxas;rxlink;rxcpack;library;compiler_exit_bin;classlib;rxfnsl")

    crexx_developer_test_runtime()
    add_test(NAME rxbuild_graph
        COMMAND "${CREXX_NODE}" ${CMAKE_CURRENT_SOURCE_DIR}/graph/tests/check-graph-build.cjs
                --rxbuild $<TARGET_FILE:rxbuild>
                --source "${CMAKE_SOURCE_DIR}")
    # Both graph suites run a series of nested builds. Full toolchain
    # dependency scans can exceed three minutes even on Release runners.
    set_tests_properties(rxbuild_graph PROPERTIES
        LABELS "tools;rxbuild;essential" TIMEOUT 0 RUN_SERIAL TRUE
        CREXX_PREP_TARGETS "rxbuild;crexx;${CREXX_DEFAULT_VM_TARGET}")
    add_test(NAME rxbuild_graph_complex
        COMMAND "${CREXX_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-cases.cjs" --case complex
                --rxbuild $<TARGET_FILE:rxbuild>
                --source "${CMAKE_SOURCE_DIR}")
    set_tests_properties(rxbuild_graph_complex PROPERTIES
        LABELS "tools;rxbuild" TIMEOUT 0 RUN_SERIAL TRUE
        CREXX_PREP_TARGETS "rxbuild;crexx;${CREXX_DEFAULT_VM_TARGET}")
    add_test(NAME rxbuild_graph_groups
        COMMAND "${CREXX_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-cases.cjs" --case groups
                --rxbuild $<TARGET_FILE:rxbuild>
                --source "${CMAKE_SOURCE_DIR}")
    set_tests_properties(rxbuild_graph_groups PROPERTIES
        LABELS "tools;rxbuild" TIMEOUT 0 RUN_SERIAL TRUE
        CREXX_PREP_TARGETS "rxbuild;crexx;${CREXX_DEFAULT_VM_TARGET}")
    add_test(NAME rxbuild_graph_command
        COMMAND "${CREXX_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-cases.cjs" --case command
                --rxbuild $<TARGET_FILE:rxbuild>
                --source "${CMAKE_SOURCE_DIR}")
    set_tests_properties(rxbuild_graph_command PROPERTIES
        LABELS "tools;rxbuild" TIMEOUT 0 RUN_SERIAL TRUE
        CREXX_PREP_TARGETS "rxbuild;crexx;${CREXX_DEFAULT_VM_TARGET}")
    add_test(NAME rxbuild_graph_policy
        COMMAND "${CREXX_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-cases.cjs" --case policy
                --rxbuild $<TARGET_FILE:rxbuild>
                --source "${CMAKE_SOURCE_DIR}")
    set_tests_properties(rxbuild_graph_policy PROPERTIES
        LABELS "tools;rxbuild" TIMEOUT 0 RUN_SERIAL TRUE
        CREXX_PREP_TARGETS "rxbuild;crexx;${CREXX_DEFAULT_VM_TARGET}")

    # Collect preparation targets and fixture requirements for both readers.
    crexx_finalize_directory_qa_tiers()
endif()
