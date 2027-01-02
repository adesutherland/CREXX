# rxc - the cRexx Compiler

`bin/rxc` is the public pure-Rexx multi-dialect compiler dispatcher. It inspects
`--level` (if given), the leading `options levelb` / `levelg` / `levelc`
(`classic`) clause, or the input file extension (`.rexx` -> Level C; `.crexx`,
`.crx`, `.rxpp`, and other extensions -> Level G) and routes the request to the
dedicated pure-Rexx compiler (`bin/rxc-b`, `bin/rxc-g`, or `bin/rxc-c`) with no
automatic legacy C fallback (`rxc --run` exits with status `2` and prints
`ERROR: Use crexx --run to execute a source file`, whereas `crexx --run` and the
dedicated `rxc-g --run`, `rxc-c --run`, and `llrexx` commands execute source
directly). For side-by-side dialect capabilities,
see the
[Definitive Compiler Comparison Matrix](../../../langtools/compilers/doc/compiler-comparison-matrix.md)
and the per-compiler user guides for
[Level B](../../../langtools/compilers/levelb/doc/levelb-user-guide.md),
[Level G](../../../langtools/compilers/levelg/doc/levelg-user-guide.md),
[Level C](../../../langtools/compilers/levelc/doc/levelc-user-guide.md), and
Stage-0 [rxc-boot](../../../compiler/boot/doc/rxc-boot-user-guide.md).

## Command Line Options

\fontspec{IBM Plex Mono}
\begin{terminaloutput}
\small
\obeylines \splice{rxc -h | sed 's/\&/\\\&/g'}
\end{terminaloutput}
\fontspec{Minion Pro}

## Compiler diagnostics

Level B and G report source, compilation and output failures on standard
error and exit with status 1. An output failure includes a dependency
snapshot or import report that could not be written. A missing or stale
snapshot during `--check-project-dependencies` returns 2 without compiling.
Warnings go to standard error and allow successful compilation. Use
`CREXX_DIAGNOSTICS=raw` to compare warning codes without their descriptions.

Level B can warn with `#UNUSED_IMPORT` when it resolves an explicit source
import and can skip all its providers because none of their exported names
is mentioned. The warning is conservative. A second provider in the same
namespace can supply the name being used. Binary-only imports and implicit
dependencies do not establish this warning. An unresolved namespace is an
error.

## Import Search Roots

`rxc` separates automatic import discovery into two root classes:

- source roots, searched for cRexx source files
- binary roots, searched for `.rxbin`, optional `.rxas`, and `.rxplugin`

The recommended source extensions are:

- `.crexx`: canonical cRexx source, defaulting to Level G when no
  `options level...` clause is present
- `.crx`: short cRexx source alias, also defaulting to Level G
- `.rexx`: Classic Rexx source, defaulting to the promoted pure-Rexx Level C
  compiler (`rxc-c`) when no `options level...` clause is present

An initial source file may also use another extension, such as `.the` for an
editor macro integration. That extension is added to source-root discovery for
that compile and defaults to Level G unless the source states another level
explicitly. This supports host-specific source names without making every
possible extension a recommended cRexx extension.

`.rxpp` remains the preprocessor-oriented source extension for existing RXPP
workflows. Longer term, preprocessing may become idempotent and better
integrated so ordinary `.crexx` and `.crx` sources can pass through it safely,
but that is separate from the source import extension rules.

The primary source root is the directory of the source file being
compiled. If the source file name does not include a directory, the
compiler uses the working location from `-l`. Additional source roots
can be supplied with `-s`, using a semicolon-delimited list.

Binary roots are controlled separately with `-i`. The compiler always
includes the executable directory in the binary-root set so deployed
libraries remain visible without adding them explicitly. `-i` can be
repeated, and repeated `-s` options are accumulated in the same way.
Toolchain and library self-builds can pass `--no-exe-import` to suppress that
implicit root and use only their explicit binary dependencies; this prevents a
previous installed or build-tree library image from competing with current
source interfaces. Normal application compilation retains the executable-root
default.
The source file's directory is not automatically treated as a binary root; pass
`-i .` or `-i build-dir` when a sibling or build-output `.rxbin` is an intended
compile-time dependency.

Search order is:

1. primary source root
2. extra `-s` source roots
3. binary roots for `.rxbin`
4. binary roots for `.rxas` when `--import-rxas` is enabled
5. binary roots for `.rxplugin`

This keeps same-project source imports preferred over deployed binary
artifacts, while stopping the compiler from treating every binary
directory as a source tree. It also prevents stale generated `.rxbin` files
left beside edited source files from silently satisfying imports.

## Import Discovery Notes

Automatic `.rxas` import scanning is disabled by default. It can be
re-enabled with `--import-rxas` for workflows that intentionally use
assembler modules as import sources.

For source imports, `rxc` performs a cheap header scan before doing a
full parse. That scan reads the leading `options`, `namespace`, and
`import` clauses so the compiler can reject namespace-mismatched source
files early and avoid unnecessary full validation work.

