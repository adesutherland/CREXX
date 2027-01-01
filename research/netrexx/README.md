# cREXX Level N (`NetRexx`) Research Workstream

**Level N** is a clean-room, **100% pure-Rexx** implementation of the **NetRexx** language running directly on cREXX's register-based virtual machine (**RXVM**: `rxbvm` and `rxtvm`). It provides both an ahead-of-time (AOT) bytecode compiler (`rxc-n` targeting RXAS/RXBIN) and a direct in-memory source runner (`rxc-n --run` powered by Level L's `llirexecute` and `rxinvoke`), with **zero Java/JVM, Python, Node.js, `lemon`, `re2c`, or C/RXPA compiler-pass shims**.

See [PLAN.md](PLAN.md) for stable acceptance criteria (`NRX-AC-01` – `NRX-AC-11`) and sequenced milestones.

---

## Key Architectural Highlights

- **100% Pure-Rexx Pipeline:** Every compiler pass (`compiler/*.crexx`), heap/unwind runtime carrier (`runtime/*.crexx`), standard-library package (`stdlib/`), and build/test driver (`build.crexx`, `test.crexx`) is authored in pure Rexx (`options levelb` compiled with `rxc-b -x --no-exe-import`, plus self-hosted `.nrx` library modules) over the shared Level L compiler infrastructure (`lib/rxfnsl/`).
- **Strict Research Isolation:** `research/netrexx/` makes zero modifications to root `CMakeLists.txt`, `cmake/`, Stage-0 `tools/bootstrap/crexx_dev_boot.c`, CI workflows, or `langtools/compilers/`. All generated `.rxas`, `.rxbin`, and scratch outputs live in an untracked build tree (`<toolchain-build>/research-netrexx/` by default).
- **UTF-8 Internal / UTF-32 Codepoint Surface:** `netrexx.lang.Rexx`, `java.lang.String`, and `java.lang.StringBuilder` wrap native RXVM UTF-8 `.string` values directly while presenting a clean **UTF-32 Unicode scalar surface** (`char` widened to `0..0x10FFFF` excluding `0xD800..0xDFFF`, `Character.charCount(cp) == 1`, `Character.toChars(cp).length == 1`). This preserves 100% index and behavioural parity with JVM NetRexx across all ASCII and BMP text (`U+0000..U+D7FF`, `U+E000..U+FFFF`), eliminates UTF-16 surrogate-splitting bugs on supplementary planes (`U+10000..U+10FFFF`, such as `'🙂'`), and connects directly to `bin/rxunicode-core.rxbin` (Unicode 17.0.0) via `netrexx.unicode.*` and `java.text.Normalizer`.
- **Frontier RXVM P1 Integration (`NRX-AC-10`):** Emits native `RXG9` `.meta ... .extends` class/interface inheritance graphs with `O(1)` `istype`/`checktype` and inherited `resolvemethod` (zero forwarding stubs or synthetic class-mirror interfaces), wrapping `iaddw`/`isubw`/`imulw` + `isext` + `iushr` (`>>>`) binary arithmetic, 3-instruction `sigpushm`/`sigcatchm`/`sigpopm` unwind brackets, automatic cyclic mark-sweep `nrxrt._heap` garbage collection over `RXFLAG_HEAP_HANDLE` + `_rxroots` + `_rxcheckpoint`, and `protect` re-entrant monitors + `java.lang.Thread` over cooperative `rxfiber` (`fiberfork`/`fiberpark`/`fiberyield`) across `rxbvm`, `rxtvm` (`--jit`), `rxlean`, `rxforge -O2 -s`, `rxnano` (`.rxnbin` XIP), and `--run`.
- **Clean-Room Standard Library:** Includes `netrexx.lang.*` (arbitrary-precision decimal `Rexx`, associative indexed `RexxNode` stems, `RexxParse`), `netrexx.unicode.*` (`Unicode`, `Graphemes`, `Bytes`), Tier 1 `java.lang.*` (including `Runnable`, cooperative `Thread`, `System.gc()`, and `Integer`/`Long` bit-rotate intrinsics), and Tier 2 `java.util.*`, `java.io.*`, and `java.nio.*` slices sufficient to compile and execute the in-tree NetRexx corpus (`packages/rexx-csv/netrexx/` and `tests/benchmarks/cross-runtime/netrexx/`) with `java`/`javac` absent.

---

## Toolchain Prerequisites

Level N consumes an existing built cREXX compiler/VM build directory (`cmake-build-compilers-debug/` by default, or any build tree containing the promoted Level B/Level L toolchain):

