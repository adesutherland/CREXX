# Core Compilers Plan

## LLCOMP-R1 — Release 1 Core Compilers (`rxc-boot`, `rxc-b`, `rxc-g`, `rxc-c`)

### Authority and architecture decisions

1. **10 December 2026 — Release 1 Self-Hosted Pure-Rexx & Simplified C Bootstrap Architecture (Adrian):**
   Separate pure-Rexx **Level B**, **Level G**, and **Level C** compilers promote into production directories under `langtools/compilers/`, seeded by a hand-written ISO C99 Stage-0 bootstrap compiler (`rxc-boot`, zero `lemon`, zero `re2c`, zero `platform/encoding.re`) and `rxas-boot`. Preprocessors (`preprocessor/rxpp`, `preprocessor/rxexpand`) are separate capabilities outside the compiler rebuild scope.
2. **18 December 2026 — Core Compilers Commission (`DEC-01`–`DEC-05`, Adrian):**
   - **`DEC-01` (B vs G dialect boundary):** `rxc-b` is the static, closed Stage-1 infrastructure/bootstrap compiler (`options levelb -x`: 1-D arrays, automatic class layout plus optional `with register.N[.view]`, authored `ASSEMBLER`; excludes exits, `PARSE`, `<eq>`, multi-D/mutating arrays and `TASK`/`DO PARALLEL`). `rxc-g` is the extensible application compiler (`options levelg`: automatic class layout only, forbids `ASSEMBLER` and `with register.N` in G source while importing compiled Level B classes including register-view attributes, and owns multi-D/mutating arrays, `<eq>`, built-in `PARSE`, `PULL`/`PUSH`/`QUEUE`, `TRACE`, `TASK`/`DO PARALLEL` and sandboxed Level B user exits).
   - **`DEC-02` (Level G direct execution):** `rxc-g --run [--] file [arg ...]` (`crexx --run` and embedded `llgdynamic.rxbin`) executes validated Level G IR (`llggraph`) directly over `llirexecute` and `rxinvoke` with zero emitter, assembler, linker or `rxfnsl-rxas` dependency. Dynamic `INTERPRET <string>` inside statically typed Level G frames is excluded.
   - **`DEC-03` & `DEC-04` (Layout and staging):** Promoted compilers live under `langtools/compilers/{common,levelb,levelg,levelc}`; `rxc-boot` stages under `compiler/boot/` until legacy C `rxc` retirement.
   - **`DEC-05` (Editor highlighting):** `--syntaxhighlight` uses Level L `llrecover` + `llsource` projection.
3. **26–27 December 2026 — Separate B and G Compilers over Shared Support Components (Adrian):**
   Public `bin/rxc` routes directly to the pure-Rexx compilers with no automatic legacy C fallback. **Level B and Level G remain separate compilers** (`langtools/compilers/levelb/` and `langtools/compilers/levelg/`) so Level B stays static and Stage-1 isolated while Level G evolves independently without rebuilding Stage-1 `rxc-b`. They share dialect-neutral support components only (`options levelb -x`), with no existing compiler treated as an unquestioned oracle:
   - **Layer 1 — Shared Level L & Binary Metadata (`lib/rxfnsl/`, `langtools/common/`):** `lllanguage`, `llast`, `llsource`, `llcomments`, `lllimits`, `llir`, `llirgraph`, `llireffects`, `llirinline`, `llrxas`, `llrxbin`, `llrxgraph`, `llirexecute`; build-dir generated `llcoredecl` (`tools/generate-rxas-catalog.c --core-decl`), `llbinmeta` (`cReXx008` multi-container + `RXM8` metadata reader), `llrxastext`, `llfileoutput`.
   - **Layer 2 — Shared Compiler Support (`langtools/compilers/common/`):** `llscalar` (numeric/unary promotion & scalar codecs), `lltypedimports` & `llsymbols` (order-independent `.rxbin`/`contracts`/`.rxas` declaration import reader and cross-namespace ambiguity diagnostics), `llsrcmap` (`@` source-map projection), `llprojdeps` & `llprojectcli` (`.deps` manifests, `--import-resolution-report`, CLI/source selection), `llcompile` (bounded request/warning/diagnostic session), `lldynamicbudget` & `lldynamicobserve` (shared by C and G interpreters).
   - **Layer 3 — Separate Level B Compiler (`langtools/compilers/levelb/`):** `levelb.rxl`, `llbfront`, `llbbody`, `llbir`, `llbemit`, `llbcompiler` (`bin/llbcompiler.rxbin`), `llbcompilecli`, `rxc-b` (`bin/rxc-b`), `rxc` (`bin/rxc` dispatcher).
   - **Layer 4 — Separate Level G Compiler (`langtools/compilers/levelg/`):** `levelg.rxl`, `llgfront`, `llgbody`, `llgparse`, `llgexits`, `llgtask`, `llggraph`, `llgemit`, `llgcompiler` (`bin/llgcompiler.rxbin`), `llgcompilecli`, `llgdynamic` (`bin/llgdynamic.rxbin`), `llgruncli`, `rxc-g` (`bin/rxc-g` and `rxc-g --run`).
   - **Layer 5 — Unchanged / Seed Components:** `langtools/compilers/levelc/` (`bin/rxc-c`, `bin/llrexx`) and `compiler/boot/` (`rxc-boot`).

