cmake_minimum_required(VERSION 3.24)

# Exercise compiler-only RXBINs through the real assembler, linker and compiler.
string(RANDOM LENGTH 16 nonce)
set(root "${CMAKE_CURRENT_BINARY_DIR}/import-image-${nonce}")
if(EXISTS "${root}")
    message(FATAL_ERROR "Test directory already exists: ${root}")
endif()
set(full "${root}/full")
set(staged "${root}/staged")
set(consumer "${root}/consumer")
set(bundle "${root}/bundle")
set(algebra "${root}/math")
set(imports "${root}/imports")
file(MAKE_DIRECTORY "${full}" "${staged}" "${consumer}" "${bundle}" "${algebra}" "${imports}")
set(original "${full}/api.rxbin")
set(image "${staged}/api.rxbin")

function(fail reason)
    file(REMOVE_RECURSE "${root}")
    message(FATAL_ERROR "${reason}")
endfunction()

function(run directory)
    execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${directory}" RESULT_VARIABLE status
        OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT status STREQUAL "0")
        fail("${ARGN} exited ${status}\n${output}${error}")
    endif()
endfunction()

function(require_fragment content fragment)
    string(FIND "${${content}}" "${fragment}" at)
    if(at EQUAL -1)
        fail("Missing '${fragment}' in ${content}")
    endif()
endfunction()

function(assemble text)
    file(WRITE "${full}/api.rxas" "${text}")
    # Preserve the exact authored contracts, including the artificial RXI1
    # binary. Optimising assembly replaces it with the verified procedure.
    run("${full}" "${RXAS}" -n api.rxas)
endfunction()

function(stage)
    run("${full}" "${PROJECTOR}" "${original}" "${image}")
endfunction()

# Private local slots, source events and procedure addresses may change.
# The public inline payloads include semicolons, embedded NULs and non-UTF-8 bytes.
set(provider [[
.meta "demo.box"="b" ".unknown" .class
.meta "demo.box.value"="b" ".int" .attr 1
.meta "demo.shape"="b" ".unknown" .interface
.meta "demo.box"="demo.shape" .implements
.meta "demo.shape"="method final" "read" ".int" "" .member
.globals=2
g1 .expose=demo.total
boot() .locals=0
    .meta "demo.boot"="b" ".void" boot() ""
    .meta "demo.boot"=".initializer" ".void" boot() ""
    ret
PRIVATE() .locals=LOCALS
    .meta "demo.PRIVATE"="b" ".void" PRIVATE() ""
    .meta "demo.PRIVATE.x"="b" ".int" r0
    .meta "demo.PRIVATE.folded"="b" ".string" "PRIVATE"
    .meta "demo.total"="b" ".int" g1
    .meta "demo.total"="b" ".int" "42"
    .srcstep 1 1 17 "location" 1 1 2 "PRIVATE source"
    .traceevent "V" 6 "R" "I" "r" 0 1 1 0 "PRIVATE" ""
    say "PRIVATE implementation"
    EXTRA
    ret
read() .locals=0
    .meta "demo.box.read"="b" ".int" read() ""
    ret 3
answer() .locals=0 .expose=demo.answer
    .meta "demo.answer"="b" ".int" answer() ""
    .task "demo.answer" procedure
    .meta "demo.answer"=".inline" "I4;a;b"
    .meta "demo.answer"=".inline" "I5;body"
    .meta "demo.answer"=".inline" "I6;body"
    .meta "demo.answer"=".inline" "I7;dependency"
    .meta "demo.answer"=".inline" 0x5258493100FF0180
    ret 7
ordinary() .locals=0 .expose=demo.ordinary
    .meta "demo.ordinary"="b" ".int" ordinary() ""
    ret 6
native() .expose=ext.native
    .meta "ext.native"="b" ".int" native() "value=.int"
    .meta "ext.native"=".provider.optional" "native-kit"
    .meta "ext.native"=".autoload" "native-image"
]])

string(REPLACE "PRIVATE" "hidden" source "${provider}")
string(REPLACE "LOCALS" "1" source "${source}")
string(REPLACE "EXTRA" "" source "${source}")
assemble("${source}")
stage()
file(READ "${image}" first HEX)
file(READ "${original}" full_bytes HEX)
file(SIZE "${image}" image_size)
file(SIZE "${original}" full_size)
if(NOT image_size LESS full_size)
    fail("Projected image size ${image_size} is not smaller than ${full_size}")
