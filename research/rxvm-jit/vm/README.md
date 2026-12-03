# Runtime compilation in the switch VM

`rxbvm_jit` runs ordinary RXBIN. With the JIT enabled, a handler records a branch when it selects the same or an earlier instruction. After the normal interrupt check, the VM verifies that execution reached that target in the same frame and image and counts the direct backedge. Once a site reaches its threshold, it checks whether it can lower the loop and whether every external entry passes through the header. LLVM ORC then builds a native function from the decoded bytecode operands. The research switch dispatch calls it directly through a private entry. Each execution owns its profiles and generated code. The serialized bytecode and the prepared instruction words retain their original opcodes.

The first lowering covers an in-place local integer increment by a positive literal, a conditional branch around a literal-name `SIGNAL` carrying that register, and a conditional backedge with a literal bound. It validates branch, handler, procedure and supported jump-table targets across the module. For this four-instruction shape, excluding every other entry into the interior proves the header dominates the latch. An unresolved transfer or table conservatively blocks the proof. A site that fails selection continues in the interpreter.

The counted-loop lowering handles `IGT`, `BRT` and the in-bounds form of `MINLINKATTR1` when the following `MKREF` uses the selected attribute. It derives register numbers, the index offset and branch targets from the bytecode. LLVM reads the actual attribute pointer so subsequent references and writes observe the same storage as the interpreter. The VM performs growth and handles an invalid index or overflow at the original attribute instruction. The loop latch, reference construction and method call stay interpreted.

`CREXX_RXVM_JIT=methods` selects a separate method-entry experiment. It counts calls that reach the first instruction after a receiver check and numeric setup. Once hot, it decodes up to 64 instructions through forward `BRF` targets. The supported path reads integer fields on the receiver, adds with overflow checking, writes fields, and compares values with literals. LLVM ORC compiles the register numbers, field indices, constants and continuations from that RXBIN. A branch falling through returns to its original bytecode. The VM also owns the method call, its frame, numeric setup and return. The switch can still interpret a direct branch into the original method body.

All three lowerings poll before each native bytecode operation. Method code loads the VM's pending word directly. If an external event is pending, it exits before the selected instruction, leaving earlier field writes and register bindings visible. A synchronous raise in the integer loop supplies the original raising PC, full Rexx payload and post-signal continuation. On integer overflow the method resumes at the failing add and the VM raises the condition. The same fallback preserves value ownership when a destination requires payload cleanup.

## Build and run the tests

Use a CMake-configured LLVM installation with the native target, ORC and optimization passes. The executable uses the ordinary switch core and the selected handler panel. Its separate site profile requires a build with ordinary VM profiling disabled.

On a memory-constrained AArch64 guest, check the C compiler as well as the LLVM package. A guest with 9.2 GiB RAM and 4 GiB swap killed GCC 15 under memory pressure while it compiled the research dispatch translation unit at Release `-O3`, even with a single build job. Clang 21 built both the stock and research VMs on that guest.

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

`rxvm_jit_method_bounce` checks both returns and collision exits for every ball in an unmodified workload repetition. `rxvm_jit_method_fields` checks writes to an externally bound field against stock interpretation. It also forces an overflow after a write. The caller's Rexx handler sees the original add's PC and the committed field. Skipping the add preserves its destination. The POSIX `rxvm_jit_method_signal` test interrupts just after a field store, checks that the Rexx handler sees the new value and exact continuation, then verifies the remaining calls.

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
| `method_visits`, `method_side_exits` | In `methods` mode the threshold counts calls reaching the checked prologue. A side exit resumes at a forward branch's fallthrough. A normal exit resumes at the original `RET`. |

The loop census covers executed direct backwards branches. The method census covers eligible prologues. Both measure frequency. A cycle profile is needed to estimate the cost of a site and its callees. Module relinking retires the execution's JIT state. Debug execution, interrupt handlers and sparse workers run in the interpreter. Threaded dispatch and compile-failure injection remain open in the [roadmap](../../../performance/ROADMAP.md#rxvm-performance-investigation--perf-jit-01).
