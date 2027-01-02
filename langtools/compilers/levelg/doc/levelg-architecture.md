# Level G compiler architecture

<a id="level-g-compiler-architecture"></a>

`langtools/compilers/levelg/` implements cREXX's Release 1 Pure-Rexx Level G
application compiler (`bin/rxc-g`, `bin/llgcompiler.rxbin`) and direct IR
interpreter (`rxc-g --run`, `bin/llgdynamic.rxbin`). Every compiler and
interpreter module is authored in `options levelb` (`-x`) and compiled by
`rxc-b`, preventing bootstrap cycles between the application dialect and the
Stage-1 infrastructure seed.

The user-facing surface is covered in the [user guide](levelg-user-guide.md);
dialect rules, boundaries, and legacy `rxc` bug exclusions are recorded in
[conformance](levelg-conformance.md); and side-by-side comparisons across all
five compilers appear in the
[Definitive Compiler Comparison Matrix](../../doc/compiler-comparison-matrix.md)
(acceptance criteria `CC-AC-01`, `CC-AC-06..14` are tracked in
`research/level-l/compilers/PLAN.md` when `research/` is present).

---

## Pipeline and component ownership

```mermaid
flowchart LR
  SRC["UTF-8 Source + RXPP @[] Map"] --> FRONT["llgfront + levelg.rxl + llsymbols"]
  IMP["RXBIN 009 + contracts/*.rxbin + -s Sources"] --> FRONT
  FRONT --> EXITS["llgexits (Exit Protocol V2 via rxinvoke)"]
  EXITS --> BODY["llgbody + llgparse + llgtask"]
  BODY --> GRAPH["llggraph (Validated LLIR v2 + llirinline)"]
  GRAPH --> EMIT["llgemit (RXAS 1.0 + formalborrows + switchplan + .task)"]
  GRAPH --> DYN["llgdynamic (llirexecute + rxinvoke + rxparse)"]
```

