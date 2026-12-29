# Graph build reference

Graph plans are the canonical input for `rxbuild`. Existing `.build` plans
continue to use the separately named `rxbuild-legacy` compatibility command
until they are migrated.

The cREXX toolchain also supports graph plans directly. When `crexx.exe` is
given a `.graph.build` file, it dispatches the request to the canonical
`rxbuild` executable and forwards the optional target and other runner
arguments. This makes graph plans usable as normal cREXX toolchain inputs.

## Run a graph build

From the repository root:

```powershell
.\cmake-build-release\bin\rxbuild.exe tools\rxbuild\graph\example.graph.build
```

Use `--verbose` (or `-v`) to inspect resolved paths and action state:

```powershell
.\cmake-build-release\bin\rxbuild.exe --verbose `
  examples\php\setup.graph.build run-php-string
```

Verbose output reports the action, target, input, output, dependencies,
working directory, arguments, and whether the target is being built or is
already up to date. The option may appear before or after the graph path.

The root graph may provide execution-policy defaults for a composed build:

```text
VERBOSE = "true";
DRY_RUN = "true";
EXPLAIN = "true";
JOBS = "4";
FORCE = "false";
CLEAN = "false";
REBUILD = "false";
TOOLCHAIN_DIR = "cmake-build-release/bin";
```

These settings apply to the root and all included graphs. Definitions with
these names inside included graphs are ignored. Command-line settings take
precedence; use `--no-dry-run` or `--execute` to override a root dry-run policy,
`--no-explain` to suppress root explanation output. `JOBS = N` sets the root
parallel worker limit; included-graph `JOBS` assignments are ignored, and
`--jobs N` takes precedence over the root setting. `FORCE = "true"` marks
ordinary build targets stale even when their outputs and state are current;
it applies only when declared in the root graph and still respects dry-run.

`CLEAN = "true"` removes the selected target closure's generated outputs,
state files, and interruption markers before executing it; it is equivalent to
passing `--clean` at the command line.
`REBUILD = "true"` performs that cleanup and then rebuilds the selected
closure; it is equivalent to `--rebuild` and does not alter `FORCE` semantics.

Use `--dry-run` (or `-n`) to validate and traverse the selected dependency
closure without executing actions or creating outputs:

```powershell
.\cmake-build-release\bin\rxbuild.exe --dry-run --verbose `
  tools\rxbuild\graph\composed\main.graph.build
```

A preview checks syntax, variables, rules, dependencies, inputs and target
selection. It leaves directories, outputs and saved state untouched. A
stale target reports `would build`. A `RUN` action reports `would run`.
The preview includes consumers that may need work because a prerequisite
will run. An input can be absent when a planned prerequisite will produce
it. A missing source with no such producer is still an error. During
execution the reader can compare the new output with the previous one
and skip a consumer when the bytes are identical. Some checks require
the action to run.

Use `--clean` to remove generated outputs, incremental state files, and
interrupted-action markers for the selected target and its dependency closure.
Inputs and source files are never removed. Use `--rebuild` to perform the same
target-scoped cleanup and then execute the build unconditionally. These options
cannot be combined with `--dry-run`.
Use `--no-clean` or `--no-rebuild` to override a root graph policy.

```powershell
.\cmake-build-release\bin\rxbuild.exe --clean `
  tools\rxbuild\graph\groups\groups.graph.build programs
.\cmake-build-release\bin\rxbuild.exe --rebuild --verbose `
  tools\rxbuild\graph\groups\groups.graph.build programs
```

Use `--dump-graph` to print the complete resolved graph after all includes and
variable substitutions have been processed. Each target is shown with its
source graph, local logical name, output and resolved dependency mapping. The
log also prints rules, defaults and run attributes, then exits without
executing a build action:

```powershell
.\cmake-build-release\bin\rxbuild.exe --dump-graph `
  tools\rxbuild\graph\composed\main.graph.build
