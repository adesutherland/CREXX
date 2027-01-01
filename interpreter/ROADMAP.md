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
  **`rxforge`**, **`rxlean`**, **`rxwasm`**, and ultra-compact freestanding
  **`rxnano`**), and the **Release 1.0 VM performance & decimal hardware roadmap**.

## RXFORGE tightening — Stage 1

The local Release build covers synchronous native calls and stripped native
snapshots. Stage 2 owns source outlining and final tool measurements.
Preserve RXBIN 008, RXPA, guest signal and checked invocation contracts.

### Design selection

An interpreter exit for each bound RXPA call retains fallback bodies through
the caller chain. Keeping a bytecode operand for lookup would still require
retaining call words. Instead, encode the caller's procedure ordinal and use
one bounds-checked table lookup at execution, independent of pointer width
and pool offsets. Box only cells visible to a native call. The checked
`rxinvoke.invoke` service needs a real interpreter continuation for its
child. Enter that boundary before invoking the provider so it runs once.

Standalone AOT puts literals in read-only object storage. Copying the full
shared pool duplicates literals whose bytecode users disappeared. Mutating
the source pool would invalidate the compiler's literal pointers. After code
selection, compact only stripped snapshot copies in original entry order.
Retain a pool intact when its references cannot be safely classified.

| Criterion | Acceptance |
|---|---|
| RF-AC1 | Bound fixed and counted calls preserve results, linked arguments and mutation in JIT and forged code. Compare handwritten calls with interpreter output and require no ordinary native-call exits in a hot loop. |
| RF-AC2 | Signal payload, location, handlers and checked child lifetime survive the native boundary. Verify normal and stripped calls, including the caller chain's retained code size. |
| RF-AC3 | Every live operand, procedure, exposure and required metadata reference resolves after compaction. Preserve ordered lookup, initializers, providers, dispatch, reflection and fallback. Compare stripped and ordinary executables with large literals and shared pools. |
| RF-AC4 | Build four Level L tools in isolated Release, run focused AOT, parity, import and hygiene checks, and report sizes, startup and remaining non-AOT procedures. Keep platform and release qualification separate. |

1. **Step 1** (RF-AC1–2, done locally). Share the native call boundary, lower
   eligible calls and verify both concrete VMs before local integration.
2. **Step 3** (RF-AC3–4, done locally). With Step 1 in place, remap owned snapshot
   pools, check retained behaviour and report measurements for Stage 2.

### RXFORGE reachable calls and stripped faults

RF-AC5–7 cover the native Release snapshot follow-up. Keep RXBIN 008 and
the interpreter's signal policy. A graph binding lists more procedures than
a reachable selector can call. Compute dispatch roots from actual selectors
and provider bindings. Retain interpreter continuations for unproven counts,
resuming handlers and unsupported instructions. An ancestor SIGBR or
SIGCATCH unwinds without resuming a stripped leaf. Keep individual instructions
when replay is necessary and encode simple guard failures at the compact
anchor. Primitive instruction errors must remain terminal. A checked range
failure and arithmetic overflow remain catchable. Do not tag ordinary JIT PCs.

1. **RF-AC5 (done locally)**. Share reachable dispatch targets between AOT selection
   and stripping. Enter a compiled method through DCALL. A handwritten
   interface program must invoke the right body and shed unrelated bytecode.
2. **RF-AC6 (done locally)**. With that closure, preserve counted-call fallback and replay
   sites, and deliver compact faults through the VM. Compare multi-hop
   overflow and range checks under HALT, SIGCATCH and SIGBR in full and
   stripped programs. Check caller diagnostics, repeated faults, reachable
   and unreachable resuming handlers, a successful VM helper fallback and
   terminal primitive bounds errors separately.
3. **RF-AC7 (done locally)**. Verify both concrete VM suites, shared pools, assembler
   and linker parity, fixture integrity and source hygiene. Build and smoke
   the four forged Level L tools in private Release, report sizes and strip
   counts and release the checkout after one local commit. Source outlining,
   publication and additional platforms remain separate.

### RXFORGE synchronous VM helpers

1. **RF-AC8 (done locally)**. Match the interpreter's component writes,
   replacement and alias order on populated destinations. Use the VM's
   existing value and instruction owners. Compare handwritten string,
   binary, decimal, reference and type operations with both interpreters,
   including real faults. Check native finalization and allocation failure.
2. **RF-AC9 (done locally)**. After RF-AC8, keep the replay instruction for a
   synchronous helper. Its successful execution needs no interpreter
   continuation. Prove compaction and zero exits for populated ISTYPE and
   preserve a successful STEM fallback. Keep unknown counts, absolute table
   dispatch, unknown helpers and resuming handlers conservative.
3. **RF-AC10 (done locally)**. In private macOS ARM64 Release, check warnings,
   both AOT suites, shared pools, assembler and linker parity, fixture
   integrity and hygiene. Smoke the four forged Level L tools and report
   stripped counts, code, pool and file sizes. Clean scratch before local
   integration. Other platforms, publication and release QA remain separate.

### RXFORGE entry from the interpreter

1. **RF-AC11 (done locally)**. Seed initialization and task execution from the
   declared initializer, task and auxiliary procedures. Follow their calls
   before checking written arguments. A handwritten initializer must run
   once while a hot sibling in the same module can shed its bytecode.
   Check both standalone and linked `--emit-obj` snapshots. Selecting all
   procedures for native compilation must still mark the declared roots.
2. **RF-AC12 (done locally)**. Share a local proof of the counted call's arity
   between argument and interpreter entry checks. Require an unchanged
   local count, no alternate entry and a complete owned window of at most
   32 arguments. Test fixed and counted entries from interpreted main,
   omitted writable arguments, overwritten counts, alternate predecessors,
   linked writes and unknown windows.
3. **RF-AC13 (done locally)**. With those checks, retain callees only where entry
   can decline. Compact entries must honor interruption through native
   polls. Preserve resumption, omitted arguments, indirect calls and
   diagnostics. Check ignored and handled events at compact polls. Relocate
   validated absolute tables while preserving shared data bytes and exact
   metadata lookups. Classify cold LINKARG targets before the caller
   closure. Compare full and stripped handwritten cases, including a
   fixed call that resumes in the interpreter after a native loop.
4. **RF-AC14 (done locally)**. Verify the warning-free private macOS ARM64 Release
   build with both AOT suites, shared pools, assembler and linker parity,
   fixture integrity and hygiene. Smoke the four forged tools and report
   each retention stage, stripped counts, code, pool and executable sizes.
   Clean scratch before one local commit. No release or publication.

### RXFORGE Stage 2 — counted caller snapshots

Keeping every counted caller also keeps its native ancestors. Checking just
the preceding instruction would miss argument setup between the load and
call. Reuse RF-AC12's per-caller count analysis at the original call PC
before relocation. This shares the existing allocation and covers branch
entries, aliases and the owned window without adding runtime work. The
generated guards, ISA, ABI and callee deoptimization rules stay unchanged.

1. **RF-AC15 (done locally)**. Extend the handwritten counted-call witnesses. A hot
   six-argument caller, its fixed caller and the known callee must each
   compact to one anchor. Verify results, mutation, retained runtime counts
   and continuation after a 33-argument fallback against the interpreter.
   Check that a proven RXPA call can compact independently of a dynamic one.
2. **RF-AC16 (done locally)**. Use the shared count only to check the call-window
   guard for direct and native calls. Keep the full body on missing proof
   and propagate independent callee, helper and signal obligations. Check
   full and stripped snapshots on both VMs with RF-AC15.
3. **RF-AC17 (done locally)**. Verify warning-free macOS ARM64 Release, shared pools,
   assembler and linker parity, fixture integrity and source hygiene.
   Compare the four packed Level L tools with Stage 2B for size exclusions,
   stripped bodies, bytes, startup and functional output. Clean private
   scratch before local integration. Release and publication stay separate.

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
partitioned into a mandatory **Core Profile** (`RXOP_CAP_CORE`, `0..430`) plus
five contiguous **Capability Profile** opcode bands (`RXOP_CAP_DECIMAL`,
`RXOP_CAP_FS_IO`, `RXOP_CAP_NET_TLS`, `RXOP_CAP_CONCURRENCY`,
`RXOP_CAP_REFLECTION`, `431..529`), with runtime capability inquiry and graceful
`NOT_IMPLEMENTED` (`12`) degradation owned directly by each VM profile
([`rxvmcaps.h`](rxvmcaps.h); `RXBIN 008` carries no container header
`feature_flags`).

```
Compilers & Frontends (rxc B/C/G, rxlang Level L, rexxscript1)
                              │
                              ▼
             RXAS 1.0 ISA  /  RXBIN 1.0 Image
        ┌─────────────────────┼─────────────────────┐
        ▼                     ▼                     ▼
1. RXVM Frontier         2. rxforge            3. rxlean
(rxtvm / rxbvm + --jit)  (Native & WASM AOT)   (Minimal-Footprint VM)
   (+ optional static         │                     │
    stdlib fast-table)  ┌─────┴──────────┐    ┌─────┴────────────────┐
                        ▼                ▼    ▼                      ▼
                 Standalone Native   4b. WASM  VM/370 CMS, MVS/TSO,  4a. rxwasm
                 Executables         Compiled  z/OS & Tiny Mobile/IoT Dynamic VM
                 (+ librxstdlib      (wasm32)  (+ ibm_bcd370 BCD)     (rxlean + i64
                    _forge.a)                                          mc_dec64)
```

| # | Engine | Binary / Target Name | Primary Design Goal | Execution Model & Scope |
| :-: | :--- | :--- | :--- | :--- |
| **1** | **RXVM Frontier** | `rxvm` (`rxtvm` / `rxbvm`, `--jit`) | Maximum dynamic runtime throughput and full platform capability on desktop, server, and AI/UI hosts. | Direct-threaded (`rxtvm`) and switch (`rxbvm`) dispatch over single-file `.rxbin` modules, polymorphic inline caches (`RESOLVEMETHOD` / `RESOLVEFACTORY`), frame reaper (`VM-RETAIN-01`), OS worker concurrency (`DO PARALLEL` / channels), TLS sockets, and automatic background LLVM ORC `--jit` (external `.rxnative` sidecar files retired in `RXFORGE-01`). |
| **2** | **`rxforge`** (*cREXX Native Forge*) | `rxforge` (`crexx --forge [--lean] [--target=wasm32]`) | Maximum ahead-of-time compiled machine-code speed and single-binary zero-LLVM deployment. | Build-time AOT compiler sharing RXAS-to-SSA lowering and purity/type proofs with Frontier `--jit`, paired with SDK-built pre-forged standard-library static archives (`librxstdlib_forge.a` / `librxstdlib_forge_wasm.a`). Emits **(a)** standalone native executables linked directly against zero-LLVM `librxvml.a` or compact single-threaded `librxlean_forge.a` (coexisting alongside interpreter-only `rxcpack` and retiring external `.rxnative` sidecars), and **(b)** compiled `wasm32` executables (`.js`, ES6 `.mjs`, and pure `wasi_snapshot_preview1` `.wasm`) and relocatable objects/archives (`rxforge --target=wasm32`). |
| **3** | **`rxlean`** (*cREXX Lean VM*) | `rxlean` / `librxlean` (formalizes [`../ports/single-threaded/`](../ports/single-threaded/README.md) + [`../ports/mobile/`](../ports/mobile/README.md)) | Minimal-footprint static-only VM (`< 360 KB`) scaling from freestanding **VM/370 CMS**, MVS/TSO, z/OS batch, PDOS, and IoT up to full-capability **Android & iOS** mobile apps. | `-Os` non-inlined switch loop over zero-copy `segment.binary` (`CREXX_VM_COMPACT`); configurable 4 KiB micro-slab; portable 64-bit `mc_dec64` or hardware Packed BCD (`ibm_bcd370`) on S/360–S/370. Freestanding default disables threads, atomics, JIT, reaper, sockets, reflection, and clock; mobile profile ([`../ports/mobile/`](../ports/mobile/README.md)) restores all 6 capability bands (`REFLECTION`, `CLOCK`, `NET_TLS` via Apple `Network.framework` / Android JNI `SSLSocket`, and in-process `pthread` `CONCURRENCY` under `CREXX_VM_NO_PROCESS_SPAWN=1`) with zero `dlopen` or child-process spawning. |
| **4** | **`rxwasm`** (*WebAssembly*) | **4a:** `rxwasm` (`rxlean` `UTF8=ON, INT64=ON`)<br>**4b:** `rxforge --target=wasm32` | Browser UI, THE Worker hosts, playgrounds, and edge sandboxes ([`../ports/ui-web-wasm/`](../ports/ui-web-wasm/CMakeLists.txt)). | **Not a fourth VM codebase.** Browsers prohibit inner native JIT `mmap(PROT_EXEC)` inside WASM linear memory. Dynamic/interactive execution uses **`rxlean`** configured with UTF-8 + native WASM `i64`/`f64` + 64-bit `i64` `mc_dec64` (`377 KiB` raw `.wasm` / `145 KiB` gzipped wire size); ahead-of-time compiled WASM uses **`rxforge --target=wasm32`** (+ `librxstdlib_forge_wasm.a` + `librxlean_forge_wasm.a`) so V8/SpiderMonkey/JSC/WASI runtimes JIT-compile structured `.wasm` functions (including inline `i64` fast-decimal ops) directly to host silicon. |

---

## 2. Workstream 1 — `RXAS 1.0` Instruction Set & Metadata Rationalization (`ISA-1.0`)

[`../binutils/include/rxops.h`](../binutils/include/rxops.h) has been compacted
from its pre-`ISA-1.0` 682 slots (`0..681` — which included 72 `RESERVED_*`
tombstones, ~37 compound superinstructions, redundant status-flag/prover
variants, and research-only hidden-execution metadata directives) down to **530
contiguous opcodes (`0..529`)**. Ahead of the Beta 5 Release 1 platform freeze,
`RXAS 1.0` enforces the **Handwritten-Assembly & Three-Engine Design Rule**:

- **No hidden execution in metadata:** Every runtime action (calls, unwinding,
  aliasing, numeric restoration, reference expiry) must be expressed in visible
  RXAS instructions—never in hidden metadata unwind/aliasing side-tables.
- **Human-authorable directives & essential ABI metadata only:** `RXBIN 1.0`
  metadata covers exported module/class/interface/callable/provider signatures,
  constant/jump tables (`.const`, `.jtable`/`.jcase`), and optional strippable
  debug/source mappings (including a human-writable `.line` shorthand).
- **One clean instruction per real runtime duty, with readable mnemonics:**
  Load-time bytecode quickening (`PRIVATE_R1_RELINK` / `PRIVATE_R2_COPYATTR1`)
  is retired (`RXVM-CLEANUP-01`), keeping `segment.binary` zero-copy executable
  in compact `CREXX_VM_COMPACT` (`rxlean` / `rxwasm`) builds while Frontier uses
  `execution_image` strictly for direct-threaded handler pointers and pre-bound
  `proc_runtime *` slots.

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
     [`../binutils/include/rxdefs.h`](../binutils/include/rxdefs.h):
     - **`RXOP_CAP_CORE` (`0..430`, 431 ops):** Mandatory core ISA shared by
       RXVM Frontier, `rxforge`, `rxlean`, and `rxwasm`.
     - **`RXOP_CAP_DECIMAL` (`431..479`, 49 ops):** Arbitrary-precision and
       hardware/128-bit decimal operations (`LOAD_REG_DECIMAL..DEXTR`).
     - **`RXOP_CAP_FS_IO` (`480..490`, 11 ops):** File stream I/O
       (`FOPEN..FERROR`).
     - **`RXOP_CAP_NET_TLS` (`491..512`, 22 ops):** TCP sockets and client TLS
       (`SOCKNEW..SOCKCONNECTTLS`).
     - **`RXOP_CAP_CONCURRENCY` (`513..518`, 6 ops):** Provider channels
       (`CHANOPEN..CHANRELEASE`).
     - **`RXOP_CAP_REFLECTION` (`519..529`, 11 ops):** Module reflection and
       dynamic loading (`METALOADMODULE..METALOADCALLERADDR`).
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

