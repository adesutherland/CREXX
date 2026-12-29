# Binary Memory

Binary-memory instructions treat a `.binary` register or `BINARY_CONST` as
byte-addressable or host-item-addressable memory (`RXOP_CAP_CORE`). They are
intended for structured binary data, compact indexes, lookup tables, packed
numeric arrays, parsers, and low-level runtime buffers.

Offsets, item indexes, and lengths are zero-based unless an instruction
explicitly says otherwise. Fixed-width `bget*` and `bset*` fields use canonical
little-endian byte order; host-native `pget*` and `pset*` item instructions use
the running host's native `rxinteger` / `rxfloat` layout in process-local
buffers.

### Shared Conventions

Binary registers are mutable. Binary constants are read-only constant-pool
values and may be written inline as `0x...` or named with `.const`:

```rxas
.const table binary 0x0011223344556677
.const key string "index"
```

An alias is accepted anywhere the corresponding inline binary or string
constant is accepted by that instruction form. Using a binary constant form
does not materialize the constant in a register.

Common operand names:

- `rBin`: mutable binary register.
- `rDst`: destination register.
- `rSrc`: source register or binary constant, depending on the form.
- `rOffset`: integer register containing a zero-based byte offset.
- `rIndex`: integer register containing a zero-based host-item index.
- `rLen`: integer register containing a byte length.
- `rValue`: integer or float register containing a field value.
- `rCmp`: integer register used by compare instructions.
- `bConst`: inline binary literal or binary constant alias.
- `sConst`: inline string literal or string constant alias.

`RXAS 1.0` separates low-level unchecked-by-handler primitives from trappable
range operations:

- **Mandatory untrappable bounds panics (`RXSC_TERMINAL`)**: low-level fixed-width
  reads and writes (`bgetu8`, `bgeti8`, `bgetu16`, `bgeti16`, `bgetu32`,
  `bgeti32`, `bgeti64`, `bgetf32`, `bgetf64`, `bsetu8`, `bseti8`, `bsetu16`,
  `bseti16`, `bsetu32`, `bseti32`, `bseti64`, `bsetf32`, `bsetf64`), host-native
  packed item reads and writes (`pgeti`, `pseti`, `pgetf`, `psetf`), and `bfill`
  terminate execution with an untrappable `OUT_OF_RANGE` bounds panic when an
  offset, item index, or narrowed integer value is out of range (and `FAILURE`
  on float decode/encode failure). Callers that need catchable validation before
  low-level access can check spans upfront with `bcheckrange`.
- **Trappable `OUT_OF_RANGE` signals (`RXSC_STATIC`)**: `bcheckrange`, `bslice`,
  `bupdate`, `setbyte`, `bresize`, three-operand `bcopy`, `bgets`, `bsets`,
  `bmove`, `bmemmove`, `bcmpb`, and `bcmps` raise a normal catchable
  `OUT_OF_RANGE` signal before mutating destination state (plus `UNICODE_ERROR`
  on invalid UTF-8 text fields and `FAILURE` on allocation failure).
- **Tolerant byte read**: `getbyte` returns `-1` when the offset lies outside
  the binary buffer without signaling.

## `bappend`

Append the binary payload of one register to the end of another register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x008f` | `bappend rDst,rRight` | Append all bytes from `rRight` to `rDst`. |

### Operands And Semantics

`rDst` and `rRight` are binary registers. `rDst` is resized to hold its original
bytes followed by `rRight`. `rRight` is unchanged.

### Signals

Allocation failure raises `FAILURE`.

### Example

<!-- rxas-example name="binary-bappend" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r0,0x01
    load r1,0x0203
    bappend r0,r1
    ret
```

### Related

`bconcat`, `bcopy`, `bupdate`.

## `bcheckrange`

Check that a byte range fits inside a binary register without changing any
operand.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0166` | `bcheckrange rBin,rOffset,rLen` | Assert that `rOffset..rOffset+rLen` is inside `rBin`. |

### Operands And Semantics

`rOffset` and `rLen` are integer registers. The end offset is exclusive.

### Signals

Raises `OUT_OF_RANGE` for a negative offset, negative length, arithmetic
overflow while computing the end offset, or a range past the logical binary
length.

### Example

<!-- rxas-example name="binary-bcheckrange" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r0,0x001122
    load r1,1
    load r2,2
    bcheckrange r0,r1,r2
    ret
```

### Related

`bcopy`, `bget*`, `bset*`, `bgets`, `bsets`.

## `bclear`

Clear a binary register by setting its logical byte length to zero.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0156` | `bclear rBin` | Set `rBin` to an empty binary value. |

### Operands And Semantics

The register remains a binary value with a zero logical length.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="binary-bclear" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,0x0011
    bclear r0
    ret
```

