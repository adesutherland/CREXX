# RXAS inlining architecture and closed research scope

## Release 1 RXI1 inlining contract

Adrian approved this Release 1 design on 10 December 2026. In the target
toolchain, the shared LLIR v2 cloner [`llirinline`](../../../../lib/rxfnsl/analysis/llirinline.crexx)
handles in-module calls (including optional `arg expose` caller-slot aliasing).
After intra-procedural optimisation, pure-Rexx `rxas` ([`llrxi1capsule`](../../../../lib/rxfnsl/rxas/llrxi1capsule.crexx))
derives a capsule from the actual callee. Pure-Rexx `rxlink` ([`llrxi1splice`](../../../../lib/rxfnsl/rxas/llrxi1splice.crexx))
uses it to expand calls to the exact selected definition. The production SDK
contracts live in the [IR guide](../../../../langtools/doc/ir-design.md#inline-resolved-procedural-ir)
and [RXAS guide](../../../../langtools/doc/rxas-design.md#cross-module-rxi1-inline-capsules-and-batch-splicing);
the [plan](../PLAN.md#release-1-rxi1-inlining) owns PoC status and acceptance.

The current C compiler's I6/I7 AST and executable can disagree. Research
`llinliner2` can rebuild a module of size M for each of S sites, costing
O(S × M). LP1 uses a second prepared procedure and can leave argument-window
copies and private locals in the caller. Release 1 places semantic
normalisation in the assembler and shares the in-module cloner across
frontends. Frontends emit ordinary procedures. Their declarations carry no
authority to certify a cross-module expansion. See the [compiler audit](../../../../docs/planning/release-1/optimization-boundary-audit-2026-09-18.md)
and [LP1 comparison](../../compilers/doc/backend.md).

**Capsule production and consumption.** In O(I) time for I optimised callee
instructions, `rxas` summarises the six duties below and seals eligible bodies,
with a default cap of **40 instructions** inclusive. The compact binary payload in RXBIN 008
`META_INLINE` (tag 16) holds single-exit RXAS cells and constant-pool
references. Implicit-register forms such as `inc0` and `dec2` become explicit
operands before remapping. The header carries `RXI1` magic and
`isa_digest_u32` for the build's opcode catalogue. Only the assembler produces
the capsule. The digest checks schema compatibility. Each site uses the
selected callee's validated capsule and constant-time summary checks, then
applies a two-tier `O(|sites|)` **160-instruction** per-caller growth budget
(admitting small leaves of at most 12 instructions in lexical order before
medium bodies of 13–40 instructions so setup helpers cannot starve hot-loop
leaves). An absent, legacy, incompatible or ineligible capsule leaves the ordinary call.
The installed C tools still implement the string-payload contract described
in the [assembler guide](../../../../docs/ai-context/RXAS_ASSEMBLER.md).

### Five approved inlining SHRUGs

| ID | Allowed change and retained observation |
| --- | --- |
| **SHRUG-TRACE** | Diagnostic TRACE can omit the callee's call and return frames and describe transformed instructions and registers. Preserve available `.srcstep` coordinates and the effects of executable TRACE operations. |
| **SHRUG-SIG-FRAME** | A signal inside an expansion reports the physical caller's module and PC with the callee's source coordinates where available. The physical “called from” chain can be one frame shorter. The selected handler, payload and continuation still follow the VM contract. |
| **SHRUG-SIG-DEAD** | Removing a dead, otherwise unobserved computation or a dominated redundant guard such as `checkinit`, `checktype`, `ichkrng` or `bcheckrange` may remove its trap. An explicit `signal` or a required check on live work keeps its effect. |
| **SHRUG-SIG-ORDER** | Hoisting invariant constants or keys and forwarding pure typed copies may shift the PC or relative order of independent checks. Preserve dependencies and authored `sigcatch` and `sigtrap` boundaries. |
| **SHRUG-INTROSPECT** | Instruction counts, physical registers and PC addresses describe the transformed program. Executable address references still relocate. Operational access to a parent frame is covered by DUTY-REFLECT. |

### Six assembly-time summary duties

The assembler computes fixed-size facts during its linear pass. They let the
linker make an O(1) admission decision at a site. Unknown required facts keep
the call. Ordinary instruction execution, VM signal delivery and register
relocation retain their existing owners.

1. **DUTY-REFLECT.** Within the RXI1 profile, `rxop_observation_mask(op) != 0`
   or a call to a reflective BIF such as `value`, `symbol` or `sourceinfo`
   makes a callee ineligible. This covers `linkparent` (304) and
   `metaloadcalleraddr` (529). Protect caller regions that inspect their own
   frame through those operations or interactive TRACE. Apply the restriction
   to the affected region.
2. **DUTY-NUMERIC.** For a leaf or known non-numeric children, strip a dead
   numeric prologue when the rest of the body has
   `(other_ctx_read_union & 543) == 0` (all five numeric fields, 31, plus
   UNKNOWN, 512). A stripped prologue or a body that only reads inherited
   settings uses mode 0, with no save or restore. Mode 1,
   `CTX_DEFAULT_NUMSCI_18`, admits an entry-only `numsci 18,1,1` as
   idempotent where the caller is known to have those settings. A potentially
   signalling callee keeps the call if the caller has changed those settings.
   Live non-default writes in a non-signalling body use mode 2 to save and
   restore the affected fields. Live non-default writes with a possible signal
   require `NO_CAPSULE` because an abrupt exit would skip restoration.
3. **DUTY-SIG-POLICY.** A verified balanced Level B/G `SIGNAL_BLOCK` needs
   only local label remapping (`signal_protect_mask = 0`). For unbracketed
   `sigbr`, `sigcatch`, `sigignore`, `sighalt` or `sigtrap`, accumulate
   the touched maskable tags (2–31). Emit one `sigpush` per touched tag at
   entry before copied labels and loops, and reverse-order `sigpop` at the
   normal exit. The VM records the installing frame and its `stack_marker`
   for branch handlers. On a transfer to one, it unwinds younger saves to
   that marker, including in the same physical frame, and restores handler
   entries and native signal modes. A `sigtrap` handler follows its existing
   call-action protocol, including resumption on SKIP. Reject unpushable KILL
   policy changes, unequal save stacks at CFG joins, and pops below an active
   local handler's marker. See the [handler installation](../../../../interpreter/rxvmhandlers_control.inc)
   and [VM unwind](../../../../interpreter/rxvmintp.c).
4. **DUTY-REFLIFE.** A body that creates no reference to callee-owned locals
   adds no reference expiry. If it creates one and cannot signal, emit
   `refexpire` for each affected owned local at the single normal exit.
   Possible signalling with such a local requires `NO_CAPSULE` because
   ordinary exit instructions cannot expire it on an abrupt transfer.
5. **DUTY-ALIAS.** Map each borrowed argument slot to its actual. Preserve
   authored by-value copies and direct `arg expose` mutation. Stage the
   returned value in `rRetTmp` and copy it to `rDst` at the exit seam,
   including when result and actual alias (`call1 r0,f(),r0`). Preserve the
   zero-argument CALL's destination clear if a signal could precede a definite
   result write. Actual arity must cover the highest fixed argument referenced.
   An omitted optional value can occupy a null slot with presence bit 256
   clear. Record writes to a formal in `formal_wmask`, including an attribute
   mutation through that formal or a known alias. Use the catalogue's
   `attributekind == SET` and `attributeobject` operand as well as direct
   register writes. A setter changes the child even when its direct register
   write mask is zero.

   RXI1 requires **zero active Tier-1 links** (`link`, `attrlink`, `linkarg`
   or `reflink`) across an instruction for which
   `(executioncontinuations(op) & 14) != 0`. The mask covers SKIP (2),
   HANDLER (4) and UNWIND (8), including callback continuations. TERMINAL
   (16) alone ends the VM run and cannot transfer control to a surviving
   frame. Balance links before normal exit. A real frame discards its local
   bindings on return or unwind, but an expanded callee shares a surviving
   caller frame whose registers must stay valid. A later `unlink` during
   register reuse cannot discharge that duty on a catchable path.
   The general [scalar attribute demotion](../../../../docs/ai-context/RXAS_ASSEMBLER.md#read-only-scalar-attribute-loads)
   can replace a read-only `attrlink` with a typed load before arithmetic or
   a loop. Apply the link rule to the resulting instructions. It depends
   only on the ISA binding and continuation contracts.
6. **DUTY-MODULE-SCOPE.** A cross-module site requires `uses_globals == 0`,
   `module_has_initializer == 0` and `calls_module_private_proc == 0`.
   Each module owns its global bank and private procedures. In-module cloning
   retains that ownership.

**After splicing.** The linker batches all admitted sites in a single rewrite.
Only a caller with at least one expansion goes through the assembler’s shared
linear/bitset cleanup. It folds constant `brflags` and branches and removes
unreachable code, eliminates single-use marshaling copies and dead nulls,
applies the local-borrow-ref simplification, then compacts locals by linear
scan. Preserve aliased storage, contiguous call windows and handler-visible
lifetimes. The linker then strips `META_INLINE` by default. For a library
linked with `-i`, any retained capsule and pool references must still
describe the selected procedure after rewriting and relocation.

## Ownership and qualification boundary

The sections below retain the earlier research contracts, independent fixtures
and open INL/TGT criteria. The [stopped-approach record](../PLAN.md#stopped-approach)
records the disposition of the former interpreted optimisation programme.

The [IR guide](../../../../langtools/doc/ir-design.md) and
[RXAS guide](../../../../langtools/doc/rxas-design.md) own implemented shared APIs;
[RXVM](../../../../docs/ai-context/RXVM_INTERPRETER.md),
[RXAS](../../../../docs/ai-context/RXAS_ASSEMBLER.md) and
[RXLINK](../../../../docs/ai-context/RXLINK_LINKER.md) own execution and formats.
The [active plan](../PLAN.md#active-strategy) owns Release 1 delivery and the
disposition of the native RXIR comparison.

## Compiler-produced inline form — separate selected approach

In the retained LP1 experiment, a [compiler-owned adapter](../../compilers/doc/backend.md#ownership-and-public-surface)
supplies a normal callable and an ABI-normalized inline form from the existing
research G static procedural IR, shared generic cloning and a bounded mechanical
native linker consumer. Its selected functional panel is qualified locally.
The [prepared-body reference](../langtools/doc/rxas-design.md#prepare-a-compiler-owned-inline-body)
owns the implemented protocol. The compiler owns all semantic
normalization: argument/result and reported alias contracts, required COPY
effects, owned lifetimes, one normal continuation, and numeric and signal
entry/exit guarantees. Signal policy must remain untouched or be restored on
exit; this is mandatory, not an optimization hint. Normal and nonlocal exits
must preserve those guarantees, including the VM's required boundary metadata.
Read-only argument bindings and read-only referents are distinct promises.
If a conforming inline form cannot be constructed, emit only the normal callable.

The experimental LP1 linker trusts a valid compiler- or author-declared contract like an ordinary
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
RXBIN record or ISA. The selected local functional panel qualifies actual
expansion for the admitted static G profile, not wider language or delivery
acceptance.

## Outcome, placement and core boundary

Exact in-module expansion, exact-selected cross-module expansion and independent
producers share the same call, ownership and exit duties. A shared target
service must not require compiler AST payloads, fake calls/frames or a private
proof framework.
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

The following contracts record the experimental RXBIN 007 design. The
retained Level L target still models these forms. Production RXAS 1.0 retired
the inline directives, exact private selectors and checked entry annotation.
It expresses executable cleanup in ordinary instructions and retains a call
when expansion cannot preserve its duties. RXBIN 008 reserves the former
header `feature_flags` word at zero. See the [assembler guide](../../../../docs/ai-context/RXAS_ASSEMBLER.md#1-assembler-pipeline)
and the [container specification](../../../../docs/ai-context/RXBIN_SEMANTIC_GRAPH.md).

### Static inline diagnostic frames

Feature 9 used `.inlineframe` and `.inlinemap` to describe logical source
ancestry and half-open ranges. Validation checked identities, parents,
source and code boundaries, and procedure ownership before relocation or
stripping. These diagnostic records required no hot-path frame allocation
and conferred no authority over cleanup or physical frames.

### Executable cold-exit boundaries

Feature 12 used `.inlineregion`, `.inlinerange` and `.inlineexit` to describe
the duties of a selected departure. Literal or saved owned-local numeric
fields, owned ENDLIFE roots and typed binding actions preserved phase, ancestry
and slot ownership. The design unwound real children first, copied the selected
handler before cleanup, then restored crossed regions inside out. Normal,
internal and resuming paths bypassed the cold plan. When facts were unknown,
the optimizer could retain the required rows without solving whole-value or ABI
properties merely to prune metadata.

### Borrowed private globals and exact calls

Feature 10 used `.inlinedprivate` to bind an owned prefix and a borrowed suffix
of local slots to an exact provider. Borrowed slots survived optimization and
were excluded from implicit retirement. The linker sealed public exact source
selectors. Unsealed internal selectors conferred no authority. QGR1/QPR1
private references retained their provider identity across relinking without an
export or synthetic call. The design preserved initializer, cycle and poison
behavior and the original capture timing.

### Program-default entry and initializers

Feature 11 used `.entry=program-default` to declare the VM's root signal and
numeric defaults. The annotation established neither initializer readiness
nor clean recycled locals. Ordinary helpers inherited unknown context. An
inline expansion had to preserve initializer entry checks and avoid triggering
an initializer on an untaken path. Production still uses `META_INITIALIZER`
records. The VM runs initializers once per mutable module instance, checks
initializing lineage and preserves failure on subsequent entry. See
[module initializers](../../../../docs/ai-context/RXLINK_LINKER.md#module-initializers).

## Shared Level L ownership and facts

The existing catalogue, CFG, exact target model, typed remapper, summary and
analysis services are the single owners. Components, individual flags, storage
active/base/entry/slot, identity/descriptor ownership and native COPY resources
are distinct. Possible writes are not definite kills; defined unknown is not
dirty. Proved dirty-entry clears/warnings are transactional and must not clear
borrowed values or an already-defined path. See the guides for public APIs;
research experiments are not qualified merely because a focused owner test passes.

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

Maintained controls and runtime-correct retained calls establish only their
admitted semantic profiles. They do not close the complete standalone or target
criteria below, nor establish general code-quality or delivery readiness.

## Unmet standalone acceptance — retained IDs

These remain unverified at complete-profile scope. They preserve semantic and
qualification duties, not a performance gate or an implementation queue.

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

<a id="future-complete-level-l-target-toolchain-profile"></a>

## Remaining complete Level L target-toolchain profile

The [retained-contract boundary](../PLAN.md#retained-contracts) preserves these
unverified language, runtime, resource and delivery duties. They are not a
selected implementation block or a reopened milestone, and confer no blanket
new B/G language, self-hosting, ISA or platform approval. The profile
covers the full UTF-8 RXAS grammar and the six-section RXBIN record inventory,
raw/LZSS library and linked images, fixed-width extrema, float bits, opaque
payloads, selected providers, initializers, stripping and runtime/task graphs.
RXBIN 008 defines the current format. The feature numbers
above refer to the historical 007 design. Future format/API/platform changes
need their own decision.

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
