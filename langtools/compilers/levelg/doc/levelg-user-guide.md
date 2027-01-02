# Level G compiler user guide (`rxc-g`, `llgcompiler`, and `llgdynamic`)

<a id="level-g-user-guide"></a>

`rxc-g` compiles statically typed Level G cREXX source (`.crexx`, `.crx`, and
headerless non-`.rexx` files) to `RXAS 1.0`, or executes a Level G source file
directly from validated semantic IR when invoked with `--run`. The reusable
`llgcompiler.rxbin` and `llgdynamic.rxbin` service images expose the same
bounded compilation and IR-execution capabilities in memory without CLI file I/O.

`langtools/compilers/levelg/` is authored 100% in `options levelb` (`-x`) over
shared Level L services (`lib/rxfnsl/` and `langtools/compilers/common/`).
Keeping Level G separate from the static bootstrap compiler (`rxc-b`) avoids
self-hosting bootstrap cycles while allowing the application dialect to evolve.

Read [Level G architecture](levelg-architecture.md) for module ownership,
IR/RXAS lowering, `#766` single-owner optimization boundaries, `RXTB` sealing,
Exit Protocol V2 hosting, and the `llgdynamic` execution bridge. Read
[Level G conformance](levelg-conformance.md) for the admitted language surface,
`DEC-01` dialect boundaries, and documented legacy `rxc` bug exclusions, and
consult the [Definitive Compiler Comparison Matrix](../../doc/compiler-comparison-matrix.md)
for side-by-side differences across `rxc-boot`, `rxc-b`, `rxc-g`, `rxc-c`, and
`rxc`.

---

## Command-line workflows

### Ahead-of-time compilation (`rxc-g` -> `rxas` -> `rxlink` -> `rxvm`)

```sh
bin/rxc-g -i bin -o hello hello.crexx
bin/rxas -o hello hello.rxas
bin/rxlink -s -o hello-linked hello.rxbin bin/library.rxbin bin/classlib.rxbin bin/rxfnsg.rxbin
bin/rxbvm hello-linked.rxbin -a first 'second argument'
```

Supported compilation options:

| Option | Meaning |
|---|---|
| `-i dir1[;dir2...]` | Add RXBIN 009 / `.rxplugin` / `contracts/*.rxbin` import search directories (repeatable). |
| `-s`, `--source dir1[;dir2...]` | Add sibling/project source import search directories (repeatable). |
| `-o output_stem` | Destination stem or `.rxas` path. Failed requests publish zero output and preserve any prior file. |
| `-l location` | Working location directory for relative input/output stems. |
| `-n` | Disable Tier-1 LLIR semantic folding and bounded 1-generation `llirinline` call inlining. |
| `-x` | Disable user compiler exits (`rxcexits.rxbin` / `RXCP_EXIT_MODULE`). Built-in Level G `PARSE`, `PULL`, `PUSH`, `QUEUE`, `TRACE`, `SIGNAL`, and `ADDRESS` remain active. |
| `--level levelg` | Explicitly select Level G (`g` or `levelg`). |
| `-E UTF8` | Confirm source encoding (`UTF8` or `ASCII`). |
| `--diagnostics raw` | Emit raw warning/error codes without localized prose (also enabled by `CREXX_DIAGNOSTICS=raw`). |
| `--import ns` | Inject an imported namespace before user clauses (repeatable). |
| `--import-rxas` | Admit `.rxas` header scanning in `-i` directories when no `.rxbin` is present. |
| `--no-exe-import` | Do not append the compiler executable's directory to `-i` roots. |
| `--autoload` / `--no-autoload` | Enable (default) or suppress `.meta` runtime autoload hints. |
| `-dp` | Parse, run exits, and type-check without writing `.rxas` output. |
| `--project-dependencies <file>` | Write a `crexx.project-dependencies/v1` selective `F`/`H` SHA-256 dependency manifest for `crexx` incremental builds. |
| `--check-project-dependencies <file>` | Verify an existing `crexx.project-dependencies/v1` manifest (`0` current, `2` stale/missing/invalid). |
| `--import-resolution-report <file>` | Write deterministic JSON provenance for every candidate and selected import. |

All compilation, input, and publication errors write to `stderr` and return exit
status `1`; CLI usage errors and `--check-project-dependencies` cache misses
return exit status `2`.

### Direct source interpretation (`rxc-g --run`)

```sh
bin/rxc-g --run hello.crexx first 'second argument'
bin/rxc-g --run -- -dashname.crexx arg1
```

`--run` must be the first switch. It validates the Level G program into checked
LLIR v2 (`llggraph`) and executes it directly on `rxfnsl-execute` (`llirexecute`)
and `rxinvoke` with zero `.rxas` or `.rxbin` emission and zero assembler or
linker dependency:

- Every token after the source filename is passed verbatim as a program CLI
  argument (`arg argv = .string[]` or `PARSE ARG` / `arg[i]`).
- Usage errors return `2`; missing or unreadable source files return `1`;
  ordinary integer `main` returns propagate as the command status.
