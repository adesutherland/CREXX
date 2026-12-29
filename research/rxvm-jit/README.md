# RXVM hot-region research

These experiments support [PERF-JIT-01](../../performance/ROADMAP.md#rxvm-performance-investigation--perf-jit-01). The switch VM detects hot loops and, in a separate mode, hot methods in ordinary RXBIN. The three standalone experiments select regions explicitly and pair LLVM ORC with an ahead-of-time control.

## Which JIT is which?

The research executable is `rxbvm_jit`. Its modes use LLVM ORC to produce
machine code at runtime. The ordinary switch executable `rxbvm` supplies
the stock comparison. Leaving `CREXX_RXVM_JIT` unset in the research
executable supplies a separate control for the cost of building the JIT
hooks into that executable.

| Experiment | How to select it | What one native entry covers |
| --- | --- | --- |
| Early loop prototypes | `CREXX_RXVM_JIT=1` | Recognized bytecode shapes. One exercises integer looping and precise signals. Another looks up a Bounce ball's attribute and returns before the reference and call. |
| Method trace | `CREXX_RXVM_JIT=methods` | Part of one hot method. For Bounce this is one ball's motion and wall tests. The VM normally handles the call and return. `methods-uncached` disables call-site entry caching for comparison. |
| Method plus caller continuation | `methods` with `CREXX_RXVM_JIT_CALLER_LOOP=1` | Two native functions. The first updates the ball. After the VM returns from the method, the second handles a few instructions in the caller. Each ball still crosses the VM boundary. |
| Fused loop | `CREXX_RXVM_JIT=fused` | One native function spans the loop in the caller and the common path of the called bytecode method. It can advance through consecutive balls. A collision transfers to the original bytecode with the method frame active. |
| Full Bounce sweep | `CREXX_RXVM_JIT=sweep` | Extends the fused loop through all four wall tests and the resolved bytecode `intabs` call. The original ball objects carry the state. Each sweep ends at the caller's loop exit. Strict polling includes the instructions in the nested call. |
| General loop | `CREXX_RXVM_JIT=general` | Discovers a loop from its branches and can compile resolved bytecode calls and their returns into the same native function. This covers the complete Bounce sweep, a countdown loop with two method returns, and the same-frame RexxCPS decimal loop. |

**What “fused” means in Bounce.** The caller selects a ball, calls its
update method, uses the returned collision flag, increments the index and
branches to the next ball. Fused mode compiles that sequence together with
the common path inside the method. It borrows storage for the callee and
can call small C helpers inside the native function. With strict polling
it still checks for pending events at each bytecode boundary. On a
collision it can resume inside the method with the earlier writes visible.
The general compiler discovers callee control flow independently of the
caller and the instructions used by the specialized Bounce decoder.

**How to read the benchmark labels.** The previous fused executable is
frozen at `735536db9`. The general compiler and the two fused helper
shortcuts landed together in `c6d1d6412`. Both modes are available in the
latter executable. A comparison against the previous executable includes
the effects of relinking. A comparison between options in the same
executable holds its interpreter layout fixed.

- For **fused**, `FAST_MKREF` and `FAST_RET` independently enable the
  existing-reference and scalar-return shortcuts. “Both” means both are
  enabled. `POLL=strict` is the default. `POLL=header` is a separate
  experiment with different external interrupt timing.
- For **general**, `GENERAL_HEADER=0` enters on the backward branch.
  The default installs an entry at the loop header, covering the first trip
  of subsequent invocations. `GENERAL_DIRECT=1` adds the cached `STRLEN`
  fast path. Integer arithmetic and branches already compile directly
  with either setting. `GENERAL_CALLS=0` selects the same-frame compiler.
  [General cross-call support](vm/README.md#calls-in-a-general-loop).
- For **sweep**, `SWEEP_DIRECT=mkref|ret|both` emits the selected per-ball
  reference or return operation directly. Leave this option unset to run
  the previous sweep in the same executable. The frozen executable for
  this comparison is `3b8a8997d`. Both versions keep strict polling.
  [Reference and return experiment](vm/README.md#specializing-references-and-returns).
- These option names have the prefix `CREXX_RXVM_JIT_`. The
  `profile-20` and `profile-30` settings control interpreter code
  placement at build time. They are independent of JIT mode.

## Standalone controls and the VM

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
bash scripts/crexx-qa.sh interpreter/tests/check_all_inline_compile.crexx "$build"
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
