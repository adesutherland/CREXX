# Level C Classic Compliance Reference

Status: extracted implementation reference for Level C syntax, evaluation,
execution, configuration, and diagnostics
Last updated: 2026-12-31

Source: publicly available Classic REXX language specification, with BIF details
separated into
`compiler/docs/levelc_classic_bifs.md`.

This guide describes Classic obligations and the cREXX implementation.
The [compatibility worklist](../../docs/planning/release-1/levelc-compatibility-worklist.md)
and [compatibility-layer review](levelc_compatibility_layer.md) include dated
reviews of the earlier C frontend. For the implemented eight stream functions
and their limits, use the [Unicode and stream contract](levelc_unicode_and_streams.md#streams-and-external-codepages).

The 24 instruction reviews and 62-entry BIF baseline cover only part of the
language. Wider host, source and expression compatibility and full Release 1
qualification remain open. Configuration names describe the required services.
They do not guarantee that every host exports a corresponding ABI.

## Fixed Direction

The production Level C compiler is written in Level B.

The Level C front end should parse and validate Classic REXX source, then lower
execution to Level B helpers and runtime libraries. The shared runtime layer is
`lib/rxfnsc`:

- `RexxValue` owns Classic scalar string/numeric/binary materialization.
- `RexxStem` owns stem-tail storage and compound-variable values.
- `RexxVariablePool` owns variable lookup, dropped state, exposure, stems, and
  host/API pool behavior.

RexxScript should reuse the same value and variable-pool foundations where its
sandboxed language surface overlaps Classic scalar behavior. RexxScript remains
smaller by design: no `ADDRESS`, host command dispatch, external calls,
ambient stream I/O, unrestricted variable-pool access, or nested `INTERPRET`.

## Compliance Boundary

A conforming Level C implementation must document configuration-dependent
choices. The important configurable surfaces are:

- accepted source character set and extra source character classes;
- uppercase mapping, character comparison, substring, length, and range order;
- stream names, default streams, persistent stream behavior, binary/text stream
  treatment, and positioning support;
- command environment behavior and return-code mapping;
- external routine lookup and variable-pool adapters;
- time, random, queue, trace, initialization, termination, and halt hooks;
- implementation limits.

Minimum limit targets from the public specification source:

| Limit area | Minimum support target |
| --- | --- |
| `NUMERIC DIGITS` | at least `999` |
| exponent digits | enough for at least the largest nine-digit non-exponent number |
| string length | at least the same magnitude as the largest supported non-exponent number |
| literal length | at least `250` characters |
| symbol/name length | at least `250` characters |

Level C may support higher limits. Runtime failures above documented limits
should report the matching message identity rather than silently truncating or
wrapping.

## Configuration And Host Interfaces

The language processor is described as a processor plus a configuration. In
cREXX, keep the split explicit:

- compiler/runtime logic owns syntax, evaluation, variable-pool semantics, and
  condition state;
- a Level C configuration adapter owns host services such as commands, streams,
  external routines, queues, time, random, and default I/O.

### Start And Completion

`API_Start` conceptually starts a program with:

| Field | Level C meaning |
| --- | --- |
| `How` | `COMMAND`, `FUNCTION`, or `SUBROUTINE` invocation mode |
| `Source` | source identifier used in diagnostics and `PARSE SOURCE` |
| `Environment` | initial active command environment and stream settings |
| `Arguments` | argument values plus omitted-argument flags |
| `Streams` | default input, output, and error stream settings |
| `Traps` | caller-provided overrides for config hooks |

Completion response classes:

| Indicator | Meaning |
| --- | --- |
| `N` | completed without a returned expression |
| `R` | completed with a returned value |
| `E` | completed with error/condition information |
| `X` | system resources exhausted, maps to syntax condition `5.1` where implicit |
| `S` | unable to continue, maps to syntax condition `48.1` where implicit |

The exact representation need not expose these names, but the Level B runtime
entry point needs equivalent state.

### Source And Character Services

Source scanning depends on configuration services:

- `Config_SourceChar` yields source characters, end-of-line events, and
  end-of-source events; invalid source encoding maps to message `22.1`.
- `Config_OtherBlankCharacters` supplies blank-equivalent characters beyond
  the space character.
- `Config_Upper` supplies the uppercase mapping for symbols and options.
- `Config_Compare`, `Config_Substr`, `Config_Length`, and `Config_Xrange`
  define character comparison, indexing, length, and range behavior.
- `Config_B2C` and `Config_C2B` are the character/byte conversion boundary.
  The approved Level C default is the fixed Latin-1 ordinal bridge; host
  source, stream and console codecs are separate services.

Level B `.string` remains valid UTF-8 and its character operations use
codepoints. Under Adrian's 2026-10-04 Level C decision, ordinary Classic scalar
strings also use this Unicode text representation and codepoint indexing.
There is no implicit BYTE/UTF8 character-profile switch. SAY writes text through
the configured host encoding. A fixed Latin-1 ordinal bridge maps every byte
`00`–`FF` to `U+0000`–`U+00FF` for byte-valued conversion and bitwise BIFs;
reverse conversion signals if any required scalar exceeds `U+00FF`.
`X2C('FF')` therefore produces `U+00FF`, not an invalid UTF-8 payload.
`C2X('é')` is `E9`, while `C2X('漢')` signals. Ordinary character operations
may accept all Unicode scalars, and PARSE uses codepoint positions. This is a
documented departure from byte-exact Classic processors. Raw binary values
and I/O belong to a later explicit facility.

`RexxValue` retains binary storage, numeric caches and representation flags for
RexxScript and future uses; this Level C scalar contract does not remove them.
The current `RexxClassicConfig` supplies character tables and blanks, numeric
classification limits, RANDOM state and registered VALUE-pool services. The
wider stream and host configuration obligations below are not all implemented
by that object. Unicode 17.0.0 `White_Space` is the default
word-blank set, with configured additions. There is no implicit normalization.
Level G owns grapheme, normalization, full folding and segmentation algorithms;
new explicit Unicode Level C BIFs require a separate approved design.

The configured blank set controls right-grouped binary/hexadecimal validation,
and the exponent-digit limit defaults to nine. `RexxClassicDatatype` applies
these services consistently to DATATYPE, SYMBOL, and CheckArgs rather than
duplicating ASCII-only validators. Existing BYTE/UTF8 branches also serve
direct binary clients; they are not a compiled-C profile switch. Adrian's
2026-10-07 scope clarification defers changes to Unicode and I/O infrastructure
pending a compatibility and architectural assessment. Unicode-caused signals
and logic errors are currently
undefined in B/C/G. Preserve current concrete typed/explicit Unicode API
mechanisms and RexxScript's binary-capable values; do not infer a new Unicode
error policy, codec or stream ABI from this reference.

### Commands, Routines, Queues, Streams

Host command dispatch is a configuration service, not ordinary function
dispatch:

- `Config_Command(Environment, Command)` runs a command in the selected
  environment and reports normal, error, or failure completion. Level C sets
  `RC`, `.RC`, and `.RS` from the result and raises `ERROR`/`FAILURE` when
  enabled.
- `Config_ExternalRoutine` invokes external functions and subroutines. It must
  preserve omitted-argument flags, active environment, stream settings, traps,
  and variable-pool API access while the call is active.
- `Config_Push`, `Config_Queue`, `Config_Pull`, and `Config_Queued` back the
  external data queue used by `PUSH`, `QUEUE`, `PULL`, `PARSE PULL`, and
  `QUEUED`.
- stream hooks back `CHARIN`, `CHAROUT`, `CHARS`, `LINEIN`, `LINEOUT`,
  `LINES`, `QUALIFY`, `STREAM`, default I/O, and `ADDRESS WITH` redirection.

The full Classic target requires character input/output, positioning, commands,
state, qualification, temporary names, queries, close and count/availability.
The eight stream BIFs listed above are implemented. The Classic runtime uses
the `rxcstream` provider for native stream operations. See the
[stream contract](levelc_unicode_and_streams.md#streams-and-external-codepages)
for positioning, raw ordinals, encoded streams and supported commands.
The broader host configuration and redirection requirements remain separate.
QUEUED is implemented over the same execution-local selected queue as
PULL/PUSH/QUEUE and does not consume input. The existing RXQUEUE host API can
select named queues; a broader C/Level C configuration selector remains open.
CALL currently uses the approved static signed provider boundary documented in
the detailed review, with ordinary compiler type checking and unchanged VM/linker
behavior. Classic late routine lookup and general cross-dialect invocation are
not thereby implemented.

### Traps And API Variable Pools

Every trap corresponds to a configuration hook with the same suffix, for
example `Trap_Command` before `Config_Command`. A trap returning a null string
falls through to the configuration function; a non-null trap result replaces
the configuration result.

Variable-pool API entry points are only valid while the runtime has explicitly
enabled API access around external calls or host hooks. Required behavior:

- `API_Set`, `API_Value`, and `API_Drop` accept ordinary symbols and perform
  compound-tail substitution.
- `API_SetDirect`, `API_ValueDirect`, and `API_DropDirect` operate on direct
  symbols without compound-tail substitution.
- `API_ValueOther` reads processor state such as arguments and source facts.
- `API_Next` and `API_NextVariable` iterate visible pool names and values.

This maps naturally to `RexxVariablePool`, but it requires more than a string
map: bindings need dropped/not-dropped, exposed/not-exposed, and
implicit/not-implicit state.

## Lexical And Parser Rules

Classic REXX has contextual keywords. There are no general reserved words. A
word such as `IF`, `THEN`, `ADDRESS`, or `TRACE` can be a variable name when
the surrounding syntax proves a variable role.

### Scanner Events And Actions

The scanner must recognize these source events:

- end of line and end of source from the source adapter;
- radix suffixes `X`/`x` and `B`/`b` after string literals only when not
  followed by a general letter, digit, or period;
- comma continuation when comma is followed by blanks/comments through end of
  line and not immediately by end of source;
- exponent signs `+` or `-` only in numeric constants after `E`/`e` with
  digits following.

Token actions:

- variable symbols are uppercased by configuration and later become either
  keywords or `VAR_SYMBOL`;
- constant symbols are uppercased and become `NUMBER` if numeric, otherwise
  `CONST_SYMBOL`;
- quoted strings collapse doubled quote delimiters and enforce literal-length
  limits;
- binary and hexadecimal strings validate grouping and pad to whole bytes on
  the left. The shared parser may represent decoded data as `STRING` or
  `BINARY` according to UTF-8 validity; Level C lowering converts either
  source form through the fixed `U+00XX` ordinal mapping before emission;
- binary-literal blanks may separate four- or eight-bit groups after the
  initial group; a shorter initial group is left-padded. Invalid later groups
  retain `15.2`. Quoted CALL names use the same decoded hex/binary text;
- alternative negator characters normalize to backslash in operators;
- blanks are remembered because they can infer concatenation.

Nested `/* ... */` comments are part of the lexical grammar. Unterminated
comments and quotes report the `6.*` message family.

### Lexical And Top-Syntax Interaction

The Level C parser glue is where the synchronized lexical/top-syntax behavior
belongs:

- inject `VALUE` before `+`, `-`, `\`, or `(` when the current top-level
  context allows an omitted `VALUE`, except immediately after `PARSE`;
- if `=` can be assignment, pass the preceding symbol as `VAR_SYMBOL`;
- if an operand followed by `:` can be a label, pass the operand as `LABEL`;
- promote `WHILE` and `UNTIL` inside `DO` condition expressions;
- promote `TO`, `BY`, and `FOR` inside repetitive `DO` counts;
- promote `WITH` in `PARSE VALUE` and `ADDRESS` contexts;
- promote `THEN` while parsing the expression immediately after `IF` or
  `WHEN`;
- otherwise promote a symbol only when the top syntax accepts that keyword in
  the current context.

Concatenation may be inferred:

- if blanks were recorded before the next operand or left parenthesis, infer
  blank concatenation;
- otherwise infer `||`;
- do not infer an operator for a function call, where `(` follows an operand in
  a function-call context.

Recognized `THEN`, `ELSE`, and `OTHERWISE` synthesize semicolon boundaries.
`THEN` also synthesizes a preceding semicolon. Labels synthesize a following
semicolon.

### Symbols And Function Names

Reserved period-start constant symbols are limited to:

```text
.MN .RESULT .RC .RS .SIGL
```

Any other period-start non-number constant reports `50.1`.

The leftmost component of a function name must not end in a period; report
`51.1` when it does.

## Syntax Surface

Program structure:

- source is a sequence of clauses;
- a null clause may contain labels;
- a clause ends at an explicit semicolon or an inferred semicolon;
- an instruction is a group instruction, a single instruction, assignment, or
  implicit command expression.

Group instructions:

- `DO ... END [name]`
- `IF expression THEN instruction [ELSE instruction]`
- `SELECT ... WHEN expression THEN instruction ... [OTHERWISE ...] END`

Single-instruction families:

| Family | Required coverage |
| --- | --- |
| Environment | `ADDRESS [env-or-value [command]] [WITH ...]` |
| Arguments/parsing | `ARG`, `PULL`, `PARSE` |
| Calls/control transfer | `CALL`, `EXIT`, `INTERPRET`, `ITERATE`, `LEAVE`, `RETURN`, `SIGNAL` |
| Variables | assignment, `DROP`, `PROCEDURE [EXPOSE ...]` |
| Numeric/options/trace | `NUMERIC`, `OPTIONS`, `TRACE` |
| Queue/output/no-op | `PUSH`, `QUEUE`, `SAY`, `NOP` |
| Commands | expression-only clauses dispatched through active `ADDRESS` environment |

### Expressions

Expression precedence, high to low:

1. terms: symbol, string, function call, parenthesized expression;
2. prefix `+`, `-`, `\`;
3. power `**`;
4. multiplication, division, integer division, remainder: `*`, `/`, `%`, `//`;
5. addition and subtraction: `+`, `-`;
6. concatenation: blank and `||`;
7. comparisons, both normal and strict;
8. logical AND: `&`;
9. logical OR and exclusive OR: `|`, `&&`.

The public specification grammar makes power left-associative. Preserve the
Classic behavior even if Level B has configurable power associativity.

Comparisons include normal `=`, `\=`, `<>`, `><`, `>`, `<`, `>=`, `<=`, `\>`,
and `\<`, plus strict `==`, `\==`, `>>`, `<<`, `>>=`, `<<=`, `\>>`, and
`\<<`.

### Parse Templates

`PARSE` must support these source forms:

- `ARG`, `PULL`, `SOURCE`, `LINEIN`, `VERSION`;
- `VALUE [expression] WITH template`;
- `VAR symbol`;
- optional `UPPER`.

Templates support:

- variable targets and `.` placeholders;
- literal string patterns;
- parenthesized variable patterns;
- absolute positions;
- `=` positions;
- relative `+` and `-` positions;
- comma-separated template lists.

`ARG` is equivalent to `PARSE UPPER ARG`. `PULL` is equivalent to
`PARSE UPPER PULL`.

### Static Validation

Validation after parse must enforce syntax-adjacent rules that grammar alone
does not fully express:

- `END name` must match the controlled `DO` variable; `END name` on a
  non-controlled `DO` is invalid.
- By default, `LEAVE` and `ITERATE` must occur within a repetitive `DO` at
  compile time; named forms must match an active controlled loop. With a
  leading static `STRICTC` word, a syntactically valid invalid target instead
  signals Error 28 only if reached. Nesting correction is recorded for
  runtime control flow.
- labels inside active groups can be trace-only and cannot be branch targets or
  internal routine entry points.
- `ELSE` associates with the nearest preceding compatible `IF`.
- A separator or label between `THEN`/`ELSE` and a later instruction is
  permitted but is not itself an empty branch instruction. A missing following
  instruction reports `14.3` for `THEN` or `14.4` for `ELSE`.
- clause line numbers are based on source lines before the first token in the
  clause.
- message choice rules must pick the more specific syntax message where the
  grammar source allows alternatives.

## Evaluation Rules

### Variable Pools

Each pool binding has:

- name qualification: non-tailed or tailed;
- dropped or not-dropped;
- exposed or not-exposed;
- implicit or not-implicit;
- an associated value when not dropped.

Non-tailed names include scalar symbols and stems ending in a single period.
Tailed names are compound variable names derived from a stem and tail.

Pool operations:

- `Var_Empty` initializes every possible name as dropped, implicit, and
  not-exposed.
- `Var_Set` stores a value and marks the binding not-dropped and not-implicit.
  Setting a stem also affects existing tailed names below that stem and marks
  them implicit.
- `Var_Value` returns a value or dropped indication. Dropped variables normally
  raise `NOVALUE` when evaluated.
- `Var_Drop` restores dropped state. Dropping a stem drops tailed names below
  the stem.
- `Var_Expose` marks names as exposed to the parent pool.
- `Var_Reset` resets API iteration state.

Exposure is recursive through parent pools. This is the main reason Level C
must not use ordinary Level B locals as the semantic variable store.

### Symbols And Compound Variables

`NUMBER` and non-reserved `CONST_SYMBOL` evaluate to their token spelling.
`VAR_SYMBOL` can be taken as a constant in contexts such as labels, routine
names, and environment names.

Variable evaluation:

- simple symbols and stems use non-tailed pool lookup;
- compound variables derive their tail by evaluating tail components;
- evaluating tail components for compound-name derivation does not raise
  `NOVALUE`;
- after derivation, lookup of the final tailed name can raise `NOVALUE`;
- reserved symbols read from pool `0`.

`SIGL` and `.SIGL` are assigned the line number of the clause that caused a
label search when a matching label is found.

### Numeric And Logical Semantics

Current BIF boundary: ABS, MAX, MIN, SIGN, TRUNC and FORMAT initially round numeric
operands under caller DIGITS/FORM by the approved ANSI rule, including existing
B/G typed decimal APIs. BIF positional/count WHOLE arguments use the inclusive
signed64 range and source-anchored 40.12 outside it; radix WHOLENUM remains
arbitrary precision. These are specific accepted BIF rules, not complete proof
of all expression, resource or implementation-limit behavior.

Numeric checks use Classic `DATATYPE` behavior:

- numeric strings may include surrounding blanks and an optional sign;
- whole-number checks require numeric form with no non-zero fractional part;
- exponent range failures raise `41.7`.

Arithmetic operands are validated per operator. Numeric overflow, underflow,
divide-by-zero, integer-division notation failures, and lost digits must route
through the message/condition model.

Logical values are exact strings `0` or `1`. `IF`, `WHEN`, `WHILE`, `UNTIL`,
logical operators, and prefix logical not report `34.*` when given any other
value.

Classic binary logical `&` and `|` evaluate both operands from left to right.
The right operand is evaluated even when the left operand already determines
the Boolean result. This is confirmed by Regina and the
[official ooRexx reference](https://www.oorexx.org/docs/pdf/rexxref.pdf),
which distinguishes the eager logical operator from a short-circuit list
conditional. Operand errors use `34.5` for the left and `34.6` for the right.

Normal comparison compares numerically if both operands are numeric; otherwise
it strips leading/trailing blanks, pads shorter strings with blanks, and uses
configuration comparison. Strict comparison is character-by-character with no
numeric conversion and no blank stripping.

### Function And CALL Evaluation

The order below is the Classic target. Current expression lowering supports
local functions and direct BIFs; signed external subroutines are reached through
CALL. The approved compiled CALL boundary requires a provider visible at caller
compilation and present in the image. Later providers require recompilation;
this is an explicit departure from Classic late lookup.

Arguments preserve omitted positions. The call frame needs both argument value
and argument-exists state.

Resolution order for a routine/function name:

1. matching non-trace-only internal label;
2. built-in function name;
3. external routine adapter.

Internal function invocation must return a value from `RETURN expression`.
Executing a bare `RETURN` in a function raises `45.1` at that instruction;
finishing the function body without returning data raises `44.1` at the
invoking expression. The activation records the call kind and result
presence separately, so an explicit empty string is still a returned value.
Regina reports `44.1` for the bare-RETURN probe; the `45.1` rule follows
the IBM RETURN/error references used by this Level C contract.

`CALL` discards function syntax and invokes a subroutine. If the routine returns
a value, assign `RESULT` and `.RESULT`; if not, drop them.

## Execution Rules

### Program And Clause Lifecycle

Program initialization sets invocation mode, source, initial environment,
arguments, default numeric settings, configuration constants, message catalog,
condition enablement, trace state, and variable pools.

Clause termination is not just a sequence point. The target checks HALT,
delayed CALL ON conditions, trace/pause activity and a refreshed DATE/TIME
clause sample. Admitted trap/TRACE paths have instruction evidence; real host
HALT and wider processor lifecycle remain open. Compiled DATE/TIME now use a lazy sample owned by the current activation;
executed clause and repeated-condition boundaries invalidate that sample.
Internal invocations retain separate frozen samples and share the program
root's elapsed/reset origin. Direct BIF contexts retain injectable pool state.
The LC-CLOSE plan owns final qualification; real host HALT and broader
processor/platform lifecycle remain open.

### Core Instructions

`ADDRESS`:

- bare `ADDRESS` swaps active and alternate environments;
- `ADDRESS env` sets the active environment;
- `ADDRESS env command` issues one transient command;
- `ADDRESS VALUE expression` evaluates the environment name for a lasting
  selection; the complete expression is the environment name, not a command
  operand;
- `WITH INPUT|OUTPUT|ERROR` supports `NORMAL`, `STREAM name`, and `STEM name`,
  with output/error `APPEND` or `REPLACE` before the resource kind. A `WITH`
  clause requires an environment name;
- command result updates `RC`, `.RC`, and `.RS`, then raises `ERROR` or
  `FAILURE` if enabled.

An expression-only command clause evaluates its text once, then uses the
active invocation's environment and lasting INPUT, OUTPUT and ERROR
connections. Literal, variable, compound, concatenated and function-result
expressions use the same ADDRESS command adapter, status mapping and condition
delivery. A clause-leading symbol that is not an assignment carries the
`RXC-LC-IMPLICIT_ADDRESS` source warning; compilation continues. Adjacent
`name(args)` is a function term, while `name (expression)` is blank
concatenation.

The compiled ADDRESS scalar retains embedded NUL, but the current process
channel cannot submit it and the native callback command field is a C string.
Adrian approved this documented host-command exception for ADDRESS and implicit
command closure;
`LC-HOST-ADDRESS-NUL` remains open under the shared host-interface criteria.

`CALL`:

- invokes internal, built-in, or external routines;
- an unquoted constant-symbol name, including integer, decimal and other
  digit-starting symbols, may resolve a local label of the same spelling;
  a quoted name bypasses local labels;
- `CALL ON/OFF ERROR|FAILURE|HALT|NOTREADY [NAME target]` controls delayed
  condition handlers.

`DO`:

- simple `DO` groups only sequence instructions;
- repetitive `DO` uses the canonical loop and records its target for
  `LEAVE`/`ITERATE`; counted and controlled headers share one checked source
  description and a runtime `RexxDoState` for setup, entry and advancement;
- repeat and `FOR` counts must be non-negative whole numbers;
- counts retain decimal digits rather than narrowing to a compiler integer;
- control variable start, `TO`, and `BY` values must be numeric;
- `TO`, `BY`, and `FOR` are evaluated once in written order before the
  initial control assignment; the pool resolves compound control names again
  at each entry check and step;
- `WHILE` and `UNTIL` expressions must be exact logical values;
- `WHILE` checks at entry, `UNTIL` checks after the body and before the step;
  `ITERATE` reaches that end check, while `LEAVE` bypasses it;
- control starts and steps preserve Classic numeric display scale, and pool
  updates can raise `NOVALUE`.

Whole-instruction ITERATE coverage confirms childless and named transfers
through counted, FOREVER, WHILE, UNTIL, TO/BY, FOR and combined controlled
loops. The selected loop skips its remaining body and ends intervening inner
loops, then performs its own end check and step. A named transfer selects the
innermost matching authored control symbol, including a compound symbol;
local routines cannot iterate an inactive caller loop. The same canonical
transfer emitter serves ordinary and strict Level C. The default/`STRICTC`
Error 28 timing is described under `OPTIONS` below.

`DROP`:

- direct variable-list words drop the named variable;
- parenthesized entries read their named variable at that point in the list,
  split its value into words, and drop valid variable names from left to right;
  invalid words are ignored, following the approved Regina behavior;
- scalar, stem and compound names use the visible variable pool, including
  arbitrary compound-tail components and exposed aliases.

Assignment evaluates its right-hand expression before substituting the
components of a compound target, then writes the derived name in the visible
pool. An omitted expression assigns an empty string. Stem assignment resets
the stem default and its old explicit tails.

`EXIT`:

- optional expression becomes the program result;
- finalization hook runs before completion;
- falling off the end of the program is equivalent to `EXIT` without an
  expression.

`INTERPRET` in the pure-Rexx Level C toolchain

The [dynamic runtime](../../langtools/compilers/levelc/dynamic/llcdynamic.crexx)
can execute interpreted source. For example, a `.rexx` file containing
`interpret "say 17"` prints `17` when run with the matching `crexx` kit.
The earlier C frontend's rejection applies to that historical implementation.
Full Classic conformance still requires independent verification of the
following behaviour.

- evaluates an expression to source text;
- checks `HALT` before recognition;
- parses the value as source text with an implicit final line/end sequence;
- syntax recognition failures raise `SYNTAX`;
- labels in interpreted source raise `47.1`;
- otherwise executes the interpreted instruction list in the current runtime
  context.

`NUMERIC`:

- `DIGITS` defaults to `9`, must be whole, positive, greater than `FUZZ`, and
  within the configured digit limit;
- `FORM` defaults to `SCIENTIFIC`; value forms accept `S` or `E`;
- `FUZZ` defaults to `0`, must be whole, non-negative, and less than `DIGITS`.

`OPTIONS` evaluates its expression once at the authored instruction and passes
the exact-length value to the shared Classic configuration service. The
leading bare-word clause also selects source-level compiler settings before
parsing. Later clauses never reparse source. Bare `OPTIONS` is a no-op in the
Regina-compatible Level C dialect. The current configuration has no
recognized runtime option words, so all evaluated words, including IBM's
EBCDIC DBCS-specific `ETMODE`/`EXMODE` family, are ignored. Unknown words do
not raise an error. Level C permits explicit hash/dash line-comment source
switches, rejects `comments_slash` to preserve `//` remainder, and rejects
`numeric_common` to preserve Classic precedence.

The leading bare word `STRICTC` selects closer Classic error timing for
LEAVE/ITERATE: syntactically valid transfers with no active target compile and
signal Error 28 only when reached. Ordinary Level C reports a source-provable
invalid target at compile time. Level B/G retain their existing compile-time
checks, and syntax errors remain compile-time errors in every mode. `STRICTC`
is a central source-policy flag for subsequent instruction reviews; it does
not imply that every remaining Classic difference is already implemented.

`PARSE`:

- constructs the parse source from arguments, line input, queue/default input,
  source description, expression value, variable value, or version string;
- applies optional uppercasing before assignment;
- assigns through the variable pool;
- `.` targets discard data.

`PROCEDURE`:

- valid only as the first instruction after internal routine initialization;
- creates a private pool while retaining the immediate caller's pool;
- resolves direct scalar, stem and compound `EXPOSE` names in list order. A
  compound alias binds its case-preserved substituted tail at that point, so
  later tail-variable changes do not retarget it. Stem-wide assignment and
  DROP also reach each individually exposed caller tail;
- for `(symbol)`, exposes that symbol first, reads its value through the new
  pool, then exposes its valid blank-delimited subsidiary names in order.
  Invalid words are ignored; the approved Unicode scalar and configured
  Unicode blank rules apply.

`PUSH` and `QUEUE` place optional expression values on opposite ends of the
external data queue. Missing expression means the null string.

`RETURN`:

- optional expression becomes the invocation result;
- function invocations require an expression;
- procedure pools are popped before returning to the caller;
- returning from the outermost level performs program finalization.

`SAY` writes the optional expression value, or the null string, to default
output.

`SELECT` evaluates `WHEN` expressions in order. Each must be exact `0` or `1`.
It runs only the first selected arm. `OTHERWISE` may contain several
instructions or no instructions, including when its first instruction shares
the OTHERWISE clause. Labels and null clauses may separate WHEN clauses; the
label's trace and branch lifecycle is part of the shared condition/TRACE
foundation. If none are true and there is no `OTHERWISE`, raise `7.3`.

`SIGNAL`:

- `SIGNAL ON/OFF condition [NAME target]` controls condition traps;
- branch form searches labels, rejects missing/trace-only labels, clears loop
  state, and leaves interactive pause state when relevant.

`TRACE` supports option letters `A C E F I L N O R`, leading `?` toggles,
numeric skip/inhibit values, source tracing, result/intermediate tracing,
command tracing, and interactive trace behavior.

## Conditions And Messages

Conditions include at least `SYNTAX`, `HALT`, `ERROR`, `FAILURE`, `NOTREADY`,
`NOVALUE`, and `LOSTDIGITS`.

Raising a `SYNTAX` condition:

- renders the message from the catalog;
- stores the message number in `.MN` in pool `0`;
- outputs source/line prefix and trace/traceback when not trapped;
- terminates if disabled.

Raising non-`SYNTAX` conditions:

- ignored when disabled, except `HALT`;
- `SIGNAL ON` transfers immediately and disables the condition;
- `CALL ON` records a delayed event handled at a clause boundary;
- delayed events are not generally stacked, except one extra `HALT` can be
  held while a first `HALT` is being handled.

The `CONDITION` BIF reads the C/D/E/I/S fields: condition name, description,
extra data, trapping instruction and current ON/OFF/DELAY state. Focused evidence covers
seven record identities and admitted SYNTAX/NOVALUE, ADDRESS
ERROR/FAILURE/NOTREADY and NUMERIC LOSTDIGITS producers; real host HALT and
complete cross-service producer/lifecycle proof remain open. ERRORTEXT now
shares the generated English catalog with diagnostics, returns unexpanded
Classic placeholders and uses English fallback for N. That baseline does not
close full .MN, source traceback or trapped-event locale obligations.

Message identities and normalized catalog text live in
`compiler/docs/levelc_standard_error_messages.md`. BIF-specific message usage
is summarized in `compiler/docs/levelc_classic_bifs.md`.

## Implementation Guidance

1. Keep Level C authored source and lowered Level B work trees separate. DSLSH
   and diagnostics must report against authored Level C source.
2. Treat the Level C scanner/parser adapter as a required semantic component,
   not an incidental convenience. Keyword roles are contextual.
3. Lower all Classic variable access through `RexxVariablePool` helpers until a
   later optimizer proves a narrower representation is valid.
4. Route scalar operators through `RexxValue` helpers that accept an explicit
   numeric context. Avoid one-off numeric parsing in instruction or BIF code.
5. Put host services behind a Level C configuration adapter. Do not call
   ordinary Level B file, process, stream, or environment helpers directly from
   lowered Classic semantics.
6. Keep RexxScript sandbox policy separate. Shared value/pool code is good;
   sharing `ADDRESS`, external calls, unrestricted streams, or ambient host
   access is not.
7. Prefer focused compatibility fixtures for each family: lexical edge cases,
   contextual keyword roles, expression precedence, parse templates, variable
   pools, conditions, `ADDRESS WITH`, and BIF argument validation.
