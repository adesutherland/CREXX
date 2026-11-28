# Level L comparative performance research and delivery

## Active strategy

Adrian reopened Rexx-in-Rexx feasibility research on 27 November 2026. The
current increment implements matched kernel experiments to distinguish excess
algorithmic work, representation/copy cost and execution cost per operation.
Rexx remains an active implementation candidate. Optional native kernels and
LLVM/MLIR are independently assessable capabilities, not a required replacement
of the Level L frontend or a commitment to maintain complete backend parity.

The review is complete. Adrian approved implementation of RPERF-STEP01 and
RPERF-STEP02, in separate research folders on this branch. Their first bounded
SSA and ownership comparisons are implemented and locally checked; production
construction attribution and provider/consumer integration remain open.
Adrian has additionally approved the packed-storage and synchronous batched-query
comparison on the same fixtures, with a larger size ladder and separate startup
measurement. The bounded extension is implemented and locally checked; it
improves both kernels but does not meet the approximately 10x target. RXPA
integration under STEP03 now has a locally checked one-shot ownership provider
and direct-C packet control. The existing-ISA attribute-borrow comparison is also
checked; it reduces binding traffic without a material elapsed-time gain in the
selected fixtures. Retained sessions and real-consumer integration remain open;
STEP04 remains proposed. No broad build campaign or product rewrite is selected.
Retain the existing native PoC and qualified shared repairs as controls. Self-contained static LLVM/MLIR RXPA delivery remains an
approved outcome, with its acceptance open; the recommendation is to establish
a useful kernel boundary before undertaking its packaging.

Use one semantic catalogue and shared RXIR contracts. Keep upstream C++ APIs
private behind a versioned CREXX C/RXPA interface, opaque owners and bulk
operations. Advertise admitted capabilities and report an explicitly requested
unavailable capability. Automatic selection must not silently substitute an
impractical backend. Preserve mandatory validation, checked arithmetic, runtime
ownership, source provenance, condition continuations and atomic publication.
The VM owns signal delivery and unwind; ordinary optimisation does not require
an exhaustive solver for every possible signal origin or destination.

This is the authoritative implementation and delivery plan. The
[native component guide](../rxir/README.md) owns build and control instructions.
The [compiler plan](../compilers/PLAN.md) retains the separate C research scope,
known language limits and wider delivery criteria.

## Selected increment — native RXIR end-to-end PoC

**The first bounded end-to-end path is implemented and locally qualified.**

Existing research C/G frontend → checked LLIR v2 → native RXIR/MLIR → checked
LLIR export → existing RXAS selector → assembly/link → RXVM execution.

The current native component is the C++ `rxir-opt` executable. Its development
build links the Homebrew LLVM/MLIR shared libraries. It is the working prototype;
the self-contained RXPA provider remains an open delivery step after the
comparative research selects its useful boundary.

| Surface | Verified implementation and boundary |
|---|---|
| Import/export | Registered MLIR RXIR dialect; checked LLIR v2 envelope, schema, source/origin data, operation/result identities and CFG preservation. Representation stays native across native passes. |
| Optimisation | MLIR canonicalisation with exact signed-i64 add/subtract/multiply folding and local integer slot forwarding. APInt overflow checks retain a failing operation. Unknown/effect/control anchors end local forwarding. |
| Positive control | `fold-g.crexx`: `6 * 7` becomes constant `42`; the selected RXAS multiplication disappears and execution prints `42`. |
| Arithmetic failure | `overflow-g.crexx`: safe multiplication folds, MAX_INT64 + 1 remains an IADD, and the independent root installs HALT and observes overflow status 4. |
| Conditions | `condition-c.crexx`: byte-identical C IR transport preserves NOVALUE delivery, the saved value, one-shot OFF policy and undefined-name fallback through execution. This is condition preservation, not native C-condition optimisation. |
| Failure/ownership | Maintained controls check no-opt byte identity, malformed/truncated images, unsupported source admission, preservation of existing output on refusal and temporary-publication cleanup. Independent handwritten G and shared signal witnesses remain. |

Add/subtract/multiply are implemented; the maintained positive scalar witness
specifically qualifies multiplication. Do not infer separate subtraction coverage
or general optimisation coverage from it. Other operations remain anchored and
preserved. The current path does not lower a complete Rexx program to LLVM IR,
optimise across C handler edges or implement native AOT/JIT execution.

