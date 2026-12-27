# Research compilers

## LLCOMP-R1 — Release 1 core compilers, `rxc-boot`, Level G interpreter and C `rxc` retirement

### RXEXPAND — separate Level-L RXPP structural pilot

RXEXPAND is an experimental, separate structural front end under
`preprocessor/rxexpand`. It must not modify or become a prerequisite of RXPP. Its
first slice validates RXPP directive and block regions through a lossless
Level-L AST and copies ordinary Rexx source unchanged. Include ordering,
macro registration, rescanning and generated-code emission remain outside the
component until a reviewed RXPP service boundary exists.

**RXEXPAND-01 — Rexx compiler compatibility and delivery.** Keep the pilot
opt-in by file suffix or standalone command. Use the same Level B scope
and import rules as other tools. The existing RXPP command must still build
independently. Keep required-argument diagnostics for ordinary macros and
allow an empty operand list only on registered COMMAND handlers.

1. Compile the engine and driver without the legacy C compiler. Check that
   bundled and user macros share one initialized registry, substitution and
   matrix examples work, and malformed input fails before output is written.
2. Build portable images once, consume them in each platform SDK and install
   the launcher and runtime together. Test both entry points from a relocated
   install, including a path containing spaces and an unrelated RXPP manifest.
3. Check ordinary and COMMAND calls against independent expectations. Keep
   hosted platform qualification open until the versioned packages run.

**Decision and authority sources:**
1. Adrian's **10 December 2026 Release 1 Self-Hosted Pure-Rexx & Simplified C
   Bootstrap Architecture** (`AGENTS.md` §Project context & §Level L compiler
   delivery authority, `docs/release-1-plan.md`, `docs/ROADMAP.md`
   `COMP-PIPE-01`), authorizing zero-`lemon`/zero-`re2c` C99 `rxc-boot` with
   ASCII + permissive UTF-8 pass-through, separate promoted pure-Rexx Level B,
   Level G and Level C compilers outside `research/`, and legacy C `rxc`
   retirement.
2. Adrian's **18 December 2026 Core Compilers commission and Stage-1 plan
   approval**, approving `DEC-01`–`DEC-05` below.
3. RXAS shared-boundary clearance (RXAS owner, 18 December 2026) and Build
   Steward Wave-1 `CC-STEP-04` isolated window assignment (Build Steward,
   18 December 2026).

4. **20 December 2026 interim delivery decision (superseded below).** Keep the C
   compiler as public `rxc` through Level G readiness. The same executable
   serves direct callers, RXBUILD, ordinary `crexx` and project workers.
   Keep `rxc-boot` for Stage 0 and invoke the promoted `rxc-b` and `rxc-c`
   explicitly for their own products and acceptance tests.

5. **26 December 2026 mainline cutover (Adrian).** Merge the promoted G
   compiler, then keep the C compiler and its Lemon and re2c generators only
   for an explicit compatibility build. The public `rxc` routes to the Rexx
   compilers. No automatic legacy fallback or legacy package is permitted.

**CC-STEP-08 delivery order and checks.** Use the same source and package
selection on Mac ARM, Intel Mac, Linux, MinGW and MSVC. First verify B/L
independently, then compile G from B/L before building the shared Unicode
worker and the C and G libraries. Check the installed dispatcher with each
dialect, explicit selection, errors and a fresh source run. Check defaults
without research, the C frontend or generator trees. Exercise the separate
manual legacy target and its own checks. Qualify package consumers with the
matching VM before publishing the version changes on develop. Keep further
release, sanitizer and full language conformance gates open.

**CC-STEP-03 interim publication gate (CC-AC-03/04/05/06/09).** Before
publication verify a clean installed prefix on macOS, Linux and Windows.
Compile and run Level G through public `rxc` with no sibling fallback,
exercise compiler exits, project dependency checks and RexxScript, and check
the promoted compilers directly. Require the G0 inventories to match the
actual Stage 0 and Stage 1 producers. The public command must continue to
produce RXAS without assembling or executing a program.
Under CC-STEP-08 keep a single selection policy shared with `crexx`.
Compile B project requests with the B frontend. Share G's Rexx dependency
manifest and import report service with the B CLI. Verify a new manifest,
an unchanged check and rejection after a source change in both dialects.
Preserve direct compiler interfaces for scripts and editors.

For Windows source compatibility, recognise CRLF as one physical line end
in the bootstrap and promoted Level B scanners, preserving byte offsets,
single CR, LF and semicolons. Check a continued optional argument and a
multiline literal through both compilers and run the generated code. Verify
the library bootstrap and installed product on MinGW and MSVC.

At the same gate, preserve inline ASSEMBLER string operands in both Level B
producers. Use the ordinary literal decoder for doubled quotes and hexadecimal
and binary suffixes, preserve embedded zeros and reject incomplete bytes.
Run a handwritten PARSEPLAN consumer, the Classic RexxValue checks and a
malformed operand through the affected front ends. Check the original
context-output consumer across the C caller and promoted B library, including
string, array and stream redirection, before closing the gate.

Preserve imported native provider signatures in the public C compiler. Keep
qualified type metadata for user declarations and the exact provider ABI for
native calls. Check the declaration against the provider contract and run
the statistics and vector consumers in both optimisation modes and both VMs.
For ADDRESS, verify that every provider copy of a request writes to the
controller's output endpoints. Include SQL and GLOBALV results and diagnostics
alongside the embedded host checks.

For omitted, by-value optional object formals, use the same uninitialized
typed value as a bare class, interface or `.object` declaration. Preserve
presence flags, explicit defaults and the existing array and reference
defaults. Compare `initialized()` for omitted, bare and constructed values
across C `rxc`, `rxc-boot` and `rxc-b`. Verify both ArrayList intersection
fixtures with and without optimisation, including stored comparator and
ObjectEquatable fallback selection.

For CC-AC-03/04/05, carry the file's arithmetic standard into the default
procedure context in both Level B producers. An explicit STANDARD wins,
including INHERITED. Use individual setters below the VM's five-digit
minimum for NUMSCI and NUMENG. Check Classic zero to the zeroth power,
four-digit rounding, an explicit Common override and the linked and
unlinked Classic expression consumers. Preserve valid integer returns
through the VM launcher, including negative and narrowed exit statuses.
Keep SYSTEM EXPOSE scalars in the child environment and reserve the
binding vector for CREXX children. Exercise both child protocols.

For CC-AC-04/09, preserve public C compiler import order for autoload
hints when identical module exports are also bundled in a linked tool.
Verify the installed SUBSTR and UPPER consumer names the ordinary library
with the promoted interpreter present, links and runs. Preserve the
provider, source-import and explicit no-autoload checks.

### Outcome, capabilities, platforms, delivery and exclusions

Deliver the complete Release 1 compiler suite on macOS, Linux and Windows
(MinGW and MSVC; noting that **threaded dual-VM `rxbvm` + `rxtvm` checks,
including the 87-cell `^llcompiler_c_` two-VM panel and dual-VM `G1/G2`
execution proof, require a threaded host, whereas MSVC builds `rxbvm` only**),
packaged via `rxlink --gc-procs` and native `rxforge -O2` in Release (`rxcpack`
fallback in Debug, sanitizer and cross builds), building and installing cleanly
with `research/` absent:

1. **Bootstrap Level B (`rxc-boot`):** Hand-written ISO C99 Stage-0 seed
   compiler (staged in `compiler/boot/` until C `rxc` retirement) with zero
   `lemon`, zero `re2c`, zero `platform/encoding.re`, zero `rxbvml` exit-host
   linkage and no optimiser. Admits a 7-bit ASCII Level B `-x` grammar with raw
   `>= 0x80` UTF-8 byte pass-through inside comments and quoted string literals
   (preserving `'§factory'`/`'§match'` wire selectors and UTF-8 literals without
   C Unicode tables), linking only `rxbin` (`rxcontract`), `avl_tree` and
   `platform`.
2. **Production Pure-Rexx Level B (`bin/rxc-b`):** Static, closed infrastructure
   and bootstrap compiler promoted to `langtools/compilers/levelb/`, authored
   100% in `options levelb` (`-x`) over Level L, seeded by `rxc-boot` +
   `rxas-boot` in `stage-1-toolchain` and verified by three-generation byte-exact
   convergence (`G0 -> G1 == G2`).
3. **Production Pure-Rexx Level C (`bin/rxc-c` and `bin/llrexx`):** Existing
   25-instruction / 95-BIF Classic Rexx AOT compiler and IR interpreter promoted
   to `langtools/compilers/levelc/` with no language changes, replacing research
   C `langtools/native/rxcontract.c` with pure-Rexx `lltypedimports`.
4. **Production Pure-Rexx Level G (`bin/rxc-g`) and Interpreter Mode
   (`rxc-g --run`):** Dedicated, extensible application compiler in
   `langtools/compilers/levelg/` (retiring the 5-scalar `typed/` PoC), authored
   100% in `options levelb` (`-x`) over Level L to prevent bootstrap loops.
   Shares a validated `llggraph` LLIR v2 frontend across two backends:
   `llgemit` (AOT RXAS emission) and `llgdynamic` (direct source/module IR
   interpretation over `rxfnsl-execute` `llirexecute` and `rxinvoke`).