| Module | Package Closure | Responsibility |
|---|---|---|
| `levelg.rxl` (`llggrammar`) | `llgcompiler`, `llgdynamic`, `rxc-g` | Level L `LFP1` packed Unicode 17.0.0 `XID_Start`/`XID_Continue` DFA (`--reuse-lexer`) and LR(1) clause-projection tables. |
| `common/llsymbols.crexx` (over `llbinmeta` + `llcoredecl`) | `llbcompiler`, `llgcompiler`, `llgdynamic`, `rxc-b`, `rxc-g` | Shared FNV-1a O(1) declaration tables, order-independent pure-Rexx RXBIN 009 (`cReXx009`, `RXM9`/`RXC9`/`RXD9`) / `contracts/*.rxbin` metadata projection, generated `llcoredecl` VM/signal signatures, and optional `--import-rxas` header scanning (`0` `rxfnsl-rxas` imports). |
| `llgparse.crexx` | `llgcompiler`, `llgdynamic`, `rxc-g` | Pure-Rexx `PARSE` template compiler emitting validated v1 static and v2 dynamic binary plans for `parseplan` and `rxparse.cursor` (`classic_numeric=0`). |
| `llgexits.crexx` | `llgcompiler`, `llgdynamic`, `rxc-g` | Process-cached Exit Protocol V2 host over `loadmodule` and `rxinvoke.member_catalogue`. Skips certified built-in keywords, runs `describe()`, `pre_process(.token[])`, and `process(.token[])` in-process, and interpolates `{n}` token-mapped fragments for strict Level G re-parsing. |
| `llgfront.crexx` | `llgcompiler`, `llgdynamic`, `rxc-g` | Level G two-pass `OPTIONS` / `NAMESPACE ... EXPOSE` / `IMPORT` binder, sibling & `-s` multi-file namespace discovery, automatic 1-based class slot layout (`#REGISTER_MAPPING_ONLY_LEVELB` in G source, importing compiled B register-view layouts), interface `implements` & `rxsig1` contract verification, and autoload hint tracking. |
| `llgtask.crexx` | `llgcompiler`, `llgdynamic`, `rxc-g` | Gate F transferability and channel-codec checks, 80-byte SHA-256 XOR `RXTB` v1 placeholder computation, and the 25-signal parallel controller abort mask (excluding `POSIX_CHLD`). |
| `llgbody.crexx` (`+ common/llscalar.crexx`) | `llgcompiler`, `llgdynamic`, `rxc-g` | Level G typed statement and expression resolver: OOP, 1-D & multi-D arrays, `APPEND`/`INSERT`/`REMOVE`/`CLEAR`, `<eq>`, `PARSE`/`PUSH`/`QUEUE`/`PULL`/`TRACE`/task lowering, `ON SIGNAL`, `SIGNAL`, and `ADDRESS`. |
| `llggraph.crexx` | `llgcompiler`, `llgdynamic`, `rxc-g` | Emitter-independent Level G LLIR v2 module builder (zero-copy `llirservices..optimise`, bounded 1-generation tiny-leaf/1-site-alias `llirinline`, passive `TRACE` side-table, and `prepare_dynamic()`), importing `rxfnsl-analysis` only so AOT and `--run` share one IR owner. |
| `llgemit.crexx` | `llgcompiler`, `rxc-g` *(excluded from `llgdynamic`)* | Catalogue-checked `RXAS 1.0` selector over `llirgraph` and `llireffects` (`formalborrows`, `callabi`, `switchplan` `.jtable auto`), `llrxas..program.finish(0)` pass-through, `llsrcmap` `.srcstep` anchors, passive `.traceevent` projection + `__rxtrace_handler` helpers, and `.task` `RXTB` directives. |
| `llgdynamic.crexx` | `llgdynamic`, `rxc-g` *(excluded from `llgcompiler`)* | Direct Level G IR interpreter over `rxfnsl-execute` (`llirexecute`), `rxinvoke`, `rxparse`, `lldynamicbudget`, and `lldynamicobserve`. |
| `common/{llcompile,llprojectcli}.crexx`, `llgcompiler.crexx`, `llgcompilecli.crexx`, `llgruncli.crexx`, `rxc-g.crexx` | Services & CLI | Shared request/CLI lifecycle, bounded `.llgcompiler..request(...)` service (`bin/llgcompiler.rxbin`), `--run` source CLI (`llgruncli`), and top-level `bin/rxc-g` dispatcher. |

---

## Key architectural contracts

### 1. Package closure isolation

- `bin/llgcompiler.rxbin` contains `common/` support modules + `levelg`
  frontend/body, `llggraph`, and `llgemit` (`rxfnsl-analysis` + `rxfnsl-rxas`), with
  **zero** static `rxcexits`, `rxfnsl-execute`, or native `rxcontract` linkage.
- `bin/llgdynamic.rxbin` contains `common/` support modules + `levelg`
  frontend/body, `llggraph`, and `llgdynamic` (`rxfnsl-analysis` + `rxfnsl-execute`),
  with **zero** `llgemit`, `rxfnsl-rxas`, assembler, or linker linkage.

### 2. Structured concurrency and `RXTB` v1 task sealing

- `: task` procedures (`kind=1`), `: task` methods on codec-bearing classes
  (`kind=2`, requiring `to_channel` + `from_channel`), and `.taskwork`
  factories (`kind=3`, requiring `run(request, context)`) emit `.task "<fqn>"`
  metadata (`META_TASK_TARGET` tag 19) and pass an 80-byte deterministic
  SHA-256 XOR placeholder into `.concurrency..tasktarget.binding(...)`.
- Direct self-recursion inside a `: task` body lowers to an ordinary in-worker
  call; external and expression calls lower to `.taskarguments` submission waves
  on `.taskpool.process_default()` or the active `DO PARALLEL [USING ...]`
  controller scope, guarded by the 25-signal `scope.abort(...)` handler.