### B. Hardware `Decimal128`, IBM Mainframe BCD, & WebAssembly `i64` Backends (`RXDEC-HW-01` — Completed)

Where target silicon provides hardware decimal or Packed BCD instructions—or
where 32-bit pointer targets such as **`wasm32`** provide hardware-backed 64-bit
`i64` registers without C `__uint128_t`—RXVM maps Tier 1/Tier 2 cleanly across a
single 16-byte Cache-Line-0 inline decimal slot in `struct value`:

| Backend Option | Target Platforms / Silicon | Underlying Mechanism | Inline Capacity & Precision | Overflow / High-Digits Path |
| :--- | :--- | :--- | :--- | :--- |
| **`mc_dec64` (Active Default + `wasm32` + C99 `rxlean`)** | **x86-64, ARM64, RISC-V, `wasm32` / `wasm64`, 32-bit C99 hosts** | Two-tier 62-bit Base-$10^{18}$ (`uint64_t` inline Cache Line 0 for `1..18` digits + multi-limb `mc_dec64` sidecar with native `__uint128_t` or portable pure-`uint64_t` 64×64→128 Barrett $10^{18}$ reduction `mc_u128_portable` & Knuth D) | `1..18` digits zero-alloc inline (`168 B` 64-bit `value`, `~104 B` `wasm32` `value`); `19..240` digits stack-accelerated multi-limb Base-$10^{18}$. | Lossless Base-$10^{18} \leftrightarrow$ `decNumber` bridge for `DPOW`, `FUZZ > 0`, and `> 240` digits. |
| **`ibm_bcd370`** | **IBM S/360, S/370 (VM/370 CMS), ESA/390**, z/Arch BCD mode (+ C99 CI reference ALU) | Hardware **Packed Decimal (BCD)**: `AP`, `SP`, `MP`, `DP`, `ZAP`, `CP`, `SRP`, `PACK`/`UNPK`, `CVB`/`CVD` (paired with a bit-exact C99 Packed-BCD reference ALU for desktop/Linux CI regression testing) | 16-byte Packed BCD (up to **31 digits** + sign nibble; 15-digit single-op `MP`/`DP`) + signed scale byte (covers Classic `DIGITS 9` in silicon on VM/370). | Automatic promotion to `decNumber` when `DIGITS`, scale, or scientific exponent exceeds the 16-byte BCD window. |
| **`hw_dfp128`** (`ibm_dfpz` / POWER DFP) | **IBM System z (`z9`–`z16`, z/OS & Linux `s390x`)**, **IBM POWER (`ppc64le`)** (+ Linux GCC BID/DPD `_Decimal128` CI harness) | Hardware IEEE 754-2008 `_Decimal128` registers & instructions (`s390x` `AXTR`/`SXTR`/`MXTR`/`DXTR`/`CXTR`/`RXTR`; POWER `daddq`/`dsubq`/`dmulq`/`ddivq`) | 16-byte IEEE 754-2008 `_Decimal128` (**34 decimal digits**, exponent `-6143..+6144`) stored directly in `value`'s 16-byte inline decimal slot. | Automatic promotion to `mc_dec64` / `decNumber` only when `NUMERIC DIGITS > 34` or exponent exceeds `±6144`. |

**Why Portable `i64` `mc_dec64` Is the Optimal WebAssembly (`wasm32`) Decimal Architecture:**
- **Native WASM `i64` registers, missing C `__uint128_t`:** WebAssembly has no
  native BCD or DFP opcodes, and Clang disables `__SIZEOF_INT128__` on 32-bit
  `wasm32` (`sizeof(void*) == 4`), which would otherwise force `mc_decimal` back
  to heap-allocated 32-bit `DECDPUN=8` `decNumber`. However, every WASM VM
  provides first-class 64-bit integer instructions (`i64.add`, `i64.sub`,
  `i64.mul`, `i64.div_u`, `i64.clz`) that V8, SpiderMonkey, and JSC compile 1:1
  into native `x86-64` / `ARM64` 64-bit CPU registers.
- **Zero JS boundary crossings & zero `__udivti3` calls:** Replacing the `#if
  !defined(__SIZEOF_INT128__)` fallback with a 15-line pure-`uint64_t` `{lo, hi}`
  64×64→128 widening multiply feeding our existing branchless Barrett-$10^{18}$
  split keeps **both Tier 1 (`1..18` digits) and Tier 2 (`19..240+` digits)**
  100% inside native WASM `i64` registers—with zero heap allocation for `<= 18`
  digits, zero WASM$\leftrightarrow$JS BigInt call overhead, and direct inline
  WASM `i64` + `i64.clz` lowering in `rxforge --target=wasm32`.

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

## 5. Pre-Christmas Stable Infrastructure Sprint (`2026-12-09` – `2026-12-24`)

To establish a **complete, stable runtime and AOT architecture before Christmas**
—so post-Christmas work (`Jan – Mar 2027`) focuses strictly on multi-platform
qualification, tightening, and performance tuning without moving architectural
boundaries—the following deliverables are prioritized for completion on `develop`
by **`2026-12-24`**:

0. **Pillar 0 — RXVM Quickening Retirement, Compact `execution_image` Decoupling, & Doc Alignment (`RXVM-CLEANUP-01` — *Completed on `develop`*):**
   - Retired load-time superinstruction quickening (`PRIVATE_R1_RELINK` and
     `PRIVATE_R2_COPYATTR1` / `CREXX_VM_DISABLE_STATIC_FUSION`) and dead
     `RXVM_RESEARCH_JIT_SWITCH` / `RXVM_PRIVATE_JIT_LOOP` interpreter hooks
     (`-1,400+` lines removed from [`rxvmintp.c`](rxvmintp.c)).
   - Decoupled compact switch builds (`CREXX_VM_COMPACT` in
     [`../ports/single-threaded/`](../ports/single-threaded/CMakeLists.txt)) from
     `mod->execution_image` so `rxlean` and dynamic `rxwasm` execute directly
     from immutable `segment.binary` with zero duplicate bytecode allocation.
   - Aligned [`../docs/ai-context/RXVM_INTERPRETER.md`](../docs/ai-context/RXVM_INTERPRETER.md)
     and [`../docs/ai-context/RXAS_ASSEMBLER.md`](../docs/ai-context/RXAS_ASSEMBLER.md)
     with `RXAS 1.0` mnemonics and `CREXX_VM_COMPACT` dispatch.
1. **Pillar 1 — Portable `wasm32`/C99 `i64` Decimal + Hardware Decimal Backends (`RXDEC-HW-01` — *Completed on `develop`*):**
   - Added a portable pure-`uint64_t` 64×64→128 widening multiply, Barrett-$10^{18}$
     reduction, and 128÷64 Knuth division layer (`mc_u128` under
     `!defined(__SIZEOF_INT128__) || defined(MC_FORCE_PORTABLE_U128)`) to
     [`rxvmplugin/rxvmplugins/mc_decimal/mc_decimal_engine.c`](rxvmplugin/rxvmplugins/mc_decimal/mc_decimal_engine.c)
     so `wasm32` and 32-bit C99 `rxlean` targets execute 100% of Tier-1 + Tier-2
     62-bit Base-$10^{18}$ `mc_dec64` arithmetic without `__uint128_t` (locked by
     `mc_decimal_portable_u128_full_tests`).
   - Implemented **`ibm_bcd370`**
     ([`rxvmplugin/rxvmplugins/bcd370_decimal/bcd370_decimal.c`](rxvmplugin/rxvmplugins/bcd370_decimal/bcd370_decimal.c):
     Tier-1 inline 8-byte S/370 doubleword Packed BCD `1..15` digits in
     `value.dec_fast_coeff` Cache Line 0, Tier-2 16-byte S/370 Packed BCD `16..31`
     digits, Tier-3 `decNumber` promotion, S/370–z/Arch `AP`/`SP`/`MP`/`DP`/`SRP`/
     `CP`/`PACK`/`UNPK`/`CVD`/`CVB` ALU + `s390x` inline-asm hooks) and
     **`hw_dfp128`**
     ([`rxvmplugin/rxvmplugins/dfp128_decimal/dfp128_decimal.c`](rxvmplugin/rxvmplugins/dfp128_decimal/dfp128_decimal.c):
     Tier-1 inline 8-byte IEEE 754-2008 `Decimal64` `1..16` digits in Cache Line 0,
     Tier-2 16-byte IEEE 754-2008 `Decimal128` `1..34` digits via hardware
     `_Decimal128` on `s390x`/`powerpc64`/GCC DPD or Cowlishaw `decQuad`/`decDouble`,
     and Tier-3 `decNumber` promotion), wired `-DCREXX_DECIMAL_BACKEND=mc_dec64|ibm_bcd370|hw_dfp128`
     static selection across `rxvm` and [`../ports/single-threaded/`](../ports/single-threaded/CMakeLists.txt),
     gated JIT/AOT `mc_dec64` inline arithmetic/comparison diamonds on
     `is_builtin_mc` (`RXVM_NATIVE_BUNDLE_ABI_VERSION = 9u`), and verified bit-exact
     parity across unit tests, ABI-3 registration, static single-threaded builds,
     and the 5-section end-to-end interpreter + `.rxnative` AOT decimal regression pack.
2. **Pillar 2 — `rxlean` Minimal-Footprint VM & Embeddable `librxlean` (`RXLEAN-01` — *Completed on `develop`*):**
   - Formalized [`../ports/single-threaded/`](../ports/single-threaded/README.md)
     and top-level [`CMakeLists.txt`](CMakeLists.txt) targets producing first-class
     **`rxlean`** (`bin/rxlean`) and self-contained **`librxlean.a`**
     (`bin/librxlean.a`, zero `pthreads` / `dlopen` / socket dependencies, locked
     by [`tests/test_rxlean_graceful_caps.py`](tests/test_rxlean_graceful_caps.py)).
   - Implemented **graceful capability degradation and proactive runtime capability
     announcement** ([`rxvmcaps.h`](rxvmcaps.h), [`rxenv.c`](rxenv.c),
     [`rxvmload.c`](rxvmload.c)): `rxlean` loads all valid `RXBIN 008` images
     without static header feature-flag gating—including monolithic bundles such
     as `library.rxbin`—announces its profile and capability mask via `rxlean -v`
     and zero-heap read-only `GETENV` inquiry keys (`__CREXX_VM_PROFILE`,
     `__CREXX_VM_CAPS`, `__CREXX_VM_EXCLUDED_CAPS`, `__CREXX_VM_DECIMAL`), and
     raises catchable `RXSIGNAL_NOT_IMPLEMENTED` (`12`) with clean operand
     advance only when an excluded opcode (`NET_TLS`, `CONCURRENCY`,
     `REFLECTION`, `CLOCK`, or opt-out `FS_IO`) executes.
   - Cut compact code and static RAM footprint by omitting the `46 KB` reflection
     `rxvm_instruction_meta_map` (using `rxbin_opcode_format()`), omitting the
     530 outlined handler wrappers / `handler_state` pointer facade under
     `CREXX_VM_HANDLER_PANEL=0`, omitting the duplicate `rxvm_sparse_CASE_START`
     switch loop, and replacing `__thread` `PARSE_LOCAL` TLV state with a 4-slot
     static cache (`rxlean` stripped macOS `arm64` binary reduced from `613 KB`
     to **`351 KB`** `-Oz` across both `mc_dec64` and `ibm_bcd370`, `304 KB`
     fixed-4B ARM64 `__text` and `5.4 KB` static `.data + .bss`; `400 KB` with
     `hw_dfp128`).
   - Hardened 32-bit `size_t` COW sign-bit (`RXVM_COW_SHARED_BIT`) and 4 KiB
     micro-slab / 2 KiB pooled-to-extent COW sharing/detaching (`test_state.c`),
     added automatic big-endian `DECLITEND` detection in
     [`rxvmplugin/rxvmplugins/mc_decimal/decnumber/decNumberLocal.h`](rxvmplugin/rxvmplugins/mc_decimal/decnumber/decNumberLocal.h)
     verified by runtime `decContextTestEndian(1)` and 32-bit big-endian S/390
     GCC 16.2 + `s370_check`, and wired `CREXX_DECIMAL_BACKEND` detection into
     [`../ports/single-threaded/mainframe-build.crexx`](../ports/single-threaded/mainframe-build.crexx).
3. **Pillar 3 — `rxforge` Standalone Native & `wasm32` AOT Compiler, Pre-Forged Stdlib, & `.rxnative` Sidecar Retirement (`RXFORGE-01` — Completed):**
   - **Retired external `.rxnative` sidecar files:** Removed `<stem>.rxnative`
     filesystem auto-probing, `dlopen` sidecar loading, `--native`, `--no-native`,
     and `--compile-aot` from `rxvm` (`rxvmmain.c`, `rxvm_jit_auto.c`,
     `rxvm_jit_loader.c`), giving **RXVM Frontier** a clean single-file `.rxbin`
     execution model (interpreter + automatic background `--jit` + zero-`dlopen`
     static `rxvm_forge_package_v1` registration) and giving **`rxforge`** sole
     ownership of ahead-of-time compilation.
   - **Target-neutral 32-bit/64-bit `rxvm_auto_runtime_abi` & Pre-forged Standard
     Library Static Archives (`librxstdlib_forge.a` / `librxstdlib_forge_wasm.a`):**
     Reordered `rxvm_auto_runtime_abi` into a fixed-width scalar prefix
     (`0..65623`) + pointer-sized suffix (`RXVM_AUTO_ABI_PTR_BASE_OFFSET = 65624`),
     replaced dynamic callback-table shims with direct `rxvm_auto_cb_*` C
     exports, and enabled `rxforge --emit-lib` in the SDK build across all 7
     shipped standard-library packages (`library`, `classlib`, `classlib_native`,
     `rxfnsc`, `rxfnsg`, `rxfnsl`, `rexxscript` — 3,942 procedures in per-package
     members `library.o` .. `rexxscript.o` and `library.wasm.o` ..
     `rexxscript.wasm.o`). Linked `librxstdlib_forge.a` (`LINK_CREXX_FORGE_STDLIB=1`)
     directly into `rxvme` so stdlib BIFs execute natively from call 1 with zero
     sidecar files (`batches=0, stall_ms=0.00`).
   - **Standalone Native & `wasm32` AOT Compiler (`rxforge` & `crexx --forge`):**
     Delivered `bin/rxforge` (`rxforgemain.c`, `rxvmforge_entry.c`) and
     `crexx --forge [--lean]` emitting **(a)** single-file zero-LLVM native
     executables (`~60 ms` compile+link latency, automatic `META_PROVIDER` static
     RXPA archive discovery, linker dead-stripping of unused stdlib packages, and
     `--lean` single-threaded linking via `librxlean_forge.a` leaving `rxlean` /
     `librxlean.a` untouched at `351 KB`) and **(b)** V8-validated
     `wasm32-unknown-emscripten` relocatable objects and static archives
     (`rxforge --target=wasm32 --emit-obj|--emit-lib`), migrating all 4 AOT CTest
     suites (`test_rxvm_jit_aot.py`, `test_rxvm_decimal_regression_pack.py`,
     `test_rxvm_copy_cow_and_bytecopy.py`, `test_rxvm_safety_panics.py`).