5. **Compatibility Dispatcher, Documentation and Legacy Retirement:** Compatible
   `bin/rxc` command with shared compiler selection (`options levelb/levelg/levelc` and `-l`
   routing), per-compiler user/architecture/conformance guides, a definitive
   5-compiler comparison matrix (`docs/books/crexx_language_reference/compiler_matrix.md`
   and `langtools/compilers/doc/comparison-matrix.md`), and retirement of legacy
   C `rxc`/`rxc-c`, `third_party/lemon`, `third_party/re2c` and
   `platform/encoding.re`.

**Approved constraints, shared ownership and exclusions (`DEC-01`–`DEC-05`):**

- **Pure-Rexx and No-Python Policy:** No C/RXPA or LLVM/RXIR compiler-pass shims,
  no delegation to legacy C compiler services, and no Python in new toolchain
  tools, build rules, generators or post-bootstrap checks. C `rxc` remains the interim public
  compiler and a differential oracle; its confirmed bugs (`ITERATE` missing
  `sigpop` unwind in `rxcp_emit_flow.c`; `OP_AND`/`OP_OR` call-result `expose`
  register aliasing in `rxcp_emit_reg.c`; whole-aggregate AST inline copy blowup)
  must not be reproduced.
- **`DEC-01` (B vs G dialect boundary):** `rxc-b` retains automatic attribute
  slot assignment alongside optional explicit `with register.N[.view]`, 1-D
  arrays and authored `ASSEMBLER`, and excludes exits, `PARSE`, `<eq>` and
  `TASK`/`DO PARALLEL`. `rxc-g` forbids `ASSEMBLER` and `with register.N`
  (automatic class layout only) and owns multi-dimensional and mutating arrays
  (`APPEND`/`INSERT`/`REMOVE`/`CLEAR`), `<eq>`, built-in `PARSE`
  (`rxparse.cursor`), `PULL`/`PUSH`/`QUEUE`, `TRACE`, `TASK`/`DO PARALLEL`
  (`RXTB` sealing) and sandboxed user exits (exit binaries compiled as Level B;
  replacement fragments re-parsed strictly as Level G).
- **`DEC-02` (Level G interpreter boundary):** Level G interpretation covers
  direct file/module execution (`rxc-g --run [--] file [arg ...]`, `crexx --run`
  and bounded embedded/browser IR execution via `llgdynamic`). In-language
  dynamic `INTERPRET <string>` inside statically typed Level G frames is
  excluded.
- **`DEC-03` & `DEC-04` (Layout and staging):** Production compilers live under
  `langtools/compilers/{common,levelb,levelg,levelc}`; `rxc-boot` stages under
  `compiler/boot/` alongside legacy `rxc` until `CC-STEP-08` retirement.
- **`DEC-05` (Editor highlighting):** `--syntaxhighlight` for B, G, C and `rxpp`
  uses Level L `llrecover` + `llsource` token/damage projection rather than a C
  `rxclib` parser.
- **Named shared owners:** `lib/rxfnsl/` owns `lllanguage` (`LFP1`), `llast`,
  `llsource`, `llrecover`, `llproperties`, `llir` v2, `llirservices`,
  `llirgraph`, `llireffects` (`formalborrow`, `callabi`, `switchplan`),
  `llirinline`, `llrxas`, `llrxbin`, `llrxgraph` (`RXTB`) and `llirexecute`.
  `langtools/compilers/common/` owns `llscalar`, `lltypedimports`, `llsrcmap`,
  `lldynamicbudget` and `lldynamicobserve`. `langtools/{rxas,rxlink}` owns
  Tier-2 `RXI1` sealing/optimisation and Tier-3 cross-module splicing/`--gc-procs`.
  `interpreter/rxvminvoke.c` owns the VM `rxinvoke` call bridge.

**CC-STEP-07 package and driver checks (CC-AC-06/07).** Import both G
services into the SDK. Forward a leading `crexx --run` to the sibling
`rxc-g` before build-file selection. Preserve the argument vector and
exit status. Check source execution, empty and option-like arguments,
build-file suffixes, a missing input and absence of emitted files.
Keep the ordinary compiler selection unchanged. Verify the package with
the matching VM on each host before switching published versions.

### Stable acceptance criteria (`CC-AC-01` – `CC-AC-10`)

| Criterion | Observable pass condition and verification check |
|---|---|
| **CC-AC-01** | Definitive 5-compiler comparison matrix and per-compiler user, architecture and conformance guides are published. Maintained positive and negative checks verify that G-only constructs (`TASK`, `DO PARALLEL`, `<eq>`, `PARSE`, multi-dim/mutating arrays, user exits) fail closed with located diagnostics in `rxc-b`, and B-only constructs (`ASSEMBLER`, `with register.N`) fail closed in `rxc-g`. |
| **CC-AC-02** | Hand-written ISO C99 `rxc-boot` builds warning-free on AppleClang, GCC, MinGW and MSVC with zero `lemon`, `re2c`, `platform/encoding.re` or `rxbvml` dependencies, rejects malformed inputs without partial output, and passes permanent regressions for `ITERATE` `sigpop` unwind and `OP_AND`/`OP_OR` exposed-argument call-result isolation. |
| **CC-AC-03** | `rxc-boot` + `rxas-boot` seed Stage-0 libraries and Stage-1 `rxlink`, `rxlang`, `rxas` and `rxc-b` (`G0`); `G0` builds `G1`; `G1` builds `G2`. (a) **Baseline `GEN-01` corpus** (`lib/rxfnsb`, `lib/rxfnsl/{rexx,rxas,assemble,analysis}`, `langtools/{common,rxlink,rxas,rxdas,contract,rxlang}` and `levelb`) achieves byte-exact `G1 == G2` `.rxas`/`.rxbin` convergence in `CC-STEP-04`; (b) **Expanded Release 1 compiler closure** adds promoted `langtools/compilers/{common,levelb,levelg,levelc}` once `CC-STEP-02/03/05` land. Execution checks run on `rxbvm` and `rxtvm` on threaded hosts (`rxbvm` only on MSVC). |
| **CC-AC-04** | Promoted `bin/rxc-b` compiles 100% of repository `options levelb` libraries, plugins, tools and Level B test suites with `research/` absent, matching independent semantic expectations and differential checks against legacy `rxc` (excluding documented legacy `rxc` defects). |
| **CC-AC-05** | `levelc` promotes to `langtools/compilers/levelc/` (`bin/rxc-c`, `bin/llrexx`) using pure-Rexx `lltypedimports` instead of `langtools/native/rxcontract.c`, resolving the target collision with legacy C `rxc-c` (`compiler/CMakeLists.txt:186,243`); all 87 `^llcompiler_c_` registrations (25 instructions including `INTERPRET`, 95 BIFs, `RCMD-AC01..07`, `RBROW-AC01..04`, `CHL-AC01..03`) pass across `rxbvm` and `rxtvm` on threaded hosts (`rxbvm` on MSVC) with `research/` absent. |
| **CC-AC-06** | Promoted `bin/rxc-g` (authored 100% in `options levelb -x`) compiles all repository `options levelg` libraries, drivers and suites (`lib/rxfnsg/*`, `lib/ui/*`, `rxsqlite_address`, `globalv_address`, `crexx_build_worker`, `graph_worker`, OOP, multi-dim/mutating arrays, `PARSE`, `TASK`/`DO PARALLEL` `RXTB`, and user exits) and passes on `rxbvm` and `rxtvm` on threaded hosts (`rxbvm` on MSVC). |
| **CC-AC-07** | `rxc-g --run [--] file [argument ...]` (and embedded `llgdynamic` over `llirexecute` + `rxinvoke`) executes Level G programs (scalars, classes/interfaces, arrays, references, `ON SIGNAL`, `ADDRESS`, `PARSE` and compiled B/G/RXPA calls) directly from source with zero `.rxas`/`.rxbin` emission, bounded fuel/memory refusal, cleanup/module release, accurate `.srcmap` line diagnostics and AOT outcome parity. |
| **CC-AC-08** | `llperf scale` verifies $0 < \alpha \le 1.15$ across $N = 16..256$ equivalent procedures/classes for `rxc-b`, `rxc-g` and `rxc-c`; Release `rxforge -O2` builds meet Pure-Rexx performance budgets; representative emitted RXAS witnesses match handwritten targets for Tier-1 `llirinline`/`formalborrow`/`switchplan` and Tier-2 `rxas` `RXI1` sealing. |
| **CC-AC-09** | Ordinary source, installed SDK, automatic workflows and normal QA use the Rexx compilers with no C frontend or parser generator inputs. Verify the bootstrap, compiler exits, highlighting, native providers, mainframe harnesses and installed command selection. Only an explicit legacy build may use the C frontend, `third_party/lemon`, `third_party/re2c` or `platform/encoding.re`. |
| **CC-AC-10** | Zero compiler warnings and clean normal Debug/Release plus maintained macOS/Linux ASan/LSan component-memory gates (`tools/asan-run.sh` on `rxc-boot`, `rxas-boot`, `rxbvm`/`rxtvm`, `rxinvoke`, `rxforge`) with any finding logged as `SAN-nnn` in `docs/SANITIZER-WORKLIST.md`. |

