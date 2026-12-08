# RXAS 1.0 Architecture & RXVM Execution Roadmap

Status: active Release 1.0 execution architecture and ISA rationalization plan
on `develop`, established 2026-12-07; target horizon Release 1.0 (`2027-05-01`).

Authority split:

- [`../docs/ROADMAP.md`](../docs/ROADMAP.md) owns project-wide portfolio
  ordering and release milestones;
- [`../performance/ROADMAP.md`](../performance/ROADMAP.md) owns benchmark
  governance, measured scorecards, and evidence-gated performance closeout;
- [`../docs/ai-context/RXVM_INTERPRETER.md`](../docs/ai-context/RXVM_INTERPRETER.md)
  documents the currently implemented VM runtime contracts;
- this file owns the pre-Release-1 **`RXAS 1.0` / `RXBIN 1.0` Instruction Set
  Architecture cleanup**, the **multi-engine runtime lineup** (**RXVM Frontier**,
  **`rxforge`**, **`rxlean`**, and **WebAssembly**), and the **Release 1.0 VM
  performance & decimal hardware roadmap**.

## Pre-Release-1 Clean-Slate Mandate

Until Release 1.0 is tagged, cREXX carries **no external bytecode (`RXBIN`) or
opcode-numbering backwards-compatibility obligation**. Once Release 1.0 ships,
`RXAS 1.0` and `RXBIN 1.0` become durable binary contracts. Sparse, redundant,
or single-interpreter-coupled opcodes in
[`../binutils/include/rxops.h`](../binutils/include/rxops.h) must be
rationalized before the Beta 5 platform freeze (`2027-01-31`) so every engine
targets one coherent architecture.

---

## 1. Architectural Lineup: One `RXAS 1.0` ISA, Three Core Engines + WASM

**RXAS 1.0** is a formal register-based virtual Instruction Set Architecture
partitioned into a mandatory **Core Profile** plus explicit **Capability
Profiles** declared in the `RXBIN 1.0` module header (`CAP_DECIMAL`,
`CAP_UTF8`, `CAP_FS_IO`, `CAP_NET_TLS`, `CAP_CONCURRENCY`, `CAP_REFLECTION`).

```
Compilers & Frontends (rxc B/C/G, rxlang Level L, rexxscript1)
                              │
                              ▼
             RXAS 1.0 ISA  /  RXBIN 1.0 Image
        ┌─────────────────────┼─────────────────────┐
        ▼                     ▼                     ▼
1. RXVM Frontier         2. rxforge            3. rxlean
(rxtvm / rxbvm + --jit)  (Native AOT Forge)    (Minimal-Footprint VM)
                              │                     │
                 ┌────────────┴───────┐    ┌────────┴─────────────┐
                 ▼                    ▼    ▼                      ▼
         .rxnative Sidecars     4b. WASM  VM/370 CMS, MVS/TSO,   4a. WASM
         & Native Binaries      Compiled  z/OS & Tiny Mobile/IoT Dynamic VM
                                (wasm32)                         (UTF8+INT64)
```

| # | Engine | Binary / Target Name | Primary Design Goal | Execution Model & Scope |
| :-: | :--- | :--- | :--- | :--- |
| **1** | **RXVM Frontier** | `rxvm` (`rxtvm` / `rxbvm`, `--jit`) | Maximum runtime throughput and full platform capability on desktop, server, and AI/UI hosts. | Direct-threaded (`rxtvm`) and switch (`rxbvm`) dispatch, load-time private superinstruction fusion (`execution_image`), polymorphic inline caches, frame reaper (`VM-RETAIN-01`), OS worker concurrency (`DO PARALLEL` / channels), TLS sockets, and live background LLVM ORC `--jit`. |
| **2** | **`rxforge`** (*cREXX Native Forge*) | `rxforge` (`crexx --forge` / `--aot`) | Maximum ahead-of-time compiled machine-code speed and zero-LLVM deployment. | Build-time native compiler sharing RXAS-to-SSA lowering and purity/type proofs with Frontier `--jit`. Emits **(a)** `.rxnative` PIC shared libraries/DLLs auto-loaded by Frontier, **(b)** standalone native executables linked directly against zero-LLVM `librxvml` (superseding interpreter-wrapped `rxcpack` for compiled binaries), and **(c)** compiled `wasm32` modules. |
| **3** | **`rxlean`** (*cREXX Lean VM*) | `rxlean` / `librxlean` (evolves [`../ports/single-threaded/`](../ports/single-threaded/README.md) + `PORT-C89`) | Bare-minimum code and RAM footprint at the cost of raw throughput, targeting **VM/370 CMS**, MVS/TSO, z/OS batch, PDOS, microcontrollers, and tiny mobile/IoT hosts. | `-Os` non-inlined switch loop over the compacted Core ISA (fitting S/370 `IFOX00` ESD and literal-pool limits); zero OS threads, atomics, JIT, reaper, or sockets; configurable 4 KiB micro-slab or direct `malloc`; optional `NUTF8` byte-string / 7-page ASCII-EBCDIC codec; optional compact `value` layout; hardware Packed BCD on S/360–S/370. |
| **4** | **WebAssembly** | **4a:** `rxlean` (`UTF8=ON, INT64=ON`)<br>**4b:** `rxforge --target=wasm32` | Browser UI, THE Worker hosts, playgrounds, and edge sandboxes ([`../ports/ui-web-wasm/`](../ports/ui-web-wasm/CMakeLists.txt)). | **Not a fourth VM codebase.** Browsers prohibit inner native JIT `mmap(PROT_EXEC)` inside WASM linear memory. Dynamic/interactive execution uses **`rxlean`** configured with UTF-8 + 64-bit `i64`/`f64` (`< 300 KB` `.wasm`); maximum-throughput WASM uses **`rxforge --target=wasm32`** so the browser's V8/SpiderMonkey/JSC engine JIT-compiles structured `.wasm` functions directly to host silicon. |

---

## 2. Workstream 1 — `RXAS 1.0` Instruction Set & Metadata Rationalization (`ISA-1.0`)

