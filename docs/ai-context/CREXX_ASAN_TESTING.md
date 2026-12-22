# CREXX ASan and LSan Testing

Use `tools/asan-run.sh` for AddressSanitizer and LeakSanitizer runs. Do not
hand-run broad ASan builds or ctests unless the runner itself is broken.

Select the test purpose before invoking the runner. Routine scheduled assurance
uses the hosted `daily` gate. Run the paired RXVM checks and the remaining
`components` checks once each. Instrument the VM, native providers and small
native-tool panels for memory, lifetime, failure and teardown tests. Prepare VM
bytecode with the ordinary producers described below. Language conformance and application behavior belong
to ordinary functional QA; rerunning that whole matrix under ASan is not the
routine leak strategy. Add a sanitizer test to `daily` only for a reviewed native
memory boundary or an actual first-party memory regression. The runner's legacy
bare-command default is the broad `full` profile, so always pass `--profile`
explicitly. Full original-producer assurance is reserved for an explicit
release/broad gate or a concrete finding whose native failure mechanism cannot
be reproduced or qualified faithfully with focused checks.

An ordinary host may prepare the donor and assemble sealed VM inputs.
Commands in the instrumented component build use their local native
producers. In particular, the compiler can load an instrumented plugin
during a Unicode worker build, and the instrumented Forge owns native
archive emission. Retain the donor identity for fixture validation.
See [SAN-QA-034](../SANITIZER-WORKLIST.md#san-qa-034--component-preparation-crosses-the-asan-provider-boundary).

The native component panel requires the five mainframe I/O simulations on
both hosts. The two handler modes, ordinary and batch streams, and console
signals run against the maintained [host fixtures](../../platform/tests/Mainframe.cmake).
Linux uses the test-only `funopen` adapter for the BSD stream callbacks. These
checks cover host-side byte conversion, error delivery and resource cleanup.
Guest and SDK acceptance remain separate.

At a full functional baseline, finish focused repairs and rerun their failing
ordinary tests first. Freeze the candidate and pass the complete ordinary
regression suite once before running the bounded two-platform `daily` memory
panel. A targeted maintained sanitizer command is appropriate earlier only to
diagnose or verify an actual native-memory finding; it does not turn the entire
functional suite into an ASan suite. An open `SAN-nnn` item retains its agreed
closure requirements and cannot be described as sanitizer-clean.

The hosted core gate explicitly uses `ENABLE_LLAMA=OFF`. Adrian clarified on
15 September 2026 that sanitizer QA covers first-party cREXX code, not upstream
llama.cpp or CUDA. Do not add CUDA SDK/backend builds to this gate. Separate
adapter ownership checks may instrument our bridge/RXPA code while linking an
ordinary uninstrumented engine; record that boundary and use ARM Mac where
practical. This does not waive first-party findings or claim coverage inside
an uninstrumented dependency. See the native-inference pipeline plan for the
remaining adapter/platform acceptance and the worklist for SAN-009's retained
16 September closure evidence.

## Targeted RXVM qualification

Start with the ordinary Ninja Debug build of this checkout on macOS or Linux.
Enable testing, both VM cores and the LLVM backend, with `ENABLE_LLAMA=OFF`.
The ordinary build supplies the bootstrap tools and selected bytecode inputs.
It may use a validated `CREXX_BOOTSTRAP_DIR` or build the host from source.
Use the same Node.js toolchain as hosted QA. Set `CREXX_NATIVE_QA=ON`
before configuring and retain it for the runner. This checks each selected
CTest command before execution and rejects missing commands or a Python
interpreter. A positive CTest deadline in the non-measurement inventory also
fails qualification. The shell runner calls `tools/sanitizer-fixtures.cjs` for the
donor and native audit, and `tools/sanitizer-policy.cjs` for the prerequisite
plan, test inventory and JUnit results.

```sh
export CREXX_NATIVE_QA=ON
tools/asan-run.sh --phase rxvm --build-dir cmake-build-debug --build-jobs 8 --test-jobs 8
```

By default the command builds `qa-rxvm-inputs`, including the initializer lineage
fixture, seals the donor and creates two fresh instrumented trees.
With verified packages, `--vm-fixtures <restored-fixtures>` instead stages
the matching images in a private donor. It leaves the ordinary Debug tree
free of imported Release images. For this option preserve the restore job's
`CREXX_QA_PROFILE` and exact `CREXX_QA_DSL_REVISION` for key validation.
For a required reuse check, configure a **fresh** ordinary Debug directory
with `-DCREXX_BOOTSTRAP_DIR="$QA_IMPORT/host"` and
`-DCREXX_QA_PROVIDER_BYTECODE="$QA_IMPORT/product"`, using the composed
prefix from the verified package restore. Run the following with the restore
environment intact.

```sh
tools/asan-run.sh --phase rxvm --build-dir cmake-build-debug \
  --vm-fixtures "$QA_IMPORT/fixtures" --require-vm-packages \
  --build-jobs 4 --test-jobs 4
```

The runner checks the source key, complete fixture set, four provider
images and their bootstrap pair before staging. A missing required input
fails before any ordinary build. The hosted `vm-only` gate also checks
the package digests and rejects an ordinary Ninja build log. To inspect
a failed instrumented build, use `node tools/sanitizer-policy.cjs include
--profile rxvm --build-dir <instrumented-tree>` to see the selection.
For the LLVM tree, `node tools/sanitizer-fixtures.cjs validate --artifacts
--build-dir <instrumented-tree>` checks copied bytes against the sealed donor.

The hosted VM-only check requires the same sealed bytecode that passed on
all five receiving hosts. For a local replay add `--vm-suite DIR` and
`--vm-suite-digest SHA256` to the command above. Use the expected digest
of `vm-qual-manifest.json` from the verified publisher receipt. The runner
checks the receiver's catalogue and providers and requires native execution
evidence for JIT and Forge before it removes the instrumented trees.

For a targeted native change, dispatch **Sanitizer QA** with
`qualification=owner-only`. Supply comma-separated repository paths in
`changed_files`, or use the diff from develop, falling back to the prior
commit on develop itself. Inspect the planned owners and selected tests
before interpreting results. The `owners` profile prepares the chosen tests
and their fixture dependencies and checks those same cases at completion.
VM and provider selections also run the VM pair. Pure Rexx or documentation
changes alone need no instrumented compiler build. A focused result leaves
the daily and release obligations in force.

For a new native change, `owner-only` can prepare missing ordinary fixtures
from source and export a local suite if the signed suite is absent. It never
publishes those inputs. A bad receipt or incompatible restored fixture fails
the check. For a published revision, set `source_run` to the matching
successful develop push to use its parser revision. Only the strict
`vm-only` run proves reuse without ordinary preparation.

The RXVM run directory
holds both trees and their logs. It defaults to a sibling of the ordinary build
(`cmake-build-debug-asan-logs/` above). Keep any explicit `--log-root` outside
the ordinary build so the instrumented trees remain separate from the donor.
Linux enables leak detection for builds and tests. Apple ASan has no leak
detector. Both stages must qualify.

1. The counter build runs the handwritten VM inputs on `rxbvm` and `rxtvm`
   with JIT off. Normal and unoptimised input forms exercise different
   instructions. Each engine must report a positive dispatch count for every
   public entry in `rxops.h`. The only non-public entries are `INULL`,
   `IUNKNOWN` and the internal `INTERRUPT`. Invalid events, count overflow,
   missing cases and failed value checks fail the run.
2. The LLVM build exercises the VM and provider memory panel, including
   copy-on-write through interpreted, JIT and Forge execution, compact
   `rxlean` and its embedder, errors, signals, channels and teardown. Check
   worker bursts at one and eight workers, cancellation and recovery on a
   reused worker, and live ownership in warmed value and provider sessions.
   The same worker cycles through ten task-plan keys in eight slots. The
   test checks returned values, persistent state and stable cache occupancy
   after both inferred and explicit result types have warmed up.
   A deliberately held oversized allocation tests the idle comparison
   before the harness releases it. The JIT and Forge checks require actual
   native entries and independently expected results.

Each stage audits compiled objects and native products before and after CTest.
Building a compiler, assembler, linker or driver in either instrumented VM
tree fails the audit. The LLVM stage must build its own instrumented backend.
Use `--status` or `--kill` with the printed run directory. The runner keeps
the two sets of logs there and removes its temporary builds after success.
On failure the build stays available for diagnosis.

Opcode execution measures dispatch coverage. It cannot establish every
operand combination or error branch. ASan covers the compiled native code.
Live ORC-generated loads and stores have no independent ASan instrumentation
guarantee. The pair alone qualifies the VM scope. The daily gate also requires
the remaining native components. Release qualification keeps its own scope.

## Defect ownership and closure

`docs/SANITIZER-WORKLIST.md` is the canonical live register for maintained
sanitizer findings.  Every first-party finding receives a stable `SAN-nnn`
entry as soon as it is observed, including defects exposed while testing an
unrelated activity.  "Independent" and "pre-existing" are attribution labels,
not dispositions. Record the finding in the current worklist, not a dated note.

An open `SAN-nnn` item blocks cross-platform sanitizer-clean and release
completion claims. A bounded implementation phase may close only after Adrian
explicitly assigns its outstanding platform proof to a named later release-QA
gate. That handoff must name the live item, current repair evidence and the
release-QA owner; it does not close or downgrade the item. The entry must retain
the exact failing command and concise diagnostic, affected revision, smallest permanent
reproducer, owner or next action, and closure checks.

Finding closure uses focused repair proof and bounded component-memory
qualification. It requires all of the following:

1. a permanent focused regression that fails for the original reason without
   the repair;
2. the same focused build/test shape passing in normal Debug and the maintained
   sanitizer tree;
3. the original failing workload, or a focused equivalent preserving its native
   ownership and failure mechanism, passing after a clean enough rebuild to
   avoid stale generated artifacts; and
4. the applicable bounded platform component-memory gates passing, with the
   regression executed in its owning instrumented component. Apple ASan does
   not supply LSan; retain supported Linux ASan/LSan with leaks on during build
   and tests for leak qualification.

Instrument the component that owns the finding: a compiler/assembler/linker
fault needs its owning native producer instrumented, while VM memory tests may
use ordinary prepared bytecode. Add a missing focused regression to the owning
panel; do not expand to every functional permutation. A full original-producer
sweep is required only when the concrete finding cannot be reproduced or
qualified faithfully in focused form, or Adrian explicitly names a broad gate.
Record the unresolved boundary and smallest necessary broader scope before
launching it. Discovery during a broad build or suite does not by itself make
that entire suite a closure prerequisite. Explicit release/full qualification
remains separate, and finding closure certifies only the repair and selected
component-memory panel.

The hosted `daily` jobs configure ordinary and instrumented runtime builds
with `CREXX_ENABLE_JIT=ON` and the production LLVM packages, LLVM 18 on
Ubuntu and Homebrew LLVM on Apple arm64. Only the dispatch counter build
disables JIT. The native archive audit includes the standard library built
by Forge. Both instrumented trees use the ordinary tree's exact parser
dependency checkout.

For SAN-014/SAN-015, the existing focused normal Debug and maintained
sanitizer repair proof and the SAN-015 malformed linked-image trigger replay
were followed by current-code hosted `daily` component-memory passes on both
Apple arm64 and Linux x64. Linux leak detection was on during build and tests.
The manifest already includes
`recv390_directory_max_userdata` and `compact_format_check`; both regressions
executed in their owning instrumented panels. Both findings are closed under
this focused scope. Their former automatic full-platform/original-full-suite
requirement is superseded by the focused closure policy above. Full functional
sanitizer/release assurance and other explicitly agreed broad gates retain
their separate scope.

Do not suppress, exclude, or disable a supported sanitizer to obtain closure.
An explicitly approved temporary exception stays open and release-blocking
until the underlying defect is repaired and requalified.

## Runner

The runner writes temporary command logs in a timestamped build directory.
Inspect them during the run, summarize outcomes and diagnostics in the current
worklist, then delete the run directory after its processes finish. Do not
track, copy or archive these logs; the root documentation/output rules apply.

```sh
tools/asan-run.sh --phase focused-lsan
tools/asan-run.sh --profile full --phase full --test-jobs 8
tools/asan-run.sh --profile full --phase build --build-target test_highlight_editor_diagnostics
tools/asan-run.sh --profile full --phase ctest --regex '^crexx_spaced_source_smoke$' --leaks on
```

The first and last commands are focused diagnostic examples. The second is an
explicit broad qualification command; it is not the scheduled daily command.
For daily preparation and execution, use the paired ordinary/native-tree
commands under [Overnight assurance and exceptional qualification](#overnight-assurance-and-exceptional-qualification).

The hosted full sanitizer lanes exclude only the `performance-measurement`
label. Those tests assert timing relationships that ASan instrumentation and a
contended CTest pool deliberately invalidate; run them in the separate
performance lane on an ordinary Release product. Correctness, smoke,
conformance and sanitizer regressions remain in the full sanitizer gate.

Default build directory is `cmake-build-debugasan`.
The same runner can target the normal Debug tree with `--build-dir
cmake-build-debug`; use that for plain, non-sanitized validation when the Debug
tree is present.

The latest run is linked from:

```sh
cmake-build-debugasan/asan-logs/latest
```

Check or stop a run without hunting process IDs:

```sh
tools/asan-run.sh --status cmake-build-debugasan/asan-logs/latest
tools/asan-run.sh --kill cmake-build-debugasan/asan-logs/latest
```

For unattended agent sessions, approve the command prefix `tools/asan-run.sh`
once and run sanitizer work only through this script. Do not rely on ad hoc
`cmake`, `ctest`, `ps`, or `kill` commands while waiting for long sanitizer
runs; use `--status` and `--kill` on the run directory instead.

## Leak Policy

Build and test phases both use leak detection by default. Instrumented native
build-time failures in the selected profile are part of the sanitizer surface
and should be fixed rather than bypassed. The following commands are for an
explicit original-producer broad gate, not routine daily assurance:

```sh
tools/asan-run.sh --profile full --phase build
tools/asan-run.sh --profile full --phase full --leaks on
```

CTest commands should use leak detection for ownership work. `--phase full` and
`--phase focused-lsan` run CTest with `detect_leaks=1` by default. Use
`--build-leaks off` or `--leaks off` only when isolating non-leak sanitizer
failures such as use-after-free, buffer overflow, or timeout behaviour.

When test leak detection is on, CTest stops at the first failure by default.
This keeps the fix loop stepwise: run, read the first leak, fix it, rebuild, and
rerun. Use `--keep-going` only when deliberately collecting a broader failure
inventory.

Use serialized tests for focused leak triage:

```sh
tools/asan-run.sh --phase focused-lsan
```

That phase builds the needed targets with build leak detection on, then runs this
CTest surface with test leaks on and `--parallel 1`:

```text
crexx_spaced_source_smoke
inline_cross_file_.*
source_import_.*
interface_.*import.*
```

The focused phase intentionally builds `rxdas`, `crexx`,
`qa-prep-linked-opt-runtime`, and the static plugin archives used by native
driver smoke coverage before CTest starts. Missing those build prerequisites
can produce false focused failures from absent disassembly tools or native link
inputs rather than ASan/LSan regressions.

### Apple dynamic-provider lifetime

The Apple Clang ASan runtime does not support leak detection on the current
macOS toolchain, so use `--build-leaks off` and `--leaks off` there for address
sanitizer work. This is a platform limitation, not permission to disable leak
checks on supported Linux sanitizer builds.

The compiler may open, close, and later reopen the same RXPA provider while it
resolves transitive imports. Apple's ASan runtime does not reliably unpoison
an instrumented DSO's globals across `dlclose()` and reload. In Apple-ASan
builds only, `rxpa_close_plugin()` therefore performs its normal logical close
and handle-count update but leaves the OS DSO resident until process exit.
Plugin initializers, procedures, and globals remain instrumented. Ordinary
Debug, Release, Linux sanitizer, and Windows builds retain normal physical
unload behavior.

## Explicit broad qualification

Only when an explicit broad gate is required, run:

```sh
tools/asan-run.sh --profile full --phase full --test-jobs 8
```

This performs a full build, runs the explicit `qa-prep` build stage, then runs
all CTests. Both build steps are important because many tests consume generated
`.rxbin` artifacts directly. A CTest-only run against a partially prepared tree
can fail with missing module files and should not be treated as a code failure.

Use the [ordinary QA scheduling policy](../QA.md#waiting-for-correct-results)
for instrumented runs as well. Keep nested compiler, assembler, linker and VM
work isolated where it competes for CPU or memory. An interrupted test gives
no sanitizer-clean result. Inspect the diagnostic and rerun the affected
case with its original assertions and inputs.

Retain serial execution for the large instrumented import, project and
process matrices. The linked SQLite, CRI-17 and GLOBALV cases reserve four
slots for their instrumented links. The structured-flow, Unicode normalization
and Level L service groups retain their serial scheduling and complete inputs.
See SAN-QA-019 through SAN-QA-021 in the [worklist](../SANITIZER-WORKLIST.md)
for the original scheduling diagnoses.

For a stepwise full leak-clean loop after the tree is already built:

```sh
tools/asan-run.sh --phase ctest --leaks on --test-jobs 8
```

The first failing test is the next item to fix. After patching and rebuilding,
rerun with the same command or use a narrower `--regex`. If the patch changes
compiler, assembler, linker, runtime, or library code that can invalidate
generated `.rxbin` artifacts, prebuild those artifacts through the runner before
resuming a leak-on CTest range:

```sh
tools/asan-run.sh --phase build --build-target qa-prep-linked-opt-runtime
```

Once preparation succeeds, focused CTest commands run the requested tests
directly; no linked-artifacts setup test is added to the selection.

For long full runs, use CTest's index range through the runner to continue from
a known point after a fixed first failure:

```sh
tools/asan-run.sh --phase ctest --leaks on --test-jobs 8 --ctest-index '125,,'
```

The index value is passed to `ctest -I`. Because CTest may schedule tests by
cost rather than numeric ID, a late-numbered failure does not mean all lower
numbered tests have run. To avoid replaying an entire long range, generate an
exclude regex from the completed test names in the previous log and pass it
through `--exclude-regex-file FILE` so the runner remains the top-level command
and LSan does not run under a shell-wrapper/sandbox path. Keep
`--stop-on-failure` behaviour on for leak-clean loops unless deliberately
collecting an inventory.

For a narrow fix loop, rebuild changed targets through the runner, then run the
matching CTest regex:

```sh
tools/asan-run.sh --build-dir cmake-build-debug --phase build --build-target test_highlight_editor_diagnostics
tools/asan-run.sh --build-dir cmake-build-debug --phase ctest --regex '^highlight_editor_diagnostics$' --test-jobs 1

tools/asan-run.sh --phase build --build-target test_highlight_editor_diagnostics
tools/asan-run.sh --phase ctest --regex '^highlight_editor_diagnostics$' --leaks on --test-jobs 1
```

Use that Debug-then-ASan order after every sanitizer-related source fix when
the normal Debug tree is configured. The Debug run proves the command and test
still execute normally; the ASan/LSan run then proves the memory issue is gone.
If the Debug tree is unavailable or stale beyond quick repair, record that and
continue with the sanitizer tree rather than blocking the whole investigation.

`--build-target` is repeatable and intentionally valid only with
`--phase build`; use `--phase full` when a complete rebuild is required.
If `cmake-build-debug` is not configured locally, skip the plain Debug check and
record that the command was validated only in the sanitizer tree.

## Overnight assurance and exceptional qualification

The current schedule and default manual dispatch run the same `daily` component
memory suite on two non-optional platforms: Linux x64 ASan/LSan, with leak
detection on during build and tests, and Apple arm64 ASan, with unsupported Apple
LSan off. Daily uses selected instrumented native components and ordinary
prepared bytecode for VM tests; it does not build and rerun the whole functional
suite under ASan. Neither platform job is `continue-on-error`. Version tags and
an explicit `full` dispatch retain the complete original-producer,
non-measurement CTest gate. Ordinary Windows and optional provider configurations
retain their separate owning QA.

`tools/asan-run.sh --profile full --phase full` is the maintained broad command.
`weekly`, `native` and `affected` currently use that same complete scope and
original generation. A tree ever populated from an external ordinary donor is
rejected for these profiles, even after clearing its CMake option. Build-only,
filtered, partial, rerun-failed, ordinary Debug or Linux leak-off results cannot
certify broad sanitizer assurance. Empty selections fail. Both native source
compile flags and final native product/provider symbols are audited before and
after full test execution. Sanitizer builds append exact diagnostic FAIL
expressions without replacing semantic PASS/FAIL oracles, and final JUnit
validation rejects sanitizer headers even in otherwise passing cells; the product `rxvm` alias/copy must match the concrete
instrumented engine. The external SDK consumer inherits the owning sanitizer
compiler/configuration/linker flags, including named Asan configurations.

The hosted `daily` gate requires every member of the panels in
`tools/sanitizer-memory-tests.json` and the additional [RXVM checks](#targeted-rxvm-qualification).
The runtime panel owns their overlap. The `components` profile runs the remaining
provider, tool and native tests. Missing registrations, an empty or partial
panel and disagreement in source, dependencies, platform, execution policy,
bootstrap or LLVM identity fail the combined gate. VM/provider tests
cover values/references, allocation failure, frames/unwind, loader/dispatch,
workers/channels, native payloads, sessions and sustained ownership/teardown.
Small native tool panels cover compiler AST/import/context lifetimes, assembler
parser/SSA growth and linker pools/metadata/failure cleanup. Every known core
memory regression has an explicit mapping; missing regression registration
fails qualification. SAN-009 retains its existing separately owned native-
inference scope; the core `ENABLE_LLAMA=OFF` boundary is unchanged.

Each tool stops at its own output: instrumented `rxc`/`rxc-c` emit RXAS,
`rxas` emits bytecode, and `rxlink` emits a linked image. Tool errors retain
their expected-error oracles and cannot mask a sanitizer diagnostic. The focused
SAN-008 compiler regression covers source/RXAS/RXBIN/shared-image imports, both
compiler modes and excess final subscripts one/zero without running a consumer.
It compiles each consumer against its selected grid provider in isolation.
The executable directory and installed libraries are outside that fixture.
VM/provider tests use prepared bytecode and instrumented native executors; no
compiler/assembler stage is added simply to qualify VM memory. Native parser/
metadata unit tests keep their own component boundaries.
The disassembler stops at RXAS. A tiny RXPP client covers its native precomp
provider and stops at preprocessed source; it does not compile that output.

General compiler/language/optimizer/application matrices remain in ordinary QA
and explicit full assurance. New functional registrations do not silently expand
the memory suite: add a named test only for a reviewed missing memory boundary
or new sanitizer regression. Heavy Level L generation and exhaustive Unicode/
RexxScript permutations are not substitutes for targeted VM memory cases.
The existing sustained values/providers tests retain warmup, repeated batches,
failure/recovery, resource plateau and final teardown. Their Level L application
counterparts stay available in ordinary/explicit-full QA, outside this panel.
Keep the retiring C compiler's daily checks to the public services, lifecycle,
allocation failure, import ownership and mapped regressions. Test project
dependencies, import reports, source provenance and Level C tree semantics
in ordinary or changed-owner QA and the explicit broad suite. New production
Rexx compilers acquire language coverage on promotion. A new native bootstrap
must retain its own lifecycle and failure checks.

At **03:47 UTC every day**, the definition on `master` checks out current
`develop` and selects the same `daily` component memory profile, including
Sunday. There is no automatic weekly full sweep or affected-family expansion.
Missing history, changed paths/toolchains/configurations and cache misses require
fresh selected preparation/execution, never a broader profile. No prior broad
baseline is required. Manual dispatch defaults to this same memory suite; full
coverage requires an explicit full choice or version-tag release qualification.
Legacy explicit broad profile names retain their original complete scope.
Actual SAN findings retain their focused repair and agreed platform closure
gates under the bounded component-memory closure policy above; a finding does
not automatically commission a full sweep.
The daily and full jobs use the hosted runner limit.
Default manual dispatch from `master` also qualifies current `develop`, because this
narrow rollout leaves master's released product sources unchanged. Explicit
`source_ref`, branch-selected manual runs and version-tag source identity remain
unchanged; focused historical diagnostics should provide their owning source ref.

Linux x64 and macOS arm64 daily jobs try the attested GitHub Packages
`bootstrap`, `toolchain-g0`, `libraries` and `fixtures` layers. The first two
compose an ordinary host. CMake checks its ABI, RXBIN format, opcode catalogue
and file inventory. The provider input prefix must include `library.rxbin`
and `rxcexits.rxbin` identical to the host, plus `classlib.rxbin` and
`rxfnsg.rxbin`. The fixture package covers the VM callback and worker images,
initializer lineage and sustained values and provider cases. Its source key,
image hashes and linked library hashes must match. Only the declared RXAS
and RXBIN files cross into the private donor. Native providers, engines and
the remaining native tools under test still build under ASan.

Daily component builds also restore the verified `dependencies` package for
Lemon, its template and re2c. Both Debug trees use these generators. The
VM sub-builds inherit the same configuration, since configuring bundled re2c
adds sanitizer flags to the CMake cache even when no scanner is built.
The VM-only job requests only the four runtime inputs and skips scanner generation.
Daily checks use ordinary source producers for missing or incompatible inputs.
A change to an accepted product or seal during qualification fails the run.
The result records the package digests, selected host and provider hashes,
fixture source and the number of instrumented objects and products checked.
Package reuse does not qualify source bootstrapping. Full and tag jobs retain
the original producers.

To prove reuse after publishing the four layers, dispatch the workflow on
`develop` with a matching checkout and parser revision available.

```sh
gh workflow run sanitizers.yml --ref develop -f qualification=vm-only -f daily_platform=both
```

This manual check requires all four hits. Both fresh VM configurations must
pass with no ordinary build and no cached result. The workflow uploads
per-platform `vm-only` evidence separately. It neither runs the additional
native component panel nor certifies daily or full assurance.

To reproduce the three panels locally, configure two fresh single-config
Ninja Debug trees with the same source, parser checkout, LLVM, compiler,
options and explicit `CREXX_BUILD_TIMESTAMP` and `CREXX_BUILD_COMMIT`.
Add the maintained ASan flags and `-DCREXX_QA_FIXTURE_TREE=<ordinary-tree>`
only to the native tree. If using a bootstrap prefix, configure both trees
with that prefix. To reuse verified provider imports, also supply the same
`-DCREXX_QA_PROVIDER_BYTECODE=<libraries-prefix>` to both. Run the pair first
and then the native components.

```sh
export CREXX_NATIVE_QA=ON
tools/asan-run.sh --phase rxvm --build-dir <ordinary-tree> --build-jobs 4 --test-jobs 8
node tools/sanitizer-fixtures.cjs prepare --build-dir <ordinary-tree> --profile components --build-jobs 4 --build-leaks on
tools/asan-run.sh --build-dir <native-tree> --profile components --phase full --build-jobs 4 --test-jobs 8 --build-leaks on --leaks on
```

Set all explicit leak options to `off` only on Apple. The legacy standalone
`--profile daily` still runs the manifest panel for compatibility. It omits
the separate dispatch and extra runtime checks and cannot certify hosted daily
assurance. Daily preparation freshly configures and
discovers the actual fixture-closed selection, derives explicit per-owner/native
child targets, and builds that union before sealing; it never falls back to ALL
or `qa-prep`. Every selected owner must declare its prerequisites at configure
time: cold CTest may omit an executable command until it exists, so executable
paths are never an ownership fallback. Missing ownership fails in cold and warm
trees alike. Broad profiles retain ALL
plus `qa-prep`. A mandatory validation target binds source/configuration,
actual fetched dependency contents/commits and producer binaries once per build;
each audited command copies/checks its whole output/byproduct owner set. Missing,
partial, changed or unowned artifacts fail before consumers, and copy failure
invalidates the complete destination owner set. Final validation rejects changed
inputs. Mutating a local source/dependency tree during qualification invalidates
proof. Seals/owner manifests are disposable operational build state.

Only explicitly audited source/RXAS/RXBIN/generated-C commands use the donor.
Mixed native-adapter and unknown generators keep original instrumented commands;
there can still be instrumented preparation cost. Generated embedded C is
compiled in the native tree. Every executed native VM, provider, archive, child
executable and embedded host remains native-tree owned. Simple compiler runtime
wrappers preserve their producer stdout/stderr and golden oracle through owned
ordinary generated artifacts, then execute the instrumented VM with native
runtime/provider paths and their original working directory. Explicit route
guards reject donor VM/home/provider paths. Complex native/driver/embedding
wrappers retain original instrumented producer commands and their residual cost;
fewer CTest names alone do not remove that cost.
The C RXPA object fixtures also transfer their complete RXAS/RXBIN/linked-image
owner set from the ordinary donor. Their native declaration modules, runtime
providers and concrete executors remain native-tree prerequisites and audited
products; no native library crosses the fixture boundary.
Split runtime producers depend on both `compiler_exit_bin` and its published
`rxcexits.rxbin` before invoking `rxc`, including cold selective builds. The
sustained harnesses place force-loaded static providers before RXPA/support
archives so ELF linkers resolve provider references in their normal scan order.
The complete/full profile retains original instrumented library generation,
including the original SAN-008 trigger. This split claims runtime assurance,
not donor-producer memory-safety proof.

Expression and BIF audits share checked two-mode compile/assemble preparation
through CTest setup fixtures. Each original runtime cell and independent oracle
remains; linked consumers create only their required linked image under the
same interprocess lock, with hash-owned atomic publication. Isolated `ctest -R`
automatically includes setup; failed setup blocks consumers. Source/tool/library
changes invalidate preparation. Other generic linked-test consumers are unchanged.

The four `daily` sustained cells reuse each engine's explicit runtime/context
across warmed three-batch value/reference (1,000 operations) and provider
failure/recovery (1,000) scenarios. The two Level L request counterparts (ten
requests per batch) remain ordinary/explicit-full checks outside `daily`.
Internal logical ownership/capacity and provider/handle counters must plateau at
comparable boundaries; final teardown checks ownership zero. The 2 MiB bound is
only the empty central depot reserve, not total heap or RSS. These cases run serially.

Workflow dispatch `daily` runs both platform jobs. The optional
`daily_platform` selector defaults to `both`. Use `linux` or `macos` only for
an explicit manual daily or VM-only retry when the other platform's unchanged
proof remains valid. It cannot narrow full, candidate or scheduled assurance.
Workflow command arrays remain nonempty under `set -u` for Apple Bash 3.2;
optional selectors are appended to complete commands.
The legacy `candidate` route additionally runs Linux original full and ordinary
correctness; it is not the revised qualification request. The already-approved
bounded original-producer continuation retains its explicit reused-cell union
and focused-only marker. No fresh full run is implied by the daily gate.
`normalization-linux` retains the original two-cell Debug then leak-on ASan
replay route with optional `source_ref`; it cannot write broad assurance.

Reusable success is keyed by platform/image, profile, preparation mode, source
and dependency contents, package digests, effective flags/options, compiler/build-tool identities
and runtime/leak policy. Equivalent full/weekly/native/affected requests reuse
one broad scope; daily stays distinct. Native toolchain, dependency and host
configuration changes invalidate incompatible reuse without changing the profile.
Exact observed artifact/configuration identities are
recorded separately. Canonical reuse normalizes relocated build/source paths
and generated timestamp/commit/dirty presentation metadata, preserving semantic
version inputs and channel. Manual/tag runs stay unconditional. Each successful
platform scope is retained independently. Daily/focused results never certify
broad assurance, and incomplete results cannot be reused as successful proof.
Uploaded diagnostics and operational cache summaries are not committed evidence;
extract useful findings into the worklist and delete local task logs.

Both broad platform jobs are mandatory **when explicit full qualification is
invoked**; they are not mandatory before every `develop` publication. Ordinary
development changes can be integrated after the core build and appropriate
functional tests pass, with relevant focused sanitizer checks when warranted.
Full sanitizer assurance does not run on the daily schedule. Investigate and fix
actual findings promptly,
repeating the relevant owning scope when the repair requires it.
Do not manually dispatch this workflow or make its two job names universal
`develop` branch requirements merely to publish an ordinary fix.

Additional pre-publication sanitizer qualification is a documented exception
for explicitly agreed higher-risk work, release qualification, or closure of an
actual first-party sanitizer finding. Record the reason and required scope in
the work plan. The SAN worklist owns each finding's agreed closure scope;
supported Linux leak detection and the prohibition on unapproved suppressions
remain unchanged.
Account for elapsed-time and integration-delay costs before selecting an extra
long run; prefer focused checks and retained valid evidence for the concrete
unresolved risk. See `AGENTS.md` for the canonical development-publication
policy.

## Exploratory UBSan

UBSan is an exploratory inventory rather than the supported maintained
sanitizer workflow. Configure it in a separate tree, keep
`UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1`, stop on the first report,
and run the same focused normal-Debug control before accepting a correction.
Do not reuse the ASan tree or treat instrumented elapsed time as performance
evidence.

The 2026-07-28 Intel Linux x86-64 inventory found and corrected:

* Lemon null zero-element `qsort` and incompatible comparator calls;
* compiler empty-string constant-fold null arguments to zero-length `memcpy`;
* signed shift overflow in bundled decNumber bit scans;
* NaN-to-integer conversion in diagnostic `db_decimal`;
* an out-of-domain signed shift in Level B `x2d`;
* an unaligned linked-list back-fence store; and
* empty `bintos` validation passing `(NULL, 0)` to a non-null UTF helper.

The final Clang UBSan tree passed 1,925/1,925 with immediate abort enabled in
868.47 seconds. The matching final supported GCC ASan/LSan runner completed a
leak-enabled full build and passed 1,925/1,925 in 1,301.74 seconds. Its first
broad run had found a 10,000-byte successful-return leak in
`rxtcp.tcpreceive`; the final run directory is retained under
[`performance/evidence/2026-07-28-perf2-10-11-intel-linux/logs/gcc-asan/`](https://github.com/adesutherland/CREXX/tree/108257c3d5ecfed961471fc79fa4c955dfd4eb7c/performance/evidence/2026-07-28-perf2-10-11-intel-linux/logs/gcc-asan).

## Triage Rules

* Read `build.log`, `ctest.log`, or the current log through the runner status
  command. Avoid streaming broad build or ctest output directly.
* When CTest reports missing `.rxbin` modules, rebuild the owning prerequisite
  with `--phase build --profile <selected-profile> --build-target <owner>` and
  rerun the affected test before investigating source code. Do not expand the
  profile to cover a missing fixture.
* Treat third-party tool leaks separately from CREXX-generated code, compiler,
  linker, and runtime leaks. Prefer a focused regex before adding suppressions.
* If a leak is in a fetched dependency, keep any workaround tracked in this
  repository and record the upstream fix that should be carried back. Do not
  patch `cmake-build-*/_deps` by hand as the only fix; that disappears on a
  clean configure.
* Parser-tool syntax-highlighting CTests run the sibling
  `DSL-Syntax-Highlighter` `parser_tester` and inherit the runner's sanitizer
  environment. Keep these tests under leak detection; they cover
  `parser_tester`, `rxc --syntaxhighlight`, and `rxas --syntaxhighlight`.
* Keep LSan focused runs serialized so the first leak report is attributable to
  one test.
* If a run must be stopped, use `tools/asan-run.sh --kill RUN_DIR`.

## Parser-Tool LSan Coverage

The DSLSH `parser_tester` CTests must not be disabled just because they are
awkward under ASan. Keep them enabled so the ASan build exercises the same
syntax-highlighting and RXAS parser-tool regressions as Debug/Release builds.

The upstream DSLSH cleanup fixes are in the sibling checkout:

* `free_code_buffer()` owns and frees `CodeBuffer.ep_rules`.
* `parser_tester` frees `CommunicationFunctions` and `CodeBuffer` resources on
  each `INIT` replacement and process exit.
* `parser_tester` stops/waits for parser worker threads before freeing related
  buffers.
* DSLSH has its own `tools/asan-run.sh` runner and focused parser-tester LSan
  regression coverage.

Latest sibling DSLSH focused ASan/LSan validation: build and test leak detection
enabled, 4/4 focused tests passed, log directory
`cmake-build-asan/asan-logs/20260616-172720-focused-lsan`.

CREXX no longer carries parser-tool LSan suppressions and no longer appends
`detect_leaks=0` inside generated parser-tool CTest wrappers. The validated
focused parser-tool LSan commands are:

```sh
tools/asan-run.sh --phase ctest --regex '^syntaxhighlight_.*' --leaks on --test-jobs 1
tools/asan-run.sh --phase ctest --regex '^test_rxas_0[1-4]' --leaks on --test-jobs 1
```

Validation on 2026-06-16:

* Debug focused parser-tool tests passed: 62 compiler syntax-highlighting tests
  and 4 RXAS parser tests.
* ASan/LSan focused parser-tool tests passed with `detect_leaks=1`: 62 compiler
  syntax-highlighting tests and 4 RXAS parser tests.
* Full CREXX ASan/LSan CTest passed: 1295/1295, log directory
  `cmake-build-debugasan/asan-logs/20260616-110335-full`.

## 2026-07-11 Baseline Notes

On the Ubuntu 26.04 Linux ARM64 VM at `654d42a83`, focused VM/RXAS coverage
passed 213/213 and the documented focused ownership phase passed 28/28. The
first broad run found a four-byte `keyaccess.readkey()` return-buffer leak. A
second broad run exposed a parallel KeyDB test collision because opt/noopt used
the same database files. The buffer ownership was fixed and the test race was
removed with per-test database names rather than test serialization.

Final validation passed 1580/1580 with build-time and test-time leak detection
enabled, log directory
`cmake-build-debugasan/asan-logs/20260711-164000-full`. The matching normal
Debug suite passed 1580/1580. The complete machine, triage, and performance
record is in
[`docs/planning/beta-3/reports/linux-vm-sanitizer-performance-review.md`](https://github.com/adesutherland/CREXX/blob/108257c3d5ecfed961471fc79fa4c955dfd4eb7c/docs/planning/beta-3/reports/linux-vm-sanitizer-performance-review.md).

## Current VM object targets

The portable interpreter translation unit compiles as `rxbvm_core_objects`.
GNU/Clang-family builds also compile `rxtvm_core_objects`; MSVC builds only the
portable object target. Product `rxvm` creates a symlink or copy of the
compiler-selected concrete executable and does not compile `rxvmintp.c` a
third time. Embedded and library products reuse the selected object target.

## 2026-06-17 Baseline Notes

On the Linux ARM64 VM, both Debug ASan/LSan and ReleaseASAN completed full
build plus full CTest with leak detection enabled:

* Focused Debug ASan/LSan passed: 27/27, log directory
  `cmake-build-debugasan/asan-logs/20260617-144357-focused-lsan`.
* Full Debug ASan/LSan passed: 1295/1295, log directory
  `cmake-build-debugasan/asan-logs/20260617-144430-full`.
* Full ReleaseASAN passed: 1295/1295, log directory
  `cmake-build-releaseasan/asan-logs/20260617-144706-full`.

At that baseline the ReleaseASAN build still spent a long time in the two
concurrent `rxvmintp.c` compiles then named `rxvm_core_objects` and
`rxbvm_core_objects`. The
generated commands include `-O3 -O1`; GCC uses the later `-O1`, so this is the
intended ASan-specific override for that translation unit, not a request to run
both optimization levels.

## 2026-06-16 Baseline Notes

The ASan runner now keeps leak detection enabled for build-time tools by
default. A source audit found no CREXX CMake test wrappers or parser-tool tests
that force `detect_leaks=0`; the only remaining leak-off paths are explicit
diagnostic runner options documented above.

ReleaseASAN was not completed end-to-end on this machine because the optimized
ASan build is too slow here. The previous ReleaseASAN build failure in `rxas`
was fixed and the exact failing target now builds with `detect_leaks=1`:

```sh
tools/asan-run.sh --build-dir cmake-build-releaseasan --phase build --build-target library-rxas --build-jobs 3
```

The `recv390` Release warnings were fixed and the focused targets build cleanly
in both Release and ReleaseASAN:

```sh
cmake --build cmake-build-release --target _recv390 _recv390_static
tools/asan-run.sh --build-dir cmake-build-releaseasan --phase build --build-target _recv390 --build-target _recv390_static
```

For the slow ReleaseASAN interpreter compile, `rxvmintp.c` is compiled at `-O1`
only when AddressSanitizer is enabled in `Release` or `RelWithDebInfo`. The
generated ReleaseASAN compile commands were checked and include the extra `-O1`
override. The full ReleaseASAN build and CTest should be rerun on a faster
machine.

Historical build-time review note: a no-op Release build reported `ninja: no work to do`,
so the current slowdown is not a perpetual rebuild loop. The expensive path is a
clean build or any source change that touches `interpreter/rxvmintp.c`. CMake
then compiled that large translation unit separately for eight VM/test
targets (`rxvm`, `rxbvm`, `rxvme`, `rxbvme`, `rxvml`, `rxbvml`, `testvm`, and
`funcvm`). The Release `.ninja_log` shows about 5957 seconds of aggregate latest
`rxvmintp.c` compile time across those eight object files on this host. The
ASan `-O1` override currently covers the six interpreter-directory targets but
not the two RXPA test VMs, which are defined separately in `tests/rxpa`.

Normal Debug validation passed:

* Full Debug build passed, log `/tmp/crexx-debug-all.Iexmmm.log`.
* Full Debug CTest outside the restricted Codex sandbox passed 1295/1295, log
  `/tmp/crexx-debug-ctest-unsandboxed.gLGFm8.log`.
* A prior full Debug CTest inside the sandbox was 1291/1295 because the four
  loopback socket tests were blocked by sandbox networking; the same socket
  tests passed outside the sandbox in
  `/tmp/crexx-debug-socket-ctest-unsandboxed.MbMdoc.log`.