### Sequenced steps, dependencies and gates (`CC-STEP-01` – `CC-STEP-09`)

| Step | Criteria, dependencies, coordination gates and status |
|---|---|
| **CC-STEP-01 — done** | Recorded approved `LLCOMP-R1` scope, decision sources, `DEC-01..05`, `CC-AC-01..10` and `CC-STEP-01..09` in `research/level-l/compilers/PLAN.md` (`CC-AC-01`). RXAS shared-boundary gate approved (18 December 2026); Build Steward granted isolated `CC-STEP-04` window and dedicated Debug build tree (18 December 2026). |
| **CC-STEP-02 — implemented** | Extracted `langtools/compilers/common/` (`llscalar`, pure-Rexx `lltypedimports` over `llrxbin`/`llbinmeta` + `llrxascatalog.core_declaration`, `llsrcmap`, `lldynamicbudget`, `lldynamicobserve`); retired `langtools/native/rxcontract.c` (`llcontract` cleaned from `langtools/CMakeLists.txt`, `CrexxPackExecutable.cmake`, `CrexxBuildStages.cmake`, `ports/single-threaded/CMakeLists.txt` and `test_cmake_catalogue.py`); renamed legacy C `rxc-c` to `rxc-c-legacy` at `compiler/CMakeLists.txt` (preserving `rxcc_lib` + `test_rxcc_frontend` until `CC-STEP-08`) and promoted pure-Rexx `langtools/compilers/levelc/` (`bin/rxc-c`, `bin/llrexx`, `bin/llrexx.rxbin`, `bin/llctarget.rxbin`, `bin/llcbrowser.rxbin`, `bin/llccompiler.rxbin`, `bin/llcdynamic.rxbin`) in `stage-c-rexx-tools` / `stage-product`; added RXAS-owner-approved counted-`CALL` `LINK` signal-unwind veto in `lib/rxfnsl/rxas/llrxi1splice.crexx` with dual handwritten RXAS witness in `langtools/rxlink/tests/check_llrxlink_parity.crexx`. The AppleClang Debug panel passed with research enabled, including all 87 `^llcompiler_c_` registrations. The production configuration separately passed promoted compiler smoke on both VMs, typed import projection, package closure, linker parity, research isolation and install inventory. The compiler owner still needs to make the 87 cases runnable with `research/` absent and verify `CC-AC-05` on macOS, Linux, MinGW and MSVC (`rxbvm` only on MSVC). The maintained two-host `CC-AC-10` sanitizer panel remains open. |
| **CC-STEP-03 — implemented** | Enabled `crexx_add_staged_subdirectory(analysis)` in `lib/rxfnsl/CMakeLists.txt` (`seed_rxfnsl_analysis`); promoted `langtools/compilers/levelb/` (`bin/rxc-b`, `bin/llbcompiler.rxbin` with public C `bin/rxc` preserved until the Level G gate); closed remaining Level B deltas (`DO ... FOR`, mid-body `NUMERIC`, `ASSEMBLER DO...END` and `func()` operands, `with register.0` views/flags, non-destructive `setflags 256` (`REGTP_VAL`) preserving library/user register flags, `.string -> .boolean` `stoi`+`itob` `CONVERSION_ERROR`, `.binary` `bcopy` component transport, `options ... srcmap`, cached `--lexer-in` Unicode 17.0.0 XID lexing, sibling `.crexx` + split-namespace `-i` `.rxbin`/`--import-rxas`/`contracts/*.rxbin` discovery, CLI driver flags); switched `CrexxToolDependencies.cmake` `CREXX_BOOTSTRAP_PRODUCERS=ON` `rxc -> rxc-boot` and `CrexxBuildStages.cmake` Stage-1 `bin/rxc-b` and `bin/rxc`, with default `CREXX_FORGE_DEBUG_TOOLS=ON` AOT forging for native Debug tool executables and `--forge-tools` on `llcompiler_b_generations`. AppleClang Debug passed full Stage-0/Stage-1/Stage-Product build warning-free, `levelb_promoted_smoke_{rxbvm,rxtvm}` (`35/35`), product/install inventories, package closures, `production_research_isolation` (`research/`-absent), all `^llcompiler_b_` checks including `llcompiler_b_generations` (`438` files, byte-exact `G1 == G2`, `opt_level=1|forged=1`, dual-VM `rxbvm` + `rxtvm` `G2` consumer), `rexxscript` suites and build-system audit (`21/21`). Linux, MinGW and MSVC proof (`CC-AC-03`, `CC-AC-04`), expanded `levelg` generation closure (`CC-AC-03` (b)), Release timing verification (`CC-AC-08`) and the maintained two-host `CC-AC-10` sanitizer panel remain open. |
| **CC-STEP-04 — implemented** | Authorised isolated window (`compiler/boot/**` + `add_subdirectory(boot)` in `compiler/CMakeLists.txt` only; **no default producer switch, dispatcher edit or target retirement in this step**). Implemented C99 `rxc-boot` (scanner, recursive-descent/Pratt parser, RXBIN/sibling/`.rxas` contract binder, unoptimised RXAS emitter, `ITERATE` `sigpop`, call-result register isolation and native `ADDRESS` `:name[]` array/stem request lowering). The standalone `rxc_boot_regressions` test needs no Level B library. The smoke tier also prepares the library for `rxc_boot_address`. AppleClang Debug and Release, focused sanitizer checks and the baseline `GEN-01` convergence and dual-VM checks in `CC-AC-03` (a) passed. GCC, MinGW and MSVC proof under `CC-AC-02`, the promoted compiler closure in `CC-AC-03` (b) and the maintained two-host `CC-AC-10` panel remain open. |
| **CC-STEP-05 — implemented** | Seeded `langtools/compilers/levelg/` (`levelg.rxl`, `llgsymbols`, `llgparse`, `llgfront`, `llggraph`, `llgbody`, `llgemit`, `llgcompiler`, `llgcompilecli`, `rxc-g`, `README.md`, 100% `options levelb -x`) over shared Level L services, forbidding `ASSEMBLER` and explicit `with register.N` in G sources while importing Level B `.attr 0..N` RXBIN layouts (`packedfloat`/`packedint`), enforcing automatic class layout, Unicode 17.0.0 XID lexing, `llsrcmap`, multi-dimensional/bounded/mutating arrays (`APPEND`/`INSERT`/`REMOVE`/`CLEAR`), `<eq>`, `<packed..*>` catchable `OUT_OF_RANGE` `ichkrng` guards, `ON SIGNAL`, `ADDRESS` and built-in `PARSE` (`rxparse.cursor`)/`PULL`/`PUSH`/`QUEUE`/`TRACE`, and retired `research/level-l/compilers/{typed,levelg}/` (`CC-AC-01`, `CC-AC-06`, `CC-AC-08`). AppleClang Debug passed `levelg_promoted_smoke_{rxbvm,rxtvm}` (`54/54`), `levelg_product_inventory`, `levelg_package_closures`, representative RXAS witness checks and `work_scaling_16_256` ($\alpha \in [1.005, 1.031] \le 1.15$). Cross-platform Linux/MinGW/MSVC proof, `research/`-absent isolation and Release timings remain open (`CC-STEP-09`). |
| **CC-STEP-06 — implemented** | Implemented `llgtask.crexx` (`: task` procedures/methods, interface `: task` contracts, receiver-typed homonymous `: task` vs ordinary method resolution, overlapping task calls, `DO PARALLEL [USING ...]`, `llrxgraph` 80-byte `RXTB` v1 task-barrier sealing, soft `concurrency` contract auto-loading for imported `tag 19` task callables) and `llgexits.crexx` (Exit Protocol V2 pre-scan/plan/process execution of Level B exits via `rxinvoke` with strict Level G fragment re-parsing and `extraneeds` import splicing); applied approved corpus cleanups (`lib/rxfnsg/rexx/packednumeric.crexx`, `lib/rxfnsg/rexx/llm.crexx`, `tools/build-system/levelg/build_stage_g.crexx`, `compiler/exits/query/Query.crexx`, `compiler/exits/rexxscript/RexxScript.crexx`) and split `rxunicode` (`rxunicode-core` + `rxfnsg`) lookup in `llbsymbols.crexx` (`CC-AC-06`). AppleClang Debug passed `levelg_corpus_{rxbvm,rxtvm}` (`31/31`, including pure-Rexx Stage-G `rxfnsg.rxbin`, `rxfnsg` math/packed/Unicode/HTTP/LLM suites, all 10 portable `lib/ui` modules + 6 UI suites, `rxsqlite_address`, `globalv_address`, `crexx_build_worker` and `graph_worker`). Linux, MinGW and MSVC qualification remain open. |
| **CC-STEP-07 — implemented** | Extended `interpreter/rxvminvoke.{c,h}`, `interpreter/rxvmload.c` and `interpreter/rxvmintp.c` (`rxinvoke.member_catalogue` procedure/method/factory/interface dispatch, multi-D array & `expose` writeback, active RXPA session TLS context) and deferred `rxvm_jit_auto.c` `warm_frames` invalidation when `loadmodule()` runs inside an active forged caller's cold subcall; implemented `llgdynamic.crexx` and `llgruncli.crexx` (`bin/rxc-g --run [--] file [arg ...]` and `bin/llgdynamic.rxbin`, verified free of `rxfnsl-rxas`/assembler/linker closure) over `rxfnsl-execute` (`llirexecute` + `rxinvoke`) (`CC-AC-07`, `CC-AC-10`). AppleClang Debug and focused AppleClang ASan (`tools/asan-run.sh` on `rxbvm`, `rxtvm`, `fs`, `cstream`, `_rxpa_invoke_native`) passed `rxpa_invocation_{core,native,values}_{rxbvm,rxtvm}` and `levelg_dynamic_{rxbvm,rxtvm}` (`13/13` checks on both normal Debug and ASan `rxbvm`/`rxtvm` with zero warnings and `live_allocations=0`). Build Steward `CrexxLevelPackage.cmake` (`llgdynamic`) and `driver/crexx.crexx` (`--run`) wiring, Linux ASan/LSan leak proof and Windows qualification remain open. |
| **CC-STEP-08 — in progress** | After CC-STEP-04 through 07, move the public command and library producers to Rexx. Isolate compiler-specific C services and generator targets under the optional `rxc-legacy` build. Check independent native consumers and the default and manual Actions paths (CC-AC-09). |
| **CC-STEP-09 — todo** | Depends on `CC-STEP-07` and `CC-STEP-08`. Complete per-compiler guides and the Definitive Comparison Matrix, run `llperf scale` ($\alpha \le 1.15$) and Release `rxforge -O2` timings, verify `research/`-absent build/install/smoke/comprehensive and macOS/Linux ASan/LSan panels, and hand off to `crexx-build-steward` (`CC-AC-01`, `CC-AC-08`, `CC-AC-10`). |

