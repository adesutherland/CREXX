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

**LEVELC-TARGET-01 — approved C-only infrastructure direction (19 October).** The
[compiler architecture](../research/level-l/compilers/doc/levelc-architecture.md#optimisation-ownership)
and [delivery plan](../research/level-l/compilers/PLAN.md#c-first-delivery-milestone)
own C-OPT-01–06: remove proven-unused activation setup, allocate by liveness,
use direct context-aware library calls and improve pool/call selection before
considering machine primitives. Hypothesis: removing repeated configuration,
copies and dispatch lowers Classic workload cost without weakening observations.
Risks include EXPOSE/VALUE aliasing, numeric context, LOSTDIGITS, handler/TRACE
behavior, call-window ownership and hidden helper costs. Compare the best
existing instruction sequence and library/selector repair before proposing any
RXAS/VM operation. Shared Unicode extraction must preserve table ownership and
algorithm/code-shape properties; it is not a new Unicode speed claim.

Required evidence is independent correctness and actual RXAS/helper inspection;
production candidates additionally need representative ordinary Release time,
storage and cross-engine results under the first-verdict gate. No measured
performance win or native primitive is selected by this proposal. Generic L/C
research retains its formal-performance exception. Exact public ISA/storage
contracts and production performance edits require their existing approval;
INTERPRET image-ownership work occurs only in the final implementation stage.

**RCOST-01/02 — implemented and qualified by focused C research checks.** The
[compiler plan](../research/level-l/compilers/PLAN.md#selected-interpreter-cost-follow-up)
owns first-use grammar preparation, checked CFG layout with full facts on demand,
and proved-dead location-state removal. Source/grammar equivalence, loaded-table
validation, numeric/signal behavior, payload ownership and actual RXAS retain
their focused checks. **RCOST-03/04 remain future only. RCOST-05 is implemented
and locally qualified for the selected generic SDK/generator and C integration
profile.** The [generic LDP plan](../research/level-l/PLAN.md#current-action-prepared-definitions)
owns the prepared-definition contract and local-commit readiness, related to
`PERF-COMPILER-01`/`PERF-RUNTIME-01`. The Level L formal-performance exception
applies; this bounded Debug research qualification establishes no general
startup-speed, peak-memory, Release, platform, SAN or production-performance
verdict and selects no new VM mechanism or broad campaign. The plan's future-only
LDP-FUTURE-01 retains hydration buffer-lifetime measurement as an opportunity,
not additional implementation or qualification.

**LIR-SCHEMA-READ-01 — implemented and locally qualified: bounded startup repairs.** The
[generic Level L plan](../research/level-l/PLAN.md#current-action-ir-schema-reads)
owns the sealed field-ID index/canonical manifest cache, bucketed mutable field
admission, scoped receiver/arena reads and local C/AST lookup reuse. Original
lookup/admission authorities, mutable reads, IDs/order, errors and equal-schema
compatibility across owners remain unchanged. Selected correctness, emitted-code,
integration and matched first-result checks and owning docs are complete;
delivery is local only. Broader Level L acceptance and
formal Release/platform/SAN or general performance qualification stay open.
Remaining checked-table/schema-registration work and correct owned copies retain
their contracts. Native RXBIN loading is outside the VM procedure profile and
remains separate, as do cold-launch/load variability and the existing future
RCOST-03/04 opportunities. No new
native/wire/ISA mechanism or broader performance campaign is selected.

**LFP1 — implemented and locally qualified: trusted frozen generated definitions.** The
[generic Level L plan](../research/level-l/PLAN.md#current-action-frozen-definitions)
owns the explicit prevalidated path: packed reads and bounded wrapper creation,
without hydration or full runtime validation; the checked external loader stays
separate. Preserve source/read/ownership semantics, build-time validation and
explicit frozen mutation refusals. Internal scalar count/bounds reads avoid
whole-definition receiver copies, and AST projection uses the encoded
per-mapping field lists without rebuilding indexes or hydrating arrays.
The selected SDK, both generator formats, C integration and complete first-result
checks are qualified. Name lookup retains candidate scans/decoding to preserve
exact loose equality; further lookup-throughput acceleration remains future only.
This establishes no general speed, Release, platform, SAN or production-performance
claim, selects no new VM/ISA, and does not extend RCOST-03/04.

**LEVEL-L-EMISSION-01 — approved STEP05 cleanup (15 October).** The
[compiler plan F5-STEP01](../research/level-l/compilers/PLAN.md)
owns this bounded Level B change. Hypothesis: shared indexed source-position
lookup avoids repeated prefix scans; lazy defaults and selection-derived call
windows remove unnecessary compiler work and emitted state without changing
execution. Risks are CRLF/Unicode boundary changes, undersized hidden/cold call
windows, lost control-entry anchors and changed default semantics. The initial
experiment froze after focused independent source-index and C/G checks, then
compared ordinary profiling-off Release products with retained `afcde7f6`
products. A Level B consumer measured paired C/G compiler lifecycles, with
source/binary identities and serial samples. Compile latency, RXAS/frame shape
and memory were recorded separately; static counts are not speed claims. This
cell has no corresponding RexxCPS workload. That first verdict preceded broader
QA and shared-pass implementation under the policy then in force. It establishes
neither production replacement nor a portfolio-wide performance claim.
The accepted first verdict used 36 paired samples per language: C paired median -2.78%, G timing
inconclusive, smaller RXAS/frames in both and no peak-RSS regression. Adrian accepted this cleanup verdict on 15 October and authorised continuation.
The shared-pass increment is now locally qualified under F5-STEP02–04, with
fewer runtime computations/branches and helper calls on the paired examples;
[current compiler plan](../research/level-l/compilers/PLAN.md). This does not
establish a compiler-latency or memory improvement. Adrian subsequently clarified on 15 October that
formal performance testing is not required for this research project. The root
`AGENTS.md` now scopes the exception; no second formal Release verdict, AC-power
or prescribed-sampling gate applies. The Release product and focused checks
passed. Battery-powered pilots supported no formal performance claim;
functional/resource/code-quality and later production-replacement criteria remain.

**LEVEL-L-IR-01 — numeric IR storage screen (15 October).** The approved
[compiler foundation plan](../research/level-l/compilers/PLAN.md)
compares fixed-width record and column storage before retaining its first
layout. Hypothesis: row records favour append and whole-operation handling;
columns may favour field scans. Risks are incorrect growth copies, changed IDs,
width/extent overflow and misleading omission of side-table/pool costs.
The Level B [harness](../tests/performance/levell_ir_storage.crexx) checks identical
values before measuring construction, scans and field rewrites. This is a
non-representative storage mechanism screen, not a compiler speed or memory
qualification. RexxCPS has no corresponding IR arena workload and is inapplicable.
The [storage decision](DECISIONS.md#level-l-ir-01--initial-foundation-storage) records
the serial Release observations: all fields/checksums agree, rows favour construction
and columns slightly favour the single-field scan/update. The initial foundation
retains row records. Warmup trends and excluded VM overhead are explicit. This
bounded screen is complete; representative compiler measurements remain open.
No production compiler/VM optimisation is selected.


**LEVEL-L-PARSER-01 — experimental language-tooling research (10 October).**
The [local research plan](../research/level-l/PLAN.md) owns the wide source audit,
native Thompson-NFA/DFA and grammar-generator PoCs, re2c wrapping, actual Pika
reference probes, diagnostics and lex-first equivalence/cost analysis. Hypothesis:
token-boundary seeding and byte-alphabet compression reduce structural parser
work for long identifiers and opaque strings/comments. Risks: PEG priority,
contextual keywords, lost trivia/locations, left-recursive semantics, unbounded
lexer rollback and quadratic fixed-point updates. Required evidence: identical
recognition/token spans on declared fixtures, adversarial counterexamples,
operation counts, retained serial raw samples including lexing cost, and source
and binary provenance. This is a non-representative, single-mechanism research
screen; RexxCPS cannot measure this parser mechanism and is intentionally absent.
No production compiler/VM change or performance verdict is selected.
The research proof is now executed: the established Rexx-like `.levell` AST
feeds native DFA and retained direct third_party/re2c/cREXX backends, with four opt/no-opt/VM
surface comparisons passing. Native token-first counts and raw paired screens
are retained, alongside actual Pika mixed-recursion and quadratic live-object
counterexamples and a quadratic maximal-munch rollback witness. Production
backend selection, full parser-maker syntax, AST projection, Unicode breadth
and owned parse-context lifecycle remain separate acceptance work.
The expanded native portfolio and representative owned source-tree/composite
consumers now execute. The [lifecycle review](../research/level-l/COST.md)
retains passing opt/no-opt checks on both VMs, but the first timing block is
inconclusive: its outer timer charged previous-context release and the host had
concurrent compiler activity. The corrected boundary is qualified; uncontended
measurements and final interpretation remain open. No speed ranking, per-engine
live-memory result or production selection follows from that block.

**LEVEL-L-PARSER-01 continuation, 12 October.** Pinned XID classes expose
expensive string-mask copying and repeated whole-NFA scans in the provisional
regular constructor. Hypothesis: binary membership masks plus a work-queue
for epsilon closure preserve the exact subset construction while making large
property classes usable. Semantic risks: missing epsilon edges, changed
alphabet equivalence, lexical priority and nullable-token admission. Required
checks: generated DFA recognition/spans against raw Unicode membership, byte/
scalar controls, both VMs and opt/no-opt, plus unchanged simple-language
artifacts where representation permits. This remains an experimental,
non-representative Level L mechanism repair, with no production compiler/VM
edit or formal speed verdict. The first full-XID attempt was stopped during
concurrent functional build work; it is not a timing comparison. The binary-mask,
queue and sparse-key implementation now passes independent XID membership/span
checks over 12,523 inputs in eight cells, legacy Unicode workload parity and
32 byte-identical artifact regenerations after warning cleanup. No speed ratio
or representative performance verdict is selected.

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
   throughput. Include the research Level L assembler (`llrxas`) as a real
   toolchain workload. Use a maintained input and check the emitted artifact
   as well as stock/off/on end-to-end time and region coverage on both hosts.

   1. **JIT-off dispatch controls implemented.** Compare the same stock
      dispatch object in the research link, the full research dispatch with
      compilation disabled, and builds omitting the pending-entry check,
      backedge selection, or both. Separate controls remove the general-entry
      path and move the rejected-edge table out of the dispatch stack frame.
      Bypassing the pending JIT request on ordinary opcode dispatch recovered
      stock-level RexxCPS throughput on both ARM64 hosts. Removing only
      backedge selection left a deficit. The next implementation should
      deliver an entry request from the transition that creates it while
      retaining the existing signal polls. Check linked code alongside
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
   3. Extend the highest-cost viable RexxCPS region and compare canonical
      clauses per second with stock. The research VM trails stock with the
      JIT both disabled and enabled. Separate stock VM sampling on Linux
      placed more samples in the enclosing 14-trip loop outside the decimal
      loop than in the decimal loop itself. The first refusal in the outer
      loop was the four-register `NULLN`. The general JIT now admits the
      three- and four-register forms through the VM's checked cleanup path.
      All nine consecutive clears in the outer loop pass graph selection.
      The next refusal is `ITOS`, followed immediately by `CONCAT`. The
      source subroutine's first refusal moves from `NULLN` to `CONCAT`.
      Neither loop reaches a compiled latch yet. Evaluate the adjacent
      conversion and concatenation together, preserving string ownership,
      numeric state and the intervening signal boundary. Decimal-format
      reuse is a bounded alternative if the duplicate call sites account
      for enough time.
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
| PERF-COMPILER-01 / RXAS-MAINT-01 | Which source/inlining or machine transformations remain useful on the complete C/G/L product? | Current emitted-shape/cost evidence; coherent AST rewriting; common RXAS facts, typed proof plans and edit contracts; no transported compiler-only assertion. |
| PERF-COMPILE-LATENCY-01 | Can a no-optimizer assembler build and in-memory RXC-to-RXAS handoff materially shorten compile/load/first-result without losing diagnostics or correctness? | Compare current `rxc -n`/`rxas -n` and file-based `crexx` against in-memory text and, only if justified, typed handoff; report cold/repeated latency, RSS, artifact/package size and later execution cost separately. The [compiler-profile roadmap](../docs/ROADMAP.md#compiler-profiles-and-low-latency-compilation--comp-pipe-01) owns language and architecture decisions. |
| PERF-RUNTIME-01 / PERF-REVIEW-01 / PERF-NEXT-02 | Which numeric/conversion, string-copy, signal or object/graph costs remain material? | Current profiles and representative workloads, including C/G/L and real consumers; equivalent semantics, ownership and exact negative controls. |
| PERF-LINK-01 | Can loading, binding, dead-code or artifact work improve real application lifecycle? | Separate startup/steady-state/memory/artifact verdicts with late-load, plugin and installed-application correctness. |

The candidate descriptions below remain the detailed idea ledger. Inclusion
means evaluate and decide, not promise every mechanism or a predetermined
speedup. Keep JIT/backend research and broad host-opcode migration outside the
selected phase unless Adrian explicitly changes their existing dispositions.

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

- `PERF-COMPILER-01`: later Level L inline slices, bounded register
  finalisation, hoisting, and late-inlining consumers. Start from a current
  profile and reuse the graph/proof service; do not broaden an unsupported
  inline shape as a shortcut.
- `LIR-SCHEMA-READ-01` (under `PERF-COMPILER-01`): the sealed index/cache
  repairs are implemented and locally qualified as described above. The existing
  generic plan closes the diagnosed bounded startup pass; a new optimization
  requires new concrete evidence and selection, preserving mutable behavior and
  exact schema compatibility. Source/bytecode profiler counts are diagnostic; recursive
  logical copied bytes are not physical memory traffic. Build-time standard-C
  schema preparation remains a separate, unselected larger alternative.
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
- `PERF-ISA-01`: file-I/O call migration and measured RXAS instruction-family
  review. These remain post-Release-1 design studies; no opcode or RXBIN change
  follows from the old ledger alone.
- `PERF-JIT-01`: [local RXVM investigation](#rxvm-performance-investigation--perf-jit-01)
  with an evidence gate for an isolated LLVM hot-region prototype. Production
  JIT, MIR and other backends remain unselected.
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
