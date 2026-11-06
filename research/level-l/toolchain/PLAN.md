# Level L target-toolchain baseline and ordinary optimization

## Current vision and scope

Establish a clean **completed and qualified Level L baseline**, with accurate
owning API documentation and explicit remaining defects. Unfinished work does
not become a baseline capability by calling it experimental. Audit each shared
API against its actual contract, independent owner tests and consumers: retain
completed useful capabilities; remove incomplete/unneeded experiments from the
baseline; bring valuable unfinished work for explicit approval to complete now.
The source/API audit selects the dispositions below; this documentation step
does not itself perform source removal or a mass rollback.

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

## Baseline acceptance

| Stable criterion | Observable acceptance / current status |
|---|---|
| BASEL-AC01 — qualified capability inventory | Each included generic/target API has a completed documented contract, named independent positive/negative/lifecycle checks and actual consumers. Classify incomplete work separately from completed low-value experiments and known performance defects. **Inventory/disposition complete; source cleanup and final baseline QA remain open.** |
| BASEL-AC02 — clean source and owning guides | Resolve keep/remove/approved-completion decisions without losing independently qualified repairs or leaving hidden consumer dependencies. Guides describe only the retained baseline; research evidence stays in research scope. Existing links and unverified obligations survive compact consolidation. **Open.** |
| BASEL-AC03 — causal ordinary-optimizer diagnosis | Explain easy BEQ and ordinary cleanup cost from actual input/site -> catalogue/effect/proof rule -> facts/state/repetition/copies -> required edit. Distinguish logical work, elapsed time, preparation and overlapping inclusive costs; state remaining evidence gaps. **After documentation, against retained pre-pair behavior.** |
| BASEL-AC04 — confirmed defects repaired | Restore the independent easy hand target and address demonstrated tiny-case cost at shared owners, preserving real control/handler/COPY/binding/lifetime duties, unknown and default resource limits. No speculative scope expansion or workaround that merely returns keep. **Pending diagnosis.** |
| BASEL-AC05 — reviewed baseline delivery | Early source/representative RXAS review, frozen affected owner/panel/runtime/atomic/resource checks, precise scope and guide/known-limit reconciliation, then reviewed baseline commit. Wider compiler/platform/release/performance replacement gates remain distinct. **Open.** |

### Source/API disposition checkpoint

This is an audit/decision list, not authorization to remove whole files. No
inliner completion condition is silently repurposed as an independent API gate.

| Capability | Evidence / current proposed disposition |
|---|---|
| Generic owned IR, graphs/effects/optimizer and passive observer; full/scoped target analysis | Existing independent owners and normal/error lifecycle controls. Preserve qualified contracts and useful checked implementation repairs; generic optimizer and RXAS costs remain distinct. |
| Checked source-pool reads, deferred name admission and target draft publication | Keep: `ts_llir` and target-draft-budget independently cover eager/deferred admission, mutable duplicate rejection and sealed publication. Mandatory freeze validates every source pool ID and namespace, including unreferenced sources/numeric-looking names. |
| Per-root identity/descriptor retirement and native COPY facets | Keep: target-flow/context owners cover scalar/a0 absence, MKREF target/carrier duties, unrelated roots, borrowed/attribute cases and stale/resource refusal. These are independent facets; unknown is not absence and scalar types do not prove payload absence. |
| Handler/layout inventory additions | Keep the real physical-layout protection under existing consumer/placement controls; add no mirror test merely for an accessor. A concrete uncovered behavior, rather than method novelty, would justify a new check. |
| Structural context restoration | Keep the completed zero/one-field saved-restoration contract. Include a direct UNKNOWN512-to-five-public-fields oracle in later affected QA; CP04 supplied no direct five-field oracle or accepted clone. This qualifies the existing field contract, not a new capability. |
| Coarse `mayraise`/`maywritearg`/`mayretainarg`/`resultalias` wrappers | **Remove, as selected by the user:** no callers or direct tests. Remove dedicated unconsumed helper branches only where dependency-safe; preserve qualified underlying summaries. No new contract-completion track is selected. |
| Construction contracts, root/family projected facts and compact state | Keep as completed functional capabilities: structural/no-certificate context controls and target-flow omitted-root/family, definite-write/merge, immutable COW/copied-owner controls pass. Known ordinary-optimizer cost is separate; full/scoped clients retain their contract. |
| CP01 exact demand rows/pair backend and candidate-only cleanup integration | **Exclude from baseline:** completed and functionally checked but no demonstrated output/elapsed benefit. Remove dependency-aware, preserving full/scoped/projected/contracts, per-root facilities, compact state and independent fixes. No further tuning or whole-file rollback. Source change follows this documentation stage. |
| Inliner/hot-selector research | Stopped and not part of qualified baseline delivery. Preserve separate research source as directed; do not make unfinished shared services baseline requirements merely to retain the inliner. |

