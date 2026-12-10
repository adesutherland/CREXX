# Program Control And Calls

This chapter covers direct and conditional branches, counted-loop primitives,
procedure calls and returns, VM termination, no-op control points, and packed
jump-table dispatch.

Branch labels and procedure names are resolved by the assembler. Ordinary
conditional branches read integer payloads without changing them; counted forms
state their mutations explicitly. Packed jump-table instructions fall through
on a miss and reserve signals for malformed runtime table data or strict slice
bounds failures.

## `bcf`

Branch on a zero counter; otherwise advance one counted-loop step.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00f6` | `bcf label,rCounter` | Branch if zero; otherwise decrement `rCounter`. |
| `0x00f7` | `bcf label,rCounter,rIndex` | On fall-through, decrement the counter and increment the index. |

### Operands And Semantics

The zero test occurs before mutation. If `rCounter` is zero, control branches
and neither register changes. Otherwise its integer payload is decremented;
the three-operand form also increments `rIndex`. This is useful as a loop-entry
or exhaustion test.

### Signals

On 64-bit signed underflow (`rCounter` at minimum `rxinteger`) or index overflow
(`rIndex` at maximum `rxinteger`), the wrapped 64-bit two's-complement result is
written and `OVERFLOW_UNDERFLOW` is raised (`RXOP_SIGNAL_PHASE_AFTER_WRITES`,
root default `HALT`).

### Example

<!-- rxas-example name="control-bcf" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,0
    bcf empty,r0
    ret
empty:
    ret
```

### Related

`bct`, `bctnm`, `brf`.

## `bct`

Decrement a counter and branch while the new value remains positive.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00f1` | `bct label,rCounter` | Decrement, then branch if greater than zero. |
| `0x00f2` | `bct label,rCounter,rIndex` | Also increment `rIndex` before testing the counter. |

### Operands And Semantics

The counter always decrements, whether or not the branch is taken. In the
three-register form the index always increments. The branch uses the
post-decrement counter value.

### Signals

On 64-bit signed underflow of `rCounter` or overflow of `rIndex`, the wrapped
64-bit two's-complement result is written and `OVERFLOW_UNDERFLOW` is raised
(`RXOP_SIGNAL_PHASE_AFTER_WRITES`, root default `HALT`).

### Example

<!-- rxas-example name="control-bct" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,1
    bct again,r0
    ret
again:
    ret
```

### Related

`bcf`, `bctnm`, `bctp`.

## `bctnm`

Decrement a counter and branch while the new value is nonnegative.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00f3` | `bctnm label,rCounter` | Decrement, then branch if at least zero. |
| `0x00f4` | `bctnm label,rCounter,rIndex` | Also increment `rIndex` before the test. |

### Operands And Semantics

Both mutations are unconditional; the branch tests the counter afterward. This
differs from `bct` by including the iteration whose resulting counter is zero.

### Signals

On 64-bit signed underflow of `rCounter` or overflow of `rIndex`, the wrapped
64-bit two's-complement result is written and `OVERFLOW_UNDERFLOW` is raised
(`RXOP_SIGNAL_PHASE_AFTER_WRITES`, root default `HALT`).

### Example

<!-- rxas-example name="control-bctnm" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,0
    bctnm again,r0
    ret
again:
    ret
```

### Related

`bct`, `bcf`, `bctp`.

## `bctp`

Increment an integer register and branch unconditionally.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00f5` | `bctp label,rIndex` | Increment `rIndex`, then jump to `label`. |

### Operands And Semantics

The integer payload is incremented exactly once before control transfers. The
instruction is a compact loop-back or progress-step primitive and never falls
through.

### Signals

On 64-bit signed overflow of `rIndex`, the wrapped 64-bit two's-complement
counter is written and `OVERFLOW_UNDERFLOW` is raised
(`RXOP_SIGNAL_PHASE_AFTER_WRITES`, root default `HALT`). If
`OVERFLOW_UNDERFLOW` is ignored, `bctp` still branches to `label`.

### Example

<!-- rxas-example name="control-bctp" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,0
    bctp done,r0
done:
    ret
```

