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

**VM-SLAB-UNLINK-01 — retained; selected local research qualification complete.**
The [shared scaling plan](../research/level-l/toolchain/PLAN.md#current-action--shared-scaling-investigation)
owns the contract, stable acceptance criteria and sequence. The native worker's
owned and available slab predecessor scans make repeated non-LIFO return
quadratic, including post-result cleanup. Two private previous links replace
both scans with constant-time splice operations. The 80-byte, version-2 header
adds 16 bytes per 64 KiB slab while retaining 16-byte payload alignment,
per-allocation capacity, ownership, reserve, statistics and locking policies;
default 16/32/64-byte classes lose one slot and the 16 KiB class still holds three.
Oversized extents already have the required links and remain unchanged.
Keeping singly linked lists with special teardown order does not repair ordinary
returns; an external predecessor index adds avoidable lookup/allocation duties.
Independent source review, the maintained Release allocator unit and the first
ordinary Release end-to-end comparison on unchanged frozen inputs are complete.
Adrian accepted retaining the candidate and proceeding with focused native QA.
Focused native Debug and maintained Apple ASan affected-component QA are
complete. The complete 63-module frozen-corpus and actual-source two-generation
gates pass on the matching fixed VM lane, with independent G execution and
generation image/accounting identity. Apple LSan is
unsupported. This acceptance is scoped to the research investigation; it is not
a broad production performance, general throughput, platform, release or
sanitizer-clean claim.

**LEVEL-L-RXAS-COST-01 — OFF and explicit fast level locally qualified.** The
[selected shared-scaling investigation](../research/level-l/toolchain/PLAN.md#current-action--shared-scaling-investigation)
qualifies the retained projection/borrowing, component-continuation, requested-use
and slab-unlink repairs, including complete frozen-corpus and actual-source
two-generation self-assembly with independent G controls. The chronological
five-commit chain, preserved baseline and required metadata/bytecode/VM rebuild
boundaries are recorded in that plan. Ordinary allowances and handwritten
targets remain unchanged; native RXAS supplies a bounded scaling reference,
not an infallible correctness oracle. Larger modules still require substantial
per-module resident memory and seconds or minutes, with Darwin peak footprint
distinct from RSS and logical bytes. General LB-COPY-01 remains future work;
this is bounded macOS ARM64 research qualification. The
[authoritative toolchain plan](../research/level-l/toolchain/PLAN.md#current-action--fast-legacy-equivalent-rxas-level-1)
owns the full native-family Level L fast path, separate optimizer caps,
early practical checkpoint and selected local family/physical/runtime/delivery
qualification. The ordinary 1M optimizer cap is a regression/resource screen,
not a promise to admit every larger input; qualified work reductions may change
which inputs fit. Larger manual requests remain explicit. Only the comparison QA
aggregate selects 2M in maintained tests; defaults stay at 1M/64MiB, with no
automatic scaling or retry. Assembly cost and emitted-program runtime remain
separate, without a general speed or native-gap claim. Unused canonical pool entries may
remain. No performance completion, wider release/platform qualification or
numeric mapping of the expensive optional current/SSA strategies is implied. The
completed restoration/assessment retains GRCM/GRCR and
RXSG/LRK/LRDIAG/COMMENT/PRREC/RXGAP/RXCOST criteria. Shared records
avoid derivation/AST construction for physical RXAS; request-local comment
preparation shares exact shields and filters opener candidates. Those repairs
retain grammar/source/metadata identity, atomic lifecycle and unchanged
allowances, with selected local generic/library/fixed RXAS qualification.

**CIR-REFRESH-01 — completed focused research comparison.** The existing
[compiler-prepared increment](../research/level-l/toolchain/PLAN.md#current-action--compiler-prepared-inlining)
owns the qualified repaired-compiler panel refresh and one runtime-selected synthetic
byte-stream checksum with repeated compiler-produced G cross-module calls.
Matched ordinary-optimized objects, retained source/TRACE and normal callables,
an exact original hot selector and independent checksums isolate the LP1 pass.
The serial profiling-off Release comparison with balanced paired order supports
useful hot-call runtime and native retired-instruction reductions. The cold
native-B input bridge performs no kernel computation. The independent hand
target remains materially smaller and faster: retained argument transport,
typed-cell reset, control materialization and caller-frame growth expose later
shared cleanup/assignment opportunities, rather than necessary new semantics.
This battery-powered pilot is a non-representative single-workload research
observation under the Level L exception, not a production candidate, portfolio
score, general inliner restart or wider LL acceptance. Further code-quality or
toolchain completion work requires its next finite block. Defaults and
allowances remain unchanged; timings and raw samples stay in conversation.

**LFAST-BIF-01 — selected closed-tag family locally qualified.** The
[current COSTNEXT action](../research/level-l/toolchain/PLAN.md#current-action--bounded-cost-and-inliner-feasibility)
owns the completed bounded profile, coherent source repair and finite affected
qualification. Sixteen status sites plus 87 closed-tag sites across ten named
owners use strict comparisons, existing numeric tags or exact ordinal dispatch,
preserving semantics, binary output and all four public ledgers. Matched
ordinary Release G/costly-input checks support retaining the source execution-cost
repair; large resource costs remain, with RSS, Darwin peak footprint and logical
bytes distinct. The prior SCALE complete self-build result was not rerun here.
This is not a repository-wide BIF purge or a native compiler change. The
[owning LFAST-BIF record](../research/level-l/toolchain/PLAN.md#lfast-bif-01)
keeps the three dynamic policy-name searches explicit and owns the unselected
LFAST-POLICY-INDEX-01 and LFAST-STATUS-CODE-01 options. COSTNEXT's bounded
three-target old-inliner feasibility assessment is complete and supports
continued stop. Runtime oracles pass and the loop matches the executable hand
target after label renaming; root staging and crossed candidate-render refusal
remain. The exact label subguard, exclusive subphase CPU and refused-child
actual work are unresolved; failed child caps are not measured work or RAM.
The separate reviewed source checkpoints and unchanged inliner WIP retain their
recovery/qualification boundaries in the plan. Wider INL/DEMAND/CP acceptance and
full self-build qualification at that checkpoint were not established by this
bounded closeout. Aggregate copying is separately commissioned below.

The native H01 all-alias common-delta/frame-rebasing repair and VM BCTP
ignored-overflow continuation repair are locally qualified by independent
structural/runtime regressions. Physical frame differences, G/A meanings and
signal-handler override duties remain binding. Neither ordinary defect was an
instrumented sanitizer finding.

Native counted-call bounds still require raw ENTRY alias/reference effect
nodes in `assembler/rxas_flow_ssa.c`. The maintained exact-count comparison
cases show a missed optimization when agreeing facts prove no escape despite
a coarse effect advance; native output remains correct. Level L uses the
shared captured-count/local-BASE and absence facts for those cases, retaining
the aliased-count negative. A future native precision repair would need that
same semantic proof and existing positive/negative closure; no native repair
is selected by this finding.

The remaining LR account distinguishes lookup/call-window work, repeated
lookahead reads, semantic-stack/capture operations and owned-result publishing.
The exact identity-reuse intersection is narrower than unary reductions;
counts and replay loops do not establish CPU shares. The implemented modest
block combines one owning table lookup/direct engine call, scalar lookahead
caching with epsilon-only source-anchor reads, and exact identity-slot reuse in record
mode. Public action/target wrappers, ordinary tree/AST behavior, diagnostics,
ownership and limits remain duties. Selected product controls preserve exact
records, RXBIN, assembly accounting and hand/G/native results under unchanged
caps. Fresh matched profiling-off Release service/command observations preceded
the full affected panel and show a modest input/lifecycle-specific benefit,
not a general speed guarantee or native-gap closure.
The prepared internal identity flag has the exact one-RHS/no-mapping/no-barrier/
no-group-rewrite predicate. Its final classification pass is prepaid under the
existing allowance; preparation usage may increase, with no added row storage,
user metadata, ISA or LFP/LDP change.

Last-query caching is rejected for limited reuse and insufficient marginal
benefit against storage/accounting complexity. Auxiliary probe cache/counter
storage was diagnostic and unaccounted, not product resource qualification.
Hybrid dense/sparse row dispatch
is an unproven future hypothesis, with no selected follow-up or further
prototype work. The plan records the finite core/table-profile/fixed-consumer
closure and early matched Release comparison for this block; no automatic new
installation, platform or sanitizer campaign is commissioned.

Disposition: the shared-record, comment and three-part LR increments are locally
qualified on macOS ARM64 for their selected generic/library/fixed RXAS controls.
The accepted small hand case remains a control, not a tuning target. RXSG found
no material accidental startup mistake, without absence proof: retained-debug
closure/metadata load/decode/link dominates, while preparation/init/teardown do
not explain the main delay. The packed command already strips its own source/
TRACE, a different mode. The plan owns detailed method limits and findings.

Same-code/same-byte metadata doses show token/record-volume cost; each dose's
probed output/accounting matches its plain control, with canonical native/L
disassembly and runtime targets passing. Direct records is the largest measured
assembly stage, but counts/phase ranks are not CPU shares or general complexity
proof. The main source cause is `llfront`/`llcfg` normal form: separate token,
capture, binary-sequence and left-choice/list nonterminals induce linear helper
reductions even tree-free, with exactly reconciled lookup counts. Native Lemon
expresses the terminals directly; no removable benefit is established.

The earlier diagnosis left compaction/materialisation unselected; GRCM owns the
subsequent approved implementation. Captures, spans, barriers, published raw-tree
identities and owned APIs remain duties. The native gap and detailed startup/
copy attribution remain open; no cache/index follows.
GRCM retains its generated RECORD-only sibling, canonical tree/AST routes and
budget-sharing authored diagnostics. The original combined materialisation trial
passed its finite functional controls but did not establish a net elapsed-time
improvement. The approved partial rollback removes that trial's typed/flat APIs
and consumer path while keeping shared semantic records and compact generation.
The native gap remains open.

The bounded value review in the same plan separates canonical/compact parsing
from prior boxed/current flat IO on one shared core. Exact-output Release
controls demonstrate cancellation: compaction reduces parser cost, while flat
normalisation and binding are more expensive. Compact parsing with the prior
boxed materialiser retains the useful benefit. Rebuilt prior IO is a component
control, not an exact parent-commit binary. Native OFF assembly on the same
source remains cheaper; native whole-command and repeated L service costs have
different boundaries.

Approved disposition: retain compaction and canonical diagnostic/tree/AST
contracts, restore prior boxed normalisation/binding, and remove the new typed
writer/reader/flat API path. The plan owns the completed implementation and finite
local build-tree/image qualification. Repeated checked-access call chains, writer staging and
owned publication explained the trial's retained work, without proving exclusive
CPU shares or deep-copy/RSS savings. Independently qualified semantic records,
comment and LR-kernel repairs remain. The runtime numeric semantic recipes describe
records/fields/captures/spans; they do not execute RXAS or run an optimizer.
The later generated-action/text-view experiment is now withdrawn by user
selection. Its single owning emitter was correct in selected B/RXAS controls,
but the end-to-end parser benefit was marginal against added generation,
bootstrap, code-size and grammar-compilation cost. Frozen-AST view/facade binding
made the inclusive existing consumer slower. Neither result supports retaining
unused machinery or claims a general impossibility; the
[durable decision](DECISIONS.md#level-l-gav-01--withdraw-generated-actions-and-text-views)
owns reopening conditions. Both experiment surfaces return to the qualified
compact/boxed baseline; generic AST construction/manipulation remain.

The restored OFF baseline and finite existing-capability assessment are locally
qualified. All selected transformations retain independent runtime outputs;
current/SSA give the same hand/G output, without a lower elapsed-time case for
SSA. Real-G initial analysis has substantial cost, so masks do not establish a
cheap tier. Output remains staging-heavy relative to the hand target. Sieve is
admitted, but current keeps it and SSA only renumbers registers; no material L
runtime gain is established, while the external native control is faster on
that selected workload. Structural counts do not explain exclusive CPU cost.
Keep OFF as the assembler baseline, current as the preferred optional cleanup
default and SSA explicit; no numeric-level mapping of those engines is selected. The
[durable decision](DECISIONS.md#level-l-optcap-01--off-baseline-and-explicit-costly-cleanup)
recommends a bounded legacy-equivalent stage before rich analysis; the active
FAST contract above now owns that approved implementation and qualification,
without commissioning mask tuning. Ordinary defaults, hand targets and the
wider qualification boundary remain unchanged.

Legacy-equivalent optimization has not started. This is a nonrepresentative
single-tool investigation with no corresponding RexxCPS workload. The Level L
research exception applies; no production replacement or broader performance
campaign is selected. Report measurements in conversation and delete scratch;
retain no timing/count-result tables or logs here.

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
| VM-PROFILER-COST-01 | Can exact census lookup, catalogue refresh and temporary trace storage avoid disproportionate profiling overhead on call-heavy or initializer-heavy programs? | Preserve counts, identities, status/overflow and unwind/restoration accounting; compare instrumentation perturbation against ordinary execution before trusting CPU attribution. Repeated initializer catalogue refresh materially perturbs the selected llrxas diagnostic. Deferred; no implementation selected. |
| VM-FINALIZER-SCAN-01 | Can frame retirement skip its owned-payload scan before a thread has admitted native payload operations? | **Bounded local qualification complete; first Release verdict accepted:** retain the never-reset TLS admission latch gating only the payload scan, with conservative fallback across host entry, copies, nested attributes and worker isolation. The selected call-heavy improvement is accepted; no general throughput, sanitizer, platform or release claim follows. |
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
- `RXAS-AGGREGATE-COPY-01` (under `PERF-COMPILER-01`; selected local research
  qualification and scoped local delivery complete): the existing
  [AGCOPY plan](../research/level-l/toolchain/PLAN.md#current-action--aggregate-copy-optimization)
  owns one shared L fact/rewrite and research RXAS consumer with explicit opt-in
  level 2 after legacy, preserving 0/1/default routes and allowance policy.
  The approved transparent COPY contract applies uniformly; central fact
  improvements may legitimately change earlier conservative proof decisions.
  Remove whole-aggregate
  receiver copies used only for a child read
  or a proved copy-update-writeback, especially in Level G containers. Reuse
  shared IR/RXAS definition/use, alias, component and effect facts. Getters can
  read the parent and produce only the required owned child; direct updates
  require an unobserved, nonescaping temporary/old parent and equivalent copy
  effects. Preserve genuine value-copy independence, evaluation order,
  cursors/flags, reference lifetime and native COPY value/ownership semantics. Independent
  getter/update targets and a retained-copy negative precede measured elapsed
  and memory comparisons; emitted COPY counts alone do not prove physical cost.
  This downstream consumer is distinct from compiler
  [LB-COPY-01](../docs/ROADMAP.md#level-b-aggregate-copying-and-checked-borrows-proposal).
  Existing optimization meanings, defaults and ordinary allowances remain.
  Independent source/emitted review, the bounded ordinary Release checkpoint,
  affected/installed consumers and complete actual 64-module two-generation
  self-build with image/public-ledger identity and independent G are qualified.
  The scalar getter has useful runtime benefit; the inspected actual assembler
  module retains every candidate and gains no emitted-code benefit. Actual-source
  analysis remains expensive and memory-heavy, without a general self-build
  speedup or throughput/resource-readiness claim. The plan owns compatible
  dependency/VM rebuild and recovery boundaries;
  the plan also owns the narrow correctness repair preserving full-COPY status
  after native payload installation. No native compiler, language, ISA or wider
  VM implementation change is selected.
- `LLRXAS-SELFOPT-01` (under `PERF-COMPILER-01`; selected component qualification
  complete, coherent Gen1/representative Gen2 execution selected): the existing
  [shared branch/component increment](../research/level-l/toolchain/PLAN.md#current-increment--structural-branches-and-component-coalescing)
  owns structural layout and matching-component coalescing followed by actual
  Level L tool/assembler self-optimisation. The maintained Level B
  [runner](tools/run_llrxas_selfbuild.crexx) freezes the native-built candidate
  RXAS/package closure, explicitly applies rich cleanup before L OFF encoding,
  relinks generated tools and repeats over the identical corpus. Independent
  G/hand controls and output validation precede interpretation of generation
  elapsed, worker CPU/RSS and the separate completed counts profile. The approved
  shared source/TRACE repair removes per-capture whole-source copies and diagnostic
  TRACE proof obligations. Optimized diagnostic metadata may change; source/control
  provenance and actual program effects remain binding. Numeric 0/1/2 meanings
  remain unchanged. Adrian has selected the plan's `BUD-AC01–03` policy repair:
  ordinary tool requests print deduplicated warnings and continue beyond
  estimated work/logical-byte thresholds, while retaining complete validation,
  real arithmetic/representation limits and explicitly strict bounded calls.
  Implementation and selected functional/source qualification are complete;
  the reviewed increment is qualified for local delivery while the actual-module
  build remains open. Counters retain their owning
  accounting conventions, without hidden retries, cap refills or partial-proof
  success. The approved shared typed-table adapter is qualified
  for the selected normal Debug/rxbvm scope: declared case/miss CFG and symbolic
  reconstruction feed OFF encoding, while raw packed addresses retain
  whole-module layout. The coherent SHRUG/state repairs have selected source,
  functional and handwritten qualification; the native retirement fast path
  retains its accepted bounded local verdict. The earlier first-generation
  attempt was cancelled for cost and its reviewed baseline committed. Under
  `CIR-BSTEP04`, shared repairs have received affected qualification and local
  commits. Adrian now selects one coherent current 64-module Gen1 worker,
  independent G controls and a representative Gen2 request over the identical
  frozen original RXAS. Older partial outputs are comparison inputs, not mixed
  into that worker. The current source/inline audit in the authoritative plan
  includes the combined stream/tree and advisory-policy refresh closure; retain
  its verified compatible outputs. Label incremental reuse explicitly rather than
  claiming an all-module same-producer timing run. Obtain a fresh packed-G0
  baseline for the representative Gen2 comparison. Compare complete output and public accounting before
  interpreting process-time gain. The full 66-module two-generation/profile
  checkpoint and CIR-BAC03/04 remain open. Distinguish FAST1/aggregate-copy/rich
  modes and generation preparation from generated-worker performance; matched
  inputs, settings, provider controls and matched resource policies remain binding.
  This is no B frontend/self-hosting, general speedup,
  default-unification, platform or production-replacement claim. The authoritative
  plan retains acceptance and local-delivery status; no raw result archive is
  maintained here.
- `LLRXAS-WARN-01` (under `PERF-COMPILER-01`; selected local increment
  qualified): use existing Level L lexical tokens and source provenance to flag
  potentially expensive copy, slice, loop and literal-materialization shapes.
  Later explanations may reuse already available optimization outcomes; v1
  neither requests proofs nor ingests observer output. Adrian accepts false positives in
  these warnings and requests an LLM-first structured UI, human mode and
  self-explanatory help. The first version must work through cheap structural
  inspection, with no full-solver prerequisite, duplicate proof engine or
  automatic edit authority. Report evidence and unknown size/repetition rather
  than predicted timing; retained copies are not automatically necessary ones.
  The [toolchain plan](../research/level-l/toolchain/PLAN.md) owns exact initial
  rules, reviewed implementation and bounded checks. The command, both output
  modes and help passed selected source/emitted/functional checks; one actual
  module completed under default tool bounds. Warnings remain structural
  hints, with unknown execution costs and transformation safety. The separate
  Gen1/Gen2 continuation remains open; affected checks also pass with the
  qualified packed-token core.
- `LL-STREAM-PACK-01` (under `LLRXAS-SELFOPT-01`; selected local repair qualified):
  the shared stream's three private boxed token vectors are replaced with packed
  24-byte rows while preserving public APIs, owned snapshots, byte spans and
  error/EOF semantics. Guarded/source/native diagnosis found large stream
  clones before rich normalization; individual memory shares and the original
  OS termination cause remain unproved. Packing addresses every snapshot without
  adding a borrowed API or altering VM COPY semantics. The toolchain plan owns
  exact inlined consumer rebuilds, independent stream controls, the failed-input
  resource check and compatible generation reuse. Source/emitted and affected
  functional checks pass. The unchanged failing input completes token snapshot
  acquisition/normalization, then reaches the host-memory guard inside LR
  parsing. That later frontier remains under diagnosis; no whole-request gain,
  safe complete-module execution or completed Gen1/Gen2 is claimed.
- `LL-TREE-PACK-01` (under `LLRXAS-SELFOPT-01`; selected local repair qualified):
  guarded phase diagnosis reaches a chosen diagnostic RSS ceiling during ordinary LR
  node construction, before tree export or optional proofs. Replace the raw
  tree's six boxed vectors with 56-byte numeric/label-span rows and one owned
  label-byte buffer. Preserve exact labels, node/source/VALUE, revision and
  validation duties; no interning, new API, parser route or allowance is selected.
  The existing toolchain plan owns the inline-consumer closure, independent
  owner/AST checks and monitored complete-input attempt. The diagnostic cutoff
  is not a product limit or proof that the request cannot finish. This is an avoidable storage
  amplification repair. The exact consumer closure and selected normal
  stream/parser/AST checks pass; the full failing input passes tree processing
  and returns a separate normal `target.finish.bytes` refusal downstream.
  That logical-admission limit remains open after the unbuilt-module pass;
  no complete-module or whole-request speedup claim follows from this repair.
- `RXAS-COMPONENT-PACK-01` (under `PERF-COMPILER-01`; deferred): consider
  sharing a physical register between overlapping live ranges whose published
  component sets are disjoint. Canonical read/write/kill facts must prove every
  write preserves the other live components, including individual flags,
  conversion/cursor dependencies and shared string/binary storage. Whole-value
  operations, argument windows, references, identities and ownership retain
  their constraints. This belongs to the generic Level L assignment owner,
  outside the current four inliner simplification stages. Future optimization
  levels should select both analysis allowance and enabled transformations;
  a readable emitted-RXAS mode can retain separate logical registers while an
  aggressive mode permits packing. Independent handwritten targets and semantic
  controls precede selection and measurement; recording this candidate does not
  select an implementation, default level or new VM/ISA contract.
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
- `VM-PROFILER-COST-01` (under `PERF-RUNTIME-01`; deferred, unselected;
  recorded 6 November 2026): the [timing/count census](../docs/ai-context/RXVM_INTERPRETER.md#timingcount-profiling)
  performs linear branch/call-row lookup and allocates activation trace and
  call-window scratch storage. This bookkeeping can dominate instrumented
  timings and is included in procedure self time. The selected llrxas diagnostic
  also repeatedly refreshes the catalogue at initializer boundaries; native
  sampling attributes substantial instrumented startup to that refresh. This
  perturbs the diagnostic and does not attribute ordinary assembler cost.
  Consider indexed exact-row
  lookup and bounded trace-storage reuse, preserving site/target identities,
  counts, schema, overflow/degraded status, signal unwind and restoration.
  Require unchanged accounting and a bounded ordinary-versus-instrumented
  comparison before claiming better attribution. No profiler, VM, API or mode
  change is selected; current counts remain diagnostic, not CPU percentages.
- `VM-FINALIZER-SCAN-01` (bounded local qualification complete; first Release verdict accepted):
  native finalizers are expected to be uncommon, while ordinary frame retirement
  currently scans owned locals, `a0` and owned attribute backing. Bounded
  profiling-off native sampling of the frozen
  [Level L cleanup candidate](../research/level-l/toolchain/PLAN.md) found that
  scan dominant in the selected call-heavy interval. Recursive scan samples do
  not establish actual finalizer callbacks. Nested object copies and grown
  helper scratch arrays leave retained backing that later returns revisit;
  exact per-helper CPU weights remain unresolved. This is workload-specific
  cost evidence, not a portfolio gain. Adrian selected one never-reset TLS
  latch recording admission of any native operations descriptor, with one data
  owner and marks confined to rare native ingress/hook branches. A false latch
  permits only the owned-local and `a0` payload loops to be skipped; first
  admission permanently restores the original scan for that thread. Ordinary
  dispatch, scalar operations, owner-local MOVE and attribute loops gain no
  tracking. Signal, reference, invocation and all other frame cleanup still run.
  There is no ABI/ISA, value/frame layout, ownership or finalizer timing change.
  Exact allocation-owner lookup is unsuitable for interior frame/attribute
  values; per-frame flags, live counts and generations add proof/accounting
  machinery not selected for this first candidate. Unknown ingress must retain
  a conservative fallback. The [durable decision](DECISIONS.md#vm-finalizer-scan-01--selected-tls-admission-gate)
  owns the alternatives and capability limits. The shared implementation and
  focused admission, normal/nonlocal/recycle, transfer and once-only cleanup
  controls are qualified. Adrian accepted the first matched ordinary
  profiling-off Release improvement for the selected call-heavy workload and
  authorized retention. Directly affected native and public embedding controls
  complete bounded local source/functional qualification. This does not
  establish general throughput or platform, sanitizer or release qualification.
  The separate Level L practical full-job cost checkpoint failed and was
  cancelled; its unchanged caps and two-generation/profile acceptance remain
  open under the explicitly selected Gen1/representative Gen2 continuation in
  the authoritative toolchain plan.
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
- `PERF-ISA-01`: file-I/O call migration remains a design study. The user selected the
  [typed attribute-access direction](NR-09-MAPPING-REGISTER.md#perf-isa-01--typed-attribute-access-direction)
  after the actual-tool performance repair, with exact contract review before
  product edits. The shared typed family, compiler emission and selected
  integration/QA are qualified for local delivery after the accepted revised
  focused Release gate. Full-family L1/L2 optimization remains outside that
  bounded qualification. The existing
  [RECV action](../research/level-l/toolchain/PLAN.md#current-action--receiver-and-argument-semantics)
  owns the ordered work. This bounded verdict establishes no general throughput
  or memory readiness, and general argument-copy elision remains deferred.
- `PERF-JIT-01`: MIR/JIT/LLVM-style backend research. This remains exploratory
  and outside the interpreter and bytecode release contract.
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
