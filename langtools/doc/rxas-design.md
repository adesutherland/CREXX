# Level L RXAS services

`rxfnsl-rxas` is an optional Level L package for programs that select RXAS
instructions. It supplies `llrxascatalog` for the canonical instruction
description, `llrxas` for checked target records, whole-register assignment
and RXAS rendering, and `llrxasinline` for a producer-declared prepared entry/exit
convention. A compiler, code generator or another tooling program can
use it independently of the research Classic compiler.

The `rxfnsl-rxas` image alone supplies instruction construction and rendering.
The broader services include the optional typed-target and text-I/O images
described below. The separate `llrxasassemble` service and `llrxas` command
provide a research Level L assembler; linking remains owned by the native linker.

The general IR, graph analysis and semantic proof services have their own
[IR guide](ir-design.md). Source-language evaluation rules belong to their
frontend. RXAS encoding, instruction execution and runtime algorithms retain
their existing owners. This package adds no opcode, load-file format, runtime
interpreter, source-language feature or default native-tool replacement.

## Build, import and link

Build the optional image explicitly:

```sh
cmake --build cmake-build-debug --target rxfnsl_rxas
```

The result is `cmake-build-debug/bin/rxfnsl-rxas.rxbin`. A Level B consumer
imports `llrxas`, and imports `llrxascatalog` when it needs instruction queries.
Prepared-form producers also import `llrxasinline`.
Its runtime link includes `rxfnsl-rxas.rxbin` and `library.rxbin`. The package
does not require a source compiler or the general analysis package at runtime.
It is separate from the core `rxfnsl.rxbin` image and grammar bootstrap. Normal
bytecode installation installs the separately named image; `stage-l-libraries`
prepares it alongside core, analysis and execution packages. This distribution
selection does not introduce those other packages into an RXAS consumer.

The build-time native extractor links the existing `opdata.c` and
`rxopmeta.c`. Its generated B module is a checked view of `rxops.h`,
`rxopeffects.h`, `rxopsignals.h` and `rxdefs.h`, including the native component
and signal algorithms. The source fingerprint covers those headers and the
two owning C files. Changing an owner regenerates the view. Compile requests
read this prepared image; they do not invoke native source-compiler services.

Typed one-based scalar attribute access is projected from the native
`RxOpAttributeContract`, not an opcode list in a consumer. Appended catalogue
columns 134–139 expose `attributekind`, `attributeobject`, `attributeindex`,
`attributevalue`, `attributecomponent` and `attributeflags`. Kind 1 is GET,
kind 2 is SET, and zero is outside this strict, no-growth family. Operand
selectors are one-based. Root attribute-count and register-index integer
dependencies remain separate from the selected child's component/flag access.
The transfer profile publishes an existing `attribute1` addressed reference
and ordinary component/flag actions. Adapters that cannot resolve this address
retain a scoped unknown observation or component clobber, preserving pointer
bindings. Cleanup liveness keeps possible targets without inventing a definite
kill. Its coarse whole-value content shadow can additionally retain unrelated
whole-value edits despite masked component domains; this is not identity,
lifetime or native-payload exposure. Compact local/aggregate rewrites treat
the hidden access as a boundary.
String writes include their UTF/count and normalization status mask. Optional
GET availability remains unknown without a resolved selected-source read.

## Construct one function

This complete Level B program emits a small RXAS program. The virtual frame
has five cells. The two disjoint integer temporary lifetimes can share one
physical cell, allowing a four-cell output budget.

```rexx
options levelb
import llrxas

main: procedure = .int
  target = .llrxas..program(5,4)
  call target.record('main()','.locals=5')
  call target.candidate(1,'integer')
  call target.candidate(3,'integer')
  call target.record('load','r1,1')
  call target.record('icopy','r2,r1')
  call target.record('itos','r2')
  call target.record('say','r2')
  call target.record('load','r3,3')
  call target.record('icopy','r4,r3')
  call target.record('itos','r4')
  call target.record('say','r4')
  call target.record('ret','0')
  result = target.finish()
  if result.valid() = 0 then do
    say result.error()
    return 1
  end
  do i = 1 to result.records()
    say result.text(i)
  end
  return 0
```

Compile this producer with an import directory containing the prepared
`library.rxbin` and `rxfnsl-rxas.rxbin`; assemble it and link those two images.
Run the producer to save its stdout as `demo.rxas`. The ordinary `rxas demo`
and `rxvm demo` route then prints `1` and `3`. The resulting target program uses
only VM instructions; the producer's compiler/allocator package is not needed
by that static program.

`program(virtualLocals,registerBudget,workBudget=1000000)` owns one bounded
function. `virtualLocals` bounds input local identities; `registerBudget`
bounds the validated physical result. Allocation can therefore admit a virtual
frame larger than the physical budget. Work exhaustion is a separate atomic
failure, rather than evidence of a language error.

`record(mnemonic,operands='',origin=0)` admits each selected instruction before
allocation. `recordline(text,origin=0)` is the corresponding adapter for a
producer with one selected instruction per line. It strips surrounding
indentation and separates the mnemonic, then performs the same admission.
Neither method reparses completed output or delegates instruction selection
to the assembler. Operand kinds, virtual local cells, fixed argument/global
locations, labels and source metadata are recorded at this boundary. Diagnostic
TRACE fields are admitted without creating allocation uses, pins or identity
constraints. Quoted bytes are preserved exactly.

`finish(reuse=1)` seals the program and returns an `allocation`. Check
`valid()` or `error()` before using `records()`, `text(i)`, `origin(i)`,
`locals()` and `assigned(virtualRegister)`. Record queries are one-based;
virtual and physical local registers are zero-based. The function header's
`.locals=` token is rewritten; other declaration metadata remains intact.
Inserted scalar resets retain the defining record's origin. Failure publishes
no text or assignment, and a finished program cannot be extended or finished
again. `finish(0)` validates and renders the exact physical identity profile,
including authored TRACE metadata. This limited text adapter omits all diagnostic
TRACE events during optional placement, avoiding stale values without adding
source-token decoding or preservation proofs. Source-step metadata stays intact.

## Storage and allocation constraints

Every local cell starts with a unique storage identity. A producer may declare
`candidate(register,'integer')` or `'boolean'` for plain scalar storage whose
language contract permits reuse. This declaration does not override machine
constraints. `pin(register)` retains a unique cell lifetime while permitting
whole-cell relocation before execution. `fixed(register)` also retains its
exact physical number. Register zero is fixed by default.

`window(base,count)` reserves a contiguous group including its count register.
For example, a count cell plus four argument cells has `count=5`. The current
conservative implementation reserves the complete suffix beginning at `base`;
implicit CALL windows are recognized from the canonical instruction contract.
Exact argument-presence flags, result separation, receiver swaps and cleanup
remain real instructions in the target stream. Their operands participate
before allocation.

The allocator uses deterministic first-fit assignment over inclusive record
intervals. An input and result used by the same instruction interfere. It
reuses only admitted scalar cells with a known non-reading initial definition
and a lifetime contained in one basic block.
A later occupant receives a `null` reset before that definition, clearing stale
payload/status components. Managed text, objects, references, addressed cells,
flag observations and failure-visible results retain distinct lifetimes;
their required releases are not advanced. All hidden helper and cleanup
instructions must be submitted before calling `finish`.

Intervals crossing a label retain unique cells: textual first-definition order
does not prove dominance of every entry. Backward-edge extents additionally pin
overlapping candidates. Signal-policy
or asynchronous/indirect control and numeric indirect local addressing use an
identity profile when a stronger whole-function proof is unavailable. Unknown
instruction semantics cannot authorize reuse. In particular, the native
catalogue deliberately marks several arithmetic signal contracts UNKNOWN;
their operands remain conservative. No component packing, speculative alias
coalescing or invented spilling is performed.

The assignment checker independently reconstructs intervals from the original
records and checks frame bounds, fixed locations, unique pinned cells,
interfering shared cells and contiguous windows. It does not trust the colour
heuristic or its cached endpoints. `program.validate(reference mapping,locals)`
also exposes this diagnostic check: `mapping[virtual+1]` is the assigned physical
number. A nonempty result rejects the assignment. This method does not publish
a program or authorize a caller-supplied map as executable output.

Record construction and checks have bounded work. First-use buckets avoid a
whole-frame scan for each instruction; the checker compares members sharing a
physical cell. Finalization indexes exact label spellings once, preserving the
first target for repeated spellings and every label's storage boundary. Label
index construction and branch lookup charge bounded key work rather than
rescanning every label per branch. Dense interference can still require
quadratic comparisons and may exhaust the request budget. Admission and
finalization work failures retain their resource-limit identity; only a genuinely
absent target has an unresolved-label record error. A rejected request can leave
a producer's previously published output intact.

## Typed assignment API

`llrxas.assignment` is the same allocation kernel used by the text `program`
adapter, exposed for consumers that already have checked typed references and
access facts. It receives numeric rows, not target/module handles, and performs
no parsing, instruction selection, reference remapping or rendering. The
consumer owns those operations and the semantic proof behind each input row.

Construct `assignment(virtualLocals,recordIds,registerBudget,work=1000000,
bytes=67108864)`, passing `recordIds` by reference as an `.int[]`. The vector
contains unique positive stable record IDs in source order; their numeric
values need not increase. The constructor validates and retains its own copy.
Zero virtual cells, zero register budget and an empty record vector are valid
when the other inputs permit them; work and byte budgets must be positive.
`error()` reports construction or later admission failure, and `remaining()`
reports remaining work.
`usedbytes()` reports retained request storage for enclosing request accounting;
work and byte limits remain owned by this assignment request.

Supply every declared row exactly once with
`row(ordinal,refs,reads,writes,kills,observations,origin=0)`. Pass all five
`.int[]` vectors by reference; admission checks and retains owned copies.
Row ordinals and vector positions are one-based; virtual and physical cells
are zero-based. Every vector has unique in-range members. Reads, writes and
observations must be subsets of `refs`, and definite kills must be a subset
of writes. An empty row explicitly records no local-cell references. Origins
are opaque numeric identities preserved for the consuming emitter.

The rows must include executable, implicit-window, ordinary metadata and hidden
cleanup references relevant to allocation. Diagnostic TRACE values create no such
references. Reads and observations require the
incoming allocation-domain state. A definite kill describes a checked
definition in that domain; it does not assert that a scalar VM instruction
clears the whole register value. Scalar candidate admission additionally requires
the consumer to prove successful initialization, equivalent zero entry and
absence of hidden status, payload, identity, lifetime or release obligations.
A binding candidate instead requires a complete incoming active-view definition
and complete retirement/observer coverage for slot, active, base and entry
identities.
Missing references or an unproved premise cannot authorize reuse or deletion.

Declare constraints before `finish()`:

| Method | Contract |
|---|---|
| `candidate(virtual,kind='integer')` | Mark a proved `integer`/`boolean` scalar or `binding` candidate under its corresponding arrival and retirement premises. |
| `pin(virtual)` | Preserve distinct storage while allowing relocation. |
| `fixed(virtual)` | Preserve distinct storage and its authored physical index. The typed API does not fix cell zero implicitly. |
| `retain(virtual,required=1)` | Retain an otherwise unused cell by default. Setting zero permits omission only when references and other constraints do not require it. |
| `window(base,count)` | Preserve the exact ordered contiguous group; `count` includes every member. Overlapping windows form one group, and a fixed member fixes that group. |
| `boundary(ordinal)` | Prevent reuse of a lifetime crossing this source-order row boundary. |
| `protect(first,last)` | Prevent reuse of a lifetime overlapping this inclusive row interval. |

`finish(mode='reuse')` seals the request once and returns an owned
`assignmentresult`. `identity` retains the entire virtual frame at its original
indices. `dense` places required cells distinctly, allowing unused cells to
disappear and movable cells to change index. `reuse` additionally shares cells
between eligible nonoverlapping inclusive intervals. An eligible lifetime
starts with a definite definition that neither reads nor observes its incoming
state, and crosses no declared boundary or protected interval. Pinned, fixed
and window cells remain distinct. These source-order intervals alone provide
no general CFG interference or every-path initialization proof; a graph-aware
consumer must impose adequate constraints or use distinct placement.

Check `valid()` or `error()` before reading the result. `locals()` gives the
physical frame extent, and `assigned(virtual)` gives the physical cell or `-1`
for an omitted cell. `resets()` counts ordered reset requests;
`reset(ordinal)` returns a `typedreset` with `virtual()`, `physical()`,
`recordid()` and `origin()`. A reset requests whole-cell `NULL` immediately
before the later occupant's first source record. The consumer emits those
resets with their origins and applies the validated mapping to its records;
allocation does not insert instructions itself. Identity and dense placement
need no resets.
Binding-to-binding reuse needs no whole-value reset: the later complete
active-view definition installs its view before any read. Mixed scalar/binding
reuse is rejected by both allocation and independent validation. A read or
observation before the complete view definition prevents binding reuse, as does
overlapping live storage. A scalar reset must never clear an active borrowed
binding.

`validate(reference mapping,locals,reference resets)` independently rebuilds
intervals and checks the proposed map against the declared rows, constraints
and current assignment mode. The mapping is an `.int[]` indexed by
`virtual+1`; resets are an `.object[]` of `typedreset` objects. Validation checks
required and omitted cells, frame bounds, fixed/identity positions, distinct
storage, inclusive interference, ordered windows, and the exact required reset
count, order, arrival record and origin. It returns an empty string on success
or a diagnostic on failure, without publishing output. It checks the supplied
premises rather than proving the consumer's machine semantics. `finish()` runs
this checker before publishing its result.

Construction, placement and validation share bounded work and logical-byte
accounting; validation also consumes those budgets. A failed `finish()` exposes
no partial mapping or reset list. A sealed request cannot accept more rows or
constraints or be finished again. The earlier text API retains its
positive-frame/budget contract and its own parsing, conservative window and
rendering behavior.

## Query the canonical instruction view

### Prepare a compiler-owned inline body

