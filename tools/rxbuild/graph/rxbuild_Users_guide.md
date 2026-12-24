# Using `rxbuild` graph builds

This short guide shows how to run a graph build, select a target, and describe
a simple build. For new, small hand-written plans, use the compact `steps`
format shown below. The original graph syntax remains fully supported and is
appropriate for complex composition or detailed graph declarations. Both
formats use the same scheduler and actions. For the complete syntax and
action reference, see [`GRAPH_BUILD.md`](tools/rxbuild/graph/GRAPH_BUILD.md).

## 1. Run a graph build

Open PowerShell at the cREXX repository root. If the graph runner has not been built yet:

```powershell
cmake --build cmake-build-release --target rxbuild --parallel 1
```

Run a supplied graph:

```powershell
& .\cmake-build-release\bin\rxbuild.exe tools\rxbuild\graph\example.graph.build
```

The graph's default target is built when you omit the target name. You can also run a graph through `crexx.exe`:

```powershell
& .\cmake-build-release\bin\crexx.exe tools\rxbuild\graph\example.graph.build
```

The graph runner reports which targets it built and which were already up to date. Run it again after a successful build to see incremental rebuilding in action.

## 1a. Preferred: use the compact Steps format

For a short hand-written plan, put `#!rxbuild steps` on the first line.  Steps
use the Rexx-style header `name: STEP`:

```text
#!rxbuild steps
BUILD_DIR = ".crexx-build/steps"

compile: STEP
  COMPILE PROGRAM "tools/rxbuild/build_demo.crexx"
  OUTPUT "build_demo.rxbin"

run: STEP
  INPUT compile.OUTPUT
  COMMAND "${BIN}\\rxvm.exe"
  ARGS -l . *.INPUT
  EXPECT_RC 0
  STAMP

DEFAULT run
```

When `STAMP` has no `OUTPUT`, `rxbuild` uses `<step-name>.stamp` below
`BUILD_DIR`; an explicit `OUTPUT` wins.  Step references are case-insensitive,
so `compile.output`, `compile.OUTPUT`, `*.input` and `*.OUTPUT` are equivalent
forms.  Bare `input`/`output` and quoted `"*.input"`/`"*.output"` are literal
arguments.  The legacy `STEP run:` header is rejected; use `run: STEP`.

The complete example is
[`tools/rxbuild/graph/steps.example.graph.build`](steps.example.graph.build).
Run it from the repository root with:

```powershell
& .\cmake-build-release\bin\rxbuild.exe tools\rxbuild\graph\steps.example.graph.build
```

See [`GRAPH_BUILD.md`](GRAPH_BUILD.md#compact-steps-plans) for the full syntax.

## 2. Describe a simple build

A graph plan declares **rules**, which describe actions, and **build targets**, which connect actions to inputs and outputs:

```text
SOURCE = "src/hello.crexx";
OUTPUT = "build/hello.rxbin";

RULE compile_program
  ACTION = "COMPILE PROGRAM"
END RULE;

BUILD "${OUTPUT}"
  BUILD_NAME = hello
  RULE = compile_program
  INPUT = "${SOURCE}"
END BUILD;

DEFAULT_BUILD = hello;
```

Save this as `hello.graph.build`. Run it with:

```powershell
& .\cmake-build-release\bin\rxbuild.exe hello.graph.build
```

If a target depends on another target, declare that relationship with `DEPENDS_ON_BUILD` and its logical `BUILD_NAME`. Use `DEPENDS_ON` for a physical file dependency. `rxbuild` builds dependencies before the target that needs them.

## 3. Build a group of discovered sources

For a source tree, `FILES IN` creates a deterministic file list and `BUILD_GROUP` expands it into one target per source plus an aggregate target:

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

Recursive groups retain source-relative subdirectories beneath `OUTPUT_DIR`. You can use repeatable `PATTERN` entries instead of `EXTENSION` to select filenames, and repeatable `EXCLUDE_PATTERN` entries to omit matches. Patterns are expanded by `rxbuild`, not by the shell. Output paths must be unique. The source manifest participates in incremental state, so adding or removing a source invalidates consumers; outputs for removed sources are left in place.

Groups can also compile RXPP sources with `COMPILE RXPP`, or preprocess and compile them with `COMPILE RXPP PROGRAM`. Use `DEPENDS_ON_BUILD` when one group must complete before another.

## 4. Select targets and inspect a build

Pass a target name after the graph file to build only that target and its dependency closure:

```powershell
& .\cmake-build-release\bin\rxbuild.exe tools\rxbuild\graph\example.graph.build hello
```

Useful options include:

- `--verbose` shows resolved inputs, outputs, dependencies and action state.
- `--dry-run --verbose` validates and traverses the selected graph without running actions.
- `--explain` reports why targets are rebuilt or considered up to date.
- `--list-targets` lists targets; `--show-graph <target>` displays a target's prerequisites.
- `--jobs N` sets the worker limit. Independent targets can run in parallel while dependency order is preserved; use `--jobs 1` for serial execution.
- `--toolchain-dir <directory>` selects the cREXX tool directory explicitly.

The root graph can set defaults such as `VERBOSE`, `DRY_RUN`, `EXPLAIN`, `JOBS`, `FORCE`, and `TOOLCHAIN_DIR`. Command-line options take precedence.

## 5. More advanced plans

Graph files can compose other graph files with `INCLUDE_GRAPH`; aliases let you refer to included targets with qualified logical names. In addition to cREXX compile actions, `COMMAND` can launch an external executable directly. Repeated `ARGUMENT` attributes form its argument vector; shell syntax, pipes, and wildcard expansion are not performed.

For these features, all supported actions, and exact option behavior, consult [`GRAPH_BUILD.md`](tools/rxbuild/graph/GRAPH_BUILD.md). Legacy `.build` plans use `rxbuild-legacy` and are not graph plans.