4. **Pillar 4 — `rxwasm` WebAssembly Runtime & AOT Convergence (`RXWASM-01` — Completed):**
   - Unified [`../ports/ui-web-wasm/`](../ports/ui-web-wasm/CMakeLists.txt) and
     [`../ports/single-threaded/`](../ports/single-threaded/CMakeLists.txt) onto
     **`rxlean_lib`** (`librxlean.a`, `UTF8=ON, INT64=ON` + 64-bit WASM `i64`
     `mc_dec64`), delivering **(4a)** standalone **`rxwasm`** (`rxwasm.js` +
     `rxwasm.wasm`, **`377 KiB` raw / `145 KiB` gzipped wire size** under
     `MinSizeRel` LTO + `emmalloc`) alongside Asyncify browser UI Worker
     **`crexx_ui_vm`** (`crexx_ui_vm.mjs` + `crexx_ui_vm.wasm`).
   - Built **`librxlean_forge_wasm.a`**, made `compute_module_digest()` 32/64-bit
     architecture-neutral via constant-pool entry ordinals, lowered forged
     string/decimal/binary literals directly into deduplicated `.rodata` globals
     (`rxvm_auto_cb_load_rodata_str`), and wired full executable linking in
     **`rxforge --target=wasm32`** and **`crexx --forge --target=wasm32`** across
     CLI `.js`, ES6 Worker `.mjs`, and **100% pure zero-JS
     `wasi_snapshot_preview1` `.wasm`** (`-sPURE_WASI=1`, binding `aot_procs=706,
     batches=0` from `librxstdlib_forge_wasm.a`).
   - Added automated Node.js / ES6 Worker / pure-WASI CTest qualification
     ([`tests/test_rxwasm_convergence.py`](tests/test_rxwasm_convergence.py))
     verifying size budgets, capability degradation, Asyncify UI Worker turns,
     UTF-8 + `INT64`, untrappable safety panics, and full 5-section
     GDA/IEEE-754/Kahan/Knuth decimal parity (including hot WASM AOT signal deopt).
5. **Container Format Cutover & Header Feature-Flag Retirement (`RXBIN-008` — Completed):**
   - Bumped the binary container format from `007` to **`008`** (`BIN_VERSION "008"`,
     magic `"cReXx008"`, section magics `"RXM8"`/`"RXQ8"`/`"RXC8"`/`"RXD8"`/`"RXG8"`/`"RXI8"`
     in [`../binutils/rxbin008.c`](../binutils/rxbin008.c) and
     [`../binutils/rxgraph.c`](../binutils/rxgraph.c)) with no backward
     compatibility, ensuring any stale pre-`RXAS 1.0` `cReXx007` binary using
     old opcode numbering is immediately rejected at header check.
   - Retired `.rxbin` header `feature_flags` (`rxbin007_feature_flags`,
     `container_feature_flags`, and `--strict-caps` / `-s`), turning header offset
     `12..15` into an enforced reserved-zero field while keeping runtime
     capability ownership solely in the VM profile ([`rxvmcaps.h`](rxvmcaps.h)).
6. **Android & iOS `rxlean` Ports & Full 6-Capability Mobile Closure (`RXMOBILE-01`, `RXMOBILE-02` — Completed):**
   - Built native iOS (SwiftUI + `CrexxMobileCore.xcframework`) and Android
     (Jetpack Compose + JNI `libcrexxmobile.so`, 16 KiB page-aligned) apps in
     [`../ports/mobile/`](../ports/mobile/README.md) around a shared UTF-8 /
     VT100 / xterm 24-bit TrueColor terminal cell engine, dedicated-thread VM
     host, and static App-Store/Play-Store-safe `rxconsole` provider.
   - Added zero-OpenSSL Android JNI `javax.net.ssl.SSLSocket` TLS
     (`CREXX_TLS_ANDROID`, automatic worker `pthread` JNI attach/detach, RFC 6125
     `HTTPS` hostname + OS CA verification) alongside Apple `Network.framework`
     TLS, decoupled in-process `pthread` worker channels (`rxvmexecutor` +
     `rxvmchannel` provider 1 + `ByteEndpoint`, 8 MiB worker stacks, inherited
     context `output_writer`) from child-process spawning
     (`CREXX_VM_NO_PROCESS_SPAWN=1`), and enabled all 6 capability bands on
     mobile (`CORE DECIMAL FS_IO NET_TLS CONCURRENCY REFLECTION CLOCK`,
     `absent : none`).
   - Added dedicated embedded local-thread concurrency CTest qualification
     ([`tests/test_local_thread_concurrency.c`](tests/test_local_thread_concurrency.c)
     + [`tests/rexx/test_local_thread_concurrency.crexx`](tests/rexx/test_local_thread_concurrency.crexx),
     running 4 simultaneous host `rxvml_context` pthreads each driving inner
     multi-worker `TaskPool.local` decimal/UTF-8/`ByteEndpoint`/cancellation
     pools) and runtime-qualified 13/13 showcase self-tests + interactive
     `rxconsole` live on both `iPhone 17` iOS 26.4 Simulator and `crexx35`
     Android 15 Emulator. This closes the Release 1.0 interpreter feature
     surface ahead of post-Xmas QA and late tuning.

---

## 6. Post-Christmas Tightening & Phased Milestones to Release 1.0

| ID | Target Window | Deliverable & Acceptance Contract | Status |
| :--- | :--- | :--- | :--- |
| **Foundation (`ISA-1.0`, `VM-DECIMAL-02/64LIMB`, `JIT-NUMERIC-01`, `VM-COPY-01`, `LB-COPY-01`)** | Dec 2026 *(Completed `2026-12-08`)* | `RXAS 1.0` 530-opcode ISA (`STEP01a..07`: Two-Tier Aliasing, mandatory bounds safety & untrappable panics, `HALT` wrapped overflow, legacy + Level L optimizer proofs, `-132.4 KB` VM binaries); two-tier 62-bit Base-$10^{18}$ `mc_dec64` + GDA/IEEE/Kahan/Knuth regression pack; unboxed `f64` & inline 62-bit decimal LLVM IR; intra-worker COW `>64 B` buffers, byte-copy widening, and `rxc` `LB-COPY-01` child/receiver copy elision (`RexxCPS` `42.04 MCPS`, `CD` `7.82x` VM / `38.42x` AOT, `Portfolio-v3` `1.388x` VM / `2.222x` AOT). | **done on `develop`** |
| **Pre-Xmas Architecture Sprint (`RXVM-CLEANUP-01`, `RXDEC-HW-01`, `RXLEAN-01`, `RXFORGE-01`, `RXWASM-01`, `RXBIN-008`, `RXMOBILE-01..02`)** | **By `2026-12-24`** *(Completed `2026-12-09`)* | Land the complete stable multi-engine & decimal infrastructure before Christmas (closing the Release 1.0 interpreter feature surface): **(0)** `RXVM-CLEANUP-01` quickening retirement, zero-copy `CREXX_VM_COMPACT` `segment.binary` execution, & doc alignment (**done**); **(1)** `RXDEC-HW-01` portable `wasm32`/C99 `i64` `mc_dec64` + `ibm_bcd370` Packed BCD + `hw_dfp128` `Decimal64`/`Decimal128` (**done**); **(2)** `RXLEAN-01` `rxlean` CLI & self-contained `librxlean.a` (`351 KB` stripped macOS `arm64`, live Hercules `CMS31`/`TSO31` qualification, graceful capability degradation & `__CREXX_VM_*` runtime inquiry, 32-bit COW/4 KiB micro-slab & big-endian S/390 hardening — **done**); **(3)** standalone `rxforge` CLI (`crexx --forge [--lean]`), pre-forged 7-package `librxstdlib_forge.a` & `librxstdlib_forge_wasm.a` (`rxvme` zero-sidecar stdlib AOT), zero-LLVM native executables (`~60 ms` link), and `.rxnative` sidecar retirement (**done**); **(4)** `rxwasm` convergence (`377 KiB` raw / `145 KiB` gzipped `rxwasm.wasm` + `crexx_ui_vm.mjs` + `rxforge --target=wasm32` `.js`/`.mjs`/pure-WASI `.wasm` + Node/WASI CTest suite — **done**); **(5)** `RXBIN-008` `cReXx008` container bump & header `feature_flags` retirement (**done**); **(6)** `RXMOBILE-01..02` Android & iOS `rxlean` apps with all 6 capability bands (`REFLECTION`, `NET_TLS` via `Network.framework` / JNI `SSLSocket`, in-process `pthread` `CONCURRENCY`, `FS_IO`, `DECIMAL`, `CLOCK`), native ANSI consoles, & `local_thread_concurrency` CTest (**done**). | **done on `develop`** |
| **Post-Xmas Phase A — Platform & Sanitizer Qualification & `RFAM-R1` `P0` Closure (`ISA-1.0-CI`, `SAN-016`, `RXS-DIAG`, `RFAM-STEP-01..04`)** | Jan 2027 *(Beta 5 freeze `2027-01-31`)* | Land approved `RFAM-R1` `P0` Rexx-family ISA, `RXG8` `.extends`, above-ISA heap hooks, `rxfiber`, and RXPA/`appleevents` items (§7); ratify `RXAS 1.0` / `RXBIN 1.0` and the 3-engine + WASM lineup across all 5 hosted CI platforms; close Linux Valgrind Memcheck (`SAN-016`) and `rxvml_last_error()` hosted sanitizer gates (`RXS-DIAG-STEP08`); run guest CMS/TSO/z/OS (`rxlean` + `ibm_bcd370`) and browser/worker `rxwasm` qualification; freeze `RXAS 1.0` / `RXBIN 1.0` at Beta 5. | todo (post-Xmas) |
| **Post-Xmas Phase B — Tightening & Performance Tuning (`PERF-BETA6-01`, `LB-COPY-02..03`, `RFAM-STEP-05`)** | Feb – Mar 2027 *(Beta 6 freeze `2027-03-31`)* | Tighten and optimize on top of the frozen architecture: Frontier private load-time `execution_image` dispatch fusions; `rxforge` interprocedural/stdlib cross-module specialization, compile-time trimming, and WASM code-size/throughput tuning; `rxlean` S/370 code-density & working-memory tuning; `P1` Level N/O consumer uptake and evidence-gated `P2` `ICACHE`/async wake-tag evaluation (§7); optional approved `LB-COPY-02..03` / `PERF-NEXT-01` tracks. | todo (post-Xmas) |
| **Release 1.0 Qualification (`PERF-RELEASE1-01`)** | Apr 2027 *(RC1 `2027-04-15` → Rel 1 `2027-05-01`)* | Optimization freeze at Beta 6 (`2027-03-31`); exact-candidate multi-platform functional, sanitizer, and `Portfolio-v3` qualification across **RXVM Frontier**, **`rxforge`**, **`rxlean`**, and **`rxwasm`**; promote qualified `develop` to `master` and tag `v1.0.0`. | todo |

---

## 7. Release 1 Rexx-Family ISA, Concurrency & Event-Capability Closure (`RFAM-R1`, Approved `2026-12-26`)

Approved by Adrian on `2026-12-26` following the three-way architectural review
across `research/oorexx/` (Level O), `research/netrexx/` (Level N), Levels B/G/C
(`lib/rxfnsl/`, `langtools/`), and RXVM / `rxforge` / `rxlean` (`interpreter/`,
`binutils/`, `rxpa/`).

### Architectural Invariants & Approved Exclusions

- **No `struct value` or `struct stack_frame` bloat:** Preserve
  `sizeof(value) == 168` bytes (`160` bytes on `NUTF8`),
  `sizeof(stack_frame) == 176` bytes, and atomic-free, lock-free intra-worker
  `> 64` byte COW string/binary buffers (`VM-COPY-01a`). Dialect heap arenas
  (`OoHeap`, `nrxrt._heap` with slab-stable `ATTRLINK` + `OBJTYPE`, and Level G
  `Own<T>`/`Weak<T>`) remain modular above the ISA (`OP_OBJUNINIT_REG_STRING`
  marks an object register uninitialized for `CHECKINIT`/`ISINIT` and is never
  overloaded for finalization).
- **Unchanged `RXBIN 008` wire container:** All `P0` additions keep
  `BIN_VERSION "008"` (`cReXx008` / `RXG8`) unchanged. Appending
  `META_EXTENDS = 23` after `META_AUTOLOAD` in
  [`../binutils/include/rxbin.h`](../binutils/include/rxbin.h) preserves pool
  tags `0..22`, and capability-band base offsets in
  [`../binutils/include/rxops.h`](../binutils/include/rxops.h),
  [`../binutils/include/rxdefs.h`](../binutils/include/rxdefs.h), and generated
  `lib/rxfnsl/rxas/llrxascatalog.crexx` shift atomically via local C Stage-0 ->
  Stage-1 -> Stage-2 bootstrap before refreshing distribution `.rxbin` seeds.
- **Three-tier capability discovery (no `rxvmcaps.h` plugin pollution):**
  [`rxvmcaps.h`](rxvmcaps.h) (`__CREXX_VM_CAPS` in [`rxenv.c`](rxenv.c))
  remains strictly for orthogonal VM/ISA capability bands (`CORE`, `DECIMAL`,
  `FS_IO`, `NET_TLS`, `CONCURRENCY`, `REFLECTION`, `CLOCK`). Host/OS providers
  (`rxappleevents`, UI, IPC) advertise execution constraints through RXPA
  procedure capability flags and `ADDRESS` environment inquiry.
- **Evidence-gated `P2` exclusions:** Three-operand four-way monotonic inline
  caching (`ICACHE rTargetProc, rEpochKey, fMissResolver`) and
  `rxpa_host_services_v1` `alloc_wake_tag`/`signal_wake_tag` asynchronous host
  migration remain deferred to **`P2`**, gated on post-`P1` Release benchmark
  measurements (`ORX-STEP-06`) and Adrian's performance verdict.

### Acceptance Criteria (`RFAM-AC-01` – `RFAM-AC-08`)

