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

<a id="coherent-level-l-baseline-review"></a>

## Coherent Level L baseline review and qualification

Adrian selected a cross-component review before baselining shared Level L,
the implemented **Level L RXAS services**, and the research compilers. This
section records the completed component review and qualification; the
[generic programme](../PLAN.md) and [compiler plan](../compilers/PLAN.md) retain
their owning contracts and acceptance.
The completed BASEL criteria below describe the earlier bounded baseline;
BLR-AC01–06 close this reviewed local component milestone and opted-in delivery.

Level L RXAS services means the existing catalogue, checked target records,
text/binary adapters, analyses, cleanup and register-mapping services. It is a
descriptive scope name, not a new command or a claim that the future L/B
assembler/linker is implemented. Stopped inliner research remains separate.
Review C/G compiler sources and their shared dependencies against their stated
profiles; the accepted C research profile, retained G scope and native B build
seed do not establish a research B compiler or self-hosting. Preserve unrelated
working changes; reviewing them grants no authority to include them in this
baseline.

The baseline includes a **complete opt-in installation** of RXAS target services
and their required text-I/O/helper dependency closure. Keep minimal parser users'
existing dependencies unchanged. The opted-in stage/install route must support
an installed consumer for each advertised cleanup engine. The opt-in build and
installation closure is implemented, reviewed and qualified through installed-only
consumers for both cleanup engines. Wider platform acceptance remains separate.

### Accepted analysis-selection direction

Keep the retained point-flow engine (`current` in the cleanup API) as the
preferred default. Retain independently qualified SSA capabilities as explicit
alternatives where they serve a supported consumer. The user/application should
be able to select a compatible strategy deliberately and reproduce that choice.
Optimization levels may eventually supply default policies with an override;
this selects no new CLI spelling, API signature or numeric-level mapping.

Both strategies must meet the consumer's published semantic duties. Document
their supported queries, precision, limitations, ownership and failure behavior;
do not assume that generic def/use graphs, persistent state kernels and RXAS
fact producers are interchangeable. Facts and numeric IDs remain producer- and
revision-scoped. An unavailable fact is not absence or a successful proof.

Automatic selection is future work after broader profiling data exists.
Candidate inputs include procedure/CFG size, loops, alias/effect complexity,
requested fact families and memory goals. Simple measured rules are preferable
to speculative heuristics. Current tiny-case results do not justify a crossover
threshold, and SSA need not be globally faster or smaller to be useful.
Any fallback shares the same remaining cumulative allowance and compatible
validated preparation; it does not receive a second full budget. Record the
selected producer and resource refusal through existing diagnostics where
available. Add no selection framework merely for an unused capability.

The failed SSA-AC06 elapsed comparison remains recorded as an unmet replacement
criterion. This direction neither claims that gate passed nor changes the
default. The qualified explicit SSA alternative and its shared services remain
distinct from default replacement or a future strategy-selection policy.

| Stable criterion | Observable baseline-review acceptance |
|---|---|
| **BLR-AC01 — coherent code ownership** | Review every component family in the agreed shared-L, RXAS-services and research-compiler inventory. Identify duplicated algorithms, obsolete paths, dependency reversals, unnecessary complexity and genuine correctness/lifecycle defects. Findings name exact source sites, valid triggers, owning repairs and relevant existing tests. State any unreviewed material explicitly. |
| **BLR-AC02 — independent review** | Separate advanced source reviews cover shared L, RXAS services and compilers; an independent second pass checks architecture and user documentation against the implementation and findings. Consolidate disagreements and distinguish confirmed defects, known limits and untested hypotheses. A passing test or native implementation is evidence, not the sole semantic oracle. |
| **BLR-AC03 — usable strategy choice** | Users can find and deliberately use supported retained/SSA analysis routes coherently, with the preferred default, actual API spelling, capability/precision differences, owner/budget rules and diagnostics explained. Identify missing implementation or qualification rather than documenting a proposed selector as delivered. Automatic selection stays unimplemented until separately selected and measured. |
| **BLR-AC04 — accurate architecture and clear guides** | Owning architecture describes actual packages, algorithms, dependencies and runtime boundaries. User guides teach supported tasks in plain, consistent language with accurate commands/examples and explicit limits. Remove superseded claims and duplicate accounts without losing lasting contracts; separate implemented services, research candidates and future products. |
| **BLR-AC05 — actionable closure scope** | Produce one consolidated review in conversation and fold durable defects/decisions into the owning plans. Give each material gap a minimal repair, owner and finite closure check; group common causes and avoid instruction-combination matrices. Preserve existing acceptance IDs and actual sanitizer obligations. |
| **BLR-AC06 — qualified reviewed baseline** | After the repair scope is selected, freeze coherent source, reconcile guides and execute the agreed component milestone checks. Cover supported generation/parsing, graph/fact/lifecycle/resource contracts, both advertised strategy routes and independent handwritten optimization targets, plus the research compilers' admitted profiles. Commit authorized paths with remaining limits explicit. No production replacement, wider language/platform qualification, publication or automatic sanitizer campaign is implied. |

