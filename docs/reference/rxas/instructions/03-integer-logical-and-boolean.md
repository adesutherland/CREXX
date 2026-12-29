# Integer, Logical, And Boolean

These instructions provide checked fixed-width integer arithmetic, comparisons,
logical and bitwise operations, Boolean/scalar conversion, and inclusive range
checks. Unless stated otherwise, a destination receives only the indicated
scalar payload; unrelated payloads, attributes, type metadata, flags, and
sources remain unchanged.

## `and`

Compute logical conjunction of two integer truth values.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0088` | `and rResult,rLeft,rRight` | Store `1` iff both operands are nonzero. |

### Operands And Semantics

Both source integer payloads are read. The destination integer becomes the
canonical Boolean `0` or `1`; sources are unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-and" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,1
    load r2,2
    and r0,r1,r2
    ret
```

### Related

`or`, `not`, `iand`.

## `brflags`

Branch when any selected readable status-flag bit is set on a register value.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x012f` | `brflags label,rValue,mask` | Branch to `label` if `(rValue.readable_flags & mask) != 0`. |

### Operands And Semantics

`mask` is converted to a 32-bit unsigned mask intersected with
`RXFLAG_READABLE_MASK` (excluding the reserved sign bit). If any selected bit
is set on `rValue`, control transfers to `label`; otherwise execution falls
through. `rValue` and its flags remain unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-brflags" test="run" -->
```rxas
.globals=0

main() .locals=1
    setflags r0,512
    brflags matched,r0,512
    ret
matched:
    ret
```

### Related

`getflags`, `setflags`, `brt`, `brf`.

## `btof`

Convert an in-place Boolean integer to floating point.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00a7` | `btof rValue` | Set the float payload to `0.0` or `1.0` in place. |
| `0x01c0` | `btof rResult,rValue` | Convert Boolean `rValue.int` to `rResult.float` (whole-register kill). |

### Operands And Semantics

Zero in the source integer payload produces `0.0`; any nonzero value produces
`1.0`. The one-register form modifies only `rValue`'s float payload. The
two-register form reads only `rValue.int` (supporting `rResult == rValue`),
leaves `rValue` unchanged when distinct, and clears all non-float payloads,
attributes, and flags on `rResult`.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-btof" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,1
    btof r0
    ret
```

### Related

`btoi`, `btos`, `itof`.

## `btoi`

Canonicalize an in-place Boolean integer.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00a6` | `btoi rValue` | Replace any nonzero integer with `1` in place. |
| `0x01bf` | `btoi rResult,rValue` | Convert Boolean `rValue.int` to `rResult.int` (whole-register kill). |

### Operands And Semantics

An integer zero remains zero; every nonzero integer becomes one. The
one-register form leaves non-integer payloads and flags intact. The two-register
form reads `rValue.int` (supporting `rResult == rValue`), leaves `rValue`
unchanged when distinct, and clears all non-integer payloads, attributes, and
flags on `rResult`.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-btoi" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,9
    btoi r0
    ret
```

### Related

`btof`, `btos`, `itob`.

## `btos`

Convert an in-place Boolean integer to its one-character string form.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00a8` | `btos rValue` | Set the string payload to `"0"` or `"1"` in place. |
| `0x01c1` | `btos rResult,rValue` | Convert Boolean `rValue.int` to `rResult.string` (whole-register kill). |

### Operands And Semantics

Zero in the source integer payload selects `"0"`; nonzero selects `"1"`. The
one-register form replaces only `rValue`'s string payload. The two-register form
reads `rValue.int` (supporting `rResult == rValue`), leaves `rValue` unchanged
when distinct, and clears all non-string payloads, attributes, and flags on
`rResult`.

### Signals

There is no translated VM signal; string allocation failure is fatal.

### Example

<!-- rxas-example name="integer-btos" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,1
    btos r0
    ret
```

### Related

`btof`, `btoi`, `itos`.

## `dec`

Decrement a selected 64-bit integer payload in place.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0018` | `dec rValue` | Subtract one from `rValue.int`. |

