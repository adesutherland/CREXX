# Production Pure-Rexx Level B Compiler (`rxc-b`, `llbcompiler`, and `rxc`)

`langtools/compilers/levelb/` owns the promoted Release 1 pure-Rexx Level B
infrastructure compiler (`bin/rxc-b`), the reusable in-memory Level B compiler
service (`bin/llbcompiler.rxbin`), and the public multi-dialect compiler
dispatcher (`bin/rxc`).

Invoke `rxc-b` explicitly (or `rxc --level levelb` / `options levelb`) to select
Level B. Without `--level`, `bin/rxc` inspects the leading `OPTIONS` clause:
headerless `.rexx` sources route to Classic `rxc-c`, `options levelb` routes to
`rxc-b`, and other sources default to `rxc-g`. (`rxc --run` fails closed with
`rc = 2` printing `ERROR: Use crexx --run to execute a source file`; dedicated
`rxc-g --run`, `rxc-c --run`, and `llrexx` run Level G and Classic C directly.)

## Documentation

- [Level B user guide](doc/levelb-user-guide.md) — CLI options, exit statuses,
  project dependency snapshots, `<xxx>` intrinsics, `register.N` views, inline
  `ASSEMBLER`, and embedding `llbcompiler.rxbin`.
- [Level B architecture](doc/levelb-architecture.md) — `G0 -> G1 == G2`
  self-hosting bootstrap, `levelb.rxl` -> `llbfront` -> `llbbody` -> `llbir` ->
  `llbemit` pipeline, reflective `VALUE`/`SYMBOL` metadata, and `#766`
  single-owner optimization boundary.
- [Level B conformance](doc/levelb-conformance.md) — locked-down Release 1
  surface (`DEC-01`, `CC-AC-11`, `CC-AC-12`), enforced negative boundaries, and
  legacy C `rxc` defects eliminated.
- [Definitive Compiler Comparison Matrix](../doc/compiler-comparison-matrix.md) —
  side-by-side comparison across `rxc-boot`, `rxc-b`, `rxc-g`, and `rxc-c`.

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
  `register.0` views), references (`reference`/`dereference`/`snapshot`), named
  integer bit operators (`<and>`, `<or>`, `<xor>`, `<not>`, `<shl>`, `<shr>`,
  `<ushr>`, `<has>`, `<set>`, `<clear>`, `<idiv>`, `<mod>`, `<rem>`), polymorphic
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

| File / Product | Owner | Responsibility |
|---|---|---|
| `levelb.rxl` | `compilers/levelb/` | Level L UTF-8 Unicode 17.0.0 XID lexer and LR(1) clause grammar (`llbgrammar`). |
| `llbinmeta.crexx`, `llcoredecl.crexx` | `langtools/common/` | Pure-Rexx `rxfnsb`-only multi-container `cReXx009` / `RXM9` metadata reader and build-dir generated core VM/signal declarations. |
| `llscalar.crexx`, `lltypedimports.crexx`, `llsymbols.crexx`, `llsrcmap.crexx`, `llprojdeps.crexx`, `llcompile.crexx`, `llprojectcli.crexx` | `compilers/common/` | Shared numeric/operator promotion, order-independent RXBIN 009 / `contracts/*.rxbin` / `--import-rxas` declaration reader, `@` source-map projection, bounded request/warning/diagnostic session, and CLI/manifest handling. |
| `llbfront.crexx` | `compilers/levelb/` | Level B clause layout, `options` policy, class/interface/slot binder (`with register.N`), multi-file namespace & `-s` source discovery, and native provider contract admission. |
| `llbbody.crexx` | `compilers/levelb/` | Level B lexical scope/shadowing, statement, expression, control-flow, static `PARSEPLAN` v1, `ADDRESS`, `ON SIGNAL`, `register.N` view, and inline `ASSEMBLER` lowering. |
| `llbir.crexx` | `compilers/levelb/` | Checked Level B LLIR v2 construction, constant/branch folding, and single-owner `llirinline` tiny-leaf/exposed-helper inlining. |
| `llbemit.crexx` | `compilers/levelb/` | Catalogue-checked RXAS 1.0 instruction, reflective `.meta`, `formalborrows`, lean call ABI, `switchplan` `.jtable auto`, and `llsrcmap`-projected `.srcstep` selector. |
| `llbcompiler.crexx` | `compilers/levelb/` | Reusable in-memory `.llbcompiler..request(...)` SDK facade (`bin/llbcompiler.rxbin`). |
| `llbcompilecli.crexx` | `compilers/levelb/` | Level B CLI entry delegating to `llprojectcli..run_compile_cli` (`rxc-b --help` banner and flags). |
| `rxc-b.crexx` | `compilers/levelb/` | Dedicated Level B compiler executable (`bin/rxc-b`, aliased in CMake as `llrxc-b`). |
| `rxc.crexx` | `compilers/levelb/` | Installed multi-dialect compiler dispatcher (`rxc-b`, `rxc-g`, `rxc-c`) shared by direct callers and `crexx`. |
