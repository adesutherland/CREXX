# Automatic hot loops in the switch VM

`rxbvm_jit` runs ordinary RXBIN. With the JIT enabled, a handler records a branch when it selects the same or an earlier instruction. After the normal interrupt check, the VM verifies that execution reached that target in the same frame and image and counts the direct backedge. Once a site reaches its threshold, it checks whether it can lower the loop and whether every external entry passes through the header. LLVM ORC then builds a native function from the decoded bytecode operands. The research switch dispatch calls it directly through a private entry. Each execution owns its profiles and generated code. The serialized bytecode and the prepared instruction words retain their original opcodes.

The first lowering covers an in-place local integer increment by a positive literal, a conditional branch around a literal-name `SIGNAL` carrying that register, and a conditional backedge with a literal bound. It validates branch, handler, procedure and supported jump-table targets across the module. For this four-instruction shape, excluding every other entry into the interior proves the header dominates the latch. An unresolved transfer or table conservatively blocks the proof. A site that fails selection continues in the interpreter.

The counted-loop lowering handles `IGT`, `BRT` and the in-bounds form of `MINLINKATTR1` when the following `MKREF` uses the selected attribute. It derives register numbers, the index offset and branch targets from the bytecode. LLVM reads the actual attribute pointer so subsequent references and writes observe the same storage as the interpreter. The VM performs growth and handles an invalid index or overflow at the original attribute instruction. The loop latch, reference construction and method call stay interpreted.

Both lowerings poll before each original native operation. A pending external event exits before the selected instruction. The exit supplies the canonical address and the state committed up to that point. A synchronous raise in the integer loop uses the original raising PC, full Rexx payload and post-signal continuation. Arithmetic overflow exits before the failing increment so the interpreter can apply its usual condition semantics.

## Build and run the tests

Use a CMake-configured LLVM installation with the native target, ORC and optimization passes. The executable uses the ordinary switch core and the selected handler panel. Its separate site profile requires a build with ordinary VM profiling disabled.

```sh
# Run from the checkout. Set LLVM_CONFIG to the matching llvm-config if needed.
build=$(mktemp -d)
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Debug \
    -DCREXX_RXVM_JIT_TEST=ON -DCREXX_VM_PROFILING=OFF \
    -DLLVM_DIR="$("${LLVM_CONFIG:-llvm-config}" --cmakedir)"
cmake --build "$build" --target rxas rxbvm rxbvm_jit test_rxvm_jit_native_exits benchmark_awfy_bounce_opt_artifact
# On POSIX hosts, also build the external-signal test executable.
cmake --build "$build" --target rxbvm_jit_async
ctest --test-dir "$build" -R '^rxvm_jit_' --output-on-failure
```

`rxvm_jit_hot_signals` assembles each test image once. It compares the stock switch VM with the research VM disabled, enabled, and enabled with a threshold above the workload's heat. It checks caller-handler skip and unwind, the signal payload's integer and nested attribute, canonical origin, and the source location and process status of an unhandled signal. It requires the expected graph refusals, an unsupported loop and a compiled site whose aliased register prevents native entry. `rxvm_jit_native_exits` independently exercises generated code with deterministic pending-event polls at each instruction and checks overflow after earlier writes.

On POSIX hosts, `rxvm_jit_async_signal` sends a real `SIGUSR1` from a parent process. A test-only rendezvous places delivery after the third increment and before the following branch. The OS handler publishes the pending bit. The VM's ordinary dispatcher invokes the Rexx handler with the address of the branch to resume. That branch then leads to an explicit Rexx `SIGNAL`, which carries the committed counter and identifies its own instruction. The test checks both origins, one delivery of each event, the final counter and the native interrupt exit. The timed executable omits the rendezvous.

`rxvm_jit_attribute_prefix` writes through a reference to an externally bound attribute, grows the array through the interpreter, and verifies that an extra entry blocks compilation. `rxvm_jit_stock_bounce` runs the existing optimized Bounce image on the stock and research VMs. It checks the result, the number of native attribute selections, and the branch taken when each sweep finishes.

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
| `region_kind`, `attribute_links`, `around_exits` | The recognized lowering and its completed native attribute selections and loop-exit branches. `native_iterations` stays zero when only a prefix of the loop ran natively. |
| `attribute_pc`, `exit_pc`, `taken_pc` | For an attribute prefix these identify the guarded lookup, the original `MKREF` that consumes a successful lookup, and the continuation beyond the loop. |

The census covers executed direct backwards branches in eligible switch dispatch. It measures frequency. A cycle profile is needed to estimate the cost of a site and its callees. Module relinking retires the execution's JIT state. Debug execution, interrupt handlers and sparse workers run in the interpreter. Threaded dispatch, compile-failure injection, and performance break-even remain open in the [roadmap](../../../performance/ROADMAP.md#rxvm-performance-investigation--perf-jit-01).
