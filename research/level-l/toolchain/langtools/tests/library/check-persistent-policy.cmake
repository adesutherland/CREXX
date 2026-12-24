file(STRINGS "${SOURCE}" warning_rows REGEX "^ \\* LL_RESOURCE_WARNING[|]")
list(TRANSFORM warning_rows REPLACE "^ \\* " "")
string(JOIN "\n" expected_warnings ${warning_rows})

execute_process(COMMAND "${VM}" --no-autoload "${FIXTURE}" "${LIBRARY}" "${CORE}" "${ANALYSIS}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE warnings)
if(NOT result STREQUAL "0" OR NOT output STREQUAL "failures=0\n"
        OR NOT warnings STREQUAL "${expected_warnings}\n")
    message(FATAL_ERROR "Persistent reservation policy fixture failed (${result})\n${output}${warnings}")
endif()
