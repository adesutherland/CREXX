cmake_minimum_required(VERSION 3.24)
project(tests C)

include(${CMAKE_SOURCE_DIR}/cmake/CrexxTestModes.cmake)
include(${CMAKE_SOURCE_DIR}/cmake/CrexxSmokeTests.cmake)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_subdirectory(native_signals)
add_subdirectory(levelb)
add_subdirectory(benchmarks)
crexx_fixture_exit_imports(rexx_fixture_exits _test_exit_root _test_exit_deps)
add_subdirectory(performance)
add_subdirectory(reference_iterators)
add_subdirectory(rxpa)
add_subdirectory(autoload)

set(CMAKE_C_STANDARD 90)

enable_testing()

add_test(
        NAME crexx_expected_failure_contract
        COMMAND ${CMAKE_COMMAND}
                -DASSERTIONS_MODULE=${CMAKE_SOURCE_DIR}/cmake/CrexxTestAssertions.cmake
                -DWORKING_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/expected_failure_contract
                -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/expected_failure_contract.cmake
)
set_tests_properties(crexx_expected_failure_contract PROPERTIES LABELS "cmake;negative")

set(RXAS_OPTIMIZER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/rxas_optimizer)

# Serialize the nested assembler and disassembler check.
add_test(NAME rxas_label_cycles
        COMMAND ${CMAKE_COMMAND}
            -DRXAS=$<TARGET_FILE:rxas>
            -DRXDAS=$<TARGET_FILE:rxdas>
            -DRXVM=${CREXX_RXVM_EXECUTABLE}
            -DWORKING_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/rxas_optimizer/label_cycles
            -P ${RXAS_OPTIMIZER_DIR}/label_cycles.cmake)
set_tests_properties(rxas_label_cycles PROPERTIES
        LABELS "rxas;optimizer;backpatch"
        RUN_SERIAL TRUE TIMEOUT 0
        CREXX_PREP_TARGETS "rxas;rxdas;rxvm")

add_executable(test_rxinteger_contract test_rxinteger_contract.c)
target_include_directories(test_rxinteger_contract PRIVATE
        ../platform ../interpreter ../rxpa ../binutils/include ${CMAKE_BINARY_DIR}/generated)
target_link_libraries(test_rxinteger_contract PRIVATE platform)
add_test(NAME rxinteger_contract COMMAND test_rxinteger_contract)
set_tests_properties(rxinteger_contract PROPERTIES LABELS "integer;abi;platform")

add_custom_target(rxas_optimizer_test_prereqs ALL
        DEPENDS rxas rxdas)

add_executable(test_rxop_metadata
        test_rxop_metadata.c
        ../binutils/include/opdata.c
        ../binutils/rxopmeta.c)
target_include_directories(test_rxop_metadata PRIVATE ../binutils/include)
add_test(NAME rxas_optimizer_metadata COMMAND test_rxop_metadata)
set_tests_properties(rxas_optimizer_metadata PROPERTIES LABELS "rxas;optimizer;metadata")

