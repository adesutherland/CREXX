# Level G conformance and dialect boundaries

<a id="level-g-conformance"></a>

This document records the admitted language profile, dialect boundaries
(`DEC-01`–`DEC-02`), runtime contracts, and intentional divergences from the
transitional C `rxc` compiler for `langtools/compilers/levelg/` (`bin/rxc-g`,
`bin/llgcompiler.rxbin`, and `bin/llgdynamic.rxbin`). See the
[Definitive Compiler Comparison Matrix](../../doc/compiler-comparison-matrix.md)
for cross-compiler comparisons across `rxc-boot`, `rxc-b`, `rxc-g`, `rxc-c`, and
`rxc`.

---

## 1. Admitted Level G profile (`DEC-01`)

| Area | Admitted behaviour and verification boundary |
|---|---|
| **Lexical & options** | UTF-8 source text; Unicode 17.0.0 `XID_Start` / `XID_Continue` identifiers; `/* ... */` nestable block comments plus selectable `#`, `--`, `//` line comments (`#INCOMPATIBLE_OPTIONS` on conflicting comment flags); `numeric_common` (default) / `numeric_classic`; `srcmap` RXPP `@[...]` origin projection; headerless `.crexx` / `.crx` / non-`.rexx` default to Level G. |
| **Types, scalars & `<xxx>` intrinsics** | `.void`, `.boolean`, `.int` (signed 64-bit), `.float` (IEEE-754 binary64, preserving `-0.0`), `.decimal` (arbitrary-precision, `null`/`nan` default), `.string` (codepoint indexing), `.binary` (raw byte buffer with `<blen>`, `<at..*>`, `<packed..*>`, `<sizeof..*>`, `<compare..binary>`), `.object`, user classes, interfaces, `reference .T`, and 1-D / multi-D arrays (`.T[*]`, `.T[n]`, `.T[low to high]`, `.T[d1, d2, ...]`). Polymorphic `<min>`, `<max>`, `<abs>`, `<sign>` (`.int`/`.float`/`.decimal`), `<and>..<rem>`, `<ushr>`, and `<has>` (`(a <and> b) <> 0`) use explicit `<xxx>` syntax with zero hidden compiler overrides on bare `foo(...)` BIF names. |
| **Classes & interfaces** | Automatic 1-based attribute layout; `*: factory` and named factories; `: match` constructors; instance methods; `implements` interface conformance; covariant/interface `rxsig1` dynamic dispatch; property sugar (`obj.prop` / `obj[k]` -> `get` / `set`); `obj.tostring()` coercion; `lhs <eq> rhs` over `.data..ObjectEquatable` (`#EQ_REQUIRES_OBJECT_EQUATABLE`); `<typeof>(x)` (`#LEGACY_TYPEOF_SYNTAX` on bare `typeof(x)`); `initialized(x)`. |
| **Arrays & mutations** | Nested 1-based attribute representation with custom lower-bound offset adjustment, `[0]` extent queries, and contextual `APPEND arr WITH v`, `INSERT arr WITH v AT i`, `REMOVE arr AT i [FOR n \| TO j]`, and `CLEAR arr`. |
| **Control & scoping** | `IF`/`ELSE`, `SELECT`/`WHEN`/`OTHERWISE` (with explicit `SELECT CASE` trap refusal), `DO [LABEL name] ... END [name]` (`TO`/`BY`/`FOR`/`WHILE`/`UNTIL`/`FOREVER`), `LEAVE [label]`, `ITERATE [label]`, `DO ... LEAVE WITH expr ... END` block expressions, mid-body `NUMERIC`, counted-`DO` lexical scope isolation with `#NOT_IN_SAME_SCOPE` warnings, inner-block `refexpire`, non-rebound object-formal receiver sharing, and omitted `EXPOSE` object formal `initialized() = 0`. |
| **Built-in Rexx instructions** | Native `PARSE` (`UPPER`, `LOWER`, `TRIM`, `INTO`, `VAR`, `VALUE`, `ARG`, `PULL`, `SOURCE`, `VERSION` via v1/v2 `parseplan` and `rxparse.cursor`), `PUSH`/`QUEUE`/`PULL`, passive `TRACE` (synthesized `__rxtrace_handler` + `.traceevent` `F`, `C`, `L`, `A`, `V` projection preserving ordinary instruction/frame optimization and omitting folded or overwritten values), `DO ... ON SIGNAL` & `SIGNAL ON/OFF/raise`, and `ADDRESS` (environment selection, `VALUE`, redirects, and `:var` / `:arr[]` / `:stem.` bindings). |
| **Concurrency (`Gate F`)** | `: task` procedures and methods, transferable scalar / `.channelvalue` / concrete `to_channel`+`from_channel` codec validation (`#TASK_NONTRANSFERABLE_TYPE`, `#TASK_NONTRANSFERABLE_RECEIVER`, `#TASK_EXPOSED_ARGUMENT`, `#TASK_REFERENCE_TYPE`), overlapping expression task waves, `DO PARALLEL [USING ...]` (`#PARALLEL_SCOPE_TYPE`, `#PARALLEL_SCOPE_REUSED`, `#PENDING_TASK_RESULT_MUTATION`, `#TASK_NESTED_WAIT`, `#TASK_DYNAMIC_TARGET`, `#TASKWORK_ADAPTER_REQUIRED`), 25-signal abort guard, and 80-byte `RXTB` v1 sealing. |
| **Compiler exits** | Sandboxed Exit Protocol V2 host (`llgexits`) loading `rxcexits.rxbin` and `RXCP_EXIT_MODULE` via `loadmodule` + `rxinvoke`, supporting `describe()`, `pre_process()`, `process()`, hoisted bindings, deduplicated `file_tail` helpers, `{n}` token mapping, and `-x` / `RXCP_DISABLE_EXIT` disablement. |
| **Direct `--run` mode (`DEC-02`)** | `rxc-g --run [--] file [arg ...]` and embedded `llgdynamic` execute validated `crexx.g` LLIR v2 over `llirexecute` + `rxinvoke` + `rxparse` with fuel/frame/value/byte budgets, `.srcmap` diagnostics, and deterministic resource cleanup. |

