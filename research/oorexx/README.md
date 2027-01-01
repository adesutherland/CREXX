# Level O (`ooRexx`) — Pure-Rexx Compiler, Dynamic Metamodel & Standard Library on RXVM

Level O brings **Open Object Rexx (`ooRexx` 5.x)** to cREXX as a **100% pure-Rexx** compiler, dynamic metamodel runtime, and clean-room built-in class library executing on `rxvm` (`rxbvm` and `rxtvm`) and native `rxforge`.

This directory (`research/oorexx/`) implements Stage 1 (`ORX-AC-01..09`) and `RFAM-R1` `P1` (`ORX-STEP-06a` / `ORX-AC-10`) of the approved [Level O Plan](PLAN.md) under Adrian's **10 December 2026 Release 1 Self-Hosted Pure-Rexx & Simplified C Bootstrap Architecture** ([`AGENTS.md`](../../AGENTS.md)). Every compiler pass, object kernel module, standard-library class, and build/test driver is authored in Rexx (`options levelb` compiled via `rxc-b -x --no-exe-import` and self-hosted pure-ooRexx `.cls`/`.rex` packages) with **zero** Python, Node.js, JavaScript, `lemon`, `re2c`, or C/RXPA compiler-pass shims, and **zero** edits to root `CMakeLists.txt` or production directories.

---

## Architecture Highlights

- **Unified Dual-Mode Execution (`llograph` -> `lloemit` & `llodynamic`):** One shared Level L parser specification (`specs/levelo.rxl`) and semantic-IR frontend (`llofrontend` -> `llograph`) drives both ahead-of-time RXAS/RXBIN compilation (`rxc-o` via `lloemit`) and direct IR execution (`llorexx` / `rxc-o --run` via `llodynamic` over `llirexecute`). Runtime `INTERPRET`, `Method~new`, `Routine~new`, `Package~new`, and dynamic `::REQUIRES` invoke the exact same frontend across compiled and interpreted frames.
- **Zero-Heap Scalar Fast Path (`OoRef` `slot == 0`), Exact `RXFLAG_HEAP_HANDLE` Roots & Zero-`MKREF` Runtime (`rxforge -O2`):** Ordinary `.String` and numeric values flow unboxed in `OoRef` (`slot == 0`) with monotonic identity hashes and unshadowed arithmetic fast paths. Heap-backed outer `OoRef` handles (`slot > 0`) carry `RXFLAG_HEAP_HANDLE` (`0x00800000`) for exact VM/forged/parked-fiber root scanning via `_rxroots.collect_handles` and deferred `_rxcheckpoint.arm` `UNINIT` delivery with zero per-clause GC polling, while runtime and stdlib modules emit **zero `refmake` (`MKREF`) instructions** so `rxc-o --forge` compiles cleanly at **`rxforge -O2`** by default.
- **Cooperative `rxfiber` Multi-Activity Concurrency:** Full 5-way parity (`llorexx`, `rxbvm`, `rxtvm` `--no-jit`/`--jit`, `rxlean`, `rxforge -O2`) for `REPLY [expr]` early returns, `Object~start`/`startWith`, `Message~start`/`wait`/`result`/`errorCondition`, per-OVP re-entrant `GUARDED` mutual exclusion, `GUARD ON|OFF [WHEN expr]` woken by simple and exposed-stem OVP mutations, `.Alarm`, `.Ticker`, `.RexxContext~thread`, and catchable `SYNTAX 98.900` deadlock detection — all inside a single shared-nothing `rxvm_context`.
- **Dynamic ooRexx Metamodel:** Circular `.Class` (`METACLASS Class`) bootstrap, Copy-on-Write `OoBehaviour` method dictionaries (`Class~define` vs per-instance `Object~enhanced` / `Object~setMethod`), C3/ooRexx `MIXINCLASS` MRO linearization, `:super` overrides, 2-way `behav_id` polymorphic inline caches (PICs), and `(slot, defining_class_id)` encapsulated Object Variable Pools (`EXPOSE` / `USE LOCAL`).
- **UTF-8 Internal / 1-Based UTF-32 Codepoint Surface (`LC-UNICODE` Parity):** `.String` and `.MutableBuffer` store valid UTF-8 and index by 1-based UTF-32 codepoints (`'🙂'~length == 1`), preserve Classic/ooRexx 256-byte binary compatibility through the fixed `U+0000..U+00FF` byte-ordinal bridge (`SYNTAX 23.1` above `U+00FF`), and expose first-class `.Unicode`, `.Graphemes`, `.Bytes`, `.MutableBytes`, and `.Encoding` classes backed by `rxunicode-core.rxbin` (Unicode 17.0.0).

