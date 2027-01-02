include_guard(GLOBAL)

# Component drivers are ordinary Rexx programs. Compile each module once,
# keep it outside bin and give the VM only its declared inputs. The few
# controllers using concurrent tasks also need the Level G runtime.
set(CREXX_QA_DRIVERS "${CMAKE_BINARY_DIR}/qa-drivers")
set(_qa_bin "${CMAKE_BINARY_DIR}/bin")
crexx_add_import_root(qa_driver_imports
    DIRECTORY "${CREXX_QA_DRIVERS}/imports" OUTPUT_VARIABLE _qa_imports
    FILES "${_qa_bin}/library.rxbin" "${_qa_bin}/rxcexits.rxbin"
        "${_qa_bin}/rxfs.rxplugin" "${_qa_bin}/rx_hash.rxplugin" "${_qa_bin}/rxplatform.rxplugin"
    DEPENDS library compiler_exit_bin fs _hash _platform)
crexx_add_import_root(qa_driver_g_imports
    DIRECTORY "${CREXX_QA_DRIVERS}/imports-g" OUTPUT_VARIABLE _qa_g_imports
    FILES "${_qa_bin}/classlib.rxbin" "${_qa_bin}/rxfnsg.rxbin"
    DEPENDS classlib rxfnsg)

function(crexx_qa_driver source)
    cmake_parse_arguments(DRIVER "LEVEL_G" "" "USES" ${ARGN})
    get_filename_component(name "${source}" NAME_WE)
    set(stem "${CREXX_QA_DRIVERS}/${name}")
    set(imports -i "${CREXX_QA_DRIVERS}/imports")
    set(deps qa_driver_imports ${_qa_imports})
    set(modules)
    if(NOT name STREQUAL "qa_common")
        list(APPEND DRIVER_USES qa_common)
    endif()
    foreach(helper IN LISTS DRIVER_USES)
        list(APPEND imports -i "${CREXX_QA_DRIVERS}/${helper}")
        list(APPEND modules "${CREXX_QA_DRIVERS}/${helper}/${helper}.rxbin")
    endforeach()
    if(DRIVER_LEVEL_G)
        list(APPEND imports -i "${CREXX_QA_DRIVERS}/imports-g")
        list(APPEND deps qa_driver_g_imports ${_qa_g_imports})
        list(APPEND modules "${_qa_bin}/classlib.rxbin" "${_qa_bin}/rxfnsg.rxbin")
    endif()
    # A sealed driver needs only its runtime modules. Its import projections,
    # intermediate assembly and compiler belong exclusively to the donor.
    if(CREXX_QA_FIXTURE_TREE)
        crexx_add_fixture_command(OUTPUT "${stem}/${name}.rxbin"
            DEPENDS ${modules} VERBATIM)
    else()
        crexx_add_fixture_command(OUTPUT "${stem}/${name}.rxbin"
            BYPRODUCTS "${stem}/${name}.rxas"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${stem}"
            COMMAND $<TARGET_FILE:rxc> --no-exe-import ${imports}
                -o "${stem}/${name}" "${CMAKE_SOURCE_DIR}/${source}"
            COMMAND $<TARGET_FILE:rxas-boot> -o "${stem}/${name}" "${stem}/${name}"
            DEPENDS rxc rxas-boot ${deps} ${modules} "${CMAKE_SOURCE_DIR}/${source}"
            VERBATIM)
    endif()
    add_custom_target(qa-driver-${name} DEPENDS "${stem}/${name}.rxbin" rxbvm library fs _hash _platform)
    set(qa_${name} "${CMAKE_COMMAND}" -E env "CREXX_REPO_ROOT=${CMAKE_SOURCE_DIR}"
        "$<TARGET_FILE:rxbvm>" --no-autoload "${stem}/${name}.rxbin" ${modules}
        "${_qa_bin}/library.rxbin" "$<TARGET_FILE:fs>" "$<TARGET_FILE:_hash>"
        "$<TARGET_FILE:_platform>" -a PARENT_SCOPE)
endfunction()

function(crexx_add_driver_test name driver)
    add_test(NAME "${name}" COMMAND ${qa_${driver}} ${ARGN})
    set_property(TEST "${name}" PROPERTY CREXX_QA_DRIVER "qa-driver-${driver}")
endfunction()

