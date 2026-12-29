# The crexx tool

The `crexx` tool is the convenience driver for common cRexx workflows. It
can compile, assemble, execute, link, and package programs without requiring
the user to call each toolchain binary by hand.

It is also useful in larger builds because it keeps the release defaults in one
place: source-level defaults are delegated to `rxc` by file type, native
packaging runs through `rxlink` before `rxcpack`, and source/binary import paths
are passed to the compiler phase consistently.

## Compile and run from source

List the source files that make up your program:

```sh
crexx a.crexx b.crexx
```

If `a.crexx` is the main program and imports functions from `b.crexx`, this
compiles both files, loads their bytecode together and runs the program. With
`.crexx` files, the shorter `crexx a b` form works too. No project file,
library option or separate link command is needed for this ordinary workflow.

An `import` makes another module's declarations available to the compiler;
it does not add that module's source to the files being built. For a program
whose sources are `a.crexx` and `b.crexx`, list both. `crexx a` alone does not
automatically compile `b.crexx`.

The ordinary command compiles each listed source on every invocation and runs
the result. Add `--noexec` to compile without running. `--nocompile` explicitly
reuses existing bytecode without checking whether its sources have changed.
Pass program arguments after the final driver option, `--args`:

```sh
crexx a.crexx b.crexx --args "first argument" second
```