```

Use `--dump-graph=json` instead for machine-readable output. The JSON object
contains `rules`, `targets`, `defaults`, and `default_builds`; target records
include outputs, source scopes, inputs, physical and logical dependencies,
working directories, arguments, standard input, and runtime arguments.

Use `--explain` (or `-why`) to report the freshness decision for every target
visited by the selected build. Look for a missing output, an interrupted
action, changed content or settings, or `up to date`.

For a query, put the plan before the requested target, for example
`rxbuild tools/rxbuild/graph/composed/main.graph.build --show-dependencies main_program`.
The graph can be queried without running actions. `--list-targets` prints
resolved outputs with their logical names and source graphs;
`--show-dependencies <target>` prints transitive prerequisites; and
`--reverse-dependencies <target>` prints the transitive consumers. The
`--show-graph <target>` form renders a semi-graphic prerequisite tree including
source inputs. These commands validate the complete graph first and use normal
qualified or unqualified target selection.
The display contains only the selected target and its reachable dependency
closure; a valid but unreferenced group is not shown.

After a successful build the reader saves a SHA-256 fingerprint beside
the primary output in `<output>.rxbuild-state`. This applies to all
actions except `RUN`. The fingerprint covers the declared inputs,
dependency outputs, primary and additional outputs, action settings and
tools used by the action. Replacing a tool in place or editing a file
and restoring its timestamp can trigger a rebuild. Touching a file
without changing its contents leaves an otherwise current target alone.

For a `COMMAND`, the reader resolves the executable using the action's
`WORK_DIR` and effective `PATH`. On Unix it skips non-executable files.
Declare any other files the command reads as inputs or dependencies.
The reader cannot discover files that a separate program opens internally.

Tool lookup normally uses the runtime load path. For reproducible builds, pass
`--toolchain-dir <directory>` to select the directory containing `crexx`,
`rxpp`, `rxvm`, `rxc`, and `rxas` explicitly. The directory is resolved using
the host filesystem rules, executable suffixes are selected by the host, and
the resulting executable paths are passed as argument-array entries rather than
through a shell. Verbose and dry-run builds report the selected toolchain root.

Child-process environment can be controlled with repeatable
`--env NAME=VALUE` and `--unset-env NAME` options. The overrides are applied
through the platform-neutral cREXX process environment before each direct
argv launch and restored afterward, while the parent process environment is
left unchanged.
Toolchain paths and environment settings participate in incremental state; the
state stores hashes of environment values, not their clear-text contents.

Human-readable and JSON graph dumps include the resolved toolchain directory
and the names of environment overrides/removals. Values are intentionally
omitted from diagnostics and JSON output.

An `.in-progress` marker is published beside the state file before an action
starts and removed only after outputs and state have been published. A stale
marker therefore forces recovery on the next invocation.

Semantic diagnostics are prefixed with the graph file that owns the invalid
declaration. Syntax diagnostics include line and column information, while
include-cycle diagnostics print the complete include stack.

An explicit target may be supplied as the second argument:

```powershell
.\cmake-build-release\bin\rxbuild.exe tools\rxbuild\graph\example.graph.build .crexx-build/graph/grammar.rxbin
```

The same graph plan can be invoked through `crexx.exe`:

```powershell
.\cmake-build-release\bin\crexx.exe tools\rxbuild\graph\example.graph.build
.\cmake-build-release\bin\crexx.exe examples\php\setup.graph.build run-php-string
```

## Source-discovered build groups

The graph reader can discover source files and expand them into ordinary
program compilation targets. Discovery is deterministic and, with
`RECURSIVE`, preserves each source's path relative to the selected directory:

```text
SOURCES = FILES IN "src"
          RECURSIVE
          EXTENSION ".crexx";

RULE compile_program
  ACTION = "COMPILE PROGRAM"
END RULE;

BUILD_GROUP "programs"
  RULE = compile_program
  SOURCES = SOURCES
  OUTPUT_DIR = "build"
END BUILD_GROUP;

DEFAULT_BUILD = programs;
```

`PATTERN` may be used instead of `EXTENSION` for wildcard selection. Patterns
are repeatable and are OR-matched against each discovered filename:

```text
SOURCES = FILES IN "src"
          RECURSIVE
          PATTERN "ABC*.crexx"
          PATTERN "DEF*.crexx";