Use the existing `rxir_poc_e2e` / `check-rxir-poc` control and an explicitly
prepared compiler closure; do not commission a full dependency rebuild merely
to replay the PoC. Separate preparation, frontend/schema work, native
import/optimise/export, RXAS selection, assembly, linking and execution.
The hand-written native C condition counterpart is a separate reference for
this fixture's behaviour, not a complete Rexx runtime or an RXAS emitter.

## Comparative research

The review found both excessive work and costly execution mechanisms. Whole-section
VALUE snapshots, repeated root lookup, overbroad proof demand and repeated fact
construction must be distinguished from dispatch, checked access, allocation and
representation cost. A stopped implementation attempt does not establish a
language-wide feasibility limit. Historical measurements belong in conversation;
no fixed interpreter multiplier or complete native speedup has been established.

### Common experiment contract

- Reuse one checked semantic catalogue, canonical fixtures and independent
  handwritten expectations. A native reference is evidence, not the oracle.
- Freeze the same input graph, declared effects, candidate demands and required
  answers. Same-algorithm ports preserve scheduling and lookup choices initially.
  Identify any representation, validation or precision differences explicitly.
- Measure preparation/import, first query, repeated query, transform/export,
  publication and cleanup separately and inclusively. Use ordinary profiling-off
  Release and one concrete VM; reuse valid preparation and run timed arms serially.
- Count actual root probes, graph/edge visits, facet changes, queries, cache hits,
  allocated/copied bytes and invalidations where relevant. Existing logical fees
  are not interchangeable CPU units. Use the passive observer, RXVM counts,
  sampling, source/RXAS inspection and warning tool for attribution; measure their
  overhead separately and keep incomplete scans distinct from clean scans.
- Vary one input dimension at a time: roots, edges, history depth, joins, queries
  or payload bytes. Use a small size ladder and both favorable and adverse order.
  State the algorithmic bound and inspect growth; timings alone do not prove it.
- Compare cold and reused owners. Timer resolution must be adequate; a batched
  kernel must retain observable results and independently reset intended cold
  state. Time spent constructing compiler tools is preparation, not kernel work.
- Require correct values/control/ownership/errors and required positive rewrites.
  Same-algorithm cells compare exact normalized facts; different algorithms may
  differ in precision, which must be disclosed with retained/missed opportunities.
  No valid-output-only shortcut may disguise doing less required work.

### Bounded sequence

| Step | Question, scope and completion |
|---|---|
| **RPERF-STEP01 — execution calibration** | **Done for the bounded kernel control.** Extend the existing matched native/Rexx SSA kernel with a small transfer-chain and join/backedge size ladder. Retain identical queries and independent value/identity/no-repeat-growth checks. Compare dynamic visits as well as retained rows; account for validation and recursive versus explicit-stack differences. Establish kernel-specific execution/representation costs, not a universal VM multiplier. |
| **RPERF-STEP02 — algorithm crossover** | **Projected kernel comparison and small raw-target bridge checked; wider production construction attribution open.** Isolate ownership root census, reference/action/edge construction, closure and output/snapshot. First run the current algorithm in Rexx and a close C control. Then compare full sweeps against a dependency worklist in both languages over identical prepared facts. Preserve the five finite 0/1/2 facets and existing transfer equations, including exposed-root and cross-facet dependencies. Root-index replacement is a separate measured change. If closure is negligible, prioritize construction instead of integrating a fast but irrelevant closure. |
| **RPERF-STEP03 — optional bulk provider** | **One-shot ownership cell locally checked; retained-session portion open.** Select one material kernel from STEP01/02. Compare Rexx, direct native and native-through-RXPA on the same request, including import/export/lifetime costs. Use binary interchange plus a retained opaque session; keep algorithms behind batch operations rather than per-node native calls. Check provider absence, explicit capability selection, stale owners, refusal, cleanup and last-good-output preservation. A useful provider need not depend on LLVM. |
| **RPERF-STEP04 — useful native/LLVM widening and decision** | After selecting the kernel boundary, exercise one COPY/forwarding duty through the existing checked target owner. Use removable-copy, alias-write, handler-read/resuming-write and unrelated-unknown controls. Add real MLIR interfaces/representation only for this selected scope; opaque C transport is not an equivalent optimisation arm. Measure a tiny executable witness, then one frozen medium function/procedure drawn from llirssa if it exercises the same duty. Report inclusive cost, peak memory, emitted quality and generated-program benefit before choosing the stream to invest in, retain or retire. |

STEP04 uses a fixture-level projection and selected semantic slice, not the general
RXAS-to-RXIR adapter. It does not close RXIR-AC04 or change the retained order of
main-compiler integration before general RXAS import.

