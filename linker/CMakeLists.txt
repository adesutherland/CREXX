cmake_minimum_required(VERSION 3.24)

project(Linker C)

set(CMAKE_C_STANDARD 99)
include(${CMAKE_SOURCE_DIR}/cmake/CrexxSmokeTests.cmake)
include(${CMAKE_SOURCE_DIR}/cmake/CrexxConcurrencyTests.cmake)

add_library(rxlink_main_object OBJECT rxlinkmain.c)
add_executable(rxlink $<TARGET_OBJECTS:rxlink_main_object>
        rxlink_inline_service.c rxlink_inline_service.h
        rxlink_prepared_inline.c rxlink_prepared_inline.h
        ../binutils/include/rxbin.h ../binutils/include/rxsignature.h)
target_link_libraries(rxlink rxdaslib rxvml)
# Narrow research adapter; the shared Level L owners perform all analysis.
add_executable(llrxaspost-image EXCLUDE_FROM_ALL rxlink_post_image.c)
target_link_libraries(llrxaspost-image PRIVATE rxdaslib)
set_target_properties(llrxaspost-image PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
include("${CMAKE_SOURCE_DIR}/cmake/CrexxRxasCatalog.cmake")
get_property(_rxlink_catalog_fingerprint GLOBAL PROPERTY CREXX_RXAS_CATALOG_FINGERPRINT)
target_compile_definitions(rxlink PRIVATE LL_RXAS_CATALOG_FINGERPRINT="${_rxlink_catalog_fingerprint}")
get_property(_rxlink_catalog_inputs GLOBAL PROPERTY CREXX_RXAS_CATALOG_INPUTS)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_rxlink_catalog_inputs})
target_include_directories(rxlink PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ../assembler ../disassembler ../interpreter
        ../platform
        ../binutils/include)
target_include_directories(rxlink_main_object PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ../assembler ../disassembler ../interpreter
        ../platform
        ../binutils/include)