```

`*` matches any sequence and `?` matches one character. `EXTENSION` and
`PATTERN` are alternatives; specifying both is an error.

Use repeatable `EXCLUDE_PATTERN` attributes with either selection form to
remove matching filenames after inclusion. Each exclusion is OR-matched, so
a file matching any exclusion is omitted. `EXCLUDE` is accepted as a
backward-compatible shorthand:

```text
SOURCES = FILES IN "src"
          RECURSIVE
          PATTERN "*.crexx"
          EXCLUDE_PATTERN "*.generated.crexx"
          EXCLUDE "test_*.crexx";
```

Exclusions are applied after inclusion and match the discovered filename,
including its relative subdirectory path when `RECURSIVE` is used.

The group expands to one `COMPILE PROGRAM` target per matching source and one
virtual aggregate target. The aggregate has no output file; selecting it
selects its member closure. The discovered manifest is sorted and included in
incremental fingerprints, so source additions and removals invalidate group
consumers. Existing output files are not deleted when a source disappears.
Build groups support `COMPILE PROGRAM`, `COMPILE RXPP`, composite
`COMPILE RXPP PROGRAM`, and `COMMAND` rules. A `COMMAND` group invokes the
declared tool once per discovered source, with `${input}` and `${output}`
available in its arguments. For RXPP groups, `.rxpp` sources become `.crexx`
outputs while retaining their relative directories. The composite action then
passes that generated source to the normal program compiler and publishes the
`.rxbin` as the group target output. The maintained example contains both
groups; select the RXPP aggregate explicitly with `preprocessed`.

A group may order itself after another virtual group with
`DEPENDS_ON_BUILD`. This is useful when one group prepares persistent generated
sources for another group; it establishes build order without making the
generated files part of the consuming group's handwritten source set.

For legacy compatibility, a file ending in `.build` is dispatched by
`crexx.exe` to `rxbuild-legacy` instead:

```powershell
.\cmake-build-release\bin\crexx.exe examples\php\setup.build
```

## Supported syntax

Assignments define string variables. Assignments require a semicolon:

```text
BUILD_DIR = ".crexx-build/graph";
SOURCE = "tools/rxbuild/build_demo.crexx";
```

Variables can be referenced inside quoted values with `${NAME}`.

A rule has a typed action, optional description, and optional scheduler
resource:

```text
RULE compile_program
  ACTION = "COMPILE PROGRAM"
  DESCRIPTION = "PROGRAM $out"
  RESOURCE = "compiler-project"
END RULE;
```

Targets using the same non-empty resource are not placed in the same parallel
wave. `COMPILE PROGRAM` has the default resource `compiler-project` even when
the attribute is omitted, because the compiler uses shared project state.

A build declaration names one output target and gives it a rule, input, and
optional target dependencies:

```text
BUILD "${BUILD_DIR}/reader.rxbin"
  RULE = compile_program
  INPUT = "${SOURCE}"
  DEPENDS_ON = "${BUILD_DIR}/grammar.rxbin"
END BUILD;
```

The default target is selected when no target argument is supplied:

```text
DEFAULT "${BUILD_DIR}/reader.rxbin";
```

Builds may also have a logical name. Logical dependencies refer to
`BUILD_NAME` values, while `DEPENDS_ON` continues to refer to physical paths:

```text
BUILD "${BUILD_DIR}/grammar.rxbin"
  BUILD_NAME = grammar
  RULE = compile_program
  INPUT = "${SOURCE}"
END BUILD;

BUILD "${BUILD_DIR}/reader.rxbin"
  BUILD_NAME = reader
  RULE = compile_program
  INPUT = "${SOURCE}"
  DEPENDS_ON_BUILD = grammar
END BUILD;

