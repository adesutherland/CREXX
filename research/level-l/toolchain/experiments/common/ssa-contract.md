# Persistent SSA execution calibration

These opt-in RPERF-STEP01 controls call the native persistent solver in
`assembler/rxas_flow_ssa.c` and the retained Level L solver in
`research/level-l/toolchain/lib/rxfnsl/analysis/llirssa.crexx`. They introduce
no second solver, native product API or production algorithm change. The
authoritative scope and open acceptance remain in `../../PLAN.md`.

The approved batch extension adds the synchronous `llirssa.persistent.querybatch`
capability to that existing owner; its exact lifecycle is in the owning
[research IR design](../../langtools/doc/ir-design.md). Scalar query bodies and
the solver algorithms remain unchanged. The larger selected matched-chain
ladder is 16, 64, 256; this is still a bounded research increment.

## Synchronous query packet

A VALUE-captured `.binary` contains four host-native packed `.int` fields per
row: kind, state, key, domain; its stride is `4 * <sizeof..int>`. Kind 1 requests
storage for location key and domain zero. Kind 2 requests component domain >=1
from storage key >=0; zero is valid unknown storage. A negative component key
references an earlier kind-1 row by negative one-based ordinal. Each four-query
round therefore uses rows `storage(r0), storage(r1), component(-row0),
component(-row1)`, preserving the existing demand order. A component result ID
is never admitted as a storage-result reference.

The reply owns one packed `.int` per row, in order. Invalid length, kind,
reference, range/function/domain, stale owner or resource refusal yields no
partial reply. Empty success and refusal both have zero reply bytes; check the
owner status, never length alone. Entry/end exact-owner validation, frozen
inventory, same persistent identity and all per-row scalar guards remain;
there is no public lease or validation-disable flag. Packet length and negative
reference bounds are checked before packed access or negation, including the
most-negative integer. Existing resolvers, fees, cache/phi order and signal/
continuation handling remain shared.

Before allocation the owner charges `reserve(rows,rows * <sizeof..int>)` for
dispatch and owned export. This intentional extra cumulative work/byte fee is
separate from the unchanged solver counters and retained-cache no-growth oracle.
A preallocation refusal runs no resolver. In-flight refusal may retain a private
cache prefix but publishes no usable packet; the independent held owner remains
valid. Caller packet/result aliasing cannot mutate the VALUE-captured request,
and the owner retains no request bytes or returned borrow.

Both executables accept positional `SHAPE SIZE BATCHES REPEATS MODE TIMERS`.
The first four defaults remain `baseline5-state 1 1 1`. Sizes are bounded to
1..256; preserve the original 1/4/16 controls and first compare the selected
matched-chain 16, then 64/256. BATCHES creates independently fresh owners/caches;
REPEATS asks four queries per round in each already populated owner. Each round
queries storage r0, storage r1, integer component r0, integer component r1.
Rexx MODE is `scalar` (default) or `batch`; native also retains a separately
named `legacy` mode (its default). Choose explicit `scalar` or `batch` for a
matched boundary comparison. TIMERS is 0 or 1, default 1.

The independently authored semantic expectation is always BASE r0 for both
names and the integer constant 3 for both components. Every round contributes
four checked equalities to an observable digest, expected to equal
`4 * BATCHES * (REPEATS + 1)`. Each owner also verifies constant kind/payload,
first/repeated identity, all retained-row formulas, and zero repeat growth.
The answers are normalized across zero-based native ValueIds and one-based
Level L IDs; neither native output nor captured output supplies the oracle.

## Graphs and independent counts

`transfer-chain N`: ENTRY, LOAD(r0=3), N successive COPY(r1<-r0) checkpoints;
query the last checkpoint. `join-backedge N` adds HEAD with prefix/last-BACK
inputs and N single-input BACK joins forming an unchanged-alias cycle.
`baseline5-state 1` is the original ENTRY/LOAD/LINK/HEAD/BACK graph.

`matched-chain N` uses the transfer-chain graph plus COPY(r0<-r0) at LOAD in
both arms. This semantic identity makes r0 a mapped location in Level L and
exercises the same demanded history in both solvers, without changing either
solver or silently changing the original baseline. Its map-update count is
N+1; all other shapes have N maps. Every shape has one value update and two
locations. Each cache starts with 1024 buckets and doubles only when adding a
row beyond half capacity. Thus the smaller controls use 2048 total buckets;
join-backedge256 uses 4096. The controls independently check that threshold.

