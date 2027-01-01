# Level O (`ooRexx`) Conformance Ledger & Intentional Differences

This ledger documents every intentional difference, fail-closed boundary, and permanent architectural exclusion between Level O (`research/oorexx/`) and upstream Open Object Rexx 5.x.

Under [`AGENTS.md`](../../../AGENTS.md) and [`PLAN.md`](../PLAN.md), Level O never silently fakes unsupported behaviour, truncates Unicode codepoints, or introduces hidden C/C++ shims. Every deferred capability fails closed with a deterministic, located diagnostic and an explicit decision option for Adrian's review.

---

## 1. Summary Conformance Matrix

| ID | Surface / Feature | Upstream ooRexx 5.x | Level O Behaviour & Exact Diagnostic | Disposition |
| --- | --- | --- | --- | --- |
| **ORX-CONF-01** | `.String` encoding, indexing, casing & file I/O | Byte-oriented 8-bit `.String` (`'🙂'~length == 4` in UTF-8); raw byte `C2X`; raw byte file streams | `LC-UNICODE` UTF-8 internal / **1-based UTF-32 codepoint** `.String` (`'🙂'~length == 1`); `U+0000..U+00FF` byte-ordinal bridge (`SYNTAX 23.1` above `U+00FF`, e.g., `'🙂'~c2x`); 1-to-1 Latin-1 domain-closed `~upper`/`~lower`; explicit `.Unicode`/`.Graphemes`/`.Bytes`/`.Encoding` & `.Stream` `ENCODING UTF-8` | **Intentional cREXX contract** (`LC-UNICODE` parity) |
| **ORX-CONF-02** | Multi-activity concurrency (`REPLY`, `GUARD ON/OFF [WHEN expr]`, `Object~start`, `Message~start`, `.Alarm`, `.Ticker`) | Preemptive OS threads (`Activity`) sharing one mutable object heap with per-OVP kernel mutexes/condvars | **Supported via cooperative `rxfiber` (`ORX-STEP-06a` / `RFAM-R1` `P1`):** per-fiber `OoActivity` stacks inside one shared-nothing `rxvm_context`, `REPLY [expr]` (`SYNTAX 99.900` outside method / in internal `CALL` / duplicate `REPLY` / post-`REPLY` `RETURN expr`), per-OVP re-entrant `GUARDED` locks, `GUARD ON/OFF WHEN expr` woken by simple & exposed-stem OVP writes, `Object~start`/`startWith`, `Message~start`/`wait`/`result`/`errorCondition`, `.Alarm`, `.Ticker`, `.RexxContext~thread`, and catchable **`SYNTAX 98.900`** on all-activity deadlock | **Implemented (`ORX-AC-10`)** (cooperative intra-context fibers vs OS threads; see §2.2) |
| **ORX-CONF-03** | Custom user `METACLASS` subclasses | Arbitrary user `::CLASS M SUBCLASS Class` installed via `METACLASS M` | Built-in `METACLASS Class`, class methods, `Class~enhanced`, and `Object~setMethod` supported; user subclasses of `.Class` as `METACLASS` fail closed (`ORX-E-META-001` / `SYNTAX 98.900`) | **Stage 2 deferral** |
| **ORX-CONF-04** | Computed `Directory~setMethod` / `unsetMethod` entry hooks | Attaches per-key `.Method` objects invoked dynamically on `dir[key]` reads | `.Object~setMethod`, `.Directory~unknown` (`dir~key`), and `.StringTable` supported; `Directory~setMethod` raises `SYNTAX 98.900` / `93.900` (`ORX-E-DIR-001`) | **Stage 2 review** |
| **ORX-CONF-05** | Extended UCD property tables (`Titlecase`, `WordSegments`, `Scripts`, `DisplayWidth`) | N/A in upstream ooRexx 5.0 (cREXX Unicode roadmap surface) | Consumes existing `rxunicode-core.rxbin` (Unicode 17.0.0 NFC/NFD/NFKC/NFKD, full upper/lower, casefold, UAX #29 graphemes, 11 codecs); unshipped tables raise `SYNTAX 93.900` (`ORX-E-UNI-001`) | **Stage 2 deferral** (coordinated with `tools/unicode/`) |
| **ORX-CONF-06** | `EXTERNAL` native library declarations (`::ROUTINE` / `::METHOD ... EXTERNAL`) | Loads C/C++ shared libraries via `oorexxapi.h` / `RexxRegisterFunctionDll` | Pure-Rexx `rxmath` shim (`RxCalcSqrt`/`sqrt`, `RxCalcPower`, `RxCalcPi`) built in (`llobifs.crexx`); unimplemented `rxmath` entry points raise `SYNTAX 43.1`; other `EXTERNAL "LIBRARY ..."` targets fail closed (`ORX-E-EXT-001` / `SYNTAX 98.903`) | **Stage 2 typed cREXX bridge option** (`oorexxapi.h` permanently excluded) |
| **ORX-CONF-07** | Legacy C++ `oorexxapi.h`, Windows COM/OLE/`WindowsRegistry`, external `rxapi` daemon | Supported on native upstream builds via C++ ABI & system daemon | `.RexxQueue` operates cleanly in-process; C++ `oorexxapi.h`, COM/OLE, and `rxapi` IPC daemon are excluded | **Permanent exclusion** |

---

## 2. Detailed Specifications, Diagnostics & Stage 2 Options

### 2.1 `ORX-CONF-01` — UTF-32 `.String`, `U+0000..U+00FF` Byte-Ordinal Bridge & Explicit Stream `ENCODING`

#### Difference from Upstream ooRexx 5.x
Upstream ooRexx 5.x predates first-class Unicode strings: its `.String` and `.MutableBuffer` treat text as raw 8-bit octets. Under a UTF-8 locale in upstream ooRexx:
- `'🙂'~length` returns `4` (UTF-8 byte length) instead of `1` character;
- `'café'~substr(4, 1)` returns an invalid half-character lead byte `'C3'x`;
- `'🙂'~c2x` returns `'F09F9982'` by leaking the ambient UTF-8 representation.

#### Level O Stage 1 Contract (`LC-UNICODE` Parity)
Level O aligns completely with cREXX's approved [Level C Unicode and stream contract](../../../compiler/docs/levelc_unicode_and_streams.md):
1. **1-Based UTF-32 Codepoint Surface:** `.String` and `.MutableBuffer` store valid UTF-8 internally (`OoRef.scalar`) and index strictly by 1-based Unicode scalar values (`'🙂'~length == 1`, `'café'[4] == 'é'`). Equality (`=`, `==`) and concatenation (`||`, `' '`) preserve exact codepoint sequences without implicit NFC normalization.
2. **256-Byte Classic Binary Compatibility (`U+0000..U+00FF`):** Codepoints `U+0000..U+00FF` map 1-to-1 to byte ordinals `00`..`FF` (including embedded `NUL` `U+0000`), each occupying length `1`. All binary workloads (`base64_roundtrip.rex`, `base64_roundtrip_v2.rex`, `awfy_richards.rex` `bitxor(d2c(...))`, hex literals `'00ff'x`) execute identically to upstream ooRexx!
3. **Strict Error Above `U+00FF` (`SYNTAX 23.1`):** Calling byte-only operations (`C2X`, `C2D`, `D2C` single-byte overflow, `BITAND`, `BITOR`, `BITXOR`, `XRANGE`) on any `.String` containing a scalar `> U+00FF` raises **`SYNTAX 23.1`** (`Invalid data string: character codepoint exceeds U+00FF byte-ordinal range; use ~encode('UTF-8') or .Bytes`).
4. **Ordinary Casing vs Full Unicode Casing:** `~upper`, `~lower`, `UPPER()`, `LOWER()`, and `PARSE UPPER`/`LOWER` preserve 1-to-1 scalar counts and close `U+0000..U+00FF` into Latin-1 (`'µ'~upper == 'µ'`, `'ÿ'~upper == 'ÿ'`, `'ß'~upper == 'ß'`, while `'Ÿ'~lower == 'ÿ'`). Multi-scalar Unicode 17.0.0 mappings live on `.Unicode~toUppercase` / `str~toFullUpper` (`'ß'~toFullUpper == 'SS'`).
5. **Named File Streams vs Explicit `ENCODING`:** Named `.Stream` files default to `BYTE` (`00..FF` ordinals) so binary callers like `awfy_json.rex` (`charin(fixturePath, 1, chars(fixturePath))` on ASCII/UTF-8 bytes or binary files) preserve exact byte counts, while text callers open UTF-8 or legacy codepage files explicitly with `s~open('READ ENCODING UTF-8')` or `ENCODING Windows-1252`.

---

### 2.2 `ORX-CONF-02` — Cooperative `rxfiber` Multi-Activity Concurrency (`ORX-STEP-06a` / `RFAM-R1` `P1`)

#### Architecture & 5-Way Parity
To reconcile ooRexx shared-object concurrency with cREXX's non-negotiable single-owner `rxvm_context` invariant ([`CREXX_CONCURRENCY.md`](../../../docs/ai-context/CREXX_CONCURRENCY.md)), `ORX-STEP-06a` implements ooRexx activities as **cooperative intra-execution VM fibers (`rxfiber`: `FIBERFORK RRPR`, `FIBERPARK`, `FIBERYIELD`)** sharing `_heap` and `_behav` within one `rxvm_context` on one OS thread:
- **Supported Concurrency Surface (identical across `llorexx`, `rxbvm`, `rxtvm` `--no-jit` & `--jit`, `rxlean`, and `rxforge -O2`):**
  - **`REPLY [expr]`:** Methods containing `REPLY` or `INTERPRET` (`_may_reply = 1`) run in a child `OoActivity` fiber borrowing the caller's OVP lock authority pre-`REPLY`. Executing `REPLY [expr]` transfers any held OVP guard lock cleanly to the child activity, delivers `expr` to the caller via `OoReplyBox`, and continues the post-`REPLY` method body asynchronously. Methods with `_may_reply = 0` execute inline in `llo_send` with zero fiber allocation overhead.
  - **Context & Duplicate `REPLY` Validation (`SYNTAX 99.900`):** `REPLY` in a package prolog or `::ROUTINE` / `.Routine~new` fails closed at compile time (`SYNTAX 99.900`). At runtime, `REPLY` outside a method, inside an internal `CALL` subroutine, a duplicate `REPLY` in the same method activation, or `RETURN expr` returning a value after `REPLY` raises **`SYNTAX 99.900`**.
  - **Per-OVP Re-Entrant `GUARDED` Locks & `GUARD ON | OFF [WHEN expr]`:** Every `(slot, defining_class_id)` OVP owns a re-entrant `(owner_act_id, lock_depth)` lock and condition `mutation_epoch`. `GUARD ON/OFF WHEN expr` lowers to a multi-block IR wait loop that acquires the OVP guard, evaluates `expr`, releases full re-entrant depth while parking on the OVP's wake tag, and automatically wakes when another activity mutates a simple exposed variable or exposed `.Stem` in that OVP.
  - **`Object~start` / `startWith`, `.Message` (`start`, `startWith`, `wait`, `result`, `completed`, `hasResult`, `hasError`, `errorCondition`), `.Alarm`, `.Ticker`, & `.RexxContext~thread`:** Asynchronous messages execute on dedicated `OoActivity` fibers; `Message~result` parks while running and re-raises any captured condition in the reader activity; `.Alarm~cancel` and `.Ticker~cancel` mark `cancelled = 1` and immediately wake their timer fiber so program exit is never delayed.

#### Intentional Differences from Upstream OS-Thread `Activity`
1. **Cooperative Scheduling vs Preemptive OS Threads:** Activities interleave deterministically at `REPLY`, `FIBERPARK` (`GUARD` contention, `GUARD WHEN`, `Message~wait`/`result`, `.Alarm`/`.Ticker` sleeps), OVP wake yields, and every 64 clauses (`llo_exec_line`) whenever `_live_extra_fibers > 0` (`0` overhead when single-fiber). Blocking native C file I/O does not preempt sibling fibers; multi-core CPU parallelism remains the province of cREXX `CHAN*` `ChannelValue` workers.
2. **Deterministic Deadlock Detection (`SYNTAX 98.900`):** When all fibers are blocked with no pending timer deadlines (for example, single-fiber `guard on when 0` or a cyclic `Message~result` wait), `rxfiber` raises a catchable **`SYNTAX 98.900`** (`Deadlock detected: all activities are blocked`) rather than hanging the process indefinitely.
3. **`CLOCK`-less `rxlean` Fallback:** On minimal freestanding `rxlean` builds that omit the `CLOCK` capability, timed `FIBERPARK` catches `NOT_IMPLEMENTED` and degrades gracefully to cooperative `FIBERYIELD`.

---

### 2.3 `ORX-CONF-03` — Custom User `METACLASS` Subclasses

#### Stage 1 Boundary & Diagnostic
- Standard `::CLASS Foo METACLASS Class` (and implicit default `METACLASS Class`), `::METHOD m CLASS`, `::ATTRIBUTE a CLASS`, `Class~enhanced`, and `Object~setMethod` are **fully supported**.
- Declaring a user subclass of `.Class` (`::CLASS MyMeta SUBCLASS Class`) or referencing a non-`.Class` user metaclass in `::CLASS Foo METACLASS MyMeta` fails closed with:
  ```text
  Error 98.900 [ORX-E-META-001] at <file>:<line>:<col>: Custom user METACLASS subclasses are deferred to Stage 2
  ```

#### Rationale & Stage 2 Option
Restricting class objects' metaclass to `.Class` (plus singleton class methods via COW `BEHAV_CLASS_INST` clones) keeps Stage 1 `Class~new` allocation and Phase 4 directive bootstrap minimal. In Stage 2, `.Class` heap slots already carry standard `ovp_head[slot]` chains, so user metaclasses can be enabled by allowing `SUBCLASS Class` and routing `Class~subclass` / `Class~mixinClass` through `metaClass~new(id)`.

---

### 2.4 `ORX-CONF-04` — Computed `Directory~setMethod` Hooks

#### Stage 1 Boundary & Diagnostic
Upstream ooRexx's legacy `.Directory` permits `dir~setMethod('KEY', methodObj)` so reading `dir['KEY']` executes `methodObj` on `dir` (a feature upstream ooRexx 5.0 itself omitted from `.StringTable` due to lookup overhead).
- Level O supports `Object~setMethod` (instance-level singleton methods via COW `OoBehaviour`), `Directory~unknown` (`dir~key` / `dir~key = val`), and full `.Directory`/`.StringTable` collections.
- Calling `dir~setMethod(...)` or `dir~unsetMethod(...)` on a `.Directory` raises catchable **`SYNTAX 93.900`**:
  ```text
  Error 93.900 [ORX-E-DIR-001]: Computed Directory~setMethod entry hooks are not supported in Stage 1; use Object~setMethod or a subclass
  ```

#### Stage 2 Option
If real-world ooRexx packages require per-key computed `.Directory` entries, add an optional sparse `method_entries` side-map pointer on `PK_MAP` payloads allocated lazily only when `Directory~setMethod` is called (keeping normal `.Directory` and `.StringTable` lookups zero-overhead).

---

### 2.5 `ORX-CONF-05` — Stage 2 UCD Property Tables (`Titlecase`, `WordSegments`, `Scripts`, `DisplayWidth`)

#### Stage 1 Boundary & Diagnostic
To preserve `ORX-AC-01` (zero edits to root `CMakeLists.txt` or `tools/unicode/`), Stage 1 links only the existing qualified `bin/rxunicode-core.rxbin` (Unicode 17.0.0 normalization, full upper/lower, casefolding, UAX #29 graphemes, and 11 codecs). Calling `.Unicode~toTitlecase`, `.Unicode~wordSegments`, `.Unicode~script`, or `.Unicode~displayWidth` raises **`SYNTAX 93.900` (`ORX-E-UNI-001`)**.

#### Stage 2 Option
Coordinate with the `rxunicode` owner (`tools/unicode/`) to promote shared UAX #29 word-break, UAX #24 script, `EastAsianWidth`, and `Titlecase_Mapping` binary constant images into `rxunicode-core` for simultaneous Level G, Level C, Level N, and Level O consumption.

---

### 2.6 `ORX-CONF-06` & `ORX-CONF-07` — `EXTERNAL` Declarations & Permanent C++/Platform Exclusions

1. **Built-in Pure-Rexx `rxmath` Compatibility (`stdlib/llobifs.crexx`):** `::ROUTINE sqrt PUBLIC EXTERNAL "LIBRARY rxmath RxCalcSqrt"` (as used in `tests/benchmarks/cross-runtime/oorexx/awfy_nbody.rex`) and `::REQUIRES 'rxmath' LIBRARY` resolve transparently to Level O's pure-Rexx `NUMERIC DIGITS`-aware implementations of **`RxCalcSqrt` (and `sqrt`), `RxCalcPower`, and `RxCalcPi`**. Calling an unimplemented `rxmath` routine name raises **`SYNTAX 43.1`**.
2. **Other `EXTERNAL` Native Libraries (`ORX-E-EXT-001`):** Unrecognized `EXTERNAL "LIBRARY <lib> ..."` declarations raise **`SYNTAX 98.903`** (`[ORX-E-EXT-001]: Unable to load external native library '<lib>'; C++ oorexxapi.h ABI is permanently excluded`). Stage 2 may admit an explicit `EXTERNAL "CREXX <module> <proc>"` bridge over typed `rxcontract` metadata for pure-Rexx Level B/G or vetted RXPA V2 services.
3. **Permanent Exclusions:**
   - **C/C++ `oorexxapi.h` & classic `rexxsaa.h` binary plugin ABIs:** Incompatible with RXVM register safety, `rxforge`, `rxlean`/WebAssembly, and pure-Rexx self-hosting (cREXX provides its own host `crexxsaa` and typed RXPA V2 interfaces).
   - **Windows-specific `OLEObject`, `WindowsRegistry`, `WindowsEventLog`, `WindowsManager`:** Out of scope for portable cross-platform RXVM research/Release-1 core.
   - **External `rxapi` background system daemon:** `.RexxQueue` (`PUSH`, `QUEUE`, `PULL`, named session queues) runs deterministically in-process without spawning persistent background daemons or opening local IPC ports.

---

## 3. Conformance Fixture Oracle Convention (`tests/fixtures/`)

Independently authored conformance fixtures live in `research/oorexx/tests/fixtures/`:
- **Positive fixtures (`01_*.rex` .. `15_*.rex`, `17_concurrency_rxfiber.rex`, plus companion `pkg_*.cls`):** Must exit with status `0` and produce stdout matching `<basename>.expected` line-for-line under both direct IR execution (`llorexx` / `rxc-o --run`) and AOT compilation (`rxc-o` on `rxbvm`, `rxtvm`, and `rxforge -O2`). Runtime error contracts (`SYNTAX 23.1`, `SYNTAX 7.3`, `SYNTAX 97.2`, `NOSTRING`, `USE STRICT ARG` violations, duplicate/subroutine/post-`REPLY` `SYNTAX 99.900`, and `Routine~new` `REPLY` rejection) are trapped via `SIGNAL ON` / `CALL ON` and asserted deterministically in stdout.
- **Negative static compile/validation fixtures (`*_neg_*.rex`, e.g., `16_neg_stage1_reply.rex`):** Carry `/* EXPECT: COMPILE_ERROR <code> <token> */` on line 1 and `<basename>.expected` naming the required error code and diagnostic keyword (`ERROR 99.900: REPLY instruction is valid only inside a method`). Both `llorexx` and `rxc-o` must reject the unit with a non-zero exit code and emit a located diagnostic matching the expected code/keyword without crashing.
