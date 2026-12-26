# Pure-Rexx Level G Compiler (`rxc-g`)

`langtools/compilers/levelg/` implements the production pure-Rexx **Level G**
application compiler (`bin/rxc-g`), reusable compilation service
(`bin/llgcompiler.rxbin`), and direct source/module IR interpreter mode
(`rxc-g --run` / `bin/llgdynamic.rxbin`).

Every compiler module in this directory is authored 100% in `options levelb`
(`-x`, compiler exits disabled) over shared Level L infrastructure
(`lib/rxfnsl/` and `langtools/compilers/common/`), preventing bootstrap cycles
while giving Level G full Unicode 17.0.0 XID lexing, automatic class layout,
multi-dimensional and mutating arrays, `<eq>` equivalence, built-in `PARSE`,
`PULL`/`PUSH`/`QUEUE`, `TRACE`, `ON SIGNAL`, `ADDRESS`, `TASK`/`DO PARALLEL`
(`RXTB` v1 task-barrier sealing), Exit Protocol V2 user exits, and direct
LLIR v2 execution.

## Dialect Boundary (`DEC-01` & `DEC-02`)

- **Admitted:** `options levelg` and headerless `.crexx`, `.crx`, and
  non-reserved extensions (`.rxpp`), classes, interfaces, `implements`,
  factories (`*: factory`, named factories, `*: match`), properties (`get`/`set`),
  `tostring` coercion, 1-D and multi-dimensional/bounded arrays, mutating array
  statements (`APPEND`, `INSERT`, `REMOVE`, `CLEAR`), `<eq>`, references
  (`reference`, `dereference`, `snapshot`, `<refvalid>`, `<refsame>`), binary
  and packed memory intrinsics (`<at..*>`, `<packed..*>`, `<sizeof..*>`,
  `<compare..binary>`, `<blen>`), `<typeof>(expr)`, `initialized(expr)` /
  `<initialized>(expr)`, `DO ... LEAVE WITH ... END` block expressions,
  `PARSE`, `PULL`/`PUSH`/`QUEUE`, `TRACE`, `ON SIGNAL` / `SIGNAL`, `ADDRESS`,
  `: task` / `DO PARALLEL [USING ...]`, and user exits.
- **Rejected by design (`CC-AC-01`):**
  - Authored `ASSEMBLER` blocks/instructions (`#ASSEMBLER_ONLY_LEVELB`).
  - Explicit `with register.N[.view]` attribute mappings in Level G source
    (`#REGISTER_MAPPING_ONLY_LEVELB`); imported RXBIN 008 `.attr 0..N` layouts
    from Level B libraries remain consumable through public factories/methods.
  - Dynamic `INTERPRET <string>` inside statically typed Level G frames
    (`DEC-02`); direct file/module execution uses `rxc-g --run` (`llgdynamic`).

## Modules and Delivered Products

| File / Product | Responsibility |
| --- | --- |
| `levelg.rxl` | Level L UTF-8 Unicode 17.0.0 `XID_Start`/`XID_Continue` lexer and LR(1) clause grammar (`llggrammar`), admitting `: task` routines and contextual Level G statements. |
| `llgsymbols.crexx` | O(1) hashed declaration indexes, RXBIN 008 / `contracts/*.rxbin` metadata reader (including `.attr 0..N` layouts imported from Level B packages), and `--import-rxas` header scanner. |
| `llgparse.crexx` | Pure-Rexx `PARSE` (`UPPER`, `LOWER`, `TRIM`, `INTO`, `VAR`, `VALUE`, `ARG`, `PULL`, `SOURCE`, `VERSION`, and shorthand forms) compiler emitting validated `rxparse` v1/v2 binary plans. |
| `llgexits.crexx` | In-process Exit Protocol V2 host (`rxcexits.rxbin` + `RXCP_EXIT_MODULE` / `RXCP_DISABLE_EXIT`) over `rxinvoke`, executing `describe()`, `pre_process()`, `process()`, and `map_diagnostic()` and reparsing `{n}` span-mapped fragments strictly as Level G. |
| `llgfront.crexx` | Clause layout, `options levelg` and headerless `.crexx`/`.crx`/`.rxpp` default routing, automatic 1-based class slot binder (rejecting authored `with register.N`), sibling `.crexx` and `-s` source-root discovery, and autoload metadata. |
| `llggraph.crexx` | Validated LLIR v2 builder (`crexx.g` schema), Tier-1 `llirservices..optimise`, one-generation non-recursive `llirinline` (preserving `arg expose` aliasing and `_roshare` read-only receiver sharing), and `prepare_dynamic` metadata projection. |
| `llgtask.crexx` | `: task` procedure/method validation, transferable type checks, overlapping expression task waves, `DO PARALLEL [USING ...]`, pending-result mutation/escape checks, 25-signal scope abort guards, and `llrxgraph..task_placeholder` 80-byte `RXTB` v1 task-barrier bindings. |
| `llgbody.crexx` | Typed Level G statement and expression resolver (rejecting authored `ASSEMBLER`), lowering OOP/interfaces, 1-D and multi-dimensional arrays, `APPEND`/`INSERT`/`REMOVE`/`CLEAR`, `<eq>`, `PARSE`, `PULL`/`PUSH`/`QUEUE`, `TRACE`, `ON SIGNAL` / `SIGNAL`, `ADDRESS`, and concurrency constructs into `llggraph`. |
| `llgemit.crexx` | Catalogue-checked `RXAS 1.0` selector over `llirgraph` and `llireffects` (`formalborrows`, `callabi`, `switchplan` -> `.jtable auto`), `llsrcmap`-projected `.srcstep` / `.traceevent` records, and `.task` metadata. |
| `llgdynamic.crexx` | Direct Level G semantic-IR interpreter (`bin/llgdynamic.rxbin`) over `rxfnsl-execute` (`llirexecute`), `rxinvoke`, `rxparse`, `_rxsysb`, `lldynamicbudget`, and `lldynamicobserve`, executing Level G programs with zero `.rxas`/`.rxbin` emission and zero assembler/linker closure. |
| `llgcompiler.crexx` | Reusable bounded in-memory `.llgcompiler..request(...)` compilation service (`bin/llgcompiler.rxbin`). |
| `llgcompilecli.crexx` | Pure-Rexx compilation CLI runner (`-i`, `-s`, `-o`, `-l`, `-n`, `-x`, `--import`, `--import-rxas`, `--no-exe-import`, `--project-dependencies`, `--check-project-dependencies`, `--import-resolution-report`) with atomic `llfileoutput` publication. |
| `llgruncli.crexx` | Pure-Rexx direct execution CLI runner (`rxc-g --run [--] <file> [arg ...]`), rejecting compile-only switches with exit code `2` and forwarding trailing arguments and exit codes verbatim. |
| `rxc-g.crexx` | Dedicated Level G compiler and interpreter executable (`bin/rxc-g`, packaged as `tools/rxc-g.rxbin` in portable level packages). |
