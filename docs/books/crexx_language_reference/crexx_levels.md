# Language Levels

cRexx uses language levels to name related Rexx-family language surfaces
without pretending they are all implemented by the same compiler. The letters
are a map, not a compatibility promise.

For Release 1, cRexx ships three promoted pure-Rexx production compilers —
**Level B** (`rxc-b`), **Level G** (`rxc-g` and `rxc-g --run`), and **Classic
Level C** (`rxc-c` and `llrexx`) — routed through the public `rxc` and `crexx`
commands and seeded from raw source by the hand-written ISO C99 Stage-0
bootstrap compiler (`rxc-boot`) and `rxas-boot`. All four compilers are built on
the self-hosted **Level L** (`rxlang` / `rxfnsl`) language-engineering platform.
Consult the
[Definitive Compiler Comparison Matrix](../../../langtools/compilers/doc/compiler-comparison-matrix.md)
for the complete side-by-side specification.

## Summary

- **Level B** (`options levelb`, `rxc-b`) is the static, closed systems,
  standard-library, and bootstrap dialect (1-D arrays, classes/interfaces,
  optional `with register.N` views, and inline `ASSEMBLER`).
- **Level G** (`options levelg`, `rxc-g`, `rxc-g --run`) is the general-purpose
  typed application dialect (default for headerless `.crexx`/`.crx` files,
  owning multi-dimensional/mutating arrays, `<eq>`, full `PARSE`, `PUSH`/`QUEUE`/`PULL`,
  passive `TRACE`, `: task` / `DO PARALLEL`, user compiler exits, and direct IR
  interpretation).
- **Level C** (`options levelc`, `rxc-c`, `llrexx`) is the promoted untyped
  Classic Rexx compiler and direct IR interpreter (default for headerless
  `.rexx` files, supporting `LC-I-01..25`, all 95 Classic + Unicode BIFs,
  `INTERPRET`, and `.rexx` source calls).
- **Level L** (`options levell`, `rxlang`, `lib/rxfnsl`) is the production
  pure-Rexx lexer/parser generator, semantic IR, optimizer, RXAS/RXBIN, and IR
  execution framework powering all pure-Rexx compilers and `rxas`/`rxlink`.
- **Levels N (`NetRexx`) and O (`ooRexx`)** are post-Release-1 pure-Rexx
  compilers actively developed under `research/netrexx` and `research/oorexx`.

## Level B: Current cRexx

Level B is the foundation language for the current compiler, standard library,
tooling, and examples. It is deliberately more explicit than Classic Rexx:

- source files normally begin with `options levelb`
- values have known types such as `.int`, `.boolean`, `.float`, `.decimal`,
  `.string`, `.binary`, `.object`, and `.void`
- arrays are declared from typed values, for example `.string[]`
- reusable code is grouped through `namespace`, `import`, and `expose`
- procedures, methods, factories, and interfaces have checked signatures
- modules compile to `.rxbin` bytecode and can be linked into deployable images

Level B is used to implement much of the standard library. That is an
intentional part of the architecture: the same language available to users is
also used to build the platform.

## Level Catalogue

The following names are used by the project, but their status is deliberately
different:

| Level | Meaning | Current project status |
|-------|---------|------------------------|
| Level A | Early compact Rexx proof-of-concept foundation. | Historical only. Not a release target. |
| Level B | Static typed cRexx systems, runtime-library, and bootstrap language (`rxc-b`, seeded by C99 `rxc-boot`). | Production Release 1 dialect (`G0 -> G1 == G2` self-hosted). See the [Level B user guide](../../../langtools/compilers/levelb/doc/levelb-user-guide.md). |
| Level C | Untyped Classic Rexx language (`rxc-c` and `llrexx`). | Production Release 1 Classic compiler and direct IR interpreter (`LC-I-01..25`, 95 BIFs, `INTERPRET`, and `llcbrowser`). See the [Level C user guide](../../../langtools/compilers/levelc/doc/levelc-user-guide.md). |
| Level D | Dynamic/gradually typed extension direction above Classic Rexx. | Direction only. Not a release language yet. |
| Level G | General-purpose modern typed cRexx application language (`rxc-g` and `rxc-g --run`). | Production Release 1 application dialect (default for `.crexx`/`.crx`): OOP, multi-D/mutating arrays, `<eq>`, full `PARSE`, queues, passive `TRACE`, `: task` / `DO PARALLEL`, user exits, and `--run` IR execution. See the [Level G user guide](../../../langtools/compilers/levelg/doc/levelg-user-guide.md). |
| Level L | Language-engineering specification language and SDK (`rxlang` and `lib/rxfnsl`). | Production Release 1 DFA/LR/LL/PEG/Earley generator, checked LLIR v2, `RXI1` optimizer/linker, and IR execution SDK. See the [Level L user guide](../../../langtools/doc/user-guide.md). |
| Level N | NetRexx dialect (`rxc-n`). | Post-Release-1 pure-Rexx compiler in `research/netrexx` targeting RXVM / `rxforge`. |
| Level O | Object Rexx / ooRexx dialect (`rxc-o`, `llorexx`; formerly referred to as Level E in early notes). | Post-Release-1 pure-Rexx compiler and interpreter in `research/oorexx` targeting Frontier RXVM. |