### Shared language contracts across B and G

- **Numeric promotion (`llscalar`, `rxc-boot`):** `.decimal` dominates all numeric operands; otherwise any `.float` or `.string` operand (or `/` under `numeric_classic`) promotes to `.float`, keeping `.int` only for `.int`/`.boolean` pairs (`5/2 = 2` under `numeric_common`, `'2'/3 = 0.666666666666667`, `'2.5' + 3 = 5.5`, `4d ** 2.0d = 16`). Unary `-` on `.float`/`.string` preserves IEEE `-0.0` and traps invalid strings with `CONVERSION_ERROR`.
- **Lexical scoping and counted `DO` (`program_control.md`):** `DO` opens its block scope before resolving its control variable and closes at `END`. Untyped `do i = 1 to n` reuses a visible outer `i` or creates a loop-local expiring at `END` (emitting non-fatal `#NOT_IN_SAME_SCOPE` on later disjoint-scope implicit reuse); typed `do i = .int(1) to n` and block `x = .type` shadow and restore outer bindings (`#LOOP_CLASSES_NOT_SUPPORTED` for class headers).
- **Signals and lexical rules (`levelb-signal.md`, `signal_handling.md`, `operators.md`):** Typed B and G map `SYNTAX` to `ERROR` (`3`) while `CLASSIC_SYNTAX` stays `28`; ordinary handler masking covers `2..30` (`#SIGNAL_CANNOT_BE_MASKED` for `1`/`31`); `SIGNAL OFF` restores VM root defaults (`RXVM_PROGRAM_DEFAULT_SIGNALS`). Promoted `levelb.rxl` and `levelg.rxl` accept both `\` and `U+00AC` (`¬`) and Unicode 17.0.0 `XID_Start`/`XID_Continue` (`rxc-boot` remains 7-bit ASCII with UTF-8 literal/comment pass-through).
- **Order-independent imports and ambiguity diagnostics (`llsymbols`):** Provider selection is independent of `import` clause order across standalone `.rxbin`, shared multi-namespace bundles, `contracts/*.rxbin` and `.rxas` headers; unqualified cross-namespace collisions report located `LL_COMPILER_BIND: ambiguous callable / type / global` diagnostics while qualified `ns..name` / `.ns..type` bindings resolve cleanly.

- **Selective project rebuilds (`CC-STEP-08`, `CC-AC-04`, `CC-AC-06`):** B and G use the resolved import set in `llsymbols` to write the existing project dependency manifest. Keep full content checks for the current namespace, direct and transitive imports, uncertain sources and binary inputs. Only an unrelated source with an unambiguous leading namespace may use the namespace check. Verify with `bg_shared_contracts` and `crexx_project_build_contract` that unrelated body edits preserve reuse, while changed imports, renamed namespaces, candidate changes and corrupt snapshots invalidate it.

### Acceptance criteria (`CC-AC-01` – `CC-AC-10`)

| Criterion | Observable pass condition and verification check |
|---|---|
| **CC-AC-01** | Definitive 5-compiler comparison matrix and per-compiler user, architecture and conformance guides are published. Positive and negative checks verify G-only constructs fail closed in `rxc-b` and B-only constructs (`ASSEMBLER`, `with register.N`) fail closed in `rxc-g`. |
| **CC-AC-02** | ISO C99 `rxc-boot` builds warning-free on AppleClang, GCC, MinGW and MSVC with zero `lemon`, `re2c`, `platform/encoding.re` or `rxbvml` dependencies, rejects malformed inputs without partial output, and passes regressions for `ITERATE` `sigpop`, `OP_AND`/`OP_OR` exposed-argument isolation, numeric promotion, counted-`DO` scoping and `SIGNAL OFF` defaults. |
| **CC-AC-03** | `rxc-boot` + `rxas-boot` seed Stage-0 libraries and Stage-1 `rxlink`, `rxlang`, `rxas`, `rxc-b` and `rxc` (`G0`) with zero dependency on `levelg`; `G0 -> G1 == G2` achieves byte-exact convergence across the Level B generation set (`generation_sources.crexx`) and passes dual-VM `rxbvm` + `rxtvm` execution (`rxbvm` on MSVC). |
| **CC-AC-04** | Promoted `bin/rxc-b` compiles 100% of repository `options levelb` libraries, plugins, tools and Level B suites with `research/` absent, matching published contracts. |
| **CC-AC-05** | Promoted `langtools/compilers/levelc/` (`bin/rxc-c`, `bin/llrexx`) uses pure-Rexx `lltypedimports` over `llbinmeta` + `llcoredecl`; all 87 `^llcompiler_c_` registrations (`CHL-AC01..03`, `RBROW-AC01..04`) pass on `rxbvm` and `rxtvm` (`rxbvm` on MSVC) with `research/` absent. |
| **CC-AC-06** | Separate `bin/rxc-g` (`options levelb -x`) compiles all repository `options levelg` libraries, drivers and suites (`rxfnsg`, `lib/ui`, `rxsqlite_address`, `globalv_address`, `crexx_build_worker`, `graph_worker`, OOP, multi-D/mutating arrays, `PARSE`, `TASK`/`DO PARALLEL` `RXTB`, user exits, and imported Level B classes) across `rxbvm` and `rxtvm`. |
| **CC-AC-07** | `rxc-g --run [--] file [arg ...]` and embedded `bin/llgdynamic.rxbin` (over `llirexecute` + `rxinvoke`, verified free of `llgemit`/`rxfnsl-rxas`/assembler/linker closure) execute Level G programs directly from source with bounded fuel/memory refusal, `.srcmap` diagnostics, `.autoload` bundle support, LIFO signal unwind/deferral, and AOT parity. |
| **CC-AC-08** | `llperf scale` verifies $0 < \alpha \le 1.15$ across $N = 16..256$ equivalent procedures/classes for `rxc-b`, `rxc-g` and `rxc-c`; Release `rxforge -O2` builds meet Pure-Rexx budgets; representative emitted RXAS witnesses match independent handwritten targets. |
| **CC-AC-09** | Default builds, installed SDKs (`CrexxLevelPackage.cmake` `c` and `g`), automatic workflows and normal QA use the pure-Rexx compilers via public `bin/rxc` with no automatic legacy C fallback; legacy C `rxc`, `third_party/lemon`, `third_party/re2c` and `platform/encoding.re` isolate under explicit `rxc-legacy` until retirement. |
| **CC-AC-10** | Zero compiler warnings and clean normal Debug/Release plus maintained macOS/Linux ASan/LSan component-memory gates (`tools/asan-run.sh`), logging any finding as `SAN-nnn` in `docs/SANITIZER-WORKLIST.md`. |

### Sequenced steps (`CC-STEP-01` – `CC-STEP-09`)

| Step | Scope, dependencies and status |
|---|---|
| **CC-STEP-01 — done** | Recorded `LLCOMP-R1` scope, `DEC-01..05`, `CC-AC-01..10` and `CC-STEP-01..09`. |
| **CC-STEP-02 — implemented** | Promoted `langtools/compilers/levelc/` (`bin/rxc-c`, `bin/llrexx`) over pure-Rexx `lltypedimports`, retiring `langtools/native/rxcontract.c` (`CC-AC-05`). Cross-platform/`research/`-absent/SAN proof open under `CC-STEP-09`. |
| **CC-STEP-03 — implemented** | Promoted separate `langtools/compilers/levelb/` (`bin/rxc-b`, `bin/rxc`, `bin/llbcompiler.rxbin`), enabled `rxfnsl/analysis`, wired Stage-1 `rxc-boot -> rxc-b` bootstrap and AOT tool forging, and verified `G1 == G2` convergence (`CC-AC-03`, `CC-AC-04`). |
| **CC-STEP-04 — implemented** | Implemented ISO C99 `compiler/boot/rxc-boot` (`rxc_boot_regressions`, `rxc_boot_address`, `CC-AC-02`). GCC/MinGW/MSVC and full SAN gates open under `CC-STEP-09`. |
| **CC-STEP-05 — implemented** | Implemented separate `langtools/compilers/levelg/` (`levelg.rxl`, `llgfront`, `llgparse`, `llggraph`, `llgbody`, `llgemit`, `llgcompiler`, `llgcompilecli`, `rxc-g`) and retired `research/level-l/compilers/{typed,levelg}/` (`CC-AC-01`, `CC-AC-06`, `CC-AC-08`). |
| **CC-STEP-06 — implemented** | Implemented `llgtask.crexx` (`: task`, `DO PARALLEL`, `RXTB` sealing) and `llgexits.crexx` (Exit Protocol V2 over `rxinvoke`), passing `levelg_corpus_{rxbvm,rxtvm}` (`31/31`, `CC-AC-06`). |
| **CC-STEP-07 — implemented** | Implemented `rxinvoke` VM call bridge, `llgdynamic.crexx` (`bin/llgdynamic.rxbin`, RXAS-free closure) and `llgruncli.crexx` (`rxc-g --run`, `CC-AC-07`, `CC-AC-10`). |
| **CC-STEP-08 — implemented** | Separate B and G compilers use the shared support components above. `check_bg_shared_contracts.crexx` covers common semantics, order-independent imports and ambiguity diagnostics. `bin/rxc` routes to the pure-Rexx compilers. `CC-STEP-09` retains full platform and delivery qualification (`CC-AC-01..07`, `CC-AC-09`). |
| **CC-STEP-09 — todo** | Complete per-compiler guides and Definitive Comparison Matrix, Release `rxforge -O2` / `llperf scale` verification, `research/`-absent isolation, Linux/MinGW/MSVC and macOS/Linux ASan/LSan qualification with `crexx-build-steward` (`CC-AC-01`, `CC-AC-08`, `CC-AC-10`). |

For `CC-STEP-08` (`CC-AC-07`, `CC-AC-09`), link the existing Classic stream
provider into the native Level G launcher in source builds and packaged SDKs.
For Classic imports, resolve the class and Unicode libraries from the selected
artifact directory before loading the Classic runtime. Run the same RexxScript
consumer through `rxc-g --run` outside `bin` with forged and packed launchers.
It must evaluate `19 + 23` to `42` without a plugin search path. Keep the
VM's provider search rules and the B/L bootstrap unchanged.

## LLCOMP-STEP07C — Native provider contracts

Native plugin builds emit declaration-only RXBIN 008 contracts in `bin/contracts` (`BC-AC01`–`BC-AC03`). Pure-Rexx compilers read `.rxbin` and `contracts/*.rxbin` metadata via `llbinmeta`, `lltypedimports` and `llsymbols` without loading native plugins at compile time, preserving `tag 20` provider declarations for `rxas`, `rxlink` and runtime autoload, and keeping `BC-02h`/`BC-02i` `formalborrow`, `callabi`, `switchplan` and inline-`ASSEMBLER` zero-copy borrow eligibility intact in `levelb`.

## C-first delivery milestone

Promoted `langtools/compilers/levelc/` preserves the bounded Classic C acceptance baseline (`CFC-AC01..06`, `CFC-AC09`, `CFC-AC11`, `CHL-AC01..03` parser observation for DSLSH, and `RBROW-AC01..04` `llcbrowser.rxbin` `LLB1` wire entry); enduring contracts live in `research/level-l/compilers/doc/levelc-{user-guide,architecture,conformance}.md`.

## Emission simplifications and conformance choices

Shared Tier-1 IR simplifications (`llirinline`, `llireffects.formalborrow`, `llireffects.callabi`, `llireffects.switchplan`) and Tier-2 `rxas` `RXI1` sealing preserve published ABI, numeric, lifetime, signal-unwind, source-location and executable `TRACE` contracts against independent handwritten RXAS witnesses.

## Compatibility anchors

<a id="say-validation"></a><a id="current-action-drop"></a><a id="current-drop-proof"></a><a id="current-action-assignment"></a><a id="current-assignment-proof"></a><a id="current-action-nop"></a><a id="current-nop-proof"></a><a id="current-action-options"></a><a id="current-options-proof"></a><a id="current-action-if"></a><a id="current-if-proof"></a><a id="current-action-select"></a><a id="current-select-proof"></a><a id="current-action-do"></a><a id="current-do-proof"></a><a id="current-action-leave"></a><a id="current-leave-proof"></a><a id="current-action-iterate"></a><a id="current-iterate-proof"></a><a id="current-action-arg"></a><a id="current-action-procedure"></a><a id="current-action-call"></a><a id="current-action-return"></a><a id="current-action-exit"></a><a id="current-action-parse"></a><a id="parse-cursor-local-qualification"></a><a id="dynamic-execution-plan"></a><a id="group3-static-language-plan"></a><a id="group2-calls-host-plan"></a><a id="group4-infrastructure-plan"></a><a id="shared-delivery-stages"></a><a id="l-construct-01"></a><a id="active-first-implementation-increment"></a><a id="shared-b-unicode-interface-and-c-adapter-migration"></a><a id="active-c-contract-baseline-increment"></a><a id="active-borrowed-classic-context-increment"></a><a id="step07a-validation"></a><a id="outside-current-c-closure"></a>