Current [`../binutils/include/rxops.h`](../binutils/include/rxops.h) spans 682
slots (`0..681`), including 72 `RESERVED_*` tombstones, ~37 compound
superinstructions, redundant status-flag/prover variants, and research-only
hidden-execution metadata directives. Before Beta 5 freezes the Release 1
platform baseline, `RXAS 1.0` enforces the **Handwritten-Assembly &
Three-Engine Design Rule**:

- **No hidden execution in metadata:** Every runtime action (calls, unwinding,
  aliasing, numeric restoration, reference expiry) must be expressed in visible
  RXAS instructions—never in hidden metadata unwind/aliasing side-tables.
- **Human-authorable directives & essential ABI metadata only:** `RXBIN 1.0`
  metadata covers exported module/class/interface/callable/provider signatures,
  constant/jump tables (`.const`, `.jtable`/`.jcase`), and optional strippable
  debug/source mappings (including a human-writable `.line` shorthand).
- **One clean instruction per real runtime duty, with readable mnemonics:**
  Pure dispatch fusions belong privately inside Frontier's load-time
  `execution_image`, never in the public ISA, `rxlean`, or `rxforge`.

Concrete `ISA-1.0` steps approved on 2026-12-07:

1. **Retire Metadata Cheats & Human-Hostile Directives (`ISA-1.0-STEP01`):**
   - Retire the research-only hidden-execution/inliner directives and `RXBIN`
     records (`.inlineexit`, `.inlineregion`, `.inlinerange`,
     `.inlinedprivate`, `.inlineframe`, `.inlinemap`, and
     `.entry=program-default`), which have zero production `rxc` emissions and
     force hidden unwind/suffix-aliasing machinery onto every VM.
   - Replace the 80-byte raw hex placeholder `.meta "sym" = ".task1" 0x00...`
     with a clean human-writable `.task` directive where `rxas` allocates the
     linker binding slot automatically.
   - Keep `META_INLINE` compiler-AST templates strictly optional/strippable
     outside VM runtime pools, and add a simple `.line <num> ["file"]` assembly
     shorthand alongside optional compiler `.srcstep`/`.traceevent` debug rows.
2. **Purge Tombstones, Dead Opcodes, 0-Based Attribute Duplicates, & 34 Compound Big Instructions (`ISA-1.0-STEP02`):**
   - Remove all 72 `RESERVED_*` placeholders, deprecated `FFORMAT_REG_REG_REG`
     (superseded by `FEXTR`), retired `ACOPY_REG_REG`, `TRIML`/`TRIMR`/`TRUNC`,
     9-register test dummy `CNOP` (`#87`), 14 zero-based `LINKATTR`/`LINKTOATTR`/
     `UNLINKATTR`/`INSATTRS`/`DELATTRS` duplicates, and 16 zero-emitter opcodes
     (`UNREF`, `SETREF`, `GETABUFS`, `ISEX`/`FSEX`/`DSEX`, `DECPLNM`, `SIGNALF`,
     `METALOADEDEPROCS`, `SGET`, `IRAND`, `FREADBYTE`, `FWRITEBYTE`, `FCLEARERR`),
     while retaining `SIGSHALT` (silent-halt policy mode) and `FWRITECDPT`
     (symmetric codepoint pair to `FREADCDPT`).
   - Cut the 34 compound call-shuffle, link-access-unlink, and micro-fusion
     opcodes (`SWAPN` 4/6/8-reg, `SETTPSWAP`, `LOADSETTP2`, `LOADSETTPSWAP`,
     `SWAPSETTP`, `SWAPSETTPSWAP`, `SETTPSWAPSETTPSWAP`, `NULLN` 2/3/4-reg,
     `SWAPCALL`, `SETTPSWAPCALL`, `SETTPCALL`; `UNLINKN`, `ISETUNLINK`,
     `IGETUNLINK`, `ILOADSETUNLINK`, `ISETUNLINKN`, `UNLINKBR`, duplicate
     `ILOADSETUNLINKN` `#289/#422`, `SETLINKATTR1`, `MINLINKATTR1`, 7-operand
     `LINKSETATTRSLINKADD`, 6-operand `SETLINKILOAD`; `FDIVSUB`, `FMULTICOPY`;
     `PARSEWORDS3`, `PARSEWORDS3D`, `PARSEPOS2`), compacting `rxops.h` from 682
     down to 541 opcodes (`0..540`).
   - Retain `PARSEPLAN` (the single compiled `PARSE`/`ARG` template primitive
     shared by Level B/G and Level C `rxc-c`) and clean RISC-style multi-operand
     primitives that eliminate heap allocations, alias links, or `O(N)` loops
     across all engines (`CALL1..CALL4`, direct typed child accessors,
     `SUBSTRING`/`BSLICE`, `STEMGET2`/`STEMSET2`, `BMOVE`/`BMEMMOVE`), while
     keeping pure dispatch fusions private to Frontier's
     `rxvm_prepare_execution_image()`.
3. **Prune Cryptic Prover/Flag Variants & Adopt Readable Mnemonics (`ISA-1.0-STEP03` — Completed):**
   - Pruned the 6 redundant `*TP*` bit-twiddling opcodes (`GETTP`, `SETORTP`,
     `BRTPT`, `LOADSETTP`×3) and unified the surviving immediate and masked
     register status-flag operations under **`SETFLAGS`** (`SETFLAGS_REG_INT`
     and `SETFLAGS_REG_REG_INT`), **`GETFLAGS`**, and **`BRFLAGS`** (`541 -> 535`
     opcodes).
   - Unified storage-reference & lifetime mnemonics under **`REF*`**: `MKREF` ->
     **`REFMAKE`**, `LINKREF` -> **`REFLINK`**, `DEREF` -> **`REFCOPY`**,
     `ENDLIFE` -> **`REFEXPIRE`**, alongside **`REFVALID`** and **`REFSAME`**.
   - Renamed object/dispatch, signal, and parent-frame ops cleanly:
     `SRCMETHODSEL` -> **`RESOLVEMETHOD`**, `SRCFPROCSEL` -> **`RESOLVEFACTORY`**,
     `SETOBJTYPE`/`SETOBJUNINIT` -> **`OBJTYPE`**/**`OBJUNINIT`**,
     `ASSERTINITIALIZED`/`ISINITIALIZED` -> **`CHECKINIT`**/**`ISINIT`**,
     `ASSERTTYPE` -> **`CHECKTYPE`**, `SIGBRV` -> **`SIGCATCH`**, `SIGCALLA` ->
     **`SIGTRAP`**, `SIGNALORIGIN` -> **`SIGRAISEAT`**, `METALINKPREG` ->
     **`LINKPARENT`**.
   - Standardized 1-based attribute indexing across the ISA with clean `ATTR*`
     mnemonics (`ATTRLINK`, `ATTRINS`, `ATTRDEL`, and contiguous typed scalar
     child accessors `ATTRGETI`/`ATTRGETF`/`ATTRGETS` and
     `ATTRSETI`/`ATTRSETF`/`ATTRSETS`).
