# Persistent SSA execution calibration

These opt-in RPERF-STEP01 controls call the existing persistent solvers:
`assembler/rxas_flow_ssa.c` and `lib/rxfnsl/analysis/llirssa.crexx`. They introduce
no solver, product API or production algorithm change. The authoritative scope
and open acceptance remain in `../../PLAN.md`.

Both executables accept positional `SHAPE SIZE BATCHES REPEATS`, with defaults
`baseline5-state 1 1 1`. Sizes are bounded to 1..64; the selected small ladder is
1, 4, 16. BATCHES creates independently fresh owners/caches; REPEATS asks four
queries in each already populated owner. Each round queries storage r0, storage
r1, integer component r0, integer component r1, in that order. Each query uses
the public owner-validation frontier of its arm.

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
N+1; all other shapes have N maps. Every shape has one value update, two
locations and 2048 cache buckets.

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
continuation array. Storage resolution remains recursive in both. Level L
performs owner/index/schema/revision checks in query and publication plus
function/range guards. The native experiment validates its owner epoch before
each private resolver call. These validation differences, array representation,
canonicalization, built-in Level L counters and continuation work remain real
costs even when `matched-chain` has matching request/hit/miss counts. A timing
ratio is a cost for this kernel and these implementations, never pure
interpreter overhead or a language-wide VM multiplier.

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
BUILD/bin/levell_native_ssa_kernel matched-chain 4 1000 256
BUILD/bin/levell_native_ssa_kernel_counts matched-chain 4 1 2
BUILD/bin/rxbvm BUILD/research/level-l/toolchain/experiments/ssa-kernel.rxbin BUILD/bin/library.rxbin BUILD/bin/rxfnsl.rxbin BUILD/bin/rxfnsl-analysis.rxbin -a matched-chain 4 1000 256
```

Use a smaller initial batch and increase only the arm that needs timer
resolution; keep REPEATS fixed across arms. Divide first-query aggregate clocks
by BATCHES and repeated-query clocks by BATCHES * REPEATS when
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
`query.first.elapsed` and `query.repeat.elapsed` sum their query batches, including
the digest's scalar checks. Native cleanup is measured separately; L's
`owner.other.elapsed` includes passive inspection, validation, driver work and
retirement on return. `owner.total.elapsed` includes all fresh-owner lifetimes
after carrier construction. It is not whole compiler/transform/export time.

Clocks under 100 microseconds in aggregate have `query.*.resolved=0` and must
not supply authoritative ratios. The flag is a minimum resolution screen, not
a statistical accuracy guarantee. Timings are observations, never test gates.
CTest checks small correctness cells only. These controls do not qualify the
cleanup pipeline, broad research acceptance, release delivery or native RXPA.

The Level B `time('E')` implementation uses the local-time `MTIME` path.
Clock reads can be expensive compared with a cold query. Fresh-owner batching
resolves timer quantization but still repeats that per-cell overhead; do not
interpret the first-query clock as pure solver cost. Repeated-query rounds
amortise the boundary reads over REPEATS. Calibrate the timer on the selected
host, retain the counts, and treat cold phases as diagnostic when clock cost is
material. No timer correction is silently subtracted.
