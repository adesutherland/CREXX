# Strings And Characters

String instructions operate on length-delimited string payloads. RXAS registers
are not statically typed: each instruction reads or writes the string or integer
payload described below without copying unrelated payloads or public flags.

In UTF builds, character positions and lengths are zero-based Unicode code-point
counts unless an instruction explicitly says one-based or byte-oriented.
Instructions that validate text raise `UNICODE_ERROR`; strict byte comparisons
and the legacy byte-oriented trim/truncate operations do not validate UTF-8.

## `append`

Append one register's complete string payload to another in place.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0067` | `append rDst,rSrc` | Set `rDst` to `rDst || rSrc`. |

### Operands And Semantics

Both operands are string registers. `rDst` is resized and its VM-private UTF
lookup cache is reset. `rSrc` is unchanged, and self-append is supported.

### Signals

No catchable VM signal is defined; allocation failure is fatal.

### Example

<!-- rxas-example name="string-append" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r0,"Hello"
    load r1,"!"
    append r0,r1
    ret
```

### Related

`concat`, `sappend`.

## `appendchar`

Append one Unicode code point, supplied as an integer payload, to a string.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0064` | `appendchar rString,rCodepoint` | Append `rCodepoint` to `rString`. |

### Operands And Semantics

`rCodepoint` is an integer register. UTF builds encode it as UTF-8. The
destination lookup cache is reset; the source register is unchanged.

### Signals

No signal is raised. A non-scalar integer is not rejected, but clears the
destination's known-valid UTF state.

### Example

<!-- rxas-example name="string-appendchar" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r0,"A"
    load r1,66
    appendchar r0,r1
    ret
```

### Related

`concchar`, `padstr`.

## `concat`

Concatenate two strings without inserting a blank.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x005e` | `concat rDst,rLeft,rRight` | Concatenate two register strings. |
| `0x005f` | `concat rDst,rLeft,"text"` | Use a string constant on the right. |
| `0x0060` | `concat rDst,"text",rRight` | Use a string constant on the left. |

### Operands And Semantics

The destination string is replaced and its private lookup cache resets. Register
sources are unchanged and may alias the destination.

### Signals

No catchable VM signal is defined.

### Example

<!-- rxas-example name="string-concat" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"Hello"
    load r2,"World"
    concat r0,r1,r2
    ret
```

### Related

`append`, `sconcat`.

## `concchar`

Append the code point at a zero-based character index in a source string.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0065` | `concchar rDst,rString,rIndex` | Append `rString[rIndex]` to `rDst`. |

### Operands And Semantics

`rIndex` is an integer register and is restored after temporary internal use.
Locating the code point may update the source's private lookup cache; this is
not observable RXAS state. `rDst` is appended to, not cleared.

### Signals

Invalid UTF-8 raises `UNICODE_ERROR`. There is no explicit index-range signal;
the index must name an existing character.

### Example

<!-- rxas-example name="string-concchar" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r0,""
    load r1,"abc"
    load r2,1
    concchar r0,r1,r2
    ret
```

### Related

`appendchar`, `strchar`.

## `dropchar`

Append source characters that do not occur in a removal-list string.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0074` | `dropchar rDestination,rSource,rRemovalList` | Filter by Unicode code point. |

### Operands And Semantics

Each source character is compared with every removal-list character and is
appended to the destination only when absent. The destination is not cleared,
so pre-existing text is retained.
During scanning the VM overwrites `rSource.int` and `rRemovalList.int` with the
last examined code points, while leaving their strings unchanged.

### Signals

Raises `UNICODE_ERROR` if either source string is invalid UTF-8. String-growth
allocation failure is fatal.

### Example

<!-- rxas-example name="string-dropchar" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r0,""
    load r1,"banana"
    load r2,"an"
    dropchar r0,r1,r2
    ret
```

### Related

`transchar`, `strlower`, `strupper`.

## `fndblnk`

Find a Unicode whitespace character in a string.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0079` | `fndblnk rIndex,rString,rStart` | Find the next blank at or after the requested position. |

### Operands And Semantics

`rString` supplies a string and `rStart` an integer character index. A
nonnegative start searches forward. A negative start requests a reverse search
from the absolute index, clamped to the last character. `rIndex` receives the
zero-based character index. A failed forward search returns `-length`; a failed
reverse search returns a negative value. In UTF builds, a non-ASCII scan may
update the source register's VM-private UTF lookup cache while examining
characters. This is not observable RXAS state; the logical string and start
register are unchanged.

