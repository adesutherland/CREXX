file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

execute_process(
        COMMAND "${RXC}" -i "${IMPORT_DIR}" -o signal_crossed_loop_cleanup "${SOURCE}"
        WORKING_DIRECTORY "${WORK}"
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err
        RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "rxc failed on SIGNAL cleanup case:\n${out}${err}")
endif()

file(READ "${WORK}/signal_crossed_loop_cleanup.rxas" image)
include("${CMAKE_CURRENT_LIST_DIR}/check_indexed_bound_cleanup.cmake")

# The fault exits the indexed-bound locator and the two active descendant
# scopes. They must be retired on the handler entry before its first clause.
string(REGEX MATCH "signalhandler[0-9]+:[\n\r]+[ \t]+sigpop \"OUT_OF_RANGE\"[\n\r]+[ \t]+unlinkn (r[0-9]+),(r[0-9]+)[\n\r]+[ \t]+endlife r[0-9]+"
       handler_cleanup "${image}")
if(NOT handler_cleanup OR CMAKE_MATCH_1 STREQUAL CMAKE_MATCH_2)
    message(FATAL_ERROR "SIGNAL handler lost indexed-bound or descendant-lifetime cleanup")
endif()