### Operands And Semantics

Only `rValue`'s integer payload changes; unrelated payloads, attributes, type
metadata, and flags remain intact.

### Signals

At minimum 64-bit signed `rxinteger`, writes the wrapped two's-complement result
(`INT64_MAX`) and raises `OVERFLOW_UNDERFLOW` (`RXOP_SIGNAL_PHASE_AFTER_WRITES`,
root default `HALT`).

### Example

<!-- rxas-example name="integer-dec" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,2
    dec r0
    ret
```

### Related

`dec0`, `dec1`, `dec2`, `inc`, `isub`.

## `dec0`

Decrement `r0`'s integer payload using a compact operand-free opcode.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x001a` | `dec0` | Subtract one from `r0.int`. |

### Operands And Semantics

Only the integer payload of local register zero changes; the frame must provide
that register.

### Signals

At minimum 64-bit signed `rxinteger`, writes the wrapped two's-complement result
into `r0.int` and raises `OVERFLOW_UNDERFLOW` (`RXOP_SIGNAL_PHASE_AFTER_WRITES`,
root default `HALT`).

### Example

<!-- rxas-example name="integer-dec0" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,1
    dec0
    ret
```

### Related

`dec`, `dec1`, `dec2`, `inc0`.

## `dec1`

Decrement `r1`'s integer payload using a compact operand-free opcode.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x001c` | `dec1` | Subtract one from `r1.int`. |

### Operands And Semantics

Only the integer payload of local register one changes; the frame must provide
that register.

### Signals

At minimum 64-bit signed `rxinteger`, writes the wrapped two's-complement result
into `r1.int` and raises `OVERFLOW_UNDERFLOW` (`RXOP_SIGNAL_PHASE_AFTER_WRITES`,
root default `HALT`).

### Example

<!-- rxas-example name="integer-dec1" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,1
    dec1
    ret
```

### Related

`dec`, `dec0`, `dec2`, `inc1`.

## `dec2`

Decrement `r2`'s integer payload using a compact operand-free opcode.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x001e` | `dec2` | Subtract one from `r2.int`. |

### Operands And Semantics

Only the integer payload of local register two changes; the frame must provide
that register.

### Signals

At minimum 64-bit signed `rxinteger`, writes the wrapped two's-complement result
into `r2.int` and raises `OVERFLOW_UNDERFLOW` (`RXOP_SIGNAL_PHASE_AFTER_WRITES`,
root default `HALT`).

### Example

<!-- rxas-example name="integer-dec2" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r2,1
    dec2
    ret
```

### Related

`dec`, `dec0`, `dec1`, `inc2`.

## `iadd`

Add two 64-bit signed integers with wrapped overflow signaling.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x000a` | `iadd rResult,rLeft,rRight` | Add two register integers. |
| `0x000b` | `iadd rResult,rLeft,integer` | Add a register integer and literal. |

### Operands And Semantics

The destination integer receives the 64-bit two's-complement sum. Sources are
unchanged; only the destination integer payload is written.

All `iadd`, `isub`, and `imult` forms preserve the destination's other payloads,
reference/native ownership, attributes, type metadata, and flags, as `icopy`
does. The destination may alias a source. Explicit value reset or retirement
owns cleanup; these arithmetic component writes do not invoke it.

### Signals

When the mathematical sum lies outside signed 64-bit `rxinteger`, `iadd` writes
the wrapped 64-bit two's-complement sum to `rResult.int` and then raises
`OVERFLOW_UNDERFLOW` (`RXOP_SIGNAL_PHASE_AFTER_WRITES`, root default `HALT`).

### Example

<!-- rxas-example name="integer-iadd" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,40
    iadd r0,r1,2
    ret
```

### Related

`isub`, `imult`, `inc`.

## `iand`

Compute bitwise AND of two fixed-width integers.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x007c` | `iand rResult,rLeft,rRight` | AND two register integers. |
| `0x007d` | `iand rResult,rLeft,integer` | AND a register integer and literal. |