## DSLSH And Compatibility

DSLSH syntax-highlighting support is allowed to be wider than the compiler. It
can help users edit and diagnose Rexx-family source without claiming that cRexx
can execute that source.

Level C supports Classic Rexx compilation with `rxc-c` and direct execution
with `llrexx` or `rxc-c --run`. The production commands `rxc` and `rxc-c`
reject `--syntaxhighlight`. Editors with a separate parser command can use
the [optional DSLSH adapter](../../../compiler/docs/dslsh_integration.md)
through `rxc-legacy --syntaxhighlight`. Its diagnostics can differ from the
production compiler's.

Level C owns the Classic Rexx Latin-1 ordinal (`00–FF` <-> `U+0000–U+00FF`) and
ordinary Classic casing compatibility contract over Unicode codepoint strings.
Direct Level C runtime calls carry a `RexxClassicConfig` (`UTF8` in the Release 1
compiler and `llrexx`, with `BYTE` retained for direct low-level B callers). See
[Unicode](unicode.md) and the
[Level C user guide](../../../langtools/compilers/levelc/doc/levelc-user-guide.md)
for exact contracts.

Level G already owns the initial structured-concurrency surface above
Level B. Its syntax is enabled only by `OPTIONS LEVELG` and lowers through the
public Level B concurrency classes. See
[Concurrent programming](../crexx_programming_guide/concurrency.md)
for checked examples and [Tasks and parallel execution](concurrency.md)
for the formal source rules.

Level G also owns explicit Unicode services above the Level B codepoint
contract. `rxunicode` provides Unicode 17.0.0 normalization and predicates,
full default case mapping, case folding, default extended grapheme clusters,
and strict-by-default typed codecs between `.string` and `.binary`. The
implementation uses private Level B executors and generated immutable data;
normalization certificates are VM-carried in a protected language-owned
register-flag sub-band and are invalidated by content mutation. Importing the
module does not change ordinary equality, codepoint indexing, or text I/O. See
[Unicode](unicode.md) and [Unicode text
services](../crexx_library_reference/unicode.md).

Level L (`rxlang`, `options levell`, `.rxl`/`.levell`) is the self-hosted
language-engineering platform (`L0 -> L1 == L2`) delivering packed UTF-8 DFA
lexers, LR(1)/LL(1)/PEG/Earley parsers, checked LLIR v2 (`rxfnsl`,
`rxfnsl-analysis`), `RXAS 1.0` / `RXI1` / `RXBIN 009` assembly and linking
(`rxfnsl-rxas`), and bounded semantic-IR execution (`rxfnsl-execute`).

Levels N (`NetRexx`) and O (`ooRexx`) build on that same pure-Rexx Level L
foundation inside `research/` as post-Release-1 dialects; they are outside the
default Release 1 SDK build until formally promoted.

## Defaults

For an ordinary build, `crexx` uses the same language selection as `rxc`.
An explicit `rxc --level` selects the compiler. A conflicting source header
can produce an error. Without that flag, a leading `options levelb`,
`options levelg` or `options levelc` selects the language.

With no language selection, `.crexx` and `.crx` files use Level G and
`.rexx` files use Classic Level C. For reusable Level B source, write
`options levelb` and declare the imports you need, such as `import rxfnsb`.

## Compatibility

Level B borrows from Rexx, but it is not a drop-in Classic Rexx interpreter.
Programs that rely on Classic Rexx's untyped variable model, late binding, or
default built-in function visibility usually need small, explicit Level B
changes.

The compatibility goals for future levels are important project direction, but
this Release 1 beta documentation should not describe future compatibility as
current behaviour.

## Extensibility

A small language is easy to learn and easy to use. When the language is too small, and there is no large, well organised runtime library, a lot of function needs to be provided by the user. Classic Rexx provides extensibility through addressing environments and function packages. These environments need to be addressed each in their own way, the function packages need to be registered and checked; the searching and linkage conventions differ per platform and operating system.

cRexx adds an easily extensible module system which integrates extended runtime functionality which behaves in the same manner over library extensions written in Rexx or native functions written in C and in other languages. These work in tandem with the compiler exit facility.
