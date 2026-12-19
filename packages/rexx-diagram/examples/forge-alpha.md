# Build the diagram alpha on Apple Silicon

For the installed tool, see the [five-minute start](alpha-quickstart.md).

## Build a standalone download

The [diagram installer workflow](../../../.github/workflows/diagram-installer.yml)
builds on macOS 26 arm64. It uses this checkout's compiler and RXForge,
the pinned Adaptagrams routing sources, and Homebrew's LLVM, CMake, Ninja,
pkgconf, Graphviz and librsvg. These are builder dependencies. The installed
runtime and the project skills work independently of RAG.

To repeat the build from the repository root with these tools installed,
start with a new directory. The driver fetches the pinned routing sources.

```sh
work=$(mktemp -d)
bash packages/rexx-diagram/alpha/build-macos.sh "$work"
bash packages/rexx-diagram/tests/check_alpha_bundle.sh "$work/diagram/rxvm-bundle"
bash packages/rexx-diagram/tests/check_alpha_bundle.sh "$work/diagram/alpha-bundle"
cmake --build "$work/diagram" --target rexx_diagram_review
```

The driver builds one linked program, then runs the inspector matrix with
RXForge and compares the two public commands on Shop. Both distributions
run the same test groups in independent home directories. The RXVM
review exercises the [matrix](alpha-matrix.md), every advertised selector,
the four solution views and the offline gallery. A failure stops delivery.
A push changing
the diagram package or this workflow on
`temp/diagram-generator` starts the candidate build. Once the workflow is on
the default branch, maintainers can also run it manually from that branch,
`develop` or the dedicated branch. Pull requests cannot start the signing job.

The job uses the existing [repository signing secrets](../../../docs/packaging/macos-signing-notarization.md).
It imports both Developer ID identities into a temporary keychain and checks
that each matches the selected team. It removes the keychain after signing.
Only the submission step receives the Apple ID and app-specific password.
The job has read-only repository access. It checks the signed installer,
requires Apple's Accepted result, staples and validates the ticket, checks
Gatekeeper and runs the package test again.

### Publish a checked candidate

Use the successful run for the exact reviewed revision. Require the usual
CREXX hosted checks and publication approval. Download the
`crexx-diagram-arm64-<full commit>` artifact and verify its installer digest
against the run. Check the signature, ticket and Gatekeeper on the downloaded
package. Create a separate **prerelease** tagged `diagram-v<version>` at that
revision. Attach the unchanged `.pkg`, `Start-here.md` and the routing sources.
Keep the core version, latest release and development snapshot unchanged.
Never replace a published version. Download the public package without
credentials, compare the bytes with the checked package and repeat the
[second Mac exercise](alpha-mac-check.md) before recipient handoff.

The release's source tree contains the diagram application and build scripts.
`Adaptagrams-source.tar.gz` contains the matching libavoid and libvpsc sources
and licences. To relink with changes, complete the local build above, edit
the copy under `$work/adaptagrams/cola`, then run
`cmake --build "$work/routing"` and
`cmake --build "$work/diagram" --target rexx_diagram_alpha_check`.
Use these CMake commands directly for modified routing inputs. The clean
release driver deliberately refuses a modified dependency.

## Use a prepared SDK

Start with a prepared ARM64 cREXX Debug SDK from the same revision. Its
`bin` directory must provide `rxc`, `rxas`, `rxlink`, `rxlang`, `rxvm`, `rxfnsg`, `rxforge`, the
RXForge backend, static runtime and provider archives, and the standard
RXBIN libraries. If you already configured a core build with
`CREXX_ENABLE_JIT=ON` and LLVM, the following targets prepare these inputs.