The maintained controls and exact duties are in
[experiments/common](experiments/common/README.md). SSA calls the existing
owning solvers; the ownership experiment preserves the five-facet equations
on a frozen numeric projection and excludes source/profile/action decoding.
Independent per-cell/value oracles, query/cache expectations, snapshot
independence and refusal checks are implemented. Counted and ordinary timing
arms are distinct. The native and Rexx SSA solvers have different untouched-
location shortcuts; the additional matched-chain case aligns their demanded
requests without changing either solver.

The comparisons establish two separate opportunities: reducing unchanged
fixed-point transfers and root-key searches, and reducing the execution/
representation cost of equivalent requests. A worklist is not automatically
better when a few sweeps converge. Construction, exposed-root scans, dependency
setup, validation and snapshots retain separate ownership. Before integrating
a kernel, attribute those costs on the selected real consumer; do not infer a
compiler-wide improvement from the synthetic closure.

STEP01 and the source/fixture preparation for STEP02 may proceed independently;
run their timing cells serially. Complete the first decisive comparison before
expanding the matrix. Native production changes, public ISA/ABI changes and
platform expansion retain their existing decision gates. Opcode simplification
may be proposed when an actual duty is disproportionate; tests must not silently
change semantics. Threading is a later measured choice after serial attribution.

Established worklists are algorithm references, not automatic CREXX semantic
models. Start with the finite ownership lattice, whose equations are already
explicit, rather than porting LLVM's entire optimiser. Reuse LLVM/MLIR sources
at a pinned revision and account for their licenses when copying code. A frozen
graph with finite-height monotone facets permits a bound in terms of state
changes and dependency edges; include graph construction and dynamic dependency
cost before making an overall linearity claim.

### Approved packed-storage and query-batch increment

This extends STEP01/02 and serves RPERF-AC01/02/03. Keep the same fixtures,
independent answers and the original array/scalar controls. Complete one decisive
matched comparison before expanding the size ladder. Reuse prepared Release
compiler/assembler/VM and unchanged library images; rebuild only the changed
analysis module, imports and experiment drivers. No broad build or QA campaign is
selected. The first ordinary comparison and affected failures remain required.

- **Packed ownership (locally checked):** derive the explicit packed image from the
  single maintained ownership algorithm with a fail-closed build-time transform.
  Replace numeric attribute-array storage with existing packed integer accesses,
  preserving scheduling, lookup choices, counters, seeds and exact cell oracle.
  Allocate each bounded buffer before writes using the host integer width; retain
  initialization work and owned snapshots. No per-access representation switch,
  new ISA, VALUE buffer helper, second solver or production representation change.
- **Batched SSA (locally checked):** add synchronous `persistent.querybatch` to the
  existing owner. The VALUE-captured binary input contains four host-native
  integer fields per row: kind, state, key and domain. Kind 1 resolves storage
  for a location with domain zero; kind 2 resolves a component of a storage ID.
  A negative component key references an earlier storage-result row only. This
  preserves the existing fixture's storage/storage/component/component order.
  Validate packet extent before packed reads, exact owner/frozen/status at entry
  and publication, and every row's scalar ranges/function/domain. Use the same
  resolvers and allowances. Reserve dispatch work and owned result bytes before
  allocation; return no partial reply on stale, invalid or resource refusal.
  Private cache work from a completed prefix may remain. Empty valid input is
  distinguished from refusal by owner status. No retained lease, validation
  bypass flag, escaped borrow, solver fork or cross-edit reuse is admitted.
  Keep scalar implementation paths unchanged. The native experimental batch
  carries corresponding row/frontier/output duties; differences remain explicit.
- **Independent checks:** retain BASE r0/constant 3, cache identity/no-repeat
  growth and the five-facet expected vectors. Add batch packet/reference/owner/
  range/resource refusals and preserve an independent held owner's facts. Check
  packed boundary failures and snapshot independence. Batch dispatch/output
  accounting is separate from solver-event equality; work fees are not CPU units.
- **Scaling/startup:** retain ownership reverse256 and feedback64, then increase
  selected worklist cases to 1024/4096 roots; keep a bounded sweep comparison to
  expose quadratic growth without an exhaustive grid. Extend matched SSA history
  from 16 to 64/256 while keeping query counts and answer quality explicit.
  Measure process/loader/teardown overhead separately from in-process fresh-owner
  batches; do not silently subtract it. Use timers-off batched wall timing where
  supported and amortise remaining clock boundaries. Source construction, packet
  capture, outputs and cleanup remain visible in inclusive costs.

