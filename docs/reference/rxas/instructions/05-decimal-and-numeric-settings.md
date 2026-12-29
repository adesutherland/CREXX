# Decimal And Numeric Settings

These instructions manage the current frame's numeric context (`RXOP_CAP_CORE`:
`setnum*`, `getnum*`, `numsci`, `numeng`) and perform arbitrary-precision or
hardware decimal arithmetic, comparison, conversion, and extraction through the
active decimal provider (`RXOP_CAP_DECIMAL`: `0x01cb..0x0203`). A decimal
literal uses RXAS decimal syntax such as `1d` or `1.25d`. Unless an entry states
otherwise, decimal-plugin conditions are propagated as their corresponding VM
signal.

## `btod`

Convert an in-place Boolean integer to decimal.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01cd` | `btod rValue` | Set the decimal payload to zero or one in place. |
| `0x01fc` | `btod rResult,rValue` | Convert Boolean `rValue.int` to `rResult.decimal` (whole-register kill). |

### Operands And Semantics

Zero in the source integer payload converts to decimal zero; any nonzero value
converts to decimal one under the current context. The one-register form
modifies only `rValue`'s decimal payload. The two-register form reads
`rValue.int` (supporting `rResult == rValue`), leaves `rValue` unchanged when
distinct, and clears all non-decimal payloads, attributes, and flags on
`rResult`.

### Signals

None. Boolean-to-decimal conversion uses the total integer-to-decimal plugin
contract and clears stale plugin diagnostics. Allocation failure follows the
VM panic-on-OOM convention.

### Example

<!-- rxas-example name="decimal-btod" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,1
    btod r0
    ret
```

### Related

`itod`, `ftod`, `dtob`.

## `dadd`

Add two decimal values under the current numeric context.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01b9` | `dadd rResult,rLeft,rRight` | Add register decimals. |
| `0x01ba` | `dadd rResult,rLeft,decimal` | Add a decimal literal. |

### Operands And Semantics

The destination decimal payload receives the context-rounded sum. Register
sources, scalar payloads, attributes, and remain unchanged; destination
aliasing with a source is supported by the plugin.

### Signals

Propagates decimal-plugin conditions, including invalid operands and context
overflow/underflow.

### Example

<!-- rxas-example name="decimal-dadd" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,1.5d
    dadd r0,r1,2.5d
    ret
```

### Related

`dsub`, `dmult`, `setnumdgts`.

## `dcopy`

Copy only a decimal payload between registers.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01b0` | `dcopy rDestination,rSource` | Duplicate the source decimal storage. |

### Operands And Semantics

The destination decimal buffer is allocated or enlarged as necessary and
receives the exact encoded decimal. An absent or logically empty source clears
the destination's logical decimal length while retaining reusable backing
storage. Other payloads, attributes, type metadata, and flags remain
intact. Self-copy is a no-op; the source is unchanged.

### Signals

This instruction does not signal. Allocation failure remains fatal rather than
being translated into a VM signal.

### Example

<!-- rxas-example name="decimal-dcopy" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,1.25d
    dcopy r0,r1
    ret
```

### Related

`copy`, `dtos`, `load`.

## `ddiv`

Divide decimal values under the current numeric context.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01c0` | `ddiv rResult,rDividend,rDivisor` | Register decimals. |
| `0x01c1` | `ddiv rResult,rDividend,divisor` | Literal divisor. |
| `0x01c2` | `ddiv rResult,dividend,rDivisor` | Literal dividend. |

### Operands And Semantics

The destination decimal receives the context-rounded quotient. Register sources
and non-decimal destination state remain unchanged.

### Signals

Propagates decimal-plugin conditions, notably division by zero, invalid decimal
data, and context overflow/underflow.

### Example

<!-- rxas-example name="decimal-ddiv" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,9d
    ddiv r0,r1,2d
    ret
```

### Related

`didiv`, `dmod`, `dmult`.

## `deq`