endif()
run("${consumer}" "${RXDAS}" -p -g -o dump.rxas "${image}")
file(READ "${consumer}/dump.rxas" dump)
string(TOLOWER "${dump}" dump)
foreach(fragment IN ITEMS "demo.answer" ".int" "demo.box.read" "demo.box.value" ".attr 1"
        ".implements" [["method final"]] "g0" [["42"]] "meta-provider" "flags=0" [["native-kit"]]
        "meta-autoload" [["native-image"]] "meta-initializer" [["demo.boot"]] "meta-task-target"
        "i4;a;b" "i5;body" "i6;body" "i7;dependency" "5258493100ff0180")
    require_fragment(dump "${fragment}")
endforeach()
if(dump MATCHES "hidden|location")
    fail("Private implementation leaked into compiler import image")
endif()

# Separate the writes even on filesystems with coarse timestamp resolution.
file(TIMESTAMP "${image}" prior_time "%s.%f" UTC)
run("${full}" "${CMAKE_COMMAND}" -E sleep 2)
string(REPLACE "PRIVATE" "different" variant "${provider}")
string(REPLACE "LOCALS" "4" variant "${variant}")
string(REPLACE "answer()" "different_assembly_label()" variant "${variant}")
string(REPLACE "EXTRA" [[say "another private instruction"
    .meta "demo.total"="b" ".int" g1]] variant "${variant}")
assemble("${variant}")
file(READ "${original}" changed HEX)
if(changed STREQUAL full_bytes)
    fail("Private edit did not change the full RXBIN")
endif()
stage()
file(READ "${image}" changed HEX)
file(TIMESTAMP "${image}" new_time "%s.%f" UTC)
if(NOT changed STREQUAL first OR NOT new_time STREQUAL prior_time)
    fail("Private edit changed the projected bytes or timestamp")
endif()

function(check_public_edit before after)
    string(REPLACE "${before}" "${after}" variant "${source}")
    assemble("${variant}")
    stage()
    file(READ "${image}" changed HEX)
    if(changed STREQUAL first)
        fail("Public edit to ${before} did not change the projected image")
    endif()
endfunction()
check_public_edit([[".int" answer()]] [[".float" answer()]])
check_public_edit([["native-kit"]] [["other-provider"]])
check_public_edit([["I4;a;b"]] [["I4;a;c"]])
check_public_edit([["I5;body"]] [["I5;edit"]])
check_public_edit([["I6;body"]] [["I6;edit"]])
check_public_edit([["I7;dependency"]] [["I7;different"]])
check_public_edit("5258493100FF0180" "5258493100FF0181")
check_public_edit([["42"]] [["43"]])

# Optimised assembly seals both private and exported procedures. Only
# exported contracts are compiler inputs. The linker still needs both.
file(WRITE "${full}/api.rxas" "${source}")
run("${full}" "${RXAS}" -O1 api.rxas)
run("${full}" "${RXDAS}" -o full.rxas api.rxbin)
file(READ "${full}/full.rxas" listing)
require_fragment(listing [["api.rxas#hidden"=".inline" 0x52584931]])
stage()
run("${staged}" "${RXDAS}" -o staged.rxas api.rxbin)
file(READ "${staged}/staged.rxas" listing)
require_fragment(listing [["demo.ordinary"=".inline" 0x52584931]])
if(listing MATCHES "api.rxas#hidden")
    fail("Private RXI1 seal leaked into compiler imports")
endif()
file(READ "${image}" sealed HEX)
string(REPLACE "hidden implementation" "edited body" edited "${source}")
file(WRITE "${full}/api.rxas" "${edited}")
run("${full}" "${RXAS}" -O1 api.rxas)
stage()
file(READ "${image}" projected HEX)
if(NOT sealed STREQUAL projected)
    fail("Private body changed the optimised compiler import")
endif()

