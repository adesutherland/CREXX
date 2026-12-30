# Operators

## Expression Operators

Level B incorporates the Classic Rexx operators, which function similarly to their counterparts in 
other programming languages. However, as a language with a strong typing system, cRexx Level B 
introduces rules for type promotion that differ significantly from Classic Rexx's string-based model.

> **Note: Influence of `OPTIONS` and `NUMERIC`**
>
> The precise behaviour of operators is governed by two key instructions:
>
>   * **`OPTIONS`**: A file-wide instruction that sets **parser** rules. It determines operator precedence, 
>     associativity, and which symbols (e.g., `%`, `//`) are used for certain operations.
>   * **`NUMERIC`**: A procedure-scoped instruction that controls the **semantic** behaviour of arithmetic, 
>     such as precision, rounding, and the `FUZZ` setting for comparisons.

## Arithmetic operators

| Operator   | Description                                             |
|:-----------|:--------------------------------------------------------|
| `+`        | Add                                                     |
| `-`        | Subtract                                                |
| `*`        | Multiply                                                |
| `/`        | Divide (normal or integer, see note)                    |
| `%`        | Integer Division or Remainder (see note)                |
| `//`       | Remainder (see note)                                    |
| `**`       | Raise a number to a whole-number power (exponentiation) |
| Prefix `-` | Negate the next term                                    |
| Prefix `+` | Take the next term as-is                                |

