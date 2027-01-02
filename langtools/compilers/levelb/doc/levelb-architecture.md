# Level B compiler architecture (`rxc-b`, `llbcompiler`, and `rxc`)

<a id="level-b-compiler-architecture"></a>

`langtools/compilers/levelb/` implements cREXX's self-hosted pure-Rexx Level B
infrastructure compiler (`bin/rxc-b`, `bin/llbcompiler.rxbin`) and the public
multi-dialect compiler dispatcher (`bin/rxc`).

The user-facing CLI and language surface are covered in the
[Level B user guide](levelb-user-guide.md); dialect boundaries and legacy `rxc`
bug exclusions are recorded in [Level B conformance](levelb-conformance.md).

---

## 1. Self-hosting convergence (`G0 -> G1 == G2`)

Level B is strictly isolated from Level G and Classic Level C so the bootstrap
graph is acyclic:

1. **Stage 0 (C99 seed):** [`rxc-boot`](../../../../compiler/boot/README.md) and
   `rxas-boot` compile `library.rxbin` and the Level L core packages
   (`rxfnsl.rxbin`, `rxfnsl-analysis.rxbin`, `rxfnsl-rxas.rxbin`).
2. **Stage 1 (`G0`):** `rxc-boot`, `rxas-boot`, and Stage-1 `rxlang` / `rxas` /
   `rxlink` compile `langtools/common/`, `langtools/compilers/common/`, and
   `langtools/compilers/levelb/` into Generation-0 `rxc-b`.
3. **Self-hosted convergence (`G1 == G2`):** `G0` `rxc-b` + `rxas` + `rxlink`
   compile the complete Level B generation inventory (`G1`), and `G1` recompiles
   the identical source set (`G2`). The build verifies **byte-exact equality**
   across every `G1` and `G2` `.rxas`, `.rxbin`, and linked package image
   (`bootstrap/verified.stamp`).

---

## 2. Compilation pipeline and module ownership

```mermaid
flowchart LR
  SRC["UTF-8 Source + RXPP @[] Map"] --> FRONT["llbfront + levelb.rxl + llsymbols"]
  IMP["RXBIN 009 + contracts/*.rxbin + -s Sources"] --> FRONT
  FRONT --> BODY["llbbody + llscalar"]
  BODY --> IR["llbir (Checked LLIR v2 + single-owner llirinline)"]
  IR --> EMIT["llbemit (RXAS 1.0 + formalborrows + switchplan + .meta)"]
```

| Module | Layer | Responsibility |
|---|---|---|
| `levelb.rxl` (`llbgrammar`) | `levelb/` | Level L `LFP1` packed Unicode 17.0.0 `XID_Start`/`XID_Continue` DFA (`--reuse-lexer`) and canonical LR(1) clause tables. |
| `llbinmeta.crexx`, `llcoredecl.crexx` | `langtools/common/` | Pure-Rexx `cReXx009` multi-container + `RXM9`/`RXC9`/`RXD9` declaration reader and generated core VM/signal declarations (zero native `rxcontract` plugin dependency). |
| `llscalar.crexx`, `lltypedimports.crexx`, `llsymbols.crexx`, `llsrcmap.crexx`, `llprojdeps.crexx`, `llcompile.crexx`, `llprojectcli.crexx` | `compilers/common/` | Numeric promotion & scalar codecs, order-independent binary/contract/source import resolver with ambiguity diagnostics, `@` source-map lookup, selective `F`/`H` dependency snapshots, bounded request session, and shared CLI driver. |
| `llbfront.crexx` | `levelb/` | Two-pass Level B binder: `OPTIONS` policy, `NAMESPACE ... EXPOSE`, multi-file sibling/`-s` discovery, class/interface/`implements` verification, 1-D bounded field wire types, automatic 1-based slots and `with register.N[.view]` layout, and routine formal tables. |
| `llbbody.crexx` | `levelb/` | Lexical block scoping (`DO` control-variable isolation, `#NOT_IN_SAME_SCOPE` warnings, `DO LABEL`), typed expressions, `<xxx>` intrinsics, 1-D `CLEAR`, static `0x5001` `PARSEPLAN` v1 lowering, `DO ... ON SIGNAL`, `ADDRESS`, and early `llrxas..program` validation of authored `ASSEMBLER`. |
| `llbir.crexx` | `levelb/` | Zero-copy checked LLIR v2 construction (`b` family v1), `llirservices..optimise` constant/branch folding, and bounded 1-generation `llirinline` expansion. |
| `llbemit.crexx` | `levelb/` | Catalogue-checked `RXAS 1.0` selector over `llirgraph` and `llireffects` (`formalborrows`, lean direct-call flag elision, `switchplan` `.jtable auto`), block-local object `null` retirement, reflective `VALUE`/`SYMBOL` `.meta` tracking, and `llrxas..program.finish(0)` emission. |
| `llbcompiler.crexx`, `llbcompilecli.crexx`, `rxc-b.crexx`, `rxc.crexx` | `levelb/` | In-memory `.llbcompiler..request` service (`bin/llbcompiler.rxbin`), `bin/rxc-b` CLI, and `bin/rxc` multi-dialect router. |

---

## 3. Key architectural mechanisms

### Single-owner compiler / `rxas` / `rxlink` optimization split (`#766`)

- **Zero-copy LLIR v2 (`rxfnsl`):** Internal `schema_data`, `module`, and pool
  transfers borrow via `expose` / `reference` and `module.adopted` /
  `change.adopted` move handoffs (`arena.appendcore`), avoiding recursive
  `RXVM_VAL_OBJ` deep copies.
- **Source-owned specialization in `llbir` / `llbemit`:**
  - `llbir` retains zero-formal `.void` procedures as ordinary calls before
    constructing an `.llirinline..request`, and limits source-level inlining to
    acyclic call-free tiny leaves (`_cost <= 16` with `sites * cost <= 48`, or
    single-site `<= 32`) and single-site exposed-formal helpers (`<= 32`).
    Multi-BIF and high-fan-in helpers remain single procedures for `rxas` `RXI1`
    sealing and budgeted `rxlink` splicing.
  - `llbemit` applies `formalborrows` (borrowing read-only non-escaping `a1..aN`
    formals directly without entry `scopy`/`bcopy`), omits redundant `setflags`
    on non-optional direct-call value operands, lowers `>= 4`-arm constant `.int`
    `=` / `.string` `==` `SELECT` blocks to `.jtable auto` (`jumpi`/`jumps`),
    elides adjacent target-slot copies (`_direct`), and calls
    `_target.finish(0)` so physical register compaction runs once in `rxas`.

### Reflective `VALUE()` and `SYMBOL()` caller metadata

- Under `-n`, `llbemit` emits `META_REG` (`rN`/`aN`/`gN`), `META_CONST`, and
  `META_CLEAR` records for all visible local bindings across scope entry,
  shadowing, and block exit.
- Under default optimisation, ordinary procedures incur zero metadata pinning,
  while procedures containing direct calls resolved to `rxfnsb.value` or
  `rxfnsb.symbol` emit accurate surviving-location and constant metadata for the
  immediate caller frame (inserting `cnop` after the reflective call only when no
  instruction separates the return address from a subsequent metadata update).
