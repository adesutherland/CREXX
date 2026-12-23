# Overnight QA repair — 14 October 2026

## 23 December 2026 — Fast Apple-Silicon portable donor, risk-selected `develop` pipeline, and incremental `dev-snapshot` publication

Adrian approved three pipeline efficiency changes so ordinary `develop` pushes and pull requests do not compile portable `.rxbin` outputs across multiple hosts or stall behind `macos-15-intel`, while keeping `dev-snapshot` current with every newly built asset:

| Criterion | Observable pass condition and check | State |
| --- | --- | --- |
| M6.6-AC01 | Stage-1 `portable-donor` runs on `macos-arm64` (`macos-15`) immediately after `version`. On a `crexx-portable-v2` cache hit it verifies the attested payload without configuring CMake; on a miss it restores `macos-arm64` host tools, builds only the 15 minimal portable targets (`library`, `compiler_exit_bin`, `classlib`, `rxfnsg`, `test_rxvml_spans_bin`, `test_context_output_bin`, `test_initializer_lineage_bin`, `llrxascataloggen`, `rxpa-contract`, `fs`, `rxc`, `rxas`, `rxlink`, `rxbvm`, `rxtvm`) plus `_hash` (`rx_hash.rxplugin` for `qa_vm_bundle` RXPA contract sealing) without LLVM, signing, installers or `qa-smoke`, exports `portable.json` (`producer: "macos-arm64"`) and `qa-vm-bundle`, and feeds `-DCREXX_QA_PORTABLE_DIR` to every selected Core host (`core-mac-arm`, `core-linux`, `core-msvc`, `core-mac-intel`, `mingw-core`) in the same workflow run while `crexx_portable_copy` in `cmake/CrexxQaPortable.cmake` preserves `rxfnsg.rxbin`'s `rxunicode_core` (`bin/rxunicode-core.rxbin`) autoload dependency for `rxforge` stdlib linking. | Donor export, downstream Core consumption, 3-host `portable-proof` and `portable-save` verified in `#51343342351`; `crexx-portable-v2` cache-hit check next |
| M6.6-AC02 | Default risk-based host and tier selection (`CREXX_CI_DEFAULT_RISK_SELECTION=true`) applies to `develop` pushes as well as pull requests (`delivery-gate-full-matrix` stays on `master`, `v*` release tags, `lane=all`/`cuda`, and `legacy_full_matrix=true`). `macos-x86_64`, `windows-mingw`, `llama`, and `optimizer-parity` run only when changed paths implicate their owned mechanisms; `hard-invalidator` ABI/catalogue/`VERSION` edits still select all five hosts and `llama`; `qa-reuse` and `qa-laptop` (`host=all`) bind automatically to the `verified-<profile>` receipts published by the target `source_run`. | Verified in `#51343342351` (`1h17m` build+proof+books) and `qa-selection` in `#51377324265` / `#51377332725` |
| M6.6-AC03 | Pure-Rexx `publish_snapshot collect` replaces `scripts/collect-release-assets.sh`, validating against the run's selected `core_jobs`, `llama_jobs` and `run_docs` on `dev-snapshot` while retaining 100% full-inventory enforcement on versioned `v*` releases. `publish_snapshot` preserves untouched platform ZIPs, `.pkg` installers, `-signed` companions, historical `CREXX-sdk-<sha>-*.zip` archives, and existing book PDFs when their producer job was skipped by risk selection (superseding PDFs only when `documents` ran and failed, and superseding a platform's `.pkg`/`-signed` companion only when that platform's Core/plugin asset is refreshed), and records both updated and carried-forward snapshot assets with SHA-256 digests in the release notes. | Verified live on `dev-snapshot` in `#51343342351` (`fb346eaa7`) including retained `macos-x86_64` assets and 4 verified book PDFs |
| M6.6-AC04 | `qa_actions` indexes file SHA-256 lookups in sorted order (`O(log N)` binary search), deduplicates header lists via `arraysort`, and joins captured action JSON in bounded chunks so `qa_actions restore` and `save` avoid `O(N^2)` linear scans across ~250k header references. | Verified locally and in `#51343342351` (`31m`–`43m` Core jobs) |

1. **M6.6-STEP01 — done (AC01/04):** Switch `qa_portable` and `qa_vm_bundle` canonical donor metadata and keys to `macos-arm64`, add the Stage-1 `portable-donor` job and current-run artifact consumption in `build.yml`, `release-core.yml`, `qa-portable.yml`, `qa-portable-restore` and `qa-portable-save`, preserve `rxunicode_core` ordering in `CrexxQaPortable.cmake`, and upgrade `qa_actions` SHA-256 caching to `O(log N)`.
2. **M6.6-STEP02 — done (AC02):** Enable default risk selection on `develop` pushes in `ci_matrix.crexx` and `build.yml`, classify CI/packaging script edits under `importer-ci` (`linux-x64`, `macos-arm64`, `windows-x64`) and macOS installer/stapling edits under `macos-packaging`, export `selected_profiles` for `portable-proof`, and bind `qa-reuse` / `qa-laptop` (`host=all`) to `source_run` verified receipts.
3. **M6.6-STEP03 — done (AC03):** Implement pure-Rexx `publish_snapshot collect` and scoped `is_superseded_for_update` + retained-asset notes in `publish_snapshot.crexx`, wire incremental `dev-snapshot` gating in `build.yml`, and extend `test_qa_wave2a_rexx.crexx` and `test_qa_wave2b_rexx.crexx`.
4. **M6.6-STEP04 — in progress (AC01/02/03/04):** Verified `#51343342351` (`Build CREXX` + `Publish Dev Snapshot`), `#51343342274` (`CodeQL`), published book PDFs, and local Mac `dev-snapshot` install/Space Campaign smoke on `fb346eaa7`; completing hosted `qa-reuse` (`resolve_phony_closure` multi-output file-set indexing in `scripts/qa_actions.crexx`), `qa-laptop` (`portable_prepare` `.git/info/attributes` + clean index on Windows `core.autocrlf=true` in `scripts/qa_portable.crexx`; Linux & macOS already verified green in `#51377332725`), and `sanitizers.yml` `vm-only` (`tools/asan-run.sh` `setsid` binary-exec fix + `CMakeFiles/crexx-qa-boot` native-walk exclusion in `tools/sanitizer_fixture_integrity.crexx`).

## 22 December 2026 — Rexx build automation

