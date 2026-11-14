# RXAS inlining architecture and closed research scope

## Outcome and qualification boundary

**The current general RXAS inliner failed its practical checkpoint and is stopped
incomplete.** Limited loop/root expansions execute correctly. The crossed case
has an original/hand/generated runtime-correct expansion with optional-cleanup
fallback; completed useful cleanup at the unchanged default 10M allowance failed.
The demand experiment did not establish sufficient elapsed benefit. A constrained
hot-selector prototype retained its selected call behind an existing callback/
physical-placement check; a genuinely simple contract-only linker alternative
was **not evaluated at that checkpoint**. The separately qualified compiler-prepared
increment below now evaluates a bounded trusted-contract route. None of this
proves mathematical impossibility.
Reconsideration requires an order-of-magnitude practical cost improvement;
smaller shared-library gains do not reopen this work. Their possible benefit
to a future lightweight linker is unmeasured. This threshold commissions no
new implementation or performance campaign.

Preserve the inliner research source separately from the qualified Level L
baseline. There is no active tuning, withdrawal, implementation or further
trace assignment for that general inliner. The [single plan](../PLAN.md) owns the Level L baseline and
ordinary-optimization work. The approval/qualification inventory there decides
which unfinished shared facilities must leave the baseline or receive explicit
completion approval; a frozen research label is not baseline acceptance.

This document retains semantic decisions and unmet legacy acceptance, not run
history. The [IR guide](../../../../langtools/doc/ir-design.md) and
[RXAS guide](../../../../langtools/doc/rxas-design.md) own completed shared APIs;
[RXVM](../../../../docs/ai-context/RXVM_INTERPRETER.md),
[RXAS](../../../../docs/ai-context/RXAS_ASSEMBLER.md) and
[RXLINK](../../../../docs/ai-context/RXLINK_LINKER.md) own execution and formats.

## Compiler-produced inline form — separate selected approach

