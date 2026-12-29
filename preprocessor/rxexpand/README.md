# rxexpand

For installation, invocation and the standalone `rxppe` pipeline, see the
[RXEXPAND User Guide](rxexpand-Users-Guide.md). This README records the
implementation boundary and maintained pilot coverage.

`rxexpand` is an experimental Level-L structural front end. The `rxppe`
launcher and `rxpp` share macro libraries and build independently.

The macro registry is private to the engine. `main` and the procedures
that load, register or expand macros use procedure-level `expose` to share
the same arrays and counter. Initialize the counter before loading the
libraries so the first source definition follows their entries. The grammar
uses `.lllanguage..definition` through an explicit `import lllanguage`.

The first slice parses RXPP directive lines, simple `##define` and
`##MACRO`/`##MEND` macro definitions, and an optional structural validator for
`COMMAND ... END COMMAND` regions through `rxexpand.rxl`. COMMAND validation is
an architecture probe only; it does not provide command runtime semantics.
It validates their AST shape and expands a
parameterised, multi-line macro form,
and removes recognized structural regions from the emitted source while
preserving ordinary Rexx lines verbatim. This establishes the boundary needed
for a later hand-off of selected AST nodes to RXPP-compatible semantic
services without reformatting ordinary Rexx source.

The sample also exercises RXPP-style `.gen`, `.section`, `##emit`, and `.tail`
records. `.gen` output stays at the call site, named sections are collected
until emitted, and tail output is appended after the ordinary source. Section
names are not reserved: the sample also emits an `audit` section. `##cflags`
is consumed as front-end metadata, so it does not leak into the generated
Level-B source. Macro definitions are registered file-wide, and generated
macro lines are rescanned with a depth limit, so `SERVICE` can call `FORMAT`.
`##DATA` blocks and free-form `##DALIAS` data tags use the same free-form
collector, after which the DATA adapter creates array assignments and supports
matching `##END` terminators.
`##DALIAS name HANDLER macro` uses the same collector but dispatches the
completed block to a registered RXEXPAND macro as `BLOCK,array,name`; the
handler macro can emit ordinary source with `.gen`.
The optional third opener argument is emitted as a callback after collection,
for example `RECORDS service_records record_hook` emits
`call record_hook service_records`.
Variadic parameters belong to block macros (`##MACRO`); `##DEFINE` deliberately
rejects `...` and directs the author to `##MACRO`.
Fixed-arity `##MACRO` headers also accept defaults and keyword arguments. For
example, `##MACRO SERVICE id=1860, name, host=MVS, port=3270, retries` makes
`id`, `host`, and `port` optional while `name` and `retries` remain required.
Arguments are bound in call order: a keyword binds its case-insensitive formal
name, while an unlabelled argument fills the first still-free formal declared
without `=`. Thus keyword formals are skipped by positional arguments, but can
still be named explicitly. Defaults are applied after all supplied arguments
have been processed. Quoted or parenthesised `=` characters remain part of the
argument. Variadic block macros keep their existing positional path and may
not combine `...` with defaults. A block macro can be invoked with either its
directive spelling
(`##SERVICE ...`) or its bare name (`SERVICE ...`); both forms use the same
registry entry and binder.
The graph loads the system and user macro libraries before the source. Fixed
`##define` entries, including continued definitions such as `cparse`, are
registered by the library importer; unsupported variadic definitions report
their library file and line instead of silently entering the table.
Alias, array, callback and terminator spelling are validated with source-file
and line diagnostics; duplicate and reserved alias names are rejected.
`##INCLUDE` splices a file at the directive location; `##USE` appends it after
the current source. Duplicate paths are ignored. `##LOADMACRO path` registers
the `.rxpm` file or directory at that point in source order; its contents are
still loaded only when the matching macro is first invoked. A bare path is
resolved relative to the selected macro-library directory.

RXEXPAND also supplies the standard RXPP source variables (`date`, `time`,
`syslib`, `syspath`, `macpath`, `inpath`, `buildpath`, `rxpp_rexx`,
`rxpp_date`, `sourcefile`, `outputfile`, `platform`, and `rxpp_version`).
They are available to `{NAME}` substitution and `##IF` comparisons; user
`##SET` values may override them later in the source.

The maintained graphs separate the scopes: `rxexpand.graph.build` covers the
generic macro/include/DATA path, `erexx_features.graph.build` and
`erexx_matrix_assert.graph.build` cover eREXX lowering, while
`command_probe.graph.build` covers optional COMMAND structure validation.
`data_negative.graph.build` checks the shared collector's terminator error.
The complete ownership table is maintained in [tests/README.md](tests/README.md).
`conditional.graph.build` covers nested `##IF`/`##IFN`/`##ELSE`/`##ENDIF`
selection, `##SET`/`##UNSET` state and `{NAME}` substitution, and confirms
that an inactive macro definition is not registered.
Conditions also support exact equality against a `##SET` value, for example
`##IF MODE = debug` and `##IFN MODE = release`. `==` is accepted as a synonym
for `=`, and `!=` is the inverse comparison. Quoted comparison values are
accepted and outer quotes are ignored for the comparison.

