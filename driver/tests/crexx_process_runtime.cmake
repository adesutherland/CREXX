foreach(required IN ITEMS CREXX RXC RXAS RXVM RXBVME RXVME BIN_DIR EXAMPLE_DIR SOURCE_DIR WORK_ROOT)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "Missing ${required}")
    endif()
endforeach()
file(MAKE_DIRECTORY "${WORK_ROOT}")

function(run_checked expected)
    if(example STREQUAL "process_working_directory")
        # Each VM run must rendezvous with its own peer.
        file(REMOVE "${work}/left dir/ready" "${work}/right dir/ready")
    endif()
    execute_process(COMMAND ${ARGN}
        WORKING_DIRECTORY "${work}"
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error
        TIMEOUT 60)
    string(REPLACE "\r\n" "\n" output "${output}")
    if(NOT result STREQUAL "0" OR NOT output STREQUAL "${expected}\n")
        message(FATAL_ERROR "Process runtime regression (${ARGN}): ${result}\n${output}\n${error}")
    endif()
endfunction()

function(prepare_directories)
    file(WRITE "${work}/tool" "${CMAKE_COMMAND}")
    file(WRITE "${work}/marker" "parent")
    foreach(side IN ITEMS left right)
        file(MAKE_DIRECTORY "${work}/${side} dir")
        file(WRITE "${work}/${side} dir/marker" "${side}")
    endforeach()
    # The child must see its own marker both before and after the other
    # child starts. A serialized launch times out instead of passing by luck.
    file(WRITE "${work}/probe.cmake" [=[
        file(READ "marker" side)
        if(side STREQUAL "left")
            set(peer right)
        elseif(side STREQUAL "right")
            set(peer left)
        else()
            message(FATAL_ERROR "Unexpected child directory")
        endif()
        file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/ready" "${side}")
        foreach(attempt RANGE 100)
            if(EXISTS "${CMAKE_CURRENT_BINARY_DIR}/../${peer} dir/ready")
                execute_process(COMMAND "${CMAKE_COMMAND}" -E cat marker)
                return()
            endif()
            execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 0.05)
        endforeach()
        message(FATAL_ERROR "Children did not overlap")
    ]=])
endfunction()

# These examples already exercise full compile/assemble/link and plain VMs in
# classlib QA. Also cover the product driver and both embedded VM variants:
# their complete runtime contains META_PROVIDER requirements even when the
# task itself only performs integer arithmetic.
foreach(example IN ITEMS concurrency_providers concurrency_taskwork concurrency_process_outcomes process_working_directory)
    if(example STREQUAL "concurrency_providers")
        set(expected "PASS: explicit concurrency provider example")
    elseif(example STREQUAL "concurrency_taskwork")
        set(expected "PASS: advanced taskwork example")
    elseif(example STREQUAL "process_working_directory")
        set(expected "PASS: per-child working directories")
    else()
        set(expected "PASS: process providers and failure cleanup")
    endif()
    set(source "${EXAMPLE_DIR}/${example}.crexx")
    if(example STREQUAL "concurrency_process_outcomes" OR example STREQUAL "process_working_directory")
        set(source "${SOURCE_DIR}/${example}.crexx")
    endif()
    foreach(mode IN ITEMS opt noopt)
        set(work "${WORK_ROOT}/${example}-${mode}")
        file(MAKE_DIRECTORY "${work}")
        if(example STREQUAL "process_working_directory")
            prepare_directories()
        endif()
        file(COPY "${source}" DESTINATION "${work}")
        set(flags)
        if(mode STREQUAL "noopt")
            list(APPEND flags -n)
        endif()
        execute_process(COMMAND "${RXC}" ${flags} -i "${BIN_DIR}" "${example}.crexx"
            WORKING_DIRECTORY "${work}" RESULT_VARIABLE result
            OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 60)
        if(NOT result STREQUAL "0")
            message(FATAL_ERROR "Compile ${example}/${mode}: ${result}\n${output}\n${error}")
        endif()
        execute_process(COMMAND "${RXAS}" "${example}"
            WORKING_DIRECTORY "${work}" RESULT_VARIABLE result
            OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 60)
        if(NOT result STREQUAL "0")
            message(FATAL_ERROR "Assemble ${example}/${mode}: ${result}\n${output}\n${error}")
        endif()
        run_checked("${expected}" "${RXVM}" "${example}.rxbin"
            "${BIN_DIR}/library.rxbin" "${BIN_DIR}/classlib.rxbin"
            "${BIN_DIR}/classlib_native.rxbin")
        run_checked("${expected}" "${RXVME}" "${example}.rxbin")
        run_checked("${expected}" "${RXBVME}" "${example}.rxbin")
    endforeach()
    # Force a fresh compile through the actual driver rather than reusing the
    # explicit-compiler artifacts above.
    set(work "${WORK_ROOT}/${example}-driver")
    file(MAKE_DIRECTORY "${work}")
    if(example STREQUAL "process_working_directory")
        prepare_directories()
    endif()
    file(COPY "${source}" DESTINATION "${work}")
    file(REMOVE "${work}/${example}.rxas" "${work}/${example}.rxbin")
    run_checked("${expected}" "${CREXX}" "${example}.crexx")
endforeach()
