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

1. On develop and pull requests [the selector](../scripts/ci_matrix.crexx)
   keeps Linux x64, Apple ARM64 and Windows MSVC. It adds Intel Mac,
   MinGW, llama, documents and optimizer parity for affected paths.
   Changes to `lib/plugins/CMakeLists.txt` or the Darwin-only Apple Events
   provider refresh both Mac builds and keep the native plugin checks.
   Documentation alone follows the book selection rule. When registering
   another Darwin-only provider, add its directory to the selector and
   exercise it in `qa_wave2a_rexx`.
   VERSION, catalogue and ABI changes require the full selection, as do
   master, version tags, `all`, `cuda` and the legacy full override.
2. The macos-15 job [builds one portable bundle](#reusing-build-inputs).
   On a hit it verifies the manifest before exporting the same artifact.
3. Each selected host compiles native tools, providers and launchers
   directly, runs smoke tests and checks the extracted Core, SDK and
   platform installers. Linux also checks 32-bit RXBIN interchange.
4. A develop push replaces the rebuilt assets on `dev-snapshot`. Verify
   CodeQL, the commit and the SHA-256 records for replacements and retained
   assets. Retained checksums cover completed uploads under their final
   names. Leave pending and temporary signing uploads with the signer.
   Version tags require the complete release inventory. VM-only
   sanitizer jobs use the sealed images from the same push.

## What runs and when

| Gate | Evidence |
| --- | --- |
| Pull request or develop | Release builds, smoke, CodeQL and the additional hosts and tiers selected above. |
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
The compiler optimization switch and assembler levels are separate controls.
Check source-level folds and typed operations in the emitted RXAS. Check
assembler folds in the disassembly and cross-module inlining in the linked
procedure. Compare values and failures with independent expectations on the
VM. The [instruction witnesses](../compiler/tests/golden/witness/compiler_rxas_checks.rxas)
show which operations must survive each stage.

The production smoke cases run through the Rexx compilers. Level G owns
the stem TRACE output check. Compare the traced procedure with its
untraced control in each mode, including the frame size. Level B must
reject that instruction. The [smoke witnesses](../compiler/tests/golden/witness/compiler_smoke.rxas)
distinguish a local procedure inlined by the compiler from an imported
call inlined by the linker. Check both linked images without autoloading.
The CLI checks cover standard error, exit status, snapshot misses and
the distinction between a missing, unused and used source import. The
optional `rxc-legacy` tests retain C compiler listing and diagnostic
comparisons. The bootstrap uses `rxc-boot` and `rxas-boot`. Retain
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
Inspect declarations, generated commands, CTest properties and supervisors.
For each new worker, trace the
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

Use `scripts/ci_matrix.crexx` for selection. The [workflow](../.github/workflows/build.yml)
owns runner setup and dependencies. Keep the source build available for
offline work and use an empty directory to establish cold bootstrap behaviour.
The [bootstrap guide](qa-bootstrap.md) covers local presets.

### Portable producer and consumers

The macOS ARM64 producer uses Release with JIT disabled. Its CMake output
declarations and public library directory supply the linked images, standard
libraries, SDK, support files and smoke fixtures. [The exporter](../scripts/portable_bundle.crexx)
also runs the VM suite against its handwritten oracle. Use fresh directories
for the following commands on the producing Mac.

```sh
cmake -S . -G Ninja -B "$producer" -DCMAKE_BUILD_TYPE=Release -DCREXX_ENABLE_JIT=OFF
cmake --build "$producer" --target stage-product stage-optional qa-prep-smoke \
  qa-rxvm-inputs llperf llbcompiler rxbuild rxbuild_legacy keyaccess_test keyaccess_compact_failure_test --parallel 10
CREXX_QA_PROFILE=macos-arm64 CREXX_STAGE0_BUILD_DIR="$producer" \
  bash scripts/crexx-qa.sh scripts/portable_bundle.crexx "$producer" "$bundle"
```

The Ubuntu version job caches its minimal script runtime. On a miss
`CREXX_SELECTOR_BOOTSTRAP=1` skips native optimization of this short-lived
interpreter. Product and developer builds keep their own compiler flags.
Stage 0 hashes the staged Git paths, modes and blob identities for the
production inputs. Documentation, workflow definitions, agent notes and
research are outside that selection. Use a synchronized index and checkout.
A same-run consumer receives both the source key and the expected manifest
digest. The [CMake admission check](../cmake/CrexxQaPortable.cmake) compares
RXBIN version, instruction catalogue, provider ABI, exact inventory and every
file digest. Stop on any mismatch. Rebuild the producer from the correct
inputs before retrying.

```sh
cmake -S . -G Ninja -B "$host" -DCMAKE_BUILD_TYPE=Release -DCREXX_PORTABLE_BUNDLE="$bundle"
cmake --build "$host" --parallel 30 --target stage-product stage-optional qa-smoke --verbose
```

### Consumers and proof

Reuse the verified portable bundle across hosts. Build native components
in a fresh directory outside the checkout. The sanitizer preparation check
includes untracked sources and the laptop checks require a clean checkout.

Use a separate fresh directory to build only `rxc-b rxlink crexx` at the
same parallelism. Inspect executed commands for unexpected compiler,
generator or library builds. A copied output retains its original CMake
dependencies. Native tools and plugins still come from the receiving host.
Check extracted packages before release. For a warm check run `qa-laptop`
on the same SHA, inspect the Stage 1 cache and measure verification and
transfer. Dispatch `Sanitizer QA` with `qualification=vm-only` and the push
run ID. Verify the [instrumented runtime panels](ai-context/CREXX_ASAN_TESTING.md)
on both platforms.

### Interim compiler compatibility

The public `rxc` stays with the C implementation through Level G readiness.
Exercise direct compiler output, the `crexx` driver, project dependencies and
compiler exits with the installed command. Check the promoted B and Classic
compilers by name so a working C compiler cannot hide failures there.
Stage 0 uses `rxc-boot`. Stage 1 supplies `rxc-b` for the B/L libraries and
compiler sources. A restored compiler seed must carry the same
`langtools/stage1-levelb/rxc-b-linked.rxbin` that the generation driver uses.

### Opt-in research compiler generations

The [generation workflow](../.github/workflows/qa-generations.yml) builds
G0 from source in Release mode with JIT, parser mode and llama
explicitly disabled. The cache must record JIT as `OFF`
in the current string option or the older Boolean option. MSVC supports
G1. The [full GEN-01 comparison](../research/level-l/compilers/tests/levelb/generation.md)
needs G2 and both engines. Production builds have no research prerequisite.

## Deployment

Verify the develop commit, normal CI, archive smoke, snapshot assets and
explicit Deep and daily memory runs before updating the two scheduled workflow
definitions on master. Scheduled jobs resolve develop once and use its exact
source. Master remains the release branch. Deploying a scheduler does not
promote the product or change any release tag.