| Criterion | Priority | Observable Pass Condition & Maintained Check |
| :--- | :-: | :--- |
| **`RFAM-AC-01`** (*`RXOP_CAP_CORE` Bitwise, Modular & Masked-Signal Ops*) | **P0** | Add `IUSHR` (`RRR`, `RRI`; unsigned logical right shift `((uint64_t)op2) >> op3`, terminal panic outside `[0..63]`), `ISEXT` (`RRI`; sign-extend low `1..64` bits of `op2`, terminal panic outside `[1..64]`), wrapping 64-bit two's-complement `IADDW`, `ISUBW`, `IMULW` (`RRR`, `RRI`; `RXSC_NONE`, never raising `OVERFLOW_UNDERFLOW`), and bitmask trappable-signal bracket `SIGPUSHM_INT` (`I`), `SIGCATCHM_ID_REG_INT` (`LRI`), `SIGPOPM_INT` (`I`) (`FLG_OPT_BARRIER`, rejecting terminal/untrappable panic bits). Fix `rxops.h` `ISHR` description to state signed arithmetic right shift. Verify across `rxtvm`, `rxbvm`, `rxlean`, `rxwasm`, `rxforge`, and `llrxascataloggen`. |
| **`RFAM-AC-02`** (*`RXG8` Single Class Inheritance & Interface Extension*) | **P0** | Support `.meta "ns.Sub"="ns.Base" .extends` (`META_EXTENDS = 23` in `rxbin.h`) and activate `RX_GRAPH_REL_INHERITS_CLASS = 2` (both `CLASS`, out-degree `<= 1` + Kahn acyclic + root-to-leaf `dispatch_view` inheritance) and `RX_GRAPH_REL_EXTENDS_INTERFACE = 3` (both `INTERFACE`, Kahn acyclic DAG; mismatched or undeclared kinds rejected) across `rxgraph.c`, C `rxas`/`rxas-boot`, pure-Rexx `llrxas`/`llrxgraph`/`llbinmeta`, `ISTYPE`, `RESOLVEMETHOD`, and `rxforge` `RF-AC5` reachable-method selection (`RXBIN 008` wire version unchanged). Verify `test_rxgraph`, multi-level dispatch, negative cycle/multi-base/kind-mismatch rejection, and `rxforge -s` dead-method stripping. |
| **`RFAM-AC-03`** (*Above-ISA Heap Root & Checkpoint Hooks*) | **P0** | Reserve `RXFLAG_HEAP_HANDLE` in `rxflags.h` (`SETFLAGS`-writable), implement mandatory core bindings `_rxroots.collect_handles(expose out = .binary) -> .int` (exact scan of initialized `RXFLAG_HEAP_HANDLE` registers across active + parked `rxfiber` frames, including spilled `rxforge` AOT call frames, writing unique 8-byte little-endian `int64` handle IDs) and `_rxcheckpoint.arm(symbol = .string) -> .int` + `_rxcheckpoint.pending() -> .int` backed by 1-bit `RXVM_ATTN_CHECKPOINT` merged into RXVM/`rxforge` back-edge & call-entry polls (`< 1` KB C, zero `copy_value()` overhead). Verify zero false retention after frame exit, survival across nested/forged frames and fibers, and re-entrancy-safe clause-checkpoint drain. |
| **`RFAM-AC-04`** (*Two-Tier Concurrency: `rxfiber` in `RXOP_CAP_CORE`*) | **P0** | Add `FIBERFORK_REG_REG_INT_REG` (`RRIR`: `status, out_child_id, mode, payload` for `REPLY` frame detach returning `payload` to `frame->parent`) and `FIBERFORK_REG_REG_PROC_REG` (`RRPR`: `status, out_child_id, entry_proc(), payload` for async procedure spawn so `rxlink --gc-procs` retains `entry_proc()`, `out_child_id` stays pure-`W` in `rxas-catalog-liveness.h`, and `rxforge` binds `entry_proc()` directly), `FIBERPARK_REG_REG_REG` (`RRR`: park on `wake_tag` + optional `CLOCK` `timeout_us` over unified `rxvm_wait_table`), and `FIBERYIELD_REG_REG` (`RR`: wake parked `wake_tag` waiters + cooperative runnable rotation) to `RXOP_CAP_CORE` (`0..446`, shifting `OP_MAX_INSTRUCTIONS` to `546`; `< 2` KB C99, lazy `rxvm_fiber_table` init, zero OS threads/atomics). Enforce `c_entry_root_frame` C-callback pin rejection, `rxforge` `AUTO_EXIT_DEOPT_PC` frame materialization/unwind on park, and deterministic catchable deadlock trap when `runnable == 0 && pending_external_waits == 0`. Verify identically on `rxtvm`, `rxbvm`, freestanding `rxlean`, `rxwasm`/WASI, and `rxforge`, plus interoperability with Tier-2 `CHAN*` (`529..534`) workers. |
| **`RFAM-AC-05`** (*RXPA Thread-Affinity Caps & `.native.json` Forge Link*) | **P0** | Keep `rxvmcaps.h` (`__CREXX_VM_CAPS`) strictly for VM/ISA bands. Add `RXPA_PROCEDURE_CAP_MAIN_THREAD` and `RXPA_PROCEDURE_CAP_ASYNC_WAITABLE` to `rxpa/crexxpa.h` (enforcing fail-fast or embedder main-thread trampoline on worker `rxvm_context` threads). Extend `rxpa/RXPluginFunction.cmake` (`add_rxpa_provider_package`) to emit `system_libs` / `frameworks` in `<provider>.native.json` and teach `rxforgemain.c:collect_static_providers()` to consume `<provider>.native.json` (`link_files` + `system_libs`) across macOS, Linux, and Windows. |
| **`RFAM-AC-06`** (*`lib/plugins/appleevents` Hardening & Pure-Rexx QA*) | **P0** | Harden `lib/plugins/appleevents/`: portable TLS macro + OOM signal + safe arg/binding handling & `RXPA_PROCEDURE_CAP_MAIN_THREAD` in `provider.c`; multi-line stdout/stderr emission and `ERROR` vs `FAILURE` condition distinction in `rxappleevents_address.crexx`; declarative `SYSTEM_LIBS "-framework Foundation" "-framework AppKit"` verified with both `rxcpack` and `crexx --forge`; replace `run.sh` with a pure-Rexx test harness per `AGENTS.md`; fold enduring docs into `appleevents.md`/`README.md` and remove `rxAppleEvents-implementation.md` (coordinating any `CMakeLists.txt` edit with the active `.py -> .crexx` migration owner). |
| **`RFAM-AC-07`** (*`P1` Dialect Uptake Verification*) | **P1** | Verify representative Level N (`NetRexx` `.extends`, `IUSHR`/`I*W`, `SIG*M`, `protect` over `rxfiber`) and Level O (`ooRexx` `_rxroots`/`_rxcheckpoint` `UNINIT`, `REPLY`/`Message~start`/`GUARD WHEN` over `rxfiber`) consumers end-to-end across `rxbvm`, `rxtvm`, `rxlean`, and `rxforge`. |
| **`RFAM-AC-08`** (*Evidence-Gated `P2` `ICACHE` & Async Wake-Tag Host I/O*) | **P2** | Gate 3-operand 4-way monotonic `ICACHE rTargetProc, rEpochKey, fMissResolver` and `rxpa_host_services_v1` `alloc_wake_tag`/`signal_wake_tag` async host migration on measured post-`P1` Release benchmark evidence (`ORX-STEP-06`) and Adrian's performance verdict. |

### Sequenced Implementation Steps & Dependencies

1. **`RFAM-STEP-01` (`P0`, covers `RFAM-AC-01`, `RFAM-AC-02`; locked 1:1 with `agy-compilers` — *Slice A & Slice B completed locally on `develop`*):**
   - **Slice A (`crexx-rxvm-infra`):** Land C `binutils/` (`rxops.h` core ops, `rxbin.h` `META_EXTENDS = 23`, `rxgraph.c` Pass-2 `INHERITS_CLASS=2` / `EXTENDS_INTERFACE=3` + topological `dispatch_view` fill, `rxflags.h` `RXFLAG_HEAP_HANDLE`, `rxcore_bindings.*` / `rxcore_roots_decl.c` `_rxroots.collect_handles` & `_rxcheckpoint.arm`/`pending`), `tools/generate-rxas-catalog.c` (`core_methods` + `R`/`W` operand masks), C `assembler/` (`rxas` + `rxas-boot` `.meta "Sub"="Base" .extends`), and `interpreter/` + `rxforge/` (`ISTYPE`, `RESOLVEMETHOD`, `RF-AC5`), rebuilding via local C Stage-0 -> Stage-1 -> Stage-2 bootstrap before refreshing `CREXX_RXBIN_HOST` seeds.
   - **Slice B (`agy-compilers`):** Land pure-Rexx `lib/rxfnsl/rxas/{llrxas,llrxbin,llrxgraph,llrxi1capsule,llrxi1splice,llrxlink}.crexx`, `lib/rxfnsl/assemble/llrxasassemble.crexx`, `langtools/common/llbinmeta.crexx` for `META_EXTENDS = 23` / `.extends`, and `_rxroots` + `_rxcheckpoint` mandatory-provider lookup in `llbsymbols.crexx` and `llgsymbols.crexx`.
2. **`RFAM-STEP-02` (`P0`, covers `RFAM-AC-03`; depends on `RFAM-STEP-01` — *Completed locally on `develop`*):**
   - Implement `RXFLAG_HEAP_HANDLE`, mandatory core bindings `_rxroots.collect_handles(expose out = .binary) -> .int` and `_rxcheckpoint.arm(symbol = .string) -> .int` + `_rxcheckpoint.pending() -> .int`, and merged 1-bit `RXVM_ATTN_CHECKPOINT` across RXVM Frontier, `rxlean`, `rxwasm`, and `rxforge`.
3. **`RFAM-STEP-03` (`P0`, covers `RFAM-AC-04`; depends on `RFAM-STEP-01..02` — *Completed locally on `develop`*):**
   - Implement lazy C99 `rxvm_fiber_table` + `rxvm_wait_table` (`FIBERFORK` `RRIR`/`RRPR`, `FIBERPARK`, `FIBERYIELD`), `c_entry_root_frame` C-callback guard, `_rxroots` parked-fiber traversal, `rxforge` `AUTO_EXIT_DEOPT_PC` park unwind, and deterministic deadlock detection; verified across `rxtvm`, `rxbvm`, `rxlean`, and `rxforge` + focused ASan (`tools/asan-run.sh`).
4. **`RFAM-STEP-04` (`P0`, covers `RFAM-AC-05`, `RFAM-AC-06`; coordinates `lib/plugins/appleevents/CMakeLists.txt` with `.py -> .crexx` migration owner — *Completed locally on `develop`*):**
   - Land `rxpa/crexxpa.h` `MAIN_THREAD`/`ASYNC_WAITABLE` (+ `rxvml_set_context_main_thread_executor`), `<provider>.native.json` `system_libs` in `rxpa/RXPluginFunction.cmake` + `rxforgemain.c`, and `lib/plugins/appleevents/` hardening + pure-Rexx test migration + `crexx --forge` check.
5. **`RFAM-STEP-05` (`P1` / `P2` Gate, covers `RFAM-AC-07`, `RFAM-AC-08`; depends on `RFAM-STEP-01..04`):**
   - Qualify Level N and Level O consumers across all engines (`P1`), then run profiling-off Release benchmarks (`ORX-STEP-06`) and stop for Adrian's verdict before any `P2` `ICACHE` or async wake-tag host work.

---

## 8. `rxnano` Ultra-Compact Freestanding & XIP Engine (`RXNANO-01`, Approved `2026-12-27`)

Approved by Adrian on `2026-12-27` to complement `rxvm` (Frontier), `rxforge`,
and `rxlean` with an ultra-compact, freestanding, XIP-capable **`RXAS 1.0` /
`RXBIN 008` compliant** virtual machine (`interpreter/rxnano/`) prioritizing
minimum code size and minimum runtime RAM over dispatch speed across
smartwatches and microcontrollers (split XIP Flash + `16–64 KB` SRAM on ARM
Cortex-M0+/M4/M33 and RISC-V), freestanding `wasm32`, retro 16/32-bit systems,
and contemporary 24-bit VM/370 CMS (`512 KB – 1 MB` virtual machines).

### Architectural Scope, Capabilities & Approved Exclusions

- **Standalone engine (`interpreter/rxnano/`):** Leaves `rxvm`, `rxlean`, and
  `rxforge` (`rxvmintp.c`, `rxvalue.h`) untouched while directly including
  [`../binutils/include/rxops.h`](../binutils/include/rxops.h),
  [`../binutils/include/rxflags.h`](../binutils/include/rxflags.h),
  [`../binutils/include/rxjtable.h`](../binutils/include/rxjtable.h), and
  [`../rxpa/crexxpa.h`](../rxpa/crexxpa.h) in the portable C89/C99 common
  subset (strict-alignment & endian-neutral).
- **Capability profile (`__CREXX_VM_PROFILE="rxnano"`):** Implements **100% of
  `RXOP_CAP_CORE` (`0..446`, including `_rxparse` `PARSEPLAN`, `.extends`
  `RXG8` single class inheritance & interface DAGs, `_rxroots`,
  `_rxcheckpoint`, and cooperative `rxfiber`)** + **100% of `RXOP_CAP_DECIMAL`
  (`447..495`)** + **optional VFS-backed `RXOP_CAP_FS_IO` (`496..506`) and
  `CLOCK` (`269..271`)**. `NET_TLS`, OS-thread `CONCURRENCY`, and `REFLECTION`
  (`507..545`, plus `FS_IO` when `host_ops.vfs_open == NULL`) gracefully raise
  catchable `RXSIGNAL_NOT_IMPLEMENTED` (`12`).
- **Two-layer RXPA & zero-global native bindings:** Context-explicit
  `rxnano_register_function(vm, name, fn)` requires zero globals; Layer 1
  provides the opaque-handle `crexxpa.h` `rxpa_initctx` /
  `rxpa_host_services_v1` callbacks directly over `nano_value *` (`frame->locals`
  is already `nano_value **`, zero marshaling) using a single stack-saved
  `_Thread_local` active-call pointer (`NULL` when idle, and compiled out
  completely under `-DRXNANO_NO_LEGACY_RXPA=1`); Layer 2 (optional
  `-DRXNANO_ENABLE_DLOPEN=ON` on POSIX/Windows, `0 B` on watches/MCUs/CMS)
  layers `dlopen`/`LoadLibrary` (`_initfuncs` + `_rxpa_query_v2`) onto Layer 1
  via `rxnano_host_ops.resolve_provider`.
- **Delivery & packaging:** Standard `cmake --install` installs `bin/rxnano`,
  `librxnano.a`, `include/rxnano.h`, and `bin/rxnano-pack.rxbin`. `rxnano` is
  intentionally excluded from the minimal `core-vm` bootstrap stage until
  explicit bootstrap requirements exist.

### Acceptance Criteria (`RXNANO-AC-01` – `RXNANO-AC-05`)