### Related

`bct`, `bctnm`, `br`.

## `beq`

Branch when two VM integer values are equal.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0023` | `beq label,rLeft,rRight` | Compare two integer register payloads. |
| `0x0024` | `beq label,rLeft,value` | Compare with an integer literal. |

### Operands And Semantics

The operands are not modified. Equality transfers to the procedure-local
label; inequality falls through to the next instruction.

### Signals

The comparison and branch do not signal.

### Example

<!-- rxas-example name="control-beq" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,2
    beq equal,r0,2
    ret
equal:
    ret
```

### Related

`bne`, `ieq`, `brt`.

## `bge`

Branch when a VM integer value is greater than or equal to another.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00fa` | `bge label,rLeft,rRight` | Compare two integer register payloads. |
| `0x00fb` | `bge label,rLeft,value` | Compare with an integer literal. |

### Operands And Semantics

The signed integer comparison does not change either operand. A true relation
transfers to the label; false falls through.

### Signals

The comparison and branch do not signal.

### Example

<!-- rxas-example name="control-bge" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,2
    bge matched,r0,2
    ret
matched:
    ret
```

### Related

`bgt`, `ble`, `igte`.

## `bgt`

Branch when a VM integer value is strictly greater than another.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00f8` | `bgt label,rLeft,rRight` | Compare two integer register payloads. |
| `0x00f9` | `bgt label,rLeft,value` | Compare with an integer literal. |

### Operands And Semantics

The signed comparison is side-effect free. A true relation branches; equality
or a smaller left value falls through.

### Signals

The comparison and branch do not signal.

### Example

<!-- rxas-example name="control-bgt" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,3
    bgt matched,r0,2
    ret
matched:
    ret
```

### Related

`bge`, `blt`, `igt`.

## `ble`

Branch when a VM integer value is less than or equal to another.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00fe` | `ble label,rLeft,rRight` | Compare two integer register payloads. |
| `0x00ff` | `ble label,rLeft,value` | Compare with an integer literal. |

### Operands And Semantics

The signed comparison leaves both operands unchanged. A true relation branches;
a greater left operand falls through.

### Signals

The comparison and branch do not signal.

### Example

<!-- rxas-example name="control-ble" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,2
    ble matched,r0,2
    ret
matched:
    ret
```

### Related

`blt`, `bge`, `ilte`.

## `blt`

Branch when a VM integer value is strictly less than another.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00fc` | `blt label,rLeft,rRight` | Compare two integer register payloads. |
| `0x00fd` | `blt label,rLeft,value` | Compare with an integer literal. |

### Operands And Semantics

The signed comparison is side-effect free. A true relation transfers control;
equality or a greater left value falls through.

### Signals

The comparison and branch do not signal.

### Example

<!-- rxas-example name="control-blt" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,1
    blt matched,r0,2
    ret
matched:
    ret
```

### Related

`ble`, `bgt`, `ilt`.

## `bne`

Branch when two VM integer values are unequal.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0025` | `bne label,rLeft,rRight` | Compare two integer register payloads. |
| `0x0026` | `bne label,rLeft,value` | Compare with an integer literal. |

### Operands And Semantics

The operands are unchanged. Inequality transfers to the target label;
equality falls through.

### Signals

The comparison and branch do not signal.

### Example

<!-- rxas-example name="control-bne" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,1
    bne different,r0,2
    ret
different:
    ret
```

### Related

`beq`, `ine`, `brf`.

## `br`

Transfer control unconditionally to a procedure-local label.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x001f` | `br label` | Continue execution at `label`. |

### Operands And Semantics

The assembler resolves and backpatches the label. No register, payload, or flag
is read or modified, and there is no fall-through path.

### Signals

A valid assembled branch does not signal. Undefined labels are assembler errors.

### Example

<!-- rxas-example name="control-br" test="run" -->
```rxas
.globals=0