### Operands And Semantics

The operation covers every bit of the signed `rxinteger` representation and
writes only the destination integer payload. Sources are unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-iand" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,13
    iand r0,r1,6
    ret
```

### Related

`ior`, `ixor`, `inot`, `and`.

## `ichkrng`

Require an integer to lie within an inclusive lower/upper bound.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0121` | `ichkrng rValue,minimum,maximum` | Register value, literal bounds. |
| `0x0122` | `ichkrng rValue,minimum,rMaximum` | Register value, mixed bounds. |
| `0x0123` | `ichkrng rValue,rMinimum,rMaximum` | All values in registers. |
| `0x0124` | `ichkrng value,minimum,rMaximum` | Literal value/minimum, register maximum. |
| `0x0125` | `ichkrng value,rMinimum,rMaximum` | Literal value, register bounds. |

### Operands And Semantics

Every operand is read as a signed integer. Equality with either bound succeeds.
The instruction is a check only: it does not modify registers, and
does not diagnose reversed bounds separately.

### Signals

Raises `OUT_OF_RANGE` when `value < minimum` or `value > maximum`.

### Example

<!-- rxas-example name="integer-ichkrng" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,5
    ichkrng r0,1,10
    ret
```

### Related

`igt`, `ilt`, `checktype`.

## `icopy`

Copy only an integer payload between registers.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0006` | `icopy rDestination,rSource` | Assign `rDestination.int = rSource.int`. |

### Operands And Semantics

Only the destination integer payload changes. Its string, float, decimal and
binary payloads, attributes, type metadata, and flags remain intact;
the source is unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-icopy" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,42
    icopy r0,r1
    ret
```

### Related

`copy`, `fcopy`, `scopy`, `bcopy`.

## `idiv`

Divide signed integers with truncation toward zero.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0011` | `idiv rResult,rDividend,rDivisor` | Divide two register integers. |
| `0x0012` | `idiv rResult,rDividend,divisor` | Use a literal divisor. |
| `0x0013` | `idiv rResult,dividend,rDivisor` | Use a literal dividend. |

### Operands And Semantics

The destination integer receives the C signed-integer quotient, truncated
toward zero. Sources are unchanged and no remainder is retained.

### Signals

Raises `DIVISION_BY_ZERO` for a zero divisor. Raises
`OVERFLOW_UNDERFLOW` for minimum-`rxinteger` divided by `-1`; no wrapped result
is written on either path.

### Example

<!-- rxas-example name="integer-idiv" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,7
    idiv r0,r1,2
    ret
```

### Related

`imod`, `imult`.

## `ieq`

Compare signed integers for equality.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x003c` | `ieq rResult,rLeft,rRight` | Compare two register integers. |
| `0x003d` | `ieq rResult,rLeft,integer` | Compare with a literal. |

### Operands And Semantics

The destination integer becomes canonical Boolean `1` for equality, otherwise
`0`. Sources are unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-ieq" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,4
    ieq r0,r1,4
    ret
```

### Related

`ine`, `rseq`, `req`.

## `igt`

Compare whether one signed integer is greater than another.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0040` | `igt rResult,rLeft,rRight` | Test register > register. |
| `0x0041` | `igt rResult,rLeft,integer` | Test register > literal. |
| `0x0042` | `igt rResult,integer,rRight` | Test literal > register. |

### Operands And Semantics

The destination integer becomes `1` when the ordered comparison is true and
`0` otherwise. Only that payload changes; sources are unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-igt" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,3
    igt r0,5,r1
    ret
```

### Related

`igte`, `ilt`, `igtbr`.

## `igtbr`

Branch when one register integer is greater than another.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00ef` | `igtbr label,rLeft,rRight` | Branch if `rLeft.int > rRight.int`. |

### Operands And Semantics