Compare decimal values for numeric equality.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01c9` | `deq rResult,rLeft,rRight` | Compare register decimals. |
| `0x01ca` | `deq rResult,rLeft,decimal` | Compare with a decimal literal. |

### Operands And Semantics

The destination is set to integer Boolean `1` when decimal numeric values are
equal, otherwise `0`. Exponent/encoding differences do not defeat numeric
equality. Sources are unchanged.

### Signals

Propagates decimal-plugin invalid-operand conditions.

### Example

<!-- rxas-example name="decimal-deq" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,1d
    deq r0,r1,1.0d
    ret
```

### Related

`dne`, `deqbr`, `dgt`.

## `deqbr`

Branch when two register decimals are numerically equal.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01db` | `deqbr label,rLeft,rRight` | Branch on decimal equality. |

### Operands And Semantics

True transfers to the procedure-local label; false falls through. Sources and
all value state remains unchanged.

### Signals

Propagates decimal-plugin invalid-operand conditions.

### Example

<!-- rxas-example name="decimal-deqbr" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r0,1d
    load r1,1.0d
    deqbr equal,r0,r1
    ret
equal:
    ret
```

### Related

`deq`, `dgtbr`, `dltbr`.

## `dextr`

Extract a decimal into a coefficient string and integer exponent.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01df` | `dextr rCoefficient,rExponent,rDecimal` | Split the decimal representation. |

### Operands And Semantics

The plugin normalizes and rounds to the current digits setting, trims trailing
coefficient zeros, writes the coefficient string (or `nan`, `inf`, `-inf`) to
the first destination, and writes the base-ten exponent integer to the second.
The source decimal is unchanged.

### Signals

The instruction does not perform the normal post-call plugin-signal check;
allocation failure is not translated into a VM signal.

### Example

<!-- rxas-example name="decimal-dextr" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r2,12.5d
    dextr r0,r1,r2
    ret
```

### Related

`dtos`, `fextr`, `getnumdgts`.

## `dgt`

Compare whether one decimal value is greater than another.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01cd` | `dgt rResult,rLeft,rRight` | Register decimals. |
| `0x01ce` | `dgt rResult,rLeft,decimal` | Register and literal. |
| `0x01cf` | `dgt rResult,decimal,rRight` | Literal and register. |

### Operands And Semantics

The destination becomes integer Boolean `1` iff left is numerically greater,
otherwise `0`. Sources are unchanged.

### Signals

Propagates decimal-plugin invalid-operand conditions.

### Example

<!-- rxas-example name="decimal-dgt" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,2d
    dgt r0,3d,r1
    ret
```

### Related

`dgte`, `dlt`, `dgtbr`.

## `dgtbr`

Branch when one register decimal is greater than another.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01d9` | `dgtbr label,rLeft,rRight` | Branch on decimal greater-than. |

### Operands And Semantics

True transfers to the procedure-local label; false falls through. Sources and
value state is unchanged.

### Signals

Propagates decimal-plugin invalid-operand conditions.

### Example

<!-- rxas-example name="decimal-dgtbr" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r0,2d
    load r1,1d
    dgtbr greater,r0,r1
    ret
greater:
    ret
```

### Related

`dgt`, `dltbr`, `deqbr`.

## `dgte`

Compare whether one decimal value is greater than or equal to another.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01d0` | `dgte rResult,rLeft,rRight` | Register decimals. |
| `0x01d1` | `dgte rResult,rLeft,decimal` | Register and literal. |
| `0x01d2` | `dgte rResult,decimal,rRight` | Literal and register. |

### Operands And Semantics

The destination becomes canonical integer Boolean greater-or-equal. Numeric
decimal comparison ignores encoding/exponent differences; sources are unchanged.

### Signals

Propagates decimal-plugin invalid-operand conditions.

### Example

<!-- rxas-example name="decimal-dgte" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,2d
    dgte r0,r1,2.0d
    ret
```

### Related

