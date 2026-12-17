cmake_minimum_required(VERSION 3.24)
file(MAKE_DIRECTORY "${WORK}")

function(run_tool)
    execute_process(COMMAND ${ARGV} WORKING_DIRECTORY "${WORK}"
        RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 30)
    if(NOT status STREQUAL "0" OR NOT "${out}${err}" STREQUAL "")
        message(FATAL_ERROR "${ARGV} failed (${status})\n${out}${err}")
    endif()
endfunction()

function(check_image image)
    foreach(vm IN LISTS RXBVM RXTVM)
        execute_process(COMMAND "${vm}" --no-autoload "${image}" WORKING_DIRECTORY "${WORK}"
            RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 15)
        string(REPLACE "\r\n" "\n" out "${out}")
        if(NOT status STREQUAL "0" OR NOT out STREQUAL "PASS: nested reference ownership\n" OR NOT err STREQUAL "")
            message(FATAL_ERROR "${vm} ${image} returned ${status}\n${out}${err}")
        endif()
    endforeach()
endfunction()

set(source "${CMAKE_CURRENT_LIST_DIR}/nested_owner.rxas")
foreach(mode IN ITEMS n O1)
    run_tool("${RXAS}" "-${mode}" -o "${mode}" "${source}")
    foreach(link_mode IN ITEMS inline retained)
        set(flags)
        if(link_mode STREQUAL "retained")
            set(flags --no-inline)
        endif()
        set(stem "${mode}-${link_mode}")
        run_tool("${RXLINK}" ${flags} -o "${stem}" "${mode}.rxbin")
        check_image("${stem}.rxbin")
    endforeach()
endforeach()

# In main only the owner needs its own activation. The forwarding wrapper
# and the wrapper of the known scalar leaf must have been spliced.
run_tool("${RXDAS}" -o "linked.rxas" "O1-inline.rxbin")
file(READ "${WORK}/linked.rxas" listing)
string(FIND "${listing}" "\nmain()" first)
string(FIND "${listing}" "\nowner()" last)
if(first LESS 0 OR last LESS_EQUAL first)
    message(FATAL_ERROR "Missing main or owner procedure")
endif()
math(EXPR size "${last} - ${first}")
string(SUBSTRING "${listing}" ${first} ${size} main)
if(NOT main MATCHES "call1[ \t]+[^\n]*,owner\\(\\)," OR
   NOT main MATCHES "call2[ \t]+[^\n]*,borrow\\(\\)," OR
   main MATCHES "call[0-4]?[ \t]+[^\n]*(forward|known_leaf_wrapper|identity)\\(\\)")
    message(FATAL_ERROR "Unexpected retained calls in main\n${main}")
endif()

# Build an RXI1 record an older producer could emit for owner(). Borrow
# only the active catalogue digest from a valid seal. The header and cells
# below are hand-encoded against the RXI1 format.
run_tool("${RXDAS}" -o "seals.rxas" "O1.rxbin")
file(READ "${WORK}/seals.rxas" sealed)
string(REGEX MATCH "\\.inline\" 0x52584931([0-9a-fA-F]+)" match "${sealed}")
if(NOT match)
    message(FATAL_ERROR "Missing RXI1 seal for catalogue digest")
endif()
string(SUBSTRING "${CMAKE_MATCH_1}" 0 8 digest)
string(CONCAT legacy "52584931" "${digest}"
    "01010100" "03000300" "58000000" "00000000" "00000000" "01000000" "00000000"
    "01000b00" "04000600626f72726f77" # procedure constant borrow(), 11 cell words
    "c09f0002"                         # setattrs r0,1
    "c101010000f810000001"             # call2 r1,borrow(),r0,a1
    "010200")                          # assign 0 to return slot r2
file(READ "${source}" program)
file(WRITE "${WORK}/legacy.rxas" "${program}\n.meta \"legacy.rxas#owner\"=\".inline\" 0x${legacy}\n")
run_tool("${RXAS}" --no-seal-inline -n -o "legacy" "${WORK}/legacy.rxas")
run_tool("${RXLINK}" -o "legacy-linked" "legacy.rxbin")
check_image("legacy-linked.rxbin")
