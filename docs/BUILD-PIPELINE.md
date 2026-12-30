# How cREXX builds and reuses components

For an installed program, start with [installing and running cREXX](../INSTALL-RUN.md).
For a checkout, follow [developer builds](qa-bootstrap.md#developer-builds).
The [operator guide](../agents/build-steward/NOTES.md) covers publication,
replay and recovery.

## Which work belongs on each machine?

| Change | Build and test | Reuse |
| --- | --- | --- |
| Program, example or book | Use the installed `crexx` driver for a program. Use the `app-fast` or `docs` preset for repository work. | Compatible host tools and libraries |
| Standard library | Use `lib-dev` and target `library` for B or `rxfnsg` for G. Exercise a consumer of the result. | Imported compilers and VM |
| Compiler or Level L tool | Use `compiler-debug` for the changed producer. Check generated code and an independent consumer. | Unchanged prerequisites, subject to the seed checks |
| VM or native plugin | Build for the target ABI. Exercise the changed native code with verified bytecode. | Prepared test images and their matching libraries |

For example, after [importing host tools](qa-bootstrap.md#import-verified-host-tools-once),
run these commands at the checkout root for a Level B library edit.

```sh
cmake --preset lib-dev
cmake --build --preset lib-dev --target library
```

Keep the build directory. Repeat the second command with unchanged inputs
to check that no compiler runs. A skipped build says nothing about the
correctness of the library. Run the [focused tests](qa-bootstrap.md#edit-and-check-one-task)
before handing it back.

## Who decides what to build?

CMake and Ninja prepare the native tools and the initial Rexx toolchain.
The public `rxc` dispatcher selects `rxc-b`, `rxc-g` or `rxc-c`. Products
built through the dispatcher track the inputs of the available compilers,
even when the dispatcher itself is unchanged. The C compiler `rxc-legacy`
is an optional target.
Once those tools are available, `crexx` builds programs and libraries.
[rxbuild](../tools/rxbuild/graph/GRAPH_BUILD.md) schedules declared project
dependencies. GitHub Actions selects hosts and controls publication.

[Hosted QA](QA.md#reusing-build-inputs) builds portable bytecode once on
Apple Silicon. Every selected host verifies the manifest and uses the
existing CMake graph to stage the images and build native products.
A clean bootstrap remains a separate check. Use
[GEN-01](qa-bootstrap.md#what-a-generation-check-proves) for compiler
convergence. For a failed build inspect the first failed command, compare
the portable source identity and check the receiving host’s dependencies.

## Pure-Rexx build and CI automation

The installed driver, developer checkout presets (`scripts/crexx_dev.crexx`),
shared CTest fixture and hygiene validators, portable export, installer
packaging, snapshot publication and recovery, and CSV runtime
qualification all run in pure Level B Rexx, bootstrapped on a clean machine
solely via the single-file ISO C99 Stage-0 launcher (`scripts/crexx-qa.sh` /
`tools/bootstrap/crexx_dev_boot.c`) with zero Python and zero `setup-node` /
`setup-python` workflow dependencies. Browser/UI ES modules under `web/ui/`
and `examples/ui/` remain client application assets. Component CTest
drivers build in [Rexx](qa-bootstrap.md#developer-builds). The
[migration plan](planning/overnight-qa-repair-2026-10-14.md#22-december-2026--rexx-build-automation)
lists checks outside the registered suites.