### Signals

Invalid UTF-8 in `rString` raises `UNICODE_ERROR`. Out-of-range start positions
are handled by the search rules rather than raising `OUT_OF_RANGE`.

### Example

<!-- rxas-example name="string-fndblnk" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"one two"
    load r2,0
    fndblnk r0,r1,r2
    ret
```

### Related

`fndnblnk`, `strchar`, `substring`.

## `fndnblnk`

Find a non-whitespace Unicode character in a string.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x007a` | `fndnblnk rIndex,rString,rStart` | Find the next nonblank at or after the requested position. |

### Operands And Semantics

`rString` supplies a string and `rStart` an integer character index. A
nonnegative start searches forward. A negative start searches backward from the
absolute index, clamped to the last character. `rIndex` receives the zero-based
character index. A failed forward search returns `-length`; a failed reverse
search returns `-1`. In UTF builds, a non-ASCII scan may update the source
register's VM-private UTF lookup cache while examining characters; this is not
observable RXAS state. The logical string and start register are unchanged.

### Signals

Invalid UTF-8 in `rString` raises `UNICODE_ERROR`. Out-of-range start positions
are handled by the search rules rather than raising `OUT_OF_RANGE`.

### Example

<!-- rxas-example name="string-fndnblnk" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"  word"
    load r2,0
    fndnblnk r0,r1,r2
    ret
```

### Related

`fndblnk`, `strchar`, `substring`.

## `hexchar`

Format a selected source character as uppercase hexadecimal.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x006f` | `hexchar rDst,rString,rIndex` | Format the zero-based character at `rIndex`. |

### Operands And Semantics

By default `rDst` receives the low byte of the code point as two hex digits. If
its incoming string contains `UTFV1`, it receives four UTF-8 bytes padded to
eight digits; `UTFV2` requests only the actual UTF-8 bytes. The destination
lookup cache resets; locating the character may update the source's private
cache without changing its value.

### Signals

Invalid UTF-8 raises `UNICODE_ERROR`. There is no explicit range signal;
`rIndex` must name an existing character.

### Example

<!-- rxas-example name="string-hexchar" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r0,""
    load r1,"A"
    load r2,0
    hexchar r0,r1,r2
    ret
```

### Related

`strchar`.

## `padstr`

Append one integer code point repeatedly to an existing string.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0077` | `padstr rDst,rCodepoint,rCount` | Append the code point `rCount` times. |

### Operands And Semantics

`rCodepoint` and `rCount` are integer registers. The destination is not cleared
first. A zero or negative count appends nothing; otherwise its private lookup
cache is reset.

### Signals

No signal is raised. Invalid Unicode scalar integers are not rejected.

### Example

<!-- rxas-example name="string-padstr" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r0,""
    load r1,42
    load r2,3
    padstr r0,r1,r2
    ret
```

### Related

`appendchar`, `trunc`.

## `parseplan`

Execute a compact compiler-prepared `PARSE` descriptor in `RXOP_CAP_CORE`
without decoding a textual plan at runtime.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0104` | `parseplan rResults,rSource,"descriptor"` | Populate result vector `rResults` from `rSource` using `"descriptor"`. |

### Operands And Semantics

`rResults` receives one one-based attribute per stored target; dropped fields do
not consume an attribute. The string constant is the versioned compact
descriptor emitted by `rxc`, not `PARSE` source text. Version 1 stores frozen
item kinds and flags, literal byte and character lengths, numeric movements,
item count, and result count in a portable little-endian payload.

Version 2 also supports dynamic delimiter and position items. Each such item
contains a compact index that selects either an earlier completed result or a
temporary external-value slot after the public result slots. Compiler-generated
code populates external slots before `parseplan`; the instruction reads them,
executes the plan, and shrinks `rResults` to its declared public result count.
Dynamic numeric values must convert to a nonnegative native integer.

The VM validates the header and each item boundary before using it. It reuses
the result vector's attribute storage across executions where possible. Normal
compiler lowering evaluates and copies the source first and then reads result
attributes with `attrgets` / `attrlink` into source targets in order.

### Signals

Raises `INVALID_ARGUMENTS` for a malformed, truncated, unsupported-version, or
internally inconsistent descriptor. A dynamic numeric value that is not a
nonnegative native integer raises `CONVERSION_ERROR`. Allocation failure is
fatal.

### Example

