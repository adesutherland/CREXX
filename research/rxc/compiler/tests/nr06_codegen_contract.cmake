cmake_minimum_required(VERSION 3.20)

foreach(required IN ITEMS RXC BIN_DIR SOURCE_DIR WORK_DIR)
    if(NOT DEFINED ${required} OR "${${required}}" STREQUAL "")
        message(FATAL_ERROR "Missing required -D${required}=...")
    endif()
endforeach()

file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${WORK_DIR}")

function(compile_rxas output_stem)
    execute_process(
            COMMAND "${RXC}" -i "${BIN_DIR}" ${ARGN}
                    -o "${WORK_DIR}/${output_stem}"
                    "${SOURCE_DIR}/nr06_call_window_scalar.crexx"
            OUTPUT_VARIABLE out
            ERROR_VARIABLE err
            RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR
                "rxc failed for ${output_stem}:\n${out}${err}")
    endif()
endfunction()

function(assert_count variable pattern expected description)
    string(REGEX MATCHALL "${pattern}" matches "${${variable}}")
    list(LENGTH matches actual)
    if(NOT actual EQUAL expected)
        message(FATAL_ERROR
                "${description}: expected ${expected} matches, found ${actual}")
    endif()
endfunction()

function(assert_matches variable pattern description)
    string(REGEX MATCH "${pattern}" match "${${variable}}")
    if(match STREQUAL "")
        message(FATAL_ERROR "${description}: expected pattern was absent")
    endif()
endfunction()

function(assert_not_matches variable pattern description)
    string(REGEX MATCH "${pattern}" match "${${variable}}")
    if(NOT match STREQUAL "")
        message(FATAL_ERROR "${description}: unexpected pattern was present")
    endif()
endfunction()

compile_rxas(nr06_opt)
compile_rxas(nr06_noopt -n)

foreach(image IN ITEMS nr06_opt nr06_noopt)
    file(READ "${WORK_DIR}/${image}.rxas" ${image})
endforeach()

foreach(mode IN ITEMS opt noopt)
    set(image "${nr06_${mode}}")
    string(REGEX MATCH "\nmain[(][)] [.]locals=([0-9]+)[^\n]*(\n[^\n]+)*" main "${image}")
    set(main_frame "${CMAKE_MATCH_1}")
    string(REGEX MATCH "\nconflictCases[(][)] [.]locals=([0-9]+)[^\n]*(\n[^\n]+)*" conflict "${image}")
    set(conflict_frame "${CMAKE_MATCH_1}")
    if(mode STREQUAL opt)
        set(main_limit 12)
        set(conflict_limit 10)
    else()
        set(main_limit 8)
        set(conflict_limit 9)
    endif()
    if(NOT main OR NOT conflict OR main_frame GREATER main_limit OR conflict_frame GREATER conflict_limit)
        message(FATAL_ERROR "NR-06 ${mode} caller frame budget exceeded or caller missing")
    endif()

    # Callee VALUE ingress can copy or consume an incoming argument. It is
    # separate from preparing fixed-call operands in the two callers.
    set(callers "${main}\n${conflict}")
    assert_not_matches(callers "\n[ \t]+(swap|copy|call) " "${mode} fixed calls retained general window transport")
    assert_count(callers "\n[ \t]+call1 " 7 "${mode} arity-one calls")
    assert_count(callers "\n[ \t]+call2 " 4 "${mode} arity-two calls")
    assert_count(main "\n[ \t]+icopy r[0-9]+,r[0-9]+" 4 "${mode} main integer actual snapshots")
    assert_count(main "\n[ \t]+fcopy r[0-9]+,r[0-9]+" 1 "${mode} main float actual snapshot")
    assert_count(main "\n[ \t]+scopy r[0-9]+,r[0-9]+" 1 "${mode} main string actual snapshot")
    assert_count(conflict "\n[ \t]+icopy r[0-9]+,r[0-9]+" 4 "${mode} two pairs of private integer actuals")

    string(REGEX MATCH "[.]meta \"nr06_call_window_scalar[.]main[.]number\"=\"b\" \"[.]int\" (r[0-9]+)" number_meta "${main}")
    set(number "${CMAKE_MATCH_1}")
    string(REGEX MATCH "[.]meta \"nr06_call_window_scalar[.]main[.]text\"=\"b\" \"[.]string\" (r[0-9]+)" text_meta "${main}")
    set(text "${CMAKE_MATCH_1}")
    if(NOT number_meta OR NOT text_meta)
        message(FATAL_ERROR "NR-06 ${mode} missing caller variables")
    endif()
    string(REGEX REPLACE "\n[ \t]+[.][^\n]*" "" main "${main}")
    string(REGEX REPLACE "\n[ \t]+[.][^\n]*" "" conflict "${conflict}")
    assert_matches(main "call1 [^,]+,incrementRef[(][)],${number}\n" "${mode} live EXPOSE argument")
    foreach(target IN ITEMS optionalInt echoText)
        if(target STREQUAL "optionalInt")
            set(snapshot "icopy")
            set(source "${number}")
            set(flags 256)
        else()
            set(snapshot "scopy")
            set(source "${text}")
            set(flags 768)
        endif()
        string(REGEX MATCH "${snapshot} (r[0-9]+),${source}\n[ \t]+settp (r[0-9]+),${flags}\n[ \t]+call1 [^,]+,${target}[(][)],(r[0-9]+)" site "${main}")
        if(NOT site OR CMAKE_MATCH_1 STREQUAL source OR NOT CMAKE_MATCH_1 STREQUAL CMAKE_MATCH_2 OR NOT CMAKE_MATCH_1 STREQUAL CMAKE_MATCH_3)
            message(FATAL_ERROR "${mode} ${target} lost private argument or passed-status flags")
        endif()
    endforeach()
    # The second ADD in conflictCases passes the same source twice by value.
    string(REGEX MATCHALL "icopy r[0-9]+,r[0-9]+\n[ \t]+icopy r[0-9]+,r[0-9]+\n[ \t]+call2 [^,]+,add[(][)],r[0-9]+,r[0-9]+" additions "${conflict}")
    list(LENGTH additions count)
    if(NOT count EQUAL 2)
        message(FATAL_ERROR "${mode} ADD argument preparations missing")
    endif()
    list(GET additions 1 repeated)
    string(REGEX MATCH "icopy (r[0-9]+),(r[0-9]+)\n[ \t]+icopy (r[0-9]+),(r[0-9]+)\n[ \t]+call2 [^,]+,add[(][)],(r[0-9]+),(r[0-9]+)" site "${repeated}")
    if(NOT CMAKE_MATCH_2 STREQUAL CMAKE_MATCH_4 OR CMAKE_MATCH_1 STREQUAL CMAKE_MATCH_3 OR
       CMAKE_MATCH_1 STREQUAL CMAKE_MATCH_2 OR CMAKE_MATCH_3 STREQUAL CMAKE_MATCH_2 OR
       NOT CMAKE_MATCH_1 STREQUAL CMAKE_MATCH_5 OR NOT CMAKE_MATCH_3 STREQUAL CMAKE_MATCH_6)
        message(FATAL_ERROR "${mode} repeated VALUE inputs lost their independent fixed-call operands")
    endif()
endforeach()