### Related

`bresize`, `blen`.

## `bcmpb`

Compare bytes from binary memory with another binary value without copying the
source slice into a temporary register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x017d` | `bcmpb rCmp,rBin,rNeedle` | Compare a slice of `rBin` with binary register `rNeedle`. |
| `0x017e` | `bcmpb rCmp,bConst,rNeedle` | Compare a slice of binary constant `bConst` with binary register `rNeedle`. |
| `0x017f` | `bcmpb rCmp,rBin,bConst` | Compare a slice of `rBin` with binary constant `bConst`. |
| `0x0180` | `bcmpb rCmp,bConst,bConst` | Compare a slice of one binary constant with another binary constant. |

### Operands And Semantics

On entry, `rCmp` contains the byte offset into the source. The compare length is
the full logical byte length of the needle. On return, `rCmp` is overwritten
with `-1`, `0`, or `1` for unsigned-byte lexicographic ordering.

### Signals

Raises `OUT_OF_RANGE` when the source offset is negative or the needle-length
source range does not fit. If the caller still needs the offset after the
compare, copy it to a scratch register first.

### Example

<!-- rxas-example name="binary-bcmpb" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r0,1
    load r1,0x001122
    bcmpb r0,r1,0x1122
    ret
```

### Related

`bcmps`, `bgets`, `bcopy`.

## `bcmps`

Compare a zero-terminated UTF-8 field in binary memory with a string without
copying the source field into a temporary string register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0181` | `bcmps rCmp,rBin,rString` | Compare a binary-register text field with string register `rString`. |
| `0x0182` | `bcmps rCmp,rBin,sConst` | Compare a binary-register text field with string constant `sConst`. |
| `0x0183` | `bcmps rCmp,bConst,rString` | Compare a binary-constant text field with string register `rString`. |
| `0x0184` | `bcmps rCmp,bConst,sConst` | Compare a binary-constant text field with string constant `sConst`. |

### Operands And Semantics

On entry, `rCmp` contains the byte offset of a zero-terminated UTF-8 field in
the binary source. On return, `rCmp` is overwritten with `-1`, `0`, or `1` using
normal string comparison ordering.

### Signals

Raises `OUT_OF_RANGE` if the offset is negative, the offset is beyond the
source, or no NUL terminator is found. Raises `UNICODE_ERROR` if the field bytes
before the terminator are not valid UTF-8.

### Example

<!-- rxas-example name="binary-bcmps" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r0,0
    load r1,0x616200
    bcmps r0,r1,"ab"
    ret
```

### Related

`bcmpb`, `bgets`, `bsets`.

## `bconcat`

Concatenate two binary registers into a destination register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x008e` | `bconcat rDst,rLeft,rRight` | Store `rLeft || rRight` as a binary value in `rDst`. |

### Operands And Semantics

All operands are registers. The source operands are read as binary values.

### Signals

Allocation failure raises `FAILURE`.

### Example

<!-- rxas-example name="binary-bconcat" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,0x01
    load r2,0x02
    bconcat r0,r1,r2
    ret
```

### Related

`bappend`, `bcopy`.

## `bcopy`

Copy binary data either as a whole-register copy or as a target-sized slice from
a register or constant source.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0154` | `bcopy rDst,rSrc` | Copy the whole binary payload of register `rSrc` into `rDst`. |
| `0x0168` | `bcopy rDst,rSrc,rOffset` | Copy `blen(rDst)` bytes from binary register `rSrc` at `rOffset` into `rDst`. |
| `0x0169` | `bcopy rDst,bConst,rOffset` | Copy `blen(rDst)` bytes from binary constant `bConst` at `rOffset` into `rDst`. |

### Operands And Semantics

The three-operand forms use the current logical length of `rDst` as the copy
length. The destination must therefore be sized before the instruction runs.

### Signals

Three-operand forms raise `OUT_OF_RANGE` when `rOffset` is negative or the
target-sized slice does not fit in the source. Allocation failure raises
`FAILURE`.

### Example

<!-- rxas-example name="binary-bcopy-one" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,0x001122
    bcopy r0,r1
    ret
```

### Related

`bresize`, `blen`, `bmove`, `bmemmove`.

## `bfill`

Fill every byte in a binary register with one byte value.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0157` | `bfill rBin,rByte` | Fill the current logical byte range of `rBin` with `rByte`. |

### Operands And Semantics

`rByte` is an integer register and must contain a value in `0..255`.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
when `rByte.int` is outside `0..255`.

### Example

<!-- rxas-example name="binary-bfill" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r0,0x000000
    load r1,255
    bfill r0,r1
    ret
```