`dgt`, `dlte`, `deq`.

## `didiv`

Divide decimal values and truncate the quotient to an integral decimal.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01c3` | `didiv rResult,rDividend,rDivisor` | Register decimals. |
| `0x01c4` | `didiv rResult,rDividend,divisor` | Literal divisor. |
| `0x01c5` | `didiv rResult,dividend,rDivisor` | Literal dividend. |

### Operands And Semantics

The plugin first performs context decimal division, then truncates the result
toward zero to a decimal with no fractional part. Register sources are unchanged.

### Signals

Propagates plugin division, invalid-operand, overflow, and underflow conditions.

### Example

<!-- rxas-example name="decimal-didiv" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,7d
    didiv r0,r1,2d
    ret
```

### Related

`ddiv`, `dmod`, `dtoi`.

## `dlt`

Compare whether one decimal value is less than another.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01d3` | `dlt rResult,rLeft,rRight` | Register decimals. |
| `0x01d4` | `dlt rResult,rLeft,decimal` | Register and literal. |
| `0x01d5` | `dlt rResult,decimal,rRight` | Literal and register. |

### Operands And Semantics

The destination becomes integer Boolean `1` iff left is numerically less,
otherwise `0`. Sources are unchanged.

### Signals

Propagates decimal-plugin invalid-operand conditions.

### Example

<!-- rxas-example name="decimal-dlt" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,3d
    dlt r0,2d,r1
    ret
```

### Related

`dlte`, `dgt`, `dltbr`.

## `dltbr`

Branch when one register decimal is less than another.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01da` | `dltbr label,rLeft,rRight` | Branch on decimal less-than. |

### Operands And Semantics

True transfers to the procedure-local label; false falls through. Both decimal
sources remain unchanged.

### Signals

Propagates decimal-plugin invalid-operand conditions.

### Example

<!-- rxas-example name="decimal-dltbr" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r0,1d
    load r1,2d
    dltbr less,r0,r1
    ret
less:
    ret
```

### Related

`dlt`, `dgtbr`, `deqbr`.

## `dlte`

Compare whether one decimal value is less than or equal to another.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01d6` | `dlte rResult,rLeft,rRight` | Register decimals. |
| `0x01d7` | `dlte rResult,rLeft,decimal` | Register and literal. |
| `0x01d8` | `dlte rResult,decimal,rRight` | Literal and register. |

### Operands And Semantics

The destination becomes canonical integer Boolean less-or-equal. Decimal
sources, and other destination state remain unchanged.

### Signals

Propagates decimal-plugin invalid-operand conditions.

### Example

<!-- rxas-example name="decimal-dlte" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,2d
    dlte r0,r1,2d
    ret
```

### Related

`dlt`, `dgte`, `deq`.

## `dmod`

Compute the decimal remainder paired with truncating decimal division.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01c6` | `dmod rResult,rDividend,rDivisor` | Register decimals. |
| `0x01c7` | `dmod rResult,rDividend,divisor` | Literal divisor. |
| `0x01c8` | `dmod rResult,dividend,rDivisor` | Literal dividend. |

### Operands And Semantics

The VM computes `dividend - truncate(dividend/divisor) * divisor` using plugin
decimal operations and the current context. Register sources remain unchanged;
aliasing the destination with either source is supported.

### Signals

Propagates plugin conditions from division, truncation, multiplication, or
subtraction, including division by zero.

### Example

<!-- rxas-example name="decimal-dmod" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,7d
    dmod r0,r1,3d
    ret
```

### Related

`didiv`, `ddiv`, `dmult`.

## `dmult`

Multiply decimal values under the current numeric context.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01be` | `dmult rResult,rLeft,rRight` | Multiply register decimals. |
| `0x01bf` | `dmult rResult,rLeft,decimal` | Multiply by a literal. |

### Operands And Semantics

The destination decimal receives the context-rounded product. Sources and
non-decimal value state remain unchanged; destination aliasing is supported.

### Signals

Propagates decimal-plugin invalid, overflow, and underflow conditions.

### Example

<!-- rxas-example name="decimal-dmult" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,2.5d
    dmult r0,r1,4d
    ret
```

