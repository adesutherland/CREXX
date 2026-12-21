# cRexx Architecture

`crexx` is a custom Rexx-to-bytecode and native-AOT toolchain built around the
`RXAS 1.0` (530-opcode ISA) and `RXBIN 008` contracts. On **10 December 2026**,
Adrian approved the **Release 1 Self-Hosted Pure-Rexx & Simplified C Bootstrap
Architecture** (**Rexx implemented in Rexx**), dividing the system into two
clear layers:

1. **Pure-Rexx Production Compilers & RXAS Toolchain (promoted outside `research/`):**
   - **Language Compilers (`rxc` family):** separate pure-Rexx production
     compilers for **Level B**, **Level G**, and **Level C** built on the
     Level L (`langtools/` + `lib/rxfnsl/`) foundation. Future planned
     **post-Release-1** dialects on this same pure-Rexx foundation are **Level N
     (`NetRexx`)** and **Level O (`ooRexx`)** (Level O dynamic message dispatch
     and concurrency ISA extensions will be coordinated with RXVM when scoped).
   - **Build Driver & Preprocessor:** pure-Rexx `crexx` (`driver/crexx.crexx`,
     `crexx_build_worker.crexx`), `tools/rxbuild/`, and `rxpp`.
   - **RXAS Toolchain & Developer Tools:** pure-Rexx **optimising `rxas`**,
     **`rxlink`**, **`rxdas`**, **`crexx-contract`**, **`rxdb`**, Level L
     **`rxlang`** (`llgenerate`) / **`rxfnsl`**, and **`llperf`** / profiling
     tools — all promoted into production directories outside `research/`
     (default build, ordinary QA, and install work with `research/` absent).
   - **Pure Rexx Policy (no C helper crutches; `~10x` interim budget):**
     compiler and optimising `rxas` passes ship in pure Rexx with **no** C/RXPA
     or LLVM/RXIR acceleration shims. If a C helper speeds up a pass, treat that
     as exposing an algorithmic defect in the Rexx code or a specific weakness
     in Rexx / `rxforge` / `rxvm` to fix at its owner (`~10x` slower than
     comparable native C is acceptable in the meantime).
2. **Native C/C++ Execution/AOT Engines & Simplified Zero-`lemon`/Zero-`re2c` C Bootstrap:**
   - **Execution, AOT & Packaging Engines (`interpreter/ROADMAP.md`):**
     - `rxvm` (`rxbvm` / `rxtvm` + `--jit`) - RXVM Frontier interpreter & automatic LLVM ORC JIT
     - `rxforge` (`crexx --forge [--lean] [--target=wasm32]`) - Zero-LLVM native & WebAssembly/WASI AOT compiler (with pre-forged `librxstdlib_forge.a`)
     - `rxlean` (`librxlean.a`) - Compact static-only VM scaling from VM/370 CMS & MVS/TSO (`ports/single-threaded/`) up to full 6-capability Android & iOS apps (`ports/mobile/`) and WebAssembly (`rxwasm` in `ports/ui-web-wasm/`)
     - `rxcpack` (`cpacker/`) - Serializes `.rxbin` bytes into C byte arrays for `crexx -native` executable packaging, alongside native `platform/`, `rxpa/`, and `binutils/` (`rxbin008`).
   - **Simplified C Bootstrap (`rxc-boot` + `rxas-boot`):** the current C Level B
     compiler and C `rxas` simplify into bootstrap-only **`rxc-boot`** and
     **`rxas-boot`**, used solely to compile and assemble the initial Rexx
     standard library, Level L (`lib/rxfnsl/` and `langtools/`, already
     bootstrapped from Level B), and the Stage-1 pure-Rexx compilers/tools. Both
     use **hand-written C lexers/parsers** with **zero `lemon` and zero `re2c`
     dependencies**, carry **minimal ASCII + permissive UTF-8 high-byte
     pass-through** (no full Unicode classification tables), and require **no C
     bootstrap `rxlink`, `rxdas`, `crexx-contract`, `rxdb`, or profiler**
     (pre-`rxlink` bootstrap stages execute and import multi-file or
     concatenated `RXBIN 008` module streams directly via `rxvm` / `rxbin008`).

`rxpp` is a first-class preprocessor component for `.rxpp` sources. It runs
before `rxc` when the wrapper or a build step asks for preprocessing, but `rxc`
does not run RXPP internally.

