# rxas - the cRexx Assembler

The purpose of the cRexx assembler `rxas` is to translate a text file with
`rxvm` assembler instructions to a file with binary contents containing these
instructions in their binary, executable form. Its main use is to
translate an `rxas` file produced by the cRexx compiler
`rxc` to a binary `.rxbin` object module.

## Program Structure

![Program Structure](charts/asmstructure-crop.pdf "Title"){height=70 width=500}

The assembler processing goes through a number of steps in a single
pass: first, the Lexer / Scanner tokenises the `.rxas` code. After that,
the Parser parses the structure into a series of instructions. The
binary writer generates the binary code and constant pool for the
program at hand. The backpatcher runs last and handles forward references.

## Input/Output

The `rxas` assembler has a `.rxas` file as input and
produces an `rxbin` file as output, which can be considered an
*object module*, as it has unresolved addresses, which can be
resolved by the linkage editor component of the `rxvm` virtual
machine interpreter. It also produces a report to stdout (in case of
errors only) and can produce a trace file in Debug/verbose mode
(option `-d`).

## Character sets

The input file is assumed to be valid utf-8 and will fail invalid input.
The assembler, like the compiler, operates using two character
sets. The first is for symbols in the assembler language
statements. These are all composed of the ASCII subset of Unicode. The
second character set is used for data; the contents of
variables. Here the whole of Unicode can be used.

## Command Line Arguments
When the command line argument -h is specified the options are shown:

\fontspec{IBM Plex Mono}
\begin{terminaloutput}
\small
\obeylines \splice{rxas -h | sed 's/\&/\\\&/g'}
\end{terminaloutput}
\fontspec{Minion Pro}

## Optimizer

The assembler contains an optimizer; this is different from the
optimizer which is part of the compiler. This phase of the assembler
is running always, except when switched off by the `-n`
option. When there is any doubt whether any encountered problem is
caused by the optimizer, switching it off can help diagnosing the problem.

## Floating-point constants

Binary64 constants accept ordinary decimal/exponent notation and the
case-insensitive special forms `inf`, `+inf`, `-inf` and `nan`.
Bare `nan` denotes the canonical positive quiet NaN. For an exact NaN sign,
payload or signaling bit, write `nan(<16 hexadecimal IEEE binary64 bits>)`;
for example, `nan(fff8000000001234)`. The bits must encode a NaN, not a finite
number or infinity. These forms preserve the instruction's FLOAT overload.

```rxas
load r0,inf
fadd r1,r0,-inf
load r2,nan(7ff8000000001234)
```

`rxdas` emits these forms for lossless reassembly. Function names such as
`inf()` and label definitions such as `inf:` retain their existing tokens;
bare `inf` and `nan` are numeric tokens, so use other names for branch targets
and constant aliases. Quoted strings and Rexx source syntax are unchanged.
Decimal instruction overloads convert special float operands to the decimal
provider's text form; binary64 NaN payloads are specific to binary floats.

## Assembler Directives

RXAS 1.0 directives declare registers, symbols, and metadata for the
`.rxbin` module. The [RXAS program syntax](../../reference/rxas/program-syntax.md)
describes the accepted forms and where each can appear. For VM instructions,
see the *cRexx VM Specification*.

Block comments use `/*` and `*/`. A line comment begins with `*`.
Labels are identifiers followed by a colon. Branch instructions use them
as targets, as in this example.

```rxas
loop:
    fndnblnk r3,r1,r3   /* find first/next non blank offset         */
    ilt r5,r3,0         /* if <0, nothing found, end search         */
    brt break,r5        /* branch to break                          */
    inc r6              /* else increase word count                 */
                        /* offset of word is in R3                  */
    copy r8,r3          /* save offset of word                      */
    fndblnk r3,r1,r3    /* from offset find next blank offset       */
    ieq r7,r6,r2        /* is this the word we are looking for?     */
    brt wordf,r7        /* go fetch it                              */
    ilt r5,r3,0         /* if <0, nothing found, end search         */
    brt break,r5        /* no word found                            */
    bct loop,r4,r3      /* continue to look for next non blank char */
```

A procedure definition starts with a header such as `main() .locals=4`.
Each call gets a stack frame for the callee's local registers.

