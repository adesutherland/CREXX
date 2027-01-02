# Definitive cREXX Compiler Comparison Matrix

<a id="compiler-comparison-matrix"></a>

This document is the authoritative side-by-side reference for cREXX's Release 1
compiler architecture: the Stage-0 ISO C99 seed compiler (`rxc-boot`), the three
promoted pure-Rexx production compilers (`rxc-b`, `rxc-g`, `rxc-c`), the public
multi-dialect dispatcher (`rxc`), and the isolated optional C legacy/editor
target (`rxc-legacy`), followed by a reference summary for the post-Release-1
research dialects (`NetRexx` and `ooRexx`).

For per-compiler command workflows, internals, and conformance rules, consult:

- **Stage-0 Bootstrap (`rxc-boot`):**
  [User guide](../../../compiler/boot/doc/rxc-boot-user-guide.md) ·
  [Architecture](../../../compiler/boot/doc/rxc-boot-architecture.md) ·
  [Conformance](../../../compiler/boot/doc/rxc-boot-conformance.md)
- **Level B (`rxc-b`, `llbcompiler`, `rxc`):**
  [User guide](../levelb/doc/levelb-user-guide.md) ·
  [Architecture](../levelb/doc/levelb-architecture.md) ·
  [Conformance](../levelb/doc/levelb-conformance.md)
- **Level G (`rxc-g`, `llgcompiler`, `llgdynamic`):**
  [User guide](../levelg/doc/levelg-user-guide.md) ·
  [Architecture](../levelg/doc/levelg-architecture.md) ·
  [Conformance](../levelg/doc/levelg-conformance.md)
- **Classic Level C (`rxc-c`, `llrexx`, `llccompiler`, `llcdynamic`):**
  [User guide](../levelc/doc/levelc-user-guide.md) ·
  [Architecture](../levelc/doc/levelc-architecture.md) ·
  [Conformance](../levelc/doc/levelc-conformance.md)

---

## 1. Core 5-Compiler Architecture & Delivery Matrix

