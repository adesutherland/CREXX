file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

execute_process(
        COMMAND "${RXC}" -i "${IMPORT_DIR}" -o inline_loop_bound_early_return_cleanup "${SOURCE}"
        WORKING_DIRECTORY "${WORK}"
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err
        RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "rxc failed on inline loop-bound early-return cleanup case:\n${out}${err}")
endif()

file(READ "${WORK}/inline_loop_bound_early_return_cleanup.rxas" image)
include("${CMAKE_CURRENT_LIST_DIR}/check_indexed_bound_cleanup.cmake")
if(image MATCHES "[ \t]call[0-9]*[ \t][^\n]*find\\(\\)")
    message(FATAL_ERROR "optimized cleanup case retained the find() call:\n${image}")
endif()

# Both links used by the indexed bound must end on the early-return path.
# Its copied result must survive both restores.
string(REGEX MATCH "icopy (r[0-9]+),r[0-9]+[\r\n]+[ \t]+unlinkn (r[0-9]+),(r[0-9]+)[\r\n]+[ \t]+br l[0-9]+bexprend"
       result_cleanup_path "${image}")
if(NOT result_cleanup_path OR CMAKE_MATCH_1 STREQUAL CMAKE_MATCH_2 OR
   CMAKE_MATCH_1 STREQUAL CMAKE_MATCH_3 OR CMAKE_MATCH_2 STREQUAL CMAKE_MATCH_3)
    message(FATAL_ERROR "Inlined early return lost its independent result or two bound cleanups: ${result_cleanup_path}")
endif()