4. **Universal `CALL0..CALL4`, `SWAP` Retirement, Compact Numbering & Capability Ranges (`ISA-1.0-STEP04..STEP05` — Completed):**
   - Made direct `CALL` (0-arg) and `CALL1..CALL4` universal across local `.rxbin`,
     imported `.rxbin`, and native RXPA C functions, replaced counted-window and
     disposable-argument `SWAP` shuffles with `LINK`/`UNLINK`, and retired
     `OP_SWAP_REG_REG` together with per-frame `stack_frame->local_identity[]`
     permutation tracking (`sizeof(stack_frame)` `184 -> 176` bytes + zero
     per-call `O(num_locals)` identity reset), signal-unwind swap reversal, JIT
     `slot_ids[]`, and assembler swap-packing passes.
   - Compacted opcode IDs contiguously from `0..529` (`530` total opcodes, down
     from `682`), synchronized [`../binutils/rxopmeta.c`](../binutils/rxopmeta.c),
     and partitioned [`../binutils/include/rxops.h`](../binutils/include/rxops.h)
     into 6 contiguous capability profile blocks mirrored by `RxOpCapability` in
     [`../binutils/include/rxdefs.h`](../binutils/include/rxdefs.h) and
     `RXBIN007_FEATURE_CAP_*` container header flags in
     [`../binutils/include/rxbin.h`](../binutils/include/rxbin.h):
     - **`RXOP_CAP_CORE` (`0..430`, 431 ops):** Mandatory core ISA shared by
       RXVM Frontier, `rxforge`, and `rxlean`.
     - **`RXOP_CAP_DECIMAL` (`431..479`, 49 ops):** Arbitrary-precision and
       hardware/128-bit decimal operations (`LOAD_REG_DECIMAL..DEXTR`,
       `RXBIN007_FEATURE_CAP_DECIMAL`).
     - **`RXOP_CAP_FS_IO` (`480..490`, 11 ops):** File stream I/O
       (`FOPEN..FERROR`, `RXBIN007_FEATURE_CAP_FS_IO`).
     - **`RXOP_CAP_NET_TLS` (`491..512`, 22 ops):** TCP sockets and client TLS
       (`SOCKNEW..SOCKCONNECTTLS`, `RXBIN007_FEATURE_CAP_NET_TLS`).
     - **`RXOP_CAP_CONCURRENCY` (`513..518`, 6 ops):** Provider channels
       (`CHANOPEN..CHANRELEASE`, `RXBIN007_FEATURE_CAP_CONCURRENCY`).
     - **`RXOP_CAP_REFLECTION` (`519..529`, 11 ops):** Module reflection and
       dynamic loading (`METALOADMODULE..METALOADCALLERADDR`,
       `RXBIN007_FEATURE_CAP_REFLECTION`).
5. **Unified Two-Tier Aliasing, `unlinked_attributes` Removal, & Flow Dead-Null / Typed-Accessor Optimization (`ISA-1.0-STEP06` — Completed):**
   - Established clean **Two-Tier Aliasing**:
     - **Tier 1 (Unboxed Register Borrow):** `LINK`, `ATTRLINK`, `REFLINK`, and
       `expose` parameters live *exclusively* in stack registers
       (`frame->locals[r]` vs `frame->baselocals[r]`).
     - **Tier 2 (Boxed Escaping Reference):** First-class `reference` values
       (`REFMAKE`, `REFLINK`, `REFCOPY`, `REFVALID`, `REFSAME`, `REFEXPIRE`) are
       the sole heap-storable and returnable alias representation across
       objects, arrays, and procedures (preserving alias semantics across
       `copy_value()`).
   - Migrated `Address` (`_address.crexx`, `Address.crexx`, `rxvml.c`) from
     `ATTRLINKTO` to first-class `reference` slots, retired `ATTRLINKTO`×2 and
     `ATTRUNLINK`×2 (`534 -> 530` opcodes), and deleted
     `value **unlinked_attributes` from `struct value` (`sizeof(value)`
     `176 -> 168` bytes on 64-bit UTF-8, `168 -> 160` bytes on `NUTF8`), halving
     attribute pointer-array allocations on every object and array.
   - Added `RXAS_PASS_M09_DEAD_NULL` (bit-packed `O(W * (B + E) + I)` backward
     component-liveness elision of dead overwritten `null rX` instructions,
     running even on wide non-SSA procedures such as `RexxCPS`) and
     `RXAS_PASS_LOCAL_BORROW_REF` (single-block non-escaping `refmake + reflink
     -> link` elision) in `rxas`, completed `attrsets`/`attrgets`/`attrgeti`
     emission in `rxc`, and wired all `ATTRGETF/S` and `ATTRSETF/S` opcodes into
     JIT/AOT `AUTO_OP_VM_HELPER` without deoptimization.
   - Replaced per-call `PARSEPLAN` heap cursor/plan allocations with a
     zero-heap stack workspace, 16-entry thread-local decoded-plan cache, and
     static-linear ASCII word/positional fast path in `rxvmparse.c`, and added a
     direct digit-count `int_to_string` fast path (`digit_count <= digits`) in
     `rxvmvars.h` bypassing `snprintf` + `RexxDecimalFormat` under Classic
     `NUMERIC DIGITS 9` (`RexxCPS 2.2d` `30.87/31.58 -> 34.74/35.04 MCPS`,
     15-workload `Portfolio-v3` geometric mean `1.109x` `rxtvm` / `1.089x`
     `rxbvm` / `1.198x` `.rxnative` AOT vs. pre-`ISA-1.0`, `-223.8 KiB` per VM
     binary).