The label is resolved within the current procedure. A true signed comparison
transfers control; false falls through. Neither source is mutated.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-igtbr" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r0,2
    load r1,1
    igtbr greater,r0,r1
    ret
greater:
    ret
```

### Related

`iltbr`, `igt`, `brt`.

## `igte`

Compare whether one signed integer is greater than or equal to another.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0043` | `igte rResult,rLeft,rRight` | Test register >= register. |
| `0x0044` | `igte rResult,rLeft,integer` | Test register >= literal. |
| `0x0045` | `igte rResult,integer,rRight` | Test literal >= register. |

### Operands And Semantics

The destination integer becomes canonical Boolean `0` or `1`. Only that
payload changes; both sources remain unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-igte" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,5
    igte r0,r1,5
    ret
```

### Related

`igt`, `ilte`, `ichkrng`.

## `ilt`

Compare whether one signed integer is less than another.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0046` | `ilt rResult,rLeft,rRight` | Test register < register. |
| `0x0047` | `ilt rResult,rLeft,integer` | Test register < literal. |
| `0x0048` | `ilt rResult,integer,rRight` | Test literal < register. |

### Operands And Semantics

The destination integer becomes `1` when true and `0` otherwise. Only that
payload changes; sources remain unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-ilt" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,5
    ilt r0,r1,6
    ret
```

### Related

`ilte`, `igt`, `iltbr`.

## `iltbr`

Branch when one register integer is less than another.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00f0` | `iltbr label,rLeft,rRight` | Branch if `rLeft.int < rRight.int`. |

### Operands And Semantics

A true signed comparison transfers to the procedure-local label; false falls
through. Neither register nor register is changed.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-iltbr" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r0,1
    load r1,2
    iltbr less,r0,r1
    ret
less:
    ret
```

### Related

`igtbr`, `ilt`, `brt`.

## `ilte`

Compare whether one signed integer is less than or equal to another.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0049` | `ilte rResult,rLeft,rRight` | Test register <= register. |
| `0x004a` | `ilte rResult,rLeft,integer` | Test register <= literal. |
| `0x004b` | `ilte rResult,integer,rRight` | Test literal <= register. |

### Operands And Semantics

The destination integer becomes canonical Boolean `0` or `1`. Sources and
value state is unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-ilte" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,5
    ilte r0,5,r1
    ret
```

### Related

`ilt`, `igte`, `ichkrng`.

## `imod`

Compute the signed remainder paired with truncating integer division.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0014` | `imod rResult,rDividend,rDivisor` | Register remainder register. |
| `0x0015` | `imod rResult,rDividend,divisor` | Literal divisor. |
| `0x0016` | `imod rResult,dividend,rDivisor` | Literal dividend. |

### Operands And Semantics

The result follows C signed `%`: it is consistent with division truncated
toward zero and has the dividend's sign when nonzero. Only the destination
integer changes; sources remain unchanged.

### Signals

Raises `DIVISION_BY_ZERO` for zero divisor and `OVERFLOW_UNDERFLOW` for
minimum-`rxinteger` modulo `-1`; no result is written on failure.

### Example

<!-- rxas-example name="integer-imod" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,7
    imod r0,r1,3
    ret
```

### Related

`idiv`, `imult`.

## `imult`

Multiply two 64-bit signed integers with wrapped overflow signaling.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x000f` | `imult rResult,rLeft,rRight` | Multiply register integers. |
| `0x0010` | `imult rResult,rLeft,integer` | Multiply by a literal. |

### Operands And Semantics

The destination integer receives the 64-bit two's-complement product. Source
integers and every other destination component remain unchanged. Multiplication
by one has the same value effects as `icopy`, including for a destination that
also holds a reference or native payload.

### Signals

When the mathematical product lies outside signed 64-bit `rxinteger`, `imult`
writes the wrapped 64-bit two's-complement product to `rResult.int` and then
raises `OVERFLOW_UNDERFLOW` (`RXOP_SIGNAL_PHASE_AFTER_WRITES`, root default
`HALT`).