main() .locals=0
    br done
done:
    ret
```

### Related

`brt`, `brf`, `brtf`.

## `brf`

Branch when an integer register payload is zero.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0021` | `brf label,rCondition` | Branch for integer false; otherwise fall through. |

### Operands And Semantics

Zero is false and every nonzero integer is true. The register is not normalized
or otherwise modified.

### Signals

The test and branch do not signal.

### Example

<!-- rxas-example name="control-brf" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,0
    brf false,r0
    ret
false:
    ret
```

### Related

`brt`, `brtf`, `bcf`.

## `brt`

Branch when an integer register payload is nonzero.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0020` | `brt label,rCondition` | Branch for integer true; otherwise fall through. |

### Operands And Semantics

Every nonzero integer is true. The source is inspected without normalization or
mutation.

### Signals

The test and branch do not signal.

### Example

<!-- rxas-example name="control-brt" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,1
    brt true,r0
    ret
true:
    ret
```

### Related

`brf`, `brtf`, `br`.

## `brtf`

Choose between two labels from one integer Boolean condition.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0022` | `brtf trueLabel,falseLabel,rCondition` | Branch true for nonzero, false for zero. |

### Operands And Semantics

The instruction always transfers control and never falls through. It reads
only the integer payload and does not mutate the condition register.

### Signals

The test and branch do not signal.

### Example

<!-- rxas-example name="control-brtf" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,1
    brtf true,false,r0
true:
    ret
false:
    ret
```

### Related

`brt`, `brf`, `br`.

## `call`

Invoke a named RXAS or native procedure, optionally collecting a return value
and passing a contiguous argument block.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0027` | `call procedure()` | Call without a return destination or arguments. |
| `0x0028` | `call rResult,procedure()` | Clear `rResult`, call, and collect a return value. |
| `0x0029` | `call rResult,procedure(),rArgCount` | Call with a contiguous argument block. |

### Operands And Semantics

For the argument form, `rArgCount` holds the integer count and the actual
arguments occupy consecutive register numbers immediately after it. RXAS
procedures receive live argument storage bindings; native procedures receive
the corresponding values through the plugin ABI. The no-argument result form
clears `rResult` before dispatch. A return resumes at the next instruction.

### Signals

Raises `FUNCTION_NOT_FOUND` for an unresolved runtime procedure and `FAILURE`
when an RXAS call frame cannot be allocated. Native or callee signals propagate
normally. The opcode does not bounds-check a hand-written argument block.

### Example

<!-- rxas-example name="control-call" test="run" -->
```rxas
.globals=0

main() .locals=1
    call r0,worker()
    ret

worker() .locals=0
    ret 7
```

### Related

`ret`, `dcall`, `linkarg`.

## `call1`

Call a procedure directly with one explicit caller register as its argument.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0100` | `call1 rResult,procedure(),rArg1` | Call with `rArg1` passed as argument 1. |

### Operands And Semantics

In `RXAS 1.0` (`RXOP_CAP_CORE`), `call1` is universal across local bytecode
procedures, imported bytecode procedures, and native RXPA procedures without a
contiguous caller argument block. Bytecode callees observe `rArg1` through
`a1`; native callees receive the single argument through the plugin ABI. The
return value is written to `rResult`.

### Signals

Raises `FUNCTION_NOT_FOUND` for an unresolved target and `FAILURE` if a
bytecode call frame cannot be allocated. Native or callee signals propagate
normally.

### Example

<!-- rxas-example name="control-call1" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,7
    call1 r0,identity(),r1
    ret

identity() .locals=0
    ret a1
```

### Related

`call`, `call2`, `dcall`, `ret`.

## `call2`

