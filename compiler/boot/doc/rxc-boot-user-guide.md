# `rxc-boot` Stage-0 bootstrap compiler user guide

<a id="rxc-boot-user-guide"></a>

`rxc-boot` is cREXX's hand-written ISO C99 Stage-0 bootstrap compiler for
`options levelb` sources. Build scripts use `rxc-boot` alongside `rxas-boot` to
compile the initial pure-Rexx libraries and Generation-0 (`G0`) toolchain from
a clean C/C++ checkout with zero external parser generators (`lemon`), lexer
generators (`re2c`), Python, or pre-installed cREXX binaries.

For normal application, library, and compiler development after bootstrap, use
`bin/rxc` or `bin/rxc-b` (see the
[Level B user guide](../../../langtools/compilers/levelb/doc/levelb-user-guide.md)
and the
[Definitive Compiler Comparison Matrix](../../../langtools/compilers/doc/compiler-comparison-matrix.md)).

---

## Building and invoking `rxc-boot`

Build the Stage-0 compiler directly with CMake:

```sh
cmake --build cmake-build-release --target rxc-boot rxas-boot
```

Save this standalone Level B program as `hello.crexx`. It needs no imports.

```rexx
options levelb
say 6 * 7
```

Compile and assemble it from the source root. Both tools are in the build
tree's `bin` directory.

```sh
cmake-build-release/bin/rxc-boot -x --no-exe-import -o hello hello.crexx
cmake-build-release/bin/rxas-boot -o hello hello.rxas
```

The result is `hello.rxbin`. Once the VM is built, running
`cmake-build-release/bin/rxbvm --no-autoload hello.rxbin` prints `42`.

---

## Command-line options

```text
rxc-boot [options] source_file
```

| Option | Meaning |
|---|---|
| `-h`, `-?`, `--help` | Print usage summary to `stdout` and return `0`. |
| `-v`, `--version` | Print build version string to `stdout` and return `0`. |
| `-c`, `--license` | Print MIT copyright and license text to `stdout` and return `0`. |
| `-i dir1[;dir2...]` | Ordered RXBIN 009 / `contracts/*.rxbin` import search directories (repeatable; empty `-i ""` is accepted as a Stage-0 seed no-op). |
| `-s`, `--source dir1[;dir2...]` | Ordered sibling/project Level B source import search directories (repeatable). |
| `-o output_stem` | Destination stem or `.rxas` file path. Refuses if identical to `source_file`. |
| `-l location` | Working directory for resolving relative source and default `.rxas` output paths. |
| `--no-exe-import` | Do not append `rxc-boot`'s own executable directory to `-i` import roots. |
| `--import-rxas` | Allow `.rxas` `.expose`/`.meta` declaration scanning in `-i` directories when no `.rxbin` exists. |
| `--level levelb` | Explicit language level check; any value other than `b` or `levelb` fails closed with exit code `2`. |
| `-n` | Accepted for CLI compatibility (`rxc-boot` always emits unoptimised `RXAS 1.0`). |
| `-x` | Accepted for CLI compatibility (user compiler exits are never loaded in `rxc-boot`). |
| `-E UTF8` | Validate UTF-8 source text encoding selection (`UTF8` / `ASCII`). |
| `-dp` | Parse, bind imports, and type-check without writing `.rxas` output. |

### Exit codes and diagnostics

- **`0`**: Successful compilation (or `-dp` validation / `-h` / `-v` / `-c`).
- **`1`**: Source I/O error, UTF-8 encoding failure, lexical/syntax error,
  unresolved or ambiguous import, or static type/semantic error. Diagnostics are
  written to `stderr` with filename, 1-based line and column, and zero partial
  `.rxas` output is left behind.
- **`2`**: Command-line option error (unknown flag, missing flag argument,
  non-Level-B `--level`, missing source file, or output path matching source).
