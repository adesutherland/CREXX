# Level B compiler user guide (`rxc-b`, `llbcompiler`, and `rxc`)

<a id="level-b-user-guide"></a>

`rxc-b` compiles statically typed **Level B** cREXX source (`options levelb`) to
`RXAS 1.0` assembly. Level B is cREXX's locked-down Release 1 systems, standard
library, and toolchain authoring language: every pure-Rexx compiler (`rxc-b`,
`rxc-g`, `rxc-c`), `rxas`, `rxlink`, `rxdas`, `rxlang`, `rxpp`, and `lib/rxfnsb`
module is written in Level B.

The public `bin/rxc` command dispatches automatically to `rxc-b` whenever a
source file begins with `options levelb` or `--level levelb` is passed. The
reusable `bin/llbcompiler.rxbin` package exposes the same bounded compilation
service in memory without command-line file I/O.

Read [Level B architecture](levelb-architecture.md) for the `G0 -> G1 == G2`
bootstrap cycle, module pipeline, reflective `VALUE`/`SYMBOL` metadata, and the
`#766` single-owner compiler/`rxas`/`rxlink` optimization split. Read
[Level B conformance](levelb-conformance.md) for the locked-down language
profile and enforced dialect boundaries, or consult the
[Definitive Compiler Comparison Matrix](../../doc/compiler-comparison-matrix.md).

---

## Command-line workflows

### Compile, assemble, link, and run

```sh
bin/rxc-b -i bin -o tool tool.crexx
bin/rxas -o tool tool.rxas
bin/rxlink -s -o tool-linked tool.rxbin bin/library.rxbin
bin/rxbvm --no-autoload tool-linked.rxbin -a arg1 arg2
```

For toolchain self-builds where installed or sibling `bin/` images must not
shadow explicit build-stage imports, pass `-x --no-exe-import` with explicit
`-i` directories.

### Supported CLI options (`rxc-b` and `rxc --level levelb`)

| Option | Meaning |
|---|---|
| `-h`, `-?`, `--help` | Print help banner to `stdout` and return `0`. |
| `-v`, `--version` | Print compiler version to `stdout` and return `0`. |
| `-c`, `--license` | Print MIT copyright and license summary to `stdout` and return `0`. |
| `-i dir1[;dir2...]` | Add RXBIN 009 / `.rxplugin` / `contracts/*.rxbin` import search directories (repeatable). |
| `-s`, `--source dir1[;dir2...]` | Add sibling/project source import search directories (repeatable). |
| `-o output_stem` | Destination stem or `.rxas` path. Failed compilations publish zero output and leave any existing destination untouched. |
| `-l location` | Working location directory for relative input/output stems. |
| `-n` | Disable source-level semantic folding, `llirinline`, `formalborrows`, and `.jtable` selection, and emit full local variable `.meta` bindings in every procedure. |
| `-x` | Suppress implicit `?rxfnsb` auto-import injection (user exits are always off in Level B). |
| `--import ns` | Inject an explicit imported namespace before user clauses (repeatable). |
| `--import-rxas` | Admit `.rxas` declaration scanning in `-i` directories when no `.rxbin` matches. |
| `--no-exe-import` | Do not append the compiler executable's directory to `-i` import roots. |
| `--autoload` / `--no-autoload` | Enable (default) or suppress runtime `.autoload` metadata hints. |
| `--level levelb` | Explicitly require Level B (`b` or `levelb`; prepends `options levelb;` if the source has no leading `OPTIONS` clause). |
| `-E UTF8` | Validate source encoding selection (`UTF8` or `ASCII`). |
| `--diagnostics raw` | Format warnings with raw machine codes (also selectable via `CREXX_DIAGNOSTICS=raw`). |
| `-dp` | Parse, resolve imports, and validate types/inline `ASSEMBLER` without writing `.rxas` output. |
| `--project-dependencies <file>` | Write a selective `F`/`H` `crexx.project-dependencies/v1` snapshot after successful compilation. |
| `--check-project-dependencies <file>` | Check an existing dependency snapshot without compiling bodies (`0` current, `2` stale/missing/unreadable snapshot). |
| `--import-resolution-report <file>` | Write deterministic `crexx.import-resolution-report/v1` JSON candidate provenance. |

### Exit statuses and output streams

