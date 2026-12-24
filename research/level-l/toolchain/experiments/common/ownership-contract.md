# Bounded ownership crossover kernel

This opt-in experiment implements RPERF-STEP02 in the existing
[toolchain plan](../../PLAN.md). It isolates the finite closure from
`ownershipfact.rootnode` and `rootinventory` in the retained semantic owner,
`research/level-l/toolchain/lib/rxfnsl/target/lltargettransfer.crexx`. The
experiment is a numeric projection with independently written expected cells,
not a second target decoder, general ownership API or production repair.

## Request and phases

Both `native/ownership-kernel.c` and `rexx/ownership-kernel.crexx` accept:

```
--size 32 --case feedback --algorithm worklist --index linear --counts 1 --timers 1 --iterations 1
```

`size` is 8..4096. `feedback` requires a multiple of eight; `forward` and
`reverse` accept every size. Algorithms are `sweep` and `worklist`, indexing
is `linear` or `dense`, counts and timers are 0 or 1, and iterations is 1..4096.
Defaults are size32, forward, sweep, linear, counts1, timers1, iterations1.
Each iteration constructs a fresh owner, performs and checks the complete
request, then releases that owner. Invalid options refuse with exit2.

With timers1, separate clocks cover root census/seeds, edge/task construction, worklist
dependency/queue preparation, closure, explicit snapshot cell copying, oracle
and snapshot-independence checking, and owner cleanup. `total.us` includes the
first six phases plus their call/timer gaps; cleanup is separate. Input option
parsing, construction of the small owner carrier, result formatting and output
are outside those clocks. The census includes numeric root/state/map storage;
edge construction includes endpoint lookup and task storage; worklist preparation
includes adjacency and queue storage. Sweep does not construct unused dependency
storage. Neither implementation pays the full production profile, reference,
catalogue, action, call-summary or source decoding costs.

Inner phase, total and cleanup time fields are per-owner means over `iterations`. Native clocks accumulate
`CLOCK_MONOTONIC` nanoseconds before converting to microseconds. Rexx uses the
existing `time('us')` wall-clock interface with midnight wrap correction and
accumulates microseconds. Single native cells may be below useful resolution;
batch fresh owners before comparing them, and retain quantization and noise
limits. Timed comparisons use counts0; a matching counts1 request establishes
work evidence, and a counts1 timing arm can quantify counter overhead. Counts0
keeps the same graph, scheduling, checked answers, snapshots and digest while
omitting event-counter increments. It still executes counter-enabled branches.

Timers0 suppresses every per-owner clock read through a wrapper returning0;
all inner phase, total and cleanup fields then equal0. It retains all owner
preparation, algorithms, counters, oracle, snapshot and cleanup operations,
including the inexpensive disabled-wrapper calls and numeric aggregation. No
inner timer value is inferred from this arm. The separate `batch.wall.us` is
always measured with only one clock read before and one after the fresh-owner
loop; it is a total for the whole batch, not a per-owner mean. Divide it by
iterations when comparing per-owner inclusive cost. Native uses its monotonic
nanosecond clock and Rexx its microsecond wall clock with midnight correction.

The batch interval includes fresh-owner carrier construction/reset, numeric
storage preparation, all solver/oracle/snapshot work, cleanup, per-owner timer
and counter branches, driver aggregation and the final owner's metadata report
formatting once. Formatting the final timing/driver suffix and actual output
happen after the final batch clock read; argument parsing is also outside.
Consequently this is an inclusive experiment-driver measurement, not a pure
closure timer. Use counts0/timers0 for the end-to-end comparison and retain a
matching counts1 arm for correctness/work evidence. Timers1 phase results are
attribution diagnostics: clock-call cost and clock gaps can materially bias
small cells, so they do not establish a solver or language ratio. A batched
wall measurement amortizes its two clock reads and single metadata-formatting
cost without skipping any independently checked owner.

## Array and packed representation controls

