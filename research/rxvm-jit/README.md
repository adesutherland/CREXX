# RXVM hot-region research

These experiments support [PERF-JIT-01](../../performance/ROADMAP.md#rxvm-performance-investigation--perf-jit-01). The switch VM detects hot loops and, in a separate mode, hot methods in ordinary RXBIN. The three standalone experiments select regions explicitly and pair LLVM ORC with an ahead-of-time control.

| Directory | Experiment |
| --- | --- |
| [`vm`](vm/README.md) | Runtime loop and method compilation in unchanged Bounce and RexxCPS, including control-flow discovery, direct LLVM operations, canonical VM helpers, precise exits and per-site refusal profiles |
| [`bridge`](bridge/README.md) | Level B AWFY Bounce adaptation with one explicit RXPA call per repetition and the original Rexx RNG and object construction |
| [`scalar`](scalar/README.md) | Standalone Bounce RNG and one-ball scalar loops, with equivalent Level B fixtures |
| [`decimal`](decimal/README.md) | Standalone RexxCPS decimal string increment using shared decNumber helpers, with a Level B fixture |

Build the VM experiment from the checkout using its [CMake instructions](vm/README.md). For the three standalone experiments, copy the sources to a temporary directory and follow the build recipe in each copied directory.

```sh
# Run from the CREXX checkout.
CREXX_REPO="$(pwd -P)"
scratch="$(mktemp -d "${TMPDIR:-/tmp}/crexx-rxvm-jit.XXXXXXXX")"
cp -R "$CREXX_REPO/research/rxvm-jit/." "$scratch/"
printf '%s\n' "$scratch"
```

Use one process and one worker per invocation. Generate LLVM input locally from these sources and use a matching Clang and LLVM installation. The runners execute LLVM IR or bitcode from their experiment directory or an explicit path, with the ordinary privileges of the invoking user. Use only the artifacts you generated.

## All-inline VM compilation check

The sparse-worker opcode bodies share a C function with ordinary dispatch.
The literal all-inline panel exercises both expansions and detects duplicate
local labels even when the default placement leaves the handlers outlined.

From the checkout, use a prepared single-config Ninja or Makefile build with
GCC or Clang. Export its compile commands if needed. The check uses the real
compiler-selected VM core command, selects all-inline and checks C syntax
without generating an object or changing the build's handler panel.

```sh
cmake -S . -B "$build" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
python3 interpreter/tests/check-all-inline-compile.py "$build"
```

For other generators or compiler command styles, set `inline_build` to a
separate build directory and use the literal panel option.

```sh
cmake -S . -B "$inline_build" -DCREXX_VM_HANDLER_PANEL=all-inline
cmake --build "$inline_build" --config Release --target rxvm
```

The `rxasstringtests` fixture covers the affected string instructions at
runtime.

The Bounce-derived sources carry the [SOM/AWFY MIT notice](LICENSE-SOM-MIT.txt). The decimal probe uses the checkout's vendored decNumber under the [ICU license](../../interpreter/rxvmplugin/rxvmplugins/mc_decimal/decnumber/ICU-license.html). The repository [MIT license](../../LICENSE) applies to cREXX code. Remove scratch products and measurements after inspection.
