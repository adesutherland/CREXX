# cREXX qualification during the compiler transition

The [build guide](books/crexx_programming_guide/Building_cRexx.md) covers local
targets. The [sanitizer guide](ai-context/CREXX_ASAN_TESTING.md) owns native
memory qualification.

## Local work

Start with [developer builds](qa-bootstrap.md#developer-builds) to choose
tools and a target for an example, library, book snippet or compiler edit.
Use the [source build](../README.md#build-the-product-from-source) for a
complete product or when you have no compatible host tools.

Keep the build directory between edits. For an application or library, repeat
the same `crexx` project command with its original output and member list.
The driver retains current members, recompiles changed inputs and relinks their
consumer. The next invocation should report that the project is current.
Use the normal build directory for a CMake-managed example.

```sh
cmake --build cmake-build-debug --target example_array_formatting_artifacts rxvm
ctest --test-dir cmake-build-debug -R '^example_array_formatting$' --no-tests=error --output-on-failure
```

No GitHub login, download, clean build or full test tier is required for a Rexx
leaf edit. Changes to compiler options, imported declarations or the producer
itself can legitimately invalidate consumers. The driver project-build contract
checks an edited export, an untouched neighbour, the changed library, an
immediate no-op and recovery from a damaged dependency snapshot.

## Hosted builds

Use the [Build Steward runbook](../agents/build-steward/NOTES.md) for the
commands to qualify a commit, follow its jobs and verify the downloads.
Use the same commit ID throughout. A newer branch tip can prevent an
otherwise successful run from updating the rolling snapshot.

1. **Choose the work.** A normal `develop` push or pull request runs the
   risk-selected matrix (`scripts/ci_matrix.crexx`), skipping unaffected slow
   hosts (such as `macos-x86_64` and `windows-mingw`), `llama`, and Debug
   optimizer parity while retaining all five hosts for `hard-invalidator`
   ABI/catalogue/`VERSION` edits, `master` pushes, `v*` tags, and
   `legacy_full_matrix=true`. For a diagnostic run, choose
   **Actions → Build CREXX → Run workflow**, select `develop` and set
   `lane=qa-component`. Start with `mode=plan`, then choose
   [how much to rebuild](#select-the-work). For example, `host=windows-mingw`
   and `component=vm` isolate one Windows VM build.
2. **Produce shared bytecode once up front, then build and publish each
   selected host independently.** Stage-1 `portable-donor` on Apple Silicon
   (`macos-arm64`) restores the attested portable `.rxbin` cache in seconds or
   builds only the 15 minimal portable targets once up front, feeding
   `-DCREXX_QA_PORTABLE_DIR` directly to every selected Core host in the same
   run so downstream hosts perform zero shared `.rxbin` compilation. Each
   selected host restores compatible inputs, checks its native tools and
   installed consumers, and publishes reusable packages independently.
3. **Check shared bytecode on each selected host and update `dev-snapshot`
   incrementally.** Consumers run the `macos-arm64` portable RXBIN images and
   VM qualification suite with the host's own engines, providers and Forge
   where supported. On `develop` pushes, `Publish Dev Snapshot` atomically
   replaces whatever platform, plugin or book assets were rebuilt in that run
   while preserving untouched assets on `dev-snapshot` and recording both
   updated and carried-forward digests. Also verify CodeQL for the revision.
4. **Prove reuse.** After a successful push, supply its run ID to
   `qa-reuse` and to the separate `vm-only` sanitizer check. Inspect the
   [actual actions and consumer results](#consumers-and-proof). A package
   download alone cannot show that a compiler stayed idle.

## What runs and when

| Gate | Evidence |
| --- | --- |
| Pull request or develop | Release builds with verified inputs, smoke, CodeQL and Linux Debug optimizer checks. The optimizer job expands for compiler, assembler, IR, VM or linker changes. Direct compiler source changes also run the legacy C checks. |
| Product smoke | Production Level L generation, fixed point, public packages and consumers. The application selection exercises array formatting, an exit, Text Inspector core and terminal behaviour, and Lotto save state. Run `qa-level-l` or `qa-applications` separately to diagnose. |
| Linux package | Run the tutorial through the installed driver, take the book and example sources through the installed toolchain, check exact output and the packaged example module, and reject a syntax error without producing an image. |
| Books | Build all four PDFs from the requested revision. Check cover title, build version and readable pages. Required in Deep QA. |
| Changed develop overnight | Five platform configurations run `qa-nightly` and installation qualification. Independent Linux Release builds compare the raw RXBIN inventory at 1, 5 and 30 jobs. Check incremental rebuilds, missing dependencies and stress separately. |
| Sunday or explicit weekly depth | Restore the comprehensive matrix and broad Debug optimizer parity. A nightly success cannot satisfy the separate weekly marker. Explicit dispatches run even for previously qualified inputs. |
| Daily memory | Both dispatch engines and real LLVM execution, sustained lifetimes, provider checks and retained native regressions on Linux and Apple ARM64. Linux includes leak detection. An open finding retains its own closure requirement. |
| Release | Keep the independent product build, comprehensive and installation gates, full sanitizer scope and the release-specific delivery checks. |

O0, O1 and O2 each have an independent obligation. A pass at one level cannot
stand in for another. Check the selected transformation, observable output and
required failures. Edits confined to the standalone VM suite's Rexx inputs
or expected results retain focused parity and exercise the changed suite.
An accompanying interpreter or producer change still expands parity.
The compiler optimization switch and assembler levels are
separate controls. Keep the legacy C compiler usable while it seeds the build.
As the minimal C bootstrap and Rexx B, G and C compilers enter production,
move language conformance and self-build checks with their owners. Retain
native ownership checks for the seed, VM implementations, JIT, Forge, runtime,
providers and native plugins. A Rexx source edit alone does not require a
sanitized compiler rebuild.

### Native packaging before a push

For changes to procedure collection, provider selection, native packaging or
the combined plugin test, run the affected linker checks and the
[combined core and plugin consumer](../tests/native-inference/release_smoke.crexx)
locally before publishing. Use the candidate core, the compatible local
provider package and its engine helper. Follow the **Smoke combined core
and plugin downloads** step in [Build CREXX](../.github/workflows/build.yml).
Check the final provider manifest and run the relocated executable through
shutdown. The core build disables inference and cannot exercise this path
on its own. Report the backend tested locally and check each hosted backend
separately.

## Waiting for correct results

A slow compile, link or test is still in progress. Let it finish. The
[QA tier finalizer](../cmake/CrexxQaTiers.cmake) sets CTest `TIMEOUT 0`
after component registration, overriding inherited limits. Tests registered
outside that finalizer also use zero. Keep ordinary subprocesses and workflow
steps free of elapsed-time limits. Retain the workload, expected output,
exit status, sanitizer checks, concurrency controls and fresh-output checks.
The [preflight runtime and deadline checks](../scripts/qa_preflight.crexx) inspect the
declarations and known supervisors before the build. Also inspect the
generated commands and CTest properties. For each new worker, trace the
wait through its helpers and any external driver. Exercise a slow success
and a real failure, including exit before the first reply.

Prefer a process handle, EOF, barrier or completion notification. Drain
both child output streams, check the result and release any blocked peers
on failure. The Level L generator waits for the lock owner to release the
output. The Windows installer test waits for the entire uninstaller process
tree, then checks the exit status, files, registry and environment. Ordinary
task fixtures use the API's no-deadline value for setup and completion.

Apply the same rule to optional research test registrations and nested
commands. Set the CTest property to zero. Omit the timeout argument for
CMake process and lock operations because zero can cause immediate failure.
The standalone Minikube audit observes the builder's setup marker and pod
state. It reports setup failure and retains the namespace cleanup trap.

Keep bounded observations that are the purpose of a test. These include
explicit cancellation and timeout API cases and the separate Level L
scaling and solver experiments enumerated in the deadline checks. They are
outside ordinary build supervision. A slow success must still return the
expected data and exit status. If a job stalls, inspect process state and
last progress before deciding whether to interrupt it.

The [parser test adapter](../compiler/tests/highlighting/ParserTester.cmake)
waits for the editor worker to finish. It rejects a failed parser before
the editor can present a fallback tree as the result. The original DSLSH
driver has two independent deadlines. Only the cREXX build-tree test
driver is adapted. The Unix `rxpp_sh_driver` regression checks a delayed
real request and a parser that exits after the handshake. The RXPP fixtures
place the parser beside just the standard library and its exits so unrelated
installed modules cannot affect discovery.

Do not add a wall-clock cutoff to ordinary qualification. A separately
requested diagnostic sample that terminates a process cannot qualify a build.

A test of a timing contract owns its clock. For example, the LINEIN pipe and
terminal harnesses first wait for the program's prompt. They send one line
and hold input open, then check that the program answers without a second
newline. Only that reply is timed. The harness must also check process exit.
Lock refusal, cancellation, network recovery and terminal disconnect checks
keep their protocol-specific controls.

Inspect live progress, process state and logs before concluding that a job
has hung. Preserve diagnostic work that can distinguish causes. Cancel a run
known to have failed once no remaining job can supply needed evidence. Keep
runs that can pass or supply a reusable package. GitHub's
[hosted runner limit](https://docs.github.com/en/actions/reference/limits)
still applies to each job. Split long work at a verified package or fixture
boundary if necessary. An interrupted run never counts as a pass.

## Reusing build inputs

### Select the work

Use **Build CREXX** on `develop` with lane `qa-component`. Choose one
host or all five, a component and a mode. The default `plan` prints the
targets and eligible inputs before allocating platform runners. Run the
same plan locally with `bash scripts/crexx-qa.sh scripts/lib/qa_plan.crexx macos-arm64 foundation plan`.
Select Linux x64 or Apple Silicon for VM fixtures.

Inspect the [dependency graph](../scripts/lib/qa_plan.crexx) before deciding
to rebuild. These commands show the declared parents, the selected
prerequisites for a Windows VM and any reviewed seed versions.

```sh
bash scripts/crexx-qa.sh scripts/lib/qa_plan.crexx graph
bash scripts/crexx-qa.sh scripts/lib/qa_plan.crexx windows-mingw vm plan
bash scripts/crexx-qa.sh tools/steward/steward.crexx seeds status
```

For example, a VM needs the platform foundation and its dependencies.
The public C compiler depends on the VM. The reverse would make a VM
check rebuild a compiler unnecessarily. A reviewed, pinned bootstrap
library ends dependency traversal at its digest. An unselected entry
still follows its declared sources and prerequisites.

| Mode | Work |
| --- | --- |
| `incremental` | Restore available parts of the selected closure. Build missing prerequisites and run the selected targets. |
| `clean` | Configure a new build directory without package or native action imports. Build only the selected targets and their prerequisites. No shared package or developer build is deleted. |
| `require` | Reject any missing selected package. Audit the work Ninja actually runs. |
| `plan` | Resolve the host, seeds and component closure without performing a build. |

A component run is diagnostic. It never publishes a snapshot. Use the
ordinary push for integration. Source-only weekly, sanitizer and generation
jobs keep their own gates. Hosted build, packaging, publication, retention,
installer QA and CSV qualification workflows use pure Level B Rexx
(`scripts/crexx-qa.sh`), native utilities, CMake and shell without Python
or `actions/setup-node`. Configure with `CREXX_NATIVE_QA=ON` to
exercise the component route locally. The [scripting rule](../AGENTS.md#scripting-language)
requires Rexx for project automation. The [migration plan](planning/overnight-qa-repair-2026-10-14.md#22-december-2026--rexx-build-automation)
tracks any remaining component CTest `.cjs` callers. The ordinary
developer build stays incremental when editing Rexx. Registry access is opt-in.
Use a single owner for a Ninja tree, including configuration and testing.

### Package owners

The [develop publisher](../.github/workflows/build.yml) maintains
repository-linked GitHub Packages on Linux x64, Apple ARM64, Intel macOS,
Windows MSVC and Windows MinGW. Each row below has its own source key for
each host. Use snapshot and release downloads for distribution.

Each platform transfers its inputs after its own smoke, archive and
consumer checks. Its Ubuntu publisher starts when that host job finishes,
independently of the other four hosts. Windows MSVC and MinGW have
separate publishers. A failure before transfer leaves that host without
new inputs. A later SDK or installer failure preserves a completed
transfer. Opt-in compiler generation builds use the same per-host rule.
Only the publisher has write access to GitHub Packages. It signs in
`build.yml` and verifies each package by reading it back.

The development snapshot still requires all five hosts, their five
publisher results, the plugin builds and optimizer parity. A successful
package upload alone cannot qualify a snapshot. After changing these
dependencies, compare producer and publisher timestamps on a push, then
run `qa-reuse` on the same revision to verify all 67 production inputs
(13 per host plus the two VM fixture packages).

| Package | Contents and rebuild boundary |
| --- | --- |
| `dependencies` | Lemon, its parser template and re2c. Rebuild for vendor or parser inputs and incompatible profiles. |
| `foundation` | RXBIN and platform static archives for this host and ABI. Reuse requires matching compilation inputs. |
| `boot-runtime` | Current distribution copies of the two boot tools and their native libraries. |
| `bootstrap-tools` | Qualified executors for generating subsequent tools. An approved pin survives compatible changes to candidate sources. |
| `bootstrap-library` | Six Level B seed members used by the bootstrap. A compatible approved pin allows the product library to advance independently. |
| `public-rxc` | Public C compiler, parser and compatibility libraries. Check compiler, Unicode, VM and ABI dependencies. |
| `vm` | Concrete dispatch engines and JIT for the target. MSVC uses the switch engine. |
| `bootstrap` | Native helpers, catalog generator, packer, Forge executable and required providers. |
| `toolchain-g0` | Promoted `rxc-b`, its service image, Level L generator, public L libraries, assembler, linker, disassembler and contract tools. Bind these to their seed, B/L sources and shared compiler modules. Keep stage-zero members separate and compare the two generated syntax files. |
| `libraries` | Current Level B library and exits, class libraries, Level G and C images, generated members and downstream bytecode, keyed on their foundation, library and compiler sources. |
| `native` | Plugin binaries and static archives. Native source, dependency and ABI changes invalidate these inputs. |
| `forge` | Native objects and standard library archives produced with `rxforge` and the `rxvm_jit_orc` LLVM backend. Match target, individual RXBIN bytes and command options before reusing an object. Link the current target afterwards. |
| `product` | Remaining installed tools including `rxc-c` and `llrexx`, extended VMs, RXPP, drivers and support files. These depend on the downstream libraries as well as the seed. |
| `fixtures` | Ordinary VM test images and byproducts on Linux x64 and Apple ARM64. Check the exact paired library and exit bytes before loading. |

The `foundation` package contains native code for reading and writing
RXBIN. Each host needs a compatible archive. The linked `.rxbin` files
are bytecode. Once a shared image passes the portable checks, each host
can run it on its own VM or feed it to its own `rxforge`. Native objects
still depend on the target and ABI. Qualify a VM against prepared
bytecode independently of rebuilding a compiler.

The production `toolchain-g0` package and the research `compiler-g0`
selection serve different purposes. Use the [generation checks](qa-bootstrap.md#what-a-generation-check-proves)
for G1 and G2. Use the [seed review](qa-bootstrap.md#review-a-selection)
to select an older compatible bootstrap library independently of the
library shipped to users.

The [key rules](../scripts/lib/qa_plan.crexx) cover tracked inputs, submodule
revisions, the external parser when enabled, package layout and runner
profile. Change the appropriate layout revision with incompatible staging
or producer options. A commit ID belongs in provenance. Documentation and
research-only changes preserve production inputs.

Runner CPUs can differ even within the same x64 pool. For native x64
objects the QA build requests the baseline x86-64 target with the runner's
OS and ABI. Forge confirms the LLVM target for each object. The collector
checks the output hashes and records the affected objects, archives and
linked executables in each package. A missing or mismatched record rejects
that package. Apple Silicon retains the host compatibility check.
Local Forge, WebAssembly and runtime JIT keep their ordinary targets.

The Level L foundation preserves the separate seed and public SDK member
images, their matching core RXAS and the optional package link inputs.
Tests reconstruct private import directories from those inputs. They inspect
the same code shapes and declaration sets on a restored or a source build.
When using a relocated bootstrap, its `rxpa-contract` exports the host
`rxfs` declarations once for the seed compiler's private imports. The seed
linker still runs the host plugin. Building `llpublish` in a clean target
tree must succeed before the target filesystem plugin exists.

The native seed does not include the target's `library.rxbin` or
`rxcexits.rxbin`. Even an import-free source needs both when the C compiler
runs its default exits. Give each such rule an explicit search path and a
dependency on the producers and their files. Use the complete runtime images
for executable exits. Small test fixtures can share
`crexx_fixture_exit_imports`. Reserve `-x` for intentionally exit-free input.

Before pushing a build change, run `bash scripts/crexx-qa.sh scripts/qa_preflight.crexx` at the
repository root with CMake, Ninja and the native build tools available.
It checks a fresh Release graph. Supply `--portable-dir DIR` with the
authenticated `--portable-sha256 DIGEST` to check the imported graph too.
Use `--import-dir DIR` and `--bootstrap-dir DIR` for composed host inputs.
These checks inspect dependencies. Verify execution separately by building
the affected targets and running their consumers.
Run `bash scripts/crexx-qa.sh scripts/qa_preflight.crexx --build BUILD_DIR` to audit a particular
configuration. On Linux, only the RXBIN width check needs a working 32-bit
compiler and runtime. The workflow probes that capability at the check.

The [runtime check](../scripts/qa_preflight.crexx) (`runtime-audit`) inspects expanded
Ninja commands and CTest registrations for unsupported interpreters and
deadlines. After the build, run `bash scripts/crexx-qa.sh scripts/qa_audit_inputs.crexx BUILD_DIR`
with the selected `CREXX_QA_PROFILE`. It follows the generated Ninja edges
and compiler header records for the listed output roots. A native project
input outside that package's declared closure fails the job. Add new roots
with their owning component. This audit covers the declared roots and does
not attempt to infer runtime dependencies.

Run `bash scripts/crexx-qa.sh scripts/qa_preflight.crexx compiler-inputs BUILD_DIR` after configuring a
Ninja core build. It reads direct compiler invocations and walks the generated
graph for both runtime files under the declared import paths. This catches
missing prerequisites even on a warm machine. The hosted core builds and
Linux parity run this before compilation. Script-driven tools, native header
dependencies and runtime behaviour still need the relocation test, Ninja
missing-dependency audit and consumer tests.

A complete installed prefix requires the Forge archives as well as the native
and product layers. VM fixtures must match all four provider images
(`library`, `rxcexits`, `classlib` and `rxfnsg`). A missing or mismatched
provider makes the fixtures a miss. Keep usable layers and regenerate the
fixtures from ordinary producers. A required reuse run fails on any miss.

The Classic compiler depends on Level L. A change confined to its Level C
sources invalidates `libraries`, `forge` and `product`. Shared compiler
sources such as `llscalar` also feed GEN-01. The libraries package carries
the five installed images (`llctarget`, `llccompiler`, `llcdynamic`, `llrexx`
and `llcbrowser`) and the private linked image used to build `rxc-c`.
That launcher input stays outside the installed `bin` directory. A restored
build still prepares the individual inputs inspected by the package closure
test. Only the complete host manifest includes `rxc-c`.

Release and nightly qualification use the same runner-relative build directory
on each platform. The generated RXBIN can contain import locations. Moving the
build can change those bytes and force Forge to regenerate an object even when
its source key matched. Keep the byte check when changing runner paths.

The [exchange action](../.github/actions/qa-package/action.yml) resolves a
content tag to an OCI digest, fetches by digest, verifies the GitHub
attestation against the develop build workflow and checks the archive and
host before [composition](../scripts/qa_stage.crexx). Each new archive must
also pass publication readback. The publisher has separate write permissions.
On a registry or attestation timeout during publication, retry the transfer
once. Resolve an uncertain upload before repeating it, keep a known digest
fixed and verify a fresh download. A failed verification stops publication.
Ordinary jobs recover missing inputs from source. A conflicting combination
falls back to a source build. The CMake bootstrap importer independently
checks host ABI, RXBIN, catalogue, JIT and the expected file inventory. The
full installed component retains format 1. Format 2 omits the extended
product tools and format 3 contains only the seed.

### Retiring unused build packages

After a successful `develop` snapshot and portable cache save, the
[retention job](../scripts/qa_retention.crexx) checks for ordinary CREXX QA
package versions idle for 14 days. It runs on qualifying pushes. The next
push catches up after an idle period. This policy leaves release assets,
the development snapshot and GitHub Actions cache eviction independent.

Each exchange reports the immutable digests it tried to pull, including
publisher readback and interrupted verification. A direct download outside
CREXX automation does not reset this clock. The job checks all attempts
including failed and cancelled runs. It requires a complete history for
the window and full publisher records for the current and previous
published snapshot commits. Missing records, an active reader, a changed
reference or an unverified registry identity stop cleanup. The initial
observation window includes older runs without records, so cleanup waits
until they leave the window.

Run `bash scripts/crexx-qa.sh scripts/qa_retention.crexx --dry-run` to preview cleanup using the
completed snapshot publisher's rollback record. An absent record leaves
cleanup blocked. The preview never requests deletion.

Preserve bootstrap tools and libraries, compiler generations, VM qualification
images, selected digests on both `master` and `develop`, the latest two versions
per host and component, and anything with unknown or multiple tags. Check
the repository link, exact version, tag and digest again before removing
up to 20 eligible versions, oldest first. Only the final publisher job can
request deletion. A registry refusal leaves the version intact and raises
a workflow warning. Never substitute creation time for last use.

### Native commands and bootstrap selection

The [native action importer](../scripts/qa_actions.crexx) keeps the generated
Ninja graph intact. It admits an object or static archive into a build-local
overlay after authenticating the manifest and matching the compiler, expanded
recipe, source, discovered headers, input objects and output hashes. A
provider's canonical archive and compatibility copy must be declared in
the graph. Reject an action whose build hooks could leave undeclared files.
Recheck the admitted outputs around each Ninja invocation so a lost copy
cannot pass as a successful no-op. Preserve
order-only dependencies without copying the rule's line terminator. Exercise
both LF and CRLF manifests with Ninja on every host running the workflow
checks. A changed dependency leaves the original Ninja rule in
place. Treat corrupt bytes as an error. A missed cache falls back to source
on ordinary builds. Commands, link products and archived packages are
separate measures of work.

Native manifest schema 2 records the input policy separately from the
importer implementation. Bump the policy when old captures cannot establish
a required fact. A logging or Ninja rendering fix alone can reuse existing
evidence. The importer rechecks legacy records from the reviewed LF and CRLF
writers at `3649312e6` against the current recipe and all declared outputs.
The attestation and exact-revision checks still
apply. Keep test scheduling in the directory QA finalizer or a test-only
include under `cmake/tests/`. Mixed product CMake files remain inputs to
the affected package keys.

Follow the [bootstrap and GEN-01 procedure](qa-bootstrap.md). Use `qa-bootstrap` to qualify a new pair without changing the selected pair.
Use the [seed tool](../scripts/qa_seed.crexx) to review a candidate from a
successful same-repository run and record its key, commit, compatibility
and immutable digest in the approved selection. Until an owner accepts a
pin, selection follows current source. Failure to retrieve or validate an
approved pin stops that build. The current distribution still contains
its own boot tools. A failed candidate leaves the previous selection intact.

### Consumers and proof

Release smoke and routine nightly jobs can import host producers,
generators, library images and matching forge objects. The distribution
still builds its own deliverable targets and stamps. Debug parity imports
host tools and generators. Books can use the assembled installation and
still build the examples and PDFs from the selected source. Independent
1, 5 and 30 job builds, weekly qualification and release builds retain
their source path. Intel macOS Deep QA selects the same LLVM 18 installation
as the product build. This keeps native launchers available during fixture
preparation and test execution, even for an independent source build.
Local builds opt out of package reuse by default.

For a quick local edit, use the [developer presets](qa-bootstrap.md#developer-builds)
with a verified tool prefix. Fetching is opt-in. On GitHub Actions, risk-based
selection (`risk_selection=true`, `CREXX_CI_DEFAULT_RISK_SELECTION=true`) is
enabled by default on `develop` pushes and pull requests. A manual run examines
the selected commit against its first parent. The summary explains each
selected platform and test. An unavailable or empty diff, a `hard-invalidator`
ABI/catalogue/`VERSION` edit, `master`, or a `v*` tag selects the full five-host
matrix. Use `legacy_full_matrix=true` (or `risk_selection=false` on manual
dispatch) to force the full five-host matrix on any `develop` revision (for
example before running a five-host `qa-reuse` proof). Risk-selected `develop`
pushes update `dev-snapshot` incrementally with every newly built asset while
preserving untouched platform/plugin/book assets from the prior snapshot.

The `qa-portable-benchmark` lane measures Linux x64 and Apple Silicon on
the same source and parser revision. Apple Silicon (`macos-arm64`) serves as
the canonical Stage-1 `portable-donor` in `build.yml`.

After a full five-host `develop` publication (or `legacy_full_matrix=true`),
run the **Build CREXX** manual `qa-reuse` lane on the same revision with
`source_run` set to the successful `develop` push run ID. It compares all
package digests with the originating publishers’ verified readbacks and pins
the parser revision from that run. All five hosts must restore every applicable
package, exercise the installed tools and run the attested `macos-arm64`
bytecode from the portable cache. Each runner must retrieve the native action
manifest for this exact commit. A fallback to an earlier revision fails the
proof. Replay the original channel and timestamp from the attested action
manifest to reproduce the same build identity. The signed action manifest also
records the publisher's input packages and portable RXBIN digest, if used.
Reconstruct that selection in a second prefix for the Ninja check. For example,
a source build must reuse its original build-tree executables because
installation can change Linux runtime search paths. Keep the full
installed-prefix check even for a source build. Request `stage-product`,
`stage-optional` and the dynamic and static SQLite and vector targets from
Ninja. The second run must execute zero compilations, archive builds, links or
bytecode generators. Report copies separately. Audit source headers from
restored objects and run a consumer using the newly assembled prefix.

Stage-1 `portable-donor` on `macos-arm64` also exports the
[VM qualification suite](../interpreter/tests/vm_qual/expected.json) once
whenever suite or portable inputs change. Selected hosts receive the same RXBIN
images, check local provider contracts and run the applicable concrete engines,
JIT and Forge. After the selected receivers pass, `portable-save` attests the
fresh manifest/receipt and updates the cache keyed by the portable inputs and
suite sources, including its oracle. Changing a suite case leaves the product
packages reusable. For an exact standalone **Portable RXBIN consumers** check,
select the desired revision on `develop`; the workflow reads `qa-portable-donor`
and host parser receipts from the matching push.

Run **Sanitizer QA** with
`qualification=vm-only` and `daily_platform=both` for fresh native VM
checks using the prepared inputs and the attested VM suite. Set `source_run`
to the successful build run ID to retain its exact parser revision even
if the upstream parser has advanced. A missing package, reused test
result or ordinary producer build fails this proof. The
[ASan guide](ai-context/CREXX_ASAN_TESTING.md) owns the remaining daily
and release obligations.

### Interim compiler compatibility

The public `rxc` stays with the C implementation through Level G readiness.
Exercise direct compiler output, the `crexx` driver, project dependencies and
compiler exits with the installed command. Check the promoted B and Classic
compilers by name so a working C compiler cannot hide failures there.
Stage 0 uses `rxc-boot`. Stage 1 supplies `rxc-b` for the B/L libraries and
compiler sources. A restored compiler seed must carry the same
`langtools/stage1-levelb/rxc-b-linked.rxbin` that the generation driver uses.

### Opt-in research compiler generations

The [generation workflow](../.github/workflows/qa-generations.yml) uses
the separate `compiler-g0` seed and `toolchain-g1` and `toolchain-g2`
packages. Each generation includes its Level B and L inputs. The
predecessor builds the next generation, avoiding a dependency on the
output being produced. The initial research profile uses Release without
JIT or the optional DSL parser. Production never depends on research.

Use `qa-generations` to fill missing generations, `qa-generations-fresh`
for an independent self-build and `qa-generations-reuse` to require
verified predecessors and rerun their consumers. Only a fresh run
establishes fresh convergence. MSVC supports the seed and G1 consumer.
Full GEN-01 still requires both engines, including the threaded VM.

## Deployment

Verify the develop commit, normal CI, package readback, snapshot assets and
explicit Deep and daily memory runs before updating the two scheduled workflow
definitions on master. Scheduled jobs resolve develop once and use its exact
source. Master remains the release branch. Deploying a scheduler does not
promote the product or change any release tag.
