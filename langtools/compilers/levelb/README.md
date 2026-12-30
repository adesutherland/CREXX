# Production Pure-Rexx Level B Compiler (`rxc-b` and `llbcompiler`)

`langtools/compilers/levelb/` owns the promoted Release 1 pure-Rexx Level B
infrastructure compiler (`bin/rxc-b`) and the reusable Level B service
(`bin/llbcompiler.rxbin`). Invoke `rxc-b` explicitly to select this compiler.
The public `bin/rxc` is a Level B program. It dispatches compilation to
`rxc-b`, `rxc-g` or `rxc-c` using `--level` or the leading OPTIONS clause.
Headerless `.rexx` selects Classic and other sources default to G. Missing
siblings fail explicitly. Use `crexx --run` for direct G execution.
B and G share project manifest handling in `common/llprojectcli.crexx`.

## Scope and dialect boundary (`DEC-01`)

Level B is cREXX's static, closed infrastructure and bootstrap dialect:

- **Authored 100% in `options levelb` (`-x`)** over shared Level L services
  (`lib/rxfnsl/` and `langtools/compilers/common/`) with zero `lemon`, zero
  `re2c`, zero C/RXPA compiler-pass shims and zero delegation to legacy C
  compiler libraries.
- **Seeded in Stage 1** from raw source by `rxc-boot`, `rxas-boot`, `rxlink`
  and `rxlang`, and verified by three-generation byte-exact convergence
  (`G0 -> G1 == G2`).
- **Supported Level B surface:** typed scalars, 1-D arrays, bounds and in-place
  1-D `CLEAR <place>`, procedures, classes, interfaces, factories, methods,
  `match` constructors, automatic attribute slots plus optional explicit
  `with register.N[.view]` and `register.N.flags.<partition>` views (including
  `register.0` views), references (`reference`/`dereference`), named integer bit
  operators (`<and>`, `<or>`, `<xor>`, `<not>`, `<shl>`, `<shr>`, `<ushr>`,
  `<has>`, `<set>`, `<clear>`, `<idiv>`, `<mod>`, `<rem>`), polymorphic
  angle-bracket expression intrinsics (`<min>`, `<max>`, `<abs>`, `<sign>`,
  `<blen>`, `<typeof>`, `<initialized>`, `<refvalid>`, `<sizeof..*>`,
  `<at..*>`, `<packed..*>`, `<compare..binary>`), optional/exposed/variadic
  formals, structured `DO` (including `DO ... FOR` and
  `DO LABEL <name> ... END [<name>]`) / `SELECT` (with dedicated `SELECT CASE`
  trap refusal) / `ON SIGNAL`, static bootstrap `PARSE [UPPER|LOWER] VAR` and
  `PARSE [UPPER|LOWER] VALUE ... WITH` (`0x5001` `PARSEPLAN` v1: target places,
  `.` drop, whitespace word split, literal delimiters, integer column positions
  `n`/`=n`/`+n`/`-n`), mid-body constant `NUMERIC`, `ADDRESS` (including
  `:name[]` / `:name.` stem/array request bindings and `EXPOSE`/`SANDBOX`),
  `options ... srcmap` RXPP line projection, Unicode 17.0.0
  `XID_Start`/`XID_Continue` identifiers, sibling `.crexx` / `-s` source roots /
  `--import` / `--import-rxas` / `contracts/*.rxbin` import discovery, and
  catalogue-validated inline `ASSEMBLER` (including `ASSEMBLER DO ... END` and
  `func()` procedure symbol operands).
- **Clear intrinsic vs library boundary:** `<xxx>(...)` tokens are explicit
  zero-import compiler intrinsics, whereas ordinary `foo(...)` calls (`length`,
  `upper`, `substr`, `intmin`, `arrayhi`, `binclear`, etc.) always resolve to
  real `library.rxbin` (or user) procedures so edits to `lib/rxfnsb/` always
  take effect and `rxlink` splices their sealed `RXI1` `.inline` capsules from
  `library.rxbin` (including into OOP callers using `dcall` / `resolvefactory`).
- **Excluded constructs (owned by Level G or Level C):** dynamic or ambient
  `PARSE` (`PARSE ARG`, `PARSE PULL`, `PARSE SOURCE`, `PARSE VERSION`,
  `PARSE ... INTO`, `PARSE ... TRIM`, `CASELESS`, dynamic `(expr)` patterns,
  comma multi-templates, shorthand `PARSE expr tpl`), `<eq>`, multi-dimensional
  and non-`CLEAR` mutating arrays (`APPEND`, `INSERT`, `REMOVE`), `TASK`,
  `DO PARALLEL`, `TRACE`, `INTERPRET`, and user compiler exits (`FSAY`, `MSAY`,
  etc.) fail closed with located diagnostics.

## Modules and delivered products

Level B is a standalone Stage-1 bootstrap compiler (`options levelb -x`) in
`langtools/compilers/levelb/` consuming dialect-neutral support services in
`langtools/compilers/common/` and `langtools/common/` with zero Level G coupling:

| File / Product | Owner | Responsibility |
|---|---|---|
| `levelb.rxl` | `compilers/levelb/` | Level L UTF-8 Unicode 17.0.0 XID lexer and LR(1) clause grammar (`llbgrammar`). |
| `llbinmeta.crexx`, `llcoredecl.crexx` | `langtools/common/` | Pure-Rexx `rxfnsb`-only multi-container `cReXx008` / `RXM8` metadata reader and build-dir generated core VM/signal declarations. |
| `llscalar.crexx`, `llsymbols.crexx`, `llsrcmap.crexx`, `llprojdeps.crexx`, `llcompile.crexx`, `llprojectcli.crexx` | `compilers/common/` | Shared numeric/operator promotion, order-independent RXBIN 008 / `contracts/*.rxbin` / `--import-rxas` declaration reader, `@` source-map projection, bounded request/warning/diagnostic session, and CLI/manifest handling. |
| `llbfront.crexx` | `compilers/levelb/` | Level B clause layout, `options` policy, class/interface/slot binder (`with register.N`), multi-file namespace & `-s` source discovery, and native provider contract admission. |
| `llbbody.crexx` | `compilers/levelb/` | Level B lexical scope/shadowing, statement, expression, control-flow, `ADDRESS`, `ON SIGNAL`, `register.N` view, and inline `ASSEMBLER` lowering. |
| `llbir.crexx` | `compilers/levelb/` | Checked Level B LLIR v2 construction, constant/branch folding, and `llirinline` non-recursive leaf/helper inlining. |
| `llbemit.crexx` | `compilers/levelb/` | Catalogue-checked RXAS 1.0 instruction, `.meta`, `formalborrow`, `callabi`, `switchplan` `.jtable auto`, and `llsrcmap`-projected `.srcstep` selector. |
| `llbcompiler.crexx` | `compilers/levelb/` | Reusable in-memory `.llbcompiler..request(...)` SDK facade (`bin/llbcompiler.rxbin`). |
| `llbcompilecli.crexx` | `compilers/levelb/` | Level B CLI entry delegating to `llprojectcli..run_compile_cli` (`rxc-b --help` banner and flags). |
| `rxc-b.crexx` | `compilers/levelb/` | Dedicated Level B compiler executable (`bin/rxc-b`, aliased in CMake as `llrxc-b`). |
| `rxc.crexx` | `compilers/levelb/` | Installed multi-dialect compiler dispatcher (`rxc-b`, `rxc-g`, `rxc-c`) shared by direct callers and `crexx`. |