### Example

<!-- rxas-example name="integer-imult" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,6
    imult r0,r1,7
    ret
```

### Related

`iadd`, `idiv`, `ipow`.

## `inc`

Increment a selected register integer in place.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0017` | `inc rValue` | Add one to `rValue.int`. |

### Operands And Semantics

Only the register's integer payload changes. Its other payloads,
attributes, type metadata, and flags remain intact.

### Signals

At maximum 64-bit signed `rxinteger`, writes the wrapped two's-complement result
(`INT64_MIN`) and raises `OVERFLOW_UNDERFLOW` (`RXOP_SIGNAL_PHASE_AFTER_WRITES`,
root default `HALT`).

### Example

<!-- rxas-example name="integer-inc" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,0
    inc r0
    ret
```

### Related

`inc0`, `inc1`, `inc2`, `dec`, `iadd`.

## `inc0`

Increment local register `r0` without encoding an operand.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0019` | `inc0` | Add one to `r0.int`. |

### Operands And Semantics

Only `r0`'s integer payload changes. The compact form requires the current
frame to provide register zero.

### Signals

At maximum 64-bit signed `rxinteger`, writes the wrapped two's-complement result
into `r0.int` and raises `OVERFLOW_UNDERFLOW` (`RXOP_SIGNAL_PHASE_AFTER_WRITES`,
root default `HALT`).

### Example

<!-- rxas-example name="integer-inc0" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,0
    inc0
    ret
```

### Related

`inc`, `inc1`, `inc2`, `dec0`.

## `inc1`

Increment local register `r1` without encoding an operand.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x001b` | `inc1` | Add one to `r1.int`. |

### Operands And Semantics

Only `r1`'s integer payload changes. The frame must provide register one.

### Signals

At maximum 64-bit signed `rxinteger`, writes the wrapped two's-complement result
into `r1.int` and raises `OVERFLOW_UNDERFLOW` (`RXOP_SIGNAL_PHASE_AFTER_WRITES`,
root default `HALT`).

### Example

<!-- rxas-example name="integer-inc1" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,0
    inc1
    ret
```

### Related

`inc`, `inc0`, `inc2`, `dec1`.

## `inc2`

Increment local register `r2` without encoding an operand.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x001d` | `inc2` | Add one to `r2.int`. |

### Operands And Semantics

Only `r2`'s integer payload changes. The frame must provide register two.

### Signals

At maximum 64-bit signed `rxinteger`, writes the wrapped two's-complement result
into `r2.int` and raises `OVERFLOW_UNDERFLOW` (`RXOP_SIGNAL_PHASE_AFTER_WRITES`,
root default `HALT`).

### Example

<!-- rxas-example name="integer-inc2" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r2,0
    inc2
    ret
```

### Related

`inc`, `inc0`, `inc1`, `dec2`.

## `ine`

Compare signed integers for inequality.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x003e` | `ine rResult,rLeft,rRight` | Compare register integers. |
| `0x003f` | `ine rResult,rLeft,integer` | Compare with a literal. |

### Operands And Semantics

The destination integer becomes canonical Boolean `1` when unequal and `0`
when equal. Only that payload changes; sources are unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-ine" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,4
    ine r0,r1,5
    ret
```

### Related

`ieq`, `rne`.

## `inot`

Invert every bit of an integer.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0086` | `inot rResult,rValue` | Complement a register integer. |
| `0x0087` | `inot rResult,integer` | Complement a literal integer. |

### Operands And Semantics

The destination integer receives the fixed-width two's-complement bitwise
complement. Only its integer payload changes; a register source is unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-inot" test="run" -->
```rxas
.globals=0

main() .locals=1
    inot r0,0
    ret
```

### Related

`iand`, `ior`, `ixor`, `not`.

## `ior`

