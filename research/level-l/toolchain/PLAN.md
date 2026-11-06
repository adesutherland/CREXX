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
| OPT-CF03 — practical resource/cost behavior | **Open: efficiency target unmet.** Small hard RXAS cases retain multi-second ordinary cleanup and the largest baseline cases approach 1M work. CP01 lowered logical work without observed elapsed/output benefit; the retained checked-read repair gives a modest ordinary elapsed improvement, not the inherited subsecond target. These bounded Debug observations are not a production benchmark or a claim that ordinary optimization always scales. |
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

- **Easy equality cleanup repaired:** after flag/control simplification the rebuilt
  facts knew the equality, but the branch pass was revisited only after permutation.
  The repair schedules one reconsideration after an actual branch edit; if it edits
  control again, render and refresh structural reachability before pruning, with
  no additional scalar solve or whole-cleanup fixed-point loop. The hand target
  and unchanged second-request result pass. Unknown callback/resource barriers
  remain. The original pre-simplification unknown-binding
  cause is separate and unproved; it is not needed to fix this scheduling defect.
- **Ordinary RXAS cost:** small hard loop/alias cases take multi-second ordinary
  cleanup and can approach the default work allowance. Lower CP01 logical work
  did not produce observed elapsed or output improvement. Further repairs would
  require causal evidence for actual demand, state/transfer/query/copy costs;
  no additional CPU repair is selected here.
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
