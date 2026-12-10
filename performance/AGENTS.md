# Performance workspace instructions

Follow the [repository instructions](../AGENTS.md). Start with the
[roadmap](ROADMAP.md) for selection and closeout, [performance governance](PERFORMANCE-GOVERNANCE.md)
for measurement policy, [decisions](DECISIONS.md) for durable conclusions and
the relevant [technical guide](README.md#technical-pointers).

## Workspace and roadmap

Keep portable correctness-gated workloads in `tests/benchmarks/`, focused
comparisons and microbenchmarks in `tests/performance/` and user-facing
[profiler guidance](../docs/books/crexx_programming_guide/profiling.md) in
the programming guide. Write new or changed performance tools in cREXX Level B.
Read the [B authoring guide](../docs/ai-context/CREXX_LEVELB_AUTHORING.md)
before editing a performance tool, B benchmark or runner. Use the versioned workload in place.

Enter each plausible idea, including speculative ones, in the roadmap before
or during investigation. Record its stable ID, hypothesis, affected surfaces,
semantic risks, evidence needed, disposition and related `NR-*` activities.
Update status and dated notes in the change that starts, completes, pauses or
invalidates the activity. Mark it complete only when its programme exit criterion
is met. An idea entry grants no language, ISA, ABI or architecture authority.

Keep workload definitions here and current status and conclusions in `ROADMAP.md`.
Consolidate decisions, including negative results, rejected options and reasons, in `DECISIONS.md`.
Inspect raw samples, report measurements in conversation and keep lasting
methods, uncertainty, conclusions and limits in the owning document. Delete
completed worklists, superseded reports, raw runs, calibration, temporary output
and generated diagnostics after consolidation. Never archive baseline or verdict bundles.

## Measurement

Establish correctness before timing. Apply the [portfolio policy](PERFORMANCE-GOVERNANCE.md#portfolio-policy)
for the 12-item Tier A portfolio, common-five aggregate, qualified comparators,
RexxCPS sampling, controls and exclusions. Apply the [result modes](PERFORMANCE-GOVERNANCE.md#result-modes-and-labels),
including NetRexx decimal comparability. Keep separate scorecards for throughput,
lifecycle, peak RSS and artifact size. Preserve historical VM labels. Use
compiler-selected `rxvm` for product verdicts (see `PERF-DEC-02`) and concrete `rxbvm` and `rxtvm`
for dispatch comparisons. Count a selected executable only once.

Report the revision, branch, dirty scope, host/OS/CPU, toolchain, generator,
build options, exact workloads/images, VM and optimisation mode, lifecycle,
retained or stripped source/TRACE metadata, commands, warmups and sample counts.
State the serial/parallel policy, correctness, sample statistics, negative/noisy
outcomes and interpretation (observation, inference, upper bound or claim).
Keep benchmark-native metrics separate from harness/process elapsed time.
Run serially unless explicitly measuring concurrency. Match lifecycle and
metadata modes. Reuse a documented baseline when valid for the comparison.
Keep canonical workloads unchanged and give diagnostic variants their own names.

Use the [sampling and environment rules](PERFORMANCE-GOVERNANCE.md#sampling-and-environment)
for formal run counts, pairing, power and host state, and the
[uncertainty rules](PERFORMANCE-GOVERNANCE.md#summary-statistics-and-uncertainty) for outliers and reruns.
Apply the [regression budget and drift controls](PERFORMANCE-GOVERNANCE.md#regression-budget)
and [release-claim gate](PERFORMANCE-GOVERNANCE.md#release-claim-gate). A guard
hit requires the paired rerun, causal review and Adrian’s explicit trade-off decision. Confirm instrumented findings
with paired unprofiled Release wall-clock measurements.

## RXAS preprocessing ownership

Keep the bounded peephole as the permanent first optimisation stage before CFG/SSA. Put an exact,
cheaper local rewrite there when opcode metadata proves it, as with adjacent
non-signalling algebra and mechanical encoding selection. Procedure-wide
liveness, alias/identity, signal paths, hidden cleanup and TRACE observations
belong to CFG/SSA. Do not approximate them with larger windows or tactical scans.
Signalling rewrites need separate instruction-contract proof and approval.
For a queue-bound change compare the same input’s emitted image, records and
instructions entering the graph, graph/SSA size, assembler time and peak memory.
Preserve negative window-size evidence. See the [RXAS guide](../docs/ai-context/RXAS_ASSEMBLER.md).

## Production design selection

Prefer a minimal reproducer and dynamic counts/profile evidence before changing
a hot path. Before the first production-code edit, include a design-selection
section in the owning worklist or decision record. Start with the status quo and
at least two plausible approaches when available. If only one is viable, explain
why the alternatives were rejected. Choose from comparative evidence against
the stated objective. Compare plausible faster architectures and measure scope,
compatibility, migration and maintenance costs. Pause for Adrian before language,
serialized RXBIN, public ABI or architectural decisions. Architecture and format
changes require his explicit selection before production implementation.
Preserve ISA, ABI, signal, reference and debug contracts for P0 work.

Time-box isolated prototypes before selection. With identical inputs and ordinary
Release binaries compare steady state, startup/load, memory, teardown, late
loading/plugins, both VM modes and unrelated hot paths. A complete candidate
remains a prototype until the comparison is recorded. For new runtime caches,
indices, allocations or preparation passes compare plausible eager, lazy and
narrower forms. For each record ownership, invalidation/rebuild, failure and
cross-platform costs. Record chosen and rejected options with reasons. Pause production closeout
to investigate a new portfolio or lifecycle regression.

Define the machine-level ceiling of each new hot primitive before integration.
For pointer/ID equality, a precomputed bit test or a direct bound-target load,
build and measure the exact inline control in an isolated harness. Allocation, graph
traversal, name lookup, portable-reference binding or search on the success path
fails the design gate even if faster than the old implementation. Prove the
primitive at control cost, then measure the integrated opcode and the end-to-end
workload.

## First Release verdict and closeout

The [Level L research exception](../AGENTS.md#performance-governance) applies to
experimental Level L/compiler work. An approved production optimisation follows these steps.

1. Run the minimum focused build and correctness checks needed to benchmark.
2. Freeze immediately and build ordinary profiling-off Release.
3. Measure the smallest decisive end-to-end cells against a documented valid
   unchanged-input baseline. Audit and reuse it. Rerun only for invalidity or
   a necessary bounded drift control.
4. Report the result and stop for Adrian’s verdict. The candidate is provisional
   and revertible. A neutral, adverse or materially noisy result or an unrelated
   regression keeps rework and revert open. Further tuning, harness work,
   prototypes, caches, overlays, broad validation, documentation polish and
   cleanup await his decision.

Adrian’s explicit unattended or overnight direction can replace that pause for named
slices. Replay an adverse or noisy targeted verdict once with unchanged
candidate and measurement shape. If confirmed, summarize both runs, slowdown
and likely changed binary/code shape. Apply any standing disposition Adrian supplied,
perform required QA and continue the named sequence. Redesign, publication
and benchmark changes require separate authority.

After acceptance, remove disposable prototypes and obsolete production code,
rebuild the affected product, run focused checks and required broad CTest,
summarize the decisive comparison and limits, delete run output, update the
roadmap, review the diff and commit when requested. Scale wider portfolio,
Debug/Release, sanitizer and platform checks to the changed surface. Weigh
workload-specific, neutral and negative outcomes across the whole portfolio. Expand to further `006`
audits, baseline repeats, portfolio/harness runs, historical rewrites, sanitizer,
platform, install/package, alternate layouts or overlays only for agreed scope,
a concrete failure or Adrian’s explicit request.