```sh
cmake --build "$CORE_BUILD" --target rxc rxas rxlink rxlang rxvm rxfnsg compiler_exit_bin rxvml rxstdlib_forge rxvm_jit_orc fs_static _hash _hash_static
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
  -DREXX_DIAGRAM_TOOLS_DIR="$CREXX_TOOLS" \
  -DREXX_DIAGRAM_AVOID_INCLUDE_DIR="$AVOID_COLA" \
  -DREXX_DIAGRAM_AVOID_LIBRARY="$AVOID_LIBRARY" \
  -DREXX_DIAGRAM_VPSC_LIBRARY="$VPSC_LIBRARY"
cmake --build "$ALPHA_BUILD" --target rexx_diagram_parity
cmake --build "$ALPHA_BUILD" --target rexx_diagram_vm_check rexx_diagram_alpha_check
```

The build writes `$ALPHA_BUILD/alpha-bundle`. The check target runs the
public CLI against all six examples with a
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
  [roadmap](referral/roadmap.diagram) for the same workstreams.
  Try `guide suite` to choose among these views, the [matrix](referral/matrix.diagram) and the
  [outside-in assessment](referral/outside-in.diagram). The
  [strategy proof](referral/traceability.md) checks declared links.
  The fictional service also demonstrates two views, an alignment exercise and a proposed
  shortcut that changes a graph proof.
- `Shop` contains the starter instructions, Codex skill, existing
  Checkout views and their shared models.
- `Booking` contains an editable model and four views of a room booking.
  `Graph-proofs` uses a document release to illustrate the same graph questions
  with different types and relationships.
- `Clinic` covers an evidence-led challenge, a hidden exception, two rule and
  service tables and two proposed data views. `Palette` demonstrates standalone
  notation, including a swimlane, a nested call and a lifecycle.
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

## Sign and test a frozen bundle

Complete the local checks and the [Codex exercise](alpha-quickstart.md)
before packaging. Use the Developer ID Application and Installer identities
in the build account's keychain. Give the script a new output path.

```sh
export DIAGRAM_APP_IDENTITY='Developer ID Application: …'
export DIAGRAM_INSTALLER_IDENTITY='Developer ID Installer: …'
package="$PWD/cREXX-Diagram-0.15.0-arm64.pkg"
bash alpha/package-macos.sh "$ALPHA_BUILD/alpha-bundle" "$package"
bash tests/check_alpha_package.sh "$package"
```

The script signs a copy of the staged native closure with hardened runtime
and secure timestamps. It checks the architecture, minimum OS and load paths
before creating the signed installer. The product installs the command under
`/usr/local/bin`. Its launcher follows the relative `current` link under
`/usr/local/libexec/crexx-diagram`. There are no scripts modifying home
directories. The smoke test expands that product into a fresh directory,
verifies nested signatures and runs the public launcher from a fresh home.

Use an existing [notarytool profile](../../../docs/packaging/macos-signing-notarization.md)
and submit only the product that passed the checks. Wait for an Accepted
result before stapling. Never enter an Apple password in a chat or check
credentials into the repository.

```sh
xcrun notarytool submit "$package" --keychain-profile "$PROFILE" --wait
xcrun stapler staple "$package"
xcrun stapler validate "$package"
spctl --assess --type install --verbose=2 "$package"
bash tests/check_alpha_package.sh "$package"
```

Run the [second Mac checklist](alpha-mac-check.md) on the exact download.
It covers Finder installation, fresh Codex discovery, Booking, preservation
of user work, upgrade and removal.

### Pie chart execution

The linked RXForge application on Apple Silicon can abort during pie geometry
with an invalid auto JIT continuation. The three-slice `Palette/Charts/pie.diagram`
is the reproducer for the RXVM owner. The root cause is open. The Level L
reader identifies a pie before creating a document or writing files. Only
that branch requests status 75 from the launcher, which invokes the same
binary once with `CREXX_RXVM_JIT=0`. All ordinary diagnostics propagate
without retry. The palette check compares positional and named examples,
including their three marks and a source-located error. Retire this dispatch
when the ordinary forged path passes that check without the interpreter.