6. **Mandatory Range Safety, Untrappable System Panics, & Prover-Friendly Fault Semantics (`ISA-1.0-STEP07` / `ISA-SAFETY-PROVE-01` — Completed):**
   - **Mandatory Runtime Range & Bounds Safety with Untrappable VM Panics (Decision A1):**
     Enforced mandatory bounds/range checks across RXVM (`rxvmintp.c` +
     `rxvmhandlers_*.inc`) and `--jit`/`.rxnative` AOT (`rxvm_jit_auto.c`,
     `rxvm_jit_auto_orc.inc`), raising an **untrappable VM panic**
     (`RXVM_SIGNAL_INSTRUCTION_ERROR`, `RXSC_TERMINAL`,
     `continuations = RXOP_SIGNAL_CONT_NORMAL | RXOP_SIGNAL_CONT_TERMINAL`,
     `RXOP_SIGNAL_PROP_STATIC_NAMES_TERMINAL`) on low-level primitive invariant
     violations: `ATTRLINK*`, `ATTRGETI/F/S`, `ATTRSETI/F/S`, `SETATTRS*`,
     `MINATTRS*`, `BGETU8..BGETI64`, `BGETF32/64`, `BSETU8..BSETI64`,
     `BSETF32/64`, `PGETI/PSETI/PGETF/PSETF`, `BFILL`, `ISHL*`, `ISHR*`,
     `LINKARG*`, `LINKPARENT`, and index bounds on `CONCCHAR`, `HEXCHAR`, and
     `TRANSCHAR`. Preserved trappable user-level `OUT_OF_RANGE` via explicit
     compiler/library guards (`blen + ishr 3 + dec + ichkrng` on `OP_PACKED_AT`
     in `rxc`, byte-range check in `rxfnsb.binfill`, `node < 1` check in
     `llcore.crexx`, and explicit guard/high-level ops `ICHKRNG`,
     `BCHECKRANGE`, `CHECKINIT`, `CHECKTYPE`, `REFLINK`, `BSLICE`, `SUBSTRING`,
     `STRCHAR`, `BRESIZE`, `BUPDATE`, `SETBYTE`, `BCOPY_3OP`, `BMOVE`,
     `BMEMMOVE`, `BGETS`, `BSETS`, `BCMPB`, `BCMPS`, `ATTRINS`, `ATTRDEL`, and
     string/numeric conversions).
   - **Prover-Friendly Integer Overflow & Root `HALT` Default (Decision A2):**
     Changed the root entry default for `OVERFLOW_UNDERFLOW` in
     [`rxvmentry.h`](rxvmentry.h) from `IGNORE` to **`HALT`** and standardized
     `IADD*`, `ISUB*`, `IMULT*`, `INC*`, `DEC*`, `BCT*`, `BCTNM*`, `BCF*`, and
     `BCTP*` to write the deterministic 64-bit two's-complement wrapped result
     into destination `int_value` *before* raising `OVERFLOW_UNDERFLOW`
     (`RXOP_SIGNAL_PHASE_AFTER_WRITES`) across interpreter and JIT/AOT.
   - **Signal-Handler Frame Isolation & Legacy/Level L Optimizer Proofs (Decision A3):**
     Disallowed non-breakpoint resuming signal handlers
     (`current_frame->is_interrupt != 0 && current_frame->is_interrupt != RXSIGNAL_BREAKPOINT`)
     from accessing/mutating caller locals via `LINKPARENT` (untrappable panic),
     while preserving `RXSIGNAL_BREAKPOINT` (`BPON`) for `TRACE`/`rxdb` and
     normal helper calls (`value.crexx`). Updated legacy `rxas` (`M08` per-storage
     local isolation, symbolic `GETATTRS` and `BLEN>>3 - 1` `ICHKRNG` bounds,
     and `M02` dominated `MINATTRS` elimination) plus production/research
     Level L (`llrxas.crexx` dead scalar slot reuse across terminal-panic ops,
     post-`STEP03` mnemonics and symbolic bounds in `rrxaslegacy.crexx` /
     `rrxaslegacyproof.crexx`, and `ATTRGETI/F/S` private snapshot elision in
     `lltargetcleanup.crexx`).

---

## 3. Workstream 2 — Two-Tier 62-Bit Base-$10^{18}$ Decimal Engine, Hardware `Decimal128`, & Numeric JIT/AOT

### A. Two-Tier 62-Bit Base-$10^{18}$ Primary `mc_decimal` Engine (`VM-DECIMAL-02a/b/c` & `VM-DECIMAL-64LIMB` — Completed)

`mc_decimal` ([`rxvmplugin/rxvmplugins/mc_decimal/mc_decimal_engine.c`](rxvmplugin/rxvmplugins/mc_decimal/mc_decimal_engine.c))
is now RXVM's primary built-in decimal engine (`db_decimal` `long double` is
retained strictly as an optional legacy external plugin; the inline 62-bit
`mc_decimal` engine is `1.52x` faster than hardware `long double` `db_decimal`
even on Classic 9-digit arithmetic while preserving exact REXX decimal
semantics):

1. **Direct Compile-Time C Dispatch & Value-Checked `numeric_context` Sync (`VM-DECIMAL-02a` — Completed):**
   - VM decimal handlers and JIT/AOT helpers call `rxvm_mc_*` directly when the
     built-in `mc_decimal` engine is active, bypassing `decplugin` vtable
     indirection, per-literal `value_f()`/`value_free()` heap allocations, and
     redundant `syncNumericContext()` calls (reserved `decplugin` vtable stays
     intact for ABI-3 external dynamic plugins).