Call a procedure directly with two explicit caller registers as its arguments.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0101` | `call2 rResult,procedure(),rArg1,rArg2` | Call with two explicit argument registers. |

### Operands And Semantics

In `RXAS 1.0` (`RXOP_CAP_CORE`), `call2` is universal across local bytecode,
imported bytecode, and native RXPA procedures. Bytecode callees observe the two
explicit registers through `a1` and `a2`; native callees receive them through
the plugin ABI. The return value is written to `rResult`.

### Signals

Raises `FUNCTION_NOT_FOUND` for an unresolved target and `FAILURE` if a
bytecode call frame cannot be allocated. Native or callee signals propagate
normally.

### Example

<!-- rxas-example name="control-call2" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,7
    load r2,8
    call2 r0,second(),r1,r2
    ret

second() .locals=0
    ret a2
```

### Related

`call`, `call1`, `call3`, `ret`.

## `call3`

Call a procedure directly with three explicit caller registers as its arguments.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0102` | `call3 rResult,procedure(),rArg1,rArg2,rArg3` | Call with three explicit argument registers. |

### Operands And Semantics

In `RXAS 1.0` (`RXOP_CAP_CORE`), `call3` is universal across local bytecode,
imported bytecode, and native RXPA procedures. Bytecode callees observe the
explicit registers in order as `a1` through `a3`; native callees receive them
through the plugin ABI. The return value is written to `rResult`.

### Signals

Raises `FUNCTION_NOT_FOUND` for an unresolved target and `FAILURE` if a
bytecode call frame cannot be allocated. Native or callee signals propagate
normally.

### Example

<!-- rxas-example name="control-call3" test="run" -->
```rxas
.globals=0

main() .locals=4
    load r1,7
    load r2,8
    load r3,9
    call3 r0,third(),r1,r2,r3
    ret

third() .locals=0
    ret a3
```

### Related

`call`, `call2`, `call4`, `ret`.

## `call4`

Call a procedure directly with four explicit caller registers as its arguments.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0103` | `call4 rResult,procedure(),rArg1,rArg2,rArg3,rArg4` | Call with four explicit argument registers. |

### Operands And Semantics

In `RXAS 1.0` (`RXOP_CAP_CORE`), `call4` is universal across local bytecode,
imported bytecode, and native RXPA procedures. Bytecode callees observe the
explicit registers in order as `a1` through `a4`; native callees receive them
through the plugin ABI. Higher arities use the counted `call` form.

### Signals

Raises `FUNCTION_NOT_FOUND` for an unresolved target and `FAILURE` if a
bytecode call frame cannot be allocated. Native or callee signals propagate
normally.

### Example

<!-- rxas-example name="control-call4" test="run" -->
```rxas
.globals=0

main() .locals=5
    load r1,7
    load r2,8
    load r3,9
    load r4,10
    call4 r0,fourth(),r1,r2,r3,r4
    ret

fourth() .locals=0
    ret a4
```

### Related

`call`, `call3`, `ret`.

## `cnop`

Execute an explicit no-operation instruction, primarily for tests, patch
points, or deliberately retained instruction positions.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0133` | `cnop` | Advance to the next instruction without changing VM state. |

### Operands And Semantics

`cnop` takes no operands and leaves registers, flags, frames, and control
metadata unchanged except for normal program-counter advance.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="control-cnop" test="run" -->
```rxas
.globals=0

main() .locals=0
    cnop
    ret
```

### Related

`br`.

## `dcall`

Call a procedure dynamically through an opaque runtime procedure pointer.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x002a` | `dcall rResult,rProcedure,rCount` | Invoke pointer with a contiguous argument block. |

### Operands And Semantics

`rProcedure.int` must hold a runtime procedure pointer, commonly produced by
`resolvemethod` or `resolvefactory`. `rCount.int` is the argument count and the
arguments occupy consecutive registers immediately after `rCount`. Native calls
copy their result into `rResult`; bytecode calls return into it after a new
frame whose arguments link to the caller registers. The pointer, count, and
argument registers are otherwise unchanged.

### Signals

Raises `FUNCTION_NOT_FOUND` for an unresolved procedure, `FAILURE` if a bytecode
frame cannot be allocated, and propagates native or callee signals.

### Example

