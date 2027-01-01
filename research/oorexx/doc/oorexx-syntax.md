# Level O (`ooRexx`) Syntax and Language Reference

This reference specifies the ooRexx 5.x syntax and runtime semantics admitted by Level O (`specs/levelo.rxl`, `llofrontend`, `llograph`, `lloemit`, and `llodynamic`). For metamodel representation details see [oorexx-metamodel.md](oorexx-metamodel.md); for built-in classes see [oorexx-stdlib.md](oorexx-stdlib.md); for Stage 1 intentional differences and fail-closed diagnostics see [oorexx-conformance.md](oorexx-conformance.md).

---

## 1. Source Encoding, Lexical Rules, and Special Variables

### 1.1 UTF-8 Source Boundary
- All `.rex` and `.cls` source files are decoded as valid UTF-8 text under cREXX's repository-wide source contract ([`CREXX_UNICODE.md`](../../../docs/ai-context/CREXX_UNICODE.md)).
- Embedded `U+0000` (`NUL`) is preserved as data inside string literals and comments rather than treated as end-of-file; invalid lexical bytes or misplaced control bytes produce located compile diagnostics (`file:line:column`).
- Both `LF` (`0A`x) and `CRLF` (`0D0A`x) terminate physical lines. Explicit clause continuations use a trailing `-` or `,` token outside string literals and comments; `,` continuation inserts a single blank (`' '`) between continued tokens unless part of an argument/expression list separator, while `-` joins clauses with a single blank separator in ooRexx continuation style.
- Comments admit arbitrary nested `/* ... */` block comments and `--` end-of-line comments.

### 1.2 Literals and Symbols
- **String literals:** `'...'` or `"..."` with doubled-quote escaping (`'don''t'`).
- **Hexadecimal and binary literals:** `'41 42 00 ff'x` and `'0100 0001'b` produce `.String` values through the fixed `U+0000..U+00FF` byte-ordinal bridge (every octet becomes one scalar codepoint in `U+0000..U+00FF`).
- **Symbols:** Admit `LC-UNICODE` Unicode letter categories alongside ASCII digits `0..9` and symbol characters `.`, `!`, `?`, `_`. Ordinary variable, label, routine, and message identifiers canonicalize via `LC-UNICODE`'s 1-to-1 simple uppercase rule (Latin-1 domain-closed on `U+0000..U+00FF`; see §11).
- **Environment symbols:** Tokens starting with `.` followed by at least one non-digit symbol character (e.g., `.Array`, `.nil`, `.true`, `.local`, `.Unicode`) resolve through the 5-tier environment lookup (§7) rather than stem/compound variable lookup.

### 1.3 Special Variables
| Name | Scope & Meaning |
| --- | --- |
| `SELF` | Active receiver `OoRef` inside an instance or class method (`::METHOD`). Unassigned in prologs and `::ROUTINE` bodies unless user-assigned. |
| `SUPER` | Immediate successor `.Class` of the active method's defining class within `SELF`'s linearized MRO (`OoBehaviour.superScope`), used as the implicit starting scope of `self~msg:super(...)`. |
| `RESULT` | Set by `CALL`, `RETURN expr` from subroutines, `MESSAGE` `FORWARD ... CONTINUE`, and synchronous/early `REPLY expr` returns; dropped when a called routine or `REPLY` returns no value. |
| `RC` | Set by host `ADDRESS` commands and `SYNTAX` condition traps (to the major error number, e.g., `23` for `23.1`). |
| `SIGL` | 1-based source line number of the clause that transferred control via `CALL`, `SIGNAL`, or a trapped condition. |
| `.RS` | Host command return status in `.LOCAL` (`1` failure, `-1` error, `0` normal, or command exit status). |

---

## 2. Classic Instructions Generalized to `OoRef`

Every variable slot, stem default, stem tail entry, argument, and return value holds an `OoRef` (either an unboxed `slot == 0` `.String`/number or a `slot > 0` heap object). Level O generalizes all 25 Classic Rexx instructions plus 8 ooRexx object/method instructions over `OoRef`:

| # | Instruction | Level O `OoRef` Semantics |
| --- | --- | --- |
| 1 | `SAY [expr]` | Evaluates `expr` (default `''`), requests string representation via `.Object`/`NOSTRING` coercion (`REQUEST('STRING')` / `~string`), and writes one line via `.output~say(...)`. |
| 2 | `target = expr` | Evaluates `expr` to an `OoRef` without string coercion and binds `target` (simple variable, stem `s.`, compound `s.t1.t2`, message lvalue `o~p = expr`, or bracket lvalue `o[i] = expr`). Also admits compound operators (`+=`, `-=`, `*=`, `/=`, `%=`, `//=`, `**=`, `||=`, `&=`, `|=`, `&&=`). |
| 3 | `DROP name (ind) ...` | Unbinds local or exposed `OoRef` slots back to unassigned state (for stems `s.`, resets to a fresh unassigned `.Stem` with default `'S.'`). Parenthesized `(ind)` drops the whitespace-separated variable names contained in `ind~request('STRING')`. |
| 4 | `NOP` | No-op statement valid as `THEN` / `WHEN` / `OTHERWISE` target; preserves clause boundary and trace/checkpoint eligibility. |
| 5 | `OPTIONS expr` | Evaluates `expr` once as string words for runtime processor options (distinct from compile-time `::OPTIONS`). |
| 6 | `IF c1 [, c2 ...] THEN s1 [ELSE s2]` | Comma-separated condition list evaluates left-to-right with short-circuit conjunction (§4.2); each evaluated `c_i` must yield logical `'0'` or `'1'` (`.false` / `.true`), raising `SYNTAX 34.1` otherwise. |
| 7 | `SELECT [LABEL id] [CASE expr]` | Evaluates optional `CASE expr` once into `caseRef`; tests `WHEN` arms lazily (`caseRef = whenExpr` in `CASE` mode, or short-circuit boolean list `c1, c2` in ordinary mode); runs `OTHERWISE` or raises `SYNTAX 7.3` when no arm matches and `OTHERWISE` is absent. |
| 8 | `DO` / `LOOP` | Simple group, counted (`v = start [TO t] [BY b] [FOR f]`), `FOREVER`, `OVER`, `WITH INDEX k ITEM v OVER`, conditional `WHILE c1, c2` / `UNTIL c1, c2`, and `LABEL name`. `LOOP` is a first-class keyword synonym for repetitive `DO` (a bare `LOOP ... END` without control clauses repeats forever like `DO FOREVER`). |
| 9 | `LEAVE [name]` | Exits the innermost active repetitive `DO`/`LOOP` or the named `LABEL name` block (including labeled non-repetitive `DO LABEL name` and `SELECT LABEL name`). |
| 10 | `ITERATE [name]` | Advances the innermost active repetitive loop or the named `LABEL name` repetitive loop to its `UNTIL` / step / `WHILE` continuation. |
| 11 | `ARG [template, ...]` | Shorthand for `PARSE UPPER ARG template, ...` coercing present arguments via string conversion. (Use `USE ARG` to preserve non-string `OoRef` object identity!) |
| 12 | `PROCEDURE [EXPOSE v ...]` | Internal subroutine variable-pool isolation within the same prolog/method/routine activation; `EXPOSE` shares listed variables/stems (and indirect `(list)`) from the caller's internal frame. |
| 13 | `CALL target [a1, ...]` / `CALL ON` / `CALL OFF` | Dispatches internal labels -> package `::ROUTINE`s -> imported `::REQUIRES` public routines -> `.ROUTINES` / BIFs -> external `.rex` packages, passing raw `OoRef` arguments and binding `RESULT` when a value is returned. |
| 14 | `RETURN [expr]` | Returns raw `OoRef` `expr` (preserving object identity, `.nil`, collections, etc.) from the current subroutine, routine, or method activation. |
| 15 | `EXIT [expr]` | Terminates the root program activation, returning `expr` (coerced to integer exit status at the CLI boundary when invoked as a standalone command). |
| 16 | `PULL [template]` | Reads a line via `.input~lineIn` (when `.stdque` is empty) or `.stdque~pull` and applies `PARSE UPPER`. |
| 17 | `PUSH [expr]` | Converts `expr` (default `''`) to string and pushes LIFO onto `.stdque`. |
| 18 | `QUEUE [expr]` | Converts `expr` (default `''`) to string and appends FIFO onto `.stdque`. |
| 19 | `PARSE [UPPER\|LOWER\|CASELESS] source template [, ...]` | String/argument pattern matching over `ARG`, `LINEIN`, `PULL`, `SOURCE`, `VALUE expr WITH`, `VAR name`, and `VERSION` (§5). |
| 20 | `ADDRESS [env [cmd] \| VALUE expr] [WITH ...]` | Selects active command environment, swaps previous environment on bare `ADDRESS`, or runs a single command with optional `INPUT`/`OUTPUT`/`ERROR` stream/stem/array redirections. |
| 21 | *Implicit command* | Standalone expression statement coercing non-`OoRef` results via string request to the active `ADDRESS` environment and setting `RC` / `.RS`, while bare message-send statements (`obj~work(x)`, `obj~~a~~b`) execute directly without routing non-returned void results to `ADDRESS`! **Important ooRexx rule:** a standalone message-send clause (`a~b` or `a~~b`) is a **message instruction**, NOT a host command, even if `b` returns a string; wrap in parentheses `(a~b)` to send a message result as a host command. |
| 22 | `NUMERIC DIGITS [n] \| FORM [...] \| FUZZ [n]` | Configures activation-local decimal precision (default `DIGITS 9`, `FORM SCIENTIFIC`, `FUZZ 0`; see §3.1). |
| 23 | `SIGNAL label \| VALUE expr \| ON ... \| OFF ...` | Unwinds inner `DO`/`SELECT` blocks within the current routine/method frame to transfer to `label`, or configures condition traps (§10.3). Labels do not cross `::METHOD` / `::ROUTINE` boundaries. |
| 24 | `TRACE [option \| VALUE expr]` | Controls activation clause/intermediate/result tracing routed through `.traceoutput`. |
| 25 | `INTERPRET expr` | Parses and executes `expr` (coerced to `.String`) through `llofrontend` + `llodynamic` inside the caller's live local/OVP variable frame, `NUMERIC` state, and package visibility! |
| 26 | `EXPOSE name ...` | Method-head declaration binding listed variables/stems directly to the receiver's `(slot, defining_class_id)` Object Variable Pool (§8.1). |
| 27 | `USE LOCAL name ...` | Method-head declaration keeping listed variables strictly local and auto-exposing all other variables referenced in the method to `(slot, defining_class_id)` (§8.2). |
| 28 | `USE [STRICT] ARG ...` | Object-preserving positional, optional-default, variadic, and `>var` by-reference argument binding (§8.3). |
| 29 | `FORWARD ...` | Structured delegation of the active message invocation to another target, message name, superclass, or argument array (§9.1). |
| 30 | `RAISE ...` | Raises and propagates a structured condition (`SYNTAX`, `USER name`, `ERROR`, `FAILURE`, `NOMETHOD`, `NOSTRING`, `NOTREADY`, `NOVALUE`, `LOSTDIGITS`, `HALT`) directly into the caller's activation (§9.2). |
| 31 | `GUARD ON \| OFF [WHEN expr]` | Acquires or releases the active method's per-OVP `(self.slot, defining_class_id)` re-entrant lock; with `WHEN expr`, loops cooperatively over `FIBERPARK` until `expr` evaluates to `'1'` after an exposed variable or stem mutation on that OVP (§9.3). |
| 32 | `REPLY [expr]` | Immediately returns `expr` (or no value) from the active method to its caller while continuing the remainder of the method body concurrently on a child `rxfiber` activity (§9.3). |

---

## 3. Numeric Defaults and `.Stem` Semantics