---

## 2. Enforced negative boundaries

1. **`#ASSEMBLER_ONLY_LEVELB`:** Authored `ASSEMBLER` statements or blocks are
   rejected in Level G user source and in Exit Protocol V2 replacement/helper
   fragments.
2. **`#REGISTER_MAPPING_ONLY_LEVELB`:** Explicit `with register.N[.view]`
   attribute clauses are rejected in Level G source. Pre-compiled Level B
   modules exporting `.attr 0..N` views in RXBIN 009 metadata remain importable
   by Level G consumers.
3. **Dynamic `INTERPRET` (`DEC-02`):** In-language `INTERPRET <string>` belongs
   exclusively to Classic Level C (`rxc-c` / `llrexx`) and is rejected in
   statically typed Level G frames.

---

## 3. Legacy C `rxc` defects deliberately not reproduced

Per `PLAN.md` (`LLCOMP-R1`), transitional C `rxc` is a comparison reference, not
a bug-compatibility target. `rxc-g` fixes and regression-tests the following
confirmed C `rxc` defects:

1. **Chained method call on own attribute (`_attr.m1().m2()`) corrupting `§this`
   (`a1`)** during inlining (`rxcp_inline_bind.c`) — resolved by slot-ID SSA
   inlining in `llirinline`.
2. **`ITERATE` inside `DO ... ON SIGNAL ... END` omitting `sigpop` unwind**
   (`rxcp_emit_flow.c`) — `llgbody` unwinds crossed signal handlers before
   jumping to the loop continuation.
3. **`OP_AND` / `OP_OR` short-circuit call-result register aliasing with
   `expose` call arguments** (`rxcp_emit_reg.c`) — resolved by disjoint SSA
   values and call windows.
4. **Counted `do s = .string("1") to 2` reading uninitialized float register
   components** — `llgbody` coerces loop control expressions through typed
   integer/numeric slots.
5. **`TRACE` failing `#ASSEMBLER_ONLY_LEVELB` in `options levelg`** when
   `Trace.crexx` injects `__rxtrace_handler` — resolved by native `TRACE`
   lowering in `llgbody` + `llgemit`.
6. **Dead conflicting-comment-option check (`"comments_hash)"` typo in
   `rxcp_val_check.c`)** — `llgfront` diagnoses `#INCOMPATIBLE_OPTIONS` on any
   conflicting `comments_*` pair.

---

## 4. Known scope limits in `llgdynamic` (`rxc-g --run`)

- **Concurrency execution in `--run`:** While AOT `rxc-g` seals 80-byte `RXTB`
  v1 barriers for multi-worker `rxtvm`/`rxbvm` task pools, interpreted `: task`
  calls and `DO PARALLEL` waves inside `llgdynamic` execute deterministically
  in-session under the active `llirexecute` fuel and memory ledger (compiled
  external task modules invoked via `rxinvoke` retain their compiled semantics).
- **`procedure_local` exit helper scope:** Like C `rxc`, Exit Protocol V2
  helpers support `file_tail` scope; `procedure_local` helper scope fails closed
  with `#EXIT_BRIDGE_UNSUPPORTED_HELPER_SCOPE`.
- **Direct cross-module raw `gN` global registers in `--run`:** `rxinvoke`
  bridges external compiled callables (procedures, factories, and methods),
  whereas `rxlink` shared-pool global merging applies only to linked AOT
  `.rxbin` images. Direct read/write of an imported external module's raw `gN`
  global register under `rxc-g --run` (`llgdynamic`) fails closed with
  `#DYNAMIC_EXTERNAL_GLOBAL_UNSUPPORTED`; expose a procedure/method accessor for
  interpreted callers.