The ordinary `ownership-kernel.rxbin` remains the default array representation.
The opt-in `ownership-kernel-packed.rxbin` is generated at build time by
`prepare-ownership-packed.cmake` from the same maintained
`rexx/ownership-kernel.crexx` algorithm, fixtures, scheduling, counters and oracle.
There is no second maintained closure implementation. Choose the image before
execution; both accept the same request arguments. Reports identify
`storage=arrays` or `storage=packed`; the packed report also gives the native
integer item width. This is a representation experiment, not a public schema or
production storage API.

The generator admits exactly fourteen numeric storage attributes: `_bank`,
`_index`, `_owned`, `_state`, `_map`, `_snapshot`, `_kind`, `_destination`,
`_source`, `_head`, `_deptask`, `_depnext`, `_queue`, and `_pending`. It changes
their declarations to owner-local binaries and emits direct
`<packed..int>(logical_index)` reads/writes, lowered by the existing compiler
to checked `PGETI`/`PSETI`. Existing helper/method calls are retained equally in
both variants. There is no per-access representation switch, new accessor call,
VALUE binary parameter or whole-buffer copy. The deliberate snapshot still
copies every logical cell to an independent buffer before mutating source I1.
Generated source identifies its maintained source hash and belongs only in the
build tree. Unknown numeric arrays, nested/non-scalar indexes, unsupported
lvalues, bare selected-field uses, nonpositive decimal literal logical indexes and
residual indexed attributes refuse generation; future storage syntax
requires an explicit generator review.

Each binary is resized once before its phase's first access, using `BRESIZE`
and `<sizeof..int>` bytes per item. `PSETI` never resizes. The VM's resize
zero-fills growth, and all existing explicit initialization loops remain to
preserve the matched work. Append-only task/dependency rows are written in full
before reading; head/map/queue/pending sentinel cells retain explicit zero
initialization. No unused capacity is read. Every buffer reserves one extra
zero-filled, unread item0, allowing one-based logical IDs to be packed item indexes directly
without per-access subtraction. Root IDs and task IDs start1, flattened facet
cells are1..5R, dense-map slots start1, circular queue indexes are1..T, and
linked dependencies are accessed only while their ID is positive. Source-array
index0 would mean cardinality; the generated packed image does not implement
that surface and rejects zero/negative decimal literal logical accesses. The positive
internal-ID invariant is part of this frozen fixture's contract, not a general
array-to-binary lowering proof. The added requested logical capacity is at most fourteen host
integer items per owner; VM allocation rounding can make the physical capacity
increase larger.

| Phase | Attributes | Allocated items per attribute |
|---|---|---:|
| Census | bank, index, owned | R+1 |
| Census | state | 5R+1 |
| Census, dense only | map | 3N+1 |
| Edge construction | kind, destination, source | 4R+1 |
| Dependencies, worklist only | head | 5R+1 |
| Dependencies, worklist only | deptask, depnext | 16R+17 |
| Dependencies, worklist only | queue, pending | T+1 |
| Snapshot | snapshot | 5R+1 |

Here N is size, R is N for a chain or N+1 for feedback, and T is actual task
count. Chains have T=3N-2 and D=4N-2 dependency arcs. Feedback has
T=17N/8+1 and D=8N+3: three seven-read alias tasks per block, two normalization
reads per root, one exposed-identity read, three reads for each of seven owned
roots per block, and six transport reads per block. Thus T<4R and D<16R+16.
Pending dedup bounds live queue entries by T. At N4096, every item count and
byte product is safely representable; with eight-byte host integers the largest
individual buffer is `(16*4097+17)*8 = 524552` bytes. These are capacity bounds,
not measured allocation totals or a claim of identical native representation:
C still uses C int slots and Task structs, whereas packed Rexx uses exact VM
rxinteger width and checked item access.

`ownership-packed-bounds.crexx` is a separate, untimed control. It checks valid
first/last items, negative and one-past-end reads/writes, partial final-item
reads/writes, preservation of the read destination and all bytes on refusal,
and owned snapshot independence. It does not add preflight work to either
benchmark image. Initial comparisons reuse reverse256 and feedback64; a selected
worklist ladder may use 256/1024/4096 with the same oracle. Large linear census
and unchanged sweep cells retain their known quadratic cost and are selected
only when that cost is the intended variable. Process startup is measured
separately from the already defined in-process batch interval.