## Current steps and decision gates

| Stable step | Status / criteria served |
|---|---|
| BASEL-STEP01 | **Done:** exact source/API keep-remove inventory with peer preservation/conformance review; BASEL-AC01. All disposition decisions are resolved; implementation/qualification remains below. |
| BASEL-STEP02 / OPT-STEP04 | **In progress:** compact this plan, reconcile enduring guides/links and commit documentation before runtime diagnosis; BASEL-AC02. Do not advertise pending research APIs as qualified. |
| BASEL-STEP03 | **After documentation commit:** surgically withdraw CP01 pair/candidate source and the four unused wrappers in parallel with diagnosis, preserving independently qualified projected/contracts/per-root/compact-state, underlying summaries and action/reachability fixes. No whole-file restoration or intermediate package rebuild. |
| BASEL-STEP04 / OPT-STEP05 | **Next:** bounded diagnosis/report against the exact retained pre-pair package, initially easy plus one loop; BASEL-AC03. Check relevant methods against the withdrawn source. Do not diagnose/repair the discarded backend or infer cause from hot opcode totals. |
| BASEL-STEP05 / OPT-STEP06 | **Pending confirmed causes:** batch selected exclusions, confirmed shared-owner fixes, the wrapper disposition and existing UNKNOWN512 field oracle into one affected metadata/package/client refresh and QA; BASEL-AC02/04. Preserve independent expectations, unchanged limits and owner/lifecycle contracts; no old inliner resurrection. |
| BASEL-STEP06 | **Open:** freeze retained source/API baseline, run/reuse meaningful affected checks, update limits and commit reviewed baseline; BASEL-AC01–05. No unrun broad acceptance claim. |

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
| OPT-CF01 — semantic and useful shape | All 42 original/hand/optimized executions match. Hard cases remove actual redundant snapshots/literal lanes; modification cases retain old-value semantics. Full easy target is unmet: a supported BEQ equality branch remains, with 8 executable instructions versus the 2-instruction hand target. One extra hard-positive local is an admitted minor residual, not full hand-shape equality. |
| OPT-CF02 — bounded cross-layer evidence | Both SDKs complete all seven cleanup requests atomically and emit byte-identical optimized RXAS. The separate generic `ts_lloptimise` 120-check optimizer/barrier/interpreter control passes; it is not evidence that RXAS adapter or loop/alias proofs are generally efficient. Wider proof readiness is not established. |
| OPT-CF03 — practical resource/cost behavior | Efficiency target unmet. Small hard RXAS cases take multi-second ordinary cleanup and the largest baseline cases approach 1M work; CP01 lowers logical work without observed elapsed benefit or output improvement. These bounded Debug observations are not a production benchmark or a claim that ordinary optimization always scales. |
| OPT-CF04 — honest reproducible assessment | Panel implementation, execution, emission review and negative/partial conclusion complete. Strict hand/runtime oracles remain; no WILL_FAIL, widened allowance or core repair was used to turn the result green. |

Timers separate parse, independent diagnostic profile/CFG preparation, cleanup
through status/result/validity, and rendering. Cleanup constructs its own premises;
the diagnostic preflight is not reused. Generic index accounting is included in
CFG work, not a separate timed generic solver. Build/SDK startup and profiling
are outside those cleanup observations. No measurement table or trace archive is
part of this plan.


OPT-STEP01–03 are done: independent kernels/hand targets, maintained B assessment,
and finite execution/emission review with the negative/partial conclusion above.
They do not close BASEL-AC03/04 or general optimization readiness.

## Known defects and limits

- **Easy equality cleanup:** BEQ LRI opcode 41 is supported/classified with no
  signal/callback/context/opaque barrier, but the expected equality branch remains
  after flag/control simplification. The exact proof/propagation versus edit-
  reconsideration cause is not established; do not call it unsupported syntax,
  a real callback duty or a completed diagnosis.
- **Ordinary RXAS cost:** small hard loop/alias cases take multi-second ordinary
  cleanup and can approach the default work allowance. Lower CP01 logical work
  did not produce observed elapsed or output improvement. Investigate actual
  demand, repeated state/transfer/query/copy costs before algorithm changes.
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
