# CREXX 1.0.0 Beta 3

CREXX is a modern implementation of the REXX language built as a
compiler-to-bytecode toolchain. Source programs are compiled to cREXX assembler,
assembled into `rxbin` bytecode, optionally linked into a deployable image, and
run by the CREXX virtual machine.

This documentation covers `crexx-1.0.0-beta.3`. Beta 3 combines the Level B
toolchain and libraries, accumulated compiler/runtime and performance work,
the initial Level G concurrency surface, optional native inference, and
mainframe portability.

## Download And Install

Get the [Beta 3 packages](https://github.com/adesutherland/CREXX/releases/tag/v1.0.0-beta.3)
for Linux x64, Windows x64, macOS arm64, or macOS x86_64. The core runs on its
own; `llama.rexx` is a separate optional download. Select the plugin for the
same release and platform. Experimental
[mainframe PoC packages](https://github.com/adesutherland/CREXX/releases/download/v1.0.0-beta.3/CREXX-v1.0.0-beta.3-mainframe.zip)
are available for qualified CMS, TSO and managed PDOS routes and feedback from
other installations. See [Installing and running CREXX](INSTALL-RUN.md)
for package selection, installers, and a first program, and the
[release notes](docs/releases/v1.0.0-beta.3.md) for exact qualification limits.

The [Dev Snapshot](https://github.com/adesutherland/CREXX/releases/tag/dev-snapshot)
tracks ongoing `develop` work and is replaced after each successful publication.

Current `develop` also includes post-Beta-3 development additions toward the
Beta 5 platform freeze:
- the [Level L language toolkit](langtools/doc/user-guide.md) (`rxlang` grammar
  generator, runtime library, and the separately selected modern `rexxscript1`
  interpreter; the existing `rexxscript` command and `REXXSCRIPT` compiler exit
  keep their dialect);
- the rationalized 530-opcode `RXAS 1.0` / `RXBIN 008` runtime lineup
  ([`interpreter/ROADMAP.md`](interpreter/ROADMAP.md)): **RXVM Frontier** (`rxvm`
  / `rxbvm` / `rxtvm` with automatic `--jit`, mandatory bounds panics, and
  intra-worker COW buffers), **`rxforge`** (`crexx --forge [--lean]
  [--target=wasm32]` zero-LLVM native and WebAssembly/WASI AOT compiler with
  pre-forged `librxstdlib_forge.a`), **`rxlean`** (`librxlean.a` minimal
  static-only VM scaling from VM/370 CMS & MVS/TSO up to full 6-capability
  [Android and iOS apps](ports/mobile/README.md)), **`rxwasm`**
  ([`ports/ui-web-wasm/`](ports/ui-web-wasm/CMakeLists.txt)), and the two-tier
  62-bit Base-$10^{18}$ `mc_dec64`, IBM S/370 Packed BCD (`ibm_bcd370`), and
  IEEE 754-2008 `Decimal128` (`hw_dfp128`) decimal engines.

## What Is Included

The core toolchain is:

- `rxc`: compiles cREXX source to `.rxas` assembler
- `rxas`: assembles `.rxas` to `.rxbin` bytecode
- `rxlink`: combines one or more `.rxbin` modules into a linked image
- `rxvm` / `rxvme`: executes `rxbin` bytecode using the product dispatch
  engine selected for the C compiler
- `rxbvm`: explicit portable switch-dispatch VM
- `rxtvm`: explicit direct-threaded VM on GNU/Clang-family compilers
- `crexx`: driver for common compile, assemble, link, and run workflows
- `rxcpack`: packages bytecode images as C source for native executable builds

The Release 1 beta line focuses on the implemented Level B language surface,
the bytecode toolchain, core standard libraries, host integration, and packaging
on the supported desktop platforms. `rxdb` exists as an experimental debugger
prototype and is not yet part of the stable release surface.

Beta 3 also includes an initial Level G structured-concurrency surface:
task declarations and `DO PARALLEL`, explicit pool/scope classes, local and
isolated-process providers, bounded byte endpoints, structured child-process
redirection, and a concurrent HTTP client. This work has local macOS
qualification; its language and library contract remains initial, with platform
qualification limits described in the release notes.

## Build

To run your own program, [install the core](INSTALL-RUN.md#working-with-prebuilt-tools)
and run `crexx my-program.crexx`. No source checkout is required.

The installed core runs your Rexx programs without Node.js. The current
developer helper and repository test harness still require Node.js
(CI uses version 24). We are moving these scripts to Rexx. Keep Node.js
available if you use those commands during the transition.

### Work on one part of the repository

From the root of a `develop` checkout, follow the [developer setup](docs/qa-bootstrap.md#developer-builds)
for your platform. For the first three tasks, import tools once from a
compatible local build or read them from GitHub Packages. Check them with
`node scripts/crexx-dev.cjs fetch-tools --offline`. Then repeat the command
for your edit. Add `--plan` to see the cache state, targets and tests first.

| I changed | Command |
| --- | --- |
| Book examples | `node scripts/crexx-dev.cjs docs --offline` |
| A repository example | `node scripts/crexx-dev.cjs app-fast --run-tests --offline` |
| The Level B library | `node scripts/crexx-dev.cjs lib-dev --target library --offline` |
| The compiler tools | `node scripts/crexx-dev.cjs compiler-debug --target rxc rxas rxlink` |

The library command builds the image. Choose a [consumer test](docs/qa-bootstrap.md#edit-and-check-one-task)
for the behaviour you changed. For PDF production see [building the books](docs/BUILDING-DOCS.md).

### Build the product from source

This path needs no GitHub package access. Install the [build prerequisites](docs/books/crexx_programming_guide/Building_cRexx.md#requirements)
and run the following commands from the checkout root. Keep the build
directory for subsequent edits. For MSVC, use an x64 Developer Command
Prompt and add `-DENABLE_PARSER_MODE=OFF` to the configure command.

```bash
cmake -S . -B cmake-build-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build cmake-build-debug --target stage-product --parallel 10
cmake --build cmake-build-debug --target qa-smoke --parallel 10
```

For broader correctness testing, run
`cmake --build cmake-build-debug --target qa-comprehensive --parallel 10`.
See [QA and the hosted pipeline](docs/QA.md#hosted-builds) for integration checks.

The build creates the toolchain under `cmake-build-debug/bin`.
`rxvm` is the stable product entry point: Clang and AppleClang builds link it
to `rxbvm`, GCC builds link it to `rxtvm`, and MSVC builds copy the sole
`rxbvm.exe` engine to `rxvm.exe`. The ordinary test suite follows `rxvm`; a
small dispatch contract test still exercises each concrete engine that was
built.
`qa-smoke` is the fast local gate and prepares only essential and smoke
artifacts. `qa-comprehensive` adds the remaining normal correctness closure;
qualification and stress use their own targets. Each named target completes
its matching build preparation before CTest starts, and tests never initiate a
nested build. Timing-oriented tests are assigned to the serial
`qa-measurement` target and must run separately on a quiescent host.

In CLion, normal correctness uses the `qa-comprehensive` build target. For an
explicit **All CTest** run, set **Targets to build** to `qa-prep-all`, keeping
the **Build** before-launch task enabled. This prepares every QA tier without
adding its cost to ordinary `all` product builds. From a terminal, build
`qa-prep-all` first, then run `ctest --test-dir cmake-build-debug --parallel 30
--output-on-failure`. All CTest includes serial timing tests, so use it on a
quiescent host; routine development uses the named correctness targets above.

Parser-mode and syntax-highlighting support use DSL Syntax Highlighter (DSLSH).
If a sibling checkout exists at `../DSL-Syntax-Highlighter`, CMake uses it.
Otherwise CMake fetches the configured DSLSH repository and tag.

Useful DSLSH options:

```bash
cmake -S . -B cmake-build-debug -DDSLSH_GIT_TAG=<tag-or-commit-sha>
cmake -S . -B cmake-build-debug -DDSLSH_PREFER_LOCAL=OFF
```

## Run A Program

For the usual workflow, use the `crexx` driver:

```bash
cmake-build-debug/bin/crexx path/to/program.crexx
```

Until the Rexx implementation of Level G is ready, the C compiler remains
the default `rxc` for direct calls and for ordinary and project builds
through `crexx`. The self-hosted Level B and Classic compilers are available
explicitly as `rxc-b` and `rxc-c`. The internal `rxc-boot` seeds the toolchain.

The individual stages are also available:

```bash
cmake-build-debug/bin/rxc path/to/program.crexx
cmake-build-debug/bin/rxas path/to/program.rxas
cmake-build-debug/bin/rxvm path/to/program.rxbin
```

Current source convention: `.crexx` is the canonical cREXX source extension.
When `rxc` is given an extensionless initial source name, it falls back to
`.crexx`. `.crx` is also accepted, `.rexx` remains supported for explicit
Classic/compatibility sources, and an arbitrary extension on the initial source
is searched for same-extension imports.

## Documentation

- [Beta 3 release notes](docs/releases/v1.0.0-beta.3.md) describe this version's
  features, distribution, and known limitations.
- [Beta 2 release notes](docs/releases/v1.0.0-beta.2.md) retain the previous
  beta's scope, signing status, and known limitations.
- [Release 1 plan](docs/release-1-plan.md) defines the feature-bearing beta
  train through March 2027, RC1, and the 2027-05-01 Release 1 cut target while
  retaining the original gates and dependencies.
- [Release documentation](docs/index.md) is the main entry point for current
  as-built user and technical documentation.
- [Roadmap](docs/ROADMAP.md) is the consolidated current priority order and
  below-cut queue, kept separate from current technical documentation.
- [Documentation map](docs/DOCS_MAP.md) explains which documentation area to
  use and how much authority each area has.
- [Level B tutorial](docs/books/crexx_programming_guide/levelb_tutorial.md)
  teaches practical Level B for Rexx programmers with tested examples.
- [Concurrent programming](docs/books/crexx_programming_guide/concurrency.md)
  teaches the initial Level G task and scope model with complete checked
  examples.
- [Tasks and parallel execution](docs/books/crexx_language_reference/concurrency.md)
  defines the Level G syntax and evaluation rules.
- [Concurrency classes](docs/books/crexx_library_reference/concurrency.md) and
  [concurrent HTTP](docs/books/crexx_library_reference/concurrent_http.md)
  document the explicit library surface.
- [SQLite with `rxsqlite`](docs/books/crexx_library_reference/rxsqlite.md)
  documents the installed typed provider and Level G ADDRESS façade.
- [Local embeddings and generation with llama.rexx](lib/plugins/llama/README.md)
  documents the optional in-process provider, model downloads, persistent/shared
  examples and current platform qualification limits.
- [Concurrency architecture](docs/ai-context/CREXX_CONCURRENCY.md) records the
  ownership, transfer, provider and implementation boundaries for maintainers.
- [RexxScript user guide](rexxscript/doc/user-guide.md) covers the standalone
  `rexxscript` runner, the `REXXSCRIPT` command, and the direct evaluator API.
- [Language reference](docs/books/crexx_language_reference/about.md) covers the
  implemented language surface.
- [Programming guide](docs/books/crexx_programming_guide/about.md) covers tools,
  running programs, host integration, plugins, and practical workflows.
- [Agent and maintainer notes](docs/ai-context/CREXX_ARCHITECTURE.md) capture
  implementation facts used by contributors and coding agents.
- [Compiler internals](compiler/docs/compiler_architecture_and_debt.md) contain
  technical notes for compiler maintainers.
- [Project wiki](https://github.com/adesutherland/CREXX/wiki) is for vision,
  direction, and history. It is not the current technical reference.

## Contributing

Write project scripts in **Rexx**, including build, test, packaging and
documentation tools. Use C only for bootstrapping before Rexx can run.
The [scripting rule](AGENTS.md#scripting-language) also covers scripts
called indirectly. The Build Steward checks these dependencies before
integration.

For the source-directory ownership map, see [DOCS_MAP.md](docs/DOCS_MAP.md#source-ownership).

For repository-specific working rules, start with [AGENTS.md](AGENTS.md). It
lists the current implementation references to trust before changing compiler
logic, syntax, runtime behaviour, or Level B source.