`parseplan` is intended for compiler output; the string literal below is an
assembly-only placeholder for the encoded descriptor payload:

<!-- rxas-example name="string-parseplan" test="assemble" -->
```rxas
.globals=0

main() .locals=2
    load r1,"alpha beta"
    parseplan r0,r1,"rxpp"
    ret
```

### Related

`substring`, `strpos`, `fndblnk`, `fndnblnk`, `attrgets`.

## `poschar`

Find the first occurrence of an integer code point in a string.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0070` | `poschar rIndex,rString,rCodepoint` | Return a zero-based index or `-1`. |

### Operands And Semantics

The result overwrites `rIndex`'s integer payload. The search starts at the
beginning. The logical string and code-point register remain unchanged; any
UTF lookup caching is private to the VM.

### Signals

Invalid UTF-8 raises `UNICODE_ERROR`; not found returns `-1`.

### Example

<!-- rxas-example name="string-poschar" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"abc"
    load r2,98
    poschar r0,r1,r2
    ret
```

### Related

`strpos`, `strchar`.

## `sappend`

Append one ASCII blank and then another register's string payload.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0066` | `sappend rDst,rSrc` | Set `rDst` to `rDst || " " || rSrc`. |

### Operands And Semantics

The blank is inserted even if either string is empty. `rDst` is resized and its
private lookup cache resets. `rSrc` is unchanged; self-append is supported.

### Signals

No catchable VM signal is defined; allocation failure is fatal.

### Example

<!-- rxas-example name="string-sappend" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r0,"Hello"
    load r1,"World"
    sappend r0,r1
    ret
```

### Related

`append`, `sconcat`.

## `sconcat`

Concatenate two strings with exactly one ASCII blank between them.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0061` | `sconcat rDst,rLeft,rRight` | Join two register strings. |
| `0x0062` | `sconcat rDst,rLeft,"text"` | Use a string constant on the right. |
| `0x0063` | `sconcat rDst,"text",rRight` | Use a string constant on the left. |

### Operands And Semantics

The destination is replaced and its private lookup cache resets. The intervening
blank is unconditional. Register sources are unchanged and may alias `rDst`.

### Signals

No catchable VM signal is defined; allocation failure is fatal.

### Example

<!-- rxas-example name="string-sconcat" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"Hello"
    load r2,"World"
    sconcat r0,r1,r2
    ret
```

### Related

`concat`, `sappend`.

## `scopy`

Copy only a register's string payload.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0008` | `scopy rDst,rSrc` | Copy the logical string to `rDst`. |

### Operands And Semantics

The destination receives the bytes, character count, and VM-private UTF
validity state; its private lookup cache resets. Integer, float, decimal, binary,
attributes, and public flags are not copied. The source is unchanged.

### Signals

This instruction does not raise a signal.

### Example

<!-- rxas-example name="string-scopy" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,"copy"
    scopy r0,r1
    ret
```

### Related

`copy`, `concat`.

## `seq`

Test two strings for exact equality.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x004c` | `seq rResult,rLeft,rRight` | Compare two register strings. |
| `0x004d` | `seq rResult,rLeft,"text"` | Compare a register with a string constant. |

### Operands And Semantics

This is a length-aware byte comparison with no numeric coercion or
trailing-blank padding. `rResult` receives integer `1` for equality or `0`
otherwise. Sources are unchanged.

### Signals

The comparison does not validate UTF-8 and does not raise a signal.

### Example

<!-- rxas-example name="string-seq" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"same"
    load r2,"same"
    seq r0,r1,r2
    ret
```

### Related

`sne`, `rseq`.

## `sgt`

Test exact lexicographic greater-than ordering.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0052` | `sgt rResult,rLeft,rRight` | Compare two register strings. |
| `0x0053` | `sgt rResult,rLeft,"text"` | Constant on the right. |
| `0x0054` | `sgt rResult,"text",rRight` | Constant on the left. |

### Operands And Semantics

Strings are compared as length-aware byte sequences with no numeric coercion
or blank padding. `rResult` receives integer `1` or `0`; sources are unchanged.

### Signals

The comparison does not validate UTF-8 and does not signal.

### Example

<!-- rxas-example name="string-sgt" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"b"
    load r2,"a"
    sgt r0,r1,r2
    ret
