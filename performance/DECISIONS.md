# cREXX performance decisions and lessons

Status: **enduring decision record; PERF3/POSTPERF, DECIMAL-01, KeyAccess,
2026-12-06 RXVM engine closeout (`PERF-JIT-01`, `PERF-JIT-01-AOT`, `VM-MEMO-01`,
`VM-FUSION-OWNERSHIP-01`, `VM-QUICKEN-REVIEW-01`, `VALUE-CACHE-01`, and
`PC-AC-04/07`), and 2026-12-09 `RXAS 1.0` / `RXBIN 008` / `RXFORGE-01`
architecture updates consolidated and closed**

This file records accepted mechanisms, rejected experiments, lessons and
explicit reopening triggers. It prevents a later performance review from
repeating a closed experiment merely because its evidence is no longer in the
immediate working set. Current measurements remain in `performance/RESULTS.md`;
superseded raw evidence is available in Git history. Keep only selected current
baselines and evidence required by unresolved qualification in HEAD.

## Level L contract ownership

For [#766](../research/level-l/compilers/PLAN.md), keep source-type and
argument specialisation in B and G. Leave physical register compaction to
`rxas` and budgeted cross-module expansion to `rxlink`. Cloning a helper at
every call site can multiply assembler work. A void call with no formals
can trigger a graph rebuild without any argument or result to specialise.
Retain those calls in the compiler. Revisit the division only with a
specific remaining opportunity in the linked code and a measured benefit
across the toolchain or at execution.

The [selected research plan](../research/level-l/toolchain/PLAN.md#active-strategy)
owns the reopened bounded Rexx/native/LLVM comparison and static RXPA delivery. Its
[stopped-approach record](../research/level-l/toolchain/PLAN.md#stopped-approach)
replaces the former interpreted performance programme.

Keep schema meaning, exact constants and public checked handles independent of
private storage layout. The [IR guide](../langtools/doc/ir-design.md#saved-forms-and-numeric-storage)
owns numeric storage and lossless forms; the
[RXAS guide](../research/level-l/toolchain/langtools/doc/rxas-design.md#compose-target-optimization) owns
retained service selection, validation, resource and ownership contracts.
Those implemented controls remain useful. The comparative experiments require
their own matched duties and do not restart the stopped campaign.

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
| PERF-DEC-08 | Production opt-in `--jit` (`interpreter/jit/`) and standalone zero-LLVM `rxforge` (`crexx --forge`) native AOT executables (superseding `.rxnative` sidecar bundles under `RXFORGE-01`) are accepted across `rxvm`, `rxlean`, and `rxwasm`, and `profile-20` remains the default handler panel (`PERF-JIT-01-DECISION-2026-12-06`, updated by `RXFORGE-01`). The [LLVM/RXIR and static RXPA track](../research/level-l/toolchain/PLAN.md#active-strategy) remains governed by its own plan; broad host-opcode ISA migration remains unselected. | Do not require LLVM at runtime for ordinary or `rxforge`-linked execution, and do not reintroduce `.rxnative` sidecars or expand public RXBIN opcodes where `interpreter/jit` / `rxforge` suffice. | Separate VM/ISA changes require their own architecture decision. |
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
embedding controls complete bounded local source/functional qualification.
The [VM contract](../docs/ai-context/RXVM_INTERPRETER.md) retains ownership,
finalization, signal and worker-isolation duties.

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
scope. Broad performance, platform and sanitizer campaigns are not implied.
The accepted result establishes no general throughput, platform, sanitizer or
release qualification.

## PERF-JIT-01-DECISION-2026-12-06 — accept production `--jit` and `.rxnative` AOT, retain `profile-20`, and close `PERF-JIT-01`

Adrian approved the comprehensive RXVM engine performance closeout on
6 December 2026 after merging `rxvm` into `develop`. Retain the two-layer
production native execution architecture in `interpreter/jit/` across both
`rxtvm` (direct-threaded) and `rxbvm` (portable switch):

1. **Zero-LLVM core runtime (`rxvm_jit_auto.c`, `rxvm_jit_loader.c`)**: pure
   C11 runtime linked into `rxtvm`, `rxbvm`, `rxvme` and `rxbvme` with zero
   overhead when neither `--jit` nor a matching `.rxnative` bundle is active,
   `ctx->reaper.jit_pin_depth` frame-reaper pinning across native calls, and
   exact frame/numeric/signal deopt reconstruction.
2. **Optional adjacent LLVM ORC plugin (`rxvm_jit_orc`)**: enabled by
   `CREXX_ENABLE_JIT=AUTO|ON|OFF`, serving `--jit` (hotness detection,
   background ORC compilation, per-procedure `.o` object cache) and build-time
   `--compile-aot[=out.rxnative]`.
3. **Zero-LLVM precompiled `.rxnative` AOT bundles**: validated in `< 0.2 ms`
   against VM ABI version and loaded module/constant-pool FNV-1a digests,
   discoverable automatically as `<stem>.rxnative` sidecars or explicitly via
   `--native <file>` (suppressed by `--no-native` or `--no-jit`). Static AOT
   selection uses reachable call-graph cycle/loop hotness and orphan-helper
   pruning so cold one-shot setup and helper-dominated wrappers remain in the
   interpreter.
4. **Handler placement (`PERF-JIT-01-AC03`)**: paired Mac ARM64 Release
   `profile-20` vs `profile-30` measurements (`RESULTS.md`) show `profile-20`
   keeps binaries ~110–126 KiB smaller (`2.22 MiB` vs `2.33–2.34 MiB`) and wins
   on branch/call-dense `Richards` (`+6.1%`) and `Queens` (`+8.2%`), while
   `profile-30`'s main uncompiled gain (`Base64 v2`) is superseded by `--jit`
   (`12.2x`) and `.rxnative` AOT (`14.7x`). Retain `profile-20` as the default
   handler panel (`CREXX_VM_HANDLER_PANEL` remains configurable for Linux GCC
   or platform experiments).

On the 16-workload `portfolio-v3` throughput set plus 66-module `rrxasopt`
(`RESULTS.md`, Mac ARM64 Release), `rxtvm` achieves **1.56x** cold `--jit`,
**1.84x** warm `--jit`, and **1.98x** `.rxnative` AOT geometric mean speedup
(`rxbvm`: **1.57x** cold `--jit`, **1.80x** warm `--jit`, **1.93x** `.rxnative`
AOT), with `.rxnative` adding only **~1.1 MiB** peak RSS versus **~26 MiB** for
live LLVM ORC. `PERF-JIT-01` (`AC01–AC05`) and `PERF-JIT-01-AOT` are closed;
hosted Linux GCC Release and `RC1` candidate verification remain part of normal
`PERF-RELEASE1-01` qualification.

> **Architecture update (`RXFORGE-01` & `RXVM-CLEANUP-01`, 2026-12-08):** The
> `.rxnative` sidecar format and `rxvm --compile-aot` / `--native` / `--no-native`
> flags documented in the 2026-12-06 closeout above were superseded by standalone
> **`rxforge`** (`crexx --forge`) native AOT executables linked directly against
> precompiled `librxstdlib_forge.a` (`rxvm` profile), `librxlean_forge.a`
> (`rxlean` profile), or `librxlean_forge_wasm.a` (`rxwasm` profile), with zero
> runtime LLVM dependency. Under `ISA-1.0` / `RXBIN 008` and `RXVM-CLEANUP-01`,
> legacy `NR-09` superinstructions and private load-time `R1`/`R2` fusions
> (`PRIVATE_R1_RELINK` / `PRIVATE_R2_COPYATTR1`) were also retired in favor of the
> orthogonal 530-opcode `RXAS 1.0` ISA, COW value copies, `--jit`, and `rxforge`.
> Historical 2026-12-06 benchmark figures in `RESULTS.md` remain retained as
> point-in-time evidence.

## VM-MEMO-01-DECISION-2026-12-06 — satisfied via proved JIT/AOT memoization; close `VM-MEMO-01`

`VM-MEMO-01` is delivered and closed inside `interpreter/jit/rxvm_jit_auto.c`:
a bottom-up call-DAG bytecode purity analysis proves `PURE_SCALAR` and
`PURE_READONLY` (with 8-bit attribute-write epoch invalidation) without source
annotations or transported compiler assertions, pairing a bounded 64-slot
direct-mapped cache with an automatic `< 32 / 256` hit-rate disable gate
(`memo_dis` verified at zero steady-state drag on 66-module `rrxasopt`). A
separate interpreter-only memoizer is unselected.

## VM-FUSION-OWNERSHIP-DECISION-2026-12-06 — retain private `R1` and `R2` image fusions; close `VM-FUSION-OWNERSHIP-01`

Matched profiling-off Release controls (`CREXX_VM_DISABLE_STATIC_FUSION` =
`none`, `r1`, `r2`, `all` across `rxtvm` and `rxbvm`; `RESULTS.md`) show that
retaining `R1` (`PRIVATE_R1_RELINK_REG_REG`) and `R2`
(`PRIVATE_R2_COPYATTR1_REG_REG_INT`) speeds up `List` by **1.57x** (`rxtvm`) /
**1.38x** (`rxbvm`), `Bounce` by **1.09x** / **1.08x**, and 66-module
`rrxasopt` by **+3.8%** / **+2.8%**, with no regression on scalar/control
workloads. Because `rxvm_prepare_execution_image` specializes only the
process-local `execution_image` while keeping `segment.binary` canonical for
disassembly, signal unwind, debug and JIT decoding, neither removal nor public
RXBIN ISA promotion is warranted. Retain as-is and close `VM-FUSION-OWNERSHIP-01`.

## VM-RUNTIME-CLOSEOUT-2026-12-06 — close remaining VM runtime review items and `PC-AC-04/07`

1. **`VM-QUICKEN-REVIEW-01` — closed (no new quickener selected)**: `RXBIN 007`
   graph-bound `srcmethodsel`/`srcfprocsel` caches plus `--jit`/`.rxnative` AOT
   cover runtime specialization without mutating shared bytecode handlers.
2. **`VALUE-CACHE-01` — closed (numeric runtime cache unselected)**: static
   RXAS M01 component-derivation SSA already removes repeated `ITOS`/`FTOS`/`DTOS`
   with zero runtime branch overhead; intrinsic UTF-8 normalization certificates
   shipped separately via `UNICODE-CERT-01` (merged to `develop`).
3. **`VM-PROFILER-COST-01` & `VM-REF-RETIRE-01` — closed**: production
   `langtools/perf/rxbvm_audit` (`ITIMER_PROF` + `O(1)` deterministic census)
   addresses practical hotspot attribution without perturbing `--profile=counts`,
   and `VM-REF-RETIRE-01`'s ancestor-mark skip is retained without adding extra
   physical-backing retirement state.
4. **`PC-AC-04` & `PC-AC-07` (`PERF-CLOSEOUT-01`) — resolved**: Adrian's
   6 December 2026 closeout waives an isolated replay of the superseded August
   `81f15918` commit on Linux in favor of qualifying the merged `develop`
   baseline on hosted Linux (including `SAN-016` Memcheck and diagram `AC09`).
   Among the former weak rows, `Permute` (`0.922 s` `--jit` / `0.974 s`
   `.rxnative` vs NetRexx `1.055 s`) and `Havlak` (`0.440 s` stock / `0.362 s`
   `.rxnative` vs CPython `1.474 s`) now lead their comparators; `DeltaBlue`
   (`0.349 s` `.rxnative`), `Towers` (`1.927 s` `.rxnative`) and `CD` (`3.612 s`)
   are closed for the RXVM engine, with remaining nested-object/container
   overhead explicitly owned by the Level G ownership track (`PERF-NEXT-01` /
   `PERF-DEC-07`).
