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
| `tools/run_prepared_inlining.crexx` | Frozen stream off/on/hand research build and native-process timing loop |
| `tools/run_cross_runtime_matrix.crexx` | Formal timing/RSS matrix, summaries and aggregate reporting |
| `tools/run_lifecycle.crexx` | Compile/translate and cold load-to-first-result capture |
| `tools/run_evidence_bundle.crexx` | Exact-image timing, profiling and RXSEQ orchestration |
| `tools/build_sequence_ledger.crexx` | Instruction-sequence analysis |
| `tools/inventory_fusions.crexx` | Public/private fusion inventory |
| `tools/inventory_performance_artifacts.crexx` | Bounded versioned artifact hash/size inventory |
| `tools/summarize_native_inference.crexx` | Matched native-inference comparison summaries |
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

`tools/run_prepared_inlining.crexx` reuses the maintained
`research/level-l/compilers/tests/inlining/stream-*` workload and independent hand
target. Prepare `performance_prepared_inlining_runner` and the ordinary optimized
G compiler (`llcompiler_llrxc-g_opt`) in the source-producer build. The runner
target builds itself and the existing `run_cross_runtime` capture controller;
it does not execute the benchmark. Its three ordinary CTest contracts cover the
arithmetic/output/order predicates, a missing option value and refusal to reuse
an existing work directory. They run no timed workload.

With those tools and an ordinary profiling-off Release `rxbvm` already prepared:

```sh
task_dir=$(mktemp -d)
cmake-build-release/bin/rxbvm \
  cmake-build-debug/tests/performance/prepared-inlining/run_prepared_inlining-linked.rxbin -a \
  --source "$PWD" --build "$PWD/cmake-build-release" \
  --tools "$PWD/cmake-build-debug" --work "$task_dir/stream"
```

`--tools` defaults to `--build`; `--compiler` and `--capture` can name explicitly
prepared images. Native executables retain their original adjacent provider
paths. G compilation and cleanup use the source-producer build's `rxbvm`;
timed generated images use the Release build's `rxbvm`. Source-producer
configuration and preparation/compile, assembly, link
and cleanup controller costs stay separate from Release VM execution; using
Debug producers does not establish Release producer speed. The runner copies
one fixture/compiler/capture/library cohort, compiles the provider and caller
once, assembles with ordinary native optimization, and links the same object
inputs off/on. Only `CREXX_L_INLINER_HOT=0/llf1/3` selects the prepared hot call;
the normal provider and source/TRACE records remain. The G producer's synthetic
`$MAIN` wrapper and the independent hand entry use the existing
`.entry=program-default` startup contract.

Append `--cleanup-image "$PWD/cmake-build-debug/langtools/rxas/llrxaspost-command-linked.rxbin"`
to include the shared post-link cleanup arm. Repeated `--cleanup-provider ABS`
arguments supply any matching runtime providers. For the transport-cleanup
comparison, also append `--cleanup-capabilities 'dead copies assign'`.
`dead assign` remains the deletion/assignment control; omitting the selector
retains the generic `all` default. The shared CLI validates this selector, which
is recorded in `method.txt`. The command receives the exact
`on.rxbin` image and uses `TOOLS/linker/llrxaspost-image` plus the ordinary
assembler to replace only the selected `llf1` body. It retains the linked cohort
and ordinary 1M-work/64MiB limits; cleanup cost is a separate stage. A refusal
fails the screen, preserving already prepared images for diagnosis.

Every arm must produce exactly the two independent expected lines for count
3/seed 7 and the 257/65535 carry/byte-wrap control, and reject count zero with
the expected exit/diagnostic. Each timed count-5M/seed-7 sample must produce
`19239` and `163836823616`. A closed-form completed-state oracle and the joint
131072-record period derive that checksum independently of generated/hand
execution. Defaults are one warmup and three recorded serial samples per arm;
`--runs` accepts 1–12. Consecutive orders reverse and rotate between pairs,
including hand. Odd sample counts leave an unmatched order; this is a bounded
nonrepresentative research screen, with no formal performance verdict or
RexxCPS comparison.

