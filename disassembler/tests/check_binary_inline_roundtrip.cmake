cmake_minimum_required(VERSION 3.24)
foreach(_required RXAS RXDAS RXLINK RXC RXBVM WORK)
    if(NOT DEFINED ${_required})
        message(FATAL_ERROR "Missing ${_required}")
    endif()
endforeach()
file(MAKE_DIRECTORY "${WORK}")

function(run_checked label)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE result
        OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr)
    if(NOT result EQUAL 0 OR "${stdout}${stderr}" MATCHES "Warning in |PANIC:")
        message(FATAL_ERROR "${label}: ${result}\n${stdout}${stderr}")
    endif()
    set(LAST_STDOUT "${stdout}" PARENT_SCOPE)
endfunction()

# 1. Negative admission checks: hex .inline without 'RXI1' (0x52584931) magic must fail cleanly.
set(bad_stem "${WORK}/bad_inline")
file(WRITE "${bad_stem}.rxas" ".globals=0\n.meta \"rxi1test.callee\"=\".inline\" 0x01020304\nmain() .locals=1\n    ret 0\n")
execute_process(COMMAND "${RXAS}" -n -o "${bad_stem}" "${bad_stem}.rxas"
    RESULT_VARIABLE bad_rc OUTPUT_VARIABLE bad_out ERROR_VARIABLE bad_err)
if(bad_rc EQUAL 0 OR NOT bad_out STREQUAL "" OR NOT bad_err MATCHES "binary inline metadata requires RXI1 magic")
    message(FATAL_ERROR "Expected rxas to reject non-RXI1 binary .inline payload: rc=${bad_rc}\n${bad_out}${bad_err}")
endif()

