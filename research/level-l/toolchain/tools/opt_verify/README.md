# Optimizer verification tools

Read [the constitution](../../OPTIMIZER_RULES.md) and
[the toolchain plan](../../PLAN.md#rperf-verify01--optimizer-oracle-tooling).
These are diagnostic clients, not optimizer implementations. Ordinary producer
sources are never patched. Preparation generates separately linked copies for
measurement and checks them against ordinary current-source owners.

These tools live under `research/level-l/toolchain/`. The commands below use
paths relative to that directory. Set the build and cache variables to absolute
paths for a compatible prepared toolchain. Current production builds provide
the native tools but do not build the archived target and optimizer images.

## Prepare once, then run

Prerequisites: CMake 3.24+, prepared Release native `rxc`, `rxas`, `rxlink`,
`rxbvm`, and a current maintained Level L package/common bytecode cohort.
Reuse existing inputs; no bootstrap preparation target is required or invoked.
The SMT client additionally needs `z3` or `cvc5` on PATH. No Python runtime is
used by these tools. The three fast oracles have whole-process caps of 15
seconds for `scale_probe` and `rxas_smt` and 10 seconds for `diff_oracle`.
The E4-only `real_meter` requires an explicit finite cap for each real RXAS
file. Preparation is separate from every invocation.

```sh
export OPT_VERIFY_NATIVE=/absolute/path/to/native-release-build
export OPT_VERIFY_TOOLS=/absolute/path/to/prepared-research-build
export OPT_VERIFY_CACHE="$OPT_VERIFY_NATIVE/tools/opt_verify"
tools/opt_verify/prepare.sh

tools/opt_verify/diff_oracle
tools/opt_verify/diff_oracle --pass copies --case operand
tools/opt_verify/diff_oracle --check candidate.rxas
tools/opt_verify/scale_probe --calibrate
tools/opt_verify/diff_oracle --calibrate
tools/opt_verify/rxas_smt --before before.rxas --after after.rxas --live-out r0 --smt2 proof.smt2
```

`OPT_VERIFY_TOOLS` selects the current built checkout's five Level L packages,
standard library and two common images in the maintained rich-command order.
Compiler-exit and native-inline declarations are staged only as import metadata.
Generated controls replace each measured owner explicitly with `INPUT` plus
`OMIT package::owner`; no historical temporary research directories are needed.
Use a dedicated cache: canonical preparation refuses leftover metadata from a
different custom cohort and identifies the file rather than deleting it.

An explicit custom cohort remains available by unsetting `OPT_VERIFY_TOOLS`
and setting both `OPT_VERIFY_IMPORTS=/absolute/checked-imports` and
`OPT_VERIFY_CONTROL=/absolute/checked-worker.ctl`. This supplied control is a
checked build input, not an arbitrary old worker: preparation cannot certify
unchanged dependencies by filename alone.

The default cache is `cmake-build-release/tools/opt_verify`. Launchers do not
hide rebuilds inside a timing. Rerun preparation after changing source or the
native/import cohort. Preparation compiles current ordinary and metered owners in
dependency order with separate import roots, and replaces exact modules through
linker controls; it does not rely on duplicate-definition precedence.

## scale_probe

The default ladder is 64, 128, 256, 512, 1024 for intra-procedure and
inter-procedure shapes. Each (capability group, mode, size) has a hard
two-second subprocess cap. A cutoff stops larger sizes only for that series;
other series remain eligible within the whole-tool fifteen-second cap. Unrun
cells are STOPPED_AT_CAP, with PASS_SIZE_CAP or TOTAL_WALL_CAP reasons.
Series run in assign, layout, copies, dead, values, control, input, render
order, with both modes for each group.

The existing input and render stages and six existing capability groups are
measured in fresh isolated requests. The cell cap includes fixture generation,
parsing and every demanded preparation/dependency. Reported Ticks sum exclusive
actual primary-loop/pass-entry visits across that complete request, including
input and demanded preparation; selected/preparation counts are also shown
separately. This prevents a small leaf group from hiding expensive preparation.
Render consumes the validated original parsed module. The existing control
capability also enables its layout dependency. The differential oracle still
qualifies the complete all-six-group pipeline.

Alpha uses only successful completed comparable adjacent measurements, with
both the selected result and completion record present. Missing pairs remain
UNRESOLVED. Complete rows use LINEAR or SUPERLINEAR at the 1.25 threshold;
incomplete rows use STOPPED_AT_CAP while retaining available ratios in detail.
These are finite-range visit observations, not mathematical complexity proofs.
A timeout supplies no fabricated count or exponent. Instrumented wall
microseconds and CPU clock ticks are separate observations; ordinary
observer-off elapsed-time alpha remains unverified.

Only successful selected-pass completion publishes a final total. Interrupted
requests may retain a clearly labelled completed-scope prefix and current
phase; a later invocation could add more work, so that prefix is never used
as a final total or in an adjacent ratio. The native wrapper budgets at most
12.5 seconds for all cell subprocesses and a bounded reporting phase, leaving
launch/output/cleanup room within fifteen seconds.
Expected cutoffs are successful partial observations. A genuine failed child,
malformed record or reporting failure remains a nonzero tool failure.

The public diagnostic form is scale_probe --cell MODE N PASS. PASS is input,
render, values, control, layout, dead, copies or assign. The --generate DIR
form writes Level B and RXAS projections of the same input family. No hidden
build occurs inside any measurement.

The overlay and shared quadratic calibration use the same loop-body insertion
function. Each preparation derives the site list from the current named owners
and checks the required pass seams by their exact forms and occurrence counts.
The insertion supports the owners' reviewed loop forms. Ordinary sources have
no meter imports or branches.
Calibration's same-line nested loops have the independent N*N+N+1 count and
must produce adjacent alpha within 1.9..2.1. Calibration never supplies an
optimizer result.

## real_meter

For a bounded E4 session, prepare with `OPT_VERIFY_TOOLS` and run one frozen
real module per invocation. Set `CAP` to the authorised process budget in
seconds and `DIAG` to a writable directory outside the frozen input directory.
The rich request matches `self-assemble shared all`, including the input
basename, policy and allowances. It ends at rich RXAS publication. Use the
maintained worker to measure materialisation and physical assembly.

```sh
tools/opt_verify/real_meter --ordinary --seconds "$CAP" frozen/module.rxas "$DIAG/ordinary.rxas"
tools/opt_verify/real_meter --seconds "$CAP" frozen/module.rxas "$DIAG/metered.rxas"
cmp "$DIAG/ordinary.rxas" "$DIAG/metered.rxas"
```

Compare the complete `SELFASSEMBLE_SHARED_RESULT` records and checkpoint bytes
from both runs with the ordinary worker's `--checkpoint` run before using the
counts. Set
`OPT_VERIFY_PROVIDER_PATH` to the worker's provider directory when it differs
from the prepared native build. The paired launchers share the same cohort.
Preparation is separate from either run.

Each final scope record reports started and completed invocations. Exclusive
visits count pass entries and iterations of instrumented loop bodies. The
input scope covers reader construction and admission. The self-assembly
rich wall timer starts after reader construction. Cleanup's exclusive visits
cover orchestration outside its preparation and six capability groups.
Cleanup wall time and CPU ticks include the child scopes. Use the ordinary
worker for elapsed-time comparisons. A cutoff or failed request returns a
nonzero status and reports a partial run. Interim scope records are
cumulative closed prefixes. Only a complete run publishes the requested
output path.

## diff_oracle

The default named panel in `fixtures/suite.tsv` covers source compilation,
integer arithmetic/branches/loops/arrays, nonzero process return, stable
command TRACE, the maintained integer-component/overflow/signal identities,
and the maintained coalescing diamond. It is a bounded regression panel, not
all repository CTests. Expected stdout/status are independent fixture oracles.

No-opt uses `rxc -n`, rich cleanup `none`, and `rxas -n`; opt uses normal `rxc`,
all six rich groups, and normal native `rxas`. Execution uses the same ordinary
Release VM/library. Stdout, return status and stderr/TRACE must agree exactly.
The command TRACE fixture captures a deterministic CREXX command, checks its
output independently, and requires nonempty stderr in both arms. It uses the
existing runtime owner and does not qualify source-clause tracing. This does
not restore an obligation to hide
optimized physical addresses or retain every descriptive trace record.

`opt_stage.rexx` checks the canonical typed target before and after a selected
pass/group: bank bounds, operand signatures, label binding and embedded IR
validity. It independently recounts IR uses and definitions and compares them
with `llirgraph.index`; it does not prove arbitrary runtime initialization of
raw RXAS. The rendered RXAS is reparsed and checked before publication in the
same stage invocation; standalone `--check` remains available. `--pass GROUP`
selects one existing capability group for a pass-specific check. Default `all` checks the complete cleanup boundary.

Every optimized arm also uses a generated metered stage on the identical input.
Its emitted RXAS and public cleanup status/work/byte accounting must equal the
ordinary arm exactly. A positive multiply-by-one removal assertion prevents a
correct-but-inactive optimizer from passing the identity fixture.

Calibration B mutates one optimized ITOS register operand in private scratch to
`r999999`; success requires the specific register-bound invariant diagnostic,
not merely a nonzero child exit. The corrupted file is removed immediately and
all ordinary-run scratch is removed by the launcher. No production input changes.

`--bootstrap` is a non-executable future stub. It returns a clear refusal;
these tools do not prepare, build, link, run or compare bootstrap generations.
Bootstrap is outside this three-tool scope.

## rxas_smt

See [the SMT admission and proof contract](SMT.md). The cREXX implementation
uses 64-bit SSA expressions, guarded forward joins and external SMT solvers.
`PROVED EQUIVALENT` is scoped to that admitted fragment; `COUNTEREXAMPLE` includes
concrete integer input values; unsupported or abstract-only differences produce
`UNKNOWN`. No silent pure-function assumption stands in for effects or failure.
Calibration C uses only the three-line `smt-fixtures/calibration-before.rxas`
with `calibration-valid.rxas` (proved) and `calibration-invalid.rxas`
(counterexample), using `--live-out r0 --solver z3`. The other maintained
fixtures describe broader admission controls; they are not a default campaign.
Temporary concrete replay images are disposable.

The [scale baseline](../../BASELINE_SCALE.md) must be the unedited output of the
actual final scale invocation. Never replace an incomplete table with the
quadratic calibration or inferred counts, or label a timed-out run as acceptance.