```

### Related

`sgte`, `slt`.

## `sgte`

Test exact lexicographic greater-than-or-equal ordering.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0055` | `sgte rResult,rLeft,rRight` | Compare two register strings. |
| `0x0056` | `sgte rResult,rLeft,"text"` | Constant on the right. |
| `0x0057` | `sgte rResult,"text",rRight` | Constant on the left. |

### Operands And Semantics

Comparison is strict and byte-oriented, without numeric conversion or blank
padding. `rResult` receives integer `1` or `0`. Sources are unchanged.

### Signals

The comparison does not validate UTF-8 and does not signal.

### Example

<!-- rxas-example name="string-sgte" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"b"
    load r2,"b"
    sgte r0,r1,r2
    ret
```

### Related

`sgt`, `slte`.

## `slt`

Test exact lexicographic less-than ordering.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0058` | `slt rResult,rLeft,rRight` | Compare two register strings. |
| `0x0059` | `slt rResult,rLeft,"text"` | Constant on the right. |
| `0x005a` | `slt rResult,"text",rRight` | Constant on the left. |

### Operands And Semantics

Comparison is a strict length-aware byte ordering. `rResult` receives integer
`1` or `0`; sources remain unchanged.

### Signals

The comparison does not validate UTF-8 and does not signal.

### Example

<!-- rxas-example name="string-slt" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"a"
    load r2,"b"
    slt r0,r1,r2
    ret
```

### Related

`slte`, `sgt`.

## `slte`

Test exact lexicographic less-than-or-equal ordering.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x005b` | `slte rResult,rLeft,rRight` | Compare two register strings. |
| `0x005c` | `slte rResult,rLeft,"text"` | Constant on the right. |
| `0x005d` | `slte rResult,"text",rRight` | Constant on the left. |

### Operands And Semantics

Comparison is strict and byte-oriented. `rResult` receives integer `1` or `0`;
source strings are unchanged.

### Signals

The comparison does not validate UTF-8 and does not signal.

### Example

<!-- rxas-example name="string-slte" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"a"
    load r2,"a"
    slte r0,r1,r2
    ret
```

### Related

`slt`, `sgte`.

## `sne`

Test two strings for exact inequality.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0050` | `sne rResult,rLeft,rRight` | Compare two register strings. |
| `0x0051` | `sne rResult,rLeft,"text"` | Compare a register with a constant. |

### Operands And Semantics

This is the inverse of strict `seq`, including length. `rResult` receives
integer `1` when the byte strings differ and `0` otherwise. Sources are unchanged.

### Signals

The comparison does not validate UTF-8 and does not signal.

### Example

<!-- rxas-example name="string-sne" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"a"
    load r2,"b"
    sne r0,r1,r2
    ret
```

### Related

`seq`.

## `stob`

Convert a string payload to the VM's narrow Boolean convention.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00af` | `stob rValue` | Write an integer Boolean in the same register. |
| `0x01c7` | `stob rResult,rValue` | Convert `rValue.string` to Boolean `rResult.int` (whole-register kill). |

### Operands And Semantics

The integer result becomes `1` only when the source string is exactly the single
byte `1`; every other string becomes `0`. The one-register form leaves
`rValue.string` intact. The two-register form reads `rValue.string` (supporting
`rResult == rValue`), leaves `rValue` unchanged when distinct, and clears all
non-integer payloads, attributes, and flags on `rResult`.

### Signals

This instruction does not raise a conversion signal.

### Example

<!-- rxas-example name="string-stob" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,"1"
    stob r0
    ret
```

### Related

`stoi`, `itob`, `btos`.

## `stof`

Parse a register's complete string payload as a binary64 value.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00b0` | `stof rValue` | Write the float payload in the same register. |
| `0x01c8` | `stof rResult,rValue` | Parse `rValue.string` directly into `rResult.float` (whole-register kill). |

### Operands And Semantics

The whole logical string must match the VM numeric parser's float grammar. The
one-register form leaves `rValue.string` intact. The two-register form validates
and parses `rValue.string` before mutating `rResult` (`BEFORE_WRITES`,
supporting `rResult == rValue`), leaves `rValue` unchanged when distinct, and
clears all non-float payloads, attributes, and flags on `rResult`.

### Signals

Invalid or out-of-range numeric text raises `CONVERSION_ERROR`.

### Example

<!-- rxas-example name="string-stof" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,"12.5"
    stof r0
    ret
```

### Related

`ftos`, `stoi`, `stod`.

## `stoi`

Parse a register's complete string payload as a VM integer, either in place or
directly into a separate destination.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x00b1` | `stoi rValue` | Write the integer payload in the same register. |
| `0x00c5` | `stoi rResult,rValue` | Parse `rValue.string` directly into `rResult.int` (whole-register kill). |

