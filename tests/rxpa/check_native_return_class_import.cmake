execute_process(
        COMMAND "${RXC}" --no-exe-import -i "${IMPORT_PATH}" -o "${OUTPUT_BASE}" "${SOURCE}"
        RESULT_VARIABLE compile_result
        OUTPUT_VARIABLE compile_output
        ERROR_VARIABLE compile_error
        TIMEOUT 20)

if(NOT compile_result EQUAL 0)
    message(FATAL_ERROR
            "RXPA native return-class import did not complete (${compile_result}):\n"
            "${compile_output}${compile_error}")
endif()

# A Rexx export names its resolved class. Each native dependency keeps
# the spelling in the provider's registration, even in the same program.
file(READ "${OUTPUT_BASE}.rxas" rxas)
foreach(expected IN ITEMS
        [=[.meta "provider_import.packed_mean"="b" ".float" packed_mean() "values=.rxfnsg..packedfloat"]=]
        [=[.meta "rxstats.mean"="b" ".float" rxstats.mean() "values=.packedfloat"]=]
        [=[.meta "rxvector.decodef32le"="b" ".rxfnsg..packedfloat" rxvector.decodef32le() "data=.binary"]=])
    string(FIND "${rxas}" "${expected}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Missing callable signature: ${expected}")
    endif()
endforeach()
message(STATUS "PASS: RXPA native and Rexx class signatures")
