# Bootstrap and generation QA

An ordinary CMake build starts from source and needs no hosted artifact.
Keep `CREXX_PORTABLE_BUNDLE` unset for that check. The
[hosted pipeline](QA.md#reusing-build-inputs) produces one set of
portable images and builds the native launchers on each receiving host.
The local presets below accept a matching local build or installed
bootstrap prefix.

## What a generation check proves

The [research workflow](../.github/workflows/qa-generations.yml) runs an
independent library compilation probe against G0. The G1 and G2 manifests
record the actual predecessor identity, current source inputs and requested
optimisation level. Each replay verifies the inventory again before running
the consumer. A consumer failure stops the job.

Build G0 from source, then G1 and G2, compare bytecode and run the SDK
consumer on both concrete VMs.


MSVC has only `rxbvm`. Its qualification ends after the G1 smoke consumer.
It cannot establish the two-VM fixed point. A successful replay establishes
compatibility only. See the [GEN-01 driver contract](../research/level-l/compilers/tests/levelb/generation.md)
for the individual checks. Pull requests touching the driver or its QA
controls receive a [read-only Linux check](../.github/workflows/qa-generation-inputs.yml)
when the research tree exists.

## Developer builds

If you are writing your own standalone Rexx program, [install the prebuilt core](../INSTALL-RUN.md#working-with-prebuilt-tools) and run `crexx my-program.crexx` — you do not need a cREXX checkout.

When you are contributing inside a `develop` checkout and only changing book examples, repository examples, or standard libraries, you do not need to compile the C/C++ virtual machine and bootstrap compilers from scratch either. Instead, import a verified set of compilers and VMs built for your machine (**host tools**) once into `cmake-build-host-cache/`, then rebuild only the target you touched offline.

The developer preset helper ([`scripts/crexx_dev.crexx`](../scripts/crexx_dev.crexx), launched via `bash scripts/crexx-qa.sh scripts/crexx_dev.crexx ...` or `scripts\crexx-qa.cmd scripts/crexx_dev.crexx ...` on Windows), the shared CTest fixture and repository hygiene checks (`sanitizer_fixture_integrity`, `qa_fixtures_rexx`, `repository_source_hygiene`, `repository_cleanup_contracts`), and hosted GitHub Actions workflows run in pure Rexx without Node.js or Python. On a fresh machine with no pre-existing cREXX installation, `scripts/crexx-qa.sh` automatically compiles the ISO C99 Stage-0 bootstrap launcher ([`tools/bootstrap/crexx_dev_boot.c`](../tools/bootstrap/crexx_dev_boot.c)), builds `rxbvm`, `rxc-boot`, `rxas-boot`, `library.rxbin`, `rxfs`, and `rx_hash`, and hands control to Rexx.

During the remaining [Rexx migration](../AGENTS.md#scripting-language) of component test harnesses, keep Node.js available when running component CTest suites that still invoke `.cjs` checks (`CREXX_NODE`); if one of those component tests reports `CREXX_NODE-NOTFOUND`, install Node.js and reconfigure that build directory. The shared `sanitizer_fixture_integrity` check runs in Rexx before ordinary tests, including documentation checks; keep that check enabled. A successful configure or a list of test names does not establish that the tests ran.

### Set up your terminal

Run all commands from the repository root with Git, CMake 3.24 or newer, Ninja, and a native C/C++ compiler available (add Node.js only when running component CTest suites that still invoke `.cjs` harnesses). Even when reusing prebuilt Rexx compilers, CMake probes your active C toolchain to confirm host ABI compatibility and compile any native RXPA providers your target uses.

| Host machine | Terminal and toolchain | Detected profile |
| --- | --- | --- |
| **Apple Silicon Mac** | Native `arm64` terminal and Xcode Command Line Tools | `macos-arm64` |
| **Intel Mac** | Native `x86_64` terminal and Xcode Command Line Tools | `macos-x86_64` |
| **Linux x64** | GCC/G++ (or Clang), `pkg-config`, and OpenSSL development headers (`libssl-dev` on Debian/Ubuntu) | `linux-x86_64` |
| **Windows x64 (MSVC)** | Visual Studio x64 Developer PowerShell or Command Prompt (`cl.exe` and Windows SDK on `PATH`) | `windows-msvc` |
| **Windows x64 (MinGW)** | MSYS2 MinGW x64 shell with matching MinGW GCC, CMake, and Ninja (`crexx_dev.crexx` detects `MSYSTEM`) | `windows-mingw` |

For MSVC, compile the launcher in a Visual Studio developer command prompt.
The hosted laptop check then runs the presets in Git Bash with `MSYSTEM`
unset so the host inventory expects the MSVC switch VM. A portable launcher
needs only the native VM and its filesystem and hash providers on the DLL
search path.

Preview the available CMake presets and your detected host profile before importing tools:

```sh
cmake --list-presets=all
bash scripts/crexx-qa.sh scripts/crexx_dev.crexx fetch-tools --plan
```

On a fresh checkout `MISS` is expected: `--plan` inspects your local cache and reports which source would be used without contacting GitHub or modifying disk.

### Import verified host tools once

Choose one of these local sources. Both work offline.

| Source you have available | Command |
| --- | --- |
| An existing local CMake build tree (`Release` or `Debug`) with product/bootstrap targets built | `bash scripts/crexx-qa.sh scripts/crexx_dev.crexx fetch-tools --offline --from-build cmake-build-release` (or `--from-build cmake-build-debug`) |
| A previously installed bootstrap prefix containing `bootstrap.manifest` (`FORMAT=1`) and `bin/` | `bash scripts/crexx-qa.sh scripts/crexx_dev.crexx fetch-tools --offline --from-bootstrap ../crexx-host` |

#### How verification and staging work

During `fetch-tools`, the helper runs a CMake host probe against your active compiler and verifies:

- host operating system, CPU architecture, compiler family, and ABI;
- cREXX core version (`VERSION`), `RXBIN` format, and `RXAS` instruction catalogue fingerprint;
- every expected file and SHA-256 digest in `bootstrap.manifest`; and
- a live `rxc -h` execution check.

When verification succeeds (`"ok": true`), `crexx_dev.crexx` records the source in `cmake-build-host-cache/provenance.json` and stages two isolated roots:

- `cmake-build-host-cache/current` — complete host compilers, VMs, and standard libraries for documentation and application edits (`docs` and `app-fast`); and
- `cmake-build-host-cache/current-stage1` — Stage-1 compilers (`FORMAT=4`) omitting `bin/library.rxbin`, `bin/rxcexits.rxbin`, and macro `.rexx` files so `lib-dev` compiles against your edited standard-library sources rather than a cached runtime image.

Confirm that both cached sets are ready for offline work and preview an application run:

```sh
bash scripts/crexx-qa.sh scripts/crexx_dev.crexx fetch-tools --offline
bash scripts/crexx-qa.sh scripts/crexx_dev.crexx app-fast --run-tests --offline --plan
```

Check that `--plan` reports `VERIFIED_HIT` along with the expected build directory, targets, and tests, and that `stage0Commands` and `compilerProducerCommands` are both `0` in `commandClosure` (confirming no Stage-0 bootstrap or compiler rebuild will run). A `--plan` preview exits `0` even when reporting `MISSING_CACHE` or `INVALID_CACHE`; an actual build command halts immediately if the cache is missing or stale.

### Edit and check one task

Once `fetch-tools` succeeds, run only the workflow matching what you edited. Each workflow owns its own Ninja build directory (`cmake-build-docs`, `cmake-build-app`, `cmake-build-lib`, or `cmake-build-compiler`) so keep those directories between edits:

| What you changed | Command | What it builds and checks |
| --- | --- | --- |
| Book snippets and contracts | `bash scripts/crexx-qa.sh scripts/crexx_dev.crexx docs --offline` | Executes book programs on the host VMs and runs the Unicode and Level B bridge contract checks in `cmake-build-docs`. |
| An application example in [`examples/CMakeLists.txt`](../examples/CMakeLists.txt) | `bash scripts/crexx-qa.sh scripts/crexx_dev.crexx app-fast --run-tests --offline` | Rebuilds `crexx-examples` in `cmake-build-app` and runs the `qa-applications` CTest suite. |
| Level B standard library (`lib/rxfnsb/`) | `bash scripts/crexx-qa.sh scripts/crexx_dev.crexx lib-dev --target library --offline` | Rebuilds `cmake-build-lib/bin/library.rxbin` using Stage-1 host compilers. |
| Level G standard library (`lib/rxfnsg/`) | `bash scripts/crexx-qa.sh scripts/crexx_dev.crexx lib-dev --target rxfnsg --offline` | Rebuilds `cmake-build-lib/bin/rxfnsg.rxbin` and its library prerequisites. |
| Compiler, assembler, linker, or Level L tools | `bash scripts/crexx-qa.sh scripts/crexx_dev.crexx compiler-debug --target rxc rxas rxlink` | Compiles the selected tools from source in `cmake-build-compiler` (needs no host cache). |

Notes on selecting targets and tests:

- **Default `rxc` compiler:** C `rxc` remains the default compiler for ordinary builds until the pure-Rexx Level G compiler enters default production; self-hosted `rxc-b` and `rxc-c` (and bootstrap `rxc-boot`) can be built and tested explicitly in `compiler-debug` or a full source build.
- **Library edits and consumer checks:** omitting `--target` on `lib-dev` builds `library`, `classlib`, `rxfnsg`, and `rxfnsc`. Because building a `.rxbin` image runs no tests on its own, pair your library edit with a focused `--test` regex (which replaces the default test filter and fails if no test name matches). List configured test names at any time with `ctest --test-dir cmake-build-lib -N`:

```sh
# Focused application example check:
bash scripts/crexx-qa.sh scripts/crexx_dev.crexx app-fast --offline --target example_array_formatting_artifacts --test '^example_array_formatting$'

# Focused Level B / Level G Unicode and inline-preservation checks:
bash scripts/crexx-qa.sh scripts/crexx_dev.crexx lib-dev --offline --target rxfnsg --test '^rxunicode_(casefold_rxas_shape|contract_surface)$'
bash scripts/crexx-qa.sh scripts/crexx_dev.crexx lib-dev --offline --target rxfnsg --test '^rxfnsg_rxdas_inline_preserve_smoke$'
```

*(If `cmake-build-lib` was configured before host disassembly was added, run `cmake --preset lib-dev` once to refresh the cache. Passing `--run-tests` without `--test` on `lib-dev` or `compiler-debug` runs the `essential` label — build the targets those tests require first, or see [QA.md](QA.md) for full tiers.)*

- **Rexx build plans (`.graph.build` and `.build`):** when working on declarative Rexx build plans or `rxbuild` targets, follow [tools/rxbuild/README.md](../tools/rxbuild/README.md).

### Use CMake presets or an IDE

`crexx_dev.crexx` and [`CMakePresets.json`](../CMakePresets.json) share the exact same build directories. After importing host tools once, you can drive the presets directly from CMake, CLion, or VS Code — running one build or test process at a time per directory:

```sh
cmake --preset app-fast
cmake --build --preset app-fast
ctest --preset app-fast
```

`ctest --preset docs` runs the two fast documentation contract tests (use `bash scripts/crexx-qa.sh scripts/crexx_dev.crexx docs --offline` when you also want every extracted book snippet compiled and run). `lib-dev` and `compiler-debug` define configure and build presets (`cmake --preset lib-dev` followed by `cmake --build --preset lib-dev --target library`).

### Check success, clean or recover

- **Confirming success:** a completed `crexx_dev.crexx` run prints `"ok": true` (or exit status `0` with all selected CTest cases passing). If `--offline` fails because tools or local dependencies are missing, import from a local build or use the [full offline source build](../README.md#build).
- **ABI, digest, or instruction-catalogue mismatch:** occurs when your terminal architecture changed (for instance Rosetta `x86_64` vs native `arm64`) or `develop` updated the `RXAS` instruction catalogue or `RXBIN` format. Confirm your shell profile, then run `bash scripts/crexx-qa.sh scripts/crexx_dev.crexx refresh --tools` to pull a matching registry set, or rerun `fetch-tools --offline --from-build <dir>` after updating your local reference build.
- **Comparing against a pure source build:** preview `bash scripts/crexx-qa.sh scripts/crexx_dev.crexx refresh --from-source lib-dev --plan`. Running it without `--plan` reconfigures `cmake-build-lib` (or `app-fast`) to compile its own producers from source (`cmake --build cmake-build-lib --target library`, or `--target crexx-examples` in `cmake-build-app`). Run `cmake --preset lib-dev` or `cmake --preset app-fast` to switch back to the cached host tools.
- **Scoped cleanup:** stop any active build or test in that tree, then preview what will be deleted with `--plan`:

```sh
bash scripts/crexx-qa.sh scripts/crexx_dev.crexx clean app-fast --plan
bash scripts/crexx-qa.sh scripts/crexx_dev.crexx clean app-fast
```

Substitute `docs`, `lib-dev`, or `compiler-debug` to reset a single workflow directory while keeping `cmake-build-host-cache/` and any `cmake-build-debug` or `cmake-build-release` trees untouched. `clean cache` removes only `cmake-build-host-cache/` (requiring a fresh `fetch-tools`), and `clean all` removes all five `crexx-dev` directories while still preserving manual `cmake-build-debug` and `cmake-build-release` builds.