<!-- rxas-example name="control-dcall" test="assemble" -->
```rxas
.globals=0

main() .locals=3
    load r2,0
    dcall r0,r1,r2
    ret
```

### Related

`call`, `resolvemethod`, `resolvefactory`.

## `exit`

Terminate the entire VM invocation immediately with an integer process result.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0030` | `exit` | Terminate with result code `0`. |
| `0x0031` | `exit rCode` | Use the register's integer payload. |
| `0x0032` | `exit code` | Use an integer literal. |

### Operands And Semantics

Unlike `ret`, `exit` does not return to a caller or unwind through RXAS return
sites. The selected integer becomes the interpreter's result code; later
instructions are not executed.

### Signals

Normal exit raises no VM signal.

### Example

<!-- rxas-example name="control-exit" test="run" -->
```rxas
.globals=0

main() .locals=0
    exit
```

### Related

`ret`.

## `jumpb`

Dispatch through a packed table using a whole logical binary value as the key.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0186` | `jumpb rKey,table` | Branch to the matching binary `.jcase`. |

### Operands And Semantics

`rKey` supplies its complete binary payload and `table` is a procedure-local
`.jtable` whose cases are binary literals. A match branches to the case label;
a miss falls through. The source and table are unchanged.

### Signals

Malformed packed data or an invalid target raises `RXBIN_CORRUPTION`.

### Example

<!-- rxas-example name="control-jumpb" test="run" -->
```rxas
.globals=0

main() .locals=3
    .jtable tokens linear
    br after_cases
tok_ab: .jcase tokens 0x6162
    load r1,1
    ret
after_cases:
    load r0,0x6162
    jumpb r0,tokens
    load r1,0
    ret
```

### Related

`jumps`, `jumpbs`, `jumpi`, `.jtable`, `.jcase`.

## `jumpbs`

Dispatch through a fixed-width binary table using a zero-copy source slice.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0187` | `jumpbs rBinary,rOffset,table` | Match the table-width slice at a byte offset. |

### Operands And Semantics

`rOffset` supplies a zero-based byte offset. All table keys must be nonempty
binary literals of one fixed width, which determines the slice length. A match
branches and a miss falls through. Neither register is modified, and no
temporary slice is allocated.

### Signals

Negative offsets, variable/zero-width tables, or a slice outside the logical
binary length raise `OUT_OF_RANGE`. Malformed packed data or targets raise
`RXBIN_CORRUPTION`.

### Example

<!-- rxas-example name="control-jumpbs" test="run" -->
```rxas
.globals=0

main() .locals=4
    .jtable pairs linear
    br after_cases
tok_bc: .jcase pairs 0x6263
    load r2,1
    ret
after_cases:
    load r0,0x616263
    load r1,1
    jumpbs r0,r1,pairs
    load r2,0
    ret
```

### Related

`jumpb`, `jumps`, `jumpi`, `bcopy`, `bslice`.

## `jumpi`

Dispatch through a packed table using a VM integer key.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0188` | `jumpi rKey,table` | Branch to the matching integer `.jcase`. |

### Operands And Semantics

The integer payload is canonicalized as eight little-endian bytes, matching
integer-literal cases in the procedure-local table. A match branches and a miss
falls through. The key register is unchanged.

### Signals

Malformed packed data or an invalid target raises `RXBIN_CORRUPTION`.

### Example

<!-- rxas-example name="control-jumpi" test="run" -->
```rxas
.globals=0

main() .locals=3
    .jtable choices auto
    br after_cases
case_two: .jcase choices 2
    load r1,20
    ret
after_cases:
    load r0,2
    jumpi r0,choices
    load r1,0
    ret
```

### Related

`jumps`, `jumpb`, `jumpbs`.

## `jumpn`