- Compiled Level B, Level G, and native RXPA libraries (`library.rxbin`,
  `classlib.rxbin`, `rxfnsg.rxbin`, `rxunicode-core.rxbin`, and adjacent
  providers) are invoked in-process through `rxinvoke`.
- Per `DEC-02`, Level G interpretation covers direct file/module execution and
  bounded embedded `llgdynamic` sessions; in-language dynamic
  `INTERPRET <string>` inside statically typed Level G frames is excluded.

---

## Language surface highlights

### Source headers and file extension defaults

- Explicit `options levelg` selects Level G alongside optional `comments_hash` /
  `comments_noh`, `comments_dash` / `comments_nodash`, `comments_slash` /
  `comments_noslash`, `numeric_common` / `numeric_classic`, and `srcmap` (RXPP
  `@[...]` line projection). Conflicting comment flags fail closed with
  `#INCOMPATIBLE_OPTIONS`.
- Headerless `.crexx`, `.crx`, `.rxpp`, and non-`.rexx` sources default to
  Level G (`options levelg`). Headerless `.rexx` files belong to Classic Level C
  and are rejected by `rxc-g` unless they declare `options levelg`.
- Identifiers admit full Unicode 17.0.0 `XID_Start` / `XID_Continue` scalars.

### Dialect boundary (`DEC-01`: Level G vs Level B)

- **Owned by Level G (rejected in `rxc-b`):**
  - Multi-dimensional and custom-bound arrays (`.int[3, 4]`, `.string[0 to 9]`,
    `.float[*, *]`) and mutating array statements (`append arr with val`,
    `insert arr with val at idx`, `remove arr at idx [for n | to end]`,
    `clear arr`).
  - Object structural equivalence `lhs <eq> rhs` over `.data..ObjectEquatable`,
    property sugar (`obj.prop` -> `obj.get("prop")`, `obj.prop = v` ->
    `call obj.set("prop", v)`), automatic `obj.tostring()` coercion, and
    `<typeof>(expr)` / `initialized(expr)`.
  - Explicit angle-bracket `<xxx>` intrinsics (`<min>`, `<max>`, `<abs>`,
    `<sign>` polymorphic across `.int`, `.float`, and `.decimal`; bitwise
    `<and>..<rem>`, `<ushr>`, `<has>`; `<typeof>`, `<initialized>`, `<refvalid>`,
    `<refsame>`, `<blen>`, `<sizeof..*>`, `<at..*>`, `<packed..*>`,
    `<compare..binary>`) with **zero** hidden compiler overrides on ordinary
    `foo(...)` function names — leaving `library.rxbin`, `rxfnsg.rxbin`, and
    user procedures/overloads/macros completely authoritative for bare calls.
  - Built-in `PARSE` (`UPPER`, `LOWER`, `TRIM`, `INTO`, `VAR`, `VALUE ... WITH`,
    `ARG`, `PULL`, `SOURCE`, `VERSION`, literal/variable/positional patterns),
    `PUSH` / `QUEUE` / `PULL`, `DO LABEL name ... END [name]`, passive `TRACE`,
    and `SIGNAL ON/OFF`.
  - Structured concurrency (`: task` procedures and methods, overlapping task
    expressions, `DO PARALLEL [USING pool_or_scope] ... END`, and 80-byte
    `RXTB` v1 sealing).
  - Sandboxed Exit Protocol V2 user compiler exits (`rxcexits.rxbin` and
    `RXCP_EXIT_MODULE`), executed in-process and re-parsed strictly as Level G.
- **Forbidden in Level G (reserved for Level B infrastructure):**
  - Authored `ASSEMBLER` blocks or clauses fail closed with
    `#ASSEMBLER_ONLY_LEVELB` (including inside exit replacement fragments).
  - Explicit attribute register bindings (`with register.N[.view]`) fail closed
    with `#REGISTER_MAPPING_ONLY_LEVELB`. Level G classes always use automatic
    1-based attribute layout, while seamlessly importing pre-compiled Level B
    classes that declare `.attr 0..N` views in RXBIN metadata (such as
    `rxfnsg.packedfloat` and `rxfnsg.packedint`).

---

## Embedding `llgcompiler` and `llgdynamic` in Level B hosts

### In-memory compilation (`bin/llgcompiler.rxbin`)

```rexx
options levelb
import rxfnsb
import llir
import llgcompiler

req = .llgcompiler..request(source_bytes, import_dirs, 'example.crexx')
if req.status() <> 0 then do
  say req.diagnostic()
  return 1
end
rxas_output = req.output()
```

### Bounded in-memory IR execution (`bin/llgdynamic.rxbin`)

```rexx
options levelb
import rxfnsb
import llgdynamic

res = llgdynamic..runsource(source_bytes, 'example.crexx', cli_args, import_dirs, '', '', 0, 200000, 64, 100000, 67108864)
if res.status() \== 'done' then do
  say res.diagnostic()
  return 1
end
return res.exitcode()
```
