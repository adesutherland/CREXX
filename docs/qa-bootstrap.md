# Bootstrap and generation QA

## Native, bootstrap and portable Rexx packages

The Mac ARM builds run independently of the other platforms. Each package
has a manual version in the form `0.YY.MM.DD.counter`. Start at 1 for the
day and increment the counter for another build that day. Keep the version
unchanged to reuse the published package. Source edits alone never select
a new package.

The first RXBIN 009 packages use `0.27.01.01.2`. This changes both the
bytecode format and the native value layout. Rebuild all mainline packages
together for this transition, including the bootstrap library, native
providers, examples and downloads. Start with empty build directories and
the matching VM and core native packages. The bootstrap produces
`library-boot.rxbin` before the B/L job builds the final libraries. No
installed SDK or RXBIN 008 image is a valid seed.

For subsequent changes, advance the versions of the changed producers
and the packages that embed their outputs. Keep the versions of unaffected
inputs. On a repeat run the package jobs should retrieve the same versions
and still run their consumer checks. The optional legacy compiler stays
outside this dependency chain.

The core native package supplies `llrxascataloggen`. Its compiled-in VM
declarations become part of the B/L compilers and assembler. When a core
binding changes, advance the VM, core native and B/L versions together.
The B/L workflow checks the generator for `rxinvoke.member_catalogue` before
building or loading B/L.

| Version | Mac ARM | Linux x64, Intel Mac, Windows MinGW and MSVC |
| --- | --- | --- |
| [CORE_VM_VERSION](../.github/versions/core-vm.env) | [Build or load native VMs](../.github/workflows/core-vm.yml) | [Build or load a package per platform](../.github/workflows/core-vm-platforms.yml) |
| [CORE_NATIVE_VERSION](../.github/versions/core-native.env) | [Build or load core native tools](../.github/workflows/core-vm.yml) | [Build or load a separate package per platform](../.github/workflows/core-vm-platforms.yml) |
| [BOOTSTRAP_VERSION](../.github/versions/bootstrap.env) | [Build or load the bootstrap](../.github/workflows/bootstrap.yml) | [Test local bootstraps without publishing](../.github/workflows/bootstrap-platforms.yml) |
| [LEGACY_RXC_VERSION](../.github/versions/legacy-rxc.env) | [Manual C compiler build only](../.github/workflows/legacy-rxc.yml) | Same matrix, one native package per platform |
| [RXBIN_VERSION](../.github/versions/rxbin.env) | [Build or load Level B/L programs and libraries](../.github/workflows/rxbin.yml) | [Test local builds on manual dispatch only](../.github/workflows/rxbin-platforms.yml) |
| [LEVEL_C_VERSION](../.github/versions/level-c.env) | [Build or load Classic Rexx](../.github/workflows/level-c.yml) | [Test local C builds on manual dispatch only](../.github/workflows/level-c-platforms.yml) |
| [LEVEL_G_VERSION](../.github/versions/level-g.env) | [Build or load the G compiler and G library](../.github/workflows/level-g.yml) | [Test local G builds on manual dispatch only](../.github/workflows/level-g-platforms.yml) |
| [NATIVE_COMPONENTS_VERSION](../.github/versions/native-components.env) | [Build or load native runtime libraries, tools and plugins](../.github/workflows/native-components.yml) | Same matrix, one native package per platform |
| [PORTABLE_TOOLS_VERSION](../.github/versions/portable-tools.env) | [Build or load the remaining portable libraries and tools](../.github/workflows/portable-tools.yml) | Use the Mac ARM images |
| [PLATFORM_TOOLS_VERSION](../.github/versions/platform-tools.env) | [Install the launchers and SDK](../.github/workflows/platform-tools.yml) | Same matrix, one SDK per platform |
| [EXAMPLES_VERSION](../.github/versions/examples.env) | [Build the examples and demos](../.github/workflows/examples.yml) | Use the Mac ARM examples |

The coordinator builds or reuses the Mac ARM VM and core native tools,
then bootstrap, then the B/L package. Level G compiles its own library
worker and publishes the shared Unicode runtime. Classic takes that runtime
from the Level G package. The optional C compiler has no mainline consumers.
The other-platform bootstrap tests run on request or when their workflow
changes. The B/L troubleshooting matrix builds a local bootstrap on each
platform. The C and G troubleshooting matrices use the shared B/L package
and the platform's native inputs. C also needs the shared G package. All three matrices have read-only package
access.

