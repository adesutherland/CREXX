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
| BASEL-AC03 — causal ordinary-optimizer diagnosis | Explain easy BEQ and ordinary cleanup cost from actual input/site -> catalogue/effect/proof rule -> facts/state/repetition/copies -> required edit. Distinguish logical work, elapsed time, preparation and overlapping inclusive costs; state remaining evidence gaps. **Bounded diagnosis/report complete for missed control reconsideration and repeated warm checked reads. The post-repair comparison confirms their reduction; remaining multi-second cost is not fully CPU-attributed.** |
| BASEL-AC04 — confirmed defects repaired | Restore the independent easy hand target and address demonstrated tiny-case cost at shared owners, preserving real control/handler/COPY/binding/lifetime duties, unknown and default resource limits. No speculative scope expansion or workaround that merely returns keep. **Selected repairs are functionally qualified by hand/runtime/idempotence and retained owners. The subsecond engineering target remains unmet under OPT-CF03.** |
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

## Active remaining-cost diagnosis

The qualified functional baseline stays complete; OPT-CF03 remains open.
The selected follow-on investigates remaining shared Level L cost, not inlining.
Work stays 1M and ordinary memory limits/hand targets remain unchanged.

- **COST-AC01 — structural causal attribution:** reconcile one cleanup's stages,
  profile/flow construction, CFG/root/domain/cell dimensions, solve/replay/freeze/
  query iterations and RET modes/ABI rows with its accessor/parser traffic.
  Explain each demand's necessity for the actual edits, including unused families
  or repeated work. Leaf frequency and instrumented self time are not a root cause
  or ordinary CPU share.
- **COST-AC02 — bounded decision:** explain the dominant remaining rule chain on
  the existing 11-instruction cleanup-only case or smallest loop case. State
  invalidation/ownership duties, a weakest shared repair and unchanged hand target,
  or the precise evidence gap. No speculative product edit or exhaustive matrix.
- **COST-STEP01 — bounded ledger complete:** checked record/profile composition,
  repeated point generations and unused boundary publication explain the measured
  amplification; they do not assign exclusive ordinary CPU shares. Use that
  source/counter chain and its remaining gaps to select each counterfactual.
  This adds no proof engine, public authority, ISA or metadata framework.
- **COST-AC03 / COST-STEP02 — completed partial counterfactual, port on hold:** an isolated
  generated catalogue with immutable field/ABI byte spans was compared with the
  textual decoder on the same easy input, ordinary timers and independent hand
  target. It keeps native metadata, fingerprint, accessor answers/errors and
  ownership unchanged; shared constants add space but no runtime cache/predecode.
  Validate ASCII producer boundaries, invalid/padded-mode queries and emitted
  target-sized copies. Reuse prepared tools/consumers; do not regenerate the main
  native chain. The same-input comparison demonstrates a limited parsing cost
  contribution, not the structural cause. Catalogue and generic-getter ports stay
  on hold; COST-STEP04 records the separate execution-input evaluation below.
- **COST-STEP03 — completed diagnostic, production change unselected:** an isolated flow artifact
  omits only frozen terminal/unwind sink ABI suffix construction/publication.
  Keep fixed-point control, normal certificates, exceptional witness replay and
  observation/entry/capture facts, with the same class deduplication. The existing
  easy cleanup has no edge-ABI consumer; its hand/runtime, idempotence and atomic
  result stay unchanged under 1M. The comparison finds a limited contribution,
  not the million-frame cause or an order-of-magnitude improvement. Missing
  advanced edge certificates are diagnostic-only, never a weakened shipped API.
  Production lazy-query lifecycle design remains unselected pending review.
- **COST-AC04 / COST-STEP04 — negative evaluation complete; withdrawn:** a
  private, exact-profile static input reused normalized operation/action/reference/
  domain data in the existing dynamic executor. The same easy hand/runtime,
  atomicity and idempotence controls passed under 1M, with unchanged demand, ABI
  and catalogue. Some profile validation traffic fell, but most checked record/IR
  transactions remained; preparation increased work/storage without convincing
  elapsed benefit. The candidate source is withdrawn, not a retained API or
  qualified optimization. No broader QA, cache tuning or getter rewrite follows.
- **COST-STEP05 — bounded ordinary wall-time attribution complete:** the
  isolated coarse `MTIME` partition reconciles with the cleanup-only outer timer
  under unchanged work/bytes/status. Most elapsed time belongs to the three fact
  generations: two projected requests (preparation, solve, freeze and settlement),
  plus roots/profile, CFG and structural-inventory construction. The final
  structural-only generation still has material cost. These are different
  rendered owners, not demonstrated duplicate evaluation of one owner. Keep
  parent/child intervals separate; neither this partition nor transaction counts
  assign exclusive CPU cost to individual getters or VM primitives. The specific
  whole-contract/schema-copy hypothesis in generic `opview.attribute` is rejected
  by emitted borrows. Baseline source remains unchanged; no timing API, next
  cache/getter change, precision repair or further run is selected by this result.
