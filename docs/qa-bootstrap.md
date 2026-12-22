# Bootstrap selection and generation QA

The [build workflow](../.github/workflows/build.yml) keeps three independent
selections for each Linux x64, Apple Silicon, Intel Mac, Windows MSVC and
MinGW profile. A [candidate](../scripts/qa-seed.cjs) can fail without
changing any existing selection.

| Selection | Qualified contents | Candidate lane |
| --- | --- | --- |
| `bootstrap-tools` | The native `rxc-boot` and `rxas-boot` executors. The production Level L build must converge and the bootstrap regressions must pass. | `qa-bootstrap` |
| `bootstrap-library` | The Stage-0 `stage0/bin/library.rxbin` and unlinked Stage-0 BIF/RXAS bootstrap members (`bootstrap-library.json`), isolating Stage-0 tool compilation from ordinary product `lib/rxfnsb` edits without masking product `bin/library.rxbin` rebuilds. | `qa-bootstrap` |
| `compiler-g0` | The frozen GEN-01 research compiler, assembler, linker, generation driver, providers and native VM inputs. | `qa-generations-fresh` |

Both candidate lanes use a Release build with JIT and parser mode disabled.
A production candidate requires no research tree. CMake checks the original
host ABI, version, RXBIN format, instruction catalogue and executable
hashes. Only the stage-zero producer scope uses the approved pair. Current
product compilers, installed tools and native-owner instrumentation retain
their own build inputs.

## What a generation check proves

The [research workflow](../.github/workflows/qa-generations.yml) runs an
independent library compilation probe against G0. The G1 and G2 manifests
record the actual predecessor identity, current source inputs and requested
optimisation level. Each replay verifies the inventory again before running
the consumer. A consumer failure stops the job.

| Lane | Required evidence |
| --- | --- |
| `qa-generations` | Check the selected seed, build missing successive generations, and run the relevant consumers. |
| `qa-generations-reuse` | Replay every supported package on an independent runner. A missing or stale package fails. |
| `qa-generations-fresh` | Build G0 from source, then G1 and G2 in one driver invocation, compare all generated members byte for byte, and execute the SDK consumer on both VMs. |

MSVC has only `rxbvm`. Its qualification ends after the G1 smoke consumer.
It cannot establish the two-VM fixed point. A successful replay establishes
compatibility only. See the [GEN-01 driver contract](../research/level-l/compilers/tests/levelb/generation.md)
for the individual checks. Pull requests touching the driver or its QA
controls receive a [read-only Linux check](../.github/workflows/qa-generation-inputs.yml)
when the research tree exists.

## Review a selection

Run the dedicated candidate lane on `develop`. Review the complete run,
the profile's consumer evidence and the `seed-candidate-<kind>-<profile>`
artifact. The recorded digest identifies the verified registry object.
Neither CI nor an ordinary push updates the selection.

Inspect the current selection locally. The profile names are
`linux-x86_64`, `macos-arm64`, `macos-x86_64`, `windows-mingw` and
`windows-msvc`.

```sh
node scripts/qa-seed.cjs select --kind bootstrap-tools --profile linux-x86_64
```

Only after explicit approval, use an authenticated GitHub CLI and the
reviewed run and digest. Set `previous` to the existing digest or `none`
for a first selection.

```sh
node scripts/qa-seed.cjs promote --kind bootstrap-tools --profile linux-x86_64 \
  --run "$run" --digest "$digest" --previous "$previous"
```

The command checks the successful workflow, branch, attempt, commit,
profile, digest and current compatibility before atomically writing
`.github/qa/approved-seeds.json`. Review that change through the ordinary
repository process. The command performs no commit or publication.
Use `compiler-g0` for a research selection. Its driver and provider
interface are validated independently of the production pair.

An unselected slot uses the ordinary source-keyed package or builds from
source on a miss. A selected slot must restore the exact approved digest.
Missing, incompatible, unauthenticated or altered inputs fail the job.
Use a dedicated candidate lane to qualify a replacement. Local builds
without a QA import remain independent of the registry.

## Developer builds

