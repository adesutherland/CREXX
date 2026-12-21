# cREXX qualification during the compiler transition

The [build guide](books/crexx_programming_guide/Building_cRexx.md) covers local
targets. The [sanitizer guide](ai-context/CREXX_ASAN_TESTING.md) owns native
memory qualification.

## Local work

Keep the build directory between edits. For an application or library, repeat
the same `crexx` project command with its original output and member list.
The driver retains current members, recompiles changed inputs and relinks their
consumer. The next invocation should report that the project is current.
Use the normal build directory for a CMake-managed example.

```sh
cmake --build cmake-build-debug --target example_array_formatting_artifacts rxvm
ctest --test-dir cmake-build-debug -R '^example_array_formatting$' --no-tests=error --output-on-failure
```

No GitHub login, download, clean build or full test tier is required for a Rexx
leaf edit. Changes to compiler options, imported declarations or the producer
itself can legitimately invalidate consumers. The driver project-build contract
checks an edited export, an untouched neighbour, the changed library, an
immediate no-op and recovery from a damaged dependency snapshot.

## What runs and when

| Gate | Evidence |
| --- | --- |
| Pull request or develop | Release builds with verified inputs, smoke, CodeQL and Linux Debug optimizer checks. The optimizer job expands for compiler, assembler, IR, VM or linker changes. Direct compiler source changes also run the legacy C checks. |
| Product smoke | Production Level L generation, fixed point, public packages and consumers. The application selection exercises array formatting, an exit, Text Inspector core and terminal behaviour, and Lotto save state. Run `qa-level-l` or `qa-applications` separately to diagnose. |
| Linux package | Run the tutorial through the installed driver, take the book and example sources through the installed toolchain, check exact output and the packaged example module, and reject a syntax error without producing an image. |
| Books | Build all four PDFs from the requested revision. Check cover title, build version and readable pages. Required in Deep QA. |
| Changed develop overnight | Five platform configurations run `qa-nightly` and installation qualification. Independent Linux Release builds compare the raw RXBIN inventory at 1, 5 and 30 jobs. Check incremental rebuilds, missing dependencies and stress separately. |
| Sunday or explicit weekly depth | Restore the comprehensive matrix and broad Debug optimizer parity. A nightly success cannot satisfy the separate weekly marker. Explicit dispatches run even for previously qualified inputs. |
| Daily memory | Both dispatch engines and real LLVM execution, sustained lifetimes, provider checks and retained native regressions on Linux and Apple ARM64. Linux includes leak detection. An open finding retains its own closure requirement. |
| Release | Keep the independent product build, comprehensive and installation gates, full sanitizer scope and the release-specific delivery checks. |

O0, O1 and O2 each have an independent obligation. A pass at one level cannot
stand in for another. Check the selected transformation, observable output and
required failures. The compiler optimization switch and assembler levels are
separate controls. Keep the legacy C compiler usable while it seeds the build.
As the minimal C bootstrap and Rexx B, G and C compilers enter production,
move language conformance and self-build checks with their owners. Retain
native ownership checks for the seed, VM implementations, JIT, Forge, runtime,
providers and native plugins. A Rexx source edit alone does not require a
sanitized compiler rebuild.

## Reusing build inputs

### Package owners

The [develop publisher](../.github/workflows/build.yml) maintains
repository-linked GitHub Packages on Linux x64, Apple ARM64, Intel macOS,
Windows MSVC and Windows MinGW. Each row below has its own source key for
each host. Use snapshot and release downloads for distribution.

| Package | Contents and rebuild boundary |
| --- | --- |
| `dependencies` | Lemon, its parser template and re2c. Rebuild for vendor or parser inputs and incompatible profiles. |
| `bootstrap` | Native seed including the public C `rxc`, the Stage 0 `rxc-boot` and `rxas-boot`, VM, native helpers, JIT and required providers. A downstream Rexx edit leaves the seed usable. |
| `toolchain-g0` | Promoted `rxc-b`, its service image, Level B library and exits, Level L generator, public L libraries, assembler, linker, disassembler and contract tools. Bind these to their seed, B/L sources and shared compiler modules. Keep stage-zero members separate and compare the two generated syntax files. |
| `libraries` | Class libraries, Level G and C images, generated members and downstream bytecode, keyed on their foundation, library and compiler sources. |
| `native` | Target VM alias, plugin binaries and static archives. Native source, dependency and ABI changes invalidate these inputs. |
| `forge` | LLVM-produced objects and standard library archives. Match target, individual RXBIN bytes and command options before reusing an object. Link the current target afterwards. |
| `product` | Remaining installed tools including `rxc-c` and `llrexx`, extended VMs, RXPP, drivers and support files. These depend on the downstream libraries as well as the seed. |
| `fixtures` | Ordinary VM test images and byproducts on Linux x64 and Apple ARM64. Check the exact paired library and exit bytes before loading. |

The [key rules](../scripts/qa-package.py) cover tracked inputs, submodule
revisions, the external parser when enabled, package layout and runner
profile. Change the appropriate layout revision with incompatible staging
or producer options. A commit ID belongs in provenance. Documentation and
research-only changes preserve production inputs.