## LLCOMP-STEP07C — Native provider contracts

This follow-on to STEP07B supports [GEN-01](../toolchain/PLAN.md#gen-01--level-b-generation-set).
The native SDK produces declarations at plugin build time. The pure Level B
compiler reads RXBIN through the shared Rexx decoder and never loads a native
plugin to discover declarations. Keep exits disabled and PARSE excluded.

| Criterion | Acceptance and verification |
|---|---|
| BC-AC01 | Accept an owned procedure definition, or an imported exposure with matching callable ID and provider metadata in a zero-instruction module named for that provider. Reject accidental re-exports through consumers. Test mismatched names, code-bearing modules and ordinary packages. |
| BC-AC02 | Preserve the native identity on resolution and emit the provider declaration directly after the callable signature. Check tag 20 through rrxas, llrxlink and runtime autoload for filesystem procedures and a native class on both VMs. |
| BC-AC03 | Rebuild the Level B generation set from source with the contract directory separate from executable inputs. Require exact artifact convergence and a G2 consumer under both VMs. Keep the normal compiler suite and ordinary production builds independent of the generation check. |

1. **BC-01** (AC01–02, done). Establish independent provider and ownership
   expectations, implement import and emission, then verify both SDK formats.
   An interface-only factory call requires all visible native candidates for
   its interface and selector. Verify autoload without a direct concrete call.
2. **BC-02** (AC03, done). After BC-01, run the explicit generation test.
   Repair compiler defects with focused witnesses before requalifying the affected inputs.
   * **BC-02a**. Check class-side match selection, paired factory signatures
     and dynamic dispatch with independent winners, ties, chained temporary
     receivers and rejection cases.
   * **BC-02b**. Check source-derived global and constant types, indexed
     places, and private cells for temporary actuals of fixed exposed formals.
     Resolve local and qualified names to the same class for arrays and
     references. Test sliced binary comparison with a preserved offset.
     Preserve existing named aliases and reject invalid variadic tail arguments.
   * **BC-02c**. Reconcile the SDK's explicitly imported names and declarations
     against their owning interfaces. Validate the current BIF and SDK
     selectors through the generation harness and small independent consumers.
   * **BC-02d**. In the generated catalogue, each shared binary must have
     one immutable definition. Emit a named RXAS binary constant and teach
     the shared record validator its operand kind. Validate load and slice
     reads against handwritten RXAS, including an index reused after BCMPB.
     Check the binary width aliases and SIZEOF against the language table.
   * **BC-02e**. Preserve imported array wire signatures and use established
     open-bound spellings on local declarations. Verify native and pure
     consumers. Check explicit slot mappings, SYNTAX handler selection and
     fresh local array cardinality across repeated calls.
   * **BC-02f**. Check the first self-compiled command before a full rebuild.
     Parenthesised operands, reference expressions and all SELECT arms must
     write the same expression result in the enclosing scope. Compare G0
     and G1 on nested arithmetic by executing independently expected outcomes.
   * **BC-02g**. BLEN and fixed binary reads consume the current field
     without mutating it. For indexed storage, borrow only across the
     immediate catalogue instruction, then unlink. Keep explicit value
     transport across calls and observations. No alias analysis is needed.
     Compare with the handwritten binary-field target and repeat the same
     G1 compiler input, checking exact output and time in the LR parse.
   * **BC-02h** (`R1OPT-AC01`, `R1OPT-AC02`, `R1OPT-AC04`, done; Release verdict
     approved 14 December 2026). Qualify local class and interface wire types in emitted
     `.meta` and `rxsig1` descriptors even when the source file omits an explicit
     `namespace` clause, so `llrxlink` and `rxlink` validate interface factory
     and covariant method contracts consistently (`llcompiler_b_implicit_ns_factory`).
     Enable `RXI1` sealing (`rrxas --opt-level 0 --seal-inline`) and link-time
     splicing in `generation.crexx`. Adopt shared Level L IR formal-borrow
     summaries (`llireffects.formalborrow`), lean call-window `setflags`/`link`
     lowering (`llireffects.callabi`), and pure `.int` `=` / strict `.string`
     `==` constant-arm `SELECT -> .jtable auto` lowering (`llireffects.switchplan`
     + `llrxas` `.jtable auto`) under
     [`R1OPT-PHASE3`](../toolchain/PLAN.md#approved-release-1-toolchain--shared-level-l-optimisation-plan-r1opt-phase14-13-december-2026)
     in `lib/rxfnsl/` for reuse across Levels B, G, C, N and O (`llcompiler_b_phase3_lowering`).
   * **BC-02i** (`R1OPT-AC05` / `4F`, done; Release verdict approved
     14 December 2026). Refine inline `assembler` operand pinning and `raw` IR
     effect summaries in [`llbbody.crexx`](../../../langtools/compilers/levelb/llbbody.crexx),
     [`llbir.crexx`](../../../langtools/compilers/levelb/llbir.crexx) and [`llbemit.crexx`](../../../langtools/compilers/levelb/llbemit.crexx)
     so read-only non-link/non-ref inline assembly operands remain eligible for
     shared `formalborrow` zero-copy entry elision (`length`, `pos`, `substr`,
     `strip`), lower constant-default optional arguments (`?arg` + default) in a
     single `readarg` pass without duplicate flag tests, and fold constant
     counted-loop `BY` steps with `advance`-local `+1` increments enabling
     downstream RXAS `bctp` fusion (`llcompiler_b_phase3_lowering`).

The [generation check](tests/levelb/generation.md) qualifies the selected
Level B toolchain on the local host. It checks nested arithmetic with G1,
compares complete G1 and G2 outputs and runs the G2 SDK consumer on both
concrete VMs. The [compiler guide](../../../langtools/compilers/levelb/README.md) describes the native
declaration and autoload boundaries. Promoted to `langtools/compilers/levelb/` in `CC-STEP-03`.

## LLCOMP-STEP07B — Level B compiler and pure-Rexx pipeline

Adrian's Level B assignment extends the earlier C-only scope below. Deliver a
separate research service and command on the current host. The native build
seed may translate the implementation. Compiling a user's program runs only
Level B and shared Level L services, with ordinary file I/O. No C source
compiler, exit, native contract reader, LLVM or RXIR pass participates. Keep
the C and G products independent and the production default unchanged.
The Level B bootstrap runs with compiler exits disabled (`-x`). Adrian
excluded a full `PARSE` instruction from this profile. Diagnose it at the
source clause. The Level L grammar recogniser and the existing Classic C
`PARSE` tests have separate responsibilities.
Full B1/B2/B3 self-hosting, replacement, publication and wider platform
qualification remain separate milestones.

| Criterion | Observable acceptance |
|---|---|
| B-AC01 | A compiled Level L grammar builds a clause tree with original byte spans. A reusable request returns located syntax, type and import errors for bad inputs, including C/G-only syntax, PARSE, task, exits and untyped stored fields. Check malformed, empty and nested sources and the line and byte anchors. |
| B-AC02 | Compile and execute typed scalars, arrays and bounds, global and local storage, arithmetic, logical and string expressions, casts, block expressions, selection, loops and transfers, numeric settings, ADDRESS and structured signals. Check both sides of branches, error paths and cleanup. |
| B-AC03 | Procedures, initializers, references, exposed, optional, default and variadic arguments, interfaces, implements, factories, attributes and methods retain their contracts through imports from standalone and linked RXBIN 008 images across ordered roots. Test omitted/present, aliased/isolated and stale or invalid contracts. Explicit typed fields receive one-based slots. |
| B-AC04 | Validate assembly and binary, packed, bit and reference intrinsics using the generated catalogue. Assemble every witness via both assemblers. Reject invalid operand shapes and all retired metadata, carriers, opcodes and entry forms. Verify source anchors, callable and class metadata. |
| B-AC05 | Checked LLIR v2 retains traps and effects. Use shared exact folding, branch pruning, forwarding and unread private-store omission. One generation of resolved non-recursive local calls uses llirinline with exposed caller slots and isolated value inputs. Compare handwritten off/on targets and runtime state, including aliasing and arithmetic failures. |
| B-AC06 | Check typed transports, immediate and compare/branch selection, register reuse, disjoint call windows, value flags and link lifetime against handwritten RXAS. The catalogue spells the fixed zero-argument form `call R,P` and the next four `call1` through `call4`. Use counted calls for higher or variadic arity. |
| B-AC07 | The request bounds work, depth, bytes and registers. Failure publishes no partial output and preserves a prior CLI destination. Measure complete work and serial elapsed time separately on 16, 32, 64 and 128 equivalent procedures. Every adjacent log2 growth exponent must be at most 1.15. Use indexed lookup, geometric growth and chunked output. |
| B-AC08 | With B, C, G and target I/O selected, compile provider and OOP/intrinsic consumer with llrxc-b, assemble via rrxas at level 1, inspect binary RXI1 tag 16, compare llrxlink off/on call shapes and run on rxbvm and rxtvm. Run two unchanged repository modules through the Rexx path with independent expected behaviour. |
| B-AC09 | Check the optional service image and packed CLI, frontend isolation, inventories, closures, all registered C/G compiler tests and a separate production-only isolation configure. Require warning-free builds, no WORDPOS calls in changed B files, clean whitespace and an unstaged handoff. |

The reviewed interface gives the frontend ownership of the grammar, clause
projection, declarations, source spans and RXBIN imports. The body builder
resolves statements, expressions, types and control into the B IR adapter.
It declares functions before bodies and attaches used import metadata after
resolution. The adapter owns the checked module, shared semantic edits and
catalogue-checked selection via llrxas. The assembler owns physical cleanup
and sealing. The linker owns cross-module expansion. The CLI alone publishes
through llfileoutput. A request never starts a child compiler.

| Step | Dependencies and status |
|---|---|
| B-01 | Scope and review the contracts above, reserve the checkout and isolate the build. Done. |
| B-02 | After B-01, author independent assembly targets before examining emitted RXAS. Implement frontend, imports, body and request. B-AC01–04, B-AC07. Done. |
| B-03 | Integrate checked IR, aliasing and selector with B-02. Inspect the smallest witness first and verify off/on and failure cases. B-AC04–07. Done. |
| B-03a | B-AC03–04. Resolve unqualified types in a provider's metadata against its own namespace before looking up short names in the caller. Use the existing indexed-place and statement cleanup paths for inline assembly operands. Check a consumer importing both SDK `rules` classes and array source and destination operands against exact values on both VMs. Compile and assemble `lllanguage` and `llir` unchanged. Done. |
| B-04 | After B-03, exercise both assemblers, sealed packages and real consumers. B-AC08. Done, including [RXI1-STEP09A](../toolchain/PLAN.md) and the numeric consumer in both linker modes. |
| B-05 | Freeze inputs, run the scaling ladders and regression/isolation panels, reconcile documentation and report remaining gaps. B-AC07–09. Done for the local research profile. Run the Release timing ladder in isolation from other builds and test runs. |

## Classic C research closure

## Cross-component baseline review

The completed code, architecture and user-guide review covers shared Level L,
implemented RXAS services and research compilers. Its selected repairs and
documentation reconciliation are qualified for the reviewed local baseline;
the [retained-contract boundary](../toolchain/PLAN.md#retained-contracts)
keeps that qualification separate from wider delivery.
Compiler-owned repairs preserve located child syntax diagnostics and restore
enclosing TRACE mode/format after normal or abrupt COMMAND teardown, retaining
primary and cleanup conditions. Existing C acceptance below remains complete
for its stated scope; the selected local baseline milestone is complete. It
introduces no B/G features, self-hosting, universal conformance or competing scope record.
The C/G profile and wider qualification limits remain unchanged.

The implemented [compiler-prepared inlining contract](doc/backend.md#ownership-and-public-surface)
uses only the existing research G static procedural profile as its first compiler
consumer of shared IR cloning. It adds no G syntax or language coverage. Native B
remains the build seed; Classic C's activation/pool/dynamic calls remain ordinary
calls. Its selected functional qualification is complete for that static profile;
it does not extend completed CFC acceptance or establish wider language delivery.

The qualified assignment-TRACE placement repair serves CFC-AC03/06.
The emitter places an assignment event after successful `poolwrite`
and before the existing pool-reference cleanup on that same control path,
using the already selected authored clause; it suppresses later duplicate emission.
An event must not inherit a following join's address and observe a value from
an unreached arm. Runtime instructions, value registers and the maintained
authored-value oracle remain unchanged: no extra instruction, snapshot or
metadata fence is selected. Existing assembler TRACE rewrite authority may
omit or relocate an event only while preserving truthful reached observations.
Placement is implemented and qualified through the selected source-generated
TRACE checks. This does not expand practical TRACE coverage or establish wider
qualification.

## Vision and current scope

The bounded C research acceptance is complete for the stated profile, selected
panel and documented limitations. The Classic C implementation uses
Level B and Level L parsing, IR, transformation and RXAS emission. Native B
is its build seed; C requests never delegate to a native source compiler.
Completion here means the agreed research profile has meaningful instruction,
BIF, state/error and emitted-code checks, with known defects and limitations
recorded honestly. It is not universal Rexx conformance or production readiness.

The selected qualification is the existing Classic instruction/BIF panel plus
four compact dynamic interaction cells and one current-default authored-TRACE
control. The earlier bounded baseline comprises 79 Classic C registrations and
21 support cells. The current configured two-VM `^llcompiler_c_` selector has
87 registrations, including supplemental component, COMMAND/browser and compact
interaction controls; it no longer names only the earlier 79-cell base. These
are test registrations, not counts of independent language cases or new G
qualification. The current cross-component milestone owns its selected replay;
documentation or selector-only edits do not independently commission a full panel.

Only a local commit is authorized. G/B language work, self-hosting, default
replacement, release, publication, installed/platform qualification, sanitizer
campaigns and production performance verdicts are outside this closure. Existing
repository SAN findings and their worklist/closure obligations are unchanged;
this scope neither repairs nor certifies them.

Three documents own the enduring C account:

- [User guide](doc/levelc-user-guide.md): syntax, commands, APIs and examples.
- [Architecture](doc/levelc-architecture.md): components, algorithms, ownership,
  runtime boundaries and wire contracts.
- [Conformance and known limitations](doc/levelc-conformance.md): admitted
  instruction/BIF profile, independent expectations, deviations and known defects.

## C-first delivery milestone

The useful CFC identifiers below now describe this bounded research acceptance.
Broader original delivery/replacement outcomes remain unqualified under
[future work](#outside-current-c-closure); they are not hidden prerequisites.

| Stable criterion | Observable research acceptance |
|---|---|
| **CFC-AC01** | Conformance accounts for LC-I-01–25 and all 95 BIF names, linking their existing independent cases and exact bindings. Unsupported, unverified and defective behavior has an explicit disposition; native passes are not new-C proof. |
| **CFC-AC02** | The selected Classic panel covers admitted expressions, numeric/string/Unicode values, symbols/pools/EXPOSE, PARSE/ARG, control and calls, including state, order, errors and limits. Known limitations remain visible rather than weakening existing oracles. |
| **CFC-AC03** | Selected activation, SIGNAL/CALL conditions, RETURN/EXIT, clause/source/TRACE and diagnostic checks preserve normal, abrupt and nested behavior. The compact interactions distinguish compiler build, semantic IR, assembler and target-VM axes. |
| **CFC-AC04** | Existing configured host/provider/ADDRESS/queue/stream controls retain their independent values, failures and ownership checks. This establishes their exercised research environment, not declared-platform coverage. |
| **CFC-AC05** | INTERPRET and Rexx source calls use the same C frontend/IR execution, live state and checked resumption/transfer ownership. Existing lifecycle/limit cases and the selected nested/source-call interactions retain their expected outcomes. |
| **CFC-AC06** | The six representative RXAS areas have a meaningful disposition. Separate instructions, literals/metadata, caller/helper and hot/cold work; preserve ABI, numeric, source/error and TRACE observations. Structural counts are not speed claims. |
| **CFC-AC09** | Shared B owners retain values, pools, activation, BIF and host behavior; C does not introduce a second runtime algorithm or depend on G aggregation. |
| **CFC-AC11** | Existing request/result, frozen graph and runtime owners retain bounded failure, stale/foreign refusal, cleanup and prior-output preservation. No native-memory/SAN qualification is inferred. |

## Remaining actions

**BQA-AC01–04** retain the useful rules for finite case coverage, meaningful
oracles, independent axes and proportionate test cost. The former comprehensive,
Release, installation, platform, SAN and measurement commissions are not part of
this revised C research closure. Report selected outcomes in conversation;
retain no timing tables, hashes, run receipts or completed chronology here.

| Stable step | Current status and dependency |
|---|---|
| **BQA-STEP01 — done** | The three C documents, known-limit inventory and links are consolidated. Unique wider obligations survive removal of obsolete C-only planning ledgers; CFC-AC01/02/04. |
| **BQA-STEP02 — done** | Reuse the unchanged Classic/support functional baseline and its repaired failure cells. Existing instruction/BIF/source/error/cleanup oracles remain intact; no G qualification claim. |
| **BQA-STEP03 — done** | The four compact dynamic contrasts and current-default authored-TRACE control retain their independent expected outcomes; CFC-AC03/05. Preserve their selected scope and unchanged default workload. |
| **CEP-STEP03 — done** | Six representative areas: typed/process bindings, authored PARSE, nested dynamic/condition resumption, source-loaded expression/CALL arguments, noopt/IR-off RETURN cleanup/calls and existing G cleanup/control. The last is retained prior consumer evidence, not new G scope. |
| **CEP-STEP04 — done** | Selected TRACE early-helper rejection and provenance-wrapper dispatch preserve their exact contracts and passed their existing structural/focused checks. |
| **BQA-STEP04 — done** | The selected checks, documentation and scoped local closure are complete. Publication and additional QA campaigns require their own authority. |

### Compact dynamic interactions

Extend only the existing dynamic checker and CMake registration. Preserve its
unchanged 43-case default, package/no-native-fallback guards, inputs, masks,
cleanup and independent expected outcomes. Existing `--only` selects named cases;
no new fixture, generic framework or runtime API is needed.

- `--mode opt|noopt` chooses the built C compiler, metadata and target adapter.
  The compiler host remains `rxbvm`.
- `--ir on|off` controls the existing worker's tenth request field; explicit `0`
  disables semantic IR optimization. The default remains on.
- `--vm rxbvm|rxtvm` chooses the application VM only.
- `--assembler opt|noopt` chooses ordinary RXAS or `rxas -n`; the default stays opt.
  The noopt contrast uses the existing emit-only worker, then assembles its exact
  published RXAS in the driver; default worker assembly and markers stay unchanged.
- Shared `llcdynamic` and its package-shape control remain the opt-built product,
  including when the selected C compiler is noopt. Bind identities to the actual
  selected images and options, never to a label alone.

Three one-axis contrasts select existing `live-once`,
`child-signal-resumes-group` and `source-call-expression-arguments`: noopt compiler
with IR on; opt compiler with IR off; and opt/IR-on with target `rxtvm`.
The fourth uses opt/IR-on/rxbvm with assembler noopt, selecting `live-once` and
`authored-trace`. Run one existing current-default `authored-trace` selection as
its control. A compact label may identify the four new C-only cells; preserve
existing test names, default workloads, locks, timeouts and preparation owners.
QA alone owns builds/execution; reuse prepared stages and unchanged valid results.

## Emission simplifications and conformance choices

| Stable opportunity | Current disposition and proof boundary |
|---|---|
| **CEP-P01 / CDDS — done for selected scope** | Bounded idle predicate and same-frame shared cold dispatch/hybrid routing. Preserve pending CALL/HALT/EXIT, captured decisions, source origins and cleanup. |
| **CEP-P02 / CCPK — done for selected scope** | Mutate only fresh unpublished single-owner packet chains, including proven SSA/slot transport. Shared prefixes retain value semantics; actual copies, omissions and abrupt cleanup remain required. |
| **CEP-P03 — first slice done** | Module-owned immutable catalogues retain exact identities; policies, pools, capabilities and invocation state remain mutable/local. Encoding and cache changes are future work. |
| **CEP-P04 — first repair done** | Canonical language-profile admission survives dead-op pruning. Runtime capability remains tied to admitted operations/entries; missing optional proof retains general behavior. |
| **CEP-P07 — future** | Selective guarded specialization/general compiled fallback requires exact invalidation, liveness, source/observations and resource proof. One-way IR state adoption is unselected; no JIT, epoch service or new VM/API is authorized. |
| **CEP-P05 / CEP-P06 — unselected** | Reduced observations or a static-only language would lose contracts. Neither is a default optimization; a concrete change requires Adrian's decision. |

INTERPRET invalidates affected mutable facts, not all immutable facts or local
freshness proofs. Further simplification must preserve errors, source/TRACE and
ownership. No broad optimization or performance campaign is commissioned.

## COMMAND interpreter and compiler run mode

This authorized development increment adds a standalone `llrexx.rxbin`, its
normal packed `llrexx` launcher, and `llrxc-c --run`. It does not expand language,
platform, VM/ISA or native-provider contracts or replace another interpreter.
Program input is a file initially; source-from-stdin and interactive input are
future work. Ordinary program PULL/LINEIN keep stdin unchanged.

| Stable criterion | Exact entry contract |
|---|---|
| **RCMD-AC01** | `llrexx [--] file [argument ...]` and `llrxc-c --run [--] file [argument ...]` use one shared source CLI implementation. `--run` is first-switch dispatch; existing compilation is unchanged. Run mode rejects compile-only metadata/output/provider/export/optimization switches. After the filename every token is program data. |
| **RCMD-AC02** | Match native Classic command argv: each trailing OS argument becomes one present ARG position, preserving empty/Unicode text; no arguments means zero positions. Do not reconstruct a shell tail. The owned host request retains its existing length-bearing/NUL API, while OS argv cannot carry embedded NUL. Read exact source bytes without adding an OPTIONS header. |
| **RCMD-AC03** | A source-only `llcdynamic.runprogram(source, COMMAND request, resourceBase)` facade returns an owned `RexxClassicHostResult`. Anchor request activation/pool/config/context, HostScope and root dynamic scope; use full-program `llcgraph`, setIR, inventory, registry/manifest, start and advance. Never masquerade as SUBROUTINE or interpret-group. |
| **RCMD-AC04** | Pump admitted SIGNAL landings and full IR internal calls until normal/RETURN/EXIT/failure. Preserve numeric/TRACE/source and existing cleanup, close all owners before returning, and retain primary plus cleanup conditions. Unsupported static/invoke boundaries fail explicitly; never replace them with an empty success. |
| **RCMD-AC05** | Usage errors return 2; direct source-file input errors return 1. Normal completion uses HostResult.commandStatus(), including existing absent/nonnumeric/whole-integer rules. After cleanup, typed frontend/runtime failures use existing signalrelay and VM diagnostics/status rather than becoming status zero or a new textual classifier. |
| **RCMD-AC06** | Default COMMAND configuration remains UTF8, NUMERIC 9/0/SCIENTIFIC, TRACE N and ADDRESS CREXX with current streams/selected queue through public request settings. Prepared provider bindings are empty in this first CLI; BIFs, existing native facilities and configured source resolution retain their owners. Runtime source search gets the explicit program directory and existing policy, without PATH discovery. |
| **RCMD-AC07** | The interpreter RXBIN contains only bootstrap, frontend/IR executor and ordinary runtime closure. It contains no RXAS selector, assembler, linker or native source compiler. The compiler command retains its compilation package, but --run calls the same facade and produces no RXAS/RXBIN or temporary compiled program. |

| Stable step | Current status and dependency |
|---|---|
| **RCMD-STEP01 — done** | Coordinator and independent source review of this whole entry/CLI/package contract before product edits. |
| **RCMD-STEP02 — done** | The source facade, shared CLI, standalone image/launcher and compiler dispatch use one runtime algorithm. Exact CMake/product dependencies and the owned cleanup projection are source-reviewed. |
| **RCMD-STEP03 — done** | The maintained COMMAND entry and owned-result controls cover SOURCE/ARG, empty/Unicode arguments, plain source/labels/recursion, INTERPRET/source-child resumption, status, ADDRESS CREXX, typed/input failures and cleanup/recovery. Both entry spellings and the runtime-only package retain their checked contracts. |
| **RCMD-STEP04 — done** | Representative entry RXAS, the agreed complete C panel and compact interactions, and enduring documentation are ready for the scoped local commit. Commit only authorized paths locally; no push or unrelated broad campaign. |

Keep the existing compiler-only `llrxc-c-linked.rxbin` and `imports-llrxc-c`
lean for internal compilation/worker consumers. `llccompilecli.run(argv)` owns
one unchanged compilation parser/body; the lean main delegates only to it.
A distinct `llccommand` main dispatches `--run` to `llcruncli` or compilation
to that same service. Only its separate rich import root/image feeds the public
packed `llrxc-c`. No ordinary compiler host acquires the COMMAND runtime or new
native-provider requirements. The standalone interpreter has its own
frontend/IR/ordinary-runtime closure.

Keep cleanup projection private: `scope.closeoutcome(?primary)` returns an owned
absent object or first cleanup event, including an active child's outcome.
Existing `close(?primary)` retains its no-primary relay/primary suppression
contract. The COMMAND facade records a returned cleanup event without erasing
an existing primary condition; no event list, native ownership service or wire
contract is added.

Batch reviewed slow-runner repairs before that freeze. The explicitly audited
44 private Python C cells, 24 existing weighted owner cells, four compact
contrasts and the COMMAND entry use one ordinary Unix admission of `floor(CREXX_QA_CTEST_JOBS / 5) + 1` processors per heavy cell,
bounding concurrency to four at the agreed 30-job setting. Their mutable
artifacts remain private and prepared inputs read-only. Keep the four direct
prepared-language VM cells serial. Preserve Windows and actual instrumented/
native-audit serial/lock policy, other G registrations, and every workload,
oracle, name, timeout and preparation edge; do not match future tests by regex.

The ARG shape check combines main, IF and post-EXIT contexts into one source/
blank pair and retains the original isolated CALL/RETURN pair. This reduces
eight C compilations to four per lane while keeping exact executable-shape
equality, including private labels and frame sizes, and the absence of parse-
source/execute helpers. Equal-width blanks replace `arg ,,,` with seven spaces
and `arg` with three spaces. Explicit clause delimiters prevent a comma template
from continuing into another context; source and control retain the same
positions. Keep all simple, refusal, fatal and runtime assertions and
registrations unchanged.

## Selected interpreter cost follow-up

The selected startup repair (**RCOST-01**) and removal of unused emitted location
state (**RCOST-02**) are complete for their focused research checks. The completed
C research closure and its documented limits remain unchanged; no G, VM/ISA or
broad QA work is added.

- **RCOST-AC01:** Reduce actual standalone `llrexx`/compiler `--run` preparation
  before the first program result. DFA/LR automata are already generated at
  build time; runtime materializes the definition and validates/indexes loaded
  data. Lazy preparation for first parse, INTERPRET or a source call can avoid
  unused initialization, but `llrexx` needs parsing immediately: merely moving
  the same cost there is insufficient; reduce the remaining first-parse work.
- **RCOST-AC02:** Preserve the one grammar/parser owner, exact source mapping,
  state, diagnostics, resource limits, initialization failures and ownership/
  cleanup. Reuse existing prepared products; the concrete startup mechanism
  requires source review and coordinator clearance before edits.
  RCOST-01/02 use existing formats and native VM/ISA mechanisms; RCOST-05 below
  owns the separate generic prepared representation.
- **RCOST-AC03:** Remove location-string loads only after all-use proof shows
  their values are overwritten before observation. Preserve source/control-entry
  metadata, TRACE, caught CONDITION/SIGL, IR source identities and the original
  typed payload/event through cleanup and outward relay; no replacement VM API.

| Stable step | Current status and dependency |
|---|---|
| **RCOST-STEP01 — done** | Identify remaining first-parse preparation and compare lazy, existing build-time prepared and narrower forms; peer the bounded owner/failure contract; AC01–02. |
| **RCOST-STEP02 — done** | The selected startup repair and focused real first-result, syntax, lifecycle and source-call checks are complete; AC01–02. |
| **RCOST-STEP03 — done** | Proved-dead location state is removed; representative RXAS and existing fatal-relay/source/payload checks qualify the selected scope; AC03. |

RCOST-01 reuses the single `llcheck` structural validator for root, grammar
limits, clause kinds, child bounds, alphabet and semantic-profile flags. Its
existing `run()` still computes the complete nullable/FIRST/FOLLOW, reachability
and admission facts. CFG production layout needs only structural admission;
nullable/FIRST demand the complete facts once, guarded by a retained readiness
flag rather than an extra analysis-method call on each query. Packed LR/DFA
identity, record validation and indexes remain unchanged.

The private C owner initializes only its lifecycle state eagerly. First use
constructs and checks a local definition, publishes it once into anchored module
storage, and retains ready/failed/reentry states. Invalid definitions publish no
borrow; an original typed preparation failure remains owned and is relayed on
later requests. Mutable requests and task-worker overlays keep their existing
ownership. Retain the existing scanner/parser readiness checks.

Eager complete analysis repeats facts not needed by a loaded table. Laziness
alone merely moves that cost to `llrexx`'s immediate first parse. The narrower
checked layout removes unnecessary first-parse analysis while preserving the
existing build-time LR construction's demand for full facts. RCOST-05 separately
owns the generic prepared representation. Existing shared structural/full-fact
controls, packed-image invalids and C cold/reuse/failure
controls guard the contract; QA also checks the actual first result and syntax,
source-call and interpreter lifecycle behavior without a new broad panel.

The existing absent-grammar control traps a second construction attempt. One
additional opt/rxbvm-only prepared-owner control forces actual reentry while
preparing, retains that error's provenance in a typed NUL-bearing payload, and
checks the cached event again after constructor locals have unwound. Compare
exact tag, physical binary component/bytes and original module/address; a counter
trap detects reconstruction. Separate fresh module instances cover absent and
typed failures; no reset/debug API or failure matrix is introduced.

RCOST-02 retains a private cold fatal-payload carrier in its existing role.
Only obsolete eager location loads, diagnostic cache/formatting and the
saved-location slot are removed. Source anchors, `.srcstep` flags/query identities,
faultline, captureline and public `failuremessage` ABI remain unchanged. Existing PROCEDURE
and SIGNAL structural checks retain original typed relay and full authored
span/clause/flag checks without requiring discarded diagnostic strings.

**RCOST-03 — future only:** Entry, numeric setup and transport simplification
requires context/liveness/alias proof, exact numeric inheritance, argument
presence/value ownership and preserved source/TRACE/error observations.

**RCOST-04 — future only:** Signal-guard simplification requires transitive
failure/effect proof, nested policy restoration, handler/resumption and cleanup
equivalence. Neither opportunity authorizes implementation or a new panel.

**RCOST-05 — implemented and locally qualified for the selected generic/C profile:** The
[generic Level L plan](../PLAN.md#current-action-prepared-definitions) owns the
qualified LDP1 checked transport contract. Its scanner/nonregional LR1 profile reuses
packed DFA/LR data and complete portable grammar/CFG/policy/schema metadata, preserving
existing language()/builder/reader mutation, ownership, error and resource
contracts. The shared serializer/hydrator excludes VM pointers and request state.
RCOST-01/02 remain complete; RCOST-03/04 remain future only. No G feature or wider
qualification is selected. The selected Debug checks establish no general
startup-speed or peak-memory improvement, formal performance verdict, Release,
platform or SAN qualification.

The approved [LFP1 follow-on](../PLAN.md#current-action-frozen-definitions) makes
generated definitions trusted, frozen packed data behind the existing read API.
Validation and indexing happen at build time; `lllanguage..compiled()` performs
only a short header check and binds owned packed sections, with no hydration.
The checked `prepared()` loader remains for external LDP1 images, and mutable
builders remain the construction path. Per-input AST result storage is unchanged.
The generic plan owns the selected focused checks and local delivery; this adds
no G feature or wider qualification.

## Classic parser observation for DSLSH

This is a separate, bounded parser-consumer increment. A host-built DSLSH
example may reuse the maintained Classic grammar and `llcparse` preparation to
highlight source without compiling or executing it. The existing C research
closure and its broader qualification claims do not change.

| Stable criterion | Observable condition |
|---|---|
| **CHL-AC01** | An opt-in, bounded parse observation exposes owned Classic lexical/comment coverage and original located diagnostics, including failed/incomplete input, while ordinary compiler parsing and `sourcetokens()` keep their existing behavior. No second Classic lexer or grammar is introduced. |
| **CHL-AC02** | Source offsets projected to an editor refer to its original bytes. Active SRCMAP is refused unless exact range mapping is implemented; failed/resource requests cannot publish a falsely successful parse. |
| **CHL-AC03** | Focused normal checks cover contextual keywords, authored continuation punctuation, Unicode, comments/quotes, malformed source and failure-to-valid reuse. The parser-only image excludes C execution and native provider services. |

| Stable step | Status and dependency |
|---|---|
| **CHL-STEP01** | Review the Classic preparation and DSLSH projection contract, including ownership, bounds, source mapping and the exact parser-only module closure; AC01–03. Done. |
| **CHL-STEP02** | Add the optional observation seam and focused parser checks; keep the default path unchanged; AC01–02. Done. |
| **CHL-STEP03** | Qualify the small DSLSH consumer and link closure on one ordinary VM, then commit scoped changes locally; AC02–03. Done. |

## Browser source interpreter entry

This authorized development increment supplies a prepared `llcbrowser.rxbin`
entry for an embedded browser host. It reuses the ordinary Classic frontend,
full-program IR executor and COMMAND result/cleanup owners; it introduces no
second interpreter, native source compilation, general capability framework,
new language feature or publication. Native provider/port preparation and all
build/test execution remain coordinator-owned.

| Stable criterion | Observable condition |
|---|---|
| **RBROW-AC01** | Public `llcbrowser.run(source: .string, filename: .string, arguments: .string[]) -> .string` accepts valid UTF-8 source up to 2 MiB, a nonempty NUL-free logical filename up to 4096 UTF-8 bytes, and up to 128 separate present ARG positions totaling at most 1 MiB. Empty/Unicode/NUL-bearing argument values remain exact; no shell-tail reconstruction or physical source directory is inferred. |
| **RBROW-AC02** | The entry explicitly disables external source search before execution, while retaining ordinary local calls, BIFs, INTERPRET, values, conditions and COMMAND completion through `llcdynamic.runprogram`. Existing CLI callers keep their source-search default. |
| **RBROW-AC03** | The return is a versioned bounded ASCII record separate from host-captured stdout/stderr, distinguishing completion indicator, COMMAND status, value presence/value, primary condition and cleanup condition. Byte-bearing fields use uppercase hex and projection truncation is explicit. The entry emits no result markers or diagnostics on program streams. |
| **RBROW-AC04** | A focused maintained consumer covers ordinary source, empty/Unicode/NUL ARG values, absent/RETURN/EXIT completion, syntax/runtime failure, INTERPRET/local calls, disabled source lookup and failure-to-valid reuse. The prepared image contains only this entry and its existing frontend/IR/runtime closure; no compiler backend/assembler/linker is embedded. |

| Stable step | Status and dependency |
|---|---|
| **RBROW-STEP01 — done** | Record and coordinator-review exact entry, limits, wire projection and source policy before product edits; AC01–03. |
| **RBROW-STEP02 — done** | Implement the small entry, backward-compatible source-policy parameter and prepared-image/consumer build hooks; AC01–04. |
| **RBROW-STEP03 — CREXX done; THE pending** | Source and representative entry RXAS review, selected ordinary consumer, native RXVML single-thread integration and enduring CREXX docs are complete; AC01–04. Emscripten core/embed archives compile, but THE owns the pending actual Wasm Worker host, stream integration and browser execution. Wider platform/release/SAN gates remain outside this increment. |

The exact descriptor is
`rxsig1|llcbrowser.run|.string|source=.string,filename=.string,arguments=.string[*]`.
The wire begins `LLB1\n`, followed by these fixed `key=value\n` fields, in order:
`indicator`, `hasStatus`, `status`, `hasValue`, `valueHex`, `hasPrimary`,
`primaryNameHex`, `primaryMessageHex`, `primaryCode`, `primaryModule`,
`primaryAddress`, `hasCleanup`, `cleanupNameHex`, `cleanupMessageHex`,
`cleanupCode`, `cleanupModule`, `cleanupAddress`, `truncated`.
`indicator` is the existing N/R/E/X/S view. Boolean fields are 0/1; status and
condition code/module/address are decimal integers. A primary condition makes
`hasStatus=0`; status is then zero and is not an execution-success claim. An
absent condition has empty name/message and zero numeric fields. Hex encodes
the exact UTF-8 bytes, including NUL, of each text projection. `valueHex` is
capped at 1 MiB of projected bytes and each condition name/message at 64 KiB;
`truncated=1` explicitly marks any cap. Arbitrary typed payload objects are not
serialized; condition name/code/module/address and message are the wire view.

The single-thread port retains its unavailable clock/socket/process/dynamic-
loading services; selecting full static Classic providers does not restore
them. Its execution-directory snapshot fails until an embedding supplies the
explicit command-resource owner. Browser entry source lookup remains disabled;
the logical filename never grants a resource base. `llctarget` supplies existing
runtime semantic helpers in the prepared image, without a compiler backend,
assembler or linker.

## SLAM-inspired Classic code analysis examples

The deliverable in [classic-audit](examples/classic-audit/README.md) is a short,
runnable cREXX explanation of two useful audits on imported Classic Rexx:
a zero check protecting a division, and a counter update
on every trip around a loop. Use the existing Classic parser and its actual
Level L IR; remove the FDSqrt-specific flow reconstruction. Small, explicit
audit rules combine source nodes, indexed value definitions, dominance and
loop membership. The same rules run on working and broken source variants,
including a list-processing routine with early restarts for invalid readings.
The post explains what each result establishes, with commented snippets and
actual output. Bundle the runnable source in a ZIP. Python remains excluded.

| Stable criterion | Observable condition |
|---|---|
| **SLAM-AC01** | The tool accepts Classic source files through the existing frontend. AST and IR observations carry the source's names and locations; no program-specific graph or presumed input assignment is supplied. |
| **SLAM-AC02** | The division audit derives the divisor, zero comparison and branch from actual IR. Its successful result requires the nonzero route to cover every route to the division and no possible intervening change to the checked value in the admitted static scalar program. Late/missing guards and intervening writes receive useful explanations. |
| **SLAM-AC03** | The loop audit uses Level L loop and dominance queries to establish whether the tested counter's update occurs on every return to the loop header. An ITERATE-before-update variant demonstrates the bypass. A larger filtering routine exercises both audits across several rejection routes. This is a control-flow property; numerical termination requires a separate argument. |
| **SLAM-AC04** | The analysis uses real indexed definitions and slot writers to follow compiler temporaries, and refuses unsupported dynamic effects or source forms rather than treating them as harmless. Renamed and restructured controls distinguish the rule from fixture recognition. |
| **SLAM-AC05** | The concise forum-ready explanation starts with the Rexx and a useful question, then shows commented cREXX snippets and actual output. Explain necessary terms and distinguish the demo's audit rule from the Level L service that establishes its premises. |
| **SLAM-AC06** | A shell launcher builds and runs the cREXX sources against prepared images. Python and superseded demo machinery are removed. |
| **SLAM-AC07** | A focused ordinary run verifies the story and source/flow controls; the runnable source bundle opens and runs after extraction. |

| Stable step | Current status and dependency |
|---|---|
| **SLAM-STEP01 — done** | Re-review Tom's questions and existing APIs; record the two source-driven audits and their contracts; AC01–07. |
| **SLAM-STEP02 — done** | Implement the audits against existing AST/IR APIs and readable Classic examples; remove the tailored flow model; AC01–04/06. |
| **SLAM-STEP03 — done** | Review the rules and run focused normal-VM source variations with human-readable expectations; inspect representative RXAS; AC01–04/07. Reuse prepared images. |
| **SLAM-STEP04 — done** | Write and independently edit the short explanation against actual output; package and run the extracted ZIP; AC05–07. |

## Outside current C closure

**G21 unread scalar writes** remains a generic/G forwarding opportunity only:
prove liveness, every implicit use and source/TRACE observations before removing
transports. No G implementation or test campaign is selected.

Original **CFC-AC07/08/10/12** wider generic-service, delivery, public RXAS/VM,
installed and declared-platform outcomes remain future/unqualified. Production
budgets, default switching, retirement/rollback, full reference conformance and
release approval are not established by this local closure.

The separate **LLCOMP-STEP07B** increment above owns the B research compiler.
Unverified wider **LLCOMP-AC01–16** outcomes include B1/B2/B3 self-hosting
from the retained seed, with deterministic closure/mode/semantic/dependency
comparisons; complete typed B/G frontends, metadata
conformance and replacement coverage; common graph/codec/transform/emission
quality and bounded reusable services; full C/G/platform/installed/constrained
qualification; representative production replacement latency/storage/code-size
budgets; current schemas/algorithms/walkthroughs; and an explicitly approved
default switch with seed-retention/retirement and rollback proof. C portions
are covered by the current CFC criteria. New B/G/self-hosting/combined replacement
is not scheduled by this C plan and has not been completed or cancelled.

## Compatibility anchors

These retained anchors lead existing plan links to the current governing scope;
exact language/runtime contracts live in the three owning C documents.

<a id="say-validation"></a><a id="current-action-drop"></a><a id="current-drop-proof"></a><a id="current-action-assignment"></a>
<a id="current-assignment-proof"></a><a id="current-action-nop"></a><a id="current-nop-proof"></a><a id="current-action-options"></a>
<a id="current-options-proof"></a><a id="current-action-if"></a><a id="current-if-proof"></a><a id="current-action-select"></a>
<a id="current-select-proof"></a><a id="current-action-do"></a><a id="current-do-proof"></a><a id="current-action-leave"></a>
<a id="current-leave-proof"></a><a id="current-action-iterate"></a><a id="current-iterate-proof"></a><a id="current-action-arg"></a>
<a id="current-action-procedure"></a><a id="current-action-call"></a><a id="current-action-return"></a><a id="current-action-exit"></a>
<a id="current-action-parse"></a><a id="parse-cursor-local-qualification"></a><a id="dynamic-execution-plan"></a>
<a id="group3-static-language-plan"></a><a id="group2-calls-host-plan"></a><a id="group4-infrastructure-plan"></a><a id="shared-delivery-stages"></a>
<a id="l-construct-01"></a><a id="active-first-implementation-increment"></a><a id="shared-b-unicode-interface-and-c-adapter-migration"></a><a id="active-c-contract-baseline-increment"></a>
<a id="active-borrowed-classic-context-increment"></a><a id="step07a-validation"></a>

## RXEXPAND macro pilot

The separate `preprocessor/rxexpand` pilot keeps RXPP unchanged while moving selected
macro structure through a Level-L recogniser. The current acceptance slice is
the existing RXPP-style `SERVICE id, name, host, port, retries` block: it must
register five parameters, expand multiple invocations, substitute arguments
inside a multi-line body, preserve ordinary Rexx, and report an argument-count
error at the invocation location. The first section gate also covers `.gen`,
`.tail`, named `.section` records and `##emit`; section names are arbitrary and
are not limited to validation/report. Nested macro rescanning is bounded at 16
levels. The slice also recognizes direct `##DATA` blocks and free-form
`##DALIAS` data tags with matching `##END` markers. Includes remain outside
this slice; they are the next semantic gate, not silently approximated by the
structural front end.
