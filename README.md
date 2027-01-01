# CREXX 1.0.0 Beta 3

cREXX is a modern implementation of the Rexx language built as a compiler-to-bytecode and native-executable toolchain. Source programs compile to cREXX assembler (`.rxas`), assemble into `rxbin` bytecode, optionally link or compile ahead of time into a deployable image or native binary, and run on the cREXX virtual machine.

This repository documents `crexx-1.0.0-beta.3` alongside ongoing `develop` work. Beta 3 combines the Level B toolchain and standard libraries, compiler and runtime performance improvements, the initial Level G structured-concurrency surface, optional local native inference, and experimental mainframe portability.

## Download and install

If you want to write and run Rexx programs on your laptop, download a prebuilt binary package from the [Beta 3 release](https://github.com/adesutherland/CREXX/releases/tag/v1.0.0-beta.3) for Linux x64, Apple Silicon (`macos-arm64`), Intel Mac (`macos-x86_64`), or Windows x64:

- **Core distribution:** runs standalone offline with no source checkout, C compiler, or Node.js required.
- **Optional `llama.rexx` add-on:** local embeddings and text generation, downloaded separately for the matching release and platform.
- **Experimental [mainframe PoC packages](https://github.com/adesutherland/CREXX/releases/download/v1.0.0-beta.3/CREXX-v1.0.0-beta.3-mainframe.zip):** bounded builds for qualified CMS, TSO, and managed PDOS routes.

Follow [Installing and running CREXX](INSTALL-RUN.md) to choose between native installers and portable ZIP archives, verify signatures, run your first program, and package native executables. See the [Beta 3 release notes](docs/releases/v1.0.0-beta.3.md) for platform qualification details.

The [Dev Snapshot](https://github.com/adesutherland/CREXX/releases/tag/dev-snapshot) is published separately and can lag behind `develop`. Check the snapshot revision before using it with a source checkout. Current `develop` work towards the Beta 5 platform freeze adds:

- the [Level L language toolkit](langtools/doc/user-guide.md) (`rxlang` grammar generator, runtime library, and the separately selected `rexxscript1` interpreter alongside the existing `rexxscript` command and `REXXSCRIPT` compiler exit); and
- the [RXAS 1.0 and RXBIN 009 runtime](interpreter/ROADMAP.md), including the `rxbvm` and `rxtvm` execution engines, optional JIT support, `rxlean` for smaller targets and [WebAssembly support](ports/ui-web-wasm/CMakeLists.txt).

**Upgrading a development build to RXBIN 009.** Use a fresh build directory or install a complete matching SDK. Rebuild programs, libraries and native plugins from source. The new VM rejects RXBIN 008 files, and the native value layout has changed. For `rxnano`, use the same `.rxbin` files as the other VMs. The separate `rxnano-pack` step and `.rxnbin` files have been retired.

To [build a native executable](INSTALL-RUN.md#compiling-to-a-native-executable), use `crexx hello.crexx -native` with a local C toolchain. On development builds, `crexx hello.crexx --forge` compiles linked bytecode ahead of time. Forge needs the `rxvm_jit_orc` LLVM backend plugin on the build machine.

## What is included

The core command-line toolchain lives in `bin/`:

- `crexx` — everyday driver that compiles, assembles, links, runs, and packages programs or build plans
- `rxc` — compiles cREXX source to `.rxas` assembler
- `rxas` — assembles `.rxas` into `.rxbin` bytecode (`rxas-boot` provides the minimal C99 bootstrap assembler on `develop`)
- `rxlink` — links `.rxbin` modules into a single deployable image
- `rxvm` / `rxvme` — executes `rxbin` bytecode through the default dispatch engine for the host C compiler (`rxbvm` on Clang/AppleClang and MSVC; `rxtvm` direct-threaded dispatch on GCC)
- `rxcpack` (and `rxforge` on `develop`) — packages linked programs as native executables

The Release 1 beta line centres on the Level B language, bytecode toolchain, standard libraries, host integration, and desktop packaging. Beta 3 includes the initial Level G concurrency surface (`DO PARALLEL`, task/pool/scope classes, local and isolated-process providers, bounded byte endpoints, structured child-process redirection, and concurrent HTTP), qualified locally on macOS with wider platform limits recorded in the release notes. `rxdb` ships as an experimental debugger prototype outside the stable release contract.

## Run a program

With an installed package on your `PATH` (or from `cmake-build-debug/bin/` in a local build), pass your source file directly to `crexx`:

```sh
crexx path/to/program.crexx
```

Until the pure-Rexx Level G compiler enters default production, the C compiler remains the default `rxc` for direct invocations and `crexx` driver builds. On `develop`, the self-hosted Level B and Classic Rexx compilers can be invoked explicitly as `rxc-b` and `rxc-c`, while `rxc-boot` serves internal Stage-0 bootstrap builds.

You can also run each stage separately:

```sh
rxc path/to/program.crexx
rxas path/to/program.rxas
rxvm path/to/program.rxbin
```

Use `.crexx` for new source files. The compiler also accepts `.crx`. Without an `OPTIONS` header, `.rexx` selects Classic Rexx compatibility by default.

On `develop` and recent development snapshots, use `crexx project.graph.build` to run a declarative project with [rxbuild](tools/rxbuild/README.md). The driver sends older `.build` plans to `rxbuild-legacy`. For a multi-file program or library, use [the built-in project options](INSTALL-RUN.md#working-with-prebuilt-tools).

## Build

Choose the lightest workflow that fits what you want to do on your laptop:

1. **Write and run Rexx programs:** [install the prebuilt core](INSTALL-RUN.md#working-with-prebuilt-tools) and run `crexx my-program.crexx`. No repository checkout or C++ build is needed.
2. **Edit book snippets, repository examples, or standard libraries.** Reuse verified host tools in a `develop` checkout to rebuild the selected targets and their prerequisites.
3. **Bootstrap on a clean machine or edit C/C++ runtime, VM, RXPA, or compiler internals:** run a full CMake source build.

The [product-only source build](docs/books/crexx_programming_guide/Building_cRexx.md#build-just-the-product) and developer presets require neither Python nor Node.js. On a machine without cREXX, `scripts/crexx-qa.sh` starts the C bootstrap launcher in `tools/bootstrap/crexx_dev_boot.c` to run the Rexx driver in `scripts/crexx_dev.crexx`.

### Work on one part of the repository

From the root of a `develop` checkout, follow [Developer builds](docs/qa-bootstrap.md#developer-builds) to import verified host tools once (from a local build, bootstrap prefix, or GitHub Packages) and confirm offline readiness with `bash scripts/crexx-qa.sh fetch-tools --offline`. Then rebuild only the area you changed (append `--plan` to preview cache state, targets, and tests first):

| What you changed | Command |
| --- | --- |
| Book examples and contracts | `bash scripts/crexx-qa.sh docs --offline` |
| A repository example | `bash scripts/crexx-qa.sh app-fast --run-tests --offline` |
| Level B or Level G libraries | `bash scripts/crexx-qa.sh lib-dev --target library --offline` (or `--target rxfnsg`) |
| Compiler, assembler, or linker sources | `bash scripts/crexx-qa.sh compiler-debug --target rxc rxas rxlink` |

Library builds produce updated `.rxbin` images without running tests automatically; pair them with a focused [consumer test](docs/qa-bootstrap.md#edit-and-check-one-task). For full four-book PDF typesetting, see [Building and maintaining the documentation](docs/BUILDING-DOCS.md).

### Build the product from source

Use a full source build when bringing up cREXX on a machine without compatible prebuilt host tools, when modifying native C/C++ components (`rxvm`, `rxforge`, `rxlean`, `rxcpack`, `rxpa`, `platform`, or C `rxc`), or when qualifying Windows MinGW and custom CMake options. This path runs completely offline and needs no GitHub package access.

Install the [platform build prerequisites](docs/books/crexx_programming_guide/Building_cRexx.md#requirements) and run from the checkout root (on Windows MSVC, run inside an x64 Visual Studio Developer Command Prompt and add `-DENABLE_PARSER_MODE=OFF` to the first command):

```sh
cmake -S . -B cmake-build-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build cmake-build-debug --target stage-product --parallel 10
cmake --build cmake-build-debug --target qa-smoke --parallel 10
```

`stage-product` places executables, bytecode libraries, plugins and static archives under `cmake-build-debug/bin`. `qa-smoke` prepares its fixtures and runs a representative set of tests. Use `--target qa-comprehensive` for the full local correctness matrix. [Building the toolchain](docs/books/crexx_programming_guide/Building_cRexx.md) also covers product-only builds, CLion, Ninja memory limits, optional parser support and bootstrapping.

### Hosted builds and qualification

See [How cREXX builds and reuses components](docs/BUILD-PIPELINE.md) for the
laptop options, package boundaries and what each GitHub check proves.

The [cREXX build](.github/workflows/build.yml) uses manually versioned
[packages](.github/versions). Apple Silicon builds the portable Rexx images.
Linux x64, both Macs and Windows MSVC and MinGW check the installed tools
and examples. MinGW is a test platform. The normal build verifies unsigned
downloads and runs CodeQL. Signing and publication require manual selection.

Compiler, library and build changes on `develop` also run the
[default source build](.github/workflows/source-build.yml) on Apple Silicon.
It builds all default Ninja targets in Release mode from a clean checkout, then runs focused
compiler, optimiser and consumer tests. Dispatch the same workflow manually
for the full smoke and optimiser parity selection. For a full Windows build, select
`windows-build` in [Functional QA](.github/workflows/functional-qa.yml).

[Pull requests to master](.github/workflows/promotion.yml) build the core
VMs on Ubuntu, Apple Silicon and Windows MSVC and check the selected SDKs.
For a component investigation, select its workflow in GitHub Actions and
choose the branch to test. The compiler builds for other platforms are
manual troubleshooting checks.

## Documentation

- [Installing and running CREXX](INSTALL-RUN.md) — laptop package selection, installers vs portable archives, native executable options, `llama.rexx`, and pinned SDK snapshots.
- [Beta 3 release notes](docs/releases/v1.0.0-beta.3.md) and [Beta 2 release notes](docs/releases/v1.0.0-beta.2.md) — milestone scope, signing status, and platform qualification limits.
- [Release documentation index](docs/index.md) — entry point for as-built user and reference manuals.
- [Building the toolchain](docs/books/crexx_programming_guide/Building_cRexx.md) — complete CMake source build, CLion test setup, QA tiers, and Stage-0 bootstrap reference.
- [Developer builds and bootstrap QA](docs/qa-bootstrap.md#developer-builds) — reusing verified host tools for fast offline library, example, and documentation edits.
- [Level B tutorial](docs/books/crexx_programming_guide/levelb_tutorial.md), [Programming guide](docs/books/crexx_programming_guide/about.md), and [Language reference](docs/books/crexx_language_reference/about.md) — language syntax, standard tools, plugins, and host integration.
- [Concurrent programming](docs/books/crexx_programming_guide/concurrency.md), [Tasks and parallel execution](docs/books/crexx_language_reference/concurrency.md), [Concurrency classes](docs/books/crexx_library_reference/concurrency.md), [Concurrent HTTP](docs/books/crexx_library_reference/concurrent_http.md), and [Concurrency architecture](docs/ai-context/CREXX_CONCURRENCY.md) — Level G concurrency guides and maintainer contracts.
- [SQLite with `rxsqlite`](docs/books/crexx_library_reference/rxsqlite.md), [Local inference with `llama.rexx`](lib/plugins/llama/README.md), and [RexxScript user guide](rexxscript/doc/user-guide.md) — bundled and optional runtime components.
- [Release 1 plan](docs/release-1-plan.md), [Roadmap](docs/ROADMAP.md), and [Documentation map](docs/DOCS_MAP.md) — schedule gates, priority queue, and source authority order.
- [Architecture notes](docs/ai-context/CREXX_ARCHITECTURE.md) and [Compiler internals](compiler/docs/compiler_architecture_and_debt.md) — technical context for contributors and coding agents.
- [Project wiki](https://github.com/adesutherland/CREXX/wiki) — project history and long-term vision (refer to `docs/` above for current technical contracts).

## Contributing

Write project scripts in **Rexx**, including build, test, packaging, maintenance and documentation tools. C is permitted only for bootstrap steps that must run before Rexx is available. Document where those steps hand control to Rexx. The [scripting rule](AGENTS.md#scripting-language) covers inline commands, wrappers and indirectly invoked scripts. The Build Steward checks these dependencies before integration.

Check [DOCS_MAP.md](docs/DOCS_MAP.md#source-ownership) to locate component owners and maintained tests, and read [AGENTS.md](AGENTS.md) before changing compiler logic, syntax, runtime behaviour, or Level B source.