2. **Tier-1 Inline 62-Bit Base-$10^{18}$ Fast Decimal in `value` Cache Line 0 (`VM-DECIMAL-02b` — Completed):**
   - Finite decimals with `1..18` significant digits (`0 .. 10^18 - 1 < 2^60 < 2^62`)
     and exponents `[-16000, +16000]` live directly inline inside `struct value`
     (`dec_fast_coeff`, `dec_fast_exp`, `dec_fast_digits`, `dec_fast_flags` in
     the existing offset `4..7` padding hole, keeping `sizeof(value) == 168`
     bytes on 64-bit UTF-8 and `160` bytes on `NUTF8`) with zero sidecar heap
     allocation, `O(1)` inline `DCOPY`, `O(1)` adjusted-exponent `DEQ..DLTE`, and
     direct 64-bit / 128-bit integer `DADD`, `DSUB`, `DMULT`, `DDIV`, `DNEG`,
     `ITOD`, `DTOI`, and `DTOF`.
3. **Single-Pass 2-Digit-LUT `DTOS` & Single-Scan ASCII `STOD` (`VM-DECIMAL-02c` — Completed):**
   - Single-pass `MC_DEC_PAIR` formatting (`mc_fast_to_string_len` and parallel
     ILP=3 `mc_format_u64_18`) and single-scan ASCII parsing (`mc_try_parse_to_view`)
     eliminate secondary `decNumberNormalize` + `number_to_simple_format` scratch
     buffers across integer, fixed-point, scientific, and engineering formats.
4. **Tier-2 Multi-Limb 62-Bit Base-$10^{18}$ Arbitrary-Precision Sidecar (`VM-DECIMAL-64LIMB` — Completed):**
   - Wide decimals (`> 18` digits, including 34-digit IEEE `decimal128`,
     50-digit, and 100+-digit precision) store 62-bit Base-$10^{18}$ `uint64_t`
     limbs (`mc_dec64` in `value->decimal_value`: `2.25x` fewer limbs and
     `5.06x` fewer schoolbook products than 32-bit `DECDPUN=8`), using
     branchless 64-bit Barrett $10^{18}$ reduction (`mc_split_u128_1e18`, zero
     `__udivti3` libcalls), single-`udiv` exact-quotient pre-checks, and Base-$10^{18}$
     Knuth Algorithm D division (`1.95x` faster at 34 digits, `2.26x` at 50
     digits, `3.10x` at 100 digits vs. `DECDPUN=8` `decNumber`), delegating
     seamlessly to `decNumber` for fractional `DPOW`, `FUZZ > 0`, and
     extreme-exponent clamping/subnormals.
   - Measured gains (`e3ea01323 -> Step 5`): `RexxCPS 2.2d` `34.74 -> 40.19 MCPS`
     (`rxtvm`, `+30.2%` vs. pre-`ISA-1.0` `30.87 MCPS`), `DECIMAL-01` VM
     `classic9_all` `0.4385s -> 0.2092s` (`2.10x`; `.rxnative` AOT `0.1786s`,
     `2.46x`), `common18_all` `0.5545s -> 0.2333s` (`2.38x`; `.rxnative` AOT
     `0.2067s`, `2.68x`), and C adapter `classic9_arith` `0.0376s -> 0.0091s`
     (`4.13x`), `common18_arith` `0.0308s -> 0.0106s` (`2.91x`), `common34_conv`
     `0.2084s -> 0.0891s` (`2.34x`), `classic9_copy` `0.3334s -> 0.0357s` (`9.34x`).

### B. Hardware `Decimal128` + IBM Mainframe Backends (`VM-DECIMAL-128` / `VM-DECIMAL-IBM`)

Where target silicon provides hardware decimal or Packed BCD instructions, RXVM
can map Tier 1/Tier 2 to silicon instructions with transparent fallback above
hardware precision limits:

| Backend Option | Target Platforms / Silicon | Underlying Mechanism | Inline Capacity & Precision | Overflow / High-Digits Path |
| :--- | :--- | :--- | :--- | :--- |
| **`mc_dec64` (Active Default)** | **x86-64, ARM64, RISC-V, WASM64** | Two-tier 62-bit Base-$10^{18}$ (`uint64_t` inline Cache Line 0 for `1..18` digits + multi-limb `mc_dec64` sidecar with branchless Barrett $10^{18}$ reduction & Knuth D) | `1..18` digits zero-alloc inline in `168`-byte `value`; `19..240` digits stack-accelerated multi-limb Base-$10^{18}$. | Lossless Base-$10^{18} \leftrightarrow$ `decNumber` bridge for `DPOW`, `FUZZ > 0`, and `> 240` digits. |
| **`ibm_bcd370`** | **IBM S/360, S/370 (VM/370 CMS), ESA/390**, z/Arch BCD mode | Hardware **Packed Decimal (BCD)**: `AP`, `SP`, `MP`, `DP`, `ZAP`, `CP`, `SRP`, `PACK`/`UNPK`, `CVB`/`CVD` | 16-byte Packed BCD (up to **31 digits** + sign nibble; 15-digit single-op `MP`/`DP`) + signed scale byte (covers Classic `DIGITS 9` in silicon on VM/370). | Automatic promotion to `decNumber` when `DIGITS`, scale, or scientific exponent exceeds the 16-byte BCD window. |
| **`hw_dfp128`** (`ibm_dfpz` / POWER DFP) | **IBM System z (`z9`–`z16`, z/OS & Linux `s390x`)**, **IBM POWER (`ppc64le`)**, and any ISA with silicon IEEE 754-2008 DFP | Hardware `_Decimal128` registers & instructions (`s390x` `AXTR`/`SXTR`/`MXTR`/`DXTR`/`CXTR`/`RXTR`; POWER `daddq`/`dsubq`/`dmulq`/`ddivq`) | 16-byte IEEE 754-2008 `_Decimal128` (**34 decimal digits**, exponent `-6143..+6144`). | Automatic promotion to `mc_dec64` / `decNumber` only when `NUMERIC DIGITS > 34` or exponent exceeds `±6144`. |
| **`mc_decimal_ansi`** | **Portable 32-bit / C89 fallback (`rxlean`)** | Tier-1 64-bit fast decimal (`<= 18` digits) + portable `DECDPUN=8`/`4` `decNumber` when `__uint128_t` is unavailable | `1..18` digits inline; `decNumber` sidecar above 18 digits. | Native arbitrary-precision `decNumber`. |

### C. Native `--jit` and `.rxnative` AOT Numeric & Inline 62-Bit Decimal Lowering (`JIT-NUMERIC-01` — Completed)

