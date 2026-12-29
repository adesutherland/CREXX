# RXEXPAND User Guide

RXEXPAND is the experimental Level-L/Rexx front end for structural source
expansion and eREXX lowering. It has its own command, source contract and
diagnostics. It is not an alternate mode of the RXPP executable.

## Quick start

The installed SDK includes the experimental processor. Select it with
the `.rxppe` extension or run `rxppe` directly. For a source build, build
the driver and its runtime:

```powershell
cmake --build .\cmake-build-release --target crexx
```

The `rxppe` target builds the standalone launcher. The earlier
`rxppe_native` target also selects it. The launcher runs `rxexpand.rxbin`
and uses the adjacent grammar and macro libraries. On Unix the executable
is named `rxppe`.

The joint RXBUILD graph also builds the standalone native launcher and runs
the eREXX smoke sample:

```powershell
& .\cmake-build-release\bin\crexx.exe .\preprocessor\rxexpand\rxppe.graph.build -verbose1
```

The graph's native launcher is written to:

```text
.crexx-build/rxexpand-rxppe/rxppe.exe
```

The module is written in [rxppe.crexx](rxppe.crexx) and is emitted as:

```text
cmake-build-release/preprocessor/rxexpand/rxppe/rxexpand.rxbin
```

The public driver locates `rxexpand.rxbin` and `rxexpandgrammar.rxbin` in the
runtime `bin` directory automatically. A normal invocation therefore needs
no `-e` or `-g` overrides:

```powershell
& .\cmake-build-release\bin\rxppe.exe `
  .\preprocessor\rxexpand\for_in.rxppe `
  -b .\cmake-build-release\bin `
  -keep -verbose3
```

The `-e` and `-g` options remain available for testing alternate resolver or
grammar images.

## `crexx` integration

The `crexx` driver selects the precompiler by source suffix:

```text
.rxpp   -> RXPP
.rxppe  -> RXPPE/RXEXPAND
```

For `.rxppe`, `crexx` asks `rxppe` for preprocessing only, then performs the
ordinary `rxc`, `rxas` and VM stages itself. This keeps both preprocessors
available in the same checkout and avoids running the generated program twice.

To preprocess without compiling or running the generated program:

```powershell
& .\cmake-build-release\bin\rxppe.exe `
  .\preprocessor\rxexpand\sample.rxppe .\sample.crexx -preprocess-only
```

The standalone module performs these stages itself:

```text
RXEXPAND -> rxc -> rxas -> rxvme
```

It does not invoke `crexx.exe`. `-noexec` stops after assembly. `-b` supplies
the runtime `bin` directory when the module is run as an RXBIN; a packaged
native launcher can derive that directory from its own load path.

The front end accepts `.rxpp` and `.rxppe` source names. `.rxppe` is the
explicit suffix for RXEXPAND-only experiments; the ordinary `.rxpp` suffix is
also accepted so the same source can be compared with another front end.

## Direct RXEXPAND image

The Level-L front end itself is built as `rxexpand-linked.rxbin`. Its contract
is:

```text
rxexpand input output [maclib.rexx] [macsys.rexx] [macro-directory]
```

The maintained graph examples invoke that image directly. For example:

```powershell
& .\cmake-build-release\bin\rxvme.exe `
  -l .\cmake-build-release\bin `
  .\cmake-build-release\preprocessor\rxexpand\rxexpand\rxexpand-linked.rxbin `
  -a .\preprocessor\rxexpand\sample.rxppe `
  .\.crexx-build\rxexpand\sample.crexx `
  .\cmake-build-release\bin\maclib.rexx `
  .\cmake-build-release\bin\macsys.rexx
```

RXEXPAND reads the input, applies its structural and eREXX transformations,
and writes ordinary Level-B source. It does not compile or execute that
source; those responsibilities belong to the standalone `rxppe` module or to
an explicitly constructed build graph.

## Source constructs

The current pilot supports:

- `##define`, `##MACRO`/`##MEND`, nested calls and block-macro variadic
  parameters;
