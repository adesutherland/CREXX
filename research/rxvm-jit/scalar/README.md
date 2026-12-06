# Bounce scalar-loop feasibility control

This is a non-representative, isolated comparison of two integer regions from
`tests/benchmarks/awfy_bounce.crexx`. The maintained Level B matrix remains the
production measurement route. The fixtures derive from the SOM benchmark suite
under [the MIT license](../LICENSE-SOM-MIT.txt).

- `random COUNT SEED` performs COUNT updates of the original recurrence and
  returns the last seed and the sum of the updated seeds.
- `bounce COUNT X Y VX VY` advances one ball. Each overshoot clamps the
  position and reverses its velocity. A simultaneous overshoot on both axes
  counts once. Landing exactly on a boundary leaves the velocity alone.
  Each result includes both positions, both velocities and the bounce count.

Inputs use signed decimal text of at most eight characters. COUNT is 0 through
20,000,000. SEED is 0 through 1,000,000, including the original 74,755. X and Y
are 0 through 500. VX and VY are −150 through 149, the original initial range.
These bounds make the operations and the accumulated results exact in signed
64-bit integers. At an overshoot, the initial position bound and induction
through clamping prove the velocity points towards the overshoot, so negation
has the same result as the original branch-specific signed absolute value.

## Build

Copy the [research sources](../README.md) to scratch first. Run from this
directory with the absolute tool/import directories for the installed cREXX
artifacts.

```sh
LLVM_CONFIG=llvm-config-21 ./build-native.sh
CREXX_TOOL_BIN=/absolute/path/to/installed/bin ./build-rxvm.sh
```

On macOS set LLVM_CONFIG to the LLVM 23 llvm-config. The native script defaults
to clang and clang++ from llvm-config's reported bin directory. Set CLANG_C and
CLANG_CXX if the matching LLVM installation keeps Clang elsewhere. The script
selects native CPU flags on AArch64 and x86-64. Generate each host's objects and
IR locally. The cREXX script accepts CREXX_IMPORT_PATH when the compiler
imports live outside CREXX_TOOL_BIN and leaves both generated RXAS files
available for inspection.

The same two C bodies are compiled at `-O3` for AOT and emitted as textual LLVM
IR with the Clang LLVM passes disabled. `jit` parses the selected kernel's
locally generated IR, verifies the module, runs LLVM's per-module O3 pipeline,
and materializes the entry point on lookup. It requires a local definition and
a distinct entry address. `aot` selects the linked kernel. Runtime arguments,
observable outputs and a separate kernel object keep the work in each timed
call. The single-threaded driver disposes of LLJIT after its two calls and
compares both outputs with its reference calculation.

## Check and run

```sh
export CREXX_TOOL_BIN=/absolute/path/to/installed/bin
export RXVM_UNDER_TEST="$CREXX_TOOL_BIN/rxvm"
export CREXX_LIBRARY="$CREXX_TOOL_BIN/library.rxbin"
./verify-loops.sh

./jit_loops aot random 2000000 74755
./jit_loops jit random 2000000 74755
"$RXVM_UNDER_TEST" random.rxbin "$CREXX_LIBRARY" -a 2000000 74755

./jit_loops aot bounce 2000000 192 342 -27 83
./jit_loops jit bounce 2000000 192 342 -27 83
"$RXVM_UNDER_TEST" bounce.rxbin "$CREXX_LIBRARY" -a 2000000 192 342 -27 83
```

The verification script checks 13 result cases in each mode, including zero
and one step, a full 65,536-state seed cycle, both directions on each wall,
simultaneous hits, strict boundary comparisons, and two batches of two
million iterations. It checks six input rejections in each mode. The native
driver also compares both timed invocations with an independent calculation.

For each invocation the program starts both timed calls from the same input.
AOT and JIT report the time inside each bulk call, including call/return, in
monotonic nanoseconds. JIT reports ORC/native-target setup, IR buffer
acquisition, parse and verification, O3 optimization, module registration,
lookup and machine-code materialization, and teardown independently. The VM
emits the two in-process loop times in microseconds from the library's
time-of-day clock. Use a full batch for timing, since tiny count checks
exercise correctness and may reach the timer resolution. Process wall time
would also include runtime loading, input parsing, output, and native oracle
work. AOT compiler time is outside the executable.

A first-result JIT estimate adds setup through materialization to the first
native call. A simple crossover estimate divides that setup cost by the
measured warm per-iteration time saved against the matching RXVM loop. The
regions are manually selected scalar equivalents. The timed bodies operate on
scalar state. A future VM integration would require a guard and proof of state
transfer, numeric and error semantics, TRACE, signals and exits. JIT failure
terminates the native control with an error. The stock VM fixture runs the
same guarded workload independently.

When comparing the two native modes, inspect the machine code as well as the
optimization level. Clang sets its SLP vectorization policy in the frontend,
while the LLVM PassBuilder library has its own defaults. For this ball-step
kernel, enabling SLP in the library or passing `-fno-slp-vectorize` to Clang
can reproduce the opposite lowering. AOT versus ORC timings with different
lowerings include that code-generation choice.
