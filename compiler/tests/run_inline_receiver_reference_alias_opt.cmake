file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

execute_process(
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${SOURCE}" "${WORK}/inline_receiver_reference_alias.crexx"
        RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Failed to stage direct-receiver reference-alias source")
endif()

execute_process(
        COMMAND "${RXC}" -i "${IMPORT_DIR}" -o inline_receiver_reference_alias
                "${WORK}/inline_receiver_reference_alias.crexx"
        WORKING_DIRECTORY "${WORK}"
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err
        RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "rxc failed on direct-receiver reference-alias case: ${out}${err}")
endif()

file(READ "${WORK}/inline_receiver_reference_alias.rxas" image)
if(image MATCHES [=[call [^\n]*inline_receiver_reference_alias\.box\.(get|set)\(\)]=])
    message(FATAL_ERROR "Proved direct getter/setter receiver was not inlined:\n${image}")
endif()
if(NOT image MATCHES [=[call[0-9]* [^\n]*inline_receiver_reference_alias\.box\.selfref\(\)]=])
    message(FATAL_ERROR "Reference-producing selfRef() unexpectedly left the conservative call path:\n${image}")
endif()

string(REGEX MATCH [=[[.]meta "inline_receiver_reference_alias[.]main[.]sample"="b" "[^"]*" r([0-9]+)]=]
       sample_binding "${image}")
set(receiver_source_reg "${CMAKE_MATCH_1}")
string(FIND "${image}" "call sample.set(" setter_start)
string(FIND "${image}" "observed = snapshot live" setter_end)
if(sample_binding STREQUAL "" OR setter_start LESS 0 OR setter_end LESS_EQUAL setter_start)
    message(FATAL_ERROR "Direct receiver source/section is missing:\n${image}")
endif()
math(EXPR setter_length "${setter_end} - ${setter_start}")
string(SUBSTRING "${image}" ${setter_start} ${setter_length} setter_section)
# The string component is stored through the same live receiver whose explicit
# reference survives the call. Primitive field storage needs no child locator.
# Match that role independently of actual captures and TRACE rows.
if(NOT setter_section MATCHES "[.]traceevent \"V\"[^\n]*\"r\" ${receiver_source_reg}[^\n]*\"§this\"" OR
   NOT setter_section MATCHES "\n[ \t]+assertinitialized r${receiver_source_reg}(\n|[ \t])" OR
   NOT setter_section MATCHES "\n[ \t]+ssetattr1 r${receiver_source_reg},1,[^\n]+" OR
   setter_section MATCHES "\n[ \t]+(copy|link|linkattr1|unlink|unlinkn) ")
    message(FATAL_ERROR "Reference-targeted direct receiver did not share the caller register:\n${image}")
endif()

execute_process(
        COMMAND "${RXAS}" -o inline_receiver_reference_alias.rxbin inline_receiver_reference_alias
        WORKING_DIRECTORY "${WORK}"
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err
        RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "rxas failed on direct-receiver reference-alias case: ${out}${err}")
endif()

foreach(runner IN ITEMS "${RXVM}" "${RXBVM}")
    execute_process(
            COMMAND "${runner}" "${LIBRARY}" "${WORK}/inline_receiver_reference_alias.rxbin"
            WORKING_DIRECTORY "${WORK}"
            OUTPUT_VARIABLE run_out
            ERROR_VARIABLE err
            RESULT_VARIABLE result)
    string(REPLACE "\r\n" "\n" run_out "${run_out}")
    if(NOT result EQUAL 0 OR NOT run_out STREQUAL "beta\n")
        message(FATAL_ERROR "Reference-alias receiver runtime mismatch for ${runner}: ${run_out}${err}")
    endif()
endforeach()