| Dimension | `rxc-boot` (Stage-0 Seed) | `rxc-b` (Production Level B) | `rxc-g` (Production Level G) | `rxc-c` & `llrexx` (Production Classic C) | `rxc` Dispatcher & Optional `rxc-legacy` |
|---|---|---|---|---|---|
| **Primary role** | Minimal hand-written Stage-0 bootstrap compiler seeding `library`, `rxfnsl`, `rxlang`, `rxas`, `rxlink`, and `G0` `rxc-b` from raw source | Static, closed systems, runtime-library, and toolchain dialect (`G0 -> G1 == G2` self-hosted) | Extensible general-purpose typed application compiler and `--run` direct IR interpreter | Untyped Classic Rexx compiler, `llrexx` / `--run` direct IR interpreter, and `llcbrowser` host facade | `bin/rxc`: pure-Rexx public multi-dialect CLI router. `rxc-legacy`: opt-in C oracle and `--syntaxhighlight` DSLSH adapter |
| **Source tree owner** | `compiler/boot/` | `langtools/compilers/levelb/` + `common/` | `langtools/compilers/levelg/` + `common/` | `langtools/compilers/levelc/` + `common/` | `langtools/compilers/levelb/rxc.crexx` (`rxc`); `compiler/` (`rxc-legacy`, off by default) |
| **Implementation language** | Hand-written ISO C99 (`6` `.c` files, `1` `.h`) | 100% pure Level B (`options levelb`, `-x`) | 100% pure Level B (`options levelb`, `-x`) | 100% pure Level B (`options levelb`, `-x`) | `rxc`: pure Level B. `rxc-legacy`: C99 + `re2c` + `Lemon` |
| **Parser & lexer technology** | Hand-written byte scanner + recursive-descent parser (zero `lemon`, zero `re2c`, zero `encoding.re`) | Level L `rxlang` (`levelb.rxl`): `LFP1` packed UTF-8 DFA + canonical LR(1) + recursive expression/body binder | Level L `rxlang` (`levelg.rxl`): `LFP1` packed UTF-8 DFA + canonical LR(1) + Exit Protocol V2 token re-parser | Level L `rxlang` (`levelc.rxl`): `LFP1` packed UTF-8 DFA (`dfa.states=16384`) + LR(1) + Classic clause layout (`llcparse`) | `rxc`: scans leading `OPTIONS` / extension and invokes `rxc-{b,g,c}`. `rxc-legacy`: `re2c` + `Lemon` + fixpoint AST walkers |
| **Installed in default SDK?** | Build-tree Stage-0 tool (`bin/rxc-boot` in build dir; not needed at user runtime) | Yes (`bin/rxc-b`, `bin/llbcompiler.rxbin`) | Yes (`bin/rxc-g`, `bin/llgcompiler.rxbin`, `bin/llgdynamic.rxbin`) | Yes (`bin/rxc-c`, `bin/llrexx`, `bin/llccompiler.rxbin`, `bin/llctarget.rxbin`, `bin/llcdynamic.rxbin`, `bin/llcbrowser.rxbin`) | `bin/rxc`: Yes. `rxc-legacy`: Only when `-DCREXX_BUILD_LEGACY_RXC=ON` |
| **Default headerless routing** | Compiles input as Level B (rejects non-B `OPTIONS` / `--level`) | Requires `options levelb` or `--level levelb` (headerless `.crexx`/`.crx` without `--level` belong to G; `.rexx` to C) | Headerless `.crexx`, `.crx`, `.rxpp`, and other non-`.rexx` extensions default to Level G | Headerless `.rexx` defaults to Level C (`options levelc` / `classic` also accepted) | `--level` overrides; else leading `options level{b,g,c}`; else `.rexx` -> `rxc-c`, all others -> `rxc-g` |
| **Direct `--run` / IR interpreter** | No (AOT `.rxas` emitter only) | No (AOT `.rxas` emitter only; infrastructure tools link to `.rxbin` or `rxforge` executables) | **Yes:** `rxc-g --run` (`crexx --run`) and `llgdynamic.rxbin` over `llirexecute` + `rxinvoke` (zero `.rxas`/assembler/linker) | **Yes:** `llrexx`, `rxc-c --run`, `llcdynamic.rxbin`, and `llcbrowser.rxbin` (`LLB1` wire) over `llirexecute` + `rxinvoke` | `rxc --run` fails closed (`rc = 2`) with `ERROR: Use crexx --run to execute a source file` (`rxc-g --run`, `rxc-c --run`, and `llrexx` execute directly) |
| **Import metadata reader** | C `binutils` (`rxbin` + `rxcontract`) + `.rxas` / `-s` header scanner (zero `rxbvml` VM dependency) | Pure-Rexx `llsymbols` / `lltypedimports` over `llbinmeta` (`cReXx009` + `RXM9`/`RXC9`/`RXD9`) + `llcoredecl` + `contracts/*.rxbin` | Pure-Rexx `llsymbols` / `lltypedimports` over `llbinmeta` + `llcoredecl` + `contracts/*.rxbin` (imports B `.attr 0..N` views) | Pure-Rexx `lltypedimports` over `llbinmeta` + `llcoredecl` across ordered `;`-delimited `-i` roots (`--provider`, `--native`) | `rxc` forwards `-i`, `-s`, `-l`, `--no-exe-import`, `--import-rxas` to selected sibling compiler |
| **CLI exit status contract** | `0` ok; `1` stderr compile/IO failure; `2` stderr CLI usage error | `0` ok; `1` stderr compile/IO/publish error; `2` CLI usage error or `--check-project-dependencies` cache miss | `0` ok (or program exit code under `--run`); `1` stderr compile/IO/publish error; `2` usage error or `--check-project-dependencies` miss | `0` ok (or Classic COMMAND status under `--run`); `1` stderr compile/IO/publish error; `2` CLI usage error | Forwards selected compiler's exit status and `stderr` stream |

---

## 2. Language Feature & Runtime Capability Matrix