`execution.csv`/`summary.csv` contain nested `/usr/bin/time` VM-process seconds
and RSS, including VM launch, load and exit. These measurements exclude the
capture controller. `stages.csv` and each capture's `samples.csv` contain the
separate ADDRESS child lifecycle, which includes provider/controller overhead.
`static.csv` separates main-body and hot-loop instruction categories, locals and
source markers. Hot-loop coverage is the union of source-mapped physical blocks,
including inline argument ingress and byte-wrap/decrement blocks emitted after the output block; it is not
a dynamic per-iteration count. These static counts do not measure native retired
instructions or speed. Full argv, compiler/linker output and raw native timer stderr remain
under the supplied fresh work directory. Inspect them, report the selected
observations, then delete that directory; do not commit or archive it.

`tests/performance/levell_rxas_assemble.crexx` is a manual public-service
consumer for the research assembler. Compile it once, then relink the same
object against baseline and candidate images. It accepts input/output paths and
optional `REPEATS [LEVEL [OPTWORK [OPTBYTES]]]` (defaults 3, 0, 1M, 64MiB;
maximum 32 repeats), checks successful RXBIN 007
output and atomic publication, and reports file-read, service-factory,
per-request assembly and publication microseconds with logical work/bytes.
The first assembly includes any lazy preparation; later requests reuse the one
service. Process/module startup is outside these intervals. Keep the same
profiling-off VM, native providers, source/TRACE policy and 1M-work/64MiB caps;
the maintained hand-target panel supplies full correctness. This consumer has
no timing threshold or CTest performance gate. Delete generated images/output
after reporting the selected comparison.
Level 0 retains the original five-argument service call and output rows. Level 1
adds a separate cap/usage row for its optimizer owner; assembly caps stay 1M/
64MiB. These counters do not isolate optimizer CPU time, and subtraction of
unmatched service samples is not an optimizer phase clock.