| Required Artifact in `<toolchain-build>/` | Role |
| --- | --- |
| `bin/rxc-b` (or `bin/rxc`) | Compiles pure-Rexx `options levelb` compiler, runtime, and build/test drivers (`-x --no-exe-import`) |
| `bin/rxlang` | Compiles `specs/leveln.rxl` into the Level L `LFP1` grammar/lexer module |
| `bin/rxas` & `bin/rxlink` | Assembles and links emitted `.rxas` modules into standalone `.rxbin` executables |
| `bin/rxbvm` & `bin/rxtvm` | Bytecode and threaded RXVM engines used to run compiler passes and target `.nrx` programs |
| `bin/library.rxbin` | Core Level B runtime library |
| `bin/rxunicode-core.rxbin` | Pinned Unicode 17.0.0 normalization, full casing, casefold, grapheme, and codec runtime |
| `lib/rxfnsl/*` | Shared Level L parser (`lllanguage`), AST (`llast`), checked IR (`llir` v2, `llirgraph`, `llireffects`), RXAS selector (`llrxas`), and dynamic executor (`llirexecute`) |

No `java`, `javac`, `python3`, or `node` binary is required or invoked in Stage 1.

---

## Building and Running Tests

All commands run from the repository root (`/Users/adrian/CLionProjects/CREXX`).

### 1. Bootstrap and Build `rxc-n` & Standard Library (`build.crexx`)

First compile the pure-Rexx build driver `research/netrexx/build.crexx` into the private research build directory (or invoke it once compiled), then run it on `rxbvm`:

```sh
mkdir -p cmake-build-compilers-debug/research-netrexx/boot

cmake-build-compilers-debug/bin/rxc-b -x --no-exe-import \
  -i cmake-build-compilers-debug/bin \
  -o cmake-build-compilers-debug/research-netrexx/boot/build \
  research/netrexx/build.crexx && \
cmake-build-compilers-debug/bin/rxas \
  -o cmake-build-compilers-debug/research-netrexx/boot/build \
  cmake-build-compilers-debug/research-netrexx/boot/build.rxas && \
cmake-build-compilers-debug/bin/rxlink \
  -o cmake-build-compilers-debug/research-netrexx/boot/build.rxbin \
  cmake-build-compilers-debug/research-netrexx/boot/build.rxbin \
  cmake-build-compilers-debug/bin/library.rxbin && \
cmake-build-compilers-debug/bin/rxbvm \
  cmake-build-compilers-debug/research-netrexx/boot/build.rxbin \
  --toolchain-build cmake-build-compilers-debug
```

`build.crexx` options:
- `--toolchain-build <dir>`: Path to built cREXX toolchain (default: `cmake-build-compilers-debug`).
- `--build-dir <dir>`: Output directory for all generated `.rxas`/`.rxbin` artifacts (default: `<toolchain-build>/research-netrexx`).
- `--clean`: Removes exact Level N generated artifacts inside `--build-dir` before rebuilding.

### 2. Run Conformance, Unit & Corpus Suites (`test.crexx`)

`build.crexx` also compiles `test.crexx` into `<build-dir>/bin/test.rxbin`:

```sh
cmake-build-compilers-debug/bin/rxbvm \
  cmake-build-compilers-debug/research-netrexx/bin/test.rxbin \
  --toolchain-build cmake-build-compilers-debug
```

`test.crexx` options:
- `--toolchain-build <dir>`: Built cREXX toolchain root (default: `cmake-build-compilers-debug`).
- `--build-dir <dir>`: Level N build output root (default: `<toolchain-build>/research-netrexx`).
- `--vm <rxbvm|rxtvm|both>`: Target VM selection for compiled NetRexx binaries (default: `both` when `rxtvm` is present).
- `--mode <aot|run|both>`: Verify AOT RXAS/RXBIN compilation, direct `rxc-n --run` execution, or both (default: `both`).
- `--filter <substring>`: Run only matching test fixtures or corpus entries.

---

## `rxc-n` Command-Line Interface

Once built, `<build-dir>/bin/rxc-n.rxbin` (invoked via `rxbvm <build-dir>/bin/rxc-n.rxbin ...`) supports both AOT compilation and direct source execution:

### Ahead-of-Time Compilation (RXAS / RXBIN)

```sh
# Emit RXAS assembly (.rxas)
cmake-build-compilers-debug/bin/rxbvm \
  cmake-build-compilers-debug/research-netrexx/bin/rxc-n.rxbin \
  -o cmake-build-compilers-debug/research-netrexx/scratch/shapes_oop \
  research/netrexx/examples/shapes_oop.nrx

# Compile, assemble, and link a standalone .rxbin executable, then run on rxbvm / rxtvm
cmake-build-compilers-debug/bin/rxbvm \
  cmake-build-compilers-debug/research-netrexx/bin/rxc-n.rxbin \
  --link -o cmake-build-compilers-debug/research-netrexx/scratch/shapes_oop.rxbin \
  research/netrexx/examples/shapes_oop.nrx && \
cmake-build-compilers-debug/bin/rxbvm \
  cmake-build-compilers-debug/research-netrexx/scratch/shapes_oop.rxbin
```

### Direct Source Runner (`--run`)

Executes `.nrx` source files directly in memory over `llndynamic` (`llirexecute` + `rxinvoke`) with zero `.rxas` or `.rxbin` files emitted to disk:

```sh
cmake-build-compilers-debug/bin/rxbvm \
  cmake-build-compilers-debug/research-netrexx/bin/rxc-n.rxbin \
  --run research/netrexx/examples/decimal_ledger.nrx -- Q4-2026
```

