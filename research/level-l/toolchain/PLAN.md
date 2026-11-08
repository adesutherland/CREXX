# Level L target-toolchain baseline and ordinary optimization

## Current vision and scope

Establish a clean **completed and qualified Level L baseline**, with accurate
owning API documentation and explicit remaining defects. Unfinished work does
not become a baseline capability by calling it experimental. Audit each shared
API against its actual contract, independent owner tests and consumers: retain
completed useful capabilities; remove incomplete/unneeded experiments from the
baseline; bring valuable unfinished work for explicit approval to complete now.
The source/API audit and surgical withdrawal implement the dispositions below;
independently qualified repairs remain, without a mass rollback.

Then diagnose and report the known supported easy-BEQ precision gap and ordinary
RXAS cleanup cost, repair confirmed shared-owner defects, and qualify the affected
baseline. Diagnosis precedes product edits; do not invent another proof framework,
new opcode matrix, ISA or native frontend. Existing ordinary work/memory limits
and independent handwritten/runtime/atomicity oracles remain binding.

The requested next vision is to complete the defined shared algorithms for both
compiler IR and target analysis, then use them in a research RXAS assembler
implemented in L/B. The approved sparse-SSA increment below covers the shared
algorithm and its two adapters, not that assembler implementation.
Compiler frontend/pass integration and assembler/optimization-level selection
remain separate steps; the general inliner stays stopped.

The generic and target APIs have different owners and qualification boundaries.
[IR design](../../../langtools/doc/ir-design.md) owns generic records, graph and
optimization/observation contracts; [RXAS design](../../../langtools/doc/rxas-design.md)
owns the typed target adapter, control, component/flag, storage/lifetime and
cleanup APIs. Passing a generic graph test does not prove RXAS loop/alias cost.
Passing an API's documented unknown/resource/lifecycle controls can qualify that
API without completing an unrelated inliner performance criterion.

The **general RXAS inliner is stopped incomplete after a failed practical
checkpoint**. Limited loop/root expansion and crossed runtime-correct fallback
work; useful completed crossed cleanup at default 10M fails. A constrained
hot-selector prototype retained its selected call, so a genuinely simple
contract-only linker alternative was **not evaluated**. Preserve closed research
separately; do not restart inliner tuning or surgery through this baseline task.
Later B/G compiler IR and lightweight linker proposals are separate unimplemented
tracks. This is not a claim of mathematical impossibility.
Reconsidering the general inliner requires an order-of-magnitude practical cost
improvement, not incremental shared-library gains alone. That is a reconsideration
threshold, not a newly commissioned benchmark or optimization campaign. Shared
repairs may help a future lightweight linker, but that benefit is unmeasured.

## Baseline acceptance

| Stable criterion | Observable acceptance / current status |
|---|---|
| BASEL-AC01 — qualified capability inventory | Each included generic/target API has a completed documented contract, named independent positive/negative/lifecycle checks and actual consumers. Classify incomplete work separately from completed low-value experiments and known performance defects. **Inventory, disposition and selected functional owner qualification complete.** |
| BASEL-AC02 — clean source and owning guides | Resolve keep/remove/approved-completion decisions without losing independently qualified repairs or leaving hidden consumer dependencies. Guides describe only the retained baseline; research evidence stays in research scope. Existing links and unverified obligations survive compact consolidation. **Complete: surgical withdrawal, preservation/conformance review, selected owners and build inventory pass.** |
| BASEL-AC03 — causal ordinary-optimizer diagnosis | Explain easy BEQ and ordinary cleanup cost from actual input/site -> catalogue/effect/proof rule -> facts/state/repetition/copies -> required edit. Distinguish logical work, elapsed time, preparation and overlapping inclusive costs; state remaining evidence gaps. **Bounded diagnosis/report complete for missed control reconsideration and repeated warm checked reads. The post-repair comparison confirms their reduction; remaining cost is not fully CPU-attributed. COST-STEP24 separately establishes the VM build-mode effect.** |
| BASEL-AC04 — confirmed defects repaired | Restore the independent easy hand target and address demonstrated tiny-case cost at shared owners, preserving real control/handler/COPY/binding/lifetime duties, unknown and default resource limits. No speculative scope expansion or workaround that merely returns keep. **Selected repairs are functionally qualified by hand/runtime/idempotence and retained owners. COST-STEP24 meets the fixed-panel subsecond engineering target on Release; larger Debug cases remain above it.** |
| BASEL-AC05 — reviewed baseline delivery | Early source/representative RXAS review, frozen affected owner/panel/runtime/atomic/resource checks, precise scope and guide/known-limit reconciliation, then reviewed baseline commit. Wider compiler/platform/release/performance replacement gates remain distinct. **Complete for this reviewed functional baseline: selected checks, build inventory and bounded traffic report pass; retained limits accompany the baseline commit.** |

### Source/API disposition checkpoint

This is an audit/decision list, not authorization to remove whole files. No
inliner completion condition is silently repurposed as an independent API gate.

| Capability | Evidence / current proposed disposition |
|---|---|
| Generic owned IR, graphs/effects/optimizer and passive observer; full/scoped target analysis | Existing independent owners and normal/error lifecycle controls. Preserve qualified contracts and useful checked implementation repairs; generic optimizer and RXAS costs remain distinct. |
| Checked source-pool reads, deferred name admission and target draft publication | Keep: `ts_llir` and target-draft-budget independently cover eager/deferred admission, mutable duplicate rejection and sealed publication. Mandatory freeze validates every source pool ID and namespace, including unreferenced sources/numeric-looking names. |
| Per-root identity/descriptor retirement and native COPY facets | Keep: target-flow/context owners cover scalar/a0 absence, MKREF target/carrier duties, unrelated roots, borrowed/attribute cases and stale/resource refusal. These are independent facets; unknown is not absence and scalar types do not prove payload absence. |
| Handler/layout inventory additions | Keep the real physical-layout protection under existing consumer/placement controls; add no mirror test merely for an accessor. A concrete uncovered behavior, rather than method novelty, would justify a new check. |
| Structural context restoration | Keep the zero/one-field saved-restoration contract and directly checked UNKNOWN512-to-five-public-fields lowering. The context owner passes; the sentinel remains a dependency top, never a sixth public setting. This qualifies the existing field contract, not the stopped CP04 clone. |
| Coarse `mayraise`/`maywritearg`/`mayretainarg`/`resultalias` wrappers | **Removed and affected owners qualified:** no callers or direct tests. Their sole unused query helper is also removed; qualified underlying summaries remain. No new contract-completion track is selected. |
| Construction contracts, root/family projected facts and compact state | Keep as completed functional capabilities: structural/no-certificate context controls and target-flow omitted-root/family, definite-write/merge, immutable COW/copied-owner controls pass. Known ordinary-optimizer cost is separate; full/scoped clients retain their contract. |
| CP01 exact demand rows/pair backend and candidate-only cleanup integration | **Withdrawn and retained owners qualified:** completed experiment with no demonstrated output/elapsed benefit. Full/scoped/projected/contracts, per-root facilities, row/column compact state and independent fixes remain. The retained root/family cleanup consumer is restored; no further pair-backend tuning or whole-file rollback. |
| Inliner/hot-selector research | Stopped and not part of qualified baseline delivery. Preserve the separate research source/fixtures; remove its active inliner2 service/CLI/import/test/preparation registration from the baseline build. Independent target owners, IO and the opt-in ordinary assessment remain. Do not make unfinished shared services baseline requirements merely to retain the inliner. |

## Current steps and decision gates

