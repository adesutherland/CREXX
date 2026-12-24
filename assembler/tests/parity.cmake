cmake_minimum_required(VERSION 3.24)
include("${CMAKE_CURRENT_LIST_DIR}/common.cmake")

if(NINJA)
    foreach(target IN ITEMS rxaslib rxas-boot)
        run("${NINJA}" -C "${BUILD}" -t commands "${target}")
        string(REPLACE "\\" "/" graph "${stdout}")
        if(graph MATCHES "/(lemon|re2c)(/|[. ]|$)|/(encoding[.]re|rxasscan[.]c|rxasgrmr[.][ch]|rxas_(opt|flow[a-z_]*)[.]c)")
            fail("Unexpected native assembler dependency in ${target}: ${CMAKE_MATCH_0}")
        endif()
        if(target STREQUAL "rxaslib" AND graph MATCHES "/rxas_dsl[.]c")
            fail("The native assembly library depends on the editor service")
        endif()
    endforeach()
endif()

set(features "${CMAKE_CURRENT_LIST_DIR}/features.rxas")
# File search may add an extension or directory. Neither belongs in the
# requested module name seen by a compiler importing the finished image.
file(COPY "${features}" DESTINATION "${root}/sources")
foreach(request IN ITEMS features features.rxas ../sources/features)
    get_filename_component(expected "${request}" NAME)
    assemble("${request}" identity accept "${RXAS}" -l "${root}/sources")
    run("${RXDAS}" identity.rxbin)
    string(FIND "${stdout}" "* MODULE - ${expected}\n* DESCRIPTION - ${expected}\n" header)
    if(header LESS 0)
        fail("Expected module and description '${expected}' for '${request}'")
    endif()
endforeach()
foreach(flag IN ITEMS -h -?)
    run("${RXAS}" "${flag}")
    string(FIND "${stdout}" "cREXX Assembler\nUsage: rxas " banner)
    if(NOT banner EQUAL 0)
        fail("Expected ADDRESS-compatible rxas ${flag} banner and usage")
    endif()
endforeach()

foreach(producer IN ITEMS boot product)
    if(producer STREQUAL "boot")
        assemble("${features}" features-boot accept)
    else()
        assemble("${features}" features-product accept "${RXAS}" -n)
    endif()
    run("${RXDAS}" "features-${producer}.rxbin")
    # Expectations from the authored source. Ignore physical pool offsets and label names.
    foreach(record IN ITEMS
        [[.globals=2]] [[g1 .expose=demo.total]] [[.expose=demo.answer]] [[.expose=other.fn]]
        [[.meta "demo.box"="b" ".unknown" .class]] [[.meta "demo.box.value"="b" ".int" .attr 1]]
        [[.meta "demo.shape"="b" ".unknown" .interface]] [[.meta "demo.box"="demo.shape" .implements]]
        [[.meta "demo.shape"="method final" "read" ".int" "" .member]] [[.task "demo.answer" procedure]]
        [[.meta "demo.answer"=".inline" 0x5258493100ff0180]]
        [[.srcstep 1 1 17 "source.crexx" 2 0 0 ""]] [[.srcstep 1 1 17 "location" 1 1 2 "example"]]
        [[.traceevent "V" 6 "R" "I" "r" 0 1 1 0 "example" ""]]
        [[load r0,-9223372036854775808]] [[load r1,9223372036854775807]]
        [[load r1,inf]] [[load r1,-inf]] [[load r1,nan(fff8000000001234)]]
        [[load r1,12.34d]] [[blen r3,0x0080ff]] [[jumps r2,]] [[ret 42]])
        string(FIND "${stdout}" "${record}" index)
        if(index LESS 0)
            fail("${producer} image lost expected record '${record}'")
        endif()
    endforeach()
endforeach()