DEFAULT_BUILD = reader;
```

Logical names are local to their graph file. When graphs are composed, an
unqualified logical reference is accepted when exactly one included graph
defines that name; ambiguous names are diagnosed. The command line accepts
either a logical name or a physical output path:

```powershell
.\cmake-build-release\bin\rxbuild.exe tools\rxbuild\graph\example.graph.build .crexx-build/graph/reader.rxbin
```

`DEPENDS_ON` and `DEPENDS_ON_BUILD` may both occur in one declaration. They
are resolved in separate namespaces, and duplicate dependencies are rejected
after resolution. A graph must not define both `DEFAULT` and `DEFAULT_BUILD`.

The `BUILD` path is the primary output and target identity. Repeatable
`OUTPUT = "path"` attributes declare secondary outputs. All declared outputs
participate in freshness checks, must be globally unique, and must exist after
the action completes.

Graph plans support nested block comments and `--` line comments. A line
comment may follow functional syntax and ends at the physical newline:

```text
-- full-line comment
VERBOSE = "true"; -- trailing comment
```

## Composing graph plans

Graph plans may include other graph plans:

```text
INCLUDE_GRAPH "ui/ispf.graph.build"
INCLUDE_GRAPH "ui/text-inspector.graph.build"
```

An included graph may be given an explicit namespace:

```text
INCLUDE_GRAPH "languages/php.graph.build" AS php
INCLUDE_GRAPH "languages/fortran_iv.graph.build" AS fortran_iv
DEPENDS_ON_BUILD = php.reader
DEPENDS_ON_BUILD = fortran_iv.reader
```

The alias qualifies logical target references and allows multiple included
graphs to use the same local `BUILD_NAME`. Qualified names are also accepted
when selecting a target on the command line, for example:

```powershell
.\cmake-build-release\bin\rxbuild.exe plan.graph.build php.reader
```

Include paths are resolved relative to the graph containing the statement.
Includes may be nested; a graph is loaded only once per invocation and include
cycles are rejected. Variables and logical build names are evaluated in the
local graph context. Physical output paths remain global and must not collide.
Duplicate graph aliases are rejected.
Defaults from included graphs are not selected; the top-level graph supplies
the effective default target.

An unqualified `DEPENDS_ON_BUILD` or command-line logical target is resolved
against the local graph first and then across included graphs. It must resolve
to exactly one target. Names that occur in several graph contexts are reported
as ambiguous in this phase.

Native packaging and execution are separate typed actions:

```text
RULE create_exe
  ACTION = "CREATE EXE"
END RULE;

RULE run_program
  ACTION = "RUN"
END RULE;

BUILD "${BUILD_DIR}/demo"
  RULE = create_exe
  INPUT = "tools/rxbuild/build_demo.crexx"
END BUILD;

BUILD "run-demo"
  RULE = run_program
  INPUT = "${BUILD_DIR}/demo.rxbin"
  DEPENDS_ON = "${BUILD_DIR}/demo.rxbin"
  WORK_DIR = "."
  ARGUMENT = "-a" "tools/rxbuild/graph/example.graph.build"
  RUNTIME_ARGUMENT = "tools/rxbuild/graph/README.md"
  STDIN = ""