- `.gen`, `.section`, `.tail`, `##emit`, `##INCLUDE`, `##USE`, `##DATA` and
  free-form `##DALIAS` collectors;
- `##SET`, `##UNSET`, `##IF`, `##IFN`, `##ELSE` and `##ENDIF`, including
  exact `=`, `==` and `!=` comparisons;
- lazy `.rxpm` macro candidates and bundled macro files;
- eREXX `enum`, `const`, compound assignments, f-strings, matrices,
  assertions, postfix increment/decrement, labelled loops, C-style
  `for` clauses and `for ... in` over typed arrays and stems;
- optional source maps with `options ... srcmap` and diagnostic flags such as
  `macrotrace`, `iftrace`, `includetrace`, `flow`, `stats`, `timing` and
  `finalbuf`.

`##DEFINE` does not accept variadic parameter declarations. Use a block
`##MACRO` when a definition needs `...` or nested macro processing.

For a fixed-arity block containing only `.gen`, `.section`, `.tail` or
`##` directives, RXEXPAND substitutes the arguments directly. Quotes on an
argument survive a nested call. Adding executable statements such as
`result = value + 1` runs the block through RexxScript. Both forms are
shown in [the installed example](tests/installed.rxppe).

`COMMAND ... END COMMAND` is only structurally recognized in the current
pilot. Command processor runtime semantics and handler dispatch are not part
of RXEXPAND's generic contract.

The XMAS example with generated PCL, handler binding and command-call macros
belongs to the RXPP command pilot. RXEXPAND may validate the block shape, but
it does not generate that PCL or dispatch the handler. See the command pilot's
own [README](../../tools/command-poc/README.md) when comparing those behaviours.

## Diagnostics and source preservation

Malformed directives, unterminated blocks, duplicate declarations and invalid
matrix or loop forms report the input file and source line. RXEXPAND treats
CRLF and LF as one line ending and emits LF. It preserves the contents of
ordinary Rexx lines except for the documented transformations.
`PRINTGEN` records the original eREXX or macro line as a generated comment.
Source maps retain the originating file and line when requested.

## Maintained checks

| Graph | Scope |
| --- | --- |
| `rxexpand.graph.build` | generic macros, includes, DATA and sections |
| `conditional.graph.build` | `##SET`/`##IF` state and diagnostics |
| `erexx_features.graph.build` | eREXX lowering and source maps |
| `for_in.graph.build` | eREXX `FOR ... IN` arrays and stem iteration |
| `erexx_matrix_assert.graph.build` | matrix lowering and assertions |
| `erexx_matrix_negative.graph.build` | matrix failure diagnostics |
| `data_negative.graph.build` | malformed DATA terminators |
| `command_probe.graph.build` | optional structural COMMAND probe |
| `rxppe.graph.build` | joint RXEXPAND and standalone `rxppe` pipeline |

These graphs are RXEXPAND checks. They do not run the RXPP regression suite.

## Macro system

RXEXPAND has its own macro registry and expansion pass. Macro expansion is
performed before the generated source is handed to `rxc`. Generated lines are
rescanned, so a macro body may call another macro or call itself indirectly.
Expansion is bounded by the configured recursion/depth guard; a runaway
expansion is reported with the source location of the call.

### `##DEFINE`

Use `##DEFINE` for a compact replacement macro:

```rexx
##DEFINE SQUARE(x) ((x) * (x))

say SQUARE(4)
```

Arguments are collected from the macro call and substituted into the body.
Quoted arguments and nested parentheses are kept while the call arguments are
split. The replacement is rescanned for further macro calls.

`##DEFINE` is deliberately scalar and fixed-arity. Variadic declarations using
`...` are rejected. Use a block macro when the definition needs a variadic
parameter or multiple generated lines.

Defaults and named arguments are supported for `##DEFINE` facades. The
optional `cmd` form marker is also accepted:

```rexx
##DEFINE cmd BUTTON(label, color='blue', border=1) { .gen say "button" &label &color &border }

BUTTON("Save")
BUTTON("OK", border=4711, color="green")
```

