# Matched Level L performance experiments

The authoritative scope and open acceptance are in [the toolchain plan](../../PLAN.md).
These opt-in experiments separate unnecessary work from execution and representation
cost. They do not switch a compiler backend, change production semantics, or qualify
an end-to-end compilation speedup. The existing LLVM/MLIR stream remains in
`research/level-l/rxir/`; shared implementation owners remain in `lib/rxfnsl/`,
`langtools/` and `assembler/`.

The rrxas comparative/self-build stream is paused. This guide retains commands
and comparison contracts for selected later use; reading it does not schedule
preparation, timing or another self-build. The plan owns the retained catalogue
change, withdrawn register-count candidate, experimental ownership reuse and
open generated-worker benefit. Exact convergence applies only to the frozen
66-module E4 cohort.

## Inputs, owners and portability

Run command templates from the repository root. `ROOT`, `BUILD`, `IMPORTS`,
`PROFILE_BUILD` and `SCRATCH` denote explicitly selected paths, not checked-in
directories; create writable output parents and use a coherent prepared cohort.
No historical `/private/tmp` directory is a required input.

| Maintained inputs and entry point | Boundary |
|---|---|
| [CMake registration](../CMakeLists.txt), SSA/ownership drivers, common contracts and authored graph/facet oracles | Portable opt-in controls built from their declared owners. The ownership equations live in Rexx and the matched native core; the RXPA wrapper shares that core and remains private and uninstalled. |
| [real-owner registration](ownership-real-targets.cmake), [driver template](../rexx/ownership-real.crexx.in), [generator](prepare-ownership-real.cmake) | Real construction bridge with exact reviewed transfer-source pins. Registration exists under the ownership switch; changed owners can deliberately refuse preparation. |
| [postlink](prepare-postlink-cost.cmake) and [cleanup](prepare-cleanup-cost.cmake) generators and included liveness/observation overlays; [packet schema](../native/liveness-current-fields.def) and native liveness controls | Historical source-pinned comparison cohorts and packet schema. Names such as `current`, B0/C0 and B3/C3 identify their reviewed algorithm, not automatic compatibility with today's owners. The native dense solver is not a matched sparse production solver. |
| [`tools/opt_verify`](../../tools/opt_verify/README.md) | Current-owner diagnostic preparation, checked seams, separate ordinary/metered products and capped invocations. `real_meter` ends at rich RXAS; it does not qualify physical assembly or self-build convergence. |
| [`run_rrxas_selfbuild.crexx`](../../performance/tools/run_rrxas_selfbuild.crexx) and [self-build guide](../../performance/README.md) | Inventory comes from owning package/link recipes. A later cohort must be frozen and qualified independently; 66 is the historical qualified scope. Reader bootstrap and C compiler closure remain separate. |

Generators must retain their refusal on source drift. Do not repin hashes,
substitute current owners in old comparison arms or bless captured post-state
to make historical commands pass. Review any resumed arm's actual algorithm,
source seams, layout, accounting, dependencies and independent oracle first.

| Stream | Implementation and independent contract |
|---|---|
| Rexx | `../rexx/ssa-kernel.crexx` compares scalar and batched queries on the existing persistent SSA owner; `../rexx/ownership-kernel.crexx` owns the five-facet ownership algorithm and oracle for both array and generated packed storage. |
| Native C | `../native/ssa-kernel.c` includes the existing native SSA owner; `../native/ownership-core.c` owns the projected ownership equations and scheduling shared by the CLI and bulk provider. |
| Optional RXPA | `../native/ownership-rxpa.c` exposes a private one-shot fact packet; `../rexx/ownership-rxpa.crexx` and the direct C bulk control share the [packet and lifetime contract](ownership-rxpa-contract.md). No LLVM dependency or installed provider. |
| Common | [SSA graph/query oracle](ssa-contract.md) and [ownership equations, cases and oracle](ownership-contract.md). These are experiment contracts, not additional plans. |

## Standalone smoke

Run `research/level-l/toolchain/experiments/smoke-ownership.sh /path/to/crexx/bin`
from the repository root on a POSIX host with a C compiler. It builds the C and
Level B ownership kernels in a temporary directory and checks the same feedback
graph in both. The Rexx arm uses the installed `rxc`, `rxas`, `rxlink`,
`rxbvm` and `library.rxbin`. It exercises one experiment independently of
the product build and the parked self-build.

## Preparation and correctness

For a selected resumed control, enable `CREXX_ENABLE_NATIVE_SSA_KERNEL_CONTROL`
and/or `CREXX_ENABLE_OWNERSHIP_KERNEL_CONTROL` in a prepared Release build.
`CREXX_ENABLE_LIVENESS_CURRENT_CONTROL` separately admits the native graph/pass
controls below without preparing Rexx captures. All three default to OFF.
With `BUILD_TESTING` enabled, these root switches add only the
experiment directory; they do not enable the older toolchain/IO registrations.
Generated experiment images live under
`BUILD/research/level-l/toolchain/experiments/`. Build only the selected driver
and its prepared import closure:

```sh
cmake --build BUILD --target levell_native_ssa_kernel levell_native_ssa_kernel_counts levell_native_ssa_kernel_prep
cmake --build BUILD --target levell_ownership_kernel levell_ownership_kernel_prep levell_ownership_kernel_packed_prep levell_ownership_packed_bounds_prep
ctest --test-dir BUILD -R '^levell_((native_ssa|ownership)_kernel_|ownership_packed_bounds$)' --output-on-failure
```

Do not launch these preparation targets blindly in an unprepared tree: their
prerequisites include compiler tools and libraries. Reuse unchanged qualified
Release tools and import images when available. Normal `rxc -x --no-exe-import`
and `rxas` compilation keeps their default optimisations enabled. Native timed
executables use ordinary Release optimisation. No timed native instrumented
build or profiling VM substitutes for the ordinary executable.

For isolated SSA preparation, use a prepared cohort with `library.rxbin`,
`rxfnsl.rxbin` and the retained research `rxfnsl-analysis.rxbin` that includes
`llirssa`.

```sh
BUILD/bin/rxc -x --no-exe-import -i IMPORTS -o SCRATCH/ssa research/level-l/toolchain/experiments/rexx/ssa-kernel.crexx
BUILD/bin/rxas SCRATCH/ssa
BUILD/bin/rxlink -s -o SCRATCH/ssa-linked SCRATCH/ssa.rxbin IMPORTS/library.rxbin IMPORTS/rxfnsl.rxbin IMPORTS/rxfnsl-analysis.rxbin
BUILD/bin/rxtvm --no-autoload SCRATCH/ssa-linked.rxbin -a matched-chain 4 2 3
```