# Independent modules in an archive, then one jointly linked/shared pool.
assemble("${source}")
file(WRITE "${full}/other.rxas" [[
.globals=0
second() .locals=0 .expose=other.second
 .meta "other.second"="b" ".int" second() ""
 ret 1
]])
run("${full}" "${RXAS}" other.rxas)
execute_process(COMMAND "${CMAKE_COMMAND}" -E cat api.rxbin other.rxbin
    WORKING_DIRECTORY "${full}" OUTPUT_FILE "${full}/archive.rxbin" COMMAND_ERROR_IS_FATAL ANY)
run("${full}" "${RXLINK}" -i -r api -r other -o linked.rxbin api.rxbin other.rxbin)
file(WRITE "${consumer}/both.crexx" [[
options levelb
import demo
import other
main: procedure = .int
  return ordinary() + second()
]])
function(compile_bundle binary)
    file(COPY_FILE "${binary}" "${bundle}/package.rxbin")
    run("${consumer}" "${RXC}" -n -x --no-exe-import -i "${bundle}" both.crexx)
endfunction()
foreach(name IN ITEMS archive.rxbin linked.rxbin)
    run("${full}" "${PROJECTOR}" "${full}/${name}" "${staged}/${name}")
    run("${consumer}" "${RXDAS}" -g -o dump.rxas "${staged}/${name}")
    file(READ "${consumer}/dump.rxas" dump)
    foreach(fragment IN ITEMS "MODULE - api.rxas" "MODULE - other.rxas" "other.second" "demo.answer")
        require_fragment(dump "${fragment}")
    endforeach()
    compile_bundle("${full}/${name}")
    file(READ "${consumer}/both.rxas" ordinary)
    require_fragment(ordinary ".expose=demo.ordinary")
    require_fragment(ordinary ".expose=other.second")
    file(COPY_FILE "${consumer}/both.rxas" "${consumer}/expected.rxas")
    compile_bundle("${staged}/${name}")
    run("${consumer}" "${CMAKE_COMMAND}" -E compare_files expected.rxas both.rxas)
    run("${full}" "${PROJECTOR}" "${staged}/${name}" "${staged}/again.rxbin")
    run("${staged}" "${CMAKE_COMMAND}" -E compare_files "${name}" again.rxbin)
endforeach()

file(COPY_FILE "${image}" "${staged}/accepted.rxbin")
file(COPY_FILE "${original}" "${full}/archive.rxbin")
file(APPEND "${full}/archive.rxbin" "truncated")
execute_process(COMMAND "${PROJECTOR}" "${full}/archive.rxbin" "${image}"
    WORKING_DIRECTORY "${full}" RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT status MATCHES "^[1-9][0-9]*$")
    fail("Expected malformed archive rejection, got ${status}\n${output}${error}")
endif()
run("${staged}" "${CMAKE_COMMAND}" -E compare_files accepted.rxbin api.rxbin)

# The compiler consumes the full or projected declarations at the same path.
# Cross-module expansion consumes the full provider's RXI1 seal at link time.
file(WRITE "${algebra}/algebra.crexx" [[
options levelb
namespace algebra expose square
square: procedure = .int
  arg x = .int
  return x * x
]])
run("${algebra}" "${RXC}" -x --no-exe-import algebra.crexx)
run("${algebra}" "${RXAS}" algebra.rxas)
set(contract "${imports}/algebra.rxbin")
file(COPY_FILE "${algebra}/algebra.rxbin" "${contract}")
file(WRITE "${consumer}/caller.crexx" [[
options levelb
namespace caller expose compute
import algebra
compute: procedure = .int
  arg x = .int
  return square(x)
]])
function(compile_caller)
    run("${consumer}" "${RXC}" -x --no-exe-import -i "${imports}" caller.crexx)
    run("${consumer}" "${RXAS}" caller.rxas)
    run("${consumer}" "${RXLINK}" -o program caller.rxbin "${algebra}/algebra.rxbin")
    run("${consumer}" ${CHECK_RXAS} square "${RXDAS}" caller.rxas program.rxbin)
endfunction()
compile_caller()
file(COPY_FILE "${consumer}/caller.rxas" "${consumer}/expected.rxas")
run("${algebra}" "${PROJECTOR}" algebra.rxbin "${contract}")
compile_caller()
run("${consumer}" "${CMAKE_COMMAND}" -E compare_files expected.rxas caller.rxas)
file(REMOVE_RECURSE "${root}")