| Criterion | Observable Pass Condition & Maintained Check |
| :--- | :--- |
| **`RXNANO-AC-01`** (*Freestanding `16 B`/`24 B` `nano_value` & Dual-Ended Fixed-Buffer Arena*) | `sizeof(nano_value) <= 16` on ILP32 and `<= 24` on LP64; zero mandatory `malloc` and zero VM-state globals (`rxnano_init(vm, buf, bytes, &host_ops)` grows LIFO call frames upward without `baselocals[]` and a zero-alignment-waste segregated/coalescing heap downward; `rxnano_rxpa.c` retains only one C-stack-saved `_Thread_local` active-call pointer strictly for `crexxpa.h`'s context-free C callbacks, compiled out completely to `0 B` `.data`/`.bss` under `-DRXNANO_NO_LEGACY_RXPA=1`); preserves 64-bit `rxinteger`, zero-copy `NANO_CSTR`, lazy `nano_composite` multi-facet writes (`ITOS_REG` + `int`), pointer-stable `ATTRLINK`/`REFMAKE`, and `RXFLAG_HEAP_HANDLE`. Verified by `rxnano_unit` under ASan + UBSan (`alignment`). |
| **`RXNANO-AC-02`** (*16-Bit Width-Flagged Bytecode, `.jtable` Backpatching, & Zero-Copy XIP `.rxnbin`*) | Encode 546 opcodes in 10 bits + three 2-bit operand-width flags `(w3,w2,w1)` in `uint16_t` headers with alignment-safe `2×uint16_t` (`i32`) / `4×uint16_t` (`i64`/`f64`) immediates. Support both **(2A)** 2-pass streaming `RXBIN 008` varint → `uint16_t` transcoding + `L` / `proc.start` / `.jtable` (`LINEAR`, `OPENHASH`, `ACPH`) target backpatching (extracting only `META_INITIALIZER`, `META_PROVIDER`, and optional `--keep-lines` `(hw_pc, line)` pairs from `RXD8`) and **(2B)** endian-tagged (`"RXNL"`/`"RXNB"`) pre-packed `.rxnbin` (`tools/rxnano-pack.crexx`) executing directly from `PROT_READ` / XIP Flash memory with zero writes and zero SRAM code/literal copies (`-DRXNANO_XIP_ONLY=1` strips LZSS/.rxbin reader while keeping `.rxnbin` explicit & autoload CLI loading working). |
| **`RXNANO-AC-03`** (*Table Pre-Decoder, `~195`-Case `CAP_CORE` Switch, & Two-Layer RXPA*) | `const rxnano_op_desc[546]` (`3,276 B`) pre-decodes variable-width operands and materializes immediate/pool values into stack temps, routing all 546 opcodes through ~195 `subop`-parameterized switch cases. Verify bit-for-bit stdout/RC parity against `rxbvm` across `CAP_CORE` (`0..446`, `RFAM-R1` `P0` ops, `.extends` direct `RXG8` dispatch, `_rxparse` + `rxparse.cursor`, `_rxroots`, `_rxcheckpoint`, `rxfiber`), static RXPA bindings, and optional `rxnano_dlopen` loading of unmodified `.rxplugin` DSOs. |
| **`RXNANO-AC-04`** (*Portable Zero-`decNumber`, Zero-`__uint128_t` Decimal & VFS `FS_IO`*) | Inline `uint64_t` `DIGITS 1..9` fast path (`1..18` digits stored in `0` heap bytes; default initial `DIGITS 18`, `CASE_LOWER`, `NUMERIC_STANDARD_COMMON`) + compact base-$10^4$ (`uint16_t` limb, 32-bit `uint32_t` ALU) arbitrary-precision & `DPOW` engine (optional `RXNANO_DECIMAL_BCD370` on S/370) + `rxnano_host_ops` VFS `FOPEN..FERROR`. Verify exact parity on `interpreter/tests/tests_decimal.rxas` (71 checks, 0 errors across direct `.rxbin` and 32 KiB fixed-arena LE/BE `.rxnbin`) and strategic decimal (`DIGITS 1..9`, `18`, `34`, `50`, classic/ANSI rounding, whole/fractional `DPOW`), string/UTF-8, and file I/O fixtures with zero `decNumber` linked. |
| **`RXNANO-AC-05`** (*Binary Footprint & Freestanding Cross-Target Verification*) | Verify stripped `-Oz` `rxnano` core footprint (`< 65 KiB` on 32-bit ARM Thumb-2 XIP, `< 75 KiB` on ARMv6-M Cortex-M0+ Thumb-1, `< 95 KiB` on 32-bit RISC-V and 64-bit host core, `< 105 KiB` on uncompressed freestanding `wasm32`) using committed `interpreter/rxnano/freestanding/` target headers and harnesses (`-DRXNANO_XIP_ONLY=1 -DRXNANO_NO_LEGACY_RXPA=1`), including bare-metal QEMU execution inside a `<= 32 KiB` fixed SRAM arena on ARM Thumb-2 and 32-bit RISC-V (with Cortex-M0+ soft-float and 24-bit VM/370 CMS execution remaining open until target soft-float runtime / Hercules CMS qualification). |

### Sequenced Implementation Steps (*Completed locally on `develop`*)

1. **`RXNANO-01.1` (`RXNANO-AC-01` — *Completed locally on `develop`*):** Implemented `rxnano.h`, `rxnano_internal.h`, `rxnano_value.c`, and `rxnano_mem.c` (freestanding dual-ended arena, `16 B` ILP32 / `24 B` LP64 `nano_value`, `NANO_CSTR`, `nano_obj`, `nano_composite`, `nano_ref_cell`; verified by `rxnano_unit` across Release, Debug, and ASan+UBSan `alignment`).
2. **`RXNANO-01.2` (`RXNANO-AC-02`; depends on `01.1` — *Completed locally on `develop`*):** Implemented `rxnano_load.c` (streaming `RXBIN 008` reader, 2-pass `uint16_t` transcoder + `LINEAR`/`OPENHASH`/`ACPH` `.jtable` backpatcher, direct `RXG8` reader, zero-copy `PROT_READ` / Flash XIP `.rxnbin` mounter, and `RXNANO_XIP_ONLY` `.rxnbin` routing) and pure-Rexx `tools/rxnano-pack.crexx` (`--endian=le|be`, `--keep-lines`).
3. **`RXNANO-01.3` (`RXNANO-AC-03`; depends on `01.1..01.2` — *Completed locally on `develop`*):** Implemented `rxnano_ops_table.c` (`546 × 6 B` const pre-decoder), `rxnano_parse.c` (`PARSEPLAN` + `rxparse.cursor` core native object provider), `rxnano_rxpa.c` (`rxnano_register_function`, `_Thread_local` `crexxpa.h` bridge, `-DRXNANO_NO_LEGACY_RXPA=1` zero-global mode, and optional `rxnano_dlopen.c`), and `rxnano_exec.c` (`CAP_CORE` `0..446`).
4. **`RXNANO-01.4` (`RXNANO-AC-04`; depends on `01.1..01.3` — *Completed locally on `develop`*):** Implemented `rxnano_decimal.c` (`CAP_DECIMAL` `447..495`: zero-`decNumber`, zero-`__uint128_t` Tier-1 `uint64_t` + Tier-2 base-$10^4$ `uint16_t`-limb engine), VFS `FS_IO` (`496..506`), and `rxvm`-coherent CLI driver `rxnano_main.c` (`--autoload`/`-n`, `-l`, `--provider-path`, `-p`/`--plugin`, `-c`/`--license`, `--arena`/`--arena-kb`, `--fixed-arena`, `--mem-stats`).
5. **`RXNANO-01.5` (`RXNANO-AC-05`; depends on `01.1..01.4` — *Published on `develop` at `28c9a2b8a`; Cortex-M0+ soft-float & Hercules CMS runtime checks open for target platform QA*):** Wired CMake targets (`rxnano_lib`, `rxnano`, `rxnano_pack_bin`) and `cmake --install` artifacts (`bin/rxnano`, `librxnano.a`, `include/rxnano.h`, `bin/rxnano-pack.rxbin`), CTests (`rxnano_unit`, 4-way `rxnano_parity` including `interpreter/tests/tests_decimal.rxas`), `tools/sanitizer-memory-tests.json`, and committed freestanding cross-target headers & QEMU `<= 32 KiB` SRAM harnesses under `interpreter/rxnano/freestanding/`.

---

## 9. Pre-Release-1 VM Cross-Fertilization, Nano Foundations, Nano-Forge & VM/370 Demonstrator (`NFG-01`, Approved `2026-12-28`)

### 9.1 Pre-Release-1 VM Cross-Fertilization Strategy

During the pre-Release-1 performance engineering period, empirical findings from
each VM tier (`rxvm` Frontier, `rxlean`, `rxnano`, and `rxforge`) cross-fertilize
across the runtime family before locking Release 1 ABIs:

1. **`.rxnbin` as a Candidate Universal Executable Container:** `rxnano`'s
   endian-tagged (`RXNL`/`RXNB`), 8-byte-aligned `.rxnbin` representation
   (10-bit opcode + three 2-bit operand-width flags `(w3,w2,w1)` in `uint16_t`
   headers, pre-backpatched `L`/`proc.start`/`.jtable` halfword offsets, and
   `const` literal slices) eliminates startup LZSS/varint expansion and cuts
   in-memory bytecode by `~4x` (`0 B` private RAM under `mmap`/XIP/CMS `DCSS`),
   making it a candidate standard container across all Release 1 VMs.
2. **Heap-Sidecar Register Compaction (`168 B` → `16 B`/`24 B`) & Single-Array
   Call Frames:** Replacing wide multi-facet inline registers and duplicate
   `baselocals[]`+`locals[]` arrays with a single-facet tagged value plus lazy
   heap sidecars (`nano_obj`, `nano_composite`, zero-copy `NANO_KIND_CSTR`, and
   heap-header/VM-ring UTF-8 rune cursors) shrinks call frames and object arrays
   by `~6x–7x` for L1D cache locality in Frontier `rxvm` and `rxforge` as well.
3. **Zero-`.bss` Dynamic/Const AOT Metadata & Pre-Forge Procedure GC:**
   Replacing `rxvm_jit_auto.c`'s `5.15 MiB` fixed `g_main_auto_state` `.bss`
   and monolithic `library.o` function tables with exact-sized `.rodata`
   procedure descriptors and `rxlink -s --no-inline --gc-procs` pre-shaking
   applies back to Frontier `rxforge` as well as Nano-Forge.

### 9.2 Scope, Capabilities, Platforms, Delivery & Approved Exclusions (`NFG-01`)

Approved by Adrian on `2026-12-28` to complete `rxnano` string/decimal
foundations and build **Nano-Forge (`rxforge --runtime=rxnano`)** across **three
code-generation backends (`C90`, `LLVM`, and Direct-to-VM/370-CMS-`MODULE` with
real S/370 register allocation)** leading into a live **VM/370 CMS Demonstrator**:

- **UTF-8 cursor caching in `rxnano` (sizes accepted by Adrian, 2026-12-28).**
  Keep `sizeof(nano_value)` unchanged (`16 B` ILP32 / `24 B` LP64) and add
  no cursor storage to ASCII strings. Non-ASCII heap strings carry a
  four-byte-aligned `12 B` tail for the character count, character position
  and byte position. Caching the count avoids recounting characters during
  indexing. Read-only XIP literals use four VM-owned slots. Each slot also
  holds the address and byte length to identify the slice. Together the slots
  occupy `96 B` on Mac ARM64.
- **Selectable `rxnano` decimal backends (`-DRXNANO_DECIMAL_BACKEND=nano|full|bcd370`):**
  Retain `0`-heap Tier-1 `NANO_KIND_DEC_INLINE` (`1..18` digits) across all
  backends; select between **`nano`** (default `< 5 KB` base-$10^4$ Tier-2),
  **`full`** (`decNumber`-backed arbitrary precision allocated via `rxnano`'s
  arena for high-throughput `DIGITS > 18`), and **`bcd370`** (System/370 16-byte
  Packed Decimal `AP`/`SP`/`MP`/`DP`/`SRP` up to 31 digits with portable C BCD
  execution on non-S/370 hosts and hardware S/370 BCD instructions on S/370 &
  z/Arch, promoting `> 31` digits to Tier-2).
- **Nano-Forge (`rxforge --runtime=rxnano`) over shared `rxvm_jit_auto.c` IR:**
  Reuses `rxvm_jit_auto.c`'s CFG, SSA scalar unboxing (`RXVM_AUTO_REG_UNBOXED`,
  `UNBOXED_F64`), `needs_warm_frame == 0` proofs, and `must_retain_full` deopt
  closure over a zero-`.bss` `rxnano_forge_rt` runtime bridge (with `.rxnbin`
  XIP fallback for cold/deopt procedures, interpreter dead-stripping when
  deopt-free under `-s`, and automatic `rxlink --gc-procs` stdlib pruning):
  1. **`C90` Backend (`--runtime=rxnano --target=c90`):** Emits portable ISO C90
     / freestanding C source (and compiles to native executable when `-o` is not
     `.c`), targeting desktop `cc`, `arm-none-eabi`, `riscv32`, `wasm32`, and
     mainframe C toolchains with zero LLVM dependency.
  2. **`LLVM` Backend (`--runtime=rxnano`, `--target=native|wasm32`):** Lowers
     `rxvm_auto_proc_desc[]` directly through `rxvm_jit_orc` over `16 B`/`24 B`
     `nano_value` layout to native `.o` / executable or `.wasm`.
  3. **Direct-to-VM/370-CMS-`MODULE` Backend (`--runtime=rxnano --target=cms370`):**
     Performs linear-scan S/370 register allocation across `R2..R10` (single
     32-bit GPRs + native `BCT` for 32-bit-proved scalars/pointers, up to 4
     even-odd pairs `(R2,R3)..(R8,R9)` for 64-bit `rxinteger`, rolling `R12`
     4 KB chunk base register, `R11` VM/frame context, `R13` save/spill frame,
     and S/370 Packed Decimal / runtime vector calls) and emits authentic S/370
     big-endian machine code (`RR`/`RX`/`RS`/`SI`/`SS`) directly into a CMS
     `MODULE` image without invoking an external assembler or C compiler at
     forge time.
- **Approved exclusions:** Frontier `rxvm`/`rxlean` value layout remains
  unchanged during `NFG-01` (cross-fertilization into Frontier `rxvm` is a
  subsequent milestone); excluded `rxnano` capability bands (`NET_TLS`, OS-thread
  `CONCURRENCY`, `REFLECTION`) keep raising catchable `NOT_IMPLEMENTED` (`12`).

### 9.3 Acceptance Criteria (`NFG-AC-01` – `NFG-AC-06`)