END BUILD;
```

`CREATE EXE` stages the source before invoking `crexx --native`, leaving
the source directory untouched. The reader preserves execute permission
when it installs the result. A Unix executable that has lost that
permission needs a rebuild. `RUN` is a logical target. Its
input must be an existing RXBIN, and it executes whenever selected. `RUN`
also accepts optional `WORK_DIR`, two-value `ARGUMENT`, repeatable
`RUNTIME_ARGUMENT`, and `STDIN`
attributes, matching the current PHP `setup.build` run parameters.

In `actions.graph.build`, `run-demo` is intentionally a phony/run-only target:
its name identifies the action and `RUN` is not expected to create a file at
that path. `INPUT` names the RXBIN consumed by the VM. `DEPENDS_ON` is the
dependency edge that makes the same RXBIN target or file get checked and built
before the run action. Using the same path for both is therefore deliberate.

`RUN` targets are always executed when selected; they are not made up to date
by the presence of a file named after the target. `ARGUMENT = "name" "value"`
supplies one VM option/value pair before runtime arguments. Each repeatable
`RUNTIME_ARGUMENT = "path"` is appended as an additional argument after the
program path. Values beginning with `-` are passed through as literal runtime
options; other values are resolved relative to the project root.

The output of a `RUN` target is grouped in the build log. The runner prints
`RXBUILD PROGRAM STDOUT:` before captured standard output and
`RXBUILD PROGRAM STDERR:` before captured error output. Each line is indented
so program output can be distinguished from `RXBUILD` status messages without
changing the program's text.

## Current behavior

- Dependencies are visited before their dependent target.
- A build target needs work when an output or saved state is missing,
  a previous action was interrupted, the fingerprint changes or the
  user explicitly requests a rebuild. A current target reports `up to date`.
- `--dry-run` performs graph-level validation and traverses the selected
  dependency closure without executing actions or writing outputs; some
  action-specific execution checks are deferred.
- The reader reports duplicate targets, unknown rules/targets, dependency
  cycles, missing defaults, duplicate logical names, duplicate dependency
  references, unknown logical dependencies, ambiguous defaults, and variable
  errors before executing the selected graph.
- Supported rule actions are `COMPILE PROGRAM`, `COMPILE RXPP`,
  `COMPILE RXPP PROGRAM`, `COMPILE GRAMMAR`, `COMPILE READER`,
  `COMPILE APPLICATION`, `CREATE EXE`, `RUN`, and `COMMAND`.
- `COMMAND` launches a directly named executable through the platform-neutral
  cREXX process environment. A missing executable name is a graph error
  (exit code 4), including in parallel group members. RXBUILD checks the
  name before starting a process. Repeatable single-value `ARGUMENT` attributes
  form its argument vector; no shell parsing, wildcard expansion, pipes, or
  redirection are performed. The `BUILD` path is the primary declared output;
  repeatable `OUTPUT` attributes may declare additional outputs. `WORK_DIR`
  temporarily changes the command's logical working directory, and verbose
  output reports the resolved executable, arguments, and working directory.
  Successful command stdout and stderr are grouped in the build log between
  `>> COMMAND STDOUT`/`>> END COMMAND STDOUT` and corresponding stderr markers.
- Each action requires exactly one `INPUT`. The compile actions produce the
  declared `.rxbin` output through the existing cREXX toolchain. `COMPILE
  READER` requires one grammar dependency. `COMPILE APPLICATION` requires
  grammar then reader dependencies; additional dependencies are built first
  and make their outputs available on the import path.
- `CREATE EXE` takes one CREXX source input and creates the declared native
  executable target. The source is copied to a private staging directory
  before invoking `crexx --native`.
- `RUN` takes one RXBIN input and executes it with `rxtvm`. Its target name is
  a logical graph name and does not need to be a file; `RUN` executes whenever
  the target is selected. Optional `WORK_DIR`, `ARGUMENT = "name" "value"`,
  repeated `RUNTIME_ARGUMENT = "path"`, and `STDIN` attributes are passed to
  the VM. Runtime arguments are appended after the program and resolved
  relative to the project root.
- The graph file is parsed by the separate `graph.levell` grammar compiled
  into the packaged graph reader.
- `BUILD_NAME` is an optional logical alias for a physical output target.
  `DEPENDS_ON_BUILD` and `DEFAULT_BUILD` use those aliases; physical output
  paths identify the artifacts and their saved state.

## Preferred entry point: compact `steps` plans

The compact `steps` format is the recommended starting point for new,
small hand-written plans. It is not a separate build engine: it is translated
to the same graph representation and uses the same validation, scheduler and
actions as the original graph syntax. Use the original syntax when a plan
needs complex composition, reusable rules or detailed graph declarations.

For small, hand-written plans an optional line-oriented spelling is available.
It is selected only by the first-line marker `#!rxbuild steps`; ordinary graph
files continue to use the syntax above.  The compact reader lowers the plan to
the same rules and targets, so scheduling, fingerprints, parallelism and
diagnostics remain those of the normal graph reader.

```text
#!rxbuild steps
BUILD_DIR = ".crexx-build/example"
BIN = "cmake-build-release/bin"
FORCE = true

compile: STEP
    COMPILE PROGRAM "examples/hello.crexx"
    OUTPUT "hello.rxbin"

run: STEP
    INPUT compile.output
    OUTPUT "run.stamp"
    COMMAND "${BIN}/rxvm.exe"
    ARGS *.input -a
    EXPECT_RC 0
    STAMP

DEFAULT run
```

