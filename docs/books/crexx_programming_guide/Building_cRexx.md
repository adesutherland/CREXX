# Building the Toolchain

If your goal is to write and run Rexx programs on your laptop, install a prebuilt package from [Installing and running CREXX](../../../INSTALL-RUN.md), put its `bin` directory on your `PATH`, and run `crexx my-program.crexx`. Edit your source and rerun the command; the installed compiler and virtual machine work offline with no source checkout or C++ build.

## Choose what to build

When working inside a `develop` checkout, pick the build route that matches what you are changing:

| What you want to do | Recommended route |
| --- | --- |
| Write or package your own Rexx applications | Install the core package for `crexx program.crexx`, `--program`, `--library` or `-native`. For `--forge`, use a build with the LLVM backend (`-DCREXX_ENABLE_JIT=ON`). The unsigned SDK can include the launcher without the backend. |
| Run declarative build plans | With a current development snapshot or source build, use `crexx project.graph.build` for `rxbuild` or `crexx project.build` for the legacy runner. See [Rexx build plans](../../../tools/rxbuild/README.md). |
| Edit book snippets, repository examples, or Level B / Level G standard libraries | Import verified host tools once into `cmake-build-host-cache/` and run scoped offline rebuilds; see [Developer builds](../../qa-bootstrap.md#developer-builds). |
| Typeset the four cREXX book PDFs | Follow [Building and maintaining the documentation](../../BUILDING-DOCS.md). |
| Bootstrap on a clean machine without prebuilt tools, edit C/C++ runtime/VM/RXPA/compiler internals, or qualify Windows MinGW and custom options | Run the full CMake source build documented in this chapter. |

With verified host tools imported (see [Developer builds](../../qa-bootstrap.md#developer-builds)), fast contributor workflows stay inside dedicated preset directories:

- Check book programs and contracts: `bash scripts/crexx-qa.sh docs --offline`
- Build and test repository examples: `bash scripts/crexx-qa.sh app-fast --run-tests --offline`
- Rebuild standard libraries: `bash scripts/crexx-qa.sh lib-dev --target library --offline` (or `--target rxfnsg` for Level G), followed by a focused consumer test
- Rebuild compiler, assembler, or linker tools from source: `bash scripts/crexx-qa.sh compiler-debug --target rxc rxas rxlink` (requires no imported host cache)

Append `--plan` to preview cache state (`VERIFIED_HIT`), targets, and tests before going offline, and keep build directories between edits.

On `develop`, both direct compilation and ordinary `crexx` builds use the
pure-Rexx `rxc` dispatcher. It selects the adjacent `rxc-b`, `rxc-g` or
`rxc-c` for the source language. Check `rxc -v` when diagnosing an older
kit. Kits built before the dispatcher was introduced can still have the C
compiler installed as `rxc`.

A clean build starts with the C bootstrap tools `rxc-boot` and `rxas-boot`.
The old C compiler is optional. To build it explicitly, configure with
`-DCREXX_BUILD_LEGACY_RXC=ON` and build the `rxc-legacy` target. This leaves
the dispatcher in place. See the [repository scripting rule](../../../AGENTS.md#scripting-language)
for the separate bootstrap used by Rexx automation.

## Requirements

A full source build runs on Linux, macOS, and Windows and requires:

- Git
- CMake 3.24 or newer
- Ninja (recommended for dependency pools and incremental builds)
- A native C and C++ compiler supporting C11 atomics

Optional build dependencies:

- The **LLVM development libraries** build the `rxvm_jit_orc` plugin for JIT execution and ahead-of-time compilation. If you need `rxforge`, use `-DCREXX_ENABLE_JIT=ON` so configuration checks for LLVM. The default `AUTO` enables the plugin when the dependencies and build mode allow it. Use `OFF` for a bytecode-only development setup. The presence of the `rxforge` command alone does not establish that it can load its backend.
- **System libraries for optional RXPA plugins:** such as ODBC or GTK when `-DENABLE_ODBC=ON` or `-DENABLE_GTK=ON` is requested.

## Platform setup

### macOS (Apple Silicon and Intel)

Install the Xcode Command Line Tools (`xcode-select --install`). Use the native architecture of your Mac (`arm64` on Apple Silicon, `x86_64` on Intel) consistently across your terminal, C compiler, and any cached host tools.

### Linux (x64)

Install GCC and G++ (or Clang), `pkg-config`, and the OpenSSL development headers (`libssl-dev` on Debian and Ubuntu). Local installation defaults to `$HOME/.local`, so `cmake --install cmake-build-release` needs no `sudo`; ELF binaries such as `crexxsaa` locate adjacent shared libraries in `bin/` via `$ORIGIN`.

### Windows x64 (Visual Studio MSVC and MSYS2 MinGW)

cREXX supports two Windows x64 source-build environments. On Windows, run one build or test command at a time per build tree, and stop any leftover child processes after an interrupted run before retrying.

**Visual Studio (MSVC):** Open an **x64 Native Tools / Developer Command Prompt** for Visual Studio 2022 (or run `VsDevCmd.bat -arch=x64`) so `cl.exe`, the Windows SDK, and the linker are on `PATH`, then configure and build from the checkout root:

```bat
cmake -S . -B crexx-build-msvc -G Ninja ^
  -DCMAKE_BUILD_TYPE=Release -DENABLE_PARSER_MODE=OFF
cmake --build crexx-build-msvc --target stage-product --parallel 8
```

MSVC builds the portable switch-dispatch VM (`rxbvm.exe`) and copies it to `rxvm.exe`. `-DENABLE_PARSER_MODE=OFF` skips the optional POSIX `DSL-Syntax-Highlighter` editor bridge while leaving normal `rxc` compilation intact. Run `crexx -native` or `crexx --forge` from the same Developer Command Prompt so the driver finds the compiler family and runtime mode recorded by CMake.

**MSYS2 MinGW-w64:** Open an MSYS2 MinGW x64 shell with matching MinGW GCC, CMake, and Ninja packages installed from the same `MSYSTEM` prefix. MinGW builds both the portable switch VM (`rxbvm.exe`) and the direct-threaded VM (`rxtvm.exe`, selected by `rxvm.exe`).

**Windows stack reservation:** Executables linked by `rxforge` and `crexx -native` reserve 8 MiB of stack on Windows (committed on demand) so callbacks from native code into the VM can nest safely. To adjust the reserve when building tools, pass `/STACK:16777216` (MSVC) or `-Wl,--stack,16777216` (MinGW) via `CMAKE_EXE_LINKER_FLAGS`.

## Process

For a fresh development checkout, clone the `develop` branch explicitly (or work from the root of an existing checkout):

```sh
git clone --branch develop https://github.com/adesutherland/CREXX.git
cd CREXX
```

Configure a build directory, stage the complete product, and run the fast local smoke suite (add `-DENABLE_PARSER_MODE=OFF` on Windows MSVC):

```bash <!--buildcommand.sh-->
cmake -S . -B crexx-build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build crexx-build --target stage-product --parallel 5
cmake --build crexx-build --target qa-smoke --parallel 5
```

Stop and inspect the first diagnostic if any step fails. Keep the build directory for subsequent edits. Configure a separate directory (such as `cmake-build-debug` with `-DCMAKE_BUILD_TYPE=Debug`) when you want unoptimised C/C++ symbols alongside a Release build.

### Build just the product

On a machine with the native prerequisites and no existing cREXX installation, you can build from source with repository tests disabled. Start with an empty build directory and leave the hosted QA and package import options unset.

```sh
cmake -S . -B product-only -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=OFF
cmake --build product-only --target stage-product --parallel 10
product-only/bin/crexx --version
```

This route builds its own tools. Repeat the build command after an edit. For smoke tests, use the test-enabled configuration above in its own directory. A successful product-only build confirms that the tools built. It provides no test results.

## Explaining the build process

CMake probes the host toolchain and writes `build.ninja`. Building `stage-product` compiles the bootstrap tools, standard libraries, virtual machines, drivers, and plugins into `crexx-build/bin`. Building `qa-smoke` prepares its test fixtures and runs CTest without triggering nested builds inside tests. After editing source files, repeat the relevant `cmake --build` command in the same directory so Ninja rebuilds only affected outputs.

### Ninja memory and job pools

Compiling large VM dispatch cores and linking native executables uses much more memory per worker than ordinary C or Rexx actions. With the Ninja generator, CMake bounds those heavy steps through named job pools controlled by `-DCREXX_BUILD_RESOURCE_PROFILE=<profile>`:

- `auto` (default) — selects `developer-fast` on Apple Silicon (`arm64`) and `portable` elsewhere
- `developer-fast` — higher pool concurrency for well-equipped workstations
- `portable` — conservative pool limits for general or shared hosts
- `memory-constrained` — tightest pool limits when RAM is restricted

You can override individual pool depths with positive integers in `-DCREXX_VM_COMPILE_POOL_DEPTH=<n>` and `-DCREXX_NATIVE_LINK_POOL_DEPTH=<n>`. On an Apple Silicon Mac, for instance, this allows 30 overall Ninja jobs while throttling concurrent VM-core compiles safely:

```sh
cmake -S . -B cmake-build-debug -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCREXX_BUILD_RESOURCE_PROFILE=developer-fast
cmake --build cmake-build-debug --target stage-product --parallel 30
```

### Offline defaults, parser mode, SQLite and examples

The default product build runs completely offline:

- **Parser mode (`DSL-Syntax-Highlighter`):** On non-MSVC hosts, CMake enables parser mode automatically when a sibling `../DSL-Syntax-Highlighter` checkout is present; otherwise `ENABLE_PARSER_MODE` defaults to `OFF`. To allow CMake to fetch the configured `DSL-Syntax-Highlighter` tag (`DSLSH_GIT_TAG`) over the network, pass `-DCREXX_ALLOW_NETWORK_DOWNLOADS=ON` (and `-DDSLSH_PREFER_LOCAL=OFF` if you want to ignore a sibling checkout). Requesting `-DENABLE_PARSER_MODE=ON` with neither a sibling checkout nor `-DCREXX_ALLOW_NETWORK_DOWNLOADS=ON` stops configuration with an explicit error.
- **Bundled SQLite (`rxsqlite`):** Compiled from the checked-in SQLite amalgamation as a standard offline core component, requiring no external SQLite package or network fetch.
- **Standalone examples and demos:** Kept out of the default product build so core builds stay lean; build them explicitly when needed (comprehensive QA also prepares the examples its tests consume):

```sh
cmake --build crexx-build --target crexx-examples --parallel 5
cmake --build crexx-build --target crexx-demos --parallel 5
```

### Hermetic self-build imports

Interactive `rxc` runs search sibling source files and the compiler's own `bin/` directory for imports. Inside CMake product builds, allowing ambient discovery would let an older linked library or test plugin leak into a clean or incremental build. Product `rxc` rules therefore stage only their declared `.rxbin` and RXPA metadata dependencies into an action-private import root via `crexx_add_import_root`, isolate sources that share a folder with test fixtures, and invoke `rxc --no-exe-import` so CMake `DEPENDS` — rather than ambient files or timestamps — govern every import.

### Running QA from CLion

Avoid running CLion's auto-generated `All CTest` configuration during everyday work: it sweeps correctness, qualification, stress, and serial timing tests together without building their separate preparation targets first.

Instead, select your CMake profile (`Release` or `Debug`) and **Build** (hammer icon) one of the named `qa-*` targets from the CMake target selector:

- `qa-smoke` — fast everyday verification after a change
- `qa-optimizer-focused` — compact check across `-O0`, `-O1`, and `-O2` assembler modes
- `qa-nightly` — routine product-wide correctness sweep
- `qa-comprehensive` — full local correctness matrix (excluding stress and timing)
- `qa-qualification`, `qa-legacy-rxc`, `qa-optimizer-parity`, `qa-stress`, or `qa-measurement` — specialised suites

Each `qa-*` target builds its `qa-prep-*` closure first and runs CTest with matching labels and worker counts in CLion's Build tool window.

If you prefer CLion's structured Test Runner UI, separate preparation from execution:

1. Build the matching `qa-prep-*` target first.
2. Under **Run | Edit Configurations**, create a local **CTest Application** whose working directory points to your build tree (for example `cmake-build-release`).
3. Remove the **Build** before-launch step (since step 1 prepared the inputs) and supply the CTest arguments below:

| Local CTest configuration | Preparation target | CTest arguments |
| --- | --- | --- |
| Essential | `qa-prep-essential` | `--parallel 30 --output-on-failure --label-regex ^essential$` |
| Smoke | `qa-prep-smoke` | `--parallel 30 --output-on-failure --label-regex ^(essential\|smoke)$` |
| Nightly | `qa-prep-nightly` | `--parallel 30 --output-on-failure -L ^(essential\|smoke\|comprehensive)$ -LE ^extended-qa$` |
| Comprehensive | `qa-prep-comprehensive` | `--parallel 30 --output-on-failure --label-regex ^(essential\|smoke\|comprehensive)$` |
| Qualification | `qa-prep-qualification` | `--parallel 30 --output-on-failure --label-regex ^qualification$` |
| Focused optimizer | `qa-prep-optimizer-focused` | `--parallel 4 --output-on-failure -L ^optimizer-focused$` |
| Historical compiler tests | `qa-prep-legacy-rxc` | `--parallel 30 --output-on-failure -L ^legacy-rxc$` |
| Optimizer parity | `qa-prep-optimizer-parity` | `--parallel 30 --output-on-failure --label-regex ^optimizer-parity$ --label-exclude ^performance-measurement$` |
| Stress | `qa-prep-stress` | `--parallel 30 --output-on-failure --label-regex ^stress$` |
| Measurement | `qa-prep-measurement` | `--parallel 1 --output-on-failure --label-regex ^performance-measurement$` |

Run `qa-measurement` only on an otherwise idle machine. From a terminal, the two-step equivalent is:

```sh
cmake --build cmake-build-release --target qa-prep-smoke --parallel 30
ctest --test-dir cmake-build-release --parallel 30 --output-on-failure \
  --label-regex '^(essential|smoke)$'
```

*(Named correctness targets default to 30 CTest workers on Apple Silicon and 5 elsewhere; override with `-DCREXX_QA_CTEST_JOBS=<n>`.)*

## QA tiers, recovery and hosted qualification

Match local verification to the scope of your change:

| Role | Normal build and verification route |
| --- | --- |
| Rexx user | Install a Release package and run `crexx program.crexx`. |
| Rexx application or library author | Use `crexx` directly, or `crexx --program` / `crexx --library` for incremental multi-file builds without CMake. |
| External RXPA plugin author | Build against a pinned Release SDK (`find_package(CREXX CONFIG REQUIRED)`), verifying dynamic loading, install layout, and native memory ownership. |
| Core contributor | Reuse verified host tools (`docs/qa-bootstrap.md`) for leaf Rexx edits, or use a local Debug source tree with focused tests, `qa-smoke`, or `qa-optimizer-focused` for C/C++ and toolchain changes. |
| Release / Build Steward | Qualify a clean Release build across packaging, comprehensive, sanitizer, book-PDF, CodeQL, and five-host CI gates on the exact commit SHA. |

`CMAKE_BUILD_TYPE` controls native C/C++ optimisation. For Rexx source,
`rxc` passes `-n` to the selected compiler to disable compiler optimisation.
Assembly is a separate step. Use `rxas -O0` (or `-n`) to skip physical
optimisation and automatic inline sealing, `-O1` for the default pass, or
`-O2` for an extra refinement round.

| QA target | Scope |
| --- | --- |
| `qa-essential` | Smallest fast correctness blockers |
| `qa-smoke` | Essential checks plus representative product coverage |
| `qa-applications` | Text Inspector, Lotto, array formatting, and the `Pprint` compiler exit |
| `qa-nightly` | Routine product correctness (`essential`, `smoke`, and `comprehensive` minus `extended-qa`) |
| `qa-comprehensive` | Full correctness sweep including `extended-qa` (excluding stress and timing) |
| `qa-qualification` | Installation, packaging, relocation, reproducibility, and external SDK consumer checks |
| `qa-stress` | High-load and concurrency stress workloads |
| `qa-measurement` | Serial performance benchmarks (`--parallel 1` on a quiet host) |
| `qa-optimizer-focused` | Handwritten RXAS expectations across `-O0`, `-O1` and `-O2` on built VM engines, plus a compiler control |
| `qa-optimizer-parity` | Focused optimiser panel plus broad optimised/unoptimised runtime matrices |
| `qa-legacy-rxc` | Historical test selection covering compiler fixtures and alternate modes. The label alone does not select the optional C executable. |
| `qa-level-l` / `qa-level-l-deep` | Production Level L convergence, service checks, and expanded parser/library regressions |

### Checking focused edits and recovering from stale state

For a targeted Rexx or VM edit in a configured source tree, build only the affected target and run its matching CTest filter:

```sh
cmake --build cmake-build-debug --target ts_stem rxvm --parallel 5
ctest --test-dir cmake-build-debug -R '^ts_stem_(noopt|opt)$' --no-tests=error --output-on-failure
```

- **When compiler RXAS goldens fail after a `lib/rxfnsb/rexx/` BIF edit** while runtime tests pass, rebuild the linked standard-library image and BIF test binary before inspecting the diff:

```sh
cmake --build cmake-build-debug --target library testbifs
ctest --test-dir cmake-build-debug/compiler/tests -R '13_stems' --output-on-failure
ctest --test-dir cmake-build-debug -R '^ts_stem_(noopt|opt)$' --output-on-failure
git diff -- compiler/tests/golden
```

Update golden files only after confirming that changed import blocks reflect callables actually used by the consumer (see `compiler/docs/testing.md`).

- **Debugging Level B BIFs:** most `lib/rxfnsb/rexx` files compile during bootstrap with compiler exits disabled (`rxc -x`), so `TRACE`, `PARSE`, and `ADDRESS` exits cannot be used inside those files directly. Exercise the BIF from a normal test program compiled with exits enabled, adding `TRACE UNSUPPRESS NAMESPACE rxfnsb` to surface library frames.
- **Focused native `system` and `TRACE` checks:**

```sh
ctest --test-dir cmake-build-debug -R '^test_system$' --output-on-failure
ctest --test-dir cmake-build-debug \
  -R '^(trace_event_metadata|test_trace_|ts_trace_|rxlink_format_check|rxlink_rxdas_strip_smoke)' \
  --output-on-failure
```

### How GitHub builds and qualifies changes

The [build workflow](../../../.github/workflows/build.yml) runs on selected
`develop` pushes, including package version updates. It reuses versioned
packages when available. Apple Silicon produces the shared bytecode. Linux
x64, both Mac architectures and Windows MSVC and MinGW build their native
components and check the installed tools and examples. CodeQL and package
checks precede the unsigned downloads.

Use [Functional QA](../../../.github/workflows/functional-qa.yml) to request
a source test suite. [VM and component memory checks](../../../.github/workflows/sanitizers.yml)
use ordinary bytecode producers and instrumented native code on Linux and
macOS. Signing and publication require an explicit delivery selection.

## Build version and timestamp

CMake reads the base semantic version (such as `1.0.0-beta.3`) from the top-level `VERSION` file. Local non-release builds append the build channel, short Git commit SHA, and a `dirty` suffix when tracked files are modified; reconfigure the build directory after `git pull` (`cmake -S . -B cmake-build-debug`) and rebuild before checking `rxc --version`, `rxas --version`, or `rxvm --version` (`RXVERS` inside Rexx).

`CREXX_BUILD_TIMESTAMP` is written to `BUILDINFO` for package provenance without altering `--version`. CMake records a UTC timestamp on initial configuration unless CI or a release build supplies one explicitly:

```sh
cmake -DCREXX_BUILD_TIMESTAMP=20260527T120000Z -S . -B crexx-build
```

## Bootstrapping without installed cREXX tools

On a machine with no existing cREXX installation, a native build brings itself up in stages:

1. **`stage-0-boot`** builds the C bootstrap compiler `rxc-boot` and assembler `rxas-boot` and prepares the unlinked Stage-0 library, linker modules and bootstrap driver.
2. **`stage-1-toolchain`** runs that driver on `rxbvm --no-autoload` with an explicit module list and filesystem provider (`rxfs`) to link `rxlink`, which then brings up `rxlang`, optimising `rxas`, `rxdas`, and `crexx-contract` from private bootstrap packages.
3. **Product staging (`stage-product`)** assembles the public Level B, Level G, Level C, and Level L libraries with the newly built `rxas` and links them with `rxlink` into `bin/` without leaking private bootstrap inputs.

When actively editing the compiler or VM, you can pin a known-good set of bootstrap producers by installing the `bootstrap` component (including its `rx_hash` and `rxfs` providers and `bootstrap.manifest` SHA-256 inventory) into a separate directory and pointing `-DCREXX_BOOTSTRAP_DIR` at it:

```sh
cmake -S . -B host -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build host --target stage-product
cmake --install host --component bootstrap --prefix "$PWD/host-tools"
cmake -E rename host-tools pinned-tools
cmake -S . -B target -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCREXX_BOOTSTRAP_DIR="$PWD/pinned-tools"
cmake --build target --target stage-product
```

CMake validates host architecture, ABI, core version, `RXBIN` format, instruction catalogue fingerprint, and every SHA-256 entry in `bootstrap.manifest` (use only trusted directories, and replace the entire prefix if validation fails). Target binaries and libraries in `target/bin` still compile from your edited tree; omit `CREXX_BOOTSTRAP_DIR` in a clean directory when you are ready to test your modified compiler or assembler as the producer itself. On Unix, `-DCREXX_TEST_BOOTSTRAP=ON` enables the `bootstrap_stages_relocation` CTest verifying two nested builds without `research/`.

## Incremental builds and Level L tools

Editing a single Rexx file in a configured CMake tree rebuilds only affected consumers; a second build with unchanged inputs performs no work. Run `ninja -C cmake-build-debug -d explain <target>` to inspect why Ninja scheduled a rebuild. Changes to public signatures, inline bodies, or certified compiler exits intentionally recompile downstream consumers (see the [Level L tool guide](../../../langtools/README.md)).

CMake rules generating bytecode use `crexx_add_tool_command` (or `crexx_add_fixture_command`) with explicit tool targets in `DEPENDS`, plus `crexx_add_import_root` to expose projected metadata-only `.rxbin` stubs (`rxcexits.rxbin` and `library.rxbin` stay complete whenever certified exits execute at compile time). Private implementation edits then relink final images without recompiling metadata-only callers.

Completed `.rxbin` files are published atomically and left untouched when byte-identical. Packaged pure-Rexx CLI tools prune unreachable procedures and wrap the image either via `rxcpack` (portable C launcher, used in cross, sanitizer, or fallback builds) or via `rxforge -O2` native ahead-of-time compilation when available (`CREXX_FORGE_PRODUCTION_RXAS` and `CREXX_FORGE_DEBUG_TOOLS` default to `ON`; `CREXX_FORGE_LEVEL_L_TOOLS` and `CREXX_BOOTSTRAP_HOST_TOOLS` opt in additional tools). Keep separate directories for separate configurations rather than overlapping builds in a multi-config tree.

The `stage-l-tools` target builds the pure-Rexx disassembler [`rxdas`](../../../langtools/doc/user-guide.md#inspecting-rxbin-008-images) and contract exporter [`crexx-contract`](operation_contracts.md#command-line).

### Using rxas in external build rules

If an edit leaves the bytecode unchanged, `rxas` keeps the original output
timestamp. A build rule that compares only file times can then schedule
the same assembly on every invocation.

With Ninja, use `restat` so it records a successful build even when the
output time stays the same. This also avoids rebuilding downstream targets.

```ninja
rule assemble
  command = rxas -o $out $in
  restat = 1
build demo.rxbin: assemble demo.rxas
```

For a simple Make rule, update the target time only after successful
assembly. This can rebuild downstream targets once. Keep the recipe lines
tab-indented.

```makefile
%.rxbin: %.rxas
	rxas -o "$@" "$<"
	touch -c "$@"
```

### Bootstrap assembler

Every normal build stages the minimal non-optimising C99 bootstrap assembler `rxas-boot` alongside the optimising pure-Rexx `rxas`. Because `rxas-boot` uses neither Lemon nor `re2c`, you can build it directly in any configured tree:

```sh
cmake --build crexx-build --target rxas-boot
crexx-build/bin/rxas-boot -o example.rxbin example.rxas
```

Compare its unoptimised `RXBIN 008` output against `rxas -n` (constant-pool ordering may differ while decoded semantics match). Use lowercase `-o` for the output path (`-n` and uppercase `-O` leave optimisation off), `-l <dir>` for source lookup, `-d` for token tracing, and `rxas-boot --help` for full usage.

## Use of cREXX to build cREXX

cREXX compiles its own standard libraries and pure-Rexx toolchain utilities — written in Level B/G Rexx alongside a small set of inline RXAS helpers — in dependency order before linking and packaging them into the final `bin/` distribution.

## What do we have after a successful build

### Native executables and unified `bin/` layout

A completed `stage-product` build (or `cmake --install`) places all executables, `.rxbin` standard libraries, RXPA plugins, shared libraries (`libcrexxsaa`), and static archives for `crexx -native` and `crexx --forge` together in a single `bin/` directory (`crexx-build/bin` in a local build, or `<prefix>/bin` after installation). Adding that one `bin/` directory to your `PATH` makes the entire toolchain available:

| Name | Function |
|---------|-------------------------------------------------|
| `crexx` | Compiler, build-plan, and native-packaging driver |
| `rxc` | Pure-Rexx dispatcher for ordinary source compilation |
| `rxc-b`, `rxc-g`, `rxc-c` | Level B, Level G and Classic Level C compilers |
| `rxc-boot` | C compiler for the Level B bootstrap subset in a source build |
| `rxas` | Optimising cREXX assembler |
| `rxas-boot` | Non-optimising C99 bootstrap assembler |
| `rxlink` | Bytecode linker |
| `rxdas` | Bytecode disassembler |
| `rxvm` | Product virtual machine entry point |
| `rxbvm` | Portable switch-dispatch virtual machine |
| `rxtvm` | Direct-threaded virtual machine (GNU/Clang builds; omitted on MSVC) |
| `rxvme` | Product virtual machine with linked-in standard library |
| `rxpp` | Macro preprocessor |
| `rxdb` | Experimental Rexx-authored debugger |
| `rxcpack` | C source packer for `crexx -native` executables |
| `rxforge` | Ahead-of-time native and WebAssembly compiler (`crexx --forge`). Requires the LLVM backend plugin at build time. |

Table: Delivered products. {#tbl:id}

Clang and AppleClang point `rxvm` at `rxbvm`; GCC points `rxvm` at `rxtvm`; MSVC builds only `rxbvm.exe` and copies it to `rxvm.exe`. Standalone binaries produced by `crexx -native` or `crexx --forge` run on target machines of the same OS and architecture without requiring a cREXX installation or C compiler on the target machine.

### Production and debug builds

Release builds enable C/C++ compiler optimisations and match distributed packages, while Debug builds retain full symbols and assertions for diagnosing native runtime or compiler faults:

| Name | Function |
|---------|-------------------------------------------------|
| `-DCMAKE_BUILD_TYPE=Release` | Optimised production build |
| `-DCMAKE_BUILD_TYPE=Debug` | Unoptimised debug build with full symbols |

Table: Debug vs Release options. {#tbl:id}

### Libraries and optional plugin build options

Standard Rexx bytecode libraries and built-in native RXPA providers (such as `rxsqlite`) build automatically into `bin/`. Plugins that depend on external host libraries default to `OFF` and are enabled explicitly at CMake configure time:

| Name | Function |
|---------|-------------------------------------------------|
| `-DENABLE_ODBC=ON` | Build the ODBC database plugin |
| `-DENABLE_GTK=ON` | Build the GTK graphical UI plugin |

Table: Optional plugin build options. {#tbl:id}

Keep optional external-dependency plugins `OFF` unless the required system headers and libraries are installed on the build host.