## Stable attribute-link control

The additional generated `ownership-kernel-borrowed.rxbin` is an explicit
`LINK_REUSE=ON` flavor of the same packed generator. Undefined/OFF preserves
ordinary packed output. Its report identifies `storage=packed-borrowed`.
The input algorithm, source helper signatures/call sites, facts, counters,
oracle and snapshot remain the same. Every borrow setup and cleanup instruction stays in
the existing inclusive measurements. This is an existing-ISA source control;
no compiler, VM or public-instruction change is part of it.

The checked source witness is `rexx/ownership-link-witness.crexx`, with the
independent handwritten target `ownership-link-witness.expected.rxas`. It
requires four reads to sum28, early return7, continued path14, a caught bounds
failure to leave the destination91 and owner7, and boxed-reference override
replacement/restoration to produce7/9/7. Its override target is independent
live caller storage referenced through `zz_override`, not a binary VALUE assignment
into the original attribute, while `readtimes` still borrows the selected buffer
into a register (`REFLINK` or `ATTRLINK`) for the loop window. All
normal, early-return and local bounds-handler exits explicitly UNLINK. Writing99
to restored local backing after the handler must leave the owner's7 unchanged.
Authored assembler LINK does not acquire general compiler lexical/handler
cleanup automatically; the witness's cleanup is explicit.

The borrowed flavor creates local binary aliases with `assembler link` and
replaces only packed buffer operands inside the following windows. One
acquisition surrounds repeated accesses and explicit UNLINK ends each window.
Six approved groups use seven lexical windows because map initialization stays
inside its existing dense-only guard:

| Window | Borrowed buffers | End boundary |
|---|---|---|
| Root/state initialization | bank, index, owned, state | Before map initialization and the first lookup call |
| Dense-map initialization | map | Before leaving the dense guard |
| Dependency initialization | head, queue, pending | Before dependency-construction helper calls |
| Worklist pop loop | queue, pending | Before leaving the worklist branch |
| Changed-facet dependency traversal | deptask, depnext | Before leaving join's worklist branch |
| Snapshot copy loop | state, snapshot | Before its following clock boundary |
| Expected-cell/digest loop | snapshot | Before digest final checks and source mutation |

These windows have a live unchanged receiver and fixed buffer storage identity.
The pop loop crosses only the existing apply/join/enqueue closure; dependency
traversal crosses enqueue. Those known callees modify buffer contents in place,
with no resize, attribute rebind, escaped borrow or user callback. Content
changes through either alias remain immediately visible. The oracle's existing
cell/expected helpers do not change buffer identity. Initialization borrows end
before lookup/construction calls, and snapshot borrows end at their documented
boundaries. One-access at(), task decoding and all other accesses retain ordinary
packed lowering. This does not claim that all attribute links are removable.

Generation requires unique reviewed window anchors, exactly seven windows,
complete selected-operand replacement and only the named helper calls in each
window. A new return, signal/assembler effect, qualified or unreviewed call
inside a window refuses generation. The generator is deliberately specific to
this closed fixture; it is not a general lifetime or effect solver. All inserted
windows have a single lexical exit, so cleanup cannot be bypassed by a source
return in their admitted form. Existing packed range checks remain in place;
no handler or observation is removed. A first generated RXAS review must verify
borrow lifetime, preserved inner helper-call structure and the absence of
whole-buffer copy or MKREF before timing. A successful measurement may motivate a shared
compiler-owned cleanup/reuse rule under separately reviewed semantics; this
experiment does not itself install that rule.

Authored LINK also affects the current compiler's inlining selection: the
borrowed flavor retains the outer closure phase as a real call where ordinary
packed code inlines it into run. This extra phase-call boundary is an admitted,
explicitly co-varying compiler decision, not removed solver work or a source
algorithm change. Keep it in the inclusive comparison, verify the unchanged
inner solver calls separately, and disclose it when interpreting the control.
Do not force inlining or change compiler policy merely to make this experiment
appear more isolated.