| Language / Runtime Feature | `rxc-boot` (Stage-0 B) | `rxc-b` (Level B) | `rxc-g` (Level G) | `rxc-c` & `llrexx` (Level C) |
|---|---|---|---|---|
| **Source encoding & identifiers** | UTF-8 validated; 7-bit ASCII keywords/identifiers + permissive UTF-8 bytes (`>= 0x80` and literals/comments) | Strict UTF-8; full Unicode 17.0.0 UAX #31 `XID_Start` / `XID_Continue` identifiers; `\` and `¬` (`U+00AC`) negation | Strict UTF-8; full Unicode 17.0.0 UAX #31 `XID_Start` / `XID_Continue` identifiers; `\` and `¬` (`U+00AC`) negation | Strict UTF-8; Unicode letter categories + `! ? _ @ # $` (no emoji/combining marks); fixed `00–FF` <-> `U+0000–U+00FF` bridge |
| **Static typing & scalars** | Statically typed (`.void`, `.boolean`, `.int`, `.float`, `.decimal`, `.string`, `.binary`, `.object`, classes, interfaces) | Statically typed (same 8 core scalar/top types, nominal classes, interfaces, `reference .T`) | Statically typed (same 8 core scalar/top types, nominal classes, interfaces, `reference .T`) | Dynamically typed Classic `RexxValue` strings + arbitrary-precision numbers in live variable pools |
| **Numeric promotion (`+ - * / % // **`)** | `.decimal` dominates; `.float`/`.string` (or `/` in `numeric_classic`) -> `.float`; `.int`/`.boolean` -> `.int` (`5/2 = 2` in `numeric_common`) | Identical via shared `llscalar` (`numeric_common` default, `numeric_classic` optional; mid-body `NUMERIC`) | Identical via shared `llscalar` (`numeric_common` default, `numeric_classic` optional; mid-body `NUMERIC`) | Classic decimal arithmetic (`DIGITS 9`, `FUZZ 0`, `SCIENTIFIC` default up to `999` digits; dynamic `NUMERIC DIGITS/FUZZ/FORM`) |
| **Arrays & bounds** | 1-D typed arrays (`.T[]`, `.T[*]`, `.T[N]`, `.T[L to H]`, `.T[L to *]`) + 1-D `CLEAR arr` | 1-D typed arrays (locals, formals, returns, stored class attributes) + 1-D `CLEAR arr` (`setattrs arr, 0`) | **1-D & multi-D** typed arrays (`.T[d1, d2, ...]`, custom bounds) + `APPEND`, `INSERT`, `REMOVE`, and `CLEAR` | Untyped Classic stems and compound tails (`stem.`, `stem.i.j`, `DROP stem.`) |
| **Classes, interfaces & attribute layout** | Classes, interfaces, `implements`, factories, `match`, automatic 1-based slots + explicit `with register.N[.view]` | Classes, interfaces, `implements`, factories, `match`, automatic 1-based slots + explicit `with register.N[.view]` | Classes, interfaces, `implements`, factories, `match`, property sugar (`get`/`set`), `tostring()`, **automatic slots only** (imports B register-view classes) | Procedural routines/labels (`PROCEDURE [EXPOSE ...]`), `--routine` packet providers, `--host` facade (no `class` keyword) |
| **Structural equivalence `<eq>`** | Rejected (Level G only) | Rejected (Level G only) | **Supported:** `lhs <eq> rhs` lowers to `lhs.equivalent(right as .object)` over `.data..ObjectEquatable` | Classic `=` (numeric/padded text) and `==` (strict text) |
| **References (`reference` / `dereference`)** | Supported (`reference .T`, `dereference`, `snapshot`, `<refvalid>`, `<refsame>`, `arg expose`) | Supported (with lexical block `refexpire` and `REFERENCE_INVALID` frame-lifetime safety) | Supported (with lexical block `refexpire` and pending-task mutation/reference guards) | Internal runtime uses checked references (`RexxClassicContext`); Classic source uses `PROCEDURE EXPOSE` pool aliasing |
| **Angle-bracket `<xxx>` intrinsics** | `<min>`, `<max>`, `<abs>`, `<sign>`, `<blen>`, `<typeof>`, `<initialized>`, `<refvalid>`, `<sizeof..*>`, `<at..*>`, `<packed..*>`, `<compare..binary>`, `<and>..<rem>`, `<ushr>`, `<has>` | Full locked-down `<xxx>` intrinsic set (zero library import required; polymorphic `<min>/<max>/<abs>/<sign>` across `.int`/`.float`/`.decimal`) | Full locked-down `<xxx>` intrinsic set (identical to Level B, preserving bare `foo(...)` names for overloading/macros) | Not part of Classic syntax; Classic programs call standard BIFs |
| **Ordinary `foo(...)` BIF resolution** | Resolves exclusively to imported `library.rxbin` (`rxfnsb`) or user procedures (zero hidden compiler overrides) | Resolves exclusively to imported `library.rxbin` (`rxfnsb`) or user procedures (`rxlink` can inline eligible `RXI1` capsules) | Resolves exclusively to imported `library.rxbin` / `rxfnsg.rxbin` / user procedures (zero hidden compiler overrides) | All `95` built-ins (`70` Classic + `LOWER`/`UPPER` + `23` Unicode BIFs) bind automatically to `rxfnsc` without `import` |
| **`PARSE` instruction** | Static bootstrap `PARSE [UPPER\|LOWER] VAR` & `VALUE ... WITH` (`0x5001` `PARSEPLAN` v1: targets, `.`, literals, integer cols `n`/`=n`/`+n`/`-n`) | Static bootstrap `PARSE [UPPER\|LOWER] VAR` & `VALUE ... WITH` (`0x5001` `PARSEPLAN` v1; zero runtime library import) | **Full `PARSE`** (`UPPER`, `LOWER`, `TRIM`, `INTO`, `VAR`, `VALUE`, `ARG`, `PULL`, `SOURCE`, `VERSION`, dynamic `(expr)` `0x5002` v2, shorthand) | **Full Classic `PARSE`** (`ARG`, `PULL`, `SOURCE`, `LINEIN`, `VERSION`, `VALUE`, `VAR`, `UPPER`, comma templates, `LCP1` v3 `rxparse.cursor`) |
| **Data queue (`PUSH` / `QUEUE` / `PULL`)** | Rejected (Level G / C only) | Rejected (Level G / C only) | **Supported** natively | **Supported** natively (`QUEUED()` BIF + configured host queue) |
| **Inline `ASSEMBLER`** | **Supported** (`assembler <op> ...` and `assembler do ... end`) | **Supported** (catalogue-checked against `llrxascatalog` before and after register selection) | **Rejected** (`#ASSEMBLER_ONLY_LEVELB`, including inside compiler exit outputs) | **Rejected** (not part of Classic Rexx) |
| **User compiler exits** | Disabled (`-x` always active) | **Rejected / disabled** (Stage-1 closed dialect; exits run on Level G) | **Supported:** in-process Exit Protocol V2 (`llgexits` over `rxinvoke`, `rxcexits.rxbin` / `RXCP_EXIT_MODULE`, `-x` disables) | Not used (Classic grammar handles all Classic keywords natively) |
| **Structured concurrency** | Rejected (Level G only) | Rejected (Level G only; Level B authors the low-level concurrency providers) | **Supported:** `: task` procedures/methods, overlapping task waves, `DO PARALLEL [USING ...]`, 80-byte `RXTB` v1 sealing | Single-activation Classic execution per host invocation (embedders may run independent VM contexts) |
| **`TRACE` & `VALUE()` / `SYMBOL()` reflection** | `TRACE` rejected; `-n`-style `.meta` emitted for local registers | `TRACE` rejected (`PROFILE: trace is outside Level B`); full local `.meta` under `-n` and immediate-caller `.meta` for `rxfnsb.value`/`symbol` under opt | **Passive `TRACE`** (`RESULTS`, `INTERMEDIATES`, `NORMAL`, `OFF`, `TO STDERR/FILE`, synthesized `__rxtrace_handler` + `.traceevent` `F/C/L/A/V`) | **Practical Classic `TRACE`** instruction & `TRACE()` BIF + live pool `VALUE()` / `SYMBOL()` / `SOURCELINE()` |
| **In-language `INTERPRET`** | Rejected | Rejected | **Rejected** (`DEC-02`: static frames prohibit `INTERPRET`; use `rxc-g --run` / `llgdynamic` for whole-source execution) | **Supported** (`LC-I-25`: complete label-free groups in live caller pool/numeric/handler state via `llcdynamic`) |
| **`ADDRESS` host commands** | Environment selection, `ADDRESS VALUE`, and explicit/implicit commands with `:var`, `:arr[]`, `:stem.`, `EXPOSE`, `SANDBOX` | Full typed `ADDRESS` selection, `VALUE` (eliding identity no-op), redirects, and `:var`/`:arr[]`/`:stem.` bindings | Full typed `ADDRESS` selection, `VALUE`, redirects, and `:var`/`:arr[]`/`:stem.` bindings (AOT & `--run`) | Classic `ADDRESS` selection, bare swap, `VALUE`, `WITH INPUT/OUTPUT/ERROR NORMAL/STREAM/STEM`, `:name` bindings, `RXC-LC-IMPLICIT_ADDRESS` warning |