### Related

`bresize`, `bclear`, `setbyte`.

## `bgetf32`

Read an IEEE binary32 field and widen it into a VM float register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0173` | `bgetf32 rOut,rBin,rOffset` | Read 4 little-endian bytes from binary register `rBin`. |
| `0x0174` | `bgetf32 rOut,bConst,rOffset` | Read 4 little-endian bytes from binary constant `bConst`. |

### Operands And Semantics

`rOffset.int` is a zero-based byte offset. Only `rOut.float` changes; the
source, offset, and other destination state are unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the 4-byte field does not fit within the source.

### Example

<!-- rxas-example name="binary-bgetf32" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,0x0000803f
    load r0,0
    bgetf32 r0,r1,r0
    ret
```

### Related

`bsetf32`, `bgetf64`.

## `bgetf64`

Read an IEEE binary64 field into a VM float register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x015e` | `bgetf64 rOut,rBin,rOffset` | Read 8 little-endian bytes from binary register `rBin`. |
| `0x0170` | `bgetf64 rOut,bConst,rOffset` | Read 8 little-endian bytes from binary constant `bConst`. |

### Operands And Semantics

`rOffset.int` is a zero-based byte offset. Only `rOut.float` changes; sources
are unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the 8-byte field does not fit within the source.

### Example

<!-- rxas-example name="binary-bgetf64" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,0x000000000000f03f
    load r0,0
    bgetf64 r0,r1,r0
    ret
```

### Related

`bsetf64`, `bgetf32`.

## `bgeti16`

Read a signed 16-bit little-endian integer field.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x015b` | `bgeti16 rOut,rBin,rOffset` | Read signed 16-bit field from binary register `rBin`. |
| `0x016d` | `bgeti16 rOut,bConst,rOffset` | Read signed 16-bit field from binary constant `bConst`. |

### Operands And Semantics

`rOffset.int` is zero-based. The field is sign-extended into `rOut.int`; sources
and other destination state are unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the 2-byte field does not fit within the source.

### Example

<!-- rxas-example name="binary-bgeti16" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,0xfeff
    load r0,0
    bgeti16 r0,r1,r0
    ret
```

### Related

`bseti16`, `bgetu16`.

## `bgeti32`

Read a signed 32-bit little-endian integer field.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x015d` | `bgeti32 rOut,rBin,rOffset` | Read signed 32-bit field from binary register `rBin`. |
| `0x016f` | `bgeti32 rOut,bConst,rOffset` | Read signed 32-bit field from binary constant `bConst`. |

### Operands And Semantics

`rOffset.int` is zero-based. The field is sign-extended into `rOut.int`; sources
are unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the 4-byte field does not fit within the source.

### Example

<!-- rxas-example name="binary-bgeti32" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,0xfeffffff
    load r0,0
    bgeti32 r0,r1,r0
    ret
```

### Related

`bseti32`, `bgetu32`.

## `bgeti64`

Read a signed 64-bit little-endian integer field. This is the Release 1 binary
storage form for `.int`.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0171` | `bgeti64 rOut,rBin,rOffset` | Read signed 64-bit field from binary register `rBin`. |
| `0x0172` | `bgeti64 rOut,bConst,rOffset` | Read signed 64-bit field from binary constant `bConst`. |

### Operands And Semantics

`rOffset.int` is zero-based. Only `rOut.int` changes; sources remain unchanged.
The active VM integer type must represent the decoded value.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the 8-byte field does not fit within the source.

### Example

<!-- rxas-example name="binary-bgeti64" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,0xfeffffffffffffff
    load r0,0
    bgeti64 r0,r1,r0
    ret
```

### Related

`bseti64`.

## `bgeti8`

Read a signed 8-bit integer field and sign-extend it into an integer register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0159` | `bgeti8 rOut,rBin,rOffset` | Read signed byte from binary register `rBin`. |
| `0x016b` | `bgeti8 rOut,bConst,rOffset` | Read signed byte from binary constant `bConst`. |

### Operands And Semantics

`rOffset.int` is zero-based. The byte is sign-extended into `rOut.int`; sources
remain unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the byte offset lies outside the source.

### Example

<!-- rxas-example name="binary-bgeti8" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,0xfe
    load r0,0
    bgeti8 r0,r1,r0
    ret
```

### Related

`bseti8`, `bgetu8`.

## `bgets`

