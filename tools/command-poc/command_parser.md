# Level L / Level G command parser POC

One parser handles commands with different operands. Each command module supplies a **Parameter Control List (PCL)** that defines what the command accepts. The parser returns a **Parameter Description List (PDL)** with the resolved values and their origin.

```text
Command line → select module → Level L parse → Level G binding → PDL
             → shared validation → command-specific checks and action
```

Level L (command.levell) recognises command names, positional values, and KEYWORD=value arguments. Level G (command_parser.crexx) binds the operands to the selected PCL. The shared validator checks the resulting PDL before calling the module's execute(pdl) routine. The demo routines print their planned actions.

## Example command: SCAN

`SCAN` requires a source name. It accepts a second positional operand,
`pattern`, which defaults to `*`. The optional keyword `FORMAT` defaults to
`TEXT`. The optional keyword `LENGTH` has no default.

Each PCL line is a record with fields separated by `|`. Read the records as follows:

```text
command | command name
position | operand name | required flag | default (optional)
keyword | keyword name | required flag | default (optional)
flag | flag name
list | keyword name
range | keyword name
subfield | keyword name
subposition | subfield name | position name | required flag
subkeyword | subfield name | keyword name | required flag | default (optional)
abbrev | canonical keyword name | minimum prefix length
alias | canonical keyword name | alias spelling
help | record kind | name | help text
```

The required flag is `1` for required and `0` for optional. For an optional
operand, omitting the fourth field means no default. Including it with nothing
after the last pipe specifies an empty-string default.

```text
command|SCAN
position|source|1|
position|pattern|0|*
keyword|FORMAT|0|TEXT
keyword|LENGTH|0
help|keyword|FORMAT|Input format
```

Both inputs below resolve FORMAT to TEXT. The PDL preserves how the value was obtained:

```text
SCAN input              → keyword|FORMAT|TEXT|defaulted
SCAN input FORMAT=TEXT  → keyword|FORMAT|TEXT|supplied
```

Omitting LENGTH produces the record keyword|LENGTH||absent. An explicitly empty default would produce the same empty value with status defaulted. Positional operands use the same structure with the prefix operand.

The describe(pcl) function uses the same definition to produce static help, including operand descriptions, required flags and defaults.

## TSO-style keyword forms

Existing scalar keywords accept both `KEYWORD=value` and
`KEYWORD(value)`. Both forms bind the same canonical PDL record:

```text
ALLOC FILE=abc  → keyword|FILE|abc|supplied
ALLOC FILE(abc) → keyword|FILE|abc|supplied
```

Additional shapes are opt-in through the PCL:

```text
flag|SHR
list|TYPE
range|PAGES
subfield|SPACE
subposition|SPACE|PRIMARY|1
subkeyword|SPACE|UNIT|0
subkeyword|SPACE|SECONDARY|0
```

The resulting PDL uses the following records:

```text
SHR                         → keyword|SHR|true|supplied
TYPE(PDF,"A,B")             → list|TYPE|1|PDF|supplied
                              list|TYPE|2|A,B|supplied
PAGES(10:20)                → range|PAGES|lower|10|supplied
                              range|PAGES|upper|20|supplied
SPACE(5,UNIT(TRACK),SECONDARY(2))
                              → subfield|SPACE|PRIMARY|5|supplied
                                subfield|SPACE|UNIT|TRACK|supplied
                                subfield|SPACE|SECONDARY|2|supplied
```

Quoted commas and colons remain part of a value. A colon is interpreted as a
range endpoint separator only for a PCL-declared `range`. Scalar values such as
`FILE(C:\\Docs)` therefore remain scalar values.

Bare tokens retain the existing precedence: a required positional operand is
filled first; after required positions are complete, a declared flag wins over
an optional positional operand. A quoted token can still fill that optional
position. A value-taking keyword without a value reports a missing-value error.

## Keyword abbreviations and aliases

Abbreviations and aliases are opt-in per PCL. For example:

```text
keyword|FORMAT|0|TEXT
keyword|FORCE|0
abbrev|FORMAT|2
abbrev|FORCE|2
alias|FORMAT|FMT
```