---

## Toolchain Prerequisites

Level O consumes an already-built cREXX compiler toolchain tree (`cmake-build-compilers-debug/` by default) containing:

- `bin/rxc-b` (promoted pure-Rexx Level B compiler)
- `bin/rxas` and `bin/rxlink` (RXAS assembler and linker)
- `bin/rxbvm` and `bin/rxtvm` (switch and direct-threaded RXVM interpreters)
- `bin/rxforge` and its LLVM backend for the native parity test
- The Level C build, including `lib/rxfnsc/members/RexxValue/RexxValue.rxbin` and
  `lib/rxfnsc/members/RexxClassicUnicodeProperties/RexxClassicUnicodeProperties.rxbin`.
  The Level O build links these members into `levelo-rt.rxbin` so applications
  can run without separate copies beside the VM.
- `bin/library.rxbin`, `bin/rxfnsl-*.rxbin`, and `bin/rxunicode-core.rxbin` (minimal Level B runtime, Level L parser/IR/executor libraries, and Unicode 17.0.0 core)

No external `rexx` (upstream ooRexx), `python3`, or `node` executable is required to build or qualify Level O. All build outputs (`.rxas`, `.rxbin`, scratch test artifacts) are written outside the source tree into `<toolchain-build>/research-oorexx/` (or an explicit `--build-dir <dir>`), keeping `git status` clean.

---

## Building and Running Tests

From the repository root, use `crexx` from your built toolchain directory (writing the compiled driver into a temporary path so zero generated files enter `research/oorexx/`) to run `build.crexx` and `test.crexx`:

```sh
# 1. Build the Level O kernel, stdlib, rxc-o AOT compiler, and llorexx runner
#    (defaults to --toolchain-build cmake-build-compilers-debug
#     and --build-dir cmake-build-compilers-debug/research-oorexx)
./cmake-build-compilers-debug/bin/crexx \
  -program /tmp/crexx_oorexx_build \
  research/oorexx/build.crexx

# Explicit toolchain and private output directories:
./cmake-build-compilers-debug/bin/crexx \
  -program /tmp/crexx_oorexx_build \
  research/oorexx/build.crexx \
  -args --toolchain-build cmake-build-compilers-debug \
  --build-dir /tmp/crexx-oorexx-build

# 2. Run the Level O unit, conformance fixture, parity (llorexx vs rxc-o),
#    dual-VM (rxbvm + rxtvm), and benchmark qualification suite:
./cmake-build-compilers-debug/bin/crexx \
  -program /tmp/crexx_oorexx_test \
  research/oorexx/test.crexx \
  -args --toolchain-build cmake-build-compilers-debug
```

Once `build.crexx` completes, the standalone linked Level O executables (`llorexx.rxbin` and `rxc-o.rxbin`) reside in `<build-dir>/bin/`.

---

## CLI Usage (`llorexx` and `rxc-o`)

### Direct IR Execution (`llorexx` / `rxc-o --run`)

Runs `.rex` programs and `.cls` packages directly through `lloparse` -> `llofrontend` -> `llograph` -> `llodynamic` (`llirexecute`) without invoking `rxas` or `rxlink`:

```sh
# Execute a showcase program directly via llorexx
./cmake-build-compilers-debug/bin/rxbvm \
  --provider-path cmake-build-compilers-debug/bin \
  -p cmake-build-compilers-debug/bin/rxfs \
  -p cmake-build-compilers-debug/bin/rxcstream \
  cmake-build-compilers-debug/research-oorexx/bin/llorexx \
  -a research/oorexx/examples/01_mixins_and_cascade.rex

# Equivalent via rxc-o --run (passing program arguments after --)
./cmake-build-compilers-debug/bin/rxbvm \
  --provider-path cmake-build-compilers-debug/bin \
  -p cmake-build-compilers-debug/bin/rxfs \
  -p cmake-build-compilers-debug/bin/rxcstream \
  cmake-build-compilers-debug/research-oorexx/bin/rxc-o \
  -a --run research/oorexx/examples/04_unicode_and_bytes.rex --
```

### Ahead-of-Time Compilation (`rxc-o`)

Compiles `.rex` / `.cls` packages into standalone RXAS (`.rxas`) and linked `RXBIN 009` (`.rxbin`) modules executable on `rxbvm`, `rxtvm`, and `rxforge`:

```sh
# Emit RXAS assembly for inspection or witness comparison
./cmake-build-compilers-debug/bin/rxbvm \
  --provider-path cmake-build-compilers-debug/bin \
  -p cmake-build-compilers-debug/bin/rxfs \
  -p cmake-build-compilers-debug/bin/rxcstream \
  cmake-build-compilers-debug/research-oorexx/bin/rxc-o \
  -a --emit-rxas -o /tmp/mixins.rxas \
  research/oorexx/examples/01_mixins_and_cascade.rex

# Compile and link a runnable .rxbin image
./cmake-build-compilers-debug/bin/rxbvm \
  --provider-path cmake-build-compilers-debug/bin \
  -p cmake-build-compilers-debug/bin/rxfs \
  -p cmake-build-compilers-debug/bin/rxcstream \
  cmake-build-compilers-debug/research-oorexx/bin/rxc-o \
  -a -o /tmp/mixins.rxbin \
  research/oorexx/examples/01_mixins_and_cascade.rex

# Execute on either switch VM (rxbvm) or threaded VM (rxtvm)
./cmake-build-compilers-debug/bin/rxbvm /tmp/mixins.rxbin
./cmake-build-compilers-debug/bin/rxtvm /tmp/mixins.rxbin
```

Common `rxc-o` options:

| Option | Effect |
| --- | --- |
| `-o <path>` | Output path (`.rxas` with `--emit-rxas`, `.rxbin` by default). |
| `--emit-rxas` | Stop after `lloemit` RXAS generation without assembling or linking. |
| `--run` | Execute directly via `llodynamic` (`llirexecute`) instead of emitting RXAS. |
| `-I <dir>` | Append `<dir>` to the `::REQUIRES` package search path. |
| `--no-opt` | Disable RXAS peephole/register optimization during assembly (and default `--forge` to `-O0`). |
| `--lean` | Static-link a plugin-free self-contained `.rxbin` (`--gc-procs` + pure-Rexx `rxfs` stub) for `rxlean --no-autoload`. |
| `--forge` | Package the linked `.rxbin` into a standalone native binary via `rxforge` (defaults to `-O2`). |
| `--forge-opt <lvl>` | Override `rxforge` C optimization level (`-O0`, `-O1`, `-O2`, or `-O3`). |

---

## Directory Map

