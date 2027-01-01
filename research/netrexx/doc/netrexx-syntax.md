# Level N (`NetRexx`) Syntax & Semantics Reference

This document specifies the NetRexx language profile implemented by cREXX Level N (`rxc-n`). Level N implements Mike Cowlishaw's NetRexx language directly over RXVM (`rxbvm` and `rxtvm`) using a UTF-8 internal / UTF-32 Unicode scalar character model and a clean-room pure-Rexx standard library.

For intentional Stage 1 differences and deferred constructs, see [netrexx-conformance.md](netrexx-conformance.md).

---

## 1. Source Encoding, Comments, Continuations & Lexical Layout

### 1.1 UTF-8 Source Input
- All `.nrx` source files are decoded as **strict UTF-8** Unicode text, matching the repository-wide cREXX source contract ([CREXX_UNICODE.md](../../../docs/ai-context/CREXX_UNICODE.md)).
- `CR LF` (`U+000D U+000A`), lone `LF` (`U+000A`), and lone `CR` (`U+000D`) are each recognized as a single physical line break.
- Explicit semicolons `;` separate multiple clauses on one physical line.
- Embedded `U+0000` (`NUL`) inside string literals and comments is preserved as source data rather than treated as `EOF`; invalid bare control characters in lexical token positions produce a located syntax diagnostic.

### 1.2 Comments (Nested Block & Line)
NetRexx supports two comment forms:
1. **Nestable block comments:** `/* ... /* nested */ ... */`. Block comments may span multiple lines and nest arbitrarily deeply; an unclosed `/*` fails closed with a located lexical error naming the opening line and column.
2. **Line comments:** `--` outside a string literal or block comment discards everything up to the end of the physical line.

> **Important:** Because `--` begins a line comment in NetRexx, decrementing by `-1` or negating a negative value must be written `- -x` or `x = x - 1` rather than `--x` (NetRexx has no C/Java `++` or `--` operators).

### 1.3 Hyphen `-` Clause Continuation
A trailing hyphen token `-` at the end of a clause (followed only by optional whitespace or a `--` / `/* ... */` comment before the newline) continues the current clause onto the next physical line:

```netrexx
payload = String '{"ok":true,' || -
  '"items":[1,2,3]}' -- continues single assignment clause
```

- Continuation joins tokens logically without inserting a synthetic semicolon, while preserving every token's true physical line and column in `.srcmap` diagnostics.
- Two tokens separated across a `-` continuation behave as **blank-separated** (`_abut = 0`), matching standard NetRexx layout rules; use explicit `|| -` when abuttal concatenation across lines is desired.

### 1.4 Token Adjacency (`_abut[]`)
White space and comments between tokens are significant in NetRexx expression parsing. `specs/leveln.rxl` and `llnfront` record an adjacency flag `_abut[i]` for every token `i`:
- `_abut[i] = 1` (**abutted**): token `i` starts at the exact byte offset where token `i - 1` ended, with zero intervening whitespace or comments (e.g., `fn(x)`, `arr[0]`, `'a'v`, `(int)x`).
- `_abut[i] = 0` (**blank-separated**): one or more horizontal spaces (`U+0020`, `U+0009`, Unicode `Zs`) or inline `/* ... */` comments separate token `i - 1` and token `i` (e.g., `a b`, `int x`, `String 'hi'`).

---

## 2. Program Structure: `options`, `package`, `import` & Script Mode

A `.nrx` compilation unit consists of optional prolog clauses (`options`, `package`, `import`) followed by either one or more `class` declarations or an implicit script body.

### 2.1 `options` Clause
`options` may appear once at the top of a file before `package`, `import`, or any class/instruction:

```netrexx
options binary strictcase strictargs strictassign
```