Resolution order is exact canonical name, exact alias, then a unique enabled
prefix. `FORM` resolves to `FORMAT`, `FORC` to `FORCE`, `FMT` is an exact alias,
`FOR` is ambiguous, and `F` is unknown. The canonical name is stored in the
PDL, and duplicate detection therefore covers full names, abbreviations and
aliases across both equals and parenthesised syntax.

PCL loading rejects unknown canonical names, duplicate abbreviation records,
minimum lengths outside `1..length(canonical-name)`, and aliases that collide
with canonical names or other aliases. Resolution is local to the selected
command PCL. Bare-token lookup uses the same resolver only when the existing
flag path is reached; subfield lookup remains scoped to the subfield.

## Example command: ALLOC

In `ALLOC`, `FILE` defaults to `DEFAULT`; the other scalar operands have no
default. The records after the keyword declarations add checks to those
operands:

```text
command|ALLOC
keyword|DSN|0
keyword|FILE|0|DEFAULT
keyword|COUNT|0
keyword|ID|0
requires|DSN|FILE
integer|COUNT
digits|ID
minlen|ID|8
list|TYPE
range|PAGES
flag|SHR
keyword|FORMAT|0|TEXT
keyword|FORCE|0
abbrev|FORMAT|2
abbrev|FORCE|2
alias|FORMAT|FMT
subfield|SPACE
subposition|SPACE|PRIMARY|1
subkeyword|SPACE|UNIT|0
subkeyword|SPACE|SECONDARY|0
```

| Rule | How to read it |
| --- | --- |
| `requires\|DSN\|FILE` | If the caller supplies `DSN`, the caller must also supply `FILE`. The default for `FILE` does not satisfy this rule. `FILE` can be supplied on its own. |
| `excludes\|A\|B` | Both canonical operands must exist and differ. After binding, the shared validator rejects the pair only when both PDL entries are explicitly `supplied`; defaults do not cause a conflict. HELP adds the exclusion note to both operands. |
| `integer\|COUNT` | The resolved value of `COUNT` must be a whole integer. |
| `digits\|ID` | The resolved value of `ID` must be a non-empty string of decimal digits. Leading zeroes are preserved. |
| `minlen\|ID\|8` | The resolved value of `ID` must have at least eight characters. Together with `digits`, this means at least eight digits. |

`FIND` demonstrates mutual exclusion with this additional PCL record:

```text
flag|COUNTONLY
subfield|CONTEXT
excludes|COUNTONLY|CONTEXT
```

Value rules apply to supplied and defaulted values and skip optional operands that are absent.

ALLOC also demonstrates a fictional rule in its own Level G module. A DSN whose first qualifier is PEJ cannot be combined with FILE=ABC, ignoring case.

| Input | Result |
| --- | --- |
| `ALLOC DSN=my.file.text` | Shared validator reports that DSN requires FILE. |
| `ALLOC COUNT=12X` | Shared validator reports that COUNT requires an integer. |
| `ALLOC DSN=pej.test FILE=abc` | The ALLOC module rejects the combination before printing its action. |
| `ALLOC DSN=PEJ.TEST FILE=XYZ` | The ALLOC action runs. |
| `ALLOC FILE(abc) FILE=def` | Canonical duplicate `FILE` is rejected. |
| `ALLOC FOR=TEXT` | Ambiguous `FORMAT`/`FORCE` abbreviation is rejected. |
| `ALLOC FMT=TEXT` | Alias binds canonical `FORMAT`. |

The dispatcher prints `parse_status=ok` and the PDL before calling an action.
If a command module then rejects a domain-specific combination, it prints a
separate final `status=error`; this distinguishes successful parsing from the
command result.

## Adding a command

A command module exposes pcl() and execute(pdl). A routing entry associates the command path with that module. Adding ARCHIVE required a module and a routing entry. The shared parser and validator stayed the same.

Handlers can use `command_parser..value(pdl, name)` for the resolved value,
including defaults, and `command_parser..source(pdl, name)` for
`supplied`, `defaulted` or `absent`. The existing `get()` accessor remains
available when callers need the named/value/status records together.