### Operands And Semantics

The parser requires a complete valid integer representation within the VM
integer range. The one-register form leaves `rValue.string` intact. In the
two-register form, `rValue.string` is parsed and validated before `rResult` is
modified (`BEFORE_WRITES`, supporting `rResult == rValue`), `rValue` is
unchanged when distinct, and `rResult` receives a whole-register kill (clearing
all non-integer payloads, attributes, and flags).

### Signals

Invalid or out-of-range text raises `CONVERSION_ERROR`.

### Example

<!-- rxas-example name="string-stoi" test="run" -->
```rxas
.globals=0

main() .locals=1
    load r0,"42"
    stoi r0
    ret
```

### Related

`itos`, `stof`, `stob`.

## `strchar`

Read a Unicode code point from a string into an integer payload.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x006e` | `strchar rCodepoint,rString,rIndex` | Read zero-based character `rIndex`. |

### Operands And Semantics

UTF builds return the Unicode scalar value at the explicit zero-based character
index; non-UTF builds return the byte value. The source is unchanged.

### Signals

Invalid UTF-8 raises `UNICODE_ERROR`. An index outside the source raises
`OUT_OF_RANGE`.

### Example

<!-- rxas-example name="string-strchar" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"A"
    load r2,0
    strchar r0,r1,r2
    ret
```

### Related

`hexchar`, `concchar`, `substring`.

## `strlen`

Return a string's logical character length.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x006d` | `strlen rLength,rString` | Write the character count to `rLength`. |

### Operands And Semantics

UTF builds count Unicode code points; non-UTF builds count bytes. The source
string is unchanged. Only the destination integer payload is
written.

### Signals

Invalid UTF-8 raises `UNICODE_ERROR`.

### Example

<!-- rxas-example name="string-strlen" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,"abc"
    strlen r0,r1
    ret
```

### Related

`substring`, `trunc`.

## `strlower`

Copy a string and convert it to lowercase.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0071` | `strlower rDst,rSrc` | Lowercase `rSrc` into `rDst`. |

### Operands And Semantics

The destination is replaced and its private lookup cache resets. UTF builds use the
project Unicode case mapping. The source is unchanged; destination aliasing is
supported.

### Signals

Invalid UTF-8 raises `UNICODE_ERROR`. Length-changing Unicode mappings are a
documentation-only implementation ambiguity: the opcode does not explicitly
recompute logical length metadata after conversion.

### Example

<!-- rxas-example name="string-strlower" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,"Mixed"
    strlower r0,r1
    ret
```

### Related

`strupper`.

## `strpos`

Find a substring using one-based Rexx positions.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0078` | `strpos rStartResult,rNeedle,rHaystack` | Search from and return a one-based position. |

### Operands And Semantics

On entry `rStartResult` contains the one-based start; on return it is overwritten
with the one-based match position or `0`. UTF positions count code points. The
haystack value is unchanged. Both source buffers may be NUL-terminated
internally without changing logical text.

### Signals

Invalid UTF-8 raises `UNICODE_ERROR`. A nonpositive start or a start beyond the
haystack returns `0`.

### Example

<!-- rxas-example name="string-strpos" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r0,1
    load r1,"World"
    load r2,"Hello World"
    strpos r0,r1,r2
    ret
```

### Related

`poschar`, `seq`.

## `strupper`

Copy a string and convert it to uppercase.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0072` | `strupper rDst,rSrc` | Uppercase `rSrc` into `rDst`. |

### Operands And Semantics

The destination is replaced and its private lookup cache resets. UTF builds use the
project Unicode case mapping. The source remains unchanged and may alias the
destination.

### Signals

Invalid UTF-8 raises `UNICODE_ERROR`. The current implementation does not
explicitly refresh length metadata after a length-changing Unicode mapping.

### Example

<!-- rxas-example name="string-strupper" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r1,"Mixed"
    strupper r0,r1
    ret
```

### Related

`strlower`.

## `substcut`

Truncate a string in place to a number of leading Unicode characters.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0076` | `substcut rString,rLength` | Keep at most `rLength` leading characters. |

### Operands And Semantics

`rLength` is an integer register. Byte and character lengths are updated and
the private lookup cache resets. A length beyond the string leaves it
unchanged. A negative integer converts to a large unsigned size and therefore
also leaves the string unchanged.