Compute bitwise OR of two integers.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x007e` | `ior rResult,rLeft,rRight` | OR register integers. |
| `0x007f` | `ior rResult,rLeft,integer` | OR with a literal. |

### Operands And Semantics

Every `rxinteger` bit participates. Only the destination integer payload
changes; sources remain unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-ior" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,8
    ior r0,r1,3
    ret
```

### Related

`iand`, `ixor`, `inot`, `or`.

## `ipow`

Raise a signed integer base to an integer exponent with checked multiplication.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00ec` | `ipow rResult,rBase,rExponent` | Register base and exponent. |
| `0x00ed` | `ipow rResult,rBase,exponent` | Literal exponent. |
| `0x00ee` | `ipow rResult,base,rExponent` | Literal base. |

### Operands And Semantics

Nonnegative powers use exponentiation by squaring; exponent zero returns one.
Negative exponents return `1` for base `1`, parity-selected `1`/`-1` for base
`-1`, and otherwise fail after setting the destination integer to zero.
Sources are unchanged.

### Signals

Raises `OVERFLOW_UNDERFLOW` for an unrepresentable intermediate/product or an
unsupported negative exponent.

### Example

<!-- rxas-example name="integer-ipow" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,3
    ipow r0,r1,4
    ret
```

### Related

`imult`, `fpow`.

## `ishl`

Bitwise logical left shift of a 64-bit integer bit pattern.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0082` | `ishl rResult,rValue,rCount` | Logical left shift by register count `0..63`. |
| `0x0083` | `ishl rResult,rValue,count` | Logical left shift by literal count `0..63`. |

### Operands And Semantics

Shifts the 64-bit bit pattern of `rValue.int` logically left by `count` bits
(filling low bits with zeros) and writes the resulting 64-bit pattern to
`rResult.int`. Sources and other destination components are unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the shift count is negative or `>= 64`.

### Example

<!-- rxas-example name="integer-ishl" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,3
    ishl r0,r1,2
    ret
```

### Related

`ishr`, `iand`, `ior`, `ixor`.

## `ishr`

Bitwise logical right shift of a 64-bit integer bit pattern.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0084` | `ishr rResult,rValue,rCount` | Logical right shift by register count `0..63`. |
| `0x0085` | `ishr rResult,rValue,count` | Logical right shift by literal count `0..63`. |

### Operands And Semantics

Shifts the 64-bit unsigned bit pattern of `rValue.int` logically right by
`count` bits (filling high bits with zeros) and writes the resulting 64-bit
integer to `rResult.int`. Sources and other destination components remain
unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the shift count is negative or `>= 64`.

### Example

<!-- rxas-example name="integer-ishr" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,12
    ishr r0,r1,2
    ret
```

### Related

`ishl`, `iand`, `ior`, `ixor`.

## `isub`

Subtract two 64-bit signed integers with wrapped overflow signaling.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x000c` | `isub rResult,rLeft,rRight` | Register minus register. |
| `0x000d` | `isub rResult,rLeft,integer` | Register minus literal. |
| `0x000e` | `isub rResult,integer,rRight` | Literal minus register. |

### Operands And Semantics

The destination integer receives the 64-bit two's-complement difference. Only
its integer payload changes; source registers and other destination components
remain unchanged.

### Signals

When the mathematical difference lies outside signed 64-bit `rxinteger`, `isub`
writes the wrapped 64-bit two's-complement difference to `rResult.int` and then
raises `OVERFLOW_UNDERFLOW` (`RXOP_SIGNAL_PHASE_AFTER_WRITES`, root default
`HALT`).

### Example

<!-- rxas-example name="integer-isub" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,2
    isub r0,10,r1
    ret
```

### Related

`iadd`, `dec`, `imult`.

## `itob`

Canonicalize an integer payload as Boolean in place.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00ae` | `itob rValue` | Replace zero with `0`, nonzero with `1` in place. |
| `0x01c6` | `itob rResult,rValue` | Convert `rValue.int` to Boolean `rResult.int` (whole-register kill). |

### Operands And Semantics

The one-register form normalizes only `rValue`'s integer payload. The
two-register form reads `rValue.int` (supporting `rResult == rValue`), leaves
`rValue` unchanged when distinct, and clears all non-integer payloads,
attributes, and flags on `rResult`.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-itob" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,-3
    itob r0
    ret
```

