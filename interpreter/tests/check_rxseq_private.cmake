function(capture fixture length expected)
    set(profile "${CMAKE_CURRENT_BINARY_DIR}/sequence-private-${fixture}-${length}.rxseq")
    set(report "${CMAKE_CURRENT_BINARY_DIR}/sequence-private-${fixture}-${length}.csv")
    execute_process(COMMAND "${VM}" --no-autoload "${${fixture}}"
            RESULT_VARIABLE ordinary_rc OUTPUT_VARIABLE ordinary ERROR_VARIABLE ordinary_err)
    execute_process(COMMAND "${VM}" --no-autoload "--sequence-count=${length}"
            "--sequence-output=${profile}" "${${fixture}}"
            RESULT_VARIABLE rc OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT ordinary_rc EQUAL 0 OR NOT rc EQUAL 0 OR NOT ordinary STREQUAL "${expected}\n"
            OR NOT output STREQUAL ordinary OR NOT ordinary_err STREQUAL "" OR NOT error STREQUAL "")
        message(FATAL_ERROR "${fixture} runtime output changed (${ordinary_rc}, ${rc}):\n${ordinary}${ordinary_err}${output}${error}")
    endif()
    execute_process(COMMAND "${RXSEQ}" "${profile}" "${${fixture}}" "--output=${report}"
            RESULT_VARIABLE rc ERROR_VARIABLE error)
    if(NOT rc EQUAL 0 OR NOT error STREQUAL "")
        message(FATAL_ERROR "RXSEQ failed for ${fixture} (${rc}): ${error}")
    endif()
    file(STRINGS "${report}" candidates)
    set(candidates "${candidates}" PARENT_SCOPE)
endfunction()

function(require_count pattern expected)
    set(actual 0)
    foreach(candidate IN LISTS candidates)
        string(FIND "${candidate}" ",candidate,\"${pattern}\"," match)
        if(NOT match EQUAL -1 AND candidate MATCHES "^[0-9]+,([0-9]+),")
            math(EXPR actual "${actual}+${CMAKE_MATCH_1}")
        endif()
    endforeach()
    if(NOT actual EQUAL expected)
        message(FATAL_ERROR "Expected ${expected} executions of ${pattern}, observed ${actual}")
    endif()
endfunction()

set(relink "UNLINK_REG(r1) | LINKREF_REG_REG(r1,r2)")
set(materialize "LINKATTR1_REG_REG_INT(r1,r2,c1) | COPY_REG_REG(r3,r1)")
set(r1_pass "PASS: PERF2-05 Exact Reference Relink")
set(r2_pass "PASS: PERF2-05 Partial Reference Materialization")

# The exact relink skips LINKREF, while both invalid sources dispatch it.
capture(R1 2 "${r1_pass}")
require_count("${relink}" 2)
require_count("LINKREF_REG_REG(r1,r2) | UNLINK_REG(r1)" 1)
require_count("LOAD_REG_STRING(r1,c1) | SEQ_REG_REG_STRING(r2,r3,c1)" 3)

# A longer window must also break when it starts before the private handler.
capture(R1 3 "${r1_pass}")
require_count("LINKREF_REG_REG(r1,r2) | UNLINK_REG(r1) | LINKREF_REG_REG(r1,r3)" 0)
require_count("SIGBR_ID_STRING(c1,c2) | UNLINK_REG(r1) | LINKREF_REG_REG(r1,r2)" 2)

# Only the plain-value materialization dispatches the canonical COPY/UNLINK.
capture(R2 2 "${r2_pass}")
require_count("${materialize}" 1)
require_count("LOAD_REG_STRING(r1,c1) | LINKATTR1_REG_REG_INT(r1,r2,c2)" 2)
require_count("REFVALID_REG_REG(r1,r2) | IEQ_REG_REG_INT(r3,r1,c1)" 3)
capture(R2 3 "${r2_pass}")
require_count("${materialize} | UNLINK_REG(r1)" 1)
