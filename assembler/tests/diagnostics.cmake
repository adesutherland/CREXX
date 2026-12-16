cmake_minimum_required(VERSION 3.24)
include("${CMAKE_CURRENT_LIST_DIR}/common.cmake")

function(reject name source message)
    file(WRITE "${root}/${name}.rxas" "${source}")
    compare_assembly("${root}/${name}.rxas" "${name}" "${message}")
endfunction()
set(proc "main() .locals=2\n")
reject(comment "/* outer\n /* inner */" "Error EOS before comment end")
reject(header ".line 1\n" "Source line directives can only be declared inside a procedure")
reject(declaration "ext() .expose=demo.ext\n.line 3\n" "Cannot define source line here")
reject(register [[.meta "demo.x"="b" ".int" r0
]] "Cannot set register metadata here")
reject(incomplete "main() .locals=1" "Error unexpected parse failure")
reject(range "${proc}load r0,9223372036854775808\n" "integer literal is outside the signed 64-bit range")
reject(nan "${proc}load r0,nan(3ff0000000000000)\n" "NaN literal bits must encode a binary64 NaN")
reject(char "${proc}load r0,'\\n'\n" "invalid operand")
reject(string "${proc}say \"no close\n" "Illegal Character")
reject(reserved "${proc}inull\n" "invalid instruction mnemonic")
reject(capsule "${proc}.meta \"demo.f\"=\".inline\" 0x52584930\n" "Binary inline metadata requires an RXI1 hex payload")
reject(jcase "${proc}.jtable words auto\nhere:\n.jcase words 1\n" ".jcase must decorate a same-line label")

# Lemon can suppress subsequent failures during recovery. Require the
# bootstrap parser to report each offending line, including at physical EOF.
function(preserve_good source)
    file(WRITE "${root}/bad.rxas" "${source}")
    execute_process(COMMAND "${BOOT}" -o good "${root}/bad.rxas"
        WORKING_DIRECTORY "${root}/boot" RESULT_VARIABLE status
        OUTPUT_VARIABLE out ERROR_VARIABLE err)
    file(SHA256 "${root}/boot/good.rxbin" after)
    if(status STREQUAL "0" OR NOT status MATCHES "^-?[0-9]+$" OR NOT before STREQUAL after)
        fail("Malformed source accepted or changed the previous image: ${status}")
    endif()
    foreach(fragment IN LISTS ARGN)
        string(FIND "${out}${err}" "${fragment}" position)
        if(position LESS 0)
            fail("Missing '${fragment}' in ${out}${err}")
        endif()
    endforeach()
    if(out MATCHES "Invalid header directive")
        fail("Parser treated a procedure body as header directives: ${out}")
    endif()
endfunction()
run("${BOOT}" -o good "${CMAKE_CURRENT_LIST_DIR}/bifs.rxas")
file(SHA256 "${root}/boot/good.rxbin" before)
preserve_good("${proc}copy r1,\nret" "2:9" "Expecting {operand}")
preserve_good("${proc}copy r1,,r2\nret" "2:9" "Expecting {operand}")
preserve_good("${proc}copy ,\nret" "2:6" "Expecting {operand} or {newline}")
preserve_good([[main() .locals=2 .entry=program-default
ret 0
other() .locals=1
inull
]] [[1:18 - Error at ".entry"]] [[4:1 - Error at "inull"]])
preserve_good([[.globals=0
main() .locals=2
copy r1,
.line "missing"
.task "s",
ret
ext() .expose=unit.ext
.line 3
]] "3:9" "4:1" "5:6" "8:1" "Cannot define source line here")
file(REMOVE_RECURSE "${root}")
