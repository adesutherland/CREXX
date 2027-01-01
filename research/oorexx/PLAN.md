# Level O (`ooRexx`) Research Compiler, Dynamic Metamodel, Built-in Class Library & Phase 2 RXVM Coordination Plan

**Status:** Stage 1 (`ORX-AC-01..09`), **`ORX-STEP-06a` (`ORX-AC-10` / `RFAM-AC-07` Frontier VM `P1` Concurrency, Exact Roots/Checkpoint GC & Zero-Dirty-Frame `rxforge -O2` Uptake) Complete (`80/80` green)**, & **`ORX-STEP-06b` (`ORX-AC-11` Release benchmark scorecard) Complete** (`RFAM-AC-08` `P2` `ICACHE` / `OOMSG` decision gate presented to Adrian — recommending pure-Rexx local/OVP/fixed-arity lowering ahead of any new ISA opcode).\
**Workstream Root:** `research/oorexx/` (strictly isolated from `research/netrexx/` and production trees).\
**Governing Authorities:** `AGENTS.md`, `research/level-l/compilers/PLAN.md`, `compiler/docs/levelc_unicode_and_streams.md`, `docs/ai-context/CREXX_UNICODE.md`, `agy-compilers` guidance (`d0f087a5`), and `crexx-build-steward` guidance (`bc71b8a5`).

## 1. Scope, Pure-Rexx Invariant & Isolation Contract

- **Pure-Rexx Implementation:** Every compiler pass, metamodel runtime module, built-in class, and build/test driver in `research/oorexx/` is authored 100% in pure Rexx (`options levelb` compiled with `rxc-b -x --no-exe-import` for compiler and kernel modules, plus self-hosted pure-ooRexx `.cls`/`.rex` packages). Zero Python, Node.js, JavaScript, `lemon`, `re2c`, or C/RXPA compiler-pass shims are used.
- **Zero Production / Root CMake Edits:** Root `CMakeLists.txt`, `cmake/`, Stage-0 `tools/bootstrap/crexx_dev_boot.c`, GitHub Actions, and `langtools/compilers/` remain untouched. `research/oorexx/build.crexx` and `research/oorexx/test.crexx` consume an existing built toolchain (`cmake-build-compilers-debug/` by default, overridable via `--toolchain-build <dir>`) and emit all generated `.rxas`, `.rxbin`, and scratch outputs into a private untracked build directory (`<toolchain-build>/research-oorexx/` or `--build-dir <dir>`).
- **UTF-8 Internal / 1-Based UTF-32 Codepoint Surface (`LC-UNICODE` Parity):** `.String` and `.MutableBuffer` store valid UTF-8 internally (`OoRef.scalar`) and expose a 1-based UTF-32 codepoint surface (`"🙂"~length == 1`), while preserving 100% Classic/ooRexx 256-byte binary compatibility via Level C's fixed `U+0000..U+00FF` byte-ordinal bridge (`D2C`, `C2D`, `X2C`, `C2X`, `XRANGE`, `BIT*` raise `SYNTAX 23.1` above `U+00FF`; named `.Stream` files default to `BYTE` ordinals unless opened with `ENCODING <codec>`), Level C's 1-to-1 Latin-1 domain-closed simple case rule for ordinary `~upper`/`~lower`/`PARSE UPPER`, and first-class `.Bytes`, `.MutableBytes`, `.Unicode`, `.Graphemes`, and `.Encoding` classes backed by `bin/rxunicode-core.rxbin` (Unicode 17.0.0).
- **Explicit Conformance Boundaries:** Cooperative multi-activity concurrency (`REPLY`, blocking `GUARD ON/OFF WHEN`, `Object~start`/`Message~start`, `.Alarm`, `.Ticker`) is now implemented over `rxfiber` (`ORX-STEP-06a` / `ORX-AC-10`); remaining deferred items — custom user `METACLASS` subclasses, computed `Directory~setMethod` hooks, and new Stage 2 UCD tables (`Titlecase`, `WordSegments`, `Scripts`, `DisplayWidth`) — fail closed cleanly and are recorded in `doc/oorexx-conformance.md`.
- **Clean-Room Standard Library:** All metamodel and built-in classes (`Object`..`Stream`..`DateTime`) are original clean-room pure-Rexx implementations authored from ANSI X3.274 and public ooRexx 5.x specifications (zero copied CPL-1.0 upstream code).

## 2. Directory Layout

```text
research/oorexx/
  PLAN.md
  README.md
  build.crexx
  test.crexx
  doc/
    oorexx-syntax.md
    oorexx-metamodel.md
    oorexx-stdlib.md
    oorexx-conformance.md
    rxvm-phase2-coordination.md
  specs/
    levelo.rxl
  compiler/
  runtime/
  stdlib/
  examples/
  tests/
    fixtures/
    witnesses/
```

## 3. Stable Acceptance Criteria (`ORX-AC-01` – `ORX-AC-11`)

