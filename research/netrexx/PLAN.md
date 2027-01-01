# Level N (`NetRexx`) Research Compiler, Pure-Rexx Standard Library & Phase 2 Java Bridge Plan

**Status:** Stage 1 Complete (`NRX-AC-01..08` verified `37/37` green), **`NRX-STEP-06a` (`NRX-AC-10` / `RFAM-AC-07` `P1` Frontier VM uptake) Complete (`40/40` green across `rxbvm`, `rxtvm` `--no-jit`/`--jit`, `rxlean`, `rxforge -O2 -s`, `rxnano` XIP, and `--run`; $\alpha = 0.7349 \le 1.15$)**, & **`NRX-STEP-06b` (`NRX-AC-11` / `RFAM-STEP-05` 4-engine Release benchmark scorecard) Complete** (`NRX-AC-09` Phase 2 Java Bridge remains separately gated).\
**Workstream Root:** `research/netrexx/` (strictly isolated from `research/oorexx/` and production trees).\
**Governing Authorities:** `AGENTS.md`, `research/level-l/compilers/PLAN.md`, `docs/ai-context/CREXX_UNICODE.md`, `agy-compilers` guidance (`d0f087a5`), and `crexx-build-steward` guidance (`bc71b8a5`).

## 1. Scope, Pure-Rexx Invariant & Isolation Contract

- **Pure-Rexx Implementation:** Every compiler module, runtime carrier, standard-library class, and build/test driver in `research/netrexx/` is authored 100% in pure Rexx (`options levelb` compiled with `rxc-b -x --no-exe-import`, plus self-hosted `.nrx` stdlib/test modules). Zero Python, Node.js, JavaScript, `lemon`, `re2c`, or C/RXPA compiler-pass shims are used.
- **Zero Production / Root CMake Edits:** Root `CMakeLists.txt`, `cmake/`, Stage-0 `tools/bootstrap/crexx_dev_boot.c`, GitHub Actions, and `langtools/compilers/` remain untouched. `research/netrexx/build.crexx` and `research/netrexx/test.crexx` consume an existing built toolchain (`cmake-build-compilers-debug/` by default, overridable via `--toolchain-build <dir>`) and emit all generated `.rxas`, `.rxbin`, and scratch outputs into a private untracked build directory (`<toolchain-build>/research-netrexx/` or `--build-dir <dir>`).
- **UTF-8 Internal / UTF-32 Codepoint Surface:** Strings (`netrexx.lang.Rexx`, `java.lang.String`, `StringBuilder`) wrap native RXVM UTF-8 `.string` directly and expose a **UTF-32 Unicode scalar codepoint surface** (`char` widened to `0..0x10FFFF` excluding `0xD800..0xDFFF`, `Character.charCount(cp) == 1`, `Character.toChars(cp).length == 1`). This yields 100% index/behaviour equivalence with Java UTF-16 across all ASCII and BMP text (`U+0000..U+D7FF`, `U+E000..U+FFFF`), fixes UTF-16 surrogate-split bugs on supplementary planes (`U+10000..U+10FFFF`), and powers the pure-Rexx `netrexx.unicode.*` & `java.text.Normalizer` packages over `bin/rxunicode-core.rxbin` (Unicode 17.0.0).
- **Lean Stage 1 Non-Conformance Principle:** Complex corner cases that would bloat Stage 1 (`dependent` inner classes, `adapter` automatic stub synthesis, `trace var` watchpoints, unpaired UTF-16 surrogates inside `String`, Stage 2 UCD property tables like `Titlecase`/`WordSegments`/`Scripts`/`DisplayWidth`, and external `.jar` imports) fail closed with located diagnostics and are documented in `doc/netrexx-conformance.md` for post-Stage-1 review.
- **Clean-Room Standard Library:** All `netrexx.lang.*`, `netrexx.unicode.*`, and `java.*` classes are original clean-room pure-Rexx implementations written from public language/API specifications (zero copied GPL/OpenJDK or ICU/CPL code).

## 2. Directory Layout

```text
research/netrexx/
  PLAN.md
  README.md
  build.crexx
  test.crexx
  doc/
    netrexx-syntax.md
    netrexx-stdlib.md
    netrexx-architecture.md
    netrexx-conformance.md
    java-bridge-phase2.md
  specs/
    leveln.rxl
  compiler/
  runtime/
  stdlib/
  examples/
  tests/
    fixtures/
    witnesses/
```

## 3. Canonical Namespace & Mangling Contract

