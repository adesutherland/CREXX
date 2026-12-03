# Frozen Level L research: IR analysis and inlining

These sections describe the retained research source before its separation from
the production SDK. They are historical design contracts, not current build,
installation or qualification instructions. The former target-IO integration and
experimental native inline commands are unavailable in the production toolchain.
See the [research boundary](../../PLAN.md) and the
[production Level L guides](../../../../../langtools/README.md).

## Optional analysis and proof services

Build `rxfnsl_analysis` and link `rxfnsl-analysis.rxbin` with `rxfnsl.rxbin` and
`library.rxbin`. Import `llirgraph` for graph analysis and `llireffects` for
semantic premises and checked conclusions. These services accept any admitted
Level L family; they do not recognize Classic variable names, BIFs or RXAS.
Keep the module variable and index alive while using borrowed results:

```rexx
import llirgraph
index = .llirgraph..index(reference graph,1000000,67108864)
if index.status() = 'ok' then do
  live = index.liveness()
  loops = index.loops()
  if live.status() = 'ok' then say live.slotin(block_id,slot_id)
end
```

`index` supplies indexed function blocks/slots/operations, block predecessors
and successors, reachable blocks, RPO, immediate dominators/dominance, value
definitions/uses and slot read/write lists. IDs belong to the original frozen
module. `functionblocks(f)`/`functionblock(f,i)` and the corresponding slot and
operation methods let consumers avoid repeated whole-module filtering.
`firstincoming(block)`/`nextincoming(edge)` enumerate exact incoming edge IDs,
including parallel alternatives; their cursor order is not a phi-input ordinal.
`matchesstamp(indexid,revision,schemaid)` checks the current owner once, then
compares that index's immutable stamp; it does not replace exact-reference
binding for dependent analysis owners.
Index data queries validate and, when needed, finish lazy construction before
capturing dimensions for ID bounds or array access. A direct first bounded
query is supported; unavailable or stale owners signal instead of supplying a
graph fact. Single-bound queries retain one owner guard, and queries with
several bounds share that guard before checking each dimension. Checking
`status()` first lets a caller handle bounded construction failure explicitly.
Read-census construction and observer-off projected liveness use a closed,
synchronous traversal after lazy preparation and exact owner admission. The
sealed graph/access inputs, their reference bindings, semantic health and storage
lifetimes remain unchanged throughout that region; only separate result and
accounting state is written. Callers must not mutate or rebind these borrowed
inputs reentrantly during an operation, including through an asynchronous
handler. The API does not support concurrent or reentrant input mutation; public
checks continue to reject replacement between calls. Module-private kernels
borrow the required arrays once and read each domain/kind pair together. They do not revalidate owners per
field or at an unchanged exit. Required bounds, arithmetic, resource and result
completion checks remain. Observer/callback paths without this invariant retain
checked access; transformation, rebinding and later external reuse are fresh
admission boundaries.

The private borrowing code and explicitly mapped owner attributes live together
in `llirgraph.crexx`. Those mappings support this internal RXAS access only, not
a public storage ABI. Public factories/getters retain their checked contracts;
no unchecked view, mutable validity lease or copied array snapshot escapes the
kernel. Acquisition reports success only after every input reference is acquired
and temporary raw links are restored. Failure cleanup uses the existing named
selector and typed relay, preserving normally ignored notifications; a resumed
failed acquisition cannot publish a partial result. A valid transformed graph
may differ from its predecessor: structural validity, live reference identity
and applicability of previously computed facts
are separate obligations. This scoped traversal change introduces no cross-edit
analysis reuse or automatic invalidation framework.

`loops(work,bytes)` adds SCCs, cyclic/irreducible classification, backedges and
natural-loop header/membership queries. It does not claim a nesting forest for
irreducible control. `liveness(work,bytes)` supplies slot entry/exit and operation
before/after facts, plus block-local value before/after facts.

A typed `edgeprofile` can declare `putroot(block)` before sealing. The block
belongs to that exact frozen module; `isroot(block)` checks the sealed
declaration. `index.entryblock(block)` includes both ordinary function entries
and these retained inputs. `index.coldentryblock(block)` identifies only the
adapter-declared input, including when it shares the ordinary entry block; it
returns false for an untyped index. Both queries validate the exact owner, and
the cold query borrows its sealed profile without copying or retaining it.
Reachability, RPO, dominance and SCC entry counting
use all roots. An extra root has no invented predecessor from its installer or
the ordinary entry, and that ordinary entry does not dominate its independent
input. Adapters must supply the incoming state as well as the root: a graph
declaration alone grants no value, binding or initialization fact. The RXAS
persistent adapter supplies unknown interrupted state and the separately defined
delivered-value shell described in [RXAS design](../../../../../langtools/doc/rxas-design.md).
The generic sparse overlay adds an independent unknown input for each retained
root/key; the typed persistent adapter uses the existing unknown-value transfer.
A block that is both an ordinary entry and a retained root receives both inputs.
Normal predecessors and their edge identities still join separately, so a hot
definition cannot become the cold input's value.