| Criterion | Observable Pass Condition & Check | Status |
| --- | --- | --- |
| **ORX-AC-01** | `build.crexx` and `test.crexx` build and pass with Node.js, Python, and external `rexx` (ooRexx) absent; root CMake, Stage 0, `check_source_hygiene.crexx`, and `research/`-absent builds remain unchanged; zero generated files tracked in Git. | done |
| **ORX-AC-02** | `README.md`, `doc/oorexx-syntax.md`, `doc/oorexx-metamodel.md`, `doc/oorexx-stdlib.md`, `doc/oorexx-conformance.md`, and `doc/rxvm-phase2-coordination.md` complete and accurate. | done |
| **ORX-AC-03** | Hybrid `OoRef` (`slot==0` unboxed `.String`/number zero-heap fast path + `slot>0` `OoHeap` mark-sweep GC + `UNINIT`), `.Class` (`METACLASS Class`) bootstrap, COW `OoBehaviour`, mixin MRO, 2-way PIC, visibility (`PUBLIC`/`PACKAGE`/`PRIVATE`), `:super`, `UNKNOWN`, and `NOSTRING` pass on `rxbvm` & `rxtvm`. | done |
| **ORX-AC-04** | `levelo.rxl` + `llofrontend` + `llograph` parse and validate prologs, all 9 directives (`::OPTIONS`..`::ANNOTATE`), forward `::CLASS` topology, cycle-safe `::REQUIRES` with `NAMESPACE`, compound assignments, message/bracket lvalues, and distinct `'||'` vs `' '` operator messages with located diagnostics. | done |
| **ORX-AC-05** | Per-defining-class `EXPOSE` & `USE LOCAL` OVP encapsulation, `USE [STRICT] ARG` + `>var` (`VariableReference`), `FORWARD`, `RAISE`, `DO/LOOP OVER` & `DO WITH INDEX ITEM OVER`, `SELECT CASE`, `PARSE LOWER`/`CASELESS`, `DIGITS 9` default, and `SIGNAL`/`CALL ON` + `CONDITION('O')` pass positive/negative tests. | done |
| **ORX-AC-06** | Identical programs pass under direct IR execution (`llorexx` / `rxc-o --run` over `llirexecute`) and AOT compilation (`rxc-o` -> `rxbvm`/`rxtvm` & `rxforge`); same-frontend `INTERPRET`, `Method~new`, `Routine~new`, and `Package~new` interoperate across compiled <-> dynamic calls. | done |
| **ORX-AC-07** | Tier 1 (`Object`..`String`..`MutableBuffer`..`Stem`), Unicode/Byte classes (`.Unicode`, `.Graphemes`, `.Bytes`/`.MutableBytes`, `.Encoding`), Tier 2 collections (`Collection` mixins, `Array` 1-D/multi-D sparse..`Properties`), and Tier 3 (`Comparable`/`Comparator`s, `DateTime`/`TimeSpan`, `Stream`/`File`, `Monitor`, `Message~send`, `RexxInfo`, `RexxQueue`, `Validate`) pass conformance suites. | done |
| **ORX-AC-08** | All 10 unmodified benchmarks in `tests/benchmarks/cross-runtime/oorexx/*.rex`, `rexxcps_2_2.rex`, and `lifecycle_probe.rex` (`12/12`) compile and pass on `rxbvm`, `rxtvm`, and `rxforge`; handwritten RXAS witnesses and `work_scaling_16_256` ($\alpha = 0.9805 \le 1.15$) pass. | done |
| **ORX-AC-09** | Phase 2 RXVM fiber (`rxfiber`) & `OOMSG` PIC design proposal documented in `doc/rxvm-phase2-coordination.md` (and `RFAM-R1` `P0` landed separately by `crexx-rxvm-infra` / `agy-compilers` in `interpreter/ROADMAP.md` §7). | done |
| **ORX-AC-10** | **`RFAM-R1` `P1` Concurrency, Exact Roots/Checkpoint GC, & Zero-Dirty-Frame `rxforge -O2` Uptake (`RFAM-AC-07`):** (`O1`) Lift `ORX-CONF-02` over cooperative `rxfiber` (`FIBERFORK` `RRIR`/`RRPR`, `FIBERPARK`, `FIBERYIELD`) with per-fiber `OoEnv` activation state: `REPLY [expr]` early return + detached child activity (with proper error rejection for `REPLY` outside a method / duplicate `REPLY`), `Object~start`/`startWith` & `Message~start`/`result`, per-OVP re-entrant `GUARDED` locking, `GUARD ON`/`OFF`, `GUARD ON/OFF WHEN expr` waking on exposed OVP variable writes (`waiter_count > 0` -> `FIBERYIELD`), `.Alarm` & `.Ticker` timed `FIBERPARK` + `cancel`, and catchable deadlock detection; (`O2`) tag heap-backed `OoRef` handles (`slot > 0`) with `RXFLAG_HEAP_HANDLE` (`0x00800000`), arm `_rxcheckpoint.arm(...)` on `OoHeap` allocation threshold / `UNINIT` queue, eliminate per-clause `allocsSinceGc() >= 2048` polling and per-send `_temp_roots` push/pop traffic, and verify cycle GC + `UNINIT` across active, forged, and parked-fiber frames; (`O3`) eliminate `llo_active_env() -> reference .OoEnv` leaf-frame dirtying (`RXVM_FRAME_REFERENCE_DIRTY`) and default `rxc-o --forge` to `-O2` (`--forge-opt` override). Verified across `llorexx`, `rxc-o` (`rxbvm`, `rxtvm`, `--jit`, `rxlean`), and standalone `rxforge -O2`. | done |
| **ORX-AC-11** | **Profiling-Off Release Benchmark Scorecard & `P2` `ICACHE` Decision Gate (`RFAM-AC-08` / `RFAM-STEP-05`):** Execute the profiling-off Release benchmark panel (`awfy_*` + `rexxcps_2_2.rex`) on an isolated clean `HEAD` Release build (`CMAKE_BUILD_TYPE=Release`, `CREXX_ENABLE_JIT=ON`, `CREXX_VM_PROFILING=OFF`) across `rxbvm`, `rxtvm --jit`, `rxforge -O2`, and static-linked `rxnano` (`.rxnbin` XIP), report measured timings/dispatch costs (`rexxcps_2_2`: `35,683` CPS `rxbvm`, `44,418` CPS `rxtvm --jit`, `38,953` CPS `rxforge -O0` -> **`54,185` CPS `rxforge -O2` `+39.1%`**; 2-class polymorphic PIC delta `+495 ns` / `+0.75%` out of `65,846 ns/send`), and stop for Adrian's `P2` `ICACHE` / `ASYNC_WAITABLE` verdict before any `interpreter/` ISA addition (`RFAM-AC-08` remains open for Adrian's verdict). | done |