- **Package -> cREXX Namespace Mapping:** Dots `.` in NetRexx package names map to `_` (`netrexx.lang` -> `netrexx_lang`, `netrexx.unicode` -> `netrexx_unicode`, `java.lang` -> `java_lang`, `java.text` -> `java_text`, `java.util` -> `java_util`, `java.io` -> `java_io`, `java.nio` -> `java_nio`, `java.nio.charset` -> `java_nio_charset`, `java.nio.file` -> `java_nio_file`; unnamed default package -> `nrx_default`; low-level heap/signal/array runtime -> `nrxrt`).
- **Overload Parameter Tags:** `Z` (`boolean`), `B` (`byte`), `S` (`short`), `C` (`char`), `I` (`int`), `J` (`long`), `F` (`float`), `D` (`double`), `R` (`netrexx.lang.Rexx`), `T` (`java.lang.String`), `O` (`java.lang.Object`), `A1_<elem>`, `A2_<elem>`, `L<ns>__<Class>__`.

## 4. Stable Acceptance Criteria (`NRX-AC-01` – `NRX-AC-11`)

| Criterion | Observable Pass Condition & Check | Status |
| --- | --- | --- |
| **NRX-AC-01** | `build.crexx` and `test.crexx` build and pass with Node.js, Python, and `java`/`javac` absent; root CMake, Stage 0, `check_source_hygiene.crexx`, and `research/`-absent builds remain unchanged; zero generated files tracked in Git. | done |
| **NRX-AC-02** | `README.md`, `doc/netrexx-syntax.md`, `doc/netrexx-stdlib.md`, `doc/netrexx-architecture.md`, `doc/netrexx-conformance.md`, and `doc/java-bridge-phase2.md` complete and accurate. | done |
| **NRX-AC-03** | `leveln.rxl` + `llnfront` + `llntypes` handle `nobinary`/`binary`, implicit script classes, `-` continuations, nested/line comments, `strict*` options, casts vs blank/abuttal concat, and `RxConverter` overload resolution with located negative diagnostics. | done |
| **NRX-AC-04** | Mutable heap-handle reference aliasing (`b = a`), post-frame lifetime, `==` identity vs `=` equality, `null` -> `NullPointerException`, single `extends` + multiple `implements`, `uses`, `properties indirect`, constructors (`this`/`super`), 0-based arrays, and `do..catch..finally` unwind pass on `rxbvm` & `rxtvm`. | done |
| **NRX-AC-05** | `netrexx.lang.Rexx` decimal arithmetic (`numeric digits`/`form`), associative indexed `RexxNode` stems (`r['k']`, `exists`, `copyindexed`, `loop over`), core `Rexx` BIF methods, `parse`, `say`, and `trace` pass conformance checks. | done |
| **NRX-AC-06** | UTF-32 `String`/`StringBuilder`/`Character` (ASCII/BMP UTF-16 parity, supplementary scalars, strict surrogate rejection), `netrexx.unicode.{Unicode,Graphemes,Bytes}`, `java.text.Normalizer`, wrappers, `Math`, `System`, `Throwable`, `java.util` collections, and `java.io`/`java.nio` file/charset slice pass unit checks. | done |
| **NRX-AC-07** | In-tree NetRexx corpus (`packages/rexx-csv/netrexx/` `Csv*.nrx`, `CsvChecks.nrx`, `NetRexxDemo.nrx`, `CsvContracts.nrx` with documented UTF-32 `toChars(55296)` boundary, and `tests/benchmarks/cross-runtime/netrexx/*.nrx`) compiles and passes via AOT (`rxc-n`) and direct `--run` (`llndynamic`) without Java. | done |
| **NRX-AC-08** | Handwritten RXAS witnesses verify devirtualized direct calls and null/type checks; `work_scaling_16_256` verifies $\alpha \le 1.15$ across $N = 16..256$ ($\alpha = 0.7389$). | done |
| **NRX-AC-09** | Phase 2 Hybrid Java Bridge (`llnclassreader.crexx` + `JvmIpcTransport`) gated on separate Stage 2 approval from Adrian. | deferred (Stage 2) |
| **NRX-AC-10** | **`RFAM-R1` `P1` Frontier VM Uptake (`RFAM-AC-07`):** (`N1`) Emit `RXG8` `.meta ... .extends` (`META_EXTENDS = 23`) for class & interface inheritance, retire synthetic mirror `t_<cls>` interfaces and subclass forwarding stubs, and lower static `instanceof`/casts to `O(1)` `ISTYPE`/`CHECKTYPE` + `rxlink --gc-procs` / `rxforge -O2 -s` dead-override stripping; (`N2`) lower `options binary` integer `+`/`-`/`*` to non-trapping `IADDW`/`ISUBW`/`IMULW`, signed narrowing (`byte`/`short`/`int`) to `ISEXT`, and `>>>` to `IUSHR` with masked shift counts (+ `Integer`/`Long.rotateLeft`/`rotateRight`); (`N3`) replace 36-instruction signal brackets with 3-instruction `SIGPUSHM`/`SIGCATCHM`/`SIGPOPM` (`536928766` = `0x2000E1FE`); (`N4`) tag live `Ref` handles with `RXFLAG_HEAP_HANDLE` (`0x00800000`) and run cycle-safe `nrxrt._heap` mark-sweep GC + free-list slot reuse over `_rxroots.collect_handles` + `_rxcheckpoint.arm`; (`N6`) lift `#UNSUPPORTED_PROTECT` (`method ... protect`, `do/select/loop protect expr`) + cooperative `java.lang.Runnable`/`java.lang.Thread` over re-entrant `rxfiber` (`FIBERFORK`/`FIBERPARK`/`FIBERYIELD`) monitors with exception-unwind release. Verified by independent handwritten RXAS witnesses and conformance tests (`40/40` green) across `rxbvm`, `rxtvm` (`--no-jit` & `--jit`), `rxlean`, `rxforge -O2 -s`, `rxnano` (`.rxnbin` XIP), and `--run`. | done |
| **NRX-AC-11** | **Profiling-Off Release Benchmark Scorecard (`RFAM-STEP-05`):** Execute the `awfy_*` NetRexx benchmark corpus on an isolated clean `HEAD` Release build (`CMAKE_BUILD_TYPE=Release`, `CREXX_ENABLE_JIT=ON`, `CREXX_VM_PROFILING=OFF`) across `rxbvm`, `rxtvm --jit`, `rxforge -O2`, and `rxnano` (`.rxnbin` XIP), reporting throughput and RAM figures (`awfy_mandelbrot` `39.04x` speedup under `rxforge -O2 -s` at `84.84 ms`; `.rxnbin` XIP images `184.8–249.6 KiB` executing in `68.4–778.1 KiB` peak heap across 8/9 `rxnano` workloads; virtual `.extends`/`interface` `RESOLVEMETHOD` dispatch `+70..198 ns/send` over direct `CALL`). | done |

