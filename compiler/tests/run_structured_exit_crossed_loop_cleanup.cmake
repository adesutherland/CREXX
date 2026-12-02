file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

execute_process(
        COMMAND "${RXC}" -i "${IMPORT_DIR}" -o structured_exit_crossed_loop_cleanup "${SOURCE}"
        WORKING_DIRECTORY "${WORK}"
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err
        RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "rxc failed on structured-exit cleanup case:\n${out}${err}")
endif()

file(READ "${WORK}/structured_exit_crossed_loop_cleanup.rxas" image)
include("${CMAKE_CURRENT_LIST_DIR}/check_indexed_bound_cleanup.cmake")

# Capture the outer loop identity, then verify that the transfer inside the
# inner loop restores both indexed-bound links and targets that outer loop.
foreach(transfer IN ITEMS iterate leave)
    if(transfer STREQUAL "iterate")
        set(destination doinc)
    else()
        set(destination doend)
    endif()
    string(REGEX MATCHALL "l[0-9]+dostart:|[.]srcstep [^\n]*\"[ ]*${transfer} outer\"|unlinkn r[0-9]+,r[0-9]+|br l[0-9]+${destination}" events "${image}")
    set(outer "")
    set(inner "")
    set(follow FALSE)
    set(restored FALSE)
    set(verified FALSE)
    foreach(event IN LISTS events)
        if(event MATCHES "^(l[0-9]+)dostart:")
            set(outer "${inner}")
            set(inner "${CMAKE_MATCH_1}")
        elseif(event MATCHES "^[.]srcstep")
            set(follow TRUE)
            set(restored FALSE)
        elseif(follow AND event MATCHES "^unlinkn (r[0-9]+),(r[0-9]+)$")
            if(NOT CMAKE_MATCH_1 STREQUAL CMAKE_MATCH_2)
                set(restored TRUE)
            endif()
        elseif(follow)
            if(restored AND outer AND event STREQUAL "br ${outer}${destination}")
                set(verified TRUE)
                break()
            endif()
            set(follow FALSE)
        endif()
    endforeach()
    if(NOT verified)
        message(FATAL_ERROR "Labelled ${transfer} lost its outer target or indexed-bound cleanup")
    endif()
endforeach()