As a project grows, or when you repeatedly build the same application, consider
the existing `--program` and `--library` modes described under
[Choosing how to build a program or library](#choosing-how-to-build-a-program-or-library).
They add incremental builds and named linked outputs; they are optional for the
simple compile-and-run workflow above.

## Options

Options are used to differentiate between the choices that can be made while building a program. All options have defaults so that they can be left out in standard cases.


## Options description

The following options are available (single and double dashes work for all options):

`-help`
: Display help on the usage of this tool. 

`-version`
: Display the version of this tool. This is the same as the compiler and interpreter version.

`-exec`
: Execute the compiled `.rxbin` under `rxvme` (default).

`-args`
: Stop `crexx` option parsing; all remaining command-line arguments are passed
to the executed program as separate argv entries. Use this as the final driver
option when program arguments contain spaces or characters that a shell would
normally interpret.

`-noexec`
: Compile only; do not execute the resulting `.rxbin`.

`-compile`
: Compile all cRexx program files on the command line to `.rxbin` files (default).

`-nocompile`
: Skip the `rxc` and `rxas` phases and reuse an existing `<stem>.rxbin`.

`-lock-timeout seconds`
: Wait for another ordinary `crexx` invocation using the same output stem.
The default is 300 seconds; `0` reports contention immediately and `-1`
waits without a deadline. An inaccessible lock path fails immediately.

`-native`
: Compile to a native executable; default `--nonative`. This produces an executable file for the current operating system and instruction set architecture. The native route now links the compiled program with `rxlink` before `rxcpack` generates C source.

`-nonative`
: Disable native packaging.

`-library output`
: Build the explicit source files as one incrementally maintained library and
atomically publish `output.rxbin`. Independent compile/assemble actions run in
parallel; linking starts only after the complete source wave succeeds. This
mode builds without executing the result.

`-program output`
: Build the explicit source files as one incrementally maintained linked
program and atomically publish `output.rxbin`. Add `-native` to publish a
native executable as well. This mode builds without executing the result.

`-jobs auto|count`
: Bound parallel compile/assemble work for `-library` and `-program`. `auto` is
the default: 30 workers on macOS and five elsewhere, capped by the number of
source actions.

`-rebuild`
: Bypass the project action keys and rebuild every explicit source plus the
final link.

`-verbose[0-4]`
: Report on progress; default verbose0, which only issues error messages when the compile fails. Verbose 2 shows the rendered argv used for the toolchain utilities rxc, rxas and rxvme. Verbose 3 includes options and source listings, while verbose 4 includes the contents of the generated assembly code.

`-[no]colo[u]r`
: Enable or disable colourized progress output.

`-[no]optimize`
: Enable or disable optimization.

`-keep`
: Keep compile/link intermediates (default).

`-nokeep`
: Delete compile/link intermediates after the run. The driver waits for their
removal before releasing the output lock and reports a cleanup failure.

Ordinary source invocations coordinate through persistent adjacent
`<stem>.crexx-driver.lock` files. The driver locks all requested output stems
in a fixed order before preprocessing or compilation, and holds the locks
through execution and `-nokeep` cleanup. This means two `crexx` processes
using the same output wait rather than loading an unfinished image. A long
running program also keeps its output lock until it finishes. The OS releases
the lock if the process exits; the lock file itself remains and must not be
removed while drivers may use that output. The coordination is between `crexx`
driver invocations; direct `rxc`, `rxas`, `rxlink`, or external writers do not
participate. The separate `-program` and `-library` build modes have their own
publication lifecycle and are outside this ordinary-output lock contract.

`-decimal`
: Use decimal arithmetic where the driver has to choose arithmetic mode.

`-l[library path]`
: Load a binary/runtime library. A value containing a directory component is
used as the exact file path; a bare packaged name remains relative to
`CREXX_HOME/bin`. This permits applications to name an approved library file
without searching runtime paths. Runtime/native library loading is separate
from the compiler's `-s` and `-i` import-discovery paths.

For native packaging, `crexx` now separates `-l` inputs into two groups:

- packaged cRexx libraries (`.rxbin` inputs such as `classlib`) are passed into `rxlink`
- plugin/static-native libraries are linked natively when a matching platform static library is available

This keeps the direct interpreter path fast while still producing compact native executables.

`-s[path]` or `--source path`
: Add an extra source import root for the `rxc` phase. This is for off-directory `.rexx` modules that should be visible to source import discovery.

`-i[path]`
: Add an extra raw binary import root for the `rxc` phase. This is for `.rxbin` imports discovered during compilation.

`--import-rxas`
: Allow the `rxc` phase to auto-import `.rxas` files from binary roots. This is off by default.

`--linkmap path`
: When using `-native`, ask `rxlink` to write a link map.

`--link-keep-source`
: When using `-native`, keep source/TRACE debug metadata in the linked intermediate instead of using the default stripped output.

`--link-keep-inline`
: When using `-native`, keep inline-body metadata in the linked intermediate. The native link strips this metadata by default because it is only needed by later compiler imports and debugging/tooling checks.

`-s`, `-i`, and `--import-rxas` control compile-time discovery. They do not
add imported source files to the build or configure VM search roots. When the
compiler selects a packaged RXBIN, its autoload hint can identify that package
for the VM to find through runtime roots. Use `-l` to supply an existing
runtime library explicitly.

Source files without an `OPTIONS` clause use the `rxc` file-type defaults:
`.rexx` defaults to Level C Classic REXX, while `.crexx` and `.crx` default to
Level G. Explicit `OPTIONS LEVELC` scripts use the normal source header and the
driver's standard runtime module set, including the Classic compatibility
runtime `rxfnsc`. Level C support is being extended in stages: supported Classic
Rexx shapes lower and run, while constructs outside the implemented slice are
rejected with an unsupported-shape diagnostic.

The driver invokes its toolchain phases through the CREXX ADDRESS command
environment using direct argv dispatch. That avoids platform shell parsing for
normal compile, assemble, link, pack, native-compile, and execute steps while
keeping verbose output readable.

## Choosing how to build a program or library

Start with `crexx a.crexx b.crexx` to compile and immediately run a program
from its listed sources. This remains useful for quick experiments, inspecting
individual module outputs, and deliberately repeating compilation during
debugging.

For repeated development of a larger application, `--program` avoids
recompiling unchanged work and produces one named linked program. `--library`
provides the same incremental build support for reusable code built separately
from its consumers. Both are available now; neither is required merely because
a program has more than one source file.

| Need | Command |
| --- | --- |
| Compile and run a program now | `crexx source.crexx` |
| Compile and run several source modules together | `crexx a.crexx b.crexx` |
| Compile sources without running the program | `crexx a.crexx b.crexx --noexec` |
| Build one maintained linked RXBIN incrementally | `crexx --program output sources...` |
| Build a native version of that linked program | `crexx --program output sources... --native` |
| Build a reusable linked library incrementally | `crexx --library output sources...` |
| Build a product with native components, generators, packaging or broad QA | CMake |

An installed Release toolchain therefore supports ordinary REXX program and
library development without requiring a CMake project:

```bash
crexx --library build/mylib source1.crexx source2.crexx --jobs auto
crexx --program build/myprogram main.crexx support.crexx --jobs auto
crexx --program build/myprogram main.crexx support.crexx --jobs auto --native
```

`--program` and `--library` are build-only modes: they do not run the output
and do not accept `--args`. After a program build, run the result separately,
for example `rxvme build/myprogram.rxbin`. The ordinary command leaves separate
module outputs; the project modes publish one linked output and keep their
member artifacts and incremental state under `<output>.crexx-build`.

All these source-based modes require the program or library's source members
to be listed explicitly. Automatic dependency tracking decides when to rebuild
those members; it does not add further sources to the linked product. Projects
that also own native code, plugins, generators, installation or extensive QA
should use CMake as their outer build system.

These modes optimize REXX bytecode by default. Use `--nooptimize` when checking
optimizer parity or diagnosing generated code. Existing `-s`, `-i`, `-l`,
`--import-rxas`, diagnostics and locale options keep their normal meanings.
Packaged RXBIN imports retain their autoload hints, so a linked program can load a
separately published dependency from an `rxvm -l` location.

The builder records a project content key under `<output>.crexx-build`.
A repeat with unchanged tools, options, sources and import candidates prints
`SKIP: project current` and does no compilation, assembly or linking. Normally
this fast path does not start `rxc`. With `--import-rxas`, the compiler's
checks still run because timestamp-only changes can select a different artifact.
`--rebuild` forces every member and the final link.

For `--program` with one source and no `--import-rxas`, the driver reuses the
complete program or recompiles and links it. The project key already covers
the source and import candidates. This avoids scanning them a second time
to create a per-member snapshot. A change confined to link inputs also
rebuilds the single member.

Libraries, multi-source programs and builds with `--import-rxas` retain
per-member keys and snapshots. Each member first checks its own source, compiler,
assembler, wrapper and compile options. If those still match, the driver calls
`rxc --check-project-dependencies` on the snapshot retained by that member's
successful compile. Only members with changed action or dependency inputs enter
`WAVE: project compile/assemble jobs=N`; current members print
`SKIP: project member current`. Here `N` is the number selected, while `--jobs`
bounds concurrent workers. The final link still includes every declared member.

An implementation edit in an independent source normally rebuilds that member.
An edit in an imported source also rebuilds its consumers, including for private
implementation changes, because cross-file optimization can inline its body.
Contract changes invalidate those consumers too. Discovery and namespace-header
changes are conservative: adding/removing a candidate, changing a previously
excluded source's namespace, or changing root precedence can invalidate more
members. Binary candidates are fingerprinted even if not ultimately loaded.
In source directories the driver checks `.crexx`, `.crx`, `.rexx` and any
other suffix used by an explicit project source, ignoring case. It also
checks every explicitly named input directly.
You can redirect progress to a file such as `build.log` beside the source
without invalidating the build.
This is safe reuse based on compiler inputs, not a promise of the smallest
possible semantic dependency graph.

The compiler owns dependency discovery; the wrapper does not parse Rexx import
syntax. Dependency snapshots are created and maintained automatically. Users do
not list implicit dependencies or edit a manifest. Missing or corrupt snapshots
force compilation when member reuse is checked. Compiler options such as
optimization, RXAS imports, diagnostics and locale participate in action keys.
Compiler environment variables are included too: `RXCP_DISABLE_EXIT` (including
an empty but present value), `RXCP_EXIT_MODULE`, `CREXX_DIAGNOSTICS`,
`CREXX_DIAGNOSTIC_LOCALE`, `CREXX_MESSAGE_PATH`, `LC_ALL`, `LC_MESSAGES` and `LANG`.
An explicit exit-module file is fingerprinted. If a custom compiler exit reads
other external inputs, keep them stable and use `--rebuild` when they change;
the builder cannot infer arbitrary file or environment reads by custom code.
Changes to the compiler/assembler/wrapper rebuild members; linker-only changes
require relinking. The builder fingerprints candidates from implicit installed
binary roots as well as explicitly configured roots. CMake remains useful for
generated sources, provider builds and native packaging; it invokes this same
supported driver route.

Each member writes only in its private action directory. The link writes a
private RXBIN and renames it over the public output only after success. A
compiler, assembler or linker failure therefore leaves the last published
library/program intact. A change in content inputs during the compile wave
also aborts publication and invalidates its member stamps. RXAS-enabled waves
recheck compiler dependency snapshots before publishing to catch timestamp-only
selection changes too; retry once inputs are stable.

## Level L grammars in a project

A `.crexx` file beginning with `options levell` describes a language. The short
suffix `.rxl` selects Level L and permits the OPTIONS line to be omitted.
Existing `.levell` sources remain supported. Namespace declarations name the
language module imported by your application.

```sh
crexx --program build/reader reader.crexx settings.rxl
```

The driver generates the grammar module before compiling the reader, then
links the module and the Level L runtime into the program. File order does not
matter. A separate library build is optional:

```sh
crexx --library build/languages/settings settings.rxl
crexx --program build/reader reader.crexx -i build/languages -l build/languages/settings
```

An ordinary `crexx reader.crexx settings.rxl --args input.txt` builds and runs;
a grammar-only invocation builds a reusable library beside its source.
Generated grammar members have separate private output names, so a grammar
and its consumer can both be named `calculator` with different suffixes.
Duplicate output member names within the same kind are diagnosed.
Grammar errors stop the build and preserve the previous published output.
Generator, grammar and runtime identities participate in incremental rebuilds.
See the [Level L user guide](../../../langtools/doc/user-guide.md) for a complete
settings reader and calculator.

## Examples

### Just run it

The simplest way to run a cRexx program is to specify its source files as input
to `crexx`. It compiles and assembles each listed file, then runs their bytecode
together through `rxvme`, which includes the shipped bytecode libraries.
Separately built application libraries must be supplied explicitly or be
discoverable through packaged-library autoload.

```rexx <!--crexx-1.crexx-->
options levelb
import rxfnsb

say 'hello crexx!'
say 'today''s date is:' date()
```

We will run that with:

```bash
crexx hello
```

<!--splice--crexx crexx-1.crexx-->

### Make an executable module

cRexx can make a native executable from a Rexx program. For this, the `rxlink` utility will be called, to arrange the modules into an `.rxbin` library, while insuring that there is no duplication of resources. This `.rxbin` will be processed by the `rxcpack` program, after which the `gcc` or `clang` compilers and the os linkage editor will do their work.

The interesting part here is that all this is accomplished by the `--native` option on the cRexx utility. When we take the previous program and compile it with:

```bash
crexx hello --native
```

then we will have a `hello` program (`hello.exe` on windows) which can be executed by specifying its name in the shell, or even by double clicking it in the File Explorer, Finder or equivalent OS GUI interface. This program can be executed on machines without a cRexx installation.

### Compile and run a program with commandline arguments

When using the cRexx compiler driver, commandline arguments as input to the program can be specified with the `--args` option; *this option needs to be the last option on the cRexx command*, because everything that follows will be sent to the program as a string array (`.string[]`) in the execution phase.

Let's say we have called this program *hello2.crexx*:

```rexx <!--hello2.crexx-->
main: procedure
   arg sources=.string[]
   loop i=1 to sources.0
     say sources.i
   end
```

If we execute the above program with the commandline:

```bash <!--callargs.sh-->
crexx hello2 --args one two three
```

We will see the following output:

<!--splice--crexx hello2.crexx -args one two three-->


## Verbosity

With the default verbosity level the tools behaves in the standard unix way where a lack of messages indicates success. This level can be increased gradually to a full explanation of everything that is done. The default is `--verbose0`, which gives no indication of what happened unless something went wrong. This is the way to run known-good programs without any overhead.

All verbosity level examples run the following short script:

```rexx <!--hello.crexx-->
options levelb
import rxfnsb
say 'hello rexx!'
say 'today it''s' date('w')
'echo 42'
```

## `--verbose1`

With `--verbose1`, the driver tells in a condensed way what it did and how it went. When the return codes from the `rxc` and `rxas` are 0, these are displayed with an 'OK' between square brackets.

<!--splice--crexx hello --verbose1 --nocolor -->

When everything works out well, it issues some reassuring messages about the compiler and the assembler running successfully and skips the starting of the runtime engine, because the output of the program follows these messages. When errors occur, these are signalled as in the `-verbose0` setting, with some extra indication in which phase of compilation, link and/or executing the problem took place.

## `--verbose2`

With the `--verbose2` setting, there is more tourist information.

<!--splice--crexx hello --verbose2 --nocolor -->

It starts by identifying the exact release of the crexx version. After this, a number of paths are shown:

| Name | Meaning  |
|------|----------|
| relpath | The path where the cRexx system is installed|
| lpath   | The path from which executables and libraries are found |
| s roots | additional sourcefile lookup locations |
| i roots | additional binary (.rxbin) lookup locations |

Source-level defaults are owned by `rxc`, so the driver does not insert
language or import flags for headerless files. The verbose output shows the
exact `rxc` command and the source extension passed to the compiler.

With this verbosity level, the exact invocations of the tools in the toolchain are documented, including the complete paths and arguments. Also, the invocation of the runtime engine, with all libraries explicity named - and this includes the libraries that are not used. With native compiles, the `rxlink` tool will extract the used code from these libraries into the executable. It also shows the `-a` flag as a last option, even if this is unused.

## `--verbose3`

In verbosity level 3, the output level is on par with traditional IBM compiler output, with a complete summary of used and unused compiler options.

<!--splice--crexx hello --verbose3 --nocolor -->

## `--verbose4`

Verbosity level 4 is for the moment the most verbose level of tool output. In this level, the complete Rexx input source is expanded (when it is produced by the `rxpp` preprocessor), and all generated assembler output is visible and available for inspection and debugging, as well as the set of generated import statements for runtime linking.  It is advisable to page this output through a `less`-like processor.

<!--splice--crexx hello --verbose4 --nocolor -->

## `--verbose[2-4]` with native compilation

When the program is compiled and linked to a native executable, no execution of this program follows. Instead the arguments to the `rxpack` object packager and the linkage editor `rxlink` and their results are included.

Also, the complete command line to the c-compiler and its linkage editor step is documented here, and can be copied into private building tools or scripts. Here the use of static import libraries for the native executables can be seen.


In the following chapters, these tools are documented in detail.