## Five finite facets and directed equations

Each root has `(I,P,V,W,C)` in `0..2`: identity duty, reference payload,
reference-bearing values, COPY writes, and COPY-bearing values. Zero means
proved absence, one a direct duty, and two an unresolved duty. Every update is
a maximum and retains the previous target value. Array cells are ordered by
root, then I/P/V/W/C. Roots use numeric bank codes1(local),2(global),3(exposed),
and integer indices; only local roots are owned.

An alias edge is written `d -> s` and applies, in this order:

```
I_s := max(I_s,I_d)
P_s := max(P_s,P_d)
V_d := max(V_d,V_s,P_s)
W_s := max(W_s,W_d)
C_d := max(C_d,C_s,W_s)
```

Each root applies `V_i := max(V_i,P_i)` and `C_i := max(C_i,W_i)`.
An exposed root e then scans every root j, including ineligible roots. Only
owned j with `I_j > 0` apply, in order:

```
I_j := max(I_j,I_e)
P_j := max(P_j,P_e)
V_e := max(V_e,V_j)
W_j := max(W_j,W_e)
C_e := max(C_e,C_j)
```

A payload edge `s -> d` applies `P_d := max(P_d,V_s)`.
A COPY edge `s -> d` applies `W_d := max(W_d,C_s)`.
Alias direction is deliberately different from the value-transport edge notation.
No equation is replaced by undirected alias equivalence.

Production rootnode initializes every C to2 and unowned V to2; canonical prefix
clears can prove particular owned C0. This projection explicitly supplies those
clears for owned roots, except the chain seed. It retains unowned V/C2. It is a
frozen closure stress input, not a claim that all ordinary production locals
start clean.

## Frozen input families and independent answers

`forward` and `reverse` have N owned local roots, keys `(local,i-1)` for root i.
All cells initially0 except P1=1 and C1=2. For each i=1..N-1 there is a payload
edge i→i+1 and a COPY edge i→i+1. Forward stores each edge family in ascending
i; reverse stores it in descending i. The required final vectors are:

| Root | I | P | V | W | C |
|---|---:|---:|---:|---:|---:|
| 1 | 0 | 1 | 1 | 0 | 2 |
| 2..N | 0 | 1 | 1 | 2 | 2 |

`feedback` has N/8 blocks plus one shared exposed root e=N+1. For each block
base b=0,8,...,N-8, positions b+1..b+8 have local keys `(local,i-1)`, except
position b+7, whose borrowed key is `(global,b/8)`. Exposed e has key
`(exposed,0)`. Every cell starts0 except borrowed/e V=C=2, each block's I1=I7=1,
and e has I=2,P=1,W=1. Block subscripts below are relative to b:

| Family | Stored order |
|---|---|
| Alias d→s | 1→2, 4→5, 7→6 |
| Payload s→d | 2→3, e→3, 3→1 |
| COPY s→d | 3→4, e→4, 2→1 |

Blocks are stored in ascending b within each family. The required final vectors
are independently derived from the equations, not captured native/Rexx output:

| Block position | I | P | V | W | C |
|---|---:|---:|---:|---:|---:|
| 1,2 | 2 | 2 | 2 | 1 | 1 |
| 3 | 0 | 2 | 2 | 0 | 0 |
| 4,5 | 0 | 0 | 0 | 2 | 2 |
| 6 | 2 | 1 | 1 | 1 | 1 |
| 7 (borrowed) | 1 | 0 | 2 | 0 | 2 |
| 8 | 0 | 0 | 0 | 0 | 0 |
| e (shared exposed) | 2 | 1 | 2 | 1 | 2 |

Roots1/2 exercise alias direction plus payload feedback. Roots4/5 exercise COPY
direction without identity exposure. Root3's payload2 does not establish identity;
root8 remains disconnected and all0. The worklist's node-first initial order
lets e run before alias7→6 first changes I6. That alias initially changes only
I6: P7/W7 are0 and V7/C7 already2. Reconsidering e on I6 is therefore necessary;
V6/C6 cannot accidentally rescue an omitted identity dependency before the gate.