Runner CPUs can differ even within the same x64 pool. For native x64
objects the QA build requests the baseline x86-64 target with the runner's
OS and ABI. Forge confirms the LLVM target for each object. The collector
checks the output hashes and records the affected objects, archives and
linked executables in each package. A missing or mismatched record rejects
that package. Apple Silicon retains the host compatibility check.
Local Forge, WebAssembly and runtime JIT keep their ordinary targets.

The Level L foundation preserves the separate seed and public SDK member
images, their matching core RXAS and the optional package link inputs.
Tests reconstruct private import directories from those inputs. They inspect
the same code shapes and declaration sets on a restored or a source build.
When using a relocated bootstrap, its `rxpa-contract` exports the host
`rxfs` declarations once for the seed compiler's private imports. The seed
linker still runs the host plugin. Building `llpublish` in a clean target
tree must succeed before the target filesystem plugin exists.

The Classic compiler depends on Level L. A change confined to its Level C
sources invalidates `libraries`, `forge` and `product`. Shared compiler
sources such as `llscalar` also feed GEN-01. The libraries package carries
the five installed images (`llctarget`, `llccompiler`, `llcdynamic`, `llrexx`
and `llcbrowser`) and the private linked image used to build `rxc-c`.
That launcher input stays outside the installed `bin` directory. A restored
build still prepares the individual inputs inspected by the package closure
test. Only the complete host manifest includes `rxc-c`.

Release and nightly qualification use the same runner-relative build directory
on each platform. The generated RXBIN can contain import locations. Moving the
build can change those bytes and force Forge to regenerate an object even when
its source key matched. Keep the byte check when changing runner paths.

The [exchange action](../.github/actions/qa-package/action.yml) resolves a
content tag to an OCI digest, fetches by digest, verifies the GitHub
attestation against the develop build workflow and checks the archive and
host before [composition](../scripts/qa-stage.py). Each new archive must
also pass publication readback. The publisher has separate write permissions.
On a registry or attestation timeout during publication, retry the transfer
once. Resolve an uncertain upload before repeating it, keep a known digest
fixed and verify a fresh download. A failed verification stops publication.
Ordinary jobs recover missing inputs from source. A conflicting combination
falls back to a source build. The CMake bootstrap importer independently
checks host ABI, RXBIN, catalogue, JIT and the expected file inventory. The
full installed component retains format 1. Format 2 omits the extended
product tools and format 3 contains only the seed.

### Consumers and proof

Release smoke and routine nightly jobs can import host producers,
generators, library images and matching forge objects. The distribution
still builds its own deliverable targets and stamps. Debug parity imports
host tools and generators. Books can use the assembled installation and
still build the examples and PDFs from the selected source. Independent
1, 5 and 30 job builds, weekly qualification and release builds retain
their source path. Intel macOS Deep QA selects the same LLVM 18 installation
as the product build. This keeps native launchers available during fixture
preparation and test execution, even for an independent source build.
Local builds opt out of package reuse by default.

After a successful develop publication, run the **Build CREXX** manual
`qa-reuse` lane on the same revision. It requires every applicable hit on
all five hosts and exercises the restored generators and installed
consumers. It has no source build fallback. Run **Sanitizer QA** with
`qualification=vm-only` and `daily_platform=both` for fresh native VM
checks using the four prepared inputs. A missing package, reused test
result or ordinary producer build fails this proof. The
[ASan guide](ai-context/CREXX_ASAN_TESTING.md) owns the remaining daily
and release obligations.

### Interim compiler compatibility

The public `rxc` stays with the C implementation through Level G readiness.
Exercise direct compiler output, the `crexx` driver, project dependencies and
compiler exits with the installed command. Check the promoted B and Classic
compilers by name so a working C compiler cannot hide failures there.
Stage 0 uses `rxc-boot`. Stage 1 supplies `rxc-b` for the B/L libraries and
compiler sources. A restored compiler seed must carry the same
`langtools/stage1-levelb/rxc-b-linked.rxbin` that the generation driver uses.

### Opt-in research compiler generations

The [generation workflow](../.github/workflows/qa-generations.yml) uses
the separate `compiler-g0` seed and `toolchain-g1` and `toolchain-g2`
packages. Each generation includes its Level B and L inputs. The
predecessor builds the next generation, avoiding a dependency on the
output being produced. The initial research profile uses Release without
JIT or the optional DSL parser. Production never depends on research.

Use `qa-generations` to fill missing generations, `qa-generations-fresh`
for an independent self-build and `qa-generations-reuse` to require
verified predecessors and rerun their consumers. Only a fresh run
establishes fresh convergence. MSVC supports the seed and G1 consumer.
Full GEN-01 still requires both engines, including the threaded VM.

## Deployment

Verify the develop commit, normal CI, package readback, snapshot assets and
explicit Deep and daily memory runs before updating the two scheduled workflow
definitions on master. Scheduled jobs resolve develop once and use its exact
source. Master remains the release branch. Deploying a scheduler does not
promote the product or change any release tag.