The definition/use index covers existing immutable IR values; slot access lists
do not supply cross-block reaching definitions or version mutable storage.
The shared sparse def/use and edge-labelled join **analysis overlay** is
implemented alongside the separately named persistent kernel described below.
Their focused generic and typed-IR contracts are qualified. RXAS consumers
select their supported [analysis strategy](rxas-design.md#compose-target-optimization)
explicitly; these services do not change the core no-phi IR described below. LLVM's
[MemorySSA](https://llvm.org/docs/MemorySSA.html) illustrates a virtual analysis
IR with separate alias refinement; [GCC's SSA model](https://gcc.gnu.org/onlinedocs/gccint/SSA.html)
associates join operands with incoming edges. Adapters own domain
identity, definite versus possible writes and expression/effect meaning; existing
access vectors alone do not specify copy or arithmetic value relationships.

The `llirssa.graph` overlay binds an exact frozen `llirgraph.index` and
adapter profile. Finite node/exit inventory closes before demanded block-entry
reads create phis; operands then seal before reduction. Block exit and actual
typed-edge exit definitions are distinct from entry reads. Entry resolution
memoizes straight single-predecessor chains without allocating a phi at each
point; actual joins and discovered cycles retain placeholders. A function-entry
backedge also retains the initial activation's seed, and parallel edges remain
separate ordered inputs. A reducer facade
retains its original semantic owner and supplies finite opaque tokens: zero is
pending, never absence. Guard truth masks only widen; executable edges wake phis
and reverse users. Remaining live cycles finalize conservatively and resettle
before a fact is published. The core and adapter charge one enclosing allowance;
the 64MiB convention counts logical storage, not VM heap/RSS. Passive observer
counters request no facts. Focused generic and typed-IR controls cover this
capability; they do not establish complete RXAS replacement qualification.

Settled `symbol(node)` returns the exact canonical SSA node ID, and
`equivalent(left,right)` compares those identities. One nontrivial edge-labelled
phi remains a valid symbolic anchor even when its abstract scalar fact is
overdefined. Identity establishes no availability, resource absence or runtime
constant; equal tokens, static writer IDs or unordered leaves do not establish
identity. Adapters own the semantic proof for copy, binding-selection and guard
routes. IDs remain local to their exact overlay owner.

`firstuse(node)` and `nextuse(cursor)` expose sealed reverse operand links;
`useconsumer(cursor)` and `useordinal(cursor)` identify the original consumer
and its input ordinal. These are topology dependencies, including inactive phi
inputs and aliased consumers, rather than classified semantic observations.
The adapter qualifies actual reads and equality routes, uses the corresponding
phi edge for feasibility, and bounds traversal through cycles. Sealing indexes
every operand by its canonical producer after trivial-phi removal, so an alias
does not lose its actual consumers. Symbol and cursor queries share the same
cumulative allowance as construction and reduction. Resource refusal and an
expired, copied or replaced input owner prevent usable fact publication.

`limitremaining(work,bytes)` remains an owner-checked quota frontier. Internal
adapter fees use `tighten(work,bytes)` for the same monotone numeric cap update
without recursively validating the index, reducer or source profile. A
successful cap update grants no owner validity or fact authority, even on an
expired owner. Public proof queries, semantic callbacks and publication retain
their existing checks; no validity lease survives a call boundary. Map growth
keeps its rehash scratch in a cold helper rather than the ordinary insertion
frame, preserving the growth threshold and logical storage/work accounting.

`llirssa.persistent(index-ref,profile,work,bytes)` is the separately named,
native-derived persistent storage/component kernel. It retains ENTRY,
TRANSFER and ordered JOIN states. Locations precede states and have distinct
initial BASE storage IDs; callers reuse the parent state for an empty delta.
`map`, `write` and `clobber` record newest-first immutable updates, and
`incoming` binds exact ordered input states and optional edge IDs. `freeze`
closes this inventory. Mapping/component query caches and provisional phis may
then grow on demand under the same cumulative allowance. The old `graph`
reducer/fixed-point API remains a distinct capability; the persistent service
does not invoke that reducer for reads or unchanged transfers.

Frozen storage queries omit TRANSFER ancestry only when the location has never
been a target of either `map` or `mapattribute`. A dedicated per-location bit
counts every admitted mapping, regardless of its kind or guard. A per-state
index names its nearest ENTRY/JOIN; ENTRY/JOIN name themselves and each TRANSFER
inherits its already constructed parent's index. Normalization precedes depth
and cache lookup after the ordinary owner/input checks. JOIN guards, ordered
inputs and provisional cycle handling remain authoritative: all-false and
leafless joins stay unknown, rather than acquiring an unconditional BASE.
Component query checkpoints remain unchanged. The two private indices charge
sixteen fixed bytes plus eight per location and state before allocation.
Existing request, parent, JOIN-input and cache metrics report the work actually
performed; bypassing a transfer is not reported as a cache hit. The remaining
storage/truth reentry depth guard and ordinary allowances are unchanged.

`finishtransfer(state)` returns the parent for an empty transfer batch and the
same state for a real delta. Its construction ID remains charged and is never
reused. Optional `incoming(...,edge,guard)` accepts an already captured generic
predicate. A settled false guard omits that input at the same storage/component
ordinal; unknown retains it. Full phi arity remains stable, with an omitted
slot filled from an actual surviving input. All-false joins remain unknown.
Resolving-cache, provisional-phi or projection-cycle dependencies make a guard
unknown, including public truth projection and nested guards. Previously cached
conservative joins may retain extra inputs; this is not a narrowing fixed point.

`predicate('not',source)` complements known false/true and preserves unknown.
It reuses the existing predicate/value arena and captured source; its appended
internal kind does not renumber older predicates or change their arguments.

Storage caches use primitive numeric `(state,location)` keys. Component caches
use `(state,canonical-storage,domain)`. The two hash tables start with 1024
buckets each and grow at the native half-full threshold. Hashing retains the
low bits needed by admitted table sizes without relying on unsigned arithmetic
overflow. An acyclic storage join avoids a phi when all inputs agree; recursive
reentry installs a provisional phi before descent. A component query for a
storage phi owned by that same join pairs each incoming state with the storage
input of the same ordinal. This preserves selection correlation rather than
combining every possible storage with every predecessor. A definite update
returns its value ID; an unchanged transfer returns its parent's ID. Cache hits
recheck possible writes/clobbers as storage support resolves. A MAY write
retains one cached old-plus-UNKNOWN phi and cannot donate its proposed value.

Versions carry opaque domain/token IDs and lazy captured source state,
location and domain. COPY keeps a distinct result version while `source`
resolves its input only when required. `canonical` follows exact replacements;
`equivalent` uses native target-directed COPY/PHI reduction and a unique-leaf
fallback that rejects UNKNOWN. The generation-marked work queue requires an
actual target/leaf and does not compare unordered multi-leaf sets. `constant`
returns an opaque token only when all reachable constant leaves agree.
Presence (absent/present/unknown), truth (false/true/unknown) and availability
(entry/defined/mixed/unknown) are independent projections. Generic
presence/active-tree/any predicates supply guarded effects without a target
catalogue or private abstract-cell solver. A false guard skips an update;
uncertain execution or target aliasing retains old plus UNKNOWN.

Presence and availability use the shared generation-marked reachable-leaf fold.
Each canonical COPY/PHI value is visited once per fold; availability additionally
follows DERIVED provenance. Equal leaves agree, conflicting availability is
mixed, and a cycle without a real leaf proves no value. Predicates are themselves
present and defined, so those projections do not evaluate their truth graph.
Truth evaluation reuses completed `(canonical value, projection mode)` answers
only within one outer guard query. Nested guards and lazy source resolution share
that query generation. A demanded active cycle or provisional/resolving cache
dependency taints the entire guard query as unknown and prevents reuse or
publication of partial answers. No result cache survives the query.

These traversals avoid exponential enumeration of reconvergent paths: their
graph traversal is proportional to reachable values/edges (with four projection
modes). Scratch high-water growth across the current value arena, lazy
storage/component resolution, nested proof scratch snapshots and repeated adapter
requests are separate charged costs; this is not a linear-time guarantee for
every complete public query or optimization request. Maintained generic,
typed-IR and RXAS consumer controls qualify their respective query contracts,
without a general throughput claim.

Component resolution uses depth-first continuations in one reusable integer
arena. Suspended unchanged-transfer, MAY and JOIN frames preserve the original
cache/publication order and same-ordinal storage-PHI correlation. Nested guard
or captured-source queries append above their caller's saved cursor; every
needed frame scalar is restored before its slots can be reused. Normal and
refused exits restore that cursor, without copying the arena. Frame growth and
scheduling/resumption debit the same work/storage owner before use. Long
component histories therefore do not consume recursive call depth.
Storage, truth and their mixed helper reentry retain the explicit 1024-depth
guard in strict calls. An advisory tool scope warns at that threshold and
continues complete resolution; scratch high-water remains dynamically charged,
cycle handling is unchanged and actual signed depth overflow still rejects. Storage
support and COPY/PHI proof traversals are generation-marked and bounded. Public
queries and publication validate the exact frozen index; private numeric cache
primitives do not repeatedly validate its module/profile. `tighten` only lowers
the same numeric allowance and grants no validity lease. Failed/stale owners
publish no usable IDs or projections. Logical bytes do not describe VM capacity
or RSS. The bounded kernel does not interpret target numeric/effect/handler
metadata; those remain explicit adapter obligations.

`persistent.querybatch(requests)` is one synchronous storage/component request
and publication boundary. Its VALUE `.binary` argument captures the request
contents; the owner retains neither that packet nor a validation lease. Each
row has four checked host-native `.int` fields: kind, state, key and domain.
The stride is `4 * <sizeof..int>`; this is not a portable serialization format.
Kind 1 requests storage for a location key and requires domain zero. Kind 2
requests a component for a nonnegative StorageId key (including unknown zero)
and positive domain. A negative component key names an earlier **kind 1** row
by its negative one-based ordinal. Forward, self and component-row references
are invalid. Check the negative bound before negation, including MIN_INT.

Entry validates the exact live frozen owner and status. Each row retains the
scalar state/location/storage/domain/function checks and invokes the same
resolvers, cache order, continuation machinery and cumulative allowances.
Scalar `storage` and `component` bodies remain unchanged. The batch publishes
an independent binary with one host-native integer result per input row only
after checking the same persistent identity and live frozen owner at the end.
No borrowed context escapes the call and no cross-edit reuse is introduced.

Malformed extent refuses before any packed read. Before reply allocation,
`reserve(rows,rows * <sizeof..int>)` charges dispatch work and cumulative logical
export bytes in addition to the unchanged resolver fees. These owned output
bytes are not additional cache rows or an estimate of current VM capacity.
Invalid, stale or limited batches return an empty binary and the owner's
existing sticky status/message; a private cache prefix may remain, but no
partial reply is published. Empty valid requests also return an empty binary,
distinguished by status `ok`. Existing VM signal continuations and strict versus
advisory resource policy remain authoritative; the batch installs no new signal
handler. Normal/refused resolver exits retain their existing scratch cleanup.

`site(location,origin)` constructs the existing dynamic SITE storage kind after
all locations are declared and before states need it; SITE never grants BASE
ownership. `mapattribute(state,target,sourceState,sourceLoc,countDomain,
referenceValue,slot,guard=0)` lazily interns the exact tuple of owner storage,
attribute-count value, unique reference-effect leaf and slot. Same tuples share
one descriptor; genuinely mixed effects remain unknown. `storagekind`,
`pathowner/pathcount/patheffect/pathslot` expose only checked resolved identities.
`map(...,'dynamic')` invalidates SITE/path mappings while retaining exact BASE
and agreeing-BASE phi identities. Old map-mode ordinals/calls are unchanged.
`storageequivalent/storagealiases` owner-check the existing same-base/may-alias
walks rather than adding another resolver.

`storagepathunder(child,ancestor)` and `storagepathoverlap(left,right)` query
captured storage/path identities in this exact frozen persistent owner. Read
their numeric results only while `status()` is `ok`: 0 proves distinct captured
local roots, 1 proves ancestry/equality, and 2 is unknown. A failed, limited,
stale or replaced owner can return zero without publishing a usable fact.
Storage zero, dynamic SITE/unknown roots, external-root uncertainty and mixed
PHI alternatives remain unknown. An ATTR path follows its captured owner;
ordered PHI alternatives must agree. Sibling slots under one root are not
proved disjoint by these queries. Overlap checks ancestry in both directions.

The queries reuse the generation-marked storage queue, charging reachable
nodes, PHI inputs and scratch growth to the same cumulative work/byte owner.
Queue high-water growth and canonicalization remain separate charged costs;
this is no complete-request linear-time guarantee. No heap graph or second
resolver is constructed. Captured ancestry grants no current binding stability,
range, escape or owned-topology fact. Even distinct captured local roots can
reach a physically shared child through linked attributes; write independence
requires the consumer's separate owned-storage and exposure premises.

Optional construction-only `integerconstant(token,scalar)` registers signed64
meaning for an opaque constant token; unregistered constants keep their old
behavior and conflicting registration refuses. `nonnegativeatleast(value,
threshold)` creates a late predicate with exact truth only for a known registered
nonnegative integer. `nonlocalbase(state,location)` distinguishes exact local
and external BASE, keeping SITE/path/mixed roots unknown. These predicates reuse
the existing guarded-effect and projection arenas for scoped counted-call
clobbers; neither asserts escape/lifetime facts nor creates a frame-wide havoc
or solver. All construction, interning, nested proof scratch and queries spend
the same owner allowance before growth and preserve stale-owner refusal.

`llirssair.persistentanalysis` is an actual typed core-IR consumer: private slot
BASE locations, STORE deltas, lazy LOAD captures and reachable ordinary CFG
joins use this kernel. Extended operations conservatively clobber slots; the
adapter does not infer target-handler feasibility from ordinary CFG edges.
The existing `llirssair.analysis` retains its access-projection and SCCP
contract. Both preserve the core no-phi wire format. Shared kernel/typed-IR,
target structural/atomic and original/hand/optimized runtime controls qualify
the bounded functional profile. Passive observation preserves output bytes and
charged work/storage. The inclusive elapsed integration gate remains unmet in
the authoritative toolchain plan, and retained point flow remains cleanup's
preferred default. The selected baseline review/repair milestone has its own
open qualification; these component results do not close broader acceptance.

Persistent `metrics(name)` reads already-held inventory and traversal counters;
it neither requests facts nor spends analysis work/storage. Partial counters
remain readable after resource refusal while the exact input owner is live.
Storage/value request counts include logical resolver attempts (including
internally scheduled component dependencies), cache hits
and misses describe actual lookups, and parent/join-input counts describe actual
dependency traversals. Storage-support, COPY/PHI proof and projection visits,
cache probes, MAY versions and allocated phi operands are separate aggregates.
These counts can be emitted through the existing passive request recorder;
observation adds no graph demand or proof authority. The held counter fields
share the kernel's normal fixed storage fee in observer ON and OFF execution.
`depth.highwater` counts remaining recursive/reentrant resolver activations,
not the length of the explicit component continuation path.

`uniquebase(storage)` exposes the same charged, generation-marked storage walk
used internally: one BASE through a possibly cyclic phi returns that BASE ID;
multiple, dynamic or unknown leaves return zero. The checked query preserves
owner/refusal scope. A unique base is not by itself a local-frame, unexposed,
owned or generation-stability proof; those remain separate adapter premises.

Future application policy may select a compatible analysis from required fact
capabilities, measured elapsed/memory goals and resource caps; the algorithm is
an implementation choice, while facts/IDs remain scoped to their producing
owner. Optional fallback must share the same remaining allowance and reuse only
validated exact-owner preparation, not run two full-budget analyses. No such
policy engine is implemented. The current forced-SSA comparison cannot hide
refusal through fallback. L-versus-L measurements do not establish native-C
performance or memory scaling; logical bytes are distinct from heap/RSS.

Both demands have independent retry budgets. Check `status()` to handle
construction failure explicitly; `message()` describes invalid input or resource
exhaustion. Guarded data queries signal when their owner is unavailable. Failed construction
publishes no usable facts. `valid()` and `matches(reference graph)` reject an
expired, copied or replaced owner even when its saved bytes are identical.
Budgets count declared work and logical retained storage, rather than VM heap
overhead. Replacing a module or analysis owner invalidates dependent results.

The graph describes declared IR control. Invocation-wide `protect`, incomplete
continuations and opaque lifetime effects conservatively keep all relevant
function storage live/pinned; `live.complete(f)` is false there. This permits
safe consumers to retain a fixed-storage profile. The two setup successors of
`protect` are not a proof that handler inputs die after setup. AST/source-flow
roles in `llflow` remain a separate service.
Liveness is a storage fact for declared control, not a result-availability or
alias proof. Consumers must also honor structured effect/ownership premises;
an effect model does not add missing continuation edges to the graph.
Extension terminators contribute their actual ordered successor rows, including
repeated destinations, to the same index. Structural admission does not change
the existing opaque-effect/lifetime pinning rules or authorize execution.

`llirgraph.access(reference index,profile,entries=1000000,bytes=67108864,
work=1000000)` supplies checked finite-domain access premises for semantic
adapters. It borrows the exact index variable and binds its identity, frozen
module revision, schema and nonempty profile. Keep the index, module and
projection variables alive. Replacing an owner invalidates dependent results;
a copied index cannot consume a projection belonging to the original variable.

`domain(function_id,key)` declares or retrieves an opaque, function-scoped
domain ID. Separate component, status, lifetime or binding domains belong to
their semantic adapter; equal domain names in different functions remain
distinct. IDs `1..index.slots()` are reserved canonical `core.slot.ID` domains.
Authored `core.slot.*` keys and replacement core-operation descriptions are
rejected. Core loads read their slot, core stores may write and definitely kill
its incoming value, and core `protect` retains invocation-wide pinning.

The owned-cell adapter can call `ownedcell(function_id,root,component=0)`
with nonnegative root and component IDs. Component zero names the whole cell.
Before any arbitrary name is inserted, this form appends domains in increasing
`(root,component)` order within each function. Named lookup can retrieve these
domains using ordinary Rexx equality. If it inserts an arbitrary name, later
coordinate calls use the same checked named lookup. The projection charges its
per-function ordering state before first use.

`put(operation_id,reads,observations,writes,kills)` accepts four integer domain
vectors for one complete extension-operation description. Every domain must
belong to that operation's function. Duplicate members, repeated descriptions,
invalid IDs and kills absent from the possible-write vector invalidate the
projection. Empty vectors explicitly describe no domain access; omitting an
extension description remains unknown. Reads and observations demand incoming
state. A possible write alone does not kill that state. A definite kill must
overwrite it on **every declared continuation**; success-only or resumable-failure
writes need additional semantic proof before an adapter can declare a kill.
These are trusted access premises, never caller-supplied optimization results.

Call `seal()` before analysis. `valid()`, `matches(reference index)`, `identity()`,
`revision()`, `schemaid()`, `profile()`, `status()` and `message()` identify the
sealed result. `domains()`, `domainfunction(id)`, `domainname(id)`,
`known(operation_id)` and `reads`/`observes`/`writes`/`kills(operation_id,domain_id)`
provide checked read-only queries. Missing descriptions report possible reads,
observations and writes, with no definite kills. They conservatively pin every
domain in the containing function; completeness is false there.

`boundaryput(operation_id,observations)` supplies the complete observation union
for terminal or nonlocal exits. A foreign destination identity may remain
unknown when that union is known. `seal()` defers this specific typed-boundary
pin until the adapter has supplied its summary. The adapter must separately
use `pincontinuation(operation_id)` for unresolved local control; a boundary
summary neither invents local edges nor discharges that uncertainty. Missing
operation descriptions, core escapes and explicit continuation pins remain
pinned independently. Boundary identities and completeness remain unchanged in
the typed edge owner, and ordinary liveness retains its existing policy.
`boundaryaccesses(operation_id)` and `boundarydomain(operation_id,ordinal)`
enumerate that sealed observation union without deriving new facts.

`llirgraph.readcensus(reference index,reference projection,work=1000000,
bytes=67108864)` counts surviving ordinary-read memberships over one sealed
access projection. It is scheduling bookkeeping for independently authorized
row retirement, not another liveness, value, reachability or effect solver.
The constructor captures the exact index and access identities; lazy construction
checks both live references and captured identities before reading rows or
debiting its allowance. Keep both variables and their frozen module alive.

`status()`, `message()`, `valid()`, `usedwork()` and `usedbytes()` describe the
request. `needed(domain_id)` is false only when the complete surviving ordinary
read count and every permanent demand for that domain are zero. Ordinary
observations, edge reads/observations and boundary observations remain permanent.
Every domain in an incomplete or pinned function is permanently needed. This
includes the index's original pinned core-slot domains even when a complete
semantic projection refines extension-domain pinning. This global census
deliberately keeps reads on all declared paths; it does not prove
that a writer or path executes, that a value is available, or that an operation
is quiet or safely removable.

`neededwithout(operation_id,domain_id)` is the constant-time prospective form
for an active row. It ignores that row's one ordinary read only when the total
remaining count is one and the XOR of ordinary reader operation IDs identifies
that same row. A zero total is also unneeded. This query changes no count or
owner and grants no removal authority. Permanent roots contribute to the total
but never to the XOR, so a sole observation, edge, boundary or pinned root
cannot cancel as a self-read. Other ordinary readers still keep the domain.
Retired, invalid or out-of-range rows/domains and stale/refused owners return
conservative true, including a retired row querying a globally unused domain.

`next()` initially schedules each operation and subsequently schedules writers
when an output domain's remaining count falls to one or zero. The count-one
frontier permits reconsidering a writer that reads its own otherwise unused
output. Zero from `next()` ends the current queue; callers must distinguish
exhaustion from failure through `status()`.
Only after its own semantic, ownership and all-output checks authorize a staged
deletion may the consumer call `retire(operation_id)`. Retirement removes that
row's ordinary reads once; repeating it changes no count. It never retires
observations, edge/boundary roots, incomplete-function pinning or source IR.
Invalid/stale/refused requests return conservative true from `needed`, zero
from `next` and zero from `retire`; invalid domain IDs also remain needed.
No partial census can supply absence.

Construction reserves a conservative prepaid work/byte ledger for the initial
queue, one retirement per row/read and two wakes per writer incidence. Each
domain crosses count one and zero at most once, so total queue entries are
bounded by operation count plus twice the writer incidences; queued duplicates
are suppressed. Count/width
products are checked against remaining allowances before multiplication or
retention, and append checks enforce the reserved capacity. The ledger includes
56 logical bytes per operation, 24 per domain, eight per ordinary read, 64 per
writer incidence and a 128-byte fixed allowance; object overhead is excluded.
Domain initialization and each ordinary read prepay the extra XOR construction
and retirement work; prospective queries add no traversal or new query budget.
`usedwork()` includes the bounded future retirement/wakeup reservation, not just
completed visits, and is neither a CPU counter nor an elapsed-time measurement.
The consumer debits this request once, including refusal, before consuming it.
Queries and retirements do not rearm the allowance or mutate earlier owners.
The existing generic graph fixture covers an authored cascading/self-read chain,
count-one and count-zero wakes of the same writer, foreign-reader retention,
permanent observations/edges/boundaries, incomplete/pinned functions, exact and
one-short allowances, foreign/unsealed inputs and stale tuples before/after
construction.

`index.accessliveness(reference projection,work=1000000,bytes=67108864)` reuses
the same bounded backward solver and sparse predecessor worklist as `liveness()`.
`domainin(block,domain)`, `domainout(block,domain)`, `domainbefore(op,domain)` and
`domainafter(op,domain)` expose its result. Slot queries address the reserved
canonical domains. `complete(function)` describes domain-access completeness
over declared control; it does not prove result availability, alias safety,
hidden cleanup or instruction equivalence. Existing value queries retain the
index's conservative lifetime rules. Default `liveness()` behavior is unchanged.
The projection cannot add control edges. It can describe reads, observations
and definite kills on each actual edge, including parallel edges. The solver
groups reachable, unpinned occurrences by domain and composes each block's
common transfer in reverse operation order. A common read before a definite
kill generates live-in. Terminal observations and edge reads generate
live-out independently of successor input. A successor's live-in propagates
through an exact incoming edge unless that edge kills the domain. Each newly
live input examines its incoming cursor once, with one constant-time record
step per edge, including parallel edges. The checked path validates its
cursor queries. The closed path borrows the same index columns. If a block's
first demand produces only live-out,
its common kill and lack of a common generator keep live-in false throughout
the solve. Cyclic propagation ends when the queue drains.

Only true IN or OUT pairs are published. Each block's result is sorted by
domain ID. Lookup takes logarithmic probes in that block's live row count
and no probes for an empty row. Same-function pinned queries are live
even for unreachable blocks. Other unreachable pairs and foreign domains
return false. Point and edge queries keep their existing local transfer rules.
Construction includes the blocks, domains, operations, explicit access rows,
and edges needed for the inventory, then the realized pairs and exact incoming
edges traversed for live inputs. Its logical byte ledger charges work arrays
and result starts per block, occurrence heads per domain, kill stamps per
projected edge, staged occurrences, and both staging and packed result rows.
Fully live inputs can still produce a dense result. Work and byte allowances
cover sparse construction and packing. Failure publishes no usable partial
result and preserves prior owners.

Construction checks entries, logical bytes and work before retaining rows.
Entry accounting includes one row per operation, function, domain and access
membership. Logical byte charges are 24 per operation/function, 32 per domain,
16 per access membership, plus profile/key bytes; VM object overhead is excluded.
Work counts initialization, domain lookup, vector validation/insertion and
sealing traversals. `usedwork()` and `usedbytes()` report consumption. Failed
construction publishes no queryable premises. Demands have independent retry
budgets and cannot poison an earlier result. Projected point queries have the
demand's work bound per query and signal on exhaustion without changing the
published result. If that error is ignored, the query stops and conservatively
returns live. Invalid/expired result queries signal rather than returning a
false fact. The independent generic graph fixture checks component separation,
conditional writes, definite kills, joins, a loop and lifecycle refusal.

These APIs supply no parallel, resumable or cross-revision analysis scheduler.
Existing worklists, immutable checkpoints and lazy results reuse work within one
exact owner. Exhaustion exposes no unfinished proof; an ordinary retry starts a
fresh request. Changed-owner repair needs explicit identity/dependency mapping
and invalidation, rather than rebinding an old fact to equal saved bytes.
Local runtime workers own separate VMs and L objects; packets reconstruct owned
data and do not preserve borrowed analysis handles. Any future function-kernel
or dependency-SCC decomposition must retain exact input versions, validating
publication and one enclosing cumulative allowance. Per-worker default budgets
cannot multiply the caller's quota, and logical byte accounting is not an
aggregate worker-RSS bound. No such scheduler or cross-revision repair API is
implemented.
`llireffects.summary(inputs,results,version=1)` separates domain reads, writes,
observations, allocation/release, operand value/borrow/escape modes, result
normal/conditional/unknown availability, and failure/transfer/resume. Set the
fields explicitly, then `seal()`. Domains are exact opaque strings with `*` as
the wildcard. Reserved `core.slot.ID` domains describe IR cells; runtime pools,
host callbacks and source bindings need their own semantic adapter.

`llireffects.model(reference graph,profile,version,entries,bytes)` snapshots
sealed, arity-checked extension summaries with `put(operation_id,summary)`, then
`seal()`. Core overrides are rejected; core operations have canonical built-in
summaries, and missing extensions are opaque.
Declarations are trusted semantic premises, not proved optimizations.

`llireffects.proof(reference index,reference model,rule,from,to,domain,result,work)`
computes a conclusion with no caller setter for a proved payload. `preserves`
checks an ordered interval in one acyclic block and refuses effect, ownership,
observation or continuation invalidators. `available` requires a normal,
non-failing, non-transferring, value-only producer and an ordered actual use;
conditional results need a language-owned guard proof. `cells` distinguishes
actual core cells in one invocation, without inventing external alias facts.
Check `status()='proved'` and exact live `matches` before consuming a proof.
Unknown is distinct from false; it prohibits the affected rewrite. Arbitrary
`llirservices.facts.put` entries cannot turn into these checked conclusions.

## Passive graph and proof observation (implementation contract)

`llgraphobserve` belongs to optional `rxfnsl-analysis`, before `llirgraph` and
`llireffects`. It imports only the ordinary B library; it knows no instruction,
frontend, RXAS or inliner. The same request-owned recorder serves graph work and
semantic proof clients. This is observation of existing algorithms, not a solver,
proof cache, scheduler or serialized proof format. This section owns the
implemented, locally qualified observer contract (IN2-DIAG01); wider analyses
need not depend on the target package. The [toolchain plan](../../PLAN.md)
owns current work and acceptance, not observer API semantics.

The public objects are `focus`, `session` and read-only `event` views:

- `focus(algorithm='',scope='',proof='',operation=0,domain=0,storage=0,
  source='',line=0)` selects logical coordinates; empty/zero fields are wildcards.
  `scope` distinguishes an adapter phase such as expansion or cleanup from an
  algorithm such as target flow or generic liveness.
- `session(focus,events=128,bytes=65536,outputbytes=65536,depth=8,payload=256)`
  owns the bounded recorder. Its IDs are session-local and never consume graph,
  target or analysis identity counters. An absent recorder is the null path.
- `enabled()` and coarse `interested(algorithm,scope)` precede payload work.
  `accept(...)` applies the full focus. `reserve(kind,parent,
  algorithm,scope,proof,owner,revision,analysis,site,operation,domain,storage,
  generation,inputversion,inputcomplete,source,line,block,edge)` returns a handle
  or zero before text is built.
  Numeric fields and fixed logical method names are bounded header data.
- `detail(handle,key,boundedtext)` accepts only a producer prefix already clipped
  to the space granted by `room(handle)`. Large literals/origins are never copied
  merely to truncate them. `depends`, `cache`, `change`, `enqueue`, `guard`,
  `finish`, `phase` and `counter` add typed relationships or existing outcomes.
  They neither invoke producer methods nor accept evaluation callbacks.
- `event(handle)`, `events()`, `text()` and `subproof(handle,depth)` inspect only
  recorded snapshots. Missing, evicted, depth-limited or stale handles return an
  explicit diagnostic state; they never reconstruct a proof. All text/expansion
  calls share the cumulative output-byte allowance.

Analyses expose `observe(reference session,scope='')` before their first run;
late attachment cannot rerun one. Generic `index.liveness`, `accessliveness` and
`live` construction are lazy: attach through `.observe` before requesting
status or another result. Existing factory calls are unchanged. The analysis
borrows the session for that request, with one cached `_observing` guard before
event objects, keys, dynamic strings or payloads are constructed. Observer expiry, exhaustion or failure
only stops recording and reports diagnostic loss; it cannot alter the analysis
status, caches, scheduling or its work/byte counters. Recorder memory has its own
explicit bound, separate from algorithm allowances. Returned events own their
bounded snapshots and borrow no mutable analysis state.

Observer work units are the producer's logical resource accounting. Causal,
copy, visit and cache counters explain executed analysis work; they do not
measure elapsed CPU or wall time. A reduction in these counters alone does not
establish a speed improvement. Pair them with the existing
[RXVM timing/count profiler](../../../../../docs/ai-context/RXVM_INTERPRETER.md#timingcount-profiling)
when runtime execution costs need attribution. Counts-only mode disables clock
reads but still incurs census overhead; timing mode reports instrumented wall
time. Its instruction, procedure and other views overlap and must not be added
together. Inlined helpers have no runtime frame and are attributed to their
enclosing callable, so an absent procedure row does not mean no execution.
The profiler's documented census scalability limit can strongly perturb
call-heavy analyses. Compare with ordinary profiling-off elapsed first;
instrumented self time or a hot call count alone cannot rank ordinary helper CPU
cost. Use the VM guide's profiling-off sampling/controlled-comparison boundary.

Before inferring a hotspot from aggregates, require a complete selected counter
ledger and reconcile caller partitions and outcome classes with their owning
totals. Counters lost to observer bounds are unavailable, not zero. Event-ring
loss can coexist with complete counters; inspect the reported loss and the
ledger separately.
Retained observer bytes and the selected key/event bound may need increasing so
every selected counter key can register. This changes diagnostic retention only,
not solver work/byte allowances or defaults; a larger recorder is not a larger
analysis budget.

Events identify request/enter/exit, dependency, cache hit/miss, run start/end,
block/element visit, first change, enqueue, guard, phase and convergence. The key
contains exact owner/revision, analysis, query/site and operation/domain/storage
coordinates. Input checkpoint/version and the complete dependency-version tuple
are separate from that key. Registers are display names: slot, active/base/entry
storage and generation differ; arena handles and semantic value IDs differ too.
Logical names, dependency keys and scope prefixes use strict textual identity;
numeric-looking names and trailing blanks remain distinct. Stable logical
method names identify implementation sites independently of the target source
origin. A line coordinate is present only when the producer already knows it.
RXAS origins supply byte offsets, recorded as `source.offset` with line
unavailable; the observer never scans source text to derive a line. Owner
replacement starts a new key space. Older snapshots
stay labelled with their original revision and never answer a current proof;
session reset/eviction invalidates inspection handles without rebinding them.

The producer supplies actual input/dependency stamps at existing reads and
comparison outcomes. A fresh save/checkpoint ID or pass number is an occurrence,
not a semantic input version. Advance semantic versions only at existing owning
comparisons that report a changed fact. A forced-return revisit needs separate
callee-return dependency versions even
when its block-entry input is unchanged; if those are not completely retained,
its input stamp remains incomplete.
Input completeness is provisional until the complete retained dependency tuple
is sealed. Loss, eviction or an unretained tuple clears it before classification.
Only a complete retained tuple can establish unchanged
inputs; hashes, fresh IDs, an omitted dependency or a truncated vector cannot.
Active reentry is first a cycle candidate. An existing recursion guard and its
outcome must be shown before classifying it as guarded or unguarded. Sequential
identical requests, legitimate changing fixed points, cache hits and active
reentry are different events. An unchanged cyclic dependency with complete
inputs is a diagnostic witness, not permission to stop or reschedule evaluation.

First-change detail belongs to the existing equality traversal. Generic
liveness already owns its old/new Boolean fact. Target state comparisons report
binding/lifetime/capacity/key differences at their existing failure branch.
Within one canonical cell arena, unequal interned IDs already establish a full
descriptor difference; report that coordinate as `canonical-diff`. The current
adapter leaves descriptor payload detail unavailable rather than copying a
complex cell to read optional headers. Cross-arena full equality reports its
already computed mismatch as `compared-diff`, with detail unavailable. Neither
case treats arena IDs as semantic value IDs or claims a particular payload
field changed. Never add an equality traversal or call metered `arena.at`,
`state.at`, `cellat`, a component/resource proof or another analysis query to
explain an event. Bounded exact comparison of the recorder's own retained key
and dependency tuples is allowed; it is not a producer-fact traversal. Display
raw cached scalar fields or bounded prefixes supplied
inside their existing owner; do not suppress legitimate producer charges.

Retain a selected causal prefix and a ring around recent dependencies, reserving
space for final status/failure/truncation. Event, retained-byte, output-byte,
per-payload, depth and key/counter bounds apply before allocation/formatting.
Each event reserves a 512-byte lifecycle header for result, guard and cost
scalars, separate from its detail/dependency payload. Names have their own
bounded header allowance. Retention charges a conservative UTF-8 envelope; text
escapes bytes to printable ASCII and checks its output envelope before building
a line. Saturating counters and explicit dropped/truncated counts remain
bounded. Counter keys aggregate by algorithm/scope/phase/site, not every fresh analysis owner;
one session can cover many expansion flows without hiding later cleanup. Focus
selects that later scope while retaining its causal root and recent ring. Parent
and changed-dependency handles are either retained or explicitly marked omitted;
filtering cannot produce an unexplained dangling cause. Event eviction never
turns an incomplete input stamp into an equality claim.

The generic liveness observer records productive block/domain updates, IN and
OUT changes, actual IN scheduling and convergence. Productive visits are tied
to a common, boundary or edge generator, or to a consumed successor IN version.
IN versions use `block.<block>.domain.<domain>` keys and edge-caused updates carry
the exact edge ID. The visit counter counts productive updates. These events
leave the complete dependency flag unset. A solve without realized demand
still records its run and terminal outcome.
`lltargetflow` records its solve/freeze/query execution, including initial
scheduling, forced return revisits and edge changes or retractions.
Target proof/cache hooks cover owned-tree, reference-call, callback, integer
predicate and entry-dependency recursion; cleanup contributes the first rejected
or accepted existing rule gate. Inliner/cleanup adapters supply stage/source
coordinates to the same session. Existing work and byte snapshots supply phase
and inclusive proof deltas, with bounded join/visit/explicit-copy and state/index
size counters. Request-wide cost counters render before verbose event rows;
finished solver version rows are retired so earlier owners cannot consume the
whole request's bookkeeping capacity. Copywork envelopes are labelled separately
from measured whole-request work; diagnostic events are not a per-debit stream.
This first increment need not retrofit every existing analysis: any graph client can use the generic
API without depending on the target package.

The primary engineering model is Clang's
[flow-sensitive Logger](https://clang.llvm.org/doxygen/classclang_1_1dataflow_1_1Logger.html):
analysis boundaries, block revisits, element visits, state recording and
convergence belong to an observer with disabled and textual implementations.
Its [HTML logger](https://clang.llvm.org/doxygen/HTMLLogger_8cpp_source.html)
demonstrates linking source, CFG position, iteration and state; a graphical
backend is optional. Keep L observation limited to facts already computed.

[MLIR's data-flow implementation](https://mlir.llvm.org/doxygen/DataFlowFramework_8cpp_source.html)
provides the matching dependency/update/worklist event model. Souffle's
[provenance interface](https://souffle-lang.github.io/provenance) provides
minimal-height explanations, bounded depth and separately expandable subproofs;
its [profiler](https://souffle-lang.github.io/profiler) separates rule/iteration,
copy and tuple counts. These inform focused presentation and optional counters.
Pacak and Erdweg's
[Interactive Debugging of Datalog Programs](https://www.pl.informatik.uni-mainz.de/files/2024/06/datalog-debugging.pdf)
(OOPSLA 2023, DOI 10.1145/3622824) supplies the step-into/step-over interaction
model. L retains its existing evaluation algorithm; only those inspection
interfaces are relevant here.

## Inline resolved procedural IR

`llirinline` is an optional, language-neutral graph transformation in
`rxfnsl-analysis.rxbin`. It depends on the core IR owners, with no dependency
on graph solvers, RXAS, source grammars or a particular call family. A frontend
resolves each selected call and supplies its ordinary by-value convention:

```rexx
import llirinline
edit = .llirinline..request(reference graph,1000000,1000000,67108864)
formalInputs = .int[]
formalInputs[1] = 1
formalInputs[2] = 0 /* omitted optional formal */
reason = edit.select(call_operation_id,callee_function_id,formalInputs)
change = edit.change()
```

Every formal maps to one original call-input ordinal, or zero for omission.
The map must account for every call input exactly once. Required presence,
input/result types, result arity and ordinary next continuation are checked.
There is no generic built-in CALL operation: the adapter promises that its
resolved extension has the callee's by-value argument/result semantics and
that moving the body preserves invocation-specific numeric, signal, binding,
ownership and observation duties. Exposed aliases, variadic conventions,
activation protocols or hidden invocation state need an actual language-owned
adapter contract; the generic clone does not infer them from operation names.

The first profile clones all existing scalar types, typed slots, ordinary
blocks, ordered edges, attributes and source provenance. A straight-line
callee ending in one return expands in the caller block and maps the immutable
return value directly. A callee CFG captures actual values once in typed private
slots, maps all local storage, sends normal returns through one result slot and
continuation, and spills only original caller values used across an actual
split. Optional reads select the supplied value or the existing eager fallback;
`hasarg` retains original presence. Callee origins remain primary, with the
removed callsite retained as an ordered contributor. Original normal functions
remain available. Only original selected sites expand: calls copied inside a
callee remain ordinary calls, so this is one generation, not recursive
whole-program expansion.

Invocation-wide `core.protect` cannot simply be copied past a removed return;
it retains the call with `LL_IR_INLINE_UNKNOWN` until an adapter has a scoped
protection contract. Unknown continuations likewise retain that site. Read
`refusal(operation_id)` for its exact reason. A malformed resolved map is
`invalid`; insufficient work or logical storage is `limit`. Selection,
inventory and reconstruction share the same cumulative work allowance; planning
storage and the output arena share the logical-byte cap. These bounds do not
describe VM heap/RSS. An empty selection performs no graph inventory.

`change()` returns the ordinary `llirservices.change` protocol. A candidate
is published only after complete freeze/verification; failure retains the
original graph. The exact source reference/revision must remain live and
unchanged through publication and coordinate queries. Equal saved bytes from a
copied or replaced owner confer no authority. Obtain region coordinates before
replacing that source variable, or retain a separate stable source field.

`regions()` and `region(i)` describe each successful expansion. A region exposes
`site`, `callee`, `entry`, `continuation`, inclusive `first`/`last` operation IDs,
and `blocks`/`block(i)`, `slots`/`slot(i)`, `values`/`value(i)` and
`exits`/`exit(i)`. An identity expansion can have zero operation extent. These
coordinates belong to that exact returned revision; a later transformation
must remap them. Backends map actual emitted segments, rather than assuming
numeric IDs form one physical range. Coordinates are structural data, not a
proof of cleanup or authority to insert NULL, ENDLIFE, state saves or VM frames.

The current research G adapter supplies the existing fixed typed procedural
profile, not a new B frontend or Classic C activation lowering. Its lack of
reference creation and local policy setters means no invented logical lifetime
or signal-restoration duty. A normal/prepared target emitter still owns actual
numeric dependencies, result COPY and truthful inline diagnostics. The
[independent neutral fixture](../tests/library/ts_llirinline.crexx) compares
original, handwritten and transformed graphs for direct results, returning
control, omission/presence and exact byte values, with atomic limit/map and
stale-owner refusals. Registration does not establish unrun qualification.

## Native RXIR development boundary

The opt-in [native RXIR component](../../../rxir/README.md)
imports the checked version-2 binary form into a registered MLIR dialect.
The research frontend exports before optional Level L optimisation. The native
pipeline initially folds exact G int64 add/sub/mul only when signed overflow is
excluded. All other operations remain conservatively anchored; the complete
wire image retains their effects, ordered control, source and ownership data.
The dialect does not yet expose these anchors to general control-flow,
alias, storage-promotion or interprocedural passes.

Export preserves schema, operation/result identities, CFG and origins, appends
constant payloads and compacts operand rows. Consumers reload through the
existing matching-schema loader and owning RXAS selector. Native envelope
checks do not replace semantic codecs or that verification boundary. A
zero-fold image is byte-identical, including the early Classic C condition
transport control. This control establishes no new C optimisation precision.

The first driver uses files and repeats frontend admission to recover its
source-dependent schema. Its cost belongs to preparation/selection, separately
from native pass time. Existing selectors still own numeric/ABI setup and can
retain temporary loads/copies after the native fold. The
[authoritative plan](../../PLAN.md#active-strategy)
owns the selected optional RXPA provider packaging and the
main-compiler-before-RXAS-import order. The self-contained provider, general
retained-session bindings, cross-edit analysis repair and LLVM execution are
not delivered by this PoC.