```text
research/oorexx/
  PLAN.md                           Approved Stage 1 + P1 plan, acceptance criteria (ORX-AC-01..10) & steps
  README.md                         Overview, prerequisites, build/test & CLI usage (this file)
  build.crexx                       Pure-Rexx build driver targeting an external build directory
  test.crexx                        Pure-Rexx dual-mode (llorexx + rxc-o) & dual-VM test runner
  doc/
    oorexx-syntax.md                Admitted ooRexx 5.x instructions, directives, operators & Unicode rules
    oorexx-metamodel.md             OoRef, OoHeap mark-sweep GC, COW OoBehaviour, MRO, PIC & OVPs
    oorexx-stdlib.md                Clean-room Tier 1, Unicode/Bytes, Tier 2 collections & Tier 3 API reference
    oorexx-conformance.md           Stage 1 intentional differences, fail-closed diagnostics & Stage 2 options
    rxvm-phase2-coordination.md     Phase 2 intra-execution VM fiber (rxfiber) & OOMSG PIC proposal
  specs/
    levelo.rxl                      Declarative Level L lexer/grammar specification for ooRexx 5.x
  compiler/                         Pure-Rexx parser, 9-phase frontend, llograph IR, lloemit & llodynamic
  runtime/                          Pure-Rexx OoRef, OoHeap GC, .Class bootstrap, OoBehaviour, MRO & 2-way PIC
  stdlib/                           Clean-room pure-Rexx Tier 1–3 built-in classes & standard .cls packages
  examples/
    01_mixins_and_cascade.rex       ::CLASS, MIXINCLASS, INHERIT, ~/~~/:super & UNKNOWN showcase
    02_encapsulation_expose.rex     Per-defining-class EXPOSE/USE LOCAL isolation & >var references
    03_dynamic_metamodel.rex        INTERPRET, Method~new, COW enhanced/setMethod & annotations
    04_unicode_and_bytes.rex        UTF-32 .String, 00..FF bridge, .Unicode, .Graphemes, .Bytes & .Encoding
    05_collections_and_pipeline.rex Tier 2 collections, DO WITH INDEX ITEM, SELECT CASE & DateTime
  tests/
    fixtures/                       Independently authored positive/negative .rex/.cls conformance fixtures & .expected outputs
    witnesses/                      Handwritten RXAS target witnesses for emitted-code review
```

### Documentation Index

- **[Syntax & Language Reference](doc/oorexx-syntax.md)** — Admitted instructions, `NUMERIC DIGITS 9`, `.Stem` sharing vs reset, 9-phase directive loader, message/operator dispatch, 5-tier `.symbol` resolution, `EXPOSE`/`USE LOCAL`, and `LC-UNICODE` character semantics.
- **[Dynamic Metamodel & Compiler Architecture](doc/oorexx-metamodel.md)** — `OoRef` unboxed fast path vs `OoHeap` arena, worklist mark-sweep GC and `UNINIT` lifecycle, `.Class` bootstrap, COW `OoBehaviour`, mixin MRO, 2-way PIC, `(slot, defining_class_id)` OVPs, and `llograph` -> `lloemit` / `llodynamic`.
- **[Built-in Standard Library Reference](doc/oorexx-stdlib.md)** — Complete API guide for Tier 1 core classes, `.Unicode`/`.Graphemes`/`.Bytes`/`.Encoding`, Tier 2 collections, and Tier 3 ordering, date/time, stream/file, and reflection classes.
- **[Conformance & Intentional Differences Ledger](doc/oorexx-conformance.md)** — Explicit documentation of `LC-UNICODE` UTF-32 `.String` vs upstream byte strings, cooperative `rxfiber` single-context activities vs OS threads, deferred metaclass/UCD items, and permanent C++ ABI exclusions.
- **[Phase 2 RXVM Coordination](doc/rxvm-phase2-coordination.md)** — Intra-execution `rxfiber` (`RFAM-R1` `P0`/`P1` implemented) concurrency architecture and `ORX-STEP-06b` `P2` `ICACHE`/`OOMSG` empirical benchmark gate.
- **Related Repository Contracts** — [Level C Unicode & Stream Contract](../../compiler/docs/levelc_unicode_and_streams.md), [cREXX Unicode Context](../../docs/ai-context/CREXX_UNICODE.md), and [Cross-Runtime ooRexx Benchmarks](../../tests/benchmarks/cross-runtime/oorexx/).

---

## Clean-Room MIT Licensing Notice

All source code, grammar specifications, runtime modules, standard-library classes (`Object`, `Class`, `Method`, `String`, `Array`, `Directory`, `Stream`, `DateTime`, `Json`, and companions), documentation, examples, and conformance fixtures in `research/oorexx/` are **100% original clean-room implementations** authored for cREXX under the repository's **MIT License**.

Language and library contracts were derived strictly from ANSI X3.274-1996 (Programming Language REXX), cREXX's [`LC-UNICODE`](../../compiler/docs/levelc_unicode_and_streams.md) specification, and publicly documented ooRexx 5.x behavioural specifications. **Zero** source code, header definitions, parser tables, or library `.cls` bodies from upstream Open Object Rexx (Common Public License 1.0 / CPL-1.0) were copied or translated.