Parse a string once and dispatch equivalent numeric spellings through a packed
table.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x018a` | `jumpn rKey,table` | Match a canonical numeric string key. |

### Operands And Semantics

Assembler and VM use the shared string-to-double parser and canonical
little-endian IEEE-754 key bytes; `-0` and `0` are one key. A numeric match
branches, while nonnumeric input falls through. The source is unchanged. NaN
input retains loose-comparison first-case alias behavior.

### Signals

Malformed packed data or targets raise `RXBIN_CORRUPTION`. Nonnumeric/NaN case
keys, canonical duplicates, and mixed table modes are assembler errors.

### Example

<!-- rxas-example name="control-jumpn" test="run" -->
```rxas
.globals=0

main() .locals=2
    .jtable numbers auto
    br after_cases
case_one: .jcase numbers "1"
    ret
after_cases:
    load r0,"01.000"
    jumpn r0,numbers
    ret
```

### Related

`jumpr`, `jumps`, `.jtable`, `.jcase`, `req`.

## `jumpr`

Dispatch using Rexx blank-padded nonnumeric string equality.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0189` | `jumpr rKey,table` | Match after ignoring trailing ASCII spaces. |

### Operands And Semantics

The assembler trims trailing ASCII spaces from case keys and the VM ignores
them in the runtime string. Leading spaces remain significant. A match branches
and a miss falls through without copying or changing the source. A
table cannot mix exact, padded, and numeric string modes.

### Signals

Malformed packed data or a bad target raises `RXBIN_CORRUPTION`; canonical
duplicate cases are assembler errors.

### Example

<!-- rxas-example name="control-jumpr" test="run" -->
```rxas
.globals=0

main() .locals=2
    .jtable words auto
    br after_cases
word_if: .jcase words "if   "
    ret
after_cases:
    load r0,"if"
    jumpr r0,words
    ret
```

### Related

`jumps`, `jumpn`, `.jtable`, `.jcase`, `req`.

## `jumps`

Dispatch through a packed table using a string's exact UTF-8 bytes.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0185` | `jumps rKey,table` | Branch to an exact string `.jcase`. |

### Operands And Semantics

The logical string bytes, excluding any NUL terminator, are matched against
string-literal cases. A match branches and a miss falls through. The string is
unchanged; this form performs exact byte matching without
numeric or trailing-blank canonicalization.

### Signals

Malformed packed data or an invalid target raises `RXBIN_CORRUPTION`.

### Example

<!-- rxas-example name="control-jumps" test="run" -->
```rxas
.globals=0

main() .locals=3
    .jtable keywords linear
    br after_cases
keyword_if: .jcase keywords "if"
    load r1,1
    ret
after_cases:
    load r0,"if"
    jumps r0,keywords
    load r1,0
    ret
```

### Related

`jumpb`, `jumpbs`, `jumpi`, `jumpr`, `jumpn`, `.jtable`, `.jcase`.

## `ret`

Return from the current procedure, optionally supplying a typed result.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x002b` | `ret` | Return without a value. |
| `0x002c` | `ret rValue` | Return a complete register value. |
| `0x002d` | `ret integer` | Return an integer literal payload. |
| `0x002e` | `ret float` | Return a float literal payload. |
| `0x002f` | `ret "text"` | Return a string constant payload. |

### Operands And Semantics

The register form assigns the captured return destination with logically
COPY-equivalent behavior for local, borrowed, and linked sources. It preserves
storage identities and descriptor targets, performs required native COPY
effects, then ends callee-owned lifetimes. Returning a descriptor does not
extend a callee-local target's lifetime. The separate `move` instruction retains
its storage-relocation semantics.

Integer and float literal forms write only their respective scalar component;
the string form uses the ordinary string setter. A void return leaves the
caller's result as prepared by `call`. Returning from `main()` terminates the
interpreter; an integer result supplies its process result code.

### Signals

Return has no intrinsic signal; required native COPY hooks retain their ordinary
effects. It also participates in signal-handler action returns when the current
frame is an interrupt frame.

### Example

<!-- rxas-example name="control-ret" test="run" -->
```rxas
.globals=0

main() .locals=1
    call r0,worker()
    ret

worker() .locals=0
    ret "done"
```

### Related

`call`, `exit`.