`##CFLAGS PRINTGEN` keeps the authored line visible as a generated comment when
RXEXPAND lowers an eREXX statement or expands a macro. This mirrors RXPP's
`PRINTGEN` output without changing runtime behaviour; `PRINTGEN=ALL` and
`PRINTGEN ALL` are accepted spellings too.
RXEXPAND also supports the diagnostic flags `macrotrace`, `iftrace`,
`includetrace`, `timing`, `stats`, and `flow`. They only write diagnostic
records; they do not alter generated source semantics. The old RXPP buffer
flags `1buf` through `3buf` are intentionally not supported because RXEXPAND
has no separate pass buffers. `4buf`, `outbuf`, and `finalbuf` request the
complete final buffer immediately before it is written as `.crexx`.
When the input contains `options ... srcmap`, generated lines also carry RXPP-
compatible `@"file"` and `@line l"original"` provenance markers. The markers
are suppressed by `nosrcmap`, `noscrmap`, or `no-srcmap`.

RXEXPAND also owns the current eREXX lowering pilot. It recognizes `enum`
declarations, `+=`, `-=`, and `*=` assignments for scalar and indexed array
targets, and lowers `matrix int|float NAME[d1,d2,...]` declarations to flat
arrays. Matrix references are lowered with the first dimension varying fastest.
F-strings accept variables, ordinary expressions, array elements, and matrix
elements; `{{` and `}}` remain literal braces. Simple format specifications
are supported for width/alignment (`:>20`, `:<20`, `:^20`) and fixed decimal
precision (`:.2f`, `:>8.2f`). Nested interpolation remains outside this pilot.
Simple module-wide `const NAME = literal` declarations are collected before
transformation and replaced outside strings and comments.
The C-style `for` pilot accepts comma-separated initializers and updates and
uses an implicit Rexx block terminated by mandatory `end`; `do` after the
header is optional. Level L recognizes the header as a `ForHeader` AST and
preserves the authored `init`, `condition`, and `update` clause text for the
RXEXPAND lowering. Conditional `iterate` executes all update clauses before
continuing the loop.
Loop labels may prefix `for` and `do` blocks. `leave label` can leave a
labelled outer loop from an inner loop; `iterate label` is supported for the
labelled `for` form and performs its update clauses before continuing. A
labelled `do` is wrapped so that `leave label` remains valid; `iterate label`
on that form is rejected until its exact restart semantics are defined.
Label names are independent from Rexx variables. RXEXPAND allocates a fresh
collision-checked internal loop-control name and rewrites only the target of
`LEAVE label` or `ITERATE label`.
Counted native `do i = ...` loops do not need a label: cREXX already resolves
`LEAVE i` and `ITERATE i` through the loop control variable. RXEXPAND leaves
that form native.
`.matrix` markers on procedure arguments and results are lowered to the
concrete array type using the matrix supplied at the matching call position.
Matrix forms are resolved across all call sites in the source; unresolved
forms, conflicting forms, duplicate declarations, and wrong index counts are
diagnosed with source locations. The negative cases are maintained in
`erexx_matrix_negative.graph.build`.
Runtime
`assert condition[, message]` is lowered to a normal negated `if` check; a
failed check prints `FAIL:` and returns `1`.

Macro packages can be supplied as `.rxpm` candidates. RXEXPAND records their
names during startup and reads a matching file only when its `##NAME` call is
encountered; the loaded body then remains in the registry cache. The graph
passes `tests/LAZY.rxpm` as a single-file candidate so this behaviour is
covered without depending on the graph process's working directory.
An `.rxpm` may contain several related `##MACRO` blocks; loading one candidate
loads and registers the complete bundle, so nested calls between its macros do
not require separate files. Registrations use source order and the last
registration wins.

The build produces `rxexpand-linked.rxbin`. It is a separate Level-L/Rexx
image; it is not used by `rxpp` automatically. The input/output copy contract
is intentionally conservative while the semantic service boundary is being
settled.

For the graph-based build use:

```text
crexx.exe preprocessor/rxexpand/rxexpand.graph.build
```

The graph contains only `COMPILE GRAMMAR` and `COMPILE PROGRAM` steps. It does
not select `COMPILE RXPP`, so the normal RXPP preprocessing action is not run.
The graph then runs RXEXPAND on `sample.rxppe`, compiles the resulting
`sample.crexx`, and executes `sample.rxbin` through RXVM.

The Level-L grammar owns structural recognition.  The Rexx driver owns file
iteration and source locations for this first slice.  Include ordering, macro
registration, rescanning and generated-code emission remain outside this
component by design.
