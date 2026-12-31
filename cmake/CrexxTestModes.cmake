include(CMakeParseArguments)
include(${CMAKE_SOURCE_DIR}/cmake/CrexxLinkedRuntime.cmake)

# The example preset runs the host tools. Keep its test commands and
# preparation dependencies on the same pair, scoped to that directory.
if(NOT DEFINED CREXX_TEST_VM_TARGET)
    set(CREXX_TEST_VM_TARGET rxvm)
endif()
if(NOT DEFINED CREXX_TEST_LINKER_TARGET)
    set(CREXX_TEST_LINKER_TARGET rxlink)
endif()

function(_crexx_register_linked_opt_artifact TARGET_NAME)
    if(NOT TARGET linked_opt_runtime_artifacts)
        add_custom_target(linked_opt_runtime_artifacts)
    endif()
    add_dependencies(linked_opt_runtime_artifacts ${TARGET_NAME})
endfunction()

function(_crexx_register_runtime_test)
    crexx_schedule_directory_qa_tier_finalization()

    set(options PASS_TEST_NAME_ARGUMENT LINKED LIMIT_LINK_CONCURRENCY)
    set(oneValueArgs NAME RUNNER PROGRAM WORKING_DIRECTORY
            EXPECTED_EXIT_CODE EXPECTED_FAILURE_DESCRIPTION)
    set(multiValueArgs RUNTIME_ARGS TEST_LABELS PREP_TARGETS
            REQUIRED_OUTPUT_REGEX FORBIDDEN_OUTPUT_REGEX)
    cmake_parse_arguments(CREXX "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    set(_crexx_runner_cmd ${CREXX_RUNNER})
    if(CREXX_RUNNER STREQUAL "rxvm")
        set(_crexx_runner_cmd ${CREXX_RXVM_EXECUTABLE})
    elseif(NOT "${CREXX_RUNNER}" MATCHES "^\\$<" AND TARGET ${CREXX_RUNNER})
        set(_crexx_runner_cmd $<TARGET_FILE:${CREXX_RUNNER}>)
    endif()

    set(_crexx_labels ${CREXX_TEST_LABELS})
    set(_crexx_runtime_args ${CREXX_RUNTIME_ARGS})
    if(CREXX_PASS_TEST_NAME_ARGUMENT)
        list(APPEND _crexx_runtime_args -a ${CREXX_NAME})
    endif()
    if(CREXX_LINKED OR CREXX_NAME MATCHES "_opt$")
        set(_crexx_script "${CMAKE_CURRENT_BINARY_DIR}/${CREXX_TEST_CONFIG_DIR}${CREXX_NAME}_linked_runtime.cmake")
        crexx_write_linked_runtime_script(
                OUTPUT "${_crexx_script}"
                NAME "${CREXX_NAME}"
                WORKING_DIRECTORY "${CREXX_WORKING_DIRECTORY}"
                RUNNER "${_crexx_runner_cmd}"
                RXLINK "$<TARGET_FILE:${CREXX_TEST_LINKER_TARGET}>"
                PROGRAM "${CREXX_PROGRAM}"
                EXPECTED_EXIT_CODE "${CREXX_EXPECTED_EXIT_CODE}"
                EXPECTED_FAILURE_DESCRIPTION "${CREXX_EXPECTED_FAILURE_DESCRIPTION}"
                EXTRA_ARGS ${_crexx_runtime_args}
                REQUIRED_OUTPUT_REGEX ${CREXX_REQUIRED_OUTPUT_REGEX}
                FORBIDDEN_OUTPUT_REGEX ${CREXX_FORBIDDEN_OUTPUT_REGEX}
        )
        add_test(
                NAME ${CREXX_NAME}
                COMMAND ${CMAKE_COMMAND} -P "${_crexx_script}"
                WORKING_DIRECTORY ${CREXX_WORKING_DIRECTORY}
        )
        # Instrumented links of large libraries share the worker budget.
        if(CREXX_LIMIT_LINK_CONCURRENCY AND CREXX_QA_AUDIT_NATIVE_SOURCES)
            set_property(TEST ${CREXX_NAME} PROPERTY PROCESSORS 4)
        endif()
        if(CREXX_NAME MATCHES "_opt$")
            list(APPEND _crexx_labels linked_opt)
        else()
            list(APPEND _crexx_labels linked)
        endif()
    elseif(NOT "${CREXX_EXPECTED_EXIT_CODE}" STREQUAL "")
        set(_crexx_script "${CMAKE_CURRENT_BINARY_DIR}/${CREXX_TEST_CONFIG_DIR}${CREXX_NAME}_checked_runtime.cmake")
        crexx_write_runtime_script(
                OUTPUT "${_crexx_script}"
                NAME "${CREXX_NAME}"
                WORKING_DIRECTORY "${CREXX_WORKING_DIRECTORY}"
                RUNNER "${_crexx_runner_cmd}"
                PROGRAM "${CREXX_PROGRAM}"
                EXPECTED_EXIT_CODE "${CREXX_EXPECTED_EXIT_CODE}"
                EXPECTED_FAILURE_DESCRIPTION "${CREXX_EXPECTED_FAILURE_DESCRIPTION}"
                EXTRA_ARGS ${_crexx_runtime_args}
                REQUIRED_OUTPUT_REGEX ${CREXX_REQUIRED_OUTPUT_REGEX}
                FORBIDDEN_OUTPUT_REGEX ${CREXX_FORBIDDEN_OUTPUT_REGEX}
        )
        add_test(
                NAME ${CREXX_NAME}
                COMMAND ${CMAKE_COMMAND} -P "${_crexx_script}"
                WORKING_DIRECTORY ${CREXX_WORKING_DIRECTORY}
        )
    else()
        add_test(
                NAME ${CREXX_NAME}
                COMMAND ${_crexx_runner_cmd} ${CREXX_PROGRAM} ${_crexx_runtime_args}
                WORKING_DIRECTORY ${CREXX_WORKING_DIRECTORY}
        )
    endif()

    if(_crexx_labels)
        set_tests_properties(${CREXX_NAME} PROPERTIES LABELS "${_crexx_labels}")
    endif()
    # These helpers always declare the matching optimized case. The full
    # matrix still owns both images for weekly and release verification.
    if(CREXX_NAME MATCHES "_noopt$" AND "optimizer-parity" IN_LIST _crexx_labels)
        set_property(TEST "${CREXX_NAME}" PROPERTY CREXX_EXTENDED_QA alternate-mode)
    endif()
    if(CREXX_PREP_TARGETS)
        set_property(TEST ${CREXX_NAME} APPEND PROPERTY
                CREXX_PREP_TARGETS ${CREXX_PREP_TARGETS})
    endif()
endfunction()

function(crexx_add_rexx_opt_matrix)
    set(options PASS_TEST_NAME_ARGUMENT LINKED_ALL_MODES LIMIT_LINK_CONCURRENCY HOST_LINKER)
    set(oneValueArgs NAME SOURCE WORKING_DIRECTORY TARGET_GROUP RUNNER COMPILER_TARGET ASSEMBLER_TARGET
            EXPECTED_EXIT_CODE EXPECTED_FAILURE_DESCRIPTION TESTS_OUT)
    set(multiValueArgs DEPENDS IMPORT_PATHS RXC_ENV RXC_FLAGS RXAS_FLAGS RUNTIME_ARGS TEST_LABELS
            REQUIRED_OUTPUT_REGEX FORBIDDEN_OUTPUT_REGEX BOTH_VMS)
    cmake_parse_arguments(CREXX "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if(NOT CREXX_NAME OR NOT CREXX_SOURCE)
        message(FATAL_ERROR "crexx_add_rexx_opt_matrix requires NAME and SOURCE")
    endif()
    if(CREXX_HOST_LINKER)
        set(CREXX_TEST_LINKER_TARGET crexx-host-rxlink)
    endif()

    if(NOT CREXX_WORKING_DIRECTORY)
        set(CREXX_WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    endif()
    set(_matrix_tests)
    if(CREXX_BOTH_VMS)
        # rxvm is an alias. Keep the usual name for the selected VM, and
        # run the same image once on each other supported implementation.
        set(CREXX_RUNNER ${CREXX_DEFAULT_VM_TARGET})
    elseif(NOT CREXX_RUNNER)
        set(CREXX_RUNNER ${CREXX_RXVM_EXECUTABLE})
    endif()
    if(NOT CREXX_COMPILER_TARGET)
        set(CREXX_COMPILER_TARGET rxc)
    endif()
    if(NOT CREXX_ASSEMBLER_TARGET)
        set(CREXX_ASSEMBLER_TARGET rxas)
    endif()
    if(CREXX_IMPORT_PATHS)
        string(JOIN "$<SEMICOLON>" _crexx_import_path ${CREXX_IMPORT_PATHS})
        set(_crexx_import_arg "\"${_crexx_import_path}\"")
    endif()
    set(_crexx_matrix_test_labels ${CREXX_TEST_LABELS})
    if(NOT "performance" IN_LIST _crexx_matrix_test_labels)
        list(APPEND _crexx_matrix_test_labels optimizer-parity)
    endif()

    set(_crexx_compile_depends
            ${CREXX_COMPILER_TARGET}
            ${CREXX_ASSEMBLER_TARGET}
            ${CREXX_SOURCE}
            ${CREXX_DEPENDS})
    if(CREXX_COMPILER_TARGET STREQUAL "rxc")
        list(APPEND _crexx_compile_depends compiler_exit_bin
                "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin")
        if(NOT "-x" IN_LIST CREXX_RXC_FLAGS AND TARGET library)
            list(APPEND _crexx_compile_depends library
                    "${CMAKE_BINARY_DIR}/bin/library.rxbin")
        endif()
    endif()

    foreach(_crexx_mode IN ITEMS noopt opt)
        set(_crexx_output_base ${CREXX_NAME}_${_crexx_mode})
        set(_crexx_mode_rxc_flags ${CREXX_RXC_FLAGS})
        set(_crexx_mode_rxas_flags ${CREXX_RXAS_FLAGS})
        if(_crexx_mode STREQUAL "noopt")
            list(PREPEND _crexx_mode_rxc_flags -n)
            list(PREPEND _crexx_mode_rxas_flags -n)
        endif()

        if(CREXX_RXC_ENV)
            set(_crexx_compile_cmd ${CMAKE_COMMAND} -E env ${CREXX_RXC_ENV} $<TARGET_FILE:${CREXX_COMPILER_TARGET}>)
        else()
            set(_crexx_compile_cmd $<TARGET_FILE:${CREXX_COMPILER_TARGET}>)
        endif()
        if(CREXX_IMPORT_PATHS)
            list(APPEND _crexx_compile_cmd -i ${_crexx_import_arg})
        endif()
        list(APPEND _crexx_compile_cmd ${_crexx_mode_rxc_flags} -o ${_crexx_output_base} ${CREXX_SOURCE})

        set(_crexx_assemble_cmd $<TARGET_FILE:${CREXX_ASSEMBLER_TARGET}>)
        list(APPEND _crexx_assemble_cmd ${_crexx_mode_rxas_flags} -o ${_crexx_output_base} ${_crexx_output_base})

        set(_crexx_artifact ${CREXX_WORKING_DIRECTORY}/${_crexx_output_base}.rxbin)
        crexx_add_fixture_command(
                OUTPUT ${_crexx_artifact}
                BYPRODUCTS ${CREXX_WORKING_DIRECTORY}/${_crexx_output_base}.rxas
                COMMAND ${_crexx_compile_cmd}
                COMMAND ${_crexx_assemble_cmd}
                DEPENDS ${_crexx_compile_depends}
                WORKING_DIRECTORY ${CREXX_WORKING_DIRECTORY}
        )

        set(_crexx_artifact_target ${_crexx_output_base}_artifact)
        add_custom_target(${_crexx_artifact_target} DEPENDS ${_crexx_artifact})
        if(CREXX_TARGET_GROUP)
            add_dependencies(${CREXX_TARGET_GROUP} ${_crexx_artifact_target})
        endif()
        # Explicit qa-prep owns the exact image for both modes. Registering only
        # the optimized image leaves non-ALL noopt groups dependent on a stale
        # warm-tree artifact and makes a clean CTest run nondeterministic.
        _crexx_register_linked_opt_artifact(${_crexx_artifact_target})

        set(_crexx_runtime_test_args)
        if(CREXX_LIMIT_LINK_CONCURRENCY)
            list(APPEND _crexx_runtime_test_args LIMIT_LINK_CONCURRENCY)
        endif()
        if(CREXX_PASS_TEST_NAME_ARGUMENT)
            list(APPEND _crexx_runtime_test_args PASS_TEST_NAME_ARGUMENT)
        endif()
        if(CREXX_LINKED_ALL_MODES)
            list(APPEND _crexx_runtime_test_args LINKED)
        endif()
        set(_crexx_prep_targets ${_crexx_artifact_target})
        set(_runners ${CREXX_RUNNER})
        if(_crexx_mode IN_LIST CREXX_BOTH_VMS)
            set(_runners ${CREXX_CONCRETE_VM_TARGETS})
            list(APPEND _crexx_prep_targets ${_runners})
        elseif(CREXX_RUNNER STREQUAL "rxvm")
            list(APPEND _crexx_prep_targets ${CREXX_TEST_VM_TARGET})
        elseif(NOT "${CREXX_RUNNER}" MATCHES "^\\$<" AND TARGET ${CREXX_RUNNER})
            list(APPEND _crexx_prep_targets ${CREXX_RUNNER})
        endif()
        if(NOT CREXX_HOST_LINKER AND (CREXX_LINKED_ALL_MODES OR _crexx_mode STREQUAL "opt"))
            list(APPEND _crexx_prep_targets ${CREXX_TEST_LINKER_TARGET})
        endif()
        # A named test-family target is an executable fixture boundary, not
        # merely a bytecode-generation shortcut. Make it sufficient for the
        # tests it groups so focused clean-tree runs cannot inherit a runner or
        # linker accidentally left by an earlier product/QA build.
        if(CREXX_TARGET_GROUP)
            add_dependencies(${CREXX_TARGET_GROUP} ${_crexx_prep_targets})
        endif()
        foreach(_runner IN LISTS _runners)
            if(_runner STREQUAL CREXX_RUNNER)
                set(_test_name ${_crexx_output_base})
                set(_test_labels ${_crexx_matrix_test_labels})
            else()
                set(_test_name ${CREXX_NAME}_${_runner}_${_crexx_mode})
                set(_test_labels ${CREXX_TEST_LABELS})
            endif()
            if(_crexx_mode IN_LIST CREXX_BOTH_VMS)
                list(APPEND _test_labels ${_runner})
            endif()
            _crexx_register_runtime_test(
                    NAME ${_test_name}
                    RUNNER ${_runner}
                    PROGRAM ${_crexx_output_base}
                    WORKING_DIRECTORY ${CREXX_WORKING_DIRECTORY}
                    EXPECTED_EXIT_CODE "${CREXX_EXPECTED_EXIT_CODE}"
                    EXPECTED_FAILURE_DESCRIPTION "${CREXX_EXPECTED_FAILURE_DESCRIPTION}"
                    RUNTIME_ARGS ${CREXX_RUNTIME_ARGS}
                    TEST_LABELS ${_test_labels}
                    PREP_TARGETS ${_crexx_prep_targets}
                    REQUIRED_OUTPUT_REGEX ${CREXX_REQUIRED_OUTPUT_REGEX}
                    FORBIDDEN_OUTPUT_REGEX ${CREXX_FORBIDDEN_OUTPUT_REGEX}
                    ${_crexx_runtime_test_args}
            )
            if(_crexx_mode IN_LIST CREXX_BOTH_VMS)
                # A concrete VM case belongs to the standard suite even when
                # it also supplies the default runner's noopt parity result.
                set_property(TEST ${_test_name} PROPERTY CREXX_EXTENDED_QA "")
            endif()
            list(APPEND _matrix_tests ${_test_name})
        endforeach()
    endforeach()
    if(CREXX_TESTS_OUT)
        set(${CREXX_TESTS_OUT} "${_matrix_tests}" PARENT_SCOPE)
    endif()
endfunction()

function(crexx_add_rxas_opt_matrix)
    set(options PASS_TEST_NAME_ARGUMENT)
    set(oneValueArgs NAME SOURCE WORKING_DIRECTORY TARGET_GROUP RUNNER ASSEMBLER_TARGET)
    set(multiValueArgs DEPENDS RXAS_FLAGS RUNTIME_ARGS TEST_LABELS)
    cmake_parse_arguments(CREXX "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if(NOT CREXX_NAME OR NOT CREXX_SOURCE)
        message(FATAL_ERROR "crexx_add_rxas_opt_matrix requires NAME and SOURCE")
    endif()

    if(NOT CREXX_WORKING_DIRECTORY)
        set(CREXX_WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    endif()
    if(NOT CREXX_RUNNER)
        set(CREXX_RUNNER ${CREXX_RXVM_EXECUTABLE})
    endif()
    if(NOT CREXX_ASSEMBLER_TARGET)
        set(CREXX_ASSEMBLER_TARGET rxas)
    endif()
    set(_crexx_matrix_test_labels ${CREXX_TEST_LABELS})
    if(NOT "performance" IN_LIST _crexx_matrix_test_labels)
        list(APPEND _crexx_matrix_test_labels optimizer-parity)
    endif()

    foreach(_crexx_mode IN ITEMS noopt opt)
        set(_crexx_output_base ${CREXX_NAME}_${_crexx_mode})
        set(_crexx_mode_rxas_flags ${CREXX_RXAS_FLAGS})
        if(_crexx_mode STREQUAL "noopt")
            list(PREPEND _crexx_mode_rxas_flags -n)
        endif()

        set(_crexx_assemble_cmd $<TARGET_FILE:${CREXX_ASSEMBLER_TARGET}>)
        list(APPEND _crexx_assemble_cmd ${_crexx_mode_rxas_flags} -o ${_crexx_output_base} ${CREXX_SOURCE})

        set(_crexx_artifact ${CREXX_WORKING_DIRECTORY}/${_crexx_output_base}.rxbin)
        crexx_add_fixture_command(
                OUTPUT ${_crexx_artifact}
                COMMAND ${_crexx_assemble_cmd}
                DEPENDS ${CREXX_ASSEMBLER_TARGET} ${CREXX_DEPENDS}
                WORKING_DIRECTORY ${CREXX_WORKING_DIRECTORY}
        )

        set(_crexx_artifact_target ${_crexx_output_base}_artifact)
        add_custom_target(${_crexx_artifact_target} DEPENDS ${_crexx_artifact})
        if(CREXX_TARGET_GROUP)
            add_dependencies(${CREXX_TARGET_GROUP} ${_crexx_artifact_target})
        endif()
        if(_crexx_mode STREQUAL "opt")
            _crexx_register_linked_opt_artifact(${_crexx_artifact_target})
        endif()

        set(_crexx_runtime_test_args)
        if(CREXX_PASS_TEST_NAME_ARGUMENT)
            list(APPEND _crexx_runtime_test_args PASS_TEST_NAME_ARGUMENT)
        endif()
        set(_crexx_prep_targets ${_crexx_artifact_target})
        if(CREXX_RUNNER STREQUAL "rxvm")
            list(APPEND _crexx_prep_targets ${CREXX_TEST_VM_TARGET})
        elseif(NOT "${CREXX_RUNNER}" MATCHES "^\\$<" AND TARGET ${CREXX_RUNNER})
            list(APPEND _crexx_prep_targets ${CREXX_RUNNER})
        endif()
        if(_crexx_mode STREQUAL "opt")
            list(APPEND _crexx_prep_targets ${CREXX_TEST_LINKER_TARGET})
        endif()
        if(CREXX_TARGET_GROUP)
            add_dependencies(${CREXX_TARGET_GROUP} ${_crexx_prep_targets})
        endif()
        _crexx_register_runtime_test(
                NAME ${CREXX_NAME}_${_crexx_mode}
                RUNNER ${CREXX_RUNNER}
                PROGRAM ${_crexx_output_base}
                WORKING_DIRECTORY ${CREXX_WORKING_DIRECTORY}
                RUNTIME_ARGS ${CREXX_RUNTIME_ARGS}
                TEST_LABELS ${_crexx_matrix_test_labels}
                PREP_TARGETS ${_crexx_prep_targets}
                ${_crexx_runtime_test_args}
        )
    endforeach()
endfunction()