### Related

`btoi`, `ftob`, `stob`.

## `itof`

Convert an integer payload to floating point in the same register or directly
into a separate destination.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00ab` | `itof rValue` | Assign `(double)rValue.int` to its float payload in place. |
| `0x00c4` | `itof rResult,rValue` | Convert `rValue.int` directly to `rResult.float` (whole-register kill). |

### Operands And Semantics

The in-place form changes only `rValue`'s float payload. The two-register form
reads `rValue.int` (supporting `rResult == rValue`), leaves `rValue` unchanged
when distinct, and performs a whole-register kill on `rResult`, writing only
its floating-point payload (clearing any prior integer, string, decimal,
binary, attribute, or flag state). Large integers can round to the nearest
representable host `double`.

### Signals

This instruction does not report precision loss or signal.

### Example

<!-- rxas-example name="integer-itof" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,42
    itof r0
    ret
```

### Related

`ftoi`, `btof`, `itos`.

## `itos`

Format an integer payload as a decimal string in the same register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00a9` | `itos rValue` | Replace the string payload with the integer spelling in place. |
| `0x01c2` | `itos rResult,rValue` | Format `rValue.int` directly into `rResult.string` (whole-register kill). |

### Operands And Semantics

Formatting uses the current frame numeric context. The one-register form
replaces only `rValue`'s string payload. The two-register form reads only
`rValue.int` (supporting `rResult == rValue`), leaves `rValue` unchanged when
distinct, and clears all non-string payloads, attributes, and flags on
`rResult`.

### Signals

There is no translated VM signal; allocation failure is fatal.

### Example

<!-- rxas-example name="integer-itos" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,-42
    itos r0
    ret
```

### Related

`stoi`, `itof`, `btos`.

## `ixor`

Compute bitwise exclusive OR of two integers.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0080` | `ixor rResult,rLeft,rRight` | XOR register integers. |
| `0x0081` | `ixor rResult,rLeft,integer` | XOR with a literal. |

### Operands And Semantics

Every fixed-width integer bit participates. Only the destination integer
payload changes; source registers are unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-ixor" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,10
    ixor r0,r1,6
    ret
```

### Related

`iand`, `ior`, `inot`.

## `not`

Compute logical negation of an integer truth value.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x008a` | `not rResult,rValue` | Store `1` for zero, otherwise `0`. |

### Operands And Semantics

The destination integer becomes a canonical Boolean. Only that payload changes;
the source remain unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-not" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,0
    not r0,r1
    ret
```

### Related

`and`, `or`, `inot`.

## `or`

Compute logical disjunction of two integer truth values.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0089` | `or rResult,rLeft,rRight` | Store `1` iff either operand is nonzero. |

### Operands And Semantics

The destination integer becomes canonical Boolean `0` or `1`. Only its integer
payload changes; sources remain unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-or" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,0
    load r2,2
    or r0,r1,r2
    ret
```

### Related

`and`, `not`, `ior`.

## `req`

Perform loose REXX equality comparison.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0142` | `req rResult,rLeft,rRight` | Compare register strings. |
| `0x0143` | `req rResult,rLeft,"right"` | Compare register with constant. |
| `0x0144` | `req rResult,"left",rRight` | Compare constant with register. |

### Operands And Semantics

If both complete strings parse as floating-point numbers, numeric values are
compared. Otherwise bytes are compared lexically after padding the shorter
string on the right with spaces. The destination integer becomes `0` or `1`;
sources are unchanged.

### Signals

This instruction does not signal for nonnumeric text or invalid UTF-8.

### Example

<!-- rxas-example name="integer-req" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,"01"
    req r0,r1,"1"
    ret
```

### Related

