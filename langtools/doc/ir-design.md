# Level L intermediate representation

The `llir` module supplies checked numeric storage, construction handles,
read-only views, exact saved forms and a text emitter. `llirservices` supplies
revision-bound facts, flow analysis, semantic-service dispatch and atomic
transformations. Both are Level B modules in `rxfnsl`.

The optional `rxfnsl-analysis` package adds `llirgraph`, `llireffects` and
`llirinline`, with no cREXX frontend, runtime or instruction dependency. The
separately selected [`rxfnsl-rxas` package](rxas-design.md) supplies instruction
records, register assignment and `RXI1` inline capsule production and splicing.
Neither enters the core image or grammar bootstrap. Source-language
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
`library.rxbin`. Import `llirgraph` for graph analysis, `llireffects` for
semantic premises and checked conclusions, and `llirinline` for one-generation
resolved procedural call expansion. These services accept any admitted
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
`loops(work,bytes)` adds SCCs, cyclic/irreducible classification, backedges and
natural-loop header/membership queries. It does not claim a nesting forest for
irreducible control. `liveness(work,bytes)` supplies slot entry/exit and operation
before/after facts, plus block-local value before/after facts.

The index builds on first use. A direct query such as `index.nextop(op)`
uses the same bounds and construction budget as a query after `index.status()`.
Subsequent queries reuse the index. An out-of-range ID raises `LL_IR_GRAPH_ID`
and leaves a valid index usable.

Both demands have independent retry budgets. Check `status()` before querying
to handle construction failure explicitly. `message()` describes invalid input
or resource exhaustion. Failed construction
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

The separate frozen research reference under
`research/level-l/toolchain/langtools/doc/ir-design.md` (when `research/` is
present) retains experimental SSA, passive observation and native RXIR
integration details. Those modules are outside the production package.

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

`levell_ir_flow_rxas` reads the built SDK RXAS. It follows the block and slot
queries through the checked product, direct `bresize` instructions and bounded
row transfers. The implementation uses explicit resizes so this bound holds
without cross-module inlining. The check verifies local names and types when
the producer emits them. Initialising a binary from the empty literal before
its first resize is safe. Copying an allocated lattice or passing it through
`bincopy` fails the check. Deliberately unoptimised SDK builds omit this check.
The functional tests cover convergence and resource handling separately.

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

## Inline resolved procedural IR

`llirinline` is an optional, language-neutral graph transformation in
`rxfnsl-analysis.rxbin`. It depends on the core IR owners, with no dependency
on graph solvers, RXAS, source grammars or a particular call family. A frontend
resolves each selected call and supplies its ordinary by-value convention or
optional `arg expose` caller-slot bindings:

```rexx
import llirinline
edit = .llirinline..request(reference graph,1000000,1000000,67108864)
formalInputs = .int[]
formalInputs[1] = 1
formalInputs[2] = 2
callerSlots = .int[]
calleeSlots = .int[]
callerSlots[1] = s_x; calleeSlots[1] = slot_a
callerSlots[2] = s_x; calleeSlots[2] = slot_b
reason = edit.select(call_operation_id,callee_function_id,formalInputs,callerSlots,calleeSlots)
change = edit.change()
```

Every formal maps in `formalInputs` to one original call-input ordinal, or zero
when omitted or supplied solely through a caller slot. Every present call input
must be accounted for once. Required presence, input/result types, result arity
and ordinary next continuation are checked. There is no generic built-in CALL
operation: the adapter promises that its resolved extension has the callee's
argument/result semantics and that moving the body preserves invocation-specific
numeric, signal, binding, ownership and observation duties.

The three-argument form `edit.select(opid,callee,formalInputs)` selects pure
by-value cloning. The optional five-argument form
`edit.select(opid,callee,formalInputs,?callerSlots,?calleeSlots)` binds exposed
formals directly to caller slots without inventing pointer types or target
instructions. When either slot map is non-empty, both must match formal arity:

- `callerSlots[i] > 0` and `calleeSlots[i] > 0`: binds the callee's formal
  slot directly to the caller's live slot (`arg expose`). Repeated caller slot
  IDs across formals preserve exact aliased-actual mutation order (for example,
  `step(x, x)` where mutating formal `a` is immediately observed through formal
  `b`). Redundant entry `readarg(i) -> store(calleeSlots[i])` initializations
  are elided when the slot already holds the live caller binding, while mixed
  calls (`callerSlots[j] = 0, calleeSlots[j] = 0`) snapshot their by-value
  actuals before any exposed store can mutate an aliased caller slot.
- `callerSlots[i] = 0` and `calleeSlots[i] > 0`: valid only for an omitted
  optional exposed formal (`formalInputs[i] = 0`); allocates a private local
  slot in the caller so default initialization and mutations stay local.
- `callerSlots[i] > 0` and `calleeSlots[i] = 0`: supplies live caller-slot
  loads to `readarg(i)` with `hasarg(i)` true even when no SSA call operand was
  materialized.

The transformation clones all existing scalar types, unaliased typed slots,
ordinary blocks, ordered edges, attributes and source provenance. A
straight-line callee ending in one return expands in the caller block and maps
the immutable return value directly. A callee CFG captures by-value actuals in
typed private slots, maps local and exposed storage, sends normal returns
through one result slot and continuation, and spills only original caller
values used across an actual split. Callee origins remain primary, with the
removed callsite retained as an ordered contributor. Original normal functions
remain available. Only original selected sites expand: calls copied inside a
callee remain ordinary calls, so this is one generation, not recursive
whole-program expansion.

Invocation-wide `core.protect` and unknown continuations retain the call with
`LL_IR_INLINE_UNKNOWN` and record the exact site reason in
`refusal(operation_id)`. A malformed formal or exposed-slot map is `invalid`;
insufficient work or logical storage is `limit`. Selection, inventory and
reconstruction share the cumulative work allowance; planning storage and the
output arena share the logical-byte cap. Empty slot maps preserve the exact
three-argument work allowance, and an empty selection performs no graph
inventory.

`change()` returns the ordinary `llirservices.change` protocol. A candidate is
published only after complete freeze/verification; failure retains the original
graph. The exact source reference/revision must remain live and unchanged
through publication and coordinate queries. `regions()` and `region(i)` expose
`site`, `callee`, `entry`, `continuation`, inclusive `first`/`last` operation
IDs, and `blocks`/`block(i)`, `slots`/`slot(i)`, `values`/`value(i)` and
`exits`/`exit(i)` in the published revision. Coordinates are structural data,
not authority to insert target resets, state saves or VM frames.

The [independent neutral fixture](../tests/library/ts_llirinline.crexx) checks
original, handwritten and transformed graphs across straight-line and branching
bodies, omission/presence, exact byte values, exposed caller-slot mutation,
aliased actuals (`step(x, x)`), mixed value/exposed arguments, omitted optional
exposed slots, atomic map/limit refusals and stale-owner rejection.

## Worked examples and compiler families

When the research tree is present, `research/level-l/compilers/examples/ir-demo.crexx` constructs `2+3`, converts it to
text, folds the arithmetic and conversion, and prints `5` from the retained SAY
operation. It shows before/after IR. It does not invoke a new source compiler or
an RXAS backend.

The separate research compiler family module (`research/level-l/compilers/typed/lltir.crexx`)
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