### Related

`dadd`, `ddiv`, `dpow`.

## `dne`

Compare decimal values for numeric inequality.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01cb` | `dne rResult,rLeft,rRight` | Compare register decimals. |
| `0x01cc` | `dne rResult,rLeft,decimal` | Compare with a literal. |

### Operands And Semantics

The destination becomes integer Boolean `1` when numeric decimal values differ
and `0` when equal. Sources, decimal encodings, and remain unchanged.

### Signals

Propagates decimal-plugin invalid-operand conditions.

### Example

<!-- rxas-example name="decimal-dne" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,1d
    dne r0,r1,2d
    ret
```

### Related

`deq`, `dgt`, `dlt`.

## `dpow`

Raise a decimal base to a decimal exponent under the current context.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01dc` | `dpow rResult,rBase,rExponent` | Register operands. |
| `0x01dd` | `dpow rResult,rBase,exponent` | Literal exponent. |
| `0x01de` | `dpow rResult,base,rExponent` | Literal base. |

### Operands And Semantics

The decimal plugin computes and context-rounds the power into the destination
decimal payload. Register sources and unrelated value state are unchanged.

### Signals

Propagates plugin invalid-operation, overflow, underflow, and allocation
conditions, including unsupported base/exponent combinations.

### Example

<!-- rxas-example name="decimal-dpow" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,2d
    dpow r0,r1,3d
    ret
```

### Related

`dmult`, `ipow`, `fpow`.

## `dsub`

Subtract decimal values under the current numeric context.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01bb` | `dsub rResult,rLeft,rRight` | Register decimals. |
| `0x01bc` | `dsub rResult,rLeft,decimal` | Literal subtrahend. |
| `0x01bd` | `dsub rResult,decimal,rRight` | Literal minuend. |

### Operands And Semantics

The destination decimal receives the context-rounded difference. Register
sources and unrelated destination state remain unchanged; aliasing is supported.

### Signals

Propagates decimal-plugin invalid, overflow, underflow, and allocation
conditions.

### Example

<!-- rxas-example name="decimal-dsub" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,2d
    dsub r0,5d,r1
    ret
```

### Related

`dadd`, `dmult`.

## `dtob`

Convert a decimal payload to Boolean integer in place.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01d1` | `dtob rValue` | Set integer to `0` for decimal zero, else `1`, in place. |
| `0x0200` | `dtob rResult,rValue` | Convert `rValue.decimal` to Boolean `rResult.int` (whole-register kill). |

### Operands And Semantics

The plugin's decimal zero test determines the canonical Boolean. The
one-register form modifies only `rValue.int`. The two-register form reads
`rValue.decimal` (supporting `rResult == rValue`), leaves `rValue` unchanged
when distinct, and clears all non-integer payloads, attributes, and flags on
`rResult`.

### Signals

Propagates decimal-plugin invalid-operand conditions.

### Example

<!-- rxas-example name="decimal-dtob" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,0.1d
    dtob r0
    ret
```

### Related

`btod`, `dtoi`, `dtof`.

## `dtof`

Convert a decimal payload to host floating point in place.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01d4` | `dtof rValue` | Write the nearest supported `double` payload in place. |
| `0x0203` | `dtof rResult,rValue` | Convert `rValue.decimal` directly to `rResult.float` (whole-register kill). |

### Operands And Semantics

Conversion can round when the decimal is not exactly representable. The
one-register form modifies only `rValue.float`. The two-register form reads
`rValue.decimal` (supporting `rResult == rValue`), leaves `rValue` unchanged
when distinct, and clears all non-float payloads, attributes, and flags on
`rResult`.

### Signals

Propagates plugin invalid, overflow, and underflow conversion conditions.

### Example

<!-- rxas-example name="decimal-dtof" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,1.25d
    dtof r0
    ret
```