The selected size ladders, startup/process residual, RXVM counts, ordinary
native-code inspection and scoped sampling are checked. Packed storage preserves
the event counts and reduces representation cost; batching preserves solver
requests/cache facts while amortising exact-owner validation. Neither is sufficient
for the approximately 10x target. Remaining scalar helper, field-access, accounting
and cache machinery is a concrete follow-on; instruction counts are not CPU
shares. Process residual includes one-time carrier work, loading, reporting and
teardown and does not explain the in-process kernel gap. Full consumer
construction remains open. The subsequent one-shot RXPA control includes boundary
costs; retained reuse and a real consumer are not yet qualified. Roughly 10x native
remains the target, not a claim about full compilation.

### Approved attribute-link and RXPA comparison

This increment extends STEP02 and selects the bounded ownership portion of STEP03,
serving RPERF-AC01/02/03/04. Preserve the array, packed and direct-C controls from
`eec282bc1`, the same five-facet equations, complete cell oracle and event counts.
The purpose is to measure avoidable Rexx execution work and an optional native
boundary independently; neither stream displaces the other by assumption.

1. **Stable attribute access — bounded comparison done.** The edit reuses an
   existing checked attribute binding within a proven stable method/loop window. The observable
   duty is the same packed reads/writes and VALUE/owner lifetime, not repeated
   creation of a temporary binding. The weakest fact is stable receiver and
   attribute storage identity over that window. First check an existing-ISA local
   LINK witness with explicit UNLINK on normal, early-return and bounds-handler
   exits; authored inline assembler does not automatically receive all compiler
   lexical cleanup. An independently written target expects one acquisition and
   cleanup around repeated packed accesses, no whole-buffer copy or MKREF.
   End the window before actual owner/attribute-binding replacement and reacquire
   afterward. Exclude callbacks, escaping aliases and unproved lifetime changes.
   Do not rewrite equations or helper call structure merely to improve a score.
2. **Generalisation — current lexical variant not selected for production.**
   Compare ordinary packed access, stable link reuse and the existing C control. Attribute source/RXAS,
   dynamic traffic and inclusive cost before selecting a shared compiler/codegen
   rule. Reuse compiler-owned binding cleanup and existing semantic facts for a
   general repair; do not ship a benchmark-only large assembler rewrite as a
   library design. Direct/fused checked access is a distinct ISA candidate if the
   existing instruction surface cannot express efficient access safely. No new
   public opcode is selected by this experiment. Native production changes retain
   their first focused Release verdict boundary.
3. **Bulk RXPA — first one-shot cell locally checked.** Reuse the native
   ownership algorithm behind an optional research-only provider in `experiments/native`, with its Level B
   consumer in `experiments/rexx`. Carry actual bounded root/task/seed facts and
   complete owned outputs; passing only a fixture name is not a generic analysis
   boundary. Compare direct native and RXPA with corresponding validation,
   import/export and lifetime duties, and include caller packet construction and
   result inspection separately and inclusively. Use existing RXPA handles and
   object/binary ownership services, without exposing C pointers or inventing a
   second solver. The [owning packet/lifetime contract](experiments/common/ownership-rxpa-contract.md)
   defines the admitted projection and publication boundary. Preserve provider-free
   operation, explicit absence/refusal, exact owner identity where retained, cleanup and last-good
   output. LLVM packaging and a real compiler consumer remain later criteria.

The borrow witness passes normal, early-return, handled-bounds and actual binding
replacement cases. Its seven fixture windows preserve exact facts and event
counts; the compiler adds one outer closure call while inner helper calls remain
unchanged. Local binding reuse removes only part of the total instruction work,
and short dependency traversals incur repeated acquisition. This result does not
justify a broad compiler rewrite or a fused opcode. Demand, lifetime safety and
amortised access counts remain required for any future shared rule.

The one-shot provider consumes actual root keys, seeds and ordered edges, uses
the same native core as the direct controls, and exports every final fact. Exact
cell/counter parity, malformed input, seed/edge influence, independent outputs,
retry, caller aliasing and explicit provider absence are checked. Capabilities
cover both schedules and root-index choices. IDs are echoed provenance only;
this is not live-owner or stale-handle validation. A fresh caller candidate
preserves last-good output under the documented publication boundary. Retained
sessions, explicit close/stale-handle checks and cross-edit preservation remain
open under STEP03. The direct packet control separates matched capture/publication
duties from a raw reference; the previous standalone CLI remains a separate anchor
because sharing the core changes translation-unit and error-handling costs.
The complete caller includes an expensive independent expected-cell/digest oracle;
phase attribution must distinguish that research check from required protocol
validation and native analysis. Keep the full oracle in the comparison and do not
substitute a native-call-only interval for inclusive performance. The selected
large reverse control scales similarly to its small counterpart; no full compiler
feasibility or retained-session claim follows.

