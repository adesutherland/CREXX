# cREXX Performance Roadmap

Status: live performance companion, consolidated 2026-09-30; native-inference
qualification reconciled, KeyAccess verdicts accepted/closed, and Beta 6
selected as the Performance Beta on 2026-09-18.

Project-wide priority and release ordering belongs in
[`docs/ROADMAP.md`](../docs/ROADMAP.md). This file records only current
performance closeout, evidence-gated performance candidates, and their
selection state. It is not a second product roadmap.

Current measured results belong in [RESULTS.md](RESULTS.md), measurement
rules in [PERFORMANCE-GOVERNANCE.md](PERFORMANCE-GOVERNANCE.md), and durable
mechanism decisions in [DECISIONS.md](DECISIONS.md). Completed programme
ledgers and superseded runs are available in Git history.

## Current Position

**Level L optimisation authority.** The [comparative strategy](../research/level-l/toolchain/PLAN.md#active-strategy)
owns focused Rexx/native/LLVM algorithm research and optional RXPA delivery. The [stopped-approach record](../research/level-l/toolchain/PLAN.md#stopped-approach)
is the sole account of the former interpreted performance programme.
Compiler language scope, implemented shared APIs and runtime contracts remain
owned by their existing guides; this roadmap adds no Level L continuation queue.
The primary next phase is E4's systematic **rrxas building rrxas**, through a
complete usable generated worker and matched execution comparison. Remaining
opcode work supports concrete self-build blockers/costs; it must not replace
that outcome with an exhaustive inventory or isolated tuning programme.

**LEVEL-L-PERF-01 — packaged toolkit and bottom-up Level L optimisation (`rxvm` branch, 2026-12-05).**
Production [`langtools/perf/`](../langtools/perf/README.md) packages zero-LLVM
`rxbvm_audit` (statistical `ITIMER_PROF` CPU sampling, deterministic bytecode/call/value-shape/memoization
census, and bounded `CREXX_RXVM_AUDIT_MAX_INSNS` / `CREXX_RXVM_AUDIT_WALL_SEC`
stack dumps) alongside `llperf` (`scan`, `profile`, `report`, `scale`, including
`.rxas` `inlined-self-copy` / `inlined-member-copy` detection for `rxc` AST-inliner
receiver deep-copies) into `bin/` with no `research/` dependency. Guided by
`llperf`, bottom-up repairs across `lib/rxfnsl/`, `langtools/`,
`research/level-l/toolchain/` and `research/level-l/compilers/` replaced
by-value composite argument clones with read-only `expose` borrows, quadratic
`word()`/`words()`/`wordpos()` loops with single-pass byte/index scans and strict
`==` tag checks, recursive `llirssa` projections (`project`, `storagebody`) with
explicit frame stacks, per-step work-debit calls with fast integer ceilings, and
inlined receiver deep-copy bombs (`llcprocedureprotocol.checked.preparepackets`,
`llirssa.persistent`, `llbinmeta.catalog`, `lltfrontend.request`, and per-opcode
`llrxas.program` catalogue queries). On Mac (`arm64`, exact SHA-256 output parity):
- `rxlang` (`levell.levell --rxas`, `L1 == L2` bootstrap verified): `0.993 s` ->
  `0.200 s` (`4.97×`), `709.1M` -> `70.3M` bytecodes (`10.08×` reduction).
- `rrxas` (`records.rxas --opt-level 1 --work 100000000`): stock `rxbvm`
  `5.354 s` -> `2.279 s` (`2.35×`), `2.160B` -> `775.5M` bytecodes (`2.78×`
  fewer), `66.68M` -> `20.00M` calls (`3.33×` fewer); `1.363 s` warm on
  `rxbvm_jit` (`CREXX_RXVM_JIT=auto`, `3.93×` vs baseline stock `rxbvm`).
- `llrxc-c` (`classic_bench.rexx`): stock `rxbvm` `5.550 s` -> `1.817 s`
  (`3.05×`), `1.572 s` warm on `rxbvm_jit` (`3.53×` vs baseline stock `rxbvm`).
- `rrxas` 66-module `--capabilities all` self-build (`G0 -> G1 -> G2` on
  `rxbvm_jit`, Mac `arm64`): Generalized `lib/rxfnsl/` reference borrows and
  hash-bucketed `lllr` state/core dedup, `rxbvm_jit` `O(1)` `MKREF` attribute
  checks + per-register `LINKREF` elision, and `lltargetcleanup` `ownedcopies()`
  (`+1,648` `settp 768` `REGTP_NOTSYM` call-actual swap handoffs, `+64`
  `copy -> move` rewrites, `.rxbin` `18.17 MB -> 11.92 MB`) converge byte-exact
  and ledger-exact (`G1 == G2`) across all 66 modules, 6 packages and 3 commands
  in `1,105.0 s` (`G1`) / `1,102.5 s` (`G2`) with near-linear scaling
  (`alpha_wall = 1.03`, `alpha_shared = 1.08`; `rrxasgrammar` `2.02 s`,
  `lltargetflow` `243.2 s`).
Wider platform/release qualification and E4 feasibility gates remain open under
their owning plans.

**RPERF-ISA01 — approved, in progress.** The existing
[Level L plan](../research/level-l/toolchain/PLAN.md#focused-sequence-and-decision-points)
owns the measured hot-opcode simplification: integer component writes and ICOPY
identities first, then existing-child reads, BGETU8 and a bounded hot-instruction review. Compiler/user
admission replaces incidental VM validation where semantics permit; uncatchable
panics are not optimiser handler effects. The integer/ICOPY increment has
focused correctness and independent emitted-code checks; its first ordinary
Release VM-only comparison establishes no material elapsed gain. Trusted integer
attribute reads also pass their focused controls; shorter native handlers do not
establish a material solver gain, and the four-read hand candidate is not promoted.
Trusted unsigned-byte loads pass native component/lifecycle and current byte-copy
controls. Separate old/new VM binaries show a small repeated slowdown on the
frozen solver, although isolated read loops and a same-executable controlled
solver comparison favor the direct read. Collateral native code context remains
the lead; its exact CPU mechanism is unproved. No product speed claim follows.
Remaining hot accesses and generation benefit stay open. No portfolio verdict is claimed.

**VM-PROC-EXTENT01 — focused checks and first Release comparison complete.** The
[owning Level L comparison](../research/level-l/toolchain/PLAN.md#focused-sequence-and-decision-points)
owns the bounded native repair for repeated procedure-extent scans during signal
handler setup. Signal/alias and generation controls pass; the unchanged prepared
solver benefits on ordinary Release. Alternatives, immutable-boundary duties and
remaining startup/platform qualification stay in that plan. This is not a
portfolio or general VM-overhead verdict.

**QA-PERF-SMOKE-01 — bounded routine scope qualified; no performance verdict.** Ordinary
correctness precedes timing. Explicit qualification keeps the 27 deterministic
code-generation, runner self-test and stem-semantic cells in ordinary QA,
alongside the existing 82 performance-related qualification cells. Their exact
producer/native prerequisites remain owned by their registrations.

The nonrepresentative routine smoke selects one optimized cell for each of the
21 source workload families, the optimized hand-RXAS reference iterator, and
two short TRACE/ADDRESS paths sharing the stable-state image. E6 selects spin
and churn at one/eight workers on the product embedding and the other concrete
engine: 32 cells on dual-engine hosts, 28 on a single-engine host. Timing is
serial between processes; E6's internal concurrency remains intentional. The
full measurement route retains all timing registrations (79 in the current
dual-engine catalogue). Neither route is a portfolio,
cross-runtime comparison or optimization verdict, and RexxCPS performance
comparison is outside this mechanism smoke; its ordinary correctness controls
remain registered.

Omitted primary no-opt cells couple compiler/assembler modes, rather than
providing an independent four-way producer matrix. Ordinary compiler contracts,
float-folding and loop-cleanup controls retain the independent producer risks.
The hand-RXAS no-opt omission is assembler-only and retains the ordinary
reference-system pair. Nine secondary bytecode-VM timing cells are omitted:
timing for those families is product-only; ordinary JSON projection, packed
numeric, statistics/vector and reference controls retain both-engine correctness.
E6 covers runtime/engine scheduling, not numerical throughput. Its duplicate
product-concrete embedding and intermediate two/four-worker timings remain in
the full route; ordinary embedding, sparse/native-return and eight-worker
topology controls remain.

Canonical kernels, data and arguments stay unchanged. Independent guards run
outside timed regions: the fixed inlining loops require their arithmetic
checksums; the 256-observation statistics fixture has mean `offset+7.96875`,
sample variance `24.25`, covariance `72.75` and correlation `1`. Checksum
tolerance accounts for repeated binary rounding, not elapsed speed. Guards
reject nonfinite values, invalid counts and overflow-prone expectations. A tiny
ordinary contract exercises the maintained predicates with correct and wrong
results, NaN and infinities without executing timed kernels.

The two short NR-16/17 paths use an owner-local positive checker: exit zero,
empty stderr, the PASS marker and exact mode, ten iterations and checksum `55`
are all required; FAIL/PANIC output is rejected. The linked runtime helper's
failure-only regex checks do not guard these success paths. The source repair
and one synthetic ordinary contract cover each refusal without timing kernels.
Their producer explicitly owns `rxfnsc` and its published bytecode for TRACE's
`RexxValue` metadata, plus published base-library freshness; executable-adjacent
imports must not substitute for these preparation dependencies.

1. **QA-PERF-AC01 — done:** deterministic cells and guard controls participate
   in the frozen ordinary baseline; original semantic oracles remain intact.
2. **QA-PERF-AC02 — done:** discovered smoke names/counts and cold preparation
   match explicit artifact, VM/provider and import owners; no ALL fallback.
3. **QA-PERF-AC03 — done:** after ordinary green, the selected profiling-off
   Release smoke completes serially with every result guard, retaining platform,
   mode and product-only timing limits. No speed conclusion follows.

1. **QA-PERF-STEP01 — done:** record the approved scope, axes and oracle
   contracts here before owner-local fixture/registration edits.
2. **QA-PERF-STEP02 — done:** implement owner-local classification, prerequisites,
   shared pure fixture predicates and the explicit smoke selection; serves AC01–02.
3. **QA-PERF-STEP03 — done:** peer-review source, centrally check bounded guard
   negatives and preparation metadata, then freeze these source inputs for
   ordinary QA; serves AC01–02. Full baseline and cold Release preparation
   are qualified under those criteria.
4. **QA-PERF-STEP04 — done:** execute only the selected Release smoke after
   ordinary green, report its cost/limits and delete temporary output; serves AC03.

The [Classic C compiler plan](../research/level-l/compilers/PLAN.md) owns its
language and functional-delivery boundaries. Existing shared
[IR](../langtools/doc/ir-design.md), [RXAS](../langtools/doc/rxas-design.md)
and [VM](../docs/ai-context/RXVM_INTERPRETER.md) contracts remain available to
the selected native pipeline and its independent controls.

**RXJSON-ACCESS-01 — published and normal hosted checks green
(18 September).** Five read-only JSON helpers borrow existing immutable binary
buffers, preserving public ownership and representation. Combined with RAG
bulk traversal and dictionary duplicate detection, the downstream query took
3.41/1.64/1.63 seconds versus 10.47 seconds, with identical results. The
[worklist](../docs/planning/rxjson-accessor-repair-20260918.md) owns the focused
and normal correctness evidence (451/451 unique passing cases). Repair
`65275452d` is published through hotfix to develop; exact-repair Build CREXX
and CodeQL passed, including all normal core/plugin jobs and optimizer parity.
Documentation-only concurrent integration/closeout preserves those qualified
product/test/build inputs. Global installation and release qualification are
separate from this source publication.
This is a bounded library repair, not a new compiler/ABI performance stage.

The [18 September optimization-boundary audit](../docs/planning/release-1/optimization-boundary-audit-2026-09-18.md)
records **OPT-BOUNDARY-01, repaired and published to develop**: shared SSA queries
now account for possible incoming argument/global aliases. The original probe
returns `42` in both modes and 102 affected tests pass. Repair `f7a8b08c1` was
published in the selected defect batch; its
[qualification summary](../docs/ROADMAP.md)
tracks normal combined-head hosted checks. No no-alias calling restriction was introduced.
Adrian accepted OPT-BOUNDARY-02's RXC-only imported-inline boundary and
OPT-BOUNDARY-03's public status-bit contract. The audit owns those decisions
and evidence; neither acceptance is an outstanding architecture gate.

The completed Apple portfolio-v3 scorecard is strong overall: cREXX is well
ahead of ooRexx on the common five, ahead of genuine NetRexx on its comparable
common four, and split seven wins each with CPython across the fourteen Python
controls. The weaker rows are useful product-shape evidence, especially around
object ownership, nested containers, and complex graph workloads; they do not
authorize another general optimization programme.

Beta 3 now targets 2026-09-30 after the extended performance programme. Work
before that cut is limited to the remaining closeout obligations and
defect-driven qualification; the KeyAccess verdicts were accepted and closed
on 18 September. No new broad performance stage
belongs in beta 3. Adrian has selected core completion for 2026-11-30,
platform functional completion (including baseline Levels G/L) for 2027-01-31,
and **Beta 6 on 2027-03-31 as the Performance Beta**. February/March measures
and improves that complete platform; applications/tools/showcases continue
in parallel through RC1. Release 1 performance must be refreshed against the
exact April RC1/May 2027 candidate, not inferred from the August 2026 scorecard.

`POSTPERF-01` through `POSTPERF-05` are complete. No `POSTPERF-06` exists and
no new production compiler, RXAS, VM, language, RXBIN, ABI, or architecture
performance edit is automatically authorized. New production work requires a
separately selected gate and the first ordinary profiling-off Release verdict
defined in [`AGENTS.md`](AGENTS.md).

## RXVM performance investigation — PERF-JIT-01

**Local `rxvm` branch, investigation selected 2026-12-02.** Find material
product speedups across a bounded, correctness-gated workload set. Establish
what can be gained from the current interpreter and whether enough hot bytecode
work remains for LLVM compilation to pay for itself. This opens the investigation
under [PERF-DEC-08](DECISIONS.md#consolidated-programme-decisions). Adrian retains
production design, platform, ISA, RXBIN and ABI decisions. The existing Beta 6
and Release 1 selection and qualification gates apply.

**Starting point.** `rxvm` selects a concrete engine at build time. `rxbvm`
switches on opcodes and `rxtvm` uses computed goto with handler addresses in
its owned execution image. Both share the handler definitions and preserve
canonical instruction coordinates. The ordinary hot path and the sparse
worker's cancel-observing dispatch share the core and have distinct entry
paths to account for in comparisons. CMake defaults to `profile-20` and retains
`all-inline` as a control. The prior placement work selected a shared cold
entry and scalar snapshot for Clang and per-identity calls with a pointer
facade for GCC. The historical GCC threaded Bounce loss persisted even when
almost every executed handler was inline, implicating whole-owner code shape.
The earlier dispatch side-table diagnosis preceded today's owned execution
image. Verify current effects in the linked binaries before attributing a cost
to dispatch or selecting a layout change. [VM execution and placement](../docs/ai-context/RXVM_INTERPRETER.md#3-the-execution-loop),
[historical compiler and placement investigation](https://github.com/adesutherland/CREXX/blob/108257c3d5ecfed961471fc79fa4c955dfd4eb7c/docs/planning/release-1/vm-c-compiler-optimisation-report-2026-08-09.md).

The Level L RXIR prototype on local `hotfix2` (`4894fdf8c`,
`research/level-l/rxir/README.md`) runs MLIR passes upstream of the existing
RXAS selectors, then assembles, links and interprets the resulting RXBIN. VM
machine-code generation and runtime integration would need their own proof.

**Research controls.** The [isolated loop and RXPA experiments](../research/rxvm-jit/README.md)
compare stock Level B with AOT and LLVM ORC. The Bounce batch moves state out
of objects and amortizes one native entry across many updates. A guarded native
region on unchanged RXBIN must still prove alias visibility, precise exits,
fallback, startup and memory cost. The decimal control retains the owning
decNumber operations. Check the native pipelines as well as the source:
Clang and LLVM's library O3 pipeline can make different SLP vectorization
choices. Link order and handler tier are separate experimental variables.
**Priority and scope, 2026-12-03.** The primary research objective is a
working JIT for unchanged RXBIN. Layout work is bounded to detecting and
reducing sensitivity to minor edits. Freeze the interpreter panel within each
JIT on/off pair. Use `profile-30` as the Linux GCC threaded research baseline
and `profile-20` as its qualification control. Keep the established Mac
baseline until a direct comparison is available. Production selection remains
with Adrian.

### Acceptance criteria

1. **PERF-JIT-01-AC01 — done.** Identify the current execution, placement and
   measurement owners and distinguish the relevant historical decisions.
2. **PERF-JIT-01-AC02 — todo.** Establish a current product baseline and rank
   material costs across the selected workloads. Use matching images, independent
   result oracles, VM profiles and native evidence from the exact linked executable.
   Identify which costs a dispatch, code-layout, emitted-code or runtime change
   could remove. Bound uncertainty where attribution remains incomplete.
3. **PERF-JIT-01-AC03 — todo.** Distinguish a moved hot function from a
   change in its instructions or internal block placement. Demonstrate
   repeatable layout comparisons and test a placement control on minor edits
   to cold code. Qualify the interpreter panel on unchanged product inputs,
   including held-out workloads, with throughput, lifecycle, peak RSS and
   artifact size visible.
4. **PERF-JIT-01-AC04 — todo.** Demonstrate runtime compilation from ordinary
   RXBIN, with traced evidence that the program entered generated code and
   resumed at the correct bytecode instruction. Match interpreter-visible
   results and exits, establish automatic fallback and measure break-even
   including detection, compilation and state transfers. Establish how much
   time this can save in a whole program before expanding opcode coverage.
5. **PERF-JIT-01-AC05 — todo, conditional on production selection.** After
   Adrian selects a design, complete the minimum focused correctness checks and
   first ordinary profiling-off Release verdict. Pause for his verdict before
   broader qualification or further production work. [Implementation gates](AGENTS.md#implementation-gates).

### Steps

1. **PERF-JIT-01-STEP01 — done, AC01.** Review the VM owner, CMake and placement
   policy, instrumentation and existing runners, and the retained placement
   and dispatch decisions. Use the existing diagnostics and portfolio tools.
   [Profiling guide](../docs/books/crexx_programming_guide/profiling.md),
   [performance tools](README.md#maintained-tools).
2. **PERF-JIT-01-STEP02 — todo, AC02.** Record the source revision, compiler
   and linker settings and executable identity. Freeze exact RXBIN, library,
   provider, source/TRACE and argument inputs. Use one product cell per
   workload under `rxvm` and name each concrete engine in dispatch comparisons.
   Include canonical RexxCPS and applicable comparators in representative
   sets. Use profiling-off Release for timing and native sampling. Use a
   dedicated VM profile build for counts, branch sites, call/frame/value and
   handler placement attribution, and separate RXSEQ runs for short executed
   windows. Canonical opcode rows can combine private fused and public
   execution, and RXSEQ windows stop at taken branches. Inspect emitted RXAS.
   Match sampled images to linked Mach-O UUIDs or ELF build IDs, normalize
   sample PCs using the recorded load slide and symbol base, and overlay the
   symbol-relative offsets on linked `objdump` disassembly. Examine indirect
   branches, spills, helper calls and hot text. Start with macOS
   `sample`/`xctrace` and `xcrun llvm-objdump`/`otool`. For Linux `perf`, check
   AArch64 guest PMU and event exposure separately from sampling permissions.
   Inspect the next-PC dependency chain in a lightweight loop and compare a
   handler-heavy control. Where the chain appears material, test a same-work
   loop with a shorter chain.
   [Ertl and Paysan, instruction-pointer updates](https://drops.dagstuhl.de/entities/document/10.4230/LIPIcs.ECOOP.2024.14),
   [Measurement governance](PERFORMANCE-GOVERNANCE.md).
3. **PERF-JIT-01-STEP03 — todo, AC03.** Compare two linked Release
   executables using image-relative addresses, core size and alignment, hot
   handler order, and symbol-relative disassembly of the dispatch blocks.
   Account for relocation operands when comparing instruction bodies. Check
   that an identical rebuild is quiet and that the known object-order
   perturbation is detected. Then replay a small cold-code edit with and
   without a fixed order/alignment for the hot code. Accept a placement rule
   only if it reduces movement and paired performance variability across the
   edits without a material cost. Source changes that alter code inside the
   core must remain visible. Report comparisons on demand from the two
   supplied binaries. [Measurement bias](https://sape.inf.usi.ch/publications/asplos09.html).
   For panel qualification, compare `profile-20` and `profile-30` directly on
   Linux GCC/threaded and Mac Clang/switch using Bounce, canonical RexxCPS and
   a held-out workload such as Richards. Apply the existing per-workload and
   lifecycle guards. The Mac all-inline result does not qualify `profile-30`.
4. **PERF-JIT-01-STEP04 — todo, AC04; primary experiment.** Start with the
   existing scalar integer fixture's unmodified RXBIN. During JIT-enabled
   image preparation, identify targets of direct same-procedure branches to
   the same or an earlier canonical instruction. Count taken returns to each
   candidate during interpretation. Once hot, validate the containing
   procedure's control-flow graph: the proposed header must dominate the
   latch, with every external entry to the region through that header. Include
   handler entry targets as roots and decline regions with unresolved entries
   or unsupported transfers. RXAS already has demand-driven dominance and loop
   analysis; use its rules and fixtures as the reference for linked bytecode.
   Keep the initial proof independent of new RXBIN metadata.
   [RXAS structural analysis](../docs/ai-context/RXAS_ASSEMBLER.md).
   Lower the supported instructions to LLVM IR and enter the native function
   through a private handler in the prepared image. Preserve canonical
   coordinates, interior branch targets and the original header fallback.
   Verify entry on a second program with the same supported loop shape.
   The native function returns an exit ID. Keep the counter, native entry
   and exit map in image-owned side data.
   Use a VM-private call for generated code. Keep real provider calls on
   their existing RXPA contract; measure any proposed provider fast path
   separately, with equivalent signal, callback and value ownership behavior.

   Treat a native raise as a first-class exit. A guard failure can resume at
   an unexecuted instruction. A raised Rexx signal must deliver the original
   code, full payload, canonical module/address, live frame state and the
   correct post-instruction continuation to the existing VM signal dispatcher.
   Preserve effects committed up to the raise, including an opcode's own
   specified effects. Exercise a genuine native raise partway through a loop:
   a caller-installed handler observes an earlier update exactly once, and
   skip, transfer/unwind and unhandled outcomes match interpretation.
   Compare native and interpreter behavior with an asynchronous event pending
   at a required dispatch boundary. Preserve ordinary pending-signal checks,
   sparse-worker cancellation boundaries and TRACE/breakpoint visibility.
   Also prove a forced guard exit, unsupported inputs, compile failure,
   execution-image invalidation and teardown.
   For the first switch-VM test, profile each visited candidate by module,
   procedure and canonical header/latch coordinates. Report its observed
   heat, eligibility decision and specific refusal reason, alongside native
   entries, work and exits. Use a cold edge into an otherwise supported loop
   as the negative control. Prove that it runs in the interpreter and appears
   as a hot graph refusal. LLVM and the test entry are opt-in research inputs.
   The [switch-VM research target](../research/rxvm-jit/vm/README.md) now
   implements on-demand discovery at taken direct backedges and a private
   dispatch entry with execution-local side data. Its four-instruction loop
   demonstrates native raises on ordinary RXBIN. The tests cover skip, caller
   unwind, unhandled source origin, alias fallback, interior branch and handler
   refusals, and generated-code exits for pending events and overflow. An
   installed image opcode, relink and failed compilation tests, wider lowerings
   and break-even remain open. The POSIX test now verifies external signal
   delivery through the full switch VM at an interrupted native branch.
   Compare off/on using the same executable, panel and RXBIN, first on one
   engine and then on the second. Count compilations, entries, native
   iterations and exits. Measure cold, warm and full-process times, RSS and
   break-even against the interpreter and the existing native ceiling.
   Use unchanged stock Bounce to establish the cost and coverage of guarded
   object accesses and calls, including alias visibility and precise state
   on exit. Keep canonical RexxCPS as the mixed-workload guard.
   Retain polling at each canonical boundary for this correctness control.
   Evaluate any wider external-event polling interval separately, with a
   bounded response delay and exact exits for synchronous conditions.
   The stock Bounce counted-loop prefix now lowers the comparison, branch and
   in-bounds attribute selection. Growth, exceptional cases, reference
   construction and the method call retain their VM owners. Its profile counts
   attribute selections separately from completed native loop iterations.
   The research switch now records backward branch selections in both inline
   and outlined handlers and consumes them after the ordinary interrupt check.
   This reduced discovery overhead compared with observing every dispatched
   predecessor. Stock Bounce and canonical RexxCPS retained identical site
   profiles across the change on macOS. The three-op prefix still took longer
   than JIT-off execution in the paired whole-process Bounce comparison.
   Keep the prefix as the reference and aliasing test. The separate method
   mode now enters after the VM sets the numeric context in the real callee
   frame. It compiles the coordinate reads, checked adds, field writes and
   forward wall checks from ordinary Bounce RXBIN. On collision it returns
   to the first bytecode of the corresponding wall handler. A pending event
   returns at the next original instruction with the field and binding
   changes already visible. A POSIX regression checks this after a store.
   The timed binary loads the pending word directly at each instruction.
   [Research VM and profile fields](../research/rxvm-jit/vm/README.md).

   Long Bounce runs crossed break-even against both stock and the same
   executable with JIT disabled on Apple silicon and the AArch64 Linux guest
   with Clang. The net gain over stock was materially smaller on Linux.
   There the research switch already ran slower with JIT disabled, and its
   linked dispatch function was larger and moved. The timings do not isolate
   placement from the extra dispatch instructions. Keep stock in every
   comparison. Short Mac runs still lost to startup and compilation.
   Canonical RexxCPS entered no generated method on either system and ran
   slower than stock. Prioritize avoiding the research dispatch and LLVM
   startup cost on programs with no eligible trace. A decimal lowering is a
   separate candidate. Mac native sampling still finds the
   `CALL1` handler, method lookup and numeric-context setup on the Bounce
   path. For RexxCPS the sample instead finds
   decimal/string conversions and memory movement alongside dispatch.
   The current profile counts collision exits together. Count them by
   canonical exit PC to select a path for extension, as in the side-exit
   profiling approach of [Gal et al., PLDI 2009](https://doi.org/10.1145/1542476.1542528).

   **Method entry and loading.** The research VM caches the compiled entry
   by the direct caller's return address, resolved callee and bytecode entry
   PC. It consults that cache after frame and numeric setup. A relink retires
   the whole execution's JIT state. The same-executable uncached mode isolates
   lookup cost from changes in the linked interpreter. On macOS and Linux
   the first eligible compilation loads the adjacent LLVM backend. The loader
   stays idle for canonical RexxCPS and cold sites. A missing backend falls
   back to interpretation. Keep short-process startup and resident memory
   separate from the steady-state cost of dispatch and frame setup.
   On both measured hosts, on-demand loading brought the short JIT-disabled
   process close to stock and recovered most of the excess RexxCPS peak RSS.
   A short Bounce that actually compiled still paid the first-use cost.
   Increasing Bounce repetitions by a factor of ten sustained the Mac gain.
   The prior JIT already captured most of it. The smaller Linux gain and the
   RexxCPS throughput deficit keep the cross-workload criterion open.

   **Native method efficiency.** An opt-in LLVM branch weight puts the
   no-event path through all 27 Bounce polls on fallthrough on both AArch64
   targets. The ORC object capture exposes the exact machine instructions
   used for execution. The branch weight stays optional pending a repeatable
   whole-program gain. The object also shows repeated local binding writes and
   ownership checks. Try keeping a proven frame-private temporary or binding
   in LLVM SSA form and reconstructing it on a guard, interrupt or normal
   exit. Preserve immediate alias-visible field writes, overflow at the
   original add, and each external event's resume PC. Verify reconstruction
   at each affected boundary and compare both generated objects and long
   whole-process Bounce runs. LuaJIT's modified-slot snapshots provide a
   reference for this technique.
   [LuaJIT snapshot implementation](https://github.com/LuaJIT/LuaJIT/blob/v2.1/src/lj_snap.c).
   Wider external-event polling intervals require a separate decision on
   bounded delivery latency and which bytecode PC the handler may observe.
   For a fused Bounce loop, test an external-event poll at the per-ball
   header reached on entry and on each backedge. On the current no-collision
   path the decoded header-to-header distance is 41 RXVM instructions,
   11 in the caller and 30 in the callee. The first collision side exit
   hands control back to the VM sooner. Prove the proposed poll placement
   by cutting its poll points in the actual native control-flow graph and
   checking that no reachable cycle remains. Count the longest instruction path
   to another poll or a VM exit. Add polls for internal cycles, long paths
   or callouts where needed. A bytecode bound cannot guarantee the duration
   of a blocking helper. Test an event immediately after the header and
   verify the delivery PC and committed state on the next trip or side exit.
   Keep synchronous Rexx signals and arithmetic faults at their original
   instructions in every policy.
   The private-temporary experiment now defers writes to frame-local binding
   slots. A debugger trace of the no-collision path through the emitted
   AArch64 code found fewer executed stores on both targets. The extra code
   that restores the bindings on exits also made the whole method larger.
   The second experiment counts collision exits by canonical resume PC.
   The four walls had similar counts. The upper X bound led and its tested
   fallthrough compiles four more bytecodes, handing the live frame back to
   the interpreter at the velocity call. This moves the exit without
   eliminating a transfer. Same-executable Bounce comparisons favored binding
   deferral by a small amount on both hosts at the standard run length. The
   collision prefix alone gave no repeatable whole-process gain. Against the
   previous research executable, the Mac retained a small benefit and the
   Linux guest did not establish one. Keep the options independent and the
   per-PC census available. For a larger speedup, measure and reduce the
   caller-to-native entry, frame setup and return costs before extending
   more wall handlers. Canonical RexxCPS still enters no compiled method.

   **Direct calls and caller loops.** The matched stock RXAS fixture
   attributes more cost to the direct call, frame and return together than
   to the receiver check and numeric prologue. Two independent probes retain
   the real callee frame. The first hands a warm `CALL1` directly to the
   checked numeric prologue and compiled method. The second enters generated
   caller code after `RET` and covers the result branch and the start of the
   next loop iteration. It returns to the VM for `MKREF` or the loop exit.
   Use the caller profile's retired operations and both exit counts to tell
   how much work a native entry covers. Verify the real interrupt PC and
   visible updates on both sides of the return.

   Keep both switches experimental. On the standard Bounce run the warm
   handoff saved a little time on both hosts in the same executable. The
   caller continuation helped the Linux guest and cost time on the Mac.
   The previous Mac JIT still beat the new build even with its faster
   handoff enabled. Canonical RexxCPS entered neither region. Retain the
   frozen stock and previous JIT executables for comparisons across edits.

   The matched bytecode census and paired native address map now distinguish
   retired method and caller instructions, their canonical exits, and sampled
   execution in the native bodies or VM. Use both to judge candidate scope.
   The current caller retires only part of one trip and the regular method
   still activates an interpreter frame for every ball.

   **Fused caller and method.** The research switch VM installs a private
   opcode at the hot per-ball header. The common generated path executes
   the resolved call, return and caller backedge. A collision makes the
   borrowed child frame active at its original instruction. Tests cover
   live references, distinct numeric contexts, synchronous overflow, real
   external interrupts, refusal of an outside interior entry, and retirement
   on relink. Strict mode checks each reached bytecode. Optional header
   polling uses a proved instruction bound and can expose a later state to
   an external handler. Production selection and its delivery contract
   remain open.

   Keep the research frame and reference helpers behind the research build
   flag. Sharing their refactored forms with the ordinary VM moved its linked
   code. Restoring the stock expansion preserved the switch VM's text size
   and symbol addresses on both hosts.

   Widening the region cut elapsed time on standard Bounce on the Mac and
   Linux guest, including against the previous JIT and the legacy mode in
   the same executable. Strict polling retained most of the benefit. Canonical
   RexxCPS compiled no region and lost throughput with discovery enabled.
   Keep the experiment opt-in. Use negative-site profiles to address the
   cost of repeatedly observing rejected backedges. On Bounce, address-mapped
   samples identify reference construction and return-value transfer as
   candidates for smaller helpers. Compare each change with the fused
   baseline while preserving side-exit state. The
   [research guide](../research/rxvm-jit/vm/README.md) describes the
   controls, profile counters and sampling method. Cross-call trace formation
   and frame reconstruction have published precedent.
   [Gal et al., sections 3.1 and 3.3](https://doi.org/10.1145/1542476.1542528).

   **General hot loops and helper costs — approved research increment.**
   Build the control-flow graph from canonical RXBIN on a hot backedge.
   Admit single-entry cycles independent of instruction sequence. Generate
   native control flow and directly lower supported register operations. Call
   existing VM operations for admitted effects such as RexxCPS decimal
   arithmetic and stem access, and resume in the VM at explicit unsupported
   edges. Verify multi-trip native execution on the unchanged canonical
   RexxCPS workload and on differently shaped fixtures. Check strict polls,
   observable writes, helper errors, canonical fault and continuation PCs,
   and refusals. Count direct operations, helper operations and exits.
   Compare backedge-only entry with a prepared native header, including
   two-trip loops such as the canonical RexxCPS decimal loop. Select a hot
   helper from the compiled loop and lower its common case in LLVM. Count
   successful direct executions and slow paths, inspect its native code
   and measure it with the same executable and strict polling.
   Independently measure a cache for rejected backedges and guarded fast
   paths for existing references and scalar returns in fused Bounce. Use
   frozen stock and previous JIT and hold the executable fixed for option
   comparisons on both ARM64 hosts. Production selection remains open.

   The switch research VM now admits natural loops across mixed integer,
   string, decimal and stem operations. It can enter at the prepared
   header, use the existing VM operation inside the loop and specialize a
   cached string length directly. The general fixture checks observable
   writes, helper- and OS-raised conditions, two queued signals at a
   patched header and rejection of a second entry. The maintained RexxCPS
   check requires both inner-loop trips to execute natively. The stock
   timing gap, the cost of formatting a decimal twice, and the unsupported
   enclosing cycles remain open. Before adding more lowerings, compare an
   isolated general entry with the current shared research dispatch and
   validate both JIT-disabled and fused-mode costs.

   **Full-sweep Bounce experiment.** The research switch VM compiles the
   per-ball traversal, all four collision arms and the resolved bytecode
   `intabs` on the original objects. The fixtures check object fields,
   per-sweep counts, overflow and precise signal delivery inside both
   methods. Warm sweeps complete in one native entry. The remaining costs
   include reference creation and scalar return transfer inside the native
   loop. Phase CPU time and whole-program elapsed time improved on Mac and
   Linux against the frozen stock and fused controls. The standard whole
   workload fell short of the 2× hypothesis on both hosts. The separate
   [phase probe and full-sweep guide](../research/rxvm-jit/vm/README.md#measuring-a-complete-bounce-sweep)
   describe the measurement. Broader workload and production selection remain open.

   **Per-ball reference and return experiment.** The sweep can generate the
   common existing-identity reference bind and scalar return independently.
   Allocation, final releases and owned values use the VM. Strict polling
   preserves the observable caller or callee at each instruction. The
   fixtures exercise retained aliases, expired references, owned return
   storage and interrupts on both sides of a return. Both ARM64 hosts
   improved against the frozen full-sweep JIT on ordinary and tenfold
   Bounce. The long whole-program run crossed 2× stock on Mac and fell
   just short on Linux. This result applies to the original-object Bounce
   sweep. [Options and controls](../research/rxvm-jit/vm/README.md#specializing-references-and-returns).

   **General compiler experiments.** These investigations belong to
   STEP04. Keep the ordinary switch build, unchanged RXBIN and strict
   signal semantics as controls on both ARM64 hosts.

   In this increment deliver JIT requests from their originating transitions,
   map the complete common path of the RexxCPS 14-trip loop, and qualify its
   native iterations, precise exits and helper cost against canonical stock
   throughput. Include the research Level L assembler (`rrxas`) as a real
   toolchain workload using the retained sources from current `develop`. Use
   a maintained input and check the emitted artifact
   as well as stock/off/on end-to-end time and region coverage on both hosts.
   If the full region remains helper-bound, use its warm stack profile to
   select one guarded string operation. Compare it with the same binary’s
   canonical-helper control and retain exact alias, UTF and signal behavior.

   1. **JIT-off dispatch controls implemented.** Compare the same stock
      dispatch object in the research link, the full research dispatch with
      compilation disabled, and builds omitting the pending-entry check,
      backedge selection, or both. Separate controls remove the general-entry
      path and move the rejected-edge table out of the dispatch stack frame.
      Bypassing the pending JIT request on ordinary opcode dispatch recovered
      stock-level RexxCPS throughput on both ARM64 hosts. Removing only
      backedge selection left a deficit. The research switch now delivers requests from the originating
      transition after checking for signals. Its legacy control retains the
      former request test on ordinary dispatch. Check linked code alongside
      throughput because each control changes the compiler's dispatch body.
      [Control definitions and commands](../research/rxvm-jit/vm/README.md#isolating-the-cost-with-jit-disabled).
   2. **Cross-call compilation implemented in the research VM.** The general
      loop compiler follows guarded, resolved bytecode calls up to two levels
      deep and routes each return to its caller. Strict polling preserves the
      active frame and bytecode PC. On both ARM64 hosts, the original Bounce
      sweep stayed in one native region through collisions and nested library
      calls. A countdown with a persistent alias and two return paths also
      completed across successive calls. The general compiler preserved most
      of the specialized sweep's elapsed-time saving. Mac stack samples
      identified caller-to-method frame setup as the largest remaining helper
      cost. The compiler now follows register bindings and identities to
      each completed return and restores only those that can differ. At a
      resolved one-argument call, a bound frame with a proven clean mapping
      can take a shorter entry. It rechecks the live target, parent and
      return PC, binds the current argument and result, and preserves numeric
      and signal state. Both changes improved ordinary Bounce in same-binary
      comparisons on both ARM64 hosts. On extended runs the general compiler
      exceeded twice stock throughput on Mac and reached the vicinity of
      twice stock throughput on Linux. Individual Linux pairs fell on both
      sides of that threshold. See
      [calls in a general loop](../research/rxvm-jit/vm/README.md#calls-in-a-general-loop).
   3. **Complete RexxCPS outer loop implemented.** The general compiler
      follows the 14-trip loop, its nested decimal loop, both calls to
      `word()` and the four-argument source call. Check the canonical
      clause rate separately from elapsed time because the benchmark
      calibrates its workload. Keep distinct counts for each native
      region and attribute VM helpers using a warm process sample.
   4. **Research assembler workload added to the investigation.** Use the
      retained develop assembler at optimization level 1 on Sieve and on
      its own records module. Preserve the emitted RXBIN and executable
      result as independent comparisons during each run. Root loops may
      use borrowed arguments when the active register window covers them.
      Two-argument `SWAPCALL` and unenumerated jump-table targets remain
      precise, observable limits. Measure cold compilation separately from
      steady-state work before selecting more sites to compile. Prioritise
      whole-command speed on these Level L workloads. A persistent owner
      can reuse an advisory warning within its request. Reservations still
      check signed capacity, strict refusals and both debits. Use the passive
      observer to check the logical work independently of VM execution time.
      The selected caller region in `project` now returns through
      `advisoryrequest`, `reserve` and `vcanonical`, then hands control to
      the VM at `projectspace`. The repeated PHI-input walk occurs further
      out, in the cycle between `projectbody` and `project`. Use selected
      procedure re-entry counts and branch counts to locate that cycle and
      native frame counts to verify how much of it a region covers. Keep
      this region opt-in. Both live compilation and prebuilt code cost
      whole-command time against the repaired interpreter on both inputs.
      **Recursive traversal implemented.** The optional call trigger finds
      repeated procedures on the active stack. Both hosts returned every
      records PHI child to its generated parent. Focused tests cover live
      aliases, numeric state, depth fallback and nested VM and OS signals.
      Compiling the detected groups took longer end to end than the repaired
      interpreter on both workloads. Keep this tier experimental.
      Restricting interpreter entry points to the observed cycle retains
      direct native calls into supporting procedures and avoids repeated
      exits in helpers such as `nativepair`. The generated calls still
      prepare and retire ordinary VM frames. Sampling their native return
      addresses attributes this work to multiple callers. Optimizing the
      advisory request getter alone has limited scope.
      Compare a single named attempt with and without installing its generated
      entries. Match the image, trigger call and heat, and emitted object.
      Park discovery in both runs at the decision and measure execution to
      the same VM boundary, with setup and retirement visible separately.
      For the records workload, the two recursive traversals together cover
      less than half the sampled interpreter CPU time on each host. Measure
      their union across the live guest stack so nested visits count once.
      A twofold whole-command improvement needs coverage beyond those
      traversals. The remaining persistent analysis is the next broad target.
      A deferred-frame prototype resumed an effectful callee correctly
      after a signal between two borrowed updates. It still initialized
      boxed local values and register-pointer tables for each activation,
      and ran slower than ordinary native calls on both hosts. Keep the
      signal case as a test for a native calling convention.
      **Native caller-to-callee experiment implemented.** Within a compiled
      group, the caller can enter a supporting procedure with scalar LLVM
      locals and inline a guarded zero-argument getter. Cold exits rebuild
      the live VM frames before native code unwinds. The records command
      exercises this path through `reserve`. On Mac and Linux the native
      calls shortened execution after compilation. Compilation still cost
      more than the saving on the complete command. Keep this tier opt-in.
      An interpreted caller entering the group still prepares a VM frame.
      To save that cost, the caller's CALL would need to enter a cached
      native target before frame creation. Rank those incoming call sites
      by time and measure their reach outside the two recursive traversals
      before expanding the native calling convention.
      **Incoming call experiment implemented.** An interpreted direct
      call can enter a published scalar callee before creating its VM
      frame. The exact-site and lookup-only controls separate native work
      from the lookup. The existing group already covers most generated
      calls to `reserve`. Among the remaining interpreted calls,
      `tcanonical` ranks first on both hosts. Widening the incoming cache
      helps the existing JIT but still limits it to callees with scalar
      bodies. The complete records command remains slower than stock.
      Unfiltered recursive selection, including the backward-branch
      variant, also regresses on the same input.
      **ACPH discovery and direct method experiment implemented.** Shared
      checked ACPH enumeration lets the four records `componentbody`
      backedges reach graph analysis. One executes natively. The other
      three hit an unsupported cycle. An exact hot method can now
      nominate itself at call entry and follow named direct callees.
      The records path returns from `findcache` to `componentbody` in
      generated code and completes the common cache-hit traversal through
      `resolvecomponent`. Calls that leave for `valuephi` or `guardtruth`
      still return through the VM. The ordinary frame-backed call path
      preserves binding permutations and checked argument windows.
      Keep this mode experimental. With support entries enabled,
      `componentbody` and its descendants take less time than stock
      after compilation on both hosts. Compilation costs more than the
      traversal saves. The whole command is slower than stock and the
      prior selected JIT on Mac and Linux. A caller's owned cell may
      be writable through an attribute or parent-register link.
      **Two hash calls implemented and measured, 2026-12-04.** The
      [opt-in experiment](../research/rxvm-jit/vm/README.md#inlining-the-two-hash-calls-in-bucket)
      runs both `bucket` calls to `nativepair` as scalar arithmetic inside
      the caller. Each child instruction keeps its interrupt boundary.
      A returning handler can modify a live child local and the resumed
      hash observes that change, including at the aliased second call.
      Both sites run inline on the records image. Sampling from the caller's
      poll to its continuation showed that inlining reduced the time inside
      both calls on Mac and Linux. Their combined original cost was below
      one percent of command time. The paired whole-command comparisons
      showed no material gain and stock remained faster on both hosts.
      Keep this as a correctness example for a larger
      region. Select the next region by its share of stock execution time
      and include compilation in its break-even calculation.
      **Records traversal coverage measured, 2026-12-04.** On both stock
      ARM64 hosts, `resolvecomponent` is the largest of the three named
      subtrees. Much of `project` runs with `resolvecomponent` already on
      the stack. Their union with `resolvestorage` covers only about half
      of process CPU time. Even an extremely fast combined implementation
      would leave little budget for compilation on a fresh command.
      The enclosing `rrxaslegacy.runner.runentry`, including its
      descendants, covers over nine tenths on both hosts. Selecting this
      root at either the first or the thirty-second call filled the
      sixteen-procedure group. Both whole commands still took longer
      than stock. The early Mac profile showed frequent exits at
      `LOADSETTP2` and no generated call returning directly to its
      generated caller. The selected group omitted the hot persistent
      traversals and the proof methods `semantic` and `permutations`.
      **Selected runentry path implemented.** Stock CPU samples identify
      `runentry → semantic` as the dominant outgoing call on both hosts.
      Admitting `LOADSETTP2` moves most of its former exits to the next
      call. Almost all sampled time below `semantic` belongs to its
      descendants. A guarded comparison on a reference-bearing destination lets
      the typed call enter `semantic` natively. Its generated return
      reaches the original caller swap after interpreted descendant work.
      The focused profile distinguishes this from an uninterrupted native
      call and return.
      The deeper measured path runs through `typedcopies` and
      `redirectable`. Extending the group reaches both, but execution in
      `indexvalues` frequently transfers to its callees and to the VM
      for `MINLINKATTR1`. Preserve the attribute-growth and binding duties
      when investigating that path. The narrow group recovered much of
      the previous JIT's compilation cost. Neither it nor the deeper
      group delivered a material whole-command gain against stock on
      the two hosts. The deeper group's nine procedures contain neither
      `STOI` nor `ITOS` in the frozen image. Keep the call experiment
      separate from the conversion opportunity below. Use the
      [cold-command budget](../research/rxvm-jit/vm/README.md#measuring-one-compiled-traversal)
      to compare work saved after entry with compilation and total time.
      **Continuous calls in `indexvalues` implemented.** On the frozen
      records input the boxed group returns directly from `settle`,
      `metrics`, `valuespace` and `charge`, then completes the growing
      `MINLINKATTR1` in the same native activation on both hosts. The
      matched calls-only control exits at that instruction. The complete
      group still exits at the earlier `valuekind`, `inputs` and `input`
      calls. An ordered checkpoint probe counts retired work across callees
      and discards a partial observation on a VM handoff. See the
      [indexvalues configuration](../research/rxvm-jit/vm/README.md#continuous-calls-in-indexvalues).
      Most removed link exits moved to those earlier calls on subsequent
      iterations. The cold command remained slower than stock on both
      hosts and gained no material time against the same group compiled
      and then interpreted. Stock sampling on the Mac bounds the gain
      available from the complete subtree. For a cheaper-call experiment,
      measure frame handling on the repeated owner and revision checks
      against the same compiled group before widening coverage further.
      **Owner frame experiment implemented.** The boxed JIT can defer
      preparation and retirement on the three resolved calls from
      `persistent.ownerlive` through `index.matchesstamp` and `index.valid`
      to `module.identity`. A warm frame still supplies live value storage,
      argument aliases and numeric context. The ordinary dispatcher receives
      complete frames on a signal or side exit. The frozen records command
      reaches all three deferred returns on both hosts. Calibrated call-site
      timing found no repeatable saving over the previous JIT across the
      selected subtree. The cold command remained slower than stock on
      both hosts, and enabling the option in the same executable gave
      opposite median results across hosts. Keep this path experimental.
      For attribution, time the `ownerlive` call to
      `matchesstamp` under `indexvalues`, ending after its result transfer
      and frame retirement. Weight the generated and interpreted samples by their verified call counts. Compare
      whole commands separately with site clocks disabled and compilation
      included. See the [owner frame experiment](../research/rxvm-jit/vm/README.md#deferring-the-three-owner-check-frames).
      **Owner-chain inlining — measured on Mac and Linux.** Emit the three
      resolved child bodies
      inside `ownerlive`, with direct branches for their calls and returns.
      Preserve live argument aliases, whole-value returns, reference expiry,
      and canonical signal continuations. Reconstruct active calls on a side
      exit. On the frozen records command, all `405,497` compiled chains
      completed inline with zero frame materializations (`337,834` remained
      interpreted outside `indexvalues`). Refined chain attribution saved
      `60.7 ns/call` (`23.7 ms`) vs `current` on Mac and `71.2 ns/call`
      (`28.0 ms`) on Linux, but remained slower than stock per call (`647.5` vs
      `632.4 ns` Mac; `707.1` vs `684.7 ns` Linux) and slower on the cold whole
      command (`0.920×` Mac, `0.934×` Linux including `315–498 ms` compile),
      confirming that per-instruction `ldapr` acquire polls, boxed `value*`
      traffic and scoping to the `17.2%` `indexvalues` subtree blocked end-to-end
      gain. See [recursive calls](../research/rxvm-jit/vm/README.md#recursive-calls).
      **Audit profiler and automatic batch JIT (`CREXX_RXVM_JIT=auto`) —
      implemented in research.** `rxbvm_audit` + `audit_report.py` established
      that `rrxas` (`records.rxas`) executes `2.161B` bytecodes and `66.68M`
      calls (`85.8%` under `session.semantic`, `97.2%` scalar-int returns). The
      general-purpose automatic tier (`CREXX_RXVM_JIT=auto`) compiles hot
      procedures and loops across modules in one persistent `LLJIT` session with
      unboxed `i64` SSA locals, a 7-register call ABI, frame-free leaf execution,
      entry/backedge `Monotonic` interrupt polls (zero `ldapr` barriers), and
      lazy shadow-stack reconstruction on deopt/signal. On the unchanged cold
      `rrxas` records command (including ORC compilation and bit-exact `.rxbin`
      output), `CREXX_RXVM_JIT=auto` reached `2.225×` stock on Mac (`5.340 s` ->
      `2.400 s`, `632 ms` compile, `3.02×` post-compile execution) and `1.978×`
      stock on Linux (`5.992 s` -> `3.030 s`, `1,060 ms` compile, `3.04×`
      post-compile execution), and `1.657×` Mac / `1.746×` Linux on `awfy_bounce`
      (`3,000` iterations). See [automatic batch compilation](../research/rxvm-jit/vm/README.md#automatic-batch-compilation).
      **Candidate baseline (`CREXX_RXVM_JIT=auto` with background ORC worker,
      per-procedure `.o` cache, synchronous `JIT -> cold -> JIT` trampoline, and
      bytecode-proved memoization) — measured across `rrxas` and the 14-benchmark
      RXVM suite, 2026-12-05.** Pre-registering procedures in deterministic module
      order and caching ASLR-independent per-procedure `.o` objects (`954 KB` Mac /
      `1,018 KB` Linux for `155` procedures on `rrxas` `records.rxas`) raised
      warm-cache hits to `155/155` (`100%`, `14.2 ms` Mac / `11.9 ms` Linux load)
      while background compilation overlapped cold codegen (`44 ms` Mac / `34 ms`
      Linux main-thread stall) and synchronous cold sub-invocations (`343,999`
      `sync_cold` calls, `0` cold-call unwinds) kept active JIT frames live. In
      5-round rotated, SHA-256-verified Release panels:
      - `rrxas` (`records.rxas`, `--opt-level 1 --work 100000000`): Mac `5.331 s`
        stock -> `2.701 s` cold (`1.974×`, min `2.288 s` = `2.330×`; `ASYNC=0`
        `3.293 s` = `1.619×`) -> `1.777 s` warm (`3.000×`, RSS `+4.9%`); Linux
        `6.030 s` stock -> `3.520 s` cold (`1.713×`; `ASYNC=0` `4.141 s` = `1.456×`)
        -> `1.936 s` warm (`3.115×`, RSS `+6.0%`).
      - Short `rrxas` (`awfy_sieve_opt.rxas`, 669-prime execution oracle): Mac
        `0.192 s` stock vs `0.199 s` warm (`0.963×`, `0.378 s` cold seeding cache);
        Linux `0.197 s` stock vs `0.198 s` warm (`0.991×`, `0.479 s` cold).
      - Wider 14-benchmark RXVM suite (Bounce 3200 & 100, Sieve, Permute, Queens,
        Towers, Mandelbrot, Storage, List, Richards, DeltaBlue, JSON, Base64,
        canonical RexxCPS): geometric mean `1.191×` cold / `1.352×` warm on Mac
        (up to `3.912×` Queens, `2.005×` Permute, `1.610×` Sieve, `1.602×`
        Richards, `1.540×` Bounce, `1.396×` List, `1.258×` Base64, `0.995×`
        RexxCPS) and `1.244×` cold / `1.433×` warm on Linux (up to `4.221×`
        Queens, `2.246×` Permute, `1.841×` Sieve, `1.743×` Richards, `1.682×`
        Bounce, `1.481×` List, `1.280×` Base64, `0.997×` RexxCPS, zero warm
        regressions across all 14 benchmarks). All 56 `rxvm_jit` CTests (including
        28 signal tests) pass on both hosts. Production selection and threaded
        `rxtvm` integration remain open under AC05.
   5. **Guarded integer formatting experiment.** The warm outer-loop
      profile attributes repeated work to integer-to-string formatting.
      The research switch can bind a bounded formatter at compile time.
      Use the same-binary canonical-helper control, a cold-buffer fallback
      and the original stock executable. The production VM retains its
      existing formatting owner.
      **Integer string conversions implemented.** Both `STOI` forms
      can parse a signed decimal integer directly from the existing string,
      with the original helper handling other forms and conversion errors.
      The wider `ITOS` helper uses the active frame's precision and
      preserves the scratch and result state. On both hosts the conversion
      loops benefit from direct parsing and from formatting integers
      beyond the small formatter's range. RexxCPS exercises only small
      integers in its hot formatting loop. The wide formatter reuses the
      small path there and improves throughput over canonical JIT formatting.
      Individual runs finished both ahead of and behind stock on each host.
      Use a parsing workload for `STOI` and a mix of integer magnitudes
      and precisions when comparing formatters. The
      [conversion modes](../research/rxvm-jit/vm/README.md#integer-string-conversions)
      remain opt-in.
   6. **PERF-JIT-01-AOT — selected region implemented; whole image open.**
      The same LLVM caller region can execute through ORC or be exported,
      linked and loaded in a fresh process with the LLVM backend absent.
      Live tables bind helpers and frame descriptors. The loader checks
      the VM executable, canonical input and lowering configuration.
      Keep native returns, exits and whole-command time visible. Measure
      the cost of validating the image separately from loading the object
      before expanding this mechanism to additional procedures.
5. **PERF-JIT-01-STEP05 — todo, AC05.** Present the status quo and viable
   alternatives, with their measured trade-offs, for Adrian's production
   selection. Apply the first Release verdict gate only to the selected edit.

## Beta 6 Performance Beta — selected phase, mechanisms pending evidence

This phase is part of the [Release 1 plan](../docs/release-1-plan.md), serving
R1-AC-04. Record ideas now, prepare shared proof/framework prerequisites during
core development, establish the functionally complete Beta 5 baseline, and
select bounded production work for February/March. Known defects remain
immediate work; January/February is not a reason to postpone their repair.

| Candidate | Question for the complete product | Required selection evidence |
| --- | --- | --- |
| VM-MEMO-01 | Can adaptive memoization avoid expensive repeated pure procedure calls with recurring runtime arguments? | Procedure/callee effect proof; meaningful input repetition and residual cost; bounded cache keys/results/ownership and miss/disable policy; direct versus cached Release comparison including state/memory cost. Purity is proved, profitability is learned. |
| VM-FUSION-OWNERSHIP-01 | Do the current R1/R2 static fusions still justify their maintenance, and should each be retained, removed or selected explicitly by RXAS? | Matched R1-off/R2-off/both-off controls, both-engine semantics and intermediate-entry/debug/signal preservation; explicit ISA decision for migration. |
| VM-QUICKEN-REVIEW-01 | Is another runtime-dependent site worth adaptive handler specialization beyond existing caches/direct fast paths? | Current expensive client and observed behavior; incremental win over the best existing/direct/cache/static form; worker, invalidation, re-entry and observation contracts. Historical Q7 rejection remains client-specific evidence. |
| PERF-COMPILER-01 / RXAS-MAINT-01 | Which separately selected compiler or RXAS maintenance changes are justified? | Preserve compiler/ISA contracts and independent code expectations. Level L optimisation follows its selected native LLVM/RXIR plan. |
| PERF-COMPILE-LATENCY-01 | Can a no-optimizer assembler build and in-memory RXC-to-RXAS handoff materially shorten compile/load/first-result without losing diagnostics or correctness? | Compare current `rxc -n`/`rxas -n` and file-based `crexx` against in-memory text and, only if justified, typed handoff; report cold/repeated latency, RSS, artifact/package size and later execution cost separately. The [compiler-profile roadmap](../docs/ROADMAP.md#compiler-profiles-and-low-latency-compilation--comp-pipe-01) owns language and architecture decisions. |
| PERF-RUNTIME-01 / PERF-REVIEW-01 / PERF-NEXT-02 | Which numeric/conversion, string-copy, signal or object/graph costs remain material? | Current profiles and representative workloads, including C/G/L and real consumers; equivalent semantics, ownership and exact negative controls. |
| VM-PROFILER-COST-01 | Can exact census lookup, catalogue refresh and temporary trace storage avoid disproportionate profiling overhead on call-heavy or initializer-heavy programs? | Preserve counts, identities, status/overflow and unwind/restoration accounting; compare instrumentation perturbation against ordinary execution before trusting CPU attribution. Deferred; no implementation selected. |
| VM-FINALIZER-SCAN-01 | Can frame retirement skip its owned-payload scan before a thread has admitted native payload operations? | **Bounded local qualification complete; first Release verdict accepted:** retain the never-reset TLS admission latch gating only the payload scan, with conservative fallback across host entry, copies, nested attributes and worker isolation. The selected call-heavy improvement is accepted; no general throughput, sanitizer, platform or release claim follows. |
| VM-REF-RETIRE-01 | Can RXVM skip repeated ancestor marking and visits to clean physical backing while preserving aliased reference lifetimes? | Ancestor marking qualified on the selected Release generated-worker workload. Skipping physical backing during retirement remains an independent research question in the [Level L toolchain plan](../research/level-l/toolchain/PLAN.md#vm-ref-retire-01). |
| PERF-LINK-01 | Can loading, binding, dead-code or artifact work improve real application lifecycle? | Separate startup/steady-state/memory/artifact verdicts with late-load, plugin and installed-application correctness. |

The candidate descriptions below remain the detailed idea ledger. Inclusion
means evaluate and decide, not promise every mechanism or a predetermined
speedup. Generic JIT/VM-backend replacement and broad host-opcode migration
retain their separate dispositions. The approved LLVM/RXIR and static RXPA
track is governed by its own native plan, not that generic deferral.

Any new public purity annotation, effect assertion, ISA or serialized handoff
contract must be settled before January's platform freeze or receive an
explicit exception. Runtime learning cannot prove purity by observing repeated
results. Preserve the accepted RXC/RXAS boundaries and shared proof machinery.

Use the governed portfolio plus suitable application/C/G/L controls; preserve
the canonical workload and comparator rules. Keep correctness, first ordinary
Release verdicts, stop/revert decisions, lifecycle/RSS/artifact costs and
cross-platform qualification visible. Freeze optimization implementation at
Beta 6; April provides exact-candidate verification and defect repair.

## Activity Register

`VM-STARTUP-01`: repaired, validated and approved for publication through hotfix
to develop in this change, 2026-10-12. Adrian accepted
the first Release verdict and requested integration of remote develop's fixes;
final base is `b1b2a7423`. Optional rebuild indexes use explicit context scope,
owned-worker cleanup and ordered metadata fallback on allocation failure.
Focused Release and Debug pass 78 checks each; all 3,129 normal Release checks
are verified, including focused replay of two repaired upstream RXPP fixtures.
Current matched startup observations retain about 79% extended and 63–65% bare
elapsed reduction. Fine-grained contributor cost remains noisy as disclosed in
the accepted first verdict. The [qualification summary](RESULTS.md)
and [scope record](DECISIONS.md#vm-startup-01-accepted-registry-lookup-indexes) cover the findings, ownership
repair, architecture review and limits. No public layout, RXBIN, graph or dispatch
change. Normal automatic publication workflows are expected to succeed; their
live run records provide hosted results. No release is cut. These are local, non-representative startup
observations, not general throughput or release-wide claims.

Native-inference qualification is owned by the
[parent plan](../docs/planning/native-inference-backlog.md) and
[pipeline plan](../docs/planning/native-inference-ci.md). Accepted embedding
and generation overhead observations do not qualify untested devices or models.
NI-S4-P01 remains an accepted observation with unresolved cause; no further
upstream timing investigation is selected. Channel request lifetime is owned by
[its current plan](../concurrency/CHANNEL-REQUEST-LIFETIME.md).

| ID | Status | Work | Exit or decision |
| --- | --- | --- | --- |
| VM-RETAIN-01 | soft slices accepted; selected local qualification complete | The [owning plan](VM-RETAINED-STORAGE.md) selects a constant-space finite cold roster, whole-frame work and completion-based duty pacing. Hot routes/layouts, selected Release speed and both-engine local lifecycle/Apple ASan checks pass. Adrian accepted the confirmed campaign peak-memory tradeoff on 21 November 2026 in exchange for shorter collector visits. Individual-frame overruns remain explicit. | Retain the reviewed sliced core under the recorded acceptance. This disposition covers the measured candidate; broader qualification, future regression guards and long-campaign memory bounds remain open. |
| PERF-CLOSEOUT-01 | required beta 3 closeout | Resolve the remaining formal Linux QA-C obligation for the frozen Apple Stage 5 evidence, and run the named exact-SHA hosted gates for the 2026-09-30 beta 3 candidate. Do not relabel an unmatched newer run as the missing counterpart to the retained `81f159186` scorecard. | The retained scorecard has an explicit Linux disposition, and the exact beta 3 candidate has the required cross-platform evidence. |
| PERF-CLOSEOUT-02 | closed 2026-09-18 | Adrian accepted both KEYACCESS-01 and KEYACCESS-02 first Release verdicts and directed that the implementations be retained and the work closed. Recorded Windows results are about 187x faster insertion and 18.6x faster negative lookup; full-key comparison and actual-error logging remain. | [Acceptance recorded](DECISIONS.md#keyaccess-decision-2026-09-18--accept-retain-and-close); no further verdict decision or rework pending. Normal release-candidate qualification is separate. |
| PERF-BETA6-01 | phase selected 2026-09-18; mechanism selection pending | Use the functionally complete Beta 5 platform as the baseline for the February/March Performance Beta; evaluate the recorded candidates above through bounded design and first-Release-verdict gates. | R1-AC-04: accepted improvements and explicit reject/defer/regression decisions, with implementation frozen at 2027-03-31. |
| PERF-RELEASE1-01 | planned release verification | After the 2027-03-31 optimization freeze, qualify the frozen portfolio and run the smallest decisive exact-candidate scorecard needed for Release 1. This is verification following the Performance Beta, not a further optimization programme. | The 2027-04-15 RC1 and 2027-05-01 Release 1 candidate have correctness-gated, platform-labelled throughput/lifecycle/RSS/artifact evidence and explicit dispositions for material regressions. |
| PERF-REVIEW-01 | evidence-gated; no automatic change | Review CD, DeltaBlue, Towers, and Havlak only for a safe, general, material mechanism. Preserve workload equivalence and treat an inconclusive result as a retained finding. | Select one bounded mechanism with a first Release verdict, or defer the row without production change. |
| PERF-NEXT-01 | ownership design input; implementation deferred/unselected | Use Storage/List and related graph evidence to inform the [Level G ownership and nested-container workstream](../docs/ROADMAP.md#3-deliver-baseline-levels-g-and-l-by-beta-5), including its explicit heap-owner candidate. Settle required product capabilities before January; the Performance Beta does not silently introduce them later. | An approved baseline/ownership/container contract and equivalent benchmark controls exist before implementation timing is compared; broader capabilities remain separately selected. |
| PERF-NEXT-02 | later evidence queue | Retain NBody and Permute as product questions, not assumed optimizer defects. Re-profile against the then-current product before selecting work. | Current evidence identifies a general mechanism and passes the normal selection gate, or the item remains deferred. |

## Candidate Detail And Deferred Ideas

The Beta 6 evaluation queue above references these stable IDs. The phase is
selected; individual implementations are not active merely because their ideas
are recorded here or appeared in the completed programme ledger:

- Level L optimisation follows the selected
  [LLVM/RXIR and static RXPA strategy](../research/level-l/toolchain/PLAN.md#active-strategy).
  That plan owns native packaging and adapter order; the retained compiler,
  grammar, codec and handwritten inputs are correctness controls, not a
  separate interpreted optimisation campaign.
- `PERF-COMPILE-LATENCY-01`: Adrian proposed a lean no-optimizer assembler and
  compiler-to-assembler handoff on 2026-10-07 as foundations for a compiled
  execution mode and possible later INTERPRET design. The first hypothesis is
  that removing an intermediate `.rxas` file or unused optimizer setup reduces
  cold and repeated lifecycle cost. Existing `-n` switches and the RXAS buffer
  scanner are controls, not evidence of a speedup. A typed direct interface
  risks duplicated validation, metadata/source drift and a new cross-tool ABI;
  a separate executable risks package and code-size growth. Require matched
  correctness and first ordinary Release verdicts for any production edit.
  Product-contract design may be selected before Beta 6; this ledger records
  the performance hypothesis, not its schedule. Candidate only: no
  implementation or architecture selection follows from recording it here;
  Classic INTERPRET remains parked in its own worklist.
- `PERF-RUNTIME-01`: numeric value caching, string-copy fast paths, signal
  specialization, and related runtime ideas. Each needs an attributable current
  workload, semantic guards, and a regression budget before selection.
- `VM-PROFILER-COST-01` (under `PERF-RUNTIME-01`; deferred, unselected;
  recorded 6 November 2026): the [timing/count census](../docs/ai-context/RXVM_INTERPRETER.md#timingcount-profiling)
  performs linear branch/call-row lookup and allocates activation trace and
  call-window scratch storage. This bookkeeping can dominate instrumented
  timings and is included in procedure self time. The selected rrxas diagnostic
  also repeatedly refreshes the catalogue at initializer boundaries; native
  sampling attributes substantial instrumented startup to that refresh. This
  perturbs the diagnostic and does not attribute ordinary assembler cost.
  Consider indexed exact-row
  lookup and bounded trace-storage reuse, preserving site/target identities,
  counts, schema, overflow/degraded status, signal unwind and restoration.
  Require unchanged accounting and a bounded ordinary-versus-instrumented
  comparison before claiming better attribution. No profiler, VM, API or mode
  change is selected; current counts remain diagnostic, not CPU percentages.
- `VM-FINALIZER-SCAN-01` (retained native mechanism): a never-reset TLS
  native-descriptor admission latch gates only owned-local and `a0` payload
  scans. Admission permanently restores the conservative scan; signal,
  reference, invocation and other frame cleanup remain unconditional.
  [The owning decision](DECISIONS.md#vm-finalizer-scan-01--selected-tls-admission-gate)
  records its ingress, cleanup and qualification limits.
- `VM-MEMO-01`: user-proposed procedure-result memoization, captured
  18 September. Hypothesis: repeated runtime argument values at expensive pure
  procedures justify a bounded result cache even when RXAS cannot fold the
  calls statically. Opcode effect metadata is a starting point, not a
  procedure-purity certificate: prove argument/global/reference dependencies,
  externally visible writes and transitive callees, and define errors,
  observation modes, cache keys, mutable-result ownership and binding lifetime.
  A possible first scope is fixed scalar inputs/results with no mutable
  external dependencies. Require current repetition/cost evidence and an
  ordinary Release cache-on/off comparison including memory and miss costs.
  Candidate only; no annotation, transported proof, ISA or implementation
  decision selected. Memoization does not require adaptive opcode rewriting.
  *Research note (`CREXX_RXVM_JIT=auto`, 2026-12-05):* `rxvm_jit_auto` now
  implements a static call-DAG fixed-point bytecode verifier (`PURE_SCALAR` /
  `PURE_READONLY`) paired with a 128-entry direct-mapped cache (`3 KB`/proc),
  8-bucket attribute-epoch + `ENDLIFE` invalidation, and a `< 32 / 256`
  miss-rate auto-disable gate. On `pure_fib(28) × 50` (Mac), `MEMO=1` reduced
  elapsed time from `160.5 ms` (`MEMO=0`, `9.1×` stock) to `17.7 ms` cold /
  `11.1 ms` warm (`82.7×` / `131.7×` stock); on `rrxas` (`records.rxas`), three
  `edgeprofile` predicates proved `PURE_READONLY` (`9.1 KB`), observed `0/256`
  hits due to caller-loop `ENDLIFE_REG` epoch bumps, and auto-disabled at zero
  steady-state cost (`1.713×` `MEMO=1` vs `1.712×` `MEMO=0` Linux). Product
  selection remains open.
- `PERF-LINK-01`: VM/link and dead-code hygiene. Keep artifact size, lifecycle,
  throughput, and late-loaded/plugin behaviour as separate verdicts.

  **VM-STARTUP-02 — future candidate; unselected:** minimize VM startup by
  investigating further static relationship/index preparation at the
  `rxlink`/RXBIN stage, retaining only necessary process-local pointer binding
  and execution preparation. Current dirty linking eagerly rebuilds compatibility
  method/factory registries, independently constructs their temporary metadata
  indexes, then rebuilds graph bindings; graph factory binding counts and fills
  providers in separate passes, repeating signature work. Evaluate lazy
  compatibility registries, a shared temporary index and narrower graph-binding
  passes against the current design. Graph bindings currently consume
  compatibility entries, and generic/native/cross-image paths retain those
  registries: overlap does not establish safe removal. Preserve late loading,
  native providers, cross-image resolution, factory selection, module
  initializers, TRACE/debug observations, ownership, failure fallback and
  teardown. Require independent correctness before matched ordinary
  profiling-off Release load-to-first-result, peak RSS, image/package size and
  steady-state cost comparisons under the existing first-verdict gate, covering
  both concrete VMs and installed consumers. No gain is claimed; this entry
  approves no implementation, format or architecture change.
- `PERF-ISA-01`: file-I/O call migration remains a design study. The user selected the
  [typed attribute-access direction](NR-09-MAPPING-REGISTER.md#perf-isa-01--typed-attribute-access-direction)
  after the actual-tool performance repair, with exact contract review before
  product edits. The shared typed family, compiler emission and selected
  integration/QA are qualified for local delivery after the accepted revised
  focused Release gate. Full-family L1/L2 optimization remains outside that
  bounded qualification. The existing
  [receiver and VALUE contract](../compiler/docs/inlining_design.md#receiver-and-value-argument-contract)
  owns the required semantics. This bounded verdict establishes no general throughput
  or memory readiness, and general argument-copy elision remains deferred.
- `PERF-JIT-01`: the [local hot-region JIT investigation](#rxvm-performance-investigation--perf-jit-01)
  uses a separate opt-in executable. Production JIT/MIR and broad VM/ISA
  replacement remain open decisions alongside the separately selected
  [LLVM/RXIR and statically bundled RXPA provider](../research/level-l/toolchain/PLAN.md#active-strategy).
- `RXAS-MAINT-01`: proposed incremental proof/typed-plan/application
  consolidation, preserving the cheap local engine and RXC AST framework.
  Existing shared APIs are the foundation; duplicated semantic scans and
  output-changing structural refactors are the risks. Require per-family
  contracts, unchanged-output controls and targeted regressions. No framework
  replacement is selected; see the [follow-up proposal](../docs/planning/release-1/optimization-maintainability-and-fusion-ownership.md).
- `VM-FUSION-OWNERSHIP-01`: review independent private VM pattern selection,
  comparing removal, migration to an explicit RXAS-selected guarded instruction
  and bounded retention where the measured tradeoff favors it. First measure
  matched current R1-off,
  R2-off and both-off controls; preserve alias, lifetime, intermediate entry,
  signal, TRACE/debug and both-engine semantics. Historic 1–3% List gains are
  not current whole-product evidence. No new fusion, ISA change or implementation
  is selected; the same proposal owns the decision gate.
- `VM-QUICKEN-REVIEW-01`: original objective and current feasibility reviewed
  on 18 September in the same follow-up. Q7's reference/COPY prototype did not
  beat the best direct/compiler placement; the accepted production outcome was
  a direct MKREF improvement. Current interface caches already retain runtime
  type/target facts, distinct from static R1/R2 fusion. A new adaptive family
  needs a current hot runtime-dependent cost left after those caches, a bounded
  direct/cache/adaptive comparison, and worker, invalidation, observation and
  lifecycle proof. Review complete; no new experiment or general framework
  selected. Historical Q7 rejection is not a universal impossibility result.

## Retained baseline and decisions

PERF3 and POSTPERF-01 through POSTPERF-05 are complete. Accepted mechanisms,
negative decisions and reopening triggers are consolidated in
[DECISIONS.md](DECISIONS.md). The
[qualification summary](RESULTS.md) retains
its final samples and identities while the formal Linux QA-C criterion is open.
It does not qualify a later release candidate.

The normalization-certificate formal verdict remains visibly unresolved in
[UNICODE-CERT-01](UNICODE-CERT-01-WORKLIST.md). Numeric runtime caching remains
unselected under [VALUE-CACHE-01](VALUE-CACHE-01-WORKLIST.md); use current
optimized residual-cost evidence before reopening it.