if(BUILD_TESTING)
    add_test(NAME rxlink_prepared_inline COMMAND ${CMAKE_COMMAND}
        -DVM=$<TARGET_FILE:rxbvm> -DASSEMBLER=$<TARGET_FILE:rxas>
        -DLINKER=$<TARGET_FILE:rxlink> -DDISASSEMBLER=$<TARGET_FILE:rxdas>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests
        -DWORK=${CMAKE_CURRENT_BINARY_DIR}/prepared-inline-work
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/prepared_inline.cmake)
    set_tests_properties(rxlink_prepared_inline PROPERTIES
        LABELS "unit;rxlink;inline;regression" TIMEOUT 90
        CREXX_PREP_TARGETS "rxbvm;rxas;rxlink;rxdas")
    add_executable(mutate_inline_rxbin EXCLUDE_FROM_ALL tests/mutate_inline_rxbin.c)
    target_link_libraries(mutate_inline_rxbin PRIVATE rxbin platform)
    target_include_directories(mutate_inline_rxbin PRIVATE ../binutils/include ../platform)
    set_target_properties(mutate_inline_rxbin PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    add_executable(test_rxlink_inline_metadata EXCLUDE_FROM_ALL
        tests/test_inline_metadata.c rxlink_inline_service.c)
    target_include_directories(test_rxlink_inline_metadata PRIVATE
        . ../assembler ../disassembler ../interpreter ../binutils/include ../platform)
    target_link_libraries(test_rxlink_inline_metadata PRIVATE rxdaslib rxvml)
    target_compile_definitions(test_rxlink_inline_metadata PRIVATE
        LL_RXAS_CATALOG_FINGERPRINT="${_rxlink_catalog_fingerprint}")
    set_target_properties(test_rxlink_inline_metadata PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME rxlink_inline_metadata COMMAND test_rxlink_inline_metadata)
    set_tests_properties(rxlink_inline_metadata PROPERTIES
        PASS_REGULAR_EXPRESSION "RXLINK_INLINE_METADATA[|]failures=0"
        TIMEOUT 30 LABELS "unit;rxlink;inline;regression"
        CREXX_PREP_TARGETS test_rxlink_inline_metadata)
endif()

add_custom_target(rxlink_test_prereqs ALL
        DEPENDS rxlink rxas rxvm rxdas mc_decimal_dynamic)

add_executable(rxlink_concat_files tests/concat_files.c)
target_include_directories(rxlink_concat_files PRIVATE
        ${CMAKE_SOURCE_DIR}/platform)
set_target_properties(rxlink_concat_files PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
add_custom_command(TARGET rxlink_concat_files POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E rm -f ${CMAKE_BINARY_DIR}/bin/rxlink_concat_files)

function(crexx_add_rxas_fixture STEM SOURCE)
    add_custom_command(
            OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${STEM}.rxbin
            COMMAND $<TARGET_FILE:rxas> -o ${STEM} ${SOURCE}
            DEPENDS ${SOURCE} rxas rxvm mc_decimal_dynamic
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
            COMMENT "cREXX RXLINK fixture ${STEM} ..."
    )
    add_custom_target(${STEM}_fixture ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/${STEM}.rxbin)
    add_dependencies(${STEM}_fixture rxlink_test_prereqs)
endfunction()

function(crexx_add_vm_test)
    set(options)
    set(oneValueArgs NAME PASS_REGULAR_EXPRESSION)
    set(multiValueArgs RXVM_ARGS)
    cmake_parse_arguments(CREXX "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    add_test(
            NAME ${CREXX_NAME}
            COMMAND ${CREXX_RXVM_EXECUTABLE} ${CREXX_RXVM_ARGS}
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    )

    if(CREXX_PASS_REGULAR_EXPRESSION)
        set_tests_properties(${CREXX_NAME} PROPERTIES
                PASS_REGULAR_EXPRESSION "${CREXX_PASS_REGULAR_EXPRESSION}")
    endif()
endfunction()

crexx_add_rxas_fixture(tests_link_root ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_link_root.rxas)
crexx_add_rxas_fixture(tests_link_provider_a ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_link_provider_a.rxas)
crexx_add_rxas_fixture(tests_link_provider_b ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_link_provider_b.rxas)
crexx_add_rxas_fixture(tests_link_interface_root ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_link_interface_root.rxas)
crexx_add_rxas_fixture(tests_link_interface_impl ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_link_interface_impl.rxas)
crexx_add_rxas_fixture(tests_link_srcfproc_root ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_link_srcfproc_root.rxas)
crexx_add_rxas_fixture(tests_link_srcfproc_contract ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_link_srcfproc_contract.rxas)
crexx_add_rxas_fixture(tests_link_srcmethod_root ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_link_srcmethod_root.rxas)
crexx_add_rxas_fixture(tests_link_srcmethod_provider ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_link_srcmethod_provider.rxas)
crexx_add_rxas_fixture(tests_link_signature_bad_impl ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_link_signature_bad_impl.rxas)

add_custom_command(
        OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/tests_linked_success.rxbin
        COMMAND $<TARGET_FILE:rxlink> -o tests_linked_success tests_link_root.rxbin tests_link_provider_a.rxbin
        DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/tests_link_root.rxbin ${CMAKE_CURRENT_BINARY_DIR}/tests_link_provider_a.rxbin rxlink
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "cREXX RXLINK success fixture ..."
)
add_custom_target(tests_linked_success_artifact ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/tests_linked_success.rxbin)

add_custom_command(
        OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/tests_linked_inline.rxbin
        COMMAND $<TARGET_FILE:rxlink> -i -o tests_linked_inline tests_link_root.rxbin tests_link_provider_a.rxbin
        DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/tests_link_root.rxbin ${CMAKE_CURRENT_BINARY_DIR}/tests_link_provider_a.rxbin rxlink
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "cREXX RXLINK inline-metadata fixture ..."
)
add_custom_target(tests_linked_inline_artifact ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/tests_linked_inline.rxbin)

add_custom_command(
        OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/tests_linked_stripped.rxbin
        COMMAND $<TARGET_FILE:rxlink> -s -o tests_linked_stripped tests_link_root.rxbin tests_link_provider_a.rxbin
        DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/tests_link_root.rxbin ${CMAKE_CURRENT_BINARY_DIR}/tests_link_provider_a.rxbin rxlink
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "cREXX RXLINK stripped fixture ..."
)
add_custom_target(tests_linked_stripped_artifact ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/tests_linked_stripped.rxbin)

add_custom_command(
        OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/tests_linked_omit.rxbin
        COMMAND $<TARGET_FILE:rxlink> -c ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_link_omit.ctl -o tests_linked_omit
                tests_link_root.rxbin tests_link_provider_a.rxbin tests_link_provider_b.rxbin
        DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/tests_link_root.rxbin ${CMAKE_CURRENT_BINARY_DIR}/tests_link_provider_a.rxbin
                ${CMAKE_CURRENT_BINARY_DIR}/tests_link_provider_b.rxbin rxlink
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "cREXX RXLINK control-file fixture ..."
)
add_custom_target(tests_linked_omit_artifact ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/tests_linked_omit.rxbin)

add_custom_command(
        OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/tests_linked_interface.rxbin
        COMMAND $<TARGET_FILE:rxlink> -o tests_linked_interface tests_link_interface_root.rxbin tests_link_interface_impl.rxbin
        DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/tests_link_interface_root.rxbin ${CMAKE_CURRENT_BINARY_DIR}/tests_link_interface_impl.rxbin rxlink
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "cREXX RXLINK interface fixture ..."
)
add_custom_target(tests_linked_interface_artifact ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/tests_linked_interface.rxbin)

add_custom_command(
        OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/tests_linked_srcfproc.rxbin
        COMMAND $<TARGET_FILE:rxlink> -o tests_linked_srcfproc tests_link_srcfproc_root.rxbin tests_link_srcfproc_contract.rxbin
        DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/tests_link_srcfproc_root.rxbin ${CMAKE_CURRENT_BINARY_DIR}/tests_link_srcfproc_contract.rxbin rxlink
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "cREXX RXLINK srcfprocsel fixture ..."
)
add_custom_target(tests_linked_srcfproc_artifact ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/tests_linked_srcfproc.rxbin)

add_custom_command(
        OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/tests_linked_srcmethod.rxbin
        COMMAND $<TARGET_FILE:rxlink> -o tests_linked_srcmethod tests_link_srcmethod_root.rxbin tests_link_srcmethod_provider.rxbin
        DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/tests_link_srcmethod_root.rxbin ${CMAKE_CURRENT_BINARY_DIR}/tests_link_srcmethod_provider.rxbin rxlink
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "cREXX RXLINK srcmethodsel fixture ..."
)
add_custom_target(tests_linked_srcmethod_artifact ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/tests_linked_srcmethod.rxbin)

add_custom_command(
        OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/tests_record_stream_combo.rxbin
        COMMAND $<TARGET_FILE:rxlink_concat_files>
                tests_record_stream_combo.rxbin
                tests_link_root.rxbin
                tests_linked_success.rxbin
                tests_link_interface_root.rxbin
                tests_linked_interface.rxbin
        DEPENDS rxlink_concat_files
                ${CMAKE_CURRENT_BINARY_DIR}/tests_link_root.rxbin
                ${CMAKE_CURRENT_BINARY_DIR}/tests_linked_success.rxbin
                ${CMAKE_CURRENT_BINARY_DIR}/tests_link_interface_root.rxbin
                ${CMAKE_CURRENT_BINARY_DIR}/tests_linked_interface.rxbin
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "cREXX RXLINK record-stream concat fixture ..."
)
add_custom_target(tests_record_stream_combo_artifact ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/tests_record_stream_combo.rxbin)

crexx_add_vm_test(
        NAME rxlink_success_run
        RXVM_ARGS tests_linked_success
        PASS_REGULAR_EXPRESSION "PASS: Provider A[^\r\n]*\r?\nPASS: Root Returned[^\r\n]*\r?\n10"
)

crexx_add_vm_test(
        NAME rxlink_control_run
        RXVM_ARGS tests_linked_omit
        PASS_REGULAR_EXPRESSION "PASS: Provider A[^\r\n]*\r?\nPASS: Root Returned[^\r\n]*\r?\n10"
)

crexx_add_vm_test(
        NAME rxlink_strip_run
        RXVM_ARGS tests_linked_stripped
        PASS_REGULAR_EXPRESSION "PASS: Provider A[^\r\n]*\r?\nPASS: Root Returned[^\r\n]*\r?\n10"
)

crexx_add_vm_test(
        NAME rxlink_interface_run
        RXVM_ARGS tests_linked_interface
        PASS_REGULAR_EXPRESSION "PASS: Interface Linked"
)

crexx_add_vm_test(
        NAME rxlink_srcfproc_run
        RXVM_ARGS tests_linked_srcfproc
        PASS_REGULAR_EXPRESSION "PASS: SRCFPROC Linked"
)

crexx_add_vm_test(
        NAME rxlink_srcmethod_run
        RXVM_ARGS tests_linked_srcmethod
        PASS_REGULAR_EXPRESSION "PASS: SRCMETHOD Linked"
)

add_executable(test_linked_format tests/test_linked_format.c)
target_link_libraries(test_linked_format PRIVATE rxbin)
target_include_directories(test_linked_format PRIVATE
        ${CMAKE_SOURCE_DIR}/platform
        ${CMAKE_SOURCE_DIR}/binutils/include)
set_target_properties(test_linked_format PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
add_custom_command(TARGET test_linked_format POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E rm -f ${CMAKE_BINARY_DIR}/bin/test_linked_format)
add_dependencies(test_linked_format tests_linked_success_artifact tests_linked_inline_artifact tests_linked_stripped_artifact tests_record_stream_combo_artifact)
add_test(NAME rxlink_format_check COMMAND test_linked_format WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
crexx_label_concurrency_tests(SP03 rxlink_format_check)

add_test(
        NAME rxlink_duplicate_provider_error
        COMMAND ${CMAKE_COMMAND}
        -DRXLINK=$<TARGET_FILE:rxlink>
        -DWORKING_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}
        -DOUTPUT_BASENAME=tests_linked_duplicate
        "-DINPUTS=tests_link_root.rxbin\;tests_link_provider_a.rxbin\;tests_link_provider_b.rxbin"
        -DEXPECT_TEXT=Duplicate providers for import linktest.helper
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_expected_failure.cmake
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

add_test(
        NAME rxlink_duplicate_selected_export_error
        COMMAND ${CMAKE_COMMAND}
        -DRXLINK=$<TARGET_FILE:rxlink>
        -DWORKING_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}
        -DOUTPUT_BASENAME=tests_linked_duplicate_selected
        -DCONTROL_FILE=${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_link_duplicate_selected.ctl
        "-DINPUTS=tests_link_provider_a.rxbin\;tests_link_provider_b.rxbin"
        -DEXPECT_TEXT=Duplicate exported symbol linktest.helper
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_expected_failure.cmake
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

add_test(
        NAME rxlink_include_omit_conflict_error
        COMMAND ${CMAKE_COMMAND}
        -DRXLINK=$<TARGET_FILE:rxlink>
        -DWORKING_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}
        -DOUTPUT_BASENAME=tests_linked_conflict
        -DCONTROL_FILE=${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_link_conflict.ctl
        "-DINPUTS=tests_link_root.rxbin\;tests_link_provider_a.rxbin"
        -DEXPECT_TEXT=module tests_link_provider_a is both included and omitted
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_expected_failure.cmake
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

add_test(
        NAME rxlink_signature_mismatch_error
        COMMAND ${CMAKE_COMMAND}
        -DRXLINK=$<TARGET_FILE:rxlink>
        -DWORKING_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}
        -DOUTPUT_BASENAME=tests_linked_signature_mismatch
        "-DINPUTS=tests_link_signature_bad_impl.rxbin"
        "-DEXPECT_TEXT=ERROR: class link_sig.box does not satisfy interface member link_sig.shape.describe signature"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_expected_failure.cmake
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

add_test(
        NAME rxlink_rxdas_smoke
        COMMAND ${CMAKE_COMMAND}
        -DRXDAS=$<TARGET_FILE:rxdas>
        -DWORKING_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}
        -DINPUT_RXBIN=${CMAKE_CURRENT_BINARY_DIR}/tests_linked_success.rxbin
        -DOUTPUT_RXAS=${CMAKE_CURRENT_BINARY_DIR}/tests_linked_success.rxas
        -DEXPECT_TEXT_1=tests_link_provider_a.rxas
        -DEXPECT_TEXT_2=main() .locals
        "-DEXPECT_ABSENT_1=.meta \"linktest.helper\"=\".inline\""
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_rxdas_contains.cmake
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

add_test(
        NAME rxlink_rxdas_inline_preserve_smoke
        COMMAND ${CMAKE_COMMAND}
        -DRXDAS=$<TARGET_FILE:rxdas>
        -DWORKING_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}
        -DINPUT_RXBIN=${CMAKE_CURRENT_BINARY_DIR}/tests_linked_inline.rxbin
        -DOUTPUT_RXAS=${CMAKE_CURRENT_BINARY_DIR}/tests_linked_inline.rxas
        -DEXPECT_TEXT_1=tests_link_provider_a.rxas
        "-DEXPECT_TEXT_2=.meta \"linktest.helper\"=\".inline\" \"I4;a;b\""
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_rxdas_contains.cmake
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

add_test(
        NAME rxlink_rxdas_strip_smoke
        COMMAND ${CMAKE_COMMAND}
        -DRXDAS=$<TARGET_FILE:rxdas>
        -DWORKING_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}
        -DINPUT_RXBIN=${CMAKE_CURRENT_BINARY_DIR}/tests_linked_stripped.rxbin
        -DOUTPUT_RXAS=${CMAKE_CURRENT_BINARY_DIR}/tests_linked_stripped.rxas
        "-DEXPECT_TEXT_1=helper() .expose=linktest.helper"
        "-DEXPECT_TEXT_2=call r0,helper(),r1"
        "-DEXPECT_ABSENT_1=                .srcstep "
        "-DEXPECT_ABSENT_2=.srcstep "
        "-DEXPECT_ABSENT_3=.traceevent "
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_rxdas_contains.cmake
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

crexx_label_smoke_tests(
        rxlink_success_run
        rxlink_control_run
        rxlink_interface_run
        rxlink_format_check
        rxlink_signature_mismatch_error
        rxlink_rxdas_inline_preserve_smoke
        PREP_TARGETS
            tests_linked_success_artifact
            tests_linked_omit_artifact
            tests_linked_interface_artifact
            test_linked_format
            tests_link_signature_bad_impl_fixture
            tests_linked_inline_artifact
            rxdas
            rxvm
            rxlink
)

add_test(NAME rxlink_core_provider_requirements
        COMMAND ${CMAKE_COMMAND}
            -DRXC=$<TARGET_FILE:rxc> -DRXAS=$<TARGET_FILE:rxas>
            -DRXLINK=$<TARGET_FILE:rxlink> -DRXDAS=$<TARGET_FILE:rxdas>
            -DSOURCE=${CMAKE_SOURCE_DIR}/tests/rxpa/external_sdk/core_native_installed.crexx
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/core-provider-requirements
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/core_provider_requirements.cmake)
set_tests_properties(rxlink_core_provider_requirements PROPERTIES
        LABELS "linker;metadata;native;regression" TIMEOUT 60
        CREXX_PREP_TARGETS "rxc;rxas;rxlink;rxdas")

add_test(NAME rxlink_inline_foreign_seal_rejected
        COMMAND ${CMAKE_COMMAND}
            -DRXAS=$<TARGET_FILE:rxas> -DRXLINK=$<TARGET_FILE:rxlink>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_link_inline_foreign_seal.rxas
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/tests_link_inline_foreign_seal
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_inline_foreign_seal.cmake)
set_tests_properties(rxlink_inline_foreign_seal_rejected PROPERTIES
        LABELS "linker;inline;negative;regression" TIMEOUT 30
        CREXX_PREP_TARGETS "rxas;rxlink")

if(BUILD_TESTING)
  add_test(NAME rxlink_inline_relink
        COMMAND ${CMAKE_COMMAND}
            -DVM=$<TARGET_FILE:rxbvm> -DASSEMBLER=$<TARGET_FILE:rxas>
            -DLINKER=$<TARGET_FILE:rxlink> -DDISASSEMBLER=$<TARGET_FILE:rxdas>
            -DMUTATOR=$<TARGET_FILE:mutate_inline_rxbin>
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/inline-relink-work
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/inline_relink.cmake)
  set_tests_properties(rxlink_inline_relink PROPERTIES
        PASS_REGULAR_EXPRESSION "RXLINK_INLINE_RELINK[|]failures=0"
        LABELS "linker;inline;regression" TIMEOUT 120
        CREXX_PREP_TARGETS "rxas;rxlink;rxdas;rxbvm;mutate_inline_rxbin")
endif()

crexx_finalize_directory_qa_tiers()

# Published products owned by this component.
crexx_install_targets(rxlink)