- **Unboxed Binary Float (`OP_F*`, `rxmath.*`, `rxfloat.*`):** Local float
  registers (`RXVM_AUTO_REG_UNBOXED_F64`), `FADD`/`FSUB`/`FMULT`/`FDIV`/`FNEG`/
  `FCOPY`/`FEQ..FLTE`/`F*BR`/`ITOF`/`FTOI`/`BTOF`/`FTOB`, inline
  `ATTRGETF*`/`ATTRSETF*`/`PGETF`/`PSETF`/`BGETF*`/`BSETF*`, and guarded LLVM
  `@llvm.sqrt.f64` / `@llvm.fabs.f64` + libcall-free `cb_fmath` intrinsics lower
  directly to native IEEE-754 `double` (`f64`) SSA values in
  [`jit/rxvm_jit_auto.c`](jit/rxvm_jit_auto.c) and
  [`jit/rxvm_jit_auto_orc.inc`](jit/rxvm_jit_auto_orc.inc) (`Mandelbrot`
  `0.173s -> 0.035s` = `4.94x`, `NBody` `1.467s -> 0.131s` = `11.20x`, `CD`
  `3.357s -> 3.132s` = `1.07x`, 15-workload `Portfolio-v3` `.rxnative` AOT
  geometric mean `1.568x` vs. pre-`ISA-1.0` and `2.878x` vs. interpreter).
- **Entry `NUMERIC` Override Elision & Inline 62-Bit Tier-1 Decimal LLVM IR (`RXVM_NATIVE_BUNDLE_ABI_VERSION = 7`):**
  - Procedures whose entry prefix unconditionally executes `NUMSCI`/`NUMENG`
    (`overrides_num_ctx`) initialize `cur_num_lo`/`cur_num_hi` to compile-time
    constants without loading `rt->num_lo`/`num_hi`, and callers elide
    `flush_num_ctx()` across `CALL_DIRECT` to `overrides_num_ctx` callees and
    context-insensitive `AUTO_OP_VM_HELPER` calls while preserving ANSI X3.274
    dynamic `NUMERIC` inheritance for procedures without an entry override
    (recovering `Permute` AOT `0.429s -> 0.367s` and `Queens` AOT
    `0.151s -> 0.144s`, and cutting `RexxCPS 2.2d` AOT wall time
    `1.529s -> 1.294s`, `-15.4%`).
  - Inline 62-bit Tier-1 fast-decimal LLVM IR diamonds (`rt->is_builtin_mc == 1`
    with automatic runtime fallback to external ABI-3 plugins such as
    `-p rxvm_db_decimal`) lower pre-parsed `LOAD_REG_DECIMAL` constants,
    `DCOPY`, `ITOD`/`BTOD`/`DTOI`/`DTOB`, same- and mixed-exponent `DEQ..DLTE` &
    `D*BR`, and `DADD`/`DSUB`/`DMULT` (+ literal forms via `i64`/`i128` ALU and
    `@llvm.ctlz.i64` digit counting) directly in native code, sinking
    `flush_num_ctx()` strictly into `slow_bb`: `DECIMAL-01` `.rxnative` AOT
    reaches `0.0135s` on `classic9_compare` (`2.12x` vs. VM, `3.85x` vs.
    pre-decimal), `0.0131s` on `common18_compare` (`2.19x` vs. VM, `3.85x` vs.
    pre-decimal), `0.0253s` on `classic9_arithmetic` (`3.00x` vs. pre-decimal),
    `0.0293s` on `common18_arithmetic` (`2.55x` vs. pre-decimal), `0.1030s` on
    `rexxcps_decimal_string` (`2.02x` vs. pre-decimal), `0.1722s` on
    `classic9_all` (`2.55x`), and `0.1899s` on `common18_all` (`2.92x`), while
    `rxtvm` reaches `40.47 MCPS` on `RexxCPS 2.2d`.
- **Strategic Two-Layer Decimal & Numeric Context Regression Pack (Completed):**
  Independently derived GDA / IEEE 754-2008 / Kahan *Paranoia* / Table-Maker's
  Dilemma / Knuth TAOCP Vol. 2 §4.3.1 Base-$10^{18}$ Algorithm D (`D3`/`D6` rare
  add-back, `2^{32}` single-limb seam, Barrett max-product, 240/241-digit stack
  rollover, fractional `DPOW` `DEC_MAX_MATH` context clamp) and ANSI X3.274
  dynamic `NUMERIC` inheritance vectors in
  [`rxvmplugin/rxvmplugins/mc_decimal/mc_decimal_full_tests.c`](rxvmplugin/rxvmplugins/mc_decimal/mc_decimal_full_tests.c)
  and [`tests/test_rxvm_decimal_regression_pack.py`](tests/test_rxvm_decimal_regression_pack.py)
  verify bit-for-bit agreement across interpreter, live `--jit`, precompiled
  `.rxnative` AOT (including hot native signal deopt), and external
  `-p rxvm_db_decimal` fallback.

---

## 4. Workstream 3 — Memory, Value, & Aggregate Copy Elimination (`VM-COPY-01`)