`tools/run_llrxas_selfbuild.crexx` is the maintained actual-tool workload for
the [shared branch/component increment](../research/level-l/toolchain/PLAN.md#current-increment--structural-branches-and-component-coalescing).
It explicitly composes rich `llrxasopt` cleanup with Level L physical assembly
OFF. Numeric `llrxas` levels 0/1/2 keep their existing physical, compact-legacy
and aggregate-copy meanings; an unchanged numeric-level self-build does not
establish that the rich passes ran. The separate text command and the binary
assembler share owners through this explicit composition. This is assembler/
tool self-optimisation of native-B-produced RXAS, not a new B frontend or B
source self-hosting.

The finite harness contracts and selected normal Debug/rxbvm table runtime/API
checks are qualified. The actual-corpus checkpoint remains open. Declared
`.jtable`/same-line `.jcase` records now have source-local case/miss control and checked symbolic
reconstruction before OFF encoding. Raw packed-address inputs retain the
whole-module layout boundary. Neither G0-to-G1-to-G2 completion nor the
actual-tool counts profile or throughput outcome is established.

The command below names the maintained serial checkpoint with a fresh temporary
directory. It remains an unqualified full-corpus route until both generations
and the profile complete:

```sh
cmake --build cmake-build-debug --target performance_llrxas_selfbuild_preparation
cmake --build cmake-build-release --target rxbvm
cmake -S . -B cmake-build-profile -DCMAKE_BUILD_TYPE=Release -DCREXX_VM_PROFILING=ON
cmake --build cmake-build-profile --target rxbvm
cmake-build-release/bin/rxbvm \
  cmake-build-debug/tests/performance/llrxas-selfbuild/run_llrxas_selfbuild-linked.rxbin -a \
  --source "$PWD" --tools "$PWD/cmake-build-debug" \
  --build "$PWD/cmake-build-release" --profile-build "$PWD/cmake-build-profile" \
  --work "/absolute/new/task-directory" --capabilities 'layout dead copies assign'
```

The prepared tools build needs target I/O and the admitted research G compiler.
The preparation target never runs the workload. Ordinary CTest registers only
finite runner protocol, timer, profile-completeness and argument/refusal controls.
The actual full job is manual; it prints progress before each module and profile.
Reuse valid prepared producers and unchanged fixtures rather than rebuilding
them for each generation.

The runner freezes native-built module RXAS/images from the six owning package
control files: base, analysis, RXAS, target, target I/O and physical assembly.
The two common modules, self-assembly client and assembler/text-command entries
complete the inventory. G0 is that native-built candidate. G0's rich worker
produces G1, and the generated G1 worker processes the identical frozen G0 RXAS
to produce G2. Each generation's packages and commands link only that
generation's L images plus the unchanged frozen standard library. Both ordinary
and counts workers use `--no-autoload`, `--provider-path TOOLS/bin/providers`
and the explicitly named matching native codec package at its original
adjacent-dependency path. That prepared directory must include `rxfs.rxplugin`;
keep these native inputs unchanged for the job, including when the counts VM's
own provider directory is empty. There is no native optimizer or native encoder
fallback.

`langtools/rxas/tests/self-assemble.crexx` retains its three-argument numeric
interface and adds `INPUT OUTPUT shared CAPABILITIES [WORK [BYTES [PREPWORK]]]`.
The rich route names 1T work/preparation and 1GiB logical bytes per owner;
the orchestrator's `--rich-work`, `--rich-bytes` and `--prepare-work` override
these explicit research requests. Parser source/scan/parse/tree and target-entry
allowances are explicitly 2147483647; the existing physical assembly request
retains its maximum representable allowances. Product defaults stay unchanged.
One request covers the whole module, without per-procedure resets, automatic
cap escalation, retry or strategy fallback. Refusal stops the job for diagnosis.

Every generated module must agree between G1/G2 in binary bytes and deterministic
public result/usage rows. The existing local/provider/caller G fixtures are
compiled once with the frozen research compiler; each generated assembler
encodes the same resulting RXAS. Their exact runtime outputs follow the
maintained independent local/cross hand targets, including argument order,
ordinary-value independence and retained caller state.

`modules.csv` reports each worker's native process elapsed/user/system time and
RSS, rich result/usage, physical usage and separate rich parse/cleanup/render
receive, materialisation and OFF-encoding clocks. `generations.csv` separates
whole-generation orchestration/link/verification elapsed from sums of worker
process/CPU times, peak worker RSS, changed-module count and worst module.
The existing `run_cross_runtime` controller captures each serial worker once;
nested native timing includes worker launch/load/publication/exit and excludes
the controller. There are no warmups or repeated statistical samples in this
full-workload checkpoint. These observations do not establish a production
performance verdict.

After both generations pass, a separate profiling-enabled Release VM replays
the most expensive G1 input using the G1 worker and identical options. Its image
and public ledgers must match G2. The runner requires counts mode, schema-5
complete domains, zero invalid/overflow events and agreement between exact call,
call-path and arity inventories. A fixed top-ten summary gives executed opcode,
exact call-site and branch-site counts with their module/site context. Counts
are diagnostic, not ordinary CPU shares;
profiling bookkeeping can materially perturb call-heavy tools. Raw argv,
stdout/stderr, generation files and profiles remain only in the supplied task
directory. Inspect and report the selected findings, then delete it; commit no
logs, images, timings, profiles or hash bundles.

`tests/performance/levell_rxas_optimise.crexx` is the manual existing-capability
consumer, built with target `levell_rxas_optimise`. Its retained-metadata image is
`BUILD/research/level-l/toolchain/levell-rxas-optimise-linked.rxbin`; invoke the
ordinary profiling-off Release VM with the same filesystem-provider closure:
`VM IMAGE [FILESYSTEM_PROVIDER...] -a INPUT OUTPUT ENGINE CAPABILITIES SELECTION [REPEATS]`.
The five required arguments select `none|current|ssa`, the cleanup capability
tokens and `all|main`; repeats default to one and are bounded to 1–32. One reader
and parsed original owner serve independent cleanup requests. Read, reader
preparation, parse/selection, cleanup, rendering and publication are separate
intervals. Parse and cleanup include their owned-result receive and validity
check; rendering includes its output receive. Scalar usage and static shape
scans run outside those clocks. Engine `none` requires capabilities `all` and
only parses/renders; current/SSA capabilities `none` still perform initial
facts/admission. The fixed diagnostic profile is 1e12 cleanup/render work,
268435456 logical bytes per owner, 1M entries and 5M input-preparation work;
it does not change ordinary 1M-work/64MiB defaults. The plan's external hang guard
is separate, with no automatic retry. Refusal stops repeats and preserves prior
published output. This driver does not execute its output: independent runtime
oracles and timings remain external, and instruction/frame/category counts are
not speed or CPU-share evidence. It adds no CTest timing gate.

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
