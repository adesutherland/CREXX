# Level L / Level G command parser POC

This is the first non-interactive command-parser slice.

```text
command text -> Level L syntax parser -> Level G PCL binding -> PDL
```

Level L (`command.levell`) defines one shared syntax for a command name,
positional values and `KEYWORD=value` arguments. Level G
(`command_parser.crexx`) is the shared binder: it accepts operand text and a
caller-owned Parameter Control List (PCL) and returns structured PDL records.
Each command module owns its PCL and Level-G action routine; the demo
(`command_demo.crexx`) only selects the module, invokes the common parser and
dispatches a successful PDL. Nothing is executed externally and there is no
interactive prompting in this version.

The command modules and their PCLs are:

```text
SCAN: source(required), pattern(default=*), FORMAT(default=TEXT),
      START(default=0), LENGTH(absent)
COPY: source(required), target(required), REPLACE(default=NO),
      MODE(absent)
ARCHIVE: source(required), FORMAT(default=ZIP), LEVEL(empty default)
TRAP ADD: event(required), MODE(default=SIGNAL)
TRAP SHOW: VERBOSE(default=NO)
ALLOC: DSN(optional), FILE(default=DEFAULT), COUNT(integer),
       ID(digits, minlen=8), TYPE(list), PAGES(range), SHR(flag),
       SPACE(subfield), requires DSN -> FILE
BIND: SOURCE(required, alias=SRC), TARGET(optional), requires SOURCE -> TARGET
FIND: PATTERN(required), SOURCE(required), CASE, LINES(range),
      CONTEXT(BEFORE/AFTER), COUNTONLY, LIMIT(integer),
      excludes COUNTONLY -> CONTEXT
STATS: SOURCE(required)
```

The implementation is split into `command_scan.crexx`, `command_copy.crexx`,
`command_archive.crexx`, `command_alloc.crexx`, `command_bind.crexx`,
`command_trap_add.crexx`, `command_trap_show.crexx` and `command_find.crexx`.
`command_find_io.crexx` owns the Level-B text-file read used by FIND and STATS. Each
command exposes `pcl()` and `execute(pdl)`. The dispatcher has one routing
entry for each module.

The three PCL encodings are distinct:

```text
keyword|MODE|0       -> absent
keyword|MODE|0|      -> empty value, defaulted
keyword|MODE|0|TEXT  -> TEXT, defaulted
```

The Level L parser is shared. Only the PCL changes the interpretation of
positions and keywords. A PCL record without a fourth field means no default;
an explicitly empty fourth field means an empty default. PDL records use
`status=...`, `command=...`, `operand|name|value|status`,
`keyword|name|value|status` and `error=...`. Status is `supplied`,
`defaulted` or `absent`.

## Static help and subcommands

A PCL may contain separate `help` records. They do not affect parsing, so a
missing default remains distinct from an explicitly empty default:

```text
help|command|SCAN|Scan input using the selected format
help|position|source|Input source name
help|keyword|LENGTH|Maximum input length; absent when omitted
```

The caller requests the static description with the same PCL:

```rexx
help = command_parser..describe(scan_pcl())
```

The returned records identify the command and each positional or keyword
operand, including whether it is required or optional and its default
(`absent`, `<empty>` or a value). Separate `description|...` records carry the
help text. This is descriptive metadata only; the parser does not prompt or
execute a command.

Subcommands use a command record containing the complete command path. For
example, `command|TRAP ADD` and `command|TRAP SHOW` are two PCLs. The caller
selects the appropriate PCL; the shared parser verifies `TRAP` and consumes
`ADD` or `SHOW` before binding the remaining operands:

```text
TRAP ADD failure MODE=SIGNAL
TRAP SHOW
```

Both are parsed by the same `command_parser..parse` procedure. Adding another
subcommand therefore requires a PCL and its help text, not a parser change.

## Keyword abbreviations and aliases

The binder resolves exact canonical names first, then exact aliases, and only
then enabled abbreviations. Abbreviations are opt-in PCL records:

```text
keyword|FORMAT|0|TEXT
keyword|FORCE|0
abbrev|FORMAT|2
abbrev|FORCE|2
alias|FORMAT|FMT
```

Thus `FORM` selects `FORMAT`, `FORC` selects `FORCE`, and `FMT` is an alias for
`FORMAT`. `FOR` is ambiguous and `F` is unknown because both abbreviations
require at least two characters. The canonical name is stored in the PDL, so
full names, aliases and prefixes share duplicate detection and validation.
The same resolution applies to `KEYWORD=value` and `KEYWORD(value)`; bare
tokens use it only when the existing flag-binding path is reached.

The selected PCL validates abbreviation and alias declarations before binding.
Unknown canonical names, duplicate abbreviation records, invalid minimum
lengths and alias collisions are rejected as PCL errors.

## Shared PCL validation

After syntax parsing and PCL binding, the dispatcher applies generic PCL rules
before calling an action routine. The first rule is:

```text
requires|DSN|FILE
```

It means that an explicitly `supplied` `DSN` requires an explicitly
`supplied` `FILE`. A `defaulted` value does not satisfy the rule. `FILE` by
itself is allowed. Both names are checked against the command's own PCL when
it is read, so an unknown name is a PCL error rather than a runtime action
error.

`ALLOC` demonstrates the rule and `BIND` has its own
`requires|SOURCE|TARGET` rule. Both use the same validator; no command-specific
validation branch exists in the shared parser.

The shared validator also supports mutual exclusion:

```text
excludes|COUNTONLY|CONTEXT
```

Both names must exist in the PCL and must differ. After aliases and
abbreviations have been resolved, the rule rejects the combination only when
both canonical PDL entries have status `supplied`; a defaulted entry does not
cause a conflict. The HELP renderer adds the corresponding `Cannot be used
with ...` note to both operands. `FIND COUNTONLY` uses the normal match
selection, including `CASE`, `LINES` and `LIMIT`, but prints only `matches=n`.

`STATS` uses the same reader and reports `lines`, `blank_lines` and
`longest_line`. A final line without a newline is counted; an empty file
reports zero for all three values. The command action is separate from the
reader so a later pipe adapter can feed the same statistics calculation.

The same PCL format supports reusable value rules:

```text
integer|COUNT
digits|ID
minlen|ID|8
```

`integer` accepts a whole integer. `digits` accepts a non-empty decimal string
and preserves leading zeroes. `minlen` checks the resolved value length and may
be combined with `digits`. Rules apply to supplied and defaulted values; an
optional `absent` operand is skipped. A failed rule prevents the command
module's action routine from being called.

`ALLOC` additionally performs one deliberately fictional semantic check inside
its own module: a `DSN` whose first qualifier is `PEJ` cannot be combined with
`FILE=ABC`, ignoring case. This is not a shared PCL rule because it is specific
to ALLOC's business meaning.

```text
ALLOC FILE=abc                       -> action runs
ALLOC DSN=my.file.text               -> ALLOC: DSN requires FILE
ALLOC FILE=abc DSN=my.file.text      -> action runs
ALLOC COUNT=12                       -> action runs
ALLOC COUNT=12X                      -> value error before action
ALLOC ID=00001234                    -> action runs; leading zeroes remain text
ALLOC ID=1234567                     -> minimum-length error before action
ALLOC ID=0000123X                    -> digits error before action
ALLOC DSN=pej.test FILE=abc          -> ALLOC semantic error
ALLOC FILE(abc) FILE=def              -> duplicate keyword error
BIND SOURCE=one TARGET=two           -> action runs
```

The demo prints `parse_status=ok` after successful binding. The final
`status=error` from an action routine therefore denotes a later fachliche
failure, not a parse failure. The action routines only print their planned
action in this POC. A real
command would perform file or resource checks in its own routine, after the
common validation has succeeded.

## Parenthesised operands

Level L also produces structured group nodes. Level G enables the shape in the
PCL:

```text
list|TYPE
range|PAGES
flag|SHR
subfield|SPACE
subposition|SPACE|PRIMARY|1
subkeyword|SPACE|UNIT|0
subkeyword|SPACE|SECONDARY|0
```

The resulting forms are:

```text
TYPE(PDF,"A,B")
PAGES(10:20)
SPACE(5,UNIT(TRACK),SECONDARY(2))
```

Lists emit one `list|...|supplied` PDL record per element, ranges emit separate
`lower` and `upper` endpoint records with status, and subfields emit nested
`subfield|...` records.
`FILE(abc)` and `FILE=abc` both bind the same scalar value. A scalar group with
more than one value, an incomplete range, an undeclared flag, duplicate
keyword or malformed parentheses is rejected before the action routine.

## Common execution entry point

The demo exposes `execute(commandLine)`. The caller supplies only the complete
command line:

```rexx
call execute 'TRAP ADD failure MODE=SIGNAL'
call execute 'TRAP SHOW'
call execute 'COPY source'
```

`execute` selects the command definition, invokes the shared parser with its
PCL, and calls the corresponding Level-G routine only when the PDL is valid.
Thus `TRAP ADD` and `TRAP SHOW` reach different routines, while the incomplete
`COPY source` stops with `missing required operand target for COPY` before any
action routine is called. Unknown commands are rejected in the same way.

## Command completion

The demo also exposes `complete(line)`. It returns records in the form
`suggestion|replace|insert|description`; the caller decides whether and how to
apply the replacement. The command prefix uses the shared registration, while
keyword and nested-field suggestions are derived directly from the selected
PCL. A quoted or otherwise open value produces no suggestions.

```rexx
suggestions = complete('FIND "connection refused" server.log CO')
/* suggestion|CO|CONTEXT(|... */

suggestions = complete('FIND "connection refused" server.log CONTEXT(BEFORE(2),')
/* suggestion||AFTER(|... */
```