- **COST-STEP06 — first-loss diagnosis complete:** integer 42 survives `SETTP`
  and the flag branch. A feasible modeled callback SKIP from the false arm's
  physical `RET` reaches the later equality label with cleared bindings and
  contaminates its known incoming state. The native execution signal contract
  forbids local SKIP/HANDLER after physical return; this is missing canonical
  contract integration, not a scalar/flag coupling duty or need for a new solver.
- **COST-AC05 / COST-STEP07 — owned repair qualification complete:** generated
  `executioncontinuations` exposes the existing
  native execution contract, preserving intrinsic `continuations` and all prior
  column identities. Named mask selectors retain native values; invalid execution
  opcodes conservatively return ALL. Canonical CFG staging threads the actual producer's
  mask: intrinsic, callback/execution, or independent ambient ALL. Filter only its
  matching continuation class, distinguishing unknown local-handler destinations
  from outward boundaries. Preserve normal and authored operational edges,
  intrinsic terminal self-errors, real local handlers, nonterminal callbacks,
  outward exits, ABI/COPY/lifetime facts and unchanged resource allowances.
  Do not introduce a RET opcode list, branch solver, metadata cache or VM change.
  The original easy integer/binding facts are now known at the equality point;
  the forbidden physical-RET local continuation is absent while the flag branch's
  normal and independent ambient paths remain. Its unchanged 1M cleanup reaches
  the independent hand target, with runtime, atomicity and idempotence controls
  passing. The ordinary checkpoint improves, but does not establish the dominant
  remaining CPU cost or a general efficiency claim. The affected signal, flow,
  scope, context-restoration, proof-observer and normalization owners plus generator
  scratch controls pass on the frozen change. The matched observer/source view
  shows that this easy case avoids the former final structural-only refresh,
  with unchanged selected domains; it does not directly count profile constructors
  or assign CPU shares. Broader acceptance and OPT-CF03 remain open.
- **COST-STEP08 — negative counterfactual complete; withdrawn:** raw CALL,
  ITOS and SAY context-effect masks seed context values unused by the hard
  loop's integer/resource edits. An isolated typed-dependency closure removed
  that demand while preserving the independent hand/runtime/atomicity panel
  and actual GET dependency. Matched observer and ordinary runs confirm reduced
  domains/stores, unchanged solve repetition and no useful elapsed gain.
  Context demand is not the dominant remaining cost. Withdraw the candidate,
  added precision test and API claim together; existing projected unknowns are
  permitted and no independent consumer requires that extension. The baseline
  and 1M/64MiB limits remain unchanged; OPT-CF03 remains open.
- **COST-STEP09 — selected repair and qualification complete:**
  native may-write flags expand into canonical `flagwrite` actions whose omitted
  projected facts still incurred common reference/mask preflight without a
  subsequent write. A task-local original-baseline trace separates publication,
  preflight and write calls, with unchanged status/work/output. Its first
  settlement excludes later lazy queries; counts and coarse phase clocks do not
  assign individual CPU shares. The reviewed repair checks an explicit omitted
  flag domain after applicability and required publication, before common
  preflight. It charges the actual predicate and skips only unneeded work.
  Existing typed event validation owns the flag-domain guarantee. Requested
  flags, full/scoped analysis, other actions, domain-zero/whole, unknown and
  callback/capture/handler/resource/ABI duties remain unchanged. Matched ordinary
  loop checkpoints show a modest useful gain with unchanged hand shape, output
  and storage; multi-second cost and OPT-CF03 remain open. The affected flow,
  scope, context-restoration and proof-observer owners pass, as do the complete
  existing seven-case hand/runtime/atomicity panel, its original/hand/optimized
  executions and easy idempotence control. Observer off/on work, storage and
  output agree; bounded event history remains incomplete.
  Source and representative RXAS review are complete. This qualifies the selected
  shared repair, not broader compiler/platform/release or efficiency acceptance.
- **COST-STEP10 — bounded attribution complete:** a current-baseline task-local
  probe partitions disjoint outer normal/exceptional replay, explicit ABI
  execute/publication, class-key and entry-tail intervals, with residual freeze
  control. Explicit ABI execution is material; class-key work and the entry tail
  do not explain the observed freeze cost. Replay includes its internal ABI work,
  never added again as a nested interval. Work, storage and hand output match;
  first-settlement output excludes later queries. This does not attribute every
  CPU cost or select a lazy ABI/query framework.