Subcommands use complete paths such as TRAP ADD and TRAP SHOW, each with its own PCL. The demo also exercises COPY with a missing required positional operand and BIND with a second instance of the requires rule.

## Command completion

The Level-G dispatcher exposes `complete(line)` for an incomplete command
line. It returns suggestion records in the form
`suggestion|replace|insert|description`. The caller decides which suggestion
to apply and replaces only the recorded text range. An empty `replace` field
means that the insertion is appended at the current line end.

Command-name suggestions come from the dispatcher registry. Once a command
path is selected, keyword and nested-field suggestions come directly from the
same PCL used by `parse()` and `show_help()`. Canonical names are returned;
aliases and abbreviations are accepted as matching prefixes, but do not appear
in the insertion text. Value-bearing entries receive a trailing `(`, while
flags receive only their canonical name.

The scanner follows the Level-L command boundaries for quotes, parentheses and
commas. An open quoted value, such as
`REPORT sales.csv FILTER(REGION,VALUE("Munich,`, produces no suggestions.
Required positional operands suppress keyword suggestions until they are
complete. Nested fields are scoped to their containing subfield, so
`CONTEXT(BEFORE(2),` offers `AFTER(` and does not offer `BEFORE(` again.

The demo calls the entry point for command prefixes, `TRAP` subcommands, FIND
context fields, REPORT aliases, required positions and open strings. Adding a
keyword or subfield to a PCL therefore updates HELP and completion together;
the completion implementation does not contain a separate keyword list.

## Example command: STATS

`STATS` has one required positional operand and reuses the line reader owned by
the FIND example:

```text
command|STATS
help|command|STATS|Summarize a text file
position|SOURCE|1|
help|position|SOURCE|Text file to summarize
```

Its action reports `lines`, `blank_lines` and `longest_line` in one pass over
the returned lines. A nonempty final line is counted even without a trailing
newline, and an empty file produces zero for all three values. File access is
kept in the shared reader so a later pipe source can feed a separate
statistics routine.

## Build and run

From the repository root, put the SDK's `bin` directory on `PATH` and run the Steps graph.

```powershell
rxbuild tools/command-poc/command-poc.graph.build
```

The default target links the grammar, parser, command modules and demo into
one program and runs the fixed examples. See the [direct build and expected
results](README.md#build-and-run) for the module list and validation cases.

## Shared PDL access

Command modules use the accessor API instead of parsing the internal `|` records
themselves:

```rexx
scalar = command_parser..get(pdl, 'FILE')
items  = command_parser..list(pdl, 'TYPE')
limits = command_parser..range(pdl, 'PAGES')
space  = command_parser..subfields(pdl, 'SPACE')
```

`get()` returns `name=`, `value=` and `status=` records. `list()` returns
`item|index|value|status` records plus `count=` and an overall status.
`range()` returns `lower=`, `upper=` and their status records. `subfields()`
returns `field|name|value|status` records for the selected nested operand.
Missing values are reported as `absent`. These accessors keep the PDL
representation private so command modules depend on the semantic interface,
not on delimiters or record layout.
## REPORT show-and-tell command

The command-poc also includes `REPORT`, which combines the shared operand
forms: a required source position, a defaulted scalar with alias and
abbreviation, lists, ranges, nested subfields, flags, validation rules and
the shared `REQUIRES` rule.  The Steps graph exercises `REPORT sales.csv`,
the complete compound example, `REPORTID(00001234)`, the missing-output
failure for `FORCE`, and the module-level unknown-column check.
### Shared help presentation

`command_parser..show_help(title, pcl)` is the common help presenter. It uses
the parser's PCL description facility and is intended for command frontends;
individual command modules provide their PCL, but do not implement help
formatting themselves.
The shared renderer `command_parser..render_help(title, pcl, section, operand)`
collects the complete `describe(pcl)` result before rendering. It emits
FUNCTION, SYNTAX and OPERANDS sections, combines all records for one operand,
renders nested subfields, and preserves `REQUIRES` information for filtered
operand help. `render_commands(registry)` renders the registered command list.