The portable tools job needs the Mac ARM VM, native tools, native components
and the three shared B/L, C and G packages. Extract them in
one directory and pass its absolute path as `CREXX_DISTRIBUTION_ROOT` to a
fresh Release configuration with testing, JIT and parser mode off.
Build the `portable-tools` target and install the component of the same name
under `portable/`. It contains the UI modules, vector and native class
libraries, RexxScript, driver, build readers, debugger, preprocessor,
disassembler, contract and profiling images. The public `rxc` selects a sibling
Rexx compiler from `--level`, the source options or the file extension.

With `CREXX_USE_PORTABLE_TOOLS=ON`, the platform build requires all the
images listed in [the CMake inventory](../cmake/CrexxDistributionImages.cmake).
It builds native launchers, runtime libraries and platform-specific plugin
adapters. A missing image fails configuration. Examples have a separate
selection, `CREXX_BUILD_EXAMPLES=ON`. Change the downstream manual versions
as well when new inputs should replace an existing package.

After the portable images are available the two downstream jobs can run
in parallel. The platform matrix builds the `platform-tools` target.
The normal install graph still builds native dependencies for linking.
The workflow copies the selected native components, VM and core tools into the final `sdk/bin` before checking the installation.
The checks load each expected plugin, compare the exported declarations,
inspect SDK files and use the installed compilers, assembler, linker and VMs.

The Mac examples job builds `stage-optional` and installs only the
`examples` component into `samples/`. The custom `pprint` consumer uses
Level G for `RXCP_EXIT_MODULE`. The exit implementation and the
array formatting example use `rxc-b`. Both example programs run on the
packaged VM. The LLM demos compile without calling external providers.

## Running the package pipeline

[cREXX build](../.github/workflows/build.yml) orders the package jobs.
The ARM bootstrap and B/L build depend only on the ARM VM and core native
tools. The native matrix runs alongside the compiler work.
The other-platform bootstrap and B/L, C and G troubleshooting builds stay
outside the chain. No timer or ordinary source push starts it.

Use the workflow picker once the workflow exists on the default branch.
On `develop`, change the coordinator or the relevant mainline package
versions together to start a single ordered run. Increment the downstream
versions, including [distribution](../.github/versions/distribution.env),
when their inputs change. The optional legacy version has no push trigger.
Individual package builders remain callable for manual troubleshooting.
The checked-out source revision alone cannot establish that all packages
were freshly built.

* [Functional QA](../.github/workflows/functional-qa.yml) defaults to
  `packages`. It tests the installed commands, the platform providers and
  the same precompiled examples on each available VM. Use this selection
  for routine builds. The other choices currently prepare a fresh Debug
  source tree on all five platforms. Reserve source builds for troubleshooting.

  The `nightly` input runs **Standard functional tests**. The
  `comprehensive` input runs **All functional tests**, including
  **Additional compiler and runtime modes**. Neither input sets a schedule.
  For the full selection, the [platform workflow](../.github/workflows/functional-qa-platform.yml)
  builds `qa-prep-comprehensive` once with native C/C++ optimisation,
  symbols and assertions. On MSVC this replaces the default Debug
  runtime checks (`/RTC1`) with `/O2`. Other tiers use the ordinary
  `qa-<tier>` target and flags.

  Each test job restores the same prepared tree on its platform at the
  original workspace path. Standard tests cover essential, smoke and
  comprehensive cases excluding `extended-qa`. On Intel Mac, the six-hour
  job limit requires two standard jobs. One runs cases labelled `compiler`
  and the other runs the remaining cases. Every platform runs `extended-qa`
  separately. Together these jobs cover `qa-comprehensive`. CTest adds
  required fixtures to each selection.
  The temporary artifact expires after one day. Stress, measurement,
  qualification and the separate optimizer parity sweep are independent.
* [CodeQL](../.github/workflows/codeql.yml) runs on the native targets.
  [Memory checks](../.github/workflows/sanitizers.yml) have their own
  explicit dispatch for Linux x64 and Mac ARM.