Counts below are **per owner**, after its first four queries. Repeated queries
add no rows. Every repeat round makes two storage and two value requests, all
hits. Misses equal newly retained cache rows. The programmes assert the
formulas directly; the native dynamic assertions run in its count build.

| Count | transfer-chain C / L | matched-chain C / L | join-backedge C / L |
|---|---|---|---|
| States | N+2 / N+2 | N+2 / N+2 | 2N+3 / 2N+3 |
| Storage versions | 2 / 2 | 2 / 2 | 4 / 4 |
| Value versions | 1 / 1 | 1 / 1 | N+2 / N+2 |
| Storage phis | 0 / 0 | 0 / 0 | 2 / 2 |
| Value phis | 0 / 0 | 0 / 0 | N+1 / N+1 |
| Storage cache rows/misses | N+3 / 2 | N+3 / N+3 | 3N+5 / 2N+4 |
| Value cache rows/misses | N+1 / N+1 | N+1 / N+1 | 2N+2 / 2N+2 |
| Storage requests | N+5 / 4 | N+5 / N+5 | 3N+13 / 2N+12 |
| Value requests | N+2 / N+2 | N+2 / N+2 | 2N+4 / 2N+4 |

Level L's frozen, untouched-location shortcut jumps r0 over TRANSFER states
to its nearest JOIN/ENTRY (`_sjoin`). The native resolver walks those parents.
Thus the current baseline retains eight native storage-cache rows and six
Level L rows. The retired fixed Python wrapper's equal-eight expectation was
stale against this optimization. The independent answers and phi counts agree.

Native components recurse through history; Level L components use an explicit
continuation array. Storage resolution remains recursive in both. Scalar Rexx
performs owner/index/schema/revision checks in query and publication plus
function/range guards. The unchanged native `kernel_query` legacy path checks
epoch before each private resolver call. The new native `scalar` comparator
checks epoch before and after every row and retains numeric/packet guards;
`batch` moves those checks to entry/end while preserving row guards. Native
function ownership is implicit in this one-procedure carrier, and domain1 maps
only to INTEGER. Rexx supports generic opaque positive domains and additionally
checks its frozen index and persistent identity. These remaining duties differ.

Both new modes capture a packet and allocate an owned reply. The C capture is
an explicit out-of-line malloc/memcpy boundary, preventing the optimizer from
erasing that corresponding duty. The scalar Rexx packet driver calls unchanged
public scalar methods, with no extra owner check on each positive result. The
native batch charges one dispatch work unit per row and separately counts
`bytes.export.cumulative` under a 64MiB export budget; Rexx charges those rows
and export bytes to its existing cumulative logical allowance. Native arena
capacity and Rexx logical bytes remain different accounting definitions.
Representation, canonicalization, intrinsic counters, continuation and boundary
work remain real costs even when `matched-chain` has matching request/hit/miss
counts. A ratio is specific to this kernel, never pure interpreter overhead or
a language-wide VM multiplier. Preserve the frozen pre-extension scalar images
when comparing against earlier results; the new driver includes packet duties.

## Preparation and use

Enable `CREXX_ENABLE_NATIVE_SSA_KERNEL_CONTROL` in an existing prepared ordinary
Release tree. The separate opt-in targets are:

```sh
cmake --build BUILD --target levell_native_ssa_kernel levell_native_ssa_kernel_counts levell_native_ssa_kernel_prep rxbvm
ctest --test-dir BUILD -R '^levell_native_ssa_kernel_' --output-on-failure
```

`levell_native_ssa_kernel` is the ordinary timed executable. The
`levell_native_ssa_kernel_counts` target is available with GNU/Clang compilers;
it adds `-finstrument-functions` and `SSA_KERNEL_COUNTS`. Its test-only hooks
count entries to the included owning resolvers and cache find/add routines.
All instrumented functions pay entry/exit overhead, even when the hook ignores
them: **its clocks are diagnostic, never a timing arm**. No production source
is instrumented in the ordinary target. Existing Level L counters are intrinsic
to its ordinary solver; their separate cost has not been isolated here.

For a prepared image, invoke each selected cell serially, with the same shape,
size and declared query repetitions. Put runtime images before program args:

```sh
BUILD/bin/levell_native_ssa_kernel matched-chain 16 10 4096 scalar 0
BUILD/bin/levell_native_ssa_kernel matched-chain 16 10 4096 batch 0
BUILD/bin/levell_native_ssa_kernel_counts matched-chain 16 1 3 batch 0
BUILD/bin/rxbvm BUILD/research/level-l/toolchain/experiments/ssa-kernel.rxbin BUILD/bin/library.rxbin BUILD/bin/rxfnsl.rxbin BUILD/bin/rxfnsl-analysis.rxbin -a matched-chain 16 10 4096 scalar 0
BUILD/bin/rxbvm BUILD/research/level-l/toolchain/experiments/ssa-kernel.rxbin BUILD/bin/library.rxbin BUILD/bin/rxfnsl.rxbin BUILD/bin/rxfnsl-analysis.rxbin -a matched-chain 16 10 4096 batch 0
```

Use a smaller initial batch and increase only the arm that needs timer
resolution; keep REPEATS fixed across arms. Divide repeated-query clocks by
BATCHES * REPEATS and inclusive `batch.wall.us` by BATCHES when
comparing. Do not run the full ladder before the first decisive cell. Compare
the count build's per-owner first/repeat request and miss/hit records with L;
repeat counters cover REPEATS rounds in the final fresh owner. Native
`*.find.calls` also includes row reacquisition after recursion and is therefore
not equivalent to L hash-chain probes. L additionally reports actual parent,
join-input, storage-walk and hash-probe visits; no unavailable native counterpart
is fabricated. Native work fees, L logical fees and their byte estimates use
different definitions and must not be compared as CPU units or physical memory.

`carrier.elapsed` includes one-time carrier construction: native frozen
numeric metadata versus Level L schema/builder/checked graph index. Their
preparation duties differ and are reported separately. `prepare.elapsed`
charges every fresh arena, delta import, cache allocation and L freeze.
It also includes cold and warm request-packet construction. The first packet
contains four rows; the warm packet contains REPEATS consecutive four-row rounds.
`query.first.elapsed` and `query.repeat.elapsed` include packet capture, dispatch,
resolution and owned reply allocation. The independent oracle and digest run
outside those query clocks. Native cleanup is measured separately; L's
`owner.other.elapsed` includes passive inspection, validation, driver work and
retirement on return. `owner.total.elapsed` includes all fresh-owner lifetimes
after carrier construction. It includes packet preparation, query/capture/reply,
oracle, inspection and cleanup. It is not whole compiler time.

TIMERS0 disables all inner phase clocks and zeros their values; use the one
outer fresh-owner batch interval (`batch.wall.us`). A separate one-time carrier
interval remains. TIMERS1 retains diagnostic preparation/cold/cleanup clocks
and two reads around the entire warm packet, amortised over REPEATS. No clock
is read per request or four-query round. Cold first clocks always have
`query.first.resolved=0`; summing short fresh-owner intervals does not remove
repeated clock cost. Rexx warm resolution requires each owner's minimum warm
interval >=10ms; the native monotonic screen is >=100us in aggregate. These are
minimum resolution screens, not statistical accuracy guarantees. Timings are
observations, never test gates.
CTest checks small correctness cells only. These controls do not qualify the
cleanup pipeline, broad research acceptance, release delivery or native RXPA.

The maintained generic `ts_llirssa` control independently checks scalar/batch
facts and solver counters, the explicit added fees, caller request preservation,
reply independence/aliasing, empty status, unknown storage references, malformed
extent/kinds/ranges/foreign functions/self/forward/component/MIN references,
stale owners, preallocation and in-flight work/byte refusal. Its existing deep
continuation witness also exercises batch refusal through the shared resolver.
The native count executable runs twelve separate fresh-owner packet, stale and
resource controls outside its timing intervals; they are never a timing arm.
Its in-flight resource case requests an unknown-storage component after the
two storage rows: native UNKNOWN ValueVersion creation consumes one unit, while
ordinary unchanged/cache-row construction has no corresponding per-row fee.
The budget admits exactly the four dispatch units and then refuses that real
version request. This differs from Rexx's continuation/lookup accounting and
does not change the positive timing fixtures or invent fee parity.

The Level B `time('E')` implementation uses the local-time `MTIME` path.
Clock reads can be expensive compared with a cold query. Fresh-owner batching
resolves timer quantization but still repeats that per-cell overhead; do not
interpret the first-query clock as pure solver cost. Repeated-query rounds
amortise the boundary reads over REPEATS. Calibrate the timer on the selected
host, retain the counts, and treat cold phases as diagnostic when clock cost is
material. No timer correction is silently subtracted.
