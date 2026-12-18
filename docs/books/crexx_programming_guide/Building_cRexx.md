# Building the Toolchain

Most users will download and install a binary distribution for
their platforms and will not need this information. In some cases
when a binary distribution is unavailable, it will be beneficial to be
able to build the cRexx system using a standard C toolchain.

This chapter aims to show all you need to know about how to build
cRexx from scratch, and then run it. It will show what you need, what to
do and when it is build, how to make working programs with it.

## Requirements

Currently cRexx builds on Windows, macOS and
Linux[^linux].

[^linux]: There is a separate instruction for VM/370 (and later)
  mainframe operating systems.
  
You need one of those and:

|Tool   |Function   |   |   |   |
|---|---|---|---|---|
|git   | Source code versioning  |   |   |   |
|CMake   |Build Tool   |   |   |   |
|gcc, clang or MSVC[^clang]   |C compiler   |   |   |   |
|Make   |conventional build tool, or   |   |   |   |
|Ninja   |fast build tool   |   |   |   |

Table: Required tools. {#tbl:id}

[^clang]: clang is a working equivalent and the default on macOS.

## Platform specific info

On Linux and macOS, this instruction is identical. For macOS, Xcode
batch tools need to be installed, which will provide you with git, make
and the compiler. Brew will give easy access to Cmake and Ninja-build[^regina].

[^regina]: For Linux, you will need to install git (which will be there on most distributions), cmake and gcc or clang. For installing the openssl development headers if needed: sudo apt update; sudo apt install libssl-dev pkg-config}

On Windows, MSYS2 or WSL remain useful when a GNU-compatible environment is
preferred. A native x64 build is also supported with the Visual Studio 2022 C
toolchain. Run CMake from an x64 Visual Studio Developer Command Prompt (or
after calling `VsDevCmd.bat`) so `cl.exe`, the Windows SDK and the linker are
available:

```bash
cmake -S CREXX -B crexx-build-msvc -G Ninja ^
  -DCMAKE_BUILD_TYPE=Release -DENABLE_PARSER_MODE=OFF
cmake --build crexx-build-msvc --parallel 8
```

MSVC builds the portable switch-dispatch VM and copies `rxbvm.exe` to the
stable `rxvm.exe` product path. The optional parser-mode/syntax-highlighting
integration currently depends on POSIX DSLSH sources and is therefore disabled
in the native MSVC command above. This does not disable normal `rxc` compiler
operation. Run `crexx -native` from the same Developer Command Prompt; the
driver uses the compiler family and runtime-library mode recorded by CMake.

On Windows, executables linked by `rxforge` and `crexx -native` reserve
8 MiB of stack by default. Calls from native code back into the interpreter
can nest several dispatcher frames. Windows commits stack memory as needed.
To choose another reserve when building the tools, set
`CMAKE_EXE_LINKER_FLAGS` to include `/STACK:16777216` for MSVC or
`-Wl,--stack,16777216` for MinGW, for example, to reserve 16 MiB.

## Process

Here it is assumed that all tools are installed and working, and
available on your PATH environment variable.

Choose or make a suitably named directory on your system to contain the
source code. Note that the cRexx source is kept in a different directory
on you system than where it is built in, or will run from. Now run this
command:

```bash
git clone https://github.com/adesutherland/CREXX.git
```

This will give you a CREXX subdirectory in the current directory,
containing the source of cRexx and its dependencies. This is the
`develop' branch, which is the one you would normally want to use. All
The sources use C90 or C99 where sufficient. The concurrency-enabled
interpreter requires C11 atomics, which are supported by the documented GCC,
Clang and Visual Studio 2022 toolchains.

Make a new subdirectory in the current directory (not in CREXX, but in
the one that contains it), like `crexx-build'.

```bash
mkdir crexx-build
```