## 5. Sequenced Steps (`NRX-STEP-01` – `NRX-STEP-06c`)

- **NRX-STEP-01 (done):** `PLAN.md`, `README.md`, `doc/*.md`, `build.crexx`/`test.crexx`, `nrxrt` heap/signal/array runtime.
- **NRX-STEP-02 (done):** `specs/leveln.rxl`, `llnsymbols`, `llnfront`, `llntypes`, `llngraph`.
- **NRX-STEP-03 (done):** Clean-room `netrexx.lang.*`, `netrexx.unicode.*`, Tier 1 `java.lang.*`, Tier 2 `java.util.*` & `java.io`/`java.nio` slice.
- **NRX-STEP-04 (done):** `llnemit` (AOT RXAS) + `llndynamic` (`rxc-n --run`), OOP/unwind tests & RXAS witnesses.
- **NRX-STEP-05 (done):** In-tree corpus qualification (`passed=37 failed=0` across `rxbvm`, `rxtvm`, AOT, and `--run`), scaling $\alpha = 0.7389 \le 1.15$, and `research/`-absent isolation verification.
- **NRX-STEP-06a (done — approved & verified 28 Dec 2026; covers `NRX-AC-10` / `RFAM-AC-07`; depends on `NRX-STEP-05` & `RFAM-STEP-01..04`):** Landed `N1` (`.extends` + `ISTYPE`/`CHECKTYPE` + `--gc-procs` / `rxforge -O2 -s` dead-override stripping), `N2` (`IADDW..IMULW`/`ISEXT`/`IUSHR` + `>>>` + `rotateLeft`/`rotateRight`), `N3` (`SIGPUSHM..SIGPOPM` `536928766`), `N4` (`RXFLAG_HEAP_HANDLE` + `_rxroots` + `_rxcheckpoint` cyclic `nrxrt._heap` GC), and `N6` (`protect` monitors + cooperative `Thread` over `rxfiber`), updated NetRexx docs/conformance ledger, and qualified `40/40` green ($\alpha = 0.7349$) across `rxbvm`, `rxtvm` (`--no-jit` & `--jit`), `rxlean`, `rxforge -O2 -s`, `rxnano` (`.rxnbin` XIP), and `--run`.
- **NRX-STEP-06b (done — verified 28 Dec 2026; covers `NRX-AC-11` / `RFAM-STEP-05`; depends on `NRX-STEP-06a`):** Executed the isolated profiling-off Release benchmark scorecard (`rxbvm`, `rxtvm --jit`, `rxforge -O2 -s`, `rxnano` XIP) and method-dispatch `ns/send` microbenchmarks alongside `ORX-STEP-06b`.
- **NRX-STEP-06c (deferred — separate Stage 2 gate; covers `NRX-AC-09`):** Phase 2 Hybrid Java Bridge (`llnclassreader.crexx` + `JvmIpcTransport`) & remaining `doc/netrexx-conformance.md` deferrals (`dependent`, `adapter`, `trace var`).