1. **Intra-Worker Copy-on-Write (COW) String & Binary Buffers (`VM-COPY-01a`) — *Completed on `develop`*:**
   - Added zero-header-growth intra-worker COW reference counting to
     [`rxvmmemory.h`](rxvmmemory.h) / [`rxvmmemory.c`](rxvmmemory.c) via lazy
     per-slab `cow_table_slot` arrays (`sizeof(rxvm_memory_slab) == 80` bytes
     unchanged) and `cow_extra` on oversized extents
     (`sizeof(rxvm_memory_extent) == 64` bytes unchanged), strictly gated on
     `owner == tls` so cross-worker and unentered copies always materialize
     detached deep copies.
   - Tagged shared payloads via `RXVM_COW_SHARED_BIT` (sign/top bit of `size_t`
     on `string_buffer_length` and `binary_buffer_length`) above a single
     64-byte CPU cache-line threshold (`RXVM_COW_MIN_BYTES = 64u`), gated
     `value_zero()` COW checks on a monotonic process COW admission latch
     (`rxvm_memory_cow_is_admitted()`) while preserving sticky recycled
     attribute capacity in `set_num_attributes()` / `try_set_num_attributes()`,
     and routed both capacity growth and COW detach through a single
     signed-capacity fast path (`(intptr_t)buffer_length < (intptr_t)len`) to
     `RXVM_VARS_COLD_NOINLINE` helpers (`rxtvm` `-83 KB` vs. pre-`ISA-1.0`,
     `RexxCPS 2.2d` `41.59 MCPS` `rxtvm` / `41.25 MCPS` `rxbvm` / `41.64 MCPS`
     `.rxnative` AOT; `Storage` `1.82x` faster, `Towers` `1.64x` faster, `CD`
     AOT `2.885s`).
   - Included zero-copy `O(1)` unique-owner in-place promotion when surviving
     aliases drop via `value_zero()` / `clear_value()`, full native `rxstem`
     packed-directory and leaf-string COW sharing/detaching, and inline cold
     COW-detach diamonds (`cow_detach_binary`, `RXVM_NATIVE_BUNDLE_ABI_VERSION = 8u`)
     in LLVM ORC `--jit` / `.rxnative` AOT `AUTO_OP_BSET`, `AUTO_OP_PSETI`,
     `AUTO_OP_PSETF`, and `AUTO_OP_BSETF` (`4 KiB` alternating copy: `17.2 ns` /
     `221.8 GiB/s` logical in `rxtvm`, `15.1 ns` / `252.6 GiB/s` in AOT;
     `64 KiB` extent copy: `16.8 ns` / `3,633 GiB/s` logical).
2. **Fast Facet-Mask `copy_value()` & Byte-Copy Loop Widening (`VM-COPY-01b`) — *Completed on `develop`*:**
   - Added a single bitwise-OR active-facet check at the entry of `copy_value()`
     in [`rxvmvars.h`](rxvmvars.h) so scalar, inline-62-bit-decimal, and
     string-only copies bypass reference, native-payload, heap-decimal, binary,
     and `attributes[]` branches in one flat block (`200k` 8-attribute `8x1 KiB`
     object copies in `10.4 ms` / `52.0 ns/object`).
   - Ported proved guarded byte-copy loop widening (`bgetu8` + `bsetu8` + `bctp`
     -> guarded first-byte + `bgeti64`/`bseti64` 8-byte loop + `1..8 B` scalar
     tail with zero `.locals` growth) into production C `rxas`
     ([`../assembler/rxas_opt.c`](../assembler/rxas_opt.c), `1.83x` faster in
     `rxtvm` and `2.16x` faster in `.rxnative` AOT on `16 KiB x 1,000`), and
     repaired module-global SSA clobbering across `CALL`/`DCALL` and
     `UNRESOLVED` `sigcall` edges in
     [`../assembler/rxas_flow_ssa.c`](../assembler/rxas_flow_ssa.c).
   - Locked with white-box allocator/cross-worker unit tests
     ([`tests/test_rxvm_cow.c`](tests/test_rxvm_cow.c)) and 3-tier
     interpreter/JIT/AOT + `rxdas` handwritten-target regression checks
     ([`tests/test_rxvm_copy_cow_and_bytecopy.py`](tests/test_rxvm_copy_cow_and_bytecopy.py)).
3. **Compiler Direct Child/Element Borrowing & Receiver Copy Elision (`LB-COPY-01` — Completed on `develop`; `LB-COPY-02..03`, `PERF-NEXT-01` next):**
   - Landed **`LB-COPY-01`** in production `rxc` ([`../compiler/rxcp_flow.c`](../compiler/rxcp_flow.c),
     [`../compiler/rxcp_inline_bind.c`](../compiler/rxcp_inline_bind.c),
     [`../compiler/rxcp_inline_rewrite.c`](../compiler/rxcp_inline_rewrite.c),
     [`../compiler/rxcp_emit_reg.c`](../compiler/rxcp_emit_reg.c),
     [`../compiler/rxcp_opt.c`](../compiler/rxcp_opt.c)):
     generalized multi-return read-only detached-guard `§this` sharing to all plain
     scalar return types and 1D scalar-array attributes (`isRed`, `isBlack`,
     `compare`), propagated destination scalar types on statement-inlined `RETURN`
     assignments so getters fuse into `attrgeti`/`attrgetf`/`attrgets`, preserved
     direct-symbol `inline_value_alias` across nested `is_const_arg` object formals,
     donated `§factory`'s permanent local register directly out of single-exit
     `FACTORY` `BLOCK_EXPR`s, and added straight-line read-only local object
     borrowing (`flow_borrow_object_slot` + `flow_borrowed_unlink_head` via
     `attrlink`/`unlink`) for plain object attributes (`v = attr_`) and 1D object
     array elements (`v = arr_[idx]`).
   - Combined with `ISA-1.0-STEP07`, `CD` (`awfy_cd`) accelerates **`7.82x` on
     `rxtvm` (`3.172s -> 0.406s`, `8.94x` vs. pre-`ISA-1.0`)**, **`8.27x` on
     `rxbvm` (`3.150s -> 0.381s`, `9.49x` vs. pre-`ISA-1.0`)**, and **`38.42x` on
     `.rxnative` AOT (`2.885s -> 0.075s`, `48.42x` vs. pre-`ISA-1.0`)**;
     `RexxCPS 2.2d` reaches **`42.04 MCPS`** on `rxtvm` (`+36.2%` vs. pre-`ISA-1.0`
     `30.87 MCPS`), `41.27 MCPS` on `rxbvm`, and `41.43 MCPS` on AOT; VM binaries
     shrink another `-49.5 KB` (`-132.4 KB` vs. pre-`ISA-1.0`); and 15-workload
     `Portfolio-v3` geometric-mean speedups reach **`1.388x` `rxtvm` / `1.378x`
     `rxbvm` / `2.222x` `.rxnative` AOT** vs. pre-`ISA-1.0` (`3.266x` AOT vs.
     current `rxtvm`).
   - Remaining coordination tracks in [`../performance/ROADMAP.md`](../performance/ROADMAP.md)
     and [`../docs/ROADMAP.md`](../docs/ROADMAP.md): checked read-only borrow
     syntax/contracts (`LB-COPY-02`), aggregate-copy attribution diagnostics
     (`LB-COPY-03`), and Level G heap-owner handles (`PERF-NEXT-01`).