crexx_qa_driver(scripts/lib/qa_common.crexx)
crexx_qa_driver(preprocessor/tests/rxpp_command_pcl.crexx)
crexx_qa_driver(preprocessor/tests/rxpp_srcmap.crexx)
crexx_qa_driver(scripts/lib/qa_plan.crexx)
crexx_qa_driver(tools/qa_workspace.crexx USES qa_plan)
crexx_qa_driver(compiler/tests/classic_clock_contract.crexx USES contract_fixture)
crexx_qa_driver(compiler/tests/classic_expression_contract.crexx USES contract_fixture)
crexx_qa_driver(compiler/tests/classic_frontend_parity.crexx)
crexx_qa_driver(compiler/tests/classic_unicode_contract.crexx USES contract_fixture)
crexx_qa_driver(compiler/tests/compiler_rxas_checks.crexx)
crexx_qa_driver(compiler/tests/compiler_smoke.crexx)
crexx_qa_driver(compiler/tests/trace_stem_sugar.crexx)
crexx_qa_driver(compiler/tests/compiler_load_failures.crexx)
crexx_qa_driver(compiler/tests/contract_fixture.crexx)
crexx_qa_driver(compiler/tests/contract_fixture_contract.crexx USES contract_fixture)
crexx_qa_driver(compiler/tests/levelc_bif_reference_audit.crexx USES contract_fixture)
crexx_qa_driver(compiler/tests/levelc_calls.crexx USES contract_fixture)
crexx_qa_driver(compiler/tests/source_data_contract.crexx USES contract_fixture)
crexx_qa_driver(driver/tests/crexx_driver_output_lock.crexx LEVEL_G)
crexx_qa_driver(driver/tests/crexx_single_program.crexx USES qa_workspace qa_plan)
crexx_qa_driver(interpreter/tests/jit_aot_fixtures.crexx)
crexx_qa_driver(interpreter/rxnano/tests/test_rxnano_parity.crexx USES jit_aot_fixtures)
crexx_qa_driver(interpreter/rxnano/tests/test_rxnano_decimal_backends.crexx USES jit_aot_fixtures)
crexx_qa_driver(interpreter/rxnano/tests/test_rxnano_forge_parity.crexx USES jit_aot_fixtures)
crexx_qa_driver(interpreter/tests/test_rxlean_graceful_caps.crexx USES jit_aot_fixtures)
crexx_qa_driver(interpreter/tests/test_rxvm_copy_cow_and_bytecopy.crexx USES jit_aot_fixtures)
crexx_qa_driver(interpreter/tests/test_rxvm_decimal_regression_pack.crexx USES jit_aot_fixtures)
crexx_qa_driver(interpreter/tests/test_rxvm_dispatch_coverage.crexx USES jit_aot_fixtures)
crexx_qa_driver(interpreter/tests/test_rxvm_jit_aot.crexx USES jit_aot_fixtures)
crexx_qa_driver(interpreter/tests/test_rxvm_rfam_p0.crexx USES jit_aot_fixtures)
crexx_qa_driver(interpreter/tests/test_rxvm_safety_panics.crexx USES jit_aot_fixtures)
crexx_qa_driver(langtools/tests/check_bootstrap_build.crexx)
crexx_qa_driver(langtools/tests/check_borrowed_rxas.crexx)
crexx_qa_driver(langtools/tests/check_ir_flow_rxas.crexx)
crexx_qa_driver(langtools/tests/check_layout.crexx)
crexx_qa_driver(langtools/tests/check_lexical_reuse.crexx USES qa_workspace qa_plan)
crexx_qa_driver(langtools/tests/check_tinyexpr.crexx USES qa_workspace qa_plan)
crexx_qa_driver(langtools/tests/library/check_llrxgraph.crexx USES qa_workspace qa_plan)
crexx_qa_driver(lib/plugins/globalv/tests/globalv_lock_test.crexx LEVEL_G)
crexx_qa_driver(lib/rxfnsb/unicode/tests/check_classic_import_build.crexx)
crexx_qa_driver(lib/rxfnsb/unicode/tests/check_classic_provider.crexx)
crexx_qa_driver(lib/rxfnsb/unicode/tests/check_public_metadata.crexx)
crexx_qa_driver(lib/rxfnsc/tests_functional/check_classic_parse_relays.crexx)
crexx_qa_driver(lib/rxfnsg/tests_functional/check_http_accept.crexx)
crexx_qa_driver(lib/ui/contracts/CheckClient.crexx)
crexx_qa_driver(platform/tests/check_text_selectors.crexx)
crexx_qa_driver(platform/tests/cms_text.crexx)
crexx_qa_driver(platform/tests/console_signals.crexx)
crexx_qa_driver(tests/native-inference/common_driver_run.crexx LEVEL_G USES http_driver_fixture)
crexx_qa_driver(tests/native-inference/http_driver_fixture.crexx LEVEL_G)
crexx_qa_driver(tools/rxbuild/graph/tests/check_graph_build.crexx)
crexx_qa_driver(tools/rxbuild/tests/check_cases.crexx)
crexx_qa_driver(tools/rxbuild/tests/check_demo_build.crexx)
crexx_qa_driver(examples/ui/rag-query/test_rag_effects.crexx)
crexx_qa_driver(examples/ui/text-inspector/test_protocol.crexx)
crexx_qa_driver(tests/rxpa/provider-package-copy/check.crexx)