| Stable step | Current status, dependency and decision boundary |
|---|---|
| **BLR-STEP01 — done** | Analysis-selection policy, component names/scope and review/acceptance boundaries are recorded and source-scope reviewed. No strategy API or heuristic implementation is selected. |
| **BLR-STEP02 — done** | Three advanced source reviews, complementary recognizer/tree/AST/flow coverage and independent architecture/user-guide passes cover the agreed component families and critical lifecycle paths; BLR-AC01–04. This is not exhaustive code proof or fresh functional qualification. No product edits or broad QA were performed. |
| **BLR-STEP03 — done** | Findings and finite owning closures are consolidated below; the opt-in installation decision is approved. Public API/ISA gates remain binding for later work. BLR-AC05 is complete; the selected implementation and qualification are closed under STEP04–05. |
| **BLR-STEP04 — done** | The selected F01–08 repairs and owning documentation reconciliation are implemented and independently source-reviewed under the existing owner/decision gates; BLR-AC01/03/04. Their functional, delivery and representative emission boundaries are qualified under STEP05. |
| **BLR-STEP05 — done** | The agreed shared-L/RXAS/compiler component checks, affected failure repairs/replays, owner/resource controls, representative emission, handwritten/runtime panels and fresh/repeated installed-only consumers qualify the reviewed local baseline and opt-in installation; BLR-AC06. The authorized local baseline retains the wider limits below. |

The approved baseline repair block is implemented, reviewed and functionally
qualified for this local component baseline and opt-in installation. The
unchanged 1M-work/64MiB limits and preferred `current` default remain. This closes
no SSA elapsed replacement gate, restarts no inliner, implements no future
assembler, and expands no compiler language or platform acceptance.

### Baseline closure items

These are completed owning repairs and their qualified boundaries, not a
review/run archive. The named maintained controls remain the closure oracles.

