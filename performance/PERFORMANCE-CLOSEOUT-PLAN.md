# Performance closeout plan

Status: **Complete and closed 2026-12-06** (Stages 1–7 and `PC-AC-01` through
`PC-AC-07` resolved; ongoing Release 1 candidate verification tracked under
`PERF-RELEASE1-01` in [`ROADMAP.md`](ROADMAP.md)).

## Vision and intended outcomes

Close the completed PERF3/POSTPERF programme with one correctness-gated,
platform-labelled scorecard, honest capability/comparison boundaries, durable
accepted/rejected decisions and a compact reproducible baseline. No new
compiler, RXAS, VM, language, RXBIN, ABI or architecture programme is authorized.

The [Release 1 plan](../docs/release-1-plan.md) owns dates and product scope;
[ROADMAP.md](ROADMAP.md) owns current performance candidates. Platform features
freeze at Beta 5 (2027-01-31), optimization implementation at Beta 6
(2027-03-31), followed by April candidate qualification. The historical Apple
scorecard does not qualify those later candidates.

## Acceptance criteria

- [x] **PC-AC-01 — frozen product:** the named combined source candidate is
  `81f15918676d92a7d3e88954d94779ed759e9db8`; portfolio-v3 was reviewed and
  correctness-qualified before measurement. Evidence: the final
  [qualification summary](RESULTS.md).
- [x] **PC-AC-02 — provider and concurrency decisions:** retain `mc_decimal`;
  rejected tuned-decNumber, decQuad and libmpdec outcomes and reopening triggers
  are in [DECISIONS.md](DECISIONS.md). The unchanged Mac concurrency timing
  replay is waived; prior Windows QA-D is not repeated without changed inputs
  or a concrete inconsistency.
- [x] **PC-AC-03 — Apple scorecard:** all 89 qualified cells, exact workload
  and runtime identities, serial samples, noise dispositions, separate timing,
  RSS, lifecycle and artifact results remain in the final bundle. Report genuine
  Rexx ports, adaptations and Java/CPython controls separately.
- [x] **PC-AC-04 — Linux disposition:** Adrian's 2026-12-06 RXVM closeout
  waives an isolated replay of the superseded August `81f15918676d92a7d3e88954d94779ed759e9db8`
  commit on Linux in favor of qualifying the merged `develop` baseline through
  normal hosted Linux CI/release gates (including `SAN-016` Memcheck and
  diagram `AC09`), without relabelling newer runs as `81f15918`.
- [x] **PC-AC-05 — consolidated authorities:** README, RESULTS, DECISIONS,
  PERFORMANCE-GOVERNANCE and the live project/performance roadmaps own their
  respective subjects. Completed programme logs are available in Git history.
- [x] **PC-AC-06 — compact baseline:** final manifests, source/tool/runtime
  identities, consolidated tables, host/build provenance, correctness outcomes
  and benchmark-source contracts remain reproducible from `develop` without
  transient or ignored build forests.
- [x] **PC-AC-07 — weak-row dispositions:** bounded dispositions recorded in
  [`DECISIONS.md`](DECISIONS.md#vm-runtime-closeout-2026-12-06--close-remaining-vm-runtime-review-items-and-pc-ac-0407):
  `Permute` (`0.922 s` `--jit` / `0.974 s` `.rxnative`) and `Havlak` (`0.440 s`
  stock / `0.362 s` `.rxnative`) now beat their comparators; `DeltaBlue`,
  `Towers` and `CD` are closed for the RXVM engine, with remaining nested
  object/container ownership questions explicitly tracked under Level G
  (`PERF-NEXT-01` / `PERF-DEC-07`).

## Implementation steps

1. **Stage 1 — complete** (AC-01): freeze the combined source candidate.
2. **Stage 2 — complete** (AC-02): retain current-provider measurements and
   the explicit unchanged Mac concurrency replay waiver.
3. **Stage 3 — complete** (AC-02): reject the measured decimal alternatives;
   retain the production provider and enduring reasons.
4. **Stage 4 — complete** (AC-01/03): review portfolio-v3 sources, comparability,
   optimizer resistance and correctness before timing.
5. **Stage 5 — complete** (AC-03/04): Apple scorecard retained and historical
   exact-commit Linux replay superseded by current `develop` hosted Linux
   qualification (`DECISIONS.md`).
6. **Stage 6 — complete** (AC-05): consolidate status, results and decisions.
7. **Stage 7 — complete** (AC-05/06/07): superseded runs, checksum forests and
   obsolete worklists removed; weak-row dispositions and December 2026 RXVM
   closeout recorded in [`RESULTS.md`](RESULTS.md) and [`DECISIONS.md`](DECISIONS.md).

A correctness, equivalence or capability-label defect returns the affected
cell to source review. Version any changed workload/timing boundary and rerun
only the affected scope; never pool pre- and post-revision results.

Overall closeout remains open while any criterion above is unmet. Commit,
publication and release qualification are separate authorized actions.