Ownership preparation substitutes `ownership-kernel.crexx` and requires only
`library.rxbin` at link/run time. A prepared ownership pair can be invoked with:

```sh
BUILD/bin/levell_ownership_kernel --size 64 --case reverse --algorithm sweep --index linear --counts 1
BUILD/bin/rxtvm --no-autoload SCRATCH/ownership-linked.rxbin -a --size 64 --case reverse --algorithm sweep --index linear --counts 1
```

Run `worklist` with the same input and index first; then change `linear` to
`dense` separately. Include `feedback`: a worklist can cost more when a few
full sweeps already converge quickly. Every driver checks all independently
specified answers; matching digests alone are insufficient. Same-algorithm
ownership controls must agree on every deterministic event counter. SSA arms
explicitly differ on untouched-location history and validation, so use the
matched-chain request/cache control and retain the other shapes as evidence.

## Attribute access and bulk RXPA controls

The packed generator accepts `-DLINK_REUSE=1` for the bounded borrowed variant.
`levell_ownership_link_witness_prep` prepares a Level B witness and its independent
handwritten RXAS target; `levell_ownership_kernel_borrowed_prep` prepares the same
ownership equations with reviewed lexical borrow windows. The original array
and ordinary packed targets remain controls. The ownership contract records
normal/early/handler cleanup, actual attribute rebind boundaries and the compiler
inlining difference. Reduced binding instruction counts alone do not imply a
speed gain or justify a production compiler rule.

`levell_ownership_bulk_direct` and `levell_ownership_rxpa` build the shared native
core, direct packet control and optional `rxrperfownership` provider.
`levell_ownership_rxpa_prep` compiles the Level B consumer against its private
`ownership-rxpa-imports` directory. These targets are admitted only by the existing
ownership experiment switch. The provider is not installed and cannot silently
replace the provider-free Rexx control.

Use `--case reverse --size 256 --algorithm worklist --index dense` and the existing
`feedback` fixture first. Both bulk drivers accept `--counts`, `--iterations` and
`--checks`; the direct C driver additionally accepts `--boundary matched|raw`.
`matched` includes request capture, reply publication and checked caller commit
copies; `raw` keeps the identical packet, core and oracle while isolating those
additional copies. Preserve the earlier direct CLI as a distinct lower-level
anchor: extracting its shared core can change native inlining and its duties
omit the packet boundary. Keep that effect separate from an RXPA gain.

For isolated preparation, stage only `library.rxbin` and `rxrperfownership.rxplugin`
in one import directory. Compile/assemble/link the consumer with the prepared
ordinary tools as above, then pass `--provider-path IMPORTS` to the concrete VM.
The maintained `levell_ownership_bulk_C` and `levell_ownership_bulk_RXPA` tests
exercise full cell checks and malformed/alias/retry controls. Explicit absence
must fail; the independent Rexx image remains usable without the provider.

## Real ownership construction bridge

`levell_ownership_real_plain_prep` and
`levell_ownership_real_diagnostic_prep` prepare the actual target/profile/fact
owners on four small independent shapes. The closure includes only the catalogue,
RXAS records, target records and transfer owner, plus existing base/analysis
libraries. It does not build the full target package. Ordinary and generated
observation images have separate import/link roots; only the diagnostic driver
imports the optional provider. The owning transfer source remains unchanged.

```sh
cmake --build BUILD --target levell_ownership_real_plain_prep levell_ownership_real_diagnostic_prep
ctest --test-dir BUILD -R '^levell_ownership_real_' --output-on-failure
```

Reuse prepared tools and unchanged imports as above. The fail-closed
`prepare-ownership-real.cmake` requires `INPUT` (the owning transfer source),
`DRIVER_INPUT` (the shared `ownership-real.crexx.in`), `TRANSFER_OUTPUT`,
`PLAIN_OUTPUT` and `DIAGNOSTIC_OUTPUT`. A changed source hash requires reviewing
the observation seams. Native `_rxlinkinline` declarations are compile metadata
only; exclude their empty procedure records from the runtime link.