Read a zero-terminated UTF-8 field from binary memory into a string register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0177` | `bgets rString,rBin,rOffset` | Read a NUL-terminated UTF-8 field from binary register `rBin`. |
| `0x0178` | `bgets rString,bConst,rOffset` | Read a NUL-terminated UTF-8 field from binary constant `bConst`. |

### Operands And Semantics

`rOffset` is a byte offset. The source bytes before the first zero byte are
validated as UTF-8 and copied into `rString`. The NUL terminator is not part of
the destination string.

### Signals

Raises `OUT_OF_RANGE` if the offset is negative, the offset is beyond the
source, or no NUL terminator is found. Raises `UNICODE_ERROR` for invalid UTF-8
before the terminator.

### Example

<!-- rxas-example name="binary-bgets" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,0x686900
    load r2,0
    bgets r0,r1,r2
    ret
```

### Related

`bsets`, `bcmps`, `bintos`.

## `bgetu16`

Read an unsigned 16-bit little-endian integer field.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x015a` | `bgetu16 rOut,rBin,rOffset` | Read unsigned 16-bit field from binary register `rBin`. |
| `0x016c` | `bgetu16 rOut,bConst,rOffset` | Read unsigned 16-bit field from binary constant `bConst`. |

### Operands And Semantics

`rOffset.int` is zero-based. The zero-extended value replaces only `rOut.int`;
sources remain unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the 2-byte field does not fit within the source.

### Example

<!-- rxas-example name="binary-bgetu16" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,0xffff
    load r0,0
    bgetu16 r0,r1,r0
    ret
```

### Related

`bsetu16`, `bgeti16`.

## `bgetu32`

Read an unsigned 32-bit little-endian integer field.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x015c` | `bgetu32 rOut,rBin,rOffset` | Read unsigned 32-bit field from binary register `rBin`. |
| `0x016e` | `bgetu32 rOut,bConst,rOffset` | Read unsigned 32-bit field from binary constant `bConst`. |

### Operands And Semantics

`rOffset.int` is zero-based. The zero-extended value replaces only `rOut.int`;
sources remain unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the 4-byte field does not fit within the source.

### Example

<!-- rxas-example name="binary-bgetu32" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,0xffffffff
    load r0,0
    bgetu32 r0,r1,r0
    ret
```

### Related

`bsetu32`, `bgeti32`.

## `bgetu8`

Read an unsigned byte field.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0158` | `bgetu8 rOut,rBin,rOffset` | Read one unsigned byte from binary register `rBin`. |
| `0x016a` | `bgetu8 rOut,bConst,rOffset` | Read one unsigned byte from binary constant `bConst`. |

### Operands And Semantics

`rOffset.int` is zero-based. The byte replaces only `rOut.int`; sources remain
unchanged unless aliased with the destination's integer component. Both forms
require `0 <= rOffset.int < source logical byte length` and enforce a mandatory
untrappable bounds check. The offset and unsigned byte are captured before the destination write.
All other destination components, status and reference/native ownership are
preserved; explicit cleanup owns retirement.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if `rOffset.int` is negative or outside the source's logical byte length.

### Example

<!-- rxas-example name="binary-bgetu8" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,0xff
    load r0,0
    bgetu8 r0,r1,r0
    ret
```

### Related

`bsetu8`, `bgeti8`, `getbyte`.

## `bineq`

Compare two complete logical binary values for equality. Unlike `bcmpb`, this
compares both lengths and all bytes and does not interpret an integer offset.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x018b` | `bineq rResult,rLeft,rRight` | Set `rResult` to one when both complete binary values are equal. |
| `0x018c` | `bineq rResult,rLeft,bConst` | Compare a binary register with a binary constant. |

### Operands And Semantics

`rLeft` and `rRight` are binary registers. `bConst` is an inline binary literal
or named binary constant. `rResult` receives integer Boolean `0` or `1`; only
that payload changes and both inputs are unchanged.

### Signals

These comparisons do not resize, copy, or modify either input and do not raise
`OUT_OF_RANGE`.

### Example

<!-- rxas-example name="binary-bineq" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,0x0011
    bineq r0,r1,0x0011
    ret
```

### Related

`bcmpb`, `jumpb`, `bcopy`.

## `binne`

Compare two complete logical binary values for inequality.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x018d` | `binne rResult,rLeft,rRight` | Test register lengths and bytes. |
| `0x018e` | `binne rResult,rLeft,bConst` | Compare register with binary constant. |

### Operands And Semantics

`rResult` receives integer Boolean `1` when lengths or any bytes differ,
otherwise `0`. Only its integer payload changes; inputs are unchanged.

### Signals

This instruction does not signal or raise `OUT_OF_RANGE`.

### Example

<!-- rxas-example name="binary-binne" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,0x0011
    binne r0,r1,0x0022
    ret
```

