# Level L intermediate representation

The `llir` module supplies checked numeric storage, construction handles,
read-only views, exact saved forms and a text emitter. `llirservices` supplies
revision-bound facts, flow analysis, semantic-service dispatch and atomic
transformations. Both are Level B modules in `rxfnsl`.

The optional `rxfnsl-analysis` package adds `llgraphobserve`, `llirgraph`,
`llirssa`, `llirssair`, `llireffects` and `llirinline`, with
no cREXX frontend, runtime or instruction dependency. The separately selected
[`rxfnsl-rxas` package](rxas-design.md) supplies instruction records and register
assignment. Neither enters the core image or grammar bootstrap. Source-language
policy stays in its frontend/adapters. The optional
[`rxfnsl-execute` package](execute-design.md) coordinates bounded runtime
execution through trusted handlers; constant evaluators below do not execute
effectful programs. Execution support does not imply that an arbitrary family
or every structurally valid IR control is executable.

`stage-l-libraries` prepares all four SDK images for normal bytecode installation.
Their import/link closures stay separate: build the individual `rxfnsl` target
for the core alone. Grammar bootstrap imports only core/library, and a static
program needs only the runtime services selected by its emitted code.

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
delivered-value shell described in [RXAS design](rxas-design.md).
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
need not depend on the target package. The [toolchain plan](../../research/level-l/toolchain/PLAN.md)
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
[RXVM timing/count profiler](../../docs/ai-context/RXVM_INTERPRETER.md#timingcount-profiling)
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

## The model

An **intermediate representation**, or IR, describes operations and how their
results are used. A compiler builds it after recognising source syntax and
checking language rules. An AST describes the source constructs; IR makes their
evaluation order and control transfers explicit.

A **module** owns functions, constants and source origins. A **function** owns
local slots and blocks. A **block** is an ordered sequence of operations ending
in one control operation. A **value** is an immutable result of an operation.
A **slot** is mutable storage within one invocation. An **edge** connects a block
to a possible successor.

A temporary value may be used only after its definition in the same block.
Store a value in a typed slot and load it in another block when it must cross a
branch or loop. This representation uses no phi nodes: the special join values
of an SSA representation. Arguments and constants become local temporary values
through explicit operations.

```text
function main -> core.void
  entry:
    %1 = core.constant 2 : crexx.g.int64
    %2 = core.constant 3 : crexx.g.int64
    %3 = crexx.g.iadd %1 %2
    %4 = crexx.g.itext %3
    crexx.g.say %4
    core.return
```

The percent numbers identify operation results. They are neither source variable
names nor machine registers. `crexx.g.iadd` gets its arithmetic meaning from the
compiler's registered operation family. Level L supplies its storage and checks.

## Register a contract

A family has a name and semantic version. Types have codecs for exact constants;
operations declare named inputs, results, attributes and effects. Finish the
schema before constructing a module.

```rexx
schema = .llir..schema()
family = schema.family('demo',1)
integer = family.type('integer',.llir..intcodec() as .object)
add = family.operation('add')
call add.input('left',integer)
call add.input('right',integer)
call add.output('value',integer)
call add.state('none')
call add.failure('overflow')
call add.termination('returns')
call add.evaluator(my_evaluator as .object)
contract = schema.finish()
```

Names use ASCII letters, digits, underscore and dot. Source-language names and
source files can contain Unicode. Family registration qualifies a local type or
operation name, so `integer` above becomes `demo.integer`. Duplicate names,
foreign types and wrong service interfaces produce `LL_IR_SCHEMA` diagnostics.
A frozen contract cannot be edited. While registering signatures, `schema.type(name)`
looks up an already registered type, and `schema.boolean()`/`schema.voidtype()`
provide the core handles without prematurely freezing the schema. The finished
contract provides the corresponding read-only lookups.

Mutable signature reads reflect each added field immediately. Duplicate field
admission visits only the same operation and mode, retaining loose name equality
and original refusal behavior. Its temporary heads and backlinks are private
owned builder state, and do not change field IDs or declaration order. A successful
freeze derives an owned index by operation and field mode, preserving original
global field IDs and declaration order. Sealed arity/ordinal reads use that index;
the exact canonical schema manifest is cached after its first complete rendering.
Unsealed data and poisoned partial schemas retain their existing scan/manifest
behavior. Copied or returned contracts own their index/cache values, without
references into a builder's locals. Compatibility still compares exact manifest
bytes across owners, rather than requiring the same owner identity; the index
and cache do not change the wire format or public read/mutation surface.
Registration calls its existing mutation and name-lookup authorities through a
scoped receiver alias. Scalar module readers and operation-view construction
likewise address the module's anchored arena without snapshotting that arena.
Returned strings/scalars keep their owned-value contract, and an operation view
continues to borrow the same arena with its existing identity/lifetime checks.

Named operation-attribute reads resolve their ordinal once through the schema
owner's `fieldordinal` helper, using the existing ordered field-ID index or the
unindexed field-table fallback. Loose name equality, first-match order and the
missing-attribute error are unchanged, including numeric-looking and padded
queries. The operation view performs its original lifetime/identity check before
delegating to the single `arena.attribute(operation,name)` decoder. Target
record views check the current arena's serial, error, operation range and record
kind before reading that same decoder or a scalar row directly; they do not
construct temporary operation views for individual record fields. No reference
or validity result is retained across reads. Generic operation-view diagnostic
reads retain their existing owner policy, while target records retain their
existing rejection of an errored module. This adds no field/index/cache or
unchecked read authority and preserves the missing-attribute error and owned
binary result contract.
These read aliases do not escape into persistent owner state.
Private storage changes can still change `META_ATTR` slots used by imported
inline templates. Restage current metadata and rebuild its declared consumer
closure, including aggregate-image imports, before reusing linked consumers.

The default state, failure and termination summaries are `unknown`.
`state('none')` means no access to mutable state or observable output.
`failure('none')` means no language failure; other named failure summaries retain
that possibility. `termination('returns')` means ordinary continuation, including
propagation of a declared failure out of the function. `diverges` and `transfer`
identify other outcomes. Ordinary flow analysis refuses these incomplete
continuations. `llirservices.analyse(owner,budget,?admittedControl)` permits a
trusted consumer's explicit operation IDs after it has checked their terminal
control contract. The executor derives this list from checked graph-bound ports
and structured summaries. This reuses the existing definite-assignment lattice;
it neither changes graph edges nor authorizes execution or optimiser rewrites.

### Declared extension control

An extension may declare structural block control independently of its semantic
termination summary:

```rexx
route = family.operation('route')
call route.control('terminal',2,8)
stop = family.operation('stop')
call stop.control('terminal')
```

`control(flow,minimum=0,maximum=0)` admits `next` or `terminal`. The default
`next/0/0` has no successors and continues to the next operation in the block.
`terminal` ends the block and requires an inclusive successor-count range;
`terminal/0/0` has no declared successor. Bounds are unsigned 32-bit counts,
with `minimum <= maximum`; actual graph and draft growth still obey request
budgets. A table-like operation can therefore declare bounded fanout without
pretending to be a sequence of Boolean core branches. Edge meanings, including
case order, normal/exceptional roles and dispatch behavior, belong to the
registering family. This API does not redefine `core.protect`.

Append actual targets in their declared order:

```rexx
statement = entry.operation(contract.operation('demo.route'),at)
call statement.successor(first)
call statement.successor(second)
call statement.successor(first)
operation = statement.finish()
```

`opdraft.successor(block)` requires a live block in the exact same module owner
and function. Duplicate destinations remain distinct ordered edges. The method
checks arity and prospective numeric-row budget before growing its private
draft array; it neither allocates graph rows nor charges reservation counters.
`finish()` checks the full count and writes the existing owned edge rows. A
terminal extension must be last in its block, and no operation may follow it.
Freeze and text/binary decoding apply the same arity, target ownership and
terminator checks, including unreachable blocks.

`operation.flow()`, `.minsuccessors()` and `.maxsuccessors()` expose the frozen
descriptor's structural contract. Default controls emit no additional manifest
line, preserving existing exact schema bytes. Nondefault controls add the
canonical `control terminal MIN MAX` line after the operation declaration.
The existing saved-form tables and envelopes carry the actual successor rows;
exact manifest compatibility also checks the structural contract. Schema copies
own these declarations, and frozen mutation remains forbidden.

`llirservices` reconstruction preserves ordered edges and refuses a target
schema with changed control bounds or flow. Constant evaluation, pure-operation
deletion and pure lowering cannot remove a structural terminator, even if its
state/failure/termination summaries otherwise look pure. Generic execution
refuses structural `terminal` extension flow explicitly: declaring successors
is not a runtime dispatch capability. This differs from a `next` extension whose
semantic termination is `transfer`/`diverges`, admitted only through the
executor's checked transfer port. The ordinary graph index can still analyze
the declared CFG without a private graph or fabricated branch cascade.

State and failure names are compiler-owned contract identifiers. Level L does
not infer aliasing, effects or mathematical properties from a name. Complete
language semantics belong to the registering application. The normal control
contracts and the meaning of core slots cannot be redefined by an extension.

### Types and exact constants

A `typecodec` implements three methods:

| Method | Result |
|---|---|
| `parse(text)` | Exact `.binary` encoding of the external literal text. |
| `check(bits)` | Empty string for valid encoding, otherwise an explanation. |
| `format(bits)` | External text representing those exact bits. |

Built-in codecs are `intcodec` (signed 64-bit little endian), `boolcodec` (one
byte, zero or one) and `bytescodec` (arbitrary bytes, with uppercase hexadecimal
external text). `core.boolean` uses `boolcodec`. `core.void` denotes absence of
a function result and cannot type a temporary, slot or constant.

`constant(type,text,origin)` uses the codec to parse a literal.
`constantbytes(type,bits,origin)` checks an already encoded constant. Exact byte
identity is distinct from source-language numeric equality. Define an operation
when the language needs a comparison or conversion.

### Semantic services

Services are host-registered Level B objects. Loading an IR file never discovers,
loads or executes callback code from that file. A host must supply the matching
frozen contract, including its trusted services.

| Interface | Method and purpose |
|---|---|
| `llir.verification` | `check(opview) -> string`. Additional semantic checks after all structural checks; empty string means success. |
| `llir.evaluator` | `evaluate(request) -> evaluation`. Compute exact constant results from literal operands and explicit facts. |
| `llir.lowering` | `lower(lowerrequest) -> fragment`. Construct replacement operations in the supplied destination block. |

Register them with `operation.verifier`, `.evaluator` and `.lowerer`, passing an
explicit `as .object` value. The structural signature generates the basic type
and arity checks; a verifier adds relationships specific to that operation.

An evaluator request offers `opcode()`, `operation()`, `size()`, `at(ordinal)`,
`has(key)`, `get(key)` and `budget()`. `at` returns exact operand bytes.
`operation()` provides read-only access to typed inputs, results and attributes.
The readable dump includes extension attributes by name (for example,
`target="TWICE"`), with the registered type codec formatting their values.
The versioned text/binary codecs remain the lossless interchange formats.
A context fact belongs to the input operation in the current module revision.

An evaluator returns `.llir..evaluation(status,message)`:

| Status | Meaning |
|---|---|
| `constant` | Append every exact result with `add(bits)`, in declared order. Record each consumed context fact with `use(key)`. |
| `keep` | A justified constant is unavailable. Leave possible runtime arithmetic errors as runtime operations. |
| `invalid` | Malformed IR or a broken semantic contract. |
| `limit` | The service's cooperative work budget was exhausted. |

The coordinator rejects wrong result counts, invalid encodings, missing consumed
facts, unknown outcomes and service signals. It requires no mutable state effect,
a known failure summary and ordinary continuation before accepting a constant.
An evaluator must establish that its particular inputs return those results
without a language failure. This permits a checked addition to fold `2+3` while
retaining an overflowing expression. A correct result encoding alone is not a
proof of the evaluator's arithmetic: compiler tests and proofs establish that
contract.

A callback is trusted Level B code, not a sandbox. The request budget is
cooperative; it cannot interrupt a callback that ignores it. Destination storage
budgets and coordinator work budgets are checked separately.

## Build and inspect a module

```rexx
draft = .llir..builder(contract)
source = draft.source('example.txt','say 2+3' as .binary)
at = source.origin(0,7)
main = draft.function('main',contract.voidtype())
entry = main.block('entry')
left = entry.constant(integer,'2',at)
right = entry.constant(integer,'3',at)
sum = entry.binary(add,left,right,at)
total = main.slot('total',integer)
call entry.store(total,sum,at)
call entry.returnvoid(at)
graph = draft.finish()
if graph.error() <> '' then say graph.error()
```

Ranges are zero-based, half-open byte ranges. The example's range covers all
seven bytes. Use `draft.synthetic(description)` for generated material without
source text. `origin.derive()` retains a contributing origin. Origin methods
include `first`, `last`, `filename`, `sourcebytes`, `kind`, `parents` and `parent`.
Kinds are `exact`, `composite`, `derived`, `synthetic` and `recovered`. Any
recovered origin prevents successful executable-module publication.

`source.contributingorigin(first,last,kind,parents)` accepts an ordered
`.object[]` of `llir.origin` handles belonging to that exact arena. It retains
every contributor, including repeated handles and shared DAG ancestors.
Foreign, expired, future or invalid handles fail before adding origin rows.
The low-level `arena.contributingorigin(source_id,first,last,kind,parents)`
accepts the existing numeric kind and a `.int[]` of positive prior-origin IDs.
Both APIs preserve input order and multiplicity. Construction validates the
complete source/range/kind/parent set and prospectively checks the existing
entry/byte limits for one six-column origin row and all contributor rows.
Invalid input or insufficient budget adds neither origin nor contributor rows.
`arena.origin(...,parent=0)` delegates through the same algorithm with zero or
one contributor. The existing origin/contributor tables, successful legacy
bytes and wire version are unchanged; no alternate provenance structure or
parent-count restriction is introduced.

`finish()` freezes and verifies the complete draft, including unreachable
blocks. On failure the result reports an error and exposes no successful graph
or encoded output. Existing published modules remain usable. A published module
supports `functions`, `function(id)`, `blocks`, `operations`, `operation(id)`, `block(id)`,
`dump`, `text`, `binary`, `bytes`, `capacity` and `identity`.

### Construction reference

| Owner | Methods |
|---|---|
| Builder | `function(name,resulttype)`, `source(name,bytes)`, `synthetic(description)`, `bytes()`, `finish()`, `error()`. |
| Function | `argument(type,optional=0)` before creating blocks; `exportas(name)`; `block(name)`; `slot(name,type)`. The first block is the entry. |
| Block | `constant`, `constantbytes`, `readarg(ordinal,origin,fallback)`, `hasarg(ordinal,origin)`, `load(slot,origin)`, `store(slot,value,origin)`. |
| Block | `binary(descriptor,left,right,origin)` for two inputs, one result and no attributes; `operation(descriptor,origin)` for a named draft. |
| Block | `jump(block,origin)`, `branch(boolean,yes,no,origin)`, `protect(normal,exceptional,origin)`, `returnvoid(origin)`, `returnvalue(value,origin)`. |
| Operation draft | `input(name,value)`, `attribute(name,bits)`, `attributeconstant(name,source,id)`, `finish()`. Every declared field must be supplied once. |
| Operation view | `name`, `inputs`, `input`, `results`, `result`, `namedresult`, `attribute`, `origin`, `next`, `blockid`, `successors`, `successor`, `schema`. |
| Value handle | `type`, `isconstant`, `bytes` for literal constants. |

`builder.bytes()` reads the current arena's admitted logical row/pool extent,
the quantity retained by `module.bytes()` after finish. It does not construct
an owned snapshot, spend another allowance or report VM capacity/RSS. A
composing owner can use it to reserve finish publication before construction.

Shared construction owners can explicitly attach an already constructed
constant with `opdraft.attributeconstant(name,source,id)`. `source` is a live
reference to the draft's exact arena; an equal copied arena is foreign. The
constant row must exist and match the declared field type, checked both when
attached and again at `finish()`. Missing, duplicate and unknown fields keep
their existing errors. Each operation still receives its own attribute row;
only the referenced constant is shared. Ordinary `attribute(name,bits)` retains
its original constant construction and codec checks. Explicit references add
no automatic interning or codec-purity assumption; mandatory freeze still checks
every actual constant and attribute. Record layouts and saved formats are
unchanged. Framework owners must charge their bounded lookup/storage work.

On a draft with no attributes yet, `stageattributeconstants` checks four
field names in declaration order and the types of three constants from the
same arena. On success it attaches those constants and returns the ordinal
of the fourth field. If the group does not match, it returns zero and leaves
the draft available for named insertion. `attributeat(ordinal,name,bits)`
attaches bytes to the matching vacant field. The ordinary `finish()` path
rechecks the constants and runs the codec for the byte value.

An operation draft produces a view; use `namedresult('value')` to obtain a result
by its declared name. Read operations in a block with `block.first()` and
`op.next()` until `op.valid()` is false. Function results currently have one
value or `core.void`; extension operations may have multiple results.

The ten core operations are constant, argument, load, store, jump, branch,
return, hasarg, optionalargument and protect. A branch consumes exactly `core.boolean`, with true then false
successors. A return matches its owning function's result. Edges stay within one
function. A block has one final jump, branch, protect or return. Extension operations in
this profile are straight-line operations; graph control uses the core forms.

### Invocation protection

`protect(normal,exceptional,origin)` declares normal continuation and an
exceptional entry for the protected remainder of the current invocation. It has
no inputs, results, attributes or auxiliary ID. Its two successors, in that
order, belong to the same function. It ends its block and is retained control,
not an evaluated Boolean branch. The host supplies runtime exception binding,
payload transport and cleanup; Level L supplies no condition names or policies.
An interpreter or backend without exceptional execution support must reject
`core.protect` explicitly rather than silently follow only its normal edge.
Constant evaluation retains it with `keep` and does not execute either edge.
The optional [executor](execute-design.md) implements protection only with a
matching executable-manifest declaration. It retains the owned fault outcome,
unwinds crossed frames and disables that protection before exceptional entry.

Reachability and transformations preserve both edges. Definite assignment at
the exceptional entry starts from the setup preceding the declaration; later
stores on the normal path do not establish handler input values. A host using
the declaration must keep exceptional consumers within that setup contract.
No general resumable-edge or exception-matching algorithm is implied.

The intended outcome is explicit exceptional reachability that survives saved
forms and generic transformations without a false runtime condition or a
consumer-only hidden root. The implementation and focused regression ownership
is `llir`, `llirservices`, `ts_llir` and `ts_lloptimise`.

1. **LPROTECT-AC01:** construction and raw loading enforce opcode 10, zero
   inputs/results/attributes/auxiliary ID, two same-function edges and final
   block position, including malformed and foreign-owner controls.
2. **LPROTECT-AC02:** text/binary round trips retain both edges in version 2;
   version 1 rejects opcode 10 without publishing a graph.
3. **LPROTECT-AC03:** generic analysis reaches both continuations and distinguishes
   setup assignment from a store confined to the normal body. Optimisation and
   reconstruction retain the exceptional continuation while pruning unrelated
   blocks and remapping its IDs.
4. **LPROTECT-AC04:** constant evaluation retains the declaration; the independent
   execution oracle reports unsupported exceptional execution explicitly.

1. **LPROTECT-STEP01:** record the core/API/wire contract above (AC01–04).
2. **LPROTECT-STEP02:** implement structural admission and preserve generic
   edge processing; add the existing independent fixture controls (AC01–04).
3. **LPROTECT-STEP03:** qualify these controls within the owning combined
   consumer feature batch; no separate feature qualification or commit.

Optionality is exactly 0 or 1 per formal, including optional positions before
required ones. `readarg(ordinal,origin)` reads a required formal. An optional
formal requires a fallback handle of the same type, defined earlier in the same
block. The fallback is an already evaluated value: arbitrary lazy defaults
require explicit control flow. `hasarg` returns `core.boolean` for original
invocation presence, independently of value reads and assignments. The caller's
language/target contract remains responsible for passing valid required values.

`module.function(id)` returns a borrowed function view with `name`, `resulttype`,
`arguments`, `argumenttype(n)`, `optional(n)` and `exportname`. Exports must be
nonempty and unique; consumer-specific symbol syntax is outside Level L.

Publication verification indexes function, owner-local block/slot and export
names independently. It caches names once, sorts integer row IDs, then applies
duplicate decisions at the original row gates; pre-recorded errors stay sticky.
Ordinary symbolic names use ASCII-blank right-trimmed keys; the
standalone runtime's C numeric locale permits a conservative symbolic-prefix
fast path. Uncertain prefixes, including ordinary I/N-prefixed names, retain the
original loose comparisons against all relevant prior rows, including
cross-bucket pairs. Exports keep strict text
identity. This is not an all-name n-log-n claim: exceptional comparisons and
ordinary eager constructor scans remain bounded separately. Bulk consumers may
construct `arena(contract,entries,bytes,deferrednames=1)` or
`builder.deferrednames(contract,entries=1000000,bytes=67108864)`. The ordinary
three-argument builder factory retains eager admission and its existing
callable contract. The named factory selects the same immutable arena option;
it adds no separate construction or verification algorithm. This option
defers only cross-row function/block/slot/export duplicate scans to mandatory
freeze. Ordinary construction defaults to eager rejection. Types, ownership,
lifecycle, reservations, empty-name checks and the already-exported guard remain
immediate; deferred drafts cannot publish without the same complete verifier.
No cache, mutable toggle or alternate name identity is introduced.
`arena.namebounds()`
reports the populated count, maximum byte width, exceptional count and summed
byte width used by consumers' verification preflight; it does not certify rows.
`arena.poolextent(id)` returns one checked pool entry's exact byte length without
returning an owned payload copy. It is read-only on mutable and frozen arenas,
reserves no storage and retains the ordinary `LL_IR_POOL` invalid-ID rejection.
Use it to bound a subsequent payload operation; `bits()` still returns owned
bytes, while `bytes()` still counts the arena's logical storage, including rows.
Bad pool IDs remain for checked row reads. Malformed UTF8 during bounded name
preprocessing takes the existing freeze invalid-result boundary. No diagnostic
precedence is promised between independently malformed records.

Mutation of a frozen owner fails without changing its saved image. Unknown,
foreign and expired handles are rejected. The display dump includes signature
and export lines; it is still a view, not the lossless interchange format.

Handles borrow their owner through checked Level B references. Appending records
does not invalidate them. Destroying or replacing the owner does. A handle from
one module cannot be used in another. After `finish`, obtain fresh read handles
from the returned graph; draft handles still refer to the frozen draft owner.
An attempted edit to a published module raises `LL_IR_LIFECYCLE` and preserves it.

The `arena`, `table`, schema storage and reader classes are implementation
services exposed for Level B linkage and the framework's own algorithms.
Applications use the checked handles above, not raw table mutation.

## Analyse flow and record facts

```rexx
report = llirservices..analyse(reference graph)
if report.status() = 'ok' then do
  do i = 1 to report.issues()
    say report.diagnostic(i)
  end
  facts = report.facts()
end
```

`ok` means the analysis completed. `issues()` counts loads that may read an
unassigned slot. A compiler must inspect those issues before emitting code that
requires definite assignment. Structural verification alone does not establish
that every load is initialised.

Reachability follows both branch and protect edges. Definite assignment intersects the
incoming sets at a join and iterates loops until no set changes. Function entry
starts with no assigned slots. The analysis checks each reachable load against
the stores preceding it. An unreachable block is still structurally checked.
Unknown state effects or incomplete continuation contracts return `unsupported`.
Other outcomes are `invalid` and `limit`; neither publishes analysis facts.

The analyser indexes each terminator edge once in a private predecessor list.
It computes reachability from every function entry, then schedules all reachable
blocks once. A block intersects its reachable predecessors' slot sets and applies
its ordered stores; a changed exit set schedules its successors. A ring queue
holds at most one pending entry per block. Unreachable predecessors do not affect
a meet, and function entries retain empty incoming sets even with back edges.
Reachable exit sets start at the finite lattice top and only lose assignment
facts; stores generate fixed facts. Each entry transfer starts from empty,
regardless of its position in the block table. This monotone iteration also
handles irreducible cycles and terminates when no changed exit remains queued.

For `B` blocks, `E` edges and `S` slots, private index/queue storage is `O(B+E)`
and the two byte lattices use `2*B*S` bytes, with one `S`-byte transfer buffer.
The work budget checks the lattice product before allocation and charges its
initialization, edge indexing/traversal, slot meets/transfers, operation walks and
sparse fact-key searches. Each rescheduled block examines only its predecessor
and successor lists; it does not rescan unrelated blocks to discover incoming
edges. Final fact publication is also budgeted. Charges check the remaining
allowance before addition, including a maximum signed-integer budget. Work exhaustion at
any stage returns `limit` without usable partial facts; a later request starts a
fresh analysis.

These are analysis scheduling and storage bounds, not executable-value liveness
or a register allocator. The finite `core.protect` declaration exposes setup to
its exceptional entry; other exceptional/resumable edge contracts remain unsupported.
The independent `ts_llirflow` regression checks a two-entry cycle, unreachable
predecessors, independent function roots, slot-free cycles, effect refusals,
resource recovery and owner/revision invalidation using hand-checked facts.

The emitted implementation resizes `before` and `after` once to `B*S`, uses
strict byte reads/writes for lattice cells, and resizes `temp` to one `S`-byte
row. Its transfer and publication paths use the existing checked, target-sized
three-operand `bcopy`: the destination's current logical length bounds each copy
to `S` bytes. Row offsets are within the previously checked lattice product;
slot-free paths skip the copy. The initial `bincopy` calls were not sufficient:
that helper's ordinary by-value source argument copied the entire `B*S` payload
before moving the requested row. The two callers now avoid that hidden clone
without changing the BIF or VM instruction contract.

`levell_ir_flow_rxas` reads the already-built SDK RXAS and resolves storage
registers from metadata. It checks lattice versus scratch sizes, direct byte
access and bounded row-copy sites, and rejects whole-lattice copies or the old
helper calls. It ignores unrelated object copies and source/debug record counts;
it is omitted for deliberately unoptimised SDK builds. The native B seed still
emits tracing/source observations, ordinary object/fact/service calls, and some
unused inline-resize result bookkeeping. These are residual seed/ownership costs,
not additional lattice copies or a speed claim. The shape check complements
functional/resource tests; it does not prove all control-flow or alias semantics.

Facts use `has(domain,id,key)` and `get(domain,id,key)`. `get` returns exact bytes;
it raises `LL_IR_FACT` for absence. `reachable` facts belong to blocks and
`definitely.assigned` facts to load operations. Both use byte `00` or `01`.

For application analyses, construct `.llirservices..facts(reference graph)` and
use `put(domain,id,key,bits)`. Domains are `function`, `block`, `operation`,
`value` and `slot`. Explicit empty or false values differ from absent facts.
Recording a fact states the caller's conclusion; it does not prove that conclusion.
The store is bound to the exact owner and revision, and has entry/byte budgets.

## Evaluate, rewrite and lower

```rexx
facts = .llirservices..facts(reference graph)
answer = llirservices..evaluate(reference graph,operation_id,facts)
change = llirservices..rewrite(reference graph,operation_id,facts)
if change.status() = 'changed' then graph = change.result()
```

`evaluate` reports a checked result without modifying the module. `rewrite`
repeats the eligibility checks and builds a new module with the selected operation
replaced by constants. It remaps every use and gives replacement constants derived
origins. This is a one-operation transformation primitive, not an automatic
optimisation pipeline. Create fresh facts after accepting the new graph.

A change reports `changed`, `keep`, `invalid` or `limit`. Its `result()` is the
verified candidate on `changed`, otherwise the original graph. `operation(oldid)`
and `value(oldid)` map IDs into that result. `block(oldid)` maps retained blocks
and returns zero for removed ones. Zero denotes a removed operation/value with
no retained replacement. A substituted load has no replacement operation but
its used result maps to the earlier value. A multi-result fold maps its operation
to the first retained constant and each used result separately. Failed or kept
changes have identity mappings. Failed candidates are never published.

`llirservices..lower(reference graph,target_contract)` rebuilds a graph against
a target contract. Shared types must have matching names and family versions;
retained operations must have matching signatures and effects. For operations
absent from the target it invokes their registered lowering service.

A lower request supplies `source()`, `destination()`, mapped `input(ordinal)`,
derived `origin()` and `budget()`. Return `.llir..fragment('ok')` and `add(value)`
for each mapped result. `keep`, `invalid` and `limit` retain the original module.
The first lowering profile supports pure, normally returning straight-line
fragments without language failure. New operations must satisfy the same effect
contract; state operations, terminators, foreign results, type mismatches and
cross-block results are rejected. This is the foundation for registering richer
checked lowerings as compiler backends are developed.

## Optimise a frozen module

```rexx
change = llirservices..optimise(reference graph)
select change.status()
  when 'changed' then graph = change.result()
  when 'keep' then nop
  otherwise say change.message()
end
```

The optional arguments are `budget=1000000`, `entries=1000000` and
`bytes=67108864`. One private indexed batch performs same-block private-slot
propagation, exact registered constant evaluation, Boolean branch selection,
entry-rooted reachability and safe unused-operation removal. It rebuilds once;
it does not clone the graph for each fold. `keep` is a normal result when
nothing changes or a continuation contract is unsupported.

Core slots belong to one invocation and have no address/escape operation.
A load may reuse the most recent same-block stored value; an extension whose
state contract is not `none` invalidates those facts. Unknown/control-transfer
continuations keep the original graph. All function entries remain roots,
including uncalled functions. Protect declarations retain both edges. Unknown branches keep both edges; a known branch
does not grant permission to remove observable condition evaluation.

Only constants, arguments and extensions with state `none`, failure `none` and
termination `returns` are intrinsically discardable. A successful checked
evaluation additionally proves that exact instance replaceable. Reachable
stores, unsubstituted loads, output, unknown effects, possible failures and
divergence remain. Pure unused chains are removed in reverse definition order.
The profile forbids cross-block values, so this needs no repeated fixed point.

Evaluator `request.at(i)` contains the proven operand bytes, including values
propagated or evaluated earlier in the block. `request.operation()` still views
the original operation, for its attributes and origins. The evaluator must use
the request's operand bytes when evaluating; original input views need not be
literal constants. The same checked callback boundary is used by `evaluate`.
Missing services and `keep` retain runtime operations. Invalid result counts,
codecs, consumed facts or signals reject the entire candidate. Callback
equivalence and compliance with its budget remain the host provider's duty;
the work limit is not a callback pre-emption clock.

Numeric arrays hold aliases, exact-value flags/bytes, folds, selected edges,
live blocks, demanded values and previous-operation IDs. Index entry accounting
is `5*operations + 4*values + 2*blocks + 2*slots`; its logical byte charge is
eight bytes per entry plus remembered constant bytes. Destination arena limits
apply separately during reconstruction. These are per-phase logical bounds,
not a combined peak-RSS cap; VM objects, codec/callback overhead and immutable
source storage are excluded. Work counts planning visits/operands/results/edges
and reconstruction records. Existing module verification remains mandatory.

Successful reconstruction retains the source/type/slot/constant tables and
byte pool, including unused pool entries. It compacts live blocks, operations
and values. Thus fewer executable records does not imply compacted saved pools.
Replacement constants/branches have derived origins; retained operations keep
their attributes and origins. The source graph stays immutable, and analyses
must be recreated for the returned revision. No externally supplied sparse fact
is treated as a proof by this pipeline.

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

The opt-in [native RXIR component](../../research/level-l/rxir/README.md)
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
[authoritative plan](../../research/level-l/toolchain/PLAN.md#active-strategy)
owns the selected optional RXPA provider packaging and the
main-compiler-before-RXAS-import order. The self-contained provider, general
retained-session bindings, cross-edit analysis repair and LLVM execution are
not delivered by this PoC.

## Saved forms and numeric storage

`graph.dump()` is a readable named view. Optional function and block IDs filter
it. `graph.text()` and `graph.binary()` are complete lossless forms.
`llir..loadtext(contract,text)` and `llir..loadbinary(contract,bits)` require the
same registered schema manifest and return a verified frozen module or an error.
The manifest includes ordered family versions, type names, operation names,
effects and field signatures. Changing registration order changes the manifest.
The host is responsible for versioning changes to codecs or semantic services.

Binary version 2 begins with magic bytes `4C4C4952`, then u32 version 2 and a
length-prefixed UTF-8 manifest. Thirteen tables follow, each with u32 count and
width, then little-endian u32 fields in row order. A length-prefixed byte pool
follows. Each byte-pool item has its own u32 length. Text version 2 uses the same
record structure, decimal fields and hexadecimal byte strings. It preserves
embedded zeros, non-UTF-8 constants and exact source bytes. Both loaders reject
truncation, incompatible schemas, unknown versions, invalid ranges and trailing
data before publishing a graph.

| Table | Fields, in order |
|---|---|
| Functions (6) | name pool ID, result type, entry block, argument start/count, export-name pool ID (zero for private) |
| Blocks (4) | function, first/last operation, name pool ID |
| Operations (12) | opcode, block, next, operand start/count, result start/count, edge start/count, attribute start, origin, auxiliary ID |
| Values (4) | defining operation, result ordinal, type, reserved zero |
| Slots (4) | function, type, name pool ID, reserved zero |
| Operands / edges (1 each) | value ID / block ID |
| Constants (2) | type, byte-pool ID |
| Origins (6) | source, first/last byte, kind, contributor start/count |
| Sources (2) | name pool ID, source-bytes pool ID |
| Attributes (4) | operation, ordinal, type, constant ID |
| Arguments (3) | function, type, optional flag (0 or 1) |
| Contributors (1) | earlier origin ID |

Core opcode IDs are 1–10 in the order listed above. Extension IDs are 16 plus
registration ordinal. Numeric IDs are not pointers, persisted callbacks or VM
registers. Zero represents absence only in the fields that permit it.

Writers emit version 2. Readers also accept version 1 with argument rows of
width 2, all required, and private functions. They validate v1's reserved zero
export field and reject opcodes 8–10 in a v1 image. Version 2 retains the
existing record layout; older readers without opcode 10 reject it as unknown.
Neither old reserved fields
nor unknown future versions silently acquire new semantics. Clone/rewrite and
optimisation retain signature flags and exports, subject to normal budgets.

Working tables use fixed-width binary records, growing geometrically. An
operation header occupies 48 bytes. `bytes()` counts used record bytes and
byte-pool payloads; `capacity()` additionally counts allocated table slack.
These figures exclude VM objects, array indexes, schema/service objects and
allocator overhead. They are storage accounting, not process peak memory.

Source extent checks read a checked pool entry's logical length without copying
its bytes. Publication still validates every source data pool ID, including
unreferenced sources; `bits()` retains its checked owned-binary result.

Builders and loaders default to 1,000,000 records/pool entries and 64 MiB of
logical record/payload bytes. Hosts can supply different positive budgets.
Loaders also apply their byte budget to the complete input image. Facts have
separate entry/payload budgets; analyses and transformations have work budgets.
The u32 representation ceiling is reported separately from resource policy.

## Emit text without repeated whole-output copying

```rexx
out = .llir..writer()
call out.line('main:')
call out.indent()
call out.line('say "hello"',origin_id)
call out.dedent()
result = out.finish()
if result.error() = '' then say result.text()
```

`write(text,origin_id)` appends exact text. `line` adds current indentation and
LF. `indent` and `dedent` change indentation. `section()` creates another writer;
finish it and append its output with `append(reference section_output)`.
`finish` rejects unbalanced indentation and publishes no partial successful
output after an error.

Output is a list of byte chunks with origin IDs. `text()` allocates the final
buffer once and copies each chunk once. `stream(sink)` calls a registered
`llir.sink.write(binary)` for each chunk and reports a returned error or signal.
A sink may already have written preceding chunks when it fails; file publication
should use a temporary file and rename after success. The writer's default byte
budget is 64 MiB, configurable in its factory. It does not choose target
instructions or machine registers.

## Worked examples and compiler families

The [SAY example](../../research/level-l/compilers/examples/ir-demo.crexx) constructs `2+3`, converts it to
text, folds the arithmetic and conversion, and prints `5` from the retained SAY
operation. It shows before/after IR. It does not invoke a new source compiler or
an RXAS backend.

The separate [compiler family module](../../research/level-l/compilers/typed/lltir.crexx)
registers `crexx.g.int64`, `crexx.g.text`, checked `iadd`, `itext`, and `say`;
Classic `value`, explicit `numeric` context, `add` and `say`. Classic constants
preserve literal bytes. Classic contextual arithmetic has no evaluator until
its exact semantic implementation is supplied. Both SAY operations declare an
observable output effect and are ineligible for constant replacement.

The independent [semantic-service fixture](../tests/library/ts_llirservices.crexx)
defines a small non-C/G arithmetic family, a target lowering, and flow examples.
It demonstrates that the generic library has no compiler-family dependency.

The [IR owner](../tests/library/ts_llir.crexx) covers checked construction,
publication, codec and owned lifecycle, including eager versus deferred name
admission. The [optimizer owner](../tests/library/ts_lloptimise.crexx) separately
covers registered folding, control/slot cleanup, barriers and independent
interpretation. These generic controls qualify their bounded contracts, not
RXAS adapter precision, loop/alias performance or general compiler readiness.