### Related

`ftod`, `dtoi`, `dtos`.

## `dtoi`

Convert a decimal payload to fixed-width integer in place.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01d0` | `dtoi rValue` | Write the converted integer payload in place. |
| `0x01ff` | `dtoi rResult,rValue` | Convert `rValue.decimal` directly to `rResult.int` (whole-register kill). |

### Operands And Semantics

The plugin converts under its integer-conversion rules. The one-register form
writes only `rValue.int` while leaving `rValue.decimal` intact. The two-register
form reads `rValue.decimal` (supporting `rResult == rValue`), leaves `rValue`
unchanged when distinct, and clears all non-integer payloads, attributes, and
flags on `rResult`.

### Signals

Propagates invalid, nonintegral, and out-of-range plugin conversion conditions.

### Example

<!-- rxas-example name="decimal-dtoi" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,42d
    dtoi r0
    ret
```

### Related

`itod`, `dtob`, `didiv`.

## `dtos`

Format a decimal payload as a string in place.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01cf` | `dtos rValue` | Replace the string payload with plugin formatting in place. |
| `0x01fe` | `dtos rResult,rValue` | Format `rValue.decimal` directly into `rResult.string` (whole-register kill). |

### Operands And Semantics

The current digits, form, case, fuzz, and standard settings govern formatting;
decimal absence formats as `nan`. The one-register form preserves
`rValue.decimal`. The two-register form reads `rValue.decimal` (supporting
`rResult == rValue`), leaves `rValue` unchanged when distinct, and clears all
non-string payloads, attributes, and flags on `rResult`.

### Signals

This instruction does not signal. Decimal-plugin formatting diagnostics are
cleared at this total conversion boundary; buffer allocation failure remains
fatal rather than being translated into a VM signal.

### Example

<!-- rxas-example name="decimal-dtos" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,12.5d
    dtos r0
    ret
```

### Related

`stod`, `dextr`, `dtof`.

## `ftod`

Convert a host floating-point payload to decimal in place.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01d3` | `ftod rValue` | Replace the decimal payload from `rValue.float` in place. |
| `0x0202` | `ftod rResult,rValue` | Convert `rValue.float` directly into `rResult.decimal` (whole-register kill). |

### Operands And Semantics

The current decimal context governs conversion and rounding. The one-register
form modifies only `rValue.decimal`. The two-register form reads `rValue.float`
(supporting `rResult == rValue`), leaves `rValue` unchanged when distinct, and
clears all non-decimal payloads, attributes, and flags on `rResult`.

### Signals

Propagates plugin invalid, overflow, underflow, and allocation conditions.

### Example

<!-- rxas-example name="decimal-ftod" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,1.25
    ftod r0
    ret
```

### Related

`dtof`, `itod`, `stod`.

## `getnumcas`

Read the numeric exponent-letter case setting.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00bd` | `getnumcas rCase` | Store `1` for lower or `2` for upper. |

### Operands And Semantics

Only the destination integer payload changes; the numeric context is unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="decimal-getnumcas" test="run" -->
```rxas
.globals=0

main() .locals=1
    getnumcas r0
    ret
```

### Related

`setnumcas`, `numeng`, `numsci`.

## `getnumdgts`

Read the current decimal precision in digits.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00b4` | `getnumdgts rDigits` | Store the context digits value. |

### Operands And Semantics

Only the destination integer payload changes; no context is mutated.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="decimal-getnumdgts" test="run" -->
```rxas
.globals=0

main() .locals=1
    getnumdgts r0
    ret
```

### Related

`setnumdgts`, `getnumfuz`.

## `getnumfrm`

Read the numeric notation form.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00ba` | `getnumfrm rForm` | Store `1` scientific or `2` engineering. |

### Operands And Semantics

Only the destination integer payload changes.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="decimal-getnumfrm" test="run" -->
```rxas
.globals=0