### Signals

Invalid UTF-8 raises `UNICODE_ERROR`; out-of-range lengths do not signal.

### Example

<!-- rxas-example name="string-substcut" test="run" -->
```rxas
.globals=0

main() .locals=2
    load r0,"abcdef"
    load r1,3
    substcut r0,r1
    ret
```

### Related

`trunc`, `substring`.

## `substring`

Copy a character range using an explicit zero-based start and length.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0075` | `substring rDst,rSrc,rStart,rLength` | Copy characters `[rStart,rStart+rLength)`. |

### Operands And Semantics

`rStart` and `rLength` are integer registers. A negative start clamps to zero;
a nonpositive length yields an empty destination; and a start or length beyond
the source clips to its character count. The source is unchanged and
destination/source aliasing is supported.

### Signals

Invalid UTF-8 raises `UNICODE_ERROR`; clipping does not signal.

### Example

<!-- rxas-example name="string-substring" test="run" -->
```rxas
.globals=0

main() .locals=4
    load r1,"abcdef"
    load r2,1
    load r3,2
    substring r0,r1,r2,r3
    ret
```

### Related

`strchar`, `substcut`, `trunc`.

## `transchar`

Translate one integer code point through two parallel character lists.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0073` | `transchar rCodepoint,rReplacementList,rSearchList` | Replace a matched code point. |

### Operands And Semantics

`rCodepoint` supplies and receives an integer. The VM scans `rSearchList`; a
match at character index `i` selects character `i` from `rReplacementList`. No
match preserves the input. VM-private UTF lookup caches may change during
scanning without becoming observable value state.

### Signals

Invalid UTF-8 in either list raises `UNICODE_ERROR`. The replacement list must
cover every matching search-list position; the VM has no separate bounds
signal for a shorter replacement list.

### Example

<!-- rxas-example name="string-transchar" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r0,97
    load r1,"A"
    load r2,"a"
    transchar r0,r1,r2
    ret
```

### Related

`poschar`, `strchar`.

## `triml`

Remove repeated leading bytes from a string.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0068` | `triml rString,rIgnored` | Deprecated in-place ASCII-space trim; operand 2 is ignored. |
| `0x006a` | `triml rDst,rSrc,rTrim` | Copy, then trim the first byte of `rTrim`. |

### Operands And Semantics

The two-register form removes leading ASCII spaces. The three-register form is
byte-oriented and removes only repetitions of `rTrim`'s first byte; an empty
trim string removes nothing. The result is NUL-terminated. Character-count
metadata is not consistently recomputed by these legacy forms.

### Signals

No signal is raised and UTF-8 is not validated.

### Example

<!-- rxas-example name="string-triml" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"   text"
    load r2," "
    triml r0,r1,r2
    ret
```

### Related

`trimr`, `trunc`.

## `trimr`

Remove repeated trailing bytes from a string.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x0069` | `trimr rString,rIgnored` | Deprecated in-place ASCII-space trim; operand 2 is ignored. |
| `0x006b` | `trimr rDst,rSrc,rTrim` | Copy, then trim the first byte of `rTrim`. |

### Operands And Semantics

The two-register form removes trailing ASCII spaces. The three-register form
removes only repetitions of the first byte in `rTrim`; an empty trim string
removes nothing. The source remains unchanged in the three-register form.
Character-count metadata is not consistently refreshed.

### Signals

No signal is raised and UTF-8 is not validated.

### Example

<!-- rxas-example name="string-trimr" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"text!!!"
    load r2,"!"
    trimr r0,r1,r2
    ret
```

### Related

`triml`, `trunc`.

## `trunc`

Copy a string and cap its logical byte length.

### Forms

| Opcode | Form | Effect |
| --- | --- | --- |
| `0x006c` | `trunc rDst,rSrc,rLength` | Keep at most `rLength` bytes. |

### Operands And Semantics

Despite the historical description saying characters, the implementation
compares `rLength` with the byte length. Negative lengths become zero. It can
therefore split a UTF-8 sequence and does not recompute character metadata.
Use `substcut` for character truncation.

### Signals

This instruction does not validate UTF-8 and raises no range signal.

### Example

<!-- rxas-example name="string-trunc" test="run" -->
```rxas
.globals=0

main() .locals=3
    load r1,"abcdef"
    load r2,3
    trunc r0,r1,r2
    ret
```

### Related

`substcut`, `substring`.