`BUILD_DIR` prefixes relative outputs.  Variables are expanded as `${NAME}`.
Each `STEP` has one action (`COMPILE PROGRAM`, `COMPILE GRAMMAR`, or
`COMMAND`) and one `OUTPUT`.  `INPUT`, `COMMAND` and `ARGS` may use
`*.input`, `*.output`, or `step.output`; an output reference also creates a
scheduler edge.  The bare words `input` and `output` are ordinary process
arguments.  Quoted `"*.input"` and `"*.output"` are also ordinary literal
arguments.  The field name after the dot is case-insensitive: `step.output`,
`step.OUTPUT` and `step.OutPut` are equivalent, as are `*.input` and
`*.INPUT`.  Only the supported fields `input` and `output` are recognized;
`step.input` is not a valid output reference.
`AFTER name` is an explicit logical dependency.  Quoted values remain one
argument, including paths containing spaces.  `FORCE = true` is equivalent to
the existing root force policy.

`EXPECT_RC n` makes a command successful only when its exact process status is
`n`.  `STAMP` creates the declared output after that successful command; it is
useful for phony run steps whose command does not create a file.  If a STAMP
step has no `OUTPUT`, its default output is `<step-name>.stamp` below
`BUILD_DIR`; an explicit `OUTPUT` always takes precedence.  The compact
form currently has no shell expansion or implicit command templates.  An
unknown `#!rxbuild` marker is rejected rather than being interpreted as an old
graph.

On Windows, run [the Steps example](steps.example.graph.build) from
the repository root after building the Release tools.

```powershell
& .\cmake-build-release\bin\rxbuild.exe tools\rxbuild\graph\steps.example.graph.build
```

The plan compiles `tools/rxbuild/build_demo.crexx` and runs the resulting
image with `rxvm.exe`. A successful run creates
`.crexx-build/rxbuild-steps-example/run.stamp`.

## Not supported yet

The graph language does not support generic command templates, dynamic
dependencies, or arbitrary compiler dependency selection. Multiple outputs,
source-discovered build groups, and bounded parallel execution of independent
dependency waves are supported.

## PHP example

The default target runs the functions and string samples. Select
`run-php-numeric` to include the numeric sample or `run-php-migration` to
build and run all four, in dependency order.

```text
rxbuild examples/php/setup.graph.build
rxbuild examples/php/setup.graph.build run-php-migration
```

## Build and test

Build the separate command with the repository's configured toolchain:

```powershell
cmake --build cmake-build-release --target rxbuild rxbuild_legacy crexx rxvm --parallel 10
```

Run the graph and compatibility checks after preparing the tools.

```powershell
ctest --test-dir cmake-build-release --parallel 1 --output-on-failure --no-tests=error -R "^rxbuild_"
```

The current [CTest registration](../CMakeLists.txt) uses Node.js for
the [graph harness](tests/check-graph-build.cjs) during the Rexx migration.
Running the built `rxbuild` command itself needs no Node.js. A plan can
still require external tools for the actions it declares.

After a normal build, the root invocation prints a summary such as:

```text
RXBUILD SUMMARY
  targets=6
  built=2
  up-to-date=4
```

Only the root invocation prints a summary. With `DRY_RUN` or `--dry-run`,
use `--explain` to inspect each decision. The preview counts each action
once, even when several groups share it. Group names add no work.
For example, a plan that builds a program and runs it reports
`would build=1` and `would run=1` on a fresh checkout. Once the program
is current, the same preview reports `would build=0` and `would run=1`.
Both previews report `built=0`.

## Future planned work

Remaining Phase 9 work covers a sealed or allow-listed environment policy,
graph-file toolchain/environment declarations, tool/version validation, and
Windows/Linux/macOS qualification. Cooperative cancellation is implemented for
parallel waves; forced external process-tree termination remains platform
specific. Resource names provide serialized resource groups; CPU and memory
capacity accounting remains future work.