`rne`, `rseq`, `seq`.

## `rgt`

Perform loose REXX greater-than comparison.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0148` | `rgt rResult,rLeft,rRight` | Register strings. |
| `0x0149` | `rgt rResult,rLeft,"right"` | Register and constant. |
| `0x014a` | `rgt rResult,"left",rRight` | Constant and register. |

### Operands And Semantics

Both numeric strings compare as floating-point numbers; otherwise comparison is
unsigned-byte lexical with right-space padding. The destination integer becomes
`1` only when left is greater. Sources are unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-rgt" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,"9"
    rgt r0,r1,"2"
    ret
```

### Related

`rgte`, `rlt`, `req`.

## `rgte`

Perform loose REXX greater-than-or-equal comparison.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x014b` | `rgte rResult,rLeft,rRight` | Register strings. |
| `0x014c` | `rgte rResult,rLeft,"right"` | Register and constant. |
| `0x014d` | `rgte rResult,"left",rRight` | Constant and register. |

### Operands And Semantics

Comparison is numeric when both strings parse as floating point, otherwise
unsigned-byte lexical with right-space padding. The destination receives
canonical Boolean greater-or-equal; sources are unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-rgte" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,"2"
    rgte r0,r1,"2.0"
    ret
```

### Related

`rgt`, `rlte`, `req`.

## `rlt`

Perform loose REXX less-than comparison.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x014e` | `rlt rResult,rLeft,rRight` | Register strings. |
| `0x014f` | `rlt rResult,rLeft,"right"` | Register and constant. |
| `0x0150` | `rlt rResult,"left",rRight` | Constant and register. |

### Operands And Semantics

Both numeric strings compare as floating-point numbers; otherwise comparison is
unsigned-byte lexical with right-space padding. The destination integer is `1`
only when left is less. Sources are unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-rlt" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,"2"
    rlt r0,r1,"10"
    ret
```

### Related

`rlte`, `rgt`, `req`.

## `rlte`

Perform loose REXX less-than-or-equal comparison.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0151` | `rlte rResult,rLeft,rRight` | Register strings. |
| `0x0152` | `rlte rResult,rLeft,"right"` | Register and constant. |
| `0x0153` | `rlte rResult,"left",rRight` | Constant and register. |

### Operands And Semantics

Comparison is numeric when both strings parse as floating point, otherwise
unsigned-byte lexical with right-space padding. The destination receives
canonical Boolean less-or-equal; sources are unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-rlte" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,"10"
    rlte r0,r1,"10.0"
    ret
```

### Related

`rlt`, `rgte`, `req`.

## `rne`

Perform loose REXX inequality comparison.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0145` | `rne rResult,rLeft,rRight` | Compare register strings. |
| `0x0146` | `rne rResult,rLeft,"right"` | Register and constant. |
| `0x0147` | `rne rResult,"left",rRight` | Constant and register. |

### Operands And Semantics

Both numeric strings compare as floating-point numbers; otherwise the VM uses
unsigned-byte lexical comparison with right-space padding. The destination is
`1` when unequal and `0` when equal. Sources are unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="integer-rne" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,"2"
    rne r0,r1,"3"
    ret
```

### Related

`req`, `rseq`, `sne`.

## `rseq`

Compare strings for equality after trimming ASCII spaces at both ends.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x004e` | `rseq rResult,rLeft,rRight` | Compare two register strings. |
| `0x004f` | `rseq rResult,rLeft,"right"` | Compare register with constant. |

### Operands And Semantics

Leading and trailing byte `0x20` spaces are ignored independently, then the
remaining bytes must match exactly. Unlike `req`, numeric spellings are not
converted and internal spaces are significant. The destination integer becomes
`0` or `1`; sources are unchanged.

### Signals

This byte comparison does not validate UTF-8 or signal.

### Example

<!-- rxas-example name="integer-rseq" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,"  value "
    rseq r0,r1,"value"
    ret
```

### Related

`req`, `seq`, `sne`.
