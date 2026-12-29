cmake_minimum_required(VERSION 3.24)

set(LIBRPATH ${CMAKE_BINARY_DIR}/bin/library)

crexx_add_compiler_exit_component(exit_trace_bin Trace)

# The generated TRACE helper imports RexxValue from the consolidated runtime.
# Keep that dependency on consumers, not the bootstrap exit bundle: rxfnsc
# itself needs compiler_exit_bin before it can be compiled.
set(TRACE_RUNTIME_DEPENDS rxfnsc "${CMAKE_BINARY_DIR}/bin/rxfnsc.rxbin")

crexx_add_compiler_exit_runtime_test(
        test_trace_exit
        test_trace_exit.crexx
        EXTRA_DEPENDS ${TRACE_RUNTIME_DEPENDS}
        PASS_REGULAR_EXPRESSION "SUCCESS"
        RUN_SUFFIX ${LIBRPATH}
)

crexx_add_compiler_exit_runtime_test(
        test_trace_negated_string
        test_trace_negated_string.crexx
        EXTRA_DEPENDS ${TRACE_RUNTIME_DEPENDS}
        PASS_REGULAR_EXPRESSION "[ ]*6 \\*-\\*[ ]+return \\\\\\\\flag"
        RUN_SUFFIX ${LIBRPATH}
)

crexx_add_compiler_exit_runtime_test(
        test_trace_results
        test_trace_results.crexx
        EXTRA_DEPENDS ${TRACE_RUNTIME_DEPENDS}
        PASS_REGULAR_EXPRESSION ">=>[ ]+\"42\""
        RUN_SUFFIX ${LIBRPATH}
)

crexx_add_compiler_exit_runtime_test(
        test_trace_llm
        test_trace_llm.crexx
        EXTRA_DEPENDS ${TRACE_RUNTIME_DEPENDS}
        PASS_REGULAR_EXPRESSION "\"format\":\"llm\".*\"file\":\"test_trace_llm\\.crexx\".*\"source\":\"[ ]*return"
        RUN_SUFFIX ${LIBRPATH}
)