| Stable step | Status / criteria served |
|---|---|
| BASEL-STEP01 | **Done:** exact source/API keep-remove inventory with peer preservation/conformance review; BASEL-AC01. All disposition decisions are resolved; implementation and selected qualification are completed under the remaining steps. |
| BASEL-STEP02 / OPT-STEP04 | **Done:** plan/guides consolidated and documentation committed before runtime diagnosis; BASEL-AC02. Selected source/API baseline qualification is complete under BASEL-STEP06; excluded research APIs are not advertised as qualified. |
| BASEL-STEP03 | **Done:** withdrawal, affected build, preservation review and selected generic/target owner qualification complete. CP01 pair/candidate and four unused wrappers are removed; qualified projected/contracts/per-root/compact-state, underlying summaries and action/reachability fixes remain. No whole-file restoration. |
| BASEL-STEP04 / OPT-STEP05 | **Bounded diagnosis/report complete:** missed post-control branch reconsideration and repeated warm facade/profile/module/index validation identified against retained pre-pair behavior; BASEL-AC03. The tiny cleanup-only control excludes standalone diagnostic analyses, shape, repeats and rendering. Necessary parse/startup is separately labelled; executed traffic is not CPU percentages. Remaining cost requires causal attribution before another CPU repair, not inference from hot opcode totals. |
| BASEL-STEP05 / OPT-STEP06 | **Selected functional qualification done:** BEQ reconsideration, shared A/B validation repair and the UNKNOWN512 control are compiled together with withdrawal. Easy hand/idempotence, selected loop/alias and genuine-clobber runtime controls pass, as do all 28 retained target owners and 13 selected ordinary generic owners. Existing fixtures now distinguish callback-free STEMGET resource effects and genuinely different zero-ID values. Product source is frozen; limits and independent safety outcomes are unchanged. |
| BASEL-STEP06 | **Done for the reviewed functional baseline:** stopped-inliner build/test registrations are absent, independent owners and the opt-in assessment remain, configuration/inventory is clean, and source/emission/guides plus bounded traffic findings are reconciled for the baseline commit; BASEL-AC01–05. The single post-repair loop capture confirms less validation traffic, not exclusive CPU cost. This is not whole-compiler/platform/release or production-performance qualification. |

## Remaining cost: current decision

The functional baseline remains qualified; **OPT-CF03 is met for the retained
fixed Release panel**. Unchanged optimizer bytecode meets the subsecond
engineering target on the profiling-off Release VM; larger Debug cases remain
above it. This is a bounded engineering result, not a general optimizer or
production-performance verdict. Logical work, action/row visits and retained
bytes are resource evidence, not CPU time; a work reduction alone is not a speed
result.
Keep the ordinary 1M work/64MiB limits and independent handwritten outcomes.
COST-STEP23's shared bulk-read candidate was discarded by the user after missing
its early elapsed gate. This cost-tuning work is closed and stopped; no further
patch queue or prototype qualification remains. Earlier qualified improvements
are retained.

The separately requested COST-STEP24 comparison and SSA-capability assessment
are complete. They do not reopen the withdrawn reader or authorize an optimizer
or IR implementation change.

The earlier ordinary L/native comparisons used Debug tools and profiling-off Debug
`rxbvm`. The matched normalized CHK experiment used Debug C (`-O0`) versus the
Debug B VM. COST-STEP24 isolates profiling-off Release versus Debug builds of
that same concrete VM with unchanged optimizer bytecode and ordinary execution
code, and a compatible runtime ABI.

The shared-SSA candidate below remains unqualified. The approved demand-driven
adapter and SSA-consumer reconstruction is implemented, but its early Release
integration gate was not met. The bounded native-reference repair below is
implemented, but its early screen still fails the integration gate. Further
optimization outside the explicitly resumed native translation, broader QA and
default enablement are unselected. Reviewed WIP/source
checkpoints are distinct from qualification. The retained `current` producer
remains the default. This does not reopen COST-STEP23 or invalidate the retained
baseline.

### Stable cost acceptance

| Criterion | Observable duty and current boundary |
|---|---|
| COST-AC01 | **Bounded attribution complete:** explain actual site/rule -> demanded facts/effects -> graph/state/repetition/materialization -> edit duty, separating preparation, completed work, nested costs and elapsed. Remaining helper CPU costs are not all attributed. |
| COST-AC02 | **Bounded decision complete:** identify a minimal shared repair or an exact evidence gap on the existing tiny/loop witnesses. This does not close the wider elapsed target. |
| COST-AC03 | **Counterfactual complete; port unselected:** generated immutable catalogue spans preserve metadata/API/error meaning and show a limited parsing contribution. No catalogue/getter port is selected. |
| COST-AC04 | **Negative evaluation complete; withdrawn:** exact-profile execution-input reuse added preparation/storage without convincing elapsed benefit. No retained cache/API or tuning obligation remains. |
| COST-AC05 | **Reviewed and qualified:** canonical execution continuations exclude impossible local SKIP/HANDLER after physical RET, preserving intrinsic/ambient paths, real handlers and ABI/COPY/lifetime duties. |
| COST-AC07 | **Reviewed and qualified:** compact homogeneous flag actions reduce actual construction/traversal while preserving per-bit value identity, weak writes, captures, order/phase/provenance, custom events and independent hand/runtime/resource outcomes. |
| COST-AC08 | **Reviewed and qualified:** canonical projected point-only clients build no unrequested final certificates; first/repeated ABI and partial-entry requests preserve exact-owner, invocation, stale/COPY/reentry/refusal and cumulative core-budget semantics. |
| COST-AC09 | **Reviewed and qualified:** generic liveness omits empty continuation searches and repeated immutable metadata queries, preserving nonempty equations, pinning, owner errors and atomic resource refusal. |
| COST-AC10 | **Reviewed and qualified:** query-frontier accounting removes unchanged synchronization while retaining enclosing caps, zero-delta refusal, owner checks and the independent outcomes. |
| COST-AC11 | **Reviewed and qualified:** domain admission/coverage indexing removes real traversals, preserves IDs/conflicts/custom selectors and meters additional storage. The elapsed gain is modest, not proportional to the work reduction. |
| COST-AC12 | **Qualified bounded increment; reviews complete:** the elapsed-first review identified repeated schema-name routing and qualified its shared-owner simplification with unchanged work/bytes/output and a modest ordinary elapsed gain. That bounded tuning round is finished; no wider efficiency or architecture acceptance is implied. |
| COST-AC13 | **Withdrawn by user; experiment closed after its missed Debug gate:** the shared bulk-read candidate showed an overall gain but missed the larger-case goal and slowed profile/CFG preparation. Its bounded early hand/runtime panel passed; broader qualification was not performed and no reader API or implementation is retained. |
| COST-AC14 | **Comparison and assessment complete:** unchanged retained bytecode on profiling-off Debug/Release builds of the same concrete B VM preserves all seven hand/control outcomes, optimized bytes, status and work/byte usage under 1M/64MiB; both runtime panels pass. All fixed Release cases meet the subsecond target; larger Debug cases do not. The shared sparse overlay was recommended, not shown to explain the prior cost. The subsequent SSA approval below is separate; core-IR/native-port changes remain outside it. |

### Shared sparse component SSA — functional checks closed; elapsed gate open

The shared native-derived persistent kernel, actual typed-IR/RXAS adapters and
native COPY-use/proof route are implemented and source-reviewed. All seven
unchanged handwritten structural/atomic cases now finish under the original
1M-work/64MiB allowance. Generic/typed-IR and RXAS fact/COPY/preclear/capture/
child-mutation/edge controls, all 21 original/hand/generated executions and the
selected byte-exact comparisons pass. The common native C/cREXX kernel trace
has matching semantic and state/cache/phi outcomes. These named development
checks are closed separately from integration acceptance.

Both large cases meet the required charged-work reduction in the early screen,
but inclusive elapsed remains worse than the retained producer. The elapsed
material gate is not met; no default change or broader QA is qualified.
Keep `current` as the default and preserve the pre-sparse/source checkpoints.
Source checkpoints preserve functional work without closing the initiative.
Adrian's explicit elapsed-repair instruction now selects the checked metadata
reader reconstruction below; it does not select native VM/frontend changes,
whole-module bulk readers, a new solver or an automatic tuning queue.

