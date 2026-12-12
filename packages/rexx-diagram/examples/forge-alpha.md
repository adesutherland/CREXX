# Build the diagram alpha on Apple Silicon

Start with a prepared ARM64 cREXX Debug SDK from the same revision. Its
`bin` directory must provide `rxc`, `rxas`, `rxlink`, `rxlang`, `rxforge`, the
RXForge backend, static runtime and provider archives, and the standard
RXBIN libraries. If you already configured a core build with
`CREXX_ENABLE_JIT=ON` and LLVM, the following targets prepare these inputs.

```sh
cmake --build "$CORE_BUILD" --target rxc rxas rxlink rxlang compiler_exit_bin rxvml rxstdlib_forge
export CREXX_TOOLS="$CORE_BUILD/bin"
```

The standalone diagram build uses CMake 3.24 or later, the macOS developer
tools, `pkg-config` with Graphviz `libgvc` and its plugin registry, and
`rsvg-convert` from librsvg. The local qualification used Graphviz 15.0.0
and librsvg 2.62.3. Set `AVOID_COLA` to the `cola` directory in Adaptagrams
commit `840ebcff20dbba36ad03a2160edf7cbaf9859984`, and `AVOID_LIBRARY` and
`VPSC_LIBRARY` to the corresponding ARM64 position-independent static
archives. [Adaptagrams source and build instructions](https://github.com/mjwybrow/adaptagrams/tree/840ebcff20dbba36ad03a2160edf7cbaf9859984).

From the cREXX checkout, choose a separate build directory for the alpha.
The diagram configure, forge, staging and acceptance target use CMake,
shell, native tools and Rexx. Preparing the upstream core SDK is a separate
build.

```sh
cmake -S packages/rexx-diagram -B "$ALPHA_BUILD" -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DBUILD_TESTING=OFF \
  -DREXX_DIAGRAM_BUILD_ALPHA=ON \
  -DREXX_DIAGRAM_PYTHON_TOOLS=OFF \
  -DREXX_DIAGRAM_TOOLS_DIR="$CREXX_TOOLS" \
  -DREXX_DIAGRAM_AVOID_INCLUDE_DIR="$AVOID_COLA" \
  -DREXX_DIAGRAM_AVOID_LIBRARY="$AVOID_LIBRARY" \
  -DREXX_DIAGRAM_VPSC_LIBRARY="$VPSC_LIBRARY"
cmake --build "$ALPHA_BUILD" --target rexx_diagram_alpha_check
```

The build writes `$ALPHA_BUILD/alpha-bundle`. The check target runs the
public CLI against Referral, Shop, Booking and the graph proof examples with a
system-only PATH. Keep the bundle directory together when moving it. Open
`Referral` as a first Codex workspace, or run `bin/crexx-diagram --help`.

Before forging, `rxlink -r diagram_alpha` links the application and its
diagram modules against `library`, `classlib` and `rxfnsl`. RXForge receives
that single linked image. This keeps the Rexx source and TRACE information
available for diagnostics.

## Bundle contents

- `bin/crexx-diagram` starts the forged program and the PNG renderer through
  their paths inside the bundle.
- `libexec/crexx-diagram-forged` contains the Rexx CLI, generated Level L
  grammars, shared-model code, cREXX runtime, and statically linked diagram
  RXPA provider with libavoid and libvpsc.
- `libexec/rsvg-convert` and the dylibs under `lib` supply PNG rendering
  and Graphviz layout. `lib/graphviz` includes the core, dot and neato
  plugins and the matching registry. The launcher uses system fonts through
  the bundled Fontconfig configuration.
- `Referral` starts with [one arrow](referral/first.diagram) and includes
  an editable [strategic comparison](referral/strategy.diagram) and a
  [roadmap](referral/roadmap.diagram) for the same workstreams. The
  [transformation map](referral/transformation.diagram) draws the same
  proposed work as paths to a goal. Try `guide suite` to choose among
  these views, the [matrix](referral/matrix.diagram) and the
  [outside-in assessment](referral/outside-in.diagram). The
  [strategy proof](referral/traceability.md) checks declared links.
  The fictional service also demonstrates two views, an alignment exercise and a proposed
  shortcut that changes a graph proof.
- `Shop` contains the starter instructions, Codex skill, existing
  Checkout views and their shared models.
- `Booking` contains an editable model and four views of a room booking.
  `Graph-proofs` uses a document release to illustrate the same graph questions
  with different types and relationships.
- Each starter has the diagram and graph proof skills. The command
  `guide KIND` appends the same offline wording instructions as `guide labels`.
  The launcher reads them from `share/crexx-diagram/labels.md`.

The package build rewrites non-system Mach-O references relative to the
bundle and applies ad-hoc code signatures. This build recipe covers local
qualification. Recipient release needs its own signing, notarisation and
independent Apple Silicon acceptance. The bundle carries cREXX and
Adaptagrams licence texts and available Homebrew bottle notices. Review
source, notices and relinking obligations for the selected dependencies
before binary redistribution.