Within each source root, the compiler looks for `.crexx`, `.crx`, `.rexx`, and
the initial file's extension when it is different from those standard names.
Source files with the same module stem are de-duplicated within that source
stage so one source module is imported for a stem.

A source header selecting Level L identifies a build-time grammar. The `crexx`
driver generates its module before invoking `rxc`. Import discovery retains the
source-kind fingerprint but obtains that namespace from the generated binary;
it does not parse the grammar as B/G/C source.

Within a single binary root, when multiple artifacts share the same
module stem, the compiler keeps only the freshest candidate. If
timestamps tie, `.rxbin` wins over `.rxas`.

## Project dependency checks

The `crexx --program` and `crexx --library` driver uses two compiler options to
reuse individual compiled members safely. The driver manages these files
automatically; ordinary project users do not need to invoke these options or
maintain a dependency list:

- `--project-dependencies path` writes a private dependency snapshot after a
  successful compilation.
- `--check-project-dependencies path` checks a retained snapshot without parsing,
  validating or optimizing callable bodies, emitting assembly, or loading
  dynamic provider code. Exit status is 0 for current inputs and 2 for a stale,
  missing, unreadable or malformed snapshot. Other argument/input failures are
  ordinary compiler failures; callers must treat every nonzero status as a miss.

Place these options before the source argument. Use the same source, working
location, ordered import roots and compiler options for creation and checking:

```sh
rxc --project-dependencies build/member.dependencies -s src -i lib -o build/member src/member.crexx
rxc --check-project-dependencies build/member.dependencies -s src -i lib -o build/member src/member.crexx
```

The snapshot includes the primary source, resolver options, compiler environment
settings and ordered candidate selection. Loaded source files and binary candidates are checked by full content;
excluded source files are checked by the namespace interpretation used by the
compiler's existing header scanner. Candidate additions, removals, earlier-root
shadowing and timestamp-based RXAS selection invalidate the snapshot. A private
implementation change in an imported source can require rebuilding a consumer:
normal optimization may have copied that implementation into its inline code.

The snapshot is an internal versioned binary format, not a Make dependency file
or the observe-only `--import-resolution-report` JSON. The driver also checks the
compiler, assembler, wrapper, diagnostics and action options; the snapshot alone
does not establish that a different toolchain can reuse an earlier output. Keep
inputs stable during a build. The driver rejects a wave whose content inputs
change while its members compile. Deleting `<output>.crexx-build` or using
`--rebuild` requests a fresh build. No optimization or callable-validation rules
are relaxed by dependency checking. The driver also fingerprints an explicit
`RXCP_EXIT_MODULE` file. Custom exits that read additional external inputs require
caller-managed invalidation (`--rebuild` in the project driver).

Compiler declaration lookups inspect declaration-bearing file nodes instead of
repeatedly walking expanded executable bodies. During binary metadata loading,
classes/interfaces declared by that module are recognized as forward declarations
before their full stubs are registered. This prevents an unrelated source file in
the same namespace from being loaded merely to resolve that temporary gap. These
are internal compiler repairs; normal optimization and callable validation stay
enabled and no user-facing optimization switch is required.

 \section{Inline Assembler}
 On page \pageref{in-line-assembly} the inline assembler function of
 the cRexx compiler is discussed. This enables the incorporation
 of \code{rxas} assembler instructions into a \textsc{Rexx} source
 file.

## Optimizer

 The compiler can do a number of optimizations that can make the
 execution of a program much faster; the next example shows how an
 operation can be done at compile time, to avoid instruction scheduling and execution at
 runtime:
 
```rexx <!--fpowtest.crexx-->
options levelb
say 0.5**2 'should be 0.25'
```

<!--splice--crexx fpowtest -->

\lstinputlisting[language=rxas,label=fpow_example]{fpowtest.rxas}

 This works because, for a large number of operations, the \code{rxc} compiler can assume the result is never going to be different, and will determine that result during compile time. In the same vein, results from operations that are not displayed or handled further in the program, will lead to the operation being skipped entirely.

## Legacy C Compiler Debugging (`rxc-legacy` Only)

When the optional transitional C compiler is explicitly built
(`-DCREXX_BUILD_LEGACY_RXC=ON`, producing `rxc-legacy`), `rxc-legacy` retains
internal C AST/Symbol fixpoint validation switches (`-d2` structural validator
and `-d3` idempotency stress test; pure-Rexx `rxc`, `rxc-b`, and `rxc-g` accept
and ignore `-d*` flags other than `-dp` parse-only validation):

- `-d2` — Structural Validator (`rxc-legacy` only)
  - Runs the C AST/Symbol validator between passes.
- `-d3` — Validator + Idempotency Stress Test (`rxc-legacy` only)
  - Forces extra C fixpoint-walker iterations to check idempotency.

Example (`rxc-legacy` only):

```sh
rxc-legacy -d2 -o out input.rexx
rxc-legacy -d3 -o out input.rexx
```

See `compiler/docs/fixpoint_idempotency_and_scope.md` and
`compiler/docs/testing.md` for legacy C compiler internals.
