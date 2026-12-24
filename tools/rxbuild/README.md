# Building from a plan

Use `crexx` to run a plan with the installed tools. It chooses the reader
from the filename. Both commands are also available directly in `bin/`.

| Input | Command | When to use it |
| --- | --- | --- |
| `.graph.build` | `rxbuild` | New plans with named targets, dependencies and incremental builds. Start with [Steps](graph/GRAPH_BUILD.md#preferred-entry-point-compact-steps-plans) for a small plan. |
| `.build` | `rxbuild-legacy` | Existing [sequential plans](../../docs/rxbuild.md) for language examples. |

After building the product, put its `bin` directory on `PATH` and run the
following commands from the repository root.

```sh
crexx tools/rxbuild/graph/example.graph.build
rxbuild tools/rxbuild/graph/example.graph.build --dry-run --explain
rxbuild tools/rxbuild/graph/example.graph.build --explain
rxbuild tools/rxbuild/graph/example.graph.build --show-graph .crexx-build/graph/reader.rxbin
```

The first command creates two images in `.crexx-build/graph`. On a clean
checkout expect `built=2`. With unchanged inputs and tools, the preview
should report `would build=0` and the next build should report `built=0`.
The last command shows the prerequisite tree without building.
Put the plan before the requested output. See the [graph guide](graph/README.md)
for target selection, parallel jobs and scoped cleanup.

To rebuild just the prerequisite in this example and check the next
decision, run

```sh
rxbuild tools/rxbuild/graph/example.graph.build --rebuild .crexx-build/graph/grammar.rxbin
rxbuild tools/rxbuild/graph/example.graph.build --dry-run --explain
```

If the regenerated image is identical and the other inputs are unchanged,
the preview should still report `would build=0`.

## Sequential Level L example

This example demonstrates a small build-plan language described by
[`grammar/build.levell`](grammar/build.levell).

The user-oriented quick guide is in [RXBUILD.md](RXBUILD.md).

The complete lifecycle is documented in
[`docs/ai-context/RXBUILD_BUILD_PROCESS.md`](../../docs/ai-context/RXBUILD_BUILD_PROCESS.md).

The CMake build packages [`build_reader.crexx`](build_reader.crexx) as
`rxbuild-legacy`. It loads the generated `rxbuildgrammar` module,
reads one `.build` file, reports parser diagnostics, prints each recognized
top-level operation, and performs the declared grammar compilation, reader
compilation, and program execution. The `.build` file is a runtime input, not
an `.rxpp` wrapper.

[`example.build`](example.build) exercises `COMPILE GRAMMAR`, `COMPILE READER`,
and `RUN`, including their supported attributes. The final `RUN` invokes the
small generated demo program in [`build_demo.crexx`](build_demo.crexx).
[`simple.build`](simple.build) additionally demonstrates `COMPILE PROGRAM`,
which creates the program it later runs.
It also demonstrates string variables and `${NAME}` substitution.

[`selection.build`](selection.build) demonstrates directory selection and
iteration. `FILES IN ... EXTENSION ... BASENAMES` returns sorted
extensionless names. Adding `RECURSIVE` preserves subdirectory paths relative
to the selected directory. `DO OVER ... AS ... END;` expands its body once per
selected item and mirrors nested output directories.

## Build and run

Use a configured Release tree. The sample reads its demo from
`cmake-build-release/build`.

```powershell
cmake --build cmake-build-release --target rxbuild_legacy --parallel 1

& .\cmake-build-release\bin\rxbuild-legacy.exe `
  tools\rxbuild\example.build
```

The reader prints one `RXBUILD` line for each top-level statement. Generated
files stay under the CMake build tree.

To build just the demo, use `cmake --build cmake-build-release --target
rxbuild_example --parallel 8`. CMake prepares the required Level B library and
certified compiler exits first; changes to either import rebuild the demo.
The `rxbuild_legacy` target also packages the command and grammar.

To exercise diagnostics, run `rxbuild-legacy` against a malformed `.build` file. The
command returns a non-zero status and reports `RXBUILD_PARSE`.

Undefined substitutions are rejected before compilation; see
[`variables-invalid.build`](variables-invalid.build).

Output directories are created recursively, including paths containing spaces.
A file blocking directory creation produces `RXBUILD: cannot create directory`
and a nonzero exit status. Relative source paths resolve from the repository
root (identified by `driver/` and `examples/`), including invocation from a
subdirectory; an installed layout uses `bin/` and `examples/`.
