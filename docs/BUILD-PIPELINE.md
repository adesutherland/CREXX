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
The C `rxc` remains the user default until the Level G transition is approved.
Once those tools are available, `crexx` builds programs and libraries.
[rxbuild](../tools/rxbuild/graph/GRAPH_BUILD.md) schedules declared project
dependencies. GitHub Actions selects hosts and controls publication.

The [package inventory](QA.md#package-owners) describes 13 components per
host. Linux x64 and Apple Silicon also publish VM fixtures. Each host has
its own VM, native plugins and RXBIN reader and writer. The reader and
writer are native libraries. The linked `.rxbin` files they consume can
travel between platforms. Linux produces the shared set, and each host
runs it with its own VM and, where supported, its own Forge backend.

The bootstrap library and the library delivered to users have distinct
roles. A [reviewed seed](qa-bootstrap.md#review-a-selection) can keep
the bootstrap on an older compatible library. Without a pin the producer
follows its input dependencies. The separate [G1 and G2 checks](qa-bootstrap.md#what-a-generation-check-proves)
measure compiler self-build behaviour.

## What does a pass prove?

1. **Delivery.** Each host can publish verified packages independently.
   The snapshot requires the combined [delivery checks](QA.md#hosted-builds).
2. **Package reuse.** Fresh runners compare the 67 expected package digests
   with the successful push and run the installed consumers.
3. **Build reuse.** The same runners check the actual Ninja actions for the
   product and optional targets. Require zero compilations, archive builds,
   links and bytecode generations on all five hosts. Copies are counted
   separately. A package can pass the previous check while this one fails.
4. **VM memory safety.** The VM-only check runs a sealed suite on Linux
   and Apple Silicon. Verify both engines, JIT, Forge and zero compiler
   calls by the suite. Linux also checks leaks. The [qualification schedule](QA.md#what-runs-and-when)
   retains wider overnight and release checks.

For a failure, [select one component](QA.md#select-the-work) and inspect
its plan. Use `require` to expose a missing input, `incremental` to build
missing prerequisites or `clean` to compare against a fresh build.
When a native cache is rejected, compare the compiler identities at build
and capture time before repeating the work. Installing Linux multilib for
the 32-bit width check can change the host compilers.

## Transition to Rexx automation

The installed driver works without Node.js. The current checkout helper
and hosted replay still invoke project JavaScript. The [migration plan](planning/overnight-qa-repair-2026-10-14.md#22-december-2026--rexx-build-automation)
requires Rexx for project scripts and allows C for bootstrap work before
Rexx is available. Verify the complete entry points without Node.js and
Python, including cold setup, repeat builds and error recovery.