| Option Pair (Default First) | Meaning in Level N |
| --- | --- |
| `nobinary` / `binary` | In `nobinary`, untyped locals/properties/methods default to `netrexx.lang.Rexx` and arithmetic uses arbitrary-precision decimal rules. In `binary`, binary primitives (`int`, `long`, `double`, `boolean`, `char`, etc.) use direct native arithmetic and literal types infer binary scalars where applicable. Can also be overridden per `class` or per `method`. |
| `decimal` / `nodecimal` | Enables decimal `Rexx` arithmetic (`nodecimal` rejects implicit decimal arithmetic operations). |
| `nostrictcase` / `strictcase` | By default (`nostrictcase`), identifier, property, method, and class lookups are ASCII/Unicode simple-case-insensitive (preserving first-declared casing in emitted symbols). `strictcase` requires exact case matching everywhere. |
| `nostrictargs` / `strictargs` | By default (`nostrictargs`), a zero-argument method `m()` may be invoked without parentheses (`obj.m`) when unambiguous. `strictargs` requires explicit `obj.m()`. |
| `nostrictassign` / `strictassign` | `strictassign` forbids implicit narrowing conversions (cost tier 6) on assignment and parameter passing without an explicit cast. |
| `nostrictsignal` / `strictsignal` | `strictsignal` enforces Java-style checked exception accounting: checked `Exception` subclasses (excluding `RuntimeException` and `Error`) must be caught or listed in the enclosing method's `signals` clause. |
| `utf8` / `noutf8` | Accepted for NetRexx source compatibility; Level N always decodes `.nrx` sources as UTF-8. |
| `notrace` / `trace` | Enables or suppresses compile-time trace code generation. |

### 2.2 `package` and `import`
- `package a.b.c` places all classes in the file into package `a.b.c` (mapped to cREXX namespace `a_b_c`; files without a `package` clause reside in the unnamed default namespace `nrx_default`). At most one `package` clause may appear.
- `import pkg.ClassName` imports a single type; `import pkg.` (note trailing dot, no `*`) imports all public types in `pkg` on demand.
- Every compilation unit implicitly imports on demand:
  - `netrexx.lang.`
  - `java.lang.`
  - `java.io.`

### 2.3 Implicit Script Class & `main` Synthesis
If executable statements or bare `method` declarations appear before any `class` clause, Level N synthesizes an implicit public class named after the source file basename (for example, `hello.nrx` defines `class hello public`):
- Leading executable clauses before the first `method` become the body of `method main($args = String[]) public static`.
- Inside this synthesized `main`, the special variable `arg` of type `Rexx` is pre-initialized to the space-joined command-line arguments (`''` when `$args.length = 0`, matching classic NetRexx `parse arg ...` idioms).

```netrexx
/* hello.nrx — valid complete NetRexx program without boilerplate */
parse arg who
if who = '' then who = 'World'
say 'Hello,' who'!'
```

---

## 3. Literals, Strings & the UTF-32 `char` Scalar Model

### 3.1 Numeric Literals
- Decimal integers and floating-point numbers: `0`, `42`, `3.14159`, `6.022e+23`, `1.5E-4`.
- Hexadecimal and binary radix literals: `0xFF`, `0X1f642`, `2b1010_0101`, `16xCAFE` (NetRexx `<radix>x` / `<radix>b` and `0x` forms).
- Under `options nobinary`, numeric literals have type `Rexx` unless used in an explicitly typed binary context; under `options binary`, integer literals fit `int` (32-bit signed `-2147483648..2147483647`) or `long` (`64-bit signed`), and fractional/exponent literals default to `double` unless typed `Rexx`.