Every request compares every snapshot cell against the appropriate fixed vector.
It also compares a digest independently folded from the expected cells:
`h := (131*h + cell + 1) mod 1000000007`, initially h=0, in root/facet order.
The digest is a convenient cross-engine summary; it does not replace exact cell
comparison. After copying, source I1 is changed and snapshot I1 must retain the
independent expected value. No closure is run again after that mutation.

## Scheduling, indexing and counts

Sweep uses the production family order: all aliases; all root normalization and
exposed scans; all payload edges; all COPY edges. It repeats until a complete
unchanged sweep. C retains these scans and this scheduling as the close baseline.

Worklist tasks are the same grouped transfers: one per alias, one per root
(including its exposed scan), one per payload edge, and one per COPY edge. The
initial FIFO contains nodes first, then aliases, payloads and copies; this is an
explicit scheduling change. A pending bit deduplicates queued tasks. Pop clears
that bit before applying the task, allowing within-task dependencies to requeue
it. Dependents are stored as prepended numeric adjacency arcs in identical
construction order in both implementations. Static read dependencies are:

| Task | Cells whose increase schedules it |
|---|---|
| Alias d→s | I_d, P_d, P_s, V_s, W_d, W_s, C_s |
| Ordinary node i | P_i, W_i |
| Exposed node e | P_e, W_e, I_e, plus I_j,V_j,C_j for every owned j |
| Payload s→d | V_s |
| COPY s→d | C_s |

An exposed transfer keeps the full root scan; the worklist does not silently
replace it with a new ownership index. Root lookup is another independent
dimension. Linear compares bank/index keys in insertion order, both during
the initial census and each edge endpoint lookup. Its census has exactly
R(R-1)/2 key probes. Dense uses the bounded bank/index universe to allocate a
3N-slot direct map and pays one map read per lookup; its map allocation and
zeroing belong to census. Both preserve insertion IDs, seeds, edges and closure.
Dense's bounded numeric universe is an experimental alternative, not a proposed
drop-in rootnode implementation for arbitrary production keys.

`root.probes.census`, `root.probes.edges`, `root.lookups` and `root.creates`
separate discovery from endpoint resolution. `*.applications` count one grouped
transfer, not individual maximum operations. `exposed.probes` counts every j
tested, including skipped roots; `facet.changes` counts actual strict increases;
`sweeps` counts full passes including the final unchanged pass. Queue pushes,
pops, deduplicated enqueue attempts and dependency visits are separate counts.
`snapshot.cells` counts copied cells. Counts are for the last fresh owner and
are deterministic for a fixed request; they are not multiplied by iterations.
`dependencies`, roots, tasks and edge counts are structural sizes even with
counts0. `failures` is the last owner's failure count and `batch.failures` sums
all iterations. Any batch failure is a failing process result.

At most10R strict facet increases are possible. Sweep needs at most10R+1 passes;
each pass pays A+R+P+C transfer applications plus X*R exposed probes. Worklist
enqueue attempts are bounded by the initial tasks plus dependency fanout over
those increases. Queue storage is bounded by task count because of pending
deduplication. Dependency preparation includes owned-root scanning for each
exposed root; the kernel has exactly one exposed root in feedback. Repeated
exposed-node tasks retain their R-root scan. These bounds do not establish
overall linearity when roots, edges or exposed scans vary together.

Native uses C int arrays and an array of Task structs; Rexx uses checked typed
numeric arrays and method calls on one mutable owner. Rexx passes only scalar
arguments to helpers; the deliberate snapshot is an explicit cell copy. The
representation and checked-access costs are part of this kernel comparison;
they are not an exact port of production string-bank/reference construction.

## Upstream algorithm reference and limits