Adrian requires [Rexx for project scripts](../../AGENTS.md#scripting-language).
Carbon Developer owns implementation and the review of `rxbuild`. The
Build Steward owns the dependency audit, independent qualification and
publication. The writing agent owns user guidance. Existing Node.js
callers remain migration work, including the laptop helper, CMake test
registration, graph test harnesses, package exchange, workflow actions,
book checks, publishing and recovery. Keep their requirements visible
until the replacement is verified.

| Step | Acceptance and dependencies | State |
| --- | --- | --- |
| M6.1 | Trace every project script from the developer and hosted entry points through generated build commands, CTest and invoked helpers. Distinguish project code, browser assets and external tool requirements. Identify the first usable Rexx interpreter on a clean machine. | In review |
| M6.2 | Review the existing `crexx` driver and both plan formats before selecting an orchestrator. Prove a fresh graph, an unchanged repeat, a content change at the same timestamp, missing outputs, preview accuracy and a scoped rebuild that converges on the next invocation. Record decisions on any proposed change to public syntax or graph semantics before implementation. | Both repairs verified with the installed tools on Apple Silicon. Shared fixture migration remains at M6.4 and hosted checks at M6.5 |
| M6.3 | Replace laptop setup and build scripts with Rexx. Use C only where the bootstrap must run before Rexx is available. Verify local source builds, prebuilt and offline inputs, task selection, preview, refresh, failure recovery and warm builds with no unwanted producer commands. | Implemented in pure Rexx (`scripts/crexx_dev.crexx` + ISO C99 Stage-0 `tools/bootstrap/crexx_dev_boot.c`) and verified locally without Node.js or Python. Hosted multi-platform confirmation at M6.5 |
| M6.4 | Move remaining project build, test, packaging, book, maintenance and publication logic to Rexx. Verify each migrated route without Node.js or Python. Keep independent tests, signed input checks, exact revision selection and snapshot recovery after interrupted writes. Replace old callers and remove unused dependencies in the same increment. | Build, replay, Forge, preflight, release/SDK/llama packaging, signing, stapling, installer QA, CSV qualification, steward, seed, QA-19 retention, snapshot publication/recovery, and workflow callers migrated to pure Rexx and verified locally without Node.js or Python. Component CTest `.cjs` harnesses and hosted M6.5 matrix qualification remain open |
| M6.5 | Repeat the checks on Linux x64, Apple Silicon, Intel Mac, Windows MSVC and MinGW as applicable. Verify the full push, same-revision replay and VM-only checks. Reconcile the guides with the actual prerequisites and delivery evidence before closure. | Open |

Keep M0–M5 acceptance intact. A successful run of the existing pipeline
provides a comparison for the migration. It cannot establish removal of
a runtime that was available to the job.

### M6.1 entry points to verify

Start with the user's command or workflow and follow the processes it
launches. Check the commands generated by CMake, the CTest fixture setup
and the tools started by child processes. A successful configuration or
a cache hit can hide a dependency needed on the first build.

| Route | Boundary to check before removing a prerequisite |
| --- | --- |
| [Laptop builds](../qa-bootstrap.md#developer-builds) | On a machine with no cREXX installation, establish the native VM and bootstrap tools before running Rexx. Test an imported host kit separately. Exercise source selection, offline reuse, library edits and documentation work without rebuilding the compiler suite. |
| [Imported Release builds](../../cmake/CrexxToolDependencies.cmake) | Trace Forge object and library emission through the cache wrapper on both a miss and a hit. Keep provider inputs, host CPU selection and object verification. Building a target that never invokes Forge cannot prove this route. |
| [CTest](../../cmake/CrexxQaTiers.cmake) | Follow each tier's preparation targets and shared fixture setup. Test an ordinary build, an external donor and a damaged donor. An unchanged run must do no producer work. A VM-only run must use the verified images without invoking a compiler. |
| [Hosted builds](../../.github/workflows/build.yml) | Follow composite actions, inline commands, platform installers, book checks, package readback and snapshot recovery. Check both the workflow dispatcher and the selected source revision for scheduled and manual jobs. |
| [CSV qualification](../../.github/workflows/csv-qualification.yml) and [installer QA](../../.github/workflows/llama-installer-qa.yml) | Check these separately. Both workflows and their CSV packaging, runtime-qualification and macOS/Windows installer-QA helpers now run in pure Rexx via `scripts/crexx-qa.sh` with `actions/setup-python` and `shell: python` removed. An ordinary core push does not exercise those paths; verify hosted execution at M6.5. |

Record the last caller before retiring a tool. Distinguish browser code
delivered with an application from project scripts executed to build or test
it. A runner's own action runtime is a separate dependency from a project
script invoked by that action.

### M6.2 approved graph repairs

Keep the existing build owners. Actions schedules hosts and controls
permissions. CMake and Ninja bring up the native prerequisites, Stage 0
and Stage 1, wire imported targets and register tests. A compatible
installed toolchain can skip that preparation. The installed `crexx`
driver and its worker own compilation of programs and libraries. Use
[rxbuild](../../tools/rxbuild/README.md) for declarative Rexx graphs once
the driver, Level L tools, libraries and providers are available. Keep
`.build` compatibility in `rxbuild-legacy`. Keep package selection,
publication and recovery in Rexx with their existing verification gates.

On 22 December 2026 Adrian approved both repairs and their regression
tests. Preserve the existing plan language and command syntax. Carbon
Developer implements the changes. The Build Steward verifies each
through the installed commands before relying on previews for CI.

1. Track planned actions separately from completed work. A current target
   must show zero planned actions. Show consumers that may need work
   when an upstream result is unknown. Preview must leave files untouched.
2. Reuse the graph reader's existing fingerprints of declared inputs,
   dependencies, outputs and action settings. Include the identity of
   the tools actually invoked, including replacements at the same path.
   A later timestamp on unchanged bytes must cease to schedule work.
   Preserve explicit force, interruption recovery and missing or damaged
   output checks. An input edit at a restored timestamp must still rebuild.

Check both a direct command and a program with a prerequisite through
`crexx` and `rxbuild`. Cover a tool replaced at the same path, missing
secondary output, corrupted content and a failed action. Repeat after a
scoped rebuild and require zero unnecessary work. Verify that preview
preserves output, state and the directory tree. Compare real producer
commands with the plan on all supported hosts at M6.5.

The maintained [graph regression](../../tools/rxbuild/graph/README.md#check-the-reader)
also covers executable selection under the action's working directory.
A non-executable Unix file must not hide the actual command in a later
search directory. Native output must remain executable after installation
and a rebuild must repair lost execute permission.

## 22 December 2026 — component builds and qualification

Adrian approved M0–M5. Carbon Developer implements each step and its
regressions. The Build Steward coordinates checkout windows, independently
qualifies changes and owns publication and rollback. Apply the constraints of
QA-11 through QA-19 below. Retain the C `rxc` default, offline source builds
and production independence from research. Keep ordinary work free of elapsed
cutoffs. Use timings to select producers and diagnose delays. Leave `master`,
branch protection, release policy and platform scope unchanged.

| Step | Acceptance and dependencies | State |
| --- | --- | --- |
| M0 | Repair QA-18 first. Audit source, imported bootstrap and portable Ninja graphs before expensive work. Prove exit consumers get the library and restored providers have both installed and compatibility names. Exercise a missing copy, stale evidence and an installed native consumer. Install multilib only for the 32-bit check. Recover the five-host build and verify its snapshot. | Five hosts, delivery and snapshot recovery verified |
| M1 | Offer read-only checkout, preflight, diagnosis, run, book, seed, retention and release checks. Test offline fixtures and live readback. Explain seed differences and require explicit selection for promotion or rollback. Keep QA-19 deployment separate. | Run, books and snapshot readback verified. Seed promotion remains a separate decision |
| M2 | After M0, separate the approved bootstrap library and its required modules from the current product library. Validate the seed interface before reuse. Prove selective invalidation, partial and corrupt input handling and source fallback. On fresh runners at the same revision, exercise the whole product and optional targets on all five hosts. Require zero compiler, archiver, linker and bytecode generation actions on unchanged inputs. Verify the installed consumers. | Local replay passed. Hosted acceptance open |
| M5 | Bring laptop work forward alongside M2. Provide documentation, app, library and compiler presets. Make fetching verified tools opt-in. Show the plan and support refresh, offline operation and selected clean builds. Prove a library edit and a documentation edit leave the compiler suite untouched. Exercise a new directory, a warm directory and missing or incompatible assets. | Local edits, offline imports and source switching checked. Authenticated laptop fetch still open |
| M3 | After M2, compare the same portable workload on Linux x64 and Apple Silicon including queueing, transfer and consumption. Feed one validated RXBIN set to native VMs, plugins and Forge on all hosts. Select work by changed inputs and platform risks, report reasons and preserve manual, overnight, weekly and clean qualification. Require evidence for every reused and rebuilt component before snapshot publication. | In progress. Selection opt-in pending G3 |
| M4 | Qualify a versioned, sealed RXBIN suite against independent expectations on each supported VM. Cover instructions, signals and unwind, sustained memory churn, RXPA, SAA, JIT and Forge as applicable. Verify Linux ASan with leak detection and Apple ARM ASan build only the affected native owners. Reject incompatible suites and prove no compiler rebuild. | In progress. Hosted qualification open |

Use the last verified inputs for rollback. A failed candidate cannot replace
an approved seed. Keep the last good snapshot until its replacement passes
the delivery checks. A package hit alone proves neither execution nor reuse.

M2 relocation covers the parser-enabled `rxpp-sh` executable. Discover its
companion tools relative to the running executable after checking the existing
environment overrides. The default-lookup test must resolve a macro unique to
the relocated copy, map its diagnostic and leave the original install alone.
Check that a change of build directory alone requires no recompilation.

For M2 the publisher records the configured revision, channel and timestamp
in the attested action manifest. A fresh same-revision replay must use those
values, check the revision and audit the original source headers in the new
checkout. A different revision must retain its own build identity. Require
the same product targets on the publisher and consumer, including MinGW.
Check quoted Windows CMake paths during seed projection. Keep MinGW JIT
runtime discovery separate from linking so an imported module still stages
and verifies its DLLs and install inventory. Test a missing staged file.

For M2 on Linux, capture the native actions before the 32-bit RXBIN
check installs multilib. That installation can replace the host compilers.
The recorded compiler digests must describe the tools that produced the
objects. Keep the width check mandatory before transferring the inputs
to the publisher. Verify the order in the workflow, then require a fresh
Ubuntu runner to reuse both native archives and execute the unchanged
product and optional targets without rebuilding.

M2 checks installed tools and build reuse independently. Restore every
published digest and exercise the complete installation. For the Ninja check
reconstruct the original package selection and portable donor from the
attested build. Installing an ELF tool can change its runtime search path.
Replacing a build-tree tool with that copy changes its bytes. Reject missing
or inconsistent selections and unknown compiler inputs. Check valid empty
MSVC include records separately from missing or stale records. Use the same
validated CMake overlay for local and registry packages, retaining the
digest requirement for every approved pin.

For M5, test the documented default example group including its UI programs
in an empty directory. Its opt and noopt tests must use the same verified
host VM and linker as their preparation graph. Keep the local product tools
for ordinary builds and QA. Check that the CLI retains every requested target
and that short build presets never invoke the default all-target build.

## 21 December 2026 — selective build and delivery

Adrian approved the revised pipeline for Linux x64, both Mac architectures
and Windows MSVC and MinGW. Preserve the C `rxc` default until Level G is
ready, normal local incremental use without a registry, and production
independence from research. The Build Steward owns this integration. Compiler
and assembler candidate patches remain separate. This change grants no
release, language, ABI or branch protection change. Adrian also requires
the complete revised workflow and its invoked tools to run without Python.
Check source, generated commands and the configured CTest selection. Keep
independent developer and research tools outside the pipeline.

| Step | Observable acceptance and dependency | State |
| --- | --- | --- |
| QA-11 | Slow successful work completes. Parser, signal, generation and installer harnesses propagate actual errors, drain output and clean up. Empty mandatory selections fail. | Hosted QA passed |
| QA-11a | Trace supervision into test programs, editor workers, native and browser harnesses and installer helpers. Remove ordinary elapsed cutoffs at source. Check delayed completion, child failure and cleanup, preserve deliberate timeout API tests and diagnostic sampling, and reject regressions before the host build. | Hosted QA passed |
| QA-12 | Plan selected hosts and components before building. Check actual Ninja prerequisites and producer actions, including generated Unicode, compiler exits, declarations and executable inputs. Distinguish restores, executed work and consumer tests. Exercise invalidation and missing inputs. | Hosted QA passed |
| QA-13 | Reuse qualified native foundations, bootstrap tools, public compiler, VMs, providers, Forge and Rexx outputs independently. Require compatible source, recipe, ABI, target, compiler and payload. Verify local cold, warm, leaf edit, partial miss and corruption paths after QA-12. | Hosted QA passed |
| QA-14 | Select approved seeds independently of current candidate sources. Candidate failure preserves the approved selection. Require fresh GEN-01 G1 and G2 comparison and consumers where supported, MSVC through G1, and separate production Level L convergence. Promotion requires a reviewed compatible digest. | Hosted QA passed |
| QA-15 | Qualify one Linux-produced portable payload with native consumers on all five targets. Use only validated portable outputs, preserving platform-specific fallback and native launchers. Follow QA-13 with independent relocation and provider checks. | Hosted QA passed |
| QA-16 | Separate selected component, clean source, integration, memory, distribution and publication jobs. Transfer qualified outputs independently. Require revision-specific publication checks, recoverable snapshot updates, installed examples, books and plugins. Preserve independent deep, weekly and release gates. | Hosted QA passed |
| QA-17 | After local qualification, verify the develop push and snapshot, then require another run on independent hosts at that SHA. Compare actual product actions and payload digests, with no silent rebuild. Require VM-only sanitizer execution with ordinary inputs and native command audit on Linux and Apple Silicon. | Foundation replay and VM checks passed. Full product proof remains open in M2 |
| QA-18 | Preserve native reuse across importer-only edits. Version the required capture evidence independently of Ninja rendering. Revalidate the reviewed previous format and reject incompatible evidence, toolchains, recipes, inputs and payloads. Verify LF and CRLF, cold and warm builds, consumer archives and exact-revision replay on all QA-13 hosts. | Reopened in M0 after a restored provider lost its archive copies |
| QA-19 | Retire only CREXX internal QA package versions after 14 days without recorded automated use, as approved by Adrian. Manual downloads do not extend this period. Protect current versions, approved and candidate seeds, rollback versions and active jobs. Incomplete evidence must prevent deletion. Exercise the eligibility boundary, missing records, protection and the exact deletion scope before enabling it. Keep releases, snapshots and Actions caches independent. | Local checks passed, deployment pending |

## 18 December 2026 — QA for the self-hosted transition

Adrian approved QA-01 through QA-10. Keep native ownership checks distinct
from language correctness. The current C compiler remains a compatibility
and bootstrap dependency. Transfer language qualification to the Rexx
compilers as each is promoted. No language, ISA, package ABI or release
acceptance change is authorised here.

The [QA guide](../QA.md) describes the local and hosted checks. The table
tracks implementation. QA-07 separately requires the hosted results for
the published revision, including both scheduled workflow definitions.
A completed implementation does not establish platform qualification.

| Step | Delivery and observable acceptance | Status |
| --- | --- | --- |
| QA-01 | Trace the differing Level L output to its owner. Independent Release builds at 1, 5 and 30 jobs must agree byte for byte. Intel macOS and Apple ASan must finish their assigned tests. | Implemented |
| QA-02 | Require positive dispatch of every public opcode on both engines and real LLVM execution in a separate instrumented runtime build. Run Apple ARM64 ASan and Linux x64 ASan with leak detection. | Implemented |
| QA-03 | Preserve each native provider boundary and historical sanitizer regression in the combined selection. Reject missing members, invalid reports and empty jobs. | Implemented |
| QA-04 | Reuse validated ordinary producers and bytecode. Reject incompatible, changed or mixed inputs. Build and audit the native owners under instrumentation. | Implemented |
| QA-05 | Compare independent optimizer expectations at O0, O1 and O2, retaining broad parity for deeper verification. | Implemented |
| QA-06 | Reduce repeated language permutations and unchanged C compiler internals in routine jobs. Retain compatibility, changed-owner, weekly and release checks. | Implemented |
| QA-07 | Document the gates. Check local builds and affected tests before publishing develop. Verify hosted jobs, packages and snapshot before deploying scheduled workflow definitions to master. Keep outstanding platform evidence explicit. | Publication gate |
| QA-08 | Exercise the production Level L generator, convergence, services, metadata, limits, packages and independent consumer without a research dependency. | Implemented |
| QA-09 | Test shipped applications, examples, working book listings and errors against expected behaviour. Verify installed consumers and the four versioned PDFs. | Implemented |
| QA-10 | Reuse trusted, compatible build packages by content, on Linux x64, Apple ARM64 and Intel, Windows MSVC and MinGW. Verify cold generation, reuse, invalidation and fallback. Keep independent producer builds. A local Rexx leaf edit must rebuild its consumers without rebuilding unrelated tools. | Implemented, hosted verification under QA-07 |

Begin with the failing inputs and package boundaries. Qualify the new
selections independently before joining the existing push and overnight
gates. Keep full release and explicit broad assurance available. A reused
producer is not proof that the current source can bootstrap itself.

### QA-10 — Cross-platform reuse approved 18 December

1. Split native seed, generator dependencies, production B and Level L
   foundation, downstream libraries, native runtime, forge objects, remaining
   product tools and ordinary VM fixtures. Key each by its inputs and host.
   Preserve private seed images and the two independent Level L outputs.
   A changed leaf must leave its unaffected ancestors reusable.
2. Keep research opt-in. Freeze the compiler seed separately, use the
   predecessor to produce each subsequent generation and check G1 against
   G2 and an independent consumer. Keep clean self-build proof available.
   Production and ordinary installation must work without research.
3. Publish only from trusted builds. Verify provenance, identity, contents
   and compatibility on import. On a miss build the affected inputs from
   source. Retain independent clean build, release and reproducibility gates.
4. Prove a second run restores unchanged packages on each supported host,
   exercises installed consumers and rejects wrong or mixed inputs. For
   Linux and Apple ARM64 verify VM-only ASan with ordinary inputs restored
   and an audit of actual build commands. Keep Linux leak checks enabled.
5. A second runner can have a different CPU within one x64 host profile.
   Request baseline x86-64 for the release QA wrapper's native Forge
   objects, verify the actual LLVM target and bind the output digests to
   the staged launchers and archives. Reject absent or inconsistent evidence.
   Keep normal local Forge, runtime JIT and WebAssembly target selection
   unchanged. Require installed execution on a separate runner.
6. Publish each qualified platform independently. Verify that the first
   eligible publisher can run while a slower host is still building. A
   missing transfer must leave that profile unpublished. Require all five
   verified results before the development snapshot and check same-revision
   reuse under step 4.

### QA-01 — Separate host launchers from the generator source identity

`rxforge` selects native instructions for the build host. The Level L
generator previously embedded the digest of that native `rxlink` executable
into `rxlanglib.rxbin`. A host change can therefore change a public
bytecode image with identical compiler inputs. The overnight manifest
alone does not identify which producer changed.

1. Bind the embedded linker identity to the exact packed RXBIN input
   when the selected producer supplies one. Preserve the native executable
   digest for the private wrapper cache and for standalone or imported
   tools without a declared payload. Keep the remaining closure unchanged.
2. Vary launcher bytes independently of the packed input. Only the wrapper
   fingerprint should change. Varying the packed input must invalidate both
   identities. Verify L1/L2 convergence, a no-op repeat and the existing raw
   product comparison across the three independent builds.

### QA-01 — Windows native executable stack

The deep Forge signal case crosses the VM's 128-entry scratch pool. Its
synchronous cold calls also nest native dispatcher frames. On MinGW the
standalone program exhausts the Windows stack before returning its result.

1. Set the Windows executable stack reserve to 8 MiB in the native linker
   settings shared by `rxforge` and `crexx -native`. Preserve explicit linker
   settings, commit size defaults, other platforms and the VM call path.
2. Check both linker families and overrides. Run the unchanged full and
   stripped Forge cases on the supported Windows engines. Require the
   result 1, 131 native entries, 131 synchronous calls and zero deoptimisations.

## 7 December continuation — reproducible source discovery

Restore reproducible Release library images from stable source and binary inputs.
Source directory enumeration order must not change the compiler's imported
declaration set. Preserve source root and extension precedence, optional roots,
and iterator failure handling.

The Level L generator stamp incorporates the base library digest. A changed
`library.rxbin` therefore also changes the prepared generator and `rxlanglib.rxbin`.

1. **D07-AC01:** Given the same source root in two enumeration orders, discovery
   returns the same filename order and `rxqueue` emits identical RXAS and RXBIN.
   Exercise the real compiler and extend the existing injected iterator control.
2. **D07-AC02:** Library and Level L bootstrap output match in the scheduled
   Release build at 1, 5 and 30 jobs. Keep the original manifest comparison.

1. **D07-STEP01 — done:** Reproduce the source-order dependency at `rxc` and
   trace the changed declarations through assembly and source stripping (AC01).
2. **D07-STEP02 — done:** Reuse sorted discovery for source roots, verify resolver
   behavior and the two controlled `rxqueue` builds (AC01).
3. **D07-STEP03 — todo:** Verify the repaired revision in scheduled Deep QA (AC02).

## 27 October continuation — PHP fixture helper closure and fast coverage

Restore the composed PHP grouping control and catch its source/helper closure
failures in the normal fast gate before overnight QA. All five affected
comprehensive jobs stopped at the same missing `named_child`/`expression_child`
fixture definitions; their composition from the real reader is already repaired.
Keep the existing synthetic-tree oracle and avoid PHP grammar generation or a
broader translator campaign. This is separate from the unresolved intermittent
Intel ADDRESS registration cause.

1. **O27-AC01 — done:** the fixture includes the real reader expression and
   helper bodies, with checked extraction boundaries and source-change tracking.
2. **O27-AC02 — done locally:** `example_php_reader_group`
   belongs to smoke, retaining explicit compiler/assembler/linker, curated
   imports, base/SDK image and product-VM preparation dependencies.
3. **O27-AC03 — done locally:** the freshly composed fixture compiles, assembles
   and links against the published SDK and passes on the product VM with exact
   grouping assertions. Registered smoke-tier and preparation metadata are checked.
4. **O27-AC04 — open:** verify the affected hosted comprehensive gate at the
   repaired revision; focused proof alone does not close platform assurance.

1. **O27-STEP01 — done (AC01):** review the common missing-helper cause and the
   existing source-composition repair.
2. **O27-STEP02 — done locally (AC02):** promote the existing control to smoke
   and update its owning grouping contract without adding another oracle.
3. **O27-STEP03 — focused proof done; publication and hosted proof pending
   (AC03/04), depends on STEP02:** central consumer and metadata checks are
   complete. Review/publish the scoped repair and inspect affected hosted
   comprehensive proof. Keep pending gates open.

## 26 October continuation — independent ADDRESS contexts and log delivery

### Vision and intended outcomes

Restore the failed ARM callback check from the existing hotfix checkout and
distinguish log-delivery failures from product qualification. Preserve independent VM
contexts, intentional callback overlap, byte-span and release-count assertions,
and all platform correctness gates. Reuse passing qualification; this repair
does not commission another functional or sanitizer matrix.

### Acceptance criteria

1. **O26-AC01 — diagnosed; cause investigation open:** distinguish the ARM
   independent-context registration failure from its later callback/count
   failures. Preserve the first registration diagnostic. Intel correctness and
   installed qualification passed; DNS failure uploading their logs is a
   delivery failure, not a product defect.
2. **O26-AC02 — open; hosted registration cause unproven:** repair the cause without serializing the
   independent contexts, hiding failed assertions or weakening callback ownership.
   Reuse Intel's passing product qualification and keep its external DNS failure
   distinct; do not repeat successful tests merely to retry an upload.
3. **O26-AC03 — done for the initialization repair:** run bounded affected Debug checks and a current core
   build. Keep the small span regression in normal smoke coverage. Check native
   context initialization with focused maintained sanitizer proof; do not pull
   unrelated compiler bootstrap or full functional panels into this repair.
   Span and direct host-callback checks qualify this native boundary; the Level C
   host check remains outside this increment because it requires a Level L bootstrap.
4. **O26-AC04 — locally qualified; publication prepared:** review and publish only the repair to hotfix/develop,
   verify exact-revision normal CI and snapshot publication, and remove task
   diagnostics. Preserve unrelated local drafts and the release/schedule boundary.
5. **O26-AC05 — done:** common VM initialization establishes a zero
   `prepare_only` flag and NULL callback-signal destination even in poisoned
   caller storage. Keep this independently reproduced initialization defect
   distinct from the still-unidentified hosted registration failure.
6. **O26-AC06 — locally qualified; native Windows CI pending:** the native RXAS catalogue generator uses binary scratch
   streams beside its requested output instead of relying on Windows CRT
   `tmpfile()` permissions. Preserve emitted catalogue bytes, metadata fingerprints
   and atomic final replacement. Clean owned scratch files on success and failure;
   an unsuccessful generation preserves any existing final output. Qualify the
   small generator and its affected consumer without another VM or compiler matrix.

### Implementation steps

1. **O26-STEP01 — done; original cause remains open (AC01):** inspect the two failed job logs and
   actual candidate checkout, reconcile hotfix and add a first-registration
   diagnostic. Bounded unsynchronized and aligned cold-start replays have not
   reproduced the hosted failure; remove the temporary alignment experiment.
2. **O26-STEP02 — initialization repair done; callback cause open (AC02/05), depends on STEP01:** repair the identified
   callback cause, preserving the separate log-delivery diagnosis.
   Establish the missing common context defaults with a poisoned-storage
   regression before changing the owning initializer (AC05).
3. **O26-STEP03 — locally qualified; publication prepared (AC03/04), depends on STEP02:** freeze, review, run the
   affected checks and current core build, then publish the bounded repair and
   inspect normal CI without claiming full Deep or original-incident closure.
4. **O26-STEP04 — locally qualified; publication prepared (AC06):** review Peter's Windows generator diagnosis,
   repair only scratch-stream placement/cleanup, exercise denied-CRT-temp and
   publication-failure controls, and publish as a separate compatible repair.

## 25 October continuation — core Deep QA contracts

Restore the affected core Deep checks without publishing held research work,
changing runtime behavior or weakening generated-file, portable-output and
public-link assertions. Retain catalog fingerprint regeneration and the full
scheduled gate; focused retries qualify only their selected job families.
Manual `job_family=all` preserves platform-only comprehensive retries;
`comprehensive` selects its platform matrix, while `release` and `books`
require `platform=all`. Family/platform concurrency groups keep independent
retries from replacing one another; the cancellation policy is unchanged.
Scheduled runs and manual master dispatches resolve develop from the control
workflow; other explicit candidate refs retain their event SHA, and the resolved
candidate/control ref is reported before qualification with invalid resolution
refused before checkout.

1. **O25-AC01 — todo:** the existing graph audit accepts only existing tracked
   regular checkout inputs with zero-input phony fallback rules that are actual
   CMake regeneration dependencies, including valid paths containing spaces.
   Real generated missing edges and every unproved exception or alias fail.
2. **O25-AC02 — todo:** the native PARSE boundary target declares its private
   headers' C11/MSVC atomic requirements and retains all failure/lifetime checks.
3. **O25-AC03 — todo:** host-native manifest keys and SAY newlines preserve exact
   refusal/output assertions; the RXPP IF/IFN headings preserve their public
   anchors and both supported syntax forms. Focused checks and affected hosted
   comprehensive/book checks pass.
4. **O25-AC04 — todo:** manual family selection preserves legacy platform-only
   retries, both Windows toolchains, and the Release jobs 1/5/30 comparison.
   Irrelevant platforms are rejected; partial runs never record full assurance.

1. **O25-STEP01 — done:** inspect the failed owners, preserve unrelated inputs
   and record these bounded contracts before implementation.
2. **O25-STEP02 — done:** repair and peer-review the existing owners; extend the
   existing audit CLI and clean selector tests without a second graph framework.
3. **O25-STEP03 — done:** run the small real-Ninja classifier controls, native
   boundary and portable/link checks through the execution coordinator.
4. **O25-STEP04 — todo:** publish reviewed fixes and retry the affected books,
   Windows comprehensive and Release graph families. Broader release/sanitizer
   obligations remain separate and unchanged.

## 22 October continuation — MSVC sustained-VM harness compilation

### Vision and intended outcomes

Restore the overnight Windows MSVC correctness lane on the existing hotfix
branch and publish the bounded repair to develop. The sustained-VM harness
includes private VM headers and must declare their C11/atomic requirements
on its own target, including when defined outside the interpreter directory.
Keep runtime behavior, sustained workload/oracles, platform coverage and the
approved sanitizer cadence unchanged. Preserve unrelated local work and
private develop commits; this is a build repair, not release promotion.

### Acceptance criteria

1. **O22-AC01 — done:** identify the actual failing source and generated command
   in the overnight MSVC job. The failure is compilation of
   `test_sustained_vm.c` without C11 or the MSVC atomic option, before CTest;
   the four other comprehensive platforms passed.
2. **O22-AC02 — implemented; actual MSVC proof pending:** declare C11 and the MSVC atomic option on each sustained
   harness target. Extend the existing real-MSVC preflight to require the
   sustained harness command as well as both attached-provider commands;
   each unchanged positive command compiles and removing only atomic support
   fails with the expected diagnostic. Run that preflight during normal MSVC
   publication before building the product as well as in overnight QA.
3. **O22-AC03 — done:** refresh the existing normal Debug core build and affected
   harness/fixtures, inspect generated commands, and pass the three existing
   sustained scenarios on the switch VM. No native ownership algorithm changes
   or new sanitizer campaign are required for target compile settings.
4. **O22-AC04 — publication prepared; hosted status pending:** review and publish only this repair and its durable plan
   on hotfix/develop. Verify remote identities, inspect normal automatic CI,
   and use its targeted MSVC preflight to verify the actual Windows compiler.
   Keep pending broad platform assurance explicit and remove task diagnostics.

### Implementation steps

1. **O22-STEP01 — done (AC01):** inspect the overnight jobs/log, read the owning
   build declarations and preflight, synchronize hotfix with remote develop,
   and record the bounded contract before implementation.
2. **O22-STEP02 — done locally (AC02):** apply target-local C11/atomic settings following
   the existing private-header consumer pattern and extend preflight discovery
   with exact required-source counts.
3. **O22-STEP03 — done (AC03), depends on STEP02:** reuse the prepared Debug tree,
   rebuild current core plus affected prerequisites and run the three existing
   switch-VM scenarios; inspect the final diff and generated commands.
4. **O22-STEP04 — publication prepared (AC04), depends on STEP03:** publish the reviewed repair,
   inspect the normal publication actual-MSVC preflight, verify refs and report
   hosted status. Do not dispatch a full deep or sanitizer matrix for this target-only repair.

## Current baseline recovery — Windows fixture paths and Apple ticket transport

### Vision and intended outcomes

Restore a publishable baseline on the existing hotfix/develop branches without
changing product semantics, the approved sanitizer selection or schedule policy.
Windows fixture ownership must accept a build rooted in a valid DOS short path
and reject outputs outside that tree. Miniature diagnostic tests must select
their generator explicitly. Apple installers retain notarization, stapling,
ticket validation and Gatekeeper checks; address the Intel hosted-runner
HTTP/3 transport failure with GitHub's documented TCP fallback, accepted by
Adrian. Preserve private research and Python-removal drafts.

### Acceptance criteria

1. **B21-AC01 — done:** normalize both fixture containment operands consistently;
   forwarding, whole-owner failure and configuration registries pass on Windows
   and in focused ordinary Debug / maintained Apple ASan controls. Retain
   outside-tree rejection and original producer argument boundaries.
2. **B21-AC02 — done:** the late-diagnostic fixture runs with an explicit Ninja
   generator even when the host defaults to a multiconfig generator. Its
   semantic-pass negative control still rejects late sanitizer diagnostics.
3. **B21-AC03 — done:** restrict the Apple transport workaround to disposable
   GitHub-hosted Intel Mac packaging jobs. A controlled shell fixture verifies
   the UDP/443 rule, enablement, platform restrictions and error propagation;
   notarization/stapling gates and bounded retries remain mandatory.
4. **B21-AC04 — done:** publish compatible repairs, inspect actual Windows and
   Intel Mac results and confirm dev-snapshot publication. Reuse unchanged
   sanitizer proof; do not dispatch a new full sanitizer or deep matrix. Adrian's
   subsequent schedule-activation request is owned by SCOPE-AC07 in the sanitizer
   worklist; preserve that explicit workflow-only scope and remove task diagnostics.
   The Windows/Intel Mac jobs and dev-snapshot publication passed in
   [Build CREXX](https://github.com/adesutherland/CREXX/actions/runs/39584411086).

### Implementation steps

1. **B21-STEP01 — done (AC01/02/03):** inspect the failed jobs and retained Windows
   CTest diagnostics; compare fixture paths/generator handling and GitHub's
   confirmed Intel HTTP/3 failure in actions/runner-images#14924.
2. **B21-STEP02 — done (AC01/02):** repair containment normalization and pin the
   miniature generator; run existing policy/ownership and late-failure controls
   in ordinary Debug then maintained Apple ASan, and verify native Windows proof.
3. **B21-STEP03 — done; accepted by Adrian (AC03):** prepare a
   runner-restricted Bash helper and controlled shell test; include the approved
   network change at the Intel core/plugin packaging boundaries.
4. **B21-STEP04 — done (AC04), depends on STEP02 and the STEP03 decision:** push
   the compatible repair set to hotfix/develop, monitor the normal publication
   jobs lightly and reconcile occupied checkouts without publishing private work.

## 18 October continuation — binary-import registration and Windows service oracle

### Vision and intended outcomes

Adrian requested work in the existing hotfix checkout, synchronization with
HEAD, repair of failing overnight QA and publication to develop. Hotfix was
fast-forwarded to develop `ff97dbfbb443a2dd44f9ed08c007186ec326776a`, preserving
unrelated files in both checkouts. Restore the existing import regressions and
the independent Level L CLI/service comparison on native Windows. Preserve
compiler/runtime/language semantics, exact service artifact bytes, and strict
binary-file publication assertions. Publish the qualified repairs together.

### Acceptance criteria

1. **O18-AC01 — verified:** account for every failed job in
   [Deep Build QA 39090761473](https://github.com/adesutherland/CREXX/actions/runs/39090761473)
   and [Sanitizer QA 39095054676](https://github.com/adesutherland/CREXX/actions/runs/39095054676).
   Both qualified develop `db2fabdd6cbd036874a27fcb6d14832a696e647e`, despite
   scheduled-workflow metadata naming master. All five Deep platforms fail
   three misspelled `driverary_*.cmake` paths; Unix platforms also fail the
   standalone bootstrap install-helper call. Windows service cases report
   only `CLI/service parity`. macOS ASan fails the same three paths and
   bootstrap fixture; Linux stops at the first missing path. Inspected build
   and CTest sanitizer artifacts contain no ASan/LSan or UBSan diagnostic.
2. **O18-AC02 — verified:** register the three existing `binary_*.cmake` scripts
   correctly; their original assertions pass in current normal Debug and
   maintained Apple ASan. Preserve the existing serial scheduling/900-second
   backstop for the global-import matrix; no matrix expansion.
3. **O18-AC03 — verified locally:** reproduce Windows-style CRLF CLI output against the
   existing service fixture, then compare the CLI text after CRLF-to-LF
   conversion with the exact service artifact. Preserve every other byte and
   binary-publication assertion. Opt/noopt cases on both VMs pass with native
   and CRLF CLI oracles. Include these small service cases in normal smoke QA
   so Windows publication checks exercise the repaired comparison.
4. **O18-AC04 — verified locally:** current core `stage-product` and focused prerequisites
   build without warnings; affected import correctness and service regressions
   pass. Reuse the unchanged bootstrap/oracle-preparation proof at
   `d166e13c2`/`ff97dbfbb` recorded in `research/level-l/PLAN.md` rather than
   reimplementing or repeating it. Record commands, qualified inputs, results
   and platform limits here before the substantive push. No full manual
   overnight dispatch is needed for these QA-only repairs.
5. **O18-AC05 — publication prepared:** publish separate reviewable causes together to hotfix
   and develop, verify remote refs and synchronize the existing develop
   checkout while preserving its unrelated dirty files. Normal automatic
   Build/CodeQL are expected to pass; report only observed hosted outcomes,
   without status-only commits. Delete task-created temporary diagnostics.

### Implementation steps

1. **O18-STEP01 — done (AC01):** inspect jobs and single temporary copies of
   failed logs/artifacts, synchronize hotfix, inspect the owning plans,
   authoring guide and sanitizer protocol, and identify already integrated
   repairs. Record this continuation before implementation.
2. **O18-STEP02 — done (AC02/04):** correct the three script references,
   regenerate current build declarations, and run their unchanged Debug and
   maintained-ASan tests with refreshed product prerequisites.
3. **O18-STEP03 — done (AC03/04):** reproduce the CRLF oracle discrepancy,
   correct only the test's platform text comparison, retain the independent
   service assertions, label service smoke coverage, and run both oracle
   forms and the relevant ordinary correctness panel. No language or
   architecture decision is introduced.
4. **O18-STEP04 — locally qualified; publication prepared (AC04/05):** summarize final qualification and limits,
   review diffs, commit each cause, check develop for concurrent changes,
   publish and reconcile both checkouts without discarding unrelated work.

### Qualification and publication

Qualified inputs: base `ff97dbfbb443a2dd44f9ed08c007186ec326776a` plus the
three CMake script-name corrections, service fixture/registration changes and
the current documentation diff. Compiler, runtime and generator implementation
inputs are unchanged by this repair.

- Normal Debug `stage-product`, `rxvme` and `compiler_exit_bin` completed;
  `cmake --build cmake-build-debug --target qa-prep-smoke --parallel 8`
  then passed without warnings. The first multi-target Make invocation refreshed
  the old build graph but could not resolve the newly introduced service target
  from its initially loaded Makefile; the fresh preparation invocation resolved
  and built both service targets. This was build-tree refresh, not a product
  failure or a source repair.
- `ctest --test-dir cmake-build-debug --tests-from-file <selection>
  --parallel 30 --output-on-failure` passed **213/213**, 621.12 seconds.
  The disposable selection contained every `essential`/`smoke` test plus the
  seven import cases named in O18-AC02/STEP03: the three binary tests,
  `global_import_types`, both `source_import_private_dependency_*` cases and
  `inline_return_conversions`. This exercises the compiler, assembler, linker
  and both VM dispatches; the original import assertions remain intact.
- Before repair, injecting CRLF into the existing generated CLI oracle at the
  base revision made all four opt/noopt and VM service cases fail only
  `CLI/service parity`, matching the native Windows logs. With the repair,
  all four CRLF cases pass; changing one other ASCII byte makes all four fail
  the same parity assertion. Native-LF cases pass in the 213-test panel.
  Private oracle and binary-output files are automatically removed.
- Maintained Apple ASan prerequisite build passed via `tools/asan-run.sh
  --build-dir cmake-build-debugasan --phase build --build-target stage-product
  --build-target rxvme --build-target compiler_exit_bin --build-target
  levell_services_opt --build-target levell_services_noopt --build-jobs 6
  --build-leaks off --leaks off --no-live-tail`. It emits existing Apple SDK
  `sprintf` deprecation warnings in unchanged C sources; no suppression or
  product change is introduced here. Apple LeakSanitizer is unsupported.
  The focused command below passed **11/11**, 482.54 seconds, without an
  AddressSanitizer diagnostic. The global-import matrix passed in 336.78
  seconds under its unchanged serial scheduling and 900-second limit.
  This is focused local Apple ASan proof, not a full sanitizer, Linux leak,
  native Windows or release qualification.
- The separate latest completed Build failure at
  [39108991776](https://github.com/adesutherland/CREXX/actions/runs/39108991776)
  accepted notarization and recovered stapling on its fourth attempt, then
  exhausted all four validation attempts on CloudKit connection loss
  (`NSURLErrorDomain -1005`, exit 68). The bounded retry helper behaved as
  specified. Keep its strict validation gate; this external service failure
  does not justify changing retry policy or bypassing validation.

Focused sanitizer command (the same seven import cases and four service cases
also passed in the normal Debug selection):

```sh
tools/asan-run.sh --build-dir cmake-build-debugasan --phase ctest \
  --regex '^(binary_(forward_dependencies|global_import_types|storage_selector_dependencies)|global_import_types|source_import_private_dependency_.*|inline_return_conversions|levell_services_.*)$' \
  --test-jobs 4 --build-leaks off --leaks off --no-live-tail
```

Final diff review and generated CTest inspection confirm the three script
paths exist, all four service cases carry smoke coverage, and the existing
global-import scheduling/timeout is unchanged. Both integrated preparation
repairs retain their earlier qualification. All required local publication
gates pass. Prepare the two distinct causes as separate commits and publish
them together to hotfix/develop; normal automatic Build/CodeQL are expected
to pass, with real Apple ticket-service availability remaining external.
Remote-ref and occupied-checkout integrity verification completes O18-AC05
and is reported live, without a status-only repository push. Temporary command
logs, downloaded artifacts, oracle files and test workspaces are deleted after
extracting this summary. The unrelated develop work and hotfix Python cache
are preserved.

## 17 October continuation — validation ticket-service recovery

The authorised CI monitor observed a remaining gap in AC-03 at develop
`e9d614b17092618674de6349c974d966d623292d`. The
[Intel Mac job](https://github.com/adesutherland/CREXX/actions/runs/39065095277/job/117500123658)
passed all 205 tests and extracted-core/SDK packaging; Apple accepted notarization
and stapling succeeded. The separate validation request then lost its CloudKit
connection (`NSURLErrorDomain -1005`, exit 68), outside the helper's retry loop.

**Outcome:** recover temporary ticket-service failures in either stapling or
validation while retaining strict publication gates. Extend AC-03's existing
four-attempt, exit-68-only policy to each action independently; never repeat
successful stapling merely because validation failed. Every other error and
exhausted retry must propagate, and all callers retain their `spctl` assessment.
Work in the existing main develop checkout under the 17 October repair authority;
the historical hotfix instructions below describe the earlier delivery only.

6. **STEP-06 — done (AC-03):** extend the controlled command fixture to cover
   validation recovery, both retry caps, permanent errors after a transient error,
   exact command ordering, diagnostics, delays, usage and paths with spaces;
   then share the bounded retry implementation between the two actions.
7. **STEP-07 — locally qualified, publication prepared (AC-04/05):** run the
   focused fixture and shell syntax checks, reuse unchanged product/build
   qualification, update the signing guide,
   publish only this repair to develop and retarget CI. Delete temporary output;
   local command fixtures do not establish real Apple-service success.

**Qualification:** against the unchanged helper at `e9d614b17092618674de6349c974d966d623292d`,
the new validation-recovery case failed with exit 68 as expected. With the helper
change, `python3 -B scripts/test-macos-stapling.py` passed all 14 policy cases.
`bash -n scripts/staple-macos-installer.sh scripts/repackage-macos-plugin.sh`
also passed. The fixture checks exact command order, per-action attempt limits,
delays, exit status, visible diagnostics and argument handling without live Apple
requests. No workflow, product, compiler, runtime or build input changed. Reuse
the preceding warning-free Debug `stage-product` build and this revision's hosted
core product, functional smoke and package-smoke passes; only the signing helper,
its controlled fixture and documentation change. This is local retry-policy proof,
not real Apple-service, sanitizer, cross-platform or release qualification.
Normal push-triggered Build/CodeQL will verify publication; report their outcome
in conversation without a status-only follow-up commit. Temporary diagnostics
are deleted after extracting this finding.

## Vision and intended outcomes

Restore the overnight correctness checks and development publication after the
14 October Deep Build QA and Sanitizer QA failures. Work in the existing hotfix
checkout, synchronized to develop 50926edb8b6b36e98ba496b568c35bd6b544f5b8;
preserve unrelated work in the occupied develop checkout. Keep the approved
Level L grammar-source selection policy, source-byte assertions, strict macOS
installer validation and normal publication gates. Publish the tested repairs
to hotfix and develop. No language, compiler architecture or release change.

## Acceptance criteria

1. **AC-01 — verified:** Account for every failed overnight job using inspected
   logs and the concise findings below. Five Deep platforms fail the four
   source_data_contract_l modes; MinGW
   also fails cri17_attached_provider_opt because GCC ignores the fixture's
   __declspec(thread), making its current-session pointer shared. Both
   sanitizer jobs fail the same contract (Linux stops at its first failure).
   No ASan/LSan diagnostic occurs in the downloaded sanitizer build/CTest logs.
   Latest Build additionally fails both Mac plugin installers after Accepted
   notarization, with CloudKit network error -1005 / stapler exit 68.
2. **AC-02 — verified:** The source-data fixture respects the approved distinction
   between authored Level L grammars and B/G routine providers. All 16 existing
   B/C/G/L optimized/unoptimized, linked/unlinked contracts pass in normal Debug
   and maintained Apple ASan; all byte, import and rejection assertions remain.
3. **AC-03 — verified locally, real service confirmation pending:** Mac installer
   stapling and validation each retry only temporary service exit 68, stop after four attempts
   per action, and require successful validation before continuation.
   Fixture proof covers recovery, permanent failure, exhausted retries and
   validation failure, including paths containing spaces. All three production
   packaging entry points use the helper, retaining spctl assessment.
4. **AC-04 — verified:** Core stage-product and required QA prerequisites build;
   focused normal and sanitizer checks pass. Record qualified inputs, commands,
   results and limitations in this plan before the substantive first push. Reuse
   the passing unaffected overnight gates rather than repeating full matrices.
5. **AC-05 — publication ready:** Commit separate reviewable fixture and packaging repairs,
   publish them together to hotfix/develop after AC-02–04 pass, verify remote
   refs, and fast-forward the existing develop checkout preserving dirty work.
   Normal automatic Build/CodeQL are expected to pass; report observed results
   separately, with no status-only push. Actual failures require substantive
   diagnosis/repair. No manual full overnight dispatch is a publication gate.
6. **AC-06 — verified locally / native CI expected:** Select CRI-17 fixture TLS by compiler (_MSC_VER versus
   __thread), preserving Windows locks, counters and deliberate worker overlap.
   Pass both opt/noopt tests and both native negative controls in Debug and
   maintained ASan. Label opt/noopt tests smoke so normal publication checks
   verify the native MinGW repair. Inspect artifact dependencies so fresh
   focused/smoke builds stage the provider files they require.
   The failed warning and observed session
   aliasing are the baseline proof; runtime/product logic remains unchanged.

## Implementation steps

1. **STEP-01 — done (AC-01):** Inspect live run/job results, download failed logs
   and sanitizer artifacts, synchronize hotfix, consult the approved Level L
   source-selection plan and owning authoring/import/ASan documentation.
2. **STEP-02 — done (AC-02/04):** Rebuild stale local tools to reproduce the
   current fixture failure, use Level B for the routine provider in the L case,
   and run all unchanged source-byte assertions in Debug and ASan. This is QA
   fixture repair, preserving research/level-l/PLAN.md's accepted grammar policy.
3. **STEP-03 — done (AC-03/04):** Introduce one bounded stapling helper at the
   core, plugin and retained-plugin packaging entry points; test its strict
   failure/retry behavior with a controlled xcrun fixture. No signing secrets or
   upstream engine rebuild is needed for this policy check.
4. **STEP-04 — publication ready (AC-04/05):** Inspect final diffs, summarize qualification,
   commit compatible causes separately, synchronize and push hotfix/develop,
   preserve occupied checkout changes and report publication verification.
5. **STEP-05 — done (AC-01/04/06):** Retain the separate MinGW TLS warning and
   failure, reuse the owning VM's compiler-specific TLS spelling in the provider
   fixture, run the unchanged concurrency/lifecycle controls, and include those
   tests in normal smoke CI. The existing dynamic/static plugin dependencies
   stage this fixture's provider files; it has no separate metadata target.
   An attempted extra dependency was rejected by the focused build and removed,
   restoring the exact CMake input already qualified. Publish this cause as a
   separate compatible commit.

## Failed source evidence

- [Deep Build QA](https://github.com/adesutherland/CREXX/actions/runs/38502097931)
- [Sanitizer QA](https://github.com/adesutherland/CREXX/actions/runs/38508471135)
- [Build CREXX](https://github.com/adesutherland/CREXX/actions/runs/38453819158)

Scheduled workflow metadata names master 77ba820c, but their assurance gate
checks out develop 50926edb8. The actual failures belong to that develop source.
The linked hosted runs own their logs; the findings and local qualification are
summarized here. Sanitizer failures are functional fixture
failures, not SAN findings. Linux's stop-on-failure means its full CTest coverage
is incomplete; no sanitizer-clean or release-ready claim is made.

Normal Debug qualification passed: 16/16 source-data contracts (108.59 s),
4/4 CRI-17 concurrency/lifecycle controls (0.68 s), and stage-product/qa-prep.
Maintained Apple ASan passed all the same cases in two nonoverlapping groups:
12 typed source contracts (121.50 s), then four Classic C contracts and four
CRI-17 controls (65.62 s), following successful prerequisite/fixture builds.
The original six stapling policy cases and shell syntax checks passed; the
17 October continuation above extends that policy's validation coverage.

All required local publication gates are green. The three compatible causes
are committed separately and pushed together to existing hotfix/develop; remote
ref and occupied-checkout integrity verification completes AC-05 and is reported
live in the conversation. The substantive first push includes this qualification
summary and expected successful normal automatic CI/snapshot publication. Native MinGW
and real Apple service confirmation belong to those automatic jobs; no status-
only repository push or full manual overnight rerun is planned.