A distinct [approved increment](../PLAN.md#current-action--compiler-prepared-inlining)
selects a normal callable and an ABI-normalized inline form from the existing
research G static procedural IR, shared generic cloning and a bounded mechanical
native linker consumer. Its concrete reviewed contract and implementation status
live in that plan. Its selected functional panel is qualified locally. The compiler owns all semantic
normalization: argument/result and reported alias contracts, required COPY
effects, owned lifetimes, one normal continuation, and numeric and signal
entry/exit guarantees. Signal policy must remain untouched or be restored on
exit; this is mandatory, not an optimization hint. Normal and nonlocal exits
must preserve those guarantees, including the VM's required boundary metadata.
Read-only argument bindings and read-only referents are distinct promises.
If a conforming inline form cannot be constructed, emit only the normal callable.

The linker trusts a valid compiler- or author-declared contract like an ordinary
calling convention; it does not re-prove body compliance opcode by opcode.
Its work is structural validation and exact provider/body/version binding,
mechanical selection, register/block allocation and remapping, and label,
global/private-global and initializer fixups. Contiguous argument windows and
their count anchors remain groups. No fake calls or whole-body scalar proof
are prerequisites. Later transforms must preserve, update or invalidate the
contract against the exact resulting body.

Signal-raise enumeration and exhaustive origin/timing/destination analysis are
not required. Hotness is selection policy, separate from semantic authority.
The selected LP1 payload reuses the optional compiler-inline envelope while
remaining distinct from native RXC's I4–I7 AST templates. It introduces no new
RXBIN record or ISA and does not reopen the stopped general inliner. The current
increment demonstrates useful actual expansion through the qualified local
functional panel and focused Release stream comparison. The old retained-call
prototype did not evaluate this approach; its stopped status is unchanged.

## Outcome, placement and core boundary

The approved wider design used one B/L service: exact in-module expansion before
ordinary assembler optimization, exact-selected cross-module expansion before
link sealing, and a standalone adapter to the same service. No compiler AST
payload, fake call/frame, private proof framework or native source backend.
Availability, semantic representability and profitability are separate decisions.
Missing optional precision keeps that edit; a genuinely unrepresentable required
observation needs a minimal legal counterexample. Resource/invalid/cancel/I/O
failure is atomic. Optional cleanup refusal keeps the valid larger expansion,
but is not useful-cleanup completion. Original procedures remain callable;
inlining does not itself prune procedures or metadata.

Trust published signatures and conventions only to their declared extent; do not
reprove producer compliance per call or infer payload absence from scalar types.
Ordinary instructions retain catalogue effects through typed remapping. The VM
owns signal dispatch/unwind: keep known local-handler control, handler-visible
effects and resuming continuation effects without exhaustive signal origin,
timing or destination inference. Unknown local control pins affected edits.
Exits leaving the analyzed procedure may be sinks; an inline-region exit landing
at a handler in its physical caller remains real local control.

Cloning needs call interface, exact body/mapping and actual exit duties. Value
propagation, flags, copies, packing and redundant-save elimination are later
optional optimization, not prerequisites for mechanically cloning normalized
bodies. Structural liveness/allocation need no scalar solve merely because a
root can be allocated. Missing facts must never become absence/dirty/literal
certificates. Explicit owner/revision/dependency invalidation remains mandatory.

The failed optimizer used a conservative worklist abstract analysis with
immutable checkpoints and semantic joins, rather than equality saturation,
e-graphs, egglog or emitted proof certificates. Replacing a worklist alone does
not address overstrong fact demand, cross-procedure state, repeated materialization
or alias fanout. Published cloning/demand approaches illustrate separation of
construction and optional analysis, not Rexx-specific cost guarantees:
[LLVM cloning](https://github.com/llvm/llvm-project/blob/main/llvm/include/llvm/Transforms/Utils/Cloning.h),
[LazyValueInfo](https://llvm.org/doxygen/LazyValueInfo_8cpp_source.html),
[MLIR dependencies](https://mlir.llvm.org/doxygen/classmlir_1_1DataFlowAnalysis.html),
[MemorySSA precision](https://llvm.org/docs/MemorySSA.html#precision).

## One call, return and signal-exit model

Canonical call descriptors carry exact body/module, result capture, ordered
actual pointers/count/presence, entry/base/active/slot identities, initializer
phases and normal/abrupt continuations. They are shared data, not certificates.

- a0 has private callee-owned count backing; a1+ borrow actual pointers with
  independently mutable slot views. Repeated actuals may alias values without
  merging slots. Callee globals start from selected-module bases, independently
  of caller LINK/SWAP state.
- Fixed calls capture explicit pointers before initializer ingress; ordinary
  counted forms capture count/result/window afterward; zero-actual CALL clears
  result before ingress and resolves binding afterward. Fused clear/status/swap
  order and by-value producer copies remain distinct.
- RETURN assigns the captured result with logically COPY-equivalent behavior,
  including source hooks under callee numeric context, before exit restoration
  and owned-reference expiry. Genuine MOVE retains its separate contract.
- Internal catches/resuming calls keep the clone live. An outward owner-directed
  transfer retires only crossed logical activations, inside out; retained real
  children remain real frames. No precise external-interrupt checkpoint promise.

Fresh private cells/labels and affine packed-vector relocation precede optional
compaction. Address selectors map formal views; finite scattered windows may use
ordinary linked blocks, original dynamic contiguous windows stay affine. A known
finite register shortage is not a semantic refusal. An unbounded scattered view
without a representation or a real physical observer needs its precise retained
call reason, not a blanket reference/signal veto.

## Approved mapping requirements

| ID | Required observation |
|---|---|
| M1 | Capture order/phases, count/presence/status, alias and convention copies, private a0, independent borrowed formal views, fixed/count/fused ingress and COPY-equivalent normal/abrupt return. |
| M2 | Exact selected body/module/private-global ownership and worker-local initializer dependency/READY/INITIALIZING/FAILED state at the original reached boundary. Untaken clones do not initialize early. |
| M3 | Retained children, synchronous signal continuation, logical source/TRACE/diagnostics and concrete operational parent/frame/address reads. Diagnostic names cannot replace physical observations. |

## Five exit duties

All five designs and M1–M3 are approved. Their machinery is conditional on actual
state duties; a policy-free/context-unchanged integer leaf needs no signal or
numeric entry/exit scaffolding.

### Duty 1 — signal policy and saved handlers

| ID | Required rule and owner |
|---|---|
| **S1 — instruction self-failure** | VM: invalid signal instruction operands/handler/origin, missing POP save or allocation failure terminate the current VM run uncatchably with host cleanup/error result. Allocate/validate before policy publication. A valid SIGNAL's requested program event remains catchable. No silent failed PUSH or catchable secondary management error. |
| **S2 — policy and source-save facts** | Shared Level L: resolved tags/actions, source-save identities/ownership, path state and outstanding saves at exits. Analyze a source activation with its own empty save stack. A malformed authored POP must not succeed by consuming caller/protective saves. Retained real-child local policy is isolated. |
| **S3 — entry and normal exit** | Inliner: for each changed saveable tag reuse adequate authored protection or PUSH once at clone entry, before copied handler installation. Preserve source saves; internal catches/resuming calls retain protection. On return transfer result, drain known outstanding source saves and POP protective saves. No per-loop-write saves or setup for unchanged policy. |
| **S4 — outward branch** | VM uses the selected handler's existing dynamic marker to discard younger saves. Copy the selected entry before cleanup; unwind real children first. Executable region ancestry describes other crossed numeric/reference/binding cleanup inside out, before owner handler entry. A real child's saved callsite identifies its suspended inline parent. |
| **S5 — interrupted multi-tag cleanup** | Accepted SHRUG: ordinary successive POPs and existing dispatch remain. External interrupt timing/context may differ, including rare interrupted-run cleanup/terminal errors. Preserve ordinary ownership/values/control; no atomic group/return instruction or exact CALL/RET checkpoint proof. |
| **S6 — KILL** | Accepted SHRUG: HALT/SILENT_HALT terminal status/reporting and later KILL policy differences do not veto inlining. Copy authored setters; never synthesize unsupported KILL PUSH/POP. No KILL snapshot extension. |
| **S7 — producers/breakpoints** | Shared rules cover G blocks and C wrappers/relay. BPON with a procedure changes handler plus pending state; bare BPON/BPOFF affect pending state only. Preserve pending operations and protect changed handler entries. Physical TRACE/host observations retain their explicit M3 contract. |
| **S8 — native mode recovery** | VM retirement reapplies the surviving parent policy when discarding a private child table. Native mode transitions preserve the first captured host disposition for final restoration. Real-child normal/unwind and host readback controls qualify this; it is not an inliner admission rule. |

### Duty 2 — numeric and provider context

| ID | Required rule and owner |
|---|---|
| **N1 — changed fields** | Level L consumes canonical separate numeric read/write masks and point/exit facts. A read alone needs no restoration. Real-child local settings do not become the enclosing clone's write set. |
| **N2 — normal restore** | Use existing GET/SET. Known enclosing values restore as literals; unknown values are saved once in fresh protected locals. Restore only affected fields, reuse adequate authored restoration and omit equal/unchanged work. Unknown caller settings alone do not reject inlining. Transfer result under callee view first. |
| **N3 — nonlocal restore** | Internal catches/resuming handlers retain current view. Cold region data restores crossed fields from constants or mapped saved registers before entering an ancestor handler, inside out. No numeric stack, entry allocation or new numeric opcode. |
| **N4 — surviving real frame** | VM reattaches shared decimal provider to the surviving live numeric context on every return/unwind, including void and handler returns. Rebind even when values match. Native return/unwind repair, component integration and shared L projection are locally qualified; generated clone restoration remains open. |
| **N5 — provider identity** | Preserve selected worker providers and authored operations. Defensive legacy loaded-here flags do not imply a frame-owned provider. Only a real published switch would add a new duty. |
| **N6 — errors/timing** | Ordinary invalid numeric setters retain catchable program errors. Only signal-instruction self-errors use S1. External snapshots during successive restores use the approved timing SHRUG; once outward delivery is selected, N3 still restores before owner handler entry. |

### Duty 3 — reference lifetimes

| ID | Required rule and owner |
|---|---|
| **R1 — owned roots** | Level L distinguishes owned local/a0/nested backing from borrowed a1+/globals/private suffix. Ownership is independent of active links, register number and slot swaps. Publish finite owned roots per logical clone. |
| **R2 — normal exit** | Existing ENDLIFE invalidates target identities and releases descriptor retains throughout owned backing, including inactive unlinked attributes. Address the base via proved mapping/UNLINK, never borrowed active storage. After result assignment end remaining owned lifetimes before repeated activation reuse. No ordinary value clear/native finalizer is implied. |
| **R3 — returned values** | Logical COPY-equivalent return governs value, destination assignment and descriptor targets, then callee-owned expiry. A returned descriptor still targets original storage; returning it does not extend a local target's lifetime. Internal copy/move choices are not an inliner contract or per-site compliance proof. |
| **R4 — outward exit** | Cold cleanup uses the same owned-base map with exit-specific presence facts, retiring crossed regions inside out. A root emptied by a later normal return may still require cleanup on an earlier signal. Internal/resuming handlers retain locals; preserve authored lexical ENDLIFE independently. |
| **R5 — conservative cleanup** | Unknown presence with known owned root permits ENDLIFE, not call rejection. Omit only if identities AND descriptor payloads are absent across the owned tree, including inactive capacity and child MKREF through borrowed clone storage. ENDLIFE has a canonical NONE signal row and complete no-callback inventory. |
| **R6 — VM conformance** | Ordinary register RETURN uses COPY assignment and marks surviving owners when reference state may be installed. Controls cover source/destination identities, linked attributes, returned descriptors, borrowed sources and native-copy effects. Result-installed identity/descriptor retains must mark the surviving owner for retirement. No universal COPY helper requirement or blanket reference SHRUG. |

### Duty 4 — native payload finalization

| ID | Required rule and owner |
|---|---|
| **F1 — eventual physical retirement** | VM scans owned local/a0/all owned attribute backing, including inactive capacity, before recycling on normal/unwind exit. Finalize each outstanding ownership obligation once; exclude borrowed actuals/globals/active links/private suffix. Other dirty value contents remain. The scan and real-frame normal/unwind/terminal/reuse controls are locally qualified. |
| **F2 — clone exit** | Accepted SHRUG: payload left in clone backing remains owned by enclosing physical frame until its retirement; explicit destruction/overwrite may release earlier. No per-clone finalizer instruction, logical-exit scan or cold finalizer action. Timing and active Rexx frame/numeric/signal context are unspecified. Reference expiry is separate. |
| **F3 — copies/transfer/return** | Preserve COPY/share and genuine MOVE ownership, logically COPY-equivalent return and required native-copy effects. Faster buffer movement must remain equivalent or have a specifically accepted difference. Never lose/double ownership or consume borrowed storage without a valid contract. |
| **F4 — body operations** | Preserve explicit clear/overwrite/close/dispose and native calls through canonical effects. Possible finalization does not exclude a procedure. Optional deletion/reordering needs ordinary shared effect/ownership facts; uncertainty keeps the operation. |
| **F5 — provider convention** | Finalizers release resources/private bookkeeping without Rexx reentry, active-context dependence or catchable/resumable Rexx signals. Cleanup failure may log/continue or fail terminally. Trust this public convention; violations are provider defects, not per-site inliner proofs. Shared effects retain real COPY hooks/explicit calls but no Rexx callback edge solely for conforming cleanup. |

### Duty 5 — temporary pointer bindings

| ID | Required rule and owner |
|---|---|
| **P1 — fresh layout** | Start with distinct fresh storage and affine relocation of the original packed vector: `fresh(D) || old-r || g || a`. Original rN becomes r(N+D); g/a semantic owners remain. Grow within actual encoding/resource limits, then compact later. Current local extent is not a refusal. Simple scalar output still has no call/link/swap scaffolding. |
| **P2 — independent views** | LINK changes active binding; UNLINK restores slot base. SWAP/SWAPN exchange pointers AND slot identities in source operand order; bases remain fixed. Track entry separately. Aliasing values do not merge independently rebindable slots. Formal UNLINK returns to captured actual, not unused fresh-r backing; normalize or retain fresh entry anchors as needed. |
| **P3 — retained windows** | Fixed CALL1–4 name arbitrary actual pointers without a contiguous window and do not target native functions. Finite scattered counted windows get fresh contiguous linked blocks preserving aliases, without argument-value copies. Affine whole-vector relocation preserves original contiguous windows with unknown-length tails/cross-bank spans. Only genuinely unbounded scattered views lacking a representation retain a call, with that exact reason. Preserve source capture/ingress phases. |
| **P4 — restore actual deltas** | On normal/outward exit undo only temporary binding/permutation/window changes introduced or deliberately retained by expansion, using exit-specific state. Never undo authored value writes or arbitrary intentional earlier swaps. Existing real-child cold window restoration uses unique slot identities, not pointer equality. Internal/resuming handlers keep mappings. A direct mapping has an empty duty. |
| **P5 — assign after expansion** | Reanalyse changed bodies bottom up, then generic constrained assignment/coalescing reduces cells and swaps using component liveness, aliases, base/entry identity and ordered windows. Unknown/limited optional compaction leaves the valid larger mapping. No new opcode or pointer-specific SHRUG. |

All numbered duties remain binding. Their machinery is conditional: a scalar
leaf with no changed policy/context or reference duty needs no corresponding
scaffolding. IGNORE continues; resuming handlers retain state; selected outward
delivery still performs required cold restoration. Accepted external timing/KILL
SHRUGs do not waive ordinary values, ownership or local handler control.

ENDLIFE must both expire reachable identities and release retained descriptor
payload in owned backing, including inactive attributes. That is independent of
native finalization and COPY hooks. One MKREF/root uncertainty does not make all
roots/frame edits require the same proof. Conforming finalizers do not reenter
Rexx or deliver resumable signals; provider violations are not per-site proofs.

## Typed metadata and entry contracts

These are approved handwritable runtime contracts, not evidence that the wider
inliner integrated every combination. Keep the owning guides authoritative.

### Static inline diagnostic frames

RXBIN007 feature 9 `.inlineframe`/`.inlinemap` carries logical source ancestry and
half-open ranges; it grants no executable cleanup or physical-frame authority.
Validate identities, parents, source/code boundaries and procedure ownership,
and relocate or strip under the published rules. No hot-path frame allocation.

### Executable cold-exit boundaries

Feature 12 `.inlineregion`/`.inlinerange`/`.inlineexit` describes finite active
duties. Only a selected departure evaluates them. Literal or saved owned-local
numeric fields, owned ENDLIFE roots and typed binding actions preserve phase,
ancestry and slot ownership. Unwind real children first, copy the selected
handler before cleanup, then restore crossed regions inside out. Normal/internal/
resuming paths do not interpret cold plans. Unknown facts retain required rows;
metadata pruning is optional, never authority to force a whole value/ABI solve.

### Borrowed private globals and exact calls

Feature 10 `.inlinedprivate` binds an owned-prefix/borrowed-suffix local layout to
an exact selected provider. Borrowed slots survive optimization and are excluded
from implicit retirement. A public exact source selector is sealed by linking;
unsealed internal selectors manufacture no authority. QGR1/QPR1 exact private
references retain provider identity and rebase under relinking, without export or
fake calls. Preserve initializer/cycle/poison and original capture timing.

### Program-default entry and initializers

Feature 11 checked program-default entry and META_INITIALIZER supply the VM-owned
root signal/numeric view, not arbitrary runtime READY evidence or clean recycler
locals. Ordinary helpers inherit unknown context. Preserve supported reentry,
forbidden-ingress rejection before effects, once-only per-worker initialization,
INITIALIZING lineage and FAILED poison. Untaken paths do not initialize early.

## Shared Level L ownership and facts

The existing catalogue, CFG, exact target model, typed remapper, summary and
analysis services are the single owners. Components, individual flags, storage
active/base/entry/slot, identity/descriptor ownership and native COPY resources
are distinct. Possible writes are not definite kills; defined unknown is not
dirty. Proved dirty-entry clears/warnings are transactional and must not clear
borrowed values or an already-defined path. See the guides for public APIs and
the baseline plan for unfinished-API disposition; research experiments are not
qualified merely because a focused owner test passes.

Current representation gaps include raw TRACE backslash without lexical proof,
TRACE K pool offsets without relocatable binding, and float/decimal `.const`
alias coverage. They keep future TGT coverage open; they are not permanent
per-opcode inliner permission rules.

## Initial inliner2 fixture and reuse contract

The independent [loop input](../tests/inliner2-loop.rxas) and
[hand target](../tests/inliner2-loop.expected.rxas) retain the original helper.
For inputs 0/1/4, `sumodd` returns 1/3/9 and caller actuals remain 0/1/4. Two fresh
cells, a real loop, mapped ICOPY and full result COPY suffice; no CALL, binding,
numeric, reference or executable-region scaffolding is semantically required.
The [crossed hand target](../tests/inliner2-crossed-relay.expected.rxas) separately
preserves real child calls, numeric/policy exits and one genuine referenced root.
Every material generated/hand difference needs an actual duty, accepted SHRUG or
named repair gap. A generated snapshot is not an independent expected target.

## Post-inline cleanup and qualification boundary

Optional cleanup may remove proved branches/dead writes, forward values, simplify
binding groups and assign constrained locals only under actual source/destination,
alias, handler/cold and resource duties. Whole COPY needs its real source hook
and old destination observations. Keep count anchors and the bounded physical
`windowafter:N` suffix together; integer substitution cannot shift call actuals.
Real reflected layout and CODE/module observations are separate constraints,
not a universal MKREF or possible-signal veto. Unknown preserves the affected edit.

Limited ordinary cleanup controls and runtime-correct fallback expansion do not
close default crossed completion or useful code quality. The independent ordinary
optimization panel establishes finite hard-copy/clobber behavior, misses the easy
hand target and shows multi-second tiny-case cost. It neither resumes inlining
nor establishes general proof readiness. See [current work](../PLAN.md).

## Unmet standalone acceptance — retained IDs

| Stable criterion | Required outcome, still unverified as a whole |
|---|---|
| INL-AC01 | One B/L service serves standalone, assembler-local, exact-selected linker and independent handwritten/DSL clients without AST payloads, private frameworks or native source-compiler fallback. |
| INL-AC02 | Direct/count/fixed/fused captures, count/presence/defaults, active/base/entry/slot identity, alias/status/convention copies, child windows and COPY-equivalent normal/abrupt returns. |
| INL-AC03 | Full representable rebinding, varargs, multiple returns, reference/aggregate lifetimes, context/cleanup and exact imports; missing optional value precision is not structural admission. Each retained call has a causal reason. |
| INL-AC04 | Exact private/public globals, entry/readiness/poison/cycle, five duties/M1–M3, logical observations and actual physical observations under approved SHRUGs. |
| INL-AC05 | Correct expansion with cleanup off, plus useful bounded flag/presence/constant/branch/dead-write/copy/permutation/assignment cleanup and reanalysis of changed already-optimized callers. |
| INL-AC06 | Deterministic availability/legality/profitability, recursion/depth/code/register/metadata/work and force-legal/disabled policy, causal reasons, termination and atomic refusal. |
| INL-AC07 | Relocated executable/observation/provider/task graphs, initializer and original-procedure integrity; repeated/interleaved/invalid/resource/cancel/I/O lifecycle preserves exact owners and last-good output. |
| INL-AC08 | Independent source/emission review and compact whole-outcome generated/handwritten integration at both placements, cleanup off/on, expanded/retained calls and current guides/limits. No implied production/platform/release qualification. |
| INL-AC09 | Reusable checked transfer/CFG/remap, component/flag/identity/liveness/lifetime, mandatory clear/warning and direct/transitive facts with explicit unknown/stale/resource outcomes and independently checked database coverage. |

## Demand and comparison checkpoint — retained IDs

| Stable criterion / step | Current disposition |
|---|---|
| DEMAND-AC01 | Independent procedure/root/family demands, owner/revision invalidation, compact scoped unknown writes and legacy full-client preservation: implemented experimental source, not accepted as the completed repair. |
| DEMAND-AC02 | Cheap inventory and useful per-root retirement/window/COPY cleanup with real handler/control/numeric/lifetime duties and handwritten targets: partial finite evidence, wider outcome unmet. |
| DEMAND-AC03 | Completed useful crossed cleanup at default 10M and decisive practical/code-quality improvement: failed; tiny-case subsecond engineering goal unmet. |
| DEMAND-AC04 | Coherent shared-owner metadata/ordinary-consumer qualification and reviewed delivery before acceptance: selected controls pass, overall acceptance unmet. |
| CP01 / CP-AC01 | Actual candidate/site/root/domain requests and pair backend implemented but not accepted for retention. No more tuning; the separate Level L baseline task selects dependency-aware exclusion while preserving independently qualified shared repairs. |
| CP02 / CP-AC02 | Ten selected owners and loop/root functional controls pass; crossed fallback runtime is correct. Required completed useful default-10M cleanup fails; fallback is not completion. |
| CP03 / CP-AC03 | Evaluation/report completed with negative conclusion: insufficient elapsed benefit/default completion. This closes the assessment, not algorithm acceptance. No further tuning/tracing assigned. |
| CP04 / CP-AC04 | Bounded initial imported-hot selector and native host/summary repairs implemented, but actual expansion still blocked by existing callback/physical-placement checks. No tested alternative expansion or profitability result; simple contract-only linker approach not evaluated. Stopped unqualified. |

CP04's preserved research boundary was root image 0, fixed initial hot sites,
immutable imported providers, one generation, fresh register growth and original
call windows/exits/signatures, cleanup off. It introduced no native format/ISA or
new contract language. That attempted selector is not a completed lightweight
linker design and does not decide its feasibility.

<a id="future-complete-level-l-target-toolchain-profile"></a>

## Remaining complete Level L target-toolchain profile

Adrian's selected strategic direction is completion of the Level L research
toolchain. The [owning plan](../PLAN.md) records the completed local increments
and the finite prepared-inlining refresh; it does not close the whole profile.
All following criteria remain **open at complete-profile scope**. The next
implementation block requires its exact scope, owners and qualification, without
blanket new B/G language, self-hosting, ISA or platform approval. The profile
covers the full current UTF-8 RXAS grammar and current RXBIN007 six-section
record/feature inventory, raw/LZSS library and linked images, fixed-width extrema,
float bits, opaque payloads, selected providers, initializers, stripping and
runtime/task graphs. Future format/API/platform changes need their own decision.

Current assembler routes are L0 OFF, L1 compact legacy cleanup and explicit L2
legacy plus bounded aggregate-copy optimization. The rich `current` and SSA
cleanup strategies remain separate selections. These implemented local
capabilities and the native mechanical LP1 adapter do not by themselves deliver
the complete research L/B assembler/linker profile or close its TGT criteria.

### RXAS correctness checking roadmap

**RXAS-CHECK-01 / RXAS-CHECK01 — open.** Preserve dirty versus defined-unknown versus
invalid facts, independent components/flags/bindings/lifetimes and all feasible
handler/control entries. Known dirty reads may receive the approved transactional
clear/warning; unknown never licenses an invented clear. Mandatory original entry
normalization is not optional cleanup or an inliner profitability proof.

Cover aliasing read-before-write metadata operations, including the named
`METADECODEINST rX,rX` native defect at its owner, true argument/window bounds,
LINKARG invalid-input handling, handler-visible writes, executable metadata and
post-transformation validation. An unchecked invalid native result is no oracle.
Static checks do not simulate every signal route or replace runtime validation.
This roadmap serves TGT-AC04/08/11; bounded existing controls do not close it.

<a id="future-tgt-acceptance--retained-ids"></a>

### Complete-profile TGT acceptance — retained IDs

| Criterion | Complete outcome — all open at profile scope |
|---|---|
| TGT-AC01 | One bounded owned model for the whole typed/provenance profile, catalogue/schema identity, exact stale-rejecting summaries/proofs and independent constructed-model controls. |
| TGT-AC02 | Full UTF-8 RXAS through L with byte/source spans, literal bytes, precedence/EOF and independent syntax/binding/format/resource diagnostics. |
| TGT-AC03 | Semantic decode/encode/redecode of all six sections/current records/raw-LZSS/library-linked data, extrema/float bits/opaque payloads with independent and native-interoperability controls. |
| TGT-AC04 | Complete nonoptimizing assembly: symbols, literals, banks, fixups, tables and metadata; independent VM and instruction/graph oracles, with native defects diagnosed separately. |
| TGT-AC05 | Complete module selection/signatures/globals/initializers/providers/interfaces/stripping/relocation and graph/task resealing. Disabled inline changes only required references; enabled inline still requires wider INL/TGT-AC06/07 acceptance. |
| TGT-AC06 | One generated/handwritten expansion service covering once-only aliases/state/omissions/nesting/multiple returns, with causal retention and structural/runtime controls. |
| TGT-AC07 | Output/control/state, TRACE/source/conditions/context, module initialization, ownership and lifetime through every stage; physical-sensitive calls retained unless equivalent. |
| TGT-AC08 | Bounded input/output/work/decompression/graphs/expansion, malformed/truncated/unknown/repeated/interleaved/cancel/I/O failure and atomic last-good publication without partial mutation. |
| TGT-AC09 | Independent non-C/G grammar, constructed-record, real transform and handwritten DSL clients, plus representative compiler/library integration. |
| TGT-AC10 | Explicit seed/producer and optional install dependencies, relocated CLI and B service on agreed platforms; no forbidden native backend or research edge in product defaults/core L. |
| TGT-AC11 | Combined grammar/source/diagnostic/model/transform/validation/atomic-output tests, owner repairs and independent consumers, without universal-L claims. |
| TGT-AC12 | Prior profile/API approval, independent expectations/early source-emission review, focused checks, owning guides/limits and scratch cleanup; local, milestone and publication qualification remain distinct. |

<a id="future-tgt-steps--not-active"></a>

### Remaining TGT steps — next block to be selected

| Stable step | Dependencies / criterion served — next block unassigned |
|---|---|
| TGT-STEP01 | Agree complete profile/API/schema/platform and independent expected behavior before product work; AC01/12. |
| TGT-STEP02 | Owned typed records, bounded lifecycle, catalogue/schema and primitive consumers; AC01/08/09. |
| TGT-STEP03 | Complete semantic codec and raw/compressed independent/native round trips; AC03/08. |
| TGT-STEP04 | Full L grammar/assembler and required validation/diagnostics; AC02/04/08/11. |
| TGT-STEP05 | Complete selection/linking/relocation/graphs/stripping/delivery; AC05/07/08/10. |
| TGT-STEP06 | Shared scalar service/adapters and independent generated/handwritten integration; AC06/09. Earlier local scalar proof is only a subset. |
| TGT-STEP07 | Coherent wider call/duty/module/cleanup capability, with representability decisions at the owning contract; AC06/07. |
| TGT-STEP08 | Frozen whole-agreed-profile functional/lifecycle/delivery QA and reviewed closeout; AC01–12. No current increment implicitly invokes this milestone. |
