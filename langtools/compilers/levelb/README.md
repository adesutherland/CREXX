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
- **Supported Level B surface:** typed scalars, 1-D arrays and bounds,
  procedures, classes, interfaces, factories, methods, `match` constructors,
  automatic attribute slots plus optional explicit `with register.N[.view]`
  and `register.N.flags.<partition>` views (including `register.0` views),
  references (`reference`/`dereference`), optional/exposed/variadic formals,
  structured `DO` (including `DO ... FOR`) / `SELECT` / `ON SIGNAL`, mid-body
  constant `NUMERIC`, `ADDRESS` (including `:name[]` stem/array request
  bindings), `options ... srcmap` RXPP line projection, Unicode 17.0.0
  `XID_Start`/`XID_Continue` identifiers, sibling `.crexx` / `-s` source roots
  / `--import` / `--import-rxas` / `contracts/*.rxbin` import discovery, and
  catalogue-validated inline `ASSEMBLER` (including `ASSEMBLER DO ... END` and
  `func()` procedure symbol operands).
- **Excluded constructs (owned by Level G or Level C):** `PARSE`, `<eq>`,
  multi-dimensional and mutating arrays (`APPEND`, `INSERT`, `REMOVE`,
  `CLEAR`), `TASK`, `DO PARALLEL`, `INTERPRET`, and user compiler exits fail
  closed with located diagnostics.

## Modules and delivered products

| File / Product | Responsibility |
|---|---|
| `levelb.rxl` | Level L UTF-8 Unicode 17.0.0 XID lexer and LR(1) clause grammar (`llbgrammar`). |
| `llbsymbols.crexx` | O(1) hashed declaration indexes, RXBIN 008 / `contracts/*.rxbin` import reader and optional `--import-rxas` header scanner. |
| `llbfront.crexx` | Clause layout, `options` policy, class/interface/slot binder, multi-file namespace & `-s` source discovery, and native provider contract admission. |
| `llbbody.crexx` | Statement, expression, control-flow, `ADDRESS`, `ON SIGNAL`, `register.N` view, and inline `ASSEMBLER` lowering to checked LLIR v2. |
| `llbir.crexx` | Checked LLIR v2 construction, constant/branch folding, `llirinline` non-recursive leaf/helper inlining, `formalborrow`, `callabi` and `switchplan`. |
| `llbemit.crexx` | Catalogue-checked RXAS 1.0 instruction, `.meta`, `.jtable auto` and `llsrcmap`-projected `.srcstep` selector. |
| `llbcompiler.crexx` | Reusable in-memory `.llbcompiler..request(...)` service (`bin/llbcompiler.rxbin`) with bounded work, depth, byte and register budgets. |
| `llbcompilecli.crexx` | Shared pure-Rexx CLI runner (`-i`, `-s`, `-o`, `-l`, `-n`, `-x`, `--import`, `--import-rxas`, `--no-exe-import`, `-dp`) and atomic `llfileoutput` publication. |
| `rxc-b.crexx` | Dedicated Level B compiler executable (`bin/rxc-b`, aliased in CMake as `llrxc-b`). |
| `rxc.crexx` | Installed compiler dispatcher shared by direct callers and the build driver. |