---

## 3. Enforced Negative Dialect Boundaries (`CC-AC-01`)

Each compiler fails closed with a located diagnostic on `stderr` (`rc = 1`) and
publishes zero partial `.rxas` output when handed constructs belonging to
another level:

| Construct / Option | `rxc-boot` & `rxc-b` (Level B) | `rxc-g` (Level G) | `rxc-c` (Level C) |
|---|---|---|---|
| `assembler ...` | Admitted (catalogue-validated) | Rejected: `#ASSEMBLER_ONLY_LEVELB` | Rejected (Classic syntax/command error) |
| `attr = .int with register.0.int` | Admitted (`.attr 0` / register view) | Rejected: `#REGISTER_MAPPING_ONLY_LEVELB` *(importing compiled B `.rxbin` views is admitted)* | Rejected (no `class` syntax) |
| `trace results` / `trace intermediates` | Rejected: `PROFILE ... trace is outside Level B` | Admitted (`.traceevent` + `__rxtrace_handler`) | Admitted (Classic practical `TRACE`) |
| `parse arg a` / `parse pull a` / `parse var s (pat) x` | Rejected (only static `PARSE [UPPER\|LOWER] VAR` and `VALUE ... WITH` admitted in B) | Admitted (`0x5001` v1 & `0x5002` v2 `parseplan` / `rxparse.cursor`) | Admitted (`LCP1` v3 `rxparse.cursor`) |
| `a = .int[3, 4]` / `append arr with 1` | Rejected (1-D arrays + `CLEAR` only in B) | Admitted | Rejected (Classic untyped stems) |
| `lhs <eq> rhs` | Rejected (Level G only) | Admitted (`#EQ_REQUIRES_OBJECT_EQUATABLE` if non-equatable) | Rejected |
| `worker: procedure = .int task` / `do parallel` | Rejected (Level G only) | Admitted (`Gate F` transferable-type & `RXTB` validation) | Rejected |
| `select case x` | Rejected (explicit `SELECT CASE` trap guard preventing silent `case || x` boolean bug) | Rejected (explicit `SELECT CASE` trap guard; use `select x`) | Classic `SELECT` requires empty header (`select; when ...`) |
| `interpret 'x = 1'` | Rejected | Rejected (`DEC-02`) | Admitted (links `llcdynamic.rxbin`) |
| User compiler exit token (`fsay`, `msay`) | Rejected (`-x` closed Stage-1 grammar) | Admitted when exits enabled (`-x` disables) | Not applicable |

