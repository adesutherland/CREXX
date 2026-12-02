# Performance workspace

Use this workspace for current performance direction, durable decisions,
measurement rules, maintained tools and the selected comparison portfolio.
Completed investigations and superseded runs are available in Git history.

## Current authorities

| File | Purpose |
| --- | --- |
| [ROADMAP.md](ROADMAP.md) | Current closeout obligations and Beta 6 candidate selection |
| [RESULTS.md](RESULTS.md) | Frozen Apple scorecard, comparison limits and remaining Linux disposition |
| [DECISIONS.md](DECISIONS.md) | Accepted mechanisms, rejected alternatives and reopening triggers |
| [PERFORMANCE-GOVERNANCE.md](PERFORMANCE-GOVERNANCE.md) | Sampling, aggregation, noise and regression rules |
| [PERFORMANCE-CLOSEOUT-PLAN.md](PERFORMANCE-CLOSEOUT-PLAN.md) | Remaining scorecard closeout criteria |
| [portfolio/manifest-v3.md](portfolio/manifest-v3.md) | Current workload, equivalence and capability contract |
| [PERF3-FUSION-REGISTRY.md](PERF3-FUSION-REGISTRY.md) | Implemented fusion ownership and fallback contracts |
| [NR-09-MAPPING-REGISTER.md](NR-09-MAPPING-REGISTER.md) | Implemented instruction mapping contracts |
| [UNICODE-CERT-01-WORKLIST.md](UNICODE-CERT-01-WORKLIST.md) | Unresolved formal normalization-certificate verdict |
| [VALUE-CACHE-01-WORKLIST.md](VALUE-CACHE-01-WORKLIST.md) | Unselected numeric-cache design and residual-cost questions |
| [templates/performance-scorecard.md](templates/performance-scorecard.md) | Scorecard authoring template |

The project-wide [roadmap](../docs/ROADMAP.md) and
[Release 1 plan](../docs/release-1-plan.md) own product scope and dates.
[AGENTS.md](AGENTS.md) defines the performance implementation gates.

Keep portable workloads in `tests/benchmarks/`, focused comparisons in
`tests/performance/`, and user-facing profiling guidance in the
[programming guide](../docs/books/crexx_programming_guide/profiling.md).
The compact [qualification summary](RESULTS.md)
remains because its exact-commit Linux QA-C disposition is open. Other dated
captures are recovered from Git when needed; do not copy them back into HEAD
merely to preserve investigation history.

## Maintained tools

| Tool | Purpose |
| --- | --- |
| `tools/run_cross_runtime.crexx` | Serial correctness-gated capture for one workload/runtime cell |
| `tools/run_llrxas_selfbuild.crexx` | Two-generation Level L assembler self-build from prepared RXAS and image pairs |
| `tools/run_cross_runtime_matrix.crexx` | Formal timing/RSS matrix, summaries and aggregate reporting |
| `tools/run_lifecycle.crexx` | Compile/translate and cold load-to-first-result capture |
| `tools/run_evidence_bundle.crexx` | Exact-image timing, profiling and RXSEQ orchestration |
| `tools/build_sequence_ledger.crexx` | Instruction-sequence analysis |
| `tools/inventory_fusions.crexx` | Public/private fusion inventory |
| `tools/inventory_performance_artifacts.crexx` | Bounded versioned artifact hash/size inventory |
| `tools/summarize_native_inference.crexx` | Matched native-inference comparison summaries |
| `tools/report_optimizer_impact.crexx` | Cohort-scoped ordinary time, candidate ceilings and modeled net ranges |
| [`tools/read_optimizer_worker_phases.crexx`](tools/read_optimizer_worker_phases.crexx) | Disjoint phase rows from a successful module worker |
| [`tools/price_optimizer_replay.crexx`](tools/price_optimizer_replay.crexx) | Impact bucket from matched old/new replay rounds |
| `tools/run_java_class.ps1` | Windows Java classpath adapter |
| `tools/windows_peak_rss.ps1` | Windows child-process peak working-set capture |