Table: Arithmetic Operators {#tbl:id}

### Influence of `OPTIONS` on Arithmetic

The `OPTIONS {NUMERIC_CLASSIC|NUMERIC_COMMON}` setting determines which symbols are used for certain operations for the entire source file.

* Under **`OPTIONS NUMERIC_CLASSIC`**:
    * **`%`** performs **integer division**.
    * **`//`** performs the **remainder** operation.
* Under **`OPTIONS NUMERIC_COMMON`**:
    * **`%`** performs the **remainder** operation.
    * **`/`** performs **integer division** if both operands are integers; otherwise, it performs normal division.
    * **`//`** is not strictly a valid operator, however, to support legacy code, it is treated as an alias for `%`.

## Comparison operators

### Strict Operators renamed to String Comparison Operators

cRexx Level B refers to what other Rexx dialects call strict comparison (e.g., ==, >>) as string comparison.

This terminology is used intentionally to make the operator's semantics explicit within a typed language. 
The core principle of a string comparison is that it unconditionally promotes both of its operands to the 
`.string` data type before performing a direct, character-for-character comparison. This ensures that the operation
is always a test of exact textual identity, with no possibility of numeric interpretation or padding, 
which clarifies its behaviour and purpose.

### Comparison Operator Categories

cRexx provides comparison operators that fall into two main categories:
**loose** and **string**.

* **Loose** operators (like `=`) perform padding to make strings of unequal length comparable and can be numeric-aware.
* **String** operators (like `==`) require strings to be identical in length and always operate on the string representation of terms.

The complete set of equality operators is summarised below:

| Operator  | Type       | Padding?   | Description                                        |
|:----------|:-----------|:-----------|:---------------------------------------------------|
| `=`       | Loose      | **Yes**    | Standard Rexx equality (numeric or padded string). |
| `==`      | **String** | No         | **String** character-for-character equality.       |

Table: Comparison Operator Categories {#tbl:id}

### Standard Comparison (Case-Sensitive, Loose)

These operators perform a numeric comparison only when both operands are numeric by value after any required type conversion.
If either operand is not numeric, they fall back to a character comparison where the shorter string is padded with blanks.
For example, `"09" = 9` is true numerically, while `"a" > 1` is a padded string comparison and does not raise a numeric conversion error.

* The numeric comparison is affected by the **`NUMERIC FUZZ`** setting.

> **Unicode string comparison**
>
> Ordinary B/C/G comparisons preserve exact text. They do not normalize. Use
> the explicit TONFC/rxunicode.toNFC operation when canonical normalization is
> wanted before comparison.

| Operator(s)      | Description                        |
|:-----------------|:-----------------------------------|
| `=`              | Equal (numerically or when padded) |
| `¬=`, `\=`, `/=` | Not equal (inverse of `=`)         |
| `>`              | Greater than                       |
| `<`              | Less than                          |
| `< >`            | Not equal (same as `¬=`)           |
| `>=`             | Greater than or equal              |
| `¬<`             | Not less than                      |
| `<=`             | Less than or equal                 |
| `¬>`             | Not greater than                   |

Table: Standard Comparison Operators {#tbl:id}

### String Comparison (Case-Sensitive) a.k.a. Strict Comparison

These operators perform what is known in other rexx dialects as a **strict** comparison. 
cRexx refers to them as **string comparisons** to emphasize their semantics: they *always* operate on the string 
representation of the terms.

Before the comparison, both operands are **promoted to the `.string` type**. This forces a character-by-character comparison 
with no padding.

The compiler applies this promotion before both optimization and code emission, so folded and non-folded expressions follow the same string-comparison rules.
Numeric literals are compared by their numeric value after stringification, not by their source spelling, so `01 == 1` is true because both sides become the string `"1"`.

* **No Padding**: If the strings have different lengths, they are not equal.
* **No Numeric Interpretation**: `1.0 == 1` may be **false** because the operands are first converted to the 
* strings `'1.0'` and `'1'`, which are not identical. Numeric types are converted to their string representation before comparison,
* using the current `NUMERIC FORM`, `NUMERIC CASE`, and `NUMERIC DIGITS` settings.

| Operator(s)         | Description                          |
|:--------------------|:-------------------------------------|
| `==`                | String equal (identical)           |
| `¬==`, `\==`, `/==` | String not equal (inverse of `==`) |
| `>>`                | String greater than                |
| `/>>`               | String not greater than            |
| `<<`                | String less than                   |
| `\<<`               | String not less than               |
| `>>=`               | String greater than or equal       |
| `<<=`               | String less than or equal          |

Table: String Comparison Operators {#tbl:id}

## String Concatenation

| Operator        | Description                                                                 |
|:----------------|:----------------------------------------------------------------------------|
| `||`            | Concatenate terms (with no blank between them)                              |
| space (`     `) | Concatenate with a single space added between terms                         |
| abuttal         | Concatenate without a space (i.e., no space between a literal and variable) |

Table: String Concatenation Operators {#tbl:id}

## Logical operators

| Operator   | Description                                                     |
|:-----------|:----------------------------------------------------------------|
| `&`        | AND (returns `1` if both terms are true)                        |
| `|`        | Inclusive OR (returns `1` if either term is true)               |
| `&&`       | Exclusive OR (returns `1` if either term is true, but not both) |
| Prefix `¬` | Logical NOT (negates; `1` becomes `0` and vice versa)           |

Table: Logical Operators {#tbl:id}

## Level B named integer operators

Level B also provides a fixed set of system-programmer named operators for
integer bit and flag work. The syntax is a single contiguous `<id>` token; blanks
or comments are not allowed inside the angle brackets. Operator names are
case-insensitive.

These operators are Level B syntax and do not change Classic Rexx / Level C
operator semantics.

| Operator      | Description                                      |
|:--------------|:-------------------------------------------------|
| `<and>`       | Bitwise integer AND                              |
| `<or>`        | Bitwise integer inclusive OR                     |
| `<xor>`       | Bitwise integer exclusive OR                     |
| Prefix `<not>` | Bitwise integer NOT                            |
| `<idiv>`      | Integer division, independent of numeric mode operator-token rules |
| `<mod>`       | Remainder, independent of numeric mode operator-token rules |
| `<rem>`       | Alias for `<mod>`                                |
| `<shl>`       | Integer shift left                               |
| `<shr>`       | Arithmetic integer shift right (sign-extending)  |
| `<ushr>`      | Unsigned logical integer shift right (zero-fill) |
| `<has>`       | Test whether any masked bit is present (`(a <and> b) \= 0`) |
| `<set>`       | Set masked bits, equivalent to `<or>`            |
| `<clear>`     | Clear masked bits, equivalent to `<and> <not>`   |

Examples:

```rexx
flags = flags <set> RV_FLAG_INT
if flags <has> RV_FLAG_TEXT then say "text"
flags = flags <clear> RV_FLAG_BINARY
mask = 1 <shl> bit
hi_u32 = word64 <ushr> 32
```

Table: Level B Named Integer Operators {#tbl:id}

## Term Operators

| Operator    | Description            |
|:------------|:-----------------------|
| `()`        | Parenthetical grouping |
| `[]` or `.` | Stem / Array index     |

Table: Term Operators {#tbl:id}

## Reference Expressions

Level B reference operations use word-form expressions:

| Form | Description |
|:-----|:------------|
| `reference target` | Create a weak reference to aliasable storage. |
| `local = dereference ref` | Link a current-scope local variable to the current reference target until scope exit. |
| `snapshot ref` | Make an explicit deep copy of the current reference target. |
| `<refvalid>(ref)` | Return whether the weak reference currently has a valid target. |
| `left <refsame> right` | Return whether two compatible references retain the same storage-identity cell, without dereferencing them. |

The operand of `reference` must be storage such as a local, exposed argument or
global, method `self`, an object/array attribute, or an array element. It must
not be a temporary expression. `dereference` and `snapshot` raise
`REFERENCE_INVALID` if the target has expired.

`<refsame>` compares reference identity, not referenced values. Two copies of
the same reference remain identical after their target expires; two cleared or
empty references compare false because neither retains an identity. Use
`<refvalid>` separately when live-target validity matters. Ordinary `=` and
`==` do not accept reference operands.

`dereference` must be used as the right side of an assignment to a local
variable in the current procedure or block scope. It cannot assign through an
attribute, array element, exposed global, argument, or expression. Use
`snapshot ref` when a value copy is needed.

Level B does not implicitly treat a reference value as the referenced target for
member calls or index operations. Code must write `local = dereference ref` for
a scoped live link, `snapshot ref` for a deep copy, or pass a `reference .T`
value to code that expects a reference. Convenience forms such as
`itemsRef[i]`, `itemsRef[i] = value`, and `listRef.add(value)` are reserved for
possible Level G live-access syntax.

## Angle-Bracket Compiler Intrinsics (`<xxx>(...)`) vs Library Functions

cREXX enforces a strict, uniform syntactic boundary across **Level B** and **Level G** between **compiler intrinsics** and **library or user functions**:

1. **Angle-bracket `<xxx>(...)` and `<op>` tokens are explicit compiler intrinsics.**
   - Owned by the language and lowered directly by the compiler (`rxc-boot`, `rxc-b`, `rxc-g`, and `rxc-g --run`).
   - Require **no `import` clause**, cannot be shadowed by local variables, methods, or procedures, and are hygiene-safe inside preprocessor/macro templates and generic expansions.
   - Statically polymorphic over operand types at compile time.
2. **Ordinary function calls `foo(...)` (such as `length(s)`, `upper(s)`, `substr(...)`, `min(...)`, `intmin(...)`, `arrayhi(...)`, `binclear(...)`) are always genuine library or user callables.**
   - Neither `rxc-b` nor `rxc-g` secretly intercepts or overrides ordinary `foo(...)` function names.
   - `lib/rxfnsb/` (`library.rxbin`) and `lib/rxfnsg/` (`rxfnsg.rxbin`) remain the single source of truth: modifying a Rexx BIF `.crexx` file and rebuilding its `.rxbin` always takes effect (immediately at runtime for unlinked `.rxbin` and `rxc-g --run`, and automatically on relink via the sealed `RXI1` `.inline` capsules stored inside `library.rxbin` / `rxfnsg.rxbin`).
   - Because ordinary `foo(...)` names carry no hardcoded compiler intercepts, user shadowing and future Level G procedure/method overloading and generics compose cleanly without special cases.

### Shared Expression Intrinsics (Level B and Level G)

| Intrinsic | Operands & Result | Semantics |
|:----------|:------------------|:----------|
| `<min>(x1 [, x2, ...])` | 1+ numeric operands → promoted `.int`, `.float`, or `.decimal` | Returns the least argument using cREXX numeric promotion (`.decimal` dominates `.float`/`.string`, which dominate `.int`/`.boolean`). Integer constant expressions fold at compile time; `.float` `NaN` signals `INVALID_ARGUMENTS`. |
| `<max>(x1 [, x2, ...])` | 1+ numeric operands → promoted `.int`, `.float`, or `.decimal` | Returns the greatest argument under the same promotion, folding, and `.float` `NaN` rules as `<min>`. |
| `<abs>(x)` | 1 numeric operand → promoted `.int`, `.float`, or `.decimal` | Returns the non-negative magnitude of `x`. `.int` `-9223372036854775808` (`INT64_MIN`) signals `OVERFLOW_UNDERFLOW`; `.float` `-0.0` normalizes to `0.0` and `NaN` propagates; `.decimal` `-0d` preserves integer scale `0`. |
| `<sign>(x)` | 1 numeric operand → `.int` (`-1`, `0`, or `1`) | Returns `-1` when `x < 0`, `0` when `x = 0` (including `-0.0`), and `1` when `x > 0`. `.float` `NaN` signals `INVALID_ARGUMENTS`. |
| `<blen>(buf)` | `.binary` → `.int` | Returns the exact byte length of a `.binary` buffer in one instruction (`blen`). |
| `<typeof>(expr)` | any value → `.string` | Returns the runtime concrete type descriptor (or static wire type for primitives). |
| `<initialized>(expr)` | any value → `.boolean` | Returns `1` when an object/value slot is initialized (`isinit`), `0` otherwise. |
| `<refvalid>(ref)` | `reference .T` → `.boolean` | Returns `1` when the weak reference's target storage is still live, `0` if expired or null. |
| `<sizeof..field>` | compile-time constant → `.int` | Fixed byte width of binary layout scalar `i8`/`u8` (`1`), `i16`/`u16` (`2`), `i32`/`u32`/`f32` (`4`), `int`/`i64`/`float`/`f64` (`8`). |

Level B additionally provides low-level linear `.binary` memory intrinsics (`<at..u8>(byte_off) buf`, `<at..i64>(byte_off) buf`, `<packed..int>(elem_idx) buf`, and `<compare..binary>(buf, byte_off, needle)`) for systems and compiler/assembler data structures.

Examples:

```rexx
/* Polymorphic numeric intrinsics — no import required */
constant BLOCK_CAP = <max>(64, <min>(256, 128))
lo_i = <min>(a, b, 0)          /* .int -> inline ilt */
hi_f = <max>(x, 1.5, -2.25)    /* .float -> inline fgt */
mag_d = <abs>(-42.75d)         /* .decimal -> inline dlte/dsub */
dir = <sign>(delta)            /* .int (-1, 0, or 1) */
```

## Level G Object Equivalence

Level G provides `left <eq> right` as opt-in sugar for canonical object
equivalence. Both operands must be object values and the static class of the
left operand must implement `data.ObjectEquatable`:

```rexx
ObjectEquatable: interface
  equivalent: method = .boolean
    arg other = .object
```

The compiler evaluates each operand once and lowers the expression to the
equivalent of `left.equivalent(right as .object)`. The implementation defines
the supported object pairs and should provide a reflexive, symmetric, and
transitive relation. The operator name is case-insensitive and has comparison
precedence.

`<eq>` does not overload `=` or `==`, does not compare storage identity, and
does not invoke an `ObjectKeyStrategy`. Use `<refsame>` only for explicit
reference-cell identity and use a key strategy when a collection needs
policy-specific equivalence and hashing.

## Operator Precedence

The order of priority of the operators (from highest to lowest). Note that the `OPTIONS` instruction affects the precedence and associativity of certain operators.

| Priority  | Operators                      | Description                         | Notes  |
|-----------|--------------------------------|-------------------------------------|--------|
| 1         | `()` `[]` `.`                  | Term operators (grouping, indexing) |        |
| 2         | Prefix `+` `-` `¬` `<not>`     | Unary operators                     | [^1]   |
| 3         | `**`                           | Exponentiation                      | [^2],[^3] |
| 4         | `*` `/` `%` `//` `<idiv>` `<mod>` `<rem>` | Multiply and divide                 | [^4]   |
| 5         | `+` `-`                        | Add and subtract                    |        |
| 6         | `<shl>` `<shr>` `<ushr>`       | Level B named integer shifts        |        |
| 7         | `<and>` `<has>` `<clear>`      | Level B named integer AND/flag-test |        |
| 8         | `<xor>`                        | Level B named integer XOR           |        |
| 9         | `<or>` `<set>`                 | Level B named integer OR/flag-set   |        |
| 10        | `||` (space, abuttal)          | Concatenation                       |        |
| 11        | `=` `>` `<` `==`... `<refsame>` `<eq>` | All comparison operators (`<eq>` is Level G) |        |
| 12        | `&`                            | Logical AND                         |        |
| 13        | `|` `&&`                       | Logical OR and exclusive OR         |        |

Table: Operator Priorities {#tbl:id}

[^1]: **`OPTIONS NUMERIC_CLASSIC`**: Prefix `-` has higher priority than `**`.
[^2]: **`NUMERIC_CLASSIC`**: Left-associative and has lower priority than Prefix `-`. 
[^3]: **`NUMERIC_COMMON`**: Right-associative and has higher priority than Prefix `-`.
[^4]: Which operators are valid depends on `OPTIONS`.