---

## 4. Single-Owner Optimization & Lowering Split (`#766` / `CC-AC-13`)

cREXX avoids duplicating register allocation and procedure inlining across
multiple text/IR layers:

| Transformation / Pass | `rxc-boot` | `rxc-b` & `rxc-g` (Default; `-n` disables) | `rxc-c` (Default; `-n` disables) | `rxas` (`-O1`/`-O2`; `-n` disables) | `rxlink` (`--no-inline` disables) |
|---|---|---|---|---|---|
| **Source constant & branch folding** | None | `evalintconst` + zero-copy `llirservices..optimise` (`batch` skips rebuild when `changed = 0`) | `llirservices` + Classic packet coalescing & unused `OPTIONS` elision | Pass 1 forward EBB constant/flag/immediate/`checkinit` specialiser | Specialises spliced `RXI1` callees at link sites |
| **Procedure inlining** | None | Bounded 1-gen `llirinline`: call-free tiny leaves (`_cost <= 16` & `sites * cost <= 48`, or 1-site `<= 32`) + 1-site `expose`/`roshare` helpers (`<= 32`); **excludes** 0-formal `.void` calls and multi-BIF helpers | None at source level (single-body multi-entry Classic unit) | Seals eligible intra-module procedures into portable binary `RXI1` `.inline` capsules | Budgeted bottom-up intra- and cross-module `RXI1` call-DAG splicing subject to growth and eligibility checks |
| **Formal parameter borrowing & call ABI** | Standard prologue copies + `setflags` | `llireffects..formalborrows` elides entry `scopy`/`bcopy` on read-only formals; lean direct calls omit redundant `setflags` | Borrows authoritative `reference RexxClassicContext`; coalesces fresh argument packets | Preserves borrowed `a1..aN` partitions and `RXOP_COMPONENT_NATIVE_PAYLOAD` (`bit 128`) lifetimes | Preserves call-window and formal contracts across spliced capsules |
| **`SELECT` jump tables** | Sequential compare/branch | `llireffects..switchplan` lowers `>= 4` constant `.int` `=` or `.string` `==` arms to `.jtable auto` (`jumpi`/`jumps`) | Ordered lazy Classic `WHEN` evaluation | Assembles ACPH hash / dense `.jtable` dispatch tables | Relocates `.jtable` targets across linked modules |
| **Register allocation & DCE** | Direct virtual frame emission | `_direct` target-slot elision + `llrxas..program.finish(0)` identity virtual pass-through (zero redundant text interval scan) | Block-local plain scalar temp reuse + immutable context alias coalescing | Pass 2 13-bit backward component/flag liveness DCE & dead `numsci` strip + Pass 3 5-partition linear-scan `.locals` compactor (preserving `rxforge` SSA) | Optional `--gc-procs` unreachable procedure stripping (`-s` strips debug metadata) |

