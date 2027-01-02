# Pure-Rexx Level G Compiler (`rxc-g`)

`langtools/compilers/levelg/` implements the production pure-Rexx **Level G**
application compiler (`bin/rxc-g`), reusable compilation service
(`bin/llgcompiler.rxbin`), and direct source/module IR interpreter mode
(`rxc-g --run` / `bin/llgdynamic.rxbin`).

The native `rxc-g` launcher links the filesystem and Classic stream providers
statically. This lets `--run` import RexxScript and its Classic library from
the SDK without configuring a plugin search path. Keep `rxunicode-core.rxbin`
beside `classlib.rxbin`, `rxfnsc.rxbin` and `rexxscript.rxbin` so the program
can run from outside the SDK directory.

Every compiler module in this directory is authored 100% in `options levelb`
(`-x`, compiler exits disabled) over shared Level L infrastructure
(`lib/rxfnsl/` and `langtools/compilers/common/`), preventing bootstrap cycles
while giving Level G full Unicode 17.0.0 XID lexing, automatic class layout,
multi-dimensional and mutating arrays, `<eq>` equivalence, unified `<xxx>`
polymorphic intrinsics (`<min>`, `<max>`, `<abs>`, `<sign>`, `<has>`, `<ushr>`),
built-in `PARSE`, `PULL`/`PUSH`/`QUEUE`, passive `TRACE`, `ON SIGNAL`,
`ADDRESS`, `TASK`/`DO PARALLEL` (`RXTB` v1 task-barrier sealing), Exit Protocol
V2 user exits, and direct LLIR v2 execution.

For full documentation, see:

- [Level G user guide](doc/levelg-user-guide.md)
- [Level G architecture](doc/levelg-architecture.md)
- [Level G conformance and dialect boundaries](doc/levelg-conformance.md)
- [Definitive Compiler Comparison Matrix](../doc/compiler-comparison-matrix.md)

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
    (`#REGISTER_MAPPING_ONLY_LEVELB`); imported RXBIN 009 `.attr 0..N` layouts
    from Level B libraries remain consumable through public factories/methods.
  - Dynamic `INTERPRET <string>` inside statically typed Level G frames
    (`DEC-02`); direct file/module execution uses `rxc-g --run` (`llgdynamic`).

## Modules and Delivered Products

Level G is an independent application compiler (`options levelb -x`) in
`langtools/compilers/levelg/` so onward Level G development never rebuilds
Stage-1 `rxc-b`, while consuming dialect-neutral support services in
`langtools/compilers/common/` and `langtools/common/`:

| File / Product | Owner | Responsibility |
| --- | --- | --- |
| `levelg.rxl` | `compilers/levelg/` | Level L UTF-8 Unicode 17.0.0 `XID_Start`/`XID_Continue` lexer and LR(1) clause grammar (`llggrammar`), admitting `: task` routines and contextual Level G statements. |
| `llscalar.crexx`, `lltypedimports.crexx`, `llsymbols.crexx`, `llsrcmap.crexx`, `llprojdeps.crexx`, `llcompile.crexx`, `llprojectcli.crexx`, `lldynamicbudget.crexx`, `lldynamicobserve.crexx` | `compilers/common/` | Shared numeric promotion, order-independent RXBIN/RXAS declaration reader (over `langtools/common/{llbinmeta,llcoredecl}` with zero `rxfnsl-rxas` imports), `@` source-map projection, CLI/request lifecycle, and interpreter budget/provenance services. |
| `llgfront.crexx` | `compilers/levelg/` | Level G clause layout, `options` policy, automatic class/interface/slot binder, multi-file namespace & `-s` source discovery, and imported Level B class/contract admission. |
| `llgbody.crexx` | `compilers/levelg/` | Level G typed statement, expression, OOP, multi-D/mutating array, `<eq>`, control-flow, `ON SIGNAL`, and `ADDRESS` lowering. |
| `llgparse.crexx` | `compilers/levelg/` | Pure-Rexx `PARSE` (`UPPER`, `LOWER`, `TRIM`, `INTO`, `VAR`, `VALUE`, `ARG`, `PULL`, `SOURCE`, `VERSION`, and shorthand forms) compiler emitting validated `rxparse` v1/v2 binary plans. |
| `llgexits.crexx` | `compilers/levelg/` | In-process Exit Protocol V2 host (`rxcexits.rxbin` + `RXCP_EXIT_MODULE` / `RXCP_DISABLE_EXIT`) over `rxinvoke`, executing `describe()`, `pre_process()`, `process()`, and `map_diagnostic()` and reparsing `{n}` span-mapped fragments strictly as Level G. |
| `llgtask.crexx` | `compilers/levelg/` | `: task` procedure/method validation, transferable type checks, overlapping expression task waves, `DO PARALLEL [USING ...]`, pending-result mutation/escape checks, 25-signal scope abort guards, and 80-byte `RXTB` v1 task-barrier placeholder computation. |
| `llggraph.crexx` | `compilers/levelg/` | Emitter-independent checked Level G LLIR v2 builder (`prepare()` & `prepare_dynamic()`, zero-copy `llirservices..optimise` + bounded 1-generation `llirinline`, importing `rxfnsl-analysis` only). |
| `llgemit.crexx` | `compilers/levelg/` *(AOT only; excluded from `llgdynamic`)* | Catalogue-checked `RXAS 1.0` selector over `llirgraph` and `llireffects` (`formalborrows`, `callabi`, `switchplan` -> `.jtable auto`), `llrxas..program.finish(0)` pass-through to `rxas`, `llsrcmap`-projected `.srcstep` / passive `.traceevent` records, and `.task` metadata. |
| `llgdynamic.crexx` | `compilers/levelg/` | Direct Level G semantic-IR interpreter (`bin/llgdynamic.rxbin`) over `rxfnsl-execute` (`llirexecute`), `rxinvoke`, `rxparse`, `_rxsysb`, `lldynamicbudget`, and `lldynamicobserve`, executing `llggraph` programs with zero `.rxas`/`.rxbin` emission and zero emitter/assembler/linker/`rxfnsl-rxas` closure. |
| `llgcompiler.crexx` | `compilers/levelg/` | Reusable bounded in-memory `.llgcompiler..request(...)` SDK facade (`bin/llgcompiler.rxbin`). |
| `llgcompilecli.crexx` | `compilers/levelg/` | Thin Level G compilation CLI entry delegating to `llprojectcli..run_compile_cli`. |
| `llgruncli.crexx` | `compilers/levelg/` | Pure-Rexx direct execution CLI runner (`rxc-g --run [--] <file> [arg ...]`), rejecting compile-only switches with exit code `2` and forwarding trailing arguments and exit codes verbatim. |
| `rxc-g.crexx` | `compilers/levelg/` | Dedicated Level G compiler and interpreter executable (`bin/rxc-g`, packaged as `tools/rxc-g.rxbin` in portable level packages). |