The [ownership contract](ownership-contract.md#actual-construction-bridge)
owns the authored shapes, expected facts, counters and timing boundaries. Start
with `--iterations 1 --ticks 0` for each case and compare complete
`OWNERSHIP_REAL_PUBLIC` lines between ordinary and diagnostic products. Use
`--native 0` in both when measuring observer overhead. Diagnostic `--native 1`
checks the captured numeric facts against the existing provider; it is not a
native implementation of target decoding or complete compiler optimization.
Use `--ticks 1` only for CPU attribution, with the reported frequency. Both
inclusive batch timings retain their stated checks and cleanup.

## Measurement and attribution

Run timed arms serially. SSA uses fresh BATCHES and warm REPEATS; explicitly
select `scalar` or `batch` and use TIMERS0 for inclusive `batch.wall.us / BATCHES`.
The packet controls include capture and owned output in both modes. Ownership
uses fresh `--iterations`, disables event counters with `--counts 0`, and uses
`--timers 0` for inclusive `batch.wall.us / iterations`. These arms retain
independent oracle checks and cleanup while suppressing inner clock reads; phase
clocks are diagnostic attribution only. Normalize
aggregate clocks by their declared work, and retain preparation, cold query,
cache hit, closure, snapshot, oracle and cleanup boundaries. Increase only a
sub-resolution arm's batch. Instrumented native SSA timings are diagnostic;
its resolver-entry and cache-miss counts qualify the corresponding ordinary
source. Timing values are observations, never correctness thresholds.

Inspect ordinary native code to ensure query/closure loops and observable
results survive optimisation. Inspect emitted Rexx RXAS for full-object
copies, method/context traffic and checked array access. Use a separate prepared
profiling VM for dynamic attribution, for example:

```sh
PROFILE_BUILD/bin/rxtvm --profile=counts --profile-output SCRATCH/ownership-counts.csv --no-autoload SCRATCH/ownership-linked.rxbin -a --size 64 --case reverse --algorithm worklist --index dense --counts 0
```

Profile the sweep counterpart when attributing a work reduction; distinguish
harness/oracle costs from the measured kernel. RXVM dispatch counts, helper
calls, allocation/copy volumes and native samples answer different questions.
Do not use instrumented elapsed time as a speed result. Preserve no raw timing,
profile or disassembly archive after diagnosis; report measurements in the
conversation and retain only useful contracts, maintained controls and open work.

`time('US')` and `time('E')` reach the local-time `MTIME` path, whose clock-read
cost can dominate small intervals. Calibrate it before interpreting cold SSA
query/phase times. Aggregation improves quantization but does not remove one
clock-read cost charged to every separately timed cell. SSA repeated-query
rounds amortise the two reads across REPEATS; its cold first-query figures remain
diagnostic until that overhead is negligible or separately bounded. Both
timers-off owner batches are inclusive wall-time controls. Process launch, image
loading, one-time carrier construction, report formatting and process teardown
are outside those owner intervals. Measure their combined residual separately;
do not label the entire residual as startup or silently subtract it. Do not subtract
an assumed fixed clock cost from results or silently substitute CPU time.

## Algorithm lessons and limits

The transferable LLVM/MLIR principle is to register dependencies and propagate
actual lattice changes. Keep CREXX's semantic equations and precision boundary;
porting an entire optimiser is not necessary to test this principle. The
ownership contract records the inspected upstream version and the deliberate
pending-bit queue choice. Retaining exact-owner facts is separate from invalidating
facts correctly after edits; these experiments do not implement cross-edit reuse.

The ownership chain's node-before-edge phase barrier requires N+1 sweeps in both
edge orders. A dependency worklist removes repeated unchanged transfers, but
its dependency construction, queue operations and whole exposed-root scans are
real costs. The dense root map is a separate change and relies on this bounded
numeric key universe. Neither mechanism alone establishes a compiler-wide gain.

Matching semantic requests do not make C and Rexx execution duties identical:
checked arrays, method dispatch, validation, allocation, intrinsic accounting and
explicit continuation stacks remain. A measured ratio is specific to these
implementations. Prioritise a production boundary only after confirming that its
construction or closure contributes materially to the real consumer's total.

Packed storage changes representation without removing the surrounding helper
and receiver machinery. In the generated ownership control, scalar accesses
still lower to `LINKATTR1`, `PGETI`/`PSETI`, `UNLINK`; inlined `at`/`cell` retain
argument-copy chains, receiver checks and facet-index arithmetic. Inspect these
sequences before proposing a new instruction. Safe borrow reuse, copy propagation
and redundant-check/index simplification are compiler candidates, not established
repairs. Preserve VALUE capture and handler/lifetime obligations when proving them.
A fused checked attribute/packed access is an ISA candidate only if existing
code generation cannot eliminate the material overhead safely. The whole-request
ownership control now compares that bulk RXPA boundary; retained queries remain
a separate capability. Per-cell native calls would retain the boundary overhead.

The bulk caller's full expected-cell/digest oracle is research verification,
not a cost every compiler consumer must reproduce. Keep it in the inclusive
control, and separate it from packet/schema validation when attributing costs.
A disposable CPU-tick phase probe can diagnose that split, but its perturbed CPU
intervals are not interchangeable with uninstrumented wall time. Binary caller
carriers may retain capacity after logical clearing; native analysis owners are
fresh and released on every one-shot call. The C matched control models required
capture/publication duties, not identical allocator call counts.

## Actual postlink consumer attribution

`prepare-postlink-cost.cmake` generates a research diagnostic driver from the
exact maintained `rrxaspost-cli.crexx` and the `rrxaspost.optimise` composition.
Pass `CLI_INPUT`, `POST_INPUT` and `OUTPUT` to the generator. Source hashes and
unique anchors fail closed. No parsing, transfer, proof or cleanup algorithm is
reimplemented: the generated composition calls the same existing owners. Compile
and link with the prepared ordinary postlink import closure. Products belong in
the build/scratch tree. No production CLI or default library API changes.

The bounded STEP02-D self-application control explicitly generates with
`-DSOURCE_BYTES=4194304` for the full exported graph member containing the frozen
qualified `llirgraph.live.solve`. The historical `2097152` setting remains
available for the earlier `live.spend` cost diagnosis. These two reviewed settings
construct a checked reader policy overriding only `source.bytes`; omission
retains the default driver and other values fail generation. Keep the full module
envelope and exact linked provider cohort, with the selected member first in both
baseline and candidate packages. Use the normal checked-entry driver to optimise;
the solver-capture package is the input and runtime consumer. Keep the external
wall guard and report preparation separately from the prepared solver comparison.

The driver accepts the maintained postlink arguments plus `--ticks 0|1` and
`--observe 0|1`; it requires capabilities `all`. Default ticks1/observe0 adds four
broad process-CPU intervals: reader construction/input read/ordinary parse and
managed target binding, linked cohort preparation, complete cleanup, and final
render. The actual reader path remains `reader.parse`: lexer, parse_tokens, AST,
then managed records. It does not substitute parseforoptimisation or physical
compact records. Cleanup retains current engine/all capability passes, including
new facts after a changed-owner render. The same helper export, native -n assembly,
image replacement and publication run as in the maintained command.

TIME('TS') is read once before the ordinary wall interval. Ticks0 suppresses all
inner CPU clock reads; one wall interval includes process composition, helper
subprocesses, I/O, publication and local cleanup, excluding argument decoding,
clock-frequency sampling and final diagnostic printing. Parent process-CPU ticks
do not include child helper/assembler CPU. The ordinary maintained command remains
the timing baseline; the generated driver can change compiler inlining and has
clock/wrapper/report costs. Do not use CPU ticks as wall shares or subtract them
from wall totals. First-use grammar and parser preparation stays inside reader
ticks; process/image startup precedes this driver interval.

Observe1 attaches only the existing bounded passive cleanup observer. It reports
facts-entry events with their owner/revision and existing per-phase work/byte
counters, including profile/CFG/point and render-round records. It requests no
additional semantic facts. Counter inspection/formatting is outside the cleanup
CPU interval and remains in inclusive wall time. Dropped/truncated observation
means incomplete diagnostic evidence, never a clean zero. Observe0 is required
for ordinary cost controls; compare output/ledger parity before interpreting
observer-on evidence. Compare the emitted cleaned-root text before any native
default optimisation against the independent coalescing hand target: choose has
one local, both ICOPYs disappear, the diamond remains and output is 9 then 7.
Native -n isolation and native defaults use that same emitted text as separate
observations. This driver measures the actual producer/consumer route; it is not
a native construction implementation or an end-to-end compiler feasibility claim.

For a selected point-producer diagnosis, `-DFLOW_POINTS=ON` changes only this
private driver's observer focus/report. With `--observe 1` it admits cleanup
ancestry and flow integer-predicate events, retains at most 1024 events/counter
keys within the same 1 MiB allowances, and prints existing run/terminal events and
integer-query result/work/byte deltas. Other proofs retain causal ancestry under
the recorder's existing coarse-focus contract. No producer or query is added.
Query `complete` records the sealed pre-body readiness and may be downgraded by
lost ancestry; require zero dropped/truncated evidence before interpreting it.
The event's storage coordinate is not the queried component's mapped storage.
Existing contract-only/demand/prepare/solve/freeze counters distinguish production
scope without establishing a particular register's demand membership. This is
perturbed diagnostic execution; keep it separate from ordinary timing arms.

When the outer evidence selects cleanup, `prepare-cleanup-cost.cmake` takes
`INPUT` (the unchanged owning cleanup source) and `OUTPUT` for a private generated
`lltargetcleanup.crexx`. Its exact source hash and unique anchors fail closed.
Generate the driver with `-DCLEANUP_COST=ON` and compile/link both against a
separate matching private cleanup import. The default outer driver is unchanged.

For a linked observation refusal, `-DOBSERVATION_DIAGNOSTICS=ON` also requires
`TRANSFER_INPUT` and a distinct private `TRANSFER_OUTPUT`. Compile that generated
transfer owner with the generated cleanup owner in the same private worker. The
source-pinned overlay reports existing negative-return branches, including cached
unknowns, with owner/member/function/operation identities and source locations
for unresolved call leaves. It adds no proof queries
or changed refusal policy. Output stops after 32 breadcrumbs and explicitly marks
truncation; an incomplete trace is not complete provenance. The first gate refusal
reports the body, mask and gate CPU interval/work. Its ownership residual reason
is separate from the observation cause. These runs are diagnostics, not ordinary
worker performance comparisons; omission leaves default generation unchanged.
The private entry uses the same request factory and one run with the admitted
all/current/default-entry/member0 settings; no product API/default is changed.

Receiver-local CPU intervals bracket the existing profile factory+status and CFG
factory+status calls. Facts remainder is accumulated from its own entry/profile,
profile/CFG and CFG/return segments; it excludes those two child intervals.
`facts.total.ticks` includes all three and must not be added to them. Internal
render timing closes only on its original successful final return. Attempted and
closed counts expose incomplete/early-failed facts or render calls; missing closure
is not a clean zero. Existing passive facts events supply owner/revision; no new
identity/status/proof queries are added. All original policies, charges, loops,
conditions and return expressions remain in place. Ticks0 bypasses inner clock
reads. Field/counter initialization, clock wrappers and metric formatting add
diagnostic costs; the ordinary maintained consumer remains the performance
baseline, with exact output/ledger parity required before interpretation.

The same private cleanup image also brackets only the existing top-level
`runpasses` calls, grouped by codeview/prune/permutations/forward/aliases/branches/
liveness/dead/emptymaps/assignmentbindings/coalesce/assignment/layout/facts/render,
with typedgetters appended for the current source.
Codeview includes its original construction, accounting/admission and status
checks. Each guarded call still executes once with its original arguments and
result condition. Source anchors enforce the exact reviewed static callsite counts;
reports aggregate dynamic attempted, returned and successful calls by name and
retain static-site records with the existing phase scope so repeated components/
results/assignment calls remain distinguishable. The frozen comparison source
admits 33 guarded sites and one codeview site. The reviewed current source adds
typedgetters as site 35 without renumbering existing sites. Both source identities
are checked; unrelated source changes require renewed anchor review.
An exception or early codeview accounting refusal leaves calls greater than
closed, rather than claiming zero cost. Constructor timing includes the original
request admission and VALUE-copy duties. These broad callsite intervals contain
their nested facts/render work; never add them to the inner detail again. Getter
clocks and extra proof/status queries remain excluded. Uncovered dispatch,
accounting, result/report and cleanup costs remain explicit remainder, not an
attribution inferred from charged work.

The separate `BRANCH_PHASES=ON` cost overlay brackets the existing branch pass
into disjoint coarse scan/rewrite, quiet/discard and point-query-plus-settle intervals.
The demand intervals include any lazy producer setup they trigger; do not add a
nested setup estimate. It preserves call order and logical accounting, records
attempted/closed intervals, and reports existing integer/flag results without
new point queries. Scalar result breadcrumbs stop after sixteen entries and
report truncation explicitly. The intervals include clock/bookkeeping overhead
and are not exclusive callee CPU or ordinary pass timing. Keep this diagnostic
separate from capture, counts and liveness phase clocks.

The optional `-DLIVENESS_AUDIT=ON` cleanup generator extension also requires
`FLOW_INPUT` (the unchanged owning `lltargetflow.crexx`) and `FLOW_OUTPUT` for
its matching private image. `prepare-liveness-demand.cmake` is an included
transform, not a second algorithm. Both exact original source identities and
all unique seams are checked before either output is written. Compile the
private flow first, then the private cleanup against that import; retain the
ordinary import closure separately. The same generated postlink driver and
arguments apply. Default generation without this option is unchanged.

The audit is active only between the existing four guarded liveness callsites;
the actual consumer may execute fewer. Static site and captured phase identify
each invocation. Begin/end hooks read raw receiver fields, never status/proof
getters. They record incoming flow/sparse/window readiness and discard-cache
population, count the original discard hit/miss branches, and identify newly
scanned operations using the one existing `item.id()` evaluation at the ready
assignment. Existing callback and window-query arguments are recorded without
additional semantic getters. Query-mode and ordinary settle calls are counted.

The private flow records actual run requests, building-state requests, solver
starts, callback queries/answers, direct normal/edge action-cache hits, primary
index misses, linked-cache probes/hits and action replay-build starts. A solved
flow owner does not imply every action replay is cached. Start counts do not
promise successful completion; existing status, work/byte deltas and the
unchanged ordinary result expose failure. ABI callback routes are identified
separately. Sparse callback demand is reported at the cleanup boundary; this
extension does not instrument the sparse solver or turn its answers into inputs.

Per-flow event rows are bounded at 1024 per invocation; cleanup event rows at
4096 plus the bounded imported flow rows. Drop counts must be zero and all
entered sites must close before drawing a readiness conclusion. Ordinary zero
returns still close the audit; an original propagated signal remains an original
signal. No handler is added to turn it into success. This is a passive diagnostic
of the current live consumer, not hydration/replay or a source of pre-solved C0
inputs. Its extra counter branches, cache-population scan, rows and formatting
perturb execution even with ticks0; use it to select the required cold-miss port,
not as a comparative speed arm. It does not change product APIs/defaults, invoke
new facts, prewarm a cache, or excuse unmatched lazy analysis in C0.

### Frozen current-algorithm liveness graph control

`native/liveness-current-graph.{h,c}` ports the existing `llirgraph` access,
read-census and projected Boolean liveness algorithms for STEP02-B. It retains
ordered linear searches, VALUE argument/list copies, validation frequency,
reverse-RPO predecessor wakeups and logical accounting. This is one component
of the complete current-pass comparison, not a native replacement consumer or
an end-to-end speed claim. Core-only liveness and unrelated solvers are outside
this component. Input strings admit the declared canonical domain/profile keys.

`CREXX_ENABLE_LIVENESS_CURRENT_CONTROL=ON` registers the ordinary
`levell_liveness_current_graph` and counted
`levell_liveness_current_graph_counts` controls. Both are C11 native targets
without compiler, VM or library preparation dependencies. They use the same
hand-specified cyclic graph and independent before/after, successor and census
expectations, plus stale-owner, sealed-mutation, strict/advisory resource and
malformed-import controls. Counts compile out of the ordinary target.

Common raw graph import is checked once, including the exact ordered predecessor
transpose; repeated owner checks remain inside the current algorithm. Report
import and pass costs separately. Graph/stamp storage outlives its access, census
and live owners; release dependents first. This synchronous private interface
does not qualify retained handles, asynchronous mutation or a public ABI.

### Frozen liveness capture and C0

The current comparison enters immediately before each actual `liveness()` call,
including metadata pins, component census, the original discardability preflight,
access construction/sealing, read census, Boolean solving and ordinary settle.
B0 reruns the real all/current consumer. It does not hydrate reconstructed B
owners. Preserve the components/results/assignment entry states in that order,
including their distinct discard-cache warmth and prior child lifetimes. The
admitted tiny path makes six cold discard scans and consumes existing canonical
action rows; importing their later answers would change the duties. A new sparse,
window-owner, callback/action replay or solver demand needs its current native
implementation or an explicit capability refusal. No B1 reuse shortcut is part
of C0. Branch analysis and other cleanup stages remain outside this native pass.

`liveness-current-fields.def` is the ordered shared schema for raw B capture and
native structs/codec. It retains raw arena tables/capacities and schema lookup
rows, original operand bytes, current edits/drop flags, existing canonical action
and reference rows, frame/cache fields, current graph arrays and complete selected
access/census/live state. The existing index slot-function array is authoritative.
It is borrowed during native import, not reconstructed from a different table.
Object presence is tested by its actual class/interface and initialization;
plain null and typed-uninitialized slots are not instantiated. Primitive fields
are their typed raw logical values, not a dump of VM register flags.

Reference links become explicit raw valid/same-owner facts, checked against the
known common-owner topology before binding concrete C owners. Repeated owner and
stamp checks stay in C0. Linked-provider validity remains actual work: capture
its referenced cohort, root and loaded unit source states and retain the
provider/cohort/root/unit validation chain. A captured `providers.valid()` answer
is not an input. Unit profiles are omitted because the source validity method
reads only its source/identity; unsupported new provider policy is not inferred.
No capture helper calls `fields()`, status/valid/preparation/proof APIs or a new
semantic getter. Raw policy warning names preserve insertion order.

Enable `LIVENESS_CAPTURE=ON` on `prepare-cleanup-cost.cmake`, with `ROOT`,
`CAPTURE_DIRECTORY`, `CATALOG_INPUT` and `CAPTURE_PREFIX`. It includes
`prepare-liveness-current.cmake`, checks all owning hashes and schema/class seams,
and emits a private helper plus matching provider images. The prepared generated
catalogue is reused, not regenerated. Compile `livenesscapture`, `lllimits`,
`llir`/`llrxascatalog`, `llirgraph`, `lltarget`, `lltargettransfer`, `lltargetcfg`,
`lltargetflow`, `lltargetcleanup`, then `rrxaspost`, against isolated imports;
reuse other unchanged prerequisites and the same postlink-cost driver. Keep
generated sources separate from the RXBIN-only import/output root: expose only
one intended provider per namespace. Compile the post/ADDRESS entry with compiler
exits enabled (no `-x`), from a directory containing only its source and with
binary-only imports; sibling generated sources must not be found through its
input-directory or working-directory fallback. `-x` disables compiler exits,
not optimisation. Default cost generation is unchanged. Use a fresh scratch
prefix distinct from frozen
inputs. Each static site admits exactly one pre/post pair; repeats or unmatched
posts refuse the diagnostic rather than overwrite a state. A signal may leave
an incomplete pair, which cannot qualify that invocation.

The pointer-free packet uses `LCLIVE01`, an exact shared schema-layout spelling,
little-endian i64 values, length-prefixed bytes/vectors and explicit object
presence. Reject a different layout, embedded NUL in text, invalid presence,
truncation, trailing bytes, dimension/allocation overflow and excessive lengths.
Binary operands preserve arbitrary bytes. Current admission uses bounded canonical
metadata/domain spellings; it does not promise arbitrary Rexx loose/Unicode
comparison semantics. Packet size is capped at 64 MiB, decoder allocation at
128 MiB and a logical array at 1,048,576 cells; pass admission further bounds the
selected target/index. Decode, common admission and analysis counts are distinct.

`native/liveness-current-direct.c` supports `--inspect INPUT` and
`--roundtrip INPUT OUTPUT`; `LC_PACKET_ONLY=1` links these against the packet and
graph components before the full pass is available. Roundtrip outputs must be
distinct from the input, including filesystem aliases. `--run PRE EXPECTED_POST
[ITERATIONS]` additionally links `liveness-current.c`, admits one raw pre-state,
executes the current algorithm and checks every selected resulting field against
the separate B post-state. Independent graph/hand-target and classification
expectations remain necessary; a captured post-state alone is not an oracle.
All count macros compile out of ordinary builds; build both `LC_COUNTS` and
`LCG_COUNTS` consistently for the separate work-correspondence arm.

Capture is correctness/prestate work, even with ticks enabled. Time B0 with the
ordinary source-cost image without capture/audit. Compare its selected-pass
parent CPU interval to native pass CPU, with no clocks inside getters. The native
control reports raw file decode, admission, pass, output export, complete-state
check and release separately. Its inclusive wall interval is a file-backed
research-control boundary, not a measured RXPA or whole-constructor replacement.
Expected-post loading is caller verification preparation outside that interval;
per-owner comparison remains included and separately exposed. Preserve the
independent one-local/no-ICOPY emitted target and 9/7 execution. The
independently checked tiny current/demand/typed controls do not establish
medium-size scaling or an integrated provider. The owning plan retains those
open criteria and the exact admitted native boundary.

`LIVENESS_COUNTS=ON` additionally enables the bounded work overlay in the private
capture image. It changes five owners (target, IR, catalogue, cleanup and graph)
and the existing capture helper. Counters start after pre-capture and stop before
post-capture; ordinary source-cost/timing products remain unchanged. There are
no getter clocks or instrumentation-only semantic queries. Compare this subset
of named logical units, not the C convenience-helper totals or VM instructions:

| Matched unit | Definition |
|---|---|
| `source_visits` | One iteration of each of liveness's four current-record scans. |
| `catalog_fields`, `catalog_rowbytes` | Field entry; valid row's existing byte extent once per owned slice. Row bytes exclude the other VALUE/cast/argument copies and are not a CPU estimate. |
| `operand_decodes`, `operand_probes` | `unpack` entry; each skipped ordinal-prefix header, excluding the selected header. |
| `module_prepare`, `record_require`, `table_get` | Corresponding owning method entry, including provider-root and loaded-source validation calls. |
| `attributes`, `schema_probes` | Arena attribute entry; each indexed or linear field-ordinal candidate/name test. |
| `discard_hits`, `discard_misses` | Original ready-cache branch outcome, before charge/scan. |
| Census/live queue pushes | Initial census seed versus initial reverse-RPO/predecessor live enqueue, reported separately. Their sum matches the C graph aggregate on this pass. |
| Live queue pops/block visits | One waiting-ring pop; the pass does not consume the retirement census queue. |
| `access.rows` | Retained ordinary/edge/boundary access-row cardinalities from the full post-state; append-only in each fresh owner. Domain and census rows in the C aggregate are separate. |

Every replacement has a bounded exact anchor/count. Existing locals or raw
cardinalities supply quantities. Complete pre/post state and ordinary ledgers
must still match, and independent cells/hand targets remain binding. The native
copy counters describe admitted logical copy roles; native compiler elimination
of physical allocations is allowed. Do not equate them with VM copy dispatches
or claim all C convenience counters have a literal B counterpart.

The optional `LIVENESS_BINDING_DEMAND=ON` cleanup-generation flag is the sole
B1 organisation change: move the existing `bindingdefinition(item,value)` call
inside the immediately following frame-kind2 branch, where its answer is used.
The default B0 generation is unchanged. The flag composes with ordinary cost,
capture and counted private images; preserve `all` capabilities, normal compiler
and assembler optimisation, and every downstream rewrite opportunity. No owning
production source or catalogue representation changes here.

Generate a separate B1 cleanup with the same command plus that flag; reuse the
unchanged prepared import closure and replace only cleanup and the linked driver
as their metadata dependencies require. C1 uses `LC_BINDING_DEMAND=1` on the same
native pass source. Current/direct B0/C0 remain the rollback controls. Complete
pre/post state, ledger, independent hand target and binding-view behaviour remain
required. On a scalar-only admission the guard can remove binding queries; it
must still request them for retained kind2 views, including defining and ordinary
read uses. Query counts alone do not establish the elapsed saving.

The bounded binding-view control reuses
[loop hand target](../../tests/optimization-confidence/loop.expected.rxas.in) at its maintained size-one
expansion, separately from the aggregate runner. Require a retained kind-2 domain,
the LINK/read/UNLINK path and its independent output oracle. This control covers
required binding demand; the coalescing hand target covers retained positive
rewrites. Neither is a medium-size scaling or integrated-provider result.

The optional B2 catalogue representation builds on binding-demand B1, with C2
using `LC_BINDING_DEMAND=1` and `LC_TYPED_CATALOG=1`. The native semantic generator
owns every selected value and emits the opt-in source with
`--typed-liveness OUTPUT.crexx`; its default output stays unchanged.
[Shared layout](../../../../../tools/rxas-catalog-liveness.h) selects 43 columns:
24 signed i64 scalars, ten i64-vector spans, four bit spans and five text spans.
A 128-byte versioned header and 43 sixteen-byte directory entries precede
344-byte opcode rows at byte 816. Vector items occupy a pooled i64 section;
bits and text reference token bytes in the unchanged raw rows. All integers use
explicit little-endian fields. Native admission validates layout version, schema, complete extents and
fingerprint pairing with the raw owner. The differential export gate establishes
selected-value equivalence; native admission does not decode those raw tokens
again. Image storage and preparation are separate costs from querying the
descriptor.

Named Rexx getters read the immutable constant directly at emitted fixed offsets,
with no per-instance descriptor allocation or runtime cache. The existing body
remains the fallback for invalid or unsupported arguments; this retains distinct
sentinels, WORD/SUBSTR errors, nonpositive ordinals and numeric conversion rules.
`valuewriter` keeps its explicit unknown guard and enum-to-name mapping. Explicit
`field()`, `row()` and `find()` retain their original bodies and raw data.
The token-only binary-to-string conversion remains real work. A shared text
helper is an explicit representation decision; this is not an unchanged-call or
unchanged-instruction-count experiment.

Prepare the focused differential source control in a separate source directory:

```sh
cmake -DROOT="$checkout" -DBASELINE_INPUT="$plain_catalogue" \
  -DTYPED_INPUT="$typed_catalogue" -DOUTPUT_DIRECTORY="$typed_control_sources" \
  -P "$experiments/common/prepare-liveness-catalog.cmake"
```

The validator pins the original generated source and compares all seven original
immutable constants plus count/fingerprint/version/rowextent/row/field/find
verbatim. It refuses changed metadata or compatibility bodies before writing.
The driver obtains the selected getter names from the original generated owner
and the shared column/type schema, rather than owning a second policy table.
Compile/assemble the renamed `llrxascatalogbaseline`, typed `llrxascatalog` and
`liveness-catalog-contract` with normal optimisation; link with the prepared
library. Run the driver with one distinct output path for `DESCRIPTOR.bin`.
It compares the selected named surface across all opcodes and operand endpoints,
bounded invalid opcodes/ordinals and raw-field errors, and independent
LOAD/ICOPY/LINK duties. It then exports the actual compiled immutable blob once
through `livenesstypedblob()`. C2 loads this separate checked input with
`--run PRE POST [N] --catalog DESCRIPTOR.bin`; C0/C1 frozen packets stay unchanged.
Expected poststates and native descriptor input must never be used as pre-solved
inputs to the pass.

Keep B2 ordinary, capture and counted products separate from prior arms. Use the
same prepared consumer, all six optimisation groups and default compiler and
assembler optimisation. For typed capture/count generation add
`-DLIVENESS_TYPED_CATALOG=ON -DCATALOG_BASELINE_INPUT="$plain_catalogue"` and set
`CATALOG_INPUT` to the typed source. The shared validator admits the unchanged
raw metadata before adding the existing capture methods; packet layout stays
unchanged. Keep generated sources separate from the RXBIN-only import/output
root, and retain compiler exits for the postlink ADDRESS route. Replace the
catalogue and rebuild affected catalogue consumers and their transitive inline
callers in dependency order against the new RXBIN metadata. Relinking the new
catalogue alone is insufficient: imported inline bodies remain embedded in old
caller images. In particular, shared llrxas effect/commit premises and cleanup's
liveness helpers must consume the new named getter bodies. Refresh the affected
whole-consumer closure before reporting whole-consumer B2 costs; raw/unselected
getter users can remain unchanged when their emitted obligations are unchanged.
Reuse prepared tools and unaffected imports. Inspect the ordinary liveness caller
RXAS for typed constant reads or calls to the new typed getters before timing;
a separately recompiled counted image cannot prove the ordinary image's path.
Require positive typed-query activity and exact paired C2 typed-query/read/byte
counters as well as retained raw-fallback counts. Require complete three-entry raw
poststates, ordinary ledger/text, the one-local/no-ICOPY 9/7 hand target and the
retained kind-2 LINK/read/UNLINK control before timing.

Counted B2 retains the same active liveness region. `catalog_fields` and
`catalog_rowbytes` now describe only actual remaining raw-field expansion.
`typed_queries` counts an entered guarded fast path; a vector query can fall back
after reading its length. `descriptor_reads` and `descriptor_bytes` count actual
4/8-byte loads from the typed blob, excluding raw bit-byte reads.
`typed_stringbytes` counts selected raw token bytes copied for text conversion.
These are matched source-work units, not estimates of CPU share or physical
allocation traffic. Stable inert generator markers are replaced only in the
private counts image; unsupported marker sets refuse preparation.

`LIVENESS_PHASES=ON` adds a separate coarse CPU diagnostic to cleanup generation;
it refuses capture, counts and demand-audit composition. Six shared `TIME('T')`
markers delimit five successive liveness sections: metadata/component census,
discard preflight and settle, access/domain/row construction and seal,
readcensus construction, projected live construction and final settle. The image
records attempted/closed sections for each of at most four invocations, with
existing phase names. An early return leaves an attempted section unclosed; do
not interpret its zero as a completed cost. There are no getter clocks, extra
proof requests or reordered factories. Returned-result/counter/report overhead
belongs to this diagnostic only. The surrounding pass clock is inclusive and
must not be added to these section intervals. Ordinary B2/C2 timings and counted
correctness controls remain free of the section probes.


The B3/C3 comparison applies checked entry and trusted reads to read-census
construction and observer-off projected liveness. B3 uses the shared graph
owner's private, synchronous borrowed traversal; the solver equations, queue,
fees and public checked queries remain shared. No view or copied input vector
escapes. C3 uses `LCG_TRUSTED_TRAVERSAL=1` in addition to the C2 typed-catalogue
and binding-demand definitions. Its ordinary, counted and diagnostic targets are
`levell_liveness_trusted_traversal`, `levell_liveness_trusted_traversal_counts`
and `levell_liveness_trusted_traversal_phases`; the two
`levell_liveness_trusted_graph` controls reuse the independent graph oracle.
The request/poststate format, descriptor argument and admitted capabilities are
unchanged. Existing C0/C1/C2 targets keep the checked traversal.

Use `LIVENESS_TRUSTED_TRAVERSAL=ON` for B3 capture preparation with the current
reviewed graph source. The generator keeps explicit old/new graph source pins;
`LIVENESS_GRAPH_INPUT` can select the frozen qualified graph input for a prior
arm without another checkout. Do not silently regenerate an old B0/B1/B2 arm
against the newly changed shared graph and describe it as the old algorithm.
Preserve valid prepared comparison images before rebuilding affected members.
Recheck the complete index/access attribute maps when changing internal physical
bindings, and refresh affected imported-inline callers if their layout or code
changes. Ordinary current graph controls compare with C3; historical checked
controls require their matching frozen graph.

Qualify the graph lifecycle/bounds controls, checked-observer/trusted parity,
complete consumer state/accounting and independent coalescing/retained-binding
hand targets before serial timing. Keep all six optimisation groups enabled.
Report B2 versus B3 and C2 versus C3 in the same session, with whole-consumer and
matched-pass intervals separate. Native helper-validation counters are not
literal Rexx instruction counts. Any remaining input-borrow setup or per-read
VM cost stays in the Rexx timing; it must not be subtracted as overhead.


### Row-local opcode counterfactual

`prepare-liveness-opcode.cmake` creates private B4/C4 full-owner sources from
the reviewed cleanup/C inputs. Frozen B3/C3 remain comparison controls. Row-local
opcode reuse is now implemented in the owning cleanup source, independently of
the optional binding-demand and typed-catalogue research variants. It reuses an
opcode only after its first existing checked query in
each domain-census, discard-preflight or access row. Preflight remains lazy when
no operand is eligible. It changes 35 liveness-level getter expressions to three
static checked captures; nested helper queries, catalogue meanings, fees and
solver work remain unchanged. The C arm includes the four fieldwrite queries
written inline at each of the two Rexx sites.
The generator accepts both the frozen uncached cleanup source and the reviewed
current source. Applying reuse to the current source is idempotent. A B3 request
with reuse OFF requires the frozen uncached input; it cannot silently undo the
promoted source rule. Capture validates that exact cleanup `INPUT`, independently
of the checkout's current cleanup source, while retaining the other owner pins.

Create the output parents first, then generate matching sources:

```sh
cmake -DLANGUAGE=REXX -DINPUT=ROOT/research/level-l/toolchain/lib/rxfnsl/target/lltargetcleanup.crexx -DOUTPUT=SCRATCH/rexx/lltargetcleanup.crexx -DLIVENESS_BINDING_DEMAND=ON -DLIVENESS_ROW_OPCODE=ON -P ROOT/research/level-l/toolchain/experiments/common/prepare-liveness-opcode.cmake
cmake -DLANGUAGE=C -DINPUT=ROOT/research/level-l/toolchain/experiments/native/liveness-current.c -DOUTPUT=SCRATCH/native/liveness-current.c -DLIVENESS_ROW_OPCODE=ON -P ROOT/research/level-l/toolchain/experiments/common/prepare-liveness-opcode.cmake
```

Compile the Rexx owner with the same prepared imports and ordinary native B/RXAS
settings. Compile the generated C file in place of `native/liveness-current.c`
with the existing C3 driver, packet, graph and catalogue sources, C3 definitions
and include paths, adding the native source directory to the include path.
`prepare-cleanup-cost.cmake` also accepts `LIVENESS_ROW_OPCODE=ON` before its
existing phase/capture overlays, retaining B3's binding-demand and trusted-access
settings for complete captured-state comparisons. Do not time a counted image.

`LIVENESS_ROW_OPCODE_COUNTS=ON` is a separate narrow diagnostic for either
language. Set reuse OFF for its B3/C3 baseline or ON for B4/C4. It reports
`LIVENESS_ROW_OPCODE|queries=...` for only those liveness-level queries, excluding
unchanged helper queries. The C counter is private serial diagnostic state;
Rexx reports the existing phase as scope. No additional owner counters or proof
queries are needed. Source identities and exact replacement counts fail closed.

These are source-work counterfactuals on the same successful admitted consumer,
and the promoted source rule is not a generic CSE pass or a new purity assertion.
Public getters
stay checked. General optimizer reuse still needs a returned-value/read-location
summary or supported inlining, plus receiver/owner stability across intervening
effects and preservation of the first demand and destination retirement.

### Prepared projected-liveness solver comparison

The prepared STEP02-C controls use the frozen dense B3/C3 comparison cohort.
These are retained historical arms, not preparation instructions for the current
sparse production owner. Their source-anchored counters, generated ISA controls
and budget checks require that cohort's algorithm and accounting. The sparse production solver
uses a different schedule and logical ledger. A sparse B/C comparison
requires equivalent native construction, propagation, packing, query and
refusal behavior.

STEP02-C isolates the reviewed B3/C3 solver from access construction. Generate a
separate B3 capture image with `LIVENESS_SOLVER=ON`, compile its generated
`livenessprepared` helper after `llirgraph` and before the cleanup caller, and
reuse the qualified Release tools/import closure. Set
`CREXX_LIVENESS_SOLVER_ITERATIONS` to a bounded batch size (1..4096). Run the same
all-six-group consumer with observer off and `--ticks 0`; the enclosing consumer
clocks are contaminated by this diagnostic and are not ordinary compilation
measurements. Input packets use the existing schema and the additional
`CAPTURE_PREFIX-solver-SITE-pre.bin` / `-post.bin` names.

Preparation must keep the current `llcore` packed stream/tree owners and their
imported-inline producers and consumers in one coherent cohort. Native B can
embed imported getters' physical attribute ordinals in caller RXAS; relinking
a new owner alone does not refresh those instructions. Do not mix old bundled
boxed-stream/tree definitions with current individual modules or current
inlined getters. Recompile affected callers in dependency order, ensure the
linked graph selects the prepared owners, and establish ordinary reader/solver
correctness before freezing the comparison inputs. A successful parse status
alone does not establish that its expected procedures or tokens were retained.
The same requirement applies to graph/index stamp getters embedded in persistent
SSA kernels: current `llirgraph` needs `llirssa` compiled against its declared
attribute layout, including when a bundle supplies the kernel.

The native `levell_liveness_trusted_traversal` control accepts:

```sh
BUILD/bin/levell_liveness_trusted_traversal --solve READY EXPECTED_POST ITERATIONS
```

Use the same iteration count (at most 4096) for paired runs. The native control
also admits longer bounded batches for ordinary native sampling; these are
diagnostics, not an extra timing arm. Its ready import and admission happen once
outside the batch; no catalogue is needed because the prepared access rows are
complete. Both arms time checked
entry, a fresh result owner, the complete unchanged solve, varying scalar result
consumption and release. Full result/accounting and input-immutability checks
stay outside the timed batch. Report batch means, ordinary serial variability,
and import/preparation separately. Do not infer a cold-start or complete native
compiler ratio from these reused prepared inputs.

`LIVENESS_SOLVER_COUNTS=ON` creates a separate B diagnostic image; native uses
`levell_liveness_trusted_traversal_counts --solve`. The twelve matched source
units distinguish solves, budget checks, initial blocks, operations/access rows,
initial queue pushes, pops, domain and successor-domain visits, requeues and
edge-query calls/probes. Existing general native graph counters may combine
other units and are not interchangeable. Ordinary images contain no counter
hooks. Inspect actual optimized C machine code, RXAS and VM handlers alongside
separate VM counts/sampling; neither instruction counts nor instrumented clocks
are CPU shares. Keep the existing independent graph and assembler-quality
controls as the semantic oracle.

The optional STEP02-D current-ISA hand arm uses
`prepare-liveness-spend-hand.cmake` on the actual full `llirgraph.rxas` emitted
for this prepared B3 image:

```sh
mkdir -p /path/to/hand
cmake -DINPUT=/path/to/reviewed/llirgraph.rxas \
  -DINPUT_SHA256=REVIEWED_FULL_INPUT_SHA256 \
  -DOUTPUT=/path/to/hand/llirgraph.rxas \
  -P research/level-l/toolchain/experiments/common/prepare-liveness-spend-hand.cmake
```

Supply the reviewed baseline's full SHA256 explicitly. The generator requires
an existing output parent and refuses a baseline/symlink output alias. It pins
the owning graph source and complete actual `live.spend` RXAS body, and requires
exactly one `idiv r3,r3,1` and one `imult r1,r4,1` there. It changes those two
instructions to `ior r3,r3,0` and `ior r1,r4,0`; every other byte of the full
module, including NUMSCI, frame size, metadata, fallback and other procedures,
is retained. Assemble both arms with the same ordinary native-assembler options
and link each with the same prepared members in the same order. Keep generated
sources and executables in disposable build/scratch storage.

IOR uses the same integer setter as the original arithmetic, retaining old
reference/native-payload retirement without requiring ICOPY absence facts.
Signed extremes, self-assignment and dirty resource/scalar state need the
independent primitive control alongside complete solver facts, accounting,
input immutability and the existing hand target. This is an executable
counterfactual for this consumer, not a product optimisation or a code-observer
exemption. Its execution comparison measures the cost of these two arithmetic
operations; equal instruction counts do not predict a gain.

The independent `-DARM=fields` arm starts from that same original input and
retains its multiply/divide operations and helper calls. It retains the first
checked `_work` read in unused `r7` and replaces three later fast-path getters
with integer field copies. The fallback keeps its original argument reads and
reloads `_work` after `admit`; one branch on that fallback bypasses the retained
fast-path read. No locals are added. Only the first `_work` TRACE register
association changes from `r5` to `r7`; all other source/TRACE record values and
their order remain. Check that exact descriptive-mapping exception independently.
The sealed prepared consumer supplies a valid receiver with attribute21 and no
intervening fast-path callback, attribute-layout change or `_work` write. This
does not qualify malformed/resuming getters or a generic field-retention rule.

`-DARM=clean` is a separate narrow current-ISA counterfactual: remove the
self-divide after the successful ISUB setter and replace the multiply with
ICOPY. On first frame allocation `r1` has no reference/native payload; this
procedure has no such producer for it, and its fallback returns a literal
integer to that register. These premises preserve resource absence on reuse;
recycled VM locals are not assumed to be zeroed.
The independent lifecycle oracle must check repeated same-procedure reuse and
fallback-to-fast-path transitions. Those scoped premises do not change ICOPY's
public field-only contract or permit dirty-destination identity rewriting.
Neither additional arm is combined with `arithmetic`, the default arm.