---

## 5. Post-Release-1 Dialect Reference (`research/` Isolation)

Two additional Rexx-family compilers live strictly inside `research/` (authored
100% in pure Level B over `lib/rxfnsl/` with zero root CMake or production
dependencies):

| Research Dialect | Location & Commands | Key Capabilities on Frontier RXVM / `rxforge` / `rxnano` |
|---|---|---|
| **Level N (`NetRexx`)** | `research/netrexx/` (`rxc-n`, `rxc-n --run`) | UTF-32 codepoint `Rexx`/`String`, `RxConverter` method overloading, `RXG9` `.extends` + `O(1)` `ISTYPE`/`CHECKTYPE`, `options binary` wrapping `IADDW..IMULW`/`ISEXT`/`IUSHR`, 3-instruction `SIGPUSHM..SIGPOPM`, `RXFLAG_HEAP_HANDLE` cyclic GC, `protect` monitors & cooperative `Thread` over `rxfiber` |
| **Level O (`ooRexx`)** | `research/oorexx/` (`rxc-o`, `llorexx`) | Dynamic `.Class` (`METACLASS Class`) metamodel, COW `OoBehaviour` + mixin MRO + 2-way PIC, unboxed scalar `OoRef` fast path + `RXFLAG_HEAP_HANDLE` cyclic `OoHeap` GC & `UNINIT`, cooperative `REPLY` / `~start` / `GUARD WHEN` / `.Alarm` / `.Ticker` over `rxfiber`, same-frontend `INTERPRET`, and zero-`refmake` `rxforge -O2` compilation |