The first call uses both defaults. The second mixes one positional argument
with named arguments; named arguments may appear in any order and parameter
names are case-insensitive. Quoted default and argument values retain their
content for substitution. Unknown or duplicate keywords and missing required
parameters are errors. The TSO-style `color(green)` spelling and automatic
dispatch of generated first-word lines remain outside the RXEXPAND contract.

### Block macros

`##MACRO` and `##MEND` define a multi-line macro:

```rexx
##MACRO SERVICE id, name, host, port, retries
  .gen say 'service' &id &name &host &port &retries
##MEND

SERVICE orders, Orders, localhost, 8080, 3
```

Block parameters may be referenced in the body using the macro parameter
spelling. A block macro may emit ordinary source with `.gen`, collect named
sections, append `.tail` output, and invoke other macros. Nested calls are
expanded recursively and rescanned in the generated text.

The current pilot's block body is still primarily an expansion template:
ordinary Rexx statements in the body are emitted as generated source; they are
not yet executed as an independent expansion-time RexxScript procedure. Thus
an `if` in the body currently becomes a runtime `if`, and an assignment does
not yet create a private macro-local variable. Expansion-time conditionals
must currently use the `##IF` family.

The intended macro-script contract is stronger and is reserved for the next
macro-runtime slice: a macro invocation gets a private local scope, RexxScript
statements such as `if`, `do` and `select` execute during expansion, and `.gen`
emits the resulting source. Macro parameters and local variables must not
leak into the generated program. This distinction is important when moving a
macro from template substitution to executable macro logic.

RXEXPAND does not currently implement the remaining RXPP facade behaviour in
which every generated first-word line is automatically handed to a registered
script macro. The TSO-style `name(value)` keyword syntax is also not supported.
RXEXPAND now supports the simpler facade contract shown above: defaults,
positional arguments and comma-separated `name=value` arguments. The RXPP
post-expansion dispatch rule is therefore still not portable to RXEXPAND.

Variadic block parameters are supported by `##MACRO`; the variadic values are
consumed as the remaining call arguments. This is the intended internal macro
mechanism for flexible lists. `##DEFINE ...` remains unsupported so that the
two declaration forms have a clear and simple contract.

### Generated output records

These directives are handled by the macro pass:

```rexx
.gen say 'at the call site'
.section audit
  say 'stored until emitted'
.tail say 'after ordinary source'
##emit audit
```

`.gen` inserts generated source at the current call position. `.section NAME`
collects lines under an arbitrary section name until the section is emitted.
`.tail` appends generated lines after the ordinary source. `##emit NAME`
inserts a collected section at that point. Section names are not restricted to
a fixed built-in list.

### Includes and source order

`##INCLUDE path` splices a file at the directive location. `##USE path`
appends a file after the current source. Paths are resolved relative to the
current source and duplicate paths are ignored.

Definitions become available according to the RXEXPAND processing order. A
macro call can therefore be written before its definition when the definition
is present in the source or in a loaded macro library. Generated text is
processed again after insertion, which permits a macro body to call a macro
defined elsewhere in the same expansion unit.

### Conditions and front-end variables

`##SET` and `##UNSET` maintain front-end variables:

```rexx
##SET MODE debug
##IF MODE = debug
  .gen say 'debug build'
##ELSE
  .gen say 'other build'
##ENDIF
```

The conditional forms are `##IF`, `##IFN`, `##ELSE` and `##ENDIF`. Variable
names are matched without case sensitivity; values retain their spelling and
are compared exactly. `=`, `==` and `!=` are supported. Quoted comparison
values have their outer quotes ignored. Nested conditional regions are allowed.

RXEXPAND also supplies front-end values such as `{sourcefile}`, `{outputfile}`,
`{buildpath}`, `{macpath}`, `{platform}`, `{date}` and `{time}` for substitution
in generated text. A later `##SET` can override a supplied value.

### Macro libraries and lazy loading

`.rxpm` files contain one or more block macros. At startup RXEXPAND records
candidate names and paths; it does not read every macro body eagerly. The first
call to a candidate loads the matching file and registers its contents.