Reuse prepared profiling-off Release tools and one concrete VM. Build only the
changed fixtures/provider and necessary imports, with independent source review
before the first ordinary comparison. Run timing arms serially; begin with the
existing reverse256 and feedback64 controls, then use the retained larger ladder
only to resolve a scaling question. Separate kernel work, packet work and process
startup. Keep raw diagnostics temporary and report measurements in conversation.
No broad suite, platform matrix, new checkout or additional plan is selected.

### Real ownership construction bridge

Continue STEP02 before adding a retained STEP03 object. Production cleanup already
constructs one ownership fact per selected procedure, reuses it for sparse SSA,
and uses constant-time owned-root ordinals. A benchmark that repeatedly rebuilds
that fact would not represent this consumer. The next question is whether actual
record/reference/action construction, closure, or checked queries dominate.

- Use a research driver over the existing `lltarget.draft`, canonical transfer
  profile and `ownedtreeeffects` owners. Start with the maintained coalescing
  diamond and scalar/MKREF leaf shapes; one small LINK/COPY witness qualifies
  nonempty edge capture. Keep independent identity/descriptor/retirement duties
  and explicit current precision limits. MKREF's unresolved COPY-write facet is
  not a claim that it creates a native payload.
- Generate a private diagnostic transfer image from the owning source with
  fail-closed anchors. Preserve the closure equations and all ordinary validation,
  status, reason, residual IDs, work and byte accounting. Receiver-local passive
  counters record actual root probes, record/reference/action visits, edge rows,
  sweeps, transfers and strict facet changes. Capture seeds before closure and
  final facets afterward; keep serialization outside the closure clock. Diagnostic
  failure must not silently become a clean scan or alter ordinary analysis.
- Feed the captured numeric projection to the existing native packet provider.
  Keep original selector labels/ordinals; map owned a0 and locals to distinct
  owned surrogate keys, preserve exposed-root classification and edge direction.
  This validates the selected closure projection, not native target decoding.
  Compare complete facets against independent expectations and the ordinary owner.
- Separate draft construction/finalization, canonical profile preparation, first
  lazy fact construction, pre-closure inventory, closure, post-closure reduction,
  repeated public queries and packet costs. Use ordinary Release `rxbvm` and
  reused producers/imports. CPU ticks use their reported frequency and remain
  diagnostic; ordinary wall timing includes its stated lifecycle. Compare the
  diagnostic overhead against an uninstrumented current-source control.

Prepare only the missing RXAS support members, `lltarget`, `lltargettransfer`
and the small driver; retain the completed reuse fixture as the prerequisite
correctness check. No production backend switch, public API/ISA change, full
worker build, general invalidation machinery or LLVM packaging is selected.
After this attribution, select retained acceleration only for measured work.
The active cleanup's complete coalescing output remains a subsequent integration
check; it is not claimed by constructing its input graph here.

The four-shape bridge is locally checked on the ordinary Release bytecode VM.
Ordinary and diagnostic owners agree on complete public facts, residual IDs and
accounting; the native sweep agrees on every projected facet and transfer count.
The selected controls are dominated by draft/profile construction and residual/
inventory traversal. A current-code VM count profile confirms substantial checked
accessor traffic and repeated text-tag scanning. Cached preparation invocations
are not full rebuilds, and instruction/call counts are not CPU shares. Their closure is too small for closure-only acceleration to
materially improve the inclusive owner. This does not decide larger-procedure
scaling or end-to-end compiler feasibility.

Continue STEP02 at the construction boundary before adding a retained solver
session. Existing IR tables are already packed, canonical domains indexed, body
inventories flat and module preparation revision-cached. The next bounded
candidate is frozen-record/operand batch decoding and canonical row construction,
comparing the same required rows/validation in Rexx and native code. Preserve
IDs, ordering, failure phases, exact-owner checks, resource refusal and owned
publication. Distinguish the selected raw draft route from managed producers;
its authoring/slot lookup is not representative of every frontend. Full native
construction parity and real cleanup integration remain open.

