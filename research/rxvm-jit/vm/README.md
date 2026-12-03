# Automatic hot loops in the switch VM

`rxbvm_jit` runs ordinary RXBIN. With the JIT enabled, it counts direct branches taken to the same or an earlier instruction in the current procedure and frame. Once a site reaches its threshold, it checks whether it can lower the loop and whether every external entry passes through the header. LLVM ORC then builds a native function from the decoded bytecode operands. The research switch dispatch calls it directly through a private entry. Each execution owns its profiles and generated code. The serialized bytecode and the prepared instruction words retain their original opcodes.

The first lowering covers an in-place local integer increment by a positive literal, a conditional branch around a literal-name `SIGNAL` carrying that register, and a conditional backedge with a literal bound. It validates branch, handler, procedure and supported jump-table targets across the module. For this four-instruction shape, excluding every other entry into the interior proves the header dominates the latch. An unresolved transfer or table conservatively blocks the proof. A site that fails selection continues in the interpreter.

The native function polls before each original instruction. It returns the live integer and canonical instruction address on every exit. On a native raise, the VM commits the completed increments, copies the full Rexx payload and enters ordinary signal dispatch with the original raising PC and post-signal continuation. A pending event exits before the selected instruction. Arithmetic overflow exits before the failing increment so the interpreter can apply its usual signal semantics. The VM checks the current register binding on every native entry.

## Build and run the tests

Use a CMake-configured LLVM installation with the native target, ORC and optimization passes. The executable uses the ordinary switch core and the selected handler panel. Its separate site profile requires a build with ordinary VM profiling disabled.

```sh
# Run from the checkout. Set LLVM_CONFIG to the matching llvm-config if needed.
build=$(mktemp -d)
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Debug \
    -DCREXX_RXVM_JIT_TEST=ON -DCREXX_VM_PROFILING=OFF \
    -DLLVM_DIR="$("${LLVM_CONFIG:-llvm-config}" --cmakedir)"
cmake --build "$build" --target rxas rxbvm rxbvm_jit test_rxvm_jit_native_exits
# On POSIX hosts, also build the external-signal test executable.
cmake --build "$build" --target rxbvm_jit_async
ctest --test-dir "$build" -R '^rxvm_jit_' --output-on-failure
```

`rxvm_jit_hot_signals` assembles each test image once. It compares the stock switch VM with the research VM disabled, enabled, and enabled with a threshold above the workload's heat. It checks caller-handler skip and unwind, the signal payload's integer and nested attribute, canonical origin, and the source location and process status of an unhandled signal. It requires the expected graph refusals, an unsupported loop and a compiled site whose aliased register prevents native entry. `rxvm_jit_native_exits` independently exercises generated code with deterministic pending-event polls at each instruction and checks overflow after earlier writes.

On POSIX hosts, `rxvm_jit_async_signal` sends a real `SIGUSR1` from a parent process. A test-only rendezvous places delivery after the third increment and before the following branch. The OS handler publishes the pending bit. The VM's ordinary dispatcher invokes the Rexx handler with the address of the branch to resume. That branch then leads to an explicit Rexx `SIGNAL`, which carries the committed counter and identifies its own instruction. The test checks both origins, one delivery of each event, the final counter and the native interrupt exit. The timed executable omits the rendezvous.

## Read a site profile

```sh
CREXX_RXVM_JIT=1 CREXX_RXVM_JIT_PROFILE="$build/sites.csv" \
    "$build/bin/rxbvm_jit" path/to/program.rxbin
```

Pass the program's usual libraries, provider paths and arguments. Give each process its own output path. The VM writes a CSV when it disposes the site's execution state. The threshold defaults to 32 interpreted taken backedges and can be changed with `CREXX_RXVM_JIT_HOT_THRESHOLD`. A site key consists of the module, procedure, header PC and latch PC. All PCs are decimal word offsets in the canonical module. Match them against the disassembly of the **same RXBIN**.

| Profile fields | Interpretation |
| --- | --- |
| `taken_backedges`, `hot_threshold` | Observed transfers in the interpreter. Sort refused sites by the former to find frequently missed loops. Compiled iterations are accounted for separately. |
| `decision`, `reason` | A cold site stays below threshold. A hot site can compile, fail code generation, lack a supported lowering, or fail the graph proof. Shape selection happens first, so `unsupported-loop-shape` leaves graph eligibility undetermined. |
| `blocked_target_pc` | The interior instruction reached by a disqualifying branch, handler, procedure or table entry, when known. A cold edge in the graph can block a very hot loop. |
| `compiled`, `entries`, `native_iterations` | Compilation succeeded, native code was entered, and integer increments were actually committed, respectively. A compiled site can have zero entries. |
| `exits`, `normal_exits`, `signals`, `interrupts`, `guards` | Total native returns and their outcomes. `signals` counts native raises. `interrupts` counts returns for pending events. `guards` counts native guard exits. |
| `runtime_guards` | The VM declined entry to a compiled site because the live register binding or representation required interpreter handling. |

The census covers executed direct backwards branches in eligible switch dispatch. It measures frequency. A cycle profile is needed to estimate the cost of a site and its callees. Module relinking retires the execution's JIT state. Debug execution, interrupt handlers and sparse workers run in the interpreter. Threaded dispatch, compile-failure injection, and performance break-even remain open in the [roadmap](../../../performance/ROADMAP.md#rxvm-performance-investigation--perf-jit-01).
