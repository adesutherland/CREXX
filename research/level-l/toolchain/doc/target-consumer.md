# Research assembler and target analysis

These contracts describe the frozen assembler sources. Standard builds exclude them. The [plan](../PLAN.md) records their status and the independently runnable controls. Source paths for the experimental target and commands are relative to the research toolchain directory.

The retained optional research command `llrxas` implements the current public
RXAS syntax, defaulting to optimization OFF. It uses the prepared Level L grammar and
generated opcode catalogue, preserves physical procedures/aliases/fallthrough,
and owns operand binding, constants, metadata, layout and fixups in Level B.
Its private `rxllbincodec` provider passes only resolved cells and existing
RXC7/RXD7 records to the common binutils semantic-graph/codec owner. It invokes
no native RXAS parser or assembler. The OFF route constructs no optional
analysis or register renaming; explicit optimization routes are described by
the Level L service. Level 1 runs the compact legacy families. Level 2 also
optimises eligible aggregate copies and counted binary byte-copy loops.
These optional transforms retain their independent component and runtime
controls. For byte loops,
the physical optimiser can move eight bytes per iteration and leave the
scalar code to handle short spans, boundary bytes and recovery.
There is no general throughput/resource-readiness or production claim.
Neither route constructs the rich `current`/SSA adapter. Numeric optimization
defaults and resource threshold values remain unchanged. Ordinary Level L RXAS
commands warn and continue past estimated work/logical-byte thresholds; direct
library calls outside an advisory scope remain strictly bounded. Real
arithmetic/representation, ownership and validation failures still reject.
The [tool resource policy](../langtools/doc/rxas-design.md#tool-resource-policy)
owns warning fields, scope lifetime and cumulative accounting.
Its aggregate consumer distinguishes whole-procedure backing exposure from a
private child pointer slot: ordinary CALL actual and result handles can expose
backing even before a candidate COPY, while a private slot rebind need not
write its old pointee. Call indexing captures guard/count tokens once, freezes
coarse exposure before private-count refinement, then builds the final index;
initializers remain before count capture, and unknown counts keep coarse
windows. Canonical binding recipes establish successful captured-descendant
provenance without an additional exact-path identity demand. Owned slot,
alias, bounds, lifetime and borrow-closure checks remain required; different
paths alone prove no physical heap independence.
Ordinary signal resumption is separate from COPY-hook callbacks. An inherited
SIGCALL may mutate the original after capture and resume past a failed check;
such a window must retain its snapshot. Pointer cleanup does not establish
captured-value stability, and checks retain their authored positions.
Existing native tools bootstrap its image; ordinary
invocation needs no native assembler and does not replace the native tool.
The [service contract](../langtools/doc/rxas-design.md#assemble-physical-rxas-with-optimization-off)
owns its optional package, bounds and capability limits. The
[selected LLVM/RXIR strategy](../PLAN.md#active-strategy)
owns new Level L optimisation and native-provider delivery. The native pipeline
and encoding profiles described below remain native-tool contracts.

### Level L target-analysis consumer map

The research Level L target owner is `lib/rxfnsl/target/`. The foundation
contains independent target services used by ordinary cleanup, normalization
and API consumers. Experimental general-inliner source is not a baseline tool
or a delivered inlining capability.
Abandoned `llinline`, `lltargetfacts`,
`llcleanup`, `lltargetrecipe` and the receipt-driven CLI are removed. There is
no fake-scope executor, recycled-value history or clone-permission certificate
in the shared baseline.

| Service | Published contract | Maintained independent controls |
|---|---|---|
| `lltarget` and target IO | Checked owned records, truthful source identity, `.entry`, `.inlinedprivate`, diagnostic frames and executable regions/ranges/phased exits. Owned local extent excludes the borrowed private-global suffix. Region ancestry, half-open ranges and action ordering are validated before publication. | `target-cold-metadata`, `target-program-defaults`, `io-service` |
| `lltargettransfer..profile` | Canonical typed references and ordered component/flag/context/policy/callback effects. Numeric reads and writes are separate. Terminal signal-instruction misuse is distinct from a requested catchable event. Cleanup-only finalizers and ABI-3 numeric synchronization are not Rexx callbacks. | `target-transfer-cfg`, `target-canonical-flow`, `target-activation-abi` |
| `lltargetcfg..graph` | Bounded normal/table/call/return control, owner-qualified retained handler cold roots and authored SIGNAL terminal/unwind boundaries. Generic indexing includes cold ingress; independent operational profiles retain their explicit event edges. Static region/exit metadata preserves real cold-cleanup duties without per-origin implicit routing or saved-history enumeration. | `target-cfg`, `target-signal-cfg`, `target-generic-flow` |
| `lltargetflow..analyse` | Separate slot/active/base/entry/storage identities; published subvalues and individual flags; conversion dependencies, aliases, ownership, reference lifetimes and liveness. Cold roots receive independent incoming state; scoped handler reads and returning-handler writes preserve relevant observations and normal continuations. Whole-policy/save-stack query APIs and their flow forwarders are retired; unavailable information is unknown. `conversionat/conversionon` check captured source component/context identities. | `target-flow`, `target-generic-flow`, `target-binding-recipe`, `target-site-facets` |
| `lltargetsummary..analyse` | Direct/transitive may/must/unknown procedure effects, finite normal-return existence, independent call layout and storage footprints. `outwardeffect` describes an actual retained call after normal return. `contextrestoration` reports changed fields, literal/saved GET/SET choices, ordinary return sites and potential cold edges; it grants no CALL deletion permission. Cold actions contribute edge effects, not reads at metadata declarations. | `target-summary`, `target-context-restoration`, `target-execution-context` |
| `lltargetnormalize..normalize/explicit/bindings/placement` | Atomic owned-local dirty-read clear/warnings, original-layout explicit-index decoding, and canonical compound borrowed-binding lowering. `bindings` selects multi-step g/a1+ UNLINK recipes by typed effects, preserves ordered scalar capture and field/setter behavior, and leaves unrelated catchable fused instructions intact. Shared `placement` checks reachable ordinary child and feasible signal-handler physical observers, optionally reusing exact flow. Checked main and its private exact descendants use a closed source call/handler inventory, including ancestor-installed handlers, without solving inherited destinations; signal CFG/cleanup uncertainty remains separate. Exposed/additional ingress, initializers and unclosed callback/foreign routes retain unknown. Unknown, invalid and exhausted requests retain the exact input. | `foundation-normalize`, `target-normalization-site`, `target-normalization-preservation` |
| `lltargetremap` | Checked typed register/reference/source/metadata relocation, exact module/global providers, affine register growth and `mapping.banks(function,prefix,suffix)` for an owned prefix plus borrowed suffix. Bank mapping preserves argument-relative addressed references; packed windows still require a separate call-layout proof. Generic same-activation event correspondence is independent of inlining admission. | `target-module-remap`, `target-bank-remap`, `target-cold-metadata`, `target-correspondence` |

The controls live in `research/level-l/toolchain/tests/`. Constructed rich
profiles exercise generic algorithms independently of the native catalogue;
ordinary RXAS controls check its projection. All call transfers execute their
ordered canonical capture/action program. Absence of a callback does not permit
skipping argument/result capture or retained-child state restoration. The catalogue remains the one
instruction-behavior owner. Owned-root retirement facts follow the VM surface: previous owned reference
roots and finalizing payload obligations have retired. Non-finalizing native
payloads may still be dirty, so entry alone cannot declare value copies or
ownership transfers unnecessary. Current contents, attributes and capacity are
not invented empty. Transparent COPY hooks and root external copyback retain
actual value/ownership effects; ordinary native/host calls retain their separate
execution effects.

Checked body `records()/record(n)` queries use the target module's prepared
procedure-record index. `profile.localdependency()` supplies exact static local
call dependencies without point solving. `analysis.scoped()` runs the same flow
solver over a checked procedure/dependency scope; the default analysis remains
whole-owner. Use `includes()` and tri-state `reachability()` for scoped clients:
omitted facts are unknown, and exact omitted inventories reject queries.
`lltargetsummary..analysis.sites()` binds site queries without eagerly solving
transitive procedure summaries; procedure queries upgrade within the same total
allowance. `target-bodyview` and `target-scoped-analysis` own the index, scope,
copy/expiry and bounded-upgrade controls. The [target guide](../langtools/doc/rxas-design.md)
defines these interfaces and provider-cohort revalidation in detail.

Canonical profiles project a typed `.entry=program-default` through
`profile.programdefaultresponse(functionid, signalname)`. The root's initial
table comes from the VM catalogue, including IGNORE and SILENT_HALT. Private
children inherit it only through the existing checked acyclic exact local-call
closure, with policy/pending changes, unknown callback policy, foreign/dynamic
calls, exposed children and other incoming entries left unproved. This query
describes entry policy; authored changes and reachable callback policy gaps
remain point-local CFG alternatives. It does not assert all-HALT or clean values.
CFG `program-default-ignore` and `program-default-ignore-async` exposures name
pure IGNORE continuations, with no returning foreign handler and no associated
value havoc. Synchronous IGNORE skips the faulting operation; asynchronous
IGNORE resumes its committed normal successor. Inherited and handler-call
exposures retain their conservative state invalidation. `target-flow` covers
the scalar loop, mixed signal outcomes and unmarked/authored-policy negatives.

Factories retain owned values rather than handles into their own temporary
result fields. Public operations bind self-interior handles on the stable
receiver. Prepared copies of the same frozen revision rebind private indexes,
including nested address and record-list references; a new graph revision
revalidates them. Already-issued external views remain tied to their original
owner and expire when that owner is replaced or retired. The helper-return and
prepared-copy controls in `target-cold-metadata` cover this lifetime boundary.

Keep exact module, catalogue revision, profile, selected binding and flow
owners alive together. Stale or foreign evidence is invalid. Missing body,
unknown signal destination, unrepresented/incomplete numeric fields, opaque
external effects and exhausted path/work/byte limits remain explicit unknowns;
none proves absence. Recursive may summaries use bounded fixed points; must
queries cannot prove themselves through recursion. Repeated queries share
cumulative allowances and failed requests do not publish partial results.
A numeric delta with an asynchronous, terminal or callback edge is not itself
an inlining refusal: its separate mapping/control duties still need evidence.

Flow states use one analysis-owned immutable cell arena. Its local descriptor
IDs identify the complete abstract tuple, including literal owner fields,
conversion dependencies, aliases and origins; states retain explicit sparse
membership. Descriptor IDs are distinct
from semantic value IDs, which may be zero for different phi values. Hashes only
select candidates for exact tuple comparison. Before/after, incoming, edge and
call-capture maps, together with exceptional replay caches, own sealed checkpoint
IDs. Unchanged states share that checkpoint; the first actual mutation explicitly
copies all mutable mapping, lifetime, capacity and sparse-index arrays. Ordinary
Level B object/array assignment remains a deep copy. Sparse joins visit each
coordinate once and skip descriptor work for equal arena IDs. Work charges
hashing, collision comparisons, unions and copies; retained byte charges count
each arena descriptor and live checkpoint once, permanent index/empty-slot
storage, and simultaneous construction/resize scratch. Replacing a map or
retiring a replay cache releases its checkpoint ownership. Complete terminal
and unwind sinks remain lazy checked transitions from frozen source states;
single-sink queries do not retain replay checkpoint slots. Ordered descriptor
ID pairs share bounded memoized joins. A bounded header and payload endpoints
select hash candidates; exact comparison still checks the complete tuple.
Sparse joins obtain implicit unknown/entry defaults from the same arena's
checked template-ID cache, without adding explicit state membership. A join
computes its final tuple before
one constructor, and state detachment copies arrays directly through borrowed
inputs rather than temporary array-return values. An exhausted origin union
keeps its explicit limit through alias and conversion reconstruction; it
cannot regain complete provenance from the normalized empty origins array.
Sealing consumes a private working state by transferring its owned scalar
arrays into a fresh checkpoint slot with ordinary MOVE, then installs the
caller's immutable handle. Working-state interior references do not escape
this boundary, and surviving copies own separate arrays. Already sealed states
only acquire another checkpoint reference.
The operational executor carries descriptor IDs through capture vectors,
deferred postwrites, ordinary transport, definite/possible writes and resumed
callback havoc. Input-independent action/domain definitions and literal returns
have analysis-local template IDs. Dynamic source values, aliases, origins and
conversion dependencies remain inputs to shared arena operations. Public fact
queries materialize descriptors; formal return instantiation does so only when
its borrowed origin or alias relation needs a new caller-specific result.
Cached action rows contain IDs without weak arena links, so copied analyses
resolve them through their own arena and query allowance. Existing cached ABI
fact objects retain their producing analysis; a structural flow copy does not
re-own those facts. ABI queries after retiring that producer require a fresh
analysis.

`SIGBRV` installation records a slot without reading its old value. On a
successful delivery edge, the shared flow resolves that slot in its physical
owner after cold cleanup and defines an initialized `rxfnsb.runtime_signal`
with the published six-attribute layout. Its contents are unknown, defined
values; the overwritten value contributes no old dirty origin. Exact
`edge.policyinstallation()` identity keeps different installations and ordinary
incoming paths separate. The native catalogue supplies `policybindingoperand`,
`deliverytype`, `deliveryattributes` and `deliveryinitializedflag`; Level L does
not infer this contract from an opcode name.

The VM completes raw payload value COPY before final shell publication.
Transparent ownership hooks and cleanup-only finalizers add no reentry or
signal route during that construction. `flow.deliverycallbackat(edgeid)` keeps
its checked edge/owner boundary; native payload COPY alone provides
no executable callback or recursive hook-absence obligation. Actual payload,
reference and lifetime observations remain separate. Publication zeroes the
destination and resizes its owned child storage before installing the shell.
The rich owner retains its existing conservative reset/resize invalidation and
continuation pin for those actual child/lifetime effects, then publishes the
known shell facts. This is not a callback or signal-world proof demand. Missing
owner/slot/layout facts remain conservative, without declaring a handler label
unconditionally typed.

The [five exit duties](inlining.md#five-exit-duties)
and [shared typed analysis contract](../langtools/doc/rxas-design.md#shared-typed-target-analysis)
own these semantics. The independent controls qualify their stated component
scope; they do not establish a complete assembler/linker or general inliner.