### Related

`bineq`, `bcmpb`, `jumpb`.

## `bintos`

Convert the current binary bytes in a register to a string value.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0093` | `bintos rReg` | Validate `rReg` binary bytes as UTF-8 and copy them to the string slot. |
| `0x01ca` | `bintos rResult,rValue` | Validate `rValue` binary bytes as UTF-8 into `rResult.string` (whole-register kill). |

### Operands And Semantics

`bintos` is a whole-register conversion. It does not require or consume a NUL
terminator. In the two-register form, UTF-8 validation completes before
`rResult` is modified (`BEFORE_WRITES`, supporting `rResult == rValue`),
`rValue` is unchanged when distinct, and `rResult` is cleared of all non-string
payloads, attributes, and flags.

### Signals

Raises `UNICODE_ERROR` when the binary bytes are not valid UTF-8.

### Example

<!-- rxas-example name="binary-bintos" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,0x6869
    bintos r0
    ret
```

### Related

`stobin`, `bgets`.

## `blen`

Return the logical byte length of a binary register or binary constant.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x008c` | `blen rOut,rBin` | Store the logical byte length of binary register `rBin` in `rOut`. |
| `0x0167` | `blen rOut,bConst` | Store the logical byte length of binary constant `bConst` in `rOut`. |

### Operands And Semantics

Only `rOut.int` changes. The source binary remains unchanged.

### Signals

This instruction does not signal.

### Example

<!-- rxas-example name="binary-blen" test="run" -->
```rxas
.globals=0

main() .locals=1
    blen r0,0x001122
    ret
```

### Related

`bresize`, `bcopy`.

## `bmemmove`

Move bytes within one binary register. Overlapping source and destination
ranges are safe.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x017c` | `bmemmove rBin,rDstOffset,rLen` | Copy `rLen` bytes within `rBin`. |

### Operands And Semantics

The source byte offset is read from the integer slot of `rBin`. The destination
byte offset is read from `rDstOffset`. `rLen` is the byte count.

### Signals

Raises `OUT_OF_RANGE` when either range is negative or outside `rBin`.

### Example

<!-- rxas-example name="binary-bmemmove" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r0,0x00112233
    load r0,0
    load r1,1
    load r2,3
    bmemmove r0,r1,r2
    ret
```

### Related

`bmove`, `bcopy`.

## `bmove`

Copy bytes between two different binary registers using independent source and
destination offsets.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x017b` | `bmove rDst,rSrc,rLen` | Copy `rLen` bytes from `rSrc` to `rDst`. |

### Operands And Semantics

The destination byte offset is read from the integer slot of `rDst`. The source
byte offset is read from the integer slot of `rSrc`. `rLen` is the byte count.
`rDst` and `rSrc` must be different registers.

### Signals

Raises `OUT_OF_RANGE` when either range is negative or outside its binary
register. Raises `INVALID_ARGUMENTS` when `rDst` and `rSrc` are the same
register.

### Example

<!-- rxas-example name="binary-bmove" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r0,0x000000
    load r1,0x112233
    load r0,0
    load r1,1
    load r2,2
    bmove r0,r1,r2
    ret
```

### Related

`bmemmove`, `bcopy`.

## `bresize`

Resize a binary register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0155` | `bresize rBin,rLen` | Set the logical byte length of `rBin` to `rLen`. |

### Operands And Semantics

Existing bytes are preserved up to the new length. Growth is zero-filled.
`bresize` sets the logical length observed by `blen`; the VM may keep a larger
private physical allocation and grow that allocation in blocks so repeated
append/resize patterns do not reallocate on every logical growth.

### Signals

Raises `OUT_OF_RANGE` for a negative length. Allocation failure raises
`FAILURE`.

### Related

`bclear`, `bfill`, `blen`.

### Example

<!-- rxas-example name="binary-bresize" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r0,0x01
    load r1,4
    bresize r0,r1
    ret
```

## `bsetf32`

Write an IEEE binary32 field from a VM float register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0176` | `bsetf32 rBin,rOffset,rValue` | Write 4 little-endian bytes to `rBin` at `rOffset`. |

### Operands And Semantics

`rOffset.int` is zero-based and `rValue.float` supplies the value. Four bytes
change; source registers are unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the 4-byte field does not fit within `rBin`.

### Example

<!-- rxas-example name="binary-bsetf32" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r0,0x00000000
    load r1,0
    load r2,1.5
    bsetf32 r0,r1,r2
    ret
```

### Related

`bgetf32`, `bsetf64`.

## `bsetf64`

Write an IEEE binary64 field from a VM float register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0165` | `bsetf64 rBin,rOffset,rValue` | Write 8 little-endian bytes to `rBin` at `rOffset`. |