`llrxasinline` is a language-neutral member of the optional `rxfnsl-rxas` image,
alongside `llrxas` and `llrxascatalog`. It depends only on those owners and the B
runtime; it adds no frontend, core IR or analysis dependency. The
[research compiler adapter](../../research/level-l/compilers/doc/backend.md#ownership-and-public-surface)
is qualified for its selected generic/G and native consumer panel; wider
language and platform outcomes remain separate.

`descriptor(name,arity,result)` returns
`LP1;prepared=NAME;arity=N;result=0|1`, or empty for an invalid descriptor. The
name is a local ordinary identifier without parentheses, at most 1024 bytes;
arity is 0..65535. Put that optional string
in the existing `META_INLINE` envelope on the normal callable. Its ordinary
signature remains the owner of types and optional formals; LP1 is a separate
splice convention, not an I4–I7 AST template or an executable proof trace.

`preparedname(payload)` reads the same LP1 descriptor and returns its exact
carrier name. It accepts the native ordinary-symbol byte spelling and decimal
leading zeros; the existing field order, name extent, arity and result bounds
remain binding. Other optional versions return empty and remain opaque.
Malformed recognized LP1 raises `LL_RXAS_INLINE` and supplies no identity.
This shared reader identifies a relocatable body; it grants no callable,
signature, provider or expansion proof. Bounded clients charge the payload
before calling it.

`preparation(name,arity,result,region,locals,reads,writes,settings)` plans neutral
entry/exit mechanics. `settings` has five compiler-declared integers in the order
DIGITS, FUZZ, FORM, CASE, STANDARD. `reads` and `writes` are canonical catalogue
context masks from the selected body, excluding artificial normal entry setup.
Check `error()` before using `locals()` or `payload()`. Invalid contracts and
numeric snapshots produce no payload or emitted records. UNKNOWN512 means all
five numeric dependencies; it is never a sixth setting. Numeric fields retain
the independent ordinary RXAS setter bounds, including an inherited FUZZ greater
than or equal to DIGITS; no unrelated save or temporary FUZZ reset is introduced.

Construct a target with the returned local extent, then use
`entry(reference target)`, `returning(reference target,value,fallthrough=0)` at
each source return, and `exit(reference target)` once. All GETs precede SETs.
Only required fields are installed and restored, with existing executable
region/phase metadata restoring them on cold departures. A value return COPYs
to output-only `a0` before restoration; a void return leaves the captured result
unchanged. The final RET has no operand and is the single splice seam. A final
physical return may use `fallthrough=1` to omit its redundant branch. Integer
bodies with no numeric duty gain no numeric entry/exit records or saved cells.
The helper adds no lifetime clear, ENDLIFE, fake call or runtime context object.

The [numeric timing contract](../../research/level-l/toolchain/doc/inlining.md#duty-2--numeric-and-provider-context)
allows removed-RET, queued-interrupt and resuming-handler timing to differ around
ordinary successive numeric setters. No NOP, atomic return or hook-absence proof
is required to recreate those checkpoints. Real COPY effects remain, and a
selected outward departure restores required context before its owning handler.
Handlers must not rely on a numeric snapshot midway through setup/restoration.

The producer still owns the convention's semantic promises: `a1..aN` are stable
borrowed actual pointers with original presence flags; only value COPY and
presence ingress may read them, and they are not rebound, overwritten or escaped.
`a0` is output-only and is written after all required ingress. The producer owns
source evaluation order, value/alias/result duties, policy/ref/lifetime behavior
and any other normal or abrupt exit work. A required duty that cannot be expressed
keeps the normal callable without a prepared form. The native consumer trusts
that declaration and validates structure and exact provider/body binding.

`program.contextreadmask()` and `contextwritemask()` aggregate the already
catalogued admitted instructions without another parser or solver. They are
structural inventories, not point facts. An invalid draft returns UNKNOWN512,
so an admitted prefix cannot certify an absent duty. Existing admission work
charges cover aggregation; no separate proof budget or default increase is added.
`remainingwork()` reports the admitted draft's remaining allowance, or zero on
error. The compiler's preparation draft passes that remainder to final admission
and allocation, keeping its selected-body preparation and publication cumulative.

To extend this capability for another language, first state that language's
evaluation, formal presence/value/alias, result, ownership and normal/abrupt exit
duties. Supply resolved facts through its adapter; keep generic clone/mapping,
resource and publication algorithms in their shared Level L owners. This helper
currently describes a fixed numeric snapshot and LP1's stable borrowed-input,
output-only-result convention. It does not implement a language activation,
variable pool, dynamic source call, handler policy or reference-lifetime algorithm.
An actual new duty belongs in its existing shared owner when it has a consumer;
do not create a compiler-private inliner or teach the linker language-family
names. If the current convention cannot represent a required duty, retain the
normal callable until the exact extension is designed and qualified. Optional
cleanup must not be needed to make a prepared form correct.

### Inspect canonical instruction contracts

```rexx
import llrxascatalog
catalog = .llrxascatalog..catalog()
opcode = catalog.find('icopy','RR')
if opcode >= 0 then do
  say catalog.reads(opcode,2)
  say catalog.writecomponents(opcode,1)
end
```

`find(mnemonic,signature)` returns the canonical opcode, or `-1` for an unknown
or non-source instruction. Signature characters are the owning RXAS operand
kinds: `R` register, `I` integer, `F` floating, `D` decimal, `S` string, `C`
character, `B` binary, `L` label and `P` procedure. An empty signature describes
a no-operand instruction. Do not duplicate opcode numbers in consumers.

The named query surface is:

| Queries | Meaning |
|---|---|
| `count()`, `version()`, `fingerprint()` | Complete native slot count, SDK view profile and owning-source identity. |
| `mnemonic(op)`, `signature(op)`, `sourcevisible(op)` | Source spelling, operand kinds and source availability. |
| `flow(op)`, `classification(op)`, `implicit(op)`, `semantics(op)`, `barrier(op)` | Native flow/effect classification, implicit register rule and semantic flags. |
| `reads(op,i)`, `writes(op,i)`, `kills(op,i)`, `branch(op,i)` | Conservative operand effects, proven value kills and label operands. Operand positions here are one-based. |
| `readcomponents(op,i)`, `writecomponents(op,i)` | Native component masks; a scalar payload write is not a complete register-cell reset. |
| `signalstate(op)`, `signalphase(op)`, `signalsource(op)`, `signalsourceoperand(op)`, `signalnames(op)` | Completeness, failure timing and signal identity source. Native source-operand indices are zero-based, with `-1` when absent. |
| `failurewrites(op,i)`, `failurecomponents(op)`, `failurecontext(op)` | Writes potentially visible on a failure continuation. |
| `signaldependencies(op)`, `continuations(op)`, `signalproperties(op)` | Intrinsic numeric/plugin/policy dependencies and admitted failure outcomes/observations. Properties distinguish structural `POLICY_WRITE` (8), `PENDING_WRITE` (32), and static signal-name validation failure `STATIC_NAMES_TERMINAL` (64); an explicitly requested valid signal remains catchable. |
| `executioncontinuations(op)`, `continuationmask(name)` | Callback-inclusive execution continuation mask and native selectors `normal`, `skip`, `handler`, `unwind`, `terminal`, `all`. Invalid execution opcodes return conservative ALL; an unknown selector name returns zero, not a proof about an instruction. |
| `policyeffect(op)`, `policysource(op)`, `policysourceoperand(op)`, `policyname(op)` | Typed structural-policy or pending-delivery transfer, selected by `signalproperties`. `BPOFF` clears a pending BREAKPOINT bit and retains its typed name/effect; it does not remove an installed handler or establish IGNORE. |
| `unbounded(op)` | Native indirect-write/branch or asynchronous-entry flags require conservative frame handling. |

Operand presence and component projections are separate contracts. The actual
read/write bits are columns 9/10 (`reads`/`writes`); columns 13/14/31 describe
component types and precise successful write/clear projections. A nonzero
component mask alone does not establish an operand access: a string destination
can have a STRING projection without being read. Gate explicit component reads
with `reads`, and writes/clears with `writes`, before constructing value histories
or uses. Binding recipes, failure continuations, callbacks and conservative
may-effects retain their separate contracts.

Numeric enums and masks are those in `binutils/include/rxdefs.h`; this package
does not assign another numbering. A proven value kill, a component write and
a failure-visible write answer different questions. Missing or UNKNOWN signal
knowledge must not become a non-failing assumption. `field(op,column)` exposes
the versioned low-level catalogue row for tooling; prefer the named methods.

Signal producers keep separate contracts: intrinsic events use `continuations`,
callbacks use `executioncontinuations`, and independent ambient events are not
restricted by an intrinsic NONE contract. Physical return callbacks cannot
resume after that RET or enter its departed procedure's handler; normal return,
outward exits and ABI/COPY/lifetime effects remain. This is native execution
contract integration, not a RET opcode permission list or scalar/flag coupling.

For synchronous handler recovery, the compact epoch adds one `resumed` edge
with a `handled` response to the canonical skip successor. `CALL_BRANCH`
retains its handler-call target edge. Named policy tokens keep their enum
identity; their separate truth facet asks whether a handler call may resume,
not whether that enum is nonzero. A supported handler return preserves caller
pointer mappings, numeric context and structural policy, while reachable
pointees and real effects may change. A charged scan-time caller-exposure
summary distinguishes possible export from ordinary indirect-write/effect
clocks. A canonical zero-handle CALL exports no owned backing;
actual/result/window handles, alias/reference ingress and
unknown or protected frame/callback access remain conservative. With no
possible export, resumed handlers preserve owned BASEs and caller alias/ref
clocks 14/15, while external/dynamic values still invalidate. Otherwise the
existing pre-edge guard applies. Unresolved proofs keep the original
instructions; edge facts do not borrow a later consumer's exposure census.

## Assemble physical RXAS with optimization OFF

The optional `rxfnsl-rxas-assemble.rxbin` image supplies
`llrxasassemble..service`. It accepts the current public RXAS syntax and returns
RXBIN 007 through the common binutils graph/codec owner. Level L owns source
admission, operand selection, constants, symbols, metadata, physical layout and
fixups. It invokes no native RXAS parser or assembler. Existing native tools
bootstrap its implementation.

```rexx
import llrxasassemble

assembler_service = .llrxasassemble..service()
assembled = assembler_service.assemble(source as .binary,'client.rxas','client:assembly')
if assembled.status() = 'ok' then output = assembled.output()
else say assembled.diagnostic()
```

`service.assemble(source,name,artifact,work=1000000,bytes=67108864,?limits,
level=0,optwork=1000000,optbytes=67108864,?observer)`
requires explicit stable logical source and artifact identities. A result owns
`status` (`ok`, `invalid` or `limit`), `diagnostic`, `usedwork`, `usedbytes` and
an `llir.output`. Only `ok` supplies publishable binary output. Independent or
failed later calls cannot mutate an earlier result. The command publishes that
output through `llfileoutput`; failures preserve the previous destination.
`assemblywork/assemblybytes` and `optimizationwork/optimizationbytes` report the
separate owners; the existing totals sum them. These are cumulative logical
reservations, not CPU clocks or RSS.

Optional argument 10 is a borrowed `reference .llgraphobserve..session`.
The binding forwards only a live, identity-matching observer to its compact
stream. Omission keeps the ordinary observer-off route; stale, disabled or
dropped diagnostics cannot change assembly decisions, output or producer
allowances. Existing bounded counters use
`rxas.legacy:rxas.assemble:agcopy.*` keys. The maintained build-only
`llrxas_aggregate_observe` client renders a bounded counter census; it adds no
public command flag or second analysis route.
A focused `rxas.exposure` event records the first scan-time row that makes
owned export possible, including its held row/original record, opcode/mnemonic
and catalogue classification, observation, callback and call-handle fields.
It adds no proof queries or ordinary producer-ledger charges. Bounded event
and rendered text may truncate fields; a focused witness needs sufficient
per-event payload bytes, for example an explicit 2048-byte allowance.

The assembler request retains its factory-owned immutable source module.
Module-name and global-count scalar reads use lexical borrowed receivers so
native bootstrap inlining need not copy that complete module. G-bank checks
bind the borrow only within the G branch; encoding/admission reads retain their
original protected scope and evaluation order. Physical coordinate/overflow
arithmetic, validation, logical charges and required record/result copies stay
unchanged. This uses existing `reference`/`dereference`, without a cached scalar,
new ownership contract or public API. Maintained OFF/FAST service, physical,
G and global-bound refusal/atomicity controls cover this receiver-borrow
contract. Logical bytes and process memory remain separate resource measures;
these checks establish no general throughput or wider platform qualification.

The default level is 0 (OFF). No cleanup, point analysis, assignment, register renaming
or inliner is constructed. This route preserves physical same-start procedure
aliases, fallthrough, ordered instructions, registers, forward fixups, exact
literals and all supported metadata. It does not convert the source to the
typed optimizer's more restrictive function/control model. Opaque compiler
inline payloads remain opaque; assembling them does not certify their meaning.
The retired TRACE value-source `K` source form is rejected by both assemblers;
its old native pool offset has no portable source spelling. Existing RXBIN 007
`K` binary records keep their codec compatibility. No shadow native-offset pool
or new syntax is introduced by the research assembler.

Explicit level 1 selects `llrxaslegacy` over the shared private
`llrxasmachine.stream`. The binder resolves and validates the complete authored
source once, including operands and metadata that an optional edit might remove.
The stream borrows that immutable physical owner and canonical literal pool;
it stores numeric rows/operands and symbolic label/procedure/table IDs. Native
local/CFG bounds and semantic-family proof duties apply. Candidate discovery
precedes procedure-only shared graph/persistent facts, and exact epoch/revision
checks guard sparse atomic edits. This route does not use the strict typed
target adapter or invoke native optimization. Selected local macOS ARM64
qualification covers fixed family/physical, independent runtime, limit/reuse
and installed command/library consumers. This does not establish whole-compiler,
other-platform, sanitizer or release coverage.

The selected explicit level-2 contract runs the legacy families first, then a
bounded aggregate-snapshot consumer over the same physical stream. It does not
construct the rich `current`/SSA adapter or restart general inlining. Cheap
COPY/attribute/use discovery precedes demanded facts in an exact immutable
epoch; the shared persistent kernel owns captured-path ancestry/overlap.

Each procedure stages its call index once: capture guard/count tokens, freeze
the complete coarse exposure census, refine private counts, then build the
final use/exposure index after all refinements. Ordinary calls can retain both
actual and result value handles. Only a known nonnegative integer count with
owned, unexposed backing, no frame observation and an unchanged canonical
prefix can narrow a counted window; initialization still precedes count
capture. Unknown counts keep the coarse window, and one refinement cannot
justify another. Explicit-actual calls without counted
windows retain their actual/result exposure without a count query.

A snapshot destination's old backing must be unexposed across the whole
procedure, including loop iterations. A child pointer slot has a different
duty: it may rebind without writing its old pointee, but still needs an owned
local BASE, safe frame table,
no current alias and complete borrow closure. A supported canonical binding
recipe establishes descendant provenance from a live captured view on normal
success; it needs no additional exact-path identity demand. This leaves the
shared kernel's identity rules and range, lifetime and control checks intact.

A read-only getter can redirect attribute-owner operands to the stable source
and remove the unobserved ancestor COPY. When the original source coordinate
can be rebound, a bounded LINK at capture can preserve that coordinate's old
binding, with UNLINK only after every captured child alias is closed. Every
actual control exit must discharge the introduced borrow; a local handler that
skips normal restoration is not safe. A requested owned child still requires
its selected-child value copy. Actual source-value mutation before use retains
the snapshot; pointer capture does not turn a value snapshot into an alias.
Source stability includes ordinary resuming signal handlers: an inherited
SIGCALL can mutate the original while resuming after a post-capture check.
That window retains its snapshot even when borrowed-pointer cleanup is
complete. Checks stay at their authored positions; moving a check before
capture to obtain elision would change this behavior.

Copy/update/same-parent writeback additionally requires dominating owned
construction, preserved child bindings/topology and no observation of the old
parent through commit. Distinct captured paths alone prove no physical heap
disjointness. Linked twin slots, escaping/unknown aliases, genuine independent
copies and unresolved control retain their copy duties. Existing range and
initialization checks, readable flags, native-handle value semantics, reference
lifetimes and source/control provenance stay at their required positions.
Full COPY preserves the complete source status word across native payload
installation; standalone setters and BCOPY keep their existing flag semantics.
The VM-private UTF8 lookup cache is not an observable cursor state.

Maintained handwritten, runtime, lifecycle and installed-consumer controls
cover this aggregate contract for the selected local scope. They establish no
general throughput, resource-readiness or production-replacement verdict.
Changes to this implementation require rebuilding changed
private persistent/proof/binding layouts, import metadata and dependent
native-inlined callers together, with the matching corrected VM/core.

Reverse-use observations are prepared once per actually requested payload
domain, independently of the domains needed by transfer/absence/lifetime facts.
The cheap reachable direct-reference escape census remains at the existing
use-family frontier before those consumers' isolation checks; it does not
change earlier permutation/guard eligibility. Each requested domain retains
all visible pointer coordinates, ordinary metadata, call-window and boundary
observations in their original order. Census and domain readiness belong to
the exact immutable session and are published only after complete success.
Existing call-window expansion, count/alias guards and reverse-use scans remain;
this demand separation introduces no coarser alias rule or cached unknown fact.

Typed-copy eligibility first checks for an already required, nonrewritable
implicit observation before requesting a whole-domain reverse-use census. One lazy structural
view of the exact physical epoch records local suffixes with unchanged
components and bindings. CALL's own pre-read failure point may start a new
block. The view crosses that one seam only from its unique ordinary fallthrough
setup predecessor, with no intervening label, join, callback or other boundary;
CALL's normal and exceptional successors remain unchanged.
It consumes canonical write/clear masks and binding
recipes, including source-side alias/reference acquisition; unknown effects,
control boundaries and earlier staged edits use the original proof route.
The existing complete escape census and unique owned-BASE isolation check still
precede this shortcut. The shared counted-call visibility predicate includes
the same known, unknown and alias-widened windows as the exact use census.
With unchanged canonical count/destination prefixes, a captured component
that reaches such a possible hidden CALL observation cannot be renamed by
the explicit-operand M05 transaction. This reuses an existing refusal; it
does not narrow the call window or establish call purity. The copy stays
without preparing unrelated component uses. A killed or rebound component, or
another value in the same coordinate, grants no such refusal.

The view uses one edge census and one backward pass with sparse admitted
coordinates, with charged row locators, component/binding scratch and three
block vectors; it does not scan a procedure anew
for each candidate. Readiness is published only after complete construction.
After the first positive M05 edit in that transaction, later candidates use the
original proof because their touched-row frontier has changed. This is a shared
demand rule: discover a concrete edit-blocking use before requesting broader
facts, and retain the exact solver when the cheap view is uncertain.
The maintained [CALL-window input](../../tests/rxas_optimizer/typed_copy_call_window.rxas)
and [independent target](../../tests/rxas_optimizer/typed_copy_call_window.expected.rxas)
cover the retained actual, earlier/later different values, and alias, rebind
and control fallbacks with explicit runtime results. The storage group also
requires the passive `retained.M05.fixed-actual` counter to be positive: output
parity alone cannot show that the early eligibility shortcut was exercised.

Compare/branch fusion can discharge its single-use duty before requesting
global ValueId uses. After the existing private owned-BASE isolation check,
one lazy epoch footprint counts every explicit coordinate mention, including
writes and source-side binding/reference operands. Exactly the comparison's
destination and its adjacent branch input may mention the Boolean. The
footprint also counts known implicit local accesses and excludes coordinates
above any captured counted-CALL base. Unknown index, callback, frame or
implicit scope, typed child reads and exposed boundaries retain the original
exact use proof. Scoped opaque writes and diagnostic mappings alone do not
create whole-frame observations. Later overwrite, alias, PHI and live-value
cases therefore keep their existing positive and negative proof routes.

The charged footprint costs one row/edge pass and a sparse coordinate vector;
it is built only for an isolated structural candidate and published only when
complete. Earlier staged edits make the certificate unavailable. Each public
consumer invocation resets its readiness. K04 itself moves the comparison's
input mentions onto the adjacent branch and drops only its private Boolean's
two mentions, so the original footprint remains an upper bound for subsequent
K04 candidates in that transaction. No liveness, alias or value solver is added.
The [scoped-use input](../../tests/rxas_optimizer/compare_scoped_use.rxas) and
[handwritten target](../../tests/rxas_optimizer/compare_scoped_use.expected.rxas)
cover fast fusion, a hidden actual, an alias observation and all-path overwrite
through the exact fallback. The maintained comparison group additionally
requires the passive `proved.K04.structural-use` activation counter.

Before optional deletion, one bounded original-address view of those resolved
cells and cached metadata is admitted by private `llbincodec.validate`. This
shares the common codec's resolved materialization and existing inline-metadata
validator. It produces no RXBIN image or semantic graph, and prevents unreachable
bad frame metadata from disappearing before admission. Its temporary seed IDs,
buffers and native pool/cell reservations debit the same optimizer owner;
level 0 never invokes it. Existing final encoding semantics and the public
RXBIN/ISA are unchanged.

Final code addresses, jump tables, procedure frames and metadata come from the
same binder after optimization. Register bank/index coordinates survive until
that final packing, including admitted new-private-local growth across physical
entry aliases. Unequal entry extents grow by a common delta, preserving their
differences and original G/A interpretations; only actual ambiguous coordinates
or private-suffix obligations prevent that growth. LP1 stays opaque;
source/control provenance and private/cold observations retain
their published optimized duties; diagnostic values do not pin frame growth.
Pool borrows end before final pool growth.
Level 1 may retain unused canonical literal-pool entries after removing their
instruction or TRACE users; it does not compact that pool.
Level 2 can widen a counted loop that copies successive bytes into a sized
binary. It checks the address calculations and the source and destination
extents before using the existing little-endian signed 64-bit read and write.
It keeps the original scalar body for unqualified spans and the final bytes.
The loop's tested condition holds the wide value until the optimiser restores
the condition for the scalar body. Frame size and argument positions are
preserved. Both binary operands keep their other components. A possible
entry from another procedure's frame prevents widening.

Each level-1 or level-2 request has one separate `optwork/optbytes` allowance
across all procedures and epochs. Level 2 shares it across the legacy rules,
aggregate-copy analysis and byte-loop widening. Failure publishes no partial
image, retries no cap and does not fall back to OFF. Level 0 constructs no
optimizer owner and retains its existing assembly accounting. The costly
`llrxasopt` current/SSA strategies
remain independent explicit choices, not numeric quality levels.
The service accepts only levels 0, 1 and 2; the command uses
`--opt-level 0|1|2`, with `-n` selecting 0. Repeated/conflicting selectors refuse.
Default level 0, the 1M/64MiB assembly allowance and the separate 1M/64MiB
optimizer allowance are unchanged, as are grammar/parser policy defaults.
Usage reported after an interrupted child proof can be only the last settled
parent ledger: child queries transfer their cumulative delta after returning.
Do not interpret a cancellation's parent work total as live proof progress or
derive CPU cost per work unit from it. Normal completed queries and resource
refusals settle their child spending under the same enclosing allowance.
The ordinary 1M optimizer-work cap is a regression/resource screen, not a
promise to admit every larger input. Larger requests may select explicit
allowances; changes in analysis work can change which inputs fit a given cap.
Only the maintained multi-procedure comparison QA aggregate selects 2M work;
manual performance requests change no QA or service default. There is no
automatic scaling, retry or completion guarantee. Assembly cost and program
runtime are distinct; no general speed or native-gap closure is claimed.

The private self-assembly experiment uses
`service.assemblebounded(source,name,artifact,work,bytes,queuework,queuebytes,optwork,optbytes,?limits,?observer)`
to select bounded level 2. The reader, binder and encoder share
`work/bytes`. The resolved queue uses `queuework/queuebytes` for original
admission, sealing, each procedure's initial validation and final layout. Both
mandatory owners contribute to `assemblywork/assemblybytes`. The remaining
joint optional grant `optwork/optbytes` funds the optimizer, including
settled child debits, and contributes to `optimizationwork/optimizationbytes`.
The bounded service accepts zero optional work or bytes and uses strict caps.

On successful encoding, `effort()` reports `complete`, `partial-work` or
`partial-bytes`. `optimizationchanges()` counts applied queue edits and
label redirects. A partial receipt requires a prospective, checked optional
refusal at the owning gate. It carries the last complete queue through
required validation and encoding. Hard limits, invalid input, ledger or
ownership errors and unclassified child refusals still fail the request.
Persistent SSA supplies the work or byte refusal from its own reservation
gate. The physical caller settles actual usage before dropping the unfinished
proof and any pending queue edits.

Counted calls may use a captured nonnegative integer to bound their argument
window when its storage is an exact local BASE and alias/reference facts prove
no possible escape before capture. Agreeing COPY/PHI facts can supply that
absence; the proof does not require a raw entry-node identity. Unknown,
negative or aliased counts retain the conservative referenced-local window.
The maintained exact-count comparison cases therefore permit stronger branch
fusion than native's coarse entry-effect gate without changing call semantics.

`llrxasinput..reader.records(source,module,artifact,?limits,entries=1000000,
bytes=67108864,work=1000000)` reuses the prepared grammar and returns an immutable
`llrxasrecords.module`. Its source declaration ordinals and spans describe
authored physical records, never inferred control-flow facts. Status `0` is
complete, `1` is invalid and `2` is a resource refusal. Failed modules expose no
partial records. `module.identity()` is a fresh content identity, preserved by ordinary value
copies; scoped private borrowers also validate their exact receiving owner.

Maintained RXAS generation explicitly selects the private compact RECORD
sibling. The physical reader and advisory `reader.parseforoptimisation`
lazily prepare canonical and compact `llrecords.plan` values under one
cumulative preparation allowance;
success or failure is cached, and AST-only callers do not prepare them. The
same LR engine reduces directly to immutable numeric semantic records, without
a derivation tree or AST. Rejected syntax/record semantics obtain the canonical
diagnostic from the same tokens and remaining `parse.work`/`tree.entries`;
resource/owner/configuration failure never retries or publishes fallback success.
Parser bytes are reported usage, not a new parser byte cap.

`llrxasprojection.layout` resolves kinds/field selectors once. The physical
normalizer reads the owned semantic result's numeric rows, ordered occurrences
and exact text spans, then builds the existing owned `module`, `record` and
`operand` values. `llrecords.result.text` copies only the selected valid byte
span into its owned string; it does not snapshot the complete immutable source
for every field. Empty spans stay empty, and unchecked public-factory spans
retain the existing `binsubstr` bounds/error behavior through a compatibility
fallback. This does not change public value-argument semantics.
The advisory typed reader traverses the same semantic rows through named
selectors in that layout. Its typed binder owns register, operand, metadata
and procedure checks on both representations. The general `reader.parse`
and explicit strict optimisation reads traverse the canonical AST and
retain its entry and parser-work limits.
Both routes use the same lexer, directive preflight and target publication.
The typed and physical readers append their synthetic newline to the owned
snapshot of the lexer tokens over the original source bytes. Physical
admission charges the original token count before the append. On success the
compact parse transfers its owned result from parser to request to binder.
Ordinary result getters remain independent snapshots.
The physical module and binder constructors consume their already-private
record-array/module VALUE inputs into owned fields with MOVE at last use.
Caller snapshots and factory return ownership remain; failed modules still
publish no records. This is ownership transfer within the constructor, not a
borrowed public argument or a change to binary/string facet copies.
The selected local repair is qualified against source/emitted targets and
affected controls, with unchanged binary and public ledgers on the matched
actual-tool input. This establishes no general throughput or resource-readiness
claim and does not change the
[VALUE/LIVE contract](../../compiler/docs/inlining_design.md#receiver-and-value-argument-contract).
R/I/S/P/L are decoded for physical use; F/D/C/B keep their raw
spelling until the binder selects interpretation/promotion. The same boxed
route serves public `reader.records` and the assembler's existing binder passes.
There is no intervening typed-cell store or separate flat-to-boxed publication.
Source declaration order, same-line label/case spans, literal bits and TRACE
raw-code rules retain their existing semantics. Stale, invalid or nonapplicable
plans refuse without an AST fallback. Parser policy bounds remain separate from
unchanged preparation and physical-construction caps.

For example, the current shared grammar contains this semantic declaration:

```text
label.record: rule = label as name then tree Label(name = text(name))
```

For `finish:`, the label token supplies the `name` capture and its original byte
span. The prepared recipe tells the generic LR reduction engine to produce a
`Label` semantic row whose text is still `finish:`. The physical normalizer
subsequently removes the colon and produces the symbolic label operand; the
binder resolves its instruction address later. The recipe describes records,
fields and spans, not RXAS instruction execution or operand binding. No input
program, control-flow analysis or optimizer is run while applying it. Native
Lemon performs corresponding construction through generated compiled C actions.

The retained compact parser and restored boxed materialiser preserve the
independent generic, public API and fixed OFF assembler targets. Their functional
qualification is separate from cost evidence. The native assembler gap remains
open; owned publication and value access are real work, with no zero-copy or
process-memory guarantee.

Construction uses the explicit work/logical-byte caps with no larger retry.
The prepared grammar and lexer/parser policies retain their separate named
bounds. The private `rxllbincodec` provider borrows already resolved cells and
RXC7/RXD7 records synchronously, materializes them through common `rxbin`, then
returns fresh binary output. Native pool/cell/output reservation is reported;
common semantic-graph construction retains its own checked format limits.
An adjacent private scalar primitive preserves binary64 field conversion,
including signed zero and subnormals. Level L still selects literal kinds,
checks explicit NaN payloads and decides promotions; the primitive parses no
RXAS records or symbols. Runtime numeric-key conversion retains its separate
range policy.
These are logical construction bounds, not a process RSS or native CPU cap.
No format, graph algorithm, native parser or optimizer is duplicated in Level L.

`CREXX_BUILD_TARGET_IO=ON` selects the new image, native provider package and
`llrxas` command. The command's packed executable statically owns the required
codec/filesystem providers and does not need native `rxas` when invoked. The
library service's installed closure includes `rxllbincodec`; existing typed I/O,
text optimization and minimal RXAS packages gain no codec dependency. Wider
platform and delivery acceptance remains separate in the
[complete-profile criteria](../../research/level-l/toolchain/doc/inlining.md#complete-profile-tgt-acceptance--retained-ids).

Selected local functional qualification uses macOS ARM64 normal Debug and one
application VM, `rxbvm`. It covers independent local/cross/numeric hand targets,
actual G source consumers, the generated public mnemonic/signature inventory,
representative grammar/metadata/physical-layout fixtures, canonical disassembly,
native linker/VM interoperability, refusal/reuse controls and fresh/repeated
installed command/library consumers. Partial metadata catalogues retain their
own standalone-VM oracle rather than being treated as complete linked interface
programs. This is finite research qualification, not exhaustive opcode
combinations, broader compiler/platform assurance, optimization or release
readiness. The focused maintained Apple AddressSanitizer control covers the
native resolved-record codec and its failure/cleanup boundary, with no finding
reported. It does not qualify a full sanitizer matrix or Linux LSan; Apple leak
detection is unsupported. The plan records this selected assurance and local
milestone closure.

## Compose target optimization

The optional target-I/O image includes `llrxasopt`, a composition service for
ordinary admitted RXAS text. It reuses the prepared reader, checked target
module, `lltargetcleanup` including final assignment, and renderer. It supplies
no separate parser, scalar solver, inliner, allocator or binary codec.

```rexx
import llrxasopt

optimizer = .llrxasopt..service()
transformed = optimizer.optimise(source as .binary,'client.rxas','client:target')
if transformed.status() = 'changed' | transformed.status() = 'keep' then do
  output = transformed.output()
  /* Stream or publish this complete ordinary RXAS output. */
end
else say transformed.diagnostic()
```

`service.optimise(source,module,artifact,?affected,engine='current',work=1000000,
bytes=67108864,entries=1000000,?limits,preparationwork=5000000,capabilities='all')` requires explicit logical module and
artifact identities. `affected` is a `.string[]` of local procedure names; its
absence selects all declared local bodies once. Imports are not local bodies.
An explicit empty selection, unknown local name, duplicate selection or unknown
engine is an error. Ordinary names use the existing ASCII-folding symbol owner.
`capabilities` forwards the [shared cleanup selector](#operational-cleanup);
it changes no numeric assembler level or allowance.
`current` remains the default; explicit `ssa` uses the established alternative
without retrying another engine after refusal. `none` performs input validation,
profile/selection admission and rendering without constructing cleanup,
assignment or point-flow owners. It returns `keep` with `cleanup.disabled` and
preserves the validated executable records, frames and metadata.

The result exposes `status`, `message`, `diagnostic`, `requestedengine`,
`usedwork`, `usedbytes`, successful `result` and `output` methods. `changed` and
`keep` supply a validated complete module/output. Keep retains its exact reason
and does not establish useful optimization. `unknown`, `invalid` and `limit`
supply no publishable output. Returned output and successful modules own their
lifetime; a later independent request cannot mutate an earlier result.

Input preparation uses `preparationwork`, defaulting to a bounded 5M-work
profile. Cheap service admission and selection scans debit that same preparation
allowance. One cleanup/assignment request across all selected procedures and its
rebuilds retains `work`, defaulting to 1M; rendering has its own `work` allowance.
Each owner has the supplied logical-byte cap, defaulting to 64MiB. No owner retries
or resets its allowance per procedure. Usage getters sum charged work and logical
bytes across the three owners, so their totals may exceed an individual cap.
Failure reservations are included as documented by the existing I/O owners.
The separate lexer/parser policies retain their existing defaults. These bounds
do not measure process RSS, total CPU or grammar preparation.
The command exposes `--prepare-work N`, `--work N` and `--bytes N` as positive
decimal warning thresholds. Its advisory request scope continues complete work
after a crossing and prints a resource warning; it does not retry with a larger
allowance. Direct service calls outside that scope retain strict bounded
behavior. The 1M cleanup default remains a diagnostic/regression threshold,
not a language limit. See [tool resource policy](#tool-resource-policy).

The research method
`service.optimisebounded(reference source,module,artifact,expose destination,
richwork,richbytes,work,bytes,entries=1000000,?limits,preparationwork=5000000)`
selects CURRENT with all six cleanup groups. The binary destination receives
complete RXAS text after mandatory admission and rendering. The scalar receipt
reports `status()`, `message()`, `stopreason()`, `committedchanges()`,
`optionalwork()`, `optionalbytes()`, `mandatorywork()` and `mandatorybytes()`.
The mandatory rendering grant also covers replacement delivery and text
materialization. The formatter shares the existing RXAS record writer. The
original or retained replacement supplies every rendered row. Failure leaves
the caller's previous binary untouched.

The private `self-assemble` QA client's `bounded2 TOTALWORK TOTALBYTES RICHWORK
RICHBYTES PREPWORK` form passes the configured rich share to this method. The
physical level-2 request receives the total less the reported optional rich
usage, including work spent on a refused edit. It reserves mandatory binder and
queue capacity separately. The worker reports both stages and the cumulative
optional receipt after atomic publication. A successful partial job identifies
each completed stage and each work or byte stop.

The basic route is qualified independently from higher optimization. Its
finite source/hand panel uses `none` plus native `rxas -n`, then ordinary native
RXAS optimization of the same rendered source as an external legacy control.
This does not implement those legacy algorithms in Level L. The explicit
`assess_llrxasopt_g_current` target qualifies the higher route's strict value and
useful-code assertions with a declared 200M-work/256MiB job profile and a bounded
1200-second process guard; it is separate from ordinary default regression
checks. Selected local qualification uses macOS ARM64 normal Debug and one
application VM, including opt-in installation and affected owner/error controls.
It is not full compiler, engine-matrix, platform, sanitizer or Release qualification.

The compiler/hand comparison demonstrates instruction and frame reductions,
while the inlined SUMTO loop still has staging copies and extra branch structure.
Component-aware forwarding/coalescing/assignment and compare/branch fusion remain
shared-owner work. Large ordinary compiler cleanup cost remains an open
algorithmic performance defect, not an explanation based on Debug overhead.
Neither functional qualification nor static code reduction establishes generated
program speed or practical analysis cost.

The current typed profile cannot represent physical same-start PROC aliases,
empty physical procedures or lexical fallthrough across procedure/end-of-image
boundaries. The service rejects those exact shapes before requesting cleanup;
it never inserts an executable RET to make a different model. Ordinary pointer,
argument and global aliases remain governed by the shared target owners.
Existing unsupported directives likewise retain the reader's profile errors.

Descriptive class/interface, attribute, implements and member `.meta` records
use their existing native envelopes. `llrxas..metadataform(signature,marker,
context)` is the shared shape/context authority for physical input, rich input
and typed metadata validation: context0 is a module header, context1 an import,
context2 a local body. Physical marker tokens normalize to the existing symbol
role `L`; no target operand tag or RXBIN encoding changes. Only validated
metadata roles accept leading-dot markers. They remain unquoted on output and
are not executable labels or remapped control targets. Record-leading unknown
directives, malformed marker/type/arity and unsupported source contexts still
fail atomically. Callable, opaque string/binary and local register metadata keep
their existing forms.

Target binary-literal admission preserves the exact authored spelling in its
owned operand. Eager UTF8 conversion precedes the existing prefix and character
parity checks. Hexadecimal membership uses one borrowed sequential `VERIFY`
scan with both ASCII letter cases; it does not capture the whole text or restart
character seeking for each digit. Empty `0x`/`0X` spellings and malformed-input
behavior retain their existing contracts. Mandatory target publication uses
the same validator.

`llrxas..metadatatransport(option,kind,expose payload)` is the shared payload
guard for the existing three-field `SSS`/`SSB` transport family in physical and
rich admission, typed validation and physical encoding. `.inline` carries an
opaque string. `.autoload`, `.provider`, `.provider.required` and
`.provider.optional` carry nonempty portable IDs: ASCII letter/digit first,
then ASCII letters/digits, `.`, `_` or `-`. `.task1`, `.task2` and `.task3` carry
an 80-byte binary placeholder; this source-level guard borrows its already
validated `0x` literal spelling. Callers fund the payload copy and bounded scan.
Unknown dot options, wrong payload kinds and malformed extents remain invalid.
The separate five-field `.initializer` profile still requires a no-argument
`.void` callable. These records convey no class-resolution, entry, purity or
effect proof. Loading, provider selection, task binding, inline interpretation
and native contract/type/link checks retain their existing owners.

LP1 descriptors and normal callable signatures remain separate metadata.
Supported edits retain procedure/provider names and prepared-body bindings,
source/TRACE identities, diagnostic frames/maps and executable cold actions.
Existing typed assignment remaps their register associations; it does not infer
a language's activation or numeric policy. This text service emits RXAS;
the separate Level L OFF assembler encodes that output. Post-link binary
cleanup is separate.

## Tool resource policy

The ordinary `llrxas`, `llrxasopt`, `llrxaspost` commands and selfbuild worker
run their synchronous pipeline in an advisory `lllimits` scope. Estimated
work/logical-byte thresholds and connected construction-count quotas produce
warnings and allow complete analysis,
validation and publication to continue. No quota refill, retry, unfinished
proof or partially transformed result follows from a warning. Invalid input,
unsupported profiles, ownership errors, arithmetic/representation limits and
actual operation failures still prevent successful publication.

Warnings use stderr, keeping source/binary output and stdout receipts separate:

```text
LL_RESOURCE_WARNING|phase_metric=target.finish.bytes|threshold=1048576|used=1048576|count=1|width=16|observed=1048592|basis=owner_allowance|action=continue
```

This is an illustrative record. `observed` is the checked prospective logical
charge, `used + count * width`, not measured RSS. `threshold` is that owner's
original or inherited remaining allowance; a negative value means its parent
has already crossed the threshold. One request prints at most one warning for
each `phase_metric`. Owner counters retain their existing meaning: work is
cumulative, while byte owners may track retained storage and released scratch.
Child handoffs preserve accounting without resetting or refilling allowances.
Unknown stderr remains a diagnostic to investigate, not an accepted warning.

`lllimits..beginpolicy(1)` returns a scope token; `endpolicy(token)` restores
the previous policy in LIFO order. Nested scopes share the root request's
warning inventory. `beginpolicy(0)` selects strict behavior, and direct library
calls are strict outside an advisory scope. The tool validates user options
before entering and restores its scope on ordinary returns, including existing
handled-error outcomes, after validation, rendering and publication have settled.
These command mains are terminal program entrypoints: an uncaught fatal signal
ends the VM request, whose teardown destroys its module-local policy state.
They add no catch-all handler that could turn ignored notifications such as
child-process completion into an abort. No owner layout or existing callable
arity changes. The separately bounded lexical performance-warning tool retains its
own scan/output limits and explicit truncation contract.

The private codec bridge selects named advisory encoding/validation entries
within this scope. They use the same native materializer and encoder as strict
calls, retain actual allocation and format checks, and return native reservation
bytes to the same Level B accounting owner. Its existing uncapped native path
uses the addressable `size_t` range; the caller's logical threshold remains
unchanged and is never replaced by that native bound.

The persistent SSA kernel and target scalar-projection adapter's defensive
1024-depth thresholds also warn in advisory scope; strict calls retain their
refusals. Dynamic scratch charging, cycle handling and complete truth/projection
resolution remain unchanged.
True representation and format limits remain failures; the word `LIMIT` in a
diagnostic does not itself identify an advisory policy threshold.

## Shared typed target analysis

`rxfnsl-target` is a separate optional research image, built explicitly with
`cmake --build cmake-build-debug --target rxfnsl_target`. It contains `lltarget`,
`lltargettransfer`, `lltargetcfg`, `lltargetremap`, `lltargetflow`,
`llrxasssa`, `lltargetbodyview`, `lltargetsummary`, `lltargetnormalize` and `lltargetcleanup`. Its import/runtime
closure includes the core, analysis and RXAS images plus `library.rxbin`.
Enable `CREXX_BUILD_TARGET_IO=ON` for complete opt-in build/install registration
of both target images. `rxfnsl_target_io` builds the prepared RXAS grammar and
`llrxasinput`/`llrxasoutput` adapters with the target prerequisite; `stage-product`
prepares their complete normal installation closure. Normal `cmake --install`
then installs both images and the existing core, analysis, RXAS and
`llrxastext.rxbin` helper dependencies. With the option off, explicit build-tree
target use remains available, while ordinary installation and the four-image
`stage-l-libraries` closure remain unchanged. Parsing requests use the prepared
grammar and never invoke a native assembler or source compiler.

The shared `llcore.stream` owns its source and retains independent VALUE
snapshots. Its private token store uses 24-byte rows of i64 kind/start/finish,
with checked extent arithmetic and the existing native geometric binary reserve.
Only complete rows advance the visible size; source spans, virtual-token/EOF
rules, admission diagnostics and sticky errors are unchanged. This is an
in-memory representation, not a new wire format, borrowed API or allowance.
Rebuild native-inlined stream factories/getters and their layout consumers
with the owner; old boxed-layout callers cannot be mixed with packed streams.

The ordinary LR path still constructs the complete generic `llcore.tree`:
shifted leaves, production-child joins and labelled reductions. Its private
owner uses 56-byte rows of five signed i64 fields plus a label offset/length,
with one owned append-only UTF8 label buffer. Duplicate labels remain; no
interning, alternate parser, skipped helper nodes or public API is introduced.
Rows and label extents are checked before growth, and only complete additions
advance size/revision. Labels, source and tree returns retain independent VALUE
semantics. Arbitrary kinds and malformed/speculative rows remain available to
the existing whole-arena validator with the same diagnostics and certification
rules. Relocation and raw getter errors/defaults retain their observations;
absent-getter backing allocation is not part of the logical state. Label reads
gain a span-to-string conversion, so compact storage alone is not a CPU claim.
The raw-tree native-inline/layout consumers must be rebuilt with this owner.
The six getter templates remain available to the native build seed. Whole
child-binary length/growth operations in the mutator exceed that seed's inline
export shape, so `tree.add` remains an ordinary call in the inspected parser
consumers, matching their existing call pattern. This storage change does not
extend the native exporter or introduce an alternative public layout.

`parsed.usedwork()` and `usedbytes()` report completed target binding usage:
the preliminary record scan plus the draft's charged construction/validation
work, and the draft's logical retained/validation bytes. Lexer/parser policy
allowances remain separate. `emission.usedwork()` reports charged rendering work;
`usedbytes()` reports its exact LF-inclusive output reservation. These getters
are stable and trigger no preparation. An unsuccessful stage may conservatively
reserve its supplied target caps, following the draft's failure convention;
those reservations are not performed-work or CPU measurements. No fallback
follows failed parsing or rendering. Direct calls to the existing `parsed` and
`emission` factories retain zero usage defaults unless trailing usage arguments
are supplied. A consumer enforcing an aggregate allowance can debit these
charges before its next stage. `llrxasopt` instead retains the three existing
owner caps and reports their aggregate usage; it does not impose a new shared
quota or retry a refused owner.

Ordinary label identity uses `llrxas..symbolkey`: ASCII A–Z fold to a–z and
other bytes remain exact. Legacy allocation, typed construction/CFG validation,
label relocation and diagnostic indexes use the same keys. Folded duplicate
labels are invalid module-wide. Original legacy/direct typed record spelling
and literal bytes remain intact; the text reader retains its established
ordinary-symbol normalization. This rule does not change quoted-name,
procedure-provider or literal identity.

Mandatory target publication binds every catalogue branch label through the
same CFG label inventory, including handler registrations without normal branch
edges. It indexes checked label block names by procedure and resolves source
definitions in authored order. Each definition records its entry block and
procedure. Branch and body label queries use the exact folded key and check
the procedure. Case records and entry-block validation use the checked record
and block IDs. Represented normal control checks its ordered successors
against those entries. Missing or foreign-procedure labels refuse publication.
The index uses the existing target work and validation byte allowances. The
inline/cold metadata owner continues to validate diagnostic ranges and source
addresses independently.

Target publication checks each encoded operand vector before reading its
headers in order. It validates string bytes before checking record shape.
Instruction shape needs the owning procedure. The later operand pass checks
register bindings, spellings and the canonical opcode signature. It reads
payload bytes only for those checks that consume them. Public operand queries
return an owned slice and retain their existing malformed-vector failures.
The vector encoding and target validation grants are unchanged.
During inline metadata, cold metadata and control-flow validation, a walker
can reuse a record kind or instruction opcode from its first checked access
to the end of that row. Public record queries still check the live owner.
Cleanup access construction uses the same row-local allowance: its source
record and module owner remain immutable while only disjoint analysis/results
change. Retain the first actual opcode demand; a preflight row with no eligible
operand still makes no query. Discard the cached value at the next row.
This source-level reuse is not a general callee-purity or getter-CSE declaration.
The control-flow validator also records one byte per source record while it
checks source order. The jump-table passes use that byte to distinguish an
instruction, label, declaration, case or other record. They retain the original
record order and work charges. The buffer is local to validation. If it cannot
be allocated, the passes read the kinds from the records.

### Declared tables in the typed target

The target IR family is `rxas.target` version 3. Its control record permits
the variable successor count needed by declared tables: up to 65535 cases and
one lexical miss. This is a typed-schema change, not a new RXAS operand kind,
instruction, packed-table format or RXBIN version. Rebuild the changed target
images, import metadata and dependent callers together.

`bodydraft.declaretable(name,targets)` supplies a procedure-local table name and
an exposed, read-only `.string[]` of source-ordered case-label names before the
first symbolic dispatch. The cursor copies that descriptive inventory; later
caller-array mutation cannot change it. It contains 1–65535 targets. The actual
`.jtable` and `.jcase` records, labels and graph edges must independently agree
at `draft.finish()`; a predeclaration is no proof of control completeness.
`bodydraft.copytables(owner_ref,functionid)` reconstructs the same names from
the immutable source index for same-name rebuilders, under their existing
construction allowance. A renaming producer supplies its own predeclaration.

A typed `.jtable` record has two symbol operands: table name and algorithm.
A `.jcase` has the table symbol and an existing `I`, `S` or `B` literal key,
immediately following its label record. The reader inventories the complete
source first and enforces the same-line `label: .jcase` association. Table names
are procedure-local and separate from ordinary module-wide label names; the
same spelling may therefore name both. Existing ASCII symbol normalization
applies, while key bytes, source/TRACE data and the chosen algorithm survive
rendering. The renderer joins the label and case on one line.

`catalog.tableoperand(opcode)` identifies the native `JUMP_TABLE` relocation
role. Only that operand may bind an ordinary symbol as a table; an arbitrary
binary operand does not gain this meaning. Lower shared `llrxas` helpers own
the physical source rules: `tablemode(mnemonic)` returns the existing
`S/P/N/I/B/X` mode or empty, `tableuse(current,requested)` merges compatible
uses or returns `unknown`, and `tablealgorithm(name)` checks the existing
algorithm spellings. `tablekey(mode,kind,bytes)` canonicalizes the caller-owned
decoded binary buffer in place and returns empty or a diagnostic. Integer keys
are signed i64 bytes; padded text trims trailing spaces, and numeric text uses
the shared checked numeric conversion. Consumers prepay these scans/copies in
their enclosing owner. Duplicate canonical keys, incompatible modes, malformed
algorithms and foreign or unresolved cases are invalid. Packing, hashing and
final addresses remain owned by the physical assembler and common codec.

One immutable case index is tied to the validated module's IR identity. Its
module queries are:

| Query | Meaning |
|---|---|
| `bodytables(functionid)` | Number of procedure-local declarations. |
| `bodytable(functionid,ordinal)` | Declaration record ID, one-based ordinal. |
| `tablesite(operation)` | Dispatch's declaration record ID; zero for raw/non-table input. A declaration ID is also accepted. |
| `tablecases(operation)` | Source-ordered case count for a dispatch or declaration; zero does not certify raw control. |
| `tabletarget(operation,ordinal)` | Case LABEL record ID, not an address, block or miss edge. |
| `rawtables()` | Raw packed-address presence; invalid/stale state remains conservatively true. |

Indexed queries check the exact frozen identity and reject stale inputs. A bound
dispatch's normal IR successors are all declared cases in source order, followed
by its real lexical miss. Aliased labels may share a machine address. The
operational CFG preserves case edges with role `table`, the miss as normal
control, and retained local handler entries independently of implicit delivery.
Opcode-only `lltarget.normalsuccessors(opcode)` still reports `-2` for indirect
control: only a validated source-local declaration supplies the additional
precision. No value solver, guessed packed target or omitted miss is involved.

`lltargetremap.mapping.table(old,replacement,functionid)` binds a table in its
exact source procedure before rewriting, independently of `label(old,new)`.
Declaration, case and catalogue table-operand fields use that table map; keys
and algorithms are not ordinary label references. General selected-module
insertion/cloning of this family remains an explicit unqualified keep. A raw
packed table has module-absolute addresses: cleanup keeps the entire module's
executable layout, even when another procedure was selected, and relocation
refuses rather than decoding or guessing those addresses. Same-name symbolic
reconstruction instead lets ordinary Level L OFF assembly rebuild the packed
addresses after checked edits.

The independent table/hand and API controls are qualified for the selected
normal Debug/rxbvm scope. These controls do not establish complete compiler,
platform or delivery qualification.

This shared layer is independent of an inliner. It owns module records and
providers, typed relocation, normal/cold graph and exit analysis, storage and subvalue
facts, bounded procedure summaries and ordinary dirty-read normalization.
The operational CFG constructs its generic projection with
`llir.builder.deferrednames`: generated point blocks avoid repeated eager name
scans while the unchanged complete freeze still verifies every name and record.
Projection ownership, entry/byte admission and CFG work/byte charges are unchanged.
The [target-analysis consumer map](../../docs/ai-context/RXAS_ASSEMBLER.md#level-l-target-analysis-consumer-map)
names APIs, maintained controls and uncertainty boundaries. The
[retained-contract boundary](../../research/level-l/toolchain/PLAN.md#retained-contracts)
separates the qualified local baseline from wider acceptance. Completed shared API contracts and their independent
owner controls do not qualify inliner2 or the future Level L assembler/linker.
Maintained loop/alias/clobber controls establish their finite correctness
contracts. Control reconsideration reaches the easy branch hand target and is
idempotent. A canonical continuation integration preserves its original integer
fact: a physical return cannot inject a callback SKIP into the later local
label. Independent point/hand/runtime and affected owner controls cover that
integration without a general scaling or production-readiness claim.
The plan's source/API inventory separates retained capabilities from excluded
experiments and final baseline qualification.

### Diagnostic TRACE and optimization

Diagnostic `.traceevent` value metadata does not create an ordinary value use,
solver demand, liveness root, lifetime/ownership obligation, interference or
optimization veto. The shared canonical profile declares these records without
value references or actions. Source steps, clause/control-entry and inline
provenance remain separate descriptive duties. Executable TRACE configuration
and TRACE VALUE evaluation, explicit program I/O and real user-handler effects
retain their ordinary semantics.

Runtime diagnostic metadata associates an emitted instruction address with
source information (including lookup from a preceding source anchor), or a
register with a variable name. Optimisation may remove or combine instructions
and values, so these associations may be partial. Reuse the transformation's
existing origin/relocation information for a reasonable source mapping; where
an association is lost, omit it or report unknown. A known coordinate must be
valid, and a reused register must not be advertised as an eliminated variable's
value. Exact correspondence with the unoptimised instruction or value sequence
is not required. Diagnostic correspondence alone must never retain executable
work, introduce liveness or lifetime demands, or require additional semantic
solving. This allowance concerns diagnostic mappings, not executable TRACE or
SIGNAL effects, semantic source-text operations, or executable range/control
metadata.

For rich text input, the `current` and `ssa` engines admit ordinary
register-sourced diagnostic events directly at the reader. After grammar,
placement, field and register-bound checks, these events create neither a
target record nor a diagnostic-only register slot. This also applies when
the selected cleanup returns `keep`. The retained source still owns its
original byte positions. No-value events and spellings requiring the general
decoder use the ordinary typed admission path, including its errors.

For already-decoded targets, a changed shared-cleanup publication omits
register-backed diagnostic value events throughout the module. A no-change
result may preserve the original metadata. Physical levels 1 and 2 omit those
events after physical input admission and before optional discovery. The
ordinary typed reader, physical level 0 and the text service's `none` engine
retain diagnostic metadata. Retained events keep their order and valid
coordinates. Source positions, executable TRACE controls and user handlers
remain observable. The VM owns cold delivery and diagnostic presentation.

### Transformed-image reflection

Optimisation may change instruction addresses, opcode sequences, instruction
counts and descriptive caller/stack information. Image introspection describes
the transformed running canonical image, not the representation before
optimisation. `METALOADCALLERADDR` returns that image's actual caller module and
continuation, or the existing root sentinel. It reads no parent register and
does not pin the parent's local layout. `METALOADINST`, operand readers and
`METALOADDATA` likewise describe the resulting image. A possible image reader,
including an unresolved call or dynamically loaded provider, is not a
whole-module transformation veto or a demand to solve its signal routes.

This allowance does not remove operational effects. `METALINKPREG` creates a
real alias to physical parent storage; its selected values, mutations and
lifetime remain binding. Dynamic call selection, argument/result capture,
module initializers, handlers and ownership effects keep their scoped shared
proofs. A known wrapper can retain an unresolved inner call rather than require
devirtualisation before cloning. Unresolved executable control and raw packed
jump-table addresses still require relocation or a scoped refusal. Source,
procedure, class, signature and control metadata must remain consistent with
the emitted image; descriptive associations may be partial under the preceding
diagnostic-mapping contract.

`lltargetnormalize.codeview` therefore checks the validated owner's cached raw
control marker, without scanning for code/module/unknown observation masks.
Linked cleanup applies frame/effect/ownership checks to the selected edits;
it does not inventory every procedure merely to exclude image inspection.
Shared placement and canonical relocation omit only the CODE bit from their
operational-observation guard; every other bit and an unknown mask retain their
existing scoped meaning.
The canonical CODE observation describes reflection, not permission to freeze
the old executable. Actual FRAME, MODULE, DEBUG and UNKNOWN effects retain their
separate duties. The native source inliner, prepared inline transport and shared
IR/target services must apply this same distinction; a catalogue classification
alone does not supply missing inline payload or call-binding support.

### Ordinary control and the accepted SHRUG

The shared library defaults to authored normal control plus retained cold
handler entries. It does not enumerate implicit fault origins, ambient
checkpoints, origin-by-installer routes or saved-policy histories. The VM owns
delivery and unwinding. This scope excludes prediction of implicit faults,
asynchronous/checkpoint timing, resource pressure and finalizer scheduling, and
does not perform unused-handler elimination. Authored SIGNAL/control/payload,
handler bodies, normal values and aliases, real lifetimes, ABI and numeric
context duties remain observable.

`cfg.coldentries()`, `coldentry(ordinal)` and `coldinstaller(ordinal)` enumerate
the retained source entry and its authored installation. `coldroot(block)`
identifies the corresponding projected block. The generic index roots those
entries without an edge from every possible signal origin. Their incoming state
is unknown; normal scalar state is affected only by actual scoped handler
effects. An ingress cone crossing such an independent input reports
`target.cfg.ingress.cold.input.unproved`, rather than borrowing the original
hot-entry proof. Terminal and nonlocal departures remain boundary sinks.

`profile.handlereffects(functionid,work,bytes)` returns an exact-profile
`handlerfact`: checked status/reason/accounting, coordinate rows with component
and flag read/write masks, `lifetime(row)`, and per-bank `bindings`,
`unknownreads` and `unknownwrites`. It describes retained local handlers and
procedure handlers inherited through known static callers. Procedure-handler
locals are private; actual parent-frame reflection is a separate scoped
boundary. Returning-handler may writes apply at normal continuations and never
supply must kills. Read masks protect all relevant retained handlers. Write,
lifetime and binding masks describe handlers that can resume the interrupted
normal continuation; local branch-handler bodies execute through their cold
CFG instead. A call-and-branch helper likewise contributes its writes at that
cold continuation. The same procedure used in both roles has separate bounded
read-only and returning closure visits. Known procedure-handler LINK/SWAP views
belong to its private pointer table; actual writes through borrowed/global or
parent aliases remain pointee effects on the interrupted continuation. A
procedure handler's `gN` starts at the original module backing, so its continuation
writes target that BASE even if the suspended caller rebound its active `gN`
view. Combined read masks conservatively retain both active and original global
roots when distinct, covering local cold-handler views and procedure-handler
backing without claiming they are equal. One unknown root or borrowed selector does not grant a
module-wide scalar havoc or unrelated frame-layout veto. Construction remains
bounded by the enclosing work/logical-byte allowance and refuses atomically.

The exact saved-history APIs `policyfact`, `policyat`, `policyon`, `policiesat`,
`policieson` and `policycorrelationcomplete` are retired, including flow
forwarders. There is no replacement history solver. Unavailable, unrequested,
stale or refused precision is unknown, never zero alternatives or unreachable.
Completeness of represented control does not certify exhaustive runtime signal
occurrence or timing.

Whole-operation discardability is separate from a retained operation's definite
write. Shared `llrxas.localeffecteligible(opcode)` excludes independent normal
observables using the existing descriptor; it is not a deadness, alias,
ownership or callback certificate. An unobserved pure IDIV can disappear under
the SHRUG. A known typed footprint with only public numeric-context reads can
discharge coarse value-computation opacity; its context read, output writes and
callback/resource duties remain represented. External, locale, plugin, unknown
and context-writing effects keep their independent guards.
`llrxas.commitcomplete(opcode)` separately describes intrinsic commit
timing, and every edit retains its exact action/target coverage duties. A
retained pre-write IDIV failure still keeps the old destination: initializing
it to 41, ignoring division by zero and dividing 7 by an input must retain 41
for input zero and produce 7 for input one. Explicit SIGNAL, I/O, pending/policy
changes and real resource/context effects remain independently observable.
`llrxas.commitconditional(opcode)` separately identifies a published known
intrinsic pre/partial/unknown-phase failure with local SKIP continuation. It
joins the old and successful value where required; propagated CALL failure
keeps its existing call/normal-return owner. An UNKNOWN signal inventory alone
does not make a complete normal value access conditional or erase a literal.
It still supplies no must-write, ownership absence or instruction-removal proof.

The native [RXAS optimizer](../../docs/ai-context/RXAS_ASSEMBLER.md#level-l-target-analysis-consumer-map)
uses per-procedure demand routing and sparse identity/SSA proofs. This L pipeline
also performs branch-literal simplification, proved-safe dead scalar setup
removal and final local assignment, using projected abstract state over a
call/handler dependency closure. Neither pipeline is a semantic-free peephole,
and their current endpoints are not equivalent algorithms or identical cleanup
outputs. Whole-pipeline timing compares practical capabilities and cost; it
cannot isolate language/VM overhead from model, demand or algorithm differences.
Logical-work reductions and emitted instruction counts alone establish no
elapsed-time gain. The plan records the bounded Release-panel result separately
from general optimizer readiness.

The sparse component SSA implementation is a **functionally qualified explicit
alternative**, with replacement acceptance still open. Its native-derived
kernel, typed-IR/RXAS consumers and native
COPY-use/proof route pass the named functional checks: all seven unchanged
handwritten structural/atomic cases finish within the original allowance;
generic/IR and RXAS fact/COPY/preclear/capture/child-mutation/edge controls,
21 original/hand/generated executions and selected byte-exact comparisons pass.
The common native C/cREXX kernel trace agrees semantically and structurally.
Both large cases meet the charged-work reduction, but inclusive elapsed still
misses the material gate. Default `current` remains retained; broader QA and
replacement acceptance remain open.

The checked metadata-read repair is implemented: one shared
`llir.arena.attribute` decoder, fresh target-record scalar reads after existing
owner/serial/error/range/record-kind validation, and immutable instruction
function/opcode hoists at the RXAS lowering frontier. It removes
temporary IR views and repeated field discovery, without a whole-module bulk
reader, cache lease, weaker stale-owner checks or native VM/frontend changes.
The different existing error policies of target record and generic opview
validity remain. Its early seven-case hand/atomic and target SSA checks pass,
and elapsed improves, but SSA remains slower than `current` on the same repaired
core in the matched Release comparison. Selected IR/target owner controls,
both producers' seven/21 runtime panels, byte-exact comparisons and representative
emission checks pass. Getter emission contains no temporary IR views or whole-self
copies. Passive ON/OFF decisions, work/bytes and output agree; aggregate counters
are retained, while event details can truncate and are not a complete trace.
No further product repair or broader QA is selected. Profiling counts are not
per-helper CPU percentages.

The current reconstruction translates the actual native
`assembler/rxas_flow_ssa.c` persistent delta/storage/component cache algorithm
into shared `llirssa.persistent`; it is more than reuse of a callback property
or a sparse-SSA label. The existing generic def/use graph remains a separate
shared capability. An actual `llirssair.persistentanalysis` consumer lowers typed
IR LOAD/STORE and reachable edge joins into the same persistent kernel. Its
selected primitive controls and the fixed native C/cREXX query trace are
separate from RXAS integration qualification.

The RXAS adapter freezes semantic update histories, then resolves storage by
`(state,location)` and components by `(state,canonical storage,domain)`. Empty
transfers alias their parent; reads, observations and ordered captures do not
create state/key wrapper nodes. Join-owned storage phis select their matching
incoming storage/state pair. Native cache reentry placeholders, may-clobber
old-plus-UNKNOWN versions, generation-aware storage walks and COPY/PHI proof
walks belong to the shared kernel. Lazy cache/phi growth remains charged after
inventory freeze. A captured generic predicate may guard an incoming edge;
settled false skips the same ordinal in storage and component resolution.
Resolving/provisional/cyclic guard provenance is unknown, including nested
and public truth queries; cached joins may retain conservative extra inputs.
There is no abstract-cell fixed point or second private RXAS resolver.

The explicit `cleanup(...,engine='ssa')` alternative uses the native-derived
persistent provider in place of the projected point provider. Its selected
functional qualification supports opt-in use; the unmet elapsed gate prevents
default replacement, and `current` remains preferred. Structural profile/CFG/
contracts and generic liveness remain, with no old projected solve or child
point-state fallback. The default `current` route
and full/scoped entry/ABI services retain their existing contracts. Ordered
local deltas and captures bind exact persistent state/version IDs; final block
and typed failure-edge histories retain before/partial/after distinctions.
Canonical IDs and the native directed COPY/PHI-to-existing-anchor relation,
not equal abstract tokens or repeated static writer IDs, qualify identity.

The SSA adapter collects finite `requestvalue`, `requeststorage`,
`requestresource`, `requestcallback`, `requestflags` and `requestcopy` endpoints
before `prepare()` closes construction. Requests name an actual source operation,
register and component/observed flag mask; a root/name inventory does not request
all fields at every operand. One structural action/read census precedes the
persistent state freeze. Actual writes, source recipes, captures, typed-edge
histories and scoped alias/callback support then resolve through shared caches. Raw request work
and logical storage share the parent allowance during collection; reading usage
or tightening a cap must not implicitly prepare the graph. Missing post-seal
queries remain explicit `not.requested`, never a fallback solve. Building-time
`ownership(function,fact)` binds an already prepared exact-profile structural
certificate from the retained ownership owner. It licenses no scalar call purity:
closed identity/payload roots must also lie outside that call's actual, packed
window, result and alias support before their private state is preserved. Genuine
ancestor/layout/escape uncertainty remains scoped to its real exposure.

`requestcopy` keeps COPY-result provenance separate from symbolic source equality.
The settled `copyuses`/`copycomplete` surface accounts for actual explicit and
implicit observations, ordinary metadata, call windows and escaped/opaque support.
The typed-copy route requires a complete two-operand transport with a read-only
source, write-only destination and no additional component write or clear. The
consumer checks before/after destination base storage and raw source/result/use
versions through `identityat`, `copybindingstable` and `equivalentversions`,
stages every actual redirectable component read, then deletes the copy.
A stable cyclic storage phi satisfies the local-base duty only when the shared
native `uniquebase` walk finds one real BASE leaf at that destination's owned
entry location. A phi kind alone is not a refusal; dynamic, multiple, unknown
or leafless storage is not a base proof. Exact before/after equality and the
isolated/unexposed ownership premise remain independent requirements.
The direct-use index retains the distinct COPY result; only PHI dependents are
traversed, and lazy source provenance closes before the index is fixed. Service
queues/operation marks are reused across candidates. Identity-only M05 checks do
not materialize four nested component/fact objects per use.
It does not repeat the earlier-producer and two CFG stability searches. Broader
whole-COPY/coalescing and physical-view assignment retain their separate duties,
with support requested only for their actual candidate intervals. An opaque
scalar value and a nontrivial edge-phi may retain stable symbolic identity without
being a constant or proving presence/availability/resource absence. The adapter
owns semantic selection and genuine observation completeness.
Optional scalar flag-mask and ordered offset projections reuse the common pure
reducers and never grant identity or effect absence. Every capture transform
keeps its original order, including intermediate overflow. Nondefinite
failure-phase captures cannot donate exact values or callback absence.
Resource/lifetime/context/flag dimensions remain independent of the native C
component count. Native SITE/attribute-path precision outside supported typed
references remains conservative; real cold/foreign delivery retains its existing
opaque-use pin and unknown fact boundary, without deleting execution rows.
Complete synchronous and committed asynchronous default IGNORE delivery remains neutral only to delivery, never to source effects.

Physical-slot versions survive LINK and move with SWAP. A possible binding
clobber cannot regain authority merely through a later LINK. Unknown cold/foreign
facts pin optional edits while preserving execution rows. Direct-call summaries
are structural may-effect/frame/COPY contracts, not an interprocedural scalar
solver. Actual/window/ancestor/callback/escape support keeps its scoped duties;
unused departure post-state is omitted without dropping outward control.

Canonical host `bytes-snapshot` callbacks omit only live-value observation.
Their execution, guards, control, invalidation and output remain; actual COPY
value/ownership transfers and genuine custom/unknown callbacks retain their
separate duties. Transparent ownership hooks add no callback observation. The native
COPY/PHI and unique-base proofs replace the old producer/stability searches.
The completed functional emission matches the hand instructions: safe alias
snapshots disappear, modified aliases retain the old-value carrier, and unrelated
constant lanes use literals. Child calls and required loop/setup/output remain;
the accepted allocator register hole is unchanged.

Completed call counts show repeated checked metadata/facade traffic; ordinary
CPU sampling shows material retained-backing retirement and copying in the
selected interval. This does not mean native finalizer callbacks ran, nor give
an exclusive per-helper or whole-run CPU attribution. The reader repair removes
a demonstrated duplication, confirmed by reduced post-repair call/copy counts,
and improves elapsed without closing the remaining gap. Native C reads checked structs and primitive caches; L also executes
bytecode methods, data access and owned-value retirement. The matched kernel
control establishes algorithm correspondence, not equivalent whole-assembler
cost or general language throughput. Required L flag/context/resource/handler
semantics remain separate from representation overhead. No native VM change or
further tuning is selected by this block, and `current` stays the default.

The retained point engine and native-derived adapter share pure flag-event,
opaque derivation, path/phase, payload-callback and resource-tuple semantics.
State/cache construction, optional projection and publication debit one enclosing
allowance; internal allocation tightens the same core cap. Original module/profile/CFG/index identities
remain checked. No elapsed benefit or general optimizer readiness follows from
the representation alone. Preparation, VM call mechanics and additional
interprocedural duties remain separate costs.

Immutable catalogue metadata and fixed vocabularies belong in generation or
owner-bound preparation; hot analysis should consume typed/indexed data rather
than repeatedly parse that text. This is a shared-owner design principle, not a
claim that all current paths meet it. General `WORD`/`TRANSLATE` performance and
inlining have separate owners; a metadata-decoder finding does not justify
rewriting those BIFs globally.

`lltargettransfer.profile.localdependency(operation)` exposes exact static
same-owner direct-call dependencies without requiring point evaluation. Native
selection takes precedence over a coincident local name; foreign bodies and
unproved targets supply no local dependency. This schedules analyses and grants
no permission to remove a call.

`lltargetflow.analysis.scoped(owner,profile,cfg,functionid,work,bytes)` runs the
same solver over an explicit procedure scope. It includes the demanded caller,
its static caller/handler ancestors and their forward dependencies, including
cross-procedure CFG edges. Computed invocation/selection inventory conservatively
uses the whole owner. The ordinary factory remains whole-owner. `includes(f)`
distinguishes scope membership from completeness and reachability;
`reachability(op)` is `unknown` for omitted procedures. Boolean `reached(op)`
rejects an omitted procedure rather than certifying it unreachable. Omitted
component/storage/entry and ownership queries remain unknown with
`target.flow.procedure.outside.scope`; liveness retains missing descriptions as
unknown. Every result still names its exact module/profile/CFG identities.
There is no transfer of facts across rewritten module revisions.

Structural module preparation retains initial metadata validation, cached errors
and graph-revision checks. Copied inline/cold index anchors are repaired at their
actual consumers, including the cold index's own inline copy; simple record,
name, IR and validity reads do not use those indexes. Failed rebinding returns
to complete preparation before any index data is exposed. Instruction facades
check their reference lifetime/profile identity, then delegate through the
profile's checked data accessor without repeating its full validation. Explicit
`instruction.require()` remains fully checked; no caller-supplied checked flag
or new public authority is introduced.
Profile reference/action ordinal access keeps the same owner and bounds checks.
Existing append-only IDs and first/last/count fields certify a contiguous range
when span equals count; ordinal selection then uses a direct offset. Interleaved
operational drafts retain their original linked order and lookup path.

The canonical profile records the caller result component of an integer, float
or string literal return, even when no explicit operand uses that component.
It appends any such missing domains after the ordinary operand scan.

The canonical profile owns an exact-spelling index into its immutable domain
rows. A repeated exact key keeps the original ID and kind/native-selector
conflict checks. Misses use the original key-comparison admission path; independent
operational drafts retain that path throughout. Domain order and public IDs do
not change. The index is structural inventory, not proof authority, and its base
capacity and per-row key/value storage are charged before allocation/publication.
Every profile also maintains the union of admitted `domain.maskbit()` selectors.
Grouped flag validation tests coverage against that union, preserving undeclared
mask refusal and exclusion of domains whose `maskbit()` is zero without
rescanning all rows. The union records declared selectors, not known flag values
or availability.

Canonical homogeneous flag read, observation and write runs use one real ordered
`action.kind()='flagmask'` row. `flagoperation()` is `read`, `observe` or
`flagwrite`; `effectkind()` gives that operation for grouped rows and the ordinary
kind otherwise. `flagmask()` is a nonzero native uint32 affected mask. The shared
subject, path, phase, certainty, detail and source remain at the run's original
position. A literal write stores native known-one bits and defines every affected
bit, including zero bits; an unknown/may write keeps the same per-bit availability,
weak join and provenance behavior as singleton writes. Actual action IDs are
opaque profile-local identities, and captures refer to real preceding actions.
There are no per-bit action objects or virtual action ordinals.

Grouped domain zero denotes only the declared canonical flag-bit selectors,
never whole components. `domain.maskbit()` is nonzero only for exact
`flag.bit.N`/`2**N` flag domains with N in 0..31; `action.selectsflag(domain)` tests
that membership. Canonical domain IDs and their ascending admission order are
unchanged. Arbitrary custom flag keys/native selectors and existing singleton
`flagwrite`/`status` events retain their contract. The optional trailing
`event` fields `flagoperation=''` and `flagmask=0` admit explicit grouped drafts:
invalid operations, zero/overwide/undeclared masks, nonzero grouped domain IDs,
unrelated grouped fields and literal ones outside the affected mask are rejected.
Empty canonical helper masks emit no action. Flow cells, access read/write/kill
rows, observations, summaries and remap correspondence retain per-bit meaning;
a group action point exposes selected bits before the entire homogeneous run.
Clients embedding typed class getters must be recompiled against the current
owning SDK when these class fields change: source append order does not preserve
attribute indices. The representation changes only shared Level L operational
data, not VM opcodes or serialized native metadata.

`analysis.scopedroots(owner,profile,cfg,functionids,work,bytes)` seeds that same
closure with a nonempty `.int[]` of valid procedure IDs. Empty/invalid roots
return invalid rather than implying whole-owner proof. Dependency bodies supply
facts but are transformed only when selected. Dynamic
inventory queries skip unselected bodies. Canonical profile/CFG, metadata maps
and liveness indexes retain their full-owner structural contract.

`analysis.contracts(owner,profile,cfg,functionid=0,work,bytes)` validates those
same exact structural owners without scalar execution. It supplies static or
enrolled executable-body selection and encoded argument counts; register-valued
counts remain unknown. Boolean `reached()` uses the existing handler-aware CFG
only when local destinations are complete; otherwise it conservatively covers
scoped records. This is a control fact, not a selected scalar execution path.
Point values, bindings, lifetimes, resources and
entry/ABI observation completeness are not granted by this construction mode.
Structural consumers trust published signatures/conventions only to their
declared extent; this mode does not replace the proper shared facts required
for original dirty-read normalization.

`analysis.projected(owner,profile,cfg,functionids,roots,families,work,bytes)` is
the optional point-optimization path. `roots` is an `.object[]` of bound register
operands from that exact owner. Families are `bindings`, `lifetime`, `integer`,
`numeric`, `resources`, `values` and `flags`; typed source/binding dependencies
enlarge only the demanded closure. Canonical domain IDs remain unchanged.
The selected domains are a union across the requested roots, rather than a
separate exact domain set for each root. A real flag consumer can therefore
request the flag family across that closure; this is not per-bit minimality.
Omitted root/family facts return explicit unknown, never entry, dirty, defined or
absent evidence, and projected analysis grants no full entry-observation certificate.
Procedure entries omit unrelated procedures' binding/lifetime facts. Unresolved
component/flag writes use scoped invalidation bitsets rather than eager descriptor
joins over every supported store. Definite writes clear their coordinate; state
joins preserve either predecessor's uncertainty. COW, equality and accounting
include those masks, with grouped words supporting larger custom domain sets.
Ordinary full-analysis factories retain their precise client contract.

Before the first solve, a projected owner can accept one nonempty list of
consumer procedure IDs through `restrictpoints(reference consumers)`.
The canonical solver keeps its register and storage identities, follows
incoming control-flow dependencies and includes the local callees whose
return or reference facts it reads. It retains the original scope when a
required body falls outside that scope or has incomplete local destinations.
For an omitted procedure, `reachability()` returns `unknown` and the Boolean
`reached()` keeps the code. Ordinary unlinked cleanup uses this request after
materialising early edits. It includes the procedures that can still consume
point facts for liveness, assignment or a layout callback. The return and
alias facts belong to that edited module revision.

The qualified demand-built lifecycle applies to canonical projected owners.
Point settlement retains the original frozen checkpoints and applies physical
return/ABI barriers without constructing unused final ABI or entry certificates.
`abicallbackat` materializes only the requested
source and feasible executor-equivalent path class through the same executor.
Its physical RETURN/retirement certificate does not contain the separate
ROOT_RETURN active-argument copyback-read program. A raw/external-root result
therefore keeps `target.abi.root.copyback.footprint.unrepresented` and its
storage/liveness boundary; this structural gap is not COPY-hook reentry.
Checked internal invocation instantiation can discharge that root classification.
The existing ABI tables retain completed plans, including normal/departure class
sharing; exact edge identity, failure phase, unwind and asynchronous cause still
qualify each request. Invocation instantiation retains its original native row
order, endpoint meaning and COPY obligations. An empty nonproducer path needs no
scalar replay. Entry observation count/ordinal and `entrycoverage` materialize
the shared partial-witness/dependency extraction separately; requesting an ABI
path does not force it. Projected entry coverage remains unknown after extraction.
Full/scoped and independent/custom owners retain eager certificate construction.
Status, validity, accounting, point/resource and actionpath queries do not force
global certificates. Deferred certificate construction uses the exact analysis
owner and its same core-flow cumulative work/byte allowance; optional resource
failure occurs when requested. `flow.projection()` access retains its separate
allowance initialized from the flow's remaining budget. Returned usage includes
both owners; an enclosing aggregate budget manager must debit both. Ordinary
cleanup uses its own access/charge manager. Only successful construction marks
readiness. Stale owners and failed/reentrant construction expose no partial proof.
Clients embedding analysis class getters must be recompiled against the current
owning SDK when its private fields change.
Projected transfer checks applicability and performs required action publication
before rejecting an explicit flag-write domain or compact flag group disjoint
from its demand. An omitted fact needs no common reference/mask preflight. The
check is charged; requested flags and all other action, binding, callback and ABI
duties remain. Group execution shares selector/support preparation across the
selected bits and uses the same arena for individual bit facts. Wider efficiency
remains open.
Projected foreign-resume joins only requested supported stores and selected
component/flag domains; support-wide lifetime/capacity effects remain separate.
Normal transfer enters return projection only for the physical catalogue's CALL
classification, for canonical and independently supplied profiles alike. This
avoids a no-op result helper and state roundtrip on non-CALL records. Real call
intrinsic/borrowed observations, globals, frame/COPY/ABI and later capacity duties
remain independent of whether the result is used.
Projected return processing admits only requested result storage and component/
flag domains, after required invocation/borrowed-observation work. Omitted result
coordinates return the existing explicit unknown; they do not require RET-value
materialization or provide coverage certificates. Selected results retain their
normalization/policy, invalidation, alias and return-provenance checks. Full and
scoped nonprojected return facts retain their contract; added demand predicates
are charged rather than reducing fees for work still performed.
Compact lookup layout and invalidation masks remain internal to the same arena.
Public storage/domain/entry identities stay canonical. Immutable checkpoints,
copy-on-write mutation, copied-owner reanchoring, equality and accounting include
the actual retained representation. Omitted coordinates have neither entry facts
nor explicit membership/writes; zero scalar demand remains projected, never a
fallback to full entry facts. These controls do not imply minimum per-root or
per-bit demand, or elapsed improvement.

The candidate/pair demand backend and its cleanup integration are excluded
from the baseline: their finite functional controls established no
practical advantage. They are not part of this guide's
qualified capability claims; the [stopped-approach record](../../research/level-l/toolchain/PLAN.md#stopped-approach)
owns their disposition. No missing projected fact may become an
absence, dirty-read, point/ABI or entry-observation certificate.

Known local handlers keep cold entries and visible effects; returning-handler effects
apply at continuation. Procedure-exiting sinks can retain frozen checkpoints and
reconstruct detailed edge state on demand, without dropping mandatory final
observations. Unknown local destinations retain conservative reachability.
Bound signal publication has no native COPY callback, but it zeroes/resizes
destination-owned children before installing the defined runtime-signal shell.
Known shell type, layout, initialization and defined non-dirty contents are
published independently of physical storage identity. With unknown interrupted
bindings, a value-only coordinate carries that shell; it is not fresh owned
storage or an alias-disjoint cell. Storage, identity, lifetime and resource APIs
retain unknown physical authority, and a possibly aliased write invalidates the
value through the existing shared transfer rules. Installation itself does not
write the saved slot; delivery resolves its then-active binding.
Valid omitted action/callback queries return unknown/possible; invalid source,
action and edge contracts remain checked.

`profile.entrynumeric(functionid,contextbit)` supplies a VM-owned integer
literal only for the checked program-default root's entry. Ordinary callable
helpers have defined but unknown inherited context, not the root defaults.
Numeric GET effects capture the context value into the integer component;
ordinary SET transports that identity back. `flow.contextpreservedat(operation,
domainid,edgeid=0)` checks the entry value at a normal before-point or after an
edge's existing cold actions. A normal register return retains its actual value,
reference and ownership transfer; transparent COPY hooks add no numeric-context
mutation or Rexx callback. `summary.contextrestoration()` omits a field
only when every reached normal return and required outward continuation
preserves it; partial or unknown restoration still needs ordinary GET/SET work.
Numeric delta construction inventories the selected procedure's validated
numeric `.inlineexit` fields structurally. If a feasible edge from a known
active region has only its selected destination unknown, this potential union
supplies a conservative delta; those fields cannot be omitted as preserved.
Actual edge-region/cold-action and control/ownership facts remain unknown.
Invalid regions, nonancestor destinations and missing numeric domains still
refuse. This upper bound may include inactive metadata and uses existing
literal-or-GET/save lowering; it invents no selected exit or runtime guard.
`contextrestoration(operation,?points,mode='structural')` instead requests a
construction may-change mask, without point-value or signal-route solving.
Unchanged fields need no save; possibly changed fields use ordinary GET before
the clone and SET on required exits. The default `precise` mode remains available
for later optimization, including literal restoration and redundant-save removal.
Native payload presence alone does not widen numeric saves or require recursive
hook-absence proof: structural restoration follows actual numeric writes and
genuine executable callbacks. This is not an exact alias or scalar summary.
UNKNOWN512 is a dependency-top sentinel,
not a sixth public setting; structural restoration widens it to the existing
five fields. Its direct field oracle belongs to affected baseline QA. Unused
coarse procedure-query wrappers are excluded from the baseline; the qualified
underlying summaries remain.

Target drafts opt into immutable deferred name admission in the generic arena,
so cross-row constructor scans are replaced by mandatory publication verification.
Finish still accounts row/payload work, sorted name indexes, uncertain-name
fallback and scratch; only the eliminated constructor scan fee is absent.
The shared module result's `status()` is `ok`, `invalid` or `limit`; the exact
`LL_RESOURCE_LIMIT:` diagnostic prefix keeps resource refusal distinct from
malformed input. Failed construction publishes no partial candidate.
Work refusals additionally name the existing fee term and namespace, its
row/count/width factors and remaining fuel. Name namespaces 1/2/3/4 mean
function/block/slot/export; row terms use the generic IR table ID. The inliner
observer's failure event includes the cached request reason within its existing
payload bound, with visible truncation. These snapshots add no proof queries,
charges or per-row trace events.

`flow.coldactionused(actionOperation)` checks one exact current-owner
`.inlineexit` record without starting point solving. Only 0 licenses omission,
from cheap structural absence of a possible current-frame consumer. Retained
branch handlers and unresolved installation/control keep -1; no unused-handler
or exhaustive route proof is attempted. Stale, omitted-scope or limited requests
also retain -1. Work uses the ordinary allowance and a refusal publishes no
omission fact. An inherited ancestor handler retires the current physical frame;
this cannot prove a row unnecessary after cloning into a different surviving
owner. This fact neither omits normal numeric restoration nor overrides LP1.

Cleanup also preserves the future use promised by an existing LP1 declaration.
Its paid structural inventory resolves the shared descriptor's carrier name
through the current module's ASCII-folded ordinary procedure identity. Known
missing/ambiguous carriers or malformed LP1 refuse atomically; unknown optional
versions stay opaque.
While a carrier remains exported by LP1, its cold actions and their region/range
are retained: retirement of its present physical frame does not prove that a
future caller's surviving handler cannot consume those rows after splicing.
This does not veto other carrier cleanup or change numeric entry facts.
Ordinary physical regions retain the exact-owner `coldactionused` optimization.

Owned-tree absence distinguishes pointer aliases from reference state. A
LINK/LINKARG/UNLINK/SWAP changes bindings without itself creating a target
identity or importing a descriptor into owned backing. Genuine creation,
borrowed whole-value ingress, retained-child exposure and possible handlers or
callbacks remain separate obligations. This fact does not declare ordinary
dirty components empty and does not delete authored lifetime operations.

`profile.ownedtreeeffects(functionid,work,bytes)` returns an immutable,
profile-bound `ownershipfact` before CFG or point solving. Its direct identity
and ingress facets are independent of bindings; residual operation IDs identify
the remaining callback, child, transport or handler questions for the existing
flow owner. Partial, exhausted and stale inventories expose no absence facts.
`flow.ownedtreeabsence(functionid)` refines only those residuals and proves
absence throughout the procedure's original owned trees. Consumers with known
owned clone roots can ask once rather than repeat point/exit queries for every
root. `ownedtreeat` retains point-specific storage and ownership checks. Neither
query treats unrelated numeric work or pointer aliases as reference creation.
The same inventory provides `rootidentity(bank,index)` and `rootpayload(bank,index)`:
0 means absent, 1 conservatively possible/needed and 2 unknown.
`rootretirementneeded(bank,index)` is false only
when both are absent for an original-owned local or the owned `a0` count cell.
The identity target of MKREF and its descriptor carrier have independent duties;
an unrelated scalar root is not pinned by their existence. `rootcopyfree(bank,index)` and
the coarse `returnpayload()`/`returncopyfree()` facets separately classify
physical native-copy presence and returned descriptor payload. They do not
imply native finalization or arbitrary scalar contents absent, and an unresolved
physical-copy facet does not establish COPY-hook reentry or signal effects.
The approved transparent hook contract needs no transitive hook-absence proof
for a read-only getter. `flow.ownershipinventory(functionid)` reuses
this exact profile-bound inventory without invoking the point solver; stale,
limited or unresolved selectors cannot license a retirement omission.

An explicit selected-image consumer can construct
`profile.linked(owner,providers,member,work,bytes)` with the target-I/O cohort's
small `linkedproviders` facade. This describes the actual program exported from
the native linked graph; it does not assert callee purity, startup defaults or
effect conclusions. Exact target spellings are member-relative, with QPR and
ordinary imported identities supplied by the graph. The cohort owns frozen
procedure identities and lazily parsed selected-body snapshots. Native projection
checks the original image digest once per requested body; ordinary reuse checks
loaded owner/revision identities without rereading the image or recursively
validating profiles. A sparse successful-load index bounds those checks by the
actual ready providers, independently of the manifest's procedure count. The
canonical state map still rejects recursive in-progress and failed loads. Each
new ready index entry charges one preparation work unit and eight logical bytes
before publication; reuse neither republishes nor recharges it. Root and every
ready source owner remain checked, including after source replacement. Replacing
or expiring the source cohort invalidates facts.
Qualified calls back into the current original member map to their canonical
procedure name and then the current rewritten owner. They never borrow an old
root-body summary after that owner changes.

One shared `procedureobservations(functionid,budget,depth)` family computes the
canonical frame/code/module/unknown observation mask over exact static callees
and declared procedure handlers. A negative result is unknown, including a
recursive or unavailable dependency. The existing ownership inventory retains
that mask separately from argument/result descriptor and native-payload effects.
`METALINKPREG` keeps operational physical caller-slot access;
`METALOADCALLERADDR` describes the transformed image's actual continuation and
does not require old instruction-cell or register layout.
The transitive observation family's initializer-admission rules remain unchanged.
The separate `directparentstorage(functionid,budget)` query scans only one exact
canonical body's activation FRAME/UNKNOWN bits, including lexical branch-handler
records. Its selected-image provider/unit transport reuses the same checked
owner and lazy preparation; unavailable bodies return unknown. A private cache
stores unbuilt/absent/present per function, charges new logical cells and actual
cold scan work once, and never publishes a refused partial scan as absence.
A retained ordinary child or procedure handler can observe its parent (the
current frame), not that frame's parent. Therefore incoming child bit4 is not
lifted into the current procedure's outward parent-storage clause; the unchanged
root inventory still uses that direct child duty to protect the current layout.
Actual/global aliases and every other descriptor/payload ownership bit remain
transitive. Direct FRAME/UNKNOWN instructions still retain the outward clause.

A foreign initializer-bearing call keeps conservative non-frame ownership bits.
Initializers execute as separate VM roots, so presence alone cannot expose the
invoking frame's layout; the actual callee's direct query supplies that one duty.
An initializer helper can still observe its initializer frame, and a retained
callee can observe its real caller. This neither assumes READY state nor changes
initializer execution, ordering, failures, invocation ingress or call/effect
authority. No inherited default-HALT context, signal-route solving, scalar solve
or private inliner algorithm is implied.
Preparation checks the existing native producer before looking for facts that
cannot occur. A finite exact-profile static caller/handler inventory is prepared
once and published atomically; a failed preparation supplies no membership.
Independently authored profiles retain their explicit operational edges and
effects without acquiring canonical delivery conclusions. Cleanup's
binding-action inventory uses the canonical recipe/binding/CALL producer
condition, preserving other metadata, window, return and value-definition work.
These charged checks avoid unused traversals and facades.
Persistent exact-profile structural summaries charge their actual cold
construction once. Observer OFF/ON accounting comparisons use matching initial
profile-cache states; a cold construction and a warm lookup do different work.
`layoutobserved()` separately retains physical frame layouts for real reflection
and parent-observing handler envelopes, including otherwise-unused tail slots.
Reference creation alone does not grant that frame-wide authority. Code/image
observation alone grants no frame-wide or module-wide veto under the
[transformed-image reflection contract](#transformed-image-reflection).

The canonical catalogue exposes `integerbranchrelation(opcode)` as an LT=1,
EQ=2, GT=4 outcome subset and `integerbranchleft/right(opcode)` as one-based
compared operand ordinals; zero means no described integer branch. Shared
`flow.integerpredicateat(operation,bank,index,literal=0)` returns possible
outcomes against that literal, with 7 explicitly unknown. It requires the exact
current canonical owner/profile/CFG and charges the existing flow work allowance;
stale or exhausted queries publish no narrowed outcome, and exhaustion retains
the owner's limit status. Exact nonzero value identity or checked same-storage
stability supports the query; two zero identities never imply equality. A
constraining successor has one normal outcome and only complete default-IGNORE
async-after parallel continuations without handlers/cold actions, all from the
same predecessor source. Other-source ingress, duplicate normal outcomes and
implicit function-entry ingress retain unknown. Source/successor dominance and
the existing checked CFG are required; branch-block dominance alone is not a
proof. This bounded query grants no initialization, argument-count, presence or
owned-tree absence fact and adds no range solver.

`flow.defaultignore(edgeid)` checks a continuation from its exact current CFG.
It requires a complete default-IGNORE skip with a complete region transition,
no cold actions and no local handler installer. Synchronous before/partial/after
delivery is handler-free, as is certified asynchronous after delivery. This
does not prove the source operation committed or left a value unchanged:
cleanup stability still checks that instruction's full effects and every other
feasible ingress. The narrower `committedignore(edge)` remains async-after only
for predicates that need the selected normal successor. Unknown, scoped-out,
stale or limited analysis admits no continuation.

The native `RxOpFlagContract` is the single public status projection.
`flagrule(opcode)` distinguishes `band-replace`, `or`, `masked-read`, `any-set`,
`none` and `unknown`; `flagtarget`, `flagsource`, `flagliteral` and
`flagmaskoperand` use one-based operand ordinals, with zero absent.
`flagmaskfixed` supplies the fixed public mask. An optional literal operand
mask intersects that mask, so signed or high literal bits cannot escape the
native uint32/readable contract. `flagmask(name)` exports the native `private`,
`compiler-abi`, `language`, `library`, `user`, `readable`, `public-writable` and
`public-test` bands, plus the ABI `value` and `not-symbol` bits. Level L adds no
private flag numbering or interpretation of component presence as ABI presence.

Literal SETTP changes only requested public bands; a zero public request clears
the compiler ABI/library/user bands and preserves VM-private/language state.
SETORTP defines only its requested set bits. The shared transfer owner emits
must-zero/one facts only for affected bits. Every ordered fused `flags:a:b`
recipe step uses that same projection, including LOADSETTP2's preceding scalar
setter. LOADSETTP2 has a complete no-Rexx-callback inventory: its reference and
native payload release remains ordinary cleanup before the integer write, then
the public flag update runs, including aliased targets. Conforming finalization
cannot reenter Rexx or deliver a catchable signal; no later unknown callback
erases that ordered result. Literal integer/float/string LOADSETTP forms describe
their final public band update separately from payload writes. The string setter's prior status
uncertainty remains; the final band description is not its whole-instruction
may-write mask. Other canonical writer effects remain conservative.
GETTP/GETANDTP capture the selected source flags before any
integer destination write, including a same-register destination. One generic
`catalog.flags.masked` capture relation carries its demanded mask in the action
offset and the resulting integer through ordinary transport. Access projection
records those flag reads, with no invented source integer read.

`flow.maskedflagsat(operation,bank,index,mask,after=0)` returns an ordinary
value fact with a known nonnegative integer only when every demanded flag bit
is known. An unresolved GET still defines an unknown integer destination.
`flow.anyflagsat(...)` returns 1 when any selected bit is known set, 0 only
when all selected bits are known clear, and -1 otherwise. A zero mask is known
zero only after normal owner/input validation. Missing domains, stale/scoped
owners and exhausted allowances never imply clear bits. Both queries reuse
the existing state, flag domains and resource accounting; they add no solver.

`lltargetsummary.analysis.sites(flow,work,bytes)` binds site layout, footprint
and context-restoration queries without eagerly constructing unrelated direct/
transitive procedure summaries. Procedure and inventory queries request the
ordinary summary solver before exposing their rows. Default analysis behavior
is unchanged. Scoped dirty normalization covers only included procedures;
placement obtains a full flow with the same exact enrolled premises when a
missing program-main cone is needed to check retained-callable observer ingress.
Retained analyses use `limitremaining(work,bytes)` to tighten lazy-query budgets
to their enclosing request's current allowance; this never renews spent work.

Point states describe one procedure's symbolic entry namespace. Resumed-call/
handler havoc covers current-procedure storage, all borrowed/global storage,
every explicit incoming coordinate, and concrete active/base/entry targets of
current slots. This includes globals first materialized in another procedure
and explicitly imported or rebound foreign-owned storage. An absent owned
coordinate from another procedure is not an additional live physical frame.
Unresolved parent/reference accesses remain unknown; return-origin provenance
is resolved through the callee's own checkpoints. Owner inequality alone never
proves alias isolation. A complete canonical component/flag write through an
unknown value binding may-joins only its declared domain across all possible
supported value storages, excluding ambient context. Resumed havoc and typed
unknown writes share one support closure: current, borrowed/global, explicitly
present and current active/base/entry targets; absent unsupported owned entries
of other procedures remain absent. The writer supplies its actual instruction
or edge function, with conservative fallback when unavailable. It preserves unrelated
domains, lifetime/generation and pointer identities. Resource-domain writes
invalidate retained-capacity evidence; integer/status writes preserve it.
Genuine unknown effects, callbacks, resize and lifetime operations retain their
existing broader effects.

Parallel inherited/handler-call edges reuse the pure resumed-havoc result only
after their actual cold transfer leaves an exact live sealed checkpoint in the
current analysis and cell arena. The existing block replay cache keys this by
checkpoint and function, retaining input/result until block cleanup and charging
lookup, rows, retention and cleanup. Mutable or foreign inputs and transient
queries use ordinary construction; no input is sealed just to obtain a key.
A hit leaves the prefix ABI cursor untouched. Binding delivery, asynchronous
clobber and physical retirement remain edge-specific, and direct call/preparation
havoc is unchanged. Lexical borrowed receivers avoid full cache/checkpoint copies
for scalar reads; owned analysis-state/ABI-cursor forks and cache resets retain
their required snapshots.
Fixed observer counters report eligibility, hits, misses,
bypasses and performed lookup/construction work; they claim no counterfactual
avoided cost.

Use component/edge liveness from this layer when constructing assignment rows
and constraints. Include cold saved-base observations, owned reference roots,
borrowed private suffixes and whole packed windows. The allocation kernel above
still checks the supplied rows; it does not invent a semantic no-alias or
initialization proof. Fresh affine placement preserves a dynamic window without
requiring its runtime length to be constant. Distinct placement is valid when
optional lifetime sharing is unproved.

<a id="operational-cleanup"></a>

`lltargetcleanup..cleanup(reference owner,affected,work=1000000,bytes=67108864,
entries=1000000,?observer=reference .llgraphobserve..session,parent=0,engine='current',
capabilities='all',?providers=.lltargettransfer..linkedproviders,member=0)` runs
optional bounded cleanup after construction on a validated
exact target module. `affected` is a `.string[]` of procedure names. It rebuilds
the affected canonical profile/CFG/flow premises after dependent rewrite batches;
callee facts from before cloning never authorize caller omission. The owned
result exposes `status()` (`changed`, `keep`, `unknown`, `invalid` or `limit`),
`message()`, `result()`, `usedwork()` and `usedbytes()`. On optional refusal or
failure, `result()` is the original validated module; no partial edit escapes.
The diagnostic exception boundary catches synchronous `ERROR`/`SYNTAX` tags
and includes the actual tag in its reason. Analysis-process notifications,
cancellation and unrelated out-of-band signals retain ordinary inherited VM
handling; their occurrence is not a target-program effect or budget exhaustion.
The research sibling `lltargetcleanup..boundedcleanup(reference owner,reference
affected,expose destination,work,bytes,deliverywork,deliverybytes,entries=1000000,
engine='current',selectionwork=1000000)` takes finite nonnegative optional caps.
It admits the exact source and selected names before attempting cleanup. A
checked work or byte shortage returns `partial` and the count of retained edits.
Only a fully validated render may replace the separate caller destination. A
zero-edit receipt identifies the validated input without materializing it. A
replacement pays its mandatory delivery grant before publication. Hard errors,
mandatory refusals and zero-edit results leave the prior destination intact.
Child failures without a distinct effort receipt retain the owner's failure
status.

The optional trailing selected-image facade preserves existing argument
positions/defaults. Every rebuilt current caller profile rebinds stable target
spellings against the same immutable cohort, rather than reusing old operation
ordinals. It projects executable/module/unknown observations before optional
edits and reuses the same structural inventories for ownership and layout.
Provider-body parsing debits one cumulative text-preparation allowance; lazy
provider profiles and summaries debit the enclosing cleanup allowance. There is
no per-provider cap reset and no eager whole-library target construction.

The explicit research bytecode consumer `llrxaspost-command-linked.rxbin`
composes that path with `llrxaspost-image`: native export describes member zero
and the exact linked target map, shared L cleans named procedures, native RXAS
assembles the resulting text with optimization OFF, and the common graph/codec
owner repacks the original image members. The helper preserves procedure and
exposure identities, globals, ordered initializers, original module identity
and sealed foreign targets. It writes only scratch. Final binary publication
uses the existing `llfileoutput.publish` atomic owner. Call it with explicit
`--helper`, `--rxas`, `--image`, existing `--scratch` directory, one or more
`--procedure` names and `-o` destination. This selected root-member consumer is
separate from numeric assembler levels and the stopped general inliner.
Its optional `--capabilities GROUPS` forwards the existing cleanup selector,
with the unchanged `all` default; `llrxaspost.optimise` accepts that string as
its trailing optional argument. The caller records the deliberately selected
panel alongside its separate preparation and cleanup budgets.
The trailing `capabilities` selector supports bounded capability assessment;
existing argument positions, the `all` default and ordinary allowances remain
unchanged. Accept `all` or `none` alone, or a space-separated subset of
`values control layout dead copies assign`. Unknown names, duplicates and mixed
`all`/`none` lists are invalid before edits. Other token-list spellings pay a
bounded admission scan from the same work allowance. The groups select existing
mechanisms, not numeric levels or mutually exclusive effects:

- `values`: permutations, ordinary component forwarding and aliases, including
  their existing revisit.
- `control`: pruning, predicate branches and structural layout at the existing
  visits. Predicate queries can demand the selected point producer.
- `layout`: structural next-live deletion, quiet chain threading and admitted
  complementary integer fallthroughs, without runtime predicate production or
  block movement.
- `dead`: dead-value cleanup at every visit; this can also discard instructions
  proved point-unreachable.
- `copies`: whole-COPY and compatible component-lifeline coalescing, plus late
  forwarding.
- `assign`: final register/frame assignment.

`none` still performs initial facts and affected-procedure admission, then
returns `keep` with `cleanup.analysis.only` and the original owner. It is an
analysis-only control, distinct from `llrxasopt` engine `none`, which bypasses
cleanup. Required ownership, quietness, cold/LP1, liveness and binding premises,
dependent rebuilds, effective-signature validation and empty-map coherence
remain in force. Disabling a group does not turn off shared initial analysis
or prove the isolated cost of its underlying kernel. No numeric optimization
levels are added to the text-optimizer CLI.
The text service's trailing optional `capabilities='all'` and CLI
`--capabilities GROUPS` forward the same selector. Its explicit rich-cleanup
composition followed by Level L assembly OFF is separate from numeric O1/O2
compact optimization. The maintained self-assembly client names that `shared`
route and its module-wide allowances; no per-procedure budget reset or hidden
fallback makes the rich pass appear successful.
`engine` accepts `current` (the preferred default) or `ssa`; invalid values are
rejected. SSA selection uses its persistent provider for the requested point
facts and never retries the retained producer after refusal. Stages with no
point-fact demand construct neither point producer. The structural contracts
owner and retained whole-COPY consumers used by SSA do not imply a fallback
point solve. Passive `.legacy` fact wrappers only adapt existing facts.
The normal result has no actual-engine field; callers should retain their
requested selector. Persistent observer counters/events identify construction
when present, but absent/truncated rows cannot establish a route. The
[public strategy recipe](user-guide.md#rxas-cleanup-and-analysis-strategies)
shows the selector and separate generic/typed-IR analysis services. Full,
scoped and projected retained flow modes still serve their distinct duties;
`analysis.relational` is a compatibility alias for current mode, not an
additional relational refinement. Compiler IR optimization is a separate
choice and does not select the target cleanup engine. No automatic policy is
implemented or selected by this repair.
The enclosing request debits returned work and bytes even on refusal. Direct
scans do not repeatedly poll unchanged child usage. Before each potentially
spending flow query, cleanup settles pending work, checks status/owner and
refreshes the child cap from the parent's current remaining allowance. Pending
usage and zero-delta refusal are handled before further direct work; local
failure and owner replacement cannot discard it. This private accounting
readiness grants no proof authority. Shared flow's `accountingstatus()` checks
the exact factory-captured target/profile/CFG tuple and already prepared
structural inputs without running the scalar producer. `building` is only an
accounting state. `limitaccounting(work,bytes)` tightens the existing core
ledger; separately charged projection work is not added back. The ordinary
`status()`, `valid()`, point queries and proof-ready `limitremaining()` retain
their existing contracts. Actual point consumers initiate production; quota
bookkeeping alone does not. A replaced tuple fails even before its first
scalar solve, including the independently useful structural-inventory path.
While scalar production remains pending, dead-code discovery uses the checked
CFG reachability superset, including known handler entries; unresolved local
destinations retain code. Refined point reachability is used once an actual
consumer has produced it. A first retained point query refreshes and admits
its child frontier before delegation; refusal cannot leave a pending producer
free to spend afterward.
Pure scans leave the child cap unchanged
only because another spending query must pass the refreshed frontier first.

`analysis.componentstable(first,last,operand,components,flags=0,?inventory)`
is a separate structural proof on prepared target/profile/CFG owners. It does
not run scalar flow or infer a literal. It checks the exact factory tuple,
owned direct-slot isolation (local r or the owned count cell a0),
component/status masks, dominance and all relevant
paths in the conservative checked CFG. A matching prepared ownership inventory
can be borrowed through its reference; otherwise the existing ownership owner
supplies it. `ownershipfact.rootisolated(bank,index)` requires original-owned
backing with no binding incidence, frame observation or exposed reference/
descriptor duty. It proves neither point availability nor native-payload
emptiness, nor absence of an inherited observing handler. The existing checked
default-entry/caller closure supplies that separate delivery authority; an
unmarked main or open ingress retains inherited-resume uncertainty.
Borrowed a1+ cells cannot use this premise. Counted-call overlap compares the
published packed local/global/argument coordinates, retaining an unknown suffix
that may include the owned count cell. A sufficient structural whole-value
proof can avoid a retained query; structural uncertainty does not replace the
existing whole/native proof path, producer selector or cumulative allowance.
Complete canonical action domains project writes onto the requested components
and flag bits. A compound operand's broader may-write envelope is not an
additional write. Grouped flag writes use their sealed mask; matching
unrepresented/domain-zero value writes remain unknown. ATTRIBUTES requests
whole readable status when no explicit flag mask narrows it.
Genuine alias, unknown, call/handler and cold effects retain their
separate boundaries. A flags-only write does not clobber an integer snapshot.
One means proved stability; zero includes unsupported/unknown/invalid input.
Resource failure remains terminal on the owning analysis. Ordinary point
readiness is unchanged. Existing passive counters report query calls, logical
work and visited operations; counts are not CPU shares.
Ready-state binding/reachability and completed fact getters retain their own
validation without adding flow usage. Warm-proof, access/kernel and render
handoffs still settle their budgets before publication or owner replacement.
Passive `accounting.syncs` counters count actual status/usage pulls, including
zero deltas; they are neither proof-query counts nor CPU measurements.
Scalar storage remains distinct; only checked binding pairs with complete arrival and
retirement coverage share without a whole-value reset.
An implicit canonical `windowafter:N` operand is location-sensitive, not merely
an integer count. Scalar forwarding never substitutes its anchor. The shared
sparse producer's independent `requestwindow(operation)` / `windowcount(operation)`
consumer requests only count-integer and binding facts, using original source
coordinates. It serves both cleanup point selectors without changing their
requested strategy or retrying another producer. Its source/profile/CFG tuple
is fixed at factory construction, including before a first query. No callee
value graph is constructed merely for the count.
For a window-only request inventory, the existing state producer follows the
complete backwards CFG predecessor cone of the requested endpoints. Its full
structural register/alias census and all location semantics remain intact;
unrelated descendant states and COPY-use indexing are not commissioned.
Incomplete local destinations or foreign ingress retain the existing complete
scope, as do ordinary point/COPY request inventories. Unanalyzed descendants
remain possibly reached. Cone construction, including a refused request,
shares the producer's cumulative allowance and exact factory tuple.
The existing default-entry caller cache is derived once after canonical
descriptor sealing. Exact selected foreign leaves additionally require no
initializer, preserved callback policy and a known zero observation closure.
Private/exposed/dynamic/address ingress checks remain; publishing a checked
private P as data cannot borrow another caller's defaults. The existing coarse
effect ledger reports passive `accountedwork()` / `accountedbytes()` without
constructing its ownership inventory. Success, unknown and refusal debit the
same profile allowance; no incomplete membership or extra budget is published.

One settled transfer profile may retain the last completed child-refinement
ownership fact that would otherwise be discarded. Publication moves that private
value after all return/outward facets and construction charges have been consumed;
direct inventories remain with their existing flow owner. Retention and lookup
require a sealed, successful profile outside context construction. An exact
profile reference, identity, function and the existing provider-validity checks
qualify reuse; a copied profile does not inherit permission from equal numeric
identities. Complete `unknown` facts retain their useful per-root facets.

An `ownedtreeeffects` result remains an unprepared VALUE receipt even when the
slot is warm. Its first real query may admit one independent whole snapshot into
the persistent receiver. The retained receipt is never mutated or returned as a
borrow. The receiving work/byte limits, prior usage and provisional marker survive
the copy. Snapshot work/storage is charged once rather than replaying historical
construction usage; a strict grant too small for that copy takes the original
cold route. Advisory thresholds retain their central warn-and-continue policy.
The checked snapshot extent covers all retained vectors, strings and headers as
a conservative logical reservation, not native allocation sizes or RSS. New
extent/slot work and metadata are prospectively admitted; one retained slot stays
within the settled profile byte envelope. Insufficient optional retention leaves
the completed proof unchanged.

A saturating provisional generation belongs to the existing ownership budget,
which is forwarded through foreign providers too. Active recursion, depth cuts
and reads of cached unstable child flags advance it; nested full refinements
propagate their provisional state to the parent budget. A child summary is stable
only when its own before/after generation is unchanged and unsaturated. Only a
fully completed exact-owner fact with no consumed provisional input can enter the
slot. This metadata grants no semantic absence fact and does not change the
ordinary conservative flags, handler policy or point-analysis schedule.

Finite capture requires a defined nonnegative integer in a closed unexposed
owned BASE, no actual/result alias, exact selected target and initializer-free
ingress. Canonical ordered preparation must leave count integer/binding intact;
flags-only preparation is neutral, while a fused clear/swap or unavailable
capture retains unknown. `-1` means no bound; consumers separately propagate
producer `limit`/`invalid` rather than treating refusal as free uncertainty.
Cleanup discovers count operands only after the validated current instruction's
catalogue count-ordinal test, before materializing unrelated operand arrays.
It admits sparse requests only for the exact-target/initializer-free ingress
already required by the count consumer. Rejected windows retain the existing
unknown count and physical-bank pinning; no capture or invocation is removed.
Each admission query pays its ordinary work unit, while omitted requests avoid
their root/storage and producer charges. Root entries count requested operands;
the sparse owner separately deduplicates actual states.
The canonical `profile.invocationeffectowned(operation,ordinal)` predicate owns
the invocation callback/external/call category once. Exact foreign selection
uses the same predicate as local selection. This is not purity or callback
absence: actual/result/global/unknown support remains clobbered; only closed
nonactual storage can survive that invocation path.
An exact wholly local count supplies the existing allocator's ordered
anchor-plus-actual group, with distinct cells allowed to relocate together.
Unknown, negative, escaped or cross-bank extents preserve the original bounded
suffix and fixed local/global boundary, including unseen members. Ownership,
metadata and return/resource pins always override finite-window relocation.
The finite-window placement marker preserves its prior isolated scalar value
provenance for component deadness. It grants neither resource absence nor cell
merging. Real binding and physical/return pins clear that provenance; retained
count/actual reads and complete quiet/all-output/lifetime duties still govern
every deletion. Allocation continues to place the original group atomically.
Retained CALL access rows explicitly observe every exact implicit actual's
whole-value shadow and represented component/status domains. These roots stay
permanent in surviving-read accounting. Thus movable placement never erases a
real actual; the count anchor remains its ordinary explicit use.
Intrinsic failure writes remain distinct from callback/signal delivery. The
owning SAY/SAYX rows retain unknown delivery but explicitly write no operand,
component or numeric context intrinsically on failure. Canonical HOST callback,
external observations and handler effects remain represented. This prevents
false late descriptor ingress from pinning earlier COPY lifetimes through a
whole-procedure resource closure; it supplies no general resource-absence fact.
Count construction, queries and refused partial requests debit the same
cumulative allowance. Cached bounds are valid only against their exact original
producer and are discarded when canonical facts are rebuilt.
The stopped inliner2 experiment's request/CLI integration is closed research,
not an active baseline tool or a completed general inlining capability. Its
separate boundary belongs to the [research architecture](../../research/level-l/toolchain/doc/inlining.md).
Integer literal forwarding queries the original read operand on the exact
immutable checked owner, including after an equivalent component-transport
rewrite has staged a different carrier. A staged register name is not a new
point-fact coordinate. Only an owned scalar integer read and an existing legal
immediate instruction form qualify; an unknown fact retains the equivalent
carrier. This changes the read operand only: the instruction's setter, overflow,
signal and retirement effects remain. Ordinary dead cleanup independently proves
removal of any real setup or transport.
The current forwarding route also admits an integer read through a complete
pure two-operand integer transport when its use is the next executable CFG
operation. The retained transport and ordinary destination-stability proof stay;
its source needs no owned-slot isolation because no write, binding or lifetime
change can intervene. Exact structural adjacency rejects independent or cold
ingress and permits only the existing neutral committed delivery continuation.
A selected handler or unknown continuation reaching the use, or an intervening
source mutation, retains the snapshot. Current admission requires adjacent
projected record points; intervening metadata can therefore keep an otherwise
removable copy. Static definition IDs are not dynamic value-equality proofs.
Component forwarding may project a typed read through a whole COPY when its
exact source component and destination snapshot remain stable. The current
engine applies the same matching-component rule to binary snapshots: a quiet
`BCOPY` between resource-isolated owned roots can feed `BCHECKRANGE`/`BSLICE`
directly from the stable original binary component, while retaining range
validation, ordering and a separate owned slice result. Ordinary dead cleanup
then removes a snapshot with no remaining observation or lifetime duty.
The maintained `target-bounded-read` client and
its independent `bounded-read/expected.rxas` witness require that useful
positive shape and retain capture after source writes or a selected resuming
handler. Its positive source has an entry-prefix reset and a checked B-only
producer. A direct `BGETU8_REG_REG_REG` control permits the same edit: it reads
an admitted byte from the stable source and writes only I. Both `BGETU8` forms
trust the caller's in-range offset, have no catchable range edge and preserve
all other destination components, flags and reference/native ownership.
A literal binary LOAD remains a conservative control: its known partial failure
footprint includes destination reference/native retirement. The shared failure
projection represents these as possible writes, rather than clear-only facts,
so it does not prove resource isolation and capture remains. Binary resize has
a known partial B/native failure union and preserves reference payloads; its
invalid-length alternative itself writes nothing. Neither contract turns
allocation failure into an atomic operation or a terminal signal.
This does not turn ordinary VALUE BIF calls into borrows.
The SSA exact-mask route and compact physical I/F/S forwarding do not establish this
binary rule; their wider coverage remains unqualified. The complete
COPY stays until ordinary all-output liveness/ownership or whole-result
coalescing proves its removal. Before that terminal batch, the frozen owner supplies binding
arrival/retirement eligibility. Mark every coalesced source and actual,
intermediate and final destination. Late COPY forwarding remains available for
disjoint receivers/producers/source chains; renamed scalar values receive no
point queries. The exact owner remains unchanged until the final validated
render. Before constructing liveness access with its remaining allowance, cleanup
warms optional quiet proofs only for eligible, unpinned local definite definitions.
Its existing per-operation/generation cache remains; structural branch/dead/
coalesce gates and catalogue vetoes precede optional detailed proof requests.
Transparent native payload clone/retain hooks add value and ownership effects,
without executable callbacks or source mutation. An otherwise complete quiet
transport therefore needs no source-emptiness query merely to prove quietness.
Both point adapters omit that obsolete demand. Actual deadness, reference/
alias, full-status, owned-result and lifetime obligations remain with the edit;
returned roots and explicit binding/resource operations keep their proofs.
Root/family projection and genuine callback/COPY/binding/lifetime duties remain.
Canonical liveness/dead cleanup and checked assignment consume effective
staged operands and retained rows without a third scalar solve. Binding/slot
identity checks remain invariant because coalescing never rebinds pointers.
When no value/control consumer needs a fresh canonical owner, terminal
transport/deletion/assignment performs one liveness/dead sweep, consumes staged retained
rows against the exact checked original CFG/profile, and materializes once at
the end. A bounded surviving-read census over the same sealed access rows
allows independently quiet/dead owned writers to retire their ordinary reads
once and wake affected producers. Zero means no remaining read in that staged
census, not absence in the original graph. Metadata, observations, edge/boundary
roots and incomplete/pinned protection remain permanent. Complete component/
status, quiet/error, ownership and lifetime checks still authorize every removal.
`neededwithout(operation,domain)` excludes only that active row's own ordinary
old-value read. A per-domain ordinary-reader XOR identifies the single-reader
case; count-one and count-zero transitions wake affected writers. Permanent
roots never cancel, and invalid/stale/refused queries remain needed. This
supports a stranded read/modify/write row after its downstream reader retires
without rerunning liveness or weakening its all-output/quietness proof.
The census's existing `build` accepts an optional borrowed function mask only
on its first construction. Cleanup builds that mask from allowed frames and
applies it after the census reaches its persistent receiving slot. Every row
still contributes its ordinary read/XOR and permanent roots; only initial queue
admission and later writer wakeups are scoped. Nonzero mask entries include
zero-local and zero-domain functions, preserving unreachable effectful candidates.
Initial candidates keep global operation order. Excluded rows use queued state
`-1`, distinct from retired and from a dequeued row eligible for a wakeup.
Mask storage is charged, with two additional logical work units per operation
for scoped admission; these fees are not CPU instruction or access counts.
No mask reference or new owner field survives construction. An explicit scope
after publication refuses rather than silently reporting an unapplied scope.
The census prepays a conservative bound for retirement and wakeup work/storage;
that debit is not a report of completed visits. It adds no dataflow solver.
The original CFG remains a conservative supergraph of quiet deletions.
The full `all` revisit schedule is unchanged; no fixed-point dead elimination
is promised. Tracking actual materialization ensures initial-only deletions
also reach the checked final output. No liveness cache or second solver is added.
Higher-demand panels can still require scalar production and repeated canonical
materialization, and may refuse under the ordinary allowance. The post-link
consumer neither increases that allowance nor silently retries a smaller panel.
Selecting `dead assign` or `dead copies assign` is explicit and does not waive a real returned-root,
binding, reference, callback or resource obligation encountered by those edits.
Structural branch candidates consume complete canonical purity in addition to
normal successor shape: a value/status output, UNLINK or another compound
effect is retained even when its control target is next. Prefix-free quiet
chains cache their endpoints; aliases/cycles do not imply progress. Conditional
inversion uses the existing signed-integer relation contract only when the
original taken target becomes the same physical next instruction. Metadata
prefixes and independently labelled entries protect the removed branch. Labels,
source/clause records and inline ranges stay in place; this pass does not
schedule blocks. Physical executable observers keep their existing boundary.

Component coalescing uses move-sensitive matching-component interference from
the same sealed access/liveness owner. A pure complete field transport can
equalize versions that remain live together after the move. Every original
member pair of a proposed physical family must pass all represented component
and status def/live and entry-live checks; only that move's equal source
component is excluded. Other fields, metadata/permanent roots, real lifetime
effects, return/window/binding/resource pins and ordered prefixes retain their
duties. Ordinary canonical incoming reads precede writes; an unqualified fused
prefix/selected address supplies no such shortcut. Non-definite arithmetic
writes preserve old temporaries on ignored failures, so a scalar type or
normal-path assignment never licenses their removal. Sparse writer incidences,
pair caches and final renaming debit the same request, and no partial family
escapes on refusal. Families connect only through actual transports; packing
arbitrary unrelated cells by disjoint component demand remains deferred.
The existing observer reports the rejected component and
source writer/entry cause without producing another fact.
The shared component census and retained access rows use the same complete
direct write/clear coverage, including separately described failure writes.
Typed known observations use their published flag contract; a complete FIELD
transport with no independent status duty does not read or write unrelated
flags. Whole COPY, RET, signal payload, binding and invocation surfaces retain
their broad status/lifetime envelopes. Native may-effects remain available for
alias/resource reasoning; they are not extra writes or flag observations of an
already isolated scalar field.

The selected prepared-stream transport consumer removes whole argument/result
COPY staging, count/status setup and the window reset. Structural layout also
removes the two immediate-successor jumps and compatible typed commits. The
terminal-output block placement remains an admitted layout cost, alongside
five typed scalar commits and a larger frame than the independent in-place
target. Real ignored-failure old values remain represented; retention alone
does not establish an ABI requirement. Preparation remains
substantial and is accounted separately; the bounded code/runtime result is
not general optimizer throughput or default-replacement qualification.
Catalogue accesses use original operand ordinals. Diagnostic TRACE records
contribute no value references or metadata observations to these proofs.

The same generic access/liveness solver tracks demanded canonical components
of independently owned scalar cells. Its coarse whole-cell domain remains for
whole-COPY coalescing, pointer views, status fallbacks and existing consumers.
Metadata pins, uncertain cells and staged mnemonic changes retain that coarse
model. A component kill requires complete write/clear coverage, intrinsic commit
on every retained continuation and the edit's independent effect/resource proof;
a may-write never supplies a kill. Dead transport
checks only its actual written/cleared components. Complete canonical FIELD
writers with no separate flag rule use that precise projection; setter/unknown
flag effects also require the coarse domain to be dead. Canonical ATTRIBUTES
denotes VM status, independently from child-count/native ownership components.
No scalar type proves an unrelated field absent. Per-frame component maps and
their domain IDs are cleared at every liveness construction. Their bounded
storage/reset inventory and peak access vectors are prepaid, and domain/vector
construction and duplicate-search frontiers debit the existing access owner.

Return COPY/resource uncertainty still pins the physical cell for assignment,
motion and whole-COPY coalescing. If that return pin was applied to an already
isolated scalar, it retains only component-dead eligibility. Ordinary ownership,
metadata and binding pins clear that eligibility and repeated return pins cannot
restore it. Such a cell permits deletion only of a complete canonical FIELD
write with no separate flag rule, no reference/native-payload/child-count write
or clear, whole-operation discardability, and every affected component dead. Missing
or blocked component maps keep the instruction; they never fall back to coarse
whole-cell deletion. The actual return and its complete COPY/native-resource
duties remain unchanged. This does not manufacture a stronger point-resource
or entry-lifetime fact.

An unknown inherited signal destination outside the current function is a
boundary sink, rather than an unknown local jump. `edge.outwardboundary()`
identifies the checked terminal/unwind/async shape without certifying its cold
actions or operand effects. After metadata and ownership pins, cleanup supplies
the existing generic boundary observation summary only when every zero-target
exit at that source has this outward shape. Actual local handler and resumption
successors remain in the CFG; unresolved local or callback-policy destinations
remain pinned. The point-flow adapter preserves that local-control pin even
when it supplies a separate boundary observation union. No entry-default policy
or foreign destination is inferred to obtain this precision.

Canonical normal component projections apply each physical write once.
Complete clear/transport/literal/definition coverage is removed from the generic
normal MAY mask; only uncovered components retain that placeholder. Precise
flag-read and derivation captures likewise replace generic definitions on their
covered target components. Whole-reset dispatch uses the original masks before
residual subtraction. Real clear actions, separately described failure writes,
flags, callbacks and before-write captures retain their order and duties.
Incomplete write inventories keep their unknown fallback. This prevents a
placeholder unknown write from poisoning an alias before the actual known copy.

Private numeric-context atoms are separate from addressable r/g/a VALUE cells.
Typed context events target the current function's context slot, so object
alias fanout cannot originate from or target that slot. Ownership classification
is retained once per exact checked storage coordinate, charged at registration;
hot alias/support scans read this immutable scalar instead of repeatedly asking
the module's ownership index. Internal read-only getter calls use an explicit
method-local borrowed receiver: bootstrap inlining must not materialize the
complete analysis for a scalar table read. Inspect that representative RXAS;
required program value copies remain unchanged. Owner replacement invalidates
the analysis.

A foreign procedure's absent a1+ entries are namespace templates. Value support
starts with the current function, globals, nonowned r atoms and an all-support
fallback for an unknown frame. Current-function active/base/entry mappings and
explicit coordinates restore concrete imports, including foreign owned bases
and formals; unrelated static maps from other functions are not imports. Both
known borrowed and unresolved writes use this same closure. Within one typed
object action, bindings stay fixed and writes add only supported or concretely
selected storage, so its component loop reuses one transient support vector.
Standalone writes compute fresh support. No per-state cache or serialized proof
is introduced.

Arena transfers retain one owner and full descriptor equality. The existing
join memo uses an exact ordered pair of canonical arena IDs, distinct from
semantic value IDs. The alias-write memo uses the complete ordered five-tuple
`(oldid,incomingid,root,writer,definite)`; its old/incoming roles are not
interchangeable. Hashes only choose candidates,
all key fields are checked, and only successful nonzero results are retained.
Both tables retire with their arena and charge lookup, growth and retained rows
against the existing analysis allowance; a miss pays the original construction.
Scalar arena-row reads and exact operand comparison use lexical borrowed
receivers, avoiding bootstrap-generated copies of the full descriptor for each
getter. These reads finish before interning may grow the arena. Owned alias and
literal results still copy their payloads; merge order and conservative work
debits remain unchanged.

State merge preserves a sealed left handle until an existing setter changes a
binding/lifetime/capacity or explicit coordinate. An absorbed meet therefore
reuses its immutable checkpoint; the first real write still detaches all mutable
arrays. An implicit default does not erase explicit membership, and existing
snapshot retention protects predecessor and sibling states. No additional
solver, weaker equality or changed request default follows from this reuse.

Register admission and exact lookup use one analysis-owned, append-ordered
index per function. The index preserves original global coordinate IDs,
shared global backing and every custom, window and handler admission; it
works while the catalogue is being built as well as after sealing. Its vectors
and construction work are charged once, without adding indexes to point states
or reducing the existing conservative public lookup fees.

Point states borrow one frozen register/storage catalogue. Binding and lifetime
backgrounds independently preserve full operational entries, scoped entries,
shared globals or unknown cold ingress. Sorted rows retain only control
deviations, explicit value coordinates and nonzero invalidation words, keyed by
the original global IDs. Unrelated namespace coordinates do not allocate point
payload rows. A merge meets the backgrounds and combines deviation keys through
the original getters; distinct backgrounds do not themselves erase supported
facts. Explicit value membership survives even when its descriptor equals an
entry default, and omitted projected coordinates remain unknown. Search,
movement, resize scratch and retained-byte charges follow the represented rows;
the shared catalogue is charged once. The existing observer keeps diagnostic
inspection separate from the producer's work allowance.

## Structural performance advisories

The build-only `llrxaswarn_bytecode` command uses the existing shared
UTF8/comment lexer and original token spans. A bounded newline/token-shape
recognizer supplies advisories, not syntax admission: both syntax and assembly
validity remain `not_checked`. No LR parse, physical records, AST, target model,
CFG, optimizer, observer or proof is constructed.
`PW001` flags selected full-value copy shapes in lexical backward-BR intervals;
`PW002` flags known slice-API function references, without asserting executed
calls or actual VALUE captures; `PW003` reports named literal extents and
multiple static references, without claiming repeated allocation. The S
threshold is raw quoted source spelling, including quotes/escapes, with unknown
decoded size; paired-hex B size is arithmetic from the shared lexical token.

Existing source preparation checks UTF8 and masks comments without changing
byte positions. A borrowed shared scanner supplies one owned token snapshot,
without the request layer token recopy. The advisory census uses referenced
source/token owners and bounded slices for selected small names. It retains
only sparse events, scalar extents, positions and small name indexes. Ignored
metadata is not represented by per-record arrays, decoded or materialized.
Only displayed source filenames use the existing bounded quote decoder.
A prefix-difference census avoids an edge-by-copy product. `max-records` counts
nonempty logical records/leading labels, not lexer tokens. Lexical allowances
and scanner visits stay separate; neither is a CPU/RSS bound. Unrecognized
shapes and skipped directives are counted. No public borrowed view, new
correctness parser or solver is introduced.

Default stable JSONL, equivalent human output and structured option/rule/schema
help state `analysis=structural`, `proof=not_requested`, explicit unknown
cost/safety and source-coordinate association. Scan completion is distinct from
warning-output truncation; failures never claim a complete scan. The shared
lexer has no public settled work/byte ledger, so those summary fields are null.
The [user guide](user-guide.md#inspect-rxas-performance-shapes-without-optimization)
owns runnable checkout commands, the three predicates, schemas, options and
intentional lexical misses. No warning supplies transformation permission or
validity proof, and this tool does not alter generation workers or their routing.

## Focused proof observer

The shared observer is locally qualified independently of inliner completion.
Its generic objects, strict keys, passive snapshots, bounds and subproof contract belong to the
[IR guide](ir-design.md#passive-graph-and-proof-observation-implementation-contract).
The target package supplies adapters to existing facts and decisions; it adds no
solver, executable certificate, VM instruction or frontend policy.

Shared cleanup accepts an optional borrowed session and causal parent.
Existing callers and defaults are unchanged. Each fresh target flow and generic
liveness owner attaches the session before its first evaluation, tagged with
its expansion/cleanup scope. Target flow reports existing solve/freeze/query
work, proof/cache outcomes and owning comparison/requeue causes. Cleanup reports
its actual first rejected or accepted gate without asking another proof.
Materialization counters report the actual copy debit and supplied payload-byte
envelope. Merge, transfer and arena intern/join work deltas are labelled
inclusive because they can contain each other; completed-exit totals omit an
operation's refused partial cost. Arena join counts cover distinct-ID requests;
equal IDs return without a join. Eight fixed caller tags split the same join
calls, hits, completed misses and inclusive work, with a legacy/other default.
Successful miss counters also distinguish result-ID equality with the ordered
left or right input from a result equal to neither; they ask no descriptor
comparison and establish no associative merge rule. All keys are formatted
only when observation is enabled and share its existing finite bounds.
Transfer call/work partitions identify canonical input opcodes and fixed edge
role, phase and boundary categories. They reuse existing readonly producer data
under that observation guard, with bounded other buckets and no signal-name or
boundary-identity keys. Completed partitions reconcile with completed aggregate
totals; refused partial work is separate. These inclusive views overlap helper
and arena work and must not be summed.
Deferred certificate work is added to the same owner's `work` and `freeze`
partitions when performed. Core `query` and `postsolve.query` are residual query
work excluding that certificate delta; individual `proof.*.inclusive` counters
still include nested construction. Query completion/accounting inspection settles
the residual, so prepare + solve + freeze + query reconciles with reported work.
The initial convergence event describes point settlement rather than promising
that optional certificates have already been requested.
First-cause counters use `first.<analysis>.<active|base|slot|writer>.*`.
Attachment reserves these fixed scalar rows; `first.<analysis>.ready=1` means
all rows were admitted, and a family's `complete=1` means its first actual
witness is present even if event history was evicted. Missing readiness or
completion is unavailable evidence. Binding witnesses retain stage, pass,
block, operation, edge, register, old/new IDs and a fixed producer-reason code.
Function/bank/index coordinates name that global analysis register without a
proof query; bank codes are r/g/a/context/other (1–5), or zero if unresolved.
Writer witnesses retain the actual unresolved target, incoming descriptor,
opcode/action/reference/domain and source IDs; `opcode.known` distinguishes an
instruction opcode from a metadata record. They cover the interpreted value and
status action write sites, not direct helper or cold/ABI writes. Binding
coverage is the setters, exchange and clobber mutations, not snapshot imports
or comparisons. Reference-kind codes are
explicit/window/address/metadata/other (1–5), and anchor codes are
active/base/entry/slot/symbolic/other (1–6). Reason codes 1–4 name the state
active/base/slot setters and exchange; 5 is merge; 6–11 are ordinary
link/unlink, unproved binding, unknown action, unrecognized action and incomplete
binding premises; 12 is callback frame uncertainty; 13–15 are incomplete cold
regions and cold unlink/binding resolution; 16 is generic binding clobber;
17–18 are value and status writes. These are diagnostic categories. A first
loss and first writer on different registers establish no causal connection.
`max.index` is bytes, `max.cells` is explicit
rows and a sealed state's `max.copy` can be one until its first mutation detaches
the mutable arrays. None of these counters changes producer charging.

`analysis.observestate(operation,after=0)` records a `state.geometry` snapshot
only for an already completed, unchanged owner with an attached observer and a
retained checkpoint. It returns an ordinary observer event handle, or zero when
unavailable. The event reports `namespace.registers`, `control.registers`,
`control.stores`, `payload.bytes` and `index.bytes`; namespace extent and actual
packed rows are distinct. This inspection borrows the frozen checkpoint without
running analysis, detaching a state or charging producer work. Its event and
integer fields remain subject to the session's existing observation bounds.

API consumers construct the typed focus/session described by the IR guide and
inspect owned bounded snapshots after the ordinary request, including refusal
or failure. Inspection preserves result/output and optional-cleanup rollback;
subproof expansion never invokes a producer query. Scope matching is a strict
textual prefix. RXAS origins provide a source name and zero-based byte offset,
not a line: adapters record `source.offset` and mark the line unavailable. Use
operation/source focus for these records; line focus applies only to producers
that already know a line. Legacy inliner CLI switches/output are part of the
stopped research integration, not a shared baseline CLI promise. Incomplete or
expired input evidence cannot prove unchanged recursion. A legitimate changing
fixed point, a cache hit and an effective recursion guard remain distinct from
an unguarded complete-input cycle witness.

Observe results and costs at unchanged normal allowances before using the
trace to select a repair. Source/site, query coordinates and storage identities
remain distinct; an arena handle is not a semantic value ID. Metered getters or
additional equality/proof traversals are not observer reads. Temporary diagnostic
output is inspected and deleted, never retained as a trace archive in Git.

## Maintained checks and current boundary

Independent shared-target controls live under
`research/level-l/toolchain/tests/`; they exercise APIs without requiring a
successful inliner outcome:

| Owner controls | Contract boundary |
|---|---|
| `target-flow.crexx` | Components/individual flags, binding/lifetime/resource distinctions, supported unknown writes, immutable checkpoints, projected omissions, definite-write/merge and copied-owner lifetime. A proof result is not a general precision or speed guarantee. |
| `target-summary.crexx`, `target-context-restoration.crexx` | Direct/transitive conservative summaries and zero/one-field structural restoration; precise and structural modes do not grant each other's certificates. |
| `foundation-normalize.crexx`, `target-scope-flow.crexx`, `target-signal-cfg.crexx` | Dirty-entry and physical-observer boundaries, exact scoped ownership and real handler/control alternatives. |
| `target-draft-budget.crexx`, `target-cold-metadata.crexx` | Checked publication, resource/error atomicity and executable metadata relocation/ownership. |
| `target-proof-observer.crexx` | Passive observation with equal initial cache state and unchanged normal work/bytes; completed counters and history loss remain distinct. |

`langtools/tests/library/ts_llrxas.crexx` supplies independent target examples,
live-frame reduction, inclusive interference, resets/origins, windows, TRACE
locations, unknown signals, loops, corrupted assignments and atomic refusal.
The native `tests/test_rxop_metadata.c` remains the owner of metadata alignment,
component and signal checks. The maintained native flow fixtures, including
`storage_identity_flow.rxas`, `signal_contract_runtime.rxas`,
`successful_guard_flow.rxas` and `swap_round_trip_flow.rxas`, retain their native
ownership and are the crosswalk for shared contracts.

The initial allocator deliberately retains conservative execution profiles for
complex ownership and exceptional control. This is a reusable target facility,
not a claim that all C/B/G compiler paths have optimal frames or that full
compiler, platform, delivery or performance qualification is complete.