| Directive | Purpose |
| --- | --- |
| `.globals=N` | Declares the number of global registers shared by procedures in the module. |
| `.locals=N` | Declares the local register count in a procedure header. The count must exceed the highest local register index used. |
| `.expose=NAME` | Gives a global register or defined procedure a link-visible name. A header such as `lookup() .expose=example.lookup` declares an imported procedure. |
| `.const` | Creates a named alias for a pooled string, binary value, or task-binding placeholder. |
| `.task` | Declares a linkable procedure, method, or factory as a task target. |
| `.line` | Records a source line number and optional source file name in a procedure body. |
| `.jtable` | Declares a procedure-local static jump table. |
| `.jcase` | Associates a literal key with a target label in a jump table. |
| `.srcstep` | Records the source file, line, column range, source text, step and clause identifiers, and provenance flags used by TRACE, SOURCELINE, panic reporting, and debuggers. |
| `.traceevent` | Records a semantic TRACE event, its applicable TRACE modes, source step, clause, value source and type, and optional symbol or resolved name. |
| `.meta` | Records scoped metadata for callables, registers, constants, classes, attributes, interfaces, and inline bodies. |

## Examples

Here are several examples of how to use `rxas` to
assemble a program into an object module.

### In-line assembly

The cRexx compiler `rxc`  enables[^1]  inline assembly through the
`assembler` statement. When used in this way, a lot of
the complications of an assembly language program can be handled by the
cRexx compiler, like assigning registers to variables, and the
conversion of datatypes like `integer` for display as `string`.

[^1]: When used with `options level b`

```rexx
/* crexx ipow test - inline assembler */
options levelb

number = 10
power = 2
result = 0

say 'test IPOW'
assembler do
   ipow result,number,power
end
say "result =" result /* The compiler converts integer to string */
```

<!--splice--crexx examples/pow.crexx-->

This is a simple and straightforward way to complement the low level
assembler instructions with the power of the Rexx language. The following example intends to explain how this is
implemented; it can be skipped without consequences.

In this example, the compiler generates the following assembler source:

\lstinputlisting[
  language=rxas,
  basicstyle=\ttfamily\small,
  breaklines=true,
  columns=fullflexible
]{examples/pow.rxas}

The `.srcstep` directives (intended for trace, sourceline, panic reports,
and debuggers) indicate where the work is done. Related `.traceevent`
directives identify values that are actually available for `trace` display. The
variables are assigned, as integers, to the registers `r1` and
`r2`. The line `ipow, number, power` becomes `ipow
  r3,r1,r2`, and the display on the terminal is handled by the
`itos`,`sconcat` and `say` instructions.

This is an example, with the remark that in this case, the microcode
for `ipow` is always executed, the example in `crexx` on
page \pageref{fpow_example} shows that the cRexx optimizer of the
compiler can eliminate this code entirely.

The use of assembler directives[^directives] is not allowed in inline assembly, so
it is (for example) not possible to define procedures in an inline assembler block.

[^directives]: as opposed to assembler (rxvm) instructions 

## Troubleshooting

The assembler will give messages when there are problems in a source
file. These are hopefully of enough clarity to resolve the immediate
problem with syntactic issues or typos. When a program assembles
correctly but its behaviour is unexpected, or its output is incorrect,
a number of different strategies can be followed.

### Adding say statements

It is easy to add `say` statements to your program. Unlike
Rexx, there is no trace statement for assembler programs. You can
disassemble an `.rxbin` module with [rxdas](rxdas.md)
(page \pageref{rxdas---the-disassembler}) and reassemble it with added statements.

### Using the debugger

The `rxdb` debugger has a mode for assembler. This can be used to
set breakpoints and/or step through the code; here the registers can
be traced so variables in your program can be followed and the
comparisons and branches can be checked. For more information about the
debugger, see [rxdb](rxdb.md) (page \pageref{rxdb---the-crexx-debugger}).

### Using the Trace statement

The `trace asm` statement in cRexx is designed to trace `.rxas` code as it is executed. This works only from a Rexx program.

As an example, when we want to know which VM instructions are executed:

```rexx <!--hellotrace.crexx-->
options levelb
# trace the world
trace asm
say 'hello trace'
say 5**2
```

<!--splice--crexx hellotrace-->

and we see that the optimiser did its work by deciding the answer will never be anything other than 25. If we want to see how it is calculated, we need to compile without optimisation:

```bash
crexx hellotrace --nooptimise
```

and the resulting trace will show

<!--splice--crexx hellotrace --nooptimise-->
