'use strict'
// Handwritten witnesses for automatic JIT, standalone Forge and wrapper tests.

exports.baseline = `.globals=1
g0 .expose=prod.global

main() .locals=10
    load g0, 10
    load r2, 0
    load r4, 1
loop:
    bgt done, r4, 32
    load r5, 2
    imult r6, r4, 3
    icopy r7, r4
    call r3, step_entry(), r5
    iadd r2, r2, r3
    inc r4
    br loop
done:
    load r8, 12
    call1 r9, fib(), r8
    iadd r2, r2, r9
    itos r2
    concat r1, "{tag}:", r2
    say r1
    call r1, catch_bad_stoi()
    say r1
    ret 0

fib() .locals=4
    ble base, a1, 1
    isub r1, a1, 1
    call1 r2, fib(), r1
    isub r1, a1, 2
    call1 r3, fib(), r1
    iadd r0, r2, r3
    ret r0
base:
    ret a1

leaf_add() .locals=3
    iadd r0, a1, a2
    iadd r0, r0, g0
    ret r0

grow_and_check() .locals=6
    minattrs a1, a2, 0
    attrlink r1, a1, a2
    icopy r1, a3
    unlink r1
    attrlink r2, a1, 1
    refmake r3, r2
    unlink r2
    reflink r4, r3
    icopy r5, r4
    unlink r4
    iadd r0, r5, a3
    ret r0

string_probe() .locals=8
    seq r2, a1, "ok"
    rne r3, a1, "building"
    req r4, a1, "007"
    strlen r5, a1
    load r6, 0
    strchar r7, a1, r6
    iadd r0, r2, r3
    iadd r0, r0, r4
    iadd r0, r0, r5
    iadd r0, r0, r7
    ret r0

step_entry() .locals=11
    null r10
    load r1, 2
    icopy r2, a1
    icopy r3, a2
    call r4, leaf_add(), r1

    load r5, 3
    link r6, r10
    icopy r7, r4
    icopy r8, a2
    call r9, grow_and_check(), r5
    unlink r6

    load r1, "ok"
    beq str_call, a2, 5
    load r1, "7"
str_call:
    call1 r2, string_probe(), r1
    iadd r0, r9, r2
    ret r0

bad_stoi_leaf() .locals=3
    stoi r1, a1
    ret r1

catch_bad_stoi() .locals=5
    sigbr conv_caught, "CONVERSION_ERROR"
    load r1, 12
    load r2, "123"
    load r3, 0
s_loop:
    bgt s_fail, r3, 12
    beq trigger_bad, r3, 11
    call1 r4, bad_stoi_leaf(), r2
    iadd r1, r1, r4
    inc r3
    br s_loop
trigger_bad:
    load r2, "not_an_int"
    call1 r4, bad_stoi_leaf(), r2
s_fail:
    ret "FAIL: missed conversion error"
conv_caught:
    itos r1
    concat r0, "CONV_OK:", r1
    ret r0
`

exports.standardLibrary = `options levelb
import rxfnsb

main: procedure = .int
  sum = 0
  do i = 1 to 250
    sum = sum + length(reverse("forge-" || i))
  end
  say "FORGE_STDLIB_OK=" || sum
  return 0
`

exports.provider = `.globals=0
binding() .expose={symbol}
    .meta "{symbol}"="b" "{result}" binding() "{args}"
    .meta "{symbol}"=".provider" "{provider}"
main() .locals=1
    say "READY"
    ret 0
`

exports.library_only = `.globals=0
boot() .locals=1 .expose=fixture.boot
    .meta "fixture.boot"="b" ".void" boot() ""
    .meta "fixture.boot"=".initializer" ".void" boot() ""
    ret
helper() .locals=1 .expose=fixture.helper
    say "unexpected helper entry"
    ret 0
`

exports.signed_result = `.globals=0
main() .locals=1
    getattrs r0,a1,0
    bne with_arg,r0,0
    load r0,9223372036854775807
    ret r0
with_arg:
    exit -7
`

exports.forge_xtime = `.globals=0
main() .locals=3
    xtime r0,"U"
    xtime r1,"Z"
    mtime r2
    itos r0
    itos r1
    itos r2
    say r0
    say r1
    say r2
    ret 0
`