Add future automation under `performance/tools/` only when it coordinates more
than one existing benchmark/profiler tool. Test sources remain under `tests/`.

`tools/run_cross_runtime.crexx` is the Level B cREXX orchestration layer for a
single workload/runtime cell. It executes serial process warmups and recorded
runs, requires an observable correctness string, retains stdout/stderr for
every sample, keeps process elapsed time separate from an optional
benchmark-native metric, and writes the exact argv and cREXX version to
`manifest.json`.

Its elapsed interval surrounds the complete `ADDRESS CREXX "run :command[]"`
statement: provider/controller dispatch, environment snapshots, child launch,
wait, captured-stream draining and result publication are included. It is an
ADDRESS-child lifecycle measurement, not child-only elapsed or kernel time.
The current POSIX cancellable-child controller polls `waitpid` in 10 ms slices,
which can impose an effective polling floor on very short cells. Switching to
`ADDRESS SYSTEM` retains the same controller and adds shell dispatch.
For tiny native-tool comparisons, keep this lifecycle explicitly labelled and
use a matched direct-shell timing control with independent output correctness;
the bounded RXAS diagnosis used zsh `TIMEFMT='%*E'` for that control. Do not
interpret a ratio dominated by controller overhead as an assembler-kernel ratio.

The [Level L research plan](../research/level-l/toolchain/PLAN.md#active-strategy)
owns focused Rexx/native/LLVM comparisons and optional static RXPA delivery. Existing research source, handwritten
RXAS and public-service fixtures remain independent controls. Their API,
resource and ownership duties live in the
[IR](../langtools/doc/ir-design.md) and
[RXAS](../langtools/doc/rxas-design.md) guides. The former interpreted programme
has one [stopped-approach record](../research/level-l/toolchain/PLAN.md#stopped-approach).

The `performance_llrxas_selfbuild_preparation` CMake target prepares the
runner, native-built RXAS/image pairs in their owning build tree, and the G
compiler and process-capture controls. Give the runner that tree as
`--tools`, its matching checkout as `--source`, a new absolute `--work`
directory, and prepared profiling-off and profiling-on Release VM builds as
`--build` and `--profile-build`. Select `--capabilities all` for E4. The
runner checks G1/G2 module bytes and public accounting, links each command
using the owning link order, and compares the linked packages and commands
byte-for-byte. A fresh preparation supplies a fresh input cohort. Keep the
checkout and prepared tools, providers, recipes and pairs fixed during the run.

E4 also requires finite elapsed limits for the full run and each step. The
runner's work and byte thresholds are advisory. A bounded full run still
needs a deadline-aware stage launcher with descendant cleanup and an overall
wall-clock limit. Use the maintained `llrxas_self_assemble` one-module worker
with explicit process limits for bounded E4 cells.

`tools/run_lifecycle.crexx` is also Level B cREXX. It keeps lifecycle phases
outside the steady-state aggregate and emits one CSV row per runtime, phase and
sequence. The final phase is named `load_first_result` because the public CLIs
do not expose a consistent loaded-but-not-executed boundary. Formal captures use
`--crexx-vm both`, share the compile/assemble rows, retain separate `rxtvm` and
`rxbvm` load rows, and write the same median/IQR/MAD/noise summary fields as the
matrix driver. The Stage 5 correction deliberately removed `rxvm` from this
concrete-engine selector because product `rxvm` may alias either engine.
`--append` preserves existing lifecycle rows, continues sequence numbering, and
refreshes the summary after a policy-required noise append.

`tools/run_cross_runtime_matrix.crexx` is the formal NR-10 matrix driver. Its
versioned manifest groups runtime cells by workload, and the driver rotates the
cell order per warmup and recorded round. It writes consolidated sample and
output tables, per-cell median/IQR/MAD/noise summaries, higher-is-better ratios,
and the four separately named common-portfolio geometric means. RSS capture
uses the same manifest with zero warmups and remains separate from timing.
Unix hosts use `/usr/bin/time`; native Windows uses `windows_peak_rss.ps1` to
sample the direct child's `PeakWorkingSet64`. For
an aggregate row, `work` must be a positive integer and the timing summary uses
process-inclusive `work / elapsed` normalized throughput; raw elapsed time and
the exact work count remain in `samples.csv`. `--summary-only` with one or more
`--samples PATH` arguments refreshes the summary/ratio/geomean files from an
initial capture plus policy-required append blocks without changing the raw
captures. Sample files are streamed into the merged collection so Windows
multi-file summaries do not retain a second whole-file array for each input.

`tools/run_java_class.ps1` is a Windows-only matrix adapter for Java controls.
The manifest format uses semicolons as argv separators, which conflicts with
the Windows Java classpath separator. The adapter accepts the Java executable,
class directory, runtime JAR and main class as separate manifest arguments,
constructs one native classpath argument and preserves the child exit code.

Formal campaigns and publications follow
[`PERFORMANCE-GOVERNANCE.md`](PERFORMANCE-GOVERNANCE.md). Qualification pilots
do not become formal baselines merely by appearing in the result index. Use the
scorecard template, keep `rxvm`/`rxbvm` separate, publish the exact aggregate
membership, and retain one compact checksum-closed bundle with consolidated
raw tables rather than one output file per successful sample.

RexxCPS is a mandatory first-class community lane in every multi-workload
representative benchmark, profile, PMU and candidate-verdict set. It remains
separate from the common-five aggregate because cREXX 2.2d and NetRexx 2.2n
are disclosed adaptations. A genuinely single-mechanism experiment may omit
it only when the experiment is explicitly labelled non-representative.

Canonical NetRexx common cells use `options nobinary decimal` with timed
numeric work held in NetRexx `Rexx` values. The generated Java and default
HotSpot JIT are the normal implementation substrate, not a reason to disable
JIT compilation. Record that substrate in the scorecard and keep any
`options binary`/primitive-Java result as an explicitly excluded control.

[`tools/report_nr09_macro_timings.zsh`](https://github.com/adesutherland/CREXX/blob/108257c3d5ecfed961471fc79fa4c955dfd4eb7c/performance/tools/report_nr09_macro_timings.zsh) consumes paired `canonical-opt-rxvm.csv`
and `canonical-opt-rxbvm.csv` schema-4 profile directories plus the versioned
[`manifests/nr09-macro-review-v1.tsv`](https://github.com/adesutherland/CREXX/blob/108257c3d5ecfed961471fc79fa4c955dfd4eb7c/performance/manifests/nr09-macro-review-v1.tsv). It emits exact component rows, per-form
handler and transition-aware estimates, and a 60-form review ledger covering
coherence, temporary-register policy and implementation/decision status.
Profile timing remains diagnostic; ordinary profiling-off Release isolation
is the decision source.

## Exact-image evidence bundles

`tools/run_evidence_bundle.crexx` accepts a versioned explicit manifest; it
does not discover or silently rebuild benchmark images. Each non-comment row
in a version-1 manifest has these pipe-delimited fields:

```text
id|pair|workload|variant|mode|image|modules|args|expectation|source_trace|warmups|runs|image_sha256|module_sha256s
```

Semicolons separate repeated module, argument, and module-hash values. Every
image and module hash must match before a run starts. `variant` is `baseline`
or `candidate` for paired-delta reporting; `mode` records the actual image
mode such as `noopt` or `opt`. Rebuilds that intentionally change an image or
runtime library require a new manifest/hash revision rather than an automatic
checksum update.

With ordinary profiling-off Release and profiling-enabled builds prepared,
create a manifest for the selected current images using the schema above:

```bash
cmake-build-release/bin/crexx performance/tools/run_evidence_bundle.crexx \
  --nokeep --args \
  --manifest /path/to/current-image-manifest.txt \
  --release-build cmake-build-release \
  --profile-build cmake-build-profile \
  --output-dir performance/evidence/current-image-comparison \
  --force
```

For every entry the driver keeps serial warmup and recorded stdout/stderr,
exit/correctness/timing rows, a schema-4 profile CSV, and separate binary plus
decoded RXSEQ captures for N=2, N=3, and N=4. Product timing comes only from
the ordinary Release `rxvm`; profile elapsed time is diagnostic and never
enters the paired timing delta. NR-05 is a census, not a performance-win
claim. Startup/lifecycle timing remains separate.

The bundle root contains machine-readable repository, host, compiler, CMake,
tool-version/hash, argv, sampling, correctness and interpretation provenance;
per-entry exact-image manifests; summary CSV/Markdown; a verification record;
and a recursively verified `checksums.sha256`. Summary tables retain ranked
instruction timing/count data, callable metrics including inclusive body,
self, native child, entry/exit and unwind state, allocation/value/frame data,
dynamic call path/arity/kind/frame/return/mechanics/unwind census data, RXSEQ
static sites/modules, and unprofiled baseline/candidate deltas. The raw profile
CSV remains authoritative for transition, interrupt, overflow and
degraded-tracking details. Exact-image portfolio zeros mean “not observed in
these bounded cells”; the profiler's focused fixtures cover native, dynamic,
restoration, and signal-unwind cold paths separately.

Run it through the Release driver, placing the workload command after `--`:

```bash
cmake-build-release/bin/crexx performance/tools/run_cross_runtime.crexx \
  --nokeep --args \
  --workload sieve --runtime oorexx --warmups 1 --runs 3 \
  --expect "PASS: AWFY Sieve Classic port" \
  --output-dir performance/evidence/sieve/oorexx/pilot -- \
  /path/to/rexx tests/benchmarks/cross-runtime/classic/awfy_sieve.rex 50
```

## Optimizer impact estimates

Run the Level B reducer with a prepared Release driver:

```bash
crexx performance/tools/report_optimizer_impact.crexx --nokeep --args /tmp/impact.txt
```

To run the native tools directly, start at the repository root. Set `packages`
to the directory containing the prepared `library.rxbin` and `classlib.rxbin`
and `imports` to the directory containing `rxcexits.rxbin`. A complete product
build stages them all in `bin`. The prepared Level L research tree also uses
`research/level-l/rxir/runtime` for the packages and `tools/opt_verify/imports`
for the compiler exit, both relative to the build directory.

```bash
build="$PWD/cmake-build-release"
bin="$build/bin"
packages="$bin"
imports="$bin"
scratch=$(mktemp -d)
"$bin/rxc" --no-exe-import -i "$packages;$imports" -o "$scratch/report" \
  "$PWD/performance/tools/report_optimizer_impact.crexx"
"$bin/rxas" "$scratch/report"
"$bin/rxlink" -o "$scratch/report-linked" "$scratch/report.rxbin" \
  "$packages/library.rxbin" "$packages/classlib.rxbin"
"$bin/rxvm" --provider-path "$bin/providers" "$scratch/report-linked.rxbin" \
  -a /tmp/impact.txt
```

Supply one frozen module/cohort per UTF-8 file. The pipe-delimited records use
the following fields:

```text
crexx-optimizer-impact|1
scope|cohort|module|provenance
baseline|ordinary_s|provenance
repeat|ordinary_s|provenance
phase|id|disjoint_s|provenance
candidate|id|scoped_ceiling_s|count|count_unit|could_overlap|provenance
bucket|candidate_id|id|partition|eligible_count|count_unit|saving_low_ns|saving_high_ns|setup_low_s|setup_high_s|provenance
```

Blank lines and lines starting with `#` are ignored. A candidate precedes its
buckets. Use plain decimal numbers and integer counts (up to 24 characters per
number). Use `?` for an unavailable baseline, ceiling, count, count unit,
overlap description, partition or bucket range endpoint. Known counts require
their units. Describe evidence provenance or why it is unavailable in the last
field of every record. Include source and workload identity, tool/options,
matched duties and correctness, and the clock or counter behind each value.
Keep metered counts and ordinary timings individually attributable.

Enter optional `repeat` rows for unchanged ordinary runs. Their largest
absolute deviation from the baseline is the observed noise comparison.
Optional `phase` rows certify disjoint intervals from the same ordinary
baseline sample. The worker-phase adapter `tools/read_optimizer_worker_phases.crexx`
emits these rows from successful module-worker stdout. The report shows the
ordinary time left unaccounted for by the supplied phases.

Each bucket uses a measured old-minus-new range in nanoseconds per eligible
occurrence. The net lower bound subtracts the high setup cost from the low
gross saving, and the net upper bound subtracts the low setup cost from the
high gross saving. Distinct named partitions within a candidate assert
disjoint work and setup costs. Use a shared partition for nesting or possible
overlap, or `?` for unknown partition membership. Those buckets retain
individual bounds. Candidate-level totals require certified disjointness when
there is more than one bucket. Name cross-candidate overlaps in
`could_overlap`. Candidate ranks are independent.

Pass a `crexx-optimizer-replay|1` evidence file to
[`price_optimizer_replay`](tools/price_optimizer_replay.crexx) to derive one
bucket from matched old/new kernel and cold rounds. It checks the supplied
counts and output IDs, retains signed per-occurrence deltas, and uses the cold
deltas to bound setup. An explicit unknown cold cost yields an incomplete
bucket. Setup is a charge: a shorter cold run contributes zero. Supply a
zero-occurrence cold pair or explicitly record `cold|unknown|reason`.
Round numbers start at one separately for kernel and cold runs. Durations
are integer nanoseconds. Use `old-first` or `new-first` for the actual order.

```text
crexx-optimizer-replay|1
scope|candidate_id|bucket_id|partition|total_eligible|count_unit|provenance
kernel|round|order|old_count|new_count|old_ns|new_ns|old_output_id|new_output_id
cold|round|order|0|0|old_ns|new_ns|old_output_id|new_output_id
```

Check the underlying output independently and identify the verified workload
in the provenance. Append the emitted bucket to the matching candidate.

Use the same unit name for comparable total and eligible counts. Each eligible
count in that unit must fit within the candidate count. Across named disjoint
partitions, the sum of the largest comparable count from each partition must
also fit. Unknown partition membership supports the individual check only.

The report ranks supplied, consistent current-time ceilings and supported net
ranges separately, with signed estimates ordered by their lower bound and
then upper bound. It retains the source rows and raw model bounds next to the
ceiling-bounded estimate. Output is diagnostic selection evidence. Exit status
`0` is complete, `3` marks an incomplete report, and `2` marks invalid input.

Run the synthetic calibration against the linked report image:

```bash
cmake -DRXVM=/path/to/rxvm -DIMAGE=/path/to/report-linked.rxbin \
  -DWORK_DIR=/path/to/scratch -DPROVIDERS=/path/to/providers \
  -P tests/performance/check_optimizer_impact.cmake
```

## Working loop

1. Select or capture an item in `ROADMAP.md`; state the question and exit
   criterion.
2. Establish correctness and a dated baseline using the portfolio manifest.
3. Collect the least instrumentation needed to explain the cost.
4. Make one bounded change or prototype.
5. Repeat the same correctness and unprofiled measurements, then update the
   roadmap with the result, including a neutral or negative result.

Apply [AGENTS.md](AGENTS.md), including design selection and the first ordinary
Release verdict before broad closeout. Preserve current comparison boundaries
and recover superseded campaign details from Git only when needed.

## Technical pointers

- Compiler/emitter and register allocation:
  `docs/ai-context/CREXX_ARCHITECTURE.md` and
  `compiler/docs/emitter_architecture.md`
- Language argument semantics:
  `docs/books/crexx_language_reference/procedures_and_arguments.md`
- Assembler optimisation: `docs/ai-context/RXAS_ASSEMBLER.md`
- VM calls, signals and execution: `docs/ai-context/RXVM_INTERPRETER.md`
- Level B authoring: `docs/ai-context/CREXX_LEVELB_AUTHORING.md`
- Existing benchmark use and provenance: `tests/benchmarks/README.md`