- **COST-STEP11 — selected repair and qualification complete:** `actionat` and
  `referenceat` restarted their per-operation chains for every ordinal, making a
  sequential scan quadratic. Existing append-only unique increasing row IDs,
  first/last IDs and count are the weakest sufficient fact: a span whose
  cardinality equals count contains the complete ordered range. After unchanged
  owner/ordinal checks, use direct offset lookup for that range and preserve
  the existing linked walk for interleaved streams. Canonical construction
  completes one operation at a time; independent drafts keep arbitrary append
  interleaving. Add no field, cache, index, API, solver or fee/accounting change.
  The compact structural owner regression distinguishes contiguous and
  interleaved references/actions, including address appends, random/reverse
  access, invalid ordinals and a distinct valid replacement graph. Source and
  representative RXAS review confirm scalar arithmetic and rebuilt facades
  reached by cached consumers, without whole-owner copies. Ordinary loop
  checkpoints preserve work, storage and hand output, with only a small
  incidental elapsed difference; the removed linked hops were not separately
  billed. Five affected owners pass, as do the complete existing seven-case
  original/hand/optimized runtime and atomicity panel and easy idempotence control.
  Observer off/on work, storage and output agree; bounded event history remains
  incomplete. This qualifies the selected shared repair, not broader compiler,
  platform or release scope. Wider efficiency and OPT-CF03 remain open.