### 3.1 `NUMERIC DIGITS 9` Default
- Every package defaults to `NUMERIC DIGITS 9`, `NUMERIC FORM SCIENTIFIC`, and `NUMERIC FUZZ 0` unless overridden at package level by `::OPTIONS DIGITS n`, `::OPTIONS FORM SCIENTIFIC|ENGINEERING`, or `::OPTIONS FUZZ n`.
- Internal `CALL label` (with or without `PROCEDURE`) inherits the caller's active `NUMERIC` settings at call entry and restores the caller's settings upon return (mutations inside the subroutine do not leak back to the caller).
- Methods (`::METHOD`) and package routines (`::ROUTINE`) initialize their activation `NUMERIC` context from their defining `.Package`'s `::OPTIONS` defaults, completely isolated from dynamic caller `DIGITS` changes.

### 3.2 `.Stem` Sharing vs Reset Rule
Every stem variable `s.` holds an `OoRef` pointing to a first-class `.Stem` object (`slot > 0`):

1. **First access:** Referencing an uninitialized stem `s.` or compound `s.k` lazily materializes a `.Stem` object with default string `'S.'` (or the variable's stem name).
2. **Stem-to-stem assignment (`a. = b.`):** When the RHS evaluates to a `.Stem` object (e.g., `a. = b.` or `a. = .Stem~new('none')`), variable `a.` **shares** the exact same `.Stem` `OoRef` (`a. == b.` is `.true`). Subsequent mutations to `b.1 = 'x'` are immediately visible via `a.1` and `a.['1']`.
3. **Scalar/non-stem assignment (`a. = 0` or `a. = .Array~new`):** When the RHS is **not** a `.Stem` instance, `a.` is **reset in place**: its existing tail table is emptied and its default value becomes the RHS `OoRef`. Because the `.Stem` instance is mutated in place rather than replaced with a fresh allocation, any alias previously established via `alias. = a.` observes the cleared tails and new default value — matching ooRexx 5.x `.Stem` semantics!
4. **`DROP a.`:** Detaches `a.` from any shared `.Stem` alias and restores `a.` to a fresh unassigned `.Stem` state (preserving any other variable `b.` that had been aliased to the previous `.Stem` object).
5. **Compound tail evaluation (`s.i.j`):** Simple variable components in the tail are resolved in the current variable pool (using their uppercased literal name if unassigned, without triggering `NOVALUE` on unassigned tail components per ANSI/ooRexx compound rules), converted to strings, joined by `.`, and looked up in `s.`. Bracket indexing `s.[k1, k2]` preserves exact case and arbitrary characters without dot concatenation ambiguity.

---

## 4. Expressions, Operators, Lvalues, and Compound Assignments

### 4.1 Operator Precedence and Operator Message Dispatch
In ooRexx, every unary and binary operator is semantically a message send to the left-hand (or sole) operand! When the receiver is an unshadowed `slot == 0` `.String`/number (and `.String` has not overridden that operator via `.String~define`), Level O executes a zero-allocation inline fast path; otherwise it dispatches the exact operator message name:

| Precedence | Operators | Lowered Message Send on `lhs` |
| --- | --- | --- |
| 1 (highest) | `~` `~~` `:super` `[]` `>var` `(expr)` | Direct / cascading / superclass / `'[]'` message send; `>var` creates `.VariableReference` |
| 2 | Prefix `+x`, `-x`, `\x` | `x~'+'()`, `x~'-'()`, `x~'\'()` |
| 3 | Power `a ** b` | `a~'**'(b)` (left-associative in Rexx!) |
| 4 | Multiply / divide `a * b`, `a / b`, `a % b`, `a // b` | `a~'*'(b)`, `a~'/'(b)`, `a~'%'(b)`, `a~'//'(b)` |
| 5 | Add / subtract `a + b`, `a - b` | `a~'+'(b)`, `a~'-'(b)` |
| 6 | Blank concat `a b` vs abuttal/explicit `a \|\| b` | **Distinct messages:** `a b` sends `a~' '(b)`; `a \|\| b` (and abuttal `a'lit'` / `(a)(b)`) sends `a~'\|\|'(b)`! |
| 7 | Comparisons `=`, `\=` (`<>`), `>`, `<`, `>=`, `<=`, `==`, `\==`, `>>`, `<<`, `>>=`, `<<=` | `a~'='(b)`, `a~'\='(b)` (`<>` normalizes to `'\='`), `a~'>'(b)`, `a~'<'(b)`, `a~'>='(b)`, `a~'<='(b)`, `a~'=='(b)`, `a~'\=='(b)`, `a~'>>'(b)`, `a~'<<'(b)`, `a~'>>='(b)`, `a~'<<='(b)` |
| 8 | Logical AND `a & b` | For unshadowed `.String`/boolean, validates logical `'0'`/`'1'`; for custom classes defining `'&'`, dispatches `a~'&'(b)` |
| 9 (lowest) | Logical OR / XOR `a \| b`, `a && b` | Dispatches `a~'\|'(b)`, `a~'&&'(b)` (or fast boolean `'0'`/`'1'` check on `.String`) |

> **Critical ooRexx Distinction (`'||'` vs `' '`):** Unlike Classic Rexx where `a b` is merely syntactic sugar for `a || ' ' || b`, ooRexx dispatches **two distinct messages** (`' '` with 1 argument `b` vs `'||'` with 1 argument `b`). User classes may overload `'||'` and `' '` independently (for example, path joining vs space-separated token formatting). On `.String` and `.Object`, `' '(b)` appends `' '` followed by `b~request('STRING')`, while `'||'(b)` concatenates `b~request('STRING')` directly.

### 4.2 Short-Circuit Conditional Lists (`IF c1, c2`)
In `IF`, `WHEN` (non-`CASE`), `DO WHILE`, and `DO UNTIL` clauses, a comma-separated list of conditions `c1, c2, ..., ck` acts as a **short-circuit logical AND**:
- `c1` is evaluated and checked as `'0'` or `'1'`.
- If `c1` is `'0'`, evaluation stops immediately (`c2 .. ck` are **not** evaluated) and the overall condition is `.false` (`'0'`).
- Only if `c1` is `'1'` does control proceed to `c2`, and so on:
  ```rexx
  if obj \== .nil, obj~hasIndex('key'), obj['key'] > 0 then
    say 'Safe guarded read:' obj['key']
  ```
*(Note: Binary `&` and `|` inside a single expression remain eager message sends unless overridden, matching ooRexx 5.x! Use comma lists `,` for short-circuiting.)*

### 4.3 Message Lvalues, Bracket Lvalues, and Compound Assignments
1. **Message attribute assignment:**
   ```rexx
   person~age = 42          -- lowers to: person~'AGE='(42)
   person~(propName) = 42   -- lowers to: person~(propName~upper || '=')(42)
   ```
2. **Bracket index assignment:**
   ```rexx
   grid[r, c] = 'X'         -- lowers to: grid~'[]='('X', r, c)
   ```
   Notice ooRexx's exact `'[]='` parameter order: the assigned value is **argument 1**, followed by all index arguments `r, c, ...` (including any omitted index positions)!
3. **Compound assignment operators (`+=`, `-=`, `*=`, `/=`, `%=`, `//=`, `**=`, `||=`, `&=`, `|=`, `&&=`):**
   Supported on simple variables, compound variables, message attributes, and bracket targets with **single evaluation** of receiver and index subexpressions:
   - `x += 5` -> `x = x + (5)`
   - `s.(nextIdx()) += 1` -> `tTail = evalTail; s.tTail = s.tTail + (1)`
   - `getBox()~count += 1` -> `tRecv = getBox(); tRecv~'COUNT='(tRecv~'COUNT'() + (1))`
   - `getArr()[nextIdx()] ||= '!'` -> `tRecv = getArr(); tIdx = nextIdx(); tRecv~'[]='(tRecv~'[]'(tIdx) || ('!'), tIdx)`

---

## 5. `PARSE` Extensions (`UPPER`, `LOWER`, `CASELESS`)

```ebnf
parse-inst ::= "PARSE" [ "UPPER" | "LOWER" | "CASELESS" ] parse-source template-list
```

- **`PARSE UPPER`:** Translates each source string through `LC-UNICODE` ordinary simple uppercase before pattern matching and substring extraction.
- **`PARSE LOWER`:** Translates each source string through `LC-UNICODE` ordinary simple lowercase before pattern matching and substring extraction.
- **`PARSE CASELESS`:** Preserves the original case of all extracted substrings assigned to target variables, while matching literal string patterns (`'needle'`) and variable string patterns (`(pat)`) case-insensitively under `LC-UNICODE` simple case equivalence.
- **Multi-argument templates (`PARSE ARG t1, t2, ...`):** Comma-separated templates advance across positional `OoRef` arguments (coercing present non-string arguments via string request and treating omitted arguments as `''`; use `ARG(n, 'O')` or `USE ARG` to distinguish omitted from `''`).
- **Positional triggers:** Absolute (`1`, `=n`), relative (`+n`, `-n`), and variable (`=(col)`, `+(delta)`, `-(delta)`), plus ooRexx `>(col)` / `<(col)` length/offset triggers where applicable, operate strictly on **1-based UTF-32 codepoint positions**.

---

## 6. Directives and the 9-Phase Package Loader

An ooRexx source unit consists of an optional leading **prolog** (executable clauses preceding the first `::` directive) followed by zero or more `::` directives. Directives partition the source unit; labels, internal subroutines, and local variables never cross a `::` boundary.

### 6.1 The 9 Admitted Directives

1. **`::OPTIONS [DIGITS n] [FORM SCIENTIFIC|ENGINEERING] [FUZZ n] [TRACE opt] [NOVALUE SYNTAX|CONDITION|ERROR] [PROLOG|NOPROLOG] [ALL SYNTAX|CONDITION]`**\
   Sets compile/install defaults for the enclosing `.Package`. At most one `PROLOG`/`NOPROLOG` policy governs whether the prolog runs automatically when loaded via `::REQUIRES` (prologs run by default on first require unless `NOPROLOG` is specified).
2. **`::REQUIRES 'target' [LIBRARY] [NAMESPACE ns]`**\
   Declares a dependency on another `.cls`/`.rex` package (or registered clean-room built-in library shim when `LIBRARY` is specified, such as `rxmath`). Optional `NAMESPACE ns` binds the required package under identifier `ns` so its public classes and public routines can be referenced explicitly via `ns:ClassName` and `ns:routineName(...)`.
3. **`::CLASS ClassName [METACLASS meta] [MIXINCLASS BaseClass | SUBCLASS SuperClass] [PUBLIC | PRIVATE] [INHERIT Mixin1 Mixin2 ...] [ABSTRACT]`**\
   Declares a class (`PRIVATE` / package-scoped by default; `PUBLIC` exports to importers). Forward references to classes declared later in the same package are fully supported!
4. **`::METHOD methodName [CLASS] [PUBLIC | PACKAGE | PRIVATE] [GUARDED | UNGUARDED] [ABSTRACT | ATTRIBUTE | DELEGATE targetAttr]`**\
   Attaches an instance method (or class method when `CLASS` is present) to the immediately preceding `::CLASS` (or to the package's unbound method table `.METHODS` if placed before any `::CLASS`!).
5. **`::ATTRIBUTE attrName [GET | SET] [CLASS] [PUBLIC | PACKAGE | PRIVATE] [GUARDED | UNGUARDED] [ABSTRACT | DELEGATE targetAttr]`**\
   Generates paired getter `attrName` and setter `attrName=` methods (or only one when `GET` or `SET` is specified) backed by an automatic `EXPOSE attrName` OVP slot on the defining class, or attaches the following custom method body when clauses immediately follow the directive!
6. **`::CONSTANT constName [valueExpr]`**\
   Defines an immutable constant accessible as a zero-argument method on **both** the class object (`MyClass~LIMIT`) and every instance (`inst~LIMIT`). Admits literal tokens, signed numeric literals, environment symbols, or simple constant expressions evaluated during Phase 5.
7. **`::ROUTINE routineName [PUBLIC | PRIVATE] [EXTERNAL "LIBRARY lib [entry]"]`**\
   Declares a standalone callable routine in the package (`PRIVATE`/package-local by default; `PUBLIC` exports to `::REQUIRES` consumers).
8. **`::RESOURCE resName [END delimiter]` ... `::END`**\
   Captures raw unparsed lines between the directive and the matching delimiter line (`::END` by default, or `::` / custom `delimiter`) as a 1-based `.Array` of `.String` lines stored in `.RESOURCES[resName]` (`package~resource(resName)`).
9. **`::ANNOTATE PACKAGE | CLASS name | METHOD name [CLASS] | ATTRIBUTE name [CLASS] | CONSTANT name | ROUTINE name (key val ...)`**\
   Attaches key/value string pairs into the `.StringTable` returned by `target~annotations` (`target~annotation(key)`).

### 6.2 Deterministic 9-Phase Package Installation Pipeline
Whenever a main `.rex` file, a `::REQUIRES` dependency, or `Package~new(name, source)` is loaded, `llofrontend` and the package installer execute 9 ordered phases before running any user prolog code:

| Phase | Action |
| --- | --- |
| **Phase 1** | Apply `::OPTIONS` package defaults (`DIGITS`, `FORM`, `FUZZ`, `NOVALUE`, `PROLOG`/`NOPROLOG`) and populate `.RESOURCES` arrays from `::RESOURCE` spans. |
| **Phase 2** | Resolve and load `::REQUIRES` dependencies depth-first using an active-load cycle table: an already-installed or currently-initializing package in a `A -> B -> A` cycle returns its existing `.Package` handle immediately without re-entering or deadlocking! Merge imported `PUBLIC` classes and routines and bind `NAMESPACE ns` aliases. |
| **Phase 3** | Build the intra-package `::CLASS` dependency DAG over `SUBCLASS`, `MIXINCLASS`, and `INHERIT` edges (allowing forward references such as `::CLASS Sub SUBCLASS Base` before `::CLASS Base`) and topologically sort it. Any cycle raises `SYNTAX 99.9xx` (`Circular class inheritance`). |
| **Phase 4** | Instantiate `.Class` objects in topological order, validate `MIXINCLASS` base compatibility (`Target~subclassOf(Mixin~baseClass)`), and compute flattened Copy-on-Write `OoBehaviour` tables via C3/ooRexx mixin MRO linearization. |
| **Phase 5** | Evaluate `::CONSTANT` values in topological class order and install zero-argument constant methods on both class and instance behaviours. |
| **Phase 6** | Synthesize or attach `::ATTRIBUTE` getter and setter methods (`NAME` and `NAME=`) with their declared visibility (`PUBLIC` / `PACKAGE` / `PRIVATE`) and defining-class `EXPOSE` binding. |
| **Phase 7** | Compile/register `::METHOD` bodies onto their owning class's instance or class `OoBehaviour` (or package `.METHODS` if pre-class). |
| **Phase 8** | Compile/register `::ROUTINE` bodies into the package routine dictionary and public export table. |
| **Phase 9** | Attach `::ANNOTATE` `.StringTable` entries onto the resolved `Package`, `Class`, `Method`, `Routine`, `Attribute`, or `Constant` targets, invoke `Class~activate` hooks in topological class order, and finally execute the package prolog (unless `NOPROLOG` is set on a required package). |

---

## 7. Message Send Forms and 5-Tier `.symbol` / `ns:Name` Lookup

### 7.1 Message Send Variants
| Syntax | Behaviour |
| --- | --- |
| `recv~msg` / `recv~msg(a1, , a3)` | Evaluates `recv`, then evaluates present arguments left-to-right preserving exact omission bitmap, resolves `MSG` in `recv`'s `OoBehaviour` starting at the root leaf class, checks visibility against the caller's defining class/package, invokes the method, and yields its returned `OoRef` (or unassigned sentinel, raising `SYNTAX 91.999` if used in a value-requiring expression context). |
| `recv~~msg(a1)` | **Cascading send:** identical dispatch to `~`, discards any return value from `msg`, and yields `recv` itself so cascades chain cleanly (`buf~~append('a')~~append('b')~string`). |
| `recv~msg:super(a1)` | **Superclass-scoped send:** inside a method, `:super` evaluates `SUPER` (the immediate MRO successor of the active method's defining class in `SELF`'s `OoBehaviour`) and starts method lookup at that `.Class`. Any expression yielding an ancestor `.Class` of `recv` is valid after `:`, e.g., `self~render:(.PrintableMixin)(out)` or `obj~work:(targetClass)()`. |
| `recv[i, j]` / `recv[i, j] = v` | Dispatches `recv~'[]'(i, j)` (rvalue) or `recv~'[]='(v, i, j)` (lvalue). |
| `recv~(nameExpr)(a1)` | **Dynamic message name:** evaluates `nameExpr` to a string (uppercased for lookup unless invoking an exact operator symbol), optionally combined with `~~` (`recv~~(nameExpr)(a1)`) or `:super` (`recv~(nameExpr):super(a1)`). |

### 7.2 Method Visibility Scopes
- **`PUBLIC` (default):** Callable from any caller on any receiver.
- **`PACKAGE`:** Callable only when the caller activation's `.Package` is identical to the method's defining `.Package`; raises `SYNTAX 97.3` otherwise.
- **`PRIVATE`:** Callable when the target receiver `recv == SELF`, **or** when the caller activation is a method/class-method defined on the **same defining class** (allowing `otherInstance~secretHelper` between peer instances of the same class and factory/class methods accessing private instance helpers, matching ooRexx 5.x!); raises `SYNTAX 97.2` otherwise.

### 7.3 5-Tier `.symbol` and `ns:Name` Resolution
An unqualified environment symbol `.FOO` resolves in strict priority order:

1. **Package-local `::CLASS`:** Classes defined in the active `.Package` (both `PUBLIC` and `PRIVATE`).
2. **Imported `::REQUIRES` `PUBLIC` classes:** Searched across packages required by the active `.Package` (most recently required package wins on name collision, matching ooRexx 5.x).
3. **Per-execution `.LOCAL` directory:** `.output`, `.input`, `.error`, `.debuginput`, `.traceoutput`, `.stdque`, `.rs`, and any entries added via `.local['KEY'] = val`.
4. **Global `.ENVIRONMENT` directory & context pseudo-symbols:**
   - Context-sensitive compiler symbols: `.CONTEXT` (active `.RexxContext`), `.LINE` (1-based integer line number of the token), `.METHODS` (unbound package methods `.StringTable`), `.ROUTINES` (package routines `.StringTable`), `.RESOURCES` (package `::RESOURCE` `.StringTable`), `.NIL` (singleton `.NilObject`), `.TRUE` (`'1'`), `.FALSE` (`'0'`).
   - All built-in classes (`.Object`, `.Class`, `.String`, `.Array`, `.Directory`, `.Unicode`, `.Graphemes`, `.Bytes`, `.MutableBytes`, `.Encoding`, `.DateTime`, `.Stream`, `.RexxInfo`, etc.).
5. **Fallback literal taken constant:** If `.FOO` is found in none of Tiers 1–4, it evaluates to the uppercased `.String` `'.FOO'` (unless `::OPTIONS NOVALUE SYNTAX` / `SIGNAL ON NOVALUE` applies where configured).

**Namespace-qualified lookup (`ns:Name`):**
- Declared via `::REQUIRES 'pkg.cls' NAMESPACE ns`.
- In expression or directive class positions (`.ns:Widget` or `ns:Widget~new`, `::CLASS MySub SUBCLASS ns:Widget INHERIT ns:LogMixin`), resolves `PUBLIC` class `WIDGET` directly from `ns`'s `.Package`!
- In call positions (`x = ns:compute(1, 2)` or `CALL ns:compute 1, 2`), invokes `PUBLIC` `::ROUTINE compute` directly from `ns`'s `.Package`!
- An unknown namespace prefix or non-public/missing member raises `SYNTAX 98.987` / `98.988` / `43.1`.

---

## 8. Object Variable Encapsulation (`EXPOSE`, `USE LOCAL`) and `USE [STRICT] ARG`

### 8.1 `EXPOSE` (Per-Defining-Class Object Variable Pool)
- Must appear as the **first** executable instruction of a `::METHOD` body (before `USE ARG` or any other clause).
- Each listed simple variable `x` or stem `items.` binds directly to the receiver's Object Variable Pool keyed by **`(receiver.slot, method.defining_class_id)`**.
- Two classes in the same inheritance chain (`Base` and `Sub`, or two `MIXINCLASS`es) may both `EXPOSE state` without clobbering each other: `Base`'s methods read/write `(slot, Base)` while `Sub`'s methods read/write `(slot, Sub)`.
- Indirect exposure `EXPOSE a (varList)` reads `varList` from `(slot, defining_class_id)` first, then exposes each whitespace-delimited variable name contained in `varList`'s string value.

### 8.2 `USE LOCAL`
- Alternative first instruction of a `::METHOD` body (mutually exclusive with `EXPOSE`):
  ```rexx
  ::method accumulate
    use local i temp
    use strict arg values
    do i = 1 to values~items
      temp = values[i]
      runningTotal += temp    -- auto-exposed to (self, defining_class_id)!
    end
  ```
- Lists the method's **strictly local** variables (`i`, `temp`, `values` if listed; note: any variable not listed in `USE LOCAL` — except built-in special variables `SELF`, `SUPER`, `RC`, `RESULT`, `SIGL` — is automatically bound to `(self.slot, defining_class_id)`!).

### 8.3 `USE [STRICT] ARG` and `>var` By-Reference Passing
```ebnf
use-arg ::= "USE" [ "STRICT" ] "ARG" [ arg-spec ( "," [ arg-spec ] )* [ "," "..." ] ]
arg-spec ::= ( lvalue-target | ">" simple-or-stem-var ) [ "=" default-expr ]
```

- **Non-coercing binding:** Unlike `ARG` / `PARSE ARG`, `USE ARG` binds the caller's exact `OoRef` (collections, `.nil`, custom instances) without converting to `.String`.
- **Omitted arguments & defaults:**
  - If an argument position is omitted by the caller and has `= defaultExpr`, `defaultExpr` is evaluated left-to-right in the callee's frame and assigned.
  - If an argument position is omitted without `= defaultExpr`:
    - Under `USE ARG` (non-strict): the target variable is **dropped** (becomes unassigned)!
    - Under `USE STRICT ARG`: raises **`SYNTAX 40.4`** (too few arguments) or **`SYNTAX 40.5`** (missing required positional argument).
- **Extra arguments & ellipsis `...`:**
  - Under `USE STRICT ARG` without trailing `, ...`: passing more arguments than declared parameter slots raises **`SYNTAX 40.3`** (too many arguments; e.g., `USE STRICT ARG` with empty list enforces 0 arguments!).
  - Trailing `, ...` under `USE STRICT ARG` validates all declared required parameters while permitting arbitrary trailing arguments inspectable via `ARG(n)` / `.context~args`.
- **By-reference passing (`>var` / `.VariableReference`):**
  - Prefix `>x` (or `>stem.`) in an argument expression constructs a `.VariableReference` `OoRef` capturing the caller's live variable or OVP slot.
  - `USE [STRICT] ARG >target` verifies that the incoming argument `isA(.VariableReference)` (raising `SYNTAX 88.925` otherwise) and aliases local name `target` directly to that `.VariableReference`! Every read, assignment (`target = 99`), compound assignment (`target += 1`), or `DROP target` inside the callee mutates the caller's variable directly.

---

## 9. Delegation and Structured Conditions (`FORWARD`, `RAISE`)

### 9.1 `FORWARD`
```ebnf
forward-inst ::= "FORWARD"
                 ( "TO" expr
                 | "MESSAGE" expr
                 | "CLASS" expr
                 | "ARGUMENTS" expr
                 | "ARRAY" "(" [ expr ( "," [ expr ] )* ] ")"
                 | "CONTINUE" )*
```
- Valid inside a `::METHOD` body. By default forwards the current activation's target (`SELF`), message name, superclass scope, and exact argument vector (including omissions).
- Overriding `TO newTarget` redirects the receiver; `MESSAGE newMsg` substitutes the message name; `CLASS superCls` starts MRO resolution at `superCls` (like `:super`); `ARGUMENTS arrayRef` or `ARRAY (e1, e2)` replaces the argument vector.
- Without `CONTINUE`, `FORWARD` performs a tail return from the current method with the forwarded call's result (or no value if void). With `CONTINUE`, control resumes at the next clause with `RESULT` set (or dropped if void).

### 9.2 `RAISE`
```ebnf
raise-inst ::= "RAISE" condition-spec
               [ "ADDITIONAL" expr | "ARRAY" "(" [ expr ( "," [ expr ] )* ] ")" ]
               [ "DESCRIPTION" expr ]
               [ "EXIT" [ expr ] | "RETURN" [ expr ] ]
```
- Admitted `condition-spec` forms:
  - `SYNTAX codeExpr` (e.g., `RAISE SYNTAX 93.900 ARRAY ('bad widget') DESCRIPTION 'Widget offline'`)
  - `USER userCondName`
  - `ERROR exitCodeExpr` | `FAILURE exitCodeExpr`
  - `NOMETHOD` | `NOSTRING` | `NOTREADY` | `NOVALUE` | `LOSTDIGITS` | `HALT`
- Unwinds the current method/routine activation immediately and raises the constructed condition **in the caller's activation** (so the caller's `SIGNAL ON` / `CALL ON` traps it cleanly without firing the current frame's own trap!).

### 9.3 Concurrency Instructions (`REPLY`, `GUARD ON | OFF [WHEN expr]`)
```ebnf
reply-inst ::= "REPLY" [ expr ]
guard-inst ::= "GUARD" ( "ON" | "OFF" ) [ "WHEN" cond-list ]
```
- **`REPLY [expr]`:**
  - Valid **only** directly inside a `::METHOD` body (including `INTERPRET 'reply ...'` inside a method). Placing `REPLY` in a package prolog or `::ROUTINE` / `.Routine~new` fails at compile time (`SYNTAX 99.900`). Executing `REPLY` inside an internal `CALL label` subroutine, executing a second `REPLY` in the same method activation, or executing `RETURN expr` with a value after `REPLY` raises runtime **`SYNTAX 99.900`**.
  - Methods containing `REPLY` or `INTERPRET` (`_may_reply = 1`) run in a child `OoActivity` fiber (`FIBERFORK RRPR`) borrowing the caller's OVP guard authority pre-`REPLY`. At `REPLY`, any held OVP guard transfers to the child fiber, the early result is delivered via `OoReplyBox`, and the caller resumes while the child fiber executes the post-`REPLY` clauses.
- **`GUARD ON | OFF [WHEN expr]`:**
  - Valid only inside a method (`SYNTAX 99.900` otherwise). By default methods are `GUARDED`, acquiring a re-entrant lock on `(self.slot, defining_class_id)` at method entry and releasing it at method exit (`UNGUARDED` methods enter unlocked).
  - `GUARD OFF` releases the active method frame's OVP guard; `GUARD ON` acquires it.
  - `GUARD ON WHEN expr` and `GUARD OFF WHEN expr` lower to a basic-block loop: acquire the OVP guard (`crexx.o.guard.stmt(1, 0)`), evaluate `expr` (supporting comma short-circuit `cond-list`), and while `.false`, release full re-entrant OVP lock depth and park (`crexx.o.guard.stmt(1, 1)`) until another activity mutates an exposed simple variable or exposed `.Stem` in that OVP, then re-acquire the OVP lock and re-test `expr`. Once `.true`, `GUARD OFF WHEN expr` releases the OVP guard (`crexx.o.guard.stmt(0, 0)`). If all activities block with no pending timers, `rxfiber` raises catchable **`SYNTAX 98.900`**.

---

## 10. Advanced Control Flow & Condition Object (`CONDITION('O')`)

### 10.1 `DO / LOOP OVER` and `DO WITH INDEX ... ITEM ... OVER`
1. **Item iteration (`DO item OVER expr [FOR n] [WHILE ...] [UNTIL ...]`):**
   - Sends `arr = expr~makeArray` once at loop entry (raising `SYNTAX 98.913` if `makeArray` is unsupported or does not return an `.Array`).
   - Iterates `1` to `arr~items` over non-sparse present elements in array order, binding `item` on each step.
2. **Supplier key/value iteration (`DO WITH INDEX k ITEM v OVER expr [FOR n] ...` / `ITEM v INDEX k`):**
   - If `expr~isA(.Supplier)` is `.true`, consumes `expr` directly; otherwise sends `sup = expr~supplier`.
   - Loops while `sup~available` is `.true` (and optional `FOR n` / `WHILE` hold): assigns `k = sup~index` and `v = sup~item`, executes the body, executes `sup~next` before `UNTIL`/next iteration! Either `INDEX k` or `ITEM v` may be omitted (`DO WITH INDEX k OVER dir`, `DO WITH ITEM v OVER bag`).

### 10.2 `SELECT CASE`
```rexx
select label dispatch case token~kind
  when 'IDENT', 'KEYWORD' then call handleWord token
  when 'NUMBER'           then call handleNum token
  otherwise                    call handleOther token
end dispatch
```
- `token~kind` is evaluated **once** into a hidden frame temporary `tCase`.
- Each `WHEN e1, e2, ...` evaluates `e_i` left-to-right (here `,` is a **short-circuit OR** of candidate match values in `SELECT CASE`, whereas in non-`CASE` `SELECT` `,` is short-circuit AND!) testing `(tCase = e_i)`: as soon as `tCase~'='(e_i)` yields `'1'`, the `WHEN` body executes and exits `SELECT`.

### 10.3 `SIGNAL ON` / `CALL ON` and `CONDITION('O')`
- **Trappable conditions:**
  - `SIGNAL ON` and `CALL ON`: `ERROR`, `FAILURE`, `HALT`, `NOTREADY`, `USER name`, `ANY`.
  - `SIGNAL ON` only: `SYNTAX`, `LOSTDIGITS`, `NOMETHOD`, `NOSTRING`, `NOVALUE`.
- **`CONDITION(opt)`:**
  - `'C'` condition name (`'SYNTAX'`, `'USER TEST'`, `'NOSTRING'`, ...), `'D'` description, `'I'` instruction (`'SIGNAL'` or `'CALL'`), `'S'` state (`'ON'`, `'OFF'`, `'DELAY'`), `'E'` / `'A'` error code / additional `.Array`.
  - **`CONDITION('O')`** returns a `.Directory` (condition object) containing:

| Entry Key | Value |
| --- | --- |
| `'CONDITION'` | `.String` condition name (e.g., `'SYNTAX'`, `'NOSTRING'`, `'USER MYERR'`) |
| `'CODE'` | Full subcode `.String` for `SYNTAX` (e.g., `'23.1'`, `'93.900'`) |
| `'RC'` | Major integer `.String` code for `SYNTAX`/`ERROR`/`FAILURE` (e.g., `'23'`, `'93'`) |
| `'ERRORTEXT'` | Standard ANSI/ooRexx primary message for `RC` |
| `'MESSAGE'` | Formatted secondary detail message incorporating `ADDITIONAL` substitutions |
| `'ADDITIONAL'` | `.Array` of substitution/payload objects passed via `ADDITIONAL` / `ARRAY` |
| `'DESCRIPTION'` | `.String` description text (`''` if none) |
| `'POSITION'` | 1-based integer line number where the condition originated |
| `'PACKAGE'` | Originating `.Package` object |
| `'PROPAGATED'` | `.true` (`'1'`) if propagated from a nested activation (`RAISE` or unhandled callee), `.false` (`'0'`) if local |
| `'INSTRUCTION'` | `'SIGNAL'` or `'CALL'` |
| `'TRACEBACK'` | `.List` / `.Array` of formatted traceback frame strings |

---

## 11. `LC-UNICODE` Character, Case, and Byte-Ordinal Rules

Level O adopts cREXX's approved [`LC-UNICODE`](../../../compiler/docs/levelc_unicode_and_streams.md) model uniformly across `.String`, `.MutableBuffer`, BIFs, `PARSE`, and `.Stream`:

1. **UTF-8 Internal Storage, 1-Based UTF-32 Codepoint Indexing:**
   - Every `.String` and `.MutableBuffer` holds valid UTF-8 internally (`OoRef.scalar`) and exposes **1-based Unicode scalar (codepoint) positions** for `length`, `substr`, `subchar`, `[]`, `pos`, `lastpos`, `insert`, `overlay`, `delstr`, `reverse`, `translate`, `left`, `right`, `center`, and `PARSE` columns.
   - `'🙂'~length == 1`, `'café'~length == 4`, and `'café'[4] == 'é'`.
   - No implicit NFC normalization occurs on assignment, concatenation, or `=` / `==` comparison: precomposed `'é'` (`U+00E9`, length `1`) and decomposed `'e' || .Unicode~fromCodepoint(769)` (`U+0065 U+0301`, length `2`) remain distinct (`\==`) until explicitly normalized via `.Unicode~toNFC(...)` or `str~toNFC`.
2. **Fixed `U+0000..U+00FF` Byte-Ordinal Bridge:**
   - Byte values `0..255` (`'00'x..'FF'x`) correspond 1-to-1 with Unicode codepoints `U+0000..U+00FF` (including embedded `U+0000` NUL), occupying exactly 1 character position regardless of their 1-byte (`00..7F`) or 2-byte (`80..FF`) internal UTF-8 width.
   - All classic binary/radix BIFs and `.String` methods — `D2C`, `C2D`, `X2C`, `C2X`, `XRANGE`, `BITAND`, `BITOR`, `BITXOR` — operate strictly over `U+0000..U+00FF`.
   - Passing any `.String` containing a codepoint `> U+00FF` to a byte-only operation (e.g., `'🙂'~c2x`, `'€'~c2d`, `bitxor('🙂', 'A')`, or `xrange('A', 'Ā')`) immediately raises **`SYNTAX 23.1`**; silent truncation and raw internal UTF-8 byte leakage are strictly prohibited.
   - Explicit byte-encoding conversion uses `str~encode('UTF-8')` (returning `.Bytes`) or `.Unicode~encode(str, 'UTF-8')` (returning a `00..FF` byte-ordinal `.String`).
3. **1-to-1 Latin-1 Domain-Closed Ordinary Case Rule vs Full Unicode Casing:**
   - Ordinary `str~upper`, `str~lower`, `UPPER()`, `LOWER()`, default `TRANSLATE()`, `PARSE UPPER`, `PARSE LOWER`, and identifier canonicalization apply `LC-UNICODE` 1-to-1 simple case mapping:
     - Inputs in `U+0000..U+00FF` map **only** if their simple target also lies in `U+0000..U+00FF`; thus `'a'~upper == 'A'` and `'é'~upper == 'É'`, while `'µ'~upper == 'µ'`, `'ÿ'~upper == 'ÿ'`, and `'ß'~upper == 'ß'` (preserving length `1` and staying inside `00..FF`!).
     - Inputs above `U+00FF` use Unicode 17.0.0 simple 1-to-1 case mapping (including mappings back into Latin-1 such as `'Ÿ'~lower == 'ÿ'`).
   - Multi-scalar full Unicode 17.0.0 case mappings and foldings are explicit methods/calls on `.Unicode` and `.String`: `.Unicode~toUppercase('ß') == 'SS'`, `.Unicode~toUppercase('ÿ') == 'Ÿ'`, and `.Unicode~toCasefold('Straße') == 'strasse'`.
4. **Streams & External Codepages:**
   - Named `.Stream` files default to `BYTE` (`00..FF` ordinal) I/O unless opened with `ENCODING <codec>` (supporting `UTF-8`, `UTF-16LE`, `UTF-16BE`, `UTF-32LE`, `UTF-32BE`, `US-ASCII`, `ISO-8859-1`, `Windows-1252`, `IBM437`, `IBM850`, `IBM1047`, with `ERROR SYNTAX` default or `ERROR REPLACE`).
   - Default console streams (`.input`, `.output`, `.error`) operate in UTF-8 text mode.