## 4. Sequenced Steps (`ORX-STEP-01` – `ORX-STEP-06b`)

**RXBIN 009 packaging check for ORX-AC-01 and ORX-AC-06.** Link the
staged Level C `RexxValue` member used by `llobifs` into the Level O runtime
and the equivalent fallback object list exactly once. Verify the existing
test driver and compiled examples without a loose `RexxValue.rxbin` beside
the VM. Keep this dependency inside the research build.

- **ORX-STEP-01 (done):** `PLAN.md`, `README.md`, `doc/*.md`, `build.crexx`/`test.crexx`, `OoRef`/`OoHeap`/`OoBehaviour`/PIC kernel.
- **ORX-STEP-02 (done):** `specs/levelo.rxl`, `lloparse`, `llofrontend`, `llograph`, `llodynamic` (`llorexx` + `INTERPRET`/`Method~new`/`Routine~new`/`::REQUIRES`).
- **ORX-STEP-03 (done):** Clean-room Tier 1 + `.Unicode`/`.Graphemes`/`.Bytes`/`.Encoding`, Tier 2 collections, and Tier 3 built-in classes (+ self-hosted `stdlib/json.cls`).
- **ORX-STEP-04 (done):** `lloemit` (`rxc-o` AOT RXAS), handwritten RXAS witness review, 5-way AOT <-> `llorexx` <-> `rxforge` parity, scaling $\alpha = 0.9805 \le 1.15$.
- **ORX-STEP-05 (done):** In-tree `oorexx/*.rex` corpus qualification (`12/12` benchmarks + `21/21` fixtures/examples across Suites 1–7, `failures=0`) & `research/`-absent isolation verification.
- **ORX-STEP-06a (done — approved 28 Dec 2026; covers `ORX-AC-10` / `RFAM-AC-07`; depends on `ORX-STEP-05` & `RFAM-STEP-01..04`):** Landed `O1` (multi-activity `REPLY`, `~start`, `GUARD WHEN`, `.Alarm`/`.Ticker` over `rxfiber`), `O2` (`RXFLAG_HEAP_HANDLE` + `_rxroots` + `_rxcheckpoint` `OoHeap` GC & `UNINIT`), and `O3` (zero-`refmake` runtime/stdlib eliminating `RXVM_FRAME_REFERENCE_DIRTY` leaf frames + `rxforge -O2`), updated ooRexx docs/conformance ledger, and qualified across `llorexx`, `rxc-o` (`rxbvm`, `rxtvm` `--no-jit` & `--jit`, `rxlean`), and `rxforge -O2`.
- **ORX-STEP-06b (done — verified 28 Dec 2026; covers `ORX-AC-11` / `RFAM-STEP-05`; awaits Adrian's `RFAM-AC-08` `P2` verdict):** Executed the isolated profiling-off Release benchmark scorecard (`awfy_*` + `rexxcps_2_2.rex` + `micro_oorx_dispatch.rex` across `rxbvm`, `rxtvm --jit`, `rxforge -O2`, and freestanding `rxnano` XIP) and delivered the empirical `P2` `ICACHE` (`OOMSG`) recommendation (pure-Rexx local-register, integer-OVP, and fixed-arity `llo_send_0..2` lowering instead of new `RXAS 1.0` ISA opcodes).