One `.rxpm` file may contain a bundle of related macros. Loading one candidate
loads the complete bundle, so nested calls within that bundle do not require
separate files. `##LOADMACRO path` registers a file or a directory at the
directive location. A directory registers all `.rxpm` candidates found there.
Later registrations take precedence over earlier registrations, so the last
definition wins for duplicate names.

### DATA and free-form aliases

`##DATA` and `##DALIAS` use the same block collector as macros:

```rexx
##DALIAS RECORDS
RECORDS service_records
  orders
  billing
END RECORDS
```

The collected names are emitted into the generated array representation. A
third opener argument may name a callback procedure, for example
`RECORDS service_records record_hook`; the generated source calls that
procedure after collection.

`##DALIAS name HANDLER macro` connects a completed block to a registered macro.
The handler receives the collected block representation and may emit source
with `.gen`. Alias names, callback names, duplicate declarations and
terminators are validated with file and line diagnostics.

### Macro diagnostics and tracing

Use the macro-related CFLAGS while investigating expansion:

```rexx
##CFLAGS MACROTRACE INCLUDETRACE IFTRACE PRINTGEN
```

`MACROTRACE` reports macro registration and calls. `INCLUDETRACE` reports file
insertion and `IFTRACE` reports conditional selection. `PRINTGEN` keeps the
authored macro or eREXX line visible beside generated source. Source maps add
the originating file and line when `options ... srcmap` is active.

## eREXX reference

RXEXPAND lowers eREXX extensions to ordinary Level-B source. It validates the
extended syntax, emits source for the normal compiler, and does not introduce
a separate runtime object model.

### Enums and constants

The current pilot supports the one-line form. Members receive values starting
at one, in declaration order. A member may specify a signed decimal integer;
the next implicit value continues from the direct predecessor:

```rexx
enum Color RED, GREEN, BLUE
enum ServiceStatus READY = 100, RUNNING, DONE
enum Status BELOW = -1, ZERO, ABOVE
```

These lower to `RED = 1 ; GREEN = 2 ; BLUE = 3` and
`READY = 100 ; RUNNING = 101 ; DONE = 102`. An explicit value also resets the
sequence, so `HIGH = 100, LOW = 10, NEXT` produces `100, 10, 11`. Values must
be signed decimal integer literals in the Level-B integer range; expressions,
fractional values and missing values are diagnosed with the source location.
The block form is not supported.

Module-wide literal constants use `const`:

```rexx
const TAX_RATE = 19
const TITLE = 'Christmas report'
```

Declarations are collected before lowering and references are replaced outside
strings and comments. Expressions, runtime constants and procedure-local
constant scope are outside the pilot.

### Compound assignments and postfix operators

Scalar and indexed targets support `+=`, `-=`, and `*=`:

```rexx
  total += amount
  count -= 1
  values[index] += 1
  A[row,column] *= scale
```

They become explicit read/operation/write assignments. Standalone postfix
statements are also lowered:

```rexx
  i++
  i--
```

Prefix operators and postfix operators embedded in larger expressions are not
part of the pilot.

### F-strings

An f-string inserts braced variables and expressions:

```rexx
  name = 'Adrian'
  price = 12.5
  say f'Hello {name}'
  say f'total={price * 2}'
  say f'cell={A[row,column]}'
```

Width, alignment and fixed decimal formats are supported:

```rexx
  say f'Name: {name:>20}'
  say f'Label: {label:^20}'
  say f'Price: {price:.2f}'
```

The supported alignment characters are `<`, `>` and `^`. A number specifies
width and `.2f` specifies fixed decimal precision. Literal braces use `{{` and
`}}`. Nested interpolation, conversion flags and arbitrary formatters are not
implemented.

### Matrices

Matrix declarations contain an element type and dimensions:

```rexx
  matrix int A[2,3]
  matrix float weights[4,2]
  A[2,3] = 6
  A[2,3] += 1
```

RXEXPAND lowers matrices to flat typed arrays. The first dimension varies
fastest. For dimensions `[d1,d2,...]`, `[i1,i2,...]` is mapped conceptually to
`1 + (i1 - 1) + d1 * (i2 - 1) + d1*d2 * (i3 - 1) + ...`.