and cd into that directory. Now issue the following command (we assume
that you installed ninja, otherwise substitute `make' for the two
<!-- instances of `ninja'): -->

```bash <!--buildcommand.sh-->
cmake -S ../CREXX -B crexx-build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build crexx-build --target stage-product --parallel 5
cmake --build crexx-build --target qa-smoke --parallel 5
```

This will do a lot of things. In fact, if all goes well, you will have a
built and tested cRexx system.

## Explaining the build process

Let's zoom in a little on what we did. The first step is to tell CMake
to validate your system environment and generate a build script (and a
test script) for the chosen build tool. Cmake will read the file
CmakeLists.txt and validate that your system can do what it asks it to
do. This can yield error messages, for example if the C compiler lacks
certain functions or header files. (When that happens, open an
\href{https://github.com/adesutherland/CREXX/issues}{issue} and someone
will have a look at it - or peruse
\href{https://stackoverflow.com}{stack overflow} which is what we
probably also will do).

After CMake has successfully validated the build environment, it will
generate a build script (a Makefile in the case of Make and a
`build.ninja` file in the case of Ninja). This is specified after the -G
flag. The -DCMAKE\_BUILD\_TYPE=Release flag makes sure we do an
optimized build, which means we specify an -O3 flag to the C compiler,
which then will spend some time optimizing the executable modules, which
makes them run faster (they do!). The alternative is a `debug' build
which will yield slower executables, but with more debugging information
in them.

The two ampersands (\&\&) mean we do the next part only if the previous
step was successful. This is a `ninja` statement, which will build
everything in the `build.ninja` specification file. These are a lot of
parts, and the good news is, when they are built once, only the changed
source will be built, which will be fast.

Ninja builds also use named resource pools for work whose memory pressure is
not represented by the global `--parallel` value. Configure with
`-DCREXX_BUILD_RESOURCE_PROFILE=developer-fast` on a capable development
machine, `portable` on slower or unknown hosts, or `memory-constrained` when
RAM is tight. `auto` is the default: it selects `developer-fast` on Apple ARM64
and `portable` elsewhere. These profiles currently limit concurrent VM-core C
compiles and native links while leaving independent graph work free to use the
global job count. The limits can be overridden explicitly with
`CREXX_VM_COMPILE_POOL_DEPTH` and `CREXX_NATIVE_LINK_POOL_DEPTH`; both must be
positive integers.

For example, Adrian's macOS development profile still permits 30 runnable
graph actions while limiting the high-memory VM compile family separately:

```sh
cmake -S . -B cmake-build-debug -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCREXX_BUILD_RESOURCE_PROFILE=developer-fast
cmake --build cmake-build-debug --parallel 30
```

On an unknown or smaller host, select `portable` and use five global jobs.
Non-Ninja generators retain their own scheduling because CMake job pools are a
Ninja facility.

Production self-builds do not use the compiler's normal broad discovery
defaults. CMake copies each action's declared RXBIN and RXPA metadata providers
to a private import root and invokes `rxc --no-exe-import`. Where a source
directory contains sibling modules or test fixtures, the primary source is
also copied to an action-private source root. This is necessary because `rxc`
normally considers sibling source before RXAS/RXBIN metadata and also appends
its executable directory to the binary roots. Those defaults remain useful for
interactive compilation, but would allow an older linked library or an
unrelated test plugin to affect a clean or incremental self-build.

The build declarations, rather than filesystem timestamps, therefore select
the metadata route. When adding a production `rxc` action, name its exact
provider files in `DEPENDS`, stage only those files with
`crexx_add_import_root`, isolate the source when it has siblings, and keep the
resolution report as an opt-in diagnostic rather than a routine side effect.

After the product build, select a named QA target such as `qa-smoke` or
`qa-comprehensive`. Each target first builds the generated artifacts for its
own test tier and then starts CTest. CTest executes tests only; it does not
start another build.
This knows what to do, as the tests were defined in the Cmake recipes, and will show you successes and failures. If what
you checked out if git is not a released version, there is a 
change that some test cases fail, but generally these should indicate
success.

### Running QA from CLion

Do not use CLion's automatically generated `All CTest` configuration for a
normal CREXX check. It selects independently prepared correctness,
qualification, stress and measurement tiers together.

The simplest CLion workflow is to select the `Release` CMake profile and build
one of the named `qa-*` CMake targets. Use the CMake target selector or the
CMake tool window and choose Build (the hammer), not Run:

- Build `qa-smoke` for a quick development check.
- Build `qa-optimizer-focused` for a small check of all three assembler modes.
- Build `qa-nightly` for routine integration or `qa-comprehensive` for the full
  correctness matrix.
- Select `qa-qualification`, `qa-legacy-rxc`, `qa-optimizer-parity`,
  `qa-stress` or `qa-measurement` for their separate checks.

Each `qa-*` target first builds its matching `qa-prep-*` dependency closure and
then invokes CTest with the right labels and parallelism. The results appear in
CLion's Build panel. Moving from smoke to comprehensive may build additional
test harnesses and generated fixtures the first time; unchanged dependencies
are incremental and should subsequently be no-ops.

To use CLion's structured Test Runner instead, keep preparation and execution
as two explicit steps:

1. Select the `Release` CMake profile.
2. Build the matching `qa-prep-*` target from the CMake target selector or
   CMake tool window.
3. Open **Run | Edit Configurations**, add a local **CTest Application**, and
   give it the tier name.
4. Set its working directory by browsing to this project's
   `cmake-build-release` directory. Do not depend on a shared or copied
   machine-specific path.
5. Remove or disable its **Build** before-launch task because preparation was
   completed explicitly in step 2.
6. Enter the matching CTest arguments from the table below, save the local
   configuration, and choose Run.

| Local CTest configuration | Preparation target | CTest arguments |
| --- | --- | --- |
| Essential | `qa-prep-essential` | `--parallel 30 --output-on-failure --label-regex ^essential$` |
| Smoke | `qa-prep-smoke` | `--parallel 30 --output-on-failure --label-regex ^(essential\|smoke)$` |
| Nightly | `qa-prep-nightly` | `--parallel 30 --output-on-failure -L ^(essential\|smoke\|comprehensive)$ -LE ^extended-qa$` |
| Comprehensive | `qa-prep-comprehensive` | `--parallel 30 --output-on-failure --label-regex ^(essential\|smoke\|comprehensive)$` |
| Qualification | `qa-prep-qualification` | `--parallel 30 --output-on-failure --label-regex ^qualification$` |
| Focused optimizer | `qa-prep-optimizer-focused` | `--parallel 4 --output-on-failure -L ^optimizer-focused$` |
| Legacy C compiler | `qa-prep-legacy-rxc` | `--parallel 30 --output-on-failure -L ^legacy-rxc$` |
| Optimizer parity | `qa-prep-optimizer-parity` | `--parallel 30 --output-on-failure --label-regex ^optimizer-parity$ --label-exclude ^performance-measurement$` |
| Stress | `qa-prep-stress` | `--parallel 30 --output-on-failure --label-regex ^stress$` |
| Measurement | `qa-prep-measurement` | `--parallel 1 --output-on-failure --label-regex ^performance-measurement$` |

Run measurement only on a quiescent host. After changing source, build inputs,
or test tier, repeat the matching preparation step before starting CTest. The
equivalent commands can always be run in CLion's Terminal; for example:

```sh
cmake --build cmake-build-release --target qa-prep-smoke --parallel 30
ctest --test-dir cmake-build-release --parallel 30 --output-on-failure \
  --label-regex '^(essential|smoke)$'
```

The default product build is deliberately offline. Parser mode uses a local
sibling `DSL-Syntax-Highlighter` checkout when it exists; otherwise parser
mode defaults off. To permit CMake to fetch the pinned parser dependency,
configure with `-DCREXX_ALLOW_NETWORK_DOWNLOADS=ON`. An explicit
`-DENABLE_PARSER_MODE=ON` without either a local checkout or that network
permission is a configuration error.

`rxsqlite` is a normal offline core component with a source-controlled SQLite
amalgamation. Its ADDRESS demo is an ordinary Level G consumer of the installed
façade; neither needs a SQLite build option or network access.

Standalone examples and demonstrations are not members of the default product
build. Request the documented auxiliary groups explicitly:

```sh
cmake --build crexx-build --target crexx-examples --parallel 5
cmake --build crexx-build --target crexx-demos --parallel 5
```

Comprehensive QA still prepares the example and demonstration artifacts that
its tests consume through `qa-prep-comprehensive`; some source examples are
therefore also visible as QA fixture inputs. Measurement preparation is
separate and does not execute a workload. Contributions and experiments are not currently
configured as product targets. New ones should remain explicit opt-ins rather
than joining the default product implicitly.

## QA tiers and useful system test subsets

Use the workflow that matches the work being changed:

| Developer | Normal build and close-out route |
| --- | --- |
| REXX user | Install an optimized Release archive/package and run `crexx program`. |
| REXX program/library developer | Use plain `crexx` for compile-and-run work, or installed Release `crexx --program` and `crexx --library` for maintained incremental products; prove clean, immediate no-op and changed-source behavior without requiring CMake. |
| plugin developer | Use the installed Release SDK from an external CMake project; close with the dynamic-plugin consumer, install/autoload checks and relevant sanitizer scope. |
| core developer | Configure a source Debug tree and build the affected target. Use focused tests, `qa-smoke` or `qa-optimizer-focused`. Expand to the relevant compiler or optimizer suite when changing its implementation. |
| release/QA maintainer | Build a clean Release product, install/package it, and run comprehensive, qualification, separate stress, sanitizer, CodeQL and supported-platform gates for the exact SHA. |

`CMAKE_BUILD_TYPE` controls native C/C++ optimization. The transitional C
compiler `rxc` separately supports its default mode and `-n`. The production
Rexx assembler `rxas` accepts `-O0`, `-O1` (default) and `-O2`. O0 skips
physical optimization and automatic inline sealing. O2 requests an additional
refinement round. Some O1 inputs also need a second round. A pass at either
level gives no general guarantee about the other.

Every configured test has exactly one execution tier while retaining its
topical labels. The named targets make the intended barriers visible:

| Target | Purpose |
| --- | --- |
| `qa-essential` | Smallest correctness blockers |
| `qa-smoke` | Essential plus quick representative coverage |
| `qa-applications` | Text Inspector, Lotto, array formatting and the Pprint exit |
| `qa-nightly` | Routine correctness across the product, including essential and smoke |
| `qa-comprehensive` | Full correctness sweep, including the extended matrix, excluding stress and measurement |
| `qa-qualification` | Install, packaging, reproducibility and external-consumer proof |
| `qa-stress` | Explicit high-load and race-oriented workloads |
| `qa-measurement` | Performance measurement only, serially on a quiescent host |
| `qa-optimizer-focused` | Independent RXAS expectations at O0, O1 and O2 plus a separate C compiler comparison |
| `qa-optimizer-parity` | Focused panel plus broad optimized and non-optimized runtime matrices |
| `qa-legacy-rxc` | Extra C frontend golden files, lowered trees, register checks and alternate compiler modes |
| `qa-level-l` | Production Level L generator convergence and selected service and consumer checks |
| `qa-level-l-deep` | Expanded Level L parser, library, error and delivery checks |

The focused panel assembles the same handwritten inputs at each level and
executes them on `rxbvm` and, where available, `rxtvm`. Expected results
cover hidden call arguments, branching, changing stem keys, a terminal error
after an alias shrinks an object, and binary reads. The binary check verifies
immediate operands and inline metadata with `rxdas`, then runs the linked
image. A separate Level B check varies `rxc` with the assembler fixed at O0.

The `extended-qa` label reserves selected paired modes, repeated full Unicode
datasets on the second VM and legacy C compiler details for broader runs.
Nightly preparation follows the selected fixtures. Essential, smoke,
regression, sanitizer and Level L tests keep their normal schedules.
New comprehensive tests run nightly unless their owner explicitly assigns
them to the extended matrix. The full suite remains available locally.
The C compiler continues to produce bootstrap inputs and provide compatibility
coverage. As Rexx compilers move into production, exercise their emitted code
and runtime behaviour through their own tests. Keep native memory checks on
the components that own the memory, including the VM and C plugins.

Each target depends on its matching `qa-prep-*` closure. Comprehensive
preparation includes smoke and essential; qualification and stress remain
independent. The compatibility `qa-prep` target combines all non-measurement
closures for older scripts. `qa-measurement` uses `qa-prep-measurement` and
always selects one CTest worker. Tests carrying the topical `performance`
label are always normalized to this serial measurement tier, even if an older
declaration also called them smoke. Do not combine performance measurement
with a busy correctness or stress worker pool; timings from an active host are
only indicative.

The named correctness targets use 30 CTest workers by default on Apple ARM64
and five elsewhere. Override that independently of build parallelism with
`-DCREXX_QA_CTEST_JOBS=<positive-number>`.

Hosted pull-request and `develop` builds use the optimized Release product
path, run `qa-smoke`, then upload one archive per supported platform. Linux
also checks the extracted candidate with shipped applications, examples and
programs from the manuals. The archive name and its `BUILDINFO` contain the
exact PR-head or `develop` SHA.
It is a user-test candidate, not a qualified or signed release.

A successful core product build and appropriate functional regressions are
sufficient for ordinary integration into `develop`. Full overnight assurance
is intentionally allowed to find issues for remedial work the next day; it is
not an every-publish gate. Manual deep or full sanitizer qualification before
integration is an exception with a documented risk and agreed scope, such as
novel native-inference work, release qualification, or closure of a known
sanitizer finding. A request to qualify an ordinary fix does not by itself
require every assurance lane. Reuse unchanged valid test evidence and check the
normal automatic publication workflows without dispatching extra overnight jobs.

Elapsed time is part of the QA decision: an unnecessary test run delays
integration and user feedback and consumes runner capacity. Additional long
checks must address a specific unresolved risk whose expected benefit justifies
that delay. Prefer the smallest decisive check and retained valid evidence;
more green runs are not a goal in themselves.

Linux Debug runs the focused optimizer panel for PRs and `develop`, expanding
to broad parity for changes to the toolchain or VM. Changes to the C
compiler implementation also select `qa-legacy-rxc`. Scheduled deep QA
uses `qa-nightly` on ordinary nights and `qa-comprehensive` plus broad Debug
optimizer parity on Sunday. The two schedules track successful commits
independently. Deep QA also performs install and package qualification on
each supported platform, builds the Release graph at jobs 1,
5 and 30, compares RXBIN manifests, checks an immediate no-op and Ninja
generated-file dependencies, and runs stress separately. The scheduled
sanitizer workflow similarly runs Linux ASan/LSan and macOS ASan only when the
current `develop` SHA has not already passed. Failed scheduled runs retry the
same SHA on the next night; explicit dispatches and version-tag sanitizer runs
are unconditional. GitHub starts schedules from the repository's default
branch, so the scheduled workflows explicitly resolve and check out `develop`;
changes to the schedule itself become active when that workflow revision
reaches the default branch. CodeQL retains its own workflow. Performance
measurement remains an explicit `qa-measurement` run on a quiescent host, not a
hosted parallel timing claim.

For routine system validation use the nightly target. It prepares the
product, selected test images and harnesses.

```sh
cmake --build cmake-build-debug --target qa-nightly --parallel 5
```

The equivalent direct CTest invocation needs the matching preparation and
the same inclusion and exclusion labels.

```sh
cmake --build cmake-build-debug --target qa-prep-nightly --parallel 5
ctest --test-dir cmake-build-debug \
  --label-regex '^(essential|smoke|comprehensive)$' \
  --label-exclude '^extended-qa$' --no-tests=error --output-on-failure --parallel 5
```

For a local Rexx change, keep the configured build tree and select the
affected consumer. For example, use the stem test target to rebuild its
inputs and exercise both normal and unoptimized paths.

```sh
cmake --build cmake-build-debug --target ts_stem rxvm --parallel 5
ctest --test-dir cmake-build-debug -R '^ts_stem_(noopt|opt)$' --no-tests=error --output-on-failure
```

If a BIF source change under `lib/rxfnsb/rexx/` causes compiler RXAS
golden tests to fail but the corresponding runtime tests still pass, rebuild
the linked standard-library image before judging the golden diff:

```sh
cmake --build cmake-build-debug --target library
cmake --build cmake-build-debug --target testbifs
```

Then rerun the focused compiler/runtime tests and review the generated RXAS:

```sh
ctest --test-dir cmake-build-debug/compiler/tests -R '13_stems' --output-on-failure
ctest --test-dir cmake-build-debug -R '^ts_stem_(noopt|opt)$' --output-on-failure
git diff -- compiler/tests/golden
```

Consumer RXAS import blocks are a snapshot of the callables needed for
linking/runtime lookup, not a copy of the full provider API. If the diff only
adds or removes unused imported declarations, update goldens only after
confirming that the consumer still imports the callables it actually calls.
The maintainer testing details are in `compiler/docs/testing.md`.

The `lib/rxfnsb/rexx` BIF build is a bootstrap build. It compiles most BIF
source files with compiler exits disabled (`rxc -x`), so explicit certified
exits such as `TRACE`, `PARSE`, and `ADDRESS` are not available inside those
library source files during the BIF build. To debug a BIF, call it from a
normal test fixture or scratch program compiled with exits enabled. Add
`TRACE UNSUPPRESS NAMESPACE rxfnsb` when you need library frames in the trace.

The native `system` plugin has its own smoke test:

```sh
ctest --test-dir cmake-build-debug -R '^test_system$' --output-on-failure
```

For TRACE/debug metadata work, combine focused TRACE and linker checks before
the full suite:

```sh
ctest --test-dir cmake-build-debug \
  -R '^(trace_event_metadata|test_trace_|ts_trace_|rxlink_format_check|rxlink_rxdas_strip_smoke)' \
  --output-on-failure
```

## Build version and timestamp

The project version is read from the top-level `VERSION` file. To change
the cREXX version number, edit that file and use a semantic version such
as `1.0.0`, `1.0.0-beta.3`, or `1.0.0-beta.3+build.7`.

Local, non-release builds also include build metadata in the displayed
version: the build channel, the short Git commit id when Git is
available, and a `dirty` marker when the working tree has local changes.
The commit id is the part of the local version string that identifies
the source revision. After a `git pull`, the commit id is refreshed the
next time CMake configures that build directory. If CMake does not
reconfigure automatically, run the same `cmake -S ../CREXX -B .`
configure command again before rebuilding.

`CREXX_BUILD_TIMESTAMP` is recorded in `BUILDINFO` for package
provenance, but it is not part of the displayed tool version. When it is
not supplied, CMake creates a UTC timestamp during the first configure
of a build directory and stores it in `CMakeCache.txt`. Release and CI
builds should pass an explicit timestamp:

```sh
cmake -DCREXX_BUILD_TIMESTAMP=20260527T120000Z -S ../CREXX -B .
```

## Bootstrapping without installed cREXX tools

In a fresh native build, `stage-0-boot` builds the C tools needed to
compile Level B with exits disabled and assemble with `rxas-boot`. It also
prepares the unlinked BIFs, linker modules and command line driver.
`stage-1-toolchain` runs that driver on `rxbvm --no-autoload` with the
explicit module list and filesystem provider to link `rxlink`. The resulting
linker brings up `rxlang`, `rxas`, `rxdas` and `crexx-contract` using private
bootstrap packages. The product stage assembles the public Level B and
Level L libraries with the new `rxas` and links them with `rxlink`. The
private inputs do not replace installed bytecode.

To use fixed build tools while editing the compiler or VM, install the
separate bootstrap component into an empty prefix. Move the whole directory,
including the `rx_hash` provider used by the Unicode and Level G build
controllers and the `rxfs` filesystem provider used by the Rexx tools,
before configuring the consumer.

```sh
cmake -S . -B host -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build host --target stage-product
cmake --install host --component bootstrap --prefix "$PWD/host-tools"
cmake -E rename host-tools pinned-tools
cmake -S . -B target -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCREXX_BOOTSTRAP_DIR="$PWD/pinned-tools"
cmake --build target --target stage-product
```

The prefix is for a compatible native host. CMake checks the version,
host architecture and ABI, RXBIN version, instruction catalogue fingerprint
and SHA-256 inventory in `bootstrap.manifest`. Use a trusted bundle. The
hashes check integrity and do not authenticate its origin. Replace the
whole prefix if validation fails. Build commands and their dependencies
use the pinned producers. Target executables, libraries and bytecode still
belong to the new build. Omit `CREXX_BOOTSTRAP_DIR` in a fresh tree to
test changed tools as producers. Ordinary installs omit the host bundle.

For the isolated Ninja and dual-VM check on Unix, configure the test tree
with `-DCREXX_TEST_BOOTSTRAP=ON` and run
`ctest --test-dir build -R '^bootstrap_stages_relocation$' --output-on-failure`.
This runs two nested product builds from a source copy without `research/`.

## Incremental builds and Level L tools

For a standalone Rexx application use the installed `crexx` command. For a
source-tree change build the named target in the existing CMake profile.
An edit to one Rexx source should rebuild its affected consumers and leave
unrelated toolchains alone. To see why Ninja rebuilds a target, run
`ninja -C cmake-build-debug -d explain ts_stem`. A second build with
unchanged inputs should leave the generated images untouched. Changes to a
public declaration, inline body or compiler exit can legitimately reach more
consumers. See the [Level L tool guide](../../../langtools/README.md) for
focused and extended checks.

A revision-only reconfigure refreshes the display string in one native
object. Rebuild before checking `rxc --version`, `rxas --version` or
`rxbvm --version`. The VM reports the same build through `RXVERS`.
Bytecode commands wait for their tools and use per-configuration stamps
for invalidation. Compiler objects, generated scanners and parsers,
configuration, link options and packaged code contribute to these stamps.
Project commands that generate bytecode should use
`crexx_add_tool_command` (or the audited `crexx_add_fixture_command`)
with the tool target in `DEPENDS`.

Use `crexx_add_import_root` for a private compiler search path and depend
on its returned files. A projected RXBIN carries exported declarations,
type and provider records and inline payloads, including RXI1. Its procedure
stubs cannot run. The compiler exit VM actually executes `rxcexits.rxbin`
and `library.rxbin`, so a root containing certified exits keeps both
complete. Cross and standalone builds without the host projector copy the
original inputs. List the full files independently in link, garbage
collection, packaging, runtime and install rules. A change to private
code then reaches the linker without recompiling metadata-only consumers.

The host assembler and linker publish a completed regular file by atomic
replacement and leave an identical destination untouched. The package
step consumes the resulting image after procedure garbage collection.
Debug uses `rxcpack` by default. With LLVM available on the host, Release
and MinSizeRel use `rxforge -O2 -s`. Use `CREXX_FORGE_DEBUG_TOOLS=ON`
to exercise native packaging in Debug or `CREXX_FORGE_LEVEL_L_TOOLS=ON`
to request it across configurations. `CREXX_BOOTSTRAP_HOST_TOOLS=ON`
selects stripped host-tool packaging. Cross, standalone and instrumented
builds and hosts without the backend use the portable packer.

Multi-config builds share the product directory. Build one configuration
at a time. Separate build directories keep multiple runnable sets.
The `incremental_build_graph` test uses a private Ninja project to check
invalidation, execution and recovery against a fresh build.

The `stage-l-tools` target includes the pure Rexx disassembler
[`rxdas`](../../../langtools/doc/user-guide.md#inspecting-rxbin-008-images)
and operation exporter [`crexx-contract`](operation_contracts.md#command-line).

### Bootstrap assembler

The normal build installs `rxas-boot` alongside the optimising Rexx
assembler `rxas`. To build just the non-optimising C99
assembler in a configured tree, run
`cmake --build build --target rxas-boot`. This target needs neither
Lemon nor re2c. Other tools in a full build still use those generators.

Run `build/bin/rxas-boot -o example.rxbin example.rxas` to produce an
unoptimised RXBIN 008 image. The two assemblers can order constant pools
differently. Compare execution and decoded content with `rxas -n`. Use `-l directory`
for source lookup and `-d` for a token trace. Both `-n` and uppercase `-O`
leave optimisation disabled on this command. Use lowercase `-o` for the
output name. The assembler reports malformed input and leaves a previous
output intact. Run `rxas-boot --help` for the remaining options.

## Use of cRexx to build cRexx

cRexx is used to build the library of built-in functions that are written in Rexx (and,
for a very small part in Rexx Assembler) and need to be compiled (carefully observing the
dependencies on other Rexx built-in functions) before they are added to the
library and the cRexx executables in their binary form.


## What do we have after a successful build

### Native executables

When all went well, we have a set of native executables for the platform
we built cRexx on. These are

| Name    | Function                                        |
|---------|-------------------------------------------------|
| cRexx   | cRexx compiler driver                           |
| rxc     | cRexx compiler                                  |
| rxas    | cRexx assembler                                 |
| rxas-boot | Non-optimising C99 bootstrap assembler        |
| rxlink  | cRexx linker                                    |
| rxdas   | cRexx disassembler                              |
| rxvm    | cRexx VM, compiler-selected product entry point |
| rxpp    | cRexx macro preprocessor                        |
| rxbvm   | cRexx VM, portable switch-dispatch interpreter  |
| rxtvm   | cRexx VM, direct-threaded interpreter           |
| rxvme   | compiler-selected VM with linked-in Rexx library |
| rxdb    | cRexx debugger                                  |
| rxcpack | cRexx C-generator for native executables        |

Table: Delivered products. {#tbl:id}

Clang and AppleClang make `rxvm` select `rxbvm`; GCC makes it select `rxtvm`.
MSVC builds only the switch engine and supplies `rxvm.exe` as a copy of
`rxbvm.exe`. The `rxtvm` executable is therefore not present in an MSVC build.

cRexx can compile the Rexx script into an
executable file, that can be run standalone, for example, on a computer
that has no cRexx and/or C compiler installed.

The cRexx debugging tool `rxdb`, is written in Rexx and compiled and packaged into an
executable file.

The executables in the above table need to be on the `PATH` environment
variable. These are to be found in the compiler, assembler,
disassembler, debugger and cpacker directories of the cRexx-build
directory we created earlier. It is up to you to add all these
separately to the `PATH` environment, or to just collect them all into one
directory that is already on the `PATH`.

### Production and debug builds

Production builds are optimized, while debug builds are slower in execution time but deliver support for the analysis and debugging of problems in the code. The standard distribution is an optimized production build, while a debug build can be produced with the Debug CMake build option.

| Name    | Function                                        |
|---------|-------------------------------------------------|
| -DCMAKE_BUILD_TYPE=Release  | An Optimized build (default)|
| -DCMAKE_BUILD_TYPE=Debug    | A Debug build              |

Table: Debug vs Release options. {#tbl:id}

### Libraries

We also have a set of libraries. Some are written in cRexx and others can be written in C and other programming languages.
All executables and libraries are delivered in the `bin` directory of the distribution package.

### Optional libraries - build options

| Name    | Function                                        |
|---------|-------------------------------------------------|
| -DENABLE_ODBC=ON  | Build the ODBC Plugin               |
| -DENABLE_GTK=ON  | Build the GTK (GUI) Plugin           |


Table: Optional plugin build  options. {#tbl:id}

Some libraries, with dependencies on installed software products, are only produced when they are opted-in with CMake build options. The defaults for these options are \code{OFF}.
