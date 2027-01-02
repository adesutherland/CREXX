# Stage-0 Bootstrap Level B Compiler (`rxc-boot`)

`compiler/boot/` contains `rxc-boot`, cREXX's hand-written ISO C99 Stage-0
Level B bootstrap compiler. Its sole purpose is to compile the core Level B
runtime (`library.rxbin`), the Level L language-engineering SDK (`rxfnsl*`,
`rxlang`), the pure-Rexx assembler/linker (`rxas`, `rxlink`), and Generation-0
(`G0`) of the pure-Rexx Level B compiler (`rxc-b` and `rxc`) from raw source on
a host machine that does not yet have a built cREXX compiler.

Once `G0` `rxc-b` is built, `rxc-b` compiles itself (`G0 -> G1 -> G2`) to a
byte-exact fixed point (`G1 == G2`), and all production compilation uses the
pure-Rexx compilers in [`langtools/compilers/`](../../langtools/compilers/README.md).

## Documentation

- [User guide](doc/rxc-boot-user-guide.md) — build target, CLI flags, Stage-0
  workflow, and troubleshooting.
- [Architecture](doc/rxc-boot-architecture.md) — 6-file zero-`lemon`/zero-`re2c`
  design, arena memory model, metadata reader, and direct RXAS emission.
- [Conformance](doc/rxc-boot-conformance.md) — exact Level B parity contract
  (`CC-AC-02`, `CC-AC-11`), permissive UTF-8 rule, and intentional non-goals.
- [Definitive Compiler Comparison Matrix](../../langtools/compilers/doc/compiler-comparison-matrix.md) —
  side-by-side comparison of `rxc-boot`, `rxc-b`, `rxc-g`, and `rxc-c`.

## Source files

| File | Responsibility |
|---|---|
| `rxc_boot.h` | Shared bump arena, dynamic byte buffers, FNV-1a open-addressed string maps, token/clause/symbol records, and ASCII/UTF-8 helpers. |
| `rxc_boot_main.c` | CLI option parser (`-i`, `-s`, `-o`, `-l`, `-n`, `-x`, `-dp`, `--import-rxas`, `--no-exe-import`, `--level levelb`, `-E UTF8`) and exit-code contract (`0`/`1`/`2`). |
| `rxc_boot_util.c` | Arena/buffer/map primitives, strict UTF-8 byte-sequence validation, RXAS string quoting, and canonical `binutils` opcode catalogue lookup. |
| `rxc_boot_scan.c` | Nestable block and selectable line comment stripper, RXPP `@[...]` source-map projection, 1-based Level B tokenizer, and balanced bracket matcher. |
| `rxc_boot_import.c` | Multi-root `.rxbin` / `contracts/*.rxbin` declaration importer (via `binutils` `rxbin` + `rxcontract`, zero `rxbvml` dependency), `--import-rxas` header scanner, and sibling/`-s` multi-file namespace discovery. |
| `rxc_boot_bind.c` | Two-pass clause classifier, `OPTIONS`/`NAMESPACE`/`IMPORT` resolver, class/interface/`with register.N[.view]` slot layout, and routine/method/factory/`match` signature binder. |
| `rxc_boot_body.c` | Recursive-descent statement/expression type-checker and direct unoptimised `RXAS 1.0` + `.meta`/`.srcstep` emitter. |