Matrix form parameters are resolved from matching call sites:

```rexx
change: procedure = .int
  arg M = .matrix
  M[2,3] += 1
  return 0
```

All call sites must provide compatible concrete forms. Wrong index counts,
duplicate declarations, conflicting forms and unresolved forms are diagnosed
with source locations. Slicing, matrix arithmetic, broadcasting and dynamic
dimensions are not implemented.

### Matrix arguments and procedure results

Matrix arguments are passed as the existing cREXX typed arrays. The `.matrix`
marker is resolved at each call site and lowered to the concrete array type:

```rexx
matrix int source[2,3]

change: procedure = .int
  arg M = .matrix
  M[2,3] += 1
  return 0

rc = change(source)
```

The generated formal argument is equivalent to `arg M = .int[]`. The handler
operates on the passed array, so changes to `M` are visible through the caller's
array using the normal cREXX array argument semantics. A `.matrix` argument
must resolve to a named compatible matrix actual at its call sites; RXEXPAND
does not perform a dynamic shape conversion.

A procedure result may use the `.matrix` marker when its concrete result shape
can be inferred from its first matrix call argument:

```rexx
matrix float input[4,2]

copy_matrix: procedure = .matrix
  arg M = .matrix
  return M

result = copy_matrix(input)
```

For this pilot the result marker is lowered to the inferred typed array (here
`.float[]`). Every call site must infer the same element type and dimensions.
This is compile-time form resolution, not a runtime matrix descriptor. A result
whose shape is independent of the first argument, a procedure with no usable
matrix call site, or calls that infer different forms is outside the supported
contract and is diagnosed or must be made explicit with a concrete array type.

### C-style `for`

The header accepts comma-separated initializers and updates and always closes
with `end`. The `do` after the header is optional:

```rexx
for (i = 1, j = 10, k = 0; i <= 10; i++, j--, k++)
  sum += i
end
```

Initializers run once from left to right. Each initializer sees the values
established by earlier initializers, so `j = i + 10` sees the new value of
`i` in `for (i = 1, j = i + 10; ...)`. The condition is checked before each
iteration, and all updates likewise run from left to right after the body.
An `iterate` runs every update before the next condition test. Empty clauses
and malformed headers are rejected. Native counted `do i = ...` loops are left
unchanged because cREXX already resolves `leave i` and `iterate i`.

The pilot currently requires the condition to compare the first control
variable with `<` or `<=`. Its primary update must be `i++`, `i--`,
`i = i + expression`, or `i = i - expression`. Additional comma-separated
initializers and updates are preserved and run in their authored order; their
expressions are not generalized into arbitrary `for`-clause semantics.

### `for ... in` arrays and stems

RXEXPAND also accepts the line-oriented forms:

```rexx
for value in prices
  total += value
end

for value in prices.
  total += value
end

for tail, value in prices.
  say tail value
end
```

An array uses its `[0]` high-water mark and is visited from index 1 upward.
A stem with one loop variable uses its `.0` count and numbered tails. A stem
with two variables uses the existing live `.stem.iterator()` API; `tail`
receives the complete stored tail, including compound tails such as
`BERLIN.BOOK`, and `value()` supplies the corresponding value. Iteration
follows the native mutation behaviour and does not promise a sort order.
Adding or deleting tails during the loop therefore has the same semantics as
a direct `.stem.iterator()` use.

The source after `in` must be a simple name; a trailing dot selects stem
semantics. The array form accepts exactly one loop variable, while the stem
pair form accepts exactly two. The generated index, count and iterator names
are fresh internal names. Ordinary `leave`, `iterate`, nested `for ... in`
loops and assignments to the loop variables retain normal cREXX behaviour;
assigning the loop variable does not write back to the source element.

The matrix dimensions are also available as compile-time helpers:

```rexx
do row = 1 to rows(A)
  do col = 1 to cols(A)
    say A[row,col]
  end
end
```

