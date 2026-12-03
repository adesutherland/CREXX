# Level L optimizer research drivers

The [research plan](../PLAN.md) owns the self-build and performance experiments. The commands below require an explicitly prepared matching worker. Ordinary builds omit the research preparation targets.

## Historical self-build preparation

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

## Optimizer impact estimates

Run the Level B reducer with a prepared Release driver:

```bash
crexx research/level-l/toolchain/performance/tools/report_optimizer_impact.crexx --nokeep --args /tmp/impact.txt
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
  "$PWD/research/level-l/toolchain/performance/tools/report_optimizer_impact.crexx"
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
  -P research/level-l/toolchain/tests/performance/check_optimizer_impact.cmake
```