- **COST-STEP12 — independent review complete; selected audit implemented in STEP13:**
  retain RPO/pending worklists, unchanged-input checks, immutable checkpoints,
  exact-owner invalidation and the separation of alias, component, lifetime and
  COPY duties. The small pass count supplies no iteration/path-explosion
  diagnosis; no SSA, new solver or allowance increase is selected. Retain
  qualified small repairs and withdraw complex neutral prototypes.
  The review identified all-operation `quiet` prewarming (cached once per
  operation/generation, not repeatedly per pass), late branch/dead/coalesce
  gates, and eager canonical per-bit flag actions. STEP13 completes the selected
  demand-frontier/compact-effect increment with per-bit facts, captures, phase,
  provenance and checked consumer identities preserved; generic `status` is not
  its substitute. Forward/aliases/permutations already had structural gates.
  Remaining supporting opportunities are explicit and **unselected**: a normal
  ABI callback decision is required, while non-ABI `actionplan` still materializes
  all applicable instruction actions for one predicate. Separate any optional
  detailed witness under the same semantics owner, never a private fast solver.
  Repeated `refreg`/`refstorage`/linear-register rediscovery may use one checked
  ID resolver, and `callreturn` can avoid scanning omitted domains before late
  filtering; neither calls for a cache. Root/family projection remains a union,
  without CP01 exact-pair reconstruction or a claim of minimum demand.
  Freeze bounds the possible whole-cleanup saving, not CPU dominance; ABI array
  COPY physical cost remains unknown. Class-key and entry-tail work are not
  priorities. The comparison basis is [MemorySSA optional use/def optimization](https://llvm.org/docs/MemorySSA.html#use-and-def-optimization)
  and [precision costs](https://llvm.org/docs/MemorySSA.html#precision),
  [KnownBits masks](https://llvm.org/doxygen/KnownBits_8h_source.html) as an example,
  not a Rexx substitution, [GCC's coarse memory SSA and alias oracle](https://gcc.gnu.org/onlinedocs/gccint/Alias-analysis.html),
  and [finite/distributive demand-analysis assumptions](https://research.cs.wisc.edu/wpis/papers/fse95a.pdf),
  which do not guarantee that demand is faster. Independent hand/negative controls
  and 1M/64MiB remain; OPT-CF03 is open and general inlining remains closed under
  its existing reconsideration threshold. STEP14 records the separate incremental
  and responsiveness review without selecting another implementation.
- **COST-AC07 — compact operational work, qualification complete:** the approved
  increment must reduce constructed canonical flag actions and unnecessary proof
  products/traversal before improving remaining work. Keep per-bit abstract
  facts, independent unknown value identity/provenance, weak writes, captures,
  ordering/path/phase/certainty, exact owners and custom single-domain events.
  Ordinary 1M/64MiB, handwritten output/runtime/atomicity and negative controls
  stay unchanged; changed accounting alone is not acceptance. Qualify the
  coherent target consumer closure and compare ordinary before/after elapsed.
  **Complete for this increment:** actual action construction/traversal is reduced,
  the selected target/hand/runtime/resource controls pass and ordinary observations
  improve; the wider efficiency target remains open.
- **COST-STEP13 — compact masked implementation reviewed and qualified:**
  Canonical flag read/observe/write runs now use one real typed masked action
  at their existing ordered position, sharing subject/source/path/phase/certainty.
  Preserve canonical bit-domain IDs and actual earlier-capture links; action IDs
  remain opaque profile-local identities. A native affected mask and literal
  known-one mask select individual existing flag cells, including zero bits;
  per-domain value/provenance generation keeps unknown bits independent. Masked
  selectors address only validated canonical flag-bit domains, never arbitrary
  custom domains or whole components. Existing custom singleton/status events
  retain their semantics; there are no virtual per-bit action views.
  Flow execution/publication/access/ABI barriers, summaries/contracts/
  discardability, remap correspondence and cleanup consumers are migrated together. The
  cleanup demand frontier keeps the current root/family projection, warms only
  real eligible whole-scalar kills before access allowance construction, and
  places existing structural gates before optional quiet proofs. This selects
  neither a second solver/cache/index nor a new state abstraction/native ISA.
  Checkpoint: the observable duty is the same independent loop/modified-carrier
  hand target and preserved callbacks/COPY/binding/lifetime/error controls; the
  weakest fact is one homogeneous typed flag operation over canonical bit cells.
  Exclude fee-only savings, larger quotas, opcode permission lists, CP01/pair
  reconstruction, general inlining and unrelated native changes. The concrete
  shared contract, coherent source/independent fixtures and representative RXAS
  are reviewed. The owning SDK/client closure is warning-free; all 28 target
  owners and the affected local-fix replay pass. Seven hand cases retain
  byte-identical optimized RXAS and all 21 original/hand/optimized executions
  pass under unchanged limits. Ordinary observations improve; matched observer
  off/on work, bytes, shape, atomicity and output agree. Bounded history remains
  truncated, so it supplies no complete-trace or CPU-share claim. This completes
  the compact increment, not wider efficiency, compiler/platform/release or
  stopped-inliner acceptance; OPT-CF03 remains open.

- **COST-STEP14 — incremental/time-bounded review complete; implementation unselected:**
  existing changed-block queues, immutable checkpoints and lazy query reuse work
  within one exact owner; exhaustion publishes no proof and a later ordinary
  request is fresh. The passive observer is neither continuation nor proof cache.
  Next classify remaining cost as repeated same-owner demand, changed-owner
  repair or responsiveness. Demand/representation/materialization can reduce
  total work; yielding alone cannot. A future same-owner work-quantum API would
  retain phase/queue/cursor/capture/ABI/in-flight state, cumulative 1M/64MiB and
  explicit pending distinct from limit; unfinished facts grant no permission.
  Clock deadlines remain cooperative unless atomic transfer work is bounded.
  If that separate API is selected later, start with existing generic liveness'
  small finite queue, not the full target flow. Cross-render repair requires
  explicit old/new identity/effect mapping plus insertion/deletion/SCC invalidation,
  never rebinding old facts to a fresh owner. Compare [MLIR state erasure](https://mlir.llvm.org/doxygen/classmlir_1_1DataFlowSolver.html),
  [LLVM update/invalidation](https://llvm.org/docs/NewPassManager.html#implementing-analysis-invalidation),
  [finite-height monotone incremental repair](https://www.cse.iitm.ac.in/~krishna/preprints/oopsla25/oopsla25.pdf)
  and [unfinished optimistic propagation](https://www.cs.wustl.edu/~cytron/531Pages/f11/Resources/Papers/cprop.pdf#page=16).
  Applying incremental repair requires proving this layer's combined lattice and
  edge-retraction assumptions; the small existing pass count selects no new solver.
  No continuation API or incremental implementation belongs to STEP13's freeze.

- **COST-STEP15 — CALL consumer frontier reviewed and qualified as work reduction:**
  a fresh smallest-loop observer pair and bounded task-local CALL/resolver probe
  reconcile completed work. Both projected generations perform their entire
  scalar return-domain/RET walk for an omitted result storage; native call,
  intrinsic/borrowed observations and global effects remain real duties. Non-CALL
  transfers also enter `callreturn` and copy state before its metadata guard.
  Structural copy widths and resolver comparisons are not physical CPU shares.
  The selected coherent repair moves physical `catalog.callinvokes` admission to
  the transfer caller for every profile, and gates optional projected result
  storage/domains only after mandatory invocation/borrowed-observation work.
  Keep selected-result RET policy/normalization/invalidation checks and full/
  scoped/custom nonprojected behavior. Meter actual added predicates and remove
  only skipped work; preserve post-call capacity/ABI processing. No resolver
  redesign or actionplan machinery is selected in this increment.
  Checkpoint: edit the shared CALL-result demand frontier; observable duty is
  unchanged independent loop/modified-carrier output/shape plus callback/COPY/
  binding/lifetime/handler/error/exact-owner behavior; weakest fact is that the
  projected owner does not request this exact result storage/domain. Exclude
  new caches/solvers, cross-owner reuse, exhaustive routes, private exact-pair
  work, native/inliner changes and allowance increases. Keep 1M/64MiB and the
  existing handwritten panel. The retained return owner now independently checks
  requested projected I7 and omitted string/flag facts. Source and representative
  RXAS are reviewed; warning-free flow/scope owners, seven hand cases, all 21
  original/hand/optimized executions and idempotence pass. Optimized RXAS stays
  byte-identical; matched observer off/on work, bytes, status and output agree.
  Actual discarded return-domain work is removed and logical work falls, but
  ordinary hard-case elapsed is neutral: this is not a speed improvement or CPU
  dominance claim. Resolver rediscovery and actionplan materialization remain
  named, unselected opportunities; wider cost and OPT-CF03 remain open.

- **COST-STEP16 — sparse elapsed attribution complete:**
  bounded MTIME cleanup/flow clones in observer-off mode preserve work, bytes
  and optimized RXAS. Facts dominate elapsed; nested freeze is the largest flow
  phase, while profile/CFG/ownership preparation also costs materially. Final
  result/caller return time supplies no large hidden COPY gap. Spans are nested,
  wall-clock time of day with sparse-print overhead, not exclusive CPU shares.
  Canonical projected point clients need no final certificate publication, while
  the full API and projected partial entry rows require exact materialization on
  request. The qualified STEP18 lifecycle retains feasible/reached phase/async
  ABI facts, mandatory normal-RET decisions, full/custom/invocation and partial
  entry APIs, cumulative core budgets and failure atomicity. STEP17 separately
  uses existing native producer facts in measured preparation.
  Facts on opposite sides of rendering
  have different exact owners, so old profile/CFG/ownership results cannot simply
  be rebound or reused. No timing tree or task output is retained in Git.
- **COST-STEP17 — canonical producer frontier reviewed and qualified:**
  Preparation checks existing native producer predicates before traversing actions
  or operands that cannot supply the requested binding/policy/handler fact.
  Transfer ownership skips handler-operand resolution only when the existing
  POLICY_WRITE/effect predicate proves no handler producer. Canonical CFG tag
  discovery reuses its already populated policy-name inventory; per-operation
  policy transfer retains callback-policy uncertainty before skipping absent
  native policy producers. Independent operational profiles retain their action
  scan. Cleanup searches binding actions only for the exact recipe/binding/CALL
  producer condition used by the canonical adapter.
  Checkpoint: edit these shared preparation demand frontiers; duty is unchanged
  canonical/custom policy, handler exposure, binding/COPY/lifetime/metadata and
  the independent loop/modified-carrier hand targets; weakest fact is the owning
  native producer condition already used to emit those events. Keep actual
  producer/dynamic/unknown behavior, exact owners and 1M/64MiB; meter new checks.
  Exclude lazy ABI/entry readiness, resolver/profile/domain-admission redesign,
  dead-field cleanup, caches/solvers, new APIs/fields and native/inliner changes.
  Source and representative RXAS are reviewed. Warning-free signal-CFG,
  binding-recipe, signal-normalize, scope-flow, context-restoration, target-flow
  and target-generic-flow owners pass, including independent constructed-policy
  positive/unknown controls on non-policy native carriers. Seven hand cases,
  all 21 original/hand/optimized executions and idempotence pass; optimized RXAS
  stays byte-identical and matched observer off/on work, bytes, status and output
  agree. The bounded ordinary Debug comparison shows a modest elapsed gain,
  not CPU attribution or a general performance verdict. The selected producer
  frontier is qualified; OPT-CF03 and the larger efficiency goal remain open.

- **COST-AC08 — demand-built certificates; reviewed and qualified:** point-only
  canonical projected clients construct no unrequested final certificates.
  First/repeated ABI and entry requests retain all existing phase, feasibility,
  row/endpoint, partial-witness, full/custom/invocation, stale/COPY and failure
  semantics under the same core-flow cumulative 1M/64MiB. Observer off/on
  accounting agrees, including late work; handwritten/runtime/idempotence oracles
  stay unchanged.
- **COST-STEP18 — optional certificate lifecycle reviewed and qualified:**
  only validated canonical projected owners defer final extraction. Full/scoped,
  independent/custom and construction factories retain their current contract.
  Point solving still applies physical RET/ABI barriers and retains frozen
  before/after/capture states. ABI requests materialize only their source/path
  class through the same executor and existing ABI publication tables; entry
  requests run the shared witness extractor without eagerly publishing all ABI
  details. No second solver, independent cache or cross-render reuse is added.
  Three private owner scalars track entry readiness, in-progress kind and work
  start; status stays point-ready during deferred execution. Success alone marks
  readiness, reentry/failure exposes no partial proof, and scratch cursor/state
  is restored. Retained state and late work use the same core-flow cumulative
  budget; optional resource failure occurs on request, with original atomic refusal.
  ABI triggers are abicallbackat and its existing transitive consumers. Entry
  observations/ordinal/coverage trigger entry extraction, preserving partial
  rows even when projected coverage is unknown. Status/valid/accounting and
  pure point/resource/actionpath/site queries do not force global certificates.
  Checkpoint: edit certificate demand, preserve all published ABI/entry duties;
  weakest fact is that this consumer has not requested that certificate yet.
  Keep exact owners, reached/phase/async class meaning, invocation semantics,
  and full/custom behavior; exclude native/ISA/inliner and unrelated redesign.
  Extraction/triggers, source and representative RXAS are reviewed. The fresh
  owning SDK/consumer closure and all 28 target owners pass warning-free, with
  affected flow/observer replay after the local emission guard. New controls
  retain exact first/repeated ABI rows and invocation endpoints, same-class reuse,
  pre-first limit/stale refusal, cold-owner COPY, the authored closed-main
  transported dirty-I partial witness and unknown projected coverage. Off/on late
  accounting preserves
  results and reconciles admitted work partitions. Seven hand cases, all 21
  original/hand/optimized executions and idempotence pass; optimized RXAS remains
  byte-identical. Matched ordinary off/on work, bytes, status and output agree;
  both cleanup generations avoid unused freeze construction while retaining
  point solving. The bounded ordinary Debug comparison shows a material elapsed
  gain, not a general performance verdict or inliner reopening. Larger hard cases
  remain above the inherited target; OPT-CF03 stays open. Projection access keeps
  its existing separate allowance/accounting boundary documented by the owner.


- **COST-AC09 — selected large-case work reduction; reviewed and qualified:**
  bounded completed counters and ordinary elapsed spans identify generic liveness
  as the leading avoidable sampled phase. The shared repair removes empty
  continuation searches and repeated immutable metadata queries, preserving
  exact-owner/unknown/refusal/API duties and handwritten loop/modified-carrier
  results under unchanged 1M/64MiB. Wider efficiency remains open.
- **COST-STEP19 — generic liveness transfer preparation reviewed and qualified:**
  post-certificate loop8/modify8 evidence separates actual elapsed from overlapping
  logical work. Final certificate freeze remains absent; assignment allocation is
  negligible and is not changed. The three liveness solves have distinct effective
  access views and bounded unchanged visits, so there is no scheduler/solve-reuse
  repair. The selected edit hoists immutable per-block function/pin/terminal/
  successor/count inputs and skips searches over sealed empty boundary/edge rows.
  The weakest fact is the validated sealed row count: zero rows have exactly no
  extra continuation effects. Nonempty read/observe/kill equations, protected or
  unknown pinning, exact-owner/public errors, worklist, observer dependencies and
  atomic refusal remain. Local successor inputs are bounded and peak-metered
  before allocation; preparation is charged once and nonempty scans retain their
  envelope, without allowance credit or overlapping pools. No class fields,
  public API, independent cache or solver are added. Cleanup, assignment,
  metadata construction, native/ISA and stopped-inliner changes remain excluded.
  Source and representative RXAS are reviewed. Warning-free ts_llirgraph and
  target-proof-observer pass, including typed continuations, protected/unknown/
  zero-domain cases and a new scratch-refusal control after the old lattice fits;
  source and prior valid proofs survive refusal. Seven hand cases, all 21
  original/hand/optimized executions and idempotence pass, with byte-identical
  optimized RXAS. Matched larger-loop observation preserves work/bytes/status/
  output and liveness visits. The sparse clock retains the same bounded rows and
  confirms a material reduction in the selected kernel, with an ordinary Debug
  elapsed gain for larger cases and the combined panel. Small-case preparation
  has a real cost; this is not an all-case speed guarantee or a general
  performance verdict. Remaining point-flow transfers and distinct-owner
  profile/CFG/ownership preparation need separate causal diagnosis. Larger hard
  cases remain above the inherited target; OPT-CF03 stays open. No timing table,
  diagnostic source or raw output is kept.


- **COST-AC10 — accounting frontier; reviewed and qualified:** the selected
  shared repair removes repeated unchanged flow synchronization while retaining
  exact enclosing 1M/64MiB caps, owner/refusal/API duties and the independent
  handwritten/runtime loop and modified-carrier outcomes. Existing proof
  counters, logical work/bytes and optimized RXAS remain unchanged.
- **COST-STEP20 — query-frontier accounting reviewed and qualified:** bounded
  elapsed attribution identifies repeated cleanup charge synchronization as
  avoidable work; joins/materialization fees do not establish CPU dominance.
  Small read-event probes and the native-zero callback profile/direct-reference
  counterfactuals remain unselected. Only audited query frontiers can
  add flow usage between direct scans. Reuse existing ready0/1/2 and snapshots:
  validate, debit pending usage and successfully tighten the current child cap
  before a spending query; pull pending usage and check failed/stale status,
  including zero-delta failure, before direct work. Initial factories are capped,
  both replacements reset snapshots, and failure/render/access/kernel handoffs
  settle first. Private accounting readiness grants no proof authority; neutral
  ready-state binding/reachability and completed fact getters keep their checks.
  No fields, public API, cache, solver, allowance or native/inliner changes.
  Source, query inventory and representative RXAS are reviewed. Warning-free
  flow, canonical-flow, site-facets, proof-observer, scoped-analysis and
  activation-ABI owners pass. The existing cleanupcontract public W/W−1 control
  preserves the hand carrier at its successful cap and returns the exact original
  owner on refusal; earlier tiny-budget/lifecycle controls remain. Seven hand
  cases, all 21 original/hand/optimized executions and idempotence pass, with
  byte-identical optimized RXAS. Matched observation preserves all existing
  counters, work, bytes, status and output; only bounded accounting.syncs keys
  are added. They count actual pulls, including empty ones, not queries or CPU.
  Ordinary Debug observations show a bounded elapsed improvement; larger hard
  cases remain above the inherited target. Point-flow transfers and distinct-owner
  profile/CFG/ownership preparation remain for separate diagnosis; OPT-CF03 stays
  open. No counterfactual sources, timing tables or task output are retained.

- **COST-AC11 — preparation work reduction; reviewed and qualified:** the
  shared domain-inventory representation removes repeated admission/coverage
  traversals while preserving exact owners, validation/refusal, per-bit/order/
  provenance and independent handwritten outcomes under unchanged 1M/64MiB.
  Metered storage increases; wider efficiency and OPT-CF03 remain open.
- **COST-STEP21 — domain-inventory representation reviewed and qualified:**
  bounded completed spans identify repeated profile domain admission and grouped
  flag membership validation; generic indexing is small, and canonical residual
  includes clock bookkeeping. Canonical profiles index exact spellings, and all
  profiles maintain the admitted canonical flag-mask union. The weakest fact is
  the same owner's append-only immutable domain inventory: stored IDs, key/kind/
  nativebit and domain.maskbit never change. Exact hits retain conflict checks;
  misses and independent/custom profiles retain the existing loose-key scan,
  first-ID order and errors. The union replaces only grouped coverage rescans,
  preserving existing maskbit meaning and undeclared-mask refusal. Index base,
  per-row storage and the union scalar are charged before publication; refusal
  publishes no new inventory. Fresh dependent typed consumers and representative
  emission are checked. Warning-free transfer-CFG, flow, canonical-flow,
  site-facets, proof-observer, scoped-analysis and activation-ABI owners pass,
  including independent append-ID/order/conflict/alias and divergent cold-copy
  controls. Seven hand cases, all 21 original/hand/optimized executions and
  idempotence pass, with byte-identical optimized RXAS. Matched observation
  preserves every existing observer counter and status/output; logical work
  falls while the additional retained storage is metered. The initial panel is
  elapsed-neutral; a bounded paired ordinary Debug comparison shows a clearer
  profile improvement and a modest cleanup gain, not a large/general speedup or
  production verdict. Operation/tag/procedure validation, other event work,
  CFG/control and point solving remain separate costs. No new public API, proof
  cache, solver, allowance, native/ISA or stopped-inliner change is included.
  Earlier small counterfactuals remain unselected. Larger hard cases remain
  above the inherited subsecond target; OPT-CF03 stays open. No timing table,
  diagnostic source or raw output is retained.

## Separate ordinary optimization confidence panel

This assessment did not resume inlining. The maintained Level B driver uses the
public cleanup API against two exact isolated prepared SDKs: pre-CP01 and CP01.
Seven fixed cases per SDK comprise easy constant/flag/dead-branch work and an
alias/copy loop with a retained call, plus its genuine modification counterexample,
at fixed sizes 1/4/8. Each has an independent hand target, original/hand/optimized
runtime oracle and structural checks. Limits remain the ordinary 1M work/64MiB;
observation is off. The strict assessment is explicitly opt-in through
`assess_ordinary_optimization_confidence`, not an all-green baseline CTest.

| Stable criterion | Outcome and remaining limit |
|---|---|
| OPT-CF01 — semantic and useful shape | All 42 original/hand/optimized executions in the two-SDK assessment match. Hard cases remove actual redundant snapshots/literal lanes; modification cases retain old-value semantics. The selected baseline scheduling repair now reaches the easy 2-instruction hand target and is idempotent; selected loop/alias/modification controls remain correct. One extra hard-positive local is an admitted minor residual, not full hand-shape equality. Wider shapes are not certified. |
| OPT-CF02 — bounded cross-layer evidence | Both SDKs complete all seven cleanup requests atomically and emit byte-identical optimized RXAS. The separate generic `ts_lloptimise` 120-check optimizer/barrier/interpreter control passes; it is not evidence that RXAS adapter or loop/alias proofs are generally efficient. Wider proof readiness is not established. |
| OPT-CF03 — practical resource/cost behavior | **Open: efficiency target unmet.** Small hard RXAS cases retain multi-second ordinary cleanup under unchanged 1M work/64MiB limits. Qualified shared work reductions preserve independent hand results and show bounded elapsed gains; some real work reductions are elapsed-neutral. The inherited subsecond target remains unmet. These local Debug observations are not a production benchmark or a claim that ordinary optimization always scales. |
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

- **Easy equality cleanup:** after flag/control simplification the rebuilt
  facts knew the equality, but the branch pass was revisited only after permutation.
  The repair schedules one reconsideration after an actual branch edit; if it edits
  control again, render and refresh structural reachability before pruning, with
  no additional scalar solve or whole-cleanup fixed-point loop. The hand target
  and unchanged second-request result pass. The separate first-owner loss is now
  traced to a forbidden callback SKIP after physical return: it joined the later
  label with cleared bindings and poisoned the known incoming value. Integrating
  the existing native execution continuation mask removes that phantom local
  path and preserves the original equality fact. Its hand/runtime/idempotence
  checkpoint and affected owner qualification pass under COST-AC05. Real
  callback/resource barriers and outward return duties remain.
- **Ordinary RXAS cost:** small hard loop/alias cases take multi-second ordinary
  cleanup and can approach the default work allowance. Lower CP01 logical work
  did not produce observed elapsed or output improvement. Further repairs would
  require causal evidence for actual demand, state/transfer/query/copy costs;
  the selected omitted-flag preflight repair is bounded by COST-STEP09 and does
  not establish the dominant remaining CPU cost.
  The isolated tiny cleanup confirms repeated warm validation, not repeated
  cold graph/index construction. A checked instruction facade immediately
  delegated to another checked profile accessor; successful profile validation
  prepared the target twice, and every warm preparation rechecked both indexes
  plus the cold index's owned inline copy. The retained repair removes this
  duplication/lazy-index coupling; the post-repair capture confirms a sharp
  reduction in those binding checks and fewer profile/prepare validations.
  Generic graph validation and table-access traffic remains. This comparison
  does not rank their remaining exclusive CPU costs. Representative emission
  borrows those owners;
  ordinary calls/reference/frame work remains. These are executed traffic
  counts, not per-method CPU percentages. The [VM guide](../../../docs/ai-context/RXVM_INTERPRETER.md)
  owns the corrected unchanged-format sequence-reader matching contract. That
  reader-only compatibility repair enables diagnosis; it neither changes VM
  execution nor explains cleanup cost.

The selected shared **A/B repair** deduplicates facade-to-owner full validation,
retaining the facade's lifetime/profile-ID check and one checked owner accessor;
public `instruction.require()` keeps its full behavior. Ordinary module prepare
retains initial semantic validation, error caching and graph revision checking.
Only actual inline/cold-index consumers repair copied internal anchors, with
inline-only reads leaving cold bindings lazy. Cold reads also validate their
owned inline index. Nonexposed helpers receive original graph/record references,
never persist helper-local anchors, and a failed binding repair invokes original
full preparation/error handling. Force that retry via the existing revision
stamp, preserving prepared-state clearing of old rows. No new field, receipt,
caller-supplied checked flag, public API or compiler/VM change is introduced.
Independent copy/return/stale/invalid metadata controls and representative emitted
guard/copy inspection remain binding. Selected ordinary observations improve,
but hard cases remain multi-second and the subsecond engineering target is unmet;
this is not a production performance verdict.
- **Shared semantic boundaries:** active/base/entry/slot identity is distinct
  from scalar components/flags and from reference/native payload. Defined unknown
  is not dirty; possible write is not definite kill. Preserve handler-aware
  control, source observations, packed windows, COPY hooks and transactional
  warnings/clears. Unknown must retain only the affected optional edit.
- The inherited subsecond tiny-case goal is an engineering target, not an invented
  formal production gate. Separate build/preparation/instrumentation and do not
  dismiss pathological observer-off cost merely as Debug. No raw timing table,
  run log, trace or result archive belongs in HEAD.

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

### Phase 3 — a fresh inliner2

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

No full assembler/reassembler/linker migration is currently commissioned.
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