The reference is the dependency/change-propagation principle in the installed
LLVM/MLIR23.1.6 `mlir/Analysis/DataFlowFramework.h`: `WorkItem`, `enqueue`,
`propagateIfChanged`, `AnalysisState::onUpdate` and recorded dependents. See the
installed version of that header and the
[official MLIR dataflow explanation](https://mlir.llvm.org/docs/Tutorials/DataFlowAnalysis/).
Installed23.1.6 `enqueue` pushes a `std::queue` unconditionally. Pending-bit
deduplication here is an independently selected scheduler detail, not a claim
of identical MLIR scheduling. No LLVM code is copied and no LLVM dependency is
introduced. All five facets, transfer equations and exposure duties remain
CREXX's existing ownership contract.

This kernel isolates algorithm and representation costs. It supplies neither
production integration nor a compiler speedup, hosted result, provider viability
or broad language/runtime qualification. In particular, a negligible closure
in a production fixture does not justify integrating a faster synthetic closure;
construction and demand costs must be assessed separately under the plan.

## Actual construction bridge

The current STEP02 increment observes the existing canonical target owner rather
than constructing another ownership algorithm. `ownership-real.crexx.in` is the
one maintained fixture, oracle and public-query driver.
`prepare-ownership-real.cmake` emits plain and diagnostic consumers and a private
`lltargettransfer` image from the exact reviewed owning source. Its source hash,
class/method boundaries, replacement multiplicities and five driver marker regions
fail closed. Ordinary production sources, APIs and default behavior are unchanged.
The products must use separate matching transfer imports/link closures.

The authored coalescing diamond is the `choose` procedure from the maintained
postlink coalescing fixture; this bridge does not run cleanup or claim its final
coalesced RXAS. Scalar and MKREF leaves retain the maintained ownership-reuse
fixture's NULL, 32 scalar assignments and selected return. One additional small
leaf has four NULLs, `MKREF r0,r3; LINK r1,r0; COPY r2,r1; RET0`. It qualifies
nonempty edge capture without adding a case matrix. The default/caller procedures
are authored through the same target draft. Each owner receives one canonical
profile and one cold `ownedtreeeffects` receipt. Passive accounting confirms that
no status/query prepared that receipt before its timed first status request.
Two complete verification/query passes reuse the prepared fact; they never
rebuild it. These passes include independent checks and ledger formatting, not
just the production consumer's sparse fact demands.

Census order is a0, then r0 through the owned local extent. Independent final
I/P/V/W/C rows are:

| Shape | a0 | r0 | r1 | r2 | r3 |
|---|---|---|---|---|---|
| coalescing | 00000 | 00002 | 00002 | 00002 | absent |
| scalar | 00000 | 00000 | 00002 | 00002 | absent |
| MKREF | 00000 | 11122 | 01122 | 00002 | absent |
| linked-copy | 00000 | 01122 | 00102 | 01122 | 11122 |

Coalescing/scalar preclosure rows are already final. MKREF seeds are r0=11020
and r1=01022. Linked-copy seeds are a0=00000, r0=01020, r1=r2=00000, r3=11020. Its alias
(destination,source) row is (3,2); payload rows (4,3),(4,3), then COPY rows
(4,3),(4,3). These duplicates are required: COPY transports ALL components;
reference/attribute-count contribute payload edges and native-payload/attribute-count
contribute COPY edges. No edge is deduplicated. The linked-copy sweep has three
passes, 15 node, 3 alias, 6 payload and 6 COPY applications, and ten strict facet
increases. The MKREF sweep has two passes and three strict increases; the scalar and
coalescing inventories need one pass and no strict increase. Dirty C2 and the MKREF failure-write projection below are existing precision
limits, not semantic payload creation claims.

**Existing modelling gap: MKREF unknown failure-write amplification.** The semantic
hand expectation remains source identity retention plus the destination reference
descriptor; it does not require source payload ingress. The current catalogue
marks MKREF RXSC_UNKNOWN (`rxopsignals.h`), whose macro in `rxopmeta.c` expands to
all operands/all components. Canonical transfer construction emits ten component
failure-write actions for each of its two explicit operands: twenty extra may-write
actions, of which three per operand overlap the ownership/COPY component masks.
Rootinventory ignores their failure path for this may inventory and applies the
reference-create P1 rule to those writes, including the read-only referenced source;
COPY overlap also seeds W2 there. Its earlier NULL leaves source C0 before closure;
normalization then adds V1/C2. This source-derived projection explains the exact
rows without treating a captured result as the oracle or a required semantic duty.
The actual inventory action counter includes this amplification. Repairing that
production model is outside this observation increment; the named gap remains open.

The ordinary and diagnostic consumers emit the same deterministic public ledger:
status, reason, exact residual IDs, charged work/bytes, direct flags/bindings,
layout/observations/outward/return facts, and each known root's identity, payload,
retirement, isolation, COPY-free flag and reason. They independently check required
and absent root duties and a rejected out-of-range selector. Linked r1 has no
retirement duty but is not isolated because its original backing has binding
incidence. Comparing the entire ledger between products qualifies public parity;
no numeric digest replaces full-cell checks.

Only the diagnostic image adds receiver-local fields and passive accessors.
In-place increments preserve the original loops, equations, order, charge calls
and status/reason updates. Counters cover residual/inventory record visits,
reference/action visits, root lookups/probes/creates, rootref calls, appended
alias/payload/COPY rows, sweeps, each transfer family, exposed probes, strict facet
increases, return/outward reductions, rootcall visits, selector expansion probes,
packet words and final snapshot cells. No observer calls build/valid/status/charge
or another proof API. An unsupported packet dimension/classification marks observation unavailable
and leaves the ordinary closure/status/accounting path running unchanged. Passive
exports explicitly refuse incomplete/unavailable captures; the driver reports a
diagnostic failure. Allocation-fatal semantics are unchanged. New fields/calls and compiler choices can perturb emitted
code, so this is an instrumented observation arm, not production timing parity.

Seeds and ordered edges are captured once before the existing closure; all 5R
final facets are captured once before return/outward reduction. Both snapshots
are outside closure ticks. The captured request is immutable on the receiver.
Original bank/index labels and ordinals remain a sidecar. Packet relabeling uses
N=R, unique owned bank1 surrogate indices including a0, bank2 for other roots and
bank3 for the single exposed selector. This preserves equality and owned/exposed
classification; it does not model production string lookup/decoding cost.
The existing rxrperfownership artifact, imported through rperfownership, consumes
actual seeds/edges with its sweep/dense/counts mode, matching the production
alias, node, payload, COPY phase order. All seven node/edge/exposed/change/sweep
counters must equal the diagnostic receiver; native dependency/queue work is zero. The driver checks header,
provenance, dimensions and every cell against both the independent rows and the
original closure capture before accepting it. Export-mutation controls confirm
independent packet/final VALUE snapshots. Native parity covers only the five
facets and ordered edges; bindings/layout and the public certificate remain Rexx
owned. Native packet work is import/closure/export, not native target decoding.

Both drivers accept `--case coalescing|scalar|mkref|linked-copy`,
`--iterations 1..4096`, `--ticks 0|1`, and `--native 0|1`. Plain requires native0;
diagnostic defaults native1. CPU tick frequency is read once with TIME('TS')
before the batch. With ticks0, all inner CPU clock reads are suppressed. Driver
ticks separate draft/finalization, profile preparation, first lazy construction,
two warm verification/query passes including checks/formatting, diagnostic
export/oracle/native work, and the
separate synchronous native-call interval inside that projection phase. Receiver
ticks separate residual scanning, preclosure inventory, closure, postclosure
reduction and seed/final capture; they include counter and clock overhead. CPU
ticks are diagnostic and may be below resolution; they are not wall-time shares.
The single ordinary batch.wall.us interval surrounds fresh complete owner calls,
including return cleanup, checks, copies and diagnostic/report-string preparation,
but excludes final printing and the tick-frequency read. Runtime/image startup
precedes this clock. Plain versus diagnostic native0 measures observer overhead;
diagnostic native1 adds packet export/oracle/provider work. Report the scopes
separately and do not subtract noisy intervals into a claimed optimization gain.