- **`0`**: Compilation (or `--check-project-dependencies` hit) succeeded. Any
  non-fatal warnings (such as `#NOT_IN_SAME_SCOPE` or `#UNUSED_IMPORT`) are
  written to `stderr`.
- **`1`**: Missing/unreadable input file, compile/type/import failure, or output
  publication failure. Diagnostics are always written to `stderr`, leaving
  `stdout` empty.
- **`2`**: Command-line usage error, or a stale/missing/corrupt snapshot under
  `--check-project-dependencies`.

---

## Authoring Level B programs

### 1. Explicit `<xxx>` intrinsics vs `library.rxbin` BIFs

Level B enforces a completely transparent boundary between compiler intrinsics
and standard library functions:

- **Angle-bracket `<xxx>` intrinsics** lower directly to `RXAS 1.0` instructions
  with zero runtime library import:
  - Polymorphic numeric intrinsics (`.int`, `.float`, `.decimal`):
    `<min>(a, b, ...)`, `<max>(a, b, ...)`, `<abs>(x)`, `<sign>(x)`.
  - Bitwise and integer division operators: `<and>`, `<or>`, `<xor>`, `<not>`,
    `<shl>`, `<shr>`, `<ushr>`, `<has>` (`(a <and> b) <> 0`), `<set>`,
    `<clear>`, `<idiv>`, `<mod>`, `<rem>`.
  - Binary memory and type/reference queries: `<blen>(b)`, `<at..u8>(off) b`,
    `<at..i16>`, `<at..u16>`, `<at..i32>`, `<at..u32>`, `<at..i64>`, `<at..int>`,
    `<at..f32>`, `<at..f64>`, `<at..float>`, `<at..binary>(off, len) b`,
    `<packed..int>(idx) b`, `<packed..float>(idx) b`, `<sizeof..*>`,
    `<compare..binary>(mem, off, needle)`, `<typeof>(x)`, `<initialized>(x)`,
    `<refvalid>(r)`, `<refsame>`.
- **Ordinary `foo(...)` calls** (`length`, `substr`, `pos`, `upper`, `lower`,
  `strip`, `word`, `words`, `wordpos`, `c2x`, `x2c`, `intmin`, `arrayhi`,
  `binclear`, etc.) **never** undergo hidden compiler name hijacking; they
  always resolve to `library.rxbin` (`import rxfnsb`) or user procedures, and
  `rxlink` splices their sealed `RXI1` `.inline` capsules at link time.

### 2. 1-D arrays, `CLEAR`, and static bootstrap `PARSE`

- **1-D arrays:** Declare unbounded (`.string[]`, `.int[*]`) or bounded
  (`.int[16]`, `.string[0 to 31]`, `.int[0 to *]`) 1-D arrays on locals,
  routine/interface formals and returns, and stored class attributes. Reset an
  unbounded 1-D array in place with `clear arr`.
- **Bootstrap `PARSE`:** Level B admits zero-import static
  `parse [upper|lower] var sym template` and
  `parse [upper|lower] value expr with template` using targets, `.` drops,
  whitespace word splits, literal string delimiters, and integer column
  positions (`n`, `=n`, `+n`, `-n`). Dynamic `(expr)` delimiters and
  `PARSE ARG`/`PULL`/`SOURCE`/`VERSION`/`INTO`/`TRIM` belong to Level G.

### 3. Systems extensions: `with register.N` views and inline `ASSEMBLER`

- **Register-mapped class views:** Level B classes use automatic 1-based slots
  by default, and may map low-level carrier views onto `register.0` (or explicit
  `register.N`) via `with register.0.int`, `with register.0.binary`, or
  `with register.0.flags.{vm,compiler,language,library,user,public,readable}`
  (one value domain per register; Level G consumers can import compiled Level B
  register-view classes seamlessly).
- **Catalogue-checked inline `ASSEMBLER`:** Single-line `assembler <op> ...` and
  `assembler do ... end` blocks resolve local/formal/global places and `proc()`
  labels and are validated against `llrxascatalog` both at parse time and during
  final `RXAS 1.0` emission.

---

## Embedding `llbcompiler.rxbin` in Level B tools

```rexx
options levelb
import rxfnsb
import llir
import llbcompiler

req = .llbcompiler..request(source_bytes, import_dirs, 'module.crexx')
if req.status() <> 0 then do
  ignored = lineout('stderr', req.diagnostic())
  return 1
end
rxas_text = req.output().text()
```