### 3.2 String Literals & Escapes
NetRexx strings may be enclosed in single quotes `'...'` or double quotes `"..."`:
- Doubling the enclosing quote produces a literal quote (`'It''s ok'`, `"say ""hi"""`).
- Backslash escapes inside string literals:
  - `\n` (`U+000A`), `\r` (`U+000D`), `\t` (`U+0009`), `\b` (`U+0008`), `\f` (`U+000C`), `\0` (`U+0000`), `\\` (`\`), `\'` (`'`), `\"` (`"`).
  - `\xHH` — 2-digit hexadecimal Unicode scalar (`U+0000..U+00FF`).
  - `\uHHHH` — 4-digit hexadecimal BMP Unicode scalar (`U+0000..U+D7FF`, `U+E000..U+FFFF`).
  - `\UHHHHHHHH` — 8-digit hexadecimal full Unicode scalar (`U+00000000..U+0010FFFF`, excluding `U+D800..U+DFFF`).

### 3.3 UTF-32 `char` Scalar Model
Unlike JVM NetRexx, where `char` is an unsigned 16-bit UTF-16 code unit, **Level N defines `char` as a full Unicode scalar value (`0..0x10FFFF` excluding UTF-16 surrogates `0xD800..0xDFFF`)**:
- Every ASCII and BMP non-surrogate character (`U+0000..U+D7FF`, `U+E000..U+FFFF`) has the **exact same integer ordinal and index position** as on the JVM (`int(char 'A') = 65`, `'Café'.length() = 4`).
- Supplementary characters (`U+10000..U+10FFFF`) are first-class single `char` values:
  - `c = char '🙂'` and `c = char '\U0001F642'` are legal (`int(c) = 128578`).
  - `'🙂'.length() = 1`, `'🙂'.charAt(0) = '🙂'`, `'🙂'.codePointAt(0) = 128578`, and `Character.charCount(128578) = 1`.
- **Strict Surrogate Rejection:** Escape sequences `\uD800` through `\uDFFF` (whether unpaired or written as manual UTF-16 surrogate pairs `\uD83D\uDE42`) are **rejected at compile time** with a located `#INVALID_UNICODE_SCALAR` error. Write the literal UTF-8 character `'🙂'` or `\U0001F642` instead.

---

## 4. Types, Variables & Arrays

### 4.1 Primitive (`binary`) Types & Wrapper Counterparts

| NetRexx Primitive | Width / Domain on RXVM | Mangling Tag | Wrapper Class | Default Array Element |
| --- | --- | --- | --- | --- |
| `boolean` | `0` (`false`) or `1` (`true`) | `Z` | `java.lang.Boolean` | `0` |
| `byte` | Signed 8-bit (`-128..127`) | `B` | `java.lang.Byte` | `0` |
| `short` | Signed 16-bit (`-32768..32767`) | `S` | `java.lang.Short` | `0` |
| `char` | Unicode scalar (`0..0x10FFFF` \ `0xD800..0xDFFF`) | `C` | `java.lang.Character` | `'\0'` (`0`) |
| `int` | Signed 32-bit (`-2^31..2^31-1`) | `I` | `java.lang.Integer` | `0` |
| `long` | Signed 64-bit (`-2^63..2^63-1`) | `J` | `java.lang.Long` | `0` |
| `float` | IEEE 754 32-bit float (widened in RXVM `.float` reg, narrowed at storage) | `F` | `java.lang.Float` | `0.0` |
| `double` | IEEE 754 64-bit float (`.float`) | `D` | `java.lang.Double` | `0.0` |

 Note: In NetRexx, `1` and `0` are the canonical boolean truth literals (`boolean 1`, `boolean 0`); `true` and `false` are available via `Boolean.TRUE` / `Boolean.FALSE` or user constants.

### 4.2 Reference Types & `null`
- `netrexx.lang.Rexx` (tag `R`), `java.lang.String` (tag `T`), `java.lang.Object` (tag `O`), user classes, interfaces, and arrays are heap-backed reference types (`nrxrt._heap`).
- Assignment `b = a` copies the 2-slot object handle, aliasing the same mutable instance (`b.field = 1` is observed via `a.field`). Note that `Rexx` and `String` themselves are immutable values (mutating `r['k'] = v` mutates `r`'s associative `RexxNode` stem table in place, while `r = r + 1` binds `r` to a new `Rexx` value).
- `null` represents the absent reference (`handle._id == 0`). Dereferencing `null` raises `java.lang.NullPointerException`.

### 4.3 Local Variable Inference & Arrays
- First assignment `x = expr` declares a local variable `x` whose static type is fixed to the static type of `expr` for the remainder of the method (`x = int 0`, `s = String null`, `r = 'hello'`).
- Fixed-rank **0-based** arrays:
  - Allocation: `buf = byte[1024]`, `rows = CsvRow[16]`, `grid = int[4, 8]` (or `int[4][8]`).
  - Type notation: `String[]`, `byte[]`, `int[,]`, `int[][]`.
  - Array literal: `[1, 2, 3]`, `['a', 'b']`.
  - Length property: `buf.length` (`int`). Out-of-bounds indexing (`< 0` or `>= length`) signals `ArrayIndexOutOfBoundsException`.

---

## 5. Operators, Prefix Casts & Concatenation Disambiguation

### 5.1 Operator Precedence (Highest to Lowest)

| Precedence | Operators | Notes |
| --- | --- | --- |
| 1 (Postfix / Primary) | `.` `()` `[]` | Member access, method call, array or `Rexx` stem indexing |
| 2 (Unary / Prefix) | `+` `-` `\` `Type expr` `(Type) expr` | Unary plus/minus, logical/bitwise NOT `\`, prefix type conversion |
| 3 (Power) | `**` | Exponentiation (right-or-left per NetRexx binary/decimal rules) |
| 4 (Multiplicative) | `*` `/` `%` `//` | Multiply, divide (`/`), integer divide (`%`), remainder (`//`) |
| 5 (Additive) | `+` `-` | Addition, subtraction (`options binary` `+`/`-`/`*` wrap two's-complement via `iaddw`/`isubw`/`imulw`) |
| 5.5 (Unsigned Shift) | `>>>` | Unsigned logical right shift on binary integral types (`byte`/`short`/`char`/`int`/`long`, JLS §15.19 shift-count masking; `<<` and `>>` remain strict comparisons!) |
| 6 (Concatenation) | `\|\|` *(abuttal)* *(blank)* | `\|\|` and abuttal join without space; blank inserts `' '` |
| 7 (Comparative / Type) | `=` `\=` `<>` `><` `==` `\==` `<` `<=` `>` `>=` `<<` `<<=` `>>` `>>=` `\<` `\>` `instanceof` | Value vs strict/identity comparisons; runtime type test |
| 8 (Logical / Bitwise AND) | `&` | Logical AND on `boolean`/`Rexx`; bitwise AND on binary integers |
| 9 (Logical / Bitwise OR & XOR) | `\|` `&&` | `\|` is OR; **`&&` is XOR** (exclusive OR, *not* C short-circuit AND!) |

### 5.2 Equality (`=`) vs Identity / Strict Equality (`==`)
- **`a = b` / `a \= b`:**
  - If either side is `null`, tests nullness (`text = null`, `rows \= null`).
  - On binary primitives, compares numeric/boolean/scalar values.
  - On `Rexx`, performs standard Rexx numeric comparison if both are valid numbers, or space-padded string comparison otherwise (`' 42 ' = 42` is `1`).
  - On `String` and `Object` subtypes, invokes value equality (`.equals(...)`).
- **`a == b` / `a \== b`:**
  - On non-`Rexx` reference objects (`Object`, user classes, arrays), tests **exact handle identity** (`a._id == b._id`).
  - On `Rexx` (and `String` against `String` when coerced in `nobinary`), performs **strict unpadded character-by-character comparison** (`'42 ' == '42'` is `0`).

### 5.3 Prefix Casts vs Blank / Abuttal Concatenation
In NetRexx, adjacent terms without an explicit binary operator are interpreted by `llntypes` in strict priority order:
1. **Prefix Type Conversion (Cast):** If the left term resolves statically to a **Type** (primitive keyword, imported/local class or interface, or array type specifier `String[]`) and is not shadowed by a local variable, formal parameter, or property of the same name, `Type expr` (or `(Type) expr`) converts `expr` to `Type`:
   - `point = int text.codePointAt(p)`
   - `value = String null`
   - `builder.append(CharSequence text, start, p)`
   - `b = byte n`
2. **Abuttal Concatenation (`||`):** Otherwise, if the two value expressions are directly adjacent (`_abut = 1`, e.g., `'count='n` or `a'x'`), they are converted to `String`/`Rexx` and concatenated with **no intervening space**.
3. **Blank Concatenation (`' '`):** Otherwise (`_abut = 0`, e.g., `'Hello' name`), they are concatenated with a **single ASCII space `' '` (`U+0020`)** between them.

---

## 6. `RxConverter` Method & Constructor Overload Resolution

When multiple accessible methods or constructors share a name and arity (after accounting for optional default parameters), `llntypes` scores each candidate `M(F_1, ..., F_k)` against actual argument types `(A_1, ..., A_k)` by summing per-argument conversion costs:

$$\text{TotalCost}(M) = \sum_{i=1}^{k} \text{Cost}(A_i \to F_i)$$

| Tier | Conversion Category (`A -> F`) | Cost Formula | Examples |
| --- | --- | --- | --- |
| **0** | Exact static type match | `0` | `int -> int`, `String -> String`, `Rexx -> Rexx` |
| **1** | Widening primitive conversion | `10 + steps` | `byte -> short` (`11`), `byte -> int` (`12`), `byte -> long` (`13`), `int -> long` (`11`), `int -> double` (`12`), `char -> int` (`11`) |
| **2** | Reference widening (superclass / interface / `null`) | `20 + depth` | `null -> T` (`20`), `Dog -> Animal` (`21`), `Dog -> Object` (`22`), `String -> CharSequence` (`21`), `T[] -> Object` (`22`) |
| **3** | Autoboxing / unboxing | `30` | `int <-> Integer`, `char <-> Character`, `boolean <-> Boolean` |
| **4** | Lossless text / `Rexx` representation conversion | `40` | `int/long/char/boolean -> Rexx`, `String <-> Rexx`, `char -> String`, `char[] <-> String/Rexx` |
| **5** | Floating / general object stringification | `50` | `float/double -> Rexx`, `Rexx -> Object`, `int/double -> String` |
| **6** | Checked narrowing / runtime parsing *(forbidden in `strictassign` unless cast)* | `60` | `Rexx -> int/long/double/boolean/char`, `String -> int` (via `Rexx`), primitive narrowing |
| **∞** | Incompatible types | `inapplicable` | Unrelated classes, non-convertible arrays |

- The candidate with the **strictly minimum** $\text{TotalCost}(M)$ is selected.
- If two or more applicable candidates tie for the minimum total cost (for example, `f(int, long)` vs `f(long, int)` invoked as `f(int 1, int 2)`, both scoring `0 + 11 = 11`), compilation **fails closed** with a located `#AMBIGUOUS_OVERLOAD` diagnostic listing the tied signatures.

---

## 7. Classes, Interfaces, Properties & Methods

### 7.1 `class` Declaration
```netrexx
class SavingsAccount public final extends Account implements Identifiable, Measurable uses MathConstants
```
- **Visibility:** `public`, `shared` (package-visible; default), `private` (file-private).
- **Kind modifiers:** `interface` (declares an interface; methods are implicitly `public abstract`), `abstract`, `final`, `binary` / `nobinary`.
- **Inheritance:** Single `extends SuperClass` (defaults to `java.lang.Object` for classes), multiple `implements I1, I2, ...`.
- **`uses Helper1, Helper2`:** Brings `public`/`shared` `static` methods and `constant` properties of the listed classes into unqualified lexical scope inside this class.

### 7.2 `properties` Blocks & `properties indirect`
Properties are declared in repeatable `properties` sections before or between methods:

```netrexx
properties private
  balance = int 0
  tags = String[]

properties constant
  MAX_LIMIT = int 10000

properties indirect
  ownerName = String ''
  active = boolean 1
```

- Visibility options: `public` (default), `inheritable` (`protected`), `shared` (package), `private`, `constant` (`public static final`), `static`, `transient`, `volatile`.
- **`properties indirect`:** Automatically makes the backing fields `private` (or `inheritable` if `properties inheritable indirect`) and synthesizes standard JavaBeans accessor methods unless explicitly authored in the class:
  - Non-boolean property `ownerName = String`: synthesizes `method getOwnerName() public returns String` and `method setOwnerName(v = String) public`.
  - Boolean property `active = boolean`: synthesizes `method isActive() public returns boolean` and `method setActive(v = boolean) public`.
  - Adding `constant` or `read` omits the setter.

### 7.3 `method` Declarations & Constructors
```netrexx
method SavingsAccount(owner = String, initial = int 0) public
  super(owner)
  this.balance = initial

method deposit(amount = int) public binary returns int signals IllegalArgumentException
  if amount < 0 then signal IllegalArgumentException('negative deposit')
  balance = balance + amount
  return balance
```

- A method whose simple name matches the enclosing class name is a **constructor** (must not specify `returns`). If the first statement is neither `this(...)` nor `super(...)`, `super()` is inserted implicitly.
- If a non-interface class declares zero constructors, a default zero-argument `method ClassName() public` calling `super()` is synthesized.
- Formal parameters may specify compile-time default expressions (`initial = int 0`), synthesizing forwarding overloads for omitted trailing arguments.
- Modifiers: `public` (default), `inheritable`, `shared`, `private`, `static`, `final`, `abstract`, `protect` (acquires re-entrant monitor on `this` for instance methods or `Cls.class` for `static` methods; cannot combine with `abstract`), `binary`, `nobinary`, `returns Type`, `signals Ex1, Ex2`.

---

## 8. Control Flow, Structured Exceptions & Rexx Instructions

### 8.1 `if` and `select`
```netrexx
if count = 0 then say 'empty'
else do
  say 'count is' count
end

select label dispatch case code
  when 200, 201 then status = 'OK'
  when 404 then status = 'NOT_FOUND'
  otherwise status = 'OTHER'
end
```
- `select` supports both classic boolean guards (`when cond1 then ...`) and `select case expr` (evaluating `expr` once and comparing against comma-separated `when v1, v2 then ...` arms using `=`).
- If no `when` matches and `otherwise` is omitted, `netrexx.lang.NoOtherwiseException` is signalled (unless `select` is non-exhaustive only when `otherwise` is present).

### 8.2 `loop` Constructs, `leave` & `iterate`
NetRexx uses `loop ... end` for iteration (reserving `do ... end` for single-pass grouping and exception handling; classic `do` loop headers are also accepted with a compatibility note where unambiguous):
- **Infinite:** `loop forever ... end`
- **Counted repetition:** `loop for n ... end`
- **Indexed control variable:** `loop i = int 0 to arr.length - 1 by 1 while ok ... end` (`by` defaults to `1`; `for count`, `while cond`, and `until cond` may combine).
- **Conditional:** `loop while cond ... end`, `loop until cond ... end`
- **Collection / Array / Stem iteration (`over`):**
  - `loop item over arrayExpr` — iterates 0-based elements `0 .. arrayExpr.length - 1`.
  - `loop item over iterableExpr` — iterates `java.lang.Iterable` via `.iterator().hasNext()` / `.next()`.
  - `loop key over rexxExpr` — iterates active indexed keys of a `netrexx.lang.Rexx` associative stem snapshot.
- `leave [label]` exits the innermost (or named `label`) `loop`, `do`, or `select` block.
- `iterate [label]` advances to the next iteration of the innermost (or named `label`) `loop`.

### 8.3 `do ... catch ... finally ... end` & `signal`
```netrexx
do label tx
  result = processRecord(line)
  return result
catch e = IllegalArgumentException
  say 'Bad input:' e.getMessage()
catch RuntimeException
  say 'Unexpected runtime fault'
finally
  cleanup()
end
```
- **`protect term` Synchronization:** `do [label L] protect term ... end`, `select [label L] protect term ... end`, and `loop [label L] protect term ... end` acquire the re-entrant monitor on reference `term` before entering the construct and release it automatically on normal completion, `return`, `leave`, `iterate` (exiting the protected scope), or uncaught exception unwind.
- `signal expr` throws any `java.lang.Throwable` instance.
- `catch [var =] ExceptionType` catches matching exceptions in declaration order (`instanceof`).
- **`finally` guarantee:** The `finally` block executes **exactly once** on every exit path out of the `do` or `catch` clauses — normal fallthrough, caught exception, uncaught exception, `return`, `leave`, or `iterate`.

### 8.4 `parse` Templates
```netrexx
parse line key '=' value
parse record 1 tag 4 year +4 status
parse path dir (sep) filename
```
Supported template elements (evaluated via `netrexx.lang.RexxParse`):
- Variable targets (assign extracted substring as `Rexx` or convert via `RxConverter` to the variable's static type) and `.` (discard placeholder).
- Whitespace word tokenization when consecutive variables/placeholders appear without an intervening pattern.
- Literal string delimiter patterns (`'='`, `';role='`).
- Parenthesized variable string delimiter patterns (`(sep)`).
- 1-based absolute column numbers (`1`, `4`), signed relative column offsets (`+4`, `-2`), and `=(colVar)` dynamic column positions.

### 8.5 `numeric`, `say`, `ask`, `exit` & `trace`
- `numeric digits [expr]` — sets active `RexxSet` decimal precision for the current method/class scope (default `9`; must be a positive integer $\ge 1$).
- `numeric form [scientific | engineering]` — selects exponential formatting threshold and multiple-of-3 engineering exponents.
- `say [expr]` — writes `expr` (converted to `String`/`Rexx`, or `''` if omitted) followed by `\n` to standard output (`RexxIO.Say`).
- `ask` — expression keyword reading one line from standard input as `Rexx` (`line = ask`).
- `exit [codeExpr]` — terminates program execution with integer status code (default `0`).
- `trace off | results | all | methods | clauses` — emits runtime clause/method/result trace lines to standard error (`trace var` fails closed in Stage 1; see [netrexx-conformance.md](netrexx-conformance.md)).