| Stable item | Completed closure and qualification boundary |
|---|---|
| **BLR-F01 — package-contract checker** | **Complete:** the independent inventory names all five analysis owners and their actual dependencies. The existing package-closure check qualifies exact selectors, foreign-import refusal and staged-image freshness. |
| **BLR-F02 — RXAS symbol identity** | **Complete:** shared `llrxas.symbolkey` folds only ASCII ordinary-symbol keys. Legacy allocation, typed construction/CFG, cleanup, relocation and diagnostic label indexes agree; folded duplicates are invalid module-wide. Existing legacy, CFG/input, cold-metadata relocation and native-output controls qualify authored record spelling and literal preservation. No ISA or global quoted-name rule changes. |
| **BLR-F03 — SSA census accounting** | **Complete:** the second record/action census is prepaid; repeated uncertain-binding register sweeps reuse the existing charged final pass. The target-SSA control qualifies repeated uncertainty, exact/one-short cumulative refusal and original/completed-result atomicity, with unchanged fact/alias rules and allowance. |
| **BLR-F04 — child syntax diagnostics** | **Complete:** file-loaded child syntax failure relays the existing located frontend diagnostic. `source-found-invalid-stops` qualifies selected child identity/location, SYNTAX/SIGNAL identity and terminal no-fallback behavior through the existing diagnostic/runtime owners. |
| **BLR-F05 — introductory string grammar** | **Complete:** lessons 01–09 and the tutorial group quote/CR/LF as one excluded set. The existing lesson controls qualify the multiline-string rejection; established set-operator precedence is unchanged. |
| **BLR-F06 — owning guides and architecture** | **Complete for the reviewed component scope:** package/SSA ownership, structural extension controls, C/G and metadata boundaries, generator worker/reuse commands and diagnostic behavior are reconciled and checked. The public recipe documents current/SSA choice, preferred current default, no silent retry, compatibility aliases and separate compiler IR optimization. No new strategy API or heuristic is introduced. |
| **BLR-F07 — optional target delivery** | **Complete for the selected local installation:** `CREXX_BUILD_TARGET_IO=ON` includes both target images in normal build, `stage-product` and installation, with existing dependency/helper closure. Fresh/repeated installation into a space-containing prefix and installed-only compile/assemble/link/run qualify both cleanup engines against the independent hand target and unfiltered emitted runtime. Default minimal parser dependencies are unchanged; wider platforms remain separate. |
| **BLR-F08 — COMMAND TRACE scope** | **Complete:** normal and abrupt COMMAND entry's reproduced shared TRACE mode/format leakage is repaired by saving enclosing state before runtime owner creation and restoring it after teardown. Existing COMMAND controls qualify both exits while preserving the primary condition and first cleanup condition. This changes no VM policy or TRACE algorithm. |

Do not turn unclear foreign captured-value premises into a new blanket gate.
Trusted adapters own semantic recipes, and immutable values can have legitimate
cross-function uses; an unpromised refusal is not a demonstrated core defect.
The retained point-flow modes share one solver with distinct documented duties;
neither that solver nor the generic/persistent SSA services is obsolete merely
because an alternative exists.

### Implemented baseline repair contract

F01 keeps an independent explicit five-member analysis inventory in the package
checker and preserves exact selectors, source-import isolation and staged-image
freshness checks. F03 prepays the second inventory's record/action traversals
through the existing cumulative ledger. An uncertain binding sets its function's
existing top marker; the already charged final register pass applies rebound
before state construction, replacing the redundant per-instruction register
sweep. No fact, alias rule, public API, layout or default allowance changes.
The existing target-SSA fixture checks exact/one-short refusal and unchanged
source/previous results for repeated uncertainty. F05 groups quote/CR/LF as the
single excluded set in lessons 01–09 and the tutorial, with one multiline-string
negative in the existing lesson panel; set precedence remains unchanged.
F06 reconciles current package/SSA, structural-control, worker/reuse and
diagnostic contracts in the existing shared-L guides, preserving public
compatibility aliases and the separate retained/SSA duties. The coordinator
owns builds and finite affected checks; those selected functional, resource,
emission and delivery boundaries are now qualified under STEP05.

F02 shares the low RXAS owner's ASCII-only symbol key across the label consumers;
identity relocation preserves each original record's spelling. F07 opts the target
and I/O images into normal build and the existing installed-product dependency
owner only when requested. Its installed-only client imports and links solely
from the installed prefix, with no nested build or build-tree fallback. The
independent hand comparison excludes only zero-width ordinary label definitions;
headers, executable instructions and other metadata remain exact. Unfiltered
rendered output is assembled and run for each engine. Reused native SIGNAL
payload checks follow the owning positive fixture; terminal invalid operands
retain their separate VM controls. F04 uses the existing located diagnostic
owner. F08 restores the shared TRACE controller
after both dynamic and host owners close, without masking an existing condition.
Compiled assignment TRACE events follow the successful store before its existing
arm-local cleanup, preventing an unexecuted predecessor's observation at a join
without adding an executable checkpoint.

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
| BASEL-STEP06 | **Done for the reviewed functional baseline:** stopped-inliner build/test registrations are absent, independent owners and the opt-in assessment remain, configuration/inventory is clean, and source/emission/guides plus bounded traffic findings are reconciled for the baseline commit; BASEL-AC01–05. This is not whole-compiler/platform/release or production-performance qualification. |