main() .locals=1
    getnumfrm r0
    ret
```

### Related

`setnumfrm`, `numeng`, `numsci`.

## `getnumfuz`

Read the current numeric fuzz value.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00b7` | `getnumfuz rFuzz` | Store the context fuzz digits. |

### Operands And Semantics

Only the destination integer payload changes.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="decimal-getnumfuz" test="run" -->
```rxas
.globals=0

main() .locals=1
    getnumfuz r0
    ret
```

### Related

`setnumfuz`, `getnumdgts`.

## `getnumstd`

Read the numeric standard selector.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00c0` | `getnumstd rStandard` | Store `1` common or `2` classic. |

### Operands And Semantics

Only the destination integer payload changes.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="decimal-getnumstd" test="run" -->
```rxas
.globals=0

main() .locals=1
    getnumstd r0
    ret
```

### Related

`setnumstd`, `numeng`, `numsci`.

## `itod`

Convert an integer payload to decimal in place.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01d2` | `itod rValue` | Replace the decimal payload from `rValue.int` in place. |
| `0x0201` | `itod rResult,rValue` | Convert `rValue.int` directly into `rResult.decimal` (whole-register kill). |

### Operands And Semantics

The current decimal context governs conversion. The one-register form modifies
only `rValue.decimal`. The two-register form reads `rValue.int` (supporting
`rResult == rValue`), leaves `rValue` unchanged when distinct, and clears all
non-decimal payloads, attributes, and flags on `rResult`.

### Signals

None. Integer-to-decimal conversion is total for every `rxinteger` and clears
stale plugin diagnostics. Allocation failure follows the VM panic-on-OOM
convention rather than becoming a language signal.

### Example

<!-- rxas-example name="decimal-itod" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,42
    itod r0
    ret
```

### Related

`dtoi`, `btod`, `ftod`.

## `numeng`

Install a complete engineering-notation numeric context.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00c2` | `numeng digits,case,standard` | Set engineering form and reset fuzz. |

### Operands And Semantics

`digits` must be at least 5; `case` is `1` lower or `2` upper; `standard` is
`1` common or `2` classic. On success the frame receives those settings,
engineering form `2`, and fuzz zero, then synchronizes the decimal plugin.

### Signals

Raises `INVALID_ARGUMENTS` before mutation when any literal is outside its
accepted range.

### Example

<!-- rxas-example name="decimal-numeng" test="run" -->
```rxas
.globals=0

main() .locals=0
    numeng 9,1,1
    ret
```

### Related

`numsci`, `setnumfrm`, `setnumdgts`.

## `numsci`

Install a complete scientific-notation numeric context.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00c1` | `numsci digits,case,standard` | Set scientific form and reset fuzz. |

### Operands And Semantics

`digits` must be at least 5; `case` is `1` lower or `2` upper; `standard` is
`1` common or `2` classic. Success installs those settings, scientific form
`1`, and fuzz zero, then synchronizes the decimal plugin.

### Signals

Raises `INVALID_ARGUMENTS` before context mutation for an invalid literal.

### Example

<!-- rxas-example name="decimal-numsci" test="run" -->
```rxas
.globals=0

main() .locals=0
    numsci 9,2,1
    ret
```

### Related

`numeng`, `setnumfrm`, `setnumdgts`.

## `setnumcas`

Set the numeric exponent-letter case and synchronize the decimal plugin.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00bb` | `setnumcas rCase` | Read case from an integer payload. |
| `0x00bc` | `setnumcas case` | Use a literal case selector. |

### Operands And Semantics

Accepted values are `1` for lowercase and `2` for uppercase exponent letters.
Success changes the current frame context and immediately synchronizes the
decimal plugin. A register operand remains unchanged.

### Signals

Raises `INVALID_ARGUMENTS` before mutation for values outside `1..2`.

### Example