**RPERF-MKREF-FAILURE01 — open precision review.** The shared opcode failure
catalogue gives MKREF an unknown signal contract. Canonical transfer construction
expands that into may-write actions for every explicit operand and component;
the ownership projection consequently assigns payload/COPY-write facets to the
referenced input as well as the destination. This is current failure-path
conservatism, not an ordinary semantic payload-creation duty. Retain it in the
same-algorithm comparison, separately from the handwritten identity duty. The
owner is the shared failure catalogue/transfer projection. Before narrowing it,
check the published failure phases and VM effects, then preserve relevant failure
and handler controls. The observation alone does not establish a runtime defect
or authorize silently weakening the mask.

### Feasibility target and acceleration choices

Adrian's current research target is approximately one order of magnitude slower
than a comparable native implementation; two orders of magnitude is infeasible.
Treat roughly 10x as the acceptable ceiling, not an expected interpreter penalty.
An intermediate result is not automatically accepted. Compare equivalent required
answers, precision and validation, including import/export, ownership and cleanup;
separate experimental oracle work and timing overhead. Kernel results alone do
not meet the consumer-level criterion.

The implemented representation control retains the Rexx algorithm while replacing
ordinary numeric attribute arrays with packed binary storage. Existing
`PGETI`/`PSETI` and `BRESIZE` already provide checked host-native integer storage;
`BGETI64`/`BSETI64` provide a canonical little-endian alternative. Keep storage on
one owner and avoid VALUE copies in inner loops. This is an experimental extension
of STEP02; no new ISA is selected. Preserve the same work counters, complete fact
oracle, snapshot independence and bounds failures when comparing representations.

Assess three mechanisms independently: fewer semantic/administrative operations
in Rexx, efficient general VM primitives, and optional bulk RXPA services. New
instructions may be proposed for recurring measured sequences remaining after
using the existing ISA; ordinary indexed access is not itself a missing opcode.
Whole-graph algorithms and retained analysis sessions suit bulk calls. A useful
initial RXPA object would prepare checked facts/indexes, analyse or query a batch,
export facts/proposed edits and release retained state. A bounded one-shot
ownership adapter and its inclusive cost are now checked; the retained analysis object, stale-owner authority and real compiler integration
remain open.

Repeated public cached-query calls still perform owner/index/module/arena checks
and scalar helper work. Reuse the synchronous Rexx batch control in STEP03
alongside C and RXPA, so amortising validation is distinguished from native execution. One
validated immutable-owner batch must preserve mandatory duties; it does not make
cross-edit facts valid. The ABI/ISA and production integration decision gates
remain unchanged. Packed access still emits receiver link/access/unlink sequences;
inlined ownership helpers retain argument copies, receiver checks and index
arithmetic. The checked lexical borrow variant reduces traffic but has no
material elapsed gain; compiler propagation/check simplification remains a
separate candidate. A fused checked attribute/packed operation needs its own
evidence. Whole-request closure now has a checked RXPA control. Retained fact
queries remain an open capability, but the selected real-owner observations
prioritize construction before that extension. Neither route has yet met
the consumer-level feasibility criterion.

### Modular boundary and retention

Reuse existing checked IR/target owners. The experimental boundary carries a
frozen numeric projection of only the selected CFG/effect/ownership facts,
owner/revision/schema identity and a batch of candidate requests. Return facts
or edits with explicit proved/unknown/refused status and provenance. Mandatory
validation, condition continuations, failure phases and VALUE independence stay
with their existing semantic owners. This is not a new general IR or catalogue.

Binary values support deterministic interchange; they do not guarantee zero-copy
access. Opaque native handles retain arenas and analyses across requests with
checked lifetime and no escaped borrowed VM pointers. First test exact-owner reuse;
then one explicitly declared preserved analysis after an edit, compared with full
recomputation. Payload immutability does not imply unchanged uses, reachability,
aliasing or handler observations. General cross-edit invalidation is unimplemented.

The initial provider vocabulary is import/prepare, analyse batch, transform batch,
export and release, plus capability/version discovery. These are proposed private
research operations, not a frozen public API or new opcodes. Preserve the same
last-good output on optional effort exhaustion. Effort controls cap optional work;
report achieved opportunities and generated-program benefit, not an asserted
percentage of all possible optimisation. This is distinct from required validation.

### Research acceptance

