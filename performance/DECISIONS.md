# cREXX performance decisions and lessons

Status: **enduring decision record; PERF3/POSTPERF and DECIMAL-01 durable
decisions consolidated; Stage 6 authority consolidation complete; KeyAccess
verdicts accepted and closed 2026-09-18**

This file records accepted mechanisms, rejected experiments, lessons and
explicit reopening triggers. It prevents a later performance review from
repeating a closed experiment merely because its evidence is no longer in the
immediate working set. Current measurements remain in `performance/RESULTS.md`;
superseded raw evidence is available in Git history. Keep only selected current
baselines and evidence required by unresolved qualification in HEAD.

## LEVEL-L-IR-01 — initial foundation storage

Retain fixed-width row records behind Level L's checked IR handles. The
[STEP02 mechanism screen](../research/level-l/compilers/PLAN.md)
verified identical values and buffer accounting for rows and packed columns.
Rows constructed faster in those samples; columns slightly favoured field scans
and updates. Both showed warmup trends. This supports the simple initial builder
layout, not a representative compiler performance or peak-memory claim.
Reopen packing/index choices when the paired C/G frontend/backend workload exists.
Keep schema meaning and public handles independent of storage layout.

## LEVEL-L-GAV-01 — withdraw generated actions and text views

The user selected withdrawal of both GAV experiments and restoration of the
qualified `9b86d8f8f` compact-RECORD/boxed-materialisation baseline. The
[toolchain plan](../research/level-l/toolchain/PLAN.md#current-action--off-baseline-and-optimization-capability-assessment)
owns the affected restoration, local qualification and subsequent assessment.

The shared finite kernel emitter produced correct executable B/RXAS semantic
actions in selected minimum controls without a second maintained LR algorithm.
Matched profiling-off Release hand/G controls found only marginal inclusive
parser benefit, with additional generation/bootstrap, code-size and material
grammar-compilation cost. The separately measured frozen-AST ordinal views and
generated facades preserved selected values/spans/lifetimes, but contract and
node binding plus checked owned-text access made the actual inclusive consumer
slower. Functional success and reduced table interpretation did not justify the
added product complexity. Broader GAV delivery qualification was not selected.

Remove the experiment-only runtime/generator APIs, helpers, selectors and claims;
retain generic AST manipulation, shared semantic records and the earlier
qualified compact/boxed, comment and LR repairs. This does not prove that all
generated actions or typed views are unhelpful, nor attribute exclusive CPU or
copy costs. Reopen only for a different demonstrated consumer with an inclusive
benefit hypothesis that repays preparation, generation, binding, ownership,
resource and maintenance costs. Another run or accessor microbenchmark over
the same consumer is insufficient. No follow-on specialization is selected.

## LEVEL-L-OPTCAP-01 — OFF baseline and explicit costly cleanup

The restored compact/boxed OFF assembler is the baseline. The finite
[capability assessment](../research/level-l/toolchain/PLAN.md#current-action--off-baseline-and-optimization-capability-assessment)
retains current as the preferred existing optional cleanup default and SSA as
an explicit alternative; it selects no numeric optimization mapping or default
change. The diagnostic selector gates overlapping mechanisms while preserving
required analyses, rebuilds, ownership and metadata consistency.

Selected full/partial jobs complete at their explicit large finite profile and
preserve independent hand/compiler/runtime outputs. Current and SSA produce
the same selected hand/G output; lower charged SSA work does not establish
lower elapsed time. Initial fact preparation itself has substantial real-G cost, so
turning edits off does not create a cheap stage. Dead removal matters to the
selected instruction reduction and assignment affects frames, but useful full
cleanup still leaves staging above the independent hand target. These are
bounded observations, not exclusive CPU attribution or general optimizer proof.

The admitted unchanged Sieve workload gains no material L runtime benefit:
current keeps its code and SSA only renumbers registers. Its faster external
native control motivates a future fast bounded native-equivalent local stage
before rich analysis, not another mask-tuning campaign. Exact local semantic
scope, independent targets, preparation cost and inclusive benefit must be
selected before that implementation; no new algorithm is authorized here.
Keep optimizer cost separate from program runtime, charged bytes separate from
RSS, and structural counts separate from speed. Legacy-equivalent coverage,
public numeric levels and wider compiler/platform/release qualification remain
open. Raw diagnostic outputs are not retained.

## Consolidated Programme Decisions

These are durable selection boundaries from the completed programmes, not
current release or exact-head performance claims. Completed activity logs and superseded panels are available in Git history.

| ID | Durable decision | Do not infer or repeat | Reopening trigger |
| --- | --- | --- | --- |
| PERF-DEC-01 | PERF3 and `POSTPERF-01` through `POSTPERF-05` are closed. New production performance work requires a separately selected gate and first ordinary profiling-off Release verdict. | A retained idea, old profile, or compiling PoC is not authorization for `POSTPERF-06`. | A current product/profile question is ranked and Adrian selects a bounded gate. |
| PERF-DEC-02 | Keep the versioned portfolio-v3 capability and aggregation boundary. Report product `rxvm` once and concrete `rxtvm`/`rxbvm` only for dispatch comparisons; keep throughput, lifecycle, RSS, and artifacts separate. | Do not pool incomparable workloads, duplicate an executable alias, or reinterpret historical VM labels. | A separately approved portfolio/version change with requalification of affected results. |
| PERF-DEC-03 | Retain the proved C1abc copy/receiver-ownership compiler ladder. Broad aliasing, whole-value replacement, escape, dynamic/interface, or otherwise unproved shapes remain ordinary calls or copies. | Do not replace the supported optimized shape with a broad fail-closed guard, and do not broaden it without lifetime proof. | A current hot supported shape has material evidence and a complete ownership/copyback proof. |
| PERF-DEC-04 | Retain the private locale-aware C4 v3 string-to-number prefilter and the accepted bounded conversion paths. Broad value caching remains unselected. | Do not infer a numeric-context cache, public ABI span, or value-layout change from the private prefilter result. | A current residual census shows material same-source/same-context conversions after existing proof consumers. |
| PERF-DEC-05 | Reuse the immutable CFG, signal policy, sparse component/value proof, and transactional rewrite services for bounded RXAS consumers. Keep exact local normalizations in the cheap peephole. | Do not recreate dense whole-procedure scans or duplicate proof authorities for one optimization. | A selected consumer demonstrates that the shared proof lacks a required semantic fact or cannot scale. |
| PERF-DEC-06 | Dynamic PARSE uses exit-owned compiled-pattern lowering through existing instructions; no new instruction was justified. Generic scalar access and bounded late-profitability consumers completed their governed verdicts. | Do not reopen an opcode or broad late-inline programme merely because the historical alternatives remain replayable. | A new semantic requirement or current profile establishes a material gap the existing instruction/proof surface cannot represent. |
| PERF-DEC-07 | Storage/List and related graph deficits are product evidence for a Level G ownership/nested-container decision. They are not common-score cells or benchmark-local speed-patch authority. | Do not weaken Level B ownership, comparisons, or workload equivalence to improve a score. | Adrian selects a product ownership/lifetime contract and equivalent control. |
| PERF-DEC-08 | JIT/MIR/LLVM, VM handler placement, and broad ISA migration remain deferred research. | Do not treat a historical handler-layout result or external JIT reputation as a product selection. | The accepted non-JIT product has a current material residual gap and Adrian opens the architecture gate. |
| PERF-DEC-09 | Concurrency product capability, portability, and publication moved to `concurrency/`; performance retains only workload and regression evidence. | Do not infer current concurrency product status from historical Gate E/F labels in the PERF3 ledger. | A selected concurrency change needs a governed performance verdict under the current concurrency contract. |

## BETA6-PERFORMANCE-DECISION-2026-09-18 — performance after functional completion

Adrian selects Beta 6 (2027-03-31) as the Performance Beta, following core
completion on 2026-11-30 and platform functional completion, including baseline
Levels G/L, on 2027-01-31. Core includes Level C and polymorphism; Level C means
complete compatibility coverage except individually approved "won't implement"
features. Applications, practical tools, LLM consumers and showcases form a
parallel asset track through RC1 on 2027-04-15. Release 1 remains 2027-05-01.

The [release plan](../docs/release-1-plan.md) owns the scope contracts,
acceptance criteria and dates. The [performance roadmap](ROADMAP.md) owns the
candidate queue, including adaptive procedure-result memoization (VM-MEMO-01),
static-fusion ownership, other evidence-backed specialization and compiler,
RXAS, runtime and lifecycle work. Phase selection does not approve every
candidate, a new public purity assertion, ISA or transported-proof contract.
Preserve the first Release verdict and explicit architecture gates; settle
public contracts before January's platform freeze or obtain an explicit scope
exception. Negative experiments remain valid outcomes. April qualifies the
candidate rather than continuing open-ended performance implementation.

## OPT-BOUNDARY-DECISION-2026-09-18 — retain documented compiler and RXAS contracts

Adrian accepts imported inlining as an RXC-owned concern. Retain the optional
I6/I7 compiler-IR transport and document its template/executable coherence
obligation; it is not an RXAS proof input. This disposition is closed, rather
than a pending request to disable or redesign imported inlining. Preserve and
consistently extend the compiler's structured AST rewriting, including Level C.

Adrian also accepts the documented RXAS status-bit assertion semantics as part
of the public instruction contract. No new restriction is selected.

The incoming-alias defect is a separate correctness repair. RXAS maintainability
and VM fusion ownership are separately proposed in the
[follow-up review](../docs/planning/release-1/optimization-maintainability-and-fusion-ownership.md);
these accepted boundaries do not authorize its new ISA/architecture choices.

## KEYACCESS-DECISION-2026-09-18 — accept, retain and close

Adrian accepted both first Release verdicts on 18 September 2026 with the
direction **"Accept, retain and close"**. Retain the implementations introduced
in `8ebdc5f26f4072e0493885d10ed34910e6815eb8`; KEYACCESS-01, KEYACCESS-02 and the
PERF-CLOSEOUT-02 maintainer-review item are closed.

- KEYACCESS-01: retain incremental maintenance of the
  existing hash index for write/delete lookup. The recorded Windows Release
  50,000-key insert workload improved from 379.952295 s to 2.028873 s, about
  187x. Preserve full-key collision checks, replacement offsets, transaction
  semantics and invalidation at rollback/compaction/reopen/reset boundaries.
- KEYACCESS-02: retain `NOT_FOUND` as an ordinary
  lookup result without per-miss error-log I/O. The recorded Windows Release
  negative-lookup workload at 500,000 active keys improved from 198.232571 s to
  10.640404 s, about 18.6x; the missing/present ratio fell from 17.97x to 0.95x.
  Preserve full-key verification and logging for actual parameter, I/O, memory
  and corruption failures.

Git history retains the original worklists, samples and correctness evidence. This acceptance does not turn those Windows workloads
into a cross-platform or portfolio performance claim. Normal release-candidate
qualification remains separate; no unchanged benchmark rerun is required by
this decision. Reopen only for a reproduced correctness regression or a current
material workload finding selected for a new bounded review.

## DECIMAL-01-DECISION-2026-08-18 — retain current `mc_decimal`

Decision: **no change**

Keep the current Mike Cowlishaw `decNumber`-based `mc_decimal` provider with
the existing `DECDPUN=8`, `DECNUMDIGITS=64`, `DECBUFFER=64` configuration. Do
not select libmpdec, retuned decNumber, decQuad, a fixed/arbitrary hybrid, a
new plugin ABI or another production provider from this panel.

This decision closes the complete first candidate panel on the Apple M5
profiling-off Release product. All candidates were correctness-qualified for
their claimed boundary before their performance result was interpreted.

### Rejected experiments

| Candidate | Correctness/capability boundary | Decisive performance result | Disposition |
| --- | --- | --- | --- |
| D2 retuned `decNumber` | All 48 composed builds passed the full provider contract | Best balanced build was 0.23% slower at Common-18 and 1.67% slower at Classic-9; best isolated gain was only 2.70% and lost 1.74% in the other context | Closed before formal L1 and L2/L3 |
| D3 `decQuad` | Common-18 and Classic-9 checksums and lifecycle passed; fixed at 34 digits; contexts above 34 unsupported; native power unavailable | Adapter arithmetic was 44.40%/64.76% slower and direct-core arithmetic 49.28%/66.73% slower at Common-18/Classic-9 | Closed before formal L1 and L2/L3 |
| D4 libmpdec 4.0.1 | BSD-2-Clause, supported macOS/Linux/Windows toolchains, provider contract and lifecycle passed | Formal adapter arithmetic was 41.66%/26.28% slower; matched-capacity direct core remained 21.90%/5.30% slower at Common-18/Classic-9 | Rejected at formal L1; no L2/L3 |

The D2 48-build grid already covered `DECDPUN` 3, 4, 8 and 9;
`DECNUMDIGITS` 18, 34 and 64; and `DECBUFFER` 20, 36, 64 and 128. Do not
repeat this same grid under the same implementation, compiler class, VM value
contract and host class.

The D3 compact 16-byte representation improved isolated copy/clear and some
context-sync work. That is not evidence for a hybrid: conversion and comparison
were slower, arithmetic was materially slower, the provider is capped at 34
digits, and decQuad supplies no native power operation.

Libmpdec's licence and platform support were acceptable. Its rejection is a
measured performance decision, not a licensing, portability or correctness
rejection.

### Lessons learned

1. A modern library, good maintenance record or favourable published
   microbenchmark is useful for prioritising a test, but does not predict its
   cREXX result. The VM value contract, context mapping, conversion and
   allocation path must be measured through the real adapter.
2. Direct-core and adapter measurements answer different questions. The
   libmpdec double-check showed both a library/kernel disadvantage and extra
   view/commit cost; the decQuad direct-core result showed that removing
   adapter suspicion did not rescue its arithmetic.
3. Smaller decimal values can improve movement without improving the product.
   Copy/clear or sync wins cannot compensate for large arithmetic, conversion
   or semantic-coverage losses.
4. The present decNumber configuration is already near the useful local
   optimum for the tested Common-18 and Classic-9 arithmetic. All `DECDPUN=8`
   variants ranked above the other limb sizes, while changing value capacity
   or temporary-buffer size within that group produced only small mixed or
   adverse results. Smaller or larger limb choices were materially slower,
   not hidden opportunities.
5. Correctness checksums are gates, not performance evidence. They establish
   comparable work; current elapsed/throughput samples determine the speed
   verdict.
6. Low-cost calibration should precede a formal campaign. When no candidate
   approaches the predeclared 10% credible-headroom or two-mode 15% L1 gate,
   more rounds and L2/L3 work are not justified.
7. A contaminated host interval invalidates the whole balanced block. The
   XProtect-overlapped D2 attempt was not trimmed or statistically repaired;
   the decision uses the subsequent clear-host replacement only.
8. Negative evidence is a product result. Retain the compact decision and
   decisive raw tables, while allowing superseded calibration/build noise to
   be removed during the separately governed Stage 7 clean-down.

### Reopening triggers

Reopen decimal-provider performance work only if at least one of these is
true and the candidate can still meet the existing correctness and progression
gates:

- a materially new upstream arithmetic implementation or algorithm is
  available, rather than a packaging or minor-version refresh;
- a separately approved VM value/ownership contract removes the measured
  adapter view/commit, allocation or copying cost;
- supported target hardware or a compiler gains relevant native decimal or
  wide-integer acceleration, with evidence that changes the direct-core
  expectation;
- current application profiling shows decimal work has become a material
  end-to-end bottleneck and defines a representative workload absent from this
  panel;
- a new fixed/arbitrary design supplies a correctness-preserving fallback and
  demonstrates enough direct-core and adapter headroom to repay tagging,
  promotion, fallback, lifecycle and code-size cost; or
- independently reproduced results on a supported platform show a credible
  path to the predeclared L1/L3 thresholds.

The following are not reopening triggers by themselves:

- another run of the same D2 macro grid;
- a larger sample count intended to promote a 0-3% calibration signal;
- a favourable comparison-only, copy-only or sync-only microkernel;
- smaller value size without arithmetic and semantic coverage;
- a library's name, age, popularity or published result on different work;
- unchanged-output or historical checksum identity; or
- the absence of a production integration attempt for a candidate that failed
  its progression gate.

### Evidence retention

The rejected candidate sources, calibration runs and temporary worklists are
available in Git history. This decision and its reopening triggers remain in
HEAD; no rejected decimal backend is part of the normal product build.

## VM-STARTUP-01: accepted registry lookup indexes

The registry-index repair was accepted on 12 October 2026. Per-context indexes
accelerate lookup while canonical metadata remains the authority. Cleanup uses
the owning allocator worker scope and restores the caller's worker. Permanent
regressions check actual successful frees, partial allocation failures while a
different context is active, canonical registry targets and final teardown.
No public layout, graph or dispatch policy changes were made.

The accepted paired local Release observations showed about 79% extended and
63–65% bare startup elapsed reduction, with host activity and short-process
variance disclosed. This is startup evidence, not general throughput or
cross-platform performance. Focused Release/Debug each passed 78 tests; normal
Release covered 3,129 tests through 3,127 passes plus replay of two upstream
fixture corrections (FORTRAN collection input and RexxScript dotted stem).
AC-01–09 closed for that bounded repair. This does not establish a new sanitizer,
release or platform result. Raw samples and the completed review worklist are
removed; the lifecycle harness and regression sources remain reproducible.

## VM-FINALIZER-SCAN-01 — selected TLS admission gate

Adrian selected this bounded native repair and accepted its first matched
ordinary profiling-off Release improvement for the selected call-heavy
workload. Retain the implementation; directly affected native and public
embedding controls complete bounded local source/functional qualification. The
[toolchain plan](../research/level-l/toolchain/PLAN.md) owns the separate Level L
two-generation/profile checkpoint; native scan savings do not resolve its FLOW
logical-byte refusal or authorize a larger analysis cap.

Retain one never-reset thread-local latch with one native data owner. Shared
setters and existing rare native payload COPY/BCOPY and hook branches mark
admission of any operations descriptor, including one whose current finalizer
is null. A false latch certifies that native payload operations have never
entered that thread; `free_frame` may then skip only its owned-local and `a0`
payload scans. The first admission permanently enables the original scan for
that thread, even after the last payload is cleared. It is a conservative
optimization certificate, not observable VM state or an ownership count.

The reviewed alternatives are:

- **Status quo:** retain unconditional recursive scans. This remains the
  conservative fallback after native descriptor admission.
- **Worker sticky flag:** exact allocator-owner lookup does not identify
  interior frame values or attribute-array elements. A conservative unattributed
  fallback is sound but broadens contamination; owner indexing is outside the
  minimal candidate.
- **Per-frame flags, live counts or generations:** these can recover precision
  after native payloads occur, but require ownership propagation, balancing or
  clean-entry and transfer proofs. Their extra state and cost are not selected.
- **TLS sticky admission:** selected because current raw MOVE is owner-local,
  ordinary cross-worker transfer materializes receiver-owned values, and rare
  payload installation/copy paths can record admission without new dispatch,
  scalar, MOVE or attribute-loop tracking. Unknown whole-block ingress must
  retain fallback rather than be treated as clean.

Keep signal policy/unwind, reference lifetimes, invocation cleanup and other
frame retirement work unconditional. Preserve once-only native cleanup and
existing finalizer timing semantics. No ABI, ISA, value/frame layout or ownership
change is selected. A thread that admits a native descriptor loses this fast
path for the rest of its lifetime; the accepted benefit remains workload-specific.

Focused admission/retirement and public embedding correctness, source review
and the mandatory first Release verdict are complete for the selected local
scope. Adrian authorized continuation with the separately owned Level L state
compaction. Broad performance, platform and sanitizer campaigns are not
implied. The accepted result establishes neither general throughput, platform,
sanitizer or release qualification nor completion of the Level L
two-generation/profile checkpoint.
