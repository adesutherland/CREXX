cmake_minimum_required(VERSION 3.24)
file(MAKE_DIRECTORY "${WORK}")
set(source "${CMAKE_CURRENT_LIST_DIR}")

function(run_tool output)
    # A successful command that produced no fresh image is a failure.
    file(REMOVE "${WORK}/${output}")
    execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${WORK}"
        OUTPUT_VARIABLE log ERROR_VARIABLE err RESULT_VARIABLE status)
    if(NOT status STREQUAL "0" OR NOT err STREQUAL "" OR NOT EXISTS "${WORK}/${output}")
        message(FATAL_ERROR "${MODE} ${ARGN} returned ${status}\n${log}${err}")
    endif()
    set(report "${log}" PARENT_SCOPE)
endfunction()

function(execute_image image expected status diagnostic)
    foreach(vm IN LISTS RXBVM RXTVM)
        execute_process(COMMAND "${vm}" --no-autoload "${image}"
            WORKING_DIRECTORY "${WORK}" OUTPUT_VARIABLE out ERROR_VARIABLE err
            RESULT_VARIABLE rc)
        if(NOT rc STREQUAL status OR NOT out STREQUAL expected OR
           (diagnostic STREQUAL "" AND NOT err STREQUAL "") OR
           (NOT diagnostic STREQUAL "" AND NOT err MATCHES "${diagnostic}"))
            message(FATAL_ERROR "${MODE} ${vm} ${image} expected ${status} [${expected}] ${diagnostic}\n"
                "received ${rc} [${out}] ${err}")
        endif()
    endforeach()
endfunction()

if(MODE STREQUAL "compiler")
    # Vary only rxc. Keep the assembler at O0 and check the operational
    # difference between literal conversion and direct binary emission.
    foreach(frontend IN ITEMS plain default)
        set(flags)
        if(frontend STREQUAL "plain")
            set(flags -n)
        endif()
        run_tool("${frontend}.rxas" "${RXC}" -x --no-exe-import --no-autoload
            ${flags} -o "${frontend}" "${source}/binary_offset.crexx")
        file(READ "${WORK}/${frontend}.rxas" emitted)
        if((frontend STREQUAL "plain" AND NOT emitted MATCHES "\n[ \t]*(stobin|bcopy) ") OR
           (frontend STREQUAL "default" AND (NOT emitted MATCHES "\n[ \t]*load r[0-9]+,0x070809000[aA]000000" OR emitted MATCHES "\n[ \t]*(stobin|bcopy) ")))
            message(FATAL_ERROR "Missing ${frontend} binary optimization difference in ${emitted}")
        endif()
        run_tool("${frontend}.rxbin" "${RXAS}" -O0 -o "${frontend}" "${frontend}.rxas")
        execute_image("${frontend}.rxbin" "24\n" 0 "")
    endforeach()
    return()
endif()

function(check_case stem expected)
    set(image "${stem}.rxbin")
    run_tool("${image}" "${RXAS}" --stats "-${MODE}" -o "${image}" "${source}/${stem}.rxas")
    string(SUBSTRING "${MODE}" 1 1 level)
    if(NOT report MATCHES "LL_RXAS_STAGE: level=${level}[|]")
        message(FATAL_ERROR "No ${MODE} assembler accounting for ${stem}\n${report}")
    endif()
    if(stem STREQUAL "dead_attribute_after_shrink")
        execute_image("${image}" "" 8 "VM ERROR: Attribute index out of range \\(OUT_OF_RANGE\\)")
    else()
        execute_image("${image}" "${expected}\n" 0 "")
    endif()
endfunction()

# Authored RXAS, never an O0 output used as a golden. The call window has
# hidden actuals. The stem key changes on a back edge. The alias shrink
# must raise the terminal bounds error even though its result is dead.
check_case(typed_copy_call_window "PASS: typed copy call window")
check_case(joined_key_changed_runtime "PASS: H01 changed-key runtime")
check_case(branch_thread_runtime "PASS: K05 branch-thread runtime")
check_case(dead_attribute_after_shrink "")
check_case(binary_offset 24)

# Check the W15 target structurally, allowing register allocation to vary.
# The same executable result must survive the production linker.
run_tool(disassembly.rxas "${RXDAS}" -o disassembly.rxas binary_offset.rxbin)
file(READ "${WORK}/disassembly.rxas" emitted)
set(literal "0x070809000[aA]000000")
set(capsule "[.]meta [^\n]*[=]\"[.]inline\" 0x52584931")
set(operand "${literal}")
if(MODE STREQUAL "O0")
    set(operand "r[0-9]+")
    if(emitted MATCHES "${capsule}")
        message(FATAL_ERROR "Unexpected automatic inline capsule at O0")
    endif()
    run_tool(target.rxbin "${RXAS}" -O0 -o target.rxbin "${source}/binary_offset.expected.rxas")
    execute_image(target.rxbin "24\n" 0 "")
elseif(NOT emitted MATCHES "${capsule}")
    message(FATAL_ERROR "${MODE} did not seal the eligible main procedure")
elseif(emitted MATCHES "\n[ \t]+load r[0-9]+,${literal}")
    message(FATAL_ERROR "${MODE} retained a dead binary load\n${emitted}")
endif()
foreach(op IN ITEMS bgetu8 bgetu16 blen)
    if(NOT emitted MATCHES "\n[ \t]+${op} r[0-9]+,${operand}([, \t\n]|$)")
        message(FATAL_ERROR "${MODE} ${op} differs from the binary offset witness\n${emitted}")
    endif()
endforeach()
run_tool(linked.rxbin "${RXLINK}" -s -o linked.rxbin binary_offset.rxbin)
execute_image(linked.rxbin "24\n" 0 "")