The completed ordinary profiling attributes residual cost to boxed-data/frame
retirement and repeated checked record/instruction metadata reads. These are
warm facade calls, not full rebuilds or fixed-point convergence. Copy counts
and primitive kernel work have fallen; they do not establish inclusive elapsed
qualification or a per-helper CPU percentage. The selected repair follows that
concrete source/call path under the unchanged hand targets and allowance.

**Implemented native-reference repair contract.** Read native RXAS lazy state/component
resolution and M05 typed-copy proof as concrete algorithms, not as an SSA label.
First publish a passive rejection witness from the existing copy completeness,
result/source and actual-use checks, without requesting extra facts or changing
observer-off work. Then repair the demonstrated routing/proof mismatch using
the shared owners. A bounded cREXX translation of native copy/phi proof kernels
is within scope; a whole assembler port, second permanent private proof engine,
opcode patch list, native VM change and compiler frontend change are excluded.
COPY-result provenance stays separate from source equality. A target-directed
proof may reduce wrappers to one existing multi-alternative phi anchor only when
every relevant route selects that exact SSA value; shared leaves or repeated
static writer IDs never license equality. Real alias, handler, resource,
observation and generation duties remain binding.

Pure internal accounting/cap tightening may be made cheap without granting
unchecked owner/fact authority. Public queries, semantic callbacks and result
publication retain their stale-owner checks. Incoming-edge indexing and cold
scratch ownership may remove repeated traversal/retirement costs. The unchanged
seven hand targets and one cumulative 1M-work/64MiB allowance govern the repair.
Review the coherent source and first representative emitted code, freeze, then
run the early ordinary Release screen before any broader QA. Build, execution,
profiling and checkpoint commits remain centrally owned.

The first accounting contract keeps checked `graph.limitremaining` and adds a
pure numeric monotone `graph.tighten(work,bytes)` used only for internal quota
updates; it grants no owner or fact validity. `index.matchesstamp` performs one
checked immutable identity/revision/schema comparison. A cold map-growth helper
owns rehash scratch without changing thresholds or logical accounting. The
existing index predecessor chains supply checked `firstincoming(block)` and
`nextincoming(edge)` cursors, preserving parallel edge IDs without a second
incoming-edge table or per-demand full-edge scan. The
first rejection witness records only IDs and branch conditions already held by
the ordinary proof; observer capacity is separate and no diagnostic query may
construct facts or alter the producer allowance. A directed phi-wrapper relation
is selected only after that witness identifies the actual precision duty.

The witness establishes copy-completeness rejection from callback observation;
the demanded copy source/result and actual-use identities already agree. No
directed phi proof is selected for this repair. The selected observation repair
reuses the retained flow's canonical `catalog.callback.host` plus complete
`callbackvaluesurface = bytes-snapshot` contract: bytes-only host output does not
observe a live Rexx value. Omit that observation only; callback execution,
guards, control edges, value invalidation and output remain. Resource COPY,
preclear, custom and genuinely unknown callback observations retain their
subject/domain, alias, escaped-root and runtime duties. Frame/policy preservation
alone never grants this omission.

**Approved native algorithm translation.** The completed callback/cost repair
above reused existing contracts; it did not translate the native analysis
algorithm. The new increment must translate persistent delta states, lazy
storage/component query caches and native use/proof traversal into shared
Level L owners. Native transfer states retain mapping/component updates and
clobber flags, returning the parent for an empty delta. Storage resolution is
cached by `(state,register)`; component resolution is cached by
`(state,canonical storage,domain)`. A storage phi belonging to the queried join
selects its matching storage input on each incoming state. Cyclic placeholders,
may-write old-plus-unknown versions, distinct COPY-result provenance and exact
generation/edge identity remain part of the algorithm.

A shared native-derived version-state layer may be a distinct class alongside
the qualified generic def/use graph, with an actual typed-IR adapter consumer.
It replaces RXAS's private action/key construction/resolution path; it must not
become a second permanent RXAS-private solver. Typed-copy identity and actual
use proofs must not require an abstract-cell fixed point over read, observe or
capture-only states. Scalar constants, flags, context, resource/lifetime and
callback conditions retain their required precision, computed only for their
explicitly demanded duties. Native's narrower component vocabulary is not a
permission to omit those Level L consumers. Current cleanup APIs, the default
producer, frozen-owner rejection and the single 1M-work/64MiB allowance remain.

Record and review the exact shared kernel/adapter API before product edits.
Freeze state/effect inventory before publication; lazy cache and phi growth
under queries remains paid within the same owner/revision allowance and never
grants authority after stale-owner or resource refusal. Compare ordinary
Release native C and cREXX implementations at a meaningful common kernel/query
boundary, then assess inclusive cleanup against the retained producer and the
preceding SSA version on the unchanged seven targets. Preparation, richer L
duties, representation/copies and rendering remain separate explanations, not
an assumed language-speed ratio. No native VM, native frontend, ISA or whole
assembler port is authorized. Central execution/checkpoints and the early
Release-before-broader-QA sequence remain binding.

The agreed shared API is `llirssa.persistent(index-ref,profile,work,bytes)`.
Construction uses `location(function,external)`, `entry(function)`,
`transfer(parent,block,origin)`, `join(block,arity)`, ordered
`incoming(join,ordinal,state,edge,guard=0)`, `finishtransfer(state)`,
`map(state,target,kind,source-state,
source-location,storage,guard)`, `write(state,target-state,target-location,
domain,value,may,guard)` and `clobber(state,target-state,target-location,
domain,guard,mode)`. Mapping kinds are base/set/copy/unknown; clobber modes are
all/target/dynamic/external. Numeric IDs are generic and zero denotes unknown
storage or an omitted optional selector, never a proved absence. Only actual
updates/clobbers create transfer states; ordered capture checkpoints can split
one instruction's deltas without creating read-only states.
`finishtransfer` aliases an empty transfer to its parent without reusing its
arena ID. An incoming guard is the already captured generic predicate, not a
new effect interpreter. False inputs are skipped at the same ordinal by both
storage and component resolution; unknown inputs remain. Guard evaluation that
observes a resolving cache/provisional phi or a projection cycle is unknown,
including nested guards. Cached conservative joins may retain extra inputs;
there is no narrowing fixed point or provisional-absence authority.

`value(kind,domain,token,source-state,source-location,source-domain,origin,
presence,truth)` creates native-shaped entry/unknown/absent/constant/write/copy/
derived recipes. Presence is absent/present/unknown and truth is false/true/
unknown, independent of identity. `predicate(presence|active-tree|any,source,
inputs)` supplies finite generic guard recipes from already captured versions.
Proven-false guards skip an effect; an exact proven update retains its declared
definition, and uncertain execution or target aliasing preserves old plus
unknown. There is no global abstract-cell iteration to establish a guard.
After `freeze`, `storage(state,location)` and
`component(state,canonical-storage,domain)` resolve native caches lazily;
`uniquebase(storage)` publishes the existing native generation-marked storage
walk, including cyclic phis with one actual BASE leaf. The M05 base duty keeps
exact before/after storage equality and the isolated/unexposed root premise;
a non-BASE phi kind alone is not a rejection. Distinct, dynamic, unknown or
leafless storage cannot donate a base. Source/kind/token/origin/location/domain/
input/presence/truth/constant/availability queries expose version facts. Public queries check the frozen
owner at query/publication frontiers; private numeric recursion/cache operations
cannot publish facts on their own. The initial direct native-style recursion has an explicit depth
refusal and charged scratch high-water, not an unbounded host stack assumption.

**Selected checked metadata-read contract (STEP07).** Move the existing
`opview.attribute` schema/field/blob projection into `llir.arena.attribute(op,name)`;
`opview.attribute` retains its exact existing handle check then delegates, so
one owner keeps the decoding algorithm. Target `record.valid` borrows the
current arena and checks its original serial, error policy, row range and
`isrecord` descriptor directly. Fresh record scalar/operand reads check that
view once, then use the shared attribute projection or original header cells,
without constructing two temporary IR opviews per field. Preserve the distinct
errored-arena policies: target record validity rejects the arena error through
its existing module operations boundary; generic opview validity does not add
that refusal. There is no retained reader/reference field, cache lease, raw
unchecked handle or whole-module snapshot. RXAS lowering holds the checked
instruction's immutable function/opcode once at the existing operation/action
frontier and reuses those scalars inside numeric domain loops. Semantic actions,
source fields, field codecs, stale/replaced-owner behavior and paid scans remain.
No native VM, compiler frontend, ISA or opcode eligibility changes are selected.