The [repository ownership map](../DOCS_MAP.md#source-ownership) separates the
`driver/` implementation of `crexx` from `tools/rxbuild/`, which owns the build-plan
reader, grammar and command. Installed companion CLIs include `crexx-contract`
(currently in C under `contract/`, porting to pure Rexx for Release 1 to export
and compatibility-check deterministic `crexx.operation-contract/1` JSON
artifacts from `.rxbin` modules) and `cpacker/` (`rxcpack`, remaining native C
for `crexx -native` executable packaging). TextTools belongs to
`tools/texttools/`; user demos belong to categorized `examples/`, and pipe
prototypes to `research/pipes/`. Root-level vendor sources live under
`third_party/`; in the current transitional C baseline `third_party/lemon`,
`third_party/re2c`, and `platform/encoding.re` still feed the legacy C scanners
and parsers, and all three retire once `rxc-boot` and `rxas-boot` complete their
hand-written lexer/parser simplification (decoupling
`cmake/CrexxClassicUnicode.cmake` from
`third_party/re2c/include/unicode_categories.re` in favor of vendored
`UnicodeData.txt` / Rexx stages). The VM lifecycle header is
`interpreter/rxvml/rxvm.h`.

Maintained CMS/TSO build recipes belong to `ports/single-threaded`; shared
services use the explicit profiles in `platform/platform_config.h`. The old
S370 Docker/GCCLIB route and its `__CMS__` hooks are retired; they are not part
of the maintained native-platform contract.

Components register their installed native targets and bytecode explicitly.
`stage-product` depends on those selected producers, while provider manifests
name and hash-check their dependency closure. Installation does not harvest the
shared build `bin/` directory. The installed `bin/` layout, native support
archives, RXPP helper and mathematical compatibility aliases are preserved.

The opt-in [single-threaded port](../../ports/single-threaded/README.md) builds
the same compiler with a constrained embedded VM, retaining compiler exits.
It leaves the normal desktop configuration and language contracts intact.
Source buffering accepts sequential streams and retains two scanner sentinels.
The optional [CMS text adapter](../../ports/single-threaded/CMS-TEXT.md) converts
external text before source/header/import lexical analysis and after RXC
assembly emission. It does not change UTF-8 buffers or RXBIN 008. RXC/RXAS
`-E` selects external encoding before opening files. The beta 3 native raw
route uses the shared seven-page codec in the platform layer; `rxlink`, `rxdas`
and the VM accept the same `-E` selector for supported text files. RXBIN and
explicit binary paths stay raw. Read/write/close failures must prevent success.

Native CMS/TSO SDK entry points explicitly disable runtime character conversion.
The platform layer wraps raw native text files with the shared codec and converts
first-party stdout/stderr diagnostics. Binary opens remain raw; sequential text
update modes are rejected before opening. See [the mainframe text guide](../../ports/single-threaded/CMS-TEXT.md).

## Language compiler components

**Release 1 pure-Rexx target vs transitional C baseline:** under Adrian's
2026-12-10 architecture, production compilation for **Level B**, **Level G**,
and **Level C** (plus `crexx-contract`) transitions to separate **pure-Rexx**
executables built on Level L (`langtools/` + `lib/rxfnsl/`) and promoted into
production directories outside `research/`. At cutover, C `rxc-c` and C
`crexx-contract` (`contract/`) retire, and C Level B `rxc` simplifies into
bootstrap-only **`rxc-boot`** (hand-written C lexer/parser, zero `lemon`/`re2c`,
minimal ASCII + permissive UTF-8 pass-through). The subsections below document
the active C compiler baseline (`rxc`, `rxc-c`, `rxclib`) and the enduring
`RXBIN 008` metadata contract preserved across the transition.

In the current C baseline, the C-first extraction provides `rxc-c`, which links `rxcc_lib` from
`rxc_backend_objects` and `rxc_classic_objects`. The backend's validation,
optimizer, flow analysis, register allocation and emitter are compiled once
per build configuration. The standalone closure excludes the B/G parser,
task mapper and typed exit host. `rxc` and the existing `rxclib` compatibility
API also link `rxc_typed_objects`; desktop editor services remain there until
the pure-Rexx frontend/DSLSH cutover.

Shared code and C use checked stable identities in `compiler/rxcp_tokens.h`.
The typed grammar build verifies its generated table against that header;
building C alone needs only the options and C parser generators. Metadata
imports use the independent binutils `rxcontract` reader and a separate
`rxcp_contract` AST adapter without generating B source, while the installed
`contract/` CLI (`crexx-contract`) exports and compatibility-checks deterministic
`crexx.operation-contract/1` JSON from `.rxbin` modules. The
[metadata conformance boundary](../../compiler/docs/metadata_conformance.md)
documents admitted B/G/provider contract fields, failure, ownership and versions.
Both generated optional type fields and older authored
RXAS literal defaults are retained. A C-only source import uses its owning
typed compiler outside the C process to materialize RXAS contracts, with
argument-vector execution and private temporary files. Install/stage the
ordinary `rxc` alongside `rxc-c` for typed source imports and editor service.

`compiler/rxcc.h` exposes an internal exact-length frontend request API.
`rxcc_parse()` returns an owned parsed/mapped unit, status and diagnostics;
`rxcc_destroy()` releases source, trees, import records and request state.
`rxcc_status()==0` describes frontend success, before ordinary backend semantic
validation/emission. It is not an in-process source-to-RXBIN service or Classic
INTERPRET. Malformed source, concurrent live units and teardown after backend
import failure have focused tests. Concurrent embedded compilation remains
outside this phase.

## Level L and experimental compilers

`langtools/` owns Level L itself: the `rxlang` command, callable `llgenerate` service,
specification frontend, bootstrap and generic RXAS/metadata/file-output helpers.
`lib/rxfnsl/` owns SDK implementation, optional analysis/execution/RXAS packages
and required Unicode build inputs.
All Level L guides/examples and independent library tests live in `langtools/`.
The SDK has no dependency on a source-language compiler or the Level L command.
`rxfnsl.rxbin` is the SDK; `rxlanglib.rxbin` is the tool service package.
Optional `rxfnsl-analysis`, `rxfnsl-rxas` and `rxfnsl-execute` images have
separate build/link selections. The first supplies neutral graph/effect/proof
services, the second canonical instruction records and checked allocation,
and the third bounded IR execution through trusted runtime handlers. They do
not enter grammar bootstrap or static application targets. Source-language
policy and runtime algorithms stay in their existing owners; see the public
[IR guide](../../langtools/doc/ir-design.md) and
[execution prototype](../../langtools/doc/execute-design.md).
`stage-l-libraries` prepares all four SDK images for normal installation;
optional refers to import/link/runtime selection. The individual `rxfnsl`
target and grammar bootstrap retain their core/library closure.

Production `langtools/` (`rxlang`, `llgenerate`, `llperf`) and `lib/rxfnsl/`
are already self-bootstrapped from Level B as active `stage-product` components
and form the **Release 1 Pure-Rexx Toolchain & Optimisation Foundation** (see
the [toolchain plan](../../research/level-l/toolchain/PLAN.md)). Under Adrian's
**10 December 2026 Pure Rexx Policy**, the optimising **`rxas`**, **`rxlink`**,
**`rxdas`**, **`crexx-contract`**, **`rxdb`**, and profiling tools all ship in
**pure Rexx** promoted outside `research/`, and the earlier static LLVM/RXIR
RXPA optimizer-provider track is **retired**. Do not ship C/RXPA or LLVM/RXIR
acceleration shims for compiler or optimising `rxas` passes: if a C helper
speeds up a pass, treat that as exposing an algorithmic defect in the Rexx code
or a specific weakness in Rexx / `rxforge` / `rxvm` to fix at its owner (`~10x`
slower than comparable native C is acceptable in the interim). Language, VM and
codec contracts retain their existing owners.

The shared `llast` result owns its original bytes and field records. Original
text fields retain checked source spans and materialize owned strings on read;
changed or synthetic fields own their `settext` values. Captured UTF-8 is still
validated during construction with a span-sized temporary conversion. Unchanged
reconstruction carries spans into its own source copy. Semantic field values
remain distinct from the original ranges used for provenance and diagnostics.

The pure-Rexx compilers currently being developed in
`research/level-l/compilers/` form the basis of the Release 1 production
compiler suite and promote into production directories outside `research/` as
their milestones complete (because default builds, ordinary QA, and installs
must work with `research/` absent). Classic C owns an
independent frontend, semantic family, RXAS selector, service and main. Level G
uses `typed/`, the common typed B/G core, and proper pure-Rexx Level B joins C
and G as a Release 1 production deliverable (with **Level N (`NetRexx`)** and
**Level O (`ooRexx`)** planned as **post-Release-1** pure-Rexx dialects on the
same foundation, coordinating Level O dynamic message dispatch/concurrency ISA
extensions with RXVM when scoped). Shared Level L IR, transformations, writer
and tool utilities remain language-neutral; there is no common
language-dispatch main. Compiler algorithms are pure Rexx; `rxc-boot` and
`rxas-boot` build the Stage 0/1 seed via link-free `rxvm`/`rxbin008` loading and
are absent from user compilation requests.

`stage-product` already includes `stage-l-libraries` and `stage-l-tools`. While
individual compiler slices remain in `research/level-l/compilers/` prior to
their production promotion, they use `CREXX_BUILD_RESEARCH_COMPILERS=ON`,
optional selection through `CREXX_RESEARCH_LANGUAGES=C` or `G`, and
`stage-research-compilers` (`ResearchCompilers` install component, selected in
normal CI). Once promoted to production directories for Release 1, the pure-Rexx
B, G, and C compilers and pure-Rexx RXAS toolchain become standard
`stage-product` targets.
See [tool documentation](../../langtools/README.md), the
[compiler architecture](../../research/level-l/compilers/doc/levelc-architecture.md)
and [programme plan](../../research/level-l/PLAN.md).

## Remaining compiler separation proposal

The [B/C/G compiler split proposal](../../compiler/docs/compiler_frontend_split_proposal.md)
is a source-grounded architecture review dated 2026-10-08, with the
[COMP-PIPE-01 plan](../ROADMAP.md#compiler-profiles-and-low-latency-compilation--comp-pipe-01)
owning implementation acceptance. Under Adrian's **2026-12-10 Release 1
decision**, its language-level separation delivers as separate **pure-Rexx**
Level B, Level G, and Level C compilers over shared Level L IR/optimisation/emission
(rather than maintaining three permanent C production compilers), while C
simplifies to bootstrap-only `rxc-boot` and `rxas-boot` (retiring C `rxc-c` on
cutover).
It defines B's bootstrap/infrastructure role, G's application/extension role,
and C's Classic runtime mapping, including a reusable same-frontend compilation
service for future `INTERPRET`. G exits may be implemented in B but must emit G
source. All stored B class attributes require explicit mappings; authored G
classes use automatic layout only, while still importing B layouts.

Fast no-opt compilation and physically lite constrained-host execution remain
distinct concerns. Mandatory constant evaluation, semantic lowering, ownership
and metadata remain in all profiles. The 24-bit CMS/C89 target runs standalone
stages separately over `rxlean`/`rxvm` (plus optional compact `rxc-boot` /
`rxas-boot`) rather than holding compiler, assembler and VM concurrently in
memory. Remaining B/G capability boundaries, low-latency handoff modes, and
`INTERPRET` activation/lifetime work retain their explicit `COMP-PIPE-01`
decision gates.

## The Compilation Pipeline

**Bootstrap vs self-hosted production flow (approved 2026-12-10):**
- **Stage 0 (Simplified C Bootstrap):** hand-written zero-`lemon` / zero-`re2c`
  C **`rxc-boot`** and **`rxas-boot`** (minimal ASCII + permissive UTF-8
  high-byte pass-through) compile and assemble the core Rexx runtime libraries,
  Level L (`lib/rxfnsl/` and `langtools/`), and the Stage-1 pure-Rexx compilers
  and tools. Because there is **no C bootstrap `rxlink`, `rxdas`,
  `crexx-contract`, `rxdb`, or profiler**, pre-`rxlink` bootstrap stages execute
  and import multi-file or concatenated `RXBIN 008` module streams directly via
  `rxvm` / `rxbin008`.
- **Production Self-Hosted Pipeline:** pure-Rexx `rxpp` (optional) -> pure-Rexx
  Level B / G / C compiler (using `rxlang`/`llast` frontends and Level L
  IR/optimisation/emission) -> pure-Rexx optimising `rxas` -> pure-Rexx `rxlink`
  (optional, with companion pure-Rexx `rxdas`, `crexx-contract`, `rxdb`, and
  `llperf`) -> native C/C++ execution, AOT, or packaging (`rxvm`, `rxforge`,
  `rxlean`, `rxcpack`).

The numbered stages below document the pipeline contracts alongside the current
transitional C compiler in `compiler/`, the C99 bootstrap assembler in
`assembler/` and the Rexx toolchain in `langtools/` and `lib/rxfnsl/`.

0. **RXPP Preprocessor (optional, `rxpp` — porting to pure Rexx for Release 1)**
   - Lives in the root `preprocessor/` component (currently building `rxpp` plus
     its transitional native `precomp` helper, migrating to pure Rexx for
     Release 1).
   - Expands `.rxpp` macro/directive source into generated CREXX source.
   - Emits `options ... srcmap` and raw `@` source-map markers by default so
     `rxc` diagnostics and source-step metadata can point back to the original
     `.rxpp` file. `##CFLAG nosrcmap` is the explicit legacy escape hatch for
     plain generated CREXX.

The installed `rxas`, `rxlink`, `rxdas` and `crexx-contract` commands
are Level B programs in [langtools](../../langtools/). Stage 0 uses the
hand-written C99 `rxaslib` for compiler imports and `rxas-boot` for seed
assembly. It loads the unlinked Rexx linker directly on `rxbvm`. Stage 1
uses private packages under `stage0/`. The product rebuilds the libraries
with the Rexx assembler and linker. See the [staged build guide](../books/crexx_programming_guide/Building_cRexx.md#bootstrapping-without-installed-crexx-tools).
The remaining generated C scanner and parser dependencies belong to the
source compiler. Its planned replacement is a separate migration.

1. **Lexical Analysis (Current C `re2c` -> Hand-Written C `rxc-boot`/`rxas-boot` & Pure-Rexx Level L)**
   - In the current transitional C baseline, `re2c` generates scanners from `.re`
     rules (e.g., `compiler/rxcpbscn.re` and
     `platform/encoding.re`), converting raw source text into `Token` structs.
   - Under the 2026-12-10 Release 1 architecture, `third_party/re2c` and
     `platform/encoding.re` are retired: `rxc-boot` and `rxas-boot` use small
     hand-written C lexers with minimal ASCII + permissive UTF-8 high-byte
     pass-through, while production B/G/C compilers and RXAS tools lex in pure
     Rexx via `langtools/` (`rxlang`) and enforce strict Unicode classes through
     Rexx Unicode libraries.

2. **Parsing (Current C `Lemon` -> Hand-Written C `rxc-boot`/`rxas-boot` & Pure-Rexx Level L)**
   - In the current transitional C baseline, `Lemon` parses the token stream
     using `.y` grammars (e.g., `compiler/rxcpbgmr.y` and `compiler/rxcpopgr.y`)
     into an Abstract Syntax Tree (AST).
   - Under the 2026-12-10 Release 1 architecture, `third_party/lemon` is
     retired: `rxc-boot` and `rxas-boot` use hand-written C parsers, while
     production compilers use pure-Rexx Level L (`rxlang`/`llgenerate`) parsers
     producing `llast` / Level L IR.
   - `DO ... END` is overloaded: statement-leading `DO` remains the normal grouped/loop form, while expression-position `DO ... END` becomes `BLOCK_EXPR`. The grammar resolves the command-start ambiguity by routing top-level command expressions through a restricted `command_expression` spine while leaving the general expression grammar free to accept block expressions.

3. **AST (Abstract Syntax Tree) & Compiler Exits**
   - The primary data structure bridging the parser and the code emitter.
   - Built using a hierarchical structure of `ASTNode` C structs that capture operations, scopes, typing, and tree associations.
   - Standard comparison operators (`=`, `<>`, `>`, `<`, `>=`, `<=`) retain loose Rexx comparison semantics for string-targeted operands. The compiler emits the `r*` opcode family (`req`, `rne`, `rgt`, `rlt`, `rgte`, `rlte`), and the VM compares numerically only when both runtime string forms parse as numbers; otherwise it performs blank-padded string comparison. This prevents dynamic nonnumeric text such as `"a" > 1` from raising `CONVERSION_ERROR`.
   - String comparison operators (`==`, `>>`, `<<`, `>>=`, `<<=`) are carried as a distinct `OP_COMPARE_S_*` family. During type validation both operands are retargeted to `TP_STRING`, but the optimiser still preserves intrinsic numeric constant types long enough to stringify from value rather than source spelling. That keeps folded behaviour aligned with runtime cases like `01 == 1`.
   - Inline cloning must preserve the callee scope's numeric context when it builds replacement scopes. Without that, folded float/decimal string comparisons can silently drift from runtime behaviour under local `NUMERIC DIGITS` / `FORM` / `CASE` settings.
   - Numeric constants have separate typed and display representations.
     Folding and constant propagation must retain integer/Boolean payloads and `ASTNode.float_value` without
     reparsing contextual `node_string` (float display caps at `DBL_DIG`). RXAS
     emission of typed float constants uses 17 significant digits to round-trip
     binary64; raw unoptimized literals retain their original numeric spelling.
     `update_string()` and effective-string comparisons keep the existing
     numeric display context. The `float_constant_folding_contract` regression
     covers B/G, compiler/assembler modes, both supported concrete VMs, and
     source/RXAS/RXBIN imports through linked shared-pool images.
     Typed cross-conversions use checked VM rules and the selected decimal
     provider (`decimalFromDouble`, currently 16 significant digits), rather
     than display text. Fractional float-to-int casts fail without tolerance;
     explicit `as` casts execute before consumer promotion, including SAY.
     Typed NaN comparisons are unordered. Unary float negation uses multiply
     by -1 to preserve signed zero. Folding uses the same multiplication, with
     a volatile multiplier to retain NaN sign/payload/quieting under host C
     optimization. Literal folding admits binary64 subnormals
     accepted by RXAS without changing strict text conversion policy.
     Non-finite float operands/inline fields use the RXAS `inf`/`nan` family
     with exact NaN bits when required. `numeric_constant_contract` covers
     these boundaries, rejection, imports and disassembler round trips.
   - Expression-level control flow is supported through `BLOCK_EXPR` (`DO ... END` used as an expression) and `LEAVE_WITH` (`LEAVE WITH expr`). The `association` pointer links each `LEAVE_WITH` back to its owning `BLOCK_EXPR`, similar to how loop `LEAVE` / `ITERATE` link to `DO`.
   - Contains the **Exit Bridge Framework** (`rxcp_exit.c`), which intercepts unrecognized `IMPLICIT_CMD` nodes, invokes user-provided `rxplugin` macros to generate replacement source code, parses the interpolated strings (preserving literal quotes), and surgically grafts the resulting AST back into the main tree without violating return-type constraints. Compiler-exit dispatch is keyed by the first source token in the instruction, not by the first marshalled AST node; this matters for command-position member calls such as `x.add(...)`, whose AST node token is the member name but whose command head is `x`. A non-implicit exit that returns `REJECT` falls through to the certified implicit ADDRESS exit; `ERROR` remains a compiler error.
   - **Implicit Main Argument Bridge**: when the compiler synthesizes the file-level `main()` wrapper, that procedure is marked `is_implicit_main`. Later typing and emission use that marker to interpret `arg[]` / `arg[n]` access against the hidden command-line `.string[]` that the VM already passes to `main`. Ordinary procedures still use normal vararg semantics, and explicit zero-argument `main()` does not gain accidental source-level visibility of the hidden VM argv payload.
   - **Exit Fragment Scope Lifecycle**: replacement fragments from exits are parsed and structurally normalized before grafting, but any new lexical block scopes created by structured replacements are finalized later during symbol structuring/build. Nested `DO` / `IF` / `INSTRUCTIONS` emitted by exits are therefore a supported shape, and debug validation is staged after that scope rebuild so the validator sees the stabilized tree rather than the transient pre-scope fragment form.
   - **Expose and Initializer Mechanics**: Implements automatic scope resolution that allows `namespace ... expose` global variables to implicitly bind into local `PROCEDURE` scopes. Procedure-level `name: procedure [= .type] expose var ...` remains the local form for selected private module state shared by specific procedures. `name: initialiser [expose var ...]` creates a private zero-argument `.void` lifecycle procedure. Multiple initializers are retained in declaration order; the compiler rejects calls to them, namespace exposure, arguments, and returned values, then emits dedicated `.initializer` metadata.
   - **Automatic Register Allocation**: Within `rxcp_val_sym.c` (Step 3 - Pass 3), the compiler walks the AST (`build_symbols_walker`) to identify explicit `NODE_REGISTER` allocations via the `with register.N[.view]` clause on class attributes. `register.0` is the source-level convention for a typed view of the containing value itself; `register.1` and above are one-based child attribute slots. `register.0` and duplicate typed views of the same physical `register.N` slot are complex attributes: ordinary emitted reads copy the linked physical payload view into a local register before expression manipulation, and writes copy the selected payload view back through the physical slot. A bounded packed or encoded binary-memory operation is the narrow exception: exact `register.0.binary` storage is passed directly as the operation's receiver, while a child binary attribute may be linked only until that one operation consumes it. This compiler-managed borrow cannot escape, and ordinary binary-value reads still detach with `bcopy`. The compiler does not copy status flags as hidden cache maintenance for these typed views; runtime classes such as `RexxValue` own their library/user flag protocol explicitly. Register flag views are direct masked status-word views, with VM/compiler/readable partitions validated as read-only source views and writable source partitions lowered through `setflags` (`setflags rDst,rSrc,mask`). The compiler automatically maps any remaining unmapped attributes of a class to unused VM registers (`r1`, `r2`, etc.) by synthesizing implicit `NODE_REGISTER` AST nodes. For normal classes, prefer this implicit allocation and keep callers on factories/methods; explicit `with register...` mappings should be reserved for genuine physical interop where a fixed layout is required.

4. **Emitter (IR -> Assembly)**
   - AST walkers (e.g., `rxcp_ast_walk.c`, `rxcp_emit_*.c`) traverse the tree.
   - Outputs intermediate string fragments representing the `rxas` Assembly instructions.
   - Direct calls inside a canonical `UNTIL` end-check use a contiguous
     register window separate from caller-owned symbols. That check executes
     on a loop back edge, so a captured control value must survive the call
     for the next iteration. Other calls retain the ordinary register-affinity
     selection and argument marshalling.
   - Indexed class attributes reserve their receiver/property helpers before
     allocating index expressions, because emission links the receiver first.
     Multidimensional accesses also reserve the linked intermediate before later
     indices. Nested call results and argument windows cannot reuse that live
     storage; ordinary one-dimensional local arrays keep their existing path.
     `array_index_live_receiver` checks values, once-only effects and structural
     lifetime separation without fixed register snapshots.
   - Short-circuit `AND`/`OR` result-register donation checks each operand's
     cleanup lifetime independently. A linked left attribute must remain live
     through cleanup without preventing a computed right operand from receiving
     the shared result register. `short_circuit_linked_left` covers both truth
     paths, skipped side effects, and subsequent attribute reads in opt/noopt.
   - Structured exits copy the cleanup of already-live ancestor `IF` conditions
     before branching past their normal end. The crossed child distinguishes
     an entered THEN/ELSE branch from a condition still being evaluated. This
     keeps register reuse safe after ITERATE while preserving scalar-accessor
     inlining. A BLOCK_EXPR return crossing an IF body reserves its result
     before condition/helper allocation, so the copied value survives unlinking.
     Direct final packed-load donation remains supported. The target loop/block
     remains governed by its existing cleanup
     contract; see `compiler/docs/emitter_architecture.md` and the permanent
     `iterate_condition_cleanup` RXC/RXAS opt/noopt matrix.
   - The optimiser performs opportunity-based AST inlining before emission. A
     callable may be structurally available for inlining, but each call site is
     still validated against the supported rewrite shapes. The release slice
     uses a 300 AST-node body cutoff as a profitability and metadata-size
     policy, not as a semantic safety boundary. Unsupported semantic gates
     still fail closed, including procedure-level `expose`, assembler aliasing,
     dynamic-index varargs, receiver/copyback shapes without proof, and
     interface/member dispatch that cannot be proved monomorphic. When a
     right-hand eager-operator call is inlineable but the left operand is
     already a computed value, the inliner rewrites the whole operator to a
     `BLOCK_EXPR`: first capture the left operand in a compiler temp, then
     `LEAVE WITH temp <op> call(...)`. The next fixed-point pass can inline
     the call with a stable left operand, avoiding BLOCK_EXPR result-register
     aliasing without giving up the inline opportunity.
   - Inlining is implemented as AST tree surgery, not textual substitution.
     Explicit caller callable provenance remains authoritative through nested
     lexical blocks when capturing actuals. Reserved instance lookup follows
     those lexical scopes before considering a generated foreign callee scope,
     preserving method/factory expansion and once-only caller-field reads.
     The cloned body must preserve callee-local scopes, remap symbols, bind
     arguments exactly as a real call would, preserve source/debug metadata,
     and leave the downstream emitter with an ordinary validated tree. This is
     why new inline cases are opened by specific parent/operand shape instead
     of by globally deciding that a callable is "always inlineable".
     Statement-position return rewrites preserve two conversion boundaries:
     the expression becomes the callee's declared return type, then that result
     becomes the caller's target type. These assignments are built after final
     type validation, so the inliner sets their target types explicitly. When
     both conversions are needed, a temporary with the declared return type
     preserves the intermediate result and any conversion error before receiver
     copyback. Nested block expressions retain their caller conversion as well.
   - A real method call binds the receiver value directly as `a1`. The inliner
     may therefore place a proved direct-object receiver in that same storage.
     For a nested call on the enclosing method's direct `§this`, the current
     summary proof admits arbitrary internal branches and calls, plus
     fallthrough, when there is no more than one explicit return. Already-proved
     receiver aliases are remapped or retained through later clone passes.
     Multiple explicit returns keep the materialise/copyback path because the
     summary does not yet prove receiver-owned attribute-link balance on every
     rewritten exit. Computed receivers, class attributes, reference arguments
     and flow-substituted receivers also retain their evaluate-once/copyback
     paths. This is a per-site ownership proof, not a general `§this` shortcut.
     Exact scalar accessors add two bounded optimizations to that rule. A
     single direct final packed load may donate its register to the surrounding
     `BLOCK_EXPR` and fall through to the next block-end label. The ordinary
     method-entry initialization check may be omitted only for a direct factory
     receiver or a non-aliased local with one dominating factory binding;
     arguments, replacement writes, aliases, labels and dynamic `SIGNAL`
     retain `checkinit`.
   - Cross-file inlining uses compiler-owned `META_INLINE` payloads alongside
     normal callable metadata. The current `I6`/`I7` payloads begin with a versioned
     callable summary containing formal read/write/escape and exact-shape
     facts, result/control/context facts, and structural cost. The reader
     reconstructs those facts from the body and checks the result shape against
     the separately parsed callable declaration. Only exact agreement opens the
     imported template and summary-backed binding; older, missing, malformed,
     or mismatched summaries retain the ordinary call. This is an evidence
     gate, not a permanent exclusion: when a currently closed transformation
     gains a complete mathematical proof and regression coverage, open that
     case narrowly rather than leaving the conservative fallback in place.
     Import attachment also distinguishes the explicit callable from any
     compiler-created implicit `main`; class-factory evidence is attached to
     the synthesized `FACTORY` contract node rather than its semantically
     different generic registry procedure.
     Libraries preserve this metadata for downstream `rxc` optimisation; final
     linked images strip it by default.
     This is an annotated compiler-IR transport, not an RXAS proof input.
     Summary reconstruction uses the transported AST, including its symbol-use
     annotations; it does not verify equivalence to the executable procedure.
     A stale template can therefore disagree with a separately edited body.
   - Suitable `SELECT` and equality ladders are lowered through a dedicated
     dispatch AST to RXAS packed jump tables. Eligibility, semantic gates,
     profitability thresholds, and regression invariants are documented in
     [RXC_DISPATCH_OPTIMIZATION.md](RXC_DISPATCH_OPTIMIZATION.md).

5. **Assembler (`rxas` — Pure-Rexx Optimising Production Assembler & C `rxas-boot`)**
   - Parses generated `RXAS 1.0` assembly instructions. In bootstrap Stage 0,
     C **`rxas-boot`** uses a hand-written zero-`lemon`/zero-`re2c` parser (with
     minimal ASCII + permissive UTF-8 pass-through) to emit unlinked `RXBIN 008`
     modules directly; in production, pure-Rexx **optimising `rxas`** owns both
     assembly and RXAS-level optimisation (under the Pure Rexx policy, with no
     C/RXPA or LLVM/RXIR helper shims).
   - Applies bounded local peephole cleanup, whole-procedure CFG, component
     SSA/graph, alias/storage, signal and observation proofs before emission.
     These analyses consume the assembly and shared opcode-semantics tables;
     they do not consume RXC's callable summaries or ASTs. Inlining in the
     compiler expands the caller body seen by this procedure-level analysis.
   - Translates human-readable IR assembly into packed binary format (`RXBIN 008` bytecode).
   - Validates `.initializer` metadata against its local `.void`, zero-argument
     bytecode procedure (`META_INITIALIZER` in `RXBIN 008`).
   - Generates the final executable `.rxbin` bytecode module.

6. **Linker (`rxlink`, optional — Pure Rexx in Release 1; no C bootstrap linker)**
   - Combines one or more `.rxbin` modules into a single six-section `RXBIN 008` (`cReXx008`) container with one module-directory entry per selected module, shared constant and canonical metadata storage, and one rebuilt image-wide semantic graph (rather than separate on-disk shared-pool and module record streams).
   - Has **no C bootstrap version** (alongside `rxdas`, `crexx-contract`, `rxdb`, and profiling tools, all of which ship in pure Rexx): bootstrap stages before pure-Rexx `rxlink` is built execute and import multi-file or concatenated `RXBIN 008` module streams directly via `rxvm` / `rxbin008`.
   - Resolves imports and interface-provider relationships up front, while preserving the module boundaries needed by the VM loader.
   - Remaps and preserves ordered initializer metadata without turning the
     private lifecycle procedures into exports.
   - Can strip source-level debug metadata (`META_SOURCE_STEP` and `META_TRACE_EVENT`) for smaller deployable artifacts without removing runtime contract metadata.
   - Feeds downstream packaging and contract tools: native C `cpacker/` (`rxcpack`) serializes linked `.rxbin` bytes into C arrays for `crexx -native` executable packaging, and pure-Rexx `crexx-contract` (replacing transitional C `contract/`) exports and checks `crexx.operation-contract/1` JSON contracts.

7. **Execution & AOT Engines (`rxvm`, `rxforge`, `rxlean` — Native C/C++)**
   - `rxvm` (alongside static `rxlean` and AOT `rxforge`) reads and executes or translates `RXBIN 008` bytecode, including direct multi-file or concatenated `RXBIN 008` module streams during link-free bootstrap stages.
   - Modules are loaded via `rxldmod` / `rxbin008`.
   - Provider resolution and linking precede execution-image preparation;
     `rxvm_initialize()` then advances each mutable module overlay through its
     once-only initializer state before `main` or a public call can enter it.
   - The interpreter execution loop happens inside `rxvm_run` (e.g., in `rxvmmain.c` / `rxvmintp.c`).

The [2026-09-18 optimization-boundary audit](../planning/release-1/optimization-boundary-audit-2026-09-18.md)
maps every optimization stage and the cross-tool trust surfaces. The RXAS
entry-argument alias defect has a published shared-SSA repair in `f7a8b08c1`.
Adrian accepted imported inline templates as an RXC-only concern and accepted
the documented RXAS status-bit assertion semantics on 2026-09-18. Preserve the
structured RXC AST-rewrite support, including its Level C role. The architecture
above describes ownership, not a general optimizer soundness claim. The
[maintainability/fusion proposal](../planning/release-1/optimization-maintainability-and-fusion-ownership.md)
records the remaining unapproved structural and instruction-ownership changes.

## Text, UTF-8, and Binary Data

In normal UTF builds, `.string` register data is stored as UTF-8 bytes while
the VM exposes character operations as codepoint operations. A VM `value`
tracks `string_length` as the byte length and, in UTF builds, also tracks
`string_chars`. The UTF VM may privately cache one byte/codepoint lookup pair
(`string_cache_byte_pos` and `string_cache_char_pos`), but that cache is not
RXAS-visible value state and is never copied, traced, or modelled by flow
analysis. Instructions such as `strlen`, indexed `strchar`, explicit
`substring destination,source,start,length`, `strpos`, `appendchar`,
`fndblnk`, and `fndnblnk` operate in codepoint space and use helpers such as
`string_cache_seek_char()`, `string_slice_at()`, and `string_concat_char()` to
walk or synthesize the underlying UTF-8 bytes. Some scan paths have ASCII fast
paths when byte length and codepoint count match. These string instructions
assume valid UTF-8 in the register payload. NUTF8 builds collapse this model
back to byte positions and byte lengths without private UTF cache fields.

Numeric-to-string promotion opcodes such as `itos`, `btos`, `ftos`, and `dtos`
may mutate the target VM value to materialize its string representation. That is
valid even when the target register is linked to caller-visible storage, such as
a class attribute, because this is representation materialization rather than a
source-level assignment. The compiler must therefore emit normal type promotion
for linked expression values too. The VM does not currently set or consume a
"string representation is valid" cache flag, and the compiler does not reuse a
previously materialized string form across multiple uses; this remains a
potential performance improvement rather than current behaviour.

Hex and binary suffixed source strings now split by decoded byte content.
`ast_fstr()` validates the hex or binary digit syntax and decodes the bytes.
`ast_fstr_chain()` handles adjacent string literal tokens separated by a
physical line break, joining the raw chunk bodies before normal decoding; only
the final chunk may carry an `x` or `b` suffix, and the line break contributes no
byte or character.
When the decoded span is valid UTF-8, the literal remains a `STRING` AST node
and follows the normal escaped RXAS string path. When the decoded span is not
valid UTF-8, the literal becomes a `BINARY` AST node with canonical `0x...`
RXAS text. That keeps arbitrary bytes out of string-only character opcodes:
using such a byte literal in a text context is rejected as `CANNOT_CAST_BINARY`,
while assigning it to `.binary`, or writing `literal as .binary`, emits an RXAS
binary load. A first untyped assignment such as `x = 'ffff'x` is deliberately
treated as a text context, so invalid UTF-8 byte literals do not silently infer
`.binary`. Ordinary strings can still be converted to `.binary`; the conversion
stores the exact current UTF-8 byte sequence with no normalization. Constant
strings in an explicitly binary target may be folded into a binary load, and
runtime string expressions use the VM `stobin` instruction. The reverse
conversion is explicit-only: `.binary as .string` validates the bytes as UTF-8.
Valid constant binary values may be folded back into string literals, while
invalid constant binary-to-string casts are rejected as `CANNOT_CAST_BINARY` and
invalid runtime binary values raise `UNICODE_ERROR` through `bintos`.

`.binary` is present in the Level B surface and compiler metadata as
`TP_BINARY`. The VM `value` has separate `binary_value`, `binary_length`, and
`binary_buffer_length` slots. Socket and file byte operations use them
(`socksendb`, `sockrecvb`,
`freadb`, `fwriteb`), and native payloads reuse it with
`rxvm_native_payload_ops`. The VM has shared binary buffer helpers for
reserve/set/append/concat/slice operations. `GETBYTE` reads a zero-based byte
index and returns `-1` when the requested byte is outside the current binary
length. `BSLICE destination,source,start,length` uses an explicit zero-based
byte start and does not mutate its source. `FREADB` and socket binary receive reuse the binary buffer growth
machinery instead of reallocating to exact byte counts.

At the Level B source surface, `||` is byte concatenation when either operand is
`.binary`; the compiler targets both operands as `.binary` and emits `bconcat`.
This means a string operand in a binary concat is converted to its exact UTF-8
bytes with `stobin`, while binary bytes are never routed through `.string` or
`bintos`. Blank concatenation (`OP_SCONCAT`) remains a text-only operation for
now and binary use is a type mismatch.

The public byte-helper BIFs live in `lib/rxfnsb/rexx/binary.crexx`: `binlength`,
`binbyte`, `binsetbyte`, `binsubstr`, `binconcat`, `binoverlay`, `bininsert`,
`bindelstr`, `binpos`, `bincompare`, `bin2x`, and `x2bin`. They are thin Level B
wrappers over the RXAS byte-buffer instructions plus small loops for search and
hex conversion.

At the RXAS level, `BINARY_CONST` and `OP_BINARY` support exist and `0x...`
operands are constant-pool binary records. `load rN,0x...` lowers to
`LOAD_REG_BINARY` and populates the register's binary slot rather than the
string slot. Binary literals are byte-paired hex (`0x00ff` is two bytes);
`0x`/`0X` is the empty binary literal, and disassembly canonicalizes as
lowercase `0x...`. RXAS also exposes byte-buffer instructions for length,
single-byte update, concat, append, explicit-offset slice, fixed-size overlay
update, `stobin` string-byte conversion, and `bintos`
binary-to-string conversion. Binary-buffer instructions never validate UTF-8 and
clear VM-private UTF cache flags on the destination. `bintos` is the exception:
it validates the source bytes and raises `UNICODE_ERROR` in UTF builds when they
are not valid text. Most character and string opcodes still take string operands
and assume valid UTF-8 in UTF builds.

Classic Rexx is byte-oriented and commonly stores binary data in the same
values used for strings, while Level B separates `.string` and `.binary`.
Adrian's 2026-10-04 Level C decision settles the compiled scalar boundary:
valid Unicode text in `.string`, codepoint character positions, and a fixed
Latin-1 ordinal bridge for byte-valued Classic BIFs. A scalar above U+00FF
signals when a byte-valued BIF needs to convert it. Raw binary I/O and explicit
Unicode BIFs remain separate future designs; no implicit BYTE/UTF8 or
`bytetext` Level C mode is planned. The
[Level C worklist](../planning/release-1/levelc-compatibility-worklist.md)
tracks qualification and the deliberate byte-exact Classic departures.
Adrian's 2026-10-07 compatibility scope preserves the current Unicode/I/O
infrastructure and defers changes pending architectural assessment. Within
that B/C/G compatibility work, Unicode-caused signals and logic errors are
currently undefined. This does not change the concrete typed text/binary
mechanisms described here or implicitly add Level G Unicode APIs to Classic C.
The [detailed Level C layer](../../compiler/docs/levelc_compatibility_layer.md)
distinguishes accepted direction, actual implementations, tests and open proof.

Level G and library work use the explicit `rxunicode` extension path above the
core codepoint-level VM string contract. The current Unicode 17.0.0 baseline
provides normalization, full default case mapping, case folding, default
extended grapheme clusters, and typed byte/text codecs. Word/sentence
boundaries, properties, locale services, and collation remain separate future
contracts.

### Locked Direction

The architecture direction is:

- `.string` means valid UTF-8 text in normal UTF builds.
- `.binary` means arbitrary bytes.
- Level B keeps those surfaces strict and typed; invalid byte streams should not
  silently become `.string` values.
- Compiled Level C uses Unicode scalar text in `.string`; its fixed Latin-1
  ordinal bridge handles byte-valued Classic operations without weakening the
  Level B/G `.string` contract. Shared `RexxValue` retains binary storage for
  RexxScript and future explicit binary facilities.
- Shared B `rxunicode` procedures own explicit Unicode services; G owns
  collection/iterator objects and C owns Classic adapters. The optional
  `rxunicode-core.rxbin` and G aggregate contain the same B members; select
  one provider per linked image. Their executors use pinned, generated Unicode
  17.0.0 constants; they do not require an external Unicode provider or make
  provider choice part of application semantics.
- **Bootstrap vs production compiler Unicode enforcement (2026-12-10):**
  bootstrap C tools (**`rxc-boot`** and **`rxas-boot`**) carry **no full Unicode
  classification tables** — they use minimal ASCII lexical rules plus permissive
  UTF-8 high-byte pass-through (retiring `platform/encoding.re` and decoupling
  `cmake/CrexxClassicUnicode.cmake` from
  `third_party/re2c/include/unicode_categories.re` in favor of vendored
  `UnicodeData.txt` / Rexx build stages). Strict lexical/character-class Unicode
  validation and blocking are enforced only by the **production pure-Rexx
  compilers** via Rexx Unicode libraries, while `rxvm` continues to enforce
  UTF-8 codepoint validity on runtime `.string` boundaries below.

Trust boundaries for `.string` validation are compiler/assembler string
constants, RXVML string setters, CREXXSAA ADDRESS variable setters, RXPA native
function returns and updated argument trees, text file and socket reads,
ADDRESS callbacks, and any explicit byte-to-text conversion API. Internal
operations that preserve validity, such as copying, concatenating two already-valid
strings, slicing on codepoint boundaries, and appending a valid Unicode scalar,
should propagate cached validity/count state rather than rescanning.

The VM now maintains the first two VM-private status bits as a UTF-8 cache:
`RXFLAG_VM_UTF8_VALID` and `RXFLAG_VM_UTF8_COUNT_VALID`. Trusted string
constants set both bits, bounded native setters validate and count before
setting them, and operations that preserve validity copy or propagate the bits.
Internal raw setters can still clear the cache when they are used to materialize
bytes, but Level B user-facing text boundaries reject invalid UTF-8 instead of
letting those bytes become `.string` values. RXAS string constants, source
literals in text context, RXVML setters, CREXXSAA variable setters, RXPA native
return/argument trees, command-line arguments, ADDRESS callback text/result
copying, `freadline`, `freadcdpt`, socket text receive, and explicit
`.binary as .string` all validate. RXPA validation is recursive over child
attributes and is enabled by default; developers can temporarily opt out with
`CREXX_RXPA_DISABLE_UTF8_CHECKS=1` while migrating plugins. Invalid byte input
must stay on the binary path (`.binary`, `freadb`, `fwriteb`, `sockrecvb`, and
`socksendb`) until it is decoded explicitly.

The VM register/value status word is a `uint32_t` field partitioned in  
`binutils/include/rxflags.h` instead of adding a second flag field:

- `0x000000FF`: VM-private, externally readable but not writable through RXAS
  flag instructions. This band currently carries UTF-8 validity/count and
  object-lifecycle state.
- `0x00000300`: compiler call ABI flags. The current bits are `REGTP_VAL`
  (`0x00000100`) and `REGTP_NOTSYM` (`0x00000200`).
- `0x0000FC00`: protected language metadata. `0x00003C00` currently carries
  independent positive NFC, NFD, NFKC and NFKD certificates; `0x0000C000`
  remains reserved.
- `0x00FF0000`: stable library/runtime ABI flags.
- `0x7F000000`: user/experimental flags.
- `0x80000000`: reserved to avoid signed integer ambiguity.

`SETFLAGS` (`SETFLAGS rDst,imm` and masked `SETFLAGS rDst,rSrc,mask`) masks
external writes so VM-private bits are preserved or cleared only by VM
internals. Trusted RXAS may explicitly assert language certificates, but
compiler ABI writes preserve that separate band and `SETFLAGS reg,0` does not
clear it. Level B exposes `.flags.language` as read-only. Non-zero writes
replace only the requested public bands. This lets compiler call-ABI setup
update `REGTP_*` without destroying protected language facts or runtime/library
flags stored on the same value. `GETFLAGS` (`GETFLAGS rDst,rSrc,mask`) and
`BRFLAGS` (`BRFLAGS label,rSrc,mask`) observe readable VM-private, language,
compiler, library, and user bits according to their explicit mask.

The four normalization bits are positive certificates about the current whole
`.string` byte span: absence means unknown, not false. Exact whole-string copy
and owner-local move preserve them. Logical string mutation clears all four;
empty and known-ASCII production sets all four. A successful normalization
predicate certifies its source, and normalization certifies its result. NFKD
also certifies NFD, while NFKC also certifies NFC. Native post-call validation
conservatively drops non-ASCII certificates because an RXPA plugin may have
mutated bytes directly. Cross-worker non-ASCII materialization starts unknown;
the channel format does not carry certificates.

RXAS/RXBIN integer operands remain `rxinteger`. The canonical definition is
`platform/rxinteger.h`, and Release 1 fixes it to signed 64-bit across the
compiler, assembler, VM, and RXPA ABI. Host pointer width is not the language
integer width. Status instructions cast masks to the 32-bit flag word before
applying the partition.
Level B flag-view assignments use masked `SETFLAGS rDst,rSrc,mask`, restricted
to the source-writable library/user bands, so `.flags.compiler` and
`.flags.language` remain read-only to source code while generated call setup
and trusted language algorithms maintain their respective bands.

Regression coverage for the partition and UTF cache contract lives in

- `interpreter/tests/tests_register_flags.rxas`,
- `interpreter/tests/tests_utf_flags.rxas`, and
- `interpreter/tests/ts_regvalue_tester.c`.

Compiler and runtime regression coverage for `.string`/`.binary` coexistence
lives in 

- `compiler/tests/rexx_src/binary_literal_load.crexx`,
- `compiler/tests/rexx_src/scalar_type_casts.crexx`,

and the generated negative
tests in `compiler/tests/CMakeLists.txt`. 

Boundary regressions include direct
RXAS invalid string constants, 

- `compiler/tests/src/test_rxvml_utf_boundaries.c`,
- `interpreter/tests/tests_utf_freadline_boundary.rxas` /
- `interpreter/tests/tests_utf_freadcdpt_boundary.rxas`.

The completed UTF baseline is:

1. Bounded UTF-8 validate-and-count support exists through `utf8nvalid_count()`
   and is used by VM string cache refresh paths.
2. Compiler source hex/binary literals are decoded as bytes, stay `.string`
   only when valid UTF-8, and otherwise require explicit `.binary`.
3. The register status word is partitioned in `rxflags.h`; VM-private UTF cache
   bits are preserved from external writes.
4. `.binary` has growable buffer helpers plus RXAS/VM literal load, length,
   byte get/set, append, concat, explicit-offset slice, and overlay instructions.
5. Explicit `.string`/`.binary` coexistence is first class in Level B:
   `as .binary` stores exact UTF-8 bytes through `stobin`, `as .string`
   validates bytes through `bintos`, and valid constant casts fold in both
   directions. Invalid constant byte-to-text casts fail as `CANNOT_CAST_BINARY`;
   invalid runtime byte-to-text conversions raise `UNICODE_ERROR`.
6. Direct RXAS string constants are part of the same contract: hand-written
   RXAS `STRING_CONST` / `OP_STRING` creation validates and rejects invalid
   UTF-8 with guidance to use binary literals.
7. External Level B text ingress validates. The public `rxvml_set_str()` returns
   non-zero for invalid UTF-8, RXVML run arguments and ADDRESS native callback
   text are checked, CREXXSAA rejects invalid variable setter values
   immediately, RXPA recursively validates returned values and updated
   arguments after native calls, `freadline`/`freadcdpt` raise `UNICODE_ERROR`,
   and socket text receive reports an invalid text status. Character-walking
   opcodes require valid UTF cache state before using codepoint iterators.

The remaining work has moved to its owning levels:

- The shared B `rxunicode` baseline owns explicit normalization,
  default casing/folding, grapheme segmentation, and codecs. Four positive
  normalization certificates are stored in the VM value/register status word
  because the VM owns copy and mutation, but they occupy the protected
  language-owned band (`0x00003C00`), not the VM-private low byte. Trusted
  generated RXAS may assert a proved certificate; the VM preserves it on exact
  whole-string copies and clears it on content mutation. Incremental encoded
  streams, typed properties/names, caseless-normalized profiles, security,
  further segmentation, locale services, and collation remain separately
  designed follow-on work. See `CREXX_UNICODE.md` and
  `performance/UNICODE-CERT-01-WORKLIST.md`.
- Level C owns Classic Rexx migration under the approved Unicode scalar and
  Latin-1 ordinal boundary. Its BIFs need full reference and host qualification
  against that boundary; raw binary and richer Unicode operations retain their
  separate design and delivery decisions.

## Compiler Import Discovery

`rxc` does not treat every import location as both source and binary
space anymore. Import discovery is now split into two root classes:

- source roots for `.crexx`, `.crx`, `.rexx`, and the arbitrary extension used
  by the initial source file, if any
- binary roots for `.rxbin`, optional `.rxas`, and `.rxplugin`

The primary source root is the directory containing the source file
being compiled. Additional source roots come from `-s`. Binary roots
come from any `-i` paths and the compiler executable directory.
Repeated `-i` and `-s` options are accumulated in order. Search order
keeps project source files ahead of deployed binary artifacts.

An extensionless initial `rxc` input falls back to `.crexx`. Headerless
`.crexx`, `.crx`, and arbitrary-extension sources default to Level G;
headerless `.rexx` defaults to Level C. `.rxpp` is reserved for the
preprocessor and is not scanned as an import source extension.

For source discovery the compiler now performs a lightweight header scan
before any full parse. That scan reads the leading `options`,
`namespace`, and `import` clauses so namespace-invisible files can be
rejected before `rexbpars()` and `rxcp_val()` are invoked. Full source
parsing is still used once a source file is actually selected as an
import candidate.

Within a binary root, same-stem artifacts are collapsed to the freshest
candidate. If timestamps tie, `.rxbin` is preferred over `.rxas`.
Discovery sorts filenames within each source root and extension before
processing candidates. Source root and extension precedence follow the order
above. For binary roots, discovery prefers two consecutive sorted scans with
the same entry set. If a binary root stays active, discovery merges a bounded
number of scans and drops entries that no longer exist. This keeps import order
independent of native directory enumeration and handles concurrent generated
binary publication without blocking indefinitely.

`rxc --import-resolution-report <path>` writes an observe-only JSON record of
those discovery decisions. The v1 report records ordered logical roots,
candidate kinds and mtimes, admission/rejection/replacement reasons, content
digests, executable-directory visibility, and the post-collapse candidate
set. Logical identifiers (`@primary-source/0`, `@source/N`, `@binary/N`, and
`@executable/0`) keep reports independent of the checkout path; the build
manifest maps them to physical roots. Publication uses a temporary sibling and
an atomic replacement. This initial report deliberately leaves
`provider_bindings` empty: candidate admission is not proof that a namespace
or symbol was ultimately supplied by that file. It is evidence of current
selection behaviour only and does not enforce an expected provider or alter
the timestamp/tie-break policy.

Exposed global imports retain the complete type contract, including the class
name, array bounds and reference referent. Source imports use the same
`sym_2tp()` representation as emitted global metadata; reducing a class to
`.object` loses information needed before local inference has converged.
Global resolution parses the retained declaration with the normal type grammar
and copies its complete shape into the consuming symbol. Matching declarations
may share a namespace; incompatible shapes still produce a type diagnostic.
Global metadata is emitted from the enclosing namespace for every global with
a live use in the procedure, method or factory. Binary import walks each
module's separate export chain and pairs exposed registers with type records
from that module's metadata chain; this also applies to linked shared constant
pools. Imported object and reference contracts load their classes into the
consumer before member and indexer lowering.

Older modules without populated global metadata can still use a complete
caller declaration. Missing array shape must be diagnosed after type inference
has converged, before register allocation; early constant-bound checks wait for
complete bounds. Present but malformed type declarations report an import
syntax error. The `global_import_types` and `binary_global_import_types`
regressions cover source, opt-in RXAS, RXBIN and shared-pool imports, runtime
values, legacy caller declarations and incompatible or incomplete contracts.

### Project member invalidation and declaration lookup

`driver/crexx.crexx` owns project/member action keys, worker selection and atomic
link publication. `driver/crexx_build_worker.crexx` constructs the same compiler
argv for compilation and dependency checking. A successful member compile uses
`rxc --project-dependencies path`; `--check-project-dependencies path` checks
that snapshot without compiling bodies or loading executable providers.
`compiler/rxcp_project_dependencies.c` owns the private v1 snapshot. It reruns
`rxfl_lst()` and calls `rxcp_importable_source_namespace()` so ordered-root,
source-extension, header normalization, namespace exclusion and RXAS timestamp
rules cannot drift from the actual resolver. Status 0 means current; any
nonzero status must trigger compilation. The observe-only import report has
unchanged semantics and is not an input to this reuse decision.

The snapshot contains a digest and one full-content/header mode byte per
ordered selected candidate. Primary contents and resolver options are included;
loaded source bodies and binary candidates contribute full hashes. Unloaded
source candidates contribute the existing scanner's normalized namespace.
Candidate identity/order changes, source namespace changes and loaded input
changes therefore invalidate it. Header-only entries never authorize reuse of
a changed loaded body. Cross-file inline payloads make imported implementation
contents dependencies even when exported signatures are unchanged. This policy
is conservative: discovery changes and binary candidate changes can select
members with no resulting semantic output change. Tool and complete action
identity remain additional controller checks. The snapshot belongs to one
member action directory; missing/malformed data forces recompilation.

The normal global content-key fast path performs no compiler invocation. With
RXAS imports enabled the controller also checks dependencies on a content-key
hit, because mtime can change the selected artifact without changing its bytes.
After an RXAS-enabled compile wave it rechecks all snapshots before publication
for the same reason.
The controller includes implicit installed binary candidates in the global key,
rechecks content inputs after the wave, and drops stamps if those inputs moved.
Compiler environment settings participate in the keys, including the distinction
between unset and present-empty `RXCP_DISABLE_EXIT`, `RXCP_EXIT_MODULE`, diagnostic
settings and locale variables. Explicit exit-module file contents also enter the
controller key. Arbitrary external inputs read by custom compiler exits are not
discovered automatically; callers must keep them stable and use `--rebuild` when
changing those external inputs.
Do not infer dependencies from emitted callable declarations alone: inlining can
remove runtime references while retaining an implementation dependency.

For compiler-time declaration existence, `current_source_declares_contract()`
must inspect current declaration-bearing file children after source structure
normalization. `ast_source_structure_walker()` rejects classes/interfaces
inside executable bodies. `ast_declares_local_contract()` therefore descends
through PROGRAM_FILE/IMPORTED_FILE nodes, not procedure/method bodies. It
retains the guard against stale imported declarations when a local declaration
appears later. No eligibility/AST cache or cutoff change is involved; inserted
live declarations are visible on the next lookup. Traversing expanded bodies
here multiplies inline eligibility work and caused pathological RAG scaling.

Binary metadata has the corresponding forward-declaration boundary.
`read_constant_pool_for_functions()` first inventories the current module's
META_CLASS/META_INTERFACE names. `current_binary_declares_contract()` uses that
per-master-context stack only while that module is being read. A signature
referring to a class declared later in the same binary must not load an external
same-namespace source while the class registry is incomplete. Existing registered
contracts remain usable, and normal consumer validation resolves the pending
declaration. The stack is restored after nested imports and freed on return;
there is no persistent lookup cache. Metadata and eager inline-payload validation
remain intact. `binary_forward_dependencies` proves that an unused `_rxsysb`
source extension stays excluded while a real consumer still imports it, tracks
its body and rejects an invalid call, in both optimization modes.

Source discovery distinguishes a materialized dependency's namespace scope from
an actual namespace import. An exact inline dependency such as `closefile`'s
`_rxsysb._close` may create a declaration scope without authorizing the loading
of unrelated `_rxsysb` source extensions. `source_import_file_is_visible()` checks
the current program's own namespace and its live `IMPORT` nodes, including parsed
header imports under `REXX_OPTIONS` and compiler-generated file imports. It does
not traverse executable bodies or imported declaration stubs. This prevents
speculative source-import cycles from consuming unfinished array or interface
contracts; it does not add general support for arbitrary source-import cycles.
The `source_import_private_dependency_convergence` and `_provider` tests retain
the #699 failures, opt/noopt and binary controls, unused-body dependency checks,
and explicit/generated/own-namespace extension validation. Inline payloads,
exact callable lookup and legitimate extension imports remain enabled.

Storage selectors have a separate syntax-role boundary. The compact suffixes
in `<sizeof..float>`, `<at..u8>`, `<packed..float>` and `<compare..u8>` use
leaf `CLASS` nodes, but describe binary storage, not object values. Existing
inline payloads can annotate these leaves as `TP_OBJECT` with a bare name such
as `float`. The inliner's reference-attribute check recognizes the validated
selector position and does not resolve it as an object class. Otherwise a
spurious lookup such as `rxfnsg.float` can load unrelated source bodies and
correctly-but-unnecessarily make them snapshot dependencies. Actual object
nodes and reference-bearing symbols retain their normal proof; there is no
global type-name blacklist, metadata relaxation or inlining disablement.
`binary_storage_selector_dependencies` isolates all four selector contexts
from the ambient library set, checks unused-source snapshots in both compiler
modes, and executes imported bodies through the full toolchain while requiring
supported methods to remain inlined in optimized assembly.


Compiler-generated consumer `.rxas` treats imported declaration blocks as a
runtime dependency snapshot, not as a copy of the provider's full public
surface. The provider artifact's exports and metadata remain definitive. When
`rxc` emits a consumer `.rxas`, it re-emits only imported callable declarations
that the generated instruction stream still needs for linking or runtime
lookup. If optimization or inlining removes every runtime reference to an
imported file, the imported declaration block is suppressed entirely.

For each retained callable that was actually reconstructed from a packaged
`.rxbin`, `rxc` also emits an `.autoload` metadata hint containing that
package's filename stem. If a linked tool also bundles the same module and
callable declaration, package discovery order determines the hint, even when
recursive type resolution visits the tool first. It emits no hint for source or RXAS
imports: those inputs do not prove a distributable runtime filename. The hint
is enabled by default and can be suppressed with `--no-autoload`. It is a
deployment convenience, not a build dependency mechanism and not an alternate
symbol contract; the callable name and signature remain authoritative.

## Level B Classes and Interfaces

Level B interface support is now implemented across the compiler, assembler
metadata path, and VM.

### Compiler model

The source surface includes:

- `interface`
- `class implements .iface ...`
- interface methods with or without bodies
- interface default `*` factories and named factories
- class-side same-named factory implementations
- optional class-side same-named `match`
- checked casts with `expr as .type`
- boolean type tests with `expr is .type`
- concrete type introspection with `<typeof>(expr)`
- namespace-qualified contracts such as `.pkg..thing()`

Interface methods with bodies are emitted as final/default methods. The class
must still implement abstract members, but it may not override a final/default
interface member.

Qualified references use `namespace..symbol`; the left side must be an
imported namespace, not a class or interface name. `namespace::symbol`
remains accepted as a compatibility alias.

### Metadata and import

The contract model is carried through normal `.rxbin` metadata with:

- `META_INTERFACE`
- `META_IMPLEMENTS`
- `META_MEMBER`

That metadata is sufficient for import reconstruction of class/interface
headers without parsing procedure bodies. Imported stubs are not re-exported as
new local contracts, and richer imported stubs replace poorer duplicates.

Task lowering waits until the participating task calls and ordinary calls have
resolved return types. Import reconstruction may attach a callable definition
one validation iteration before its call has a type. Rewriting at that point
can leave a partial implicit/parallel block and produce misleading
`RETURNS_VOID` / `RETVAL_MISSING` diagnostics. `rxcp_task_lower.c` therefore
defers the rewrite until call types converge, preserving the source expression
and the normal invalid-type diagnostics in the meantime.

Dynamic RXPA discovery stages initializer callbacks before reconstructing any
declaration. The initializer runs under the platform loader mutex, so `ADDPROC`
and class/interface callbacks only collect their metadata at that point. After
the initializer returns and releases the mutex, `rxc` imports class/interface
metadata first and then reads the procedure contracts while the provider
remains open. This ordering permits a native procedure to return a namespaced
Rexx class such as `.rxfnsg..packedfloat` (returned by `rxvector`) without recursively reopening the
provider or deadlocking the loader.

### Runtime dispatch

Created objects carry their concrete class identity. The VM then resolves
contract calls through load/link-time registries:

- a method registry keyed by concrete class plus method descriptor
- a factory-provider registry keyed by interface plus factory member name

`resolvemethod` resolves the effective method for an interface/class receiver.
The registry prefers a concrete class method and otherwise falls back to a
final interface default method. The selector is a callable descriptor
(`rxsig1|name|return_type|args`), and the resolved procedure metadata must
match it.

`resolvefactory` resolves interface factories from the same descriptor form. Every
candidate provider is evaluated through its effective `match`; omitted `match`
behaves as score `1`, scores `<= 0` reject, highest positive score wins, and
tied scores are broken alphabetically by concrete class name.

## Source Tree and Parser Mode

cRexx now has an explicit split between the user-facing source model and the
mutable compiler tree.

- After the early source-shaping and source-location work, the compiler builds
  an immutable `SourceNode` tree in `compiler/rxcp_source_tree.c`.
- `context->source_tree` is the canonical user-facing tree for authored
  structure, diagnostics, semantic sidecars, metadata anchors, and editor
  projection.
- Compiler diagnostics carry a stable `RxcpDiagnostic` payload: a message code
  plus named parameters. `node_string` and `SourceDiagnostic.message` are
  rendered fallbacks, not the diagnostic identity.
- Diagnostic rendering defaults to localized text. `CREXX_DIAGNOSTICS=raw`
  selects the machine-readable `CODE name="value"` form used by golden tests.
  `CREXX_DIAGNOSTIC_LOCALE` overrides locale selection; otherwise the renderer
  uses the platform locale environment and falls back to `en_GB`. Message
  catalogs are UTF-8 files in `messages/`, currently including `en_GB`,
  `en_US`, `de_DE`, and `nl_NL`, and are loaded lazily per process.
- `context->ast` / `work_ast` remains the mutable compiler tree for import
  loading, exit dispatch, fixed-point rewrites, optimization, and emission.
- `ASTNode` instances keep explicit links back to the source tree so later
  rewritten nodes can still report against authored source.

Parser mode (`rxc --syntaxhighlight`) uses the same parser and early source
preparation, but it routes through `compiler/rxcp_highlight_controller.c` and
serializes DSLSH from `source_tree`, not from the later rewritten work tree.
The controller also keeps retained parser-mode cache state for imports and exit
discovery across requests.

For the compiler-side build order and tree-split details, see
[Parsing Pipeline Anatomy](../../compiler/docs/parsing_pipeline_anatomy.md).

For the DSLSH/editor mapping and parser-mode contract, see
[cREXX DSLSH Integration](../../compiler/docs/dslsh_integration.md).

For RXPP build shape, wrapper role, and source-map marker rules, see
[RXPP Preprocessor](RXPP_PREPROCESSOR.md).

## Core Data Structures

### `ASTNode` (from `compiler/rxcp_ast.h`)
The `ASTNode` forms the backbone of the compilation process, maintaining context, tree structure (parent/child/sibling relations), value/target typing details, code generation fragments, and parser token details. The listing below is an abbreviated excerpt of `struct ASTNode` from `compiler/rxcp_ast.h`:

```c
struct ASTNode {
    Context *context;
    int node_number;
    NodeType node_type;
    char* file_name;               
    ValueType value_type;    /* Value type */
    size_t value_dims;       /* Value dimensions */
    int *value_dim_base;     
    int *value_dim_elements; 
    char* value_class;       /* Value class name */
    int *target_dim_base;    
    int *target_dim_elements;
    ValueType target_type;   /* Target type */
    size_t target_dims;      /* Target dimensions */
    char* target_class;      /* Target class name */
    int high_ordinal; /* Order of node after validation but before optimisations */
    int low_ordinal;  /* lowest in this tree root */
    int register_num;
    char register_type;
    int additional_registers; 
    int num_additional_registers;
    char is_ref_arg;
    char is_opt_arg;
    char is_const_arg;
    char is_varg;
    ASTNode *free_list;
    ASTNode *parent, *child, *sibling;
    ASTNode *association; /* E.g. for LEAVE / ITERATE relevant DO node or LEAVE_WITH relevant BLOCK_EXPR */
    Token *token;
    Scope *scope;
    char *node_string;
    size_t node_string_length;
    char free_node_string;
    rxinteger int_value;
    int bool_value;
    double float_value;
    char* decimal_value; /* Decimal value as a string */
    int exit_obj_reg; /* VM register index of the attached Exit object */
    /* These are only valid after the set_source_location walker has run */
    Token *token_start, *token_end;
    char *source_start, *source_end;
    int line, column;
    SymbolNode *symbolNode;
    /* These are used by the code emitters */
    OutputFragment *output;          /* Primary node output or loop assign / init instruction */
    OutputFragment *cleanup;         /* Clean up logic */
    OutputFragment *loopstartchecks; /* Begin Loop exit checks */
    OutputFragment *loopinc;         /* Loop increments */
    OutputFragment *loopendchecks;   /* End Loop exit checks */
    /* ... additional source-anchor, flow, diagnostic, and emitter fields in compiler/rxcp_ast.h ... */
};
```

## Abstract Syntax Tree: Scope & Block Construction

### Mapping `DO` loops from Lemon Parser to AST
In the current transitional C compiler (`compiler/`), block scopes such as `DO`
loops are translated from Lemon grammar tokens into a parent-child `ASTNode`
topology (prior to retiring `third_party/lemon` in favor of a hand-written
recursive-descent C parser in `rxc-boot` and pure-Rexx `rxlang` / `llast`
grammars in the production B/G/C compilers).

**Example from transitional C `compiler/rxcpbgmr.y`:**
```yacc
tk_doloop(D)  ::= TK_DO(T).
                  { D = ast_f(context, DO, T); }
do(G)         ::= tk_doloop(T) dorep(R) TK_EOC instruction_list(I) TK_END.
                  { G = T; add_ast(G,R); add_ast(G,I); }
```

1. **Root Creation**: When a `TK_DO` token is identified, a new `ASTNode` of type `DO` is instantiated (via `ast_f`).
2. **Repetition and Conditions**: Sub-rules process the `dorep` (like `TO`, `BY`, `FOR` attributes) into a `REPEAT` AST node or `docond` (like `WHILE` / `UNTIL`).
3. **Block Body**: The `instruction_list(I)` contains all expressions and assignments defined within the loop body.
4. **Tree Assembly**: The `REPEAT` clause, `WHILE`/`UNTIL` conditions, and the actual loop body instructions are iteratively appended as **child nodes** to the parent `DO` node using the `add_ast(parent, child)` and `add_sbtr(older_sibling, younger_sibling)` C functions.
5. **Association**: The AST node also uses the `association` pointer to link commands like `LEAVE` or `ITERATE` directly back to the target enclosing `DO` loop node.

## Execution and the VM
Once compilation via `rxc` and `rxas` is complete, `rxvm` handles the execution.
Modules are ingested into memory mapping via functions like `rxldmod`. The VM
spins up its contexts, resolves dynamically or statically linked providers,
links the modules, runs each declared initializer once for that
context's mutable module overlay, and only then invokes the requested program
entry through `rxvm_run`/`rxvm_call`. Dispatch preparation happens on first
use of each module unless the embedder calls `rxvm_prepare` explicitly.
