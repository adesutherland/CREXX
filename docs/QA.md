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
| Pull request or develop | Independent Release product builds, smoke, CodeQL and Linux Debug optimizer checks. The optimizer job expands for compiler, assembler, IR, VM or linker changes. Direct compiler source changes also run the legacy C checks. |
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

Only the develop push publisher can write the repository-linked Linux x64
GitHub Packages in this workflow. The bootstrap archive uses the CMake bootstrap
component. The product archive contains the qualified core ZIP's bin directory,
including the toolchain and libraries. Use the actual snapshot or release
downloads for distribution.

The [exchange action](../.github/actions/qa-package/action.yml) resolves a
content tag to an OCI digest, verifies the archive's GitHub attestation against
the develop build workflow, and validates the [inventory](../scripts/qa-package.py)
before exposing a fresh prefix. The key includes source tree entries, pinned
submodules, external parser revision, package role and Linux build profile.
Documentation and research edits alone preserve the key. The examples tree
includes the grammar compiled into rxpp, so its changes invalidate the key. The profile
must change for incompatible build settings. Release AOT launchers require
compatible processor features. The CMake importer also checks host ABI, RXBIN,
catalogue, JIT and every bootstrap file. Bytecode for provider tests must match
the paired bootstrap.

A missing, stale, incompatible or damaged package falls back to source.
Linux Debug can import the host producers. The daily memory jobs can also reuse
ordinary provider bytecode. The book job can use the production programs and
libraries while rebuilding the listings and book converter from the selected
source. The Release producer, independent parallel builds and native objects
under sanitizer testing remain fresh. A publish job must attest, upload, pull
by digest, compare and inspect both archives. It cannot pass on a cache miss.

## Deployment

Verify the develop commit, normal CI, package readback, snapshot assets and
explicit Deep and daily memory runs before updating the two scheduled workflow
definitions on master. Scheduled jobs resolve develop once and use its exact
source. Master remains the release branch. Deploying a scheduler does not
promote the product or change any release tag.