| Criterion | Observable condition / state |
|---|---|
| **RPERF-AC01 — matched duties** | Maintained common inputs, independent outputs/facts and explicit capability/precision differences. **Array/packed/borrowed, scalar/batch and one-shot ownership provider controls checked; real-consumer duties open.** |
| **RPERF-AC02 — causal costs** | Account for major elapsed costs with operation/volume evidence; distinguish execution, representation, algorithm and boundary effects. **Kernel and small raw-target phase/counter attribution checked; native construction parity, wider production and retained-session attribution open.** |
| **RPERF-AC03 — scaling and algorithm choice** | Same-algorithm Rexx/native and same-language old/new comparisons, with size/order sensitivity and checked bounds. **Bounded SSA/ownership ladders including packed/batch controls checked; production crossover and retained opportunity coverage open.** |
| **RPERF-AC04 — modular viability** | Useful optional bulk boundary, measured call/import/retention costs, provider-free baseline and lifecycle/refusal controls. **One-shot boundary and refusal checks done; retained lifetime and real-consumer viability open.** |
| **RPERF-AC05 — practical benefit** | Tiny executable and one medium admitted consumer; inclusive compilation cost and generated-code quality/runtime justify the selected capability. **Open.** |
| **RPERF-AC06 — stream decision** | Explicit invest/retain/retire disposition from evidence, one current plan, no abandoned default targets or duplicate semantic owners. **Open.** |

### Research stream organization

Use the existing branch and checkout. Folders are created with their
first implemented experiment; do not create empty scaffolding or move shared
libraries merely to make streams symmetrical.

| Location | Owner and disposition |
|---|---|
| `toolchain/experiments/common/` | Common experiment inputs, request schemas and independent expectations; reference existing canonical fixtures whenever possible. |
| `toolchain/experiments/rexx/` | Rexx experiment drivers and alternate algorithms; existing production owners remain in `lib/rxfnsl/` and `langtools/`. |
| `toolchain/experiments/native/` | Matched C controls, shared ownership core and the private optional non-LLVM RXPA packet provider. |
| `rxir/` | Existing LLVM/MLIR prototype and subsequent LLVM provider; retain native/driver/tests subdivision. |
| `compilers/` | Existing source frontends and independently owned language scope. |

Use separate opt-in preparation targets/import closures, one common comparison
runner and per-stream capability descriptions. Keep this as the only strategy
plan. Do not copy the compiler/library trees, apply parked stashes, rewrite Git
history or merge branches as part of an experiment. Review local divergence and
parked patches before any later integration. Retire an unsuccessful stream by
removing its experimental registrations/code after preserving useful shared
contracts and fixtures; keep only its concise decision, not a run archive.