function(crexx_add_rxas_optimizer_check NAME SOURCE CASE)
    set(options)
    set(oneValueArgs)
    set(multiValueArgs RXAS_FLAGS)
    cmake_parse_arguments(CREXX "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if(CREXX_RXAS_FLAGS)
        string(JOIN ";" _rxas_optimizer_flags ${CREXX_RXAS_FLAGS})
    else()
        set(_rxas_optimizer_flags "")
    endif()

    set(_vms "-DRXBVM=$<TARGET_FILE:rxbvm>")
    if(TARGET rxtvm)
        list(APPEND _vms "-DRXTVM=$<TARGET_FILE:rxtvm>")
    endif()
    add_test(
            NAME rxas_optimizer_${NAME}
            COMMAND ${CMAKE_COMMAND}
            -DRXAS=$<TARGET_FILE:rxas>
            -DRXDAS=$<TARGET_FILE:rxdas>
            ${_vms}
            -DSOURCE=${RXAS_OPTIMIZER_DIR}/${SOURCE}
            -DWORKING_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/rxas_optimizer
            -DCASE=${CASE}
            "-DRXAS_FLAGS=${_rxas_optimizer_flags}"
            -P ${RXAS_OPTIMIZER_DIR}/check_optimizer.cmake
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    )
    set_tests_properties(rxas_optimizer_${NAME} PROPERTIES LABELS "rxas;optimizer")
    crexx_register_test_prep_targets(TESTS rxas_optimizer_${NAME} TARGETS rxas rxdas rxbvm)
    if(TARGET rxtvm)
        crexx_register_test_prep_targets(TESTS rxas_optimizer_${NAME} TARGETS rxtvm)
    endif()
endfunction()

crexx_add_rxas_optimizer_check(fixed_registers_opt fixed_registers.rxas fixed_registers_opt)
crexx_add_rxas_optimizer_check(fixed_registers_noopt fixed_registers.rxas fixed_registers_noopt RXAS_FLAGS -n)
crexx_add_rxas_optimizer_check(compare_branch compare_branch.rxas compare_branch RXAS_FLAGS -d)
crexx_add_rxas_optimizer_check(compare_branch_noopt compare_branch.rxas compare_branch_noopt RXAS_FLAGS -n)
crexx_add_rxas_optimizer_check(semantic_batch_flow semantic_batch_flow.rxas semantic_batch_flow RXAS_FLAGS -d)
crexx_add_rxas_optimizer_check(joined_key_private_local joined_key_private_local.rxas joined_key_private_local RXAS_FLAGS -d)
crexx_add_rxas_optimizer_check(joined_key_private_local_noopt joined_key_private_local.rxas joined_key_private_local_noopt RXAS_FLAGS -n)
crexx_add_rxas_optimizer_check(joined_key_fixed_point_private_local joined_key_fixed_point_private_local.rxas joined_key_fixed_point_private_local RXAS_FLAGS -d)
# Exercise both interpreter dispatch modes on the handwritten frame aliases.
set(_alias_vms "-DRXBVM=$<TARGET_FILE:rxbvm>")
if(TARGET rxtvm)
    list(APPEND _alias_vms "-DRXTVM=$<TARGET_FILE:rxtvm>")
endif()
add_test(NAME rxas_optimizer_alias_frame
    COMMAND ${CMAKE_COMMAND} "-DRXAS=$<TARGET_FILE:rxas>" "-DRXDAS=$<TARGET_FILE:rxdas>"
      ${_alias_vms}
      "-DSOURCE=${RXAS_OPTIMIZER_DIR}/fast_alias_frame.rxas"
      "-DWORKING_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/rxas_optimizer"
      -DCASE=fast_alias_frame -P "${RXAS_OPTIMIZER_DIR}/check_optimizer.cmake")
set_tests_properties(rxas_optimizer_alias_frame PROPERTIES
    TIMEOUT 0 LABELS "rxas;optimizer;runtime;regression")
crexx_register_test_prep_targets(TESTS rxas_optimizer_alias_frame TARGETS rxas rxdas rxbvm)
if(TARGET rxtvm)
    crexx_register_test_prep_targets(TESTS rxas_optimizer_alias_frame TARGETS rxtvm)
endif()
crexx_add_rxas_optimizer_check(string_literal_reuse string_literal_reuse.rxas string_literal_reuse RXAS_FLAGS -d)
crexx_add_rxas_optimizer_check(string_literal_reuse_noopt string_literal_reuse.rxas string_literal_reuse_noopt RXAS_FLAGS -n)
crexx_add_rxas_optimizer_check(local_single_use_copy local_single_use_copy.rxas local_single_use_copy RXAS_FLAGS -d)
crexx_add_rxas_optimizer_check(branch_thread_flow branch_thread_flow.rxas branch_thread_flow RXAS_FLAGS -d)
crexx_add_rxas_optimizer_check(branch_thread_flow_noopt branch_thread_flow.rxas branch_thread_flow_noopt RXAS_FLAGS -n)
crexx_add_rxas_optimizer_check(unreachable_metadata_epoch unreachable_metadata_epoch.rxas unreachable_metadata_epoch RXAS_FLAGS -d)
crexx_add_rxas_optimizer_check(duplicate_link_read duplicate_link_read.rxas duplicate_link_read)
crexx_add_rxas_optimizer_check(duplicate_link_read_meta_relevant duplicate_link_read_meta_relevant.rxas duplicate_link_read_meta_relevant)
crexx_add_rxas_optimizer_check(duplicate_link_read_meta_unrelated duplicate_link_read_meta_unrelated.rxas duplicate_link_read_meta_unrelated)
crexx_add_rxas_optimizer_check(duplicate_link_read_trace_relevant duplicate_link_read_trace_relevant.rxas duplicate_link_read_trace_relevant)
crexx_add_rxas_optimizer_check(duplicate_link_read_trace_unrelated duplicate_link_read_trace_unrelated.rxas duplicate_link_read_trace_unrelated)
crexx_add_rxas_optimizer_check(duplicate_link_read_bcopy duplicate_link_read_bcopy.rxas duplicate_link_read_bcopy)
crexx_add_rxas_optimizer_check(duplicate_link_read_copy_families duplicate_link_read_copy_families.rxas duplicate_link_read_copy_families)
crexx_add_rxas_optimizer_check(duplicate_link_read_source_changed duplicate_link_read_source_changed.rxas duplicate_link_read_source_changed)
crexx_add_rxas_optimizer_check(duplicate_link_read_detached_changed duplicate_link_read_detached_changed.rxas duplicate_link_read_detached_changed)
crexx_add_rxas_optimizer_check(duplicate_link_read_call_alias duplicate_link_read_call_alias.rxas duplicate_link_read_call_alias)
crexx_add_rxas_optimizer_check(duplicate_link_read_divergent_phi duplicate_link_read_divergent_phi.rxas duplicate_link_read_divergent_phi)
crexx_add_rxas_optimizer_check(duplicate_linkattr_read duplicate_linkattr_read.rxas duplicate_linkattr_read)
crexx_add_rxas_optimizer_check(duplicate_linkattr_read_bcopy duplicate_linkattr_read_bcopy.rxas duplicate_linkattr_read_bcopy)
crexx_add_rxas_optimizer_check(duplicate_linkattr_read_copy_families duplicate_linkattr_read_copy_families.rxas duplicate_linkattr_read_copy_families)
crexx_add_rxas_optimizer_check(duplicate_linkattr_different duplicate_linkattr_different.rxas duplicate_linkattr_different)
crexx_add_rxas_optimizer_check(duplicate_linkattr_count_changed duplicate_linkattr_count_changed.rxas duplicate_linkattr_count_changed)
crexx_add_rxas_optimizer_check(duplicate_linkattr_unproved_signal duplicate_linkattr_unproved_signal.rxas duplicate_linkattr_unproved_signal)
crexx_add_rxas_optimizer_check(duplicate_linkattr_source_changed duplicate_linkattr_source_changed.rxas duplicate_linkattr_source_changed)
crexx_add_rxas_optimizer_check(duplicate_linkattr_owner_alias duplicate_linkattr_owner_alias.rxas duplicate_linkattr_owner_alias)
crexx_add_rxas_optimizer_check(duplicate_linkattr_owner_different duplicate_linkattr_owner_different.rxas duplicate_linkattr_owner_different)
crexx_add_rxas_optimizer_check(whole_procedure_flow whole_procedure_flow.rxas whole_procedure_flow)
crexx_add_rxas_optimizer_check(whole_procedure_flow_noopt whole_procedure_flow.rxas whole_procedure_flow_noopt RXAS_FLAGS -n)
crexx_add_rxas_optimizer_check(whole_procedure_panel whole_procedure_panel.rxas whole_procedure_panel)
crexx_add_rxas_optimizer_check(whole_procedure_panel_noopt whole_procedure_panel.rxas whole_procedure_panel_noopt RXAS_FLAGS -n)
crexx_add_rxas_optimizer_check(nr18_flow_harvest nr18_flow_harvest.rxas nr18_flow_harvest RXAS_FLAGS -d)
crexx_add_rxas_optimizer_check(nr18_flow_harvest_noopt nr18_flow_harvest.rxas nr18_flow_harvest_noopt RXAS_FLAGS -n)
crexx_add_rxas_optimizer_check(storage_identity_flow storage_identity_flow.rxas storage_identity_flow RXAS_FLAGS -d)
crexx_add_rxas_optimizer_check(attribute_reference_rebinding attribute_reference_rebinding.rxas attribute_reference_rebinding)
crexx_add_rxas_optimizer_check(redundant_itos_flow redundant_itos_flow.rxas redundant_itos_flow)
crexx_add_rxas_optimizer_check(redundant_itos_flow_noopt redundant_itos_flow.rxas redundant_itos_flow_noopt RXAS_FLAGS -n)
crexx_add_rxas_optimizer_check(redundant_xtoy_flow redundant_xtoy_flow.rxas redundant_xtoy_flow RXAS_FLAGS -d)
crexx_add_rxas_optimizer_check(redundant_xtoy_flow_noopt redundant_xtoy_flow.rxas redundant_xtoy_flow_noopt RXAS_FLAGS -n)
crexx_add_rxas_optimizer_check(copied_xtoy_component_placement copied_xtoy_component_placement.rxas copied_xtoy_component_placement RXAS_FLAGS -d)
crexx_add_rxas_optimizer_check(copied_xtoy_component_placement_noopt copied_xtoy_component_placement.rxas copied_xtoy_component_placement_noopt RXAS_FLAGS -n)
crexx_add_rxas_optimizer_check(redundant_constant_flow redundant_constant_flow.rxas redundant_constant_flow RXAS_FLAGS -d)
crexx_add_rxas_optimizer_check(redundant_constant_flow_noopt redundant_constant_flow.rxas redundant_constant_flow_noopt RXAS_FLAGS -n)
crexx_add_rxas_optimizer_check(redundant_absent_flow redundant_absent_flow.rxas redundant_absent_flow RXAS_FLAGS -d)
crexx_add_rxas_optimizer_check(redundant_absent_flow_noopt redundant_absent_flow.rxas redundant_absent_flow_noopt RXAS_FLAGS -n)
crexx_add_rxas_optimizer_check(redundant_self_copy_flow redundant_self_copy_flow.rxas redundant_self_copy_flow RXAS_FLAGS -d)
crexx_add_rxas_optimizer_check(redundant_self_copy_flow_noopt redundant_self_copy_flow.rxas redundant_self_copy_flow_noopt RXAS_FLAGS -n)
crexx_add_rxas_optimizer_check(successful_guard_flow successful_guard_flow.rxas successful_guard_flow RXAS_FLAGS -d)
crexx_add_rxas_optimizer_check(successful_guard_flow_noopt successful_guard_flow.rxas successful_guard_flow_noopt RXAS_FLAGS -n)
crexx_add_rxas_optimizer_check(dead_null_and_local_ref dead_null_and_local_ref.rxas dead_null_and_local_ref RXAS_FLAGS -d)
crexx_add_rxas_optimizer_check(dead_null_and_local_ref_noopt dead_null_and_local_ref.rxas dead_null_and_local_ref_noopt RXAS_FLAGS -n)

add_custom_target(joined_key_changed_runtime ALL)
crexx_add_rxas_opt_matrix(
        NAME joined_key_changed_runtime_rxvm
        SOURCE ${RXAS_OPTIMIZER_DIR}/joined_key_changed_runtime
        TARGET_GROUP joined_key_changed_runtime
        RUNNER rxvm
        DEPENDS ${RXAS_OPTIMIZER_DIR}/joined_key_changed_runtime.rxas rxas rxvm rxlink
        TEST_LABELS "rxas;optimizer;runtime"
)
foreach(_joined_key_mode IN ITEMS noopt opt)
    set_tests_properties(joined_key_changed_runtime_rxvm_${_joined_key_mode} PROPERTIES
            PASS_REGULAR_EXPRESSION "PASS: H01 changed-key runtime"
            FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
    )
endforeach()

add_custom_target(compare_live_callback_runtime ALL)
crexx_add_rxas_opt_matrix(
        NAME compare_live_callback_runtime_rxvm
        SOURCE ${RXAS_OPTIMIZER_DIR}/compare_live_callback_runtime
        TARGET_GROUP compare_live_callback_runtime
        RUNNER rxvm
        DEPENDS ${RXAS_OPTIMIZER_DIR}/compare_live_callback_runtime.rxas rxas rxvm rxlink
        TEST_LABELS "rxas;optimizer;runtime"
)
foreach(_compare_live_mode IN ITEMS noopt opt)
    set_tests_properties(compare_live_callback_runtime_rxvm_${_compare_live_mode} PROPERTIES
            PASS_REGULAR_EXPRESSION "PASS: live bool"
            FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
    )
endforeach()

add_custom_target(whole_procedure_runtime ALL)
foreach(_nr27_runner IN ITEMS rxvm)
    crexx_add_rxas_opt_matrix(
            NAME whole_procedure_runtime_${_nr27_runner}
            SOURCE ${RXAS_OPTIMIZER_DIR}/whole_procedure_runtime
            TARGET_GROUP whole_procedure_runtime
            RUNNER ${_nr27_runner}
            DEPENDS ${RXAS_OPTIMIZER_DIR}/whole_procedure_runtime.rxas rxas ${_nr27_runner} rxlink
            TEST_LABELS "rxas;optimizer;runtime"
    )
    foreach(_nr27_mode IN ITEMS noopt opt)
        set_tests_properties(whole_procedure_runtime_${_nr27_runner}_${_nr27_mode} PROPERTIES
                PASS_REGULAR_EXPRESSION "PASS: NR-27 whole-procedure runtime"
                FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
        )
    endforeach()
endforeach()

add_custom_target(nr18_flow_runtime ALL)
foreach(_nr18_runner IN ITEMS rxvm)
    crexx_add_rxas_opt_matrix(
            NAME nr18_flow_runtime_${_nr18_runner}
            SOURCE ${RXAS_OPTIMIZER_DIR}/nr18_flow_runtime
            TARGET_GROUP nr18_flow_runtime
            RUNNER ${_nr18_runner}
            DEPENDS ${RXAS_OPTIMIZER_DIR}/nr18_flow_runtime.rxas rxas ${_nr18_runner} rxlink
            TEST_LABELS "rxas;optimizer;runtime"
    )
    foreach(_nr18_mode IN ITEMS noopt opt)
        set_tests_properties(nr18_flow_runtime_${_nr18_runner}_${_nr18_mode} PROPERTIES
                PASS_REGULAR_EXPRESSION "PASS: NR-18 flow runtime"
                FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
        )
    endforeach()
endforeach()

add_custom_target(storage_identity_runtime ALL)
foreach(_c2e2_runner IN ITEMS rxvm)
    crexx_add_rxas_opt_matrix(
            NAME storage_identity_runtime_${_c2e2_runner}
            SOURCE ${RXAS_OPTIMIZER_DIR}/storage_identity_runtime
            TARGET_GROUP storage_identity_runtime
            RUNNER ${_c2e2_runner}
            DEPENDS ${RXAS_OPTIMIZER_DIR}/storage_identity_runtime.rxas rxas ${_c2e2_runner} rxlink
            TEST_LABELS "rxas;optimizer;runtime"
    )
    foreach(_c2e2_mode IN ITEMS noopt opt)
        set_tests_properties(storage_identity_runtime_${_c2e2_runner}_${_c2e2_mode} PROPERTIES
                PASS_REGULAR_EXPRESSION "PASS: C2-E2 storage identity runtime"
                FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
        )
    endforeach()
endforeach()

add_custom_target(entry_alias_runtime ALL)
crexx_add_rxas_opt_matrix(
        NAME entry_alias_runtime_rxvm
        SOURCE ${RXAS_OPTIMIZER_DIR}/entry_alias_runtime
        TARGET_GROUP entry_alias_runtime
        RUNNER rxvm
        DEPENDS ${RXAS_OPTIMIZER_DIR}/entry_alias_runtime.rxas rxas rxvm rxlink
        TEST_LABELS "rxas;optimizer;runtime;flow"
)
foreach(_entry_alias_mode IN ITEMS noopt opt)
    set_tests_properties(entry_alias_runtime_rxvm_${_entry_alias_mode} PROPERTIES
            PASS_REGULAR_EXPRESSION "PASS: incoming argument alias runtime"
            FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
    )
endforeach()

add_custom_target(redundant_itos_runtime ALL)
foreach(_perf3_10_runner IN ITEMS rxvm)
    crexx_add_rxas_opt_matrix(
            NAME redundant_itos_runtime_${_perf3_10_runner}
            SOURCE ${RXAS_OPTIMIZER_DIR}/redundant_itos_runtime
            TARGET_GROUP redundant_itos_runtime
            RUNNER ${_perf3_10_runner}
            DEPENDS ${RXAS_OPTIMIZER_DIR}/redundant_itos_runtime.rxas rxas ${_perf3_10_runner} rxlink
            TEST_LABELS "rxas;optimizer;runtime"
    )
    foreach(_perf3_10_mode IN ITEMS noopt opt)
        set_tests_properties(redundant_itos_runtime_${_perf3_10_runner}_${_perf3_10_mode} PROPERTIES
                PASS_REGULAR_EXPRESSION "PASS: PERF3-10 redundant ITOS runtime"
                FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
        )
    endforeach()
endforeach()

add_custom_target(signal_contract_runtime ALL)
foreach(_perf3_11_runner IN ITEMS rxvm)
    crexx_add_rxas_opt_matrix(
            NAME signal_contract_runtime_${_perf3_11_runner}
            SOURCE ${RXAS_OPTIMIZER_DIR}/signal_contract_runtime
            TARGET_GROUP signal_contract_runtime
            RUNNER ${_perf3_11_runner}
            DEPENDS ${RXAS_OPTIMIZER_DIR}/signal_contract_runtime.rxas rxas ${_perf3_11_runner} rxlink
            TEST_LABELS "rxas;optimizer;runtime;signal"
    )
    foreach(_perf3_11_mode IN ITEMS noopt opt)
        set_tests_properties(signal_contract_runtime_${_perf3_11_runner}_${_perf3_11_mode} PROPERTIES
                PASS_REGULAR_EXPRESSION "PASS: PERF3-11 signal contract runtime"
                FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
        )
    endforeach()
endforeach()

add_custom_target(copied_xtoy_component_placement_runtime ALL)
foreach(_perf3_12a_x1_runner IN ITEMS rxvm)
    crexx_add_rxas_opt_matrix(
            NAME copied_xtoy_component_placement_runtime_${_perf3_12a_x1_runner}
            SOURCE ${RXAS_OPTIMIZER_DIR}/copied_xtoy_component_placement_runtime
            TARGET_GROUP copied_xtoy_component_placement_runtime
            RUNNER ${_perf3_12a_x1_runner}
            DEPENDS ${RXAS_OPTIMIZER_DIR}/copied_xtoy_component_placement_runtime.rxas rxas ${_perf3_12a_x1_runner} rxlink
            TEST_LABELS "rxas;optimizer;runtime;flow"
    )
    foreach(_perf3_12a_x1_mode IN ITEMS noopt opt)
        set_tests_properties(copied_xtoy_component_placement_runtime_${_perf3_12a_x1_runner}_${_perf3_12a_x1_mode} PROPERTIES
                PASS_REGULAR_EXPRESSION "PASS: PERF3-12A X1 component placement runtime"
                FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
        )
    endforeach()
endforeach()

add_custom_target(branch_thread_runtime ALL)
foreach(_k05_runner IN ITEMS rxvm)
    crexx_add_rxas_opt_matrix(
            NAME branch_thread_runtime_${_k05_runner}
            SOURCE ${RXAS_OPTIMIZER_DIR}/branch_thread_runtime
            TARGET_GROUP branch_thread_runtime
            RUNNER ${_k05_runner}
            DEPENDS ${RXAS_OPTIMIZER_DIR}/branch_thread_runtime.rxas rxas ${_k05_runner} rxlink
            TEST_LABELS "rxas;optimizer;runtime;flow"
    )
    foreach(_k05_mode IN ITEMS noopt opt)
        set_tests_properties(branch_thread_runtime_${_k05_runner}_${_k05_mode} PROPERTIES
                PASS_REGULAR_EXPRESSION "PASS: K05 branch-thread runtime"
                FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
        )
    endforeach()
endforeach()

crexx_label_smoke_tests(
        rxas_optimizer_redundant_self_copy_flow
        PREP_TARGETS rxas_optimizer_test_prereqs)

add_custom_target(linked_opt_sweep
        COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure
                -L linked_opt
                --label-exclude "^performance-measurement$"
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
        DEPENDS crexx rxlink
        USES_TERMINAL
        VERBATIM
        COMMENT "Running linked opt-runtime coverage through CTest"
)

# SAN-002: retain the two allocator-poisoning manifestations as minimal Level B
# cases under both concrete dispatch VMs and both optimized image modes.
set(_san002_runners rxbvm)
set(_san002_tools)
set(_san002_root "${_test_exit_root}")
set(_san002_deps ${_test_exit_deps} rxlink)
set(_san002_library "${CMAKE_BINARY_DIR}/bin/library")
if(CREXX_QA_OWNERS AND TARGET crexx-host-rxlink)
  # Keep the optimized runtime link, using the same verified ordinary host
  # that prepared the inputs. Both VM executables remain local.
  set(_san002_tools HOST_LINKER)
  if(CREXX_QA_PROVIDER_SHA256)
    # The provider pair passed the host byte-identity check. Stage it in a
    # private fixture so other tests still own the ordinary product library.
    list(APPEND _san002_tools COMPILER_TARGET crexx-host-rxc ASSEMBLER_TARGET crexx-host-rxas)
    set(_san002_root "${CMAKE_CURRENT_BINARY_DIR}/imports/san002")
    set(_san002_library "${_san002_root}/library")
    set(_san002_deps "${_san002_library}.rxbin" "${_san002_root}/rxcexits.rxbin")
    set(_san002_inputs "${CREXX_QA_PROVIDER_BYTECODE}/bin/library.rxbin" "${CREXX_QA_PROVIDER_BYTECODE}/bin/rxcexits.rxbin")
    crexx_add_fixture_command(OUTPUT ${_san002_deps}
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${_san002_root}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${_san002_inputs} "${_san002_root}"
            DEPENDS ${_san002_inputs} VERBATIM)
  endif()
endif()
if(TARGET rxtvm)
  list(APPEND _san002_runners rxtvm)
endif()
foreach(_san002_case IN ITEMS concat_after_wide_decimal wide_decimal_extract)
  set(_san002_target "san002_${_san002_case}")
  set(_san002_source
          "${CMAKE_CURRENT_SOURCE_DIR}/sanitizers/${_san002_target}.crexx")
  if(_san002_case STREQUAL "concat_after_wide_decimal")
    set(_san002_output "PASS: SAN-002 concat after wide decimal")
  else()
    set(_san002_output "PASS: SAN-002 wide decimal extract")
  endif()
  add_custom_target("${_san002_target}")
  foreach(_san002_runner IN LISTS _san002_runners)
    crexx_add_rexx_opt_matrix(
            ${_san002_tools}
            NAME "${_san002_target}_${_san002_runner}"
            SOURCE "${_san002_source}"
            TARGET_GROUP "${_san002_target}"
            RUNNER "${_san002_runner}"
            IMPORT_PATHS "${_san002_root}"
            RXC_FLAGS --no-exe-import
            DEPENDS ${_san002_deps} "${_san002_runner}"
            RUNTIME_ARGS "${_san002_library}"
            TEST_LABELS
              "sanitizer;san-002;interpreter;${_san002_runner}"
            REQUIRED_OUTPUT_REGEX "${_san002_output}"
            FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")
  endforeach()
endforeach()

set(ASMTESTBINS ascommon.rxbin asutf.rxbin)
set(REXXTESTBINS basic.rxbin levelbfunc.rxbin)

unset(_prev_dependency) # Clear the previous dependency (just in case)
foreach(_binfile ${ASMTESTBINS})
  get_filename_component(_basename ${_binfile} NAME_WE)
  add_custom_target(${_basename} ALL)
  crexx_add_rxas_opt_matrix(
          NAME ${_basename}
          SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/${_basename}
          TARGET_GROUP ${_basename}
          DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${_basename}.rxas library compiler_exit_bin ${_prev_dependency}
  )
  set(_prev_dependency ${_basename}_noopt_artifact ${_basename}_opt_artifact)
endforeach()

foreach(_binfile ${REXXTESTBINS})
   get_filename_component(_basename ${_binfile} NAME_WE)
   add_custom_target(${_basename} ALL)
   crexx_add_rexx_opt_matrix(
           NAME ${_basename}
           SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/${_basename}.crexx
           TARGET_GROUP ${_basename}
           IMPORT_PATHS "${_test_exit_root}"
           RXC_FLAGS --no-exe-import
           DEPENDS ${_test_exit_deps} ${_prev_dependency}
   )
   set(_prev_dependency ${_basename}_noopt_artifact ${_basename}_opt_artifact)
endforeach()


set_tests_properties(crexx_expected_failure_contract PROPERTIES CREXX_PREP_NONE TRUE)

# Native owners must be known before their executables exist.
crexx_register_test_prep_targets(TESTS rxinteger_contract TARGETS test_rxinteger_contract)

if(BUILD_TESTING)
    add_subdirectory("${CMAKE_SOURCE_DIR}/assembler/tests" assembler-boot)
endif()
crexx_finalize_directory_qa_tiers()

# Repository ownership and package composition: pure-Rexx checks run on Stage-0
# rxbvm without Node.js or Python. The install test serializes writes to the CMake install manifest.
crexx_ensure_qa_bootstrap_launcher(_crexx_repo_qa_boot_exe)
set(_crexx_repo_qa_env "CREXX_STAGE0_BUILD_DIR=${CMAKE_BINARY_DIR};CREXX_REPO_ROOT=${CMAKE_SOURCE_DIR}")
if(CREXX_PORTABLE_BUNDLE AND CMAKE_BUILD_TYPE STREQUAL "Release")
    list(APPEND _crexx_repo_qa_env "CREXX_PORTABLE_RUNTIME=${CMAKE_BINARY_DIR}" "CREXX_PORTABLE_ROOT=${CREXX_PORTABLE_BUNDLE}")
endif()
if(CREXX_BOOTSTRAP_DIR)
    list(APPEND _crexx_repo_qa_env "CREXX_BOOTSTRAP_DIR=${CREXX_BOOTSTRAP_DIR}")
endif()
set(_crexx_repo_qa_prep "")
if(NOT CREXX_QA_RXVM_ONLY)
    foreach(_stage0_dep IN ITEMS rxbvm rxc-boot rxas-boot rxpa-contract library-unlinked fs _hash)
        if(TARGET ${_stage0_dep})
            list(APPEND _crexx_repo_qa_prep "${_stage0_dep}")
        endif()
    endforeach()
endif()
find_program(CREXX_NINJA_EXECUTABLE ninja)
if(CREXX_NINJA_EXECUTABLE AND TARGET crexx-import-image AND UNIX)
    add_test(NAME incremental_build_graph
        COMMAND "${CMAKE_COMMAND}" "-DNINJA=${CREXX_NINJA_EXECUTABLE}"
            "-DRXC=$<TARGET_FILE:rxc>" "-DRXAS=$<TARGET_FILE:rxas>"
            "-DRXDAS=$<TARGET_FILE:rxdas>"
            "-DRXLINK=$<TARGET_FILE:rxlink>" "-DRXBVM=$<TARGET_FILE:rxbvm>"
            "-DPROJECTOR=$<TARGET_FILE:crexx-import-image>" "-DRUNTIME=${CMAKE_BINARY_DIR}/bin"
            "-DVERSION_FILE=${CMAKE_BINARY_DIR}/generated/VERSION"
            -P "${CMAKE_SOURCE_DIR}/cmake/tests/incremental/run.cmake")
    set_tests_properties(incremental_build_graph PROPERTIES LABELS "cmake;build-graph;regression"
        TIMEOUT 0 CREXX_PREP_TARGETS "rxc;rxas;rxlink;rxdas;rxbvm;crexx-import-image;library;compiler_exit_bin")
endif()
add_test(NAME repository_source_hygiene
    COMMAND "${_crexx_repo_qa_boot_exe}" "${CMAKE_SOURCE_DIR}/scripts/check_source_hygiene.crexx")
add_test(NAME repository_cleanup_contracts
    COMMAND "${_crexx_repo_qa_boot_exe}" "${CMAKE_SOURCE_DIR}/scripts/tests/test_cleanup_contracts.crexx")
set(_product_install_inventory_bytecode
    rxfnsl-analysis
    rxfnsl-rxas
    rxfnsl-rxas-assemble
    rxfnsl-execute)
if(TARGET rxunicode_core)
    list(APPEND _product_install_inventory_bytecode rxunicode-core)
endif()
string(JOIN ";" _product_install_inventory_bytecode_arg ${_product_install_inventory_bytecode})
add_test(NAME product_install_inventory
    COMMAND ${CMAKE_COMMAND}
        -DBUILD=${CMAKE_BINARY_DIR}
        "-DEXPECT_BYTECODE=${_product_install_inventory_bytecode_arg}"
        -P ${CMAKE_SOURCE_DIR}/scripts/tests/check_install_inventory.cmake)
set_tests_properties(repository_source_hygiene repository_cleanup_contracts
    PROPERTIES LABELS "repository;cmake;rexx" TIMEOUT 0
    ENVIRONMENT "${_crexx_repo_qa_env}")
if(_crexx_repo_qa_prep)
    set_tests_properties(repository_source_hygiene repository_cleanup_contracts
        PROPERTIES CREXX_PREP_TARGETS "${_crexx_repo_qa_prep}")
else()
    set_tests_properties(repository_source_hygiene repository_cleanup_contracts
        PROPERTIES CREXX_PREP_NONE TRUE)
endif()
set_tests_properties(product_install_inventory PROPERTIES
    LABELS "packaging;cmake" RUN_SERIAL TRUE TIMEOUT 0
    CREXX_PREP_TARGETS "stage-product")
