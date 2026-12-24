# Compiler IR to RXAS

## Level B

The [B backend](../levelb/README.md) records typed values and mutable
locations separately. It freezes operation signatures before creating a
checked LLIR v2 module. Argument slots for eligible exposed formals map to
caller slots through `llirinline`. Value arguments are independent inputs.
`llirservices` owns semantic simplification. The selector verifies each
instruction with `llrxas` and the generated catalogue, then returns the
writer's complete chunks. Physical optimisation, RXI1 sealing and cross-module
expansion belong to the assembler and linker.

The numeric prologue sets the procedure defaults or constants before the
first body operation. An inherited setting keeps its caller value, so the
selector uses individual setters for the remaining components. Calls that
need their own context retain their frame. Counted calls own a disjoint
range containing the count followed by the argument cells. A value tail
can update these private cells. An exposed tail links them to the caller.

## C and G

The backend emits RXAS for the current [Classic C profile](levelc-conformance.md)
and the admitted typed G profile. `llrxc-c` and `llrxc-g` are separately selected
commands. The existing `rxc`, `rxc-c` and wrapper routes retain their product
roles. Optional shared IR optimisation precedes selection. STEP11 locally
delivers same-frontend C INTERPRET and Rexx source calls through a separate IR
execution route; it does not assemble runtime source. Full compiler,
delivery/platform acceptance and replacement retain their gates in
[PLAN.md](../PLAN.md). See the [C user guide](levelc-user-guide.md) for current
commands and the [dynamic architecture](levelc-architecture.md#dynamic-execution-strategy)
for the compiled/IR bridge. Earlier STEP04/05 examples retain their stated profiles.

## Ownership and public surface

```rexx
import llgcompiler
import llir
request = .llgcompiler..request(source, artifacts, 'example.crexx')
if request.status() <> 0 then say request.diagnostic()
else do
  output = request.output()
  say output.text()
end
```

`source` is binary, preserving exact UTF-8 source bytes. `artifacts` is one
explicit directory of target import images. The optional arguments after the
filename are semantic/source budget (1,000,000), nesting (512), emitted bytes
(67,108,864), registers per function (65,536), and `optimise` (1). Zero disables
shared IR optimisation without disabling construction/emitter cleanup. The
work and byte limits also bound the optimiser; phases have separate logical
budgets, not a combined memory/CPU cap. These are protection limits,
not throughput promises. Exhaustion fails the request and exposes no partial
successful output. Register budgets below 16 are invalid.

This `optimise` argument does not select the target cleanup service's
`engine='current'|'ssa'`. Compiler requests call the shared IR optimizer and
their language selector; the selector uses checked target records and register
assignment. It does not invoke either target cleanup producer. Assembler
optimization is a further, separately controlled stage.

The implemented [compiler-prepared inlining contract](../../../../langtools/doc/rxas-design.md#prepare-a-compiler-owned-inline-body)
provides a consumer of the existing static G procedure profile, qualified for
the selected local checks. Compiler-owned resolved site and
formal/presence/result maps feed generic IR cloning; language operation names do
not become generic L policy. Normal callables remain independently usable. LP1
prepared RXAS bodies carry compiler-owned normalization and use a distinct tag in
the optional `META_INLINE` envelope, separate from native RXC's I4–I7 AST forms.
The linker validates and remaps the declared splice ABI; it does not discover
source-language semantics or re-prove instruction bodies. Native B stays the
build seed, and Classic C activation/pool/dynamic calls stay on their present
ordinary-call path. The G profile selects its own compiler independently.

The G service runs ordinary semantic optimization before selecting one original
generation of exact local static calls through shared `llirinline`; direct
recursive sites remain calls and cloned inner calls are not recursively revisited.
The returned graph is emitted without another reconstruction that would stale its
clone coordinates. Its caller/callee origins and disjoint physical instruction
segments produce existing diagnostic inline frames/maps. Normal procedures remain.

The same selector also emits private `llpN` prepared carriers from this IR. G
supplies its fixed numeric snapshot and current stable scalar/no-policy/no-reference
profile to shared `llrxasinline`; the latter owns LP1 and the common numeric and
return mechanics. Selected-body catalogue context inventory excludes the normal
unconditional NUMSCI. Integer-only carriers therefore have no numeric scaffold;
context-sensitive carriers save before changing fields and restore normal/cold
departures. Optional arguments retain original presence bit 256 in `a1..aN`,
defaults stay provider-owned, and formal values retain required COPY ingress.
No binding proxies or blanket scalar cleanup are synthesized. The existing G
profile still excludes exposed/reference arguments and varargs.

The shared IR consumes G's existing logical scalar codec/calling contract.
Argument reads, private-slot forwarding and returns transport immutable typed
values; they do not describe the ancillary components of a whole RXAS register.
This is the same value abstraction used by the existing ordinary IR optimizer.
The G adapter may therefore bind immutable supplied/returned values directly,
while mutation remains in fresh private slots and original presence stays
independent. This is not a target-level assertion that scalar VM storage has no
payload. Native LP1 splicing retains actual selected COPY operations and their
published hooks; arbitrary raw-register/native-sidecar interoperability is not
newly qualified by this research increment.

The G selector carries this distinction into its instructions. Private typed
slot LOAD/STORE, `fromtruth`, unary positive and conversion staging use `ICOPY`
for integers/Booleans, `SCOPY` for text, `FCOPY` for float64 and `DCOPY` for
decimal. These transports copy the component described by the exact verified
IR type. Text retains its bytes and Unicode metrics/certificates; its lookup
cache is VM-private, and no integer cursor belongs to a G text value. Float
transport performs no arithmetic or formatting, preserving signed zero.
Decimal transport copies its payload or absence without numeric-context reads,
rounding or signalling. Conversion staging writes a fresh private result before
the existing conversion instruction; it never rewrites a borrowed argument.
Formal/optional supplied ingress, outgoing argument capture, LP1 result COPY
and physical RET retain their whole-value ABI operations and published effects.
Dead setup, control simplification and register assignment remain shared target
service responsibilities; the selector adds no private analysis or allocator.

After shared slot forwarding, the G selector uses the exact shared graph's
`slotreads(slot)` count to omit storage and stores for private slots with no
remaining reads. It still evaluates every input producer and its effects. This
is a selection omission, with no graph reconstruction, scalar solve or new
dead-store framework. Loaded slots remain, and current G has no slot address,
escape or local-variable TRACE binding that could observe an omitted store.
Normal function numeric entry is separate from per-expansion cost.

Before assigning cells, the common G selector uses the exact shared IR
definition/use index to select supported single-use integer constants as
immediate operands. The existing constant codec still validates/formats them,
and the RXAS catalogue must admit the resulting operand signature. Multiuse,
unsupported and cross-inline-frame constants keep their register definition.
A total integer comparison whose sole adjacent same-block use is the branch,
optionally through one single-use truth operation, can select a direct branch
through the catalogue's comparison/branch mapping. Matching inline-frame
ownership and source anchors are retained; true fallthrough selects the inverse
branch. Other comparison families and reused/cross-region Boolean values keep
ordinary materialization. Omitted producers receive no cell, so this construction
does not remove or weaken the allocator's required scalar-reuse resets. The
same plan feeds ordinary, local-inline and LP1 emission/context inventory, under
the existing target-work allowance. Calls, whole-value ABI transport, optional
presence and failure/result behavior remain separately selected.

Selected local normal Debug/rxbvm qualification covers immediate-left operand
normalization/inversion, reused Boolean/literal retention and a genuine counted
call-window register refusal, alongside the existing G/LP1, allocator, metadata
and native prepared-link controls. Generated and independently authored hand
witnesses agree. The matched profiling-off Release stream comparison confirms
useful instruction/frame and runtime reductions for that synthetic consumer.
This is finite G construction research qualification; broader compiler,
platform, installation and release acceptance remain separate.

The maintained [stream caller](../tests/inlining/stream-caller-g.crexx),
[provider](../tests/inlining/stream-provider-g.crexx) and
[independent direct RXAS target](../tests/inlining/stream-hand.rxas) supply a
focused synthetic hot cross-module comparison. A cold native-B
[input bridge](../tests/inlining/stream-input-b.crexx) reads
`CREXX_PREPARED_RECORDS` (1..100000000) and `CREXX_PREPARED_SEED` (0..65535);
missing, nondigit and out-of-range input exits with status 2. The G caller owns
the repeated loop, and the G provider updates its 16-bit state for each cyclic
byte. Final state and cumulative state checksum are the only output. Count 3
and seed 7 give `127` and `227` on separate lines. This is neither a
cryptographic checksum nor an application-throughput claim.

An independent value oracle uses, for completed-record count `k`,
`q = k div 256`, `r = k mod 256`, then
`state(k) = (seed + 23*k + 17*(32640*q + r*(r-1)/2)) mod 65536`.
Summing these states gives the cumulative checksum. The joint byte/state period
is 131072 records, so an oracle can sum a bounded period/tail rather than repeat
every timed update. Its full-period sum is 4294901760, independent of seed.
For an isolated link-expansion comparison, off/on links must consume the same
ordinary-optimized caller/provider objects and select the hot site's actual
assembled procedure/ordinal; compiler `-n` disables other IR optimization too
and is not an isolated cross-module-inlining switch. Retain source/TRACE,
runtime/configuration inputs and the ordinary provider. Inspect the hand target
before generated output, and keep retained metadata/cold procedures distinct
from executed per-record instructions.

The qualified stream comparison demonstrates useful mechanical LP1 expansion,
with the normal call boundary and provider numeric entry removed. The selected
common-selector construction removes that consumer's single-use integer
comparison/truth and literal backing, including its associated reuse resets.
Outgoing argument capture/count/presence and window cleanup remain, as do the
carrier's whole-value ingress/result COPY, private stores and a larger caller
frame than the direct hand target. LP1 itself performs no generic cleanup of
those producer/assignment costs.
Shared target cleanup and register assignment own any further proved reduction;
the G producer and ordinary whole-value ABI retain their semantic obligations.
Root-only target cleanup also lacks exact foreign-callee effects: a legitimate
callee may inspect parent storage or continuation addresses, so an unavailable
provider body retains frame observations. Exact provider-context integration
remains separate work. The selected common-selector construction reduces only
its independently proved literal/comparison machinery; it selects no automatic
COPY/reset removal, new proof machinery or general-inliner restart.

C additionally appends optional `providers:llcbindings.binding[]`,
`routine_export:string` and `host_export:string` after those eight arguments.
Bindings select prebuilt Classic activation-packet exports, admitted ordinary
scalar B/G/RXPA procedures or explicit executable routes. Routine output supplies
a signed Classic wrapper; host output supplies a typed
`RexxClassicHostRequest -> RexxClassicHostResult` wrapper. The two export modes
are mutually exclusive. Empty defaults avoid provider work. The request anchors
checked selections before
borrowed frontend/backend work, including a `graph()`-first request. See the
[static-provider contract](levelc-architecture.md#call3-static-provider-contract),
[Group 2 scalar/host contract](levelc-architecture.md#group2-calls-host-proposal) and
[CLI guide](levelc-user-guide.md#compiler-options).

`status`, `error`, `offset`, `diagnostic` and `output` evaluate the request once.
`graph` retains frontend inspection; `emissiongraph` evaluates the request and
returns the graph selected for emission. Query successful status before using
that graph. Its revision may differ from the frontend graph. The separate `llccompiler.rxbin` and `llgcompiler.rxbin` packages expose their
own B services; a consumer links the selected package with `rxfnsl.rxbin` and `library.rxbin`. The command I/O provider and
Classic target runtime are absent from that service package.

The request owns its frontend and backend;
the backend owns the frozen graph and the completed Level L output. A returned
output owns its chunks independently and survives the request. Requests share
no mutable compiler state. Repeated independent requests have maintained
controls; full concurrent-service qualification remains open. STEP11 supplies
bounded interpreted-source/IR/frame ownership for its locally qualified profile;
full dynamic and delivery/platform proof remains in PLAN.

An advanced caller can pass a frozen graph to
`.llcrxas..compilation(graph, artifacts, bytes, registers)` for C, or the corresponding `.lltrxas..compilation(...)` for the typed core. It exposes
`status`, `error`, `offset` and `output`. This target is deliberately closed to
unknown operation meanings: registering a generic Level L operation does not
implicitly grant it RXAS semantics.

## Structures and algorithm

| Structure | Contents and purpose | Validation |
|---|---|---|
| Source IR | Existing immutable Level L function/block/value/slot/origin records | Frozen module verification, entry/function ABI, language family, supported version, canonical extension shapes |
| Virtual cell maps | Integer arrays indexed by IR slot ID and value ID | Function-local identities; C entry-bound context aliases share a checked cell |
| Call window | Count followed by contiguous argument registers, outside every live slot/value | Maximum call arity measured before selection; result and arguments are disjoint |
| Selected instruction | Typed virtual operands, canonical opcode/effects/components/signals and origin ID | Optional `llrxas.program` admits records before assignment, including helper/window/cleanup and TRACE uses |
| Assignment | Whole cells, scalar intervals, unique owners and fixed/window constraints | Independent map/interference check, mapped frame budget, atomic rendering |
| Import cache | Package catalogs and checked callable signatures | B-only RXBIN007 reader, result/arity/type/optional checks and per-position presence masks |
| Classic DO facts | Function-local text keys, finite phase/owner stacks and hidden strong state registers | C-owned original/final protocol checks; no escaping state value or SDK lifetime rule |
| Output | Level L writer sections and owned origin-tagged chunks | Per-section and total byte budgets, finish/stream error checks |

Selection numbers virtual cells, runs the selector without output to determine
scratch/call needs, then records selected operations in stored block order.
The optional [Level L RXAS service](../../../../langtools/doc/rxas-design.md)
immediately admits typed operand fields and retains exact literal spans. It
assigns physical cells only after all selected helper work and observations are
visible. A request's register budget applies to that physical result; virtual
storage/work has separate finite bounds. This construction path also applies
when semantic IR optimization is off.

`r0` is reserved. Slots come first, then each operation's result. Scratch storage
is added only when selection uses it; Classic also retains its diagnostic
location. A separate call window includes the argument-count register and the
largest selected call's operands. The same selector is used for planning and
emission, including hidden conversions; Classic's cold failure-message call
requires two arguments. Main's wrapper uses two registers for G and sixteen for C.
The public minimum register-budget argument remains 16. Proved plain integer and
Boolean temporaries can reuse cells within one target block. Inclusive interval
endpoints keep simultaneous inputs/results distinct. Unknown signals/components,
addressed or owned storage, cross-label ranges, backedges and exceptional control
select conservative storage. A pinned cell retains unique identity but can move
as a whole before execution; ABI-fixed cells retain their index. Initial reuse
clears stale components without moving an object finalization point. No component
packing, speculative cross-block reuse or pressure spilling is implemented.
C supplies a combined target-work allowance of `output.bytes + 1000000`.
Record admission charges less than the selected-text byte bound already
enforced by C; the existing million-work allowance remains for finalization.
The addition is checked before constructing any target. Generic `llrxas`
defaults are unchanged, and dense allocation can still exhaust finite work;
the output/register limits and atomic refusal remain independent constraints.
Jumps to the next emitted block fall through, retaining its label
and resetting source/context state at that entry.
Classic counted/controlled DO adds one hidden owner per static key, outside
IR values and the call window. Owners initialize before fallible setup; helper
calls borrow them synchronously, and normal/transfer/fatal exits clear them in
the [approved lifetime order](levelc-architecture.md#approved-do-contract).
Grouping and state-free repetition add no DO owner.
A local call targets an internal `llfN` label; a block targets `llbN`. Source
identifiers never become assembler labels. Recursive calls receive independent
VM frames. G local calls are checked against the callee's exact IR signature;
Classic source units use required `(context, entry)` parameters and return a
fresh result-presence packet. Internal calls select positive checked entries in
one shared source body; see the [current C ABI](levelc-architecture.md#proposed-procedure-contract).

Supplied arguments are copied into the private window with flag 768; omitted
optional positions get flag 512 without constructing a placeholder value. The call
writes a distinct result register. The window is cleared after return. G callee reads test original presence
before selecting their fallback; sole-use literal defaults emit only on the
missing branch. Qualified G exports retain optional flags in `.meta`, and
provider-only files have no synthetic main. Classic's caller owns fresh
activation/bundle objects and copies borrowed pool/configuration references into
temporary call windows. The callee creates a private pool only when PROCEDURE
executes. Getters resolve live pool bindings through the bundle; receiver
aliases use the existing swap/restoration and unlink protocol. Argument/result
packets retain value semantics. Callee NUMERIC updates do not modify its caller's
activation or VM frame. Each admitted private PROCEDURE has its own pool; CALL
applies the returned presence packet to RESULT/.RESULT and drops both when no
value is returned. Authored bare RETURN checks function kind at the callee;
an expression receiving EOF absence fails44.1 at its invoking target.
Direct BIFs borrow metadata-checked raw argument vectors synchronously and use
the existing named entries. Generated callers inspect the shared context's
error flag and detail, release temporary aliases, then raise Classic SYNTAX at
the authored call site; successful calls retain condition delivery. Runtime
helpers may use the existing checked-error wrapper. The
[CALL contract](levelc-architecture.md#call-contract) owns the exact interfaces.
Main forwards VM `-a` arguments as an ordered presence packet.

The optional dynamic profile preserves the C body ABI and adds an
invocation-owned scope plus a finite inline dispatcher at resumable boundaries.
The shared dynamic service returns checked requests for compiled calls,
normal completion, owner RETURN/SIGNAL/EXIT or failure; only the selector maps
those requests to actual VM destinations. A suspended IR group resumes once
after its call completes. Runtime groups use the frontend-only `llcgraph` route
and neutral L executor, so the optional dynamic runtime contains no RXAS selector.
The [STEP11 contract](levelc-architecture.md#dynamic-execution-strategy) owns persistent
handler/private-pool state, source lookup, resource budgets and mixed-frame cleanup.

`rxfnsl-analysis` supplies the neutral indexed graph and structured effect/proof
services; the C-owned `llceffects` adapter retains C context identity and effect
premises. The existing once-bound entry-context check proves which slots/loads
denote argument 1. Those aliases share one cell, so redundant load/store copies
and result registers are absent even with semantic optimization off. Pool,
numeric, handler and callback mutation changes the context's contents without
rebinding its identity. It does not authorize pool-value caching or eliminate
activation/configuration, condition and cleanup work. CPROC/SIGNAL/DO/CLAUSE keep
their existing semantic proof ownership and ordering, including conditional R.

Both selectors consume per-function block/slot/operation indices rather than
repeated whole-module membership scans. C loop/command cleanup lists preserve
their prior order through indexed function membership. Shared runtime algorithms
and native C remain unchanged. Parsing/frontends depend only on core L; optional
analysis/RXAS packages enter at their first actual host consumer. Static C target
images contain the existing runtime without either package or a compiler.

## Semantics and literals

Source positions use request-owned `llsource.index` instances, one per source
in the graph. The Level L index also serves diagnostics. It owns line starts
and ends; lookup preserves byte offsets and Unicode scalar columns without
repeated whole-prefix scans. The compiler still owns RXAS `.srcstep` flags,
logical names and control-entry suppression rules; the generic writer only
transports the selected text and origin tags.

G selects integer, float, decimal, string and Boolean instructions directly.
Conversions use the matching VM conversion. String `||` uses `concat`, which
inserts no blank. Loose text comparisons use the VM REXX comparison family;
strict equality compares exact bytes. Binary64 constants are transported as eight exact bytes and
extracted with `bgetf64` using an offset register; they do not round-trip through
a decimal display string. A float negation multiplies by negative one. The VM's
ordinary textual formatting can display either zero sign as `0`.

A G decimal declaration retains the VM's absent decimal default, displayed as
`nan`. Its compiler-owned `crexx.g.decimal.default` operation emits `null`;
it is not manufactured as numeric zero. Other admitted defaults retain zero,
false or empty text. Existing ignored integer overflow policy stays unchanged:
an overflowing integer instruction leaves its destination unchanged. In this
backend a fresh destination begins at zero. No claim of checked arithmetic
exceptions is inferred from an ignored VM signal.

Classic operations call the B-written `llctarget` adapter and existing Classic
runtime. The executing C frame selects Classic numeric standard and installs
validated DIGITS/FUZZ/FORM at entry and after successful NUMERIC. Temporary
expression/BIF helper frames inherit those settings and borrow the context. Exact source literal
spelling, pool keys, unset reads, UTF-8 comparison policy, eager logical operands,
ARG uppercase/presence, numeric changes and Classic error codes remain distinct
from G. ARG preserves surrounding blanks. The static target links the standalone
B Unicode core, class library and Classic runtime; no G aggregate or compiler
dependency enters that target closure.

The backend independently recreates the supported semantic contract. It checks
extension field names/types/arity and rejects another language's operations or
unknown family versions. Constants use the backend's canonical codec, never a
foreign codec's formatter. A graph with a familiar type name cannot inject RXAS
through its formatting callback. All string/binary literal bytes go through one
quoting routine: printable safe ASCII is literal; quotes, backslashes, control
bytes and UTF-8 bytes use exactly two hexadecimal digits after `\x`.

Target import catalogs are read as data, not executed. The C selector's
`qualifiedtype` maps an explicit set of established runtime/compiler short type
names to their complete identities, preserving a leading `reference` qualifier.
It includes the Classic value, pool, activation, context, host, condition and
TRACE support types used by this ABI. Both argument and result checks use that
mapping. Unrelated namespaces sharing a basename are not equivalent, and no
general module/type alias resolver is implemented. C prepared provider
signatures retain the complete types projected by `rxcontract`; compiler
admission still decides which interfaces it can call.

## Source and errors

Each selected sequence retains its IR origin ID in Level L output chunks.
Source steps now use the complete single-line expression range, Unicode columns
and CRLF-aware lines. The backend translates exact, derived, composite and
synthetic origins into the existing RXAS flags. Multiline origins display the
first-line segment with composite provenance; the full byte range stays in IR.
Frontend-created routine setup and implicit returns carry derived origins.
Generated wrapper/handler regions explicitly clear the authored source anchor,
so they cannot inherit the preceding routine's location. The current VM printer
may display that empty source anchor as `:0:0`; it is not an authored location.
Improving that presentation is separate from this B-only repair.

General IR origins and the G frontend do not imply an authored clause identity;
their records retain clause ID zero. C's admitted clause-begin protocol supplies
actual statement-head identities. TRACE-capable C units retain these boundaries
as source metadata even when the clock proof erases executable begin work; TRACE
does not introduce DATE/TIME sampling. Retained scalar events name live produced
RexxValues, and the private handler reads the interrupted frame directly through
the shared B controller. The approved partial coverage and differences belong
to the [practical conformance profile](levelc-conformance.md#practical-trace-target).
The backend suppresses identical
straight-path anchors and location writes, but resets its emission state at
block entries because control-flow predecessors can leave different dynamic
location state. Different expressions on one line can still need separate
records. Debug metadata is address-associated, not an executable TRACE print.

The service preserves deliberate logical relative filenames and `<source>`;
absolute Unix/Windows/UNC physical names become basenames. The CLI always uses
the basename of the opened file, even for relative input paths. Hosts can supply
`examples/demo.crexx` through the existing filename argument to disambiguate
sources. Module plus local ID is the linked identity, not basename alone. This
policy concerns compiler source metadata; the assembler/VM can separately show
physical binary-module names in their diagnostics.

Source lookup uses request-owned source indexes. Function block/slot/operation
and cleanup-owner membership is indexed once; this does not claim every compiler
pass is linear or establish a performance verdict.

Keep debug metadata when linking (`rxlink -o ...`, without `-s`) for runtime
source reporting. G direct failures use the VM's original source metadata.
Classic's deeper runtime helpers can fail after the authored call-site frame
has unwound, so its existing function-level fatal handler still needs one
location field. The field names an authored expression, or explicitly describes
generated work/routine entry; it is not the original fault address.

The current [condition/observation profile](levelc-conformance.md) owns the
configured producers, typed payload/origin transport, authored SIGNAL and delayed
CALL handlers, clause checkpoints and cleanup. Fatal formatting retains the
original event and authored context. Default unhandled C events remain
nonresumable; full host/platform and LC-87 dynamic proof retain their named
qualification gates. Allocation preserves these contracts and changes no public
condition object, IR format or VM API.

Compile-time failures distinguish source syntax/type/profile diagnostics from
IR lowering, import, output and limit failures. Runtime failures stay runtime
failures, including division in a taken branch; an untaken failing expression
is not evaluated in either compiler mode.

## File boundary, build and delivery

Research delivery is explicitly selected. Follow [the build/install guide](../README.md).
`stage-product` owns SDK/tool products; `stage-research-compilers` owns the
selected compiler services, commands, Classic adapter and optional dynamic
runtime, with their required package dependencies. Research installation
uses `--component ResearchCompilers` after base installation. Old combined and
stale compiler outputs are excluded from the broad base-bin installation.