### Operands And Semantics

`rOffset.int` is zero-based and `rValue.float` supplies the value. Eight bytes
change; sources are unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the 8-byte field does not fit within `rBin`.

### Related

`bgetf64`, `bsetf32`.

### Example

<!-- rxas-example name="binary-bsetf64" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r0,0x0000000000000000
    load r1,0
    load r2,1.5
    bsetf64 r0,r1,r2
    ret
```

## `bseti16`

Write a signed 16-bit little-endian integer field.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0162` | `bseti16 rBin,rOffset,rValue` | Write signed 16-bit field to `rBin`. |

### Operands And Semantics

The zero-based offset and signed value come from integer payloads. Two bytes
change; source registers are unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the 2-byte field does not fit or `rValue.int` lies outside signed 16-bit
range (`-32768..32767`).

### Related

`bgeti16`, `bsetu16`.

### Example

<!-- rxas-example name="binary-bseti16" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r0,0x0000
    load r1,0
    load r2,-2
    bseti16 r0,r1,r2
    ret
```

## `bseti32`

Write a signed 32-bit little-endian integer field.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0164` | `bseti32 rBin,rOffset,rValue` | Write signed 32-bit field to `rBin`. |

### Operands And Semantics

The zero-based offset and signed value come from integer payloads. Four bytes
change; sources are unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the 4-byte field does not fit or `rValue.int` lies outside signed 32-bit
range.

### Related

`bgeti32`, `bsetu32`.

### Example

<!-- rxas-example name="binary-bseti32" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r0,0x00000000
    load r1,0
    load r2,-2
    bseti32 r0,r1,r2
    ret
```

## `bseti64`

Write a signed 64-bit little-endian integer field. This is the Release 1 binary
storage form for `.int`.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0175` | `bseti64 rBin,rOffset,rValue` | Write signed 64-bit field to `rBin`. |

### Operands And Semantics

The zero-based offset and signed value come from integer payloads. Eight bytes
change; sources are unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the 8-byte field does not fit within `rBin`.

### Example

<!-- rxas-example name="binary-bseti64" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r0,0x0000000000000000
    load r1,0
    load r2,-2
    bseti64 r0,r1,r2
    ret
```

### Related

`bgeti64`.

## `bseti8`

Write a signed 8-bit integer field.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0160` | `bseti8 rBin,rOffset,rValue` | Write one signed byte to `rBin`. |

### Operands And Semantics

The zero-based offset and signed value come from integer payloads. One byte
changes; sources are unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the byte offset lies outside `rBin` or `rValue.int` lies outside
`-128..127`.

### Related

`bgeti8`, `bsetu8`.

### Example

<!-- rxas-example name="binary-bseti8" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r0,0x00
    load r1,0
    load r2,-2
    bseti8 r0,r1,r2
    ret
```

## `bsets`

Write a string into binary memory as UTF-8 bytes followed by a zero terminator.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0179` | `bsets rBin,rOffset,rString` | Write a string register plus NUL to `rBin`. |
| `0x017a` | `bsets rBin,rOffset,sConst` | Write a string constant plus NUL to `rBin`. |

### Operands And Semantics

The write length is the string byte length plus one terminator byte. The target
binary register is not resized by `bsets`; the complete write must fit.

### Signals

Raises `OUT_OF_RANGE` if the offset is negative or the string plus terminator
does not fit in the destination.

### Example

<!-- rxas-example name="binary-bsets" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r0,0x000000
    load r1,0
    bsets r0,r1,"hi"
    ret
```

### Related

`bgets`, `bcmps`, `stobin`.

## `bsetu16`

Write an unsigned 16-bit little-endian integer field.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0161` | `bsetu16 rBin,rOffset,rValue` | Write unsigned 16-bit field to `rBin`. |

### Operands And Semantics

The zero-based offset and unsigned value come from integer payloads. Two bytes
change; sources are unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the 2-byte field does not fit or `rValue.int` lies outside `0..65535`.

### Related

`bgetu16`, `bseti16`.

### Example

<!-- rxas-example name="binary-bsetu16" test="run" -->
```rxas
.globals=0
main() .locals=3
    load r0,0x0000
    load r1,0
    load r2,65535
    bsetu16 r0,r1,r2
    ret
```

## `bsetu32`