# 2. Positive binary RXI1 capsule with NUL (0x00) and invalid-UTF-8 bytes (0xff, 0x80, 0xfe).
set(hex_payload "0x5258493100ff80fe01020304")
set(lib_stem "${WORK}/rxi1test")
file(WRITE "${lib_stem}.rxas"
".globals=0

callee() .locals=10 .expose=rxi1test.callee
    .meta \"rxi1test.callee\"=\"b\" \".int\" callee() \"a=.int\"
    .meta \"rxi1test.callee\"=\".inline\" ${hex_payload}
    call r0,probe_caller()
    attrlink r1,r0,1
    load r2,0
    metaloaddata r3,r1,r2
    unlink r1
    getattrs r9,r3
    load r4,1
scan_loop:
    igt r5,r4,r9
    brt scan_fail,r5
    attrlink r6,r3,r4
    typeof r7,r6
    seq r5,r7,\".meta_inline\"
    brt found_inline,r5
    unlink r6
    iadd r4,r4,1
    br scan_loop
found_inline:
    attrlink r7,r6,1
    seq r5,r7,\"rxi1test.callee\"
    unlink r7
    brf fail_unlink,r5
    attrlink r7,r6,2
    blen r8,r7
    ieq r5,r8,12
    brf fail_unlink2,r5
    load r2,4
    bgetu8 r8,r7,r2
    ieq r5,r8,0
    brf fail_unlink2,r5
    load r2,5
    bgetu8 r8,r7,r2
    ieq r5,r8,255
    brf fail_unlink2,r5
    load r2,6
    bgetu8 r8,r7,r2
    ieq r5,r8,128
    brf fail_unlink2,r5
    load r2,7
    bgetu8 r8,r7,r2
    ieq r5,r8,254
    unlink r7
    unlink r6
    brf scan_fail,r5
    iadd r0,a1,35
    ret r0
fail_unlink2:
    unlink r7
fail_unlink:
    unlink r6
scan_fail:
    ret -1

probe_caller() .locals=4
    metaloadcalleraddr r0
    ret r0
")

# Preserve the hand-written transport bytes; generating instruction capsules
# has its own assembly and splice checks.
run_checked("assemble binary inline library" "${RXAS}" -n -o "${lib_stem}" "${lib_stem}.rxas")

# 3. Disassemble (both RXAS output and constant-pool dump) and reassemble.
run_checked("rxdas binary inline library" "${RXDAS}" -p -o "${lib_stem}-dis.rxas" "${lib_stem}.rxbin")
file(READ "${lib_stem}-dis.rxas" dis_text)
string(FIND "${dis_text}" ".meta \"rxi1test.callee\"=\".inline\" ${hex_payload}" found_directive)
string(FIND "${dis_text}" "META-INLINE" found_pool_dump)
string(FIND "${dis_text}" "${hex_payload}" found_hex)
if(found_directive LESS 0 OR found_pool_dump LESS 0 OR found_hex LESS 0)
    message(FATAL_ERROR "Disassembled output missing binary .inline hex payload:\n${dis_text}")
endif()
run_checked("reassemble disassembled binary inline" "${RXAS}" -n -o "${lib_stem}-reasm" "${lib_stem}-dis.rxas")

# 4. C rxc import test: transitional C compiler skips BINARY_CONST META_INLINE cleanly
# and links/executes across both rxbvm and rxtvm (including metaloaddata reflection!).
set(app_stem "${WORK}/consumer")
file(WRITE "${app_stem}.crexx"
"options levelb
namespace consumer
import rxi1test

main: procedure = .int
  v = callee(7)
  if v \\= 42 then return 9
  return 0
")
run_checked("rxc compile importing binary inline module"
    "${RXC}" -x --no-exe-import -i "${WORK}" -o "${app_stem}" "${app_stem}.crexx")
if(NOT "${LAST_STDOUT}" STREQUAL "")
    message(FATAL_ERROR "Unexpected rxc stdout while importing binary .inline:\n${LAST_STDOUT}")
endif()
run_checked("rxas consumer" "${RXAS}" -o "${app_stem}" "${app_stem}.rxas")

# Link with -i (preserve inline) so metaloaddata sees .meta_inline in the linked image!
run_checked("rxlink -i preserve binary inline"
    "${RXLINK}" --no-inline -i -o "${WORK}/linked-keep" "${app_stem}.rxbin" "${lib_stem}-reasm.rxbin")
run_checked("rxdas linked-keep" "${RXDAS}" -o "${WORK}/linked-keep.rxas" "${WORK}/linked-keep.rxbin")
file(READ "${WORK}/linked-keep.rxas" keep_text)
string(FIND "${keep_text}" "${hex_payload}" found_keep)
if(found_keep LESS 0)
    message(FATAL_ERROR "rxlink -i lost binary .inline metadata:\n${keep_text}")
endif()

# Default rxlink strips META_INLINE.
run_checked("rxlink default strip binary inline"
    "${RXLINK}" --no-inline -o "${WORK}/linked-strip" "${app_stem}.rxbin" "${lib_stem}-reasm.rxbin")
run_checked("rxdas linked-strip" "${RXDAS}" -o "${WORK}/linked-strip.rxas" "${WORK}/linked-strip.rxbin")
file(READ "${WORK}/linked-strip.rxas" strip_text)
string(FIND "${strip_text}" ".inline" found_strip)
if(NOT found_strip LESS 0)
    message(FATAL_ERROR "Default rxlink failed to strip binary .inline metadata:\n${strip_text}")
endif()

# Execute linked-keep (which reflects on .meta_inline via metaloaddata!) on rxbvm and optional rxtvm.
run_checked("rxbvm execute binary inline reflection" "${RXBVM}" --no-autoload "${WORK}/linked-keep.rxbin")
if(DEFINED RXTVM AND NOT "${RXTVM}" STREQUAL "" AND EXISTS "${RXTVM}")
    run_checked("rxtvm execute binary inline reflection" "${RXTVM}" --no-autoload "${WORK}/linked-keep.rxbin")
endif()

file(REMOVE_RECURSE "${WORK}")
message("BINARY_INLINE_ROUNDTRIP|failures=0")