| Criterion | Observable Pass Condition & Maintained Check |
| :--- | :--- |
| **`NFG-AC-01`** (*Zero-Register-Cost Standard UTF-8 Cursor Cache in `rxnano`*) | `sizeof(nano_value)` remains `16 B` (ILP32) / `<= 24 B` (LP64) and ASCII `nano_str` size is unchanged. Check the `12 B` non-ASCII cursor and four XIP slots (`96 B` on Mac ARM64). Forward, backward and random UTF-8 indexing (`SUBSTR`, `STRCHAR`, `POS`, `LENGTH`) over multi-byte heap strings and `PROT_READ` XIP literals matches `rxbvm` bit for bit. A sequential scan of N characters takes `O(N)` total time. Check with `rxnano_unit` and `rxnano_parity` under Release, Debug and ASan+UBSan. |
| **`NFG-AC-02`** (*Selectable `rxnano` Decimal Backends: `nano`, `full`, `bcd370`*) | `-DRXNANO_DECIMAL_BACKEND=nano\|full\|bcd370` builds cleanly warning-free, reports `__CREXX_VM_DECIMAL` (`nano_dec`, `nano_decnumber`, `nano_bcd370`), keeps arena-bounded allocation (`--fixed-arena` OOM containment), and passes all 71 checks of `interpreter/tests/tests_decimal.rxas` plus `DIGITS 9, 18, 31, 34, 50` parity checks across all three backends (`rxnano_decimal_backends` CTests + ASan+UBSan). |
| **`NFG-AC-03`** (*Nano-Forge Zero-`.bss` Runtime & `C90` Backend*) | `rxforge --runtime=rxnano --target=c90` emits strict ISO C90 (`-std=c90 -pedantic` clean, `0 B` mutable globals in generated AOT module) and links standalone executables against `librxnano` (pruning unreachable stdlib procedures via `rxlink --gc-procs` and dead-stripping `nano_exec_loop` on deopt-free `-s` units while preserving `.rxnbin` XIP deopt fallback where needed). Passes `rxnano_forge_parity` across integer, decimal, string/UTF-8, `.extends` OOP, `.jtable`, `rxfiber`, and native RXPA fixtures + ASan. |
| **`NFG-AC-04`** (*Nano-Forge `LLVM` Backend over `16 B`/`24 B` `nano_value`*) | `rxforge --runtime=rxnano` (native `.o`/executable and `--target=wasm32` when LLVM wasm32 is enabled) lowers `rxvm_auto_proc_desc[]` directly via `rxvm_jit_orc` using `nano_value` (`16 B`/`24 B`) and `nano_obj` layouts, matching `rxbvm` and `C90` Nano-Forge output bit-for-bit across `rxnano_forge_parity` with stripped single-module native executable footprint `<= 250 KiB` on disk and `<= 2.5 MiB` peak RSS (vs. Frontier `rxforge`'s `2.19 MB` disk / `7.31 MB` RSS floor). |
| **`NFG-AC-05`** (*Direct-to-VM/370-CMS-`MODULE` S/370 Register-Allocating Backend*) | `rxforge --runtime=rxnano --target=cms370` performs real S/370 GPR allocation (`R2..R10` single GPRs / even-odd 64-bit pairs, rolling `R12` 4 KB chunk base, `R13` spill frame) and emits valid big-endian S/370 instructions (`RR`/`RX`/`RS`/`SI`/`SS`, zero ESA/zArch-only opcodes when targeting pure S/370) packaged into a valid CMS `MODULE` header + image. Verified by maintained structural S/370 machine-code/register-allocation witness & disassembler validator CTest (`rxnano_forge_cms370`). |
| **`NFG-AC-06`** (*Live Hercules VM/370 CMS Demonstrator*) | Stage and execute both `rxnano` (`bcd370` + CMS host ops) and a directly forged `rxforge --runtime=rxnano --target=cms370` `MODULE` on a live Hercules CMS guest via Mainframe Operator, verifying expected stdout, return code `0`, and memory headroom inside the CMS virtual machine. |

### 9.4 Sequenced Implementation Steps

1. **`NFG-STEP-01` (`NFG-AC-01`, `NFG-AC-02` — *Completed locally on `develop`*):** Recorded `NFG-01` plan & cross-fertilization notes; implemented standard hybrid UTF-8 cursor caching (`nano_str` non-ASCII 12-byte cursor tail + `rxnano_vm` 4-slot MRU XIP cursor ring) and `-DRXNANO_DECIMAL_BACKEND=nano|full|bcd370` in `interpreter/rxnano/` with unit, parity, decimal-backend, and ASan+UBSan checks.
2. **`NFG-STEP-02` (`NFG-AC-03`; depends on `STEP-01` — *Completed locally on `develop`*):** Implemented zero-`.bss` `interpreter/rxnano/rxnano_forge_rt.{h,c}`, strict `-std=c90 -pedantic` ISO `C90` emitter (`--runtime=rxnano --target=c90`), `.rxnbin` XIP deopt fallback (`rxnano_forge_interp.c`), deopt-free interpreter dead-stripping (`121 KiB` stripped binary, `1.44 MiB` peak RSS), static RXPA archive bridge (`rxnano_rxpa_static.c`), and `rxlink --gc-procs` pre-pass in `rxforge`.
3. **`NFG-STEP-03` (`NFG-AC-04`; depends on `STEP-02` — *Completed locally on `develop`*):** Implemented direct `LLVM` Nano layout lowering in `rxvm_jit_orc` (`interpreter/jit/rxvm_jit_nano_orc.inc`, `--runtime=rxnano` native & `wasm32`) and qualified `rxnano_forge_parity` across C90 and LLVM backends (`121 KiB` stripped native binary, `1.44 MiB` peak RSS) + ASan+UBSan.
4. **`NFG-STEP-04` (`NFG-AC-05`; depends on `STEP-02` — *Completed locally on `develop`*):** Implemented the Poletto-Sarkar linear-scan S/370 `R2..R10` GPR/even-odd-pair allocator (`NARROW_I32` single GPRs + native `BCT` + `WIDE_I64` pairs), rolling 4 KB `R12` chunk emitter, authentic GA22-7000 base-S/370 `RR`/`RX`/`RS`/`SI`/`SS` encoder + hardware Packed Decimal & `SVC 202` `TYPLIN` micro-runtime, and CMS24 `NOMAP` `MODULE` writer (`--runtime=rxnano --target=cms370 [--cms-vrec]`) verified by `rxnano_forge_cms370` (structural GA22-7000 disassembler + user-mode Base-S/370 CPU & `SVC 202` functional execution).
5. **`NFG-STEP-05` (`NFG-AC-06`; depends on `STEP-01..04`; coordinated with `mainframe-operator` & `crexx-build-steward` — *Completed locally on `develop`*):** Runtime-qualified both cross-compiled `RXNANO MODULE` (`vm370-4381-v1` + `bcd370` + big-endian `RXNB` XIP inside a zero-`malloc` `32 KiB` fixed arena: `1,800 B` combined frame+heap peak, `RC=0`) and directly forged `NFGDEMO MODULE` (`rxforge --runtime=rxnano --target=cms370 --cms-vrec`, `58 KiB`, `ORIGIN 020000`: `RC=0` at both default `16 MiB` and fresh `1 MiB` CMS IPL) on live Hercules VM/370 CE 1.1.2 (`S/370 4381`) via `mainframe-operator`, committed owned paths locally on `develop`, and handed off to `crexx-build-steward` for qualification and publication.

---

## 10. Single-Domain Register Discipline & 2-Operand Killing `XTOY` Overloads (`SDR-01`, Approved `2026-12-28`)

### 10.1 Architectural Decision, Scope, & Compatibility Contract

Approved by Adrian on `2026-12-28` (**Option B** following the four-agent liaison
review across `crexx-rxvm-infra`, `crexx-rxas`, `agy-compilers`, and
`crexx-build-steward`) to eliminate simultaneous multi-domain register combining
in RXAS while retaining same-domain disjoint-lifetime register compaction
(`int->int`, `float->float`, `str->str`, `dec->dec`, `bin->bin`, `obj->obj`):

- **Why Multi-Domain Register Combining Retires:**
  1. In `rxnano`, packing `.int` + `.string` or `.float` + `.decimal` into one
     register forces lazy allocation of an `88 B` (`64 B` ILP32) `nano_composite`
     heap sidecar on every loop iteration instead of keeping values inline in
     `16 B`/`24 B` `nano_value` slots.
  2. In `rxforge` and Nano-Forge (`C90`, `LLVM`, `CMS370`), sharing a scalar
     register with a non-scalar facet disqualifies SSA unboxing
     (`RXVM_AUTO_REG_UNBOXED` / `UNBOXED_F64`), forcing stack/arena spills and
     helper calls on hot scalar paths.
  3. In Frontier `rxvm` / `rxlean`, multi-domain register packing blocks future
     cross-fertilization from `168 B` multi-facet `struct value` to compact
     `16 B`/`24 B` tagged registers (§9.1 item 2).
- **2-Operand Whole-Register-Killing `FMT_R_R` (`"RR"`) `XTOY` Overloads & `LOAD_REG_DECIMAL` Whole-Register Kill:**
  - Preserve all 20 existing 1-operand in-place `FMT_R` (`"R"`) `XTOY_REG`
    instructions unchanged for legacy/handwritten multi-facet RXAS compatibility.
  - Upgrade existing `ITOF_REG_REG` (`196`, `"RR"`) and `STOI_REG_REG` (`197`,
    `"RR"`), plus add 20 new 2-operand `FMT_R_R` (`"RR"`) overloads under the
    existing mnemonics:
    - **12 in `RXOP_CAP_CORE` (`447..458`, shifting `RXOP_CAP_CORE_LAST` to `458`):**
      `BTOI_REG_REG` (`447`), `BTOF_REG_REG` (`448`), `BTOS_REG_REG` (`449`),
      `ITOS_REG_REG` (`450`), `FTOS_REG_REG` (`451`), `FTOI_REG_REG` (`452`),
      `FTOB_REG_REG` (`453`), `ITOB_REG_REG` (`454`), `STOB_REG_REG` (`455`),
      `STOF_REG_REG` (`456`), `STOBIN_REG_REG` (`457`), `BINTOS_REG_REG` (`458`).
    - **8 in `RXOP_CAP_DECIMAL` (`508..515`, shifting `LOAD_REG_DECIMAL` to `459`,
      `RXOP_CAP_DECIMAL_LAST` to `515`, `FS_IO` to `516..526`, `NET_TLS` to
      `527..548`, `CONCURRENCY` to `549..554`, `REFLECTION` to `555..565`, and
      `OP_MAX_INSTRUCTIONS` from `546` to `566`):**
      `BTOD_REG_REG` (`508`), `STOD_REG_REG` (`509`), `DTOS_REG_REG` (`510`),
      `DTOI_REG_REG` (`511`), `DTOB_REG_REG` (`512`), `ITOD_REG_REG` (`513`),
      `FTOD_REG_REG` (`514`), `DTOF_REG_REG` (`515`).
  - Every 2-operand `<xtoy> rDst, rSrc` reads only `rSrc`'s source domain
    (safe under self-aliasing `rDst == rSrc`), leaves `rSrc` untouched when
    `rDst != rSrc`, and performs a **whole-register + flags kill (`kill_m = 2047`,
    `rxop_component_clears = RXOP_COMPONENT_ALL`)** on `rDst`, writing **only**
    the destination domain on `rDst`. Signaling conversions (`STOI_REG_REG`,
    `STOF_REG_REG`, `BINTOS_REG_REG`) validate `rSrc` before mutating `rDst`
    (`RXOP_SIGNAL_PHASE_BEFORE_WRITES`).
  - Align `LOAD_REG_DECIMAL` (`load rDst, <dec>d`, now opcode `459`) to a
    whole-register + flags kill (`kill_m = 2047`, `rxop_component_clears =
    RXOP_COMPONENT_ALL`) across `rxbvm`, `rxtvm`, `rxlean`, `rxnano`, `rxforge`,
    Nano-Forge (`C90`, `LLVM`, `CMS370`), `rxopmeta.c`, and `llrxascatalog`,
    while preserving its `RXSC_PLUGIN` signal contract for unverified literals
    and separating `round_to_ctx` (precision rounding to `NUMERIC DIGITS`) from
    `keep_facets` (facet preservation) in `rxnano`'s `nano_dec_from_cstr` /
    `nano_dec_from_int64` / `nano_dec_from_double`.
- **Contiguous-Band Opcode Shift & Binary Recompilation Contract (`546 -> 566`):**
  - Preserving contiguous `rxop_capability()` bands (`binutils/include/rxdefs.h`)
    shifts `CAP_DECIMAL..CAP_REFLECTION` opcode IDs by `+12` (`447..495 -> 459..507`)
    and `+20` (`496..545 -> 516..565`). Pre-shift `.rxbin` and `.rxnbin` images
    that encode opcodes `>= 447` (such as old `447 = LOAD_REG_DECIMAL`) are
    incompatible by design and must not be mixed with post-shift VMs or tools:
    the toolchain bootstraps cleanly from source via C Stage-0 (`rxc-boot` +
    `rxas-boot`) → Stage-1 → Stage-2 (`lib/rxfnsl` + `langtools` + `librxstdlib_forge`),
    followed by a two-generation self-hosted `bl-rxbin` fixed-point seed refresh
    owned by `crexx-build-steward`.
- **Approved exclusions:** Compiler-side direct emission of 2-operand `XTOY` in
  `llbemit`/`llgemit`/`llcrxas` is decoupled from `SDR-01` (kept separate so
  `llrxi1splice.crexx`'s `<tcopy> rDst, rSrc; <1op-xtoy> rDst -> <2op-xtoy> rDst, rSrc`
  peephole upgrades existing compiler output immediately without conflating
  compiler and VM/RXAS seed changes). Per Adrian's explicit direction
  (`2026-12-28T17:08Z`), `research/level-l/toolchain/lib/rxfnsl/target/lltargetcleanup.crexx`
  is also left untouched (unused by production `lib/`/`langtools/` and
  `research/netrexx/`/`research/oorexx/`, and hash-pinned by
  `prepare-cleanup-cost.cmake`). Deliberate multi-facet instructions in
  explicit handwritten RXAS (`1-op XTOY_REG`, `FREADCDPT_REG_REG`) retain their
  published semantics in a non-recycled residual register class.

### 10.2 Acceptance Criteria (`SDR-AC-01` – `SDR-AC-06`)

| Criterion | Observable Pass Condition & Maintained Check |
| :--- | :--- |
| **`SDR-AC-01`** (*566-Opcode Contiguous ISA, Whole-Kill Metadata & `forge_unboxed_mask`*) | `OP_MAX_INSTRUCTIONS == 566` with contiguous `rxop_capability()` ranges (`CORE 0..458`, `DECIMAL 459..515`, `FS_IO 516..526`, `NET_TLS 527..548`, `CONCURRENCY 549..554`, `REFLECTION 555..565`). `LOAD_REG_DECIMAL` and all 22 `"RR"` `XTOY_REG_REG` opcodes expose single-domain `rxop_component_writes(op, 0)`, `rxop_component_clears(op, 0) == RXOP_COMPONENT_ALL`, `kill_m == 2047` in `generate-rxas-catalog.c`, and exact scalar unboxing bits (`15u` / `2u` / `1u` / `0u`) in `forge_unboxed_mask()`. Verified by `rxas_optimizer_metadata` (`test_rxop_metadata`) and `assembler/tests/pipeline.cmake`. |
| **`SDR-AC-02`** (*`LOAD_REG_DECIMAL` Whole-Register Kill & Precision/Preservation Separation*) | Executing `load r0, "old"; load r0, 12d` clears `"old"` (and all non-decimal facets/flags) across `rxbvm`, `rxtvm`, `rxlean`, `rxnano` (`nano`/`full`/`bcd370`), `rxforge`, and Nano-Forge (`C90`/`LLVM`/`CMS370`), while `load r0, 1.23456789012d` under `NUMSCI 9,1,1` rounds identically to `NUMERIC DIGITS 9` across `rxbvm` and `rxnano`, and `STOI` over 19-digit integer strings under `DIGITS 9` retains exact non-rounded parsing. Verified by `rxnano_unit*`, `rxnano_parity`, `rxnano_decimal_backends`, and `rxnano_forge_parity`. |
| **`SDR-AC-03`** (*22 `FMT_R_R` `XTOY_REG_REG` Overloads Across All VMs & AOT/JIT Backends*) | All 22 `"RR"` `XTOY_REG_REG` conversions execute identically across `rxbvm`, `rxtvm`, `rxlean`, `rxnano` (`.rxbin` & packed `.rxnbin`), Frontier `rxforge`/ORC, and Nano-Forge (`C90`, `LLVM`, `CMS370`), including self-aliasing (`<xtoy> r0, r0`), `BEFORE_WRITES` failure atomicity on `STOI_REG_REG`/`STOF_REG_REG`/`BINTOS_REG_REG` (`rDst` untouched on `CONVERSION_ERROR`/`UNICODE_ERROR`), zero `nano_composite` allocations on single-domain 2-op chains in `rxnano`, and unboxed `i64`/`f64` scalar retention in `rxforge` & Nano-Forge (`itos r1, r0` keeps `r0` unboxed `i64`; `stoi r0, r1` keeps `r0` unboxed `i64`). |
| **`SDR-AC-04`** (*RXAS Single-Domain Register Discipline & 2-Op `XTOY` Peephole — `crexx-rxas`*) | `lib/rxfnsl/rxas/llrxi1splice.crexx` disables cross-domain register combining across Pass 1, Pass 2, Pass 3 (`cls=14` split into `.decimal`, `.binary`, flagged-scalar, `.object`, and non-recycled multi-facet residual `cls=21`), and `dag_emit_spliced_vertex` return staging; and fuses `<copy/tcopy> rDst, rSrc; <1op-xtoy> rDst` into `<2op-xtoy> rDst, rSrc` across all 22 overloads when `rDst` is unpinned single-domain (`research/` `lltargetcleanup.crexx` excluded per Adrian `2026-12-28T17:08Z`). Verified by repurposed single-domain register-isolation witnesses and research-free `tests/rxas_optimizer/check_focused.cmake` + `check_optimizer.cmake`. |
| **`SDR-AC-05`** (*Stage-0→1→2 Bootstrap, Performance/Footprint Panel & Focused Sanitizer Gate*) | Full C Stage-0 → Stage-1 → Stage-2 rebuild completes cleanly with zero stale pre-shift `.rxbin`/`.rxnbin` mixing; before/after measurement panel records `.locals` frame sizes, `rxnano` `nano_composite` allocations & peak arena, `rxforge`/Nano-Forge unboxing & binary sizes, and representative Release throughput for Adrian's performance governance check, followed by clean focused ASan+UBSan checks (`tools/asan-run.sh` / unit & parity targets, `0` findings). |
| **`SDR-AC-06`** (*Two-Generation `bl-rxbin` Fixed-Point Seed Refresh & Package Qualification — `crexx-build-steward`*) | Following local commits of Slice A (`crexx-rxvm-infra`) and Slice B (`crexx-rxas`), `crexx-build-steward` executes the fresh two-generation `bl-rxbin` fixed-point rebuild (`gen1 == gen2`) and 84-check Core/SDK package qualification. |

### 10.3 Sequenced Implementation Steps

1. **`SDR-STEP-01` (`SDR-AC-01` — Slice A, `crexx-rxvm-infra`, *Completed locally on `develop`*):** Recorded `SDR-01` in `interpreter/ROADMAP.md`; updated `binutils/include/{rxops,rxdefs,rxopeffects,rxopsignals}.h`, `binutils/rxopmeta.c` (including single-domain component read/write projections for float, loop `BCT..BCF`, binary, and string ops), `tools/generate-rxas-catalog.c` (`kill_m = 2047` + `forge_unboxed_mask`), `tests/test_rxop_metadata.c`, and `assembler/tests/pipeline.cmake`.
2. **`SDR-STEP-02` (`SDR-AC-02`, `SDR-AC-03`; depends on `STEP-01` — Slice A, `crexx-rxvm-infra`, *Completed locally on `develop`*):** Implemented `LOAD_REG_DECIMAL` whole-register kill + `round_to_ctx`/`keep_facets` separation and all 22 whole-register-killing `"RR"` `XTOY_REG_REG` handlers/lowerings across `rxbvm`/`rxtvm`/`rxlean`, `rxnano` (`.rxbin` & `.rxnbin`), Frontier `rxforge`/ORC, and Nano-Forge (`C90`, `LLVM` with `NoUnwind` + `OptimizeForSize`, and `CMS370`), verifying all C metadata, VM unit, decimal, and Nano-Forge CTests.
3. **`SDR-STEP-03` (`SDR-AC-04`; depends on `STEP-01..02` — Slice B, `crexx-rxas`, *Completed locally on `develop`*):** Landed `llrxi1splice.crexx` 22-class single-domain register discipline + 22-overload `<copy/tcopy> rDst, rSrc; <1op-xtoy> rDst -> <2op-xtoy> rDst, rSrc` peephole, `docs/reference/rxas/` + `docs/ai-context/RXAS_ASSEMBLER.md` + `langtools/doc/rxas-design.md` sync, and `tests/rxas_optimizer/` witnesses (`research/` `lltargetcleanup.crexx` excluded per Adrian).
4. **`SDR-STEP-04` (`SDR-AC-05`; depends on `STEP-01..03` — `crexx-rxvm-infra` & `crexx-rxas`, *Completed locally on `develop`*):** Verified clean Stage-0 → Stage-1 (`L1 == L2`) → Stage-2 rebuild, `78/78` Release + `78/78` Debug Slice A+B CTests, 12-round balanced interleaved (`AB`/`BA`) Release footprint & performance panel (`0` regression-guard hits; `library.rxbin` `-655` `.locals` / `-848` instructions / `99.68%` 2-op `XTOY`; `sdr01_conv_mix` faster on all 7 tiers and smaller on all 6 formats; `awfy_mandelbrot` `3.64x` faster), `563/563` ASan+UBSan `rxvm_dispatch_coverage` across `rxbvm` & `rxtvm`, and `12/12` ASan+UBSan `rxnano`/Nano-Forge/metadata checks (`0` findings).
5. **`SDR-STEP-05` (`SDR-AC-06`; depends on `STEP-01..04` — *Completed locally on `develop`; handed off to `crexx-build-steward`*):** Removed task-owned temporary build/scratch paths, verified `git status` preserved all peer dirty/untracked files untouched, committed the 43 authorised Slice A+B paths locally on `develop`, and handed off to `crexx-build-steward` for the two-generation `bl-rxbin` fixed-point seed refresh and Core/SDK packaging qualification.
6. **`SDR-STEP-06` (`SDR-AC-06`, Build Steward) is complete locally on Mac ARM.**
   The clean C bootstrap supplied the 566-opcode B/L seed. The
   [generation check](../research/level-l/compilers/tests/levelb/generation.md)
   reproduced G1 from its own tools in G2 and ran the SDK consumer on both
   VMs. The extracted Core and SDK passed their package checks. All mainline
   package versions advance together to `0.26.12.29.1`. The local seed
   prerequisite for UOR-01 is satisfied. A further opcode renumbering
   requires another clean seed and a new package version.

---

## 11. Union-Only Register ISA, 1-Op `XTOY_REG` Retirement & 24-Byte `rxvm` Register Convergence (`UOR-01`, Approved `2026-12-29`)

### 11.1 Architectural Decision, Scope, & Dynamic-Value Contract

Approved by Adrian on `2026-12-29` following the ground-truth review of value and
register representations across `rxvm`, `rxlean`, `rxnano`, `rxforge`, Nano-Forge,
Level C (`RexxValue`), Level O (`OoRef`), and Level N (`c_Rexx`), to commence
once `crexx-build-steward` completes the `SDR-01` `bl-rxbin` seed refresh:

- **Union-Only Register ISA & 1-Op `XTOY_REG` Retirement:**
  - Every VM register holds **at most one active value domain**
    (`empty | int | float | decimal | string | binary | object | ref`) plus its
    `uint32_t` status/metadata flags. Every domain-writing instruction performs
    a whole-register domain transition (releasing any prior heap/reference
    payload before establishing the new active domain tag), enabling
    deterministic provability and debug/safety wrong-domain read checks (§5).
  - All 22 legacy 1-operand in-place `FMT_R` (`"R"`) `XTOY_REG` opcodes
    (`STOBIN_REG`, `BINTOS_REG`, `BTOI_REG..STOI_REG`, and `BTOD_REG..DTOF_REG`)
    retire once `rxc-boot`, Level B/G/C/N/O emitters, and the remaining
    handwritten `.rxas` fixtures emit 2-operand `FMT_R_R` (`"RR"`)
    `<xtoy> rDst, rSrc` directly (using self-aliasing `<xtoy> r0, r0` when
    converting in place without retaining the old domain), reducing
    `OP_MAX_INSTRUCTIONS` from `566` to `544` (`541` public dispatchable
    opcodes: `CAP_CORE 0..444`, `CAP_DECIMAL 445..493`, `CAP_FS_IO 494..504`,
    `CAP_NET_TLS 505..526`, `CAP_CONCURRENCY 527..532`,
    `CAP_REFLECTION 533..543`).
  - `FREADCDPT_REG_REG` (`freadcdpt rDst, rFile`) narrows from dual
    `.string`+`.int` output to single-domain `.string` output (matching its sole
    production caller `lib/rxfnsb/rexx/fileio.crexx`, with `STRCHAR` available
    whenever an integer codepoint is desired).
  - Object GC-handle attachment (`lloref.crexx` / Level N `c_Rexx` / `Ref`)
    tags the dedicated single-domain `.int` handle child attribute with
    `RXFLAG_HEAP_HANDLE` (retiring `nano_obj.int_slot` alongside
    `nano_composite`) rather than overloading `ICOPY` onto an `.object`
    register, with VM root scanning harvesting `.int` handle cells only and
    container `COPY` propagating summary `RXFLAG_HEAP_HANDLE` frame-dirty state.
- **`.string` Purity & Unified Dynamic-Dialect Value Memoization (Levels C, O, and N):**
  - `.string` remains a pure single-domain UTF-8 byte sequence at the VM
    register and heap-string level (preserving its byte-derived UTF-8 character
    count/cursor and normalization flags, and keeping `rxnano`'s `8 B` ASCII
    `nano_str` header bloat-free).
  - `lib/rxfnsc/RexxValue.crexx` (the sole multi-facet `register.0.*` class in
    cREXX) migrates off `register.0` onto 4 normal single-domain child
    attributes (`_meta: .int`, `_str: .string`, `_int: .int`, `_dec: .decimal`,
    fitting inline in `rxnano`'s 4-slot `nano_obj` with zero composites),
    retiring multi-facet `register.0` overlays across Level B while preserving
    single-domain zero-cost value wrappers (`packednumeric`'s
    `register.0.binary`).
  - Dynamic string↔number caching is unified across **Level C `RexxValue`**,
    **Level O `OoRef`** (`_slot == 0`), and **Level N `c_Rexx`**:
    1. **String → Number:** Preserve verbatim `_str` (`" 007 "`) alongside an
       **unrounded** exact `<= 18`-digit `_dec` (`STR_WITH_EXACT_DEC18`, valid
       across all future `NUMERIC DIGITS`/`FORM`/`FUZZ` settings while still
       checking `sig_digits > active_digits` for `LOSTDIGITS`).
    2. **Number → String:** Keep non-exponential arithmetic outputs
       (`-6 <= adj_exp < active_digits`) in lazy `FIXED_INT` / `FIXED_DEC` state
       (`_str = ''`, zero `DTOS`/`STOD`/string allocations inside arithmetic
       loops), formatting Classic text (including preserved trailing-zero scale
       from `.decimal` `(coeff, exp)`) only on demand.
    3. **Typed Loops & Non-Escaping Dynamic Locals:** Add LICM hoisting for pure
       2-op `ITOS_REG_REG` / `DTOS_REG_REG` when numeric context is
       loop-invariant, and unbox non-escaping local loop variables in
       `INTERPRET`-free, `EXPOSE (list)`-free dynamic frames.
- **VM Footprint Convergence (`nano_composite` Removal & `168 B -> 24 B` `rxvm` `struct value`):**
  - `rxnano` deletes `nano_composite` (`NANO_KIND_COMPOSITE`) completely.
  - Frontier `rxvm` and `rxlean` replace the `168 B` multi-facet `struct value`
    with a compact `24 B` LP64 (`16 B` ILP32) single-domain tagged union
    (`7x` smaller registers, `~6.4x` smaller call frames, and `O(1)` 24-byte
    tagged `COPY_REG_REG`), covers macOS/Linux/Windows/Wasm/mobile/VM370-CMS,
    and preserves full `.rxbin` (`RXB8`) / `.rxnbin` (`RXNB`) packaging parity.

### 11.2 Acceptance Criteria (`UOR-AC-01` – `UOR-AC-04`)

| Criterion | Observable Pass Condition & Maintained Check |
| :--- | :--- |
| **`UOR-AC-01`** (*Direct 2-Op `XTOY_REG_REG` Emission & Single-Domain `FREADCDPT`/Handle Cleanup*) | `rxc-boot`, Level B/G/C/N emitters, and all maintained `.rxas` sources emit 2-operand `XTOY_REG_REG` directly (`0` 1-op `XTOY_REG` instructions emitted at `-O0`/`-O2`); `FREADCDPT_REG_REG` writes `.string` only (`charin()` parity intact); and pure-Rexx LICM hoists loop-invariant `ITOS_REG_REG`/`DTOS_REG_REG` when `ctx_w == 0`. |
| **`UOR-AC-02`** (*Single-Domain `RexxValue` & Unified Lazy Memoization Across Levels C, O, N*) | `lib/rxfnsc/RexxValue.crexx` uses 4 single-domain attributes (`0` multi-facet `register.0` classes in repo), passes the full Classic Rexx conformance/instruction/BIF panel (including verbatim `" 007 "`, `NUMERIC DIGITS`/`FORM` changes, `LOSTDIGITS`, and trailing-zero scale `"1.50"`), and eliminates eager `Decimal -> String -> Decimal` loop round-trips across Level C `RexxValue`, Level O `OoRef`, and Level N `c_Rexx`. |
| **`UOR-AC-03`** (*1-Op `XTOY_REG` Retirement, Union-Only ISA & `rxnano` `nano_composite` Removal*) | All 22 `FMT_R` `XTOY_REG` opcodes are removed (`OP_MAX_INSTRUCTIONS == 544`, `541` public dispatchable opcodes), `NANO_KIND_COMPOSITE` / `nano_composite` and `nano_obj.int_slot` are deleted from `interpreter/rxnano/`, and `bl-rxbin` reaches a clean two-generation fixed point. |
| **`UOR-AC-04`** (*Tier-Appropriate Single-Domain Union Registers: `64 B` `UOR64` on `rxvm` & `rxlean`, `24 B`/`16 B` on `rxnano`, plus JIT/Forge Tiers `#2`–`#4`*) | `sizeof(value) == 64` (1 CPU cache line: inline `RXVM_VAL_OBJ`, `43 B` `RXVM_VAL_SSO` + inline UTF-8 cursor, inline `RXVM_VAL_CSTR` cursor, lazy `ITOS`↔`STOI` memo) in `rxbvm`, `rxtvm`, `rxlean`, `rxwasm`, and `rxforge`/ORC JIT (`rxnano` stays `<= 24 B` LP64 / `<= 16 B` ILP32); includes non-stalling micro-batched background ORC `--jit` (`#2`), callsite inline `PIC` + native JIT/`rxforge` `RESOLVEMETHOD`/`RESOLVEFACTORY`/`DCALL` lowering (`#3`), and `K`-shard LPT-balanced parallel `rxforge` LLVM codegen (`#4`), passing post-change diff review, hotspot review, and live ARM64 disassembly + `1 ms` sampling performance probe across all VMs (explicitly including `rxlean`). |

### 11.3 Sequenced Implementation Steps

1. **`UOR-STEP-01 + UOR-STEP-02` (`UOR-AC-01`, `UOR-AC-02`, `UOR-AC-03`) are complete locally on Mac ARM.**
   Adrian approved the combined increment on 2026-12-29 so that
   `crexx-rxvm-infra`, `crexx-rxas`, `agy-compilers` and `crexx-build-steward`
   could change the ISA with a single seed refresh.

   The bootstrap, B/G/C/N/O emitters, library assembly and maintained fixtures
   use two-operand conversions. The assembler hoists loop-invariant `ITOS`
   and `DTOS` and resolves opcodes through `catalog.find()`. Level B drops
   dead block-local copy temporaries. `FREADCDPT_REG_REG` writes only the
   string value. `RexxValue`, `OoRef` and `c_Rexx` use single-domain slots.
   The B front end and bootstrap reject multi-domain `register.0` overlays.
   The VM retired the 22 one-operand conversions and RXNano removed
   `nano_composite` and `nano_obj.int_slot`.

   **Build Steward.** The clean C bootstrap supplied the 544-opcode
   `bl-rxbin` seed. The [generation check](../research/level-l/compilers/tests/levelb/generation.md)
   reproduced G1 byte for byte in G2 at `-O1` and ran the SDK consumer on
   `rxbvm` and `rxtvm`. The extracted Core, SDK and macOS installer payload
   passed their package checks. All mainline packages move together to
   `0.26.12.30.2` because the old and new opcode assignments both use
   RXBIN 008. Keep the two sets separate.

   The VM team reported the approved performance verdict and successful
   Debug, Release and macOS sanitizer checks for the combined increment.
   Published and verified green on `origin/develop` (`e76bdb013`, build
   `52795062622` 31/31 jobs and Linux `leaks=on` + macOS memory checks
   `52795057947`), followed by `CC-STEP-10` compiler/library qualification
   and publication through `1609f3442` (`bl-rxbin` `0.26.12.31.1`, build
   `52881144573` and memory `52881143849` green).

2. **`UOR-STEP-03 + RXBIN 009` Combined Cutover (`#1`–`#5`, Approved `2026-12-31`; covers `UOR-AC-04` and `RXB9-AC-01`–`RXB9-AC-05` — `crexx-rxvm-infra`, `crexx-rxas`, `agy-compilers`, `crexx-build-steward`):**
   - Following prototype measurements and live ARM64 disassembly / `1 ms` CPU
     probe repairs on `2026-12-31`, Adrian approved folding **`#1` through `#5`
     into one combined `RXBIN 009` increment** (zero `008` backward
     compatibility), gated on mandatory post-change **diff-oriented code
     review**, **hotspot code review**, and **live performance probe review**
     across all VMs (explicitly including `rxlean`):
     1. **`#1` (`UOR64` `64 B` 1-Cache-Line Single-Domain Union on `rxvm` &
        `rxlean`; `24 B`/`16 B` on `rxnano`; Pure Single-Domain `METALOAD*`):**
        `sizeof(value) == 64` on Frontier `rxvm` (`rxbvm`, `rxtvm`), `rxlean`,
        `rxwasm`, `rxpa`, decimal plugins, and `rxforge`/ORC JIT (`inline OBJ`,
        `43 B` `SSO` + inline UTF-8 cursor, inline `CSTR` cursor, lazy
        `ITOS`↔`STOI` memo, `DROPCHAR` stack scratch fix, Windows `%zu`
        `REG_IDX` & `_WIN32` `_get_timezone`/`_tzname` warning cleanup), plus
        pure single-domain `METALOADEDMODULES`, `METALOADEDPROCS`, and
        `METALOADDATA` (`GETATTRS` count, `TYPEOF` `.meta_*` tag, `0`
        `RXOP_VALUE_WRITER_UNKNOWN` opcodes).
     2. **`#2` (Non-Stalling Tiered Micro-Batched Background ORC `--jit`):**
        `6 → 16 → 48 → 160` heat-sorted micro-batches, `0 ms` foreground
        submission stall, cooperative atomic `*batch->abort_flag` teardown.
     3. **`#3` (Callsite Inline `PIC` & Native JIT/`rxforge` `RESOLVEMETHOD`,
        `RESOLVEFACTORY` & `DCALL` Lowering):** Monomorphic `way 0` inline PIC
        fast path + MRU `way 1 → way 0` promotion + lazy AOT site-cache init +
        `AUTO_OP_CALL_DYNAMIC` (`needs_warm_frame = 1` on `OP_DCALL`) +
        basic-block `kKindObj` check hoisting in `AutoProcLower`.
     4. **`#4` (`K`-Shard LPT-Balanced Parallel LLVM Codegen in `rxforge`):**
        Parallel per-shard `LLVMContext`/`TargetMachine` compilation with
        private `<= 48`-inst leaf replication and `ld -r` object merge.
     5. **`#5` (`RXBIN 009` / `cReXx009` Universal Compressed Halfword & XIP
        Container):** Coordinated Slice A/B/C migration detailed in §12 below.

---

## 12. Unified Compressed Halfword & XIP Container (`RXBIN 009` / `cReXx009`, Approved `2026-12-30` & Combined `2026-12-31`)

### 12.1 Scope, Capabilities, Platforms, Delivery, Constraints & Approved Exclusions

Approved by Adrian on `2026-12-30` and `2026-12-31` (with explicit confirmation
that **backward compatibility to `RXBIN 008` is NOT required**) to migrate the
entire cREXX runtime and toolchain to **`RXBIN 009` (`BIN_VERSION "009"`, magic
`"cReXx009"`)**, adopting `rxnano`'s compressed `uint16_t` width-flagged
halfword bytecode and 8-byte-aligned Execute-In-Place (XIP) constant layout as
the single universal `.rxbin` container across all VMs and tools:

- **Complete Outcome & Capabilities:**
  - **One Universal `.rxbin` Format Across All 5 VMs & All Tools:** Every VM
    (`rxbvm`, `rxtvm`, `rxlean`, `rxwasm`, and `rxnano`) and every producer or
    consumer (`rxas-boot`, `rxc-boot`, `llrxbin`, `llrxas`, `llrxlink`,
    `llrxdas`, `llrxi1capsule`, `llrxi1splice`, `llbinmeta`, `crexx-contract`,
    `rxdb`, `rxcpack`, `rxforge`, and Nano-Forge C90/LLVM/CMS370) reads and/or
    writes **`cReXx009` `.rxbin`**.
  - **Six-Section `304 B` 8-Byte-Aligned Envelope (Hot XIP Runtime Sections +
    Cold LZSS Toolchain/Debug Sections):**
    1. **Outer 64-Byte Header + `6 × 40 B` Directory (`cReXx009`):** Offset
       `0..7` = `"cReXx009"`; `8..11` = `64`; `12..15` = structural
       `format_flags` (bit 0 = `RXBIN009_FLAG_BIG_ENDIAN`: `0` canonical LE
       portable default, `1` pre-swapped BE XIP emitted by `rxlink
       --endian=be`; bit 1 = `RXBIN009_FLAG_STRIPPED`); `16..23` = `uint64_t
       total_bytes` (preserving multi-container `cat` archives); `24..27` =
       `section_count (6)`; `28..31` = `module_count`; `32..39` =
       `directory_offset (64)`. Hot sections (`1: RXM9`, `2: RXQ9`, `3: RXC9`,
       `5: RXG9`) default to raw uncompressed `flags = 0` for zero-copy XIP
       (optional LZSS under `--compress`); cold sections (`4: RXD9`, `6: RXI9`)
       default to LZSS `flags = 1` when smaller (or `flags = 0` under `--xip` /
       `compress = 0`).
    2. **Section 1 (`RXM9` — Module Table, Hot XIP):** `16 B` header (`"RXM9"`,
       `schema=1`, `module_count`, `pool_count`) + `88 B × module_count` rows
       (`code_byte_off`, `code_byte_size = 2 * code_hw_len`, logical
       `word_count`, `pool`, `native`, `globals`, `prochead`, `exposehead`,
       `metahead`) + NUL-terminated names/descriptions padded to `align8`.
    3. **Section 2 (`RXQ9` — `uint16_t` Width-Flagged Halfwords, Hot XIP):**
       `8 B` header (`"RXQ9"`, `schema=1`) + contiguous per-module `uint16_t`
       streams (`[w3:2 | w2:2 | w1:2 | op:10]` for `arity <= 3`; `op | (3 <<
       10)` + `uint16_t esc` for `arity 4..8`), deterministic 2-pass `'L'`
       width (`1` hw if `hw_if_l16 <= 65,535`, else `2` hw), and native `hw_pc`
       branch targets (`0` load-time backpatching).
    4. **Section 3 (`RXC9` — 8B-Aligned XIP Constant Pool + `O(1)` Slot
       Directory, Hot XIP):** `16 B` header (`"RXC9"`, `schema=1`,
       `pool_count`, `constant_row_count`) + `align8` `O(1)` XIP directory
       (`u32 pool_first[pool_count + 1]` + `u32 slot_off[total_slots]`, `0` for
       `META_*` slots) + 8B-aligned 24-byte-header records (`tag 0..6`), with
       `STRING_CONST (0)`, `DECIMAL_CONST (2)`, `PROC_CONST (4)`, and
       `EXPOSE_* (5, 6)` NUL-terminated in place (`+1` trailing `'\0'` byte on
       wire), `PROC_CONST.start` in `hw_pc`, and explicit-LE `.jtable`
       (`BINARY_CONST` referenced by `OP_JUMP*_BINARY`) case targets in `hw_pc`.
    5. **Section 4 (`RXD9` — Metadata & `RXI1` Capsules, Cold LZSS /
       Strippable):** `"RXD9"`, `tag 7..23`, `meta_entry.address` in `hw_pc`
       (`UINT64_MAX` when unattached), `RXI1` capsules invariant in logical
       `word_pc` space, source/TRACE/inline rows stripped by `rxlink -s`
       (preserving `META_SOURCE_STEP` when `--keep-lines` is passed).
    6. **Section 5 (`RXG9` — 8B-Aligned XIP Semantic Graph Facts) & Section 6
       (`RXI9` — Cold LZSS Graph Indexes):** `"RXG9"` pads `_strings` to
       `align8(48 + string_bytes)` before `_frows` so `u64` columns are
       strictly 8-byte aligned on every XIP CPU; `"RXI9"` stores sorted hash
       and adjacency indexes.
  - **Tier-Matched VM Execution:**
    - **`rxnano` (+ Nano-Forge C90/LLVM/CMS370):** Mounts `cReXx009` (`RXM9`,
      `RXQ9`, `RXC9` `slot_off[]`, `RXG9`) directly XIP (`0 B` bytecode/literal
      RAM, `0` backpatching), deleting `~900` lines of `Option 2A` `008`
      transcoding in `rxnano_load.c` and retiring `.rxnbin` /
      `tools/rxnano-pack.crexx`.
    - **`rxlean`, `rxwasm`, and Frontier `rxvm` (`rxbvm`, `rxtvm`, `--jit`,
      `rxforge`):** `read_module` (`binutils/rxbin009.c`) decodes `RXQ9`
      halfwords in one linear pass (`hw_to_word[]`) into fixed-stride `8 B`
      `bin_code[]` cells, preserving full zero-bitshift handler speed and
      existing `METALOAD*OPERAND` operand indexing.
- **Platforms, Delivery & Approved Exclusions:**
  - **Platforms:** macOS (`arm64`/`x86_64`), Linux (`x86_64`/`aarch64`/`s390x`),
    Windows (`MSVC`/`MinGW`), `wasm32`, Android/iOS (`rxlean`), freestanding
    ARM Cortex-M / RISC-V (`rxnano`), and 24/31/64-bit IBM S/370..z/Arch
    (VM/370 CMS `RXBIN` / `DCSS`, MVS/z/OS, PDOS).
  - **Approved Exclusions & Retirements:** Zero `RXBIN 008` / `007` backward
    compatibility (clean cold-bootstrap cutover; `008` inputs cleanly rejected);
    retire separate `.rxnbin` (`RXNL`/`RXNB`) sidecar files and standalone
    `tools/rxnano-pack.crexx` after transferring all maintained `rxnano`
    parity, size, malformed-input, and C90 Forge checks in
    `cmake/tests/platform-tools/CMakeLists.txt` and distribution manifests onto
    `cReXx009`.

### 12.2 Acceptance Criteria (`RXB9-AC-01` – `RXB9-AC-05`)

| Criterion | Observable Pass Condition & Maintained Check |
| :--- | :--- |
| **`RXB9-AC-01`** (*`cReXx009` Six-Section XIP & Lossless Unstripped Container Codec*) | Both C (`binutils/rxbin009.c`, `rxas-boot`, `rxc-boot`) and pure-Rexx (`llrxbin.crexx`, `llbinmeta.crexx`) encode/decode `cReXx009` (`RXM9`, `RXQ9`, `RXC9` `slot_off[]` + NUL-terminated strings, `RXD9`, 8B-aligned `RXG9`, `RXI9`), preserving 0-instruction contract modules, `DECIMAL_CONST`, `RXI1` capsules, multi-container `cat` archives, and strict rejection of `cReXx008`/truncated/corrupt/mixed inputs. |
| **`RXB9-AC-02`** (*`rxnano` Direct `cReXx009` XIP & Fast `rxvm`/`rxlean` Decode Parity*) | `rxnano` mounts `cReXx009` directly XIP (`0 B` bytecode/literal copy) while `rxvm`/`rxlean`/`rxwasm`/`rxforge` decode `RXQ9` into `8 B` `bin_code[]` at full native speed; `rxnano` `Option 2A` and `.rxnbin` / `rxnano-pack` retire with transferred `cReXx009` LE XIP, `--endian=be` BE XIP, cross-endian swap, fixed-arena SRAM, QEMU freestanding, and Nano-Forge C90/LLVM/CMS370 checks passing `100%`. |
| **`RXB9-AC-03`** (*Pure Single-Domain `METALOAD*` Reflection*) | `rxopmeta.c` reports `0` `RXOP_VALUE_WRITER_UNKNOWN` opcodes across all 544 opcodes; `trace.crexx`, `sourceinfo.crexx`, `signal.crexx`, `value.crexx`, `rxdb.crexx`, and `llctraceemit.crexx` pass all reflection and Level B/C `TRACE` suites using `GETATTRS` and `TYPEOF`. |
| **`RXB9-AC-04`** (*Cold Empty-Input Two-Generation `cReXx009` Bootstrap*) | Cold empty-input build (`core VM/native` + `bootstrap-tools` from source → `CREXX_RXBIN_HOST` `bl-rxbin` with zero ambient SDK or old `008` seed) converges to byte-identical `G1 == G2` `cReXx009` outputs across `llrxas`, `llrxlink`, `rxc`, `rxc-b`, `rxc-g`, `rxc-c`, and `rxlang`. |
| **`RXB9-AC-05`** (*Post-Change Reviews, Performance Probe, Packaging & Sanitizer Qualification*) | Complete diff-oriented code review, hotspot code review, and live ARM64 disassembly + `1 ms` sampling + `-O3` Release timing/RSS probe across `rxbvm`, `rxtvm`, `--jit`, **`rxlean`**, `rxnano`, and `rxforge`; updated QA/distribution checks, Debug + Release CTest, and `tools/asan-run.sh` panels pass with `0` findings before Steward publication. |

### 12.3 Sequenced Implementation Steps (Combined `#1`–`#5` Execution)

1. **`RXB9-STEP-01` (`UOR-AC-04`, `RXB9-AC-01`..`03` Slice A — `crexx-rxvm-infra`):** Finalize `#1`–`#4` polish (`OP_DCALL` `needs_warm_frame = 1`, `AutoProcLower` basic-block `kKindObj` hoisting, `DROPCHAR` stack scratch, Windows `%zu`/`_WIN32` warning fixes, single-domain `METALOAD*` + `rxfnsb`/`rxdb`); implement `binutils/rxbin009.c` + `rxbin.h` (`BIN_VERSION "009"`), `rxas-boot`/`rxc-boot`/`rxcpack` (`8B` alignment + `--c-array`), `rxnano` direct `cReXx009` XIP loader (removing `Option 2A`), and `rxvmload.c` `009` integration.
2. **`RXB9-STEP-02` (`RXB9-AC-01` Slice B — `crexx-rxas`, source-only non-overlapping edits):** Update `llrxbin.crexx` (encapsulating `word_pc <-> hw_pc` `RXQ9` halfwords, `.jtable` mapping, `RXC9` `slot_off[]` + NUL termination, `RXD9` `hw_pc`, and 8B-aligned `RXG9` behind the logical cell/pool API), `llrxlink.crexx` (per-module `.jtable` isolation + `--endian=le|be`, `--keep-lines`, `--xip`, `--compress`), `llrxlink-cli.crexx`, `llrxdas.crexx`, `llcrexx-contract.crexx`, and `langtools` tests/docs.
3. **`RXB9-STEP-03` (`RXB9-AC-01`, `RXB9-AC-03` Slice C — `agy-compilers`, source-only non-overlapping edits):** Update `langtools/common/llbinmeta.crexx` (`cReXx009` + `RXM9`/`RXC9`/`RXD9` wire format), `check_bg_shared_contracts.crexx`, and `langtools/compilers/levelc/llctraceemit.crexx` (single-domain `METALOADDATA` via `getattrs`/`typeof`).
4. **`RXB9-STEP-04` (`RXB9-AC-02`, `RXB9-AC-04`, `RXB9-AC-05` — `crexx-rxvm-infra` → `crexx-build-steward`):** Run cold `G0 → G1 == G2` `cReXx009` bootstrap; transfer `rxnano` platform-tools/distribution checks onto `cReXx009` and retire `.rxnbin` / `rxnano-pack`; execute mandatory diff review, hotspot review, and live performance probe review (including `rxlean`); run Debug/Release CTest + `tools/asan-run.sh` gates; hand off to `crexx-build-steward` for `bl-rxbin` seed refresh, version bump, and hosted CI publication.