The demo covers command prefixes, `TRAP` subcommands, aliases, nested
`CONTEXT`/`FILTER` fields, required positional operands and open quoted
values. Adding a keyword to a command PCL automatically makes it available to
both HELP and completion.

The demo's command table consists of three parts for each command: its PCL,
its execution routine, and one routing entry in `execute`. Adding a command
does not change the common parse-and-dispatch sequence. The routines only print
their action in this POC; checks such as input-file existence belong there in a
real application.

## Build

From the repository root:

```powershell
& .\cmake-build-release\bin\crexx.exe --program .crexx-build\command-poc `
  tools\command-poc\command_demo.crexx `
  tools\command-poc\command.levell
```

The same build is available through the preferred Steps graph format:

```powershell
& .\cmake-build-release\bin\rxbuild.exe `
  tools\command-poc\command-poc.graph.build --verbose
```

The default target builds the grammar, shared parser module, all command
modules and the demo program, then exercises the common `execute` entry point
for `SCAN`, `COPY`, `ARCHIVE`, `ALLOC`, `BIND`, both `TRAP` subcommands, an
incomplete `COPY`, and an unknown command.

## Examples

`SCAN` has one required positional operand and one optional positional operand.
`COPY` has two required positional operands. `ARCHIVE` is the key acceptance
test: it works solely because the demo supplies a new PCL; the shared parser
is unchanged.

```powershell
& .\cmake-build-release\bin\rxvme.exe .crexx-build\command-poc.rxbin -a `
  'SCAN "input.txt" FORMAT=TEXT START=10'
```

Expected PDL:

```text
status=ok
command=SCAN
operand|source|input.txt|supplied
operand|pattern|*|defaulted
keyword|FORMAT|TEXT|defaulted
keyword|START|0|defaulted
keyword|LENGTH||absent
```

`COPY` has two required positional operands and different keywords:

```powershell
& .\cmake-build-release\bin\rxvme.exe .crexx-build\command-poc.rxbin -a `
  'COPY "source.txt" "target.txt" REPLACE=YES'
```

Expected PDL:

```text
status=ok
command=COPY
operand|source|source.txt|supplied
operand|target|target.txt|supplied
keyword|REPLACE|YES|supplied
keyword|MODE||absent
```

Missing required operands are rejected by Level G:

```powershell
& .\cmake-build-release\bin\rxvme.exe .crexx-build\command-poc.rxbin -a `
  'COPY "source.txt"'
```

This reports `PCL_ERROR: missing required operand target for COPY`. Unknown or
duplicate keywords and excess positional operands are also rejected.

## Shared PDL access

Command modules access the PDL through `command_parser..get()`,
`command_parser..list()`, `command_parser..range()` and
`command_parser..subfields()`. They do not parse the internal `|`-delimited
records themselves. `command_alloc` uses `get()` for its DSN/FILE semantic
check; the other accessors expose list items, range endpoints and nested
subfield values to future command logic.
The command show-and-tell includes `REPORT`, a compound example using a
required positional source, FORMAT alias/abbreviation, list and range
operands, a nested FILTER subfield, REPORTID validation and the shared
`REQUIRES` validator.  Run the Steps graph to see successful and rejected
REPORT commands.

## RXPP XMAS pilot

The [XMAS demo](command_xmas_demo.rxpp) declares its command interface in a
`COMMAND` block and implements the greeting in Level G. From the repository
root, with the current RXPP and toolchain built:

```powershell
$bin = ".\cmake-build-release\bin"
$demo = "tools/command-poc"
$out = ".crexx-build/xmas"
New-Item -ItemType Directory -Force $out | Out-Null
& "$bin/rxpp.exe" rxprecomp -I "$demo/command_xmas_demo.rxpp" -o "$out/xmas.crexx" -m "$bin/maclib.rexx"
& "$bin/crexx.exe" --program "$out/xmas" "$out/xmas.crexx" "$demo/command_parser.crexx" "$demo/command.levell"
& "$bin/rxvme.exe" "$out/xmas.rxbin" -a
```

The default run prints two greetings and the generated `HELP XMAS` output.
Pass a single command line after `-a` to try another invocation.

The standalone build graph is
[`command-xmas.graph.build`](command-xmas.graph.build); it compiles the
command grammar, parser and RXPP demo, then runs the generated entry point.

The `HANDLER` clause binds a command to a Level-G procedure. RXPP emits one
`command_dispatch(command_line)` entry for all command blocks in the source;
it selects the PCL, delegates parsing and help to `command_parser`, and returns
the handler's integer result. A handler receives `pdl` and can use
`command_parser..value(pdl, 'FROM')` and `command_parser..source(pdl, 'FROM')`
without unpacking the `get()` records. The demo's `SEVEN` command deliberately
returns `7`, proving that the generated entry preserves handler results.