### Summary of `rxc-n` Flags

| Flag | Description |
| --- | --- |
| `-o <path>`, `--output <path>` | Destination `.rxas` or (with `--link`) `.rxbin` path |
| `-i <dir>`, `--import <dir>` | Add directory to `.rxbin` / sibling `.nrx` contract search path (repeatable) |
| `--emit-rxas` | Stop after emitting catalogue-checked `.rxas` (default when `--link`/`--run` omitted) |
| `--assemble` | Assemble emitted `.rxas` to unlinked `.rxbin` via `rxas` |
| `--link` | Assemble and link with `nrxrt`, Level N stdlib, `rxunicode-core`, and `library.rxbin` |
| `--run` | Execute directly from validated `crexx.n` LLIR v2 via `llirexecute` (`--` separates program args) |
| `--no-opt`, `-n` | Disable Tier-1 LLIR semantic optimisations and Tier-2 `rxas` optimisations |
| `--binary` / `--nobinary` | Default compilation mode when source omits `options binary`/`nobinary` |
| `--strictcase` | Enforce case-sensitive identifier, type, and method resolution |
| `--strictargs` | Require explicit `()` on zero-argument method calls |
| `--strictassign` | Require exact or widening types on assignment without implicit narrowing |
| `--strictsignal` | Require checked exceptions to be caught or declared in `signals` |
| `--fuel <steps>` | Set maximum instruction budget for `--run` dynamic execution (`lldynamicbudget`) |
| `--toolchain-build <dir>` | Override path to `rxas`, `rxlink`, `library.rxbin`, and `rxunicode-core.rxbin` |
| `--help`, `-h` | Print CLI usage summary |

---

## Directory Map

```text
research/netrexx/
  PLAN.md                       Approved scope, mangling contract, NRX-AC-01..09 & steps
  README.md                     Overview, prerequisites, build/test workflow & CLI usage
  build.crexx                   Pure-Rexx Level B build orchestrator for compiler & stdlib
  test.crexx                    Pure-Rexx Level B conformance, witness & corpus test runner
  doc/
    netrexx-syntax.md           Admitted NetRexx syntax, UTF-32 char model & RxConverter table
    netrexx-stdlib.md           API reference for netrexx.lang.*, netrexx.unicode.* & java.*
    netrexx-architecture.md     Level L pipeline, 2-slot nrxrt._heap, OOP lowering & unwinding
    netrexx-conformance.md      Intentional UTF-32 differences, corpus table & Stage 2 deferrals
    java-bridge-phase2.md       Stage 2 pure-Rexx .class/.jar reader & JvmIpcTransport spec
  specs/
    leveln.rxl                  Level L LFP1 UTF-8 lexical & clause-projection grammar
  compiler/                     Pure-Rexx frontend, typechecker, LLIR v2 builder, AOT & --run backends
  runtime/                      2-slot nrxrt._heap handle store, array descriptors & unwind helpers
  stdlib/                       Clean-room netrexx.lang.*, netrexx.unicode.*, java.lang/text/util/io/nio
  examples/                     Runnable showcase NetRexx programs (.nrx)
  tests/
    fixtures/                   Positive & negative conformance fixtures (.nrx + .expected)
    witnesses/                  Independent handwritten RXAS witnesses & scaling checks
```

### Fixture Expectation Convention (`tests/fixtures/`)

- **Positive fixtures (`pos_*.nrx`):** Matching `.expected` file contains the exact `stdout` lines emitted when executing the program via both `rxc-n --link` (on `rxbvm` and `rxtvm`) and `rxc-n --run`.
- **Negative fixtures (`neg_*.nrx`):** Matching `.expected` file begins with `COMPILE_ERROR: <diagnostic-marker>`, verifying that `rxc-n` rejects the program cleanly with a located diagnostic containing `<diagnostic-marker>` and emits no partial output.

---

## Documentation Index

- [NetRexx Syntax & Semantics Reference](doc/netrexx-syntax.md)
- [Clean-Room Standard Library Reference](doc/netrexx-stdlib.md)
- [Compiler & Runtime Architecture](doc/netrexx-architecture.md)
- [Conformance Ledger & Stage 2 Deferrals](doc/netrexx-conformance.md)
- [Phase 2 Hybrid Java Bridge Specification](doc/java-bridge-phase2.md)
- [cREXX Unicode Implementation Context](../../docs/ai-context/CREXX_UNICODE.md)

---

## Clean-Room & MIT Licensing Notice

All compiler modules, runtime support code, standard-library classes (`netrexx.lang.*`, `netrexx.unicode.*`, and clean-room `java.*` compatibility shims), documentation, examples, and test fixtures in `research/netrexx/` are original clean-room implementations authored from published language and API specifications (Mike Cowlishaw, *The NetRexx Language*, Unicode Standard Version 17.0.0, and public Java SE API specifications). Zero GPL/OpenJDK, ICU, or CPL/ICU-licensed reference NetRexx source code is copied or derived.

Distributed under the **MIT License** as part of the cREXX project.