Algorithm references: [MLIR dataflow](https://mlir.llvm.org/docs/Tutorials/DataFlowAnalysis/),
[analysis preservation](https://mlir.llvm.org/docs/PassManagement/#analysis-management),
[MemorySSA](https://llvm.org/docs/MemorySSA.html) and
[bounded canonicalisation](https://mlir.llvm.org/docs/Canonicalization/).

## Provider delivery and widening

**RXIR-STEP06** retains the approved self-contained delivery outcome. The proposed
comparative sequence above selects a useful boundary before packaging the native
owner behind RXPA with a pinned, minimal static LLVM/MLIR closure. Capability discovery, opaque-owner lifetime, independent owned outputs,
refusal and cleanup are binding. Qualify execution without external LLVM/MLIR
libraries and inspect the package for development-machine dependency paths.
Keep provider imports out of baseline images and load the adapter when selected.

License/NOTICE inventory belongs to the provider's exact included dependency
closure. Ship LLVM/MLIR Apache-2.0 WITH LLVM-exception and applicable third-party
notices with the provider or any embedding executable. The independent core
retains its MIT license. The current shared-library development build is not
self-contained delivery proof.

After this delivery step, widen the same owner in the agreed order:

1. Continue the research-compiler path in bounded, independently checked slices,
   including actual useful work around conditions.
2. Add the optional main-compiler RXIR adapter with its existing optional
   optimisations disabled, retaining mandatory lowering and validation.
3. Add RXAS import into RXIR, preserving its storage, alias, call and runtime
   contracts; measure inclusive optimisation on representative workloads.

Use the existing branch and opt-in targets. Existing default products remain
controls. Native machine-code/JIT backends, mixed-execution ABI and new
language/ISA/platform decisions require their separate owning decisions.

## Acceptance

These IDs retain their meaning; local qualification is not broad delivery proof.

| Criterion | Observable acceptance and current state |
|---|---|
| **RXIR-AC01 — complete first path** | Source-to-native-transform-to-RXAS execution with independent expected results and explicit boundary refusal. **Done for the first local scalar path.** |
| **RXIR-AC02 — effects and conditions** | Preserve handler-visible state, continuations and retained failure while performing useful safe work. **Bounded overflow and C transport controls pass; C-condition and cross-handler optimisation remain open.** |
| **RXIR-AC03 — cost and code evidence** | Inspect output against handwritten targets; separate all preparation/pipeline stages and instrumentation overhead. **First local PoC qualified; representative throughput and wider native optimisation remain open.** |
| **RXIR-AC04 — successive adapters** | Main-compiler adapter precedes RXAS import; reuse the same native owner and semantic contracts. **Open.** |
| **RXIR-AC05 — housekeeping** | Keep one current plan, owning contracts and independent controls; remove superseded proposals and diagnostic archives. **Current consolidation complete; update with later widening.** |
| **RXIR-AC06 — self-contained provider** | Optional statically bundled RXPA provider, versioned capabilities, owned bulk services, cleanup/refusal, baseline operation without LLVM, execution without external toolchain installation and included-license proof. **Open; after comparative boundary selection.** |
| **RXIR-AC07 — diagnostic bridge** | Explain the selected C bridge's major source/metadata/selection costs with complete scoped evidence and honest native-work comparisons. **Completed for the bounded control; no general compiler-performance claim.** |
| **RXIR-AC08 — VALUE-slice contract** | Preserve owned slices, validation and capture duties after removal of whole-section snapshots. **Existing bounded repair qualified; enduring contract remains in the owning guides.** |

## Steps

| Step | Dependencies and state |
|---|---|
| **RXIR-STEP01 — native boundary** | Research source path and useful native rewrite; AC01/03. **Done for the first local path.** |
| **RXIR-STEP02 — early effects** | Independent overflow and condition controls; AC02/03 after STEP01. **Done for bounded controls; widening open.** |
| **RXIR-STEP07 — diagnostic bridge** | Bounded C bridge explanation; AC07. **Done.** |
| **RXIR-STEP08 — VALUE-slice repair** | Independent capture/validation controls; AC08 after STEP07. **Done.** |
| **RXIR-STEP06 — native provider** | Versioned RXPA integration and static dependency/package qualification; AC06 after STEP01/02. **Open; after comparative boundary selection.** |
| **RXIR-STEP03 — main compiler** | Bounded adapter with optional compiler optimisation off; AC04 after provider delivery. **Open.** |
| **RXIR-STEP04 — RXAS input** | Existing workloads enter the same native owner; AC04 after STEP03. **Open.** |
| **RXIR-STEP05 — consolidation** | Current authority, contracts and controls; AC05. **Current cleanup done; maintain during widening.** |

## Retained contracts

Code and independent fixtures remain; their component contracts are not replaced
by this plan. Genuine validation, arithmetic/format failure, explicit strict API
limits, owner/revision checks and atomic publication remain binding. Ordinary
tool policy thresholds retain their documented warning behavior.

- [IR design](../../../langtools/doc/ir-design.md): schema, checked owners,
  construction, transformations, native RXIR boundary and saved forms.
- [RXAS design](../../../langtools/doc/rxas-design.md): VALUE/LIVE, invocation,
  typed effects, component identity, metadata and descriptive diagnostic mappings.
- [Inlining contracts](../../../compiler/docs/inlining_design.md): independent
  source/hand-target duties, prepared expansion and explicit capability limits.
- [Five exit duties](doc/inlining.md#five-exit-duties) and
  [retained target acceptance](doc/inlining.md#complete-profile-tgt-acceptance--retained-ids):
  shared expansion obligations and open nonperformance capability checks.
- [VM contracts](../../../docs/ai-context/RXVM_INTERPRETER.md),
  [assembler](../../../docs/ai-context/RXAS_ASSEMBLER.md) and
  [linker](../../../docs/ai-context/RXLINK_LINKER.md): execution, format,
  ownership, publication and delivery boundaries.
- [Language research plan](../PLAN.md) and [C compiler plan](../compilers/PLAN.md):
  their existing language, consumer, platform and delivery acceptance.

No local native result closes wider compiler, platform, release or actual
sanitizer obligations. Report measurements in conversation; keep maintained
controls/build inputs and delete temporary reports, traces and overlays.

## Stopped approach

The interpreted-assembler performance programme was stopped because it was
found to be infeasible in its then-current form. The bounded comparative research
above is a new investigation of algorithms and execution costs; it does not restart
that programme or treat its outcome as proof that Rexx-in-Rexx is impossible.
