file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/LegacyInlineFixture.cmake")

# Handwritten witness for the temporary receiver, independently at compiler
# and assembly level (the assembler may choose a different register):
#   attrlink R,receiver,1
#   call3 result,rxfnsb.abbrev(),R,candidate,minimum
#   ...
#   handler: sigpop "INVALID_ARGUMENTS"
#            unlink R
# The separate OTHER handler also unlinks a register. It cannot prove that
# the link passed to the signalling BIF was released.
function(check_temporary_receiver image)
    string(REGEX MATCH "call3 r[0-9]+,rxfnsb\\.abbrev\\(\\),(r[0-9]+),"
           residual_call "${${image}}")
    set(receiver "${CMAKE_MATCH_1}")
    if(NOT residual_call OR NOT ${image} MATCHES "attrlink ${receiver}," OR
       NOT ${image} MATCHES
       "sigpop \"INVALID_ARGUMENTS\"[^\n\r]*[\n\r]+[ \t]+unlink ${receiver}([ \t\r\n]|$)")
        message(FATAL_ERROR "${image} lost the ABBREV receiver or its SIGNAL cleanup")
    endif()
endfunction()

set(runners "${RXBVM}")
if(DEFINED RXTVM AND NOT RXTVM STREQUAL "")
    list(PREPEND runners "${RXTVM}")
endif()

# The C ABBREV template proves the wrapper's receiver is read-only. The
# wrapper may then inline on a temporary, leaving the signalling BIF call.
crexx_legacy_inline_imports(receiver_imports
        MODULES rxfnsb/rexx/abbrev classlib/Rexx
        LIBRARIES "${LIBRARY}" "${CLASSLIB}")
foreach(mode IN ITEMS opt noopt public)
    set(imports "${IMPORT_DIR}")
    set(opt_args)
    if(mode STREQUAL "opt")
        set(imports "${receiver_imports}")
        set(opt_args -x --no-exe-import)
    elseif(mode STREQUAL "noopt")
        set(opt_args -n)
    endif()

    execute_process(
            COMMAND "${RXC}" -i "${imports}" ${opt_args}
                    -o "inline_receiver_signal_cleanup_${mode}" "${SOURCE}"
            WORKING_DIRECTORY "${WORK}"
            OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "rxc ${mode} failed:\n${out}${err}")
    endif()

    set(base "${WORK}/inline_receiver_signal_cleanup_${mode}")
    file(READ "${base}.rxas" compiler_rxas)
    if(NOT mode STREQUAL "noopt")
        if(NOT compiler_rxas MATCHES "attrlink r[0-9]+,[^\n]+" OR
           NOT compiler_rxas MATCHES
           "signalhandler0:[\n\r]+[ \t]+sigpop \"OTHER\"[^\n\r]*[\n\r]+[ \t]+unlink r[0-9]+")
            message(FATAL_ERROR
                    "optimized live-receiver SIGNAL handler lost its unlink:\n${compiler_rxas}")
        endif()
        if(compiler_rxas MATCHES
           "call[0-9]* [^\n]*§inline_receiver_signal_cleanup\\.receivertoken\\.mutateandsignal\\(\\)")
            message(FATAL_ERROR
                    "optimized regression retained ReceiverToken.mutateAndSignal():\n${compiler_rxas}")
        endif()
    endif()
    if(mode STREQUAL "opt")
        if(compiler_rxas MATCHES
           "call[0-9]* [^\n]*§rexx\\.rexx\\.abbrev\\(\\)")
            message(FATAL_ERROR
                    "optimized regression retained the Rexx.abbrev() wrapper call:\n${compiler_rxas}")
        endif()
        check_temporary_receiver(compiler_rxas)
    else()
        if(mode STREQUAL "noopt" AND NOT compiler_rxas MATCHES
           "call[0-9]* [^\n]*§inline_receiver_signal_cleanup\\.receivertoken\\.mutateandsignal\\(\\)")
            message(FATAL_ERROR
                    "no-opt control unexpectedly removed ReceiverToken.mutateAndSignal():\n${compiler_rxas}")
        endif()
        if(NOT compiler_rxas MATCHES
           "call[0-9]* [^\n]*§rexx\\.rexx\\.abbrev\\(\\)")
            message(FATAL_ERROR
                    "${mode} control unexpectedly removed Rexx.abbrev():\n${compiler_rxas}")
        endif()
    endif()

    execute_process(
            COMMAND "${RXAS}" -o "${base}.rxbin" "${base}"
            WORKING_DIRECTORY "${WORK}"
            OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "rxas ${mode} failed:\n${out}${err}")
    endif()

    execute_process(
            COMMAND "${RXDAS}" -o "${base}.dis.rxas" "${base}.rxbin"
            WORKING_DIRECTORY "${WORK}"
            OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "rxdas ${mode} failed:\n${out}${err}")
    endif()
    if(NOT mode STREQUAL "noopt")
        file(READ "${base}.dis.rxas" final_rxas)
        if(mode STREQUAL "opt")
            check_temporary_receiver(final_rxas)
        endif()
        if(NOT final_rxas MATCHES
           "sigpop \"OTHER\"[^\n\r]*[\n\r]+[ \t]+unlink r[0-9]+")
            message(FATAL_ERROR
                    "assembled optimized image lost live-receiver SIGNAL cleanup:\n${final_rxas}")
        endif()
    endif()

    execute_process(
            COMMAND "${RXLINK}" -s -o "${WORK}/linked_${mode}"
                    "${base}.rxbin" "${LIBRARY}" "${CLASSLIB}"
            WORKING_DIRECTORY "${WORK}"
            OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "rxlink ${mode} failed:\n${out}${err}")
    endif()

    foreach(runner IN LISTS runners)
        execute_process(
                COMMAND "${runner}" "${WORK}/linked_${mode}.rxbin"
                WORKING_DIRECTORY "${WORK}"
                OUTPUT_VARIABLE run_out ERROR_VARIABLE err RESULT_VARIABLE rc)
        string(REPLACE "\r\n" "\n" run_out "${run_out}")
        if(NOT rc EQUAL 0 OR
           NOT run_out STREQUAL "PASS: inline receiver signal cleanup\n")
            message(FATAL_ERROR
                    "${mode} runtime mismatch for ${runner}: ${run_out}${err}")
        endif()
    endforeach()
endforeach()