---

## 5. Phased Milestones & Status Ledger to Release 1.0

| ID | Target Window | Deliverable & Acceptance Contract | Status |
| :--- | :--- | :--- | :--- |
| **Phase 0 (`VM-ROADMAP-01`, `SAN-016`, `RXS-DIAG`)** | Dec 2026 | Land `interpreter/ROADMAP.md` and cross-links on `develop`; close open Ubuntu Valgrind check (`SAN-016`) and `rxvml_last_error()` diagnostic closeout (`RXS-DIAG-STEP08`). | in progress |
| **Phase 1 (`ISA-1.0`)** | Dec 2026 – Jan 2027 *(Beta 5 freeze `2027-01-31`)* | Complete repository-wide opcode, metadata, safety, & provability audit (`STEP01a..STEP07` landed on `develop`: human `.task`/`.line`, hidden inline execution metadata retired, 152 compound/dead/0-based/flag/`SWAP`/`ATTRLINKTO` opcodes removed `682 -> 530`, universal `CALL0..CALL4` + `local_identity[]` & `unlinked_attributes` removal, Two-Tier Aliasing, `RXAS_PASS_M09_DEAD_NULL` + `RXAS_PASS_LOCAL_BORROW_REF`, 6 contiguous `RxOpCapability` blocks, and `STEP07` / `ISA-SAFETY-PROVE-01` mandatory bounds safety with untrappable VM panics, `HALT`-default deterministic wrapped integer overflow, non-breakpoint handler `LINKPARENT` isolation, and legacy `rxas`/JIT + Level L `llrxas`/`rrxas`/`lltargetcleanup` optimizer proofs; `-132.4 KB` per VM binary vs. pre-`ISA-1.0`); ratify across all 5 CI platforms. | in progress (`STEP01a..07` landed on `develop`; 5-platform hosted CI qualification next) |
| **Phase 2 (`VM-DECIMAL-02`, `VM-DECIMAL-64LIMB`, `VM-COPY-01`, `LB-COPY-01`, `VM-DECIMAL-128`)** | Dec 2026 – Feb 2027 | **Landed on `develop`:** direct static `mc_decimal` C dispatch & value-checked `numeric_context` sync (`VM-DECIMAL-02a`), inline 62-bit Base-$10^{18}$ fast decimal in `168`-byte `value` (`VM-DECIMAL-02b`), single-pass 2-digit-LUT `DTOS` & single-scan `STOD` (`VM-DECIMAL-02c`), multi-limb 62-bit Base-$10^{18}$ `mc_dec64` engine + `DEC_MAX_MATH` fractional-`DPOW` fix (`VM-DECIMAL-64LIMB`), strategic GDA/IEEE-754/Kahan/Knuth-D regression pack, intra-worker COW `>64 B` string/binary/stem buffers + COW admission latch & sticky recycled-attribute preservation (`VM-COPY-01a`), fast facet-mask `copy_value()` + production C `rxas` guarded `bgeti64`/`bseti64` byte-copy loop widening (`VM-COPY-01b`), and production `rxc` direct child/element borrowing & detached-guard receiver copy elision (`LB-COPY-01`: `CD` `7.82x` `rxtvm` / `8.27x` `rxbvm` / `38.42x` AOT; `Portfolio-v3` geomean `1.388x` `rxtvm` / `1.378x` `rxbvm` / `2.222x` `.rxnative` AOT vs. pre-`ISA-1.0`, `3.266x` AOT vs. `rxtvm`; `RexxCPS 2.2d` `42.04 MCPS` `rxtvm` / `41.27 MCPS` `rxbvm` / `41.43 MCPS` AOT). **Next:** `LB-COPY-02..03`, `ibm_bcd370` (S/360–S/370 BCD), and `hw_dfp128` (`s390x` / POWER `_Decimal128`). | in progress (`VM-DECIMAL-02a/b/c` + `VM-DECIMAL-64LIMB` + `VM-COPY-01a/b` + `LB-COPY-01` landed; `LB-COPY-02..03` & IBM silicon backends next) |
| **Phase 3 (`JIT-NUMERIC-01`, `RXFORGE-01`)** | Dec 2026 – Mar 2027 *(Beta 6 freeze `2027-03-31`)* | **Landed on `develop`:** `JIT-NUMERIC-01` unboxed IEEE-754 `f64` float SSA lowering, entry `overrides_num_ctx` flush elision, and inline 62-bit Tier-1 fast-decimal LLVM IR (`LOAD_REG_DECIMAL`, `DCOPY`, `ITOD`/`BTOD`/`DTOI`/`DTOB`, `DEQ..DLTE`, `D*BR`, `DADD`/`DSUB`/`DMULT`) across `--jit` and `.rxnative` AOT (`Mandelbrot` `4.94x`, `NBody` `11.20x`, `Permute` `2.65x`, `classic9_compare` `3.85x`, `Portfolio-v3` AOT geomean `1.568x` vs. pre-`ISA-1.0` and `2.878x` vs. interpreter). **Next:** standalone **`rxforge`** CLI (`crexx --forge` / `--aot`) emitting zero-LLVM standalone native executables and `wasm32` AOT modules. | in progress (`JIT-NUMERIC-01` + inline 62-bit decimal IR landed; standalone `rxforge` executable & `wasm32` targets next) |
| **Phase 4 (`RXLEAN-01`, `WASM-01`)** | Feb – Mar 2027 | Formalize **`rxlean`** (`librxlean`) from `ports/single-threaded` + `PORT-C89` (`< 250 KB` footprint, VM/370 CMS convergence + `ibm_bcd370`); unify `ports/ui-web-wasm` onto `rxlean` (`UTF8=ON, INT64=ON`) + `rxforge --target=wasm32`. | todo |
| **Phase 5 (`PERF-RELEASE1-01`)** | Apr 2027 *(RC1 `2027-04-15` → Rel 1 `2027-05-01`)* | Optimization freeze at Beta 6; exact-candidate multi-platform functional, sanitizer, and `portfolio-v3` qualification across **RXVM Frontier**, **`rxforge`**, and **`rxlean`**; promote to `master` and tag `v1.0.0`. | todo |