Write an unsigned 32-bit little-endian integer field.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0163` | `bsetu32 rBin,rOffset,rValue` | Write unsigned 32-bit field to `rBin`. |

### Operands And Semantics

The zero-based offset and unsigned value come from integer payloads. Four bytes
change; sources are unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the 4-byte field does not fit or `rValue.int` lies outside
`0..4294967295`.

### Related

`bgetu32`, `bseti32`.

### Example

<!-- rxas-example name="binary-bsetu32" test="run" -->
```rxas
.globals=0
main() .locals=3
    load r0,0x00000000
    load r1,0
    load r2,4294967295
    bsetu32 r0,r1,r2
    ret
```

## `bsetu8`

Write an unsigned byte field.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x015f` | `bsetu8 rBin,rOffset,rValue` | Write one unsigned byte to `rBin`. |

### Operands And Semantics

The zero-based offset and byte value come from integer payloads. One byte
changes; sources are unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if the byte offset lies outside `rBin` or `rValue.int` lies outside `0..255`.

### Related

`bgetu8`, `setbyte`, `bfill`.

### Example

<!-- rxas-example name="binary-bsetu8" test="run" -->
```rxas
.globals=0
main() .locals=3
    load r0,0x00
    load r1,0
    load r2,255
    bsetu8 r0,r1,r2
    ret
```

## `bslice`

Copy an explicit byte range from one binary register into another register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0090` | `bslice rDst,rSrc,rStart,rLen` | Copy bytes `[rStart,rStart+rLen)`. |

### Operands And Semantics

`rStart` and `rLen` are integer registers. A negative start clamps to zero; a
start or length beyond the source clips to its logical byte length. The source
is unchanged. Strict fixed-size field extraction should use target-sized
`bcopy` or typed binary reads.

### Related

`bcopy`, `bmove`, `bmemmove`.

### Signals

Negative lengths raise `OUT_OF_RANGE`; copying truncates at end of source.
Allocation failure raises `FAILURE`.

### Example

<!-- rxas-example name="binary-bslice" test="run" -->
```rxas
.globals=0
main() .locals=4
    load r1,0x001122
    load r0,0x
    load r2,1
    load r3,2
    bslice r0,r1,r2,r3
    ret
```

## `bupdate`

Overlay the whole binary payload of one register into another binary register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0091` | `bupdate rDst,rOffset,rSrc` | Copy all bytes from `rSrc` into `rDst` at `rOffset`. |

### Operands And Semantics

`rOffset.int` is zero-based. The whole source payload overwrites the matching
destination range; logical lengths and source bytes are unchanged.

### Signals

Raises `OUT_OF_RANGE` when the offset is negative or the overlay would extend
past the logical length of `rDst`.

### Related

`bcopy`, `bmove`, `bmemmove`.

### Example

<!-- rxas-example name="binary-bupdate" test="run" -->
```rxas
.globals=0
main() .locals=3
    load r0,0x000000
    load r1,1
    load r2,0x1122
    bupdate r0,r1,r2
    ret
```

## `getbyte`

Read one byte from a binary register using the legacy tolerant byte-read
semantics.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x007b` | `getbyte rOut,rBin,rOffset` | Store byte value or `-1` if the offset is outside `rBin`. |

### Operands And Semantics

`getbyte` has no binary-constant form. `bgetu8` provides strict register and
constant byte reads that panic on an out-of-range offset.

### Related

`setbyte`, `bgetu8`.

### Signals

This tolerant form does not signal for an invalid offset; it stores `-1`.

### Example

<!-- rxas-example name="binary-getbyte" test="run" -->
```rxas
.globals=0
main() .locals=3
    load r1,0x11
    load r2,0
    getbyte r0,r1,r2
    ret
```

## `pgetf`

Read a host-native `rxfloat` element by zero-based item index from a binary
register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x019a` | `pgetf rOut,rBin,rIndex` | Read `rOut.float = ((rxfloat *)rBin)[rIndex.int]`. |

### Operands And Semantics

`rIndex.int` is a zero-based element index, addressing bytes
`rIndex.int * sizeof(rxfloat)` through `(rIndex.int + 1) * sizeof(rxfloat) - 1`
in `rBin` using the running host's native `rxfloat` representation. Only
`rOut.float` changes; `rBin`, `rIndex`, and other destination components remain
unchanged. Use `bgetf64` instead for portable little-endian wire/container data.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if `rIndex.int` is negative or the element extends past `rBin`'s logical byte
length.

### Example

<!-- rxas-example name="binary-pgetf" test="run" -->
```rxas
.globals=0

main() .locals=4
    load r0,0x
    load r1,16
    bresize r0,r1
    load r2,1
    load r3,3.5
    psetf r0,r2,r3
    pgetf r1,r0,r2
    ret
```

### Related

`psetf`, `pgeti`, `pseti`, `bgetf64`.