The RXAS bridge publishes raw `identityat` and checked `copybindingstable` /
`equivalentversions` queries for the typed M05 consumer. Distinct COPY-result
versions index actual direct reads; only reverse PHI dependents are followed.
All registered endpoint/COPY source provenance closes before fixing that index,
and generation marks/queues are reused across candidates. Rich constant/resource
facades are reserved for their actual scalar consumers. Ordered flag-mask and
offset captures use the existing pure semantic reducers lazily; every nested
capture transform retains its order and overflow boundary. A possible capture
cannot supply a definite value or absence. Unsupported native SITE/attribute-path
precision and cold/foreign delivery retain the existing conservative fact/use
boundary; execution and published ownership/handler duties are not dropped.

**Intended outcome:** one completed reusable analysis capability, with typed-IR
and RXAS adapters, and a measured replacement of the current cleanup fact producer.
Existing value indexes, interned abstract `phi` tuples, COW and pending-block
scheduling remain real capabilities; they do not supply a shared cross-block
storage-version graph. An SSA benefit is a hypothesis, not the explanation of
the earlier Debug timings. Functional capability and current-pipeline speed are
separate acceptance decisions.

**Architecture and bounded first integration.** Keep the core no-phi IR and its
wire format. The generic owner binds the existing frozen CFG/index and adapter
effect premises, using generic location/component IDs, definitions, reverse uses
and edge-labelled joins. Use one demand-driven pruned construction, following
[Braun et al.](https://pp.ipd.kit.edu/uploads/publikationen/braun13cc.pdf): memoize
requested block/key definitions, install loop-phi placeholders before following
dependencies, and remove trivial phis through reverse users. The CFG is already
sealed; do not add incomplete-CFG machinery, dominance-frontier construction or
a dense liveness prerequisite. Use compact integer arrays/CSR and bounded
iterative worklists, not an object/getter per edge or expressions expanded per
loop iteration. Retain existing dominance checks for rewrite legality. Pruned
construction does not claim minimal phis for every irreducible graph.

The typed-IR adapter supplies immutable values, typed mutable slots and existing
access/effect premises; a small independent IR graph must exercise actual reuse.
The RXAS adapter supplies ordered captures, register-to-storage bindings,
components/flags, strong versus possible writes and edge-specific exit versions.
Parallel edges and before/partial/after failure phases remain distinct phi
inputs; predecessor-block end state alone is insufficient. Keep missing/dirty,
defined-unknown, absent and omitted/refused facts distinct. Use the existing
scalar/effect reduction authority, rather than another opcode interpreter.
All published component kinds can be opaque definitions without implementing
every future arithmetic optimization. No opcode eligibility list replaces
storage/effect premises; may-alias writes never become strong kills.
Retain compact flag-mask effects with individual bit facts only on demand;
passive observation adds no proof demand and preserves ON/OFF core work/decisions.

Start with intraprocedural value flow, including loops, and existing conservative
compositional call effects. The retained `tick` call/global effect is not removed
or solved by executing its callee's scalar states. No new interprocedural
constant/return solver is included. Unproved calls affect their actual escaped/
global support, not unrelated private locals. Existing full/scoped clients keep
their contract; requests outside the bounded new provider's contract select the
retained producer by explicit API/demand coverage before SSA construction,
without a second solve or budget. This is not an opcode whitelist, whole-frame
conservatism or a data-dependent bypass of the measured cases; no fallback is
permitted in the seven-case comparison.

The cleanup integration replaces the projected point-fact producer after
cheap structural ownership and edit discovery. Before finite graph sealing,
collect exact source-operation/register/domain endpoints for integer predicates,
individual observed flag bits, active/base/entry storage, lifetime/resource
absence and callback/observation premises. A register-name inventory is not a
point demand. Do not cross every admitted register with every family or snapshot
all components at every operand. Compact ordered action and changed-state
indexes may remain eager; demanded dependencies close through shared owners,
including selector/alias/callback support, before reduction. No full old point
solve, independent alias-state prepass or second component interpreter is allowed.
Unrequested facts remain unavailable, never absent; resource refusal is atomic.

The symbolic query contract separates a defined opaque value from unavailable
state and from a constant payload. A settled canonical SSA identity may itself
be a nontrivial edge-labelled phi with several runtime alternatives. Copy/phi
wrappers may reduce to that existing anchor only when every relevant input
selects it; equal unordered leaves or repeated static writer IDs do not prove
equality. Expose exact component read/observation uses and reverse dependencies
from the same frozen adapter owner. Typed-copy consumers discover a candidate
structurally, require the published isolated-destination/quiet/resource duties,
then walk its actual direct/dependent uses, checking the original source's exact
component identity and binding at each use before one atomic edit batch. The
typed route admits only complete two-operand read-source/write-destination
transport with no additional component outputs or clears. These consumers do
not search all earlier producers or redo two CFG stability walks for that same
proof. Branch/literal and alias consumers request only their actual endpoints;
non-scalar ownership, real handler/cold observations and assignment duties keep
their owners. The adapter accepts only already prepared, exact-profile/function
ownership certificates from that shared owner; construction is charged once.
Descriptor/identity closure is not a scalar write theorem: a private root must
also be excluded from this call's actual/window/result/alias support. Unknown
calls affect their actual escaped/global support, not unrelated closed private
locals; mere argument reads are not ancestor/frame exposure. Preserve complete
synchronous and committed asynchronous default-IGNORE delivery facts while retaining source-operation
effects and before/partial/after failure distinctions.

Structural profile/CFG/contracts and generic liveness remain. Exact-owner
results and immutable preparation are reused within a revision; compatible edits
are batched before publication, and a changed owner rebuilds under existing
policy. Finite support changes must reschedule affected facts/edges or retain
justified scoped unknown. Scalar SCCP monotonicity alone does not establish a
sound alias-support update policy. Adapter/core API agreement and one coherent
source/hand-target review precede the coordinator's first build; later material
fixes receive affected review/checks only.

The separately qualified generic graph API retains its finite def/use
inventory, close/seal, monotone reducer and executable-edge contract. The native
persistent RXAS route replaces that adapter's action/key fixed-point topology;
it freezes state/update inputs, then permits budgeted lazy version/cache/phi
construction. Both capabilities share exact-owner rejection and cumulative
resource refusal; neither grants the other a hidden fallback solver.

| Criterion — currently open | Observable acceptance |
|---|---|
| SSA-AC01 — shared complete contract | Shared exact-owner version/def-use/edge-phi services, with actual typed-IR and RXAS adapters and independent fact oracles. The explicitly approved bounded native-algorithm translation lives in the shared Level L owners. No RXAS enum dependency in the generic API, core-IR phi change, native VM/frontend port, new native ISA/ABI, default compiler pass or assembler implementation. |
| SSA-AC02 — semantic equivalence | Same cleanup fact duties and handwritten output targets, with real alias/binding/capture, ordered-edge, context, signal, lifetime/resource and COPY observations. Phi selection/correlation and generation matter; equal unordered leaves or a repeated static writer ID do not prove value equality. Unknown is not absence or a definite kill. |
| SSA-AC03 — real producer replacement | All seven cases select the new point provider; lazy SSA construction may be omitted when no scalar fact is demanded. Both large cases exercise SSA, with zero old projected solves for their support cone. No duplicate component interpreter or hidden pre-solved facts. Required public precision/edits are not dropped to reduce work; old full/scoped services remain intact outside this integration. |
| SSA-AC04 — limits and lifecycle | One enclosing 1M-work/64MiB allowance charges new construction buffers/indexes, retained logical storage, adapter/SSA/support queries and publication under the existing accounting convention. This is not a physical VM-heap/RSS cap. Preserve stale/copied/replaced owner rejection, custom/unknown premises and atomic failure. Reuse only within the exact frozen revision; later edited owners rebuild under existing policy. No new incremental-mutation, concurrency or per-worker allowance scheme. |
| SSA-AC05 — bounded functional qualification | Generic/IR and RXAS fact controls cover linear/component separation, ordered diamond/cyclic phis, strong/may alias and generations, missing/absent facts, captures/partial-handler/COPY effects, owner and resource refusal. Map existing fixtures first; add only missing primitive duties. All seven maintained hand/structural/atomic/idempotence cases and 21 original/hand/optimized executions pass; optimized output/shape is not weakened. |
| SSA-AC06 — material integration gate | At least 25% less inclusive public cleanup elapsed for the seven-case total **and each of loop8 and modify8**, with no repeatable other-case regression beyond paired noise. Both large cases also require at least 25% less total charged cleanup work, reconciled with fewer actual transfer/use visits, joins/checkpoints or materialized coordinates. No fee reduction for work still done, warm-up solve or omitted preparation. Logical work alone is not a speed result. |

| Approved step | Scope and gate |
|---|---|
| SSA-STEP01 | **Done:** user/design/source approval for the shared core, adapters and reconstructed cleanup consumer, preserving independent hand targets, actual semantic duties and the original allowance. Source review is not integration qualification. |
| SSA-STEP02 | **Implemented; named functional checks closed:** explicit demands, shared persistent state/cache construction, native identity/use consumers and ownership/capture/delivery contracts are in place. Source is warning-free and the selected generic/typed-IR/RXAS controls pass. Elapsed integration acceptance remains open. |
| SSA-STEP03 | **Work/functional screen passes; elapsed gate not met:** all seven unchanged structural/atomic targets complete under 1M work/64MiB, including both large cases with the required charged-work reduction. Inclusive elapsed remains worse than the retained producer. The elapsed qualification campaign and broader QA remain open. |
| SSA-STEP04 | **Default retained; native translation separately selected:** no pipeline enablement or automatic optimization queue. Reviewed WIP/source checkpoints preserve progress and the pre-sparse baseline without qualifying either the integration or a default change. Existing acceptance criteria and independent outcomes remain unchanged. |
| SSA-STEP05 | **Bounded repair and selected checks complete; integration unqualified:** the exact callback witness, canonical byte-snapshot observation repair, incoming-edge cursor, pure internal quota update and cold/borrowed scratch changes are reviewed and built. Generic/typed-IR, RXAS fact/COPY/preclear/child-mutation/edge controls and all 21 original/hand/generated executions pass. Passive ON/OFF decisions, work/bytes and output agree; focused witness rows are complete without loss. Representative emission matches the independent hand instructions, with only the retained allocator's loop register hole. The failed early gate remains open; the separately approved native translation belongs to STEP06. |
| SSA-STEP06 | **Implemented and named functional checks closed:** shared native persistent-delta/cache/phi resolution and COPY/PHI proof walks, actual IR/RXAS consumers, direct-use/PHI-dependent index and unique-base M05 duty replace the private action/key solver. Common native/L kernel controls, generic/IR/RXAS controls, all seven hand/atomic cases, 21 runtimes and selected byte-exact checks pass. The early elapsed gate remains open. |
| SSA-STEP07 | **Selected; in progress:** remove the demonstrated record/instruction metadata amplification through one checked shared attribute decoder and fresh checked target-record scalar reads, plus immutable function/opcode hoists at RXAS lowering frontiers. Preserve owner/serial/error/range/schema checks, all effects and all scan fees. Review and freeze, then use the existing owner/metadata controls and unchanged seven/21 panel; rerun the early ordinary Release comparison before broader QA. |

The 25% thresholds are approved research decision gates, not predicted gains, a 2x promise
or a formal production benchmark campaign. The Level L research exception still
applies. No raw timing tables, traces or competing report/plan are retained.
Any newly authorized qualification comparison retains one warm-up
and three serial alternating recorded pairs on the retained profiling-off
Release B VM, unchanged seven inputs and compatible producer/runtime closure.
The timed public cleanup includes returned status/owner validity and all new
preparation, queries and internal rendering; parse, independent diagnostics,
outer rendering and passive-observer collection remain separate. An additional
unchanged bounded block is permitted only when noise genuinely straddles the
gate, not to tune after a miss.

The implementation registers explicit requests, freezes ordered state deltas,
then resolves native storage/component caches on actual demand. Constructor roots are validated compatibility inventory,
not an implicit all-register/domain projection. Exact flag masks select bit
facts, typed-copy consumers use COPY-result reverse dependencies, and a
nontrivial phi can retain symbolic identity. The former eager endpoint builder,
old typed-copy producer/stability searches and incomplete asynchronous IGNORE
predicate are superseded; they are not current explanations of the failed gate.
Shared ownership certificates retain actual/window/result/alias scope, including
ordinary pointer aliases and intrinsic address uncertainty. Preparation, result
may-definitions, real callback/failure duties and deferred-frame/numeric limits
remain binding.

The entry-construction repair now consumes the existing incoming-edge index
rather than scanning all CFG edges for every demanded block/key. Its coherent
integration remains unqualified. The maintained passive copy witness identifies
callback completeness as the missed loop snapshot's blocker; the demanded
source/result/use identities agree. The selected bytes-snapshot observation
repair above addresses that exact duty. The former `delivery-effects` rejection
belongs to the replaced `stable` route and is not this cause. Native directed
phi-wrapper proof is a separate precision capability, not a repair justified by
these endpoints.

The failed candidate amplified checked calls: each bound-core fee tightened its
quota through checked `limitremaining`, revalidating the index/reducer and the
provider's module/profile/CFG/ownership chain. The matched census establishes
repeated warm validation, not repeated full preparation. The repair now uses
numeric `tighten` for internal fees, reuses one held work/byte snapshot across
the fee/cap arithmetic, and retains checked public/callback/publication
boundaries. Target-module `prepare` returns on its matching revision before
the separate cold helper; generic module identity/error getters likewise
borrow their owner rather than rebuilding it.

An ordinary profiling-off native sample found owned-backing retirement scans
dominant in the selected interval. The walk visits retained attribute capacity,
including inactive backing, on frame return; this does not establish that native
finalizer callbacks ran. Nested copies are confirmed in ownership-fact storage
and per-register retrieval, token/cell returns and result publication. Copies
and grown helper scratch arrays can enlarge the backing scanned on later calls,
even after logical reset or ENDLIFE. Exact per-helper CPU weights remain
unresolved. The bounded source repair moves map/token rehash scratch into cold
helpers and borrows the prepared ownership fact for per-register queries. It
does not change VM retirement or erase the remaining value-copy duties. The
separate deferred, unselected
[`VM-FINALIZER-SCAN-01`](../../../performance/ROADMAP.md#candidate-detail-and-deferred-ideas)
owns any proposed VM scan change.

The repair improves the structural result and practical cost, but still misses
the required resource and elapsed gate. Both eight-lane requests refuse during
the first component render after analysis and edits have already spent part of
the same allowance. That refusal location does not identify an exclusive CPU
cause or authorize a separate rendering budget. Smaller core work is not an
elapsed result, and different useful cleanup outputs do not support an
equivalent-output speed ratio. The native optimizer independently achieves the
alias-copy elimination, but retains different broader output and has narrower
component duties and separate budgets.

The bounded repair preserves checked public, callback and publication
stale-owner obligations. The separately approved native algorithm translation
has the STEP06 contract above; no native VM change, budget increase or open-ended
tuning queue is selected. Generic/IR core success remains separate from every
open RXAS integration criterion.

### COST-STEP24 — VM build-mode comparison and SSA assessment complete

**Checkpoint completed:** vary only the VM build mode. The comparison uses the
exact retained bytecode, producer/library/native-plugin closure and inputs on
profiling-off Debug/Release builds of the same concrete B VM with compatible
runtime ABI and unchanged ordinary execution code. Preparation and diagnostic
phase timings remain separate from cleanup. Work/bytes, status, output records
and optimized bytes agree across
build modes. The seven hand/structural/atomicity/idempotence controls and each
VM's 21 original/handwritten/optimized runtime executions pass under unchanged
1M work/64MiB. All fixed Release cases meet the subsecond engineering target;
larger Debug cases remain above it. No algorithm change was needed for that
bounded result; it establishes no general or production-performance verdict.

The assessment recommends an optional shared sparse reaching-definition/use
and edge-labelled join overlay with a target component adapter. Existing
immutable-value indexes and interned abstract `phi` tuples are not that service.
The current core no-phi IR remains unchanged. Aliases, unknown writes, signals,
lifetime/resources and COPY duties stay with their semantic owners. An overlay
could reduce repeated scalar-state propagation; its absence is not a proven
cause of the earlier elapsed cost, and it would not automatically remove
preparation/getter/frame or extra interprocedural work. Owning guides record this
boundary. No product edit, SSA implementation, native port, default replacement
or wider QA/CI/sanitizer campaign was commissioned. COST-STEP23 stays withdrawn
and the general inliner stays stopped.

### COST-STEP23 — withdrawn and closed by user

The shared immutable bulk-read migration was evaluated under unchanged 1M/64MiB
and discarded after its early Debug comparison missed the material larger-case
goal. The overall gain did not offset the new read-path machinery sufficiently;
profile/CFG preparation regressed. The prototype and its fixture additions are
removed; earlier qualified improvements remain.

The early seven-case handwritten/structural/atomicity/idempotence controls and
all 21 original/handwritten/optimized runtime executions passed with unchanged
optimized RXAS. That bounded panel did not qualify the prototype. Wider owner QA
and product commit were not undertaken. No API, implementation protocol or
follow-up obligation remains from this experiment. COST-STEP24's later Release
result applies to the retained implementation, not this prototype.

### COST-STEP22 — qualified bounded increment; tuning round finished

The three user-requested reviews are complete: native RXAS versus L
pipeline/algorithm duties; parallel/incremental graph capabilities and boundaries;
and independent PLAN/code-quality/pragmatic stop/continue assessment. The
coordinator's profiler gives a complete executed-call census with a preserved
functional result but strongly perturbed timings. It identified repeated generic
schema-name routing; instrumented self time did not establish CPU percentages.

The retained simplification resolves an attribute name once inside the schema
owner's existing ordered field inventory, then performs the unchanged value
read. Frozen schemas use their existing field-ID index; unindexed schemas retain
the table fallback. Name equality, first match, missing-name error and checked
opview lifetime are unchanged. There is no new field/index/cache, record snapshot,
validation bypass, solver or native/ISA change. This is removal of repeated
owner queries, not a lower charge for work still performed.

Source, representative emitted borrows and independent fixture review pass.
Fresh ts_llir, ts_llirgraph and ts_lloptimise owner checks pass, as do seven
prepared target-owner consumers relinked with the generic owner. The unchanged
common handwritten/runtime/atomic/idempotence panel passes. Existing selected
observer counters, declared work,
bytes and optimized RXAS agree; bounded history loss remains explicit. Repeated
ordinary comparisons show a modest whole-panel elapsed gain, not a solution to
the largest remaining cost or a general performance verdict.

**Decision:** retain this small shared simplification and end that
microtuning round, with the Debug subsecond target then unmet. COST-STEP24 later
met the fixed-panel target on Release. COST-STEP23's shared read-boundary
experiment was withdrawn and closed
by the user; demand-granularity and native migration remain unselected.
Stopping this round does not complete, waive or rename the elapsed criterion.
Any later selected increment must connect its actual consumer/weakest fact and
unchanged hand target to a material elapsed product, with one coherent affected
qualification; source complexity or paid work alone is insufficient.

Enduring architecture and code-quality boundaries:

- Native RXAS uses per-procedure demand routing and sparse identity/SSA/proofs.
  L cleanup builds module-wide structural premises, solves projected states over
  selected call/handler dependencies, and performs additional branch/dead-result/
  local-assignment duties. Whole-pipeline timing is not an equivalent-algorithm
  or language-overhead ratio. The completed scratch native/L CHK comparison has
  identical graph/ordering/reset duties, full hand-checked result vectors and
  matching traversal counters. It shows a real primitive execution penalty, but
  both kernels on the selected small graphs run at a microsecond scale, not the
  second scale of cleanup. Preparation is not claimed comparable. No product
  migration or sparse-SSA port is selected by that diagnostic.
- Keep the existing worklist, interning, COW, lazy result, exact-owner and
  accounting protocols. Adding a cache/worklist/SSA label is not a diagnosis.
  Explicit borrow-preserving receiver aliases prevent emitted copies; do not
  replace them with cleaner-looking calls without checking emission. Code size
  alone selects no refactor, and high WORD/TRANSLATE call counts authorize no
  global BIF rewrite or unchecked-owner shortcut.
- Consumer/proof granularity remains a structural question: non-ABI callback
  predicates can materialize full action witnesses, while root/family and call
  dependency demand can exceed one edit's needs. These are unmeasured candidates,
  not a new proof framework, precision requirement or commissioned patch list.
- Function-local generic kernels and dependency-SCC summary waves are possible
  future decomposition boundaries. Compare [ThinLTO](https://clang.llvm.org/docs/ThinLTO.html),
  [LLVM analysis ownership](https://llvm.org/docs/NewPassManager.html#using-analyses)
  and [MLIR pass management](https://mlir.llvm.org/docs/PassManagement/), without
  treating them as a port contract. Current target scopes include ancestors and
  forward dependencies; dynamic invocation can select the whole owner, and
  RET/edge retraction wakes callers. Naive procedure-task wrapping duplicates
  preparation/cones. Generic liveness retains a total-blocks by total-domains
  lattice despite function-scoped domains; a ragged layout is a real scaling
  opportunity, not a leading demonstrated cost on the current small witness.
- Workers own separate VMs/L objects; saved packets copy data rather than retain
  borrowed analysis identity. A future experiment needs one enclosing cumulative
  allowance, exact input/dependency versions and deterministic validating
  publication; per-worker defaults cannot multiply 1M/64MiB. Logical bytes are
  not aggregate RSS. Same-owner yielding improves responsiveness, not total work.
  No parallel/resumable API or cross-revision repair is implemented or selected.

### Completed cost steps and dispositions

Qualification is bounded by each affected owner closure, not the whole compiler,
platform, release or production-performance profile. Retained repairs have early
source/representative RXAS review, warning-free owning SDK/client preparation and
independent positive/negative/lifecycle/resource controls. The maintained seven
hand cases, original/hand/optimized executions, atomic refusal and easy idempotence
remain the common correctness panel. Matched observer OFF/ON preserves ordinary
allowances, decisions and returned usage; truncated history is not complete proof
or CPU attribution. Full 28-target-owner qualification belongs to the baseline
and the named compact-effect/certificate closures, not every later small change.

| Stable step | Current contract/disposition and qualification boundary |
|---|---|
| COST-STEP01 | **Done:** causal ledger of profile/flow/CFG/root/domain/cell dimensions and repeated work; counts are not exclusive CPU shares. |
| COST-STEP02 | **Done; port on hold:** immutable catalogue-span counterfactual; metadata/fingerprint/errors unchanged. No retained runtime cache or catalogue port. |
| COST-STEP03 | **Diagnostic done; superseded by STEP18:** sink-only omission was never a shipped API weakening. The qualified lazy lifecycle now preserves those APIs on demand. |
| COST-STEP04 | **Withdrawn:** private execution-input reuse had no convincing practical benefit; candidate source/API claims are absent. |
| COST-STEP05 | **Done:** bounded ordinary phase attribution; rendered generations have different owners. Emitted borrows reject the proposed whole-schema-copy cause. |
| COST-STEP06 | **Done:** first-loss witness traced the easy equality gap to an impossible physical-RET local continuation, not scalar/flag coupling. |
| COST-STEP07 | **Qualified:** integrate the native execution-continuation contract, with named signal/flow/scope/context/observer/normalization owners and generator scratch controls. Easy hand/runtime/idempotence passes. |
| COST-STEP08 | **Withdrawn:** typed context-demand reduction lowered domains/stores without useful elapsed gain; no consumer required the added precision. No precision test/API claim remains. |
| COST-STEP09 | **Qualified:** after applicability and mandatory publication, omit explicit unrequested flag-write preflight. Requested/full/scoped/other effects remain; affected flow/scope/context/observer owners pass. |
| COST-STEP10 | **Done:** disjoint ABI execute/publication, replay, class-key and entry-tail attribution; no individual helper CPU ranking or additional query framework follows. |
| COST-STEP11 | **Qualified:** contiguous append-only first/last/count spans give direct ordinal lookup; interleaved drafts retain linked order. Five affected owners include address/interleaving/bounds/distinct-owner controls; no new cache/field/API. |
| COST-STEP12 | **Review done:** keep standard RPO/pending scheduling and the distinct alias/component/lifetime/COPY domains. STEP13 implements the selected demand/compact-effect audit; exact-pair reconstruction and automatic solver replacement remain unselected. |
| COST-STEP13 | **Qualified:** one real typed masked flag action replaces homogeneous bit-action runs, preserving per-bit facts/captures/provenance and all consumers. Actual kill candidates warm quiet; structural gates precede optional proofs. All 28 target owners and coherent SDK/consumer closure pass. |
| COST-STEP14 | **Research done; implementation unselected:** exact-owner lazy reuse/checkpoints exist. Resumption needs explicit pending/phase/queue/cursor/in-flight state and cumulative budgets; changed-owner repair needs mapping, retraction and invalidation, not rebinding old facts. |
| COST-STEP15 | **Qualified work reduction; elapsed neutral:** CALL-only caller admission and demanded result storage/domain checks follow mandatory intrinsic/borrowed observations. Selected-result policy/RET provenance and full/scoped/custom behavior remain; return/flow/scope and projected I7/omitted-fact controls pass. |
| COST-STEP16 | **Attribution done:** unused final certificates were the leading removable sampled product; final result return, class keys and entry tails did not explain the cost. STEP18 owns the lifecycle repair. |
| COST-STEP17 | **Qualified:** native binding/policy/handler producer frontiers omit impossible metadata traversals while custom policy scans and callback uncertainty remain. Seven selected signal/binding/context/flow/scope owners pass. |
| COST-STEP18 | **Qualified:** one same-owner executor/materializer serves lazy canonical projected ABI/path classes and separate partial-entry witnesses; full/scoped/custom/contracts stay eager. Existing tables plus three readiness scalars preserve late accounting, reentry/copy/stale/refusal and invocation endpoints. All 28 target owners and fresh dependent clients pass. Projection access retains its separate documented allowance. |
| COST-STEP19 | **Qualified:** per-visit immutable successor metadata and empty-row gates reduce generic liveness work; no solver/scheduler change or reuse across distinct effective access views. ts_llirgraph and proof-observer include nonempty/pinned/zero-domain/cycle and scratch-refusal controls. |
| COST-STEP20 | **Qualified:** existing ready0/1/2 and usage snapshots settle/cap actual query frontiers, failures and child/owner handoffs. No new fields/proof authority. Six selected target owners and public W/W-1 hand-carrier/refusal controls pass. Small read/zero-callback/direct-reference counterfactuals remain unselected. |
| COST-STEP21 | **Qualified:** canonical exact-key domain index and all-premise admitted maskbit union preserve order, conflicts, loose custom aliases and undeclared-mask refusal. Seven selected target owners include divergent cold-copy contracts; extra retained storage is metered. Large work reduction has only a modest paired elapsed gain; initial panel was neutral. |

Remaining source opportunities are hypotheses, not a commissioned patch list:
coarser candidate/family/call demand before point solving, optional detailed
action witnesses behind one callback predicate, and representation costs in
profile/CFG/flow construction. Repeated checked-ID resolver work and catalogue
ports have not shown a material whole-request benefit. Required normal ABI
callback decisions, actual handlers/control, metadata/TRACE, borrowed windows,
COPY, resources and lifetime obligations remain; no opcode permission list or
exhaustive signal-route proof is acceptable.

The earlier architectural comparisons remain guidance, not port instructions:
[MemorySSA optional optimization](https://llvm.org/docs/MemorySSA.html#use-and-def-optimization),
[GCC alias analysis](https://gcc.gnu.org/onlinedocs/gccint/Alias-analysis.html),
[finite demand-analysis assumptions](https://research.cs.wisc.edu/wpis/papers/fse95a.pdf),
[MLIR state erasure](https://mlir.llvm.org/doxygen/classmlir_1_1DataFlowSolver.html),
[LLVM invalidation](https://llvm.org/docs/NewPassManager.html#implementing-analysis-invalidation),
[monotone incremental repair](https://www.cse.iitm.ac.in/~krishna/preprints/oopsla25/oopsla25.pdf)
and [unfinished optimistic propagation](https://www.cs.wustl.edu/~cytron/531Pages/f11/Resources/Papers/cprop.pdf#page=16).
They do not establish this combined lattice's incremental/retraction conditions,
or promise that demand, parallel scheduling or a new representation is faster.

## Separate ordinary optimization confidence panel

This assessment did not resume inlining. The maintained Level B driver uses the
public cleanup API against isolated prepared SDKs. Its original pre-CP01/CP01
comparison is closed; CP01 is withdrawn. Current selected changes reuse the
same seven fixed cases and independent oracles: easy constant/flag/dead-branch
work and an
alias/copy loop with a retained call, plus its genuine modification counterexample,
at fixed sizes 1/4/8. Each has an independent hand target, original/hand/optimized
runtime oracle and structural checks. Limits remain the ordinary 1M work/64MiB;
observation is off. The strict assessment is explicitly opt-in through
`assess_ordinary_optimization_confidence`, not an all-green baseline CTest.

| Stable criterion | Outcome and remaining limit |
|---|---|
| OPT-CF01 — semantic and useful shape | All 42 original/hand/optimized executions in the two-SDK assessment match. Hard cases remove actual redundant snapshots/literal lanes; modification cases retain old-value semantics. The selected baseline scheduling repair now reaches the easy 2-instruction hand target and is idempotent; selected loop/alias/modification controls remain correct. One extra hard-positive local is an admitted minor residual, not full hand-shape equality. Wider shapes are not certified. |
| OPT-CF02 — bounded cross-layer evidence | Both SDKs complete all seven cleanup requests atomically and emit byte-identical optimized RXAS. The separate generic `ts_lloptimise` 120-check optimizer/barrier/interpreter control passes; it is not evidence that RXAS adapter or loop/alias proofs are generally efficient. Wider proof readiness is not established. |
| OPT-CF03 — practical resource/cost behavior | **Met for the retained fixed Release panel.** Every fixed cleanup case meets the inherited subsecond target under unchanged 1M work/64MiB, with independent hand/runtime/control results and unchanged output/work/bytes. Larger Debug cases remain above the target. This bounded build-mode result is not a general scaling or production-performance verdict. |
| OPT-CF04 — honest reproducible assessment | Panel implementation, execution, emission review and negative/partial conclusion complete. Strict hand/runtime oracles remain; no WILL_FAIL, widened allowance or core repair was used to turn the result green. |

Timers separate parse, independent diagnostic profile/CFG preparation, cleanup
through status/result/validity, and rendering. Cleanup constructs its own premises;
the diagnostic preflight is not reused. Generic index accounting is included in
CFG work, not a separate timed generic solver. Build/SDK startup and profiling
are outside those cleanup observations. No measurement table or trace archive is
part of this plan.


OPT-STEP01–03 are done: independent kernels/hand targets, maintained B assessment,
and finite execution/emission review with the bounded conclusion above.
The baseline repair has its separate affected qualification; neither assessment
establishes general optimization readiness.

## Known defects and limits

- **Build-mode-dependent ordinary RXAS cost.** OPT-CF03's fixed Release panel
  meets the subsecond target; larger Debug cases remain above it. This does not
  establish generally efficient/default-ready cleanup, and paid-work savings
  need not produce comparable time savings. COST-STEP22
  closed its bounded round; COST-STEP23 was discarded and cost tuning stopped
  by the user. The known elapsed limit is not an active patch queue. Do not keep
  treating the early omitted-flag repair or a withdrawn cache as the current cause.
- **Easy equality is repaired and qualified.** One branch reconsideration after
  control edits reaches the independent hand target; a further control edit
  refreshes structural reachability, without a whole-cleanup fixed point. The
  native physical-RET continuation contract removes the phantom local path.
  Real callbacks, handlers, outward ABI/COPY/lifetime and numeric duties remain.
- **Shared semantic boundaries remain binding.** Active/base/entry/slot identity,
  scalar components/flags, reference/native payload and physical layout are
  separate. Defined unknown is not dirty; a possible write is not a definite
  kill. Unknown retains only its affected optional edit/closure. Preserve real
  handler/control entries, source/TRACE observations, packed windows, COPY hooks,
  ownership/retirement and transactional warnings/clears.
- **Exact owners and checked reads remain.** The qualified facade/module repair
  removes duplicate warm validation and makes copied inline/cold-index rebinding
  follow actual consumers. It retains initial semantic validation, cached errors,
  graph-revision checks and full public require behavior. Representative emitted
  borrows reject the old whole-owner-copy hypothesis; remaining object/call/
  reference traffic is not an exclusive CPU ranking. The VM guide owns sequence
  reader compatibility and profiler scalability limits.
- **Acceptance stays explicit.** The inherited target is an engineering goal,
  not a new formal production gate. Separate preparation/build/instrumentation;
  do not dismiss pathological observer-off cost as Debug. No raw timing tables,
  run reports, logs, traces or result archives belong in HEAD.

## Phase 1 — complete VM preparation

The completed native preparation is retained, not reopened by this task.
[Runtime contracts](../../../docs/ai-context/RXVM_INTERPRETER.md) own signal
management, COPY-before-reference-retirement, numeric/provider and physical
finalization semantics; [RXAS](../../../docs/ai-context/RXAS_ASSEMBLER.md) and
[RXLINK](../../../docs/ai-context/RXLINK_LINKER.md) own metadata/selection.
VMIP-01–09 / VM-STEP01–03 have bounded qualification, not a whole future-toolchain
or production performance claim.

## Phase 2 — complete the shared Level L foundation

The completed foundation has independent local normal/error/lifecycle controls
(LLF-AC01–04 / LLF-STEP01–03). Native/core integration NFX-AC01–03 and
NFX-STEP01–03 retain their selected qualification;
[SANITIZER-WORKLIST](../../../docs/SANITIZER-WORKLIST.md) owns actual SAN closure.
Useful SDK/PROF/DIAG repairs retain their independent contracts in the owning
guides. The baseline inventory above decides later shared additions individually;
foundation completion does not certify the whole experimental checkout.

## Selected standalone inliner outcome

Stopped/incomplete; no active tuning, withdrawal or qualification task. Approved
five exit duties, M1–M3 and still-unmet **INL-AC01–09, DEMAND-AC01–04,
CP-AC01–04** remain explicit in the
[closed research architecture](doc/inlining.md#unmet-standalone-acceptance--retained-ids).
Finite completed scalar controls are not whole-outcome acceptance, and stopping
work waives none of the obligations. CP-AC03 closes a negative evaluation/report,
not algorithm acceptance. CP04 does not evaluate a simple contract-only linker.

### Stopped inliner2 research

The former IN2 steps are stopped research: STEP01–03 initial scalar service/witness
controls completed locally; STEP04–06 wider call/duty/adapter/whole-outcome work
remains incomplete. EFF/SIM/SDK selected capabilities do not close wider INL or
CPU acceptance. No research experiment drives new baseline obligations.

Separate future discussion considers normal and normalized inline forms from the
same compiler IR, with mandatory argument/result, lifetime, numeric and signal
entry/exit duties expressed by the compiler/author. A linker trusts a valid ABI/
alias contract and performs exact binding, remapping and window allocation;
it does not re-prove the body or enumerate signal origins. Preserve a normal call
where no conforming inline form exists. The [closed architecture](doc/inlining.md)
owns these principles; no format, ISA or implementation is selected, and the old
general inliner remains stopped.

## Future complete Level L target-toolchain profile

The requested direction is a research RXAS assembler implemented in L/B after
the defined shared foundation is complete, with algorithms reusable at compiler
IR as well as target level. No assembler/reassembler/linker implementation is
commissioned by this proposal. Numeric optimization levels should eventually
select capabilities by measured cost and output quality: for example, 0 none,
1 cheap local cleanup, 2 procedure SSA/native-equivalent-or-better optimization,
and 3 maximum optimization where slower analysis is acceptable. These numbers
are illustrative, not a CLI/level contract or a claim of native coverage.
Exact mapping, defaults and any higher maximum-level budgets need a later
decision; they cannot change this SSA comparison's 1M/64MiB allowance.

**Future application selection:** an application/optimization level should state
the required fact capabilities, elapsed/memory goals and cumulative resource
caps; a compatible algorithm is a private implementation choice. Selection may
use measured input size, demand and scaling, rather than assume SSA is always
faster or smaller. Any optional fallback uses only the same remaining allowance
and validated reusable preparation from the exact owner, never two full-budget
analyses. Facts and numeric IDs stay producer-scoped; equal IDs or saved bytes
do not make results interchangeable. This is a policy direction, not a new
selection/fallback engine. The current comparison forces SSA and exposes its
failures; policy cannot waive its hand outcomes or material gate. Current
L-versus-L evidence establishes no native-C memory/speed advantage. Historical
memory motivations remain unverified here; future scaling measurements must
separate declared logical bytes from physical heap/RSS.

**Priority future consumer — RXAS-AGGREGATE-COPY-01:** eliminate whole-object
receiver copies used only to read or update a child, especially in Level G
container code. Reuse shared IR/RXAS definition/use, component, alias and effect
facts. A getter may read the original parent and copy only the requested child
when an owned result is required. Copy-update-writeback may become a direct
update only when the temporary and old parent are unobserved, do not escape and
the copy's effects are equivalent. A genuine value copy such as
`b = a; b.child = 3` must preserve `a`. Preserve evaluation order, flags/cursors,
reference lifetime and observable native COPY hooks. Compiler receiver lowering
([LB-COPY-01](../../../docs/ROADMAP.md#level-b-aggregate-copying-and-checked-borrows-proposal))
and downstream generic RXAS repair are distinct consumers; the latter is a
[deferred priority](../../../performance/ROADMAP.md#candidate-detail-and-deferred-ideas),
not a pass commissioned by this SSA block. Later optimization levels should
select it through measured cost and output quality.

All **TGT-AC01–12 / TGT-STEP01–08** remain open and unassigned in the
[retained future profile](doc/inlining.md#future-complete-level-l-target-toolchain-profile).
Preserve full grammar/codec, exact module/initializer/provenance, lifecycle,
independent consumer, platform/delivery and reviewed qualification requirements;
no baseline repair quietly waives them or changes the separate C compiler plan.

### RXAS correctness checking roadmap

**RXAS-CHECK-01 / RXAS-CHECK01 remains open** under TGT-AC04/08/11. Preserve
independent components/flags/bindings/lifetimes, all feasible handler/control
entries, transactional proved-dirty clear/warnings, real argument/window bounds,
metadata alias read-before-write and post-transform validation. The named
`METADECODEINST rX,rX` native issue needs its own owner repair; unchecked invalid
native behavior is no oracle. Unknown never licenses invented clears. Existing
bounded controls do not certify the complete future profile.