`rows(A)` expands to the first declared dimension and `cols(A)` to the second.
The argument must be a matrix name known in the current procedure or module
scope; these helpers are not runtime queries and do not inspect the current
array high-water mark. They keep loop bounds tied to the declared matrix form.
A missing matrix or a shape without the requested second dimension is diagnosed
at the source location.

### `for ... in` matrices

Matrix sources use the dimensions recorded by the existing `matrix` or
`.matrix` resolution. A value-only loop visits the complete declared shape;
the flat array high-water mark is not used as the bound:

```rexx
for value in A
  total += value
end

for row, col, value in A
  say row col value
end
```

The coordinate form requires one coordinate variable per declared dimension
plus the value variable. Coordinates start at 1 and the first declared
dimension varies fastest, matching the existing matrix access lowering. A
2D matrix therefore accepts either one variable or three variables; a 3D
matrix accepts either one or four. Other arities are diagnosed at the loop
header. RXEXPAND emits one flat counted loop and derives the coordinates
from the same flat index, so the value and coordinates always refer to the
same cell. `LEAVE`, `ITERATE`, nested loops and explicit assignments through
`A[row,col]` retain their normal semantics.

For a selected slice, add one selector per declared dimension. A numeric
selector fixes that coordinate and `*` leaves it as a loop coordinate:

```rexx
for row, value in A[*,3]
  say row value
end

for value in A[3,*]
  total += value
end
```

The number of loop variables is the number of `*` selectors plus the value
variable. Slice selectors are currently integer coordinates or `*`; ranges
and selector expressions are not part of this first form. The selected cells
use the same first-dimension-fastest mapping as a complete matrix loop.

##Loop labels
Loop labels are independent of Rexx variables. In this example, LEAVE outer exits the outer FOR loop, and say outer still prints 42.
```rexx
outer = 42
outer: for (i = 1; i <= 3; i++)
    inner: for (j = 1; j <= 3; j++)
               if j = 2 then leave outer
           end
      end
say outer
```

LEAVE label targets an enclosing labelled FOR, counted DO, or DO WHILE loop. ITERATE label is supported for labelled FOR and counted DO loops. For FOR, it runs the target loop’s updates before checking its condition again. For counted DO, RXEXPAND translates it to ITERATE with the native loop variable. RXEXPAND rejects ITERATE label on a labelled DO WHILE.

### Labels on native `do` loops

Counted Rexx loops already have a native loop-control name:

```rexx
mylabel: do i = 1 to 10
  if stop then leave mylabel
  if skip then iterate mylabel
end
```

For this form, the label is permitted but does not require a generated control
variable. RXEXPAND resolves the label through the native loop index: the first
transfer is emitted as `leave i`, and the second as `iterate i`. Equivalently,
source may use `leave i` and `iterate i` directly. RXEXPAND leaves the counted
loop and its control variable native; it does not invent a second control
variable.

A labelled conditional loop has different lowering requirements:

```rexx
guard: do while ready = 1
  work()
  if stop then leave guard
end
```

RXEXPAND constructs an internal control loop for `guard` and rewrites the
labelled target to that generated control name. The label remains a jump
target only; it does not create or assign a Rexx variable named `guard`.
`leave guard` is supported for this form. `iterate guard` on a labelled
`do while` is rejected by the pilot because the exact restart semantics are
not yet defined. A variable named `guard` remains independent from the label.

### Assertions

Assertions accept an optional message:

```rexx
assert rc = 0, 'matrix change failed'
assert total >= 0
```

RXEXPAND lowers an assertion to a normal negated `if`. A failed assertion
prints `FAIL:` and returns `1` from the current procedure; a successful one has
no runtime effect and does not introduce a new exception mechanism.

### Reviewing lowered eREXX

Use source maps and generated-code comments while reviewing the result:

```rexx
options levelb srcmap
##CFLAGS PRINTGEN
```

`srcmap` records the originating file and line. `PRINTGEN` keeps the original
eREXX statement beside the lowered source. The generated `.crexx` file is
ordinary Level-B source; the eREXX syntax is not retained as executable code.