exports.forge_cold_calls = `.globals=0
main() .locals=2
    attrgets r1,1,a1
    call1 r0,bridge(),r1
    itos r0
    say r0
    ret 0
bridge() .locals=2
    load r1,2
warm:
    dec r1
    bgt warm,r1,0
    call1 r0,cold(),a1
    inc r0
    ret r0
cold() .locals=60
    seq r0,a1,"branch"
    brt branch,r0
    seq r0,a1,"trap"
    brt trap,r0
    sigcall handler(),"OTHER"
    br raise
trap:
    sigtrap handler(),"OTHER"
    br raise
branch:
    sigcallbr caught,handler(),"OTHER"
raise:
    call inner()
    ret 63
caught:
    ret 41
inner() .locals=1
    signal "OTHER","payload"
    say "resumed"
    ret 0
handler() .locals=1
    attrgets r0,5,a1
    say r0
    ret "__rxsignal_skip"
`

exports.member = `.globals=0
sp_fn{idx}() .locals=6 .expose=sp.fn{idx}
    load r1, 0
    load r2, 1
L{idx}:
    bgt D{idx}, r2, 4
    load r4, "shared_const_payload_{idx}"
    strlen r3, r4
    iadd r1, r1, r3
    iadd r1, r1, a1
    inc r2
    br L{idx}
D{idx}:
    ret r1
`

exports.root = `.globals=0
{decls}

main() .locals=7
    load r1, 0
    load r2, 1
rloop:
    bgt rdone, r2, 20
{calls}
    inc r2
    br rloop
rdone:
    itos r1
    concat r6, "SHARED_8MOD_OK=", r1
    say r6
    ret 0
`

exports.span_cliff = `.globals=0

main() .locals=4
    load r1, 1
    load r2, 5
    call r3, loop_driver(), r1
    itos r3
    concat r2, "CLIFF_OK=", r3
    say r2
    ret 0

cold_io_helper() .locals=3
    say "COLD_STEP"
    iadd r0, a1, 10
    ret r0

big_span_worker() .locals=5
    load r1, 0
    load r2, 1
bw_loop:
    bgt bw_done, r2, 2
{big_body}
    inc r2
    br bw_loop
bw_done:
    iadd r0, r1, a1
    ret r0

loop_driver() .locals=6
    load r1, 0
    load r2, 1
ld_loop:
    bgt ld_done, r2, a1
    call1 r3, cold_io_helper(), r2
    call1 r4, big_span_worker(), r3
    iadd r1, r1, r4
    inc r2
    br ld_loop
ld_done:
    ret r1
`

exports.init_callee = `.globals=0
init_loop_sum() .locals=4 .expose=init.loop_sum
    .meta "init.loop_sum"="b" ".int" init_loop_sum() "n=.int"
    load r1, 0
    load r2, 1
il_top:
    bgt il_done, r2, a1
    iadd r1, r1, r2
    inc r2
    br il_top
il_done:
    ret r1
`

exports.init_root = `.globals=1
g0 .expose=init.state
init_loop_sum() .expose=init.loop_sum
    .meta "init.loop_sum"="b" ".int" init_loop_sum() "n=.int"

mod_init() .locals=4 .expose=init.mod_init
    .meta "init.mod_init"="b" ".void" mod_init() ""
    .meta "init.mod_init"=".initializer" ".void" mod_init() ""
    load r1, 10
    call1 g0, init_loop_sum(), r1
    ret

main() .locals=5
    load r1, 20
    call1 r2, init_loop_sum(), r1
    iadd r3, g0, r2
    itos r3
    say r3
    ret 0
`

exports.huge_interp_0arg_factory = `.globals=0
main() .locals=4
    call r1, huge_interp_caller()
    itos r1
    say r1
    ret 0

box_factory() .locals=4
    null r0
    minattrs r0, 2, 0
    attrlink r1, r0, 1
    load r1, 77
    unlink r1
    attrlink r1, r0, 2
    load r1, 23
    unlink r1
    ret r0

huge_interp_caller() .locals=8
    load r1, 0
    load r2, 1
    load r4, 0
{huge_pad}
hc_loop:
    bgt hc_done, r2, 6
    call r3, box_factory()
    attrlink r6, r3, 1
    attrlink r7, r3, 2
    iadd r1, r1, r6
    iadd r1, r1, r7
    unlink r6
    unlink r7
    inc r2
    br hc_loop
hc_done:
    iadd r1, r1, r4
    ret r1
`

exports.pack_arg_check = `.globals=0
main() .locals=4
    itos a0
    say a0
    beq done, a0, 0
    attrlink r1, a1, 1
    say r1
    unlink r1
done:
    ret 0
`