For your own standalone program, [install the core](../INSTALL-RUN.md#working-with-prebuilt-tools)
and run `crexx my-program.crexx` in your project. To work inside the cREXX
checkout, you can reuse a set of compilers and VMs built for your machine
(the **host tools**). Fetch them once, then repeat only the command for
the example, library or documentation you change.

### Set up your terminal

Run the commands from the checkout root. Use Git, Node.js (CI uses 24),
CMake 3.24 or later, Ninja and a native C/C++ toolchain. CMake checks the
host ABI even when you reuse a compiler.

| Machine | Terminal and tools | Expected profile |
| --- | --- | --- |
| Mac | Use a native terminal, matching Node architecture and Xcode Command Line Tools. | `macos-arm64` or `macos-x86_64` |
| Linux x64 | Use GCC/G++ and the OpenSSL development package. | `linux-x86_64` |
| Windows x64 with MSVC | Open Visual Studio's x64 Developer PowerShell with the C++ tools available. | `windows-msvc` |
| Windows x64 with MinGW | Use an MSYS2 MinGW shell with GCC, CMake and Ninja from the same toolchain. The helper detects `MSYSTEM`. | `windows-mingw` |

```sh
cmake --list-presets=all
node scripts/crexx-dev.cjs fetch-tools --plan
```

Check the profile before fetching. `MISS` is normal on a new checkout.
A preview shows the local cache state and the proposed source. It does
not contact the registry or check that the proposed input exists.

### Get the tools once

Choose **one** source. Replace the example paths with your own. The local
options work without GitHub credentials. Use trusted inputs because the
helper executes the compiler.

| What you have | Command |
| --- | --- |
| A complete, compatible CMake build with the bootstrap component already built | `node scripts/crexx-dev.cjs fetch-tools --offline --from-build cmake-build-release` |
| An installed bootstrap directory containing `bootstrap.manifest` (`FORMAT=1`) and `bin/` | `node scripts/crexx-dev.cjs fetch-tools --offline --from-bootstrap ../crexx-host` |
| A complete set of unpacked QA package directories for this host | `node scripts/crexx-dev.cjs fetch-tools --offline --from-packages ../qa-packages` |
| Read access to matching published QA packages in GitHub Container Registry | `node scripts/crexx-dev.cjs fetch-tools` |

For the registry option, install the GitHub CLI (`gh`, including
`gh attestation verify`) and ORAS. Sign in
with `gh auth login` and check `gh auth status` with an account that can
read the repository's packages. The helper also accepts `GH_TOKEN` or
`GITHUB_TOKEN`. Availability depends on the profile and source inputs.
Keep the public core and SDK ZIPs for running programs and building
native consumers. `--from-bootstrap` requires a separate bootstrap install.

If you followed the README source build, substitute `--from-build cmake-build-debug`
for `--from-build cmake-build-release`. The helper runs the CMake bootstrap
install into a private directory. Build any missing prerequisites in the
original tree first.

The helper checks the host, version, ABI, RXBIN format, RXAS catalogue,
file inventory and hashes, then tries `rxc -h`. Look for `"ok": true`.
It records the source in `cmake-build-host-cache/provenance.json`.
Before going offline, check both cached tool sets and preview your task.

```sh
node scripts/crexx-dev.cjs fetch-tools --offline
node scripts/crexx-dev.cjs app-fast --run-tests --offline --plan
```

Look for `VERIFIED_HIT`, the intended directory, targets and tests. A
preview can exit successfully with `MISSING_CACHE` or `INVALID_CACHE`.
The real command stops in either case. For application and library
builds, check that `stage0Commands` and `compilerProducerCommands` are
both zero in the helper's `commandClosure` report. Native providers
required by your target can still compile.

### Edit and check one task

| Task | Command | Result |
| --- | --- | --- |
| Check the book examples | `node scripts/crexx-dev.cjs docs --offline` | Runs the snippets on the available host VMs and checks the Unicode and Level B contracts in `cmake-build-docs`. |
| Edit an example in the [application group](../examples/CMakeLists.txt) | `node scripts/crexx-dev.cjs app-fast --run-tests --offline` | Builds `crexx-examples` in `cmake-build-app` and runs the `qa-applications` tests. |
| Edit the Level B standard library in `lib/rxfnsb/` | `node scripts/crexx-dev.cjs lib-dev --target library --offline` | Builds `cmake-build-lib/bin/library.rxbin`. |
| Edit the Level G library in `lib/rxfnsg/` | `node scripts/crexx-dev.cjs lib-dev --target rxfnsg --offline` | Builds `cmake-build-lib/bin/rxfnsg.rxbin` and its prerequisites. |
| Change the compiler tools themselves | `node scripts/crexx-dev.cjs compiler-debug --target rxc rxas rxlink` | Builds the selected tools from source in `cmake-build-compiler`. No host cache is needed. |

`docs` and `app-fast` use the full host in `current`. Test a library edit
in `lib-dev`, which uses `current-stage1` (`FORMAT=4`) without the cached
product library and compiler exits. Omit `--target` there to build
`library`, `classlib`, `rxfnsg` and `rxfnsc`. A library build alone runs
no tests.

For a focused check, pair the target that prepares the inputs with a
CTest name expression. The first command checks array formatting. The
second checks the shared Level B case-folding code and Level G Unicode
API contract.

```sh
node scripts/crexx-dev.cjs app-fast --offline --target example_array_formatting_artifacts --test '^example_array_formatting$'
node scripts/crexx-dev.cjs lib-dev --offline --target rxfnsg --test '^rxunicode_(casefold_rxas_shape|contract_surface)$'
```

To check the rebuilt image with the verified host disassembler, use
`node scripts/crexx-dev.cjs lib-dev --offline --target rxfnsg --test '^rxfnsg_rxdas_inline_preserve_smoke$'`.
If you configured this tree before host disassembly was available, run
`cmake --preset lib-dev` once to update it. Product QA uses its own disassembler.

`--test` replaces the default test selection and fails on an empty match.
List available tests after configuration with `ctest --test-dir cmake-build-lib -N`.
For `lib-dev` and `compiler-debug`, `--run-tests` selects the broader
`essential` label. Prepare the required targets first. See [QA](QA.md)
for the full checks.

### Use CMake or an IDE

After fetching, choose the matching configure preset, then its build or
test preset. The helper and [presets](../CMakePresets.json) share build
directories. Run one build or test at a time in a given tree.

```sh
cmake --preset app-fast
cmake --build --preset app-fast
ctest --preset app-fast
```

For the two documentation contracts run `cmake --preset docs` and
`ctest --preset docs`. Use the helper for the additional book programs
and compiler build checks. The `lib-dev` and `compiler-debug` presets
provide configure and build steps. Select a target in the IDE or use
`cmake --build --preset lib-dev --target library` after configuring.

### Recover or start fresh

- If authentication fails or no matching packages are available, choose
  a local source above or use the [ordinary source build](../README.md#build).
  `--offline` requires local tools and dependencies.
- If a hash, ABI or catalogue check fails, confirm the terminal and profile.
  Run `node scripts/crexx-dev.cjs refresh --tools` for a new registry
  lookup or repeat your local fetch command with a compatible input.
- To compare with a source build, preview
  `node scripts/crexx-dev.cjs refresh --from-source lib-dev --plan`.
  Without `--plan` this reconfigures the selected tree without imported
  tools. Follow it with `cmake --build cmake-build-lib --target library`.
  For `app-fast`, use `cmake --build cmake-build-app --target crexx-examples`.
  To switch back to the cached tools in the standard directories, run
  `cmake --preset lib-dev` or `cmake --preset app-fast` before using the
  helper again.
- To reset one build after a toolchain change, stop processes using it and
  run `node scripts/crexx-dev.cjs clean app-fast --plan`. Review
  `wouldRemove`, save any work inside that directory and omit `--plan`
  only when ready to remove the entire directory. Substitute `docs`,
  `lib-dev` or `compiler-debug` as needed. These selections preserve the
  host cache and ordinary Debug and Release builds. Cleaning `cache`
  separately removes both host sets and requires another fetch.