# Test actual -l lookup. The spelling of the input path is part of the image.
run("${BOOT}" -l "${CMAKE_CURRENT_LIST_DIR}" -o lookup features)
file(SHA256 "${root}/boot/lookup.rxbin" expected)
foreach(flag IN ITEMS -n -O -d)
    run("${BOOT}" "${flag}" -l "${CMAKE_CURRENT_LIST_DIR}" -o "opt${flag}" features)
    if(flag STREQUAL "-d" AND NOT stdout MATCHES "DEBUG: Token 9 [(]KW_GLOBALS[)]")
        fail("Missing bootstrap token trace")
    endif()
    file(SHA256 "${root}/boot/opt${flag}.rxbin" actual)
    if(NOT actual STREQUAL expected)
        fail("${flag} changed unoptimised output")
    endif()
endforeach()
foreach(option IN ITEMS "h;help;rxas-boot" "v;version;.+" "c;license;MIT")
    list(GET option 0 short)
    list(GET option 1 long)
    list(GET option 2 marker)
    run("${BOOT}" "-${short}")
    set(brief "${stdout}")
    run("${BOOT}" "--${long}")
    if(NOT stdout STREQUAL brief OR NOT stdout MATCHES "${marker}")
        fail("Inconsistent -${short} and --${long}")
    endif()
endforeach()

file(WRITE "${root}/mixed.rxas" "* comment\r\n.GLOBALS=0\rmain() .locals=1\n  load R0,41\r\n  ret R0")
assemble("${root}/mixed.rxas" mixed accept)
assemble("${root}/mixed.rxas" mixed-product accept "${RXAS}" -n)
# Adjacent byte escapes may form one Unicode scalar. An arbitrary binary
# literal and a backslash followed by a non-hex multibyte character are legal.
file(WRITE "${root}/escapes.rxas" [=[main() .locals=3
  load r0,"\xc2\xa7"
  load r1,0xff
  load r2,"\x三"
  ret 0
]=])
assemble("${root}/escapes.rxas" escapes accept)
assemble("${root}/escapes.rxas" escapes-product accept "${RXAS}" -n)
foreach(image IN ITEMS escapes escapes-product)
    run("${RXDAS}" "${image}.rxbin")
    foreach(value IN ITEMS [[load r0,"§"]] [[load r1,0xff]] [[load r2,"\\x三"]])
        string(FIND "${stdout}" "${value}" found)
        if(found LESS 0)
            fail("${image} lost expected literal ${value}")
        endif()
    endforeach()
endforeach()


file(GLOB_RECURSE sources
    "${SOURCE}/assembler/parsingtests/*.rxas"
    "${SOURCE}/compiler/tests/golden/opt/*.rxas"
    "${SOURCE}/linker/tests/*.rxas"
    "${SOURCE}/interpreter/tests/*jump_table*.rxas"
    "${SOURCE}/interpreter/tests/*persistent_worker*.rxas")
set(count 0)
set(rejected 0)
foreach(source IN LISTS sources)
    math(EXPR count "${count}+1")
    get_filename_component(filename "${source}" NAME)
    if(filename MATCHES "^tests_jump_table_bad_")
        # Each also has a specific diagnostic oracle in the VM jump-table panel.
        set(expectation "Error")
        math(EXPR rejected "${rejected}+1")
    elseif(filename STREQUAL "test_04_errors.rxas")
        set(expectation "invalid instruction mnemonic")
        math(EXPR rejected "${rejected}+1")
    else()
        set(expectation accept)
    endif()
    assemble("${source}" "case${count}" "${expectation}")
    if(filename STREQUAL "tests_jump_table_bad_utf8.rxas")
        set(expectation "jump table string key is not valid UTF-8")
    elseif(NOT expectation STREQUAL "accept")
        set(expectation "reject")
    endif()
    assemble("${source}" "product${count}" "${expectation}" "${RXAS}" -n)
endforeach()
if(count LESS 100 OR NOT rejected OR rejected EQUAL count)
    fail("Incomplete RXAS fixture set")
endif()
message(STATUS "${count} corpus checks, including ${rejected} rejections")
file(REMOVE_RECURSE "${root}")
