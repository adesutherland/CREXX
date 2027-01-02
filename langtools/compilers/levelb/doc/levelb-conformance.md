# Level B conformance and Release 1 lockdown boundaries

<a id="level-b-conformance"></a>

This document defines the locked-down Release 1 language profile, enforced
negative boundaries, and intentional legacy C `rxc` bug exclusions for
`langtools/compilers/levelb/` (`bin/rxc-b` and `bin/llbcompiler.rxbin`).

---

## 1. Admitted Level B profile (`DEC-01`, `CC-AC-11`, `CC-AC-12`)

| Area | Admitted behaviour and contract |
|---|---|
| **Lexical & options** | Strict UTF-8 source; Unicode 17.0.0 UAX #31 `XID_Start` / `XID_Continue` identifiers; `\` and `¬` (`U+00AC`) negation; nestable `/* ... */` block comments and selectable `#`, `--`, `//` line comments (`#INCOMPATIBLE_OPTIONS` on conflicts); `numeric_common` (default) / `numeric_classic`; `srcmap` RXPP `@[...]` span projection. |
| **Types & 1-D arrays** | `.void`, `.boolean`, `.int` (signed 64-bit), `.float` (IEEE-754 binary64, preserving `-0.0`), `.decimal`, `.string` (1-based codepoints), `.binary`, `.object`, user classes, interfaces, `reference .T`, and 1-D arrays (`.T[]`, `.T[*]`, `.T[N]`, `.T[L to H]`, `.T[L to *]`) across locals, formals, returns, and stored class attributes, plus in-place `CLEAR arr` on unbounded 1-D arrays. |
| **Classes, interfaces & register views** | Automatic 1-based attribute slots; optional `with register.N[.{int,float,string,decimal,binary,object}]` and `with register.N.flags.{vm,compiler,language,library,user,public,readable}` views (rejecting multi-domain `register.0` conflicts and bounded-array register mappings); `*: factory`, named factories, `: match` constructors, methods, `implements` conformance, and dotted stem/property sugar (`concat` tail joining without blank insertion). |
| **Operators & `<xxx>` intrinsics** | `llscalar` numeric promotion (`.decimal` > `.float` > `.int`); short-circuit `&`/`\|`; `is .type` static scalar/`.object` and `istype` class/interface tests; `<and>`, `<or>`, `<xor>`, `<not>`, `<shl>`, `<shr>`, `<ushr>`, `<has>`, `<set>`, `<clear>`, `<idiv>`, `<mod>`, `<rem>`; polymorphic `<min>`, `<max>`, `<abs>`, `<sign>`; `<blen>`, `<typeof>`, `<initialized>`, `<refvalid>`, `<refsame>`, `<sizeof..*>`, `<at..*>`, `<packed..*>`, `<compare..binary>`. Zero hidden compiler overrides on ordinary `foo(...)` calls. |
| **Control flow & scoping** | `IF`/`ELSE`, `SELECT`/`WHEN`/`OTHERWISE` (`SELECT CASE` trap refusal), `DO` (`TO`/`BY`/`FOR`/`WHILE`/`UNTIL`/`FOREVER`), `DO LABEL name ... END [name]`, `LEAVE [name]`, `ITERATE [name]`, counted-`DO` lexical scope isolation with `#NOT_IN_SAME_SCOPE` disjoint-reuse warnings, inner-block `refexpire`, and mid-body `NUMERIC`. |
| **Bootstrap `PARSE`, signals, `ADDRESS` & `ASSEMBLER`** | Static `PARSE [UPPER\|LOWER] VAR sym template` and `PARSE [UPPER\|LOWER] VALUE expr WITH template` (`0x5001` `PARSEPLAN` v1); `DO ... ON SIGNAL` & `SIGNAL ON/OFF` (`SYNTAX` -> `ERROR` `3`, `CLASSIC_SYNTAX` `28`, maskable `2..30`, `#SIGNAL_CANNOT_BE_MASKED` on `1`/`31`); `ADDRESS` environment selection, `VALUE` (eliding `addressenv().environment_name()` no-op), and command dispatch (`:var`, `:arr[]`, `:stem.`, `EXPOSE`, `SANDBOX`); catalogue-checked inline `ASSEMBLER`. |
| **Imports & dependencies** | Order-independent `.rxbin`, `contracts/*.rxbin`, `-s` source-root, and optional `--import-rxas` resolution (`llsymbols`), conservative `#UNUSED_IMPORT` warnings on unused explicit source imports, cross-namespace ambiguity refusal (`LL_COMPILER_BIND`), and selective `F`/`H` `--project-dependencies` / `--check-project-dependencies` (`rc = 0` current, `rc = 2` miss). |

---

## 2. Enforced negative dialect boundaries (`CC-AC-01`)

Level B fails closed (`rc = 1` on `stderr`, zero output published) on constructs
owned by Level G or Classic Level C:

- **`TRACE`:** Rejected with `PROFILE ... trace is outside Level B`
  (`trace_levelb_fail`).
- **Dynamic or ambient `PARSE`:** `PARSE ARG`, `PARSE PULL`, `PARSE SOURCE`,
  `PARSE VERSION`, `PARSE ... INTO`, `PARSE ... TRIM`, `CASELESS`, dynamic
  `(expr)` patterns, comma multi-templates, and shorthand `PARSE expr tpl` are
  rejected.
- **Multi-dimensional and non-`CLEAR` mutating arrays:** `.T[3, 4]`, `APPEND`,
  `INSERT`, and `REMOVE` are rejected.
- **`<eq>`, concurrency & exits:** `lhs <eq> rhs`, `: task`, `DO PARALLEL`,
  `PUSH`/`QUEUE`/`PULL`, `INTERPRET`, and user compiler exits are rejected.

---

## 3. Legacy C `rxc` defects not reproduced

Like `rxc-g`, `rxc-b` eliminates and regression-tests confirmed legacy C `rxc`
defects rather than copying them:

1. Inlined chained self-attribute method calls corrupting `a1` (`§this`).
2. `ITERATE` crossing `DO ... ON SIGNAL` without `sigpop` handler unwind.
3. Short-circuit `&` / `|` clobbering registers aliased to `expose` call actuals.
4. Counted-`DO` string initializers reading uninitialized float register state.
5. Silent `"comments_hash)"` option-conflict check bypass.
6. Compile-time folding/rejection of checked float/string-to-int narrowing
   (`1.5 as .int`) instead of preserving runtime `SIGNAL CONVERSION_ERROR`.