crexx_add_compiler_exit_runtime_test(
        test_trace_direct
        test_trace_direct.crexx
        EXTRA_DEPENDS exit_test_support_bin
        RUN_SUFFIX ${CMAKE_BINARY_DIR}/bin/exittestsupport.rxbin ${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin ${LIBRPATH}
)

set(TRACE_CAPTURE_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/trace_capture.cmake")
file(WRITE "${TRACE_CAPTURE_SCRIPT}" [=[
file(MAKE_DIRECTORY "${WORKDIR}")
if(DEFINED TRACE_FILE AND NOT "${TRACE_FILE}" STREQUAL "")
    file(REMOVE "${WORKDIR}/${TRACE_FILE}")
endif()

if(DEFINED ENV_CREXX_TRACE AND NOT "${ENV_CREXX_TRACE}" STREQUAL "")
    set(ENV{CREXX_TRACE} "${ENV_CREXX_TRACE}")
endif()

if(DEFINED ENV_CREXX_TRACE_TO AND NOT "${ENV_CREXX_TRACE_TO}" STREQUAL "")
    set(ENV{CREXX_TRACE_TO} "${ENV_CREXX_TRACE_TO}")
endif()

set(_extra_rxbin_list)
if(DEFINED EXTRA_RXBINS AND NOT "${EXTRA_RXBINS}" STREQUAL "")
    string(REPLACE "|" ";" _extra_rxbin_list "${EXTRA_RXBINS}")
endif()

execute_process(
        COMMAND "${RXVM}" "${RXBIN}" ${_extra_rxbin_list} "${LIBRPATH}"
        WORKING_DIRECTORY "${WORKDIR}"
        RESULT_VARIABLE result
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err
)

if(NOT result EQUAL 0)
    message(FATAL_ERROR "rxvm failed with ${result}\nstdout:\n${out}\nstderr:\n${err}")
endif()

if(DEFINED EXPECT_STDOUT_REGEX AND NOT "${EXPECT_STDOUT_REGEX}" STREQUAL "" AND NOT out MATCHES "${EXPECT_STDOUT_REGEX}")
    message(FATAL_ERROR "stdout did not match '${EXPECT_STDOUT_REGEX}'\nstdout:\n${out}\nstderr:\n${err}")
endif()

if(DEFINED REJECT_STDOUT_REGEX AND NOT "${REJECT_STDOUT_REGEX}" STREQUAL "" AND out MATCHES "${REJECT_STDOUT_REGEX}")
    message(FATAL_ERROR "stdout unexpectedly matched '${REJECT_STDOUT_REGEX}'\nstdout:\n${out}\nstderr:\n${err}")
endif()

if(DEFINED EXPECT_STDERR_REGEX AND NOT "${EXPECT_STDERR_REGEX}" STREQUAL "" AND NOT err MATCHES "${EXPECT_STDERR_REGEX}")
    message(FATAL_ERROR "stderr did not match '${EXPECT_STDERR_REGEX}'\nstdout:\n${out}\nstderr:\n${err}")
endif()

if(DEFINED REJECT_STDERR_REGEX AND NOT "${REJECT_STDERR_REGEX}" STREQUAL "" AND err MATCHES "${REJECT_STDERR_REGEX}")
    message(FATAL_ERROR "stderr unexpectedly matched '${REJECT_STDERR_REGEX}'\nstdout:\n${out}\nstderr:\n${err}")
endif()

if(DEFINED TRACE_FILE AND NOT "${TRACE_FILE}" STREQUAL "")
    set(trace_path "${WORKDIR}/${TRACE_FILE}")
    if(NOT EXISTS "${trace_path}")
        message(FATAL_ERROR "expected trace file ${trace_path} was not created\nstdout:\n${out}\nstderr:\n${err}")
    endif()
    file(READ "${trace_path}" trace_content)
    if(DEFINED EXPECT_FILE_REGEX AND NOT "${EXPECT_FILE_REGEX}" STREQUAL "" AND NOT trace_content MATCHES "${EXPECT_FILE_REGEX}")
        message(FATAL_ERROR "trace file did not match '${EXPECT_FILE_REGEX}'\nfile:\n${trace_content}\nstdout:\n${out}\nstderr:\n${err}")
    endif()
endif()
]=])

function(crexx_add_trace_capture_test TARGET_NAME SOURCE_FILE)
    set(options)
    set(oneValueArgs EXPECT_STDOUT_REGEX REJECT_STDOUT_REGEX EXPECT_STDERR_REGEX REJECT_STDERR_REGEX TRACE_FILE EXPECT_FILE_REGEX ENV_CREXX_TRACE ENV_CREXX_TRACE_TO)
    set(multiValueArgs EXTRA_DEPENDS EXTRA_SOURCE_FILES VM_TARGETS)
    cmake_parse_arguments(TRACE_CAPTURE "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    set(_outputs)
    foreach(_mode IN ITEMS noopt opt)
        set(_base ${TARGET_NAME}_${_mode})
        set(_rxc_flags)
        set(_rxas_flags)
        if(_mode STREQUAL "noopt")
            list(APPEND _rxc_flags -n)
            list(APPEND _rxas_flags -n)
        endif()

        set(_extra_rxbins)
        set(_extra_outputs)
        # Keep the two helper images out of one another's import path.
        set(_extra_imports)
        if(TRACE_CAPTURE_EXTRA_SOURCE_FILES)
            set(_extra_dir "${CMAKE_CURRENT_BINARY_DIR}/${_base}_imports")
            file(MAKE_DIRECTORY "${_extra_dir}")
            set(_extra_imports -i "${_extra_dir}")
        endif()
        foreach(_extra_source IN LISTS TRACE_CAPTURE_EXTRA_SOURCE_FILES)
            get_filename_component(_extra_name ${_extra_source} NAME_WE)
            set(_extra_base "${_extra_dir}/${_extra_name}")
            set(_extra_output "${_extra_base}.rxbin")
            crexx_add_tool_command(
                    OUTPUT ${_extra_output}
                    COMMAND ${CMAKE_COMMAND} -E env RXCP_DISABLE_EXIT=1 $<TARGET_FILE:rxc> -x -i ${CMAKE_BINARY_DIR}/bin ${_rxc_flags} -o ${_extra_base} ${CMAKE_CURRENT_SOURCE_DIR}/${_extra_source}
                    COMMAND $<TARGET_FILE:rxas> ${_rxas_flags} -o ${_extra_base} ${_extra_base}
                    DEPENDS rxc rxas ${CMAKE_CURRENT_SOURCE_DIR}/${_extra_source}
                    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
                    COMMENT "Compiling ${_extra_source} (${_mode})"
            )
            list(APPEND _extra_rxbins ${_extra_output})
            list(APPEND _extra_outputs ${_extra_output})
        endforeach()
        list(JOIN _extra_rxbins "|" _extra_rxbin_arg)

        set(_output ${CMAKE_CURRENT_BINARY_DIR}/${_base}.rxbin)
        crexx_add_tool_command(
                OUTPUT ${_output}
                COMMAND ${CMAKE_COMMAND} -E env RXCP_EXIT_MODULE=rxcexits $<TARGET_FILE:rxc> ${_extra_imports} -i ${CMAKE_BINARY_DIR}/bin ${_rxc_flags} -o ${_base} ${CMAKE_CURRENT_SOURCE_DIR}/${SOURCE_FILE}
                COMMAND $<TARGET_FILE:rxas> ${_rxas_flags} -o ${_base} ${_base}
                DEPENDS rxc rxas ${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin ${TRACE_RUNTIME_DEPENDS} ${CMAKE_CURRENT_SOURCE_DIR}/${SOURCE_FILE} ${TRACE_CAPTURE_EXTRA_DEPENDS} ${_extra_outputs}
                WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
                COMMENT "Compiling ${SOURCE_FILE} with exit (${_mode})"
        )
        list(APPEND _outputs ${_output})
        list(APPEND _outputs ${_extra_outputs})

        set(_vm_targets ${TRACE_CAPTURE_VM_TARGETS})
        if(NOT _vm_targets)
            set(_vm_targets rxvm)
        endif()
        list(LENGTH _vm_targets _vm_target_count)
        foreach(_vm_target IN LISTS _vm_targets)
            if(_vm_target STREQUAL "rxvm")
                set(_vm_executable "${CREXX_RXVM_EXECUTABLE}")
            else()
                set(_vm_executable "$<TARGET_FILE:${_vm_target}>")
            endif()
            set(_test_name ${TARGET_NAME}_${_mode})
            set(_work_name ${_base}_work)
            if(_vm_target_count GREATER 1)
                set(_test_name ${_test_name}_${_vm_target})
                set(_work_name ${_base}_${_vm_target}_work)
            endif()
            add_test(
                    NAME ${_test_name}
                    COMMAND ${CMAKE_COMMAND}
                            -DRXVM=${_vm_executable}
                            -DRXBIN=${_output}
                            -DEXTRA_RXBINS=${_extra_rxbin_arg}
                            -DLIBRPATH=${LIBRPATH}
                            -DWORKDIR=${CMAKE_CURRENT_BINARY_DIR}/${_work_name}
                            -DENV_CREXX_TRACE=${TRACE_CAPTURE_ENV_CREXX_TRACE}
                            -DENV_CREXX_TRACE_TO=${TRACE_CAPTURE_ENV_CREXX_TRACE_TO}
                            -DEXPECT_STDOUT_REGEX=${TRACE_CAPTURE_EXPECT_STDOUT_REGEX}
                            -DREJECT_STDOUT_REGEX=${TRACE_CAPTURE_REJECT_STDOUT_REGEX}
                            -DEXPECT_STDERR_REGEX=${TRACE_CAPTURE_EXPECT_STDERR_REGEX}
                            -DREJECT_STDERR_REGEX=${TRACE_CAPTURE_REJECT_STDERR_REGEX}
                            -DTRACE_FILE=${TRACE_CAPTURE_TRACE_FILE}
                            -DEXPECT_FILE_REGEX=${TRACE_CAPTURE_EXPECT_FILE_REGEX}
                            -P ${TRACE_CAPTURE_SCRIPT}
            )
            crexx_register_test_prep_targets(TESTS ${_test_name}
                    TARGETS ${TARGET_NAME}_bin ${_vm_target})
        endforeach()
    endforeach()

    add_custom_target(${TARGET_NAME}_bin ALL DEPENDS ${_outputs})
    add_dependencies(${TARGET_NAME}_bin compiler_exit_bin ${_vm_targets})
endfunction()

crexx_add_trace_capture_test(
        test_trace_stderr
        test_trace_stderr.crexx
        EXPECT_STDERR_REGEX "[ ]*6 \\*-\\*[ ]+return"
        REJECT_STDOUT_REGEX "return"
)

crexx_add_trace_capture_test(
        test_trace_file
        test_trace_file.crexx
        TRACE_FILE "trace-output.txt"
        EXPECT_FILE_REGEX "\"format\":\"llm\".*\"file\":\"test_trace_file\\.crexx\".*\"source\":\"[ ]*return"
        REJECT_STDOUT_REGEX "return"
        REJECT_STDERR_REGEX "return"
)

crexx_add_trace_capture_test(
        test_trace_normal_quiet
        test_trace_normal_quiet.crexx
        EXPECT_STDOUT_REGEX "TRACE NORMAL QUIET"
        REJECT_STDOUT_REGEX "\\*-\\*"
)

crexx_add_trace_capture_test(
        test_trace_normal_command
        test_trace_normal_command.crexx
        EXPECT_STDOUT_REGEX "\\+\\+\\+[ ]+RC=-3 NOSUCH whatever"
)

crexx_add_trace_capture_test(
        test_trace_env
        test_trace_env.crexx
        ENV_CREXX_TRACE "results"
        ENV_CREXX_TRACE_TO "stderr"
        EXPECT_STDOUT_REGEX "TRACE ENV DONE 42"
        EXPECT_STDERR_REGEX ">=>[ ]+\"42\""
        REJECT_STDOUT_REGEX "\\*-\\*"
)

crexx_add_trace_capture_test(
        test_trace_event_batch
        test_trace_event_batch.crexx
        EXPECT_STDOUT_REGEX ">=>[ ]+\"41\"[\r\n]+[ ]*>V>[ ]+\"41\""
        VM_TARGETS rxvm
)

crexx_add_trace_capture_test(
        test_trace_env_invalid
        test_trace_env.crexx
        ENV_CREXX_TRACE "ras"
        ENV_CREXX_TRACE_TO "stderr"
        EXPECT_STDOUT_REGEX "TRACE ENV DONE 42"
        EXPECT_STDERR_REGEX "\\+\\+\\+[ ]+TRACE ENV invalid CREXX_TRACE value.*ras"
        REJECT_STDERR_REGEX ">>>|>=>"
)

crexx_add_trace_capture_test(
        test_trace_env_ignored
        test_trace_env_ignored.crexx
        ENV_CREXX_TRACE "results"
        ENV_CREXX_TRACE_TO "stderr"
        EXPECT_STDOUT_REGEX "TRACE ENV IGNORED 42"
        REJECT_STDERR_REGEX ">>>|>=>"
)

crexx_add_trace_capture_test(
        test_trace_source_jump
        test_trace_source_jump.crexx
        EXPECT_STDOUT_REGEX ">[ ][ ]>[ ]+test_trace_source_jump_helper\\.crexx"
        REJECT_STDOUT_REGEX "^       >[ ][ ]>"
        EXTRA_SOURCE_FILES test_trace_source_jump_helper.crexx
)

crexx_add_compiler_exit_runtime_test(
        test_trace_namespace_commands
        test_trace_namespace_commands.crexx
        EXTRA_DEPENDS ${TRACE_RUNTIME_DEPENDS}
        PASS_REGULAR_EXPRESSION "TRACE NAMESPACE COMMANDS DONE"
        RUN_SUFFIX ${LIBRPATH}
)

set(TRACE_COMPILE_FAIL_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/trace_compile_fail.cmake")
file(WRITE "${TRACE_COMPILE_FAIL_SCRIPT}" [=[
execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env RXCP_EXIT_MODULE=rxcexits "${RXC}" -i "${BINDIR}" -o "${OUTPUT_BASE}" "${SOURCE}"
        WORKING_DIRECTORY "${WORKDIR}"
        RESULT_VARIABLE result
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err
)

set(combined "${out}${err}")
if(result EQUAL 0)
    message(FATAL_ERROR "Expected compiler failure for ${SOURCE}, but rxc succeeded.\n${combined}")
endif()

if(NOT combined MATCHES "${EXPECTED_REGEX}")
    message(FATAL_ERROR "Expected diagnostic regex '${EXPECTED_REGEX}' for ${SOURCE}.\n${combined}")
endif()
]=])

function(crexx_add_trace_compile_fail_test TARGET_NAME SOURCE_FILE EXPECTED_REGEX)
    add_test(
            NAME ${TARGET_NAME}
            COMMAND ${CMAKE_COMMAND}
                    -DCMAKE_COMMAND=${CMAKE_COMMAND}
                    -DRXC=$<TARGET_FILE:rxc>
                    -DBINDIR=${CMAKE_BINARY_DIR}/bin
                    -DWORKDIR=${CMAKE_CURRENT_BINARY_DIR}
                    -DOUTPUT_BASE=${CMAKE_CURRENT_BINARY_DIR}/${TARGET_NAME}
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/${SOURCE_FILE}
                    -DEXPECTED_REGEX=${EXPECTED_REGEX}
                    -P ${TRACE_COMPILE_FAIL_SCRIPT}
    )
    crexx_register_test_prep_targets(TESTS ${TARGET_NAME}
            TARGETS rxc compiler_exit_bin library)
endfunction()

crexx_add_trace_compile_fail_test(
        test_trace_unknown_option_diagnostic
        test_trace_unknown_option.crexx
        "TRACE at line 4, column 9 .*#TRACE_UNKNOWN_OPTION: unknown TRACE option potato"
)

crexx_add_trace_compile_fail_test(
        test_trace_bad_abbreviation_diagnostic
        test_trace_bad_abbreviation.crexx
        "TRACE at line 4, column 9 .*#TRACE_UNKNOWN_OPTION: unknown TRACE option ras"
)

crexx_finalize_directory_qa_tiers()
