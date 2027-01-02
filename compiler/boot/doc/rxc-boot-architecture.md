# `rxc-boot` Stage-0 bootstrap compiler architecture

<a id="rxc-boot-architecture"></a>

`rxc-boot` is engineered for **long-term C99 maintainability, zero generator
dependencies, and exact semantic parity** on the locked-down Level B dialect
with the self-hosted pure-Rexx `rxc-b` compiler.

---

## 1. Bootstrap dependency chain

```mermaid
flowchart LR
  C99["Host ISO C99 Compiler"] --> BOOT["rxc-boot + rxas-boot"]
  BOOT --> S0["Stage-0 library.rxbin + rxfnsl*.rxbin"]
  S0 --> S1["Stage-1 rxlang + rxas + rxlink + G0 rxc-b"]
  S1 --> G1["G1 rxc-b + toolchain (compiled by G0)"]
  G1 --> G2["G2 rxc-b + toolchain (G1 == G2 byte-exact)"]
```

- **Native libraries linked:** `rxbin` and `platform` only (`compiler/boot/CMakeLists.txt`).
- **Zero excluded dependencies:** `rxc-boot` links **no** `third_party/lemon`,
  **no** `third_party/re2c`, **no** `platform/encoding.re`, and **no** `rxbvml`
  VM runtime. It reads pre-compiled RXBIN 009 declaration pools directly through
  `binutils` (`rxbin.h` and `rxcontract.h`) and validates inline `ASSEMBLER`
  mnemonics against the shared `binutils` opcode table (`rxc_find_opcode`).

---

## 2. Internal compilation pipeline

All per-unit allocations use a single fast bump arena (`RxcArena`) paired with
open-addressed FNV-1a hash tables (`RxcMap`), freed deterministically on return
from `rxc_boot_compile_file`:

1. **UTF-8 Verification & Source-Map Projection (`rxc_boot_util.c`, `rxc_boot_scan.c`):**
   Reads the input file once, rejects malformed UTF-8 byte sequences with exact
   byte offset, strips RXPP `@[...]` framing when `options ... srcmap` is active
   while recording mapped file/line spans, and strips nestable `/* ... */` and
   configured `#` / `--` / `//` line comments while preserving line breaks.
2. **1-Based Tokenization & Bracket Pairing (`rxc_boot_scan.c`):**
   Produces a flat 1-based `RxcToken` array matching `llbfront`'s token classes
   (`id`, `number`, `string`, `sep`, `type`, `presence`, `op`), normalizing
   `::` namespace separators to `..`, decoding hex/binary string literals
   (including odd-nibble hex padding), and pre-linking matching `(...)` and
   `[...]` pairs in a single stack pass.
3. **Import Discovery & Multi-File Namespace Closure (`rxc_boot_import.c`):**
   Resolves explicit `import` namespaces (plus implicit `rxfnsb` unless `-x`
   suppresses unused injection, and `_rxsysb` when `ADDRESS` is used) across
   primary sibling `.crexx` files, `-s` source roots, `-i` `.rxbin` /
   `contracts/*.rxbin` images, and optional `--import-rxas` headers in strict
   order-independent parity with `llsymbols`.
4. **Declaration & Layout Binding (`rxc_boot_bind.c`):**
   Classifies clauses (`OPTIONS`, `NAMESPACE ... EXPOSE`, `IMPORT`, `CLASS`,
   `INTERFACE`, routines, statements), computes 1-based automatic attribute
   slots and explicit `with register.N[.view]` / `register.N.flags.<band>`
   mappings (rejecting multi-domain `register.0` conflicts), validates
   `implements` contracts, and binds procedure/method/factory/`match` formals
   (including 1-D array bounds, `?` optionality, `expose`, `...` varargs, and
   default expressions).
5. **Typed Lowering & Direct RXAS 1.0 Emission (`rxc_boot_body.c`):**
   Walks routine bodies with lexical block scoping (counted-`DO` scope
   isolation, `DO LABEL name ... END [name]`, `SELECT` with `SELECT CASE` trap
   refusal, `DO ... ON SIGNAL` with `sigpop` unwind across `LEAVE`/`ITERATE`/
   `RETURN`, static `0x5001` `PARSEPLAN` v1 lowering, polymorphic `<min>`/
   `<max>`/`<abs>`/`<sign>` and `<at..*>`/`<packed..*>`/`<has>`/`<ushr>`
   intrinsics, `ADDRESS` environment/command protocol, and catalogue-checked
   inline `ASSEMBLER`). Emits clean, unoptimised `RXAS 1.0` with `.meta` and
   `.srcstep` records directly into an `RxcBuf` published atomically on success.

---

## 3. Why `rxc-boot` performs no optimisation passes

Per cREXX's Release 1 bootstrap architecture, `rxc-boot` deliberately omits AST/IR
inlining, constant-folding fixpoint loops, jump-table synthesis, and register
compaction. Keeping `rxc-boot` simple (~460 KB of straightforward C99) ensures
that the trusted C seed is easy to audit on every host compiler (AppleClang,
GCC, MinGW, MSVC), while `G1` and `G2` builds immediately gain full Level L IR
and `rxas -O1` physical optimisations once `G0` `rxc-b` and `rxas` take over.