* [Packaging](../.github/workflows/packaging.yml) runs after package QA and
  CodeQL in the coordinator. It stages Core ZIPs for both Macs, Linux x64
  and MSVC Windows x64, SDK ZIPs for both Macs and Windows, and PKG, DEB
  and unsigned NSIS installers. MinGW is a test platform. Each job checks
  the extracted files and runs the installed tools before storing the
  downloads as a versioned package and a run artifact.

Extracting an installer verifies its payload only. System installation,
optional llama.rexx packages, book PDFs and branch promotion remain separate.

### Manual signing and delivery

The [build](../.github/workflows/build.yml) defaults to unsigned downloads.
Only a manual dispatch can request [delivery](../.github/workflows/delivery.yml).
Selecting delivery includes downloads even if the downloads box is clear.
It uses the four artifacts from this run after installed QA and CodeQL.
The normal version rules still apply. Advance affected package versions
before qualifying changed inputs.

| Delivery | Effect |
| --- | --- |
| `unsigned` | Ordinary build. No signing or release work. |
| `rehearse` | Inspect both Mac architectures and check the eleven files without signing or publishing. |
| `sign` | On develop or master, sign and notarize both [Mac](packaging/macos-signing-notarization.md) Core and SDK ZIPs and the rebuilt installers. Retain them as run artifacts. |
| `dev-snapshot` | On develop, sign and replace the moving GitHub pre-release with the journaled snapshot publisher. SDK names contain the commit ID. |
| `release` | Run against a separately approved, existing version tag at the master tip. Use its matching `docs/releases/<tag>.md`. Create a new GitHub Release. Tags containing a hyphen publish as prereleases. |

For either publication, qualify the same revision first with successful
`smoke` and `optimizer-parity` builds on all five platforms. The preflight
checks prior run results and the publication job repeats the checks before
writing. A stale branch, missing tag or missing qualification stops delivery.
The workflow never promotes a branch or creates a numbered tag.

For a read-only rehearsal, run `gh workflow run build.yml --ref develop -f delivery=rehearse`.
The two Mac jobs use the packaged ARM bootstrap to process each archive.
The [Windows](packaging/windows-nsis.md) ZIP, SDK and unsigned NSIS installer
and the Linux ZIP and DEB retain their checked bytes. Certum signing stays
with the maintainer. This delivery does not run an external deployment service.