## `pgeti`

Read a host-native `rxinteger` element by zero-based item index from a binary
register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0198` | `pgeti rOut,rBin,rIndex` | Read `rOut.int = ((rxinteger *)rBin)[rIndex.int]`. |

### Operands And Semantics

`rIndex.int` is a zero-based element index, addressing bytes
`rIndex.int * sizeof(rxinteger)` through
`(rIndex.int + 1) * sizeof(rxinteger) - 1` in `rBin` using the running host's
native 64-bit `rxinteger` representation. Only `rOut.int` changes; `rBin`,
`rIndex`, and other destination components remain unchanged. Use `bgeti64`
instead for portable little-endian wire/container data.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if `rIndex.int` is negative or the element extends past `rBin`'s logical byte
length.

### Example

<!-- rxas-example name="binary-pgeti" test="run" -->
```rxas
.globals=0

main() .locals=4
    load r0,0x
    load r1,16
    bresize r0,r1
    load r2,1
    load r3,99
    pseti r0,r2,r3
    pgeti r1,r0,r2
    ret
```

### Related

`pseti`, `pgetf`, `psetf`, `bgeti64`.

## `psetf`

Write a host-native `rxfloat` element by zero-based item index into a binary
register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x019b` | `psetf rBin,rIndex,rValue` | Write `((rxfloat *)rBin)[rIndex.int] = rValue.float`. |

### Operands And Semantics

`rIndex.int` is a zero-based element index and `rValue.float` supplies the float
value. `psetf` overwrites `sizeof(rxfloat)` bytes at
`rIndex.int * sizeof(rxfloat)` using host-native `rxfloat` layout without
resizing `rBin`. Source registers are unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if `rIndex.int` is negative or the element extends past `rBin`'s logical byte
length.

### Example

<!-- rxas-example name="binary-psetf" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r0,0x0000000000000000
    load r1,0
    load r2,2.25
    psetf r0,r1,r2
    ret
```

### Related

`pgetf`, `pseti`, `pgeti`, `bsetf64`.

## `pseti`

Write a host-native `rxinteger` element by zero-based item index into a binary
register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0199` | `pseti rBin,rIndex,rValue` | Write `((rxinteger *)rBin)[rIndex.int] = rValue.int`. |

### Operands And Semantics

`rIndex.int` is a zero-based element index and `rValue.int` supplies the 64-bit
integer value. `pseti` overwrites `sizeof(rxinteger)` bytes at
`rIndex.int * sizeof(rxinteger)` using host-native `rxinteger` layout without
resizing `rBin`. Source registers are unchanged.

### Signals

Triggers a mandatory untrappable `OUT_OF_RANGE` bounds panic (`RXSC_TERMINAL`)
if `rIndex.int` is negative or the element extends past `rBin`'s logical byte
length.

### Example

<!-- rxas-example name="binary-pseti" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r0,0x0000000000000000
    load r1,0
    load r2,-42
    pseti r0,r1,r2
    ret
```

### Related

`pgeti`, `psetf`, `pgetf`, `bseti64`.

## `setbyte`

Write one byte to a binary register.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x008d` | `setbyte rBin,rOffset,rByte` | Store byte `rByte` at byte offset `rOffset`. |

### Operands And Semantics

Both register operands supply integer payloads. One destination byte changes;
logical length and source registers are unchanged.

### Signals

Raises `OUT_OF_RANGE` if the offset is outside the destination or the byte
value is outside `0..255`.

### Related

`getbyte`, `bsetu8`.

### Example

<!-- rxas-example name="binary-setbyte" test="run" -->
```rxas
.globals=0
main() .locals=3
    load r0,0x00
    load r1,0
    load r2,255
    setbyte r0,r1,r2
    ret
```

## `stobin`

Convert the current string bytes in a register to a binary value.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0092` | `stobin rReg` | Copy the register string bytes into its binary slot. |
| `0x01c9` | `stobin rResult,rValue` | Copy `rValue` string bytes directly into `rResult.binary` (whole-register kill). |

### Operands And Semantics

`stobin` is a whole-register conversion. It copies the logical string bytes
exactly and does not append a NUL terminator. In the two-register form, `rValue`
is unchanged when distinct (`rResult == rValue` is also supported) and `rResult`
is cleared of all non-binary payloads, attributes, and flags.

### Related

`bintos`, `bsets`.

### Signals

Allocation failure raises `FAILURE`; the string is assumed already valid UTF-8.

### Example

<!-- rxas-example name="binary-stobin" test="run" -->
```rxas
.globals=0
main() .locals=1
    load r0,"hi"
    stobin r0
    ret
```