<!-- rxas-example name="decimal-setnumcas" test="run" -->
```rxas
.globals=0

main() .locals=0
    setnumcas 2
    ret
```

### Related

`getnumcas`, `numeng`, `numsci`.

## `setnumdgts`

Set the decimal precision and synchronize the decimal plugin.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00b2` | `setnumdgts rDigits` | Read precision from an integer payload. |
| `0x00b3` | `setnumdgts digits` | Use a literal precision. |

### Operands And Semantics

The implementation accepts every positive value (`>=1`), despite the older
assembler description saying greater than four. Success updates the frame's
digits setting and synchronizes the decimal plugin; a source register is
unchanged.

### Signals

Raises `INVALID_ARGUMENTS` before mutation for zero or negative precision.

### Example

<!-- rxas-example name="decimal-setnumdgts" test="run" -->
```rxas
.globals=0

main() .locals=0
    setnumdgts 9
    ret
```

### Related

`getnumdgts`, `numeng`, `numsci`.

## `setnumfrm`

Set scientific or engineering numeric form.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00b8` | `setnumfrm rForm` | Read form from an integer payload. |
| `0x00b9` | `setnumfrm form` | Use a literal form selector. |

### Operands And Semantics

`1` selects scientific notation and `2` engineering notation. Success updates
the current frame and synchronizes the decimal plugin; register operands remain
unchanged.

### Signals

Raises `INVALID_ARGUMENTS` before mutation outside `1..2`.

### Example

<!-- rxas-example name="decimal-setnumfrm" test="run" -->
```rxas
.globals=0

main() .locals=0
    setnumfrm 2
    ret
```

### Related

`getnumfrm`, `numeng`, `numsci`.

## `setnumfuz`

Set numeric fuzz and synchronize the decimal plugin.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00b5` | `setnumfuz rFuzz` | Read fuzz from an integer payload. |
| `0x00b6` | `setnumfuz fuzz` | Use a literal fuzz value. |

### Operands And Semantics

Nonnegative values are the supported domain. Success updates the current frame
and synchronizes the plugin; a register operand is unchanged. Both forms
validate before changing or synchronizing the current numeric context.

### Signals

Raises `INVALID_ARGUMENTS` for a negative value. The prior fuzz setting is
preserved on that path.

### Example

<!-- rxas-example name="decimal-setnumfuz" test="run" -->
```rxas
.globals=0

main() .locals=0
    setnumfuz 0
    ret
```

### Related

`getnumfuz`, `setnumdgts`, `numeng`.

## `setnumstd`

Set the decimal numeric standard selector.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00be` | `setnumstd rStandard` | Read selector from an integer payload. |
| `0x00bf` | `setnumstd standard` | Use a literal selector. |

### Operands And Semantics

`1` selects common and `2` classic behavior. Success updates the frame context
and synchronizes the plugin; a register operand is unchanged.

### Signals

Raises `INVALID_ARGUMENTS` before mutation outside `1..2`.

### Example

<!-- rxas-example name="decimal-setnumstd" test="run" -->
```rxas
.globals=0

main() .locals=0
    setnumstd 1
    ret
```

### Related

`getnumstd`, `numeng`, `numsci`.

## `stod`

Parse an in-place string payload as a decimal value.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x01ce` | `stod rValue` | Replace the decimal payload from the string in place. |
| `0x01fd` | `stod rResult,rValue` | Parse `rValue.string` directly into `rResult.decimal` (whole-register kill). |

### Operands And Semantics

The source string is parsed under the current decimal context. The one-register
form modifies only `rValue.decimal`. The two-register form reads `rValue.string`
(supporting `rResult == rValue`), leaves `rValue` unchanged when distinct, and
clears all non-decimal payloads, attributes, and flags on `rResult`.

### Signals

Propagates decimal-plugin syntax, range, and allocation conditions.

### Example

<!-- rxas-example name="decimal-stod" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,"12.5"
    stod r0
    ret
```

### Related

`dtos`, `itod`, `ftod`.