For a local build from source, use a fresh directory with no installed
cREXX tools or downloaded packages required.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DCREXX_ENABLE_JIT=OFF -DENABLE_PARSER_MODE=OFF
cmake --build build --target core-vm
cmake --install build --component core-vm --prefix host
cmake --build build --target core-native
cmake --install build --component core-native --prefix host
cmake --build build --target native-components
cmake --install build --component native-components --prefix host/native
cmake --build build --target bootstrap-tools
cmake --install build --component bootstrap-tools --prefix host/bootstrap
cmake -S . -B bl -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DCREXX_ENABLE_JIT=OFF -DENABLE_PARSER_MODE=OFF -DCREXX_RXBIN_HOST=host
cmake --build bl --target bl-rxbin
cmake --install bl --component bl-rxbin --prefix host/rxbin
```

The VM archive contains the native executables and their diagnostic
messages under `bin/`. The separate core native archive adds `rxfs.rxplugin`,
`rx_hash.rxplugin`, `rxcstream.rxplugin`, `rxpa-contract`, `crexx-import-image`
and `llrxascataloggen` there. The shared Unicode and G builders require
`rx_hash`. Classic Rexx uses `rxcstream` for stream I/O.
The bootstrap archive contains `rxc-boot`,
`rxas-boot` and the unlinked Level B `library-boot.rxbin` under `bootstrap/bin/`.
The bootstrap check compiles and assembles the Level B REVERSE test and
runs it with the platform VM and this library.

The `native-components` target can build in parallel with the bootstrap.
It supplies the remaining standard native plugins, static libraries, decimal
providers, Forge, native packaging and embedding tools under `native/bin/`.
It uses the same platform selections as the product. The package checks
load each additional RXPA plugin and compare its exported declarations
with the packaged copy. Run them after extracting core native into `host/`.

```sh
cmake -S cmake/tests/native-components -B checks -G Ninja -DROOT="$PWD/host"
ctest --test-dir checks --output-on-failure --no-tests=error
```

### Optional C compiler

Only the [manual action](../.github/workflows/legacy-rxc.yml) publishes
`legacy/bin/rxc-legacy` for a platform. For a local build use a separate
directory with the compatibility option enabled.

```sh
cmake -S . -B build-legacy -G Ninja -DCMAKE_BUILD_TYPE=Release -DCREXX_BUILD_LEGACY_RXC=ON -DBUILD_TESTING=OFF -DENABLE_PARSER_MODE=OFF
cmake --build build-legacy --target rxc-legacy
cmake --install build-legacy --component legacy-rxc --prefix host/legacy
```

This is the only build that configures Lemon and re2c. The old C editor
adapter and tests that link the C frontend also require this option.
The default SDK contains no legacy compiler. A missing Rexx compiler is
an error, even when a legacy executable is available.

### B/L programs and libraries

To reuse the VM, native and bootstrap inputs, extract all three input archives into `host/` and start
with the `bl` configure command. The `bl-rxbin` target runs the Rexx
tools directly on the packaged VM. Mac ARM publishes one portable
`crexx-rxbin` package. It contains the linked `rxc`, `rxc-b`, `rxlang`, `rxas`
and `rxlink` images in `rxbin/tools/` and the B and L libraries in
`rxbin/lib/`. The linked `library.rxbin`, compiler exits `rxcexits.rxbin`
and shared classes `classlib.rxbin` are inputs to both Level C and Level G.
Fresh and reused packages run REVERSE and StringArrayList and generate
and assemble the Level L TinyExpr example.

### Level G and Level C

Use the `host/` directory above or extract the VM, core native and B/L
archives together there. Install G into the package root before building C.

```sh
cmake -S . -B build-g -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DENABLE_PARSER_MODE=OFF -DCREXX_PACKAGE_ROOT=host -DCREXX_LEVEL_PACKAGE=g
cmake --build build-g --target level-g
cmake --install build-g --component level-g --prefix host/level-g
cmake -S . -B build-c -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DENABLE_PARSER_MODE=OFF -DCREXX_PACKAGE_ROOT=host -DCREXX_LEVEL_PACKAGE=c
cmake --build build-c --target level-c
cmake --install build-c --component level-c --prefix host/level-c
```

Both builds use the packaged Rexx `rxc-b` for Level B sources, including
the compilers, the Classic runtime, the Unicode generators and runtime,
and the integer, decimal, HTTP codec and HTTP core members of the G library.
The Rexx assembler uses its default O1 setting. The Rexx linker produces
the runnable tools and library images. The build derives plugin declarations
with `rxpa-contract` for `rxc-b` to import.

The new `rxc-g` compiles the task worker and G members including
`unicode`, `http`, `httpserver` and `llm`. The B compiler builds the
controller and `packednumeric`. The Classic build reuses `rxunicode-core`.

* `crexx-level-c` contains `rxc-c`, `llrexx`, the Classic services,
  `rxfnsc` and the shared Unicode core. The workflow runs the same Classic
  program as a compiled, assembled and linked image and through `llrexx`.
* `crexx-level-g` contains `rxc-g`, `llgcompiler`, `llgdynamic`, `rxfnsg` and
  the shared Unicode core. Use a VM with `rxinvoke.member_catalogue` for
  both compilation and source execution. The workflow checks the same
  branch through assembly and direct execution, then uses `rxc-b`
  to check the G grapheme classes against Unicode's GraphemeBreakTest.
  Both packages use the shared classes from B/L.

Use `crexx --run [--] file [arguments...]` to run Level G source directly
without writing RXAS or RXBIN files. With `--run` first, the driver passes
the entire argument vector to the installed `rxc-g` and returns its status.
Ordinary builds continue to use the existing compiler selection.

## What a generation check proves

Start with a cold source build. Install its `bootstrap` component into an
empty directory. Use that directory as `CREXX_BOOTSTRAP_DIR` for a clean
`stage-product` build. Install the new bootstrap and repeat with that as the
only predecessor. Compare the names and bytes of the resulting RXBIN files
and run a consumer on both `rxbvm` and `rxtvm` where supported. MSVC has only
`rxbvm`.

Keep the source and build paths, commit, timestamp and configuration fixed.
For a full product comparison, export the same `SOURCE_DATE_EPOCH` (UTC
seconds since the Unix epoch) for each build. The [RXPP stamp](../preprocessor/stamp_rxpp_build.cmake)
otherwise records the wall clock even with a fixed `CREXX_BUILD_TIMESTAMP`.
Move the previous build aside before reusing the same absolute build path.
The [Level L generator](../langtools/cmake/prepare-generator.cmake) records
the input linker identity. An imported linker can contain its own build
path, so a path change can affect the next `rxlang` image. Compare successive
generations built with matching inputs, including that path. Preserve the
stamp in the comparison.

The separate [Level B research check](../research/level-l/compilers/tests/levelb/generation.md)
documents the GEN-01 inventory and replay checks. It is run on demand.

## Developer builds

If you are writing your own standalone Rexx program, [install the prebuilt core](../INSTALL-RUN.md#working-with-prebuilt-tools) and run `crexx my-program.crexx` — you do not need a cREXX checkout.

When you are contributing inside a `develop` checkout and only changing book examples, repository examples, or standard libraries, you do not need to compile the C/C++ virtual machine and bootstrap compilers from scratch either. Instead, import a verified set of compilers and VMs built for your machine (**host tools**) once into `cmake-build-host-cache/`, then rebuild only the target you touched offline.

Run the [developer preset helper](../scripts/crexx_dev.crexx) with
`bash scripts/crexx-qa.sh scripts/crexx_dev.crexx ...` or use the compiled
`crexx-dev.exe` on Windows. The helper, shared CTest fixture and repository
hygiene checks run in pure Rexx without Node.js or Python. On a fresh machine
the shell wrapper compiles the [ISO C99 launcher](../tools/bootstrap/crexx_dev_boot.c),
builds `rxbvm`, `rxc-boot`, `rxas-boot`, `library.rxbin`, `rxfs` and `rx_hash`,
and hands control to Rexx.

Component test drivers are Rexx programs. The matching `qa-prep-<tier>`
target builds the drivers in `qa-drivers/` and prepares the tools, fixtures
and native providers they use. For example, build `qa-prep-comprehensive`
before running individual extended tests with CTest. The shared
`sanitizer_fixture_integrity` check stays enabled. A successful configure or
a list of test names does not establish that the tests ran.

### Set up your terminal

Run all commands from the repository root with Git, CMake 3.24 or newer, Ninja, and a native C/C++ compiler available. Even when reusing prebuilt Rexx compilers, CMake probes your active C toolchain to confirm host ABI compatibility and compile any native RXPA providers your target uses.

| Host machine | Terminal and toolchain | Detected profile |
| --- | --- | --- |
| **Apple Silicon Mac** | Native `arm64` terminal and Xcode Command Line Tools | `macos-arm64` |
| **Intel Mac** | Native `x86_64` terminal and Xcode Command Line Tools | `macos-x86_64` |
| **Linux x64** | GCC/G++ (or Clang), `pkg-config`, and OpenSSL development headers (`libssl-dev` on Debian/Ubuntu) | `linux-x86_64` |
| **Windows x64 (MSVC)** | Visual Studio x64 Developer PowerShell or Command Prompt (`cl.exe` and Windows SDK on `PATH`) | `windows-msvc` |
| **Windows x64 (MinGW)** | MSYS2 MinGW x64 shell with matching MinGW GCC, CMake, and Ninja | `windows-mingw` |

For MSVC, compile the launcher in a Visual Studio developer command prompt.
The hosted laptop check runs the presets in Git Bash with the MSVC linker
first on `PATH`. The build and host inventory both use the C compiler
identified by CMake. MSVC supplies `rxbvm.exe`. MinGW GCC also supplies
`rxtvm.exe`. A portable launcher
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

- **Default compiler** — `rxc` is the Rexx dispatcher. Select `rxc-b`, `rxc-g` or `rxc-c` explicitly for a single language. The hand-written `rxc-boot` seeds the build.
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