## Remaining cost: current decision

**OPT-CF03 is met for the retained fixed Release panel.** The same retained
bytecode preserves its outcomes and charged work/bytes across compatible
profiling-off Debug/Release B VMs; larger Debug cases remain above the inherited
subsecond engineering target. This is bounded research evidence, not general
optimizer readiness or a production-performance verdict.

**SSA-AC06 is not met.** Native-derived SSA passes the named functional/work
checks but remains slower than `current` on the same repaired shared core.
Keep `current` as the preferred default. The native translation and checked
metadata-read increment are complete; neither opens a further tuning queue,
broader QA or default enablement. COST-STEP23 remains withdrawn. The BLR review
and its explicit closure ledger above are the newly selected work.

Counters, copied bytes and action/row visits are not exclusive CPU shares.
Preparation, cleanup, rendering and instrumentation are distinct costs. Native
struct access and L bytecode/owned-value overhead differ; the matched kernel
establishes algorithm correspondence, not an equivalent whole-pipeline language
ratio. Remaining CPU attribution is incomplete. The separate, unselected
[`VM-FINALIZER-SCAN-01`](../../../performance/ROADMAP.md#candidate-detail-and-deferred-ideas)
owns any proposed VM scan change.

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

The shared `llirssa.graph` def/use overlay and `llirssa.persistent` native-derived
state/storage/component kernel are separate implemented capabilities. Typed-IR
`llirssair.analysis` and `persistentanalysis` supply their own core-IR premises;
`llrxasssa` supplies RXAS captures, bindings, components/flags and real edge
phases. The core no-phi IR and wire format remain unchanged. Retained target
full/scoped/projected fact modes share their existing point solver; contracts
mode supplies structural facts without point solving. Their distinct duties
remain, and none is obsolete merely because an alternative exists.
The [IR reference](../../../langtools/doc/ir-design.md#optional-analysis-and-proof-services)
owns shared algorithms/APIs; the
[RXAS reference](../../../langtools/doc/rxas-design.md#shared-typed-target-analysis)
owns target transfer, fact, use and cleanup contracts.

Cleanup's existing final argument is `engine='current'` or `'ssa'`. Forced SSA
constructs that provider when point facts are needed; it does not retry with
the current point solver after refusal. Requests needing no point facts may
construct neither provider. Shared structural contracts/ownership inventories
and retained whole-COPY consumer duties are not point-state fallback. Refusal
returns the original validated module atomically. A caller may deliberately
select a compatible API/producer before construction; no automatic coverage
router, retry policy or cross-producer fact transfer is implemented.

The result has no actual-engine field. `OPTCONF_ENGINE` echoes the requested
engine; positive SSA observer counters can witness use, while missing/truncated
rows cannot prove non-use. Complete producer reporting is not a delivered
selection service. Compiler `optimise=0/1` independently selects shared IR
transforms; it does not select target cleanup's producer. Future automatic
selection/fallback remains subject to the accepted policy above and the same
remaining cumulative allowance.

The native translation freezes ordered ENTRY/TRANSFER/JOIN updates, then resolves
requested storage/component caches with correlated join inputs, provisional
cycle phis and old-plus-UNKNOWN may writes. COPY-result provenance is distinct
from source equality; direct uses and PHI dependents feed the native directed
COPY/PHI proof and unique-base duty. Requested endpoint/component/flag/support
facts close before sealing; unrequested facts stay explicitly unavailable.
Ordered capture offsets retain intermediate overflow. Opaque symbolic identity
never proves constant value, presence, availability or resource absence.

Pointer aliases remain independent of descriptor/retirement closure. Calls
preserve private roots only outside actual/window/result/alias support;
intrinsic address uncertainty cannot inherit call-only exclusions. Canonical
bytes-snapshot output omits only live-value observation, retaining execution,
control, invalidation and output. Real cold/foreign/handler effects and
before/partial/after states remain conservative. Shared pure reducers retain
flag, context, resource and callback meaning; there is no private opcode
interpreter, old projected solve or action/key fixed-point resolver on SSA.

The checked metadata increment shares one `llir.arena.attribute` decoder and
fresh target-record reads, preserving each view's owner/error/range policy.
Immutable instruction-header hoists add no cache lease or unchecked authority.
The exact owner/revision and one cumulative 1M-work/64MiB contract apply to
construction, support, queries and publication; BLR-F03 records the qualified
census-accounting repair. Logical bytes are not VM heap/RSS. Public/callback
checks remain distinct from pure internal quota tightening.

The maintained generic/IR, target fact/COPY/capture/edge and common native/L kernel
controls establish their stated functional boundaries. All seven unchanged
handwritten structural/atomic targets and 21 original/hand/generated executions
pass; both large cases meet the charged-work reduction. The elapsed integration
gate remains open. These selected checks do not qualify broader replacement,
platforms, a native VM/frontend change, new ISA/ABI, B/G features or an assembler.

| Stable criterion | Observable acceptance |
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
| SSA-STEP03 | **Work/functional screen passes; elapsed gate not met:** all seven unchanged structural/atomic targets complete under 1M work/64MiB, including both large cases with the required charged-work reduction. Inclusive elapsed remains worse than the retained producer. The selected matched Release comparison is complete and misses the elapsed criterion; broader QA and default replacement remain open. |
| SSA-STEP04 | **Default retained; native translation separately selected:** no pipeline enablement or automatic optimization queue. Reviewed WIP/source checkpoints preserve progress and the pre-sparse baseline without qualifying either the integration or a default change. Existing acceptance criteria and independent outcomes remain unchanged. |
| SSA-STEP05 | **Bounded repair and selected checks complete; integration unqualified:** the exact callback witness, canonical byte-snapshot observation repair, incoming-edge cursor, pure internal quota update and cold/borrowed scratch changes are reviewed and built. Generic/typed-IR, RXAS fact/COPY/preclear/child-mutation/edge controls and all 21 original/hand/generated executions pass. Passive ON/OFF decisions, work/bytes and output agree; held aggregate counters are retained, while event details may truncate and do not establish a complete trace. Representative emission matches the independent hand instructions, with only the retained allocator's loop register hole. The failed early gate remains open; the separately approved native translation belongs to STEP06. |
| SSA-STEP06 | **Implemented and named functional checks closed:** shared native persistent-delta/cache/phi resolution and COPY/PHI proof walks, actual IR/RXAS consumers, direct-use/PHI-dependent index and unique-base M05 duty replace the private action/key solver. Common native/L kernel controls, generic/IR/RXAS controls, all seven hand/atomic cases, 21 runtimes and selected byte-exact checks pass. The early elapsed gate remains open. |
| SSA-STEP07 | **Implemented; selected functional qualification complete:** one checked shared attribute decoder, fresh checked target-record scalar/header reads and immutable RXAS function/opcode/domain hoists remove the demonstrated metadata amplification. Owner/error/range/schema semantics, effects and scan fees are unchanged. Selected IR/target owner controls, both producers' seven/21 panels, byte-exact comparisons and representative emission checks pass. The matched Release comparison improves SSA elapsed but still misses the gate against `current` on the same repaired core. Broader QA/default replacement remain open; no further patch queue is selected. |

The 25% thresholds are approved research decision gates, not predicted gains,
a 2x promise or a formal production benchmark campaign. Any newly authorized
qualification comparison retains one warm-up and three serial alternating
recorded pairs on the same profiling-off Release B VM, seven inputs and
compatible producer/runtime closure. Public cleanup timing includes returned
status/owner validity, all preparation, queries and internal rendering. Parsing,
independent diagnostics, outer rendering and observer collection stay separate.
An additional unchanged bounded block is allowed only when noise straddles the
gate. No omitted preparation, warm-up solve, fee reduction or enlarged allowance
may manufacture acceptance; broader QA follows a met early gate, not a miss.
That sequence governs SSA replacement/performance qualification. The separately
selected BLR work qualifies advertised functionality and opt-in delivery while
keeping SSA-AC06 open; it does not require SSA to replace the preferred engine.

<a id="cost-step24--vm-build-mode-comparison-and-ssa-assessment-complete"></a>
<a id="cost-step23--withdrawn-and-closed-by-user"></a>
<a id="cost-step22--qualified-bounded-increment-tuning-round-finished"></a>

### Completed cost steps and dispositions

These statuses retain the bounded owning qualification and explicit withdrawals;
they are not a run diary or authority to resume tuning. Detailed lasting API
contracts belong in the linked IR/RXAS references.

| Stable step | Current disposition and boundary |
|---|---|
| COST-STEP01 | **Done:** causal dimensions/materialization ledger; counts are not CPU shares. |
| COST-STEP02 | **Done; port on hold:** immutable catalogue counterfactual; no retained port/cache. |
| COST-STEP03 | **Diagnostic done; superseded by STEP18:** preserve sink APIs through qualified lazy materialization. |
| COST-STEP04 | **Withdrawn:** execution-input reuse lacked practical benefit; no retained candidate API. |
| COST-STEP05 | **Done:** bounded phase attribution; different rendered generations have different owners. |
| COST-STEP06 | **Done:** easy equality traced to an impossible physical-RET local continuation. |
| COST-STEP07 | **Qualified:** native execution-continuation integration retains real handlers, ABI/COPY/lifetime and independent outcomes. |
| COST-STEP08 | **Withdrawn:** context-demand reduction gave no useful elapsed gain; added precision/API claims removed. |
| COST-STEP09 | **Qualified:** omit unrequested flag preflight only after applicability and mandatory publication. |
| COST-STEP10 | **Done:** ABI execution/publication and replay attribution; no new query framework or helper CPU ranking. |
| COST-STEP11 | **Qualified:** contiguous append-only ordinal lookup; interleaved drafts retain linked order. |
| COST-STEP12 | **Review done:** retain RPO/pending scheduling and distinct semantic domains; STEP13 implements the selected audit. |
| COST-STEP13 | **Qualified:** compact ordered flag masks retain per-bit facts, captures, custom effects and independent owner/hand controls. |
| COST-STEP14 | **Research done; implementation unselected:** resumption and cross-revision repair need explicit state, versions, mapping and retraction. |
| COST-STEP15 | **Qualified work reduction; elapsed neutral:** CALL/result-demand gates follow mandatory observations; full/scoped/custom duties remain. |
| COST-STEP16 | **Attribution done:** unused final certificates identified; STEP18 owns lifecycle repair. |
| COST-STEP17 | **Qualified:** canonical producer frontiers avoid impossible metadata scans while preserving custom effects and callback uncertainty. |
| COST-STEP18 | **Qualified:** one executor/materializer serves lazy projected ABI/path and separate partial-entry witnesses; full/scoped/custom/contracts retain their contract and cumulative refusal. |
| COST-STEP19 | **Qualified:** immutable successor preparation/empty-row gates preserve nonempty liveness equations, pinning, ownership and scratch refusal. |
| COST-STEP20 | **Qualified:** settle/cap actual query and owner handoffs, including zero-delta and W/W-1 refusal; no proof authority or fee reset. |
| COST-STEP21 | **Qualified:** exact-key domain/coverage indexes preserve IDs, conflicts, custom selectors and metered storage; elapsed gain is modest. |
| COST-STEP22 | **Qualified bounded increment; tuning round finished:** shared schema-name routing simplification preserves work/bytes/output; no wider efficiency claim. |
| COST-STEP23 | **Withdrawn and closed by user:** bulk-read candidate missed its material gate and was removed; no retained API, prototype qualification or follow-up obligation. |
| COST-STEP24 | **Comparison and assessment complete:** unchanged retained bytecode preserves seven hand/atomic and 21 runtime outcomes in both B VM builds; fixed Release cost criterion met, larger Debug cases above it. SSA approval is separate. |

## Separate ordinary optimization confidence panel

This assessment did not resume inlining. The maintained Level B driver uses the
public cleanup API against isolated prepared SDKs. CP01 is withdrawn. Retained and SSA assessments use the
same seven fixed cases and independent oracles: easy constant/flag/dead-branch
work and an alias/copy loop with a retained call, plus its genuine modification counterexample,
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

- **Current closure:** BLR-F01–08 and STEP05 complete the reviewed local
  component baseline and opt-in installation. This does not extend the stated
  compiler profiles, wider platform acceptance or production replacement scope.
- **Performance:** OPT-CF03 is met only for the retained fixed Release panel;
  SSA-AC06 remains unmet. No automatic tuning queue, general scaling result or
  production verdict follows. Remaining call/copy traffic is not fully CPU-attributed.
- **Semantic boundaries:** preserve active/base/entry/slot identities,
  components/flags, reference/native payload and physical layout separately.
  Unknown is not absent, dirty or a definite kill. Real handlers, metadata/TRACE,
  packed windows, COPY hooks, retirement and transactional clears remain duties.
- **Checked ownership:** qualified read and publication simplifications retain
  initial validation, cached errors, exact revisions, stale/copied-owner refusal
  and full public checks. UNKNOWN512 remains dependency top, not a sixth setting.
- **Unselected work:** coarser demand/witnesses, representation changes and
  function/SCC decomposition are hypotheses. Generic liveness still uses a
  total-blocks by total-domains lattice. Workers own separate VMs; any future
  parallel/resumable analysis needs exact versions, deterministic publication
  and one enclosing allowance. No such analysis scheduler or cross-revision
  repair API is implemented. Logical bytes never bound aggregate worker RSS.

Preserved research references inform those unselected questions, not a port
commission: [pruned SSA](https://pp.ipd.kit.edu/uploads/publikationen/braun13cc.pdf),
[MemorySSA](https://llvm.org/docs/MemorySSA.html#use-and-def-optimization),
[GCC alias analysis](https://gcc.gnu.org/onlinedocs/gccint/Alias-analysis.html),
[demand assumptions](https://research.cs.wisc.edu/wpis/papers/fse95a.pdf),
[MLIR state erasure](https://mlir.llvm.org/doxygen/classmlir_1_1DataFlowSolver.html),
[LLVM invalidation](https://llvm.org/docs/NewPassManager.html#implementing-analysis-invalidation),
[incremental repair](https://www.cse.iitm.ac.in/~krishna/preprints/oopsla25/oopsla25.pdf),
[unfinished propagation](https://www.cs.wustl.edu/~cytron/531Pages/f11/Resources/Papers/cprop.pdf#page=16),
[ThinLTO](https://clang.llvm.org/docs/ThinLTO.html),
[analysis ownership](https://llvm.org/docs/NewPassManager.html#using-analyses),
and [MLIR pass management](https://mlir.llvm.org/docs/PassManagement/).

No raw timing tables, run reports, traces or result archives belong in this plan.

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
1 cheap local cleanup, 2 ordinary procedure analysis and optimization,
and 3 maximum optimization where slower analysis is acceptable. Analysis strategy
remains an explicit separate choice; a higher level need not imply SSA. These numbers
are illustrative, not a CLI/level contract or a claim of native coverage.
Exact mapping, defaults and any higher maximum-level budgets need a later
decision; they cannot change this SSA comparison's 1M/64MiB allowance.

**Application selection** follows the
[accepted strategy direction](#coherent-level-l-baseline-review): explicit
user/application choice, retained point-flow preferred, and later measured
automatic policies. An optimization level supplies defaults and required facts,
not permission to switch a forced strategy or mix producer identities. Supported
capabilities and cumulative limits govern any selection/fallback; no engine or
heuristic is implemented by this planning decision. The forced SSA comparison
keeps its independent outcomes and failed replacement gate. Current L-versus-L
evidence establishes no native-C memory/speed advantage. Historical memory
motivations remain unverified here; future scaling measurements must separate
declared logical bytes from physical heap/RSS.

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