- During `rxas` assembly and `rxlink` linking, `llrxgraph` validates auxiliary
  `from_channel` / `run` targets and atomically seals all 80-byte `RXTB` v1
  constant-pool records.

### 3. In-process Exit Protocol V2 (`llgexits` over `rxinvoke`)

- User exits in `rxcexits.rxbin` and `RXCP_EXIT_MODULE` remain compiled Level B
  classes (`rxcpexits.*`). `llgexits` loads exit bundles once per cache key via
  `loadmodule`, inspects their RXBIN 009 contracts via `llsymbols`, and invokes
  `describe()`, `pre_process(.token[])`, and `process(.token[])` directly
  in-process through `rxinvoke..member_catalogue` with zero child VM spawns.
- Certified keywords (`address`, `parse`, `pull`, `push`, `queue`, `signal`,
  `trace`) are lowered natively by `rxc-g` even under `-x`.
- Replacement fragments and deduplicated `file_tail` helpers returned by exits
  are interpolated with `{n}` token provenance and re-parsed strictly under
  Level G rules (forbidding raw `ASSEMBLER` and `with register.N`).

### 4. Direct IR execution (`llgdynamic` over `llirexecute` and `rxinvoke`)

- `llgdynamic` lowers `llggraph` (`prepare_dynamic()`) into an execution-admitted
  `llir..module` backed by a session-owned flat integer-handle cell arena in
  `runtime_service` (globals, frame slots, class attributes, nested 1-D/multi-D
  and mutating arrays, register links, and frame-checked references expired via
  `llirexecute..lifecycle.frameleave`), avoiding RXVM `.object` value-copy
  detachment across live receivers, array rows, `expose` formals, and references.
- Intra-module calls run natively inside `llirexecute..session` under explicit
  fuel, frame-depth, cell, and retained-byte budgets (`lldynamicbudget`).
- External compiled procedures, factories, and methods (including `.object`,
  interfaces, multi-dimensional `.T[*]` arrays, and `arg expose` writeback)
  bridge through `interpreter/rxvminvoke.c` (`rxinvoke`).

### 5. Single-owner optimization boundary and passive `TRACE` (`#766` / `CC-AC-13`)

- **Zero-copy shared LLIR (`llir`, `llirservices`, `llirinline`):** Internal
  `schema_data`, `module`, and `.int[]`/`.binary[]` tables pass via zero-copy
  `expose` / `adopted` borrows with frozen precomputed `_opflags` and
  `arena.appendcore`, avoiding `RXVM_VAL_OBJ` deep copies across `rxc-g`.
- **Bounded source-level inlining vs `rxas`/`rxlink`:** `llggraph` retains
  zero-formal `.void` calls in RXAS (skipping redundant whole-module IR
  rebuilds) and restricts default 1-generation `llirinline` strictly to
  call-free tiny leaves (`_anycall[f] = 0` with `(_incount[f] = 1 & _cost[f] <= 32)`
  or `(_cost[f] <= 16 & _incount[f] * _cost[f] <= 48)`) and single-site
  exposed-formal helpers (`_hasalias[f] = 1 & _incount[f] = 1 & _cost[f] <= 32`).
  Multi-BIF helpers and library `RXI1` capsules remain owned by `rxas` sealing
  and `rxlink` (`llrxi1splice`, `max_growth = 160`), and `llgemit` calls
  `llrxas..program.finish(0)` so physical register compaction runs once in `rxas`.
- **Passive `TRACE` side-table:** `llgbody` records variable-read (`V`),
  assignment (`A`), stem-factory (`F`), compound-key (`C`), and literal (`L`)
  trace observations in a passive `llggraph` side-table with zero LLIR
  instructions, zero SSA uses, and zero register/lifetime pinning. `llgemit`
  projects only surviving, unoverwritten post-optimization values to
  `.traceevent` metadata so adding `TRACE` never alters how `rxc-g` optimizes
  ordinary instructions or frame sizes.
