# Runtime compilation in the switch VM

`rxbvm_jit` runs ordinary RXBIN. With the JIT enabled, a handler records a branch when it selects the same or an earlier instruction. After the normal interrupt check, the VM verifies that execution reached that target in the same frame and image and counts the direct backedge. Once a site reaches its threshold, it checks whether it can lower the loop and whether every external entry passes through the header. LLVM ORC then builds a native function from the decoded bytecode operands. The research switch dispatch calls it directly through a private entry. Each execution owns its profiles and generated code. The serialized bytecode always retains its original opcodes. The fused-loop experiment installs a temporary private instruction in the prepared switch image.

The first lowering covers an in-place local integer increment by a positive literal, a conditional branch around a literal-name `SIGNAL` carrying that register, and a conditional backedge with a literal bound. It validates branch, handler, procedure and supported jump-table targets across the module. For this four-instruction shape, excluding every other entry into the interior proves the header dominates the latch. An unresolved transfer or table conservatively blocks the proof. A site that fails selection continues in the interpreter.

The counted-loop lowering handles `IGT`, `BRT` and the in-bounds form of `MINLINKATTR1` when the following `MKREF` uses the selected attribute. It derives register numbers, the index offset and branch targets from the bytecode. LLVM reads the actual attribute pointer so subsequent references and writes observe the same storage as the interpreter. The VM performs growth and handles an invalid index or overflow at the original attribute instruction. The loop latch, reference construction and method call stay interpreted.

`CREXX_RXVM_JIT=methods` selects a separate method-entry experiment. It counts calls that reach the first instruction after a receiver check and numeric setup. Once hot, it decodes up to 64 instructions through forward `BRF` targets. The supported path reads integer fields on the receiver, adds with overflow checking, writes fields, and compares values with literals. LLVM ORC compiles the register numbers, field indices, constants and continuations from that RXBIN. A branch falling through returns to its original bytecode. The VM also owns the method call, its frame, numeric setup and return. The switch can still interpret a direct branch into the original method body.

All lowerings poll before each native bytecode operation. Method and caller code load the VM's pending word directly. If an external event is pending, the region exits before the selected instruction, leaving earlier field writes and register bindings visible. A synchronous raise in the integer loop supplies the original raising PC, full Rexx payload and post-signal continuation. On integer overflow the method resumes at the failing add and the VM raises the condition. The same fallback preserves value ownership when a destination requires payload cleanup.

The method probe runs after the numeric prologue succeeds. The first visit
from a direct call validates the caller's saved return address against the
linked call instruction and its resolved callee. Later visits can reuse the
compiled entry keyed by that call site, callee and entry PC. Calls at different
sites share the callee's warmup count. Relinking retires the cache with its
code and the execution continues in the interpreter. Set
`CREXX_RXVM_JIT=methods-uncached` for a comparison that uses the same
binary and prologue but looks up each method by callee.

Two options test the boundaries of a direct method call independently.

- `CREXX_RXVM_JIT_CALL_HANDOFF=1` with `CREXX_RXVM_JIT=methods` looks
  up a warm method after `CALL1` has created the callee frame and bound its
  receiver. On a hit, the VM checks the receiver and applies the method's
  original `NUMSCI` settings directly. It can deliver an interrupt at the
  original receiver check, numeric setup or first body instruction.
  An uncached callee or uninitialized receiver takes the ordinary path.
- `CREXX_RXVM_JIT_CALLER_LOOP=1` can run alone or alongside method
  compilation. After a normal `RET` has installed the return value, restored
  the caller's numeric context and released the callee frame, the VM counts
  visits to the result branch. At a hot, eligible site, LLVM compiles the
  result branch, optional integer count, index increment and branch, and
  the following bound test and in-bounds attribute lookup. The generated
  function updates the live caller frame in instruction order and resumes at
  `MKREF` or the loop exit. Growth, overflow and destinations requiring
  cleanup resume at the responsible instruction. The next reference, call
  and return still execute in the VM.

## Why separate method and caller regions save little time

The common trip starts in the interpreter. It constructs a reference to
the next ball, binds the receiver, sets its status, and activates a real
`CALL1` frame. The numeric context has to be ready before the method can
observe it. LLVM handles the coordinate arithmetic and wall tests. The
longest path retires 27 RXVM instructions and resumes at the original
`RET`. A wall hit can leave the method after 15, 19, 23 or 27 instructions.
The interpreter then handles the collision, calls the bytecode `intabs`
helper, and finishes the method. There is no native re-entry later in
that invocation.

Once `RET` has restored the caller, a second LLVM function retires four
to six bytecodes. It processes the result and reaches either the next
`MKREF` or the end of the sweep. Each warm ball update therefore enters
generated code twice. Neither entry can advance through a second ball.
The caller cache reduces lookup cost. Both entries still prepare native
state and validate an exit, and the VM still owns reference lifetime,
frame activation and return cleanup.

The matched instruction census and sampled native addresses answer
different questions. The former credits many cheap arithmetic, binding
and branch operations to the JIT. Sampling still places most execution
in the VM. In particular, the caller wrapper can cost more sampled time
than the short block it invokes. A guard that never fails still executes
its check. Signal-free experiments that omit polls or payload checks can
measure the resulting headroom, including changes in LLVM's instruction
selection. Those experiments lose precise interrupt delivery or cleanup
semantics. Keep both in the regular VM.

The existing packed Bounce kernel provides a comparison for LLVM itself.
It executes every sweep through one native entry, works on contiguous
integers, and can be run through either ORC or ahead-of-time compilation.
Both variants verify the same final fields and per-sweep collision counts.
This demonstrates what a wide native loop can achieve under a simpler
representation and interrupt contract. Its speedup cannot be assigned
to widening the region alone. [Packed kernel experiment](../bridge/README.md).

## A single native entry across a bytecode call

Set `CREXX_RXVM_JIT=fused` to count taken backedges and try the cross-call
loop decoder. It recognizes a counted traversal of an attribute array and a
resolved, same-module, single-receiver bytecode method with a supported
integer body. An entry into the middle of the caller region disqualifies it.
A compiled site replaces the prepared header's bound test with a private
opcode. Both the index increment and the backedge execute in the LLVM
function. The next receiver can therefore be updated before control returns
to the interpreter. Cross-call tracing with reconstructible frames has
published precedent. [Gal et al., PLDI 2009, sections 3.1–3.3](https://doi.org/10.1145/1542476.1542528).

The generated path borrows a callee frame's value storage across trips.
Small VM helpers carry out reference binding, call setup, the receiver and
numeric prologue, and return-value transfer. The checked integer body uses
the static decNumber provider and can defer synchronizing its decimal cache
until an exit activates the child. An unrecognized provider takes the normal
VM path. A collision transfers to the
original bytecode with the child frame active. An arithmetic guard transfers
before the offending operation, preserving the child's earlier writes and
aliases so the usual instruction raises the synchronous Rexx condition.
The experiment targets one resolved call. Collision handlers that call
`intabs` still run through the interpreter.

### Measuring a complete Bounce sweep

Set `CREXX_RXVM_JIT=sweep` on the research executable. The existing fused
caller still owns the per-ball backedge. LLVM additionally compiles the
four collision arms, their resolved `intabs` bytecode, and the remainder
of the update method. The caller's step loop invokes this region once per
warm sweep. It reads and writes the original objects, uses strict polls
at each reached bytecode in all three frames, and restores the correct
frame and instruction on exit. The explicit overflow signal in `intabs`
returns to its original instruction for normal VM delivery. A cold frame
or unsupported shape can take the ordinary interpreter path.

For the full-sweep timing comparison use the existing reference and return
shortcuts in both fused modes. From the Release build's `bin` directory:

```sh
export CREXX_PROVIDER_PATH="$PWD/providers"
export CREXX_RXVM_JIT_FAST_MKREF=1 CREXX_RXVM_JIT_FAST_RET=1
image=../tests/benchmarks/benchmark_awfy_bounce_opt.rxbin
./rxbvm "$image" library.rxbin -a 3200
CREXX_RXVM_JIT=fused CREXX_RXVM_JIT_POLL=strict ./rxbvm_jit "$image" library.rxbin -a 3200
CREXX_RXVM_JIT=sweep ./rxbvm_jit "$image" library.rxbin -a 3200
```

The site CSV uses `region_kind=fused-sweep`. `native_iterations` counts
ball updates completed, `fused_sweep_completed` counts sweep-end exits,
and `fused_collision_x_high`, `fused_collision_x_low`,
`fused_collision_y_high` and `fused_collision_y_low` count completed wall
arms. A ball hitting two walls counts once in `fused_collided_balls`
and once in `fused_corner_balls`. `fused_sweep_abs_exits` counts exits
inside the library frame. The native address map uses the fused symbol
prefix for both fused modes. Use the map and object from the same run.
Separate tests check all final fields, per-sweep
collision counts, overflow, and actual OS signal delivery at both frame depths.

The canonical run creates 100 ordinary ball objects and executes 50 sweeps
per repetition. For whole-program timings, run its unchanged optimized
RXBIN in a fresh process and verify the benchmark result of 1331.
For a separate phase measurement, instrument the compiler-emitted RXAS,
assemble it with the same assembler options, and use the same runtime
library, stock executable and JIT executable as the canonical comparison.

```sh
python3 -B "$repo/research/rxvm-jit/vm/bounce_phase.py" \
    "$build/tests/benchmarks/benchmark_awfy_bounce_opt.rxas" "$scratch/phase.rxas"
"$build/bin/rxas" -o "$scratch/phase" "$scratch/phase"
(cd "$build/bin" && ./rxbvm "$scratch/phase.rxbin" library.rxbin -a 3200)
```

Each `BOUNCE_PHASE` line gives process CPU ticks spent in setup and then
in all 50 sweeps for that repetition. Divide each sum by the reported
`BOUNCE_CLOCK` ticks per second. Three new local slots in the caller hold
the timestamps. There are no new instructions in the per-ball loop or
in either callee. The clock and output after the final sweep precede the
method return. Use elapsed process time from the unchanged image for
whole-program speedup. To sample the stock executable on Linux, launch it
with the GDB sampler below and leave `CREXX_RXVM_JIT_CODE_MAP` unset.

In the two-host comparison the sweeps dominated stock execution. Covering
the collisions improved both sweep time and whole-program time beyond
the earlier fused implementation. The standard workload fell short of
the 2× whole-program hypothesis on both hosts. Native sampling identified
the per-instruction VM adapter, reference construction and scalar-return
transfer as major remaining costs. The ordinary profiled workload
completed its sweeps without restoring an interpreted callee frame.

### Specializing references and returns

With `CREXX_RXVM_JIT=sweep`, set `CREXX_RXVM_JIT_SWEEP_DIRECT` to
`mkref`, `ret` or `both` to emit the corresponding common path in LLVM.
Leave it unset for the preceding full-sweep implementation. Keep both
`FAST` switches enabled in each timing configuration so the VM fallbacks
are comparable. The outer loop and the nested `intabs` return retain their
existing implementation.

The generated `MKREF` checks that the selected ball occupies the original
attribute slot and has a valid reference identity. It preserves aliases to
the caller's destination and adjusts the outgoing and incoming retains
when the payload changes. Creating an identity or releasing the last
retain goes through the VM. The generated method `RET` copies a scalar to
the caller’s result. The callee retains its value and both cells retain their storage identities.
Cells with owned storage or references use the ordinary transfer. Both
instructions poll before committing. The following poll sees the completed
operation and the correct active frame.

To measure the whole program, compare stock, the frozen preceding JIT
and the candidate on the same RXBIN and library, including fresh-process
compilation. To attribute the change to an operation, also run the same
candidate executable with the option unset, `mkref`, `ret` and `both`.
Use `CREXX_RXVM_JIT_PROFILE` in a separate run to record direct completions
in `fused_direct_mkref` and `fused_direct_ret`. Their `_fallback` columns
count transfers to the VM helper, including operations the interpreter
must finish after a side exit.

In paired runs on the Mac and Linux ARM64 guest, enabling each operation
independently reduced whole-program Bounce time in the same executable.
Enabling both gave the largest reduction on each host. The extended run
crossed twice stock throughput on the Mac. On Linux the sweep exceeded
that threshold while whole-program throughput remained just below it.

The default `CREXX_RXVM_JIT_POLL=strict` checks for an external interrupt at
each reached canonical instruction boundary. Set `CREXX_RXVM_JIT_POLL=header`
to check before the per-ball bound test and when execution returns to the VM.
The decoder computes the longest path to a checked header or an exit. ORC
also checks that cutting the polled header breaks every cycle in the emitted
control-flow graph, including the inlined method. In the optimized Bounce
image, word 748 branches to word 712. A no-collision trip retires 41 bytecodes.
The bound includes the optional count increment and is 42. It measures
bytecodes, so it gives no wall-clock latency guarantee. An interrupt arriving
just after the header can observe the completed ball on the next trip, or enter
the interpreter earlier at a collision. Synchronous conditions keep their
original faulting instruction in both modes. When a ball first needs a
reference identity, header mode exits at `MKREF` for allocation. This can
increase its entry count and reduce the number of inlined returns compared
with strict mode on the same input.

`CREXX_RXVM_JIT_FAST_MKREF=1` and `CREXX_RXVM_JIT_FAST_RET=1` independently
enable two shortcuts in the fused VM helpers. The first reuses a valid
attribute identity and resets an unowned destination while preserving its
storage identity and payload retains. The second transfers a local scalar
return when neither cell has owned storage or a reference identity or payload.
Owned buffers, identity creation, and general return transfers use the full
operations. Both shortcuts use the existing opcode polls and exit rules.

The fused fixture checks a retained caller reference after return, the old
and new field values at an overflow, and distinct caller and child numeric
formats. A variant primes owned buffers, then checks fallback, fast-path
retirement, and writes through a retained destination alias. Real SIGUSR1
tests inject an event after the header and inside
the method. A separate case follows a collision into bytecode while a
signal is pending. Relinking on that cold path retires the installed header.
The external-entry variant verifies the refusal reason and exact target PC.

### Where the fused loop still spends time

Both fused modes reduced whole-process time on the standard and extended
Bounce runs on macOS and Linux. A single repetition ran fastest on the
stock switch VM. Precise polling retained most of the sustained gain.
Comparing the old policy with the fused policy in the same executable
isolates this result from relinking the VM. The frozen previous JIT is
also needed because changing the binary affected the old policy's timing.

The method block ends at the first taken collision arm. Bounce's four wall
tests therefore keep a ceiling on the number of consecutive balls one entry
can complete. Ordinary passes also call back into the VM to implement the
reference and return contracts. A retired-bytecode count includes those
helpers. In address-mapped samples on both ARM64 hosts, the VM helper that
bridges these operations accounted for more exclusive samples than the LLVM
body. On macOS, matching sampled return addresses to the actual generated
object identified `MKREF` and `RET` as the two largest helper call sites.

The reference and scalar-return switches expose each fast path separately,
so their costs can be measured with the same entries and exits. The
fixture exercises retains, aliases, destination cleanup and precise exits.
To measure the value of a longer region, handle a collision
path through its velocity update and return, then check for a reduction in
materialized frames and native-to-VM transfers. The `intabs` call, checked
arithmetic, and alias-visible field writes remain part of that path.

Canonical RexxCPS illustrates the cost of discovery in fused mode when no region qualifies.
In the optimized image the frequently taken branch at word 650 jumps back
to a decimal comparison at 549. The counted traversal from 1124 to 469
lacks the supported receiver/call sequence. The refusal profile distinguishes
these cases. Fused and general modes cache a rejected backedge in ordinary
runs. Set `CREXX_RXVM_JIT_REJECT_CACHE=0` for the same-executable control.
Requesting a site profile automatically keeps the exact count for refused edges.

## Compiling a loop from its control-flow graph

`CREXX_RXVM_JIT=general` discovers control flow in ordinary RXBIN. At a hot
backedge the VM walks predecessor edges to find the loop, checks known entry
roots and admits a native subgraph that can still reach the latch. An outside
entry into its interior prevents compilation. Register numbers, immediate
values and branch destinations come from the bytecode. A loop can contain a
diamond, several exits, or a mixture of integer, string and decimal work.
The discovery trigger is a taken direct backward branch. Same-frame graphs admit up to 256 nodes. Cross-call graphs admit up to 320. After compilation the default installs a private entry
at the prepared header. Future invocations can start natively on their
first trip. Set `CREXX_RXVM_JIT_GENERAL_HEADER=0` to enter on the backedge
only. Relinking restores the original word before retiring the compiled code.

Each admitted opcode has one of two implementations. LLVM emits simple
integer and branch operations directly. For an admitted VM helper, the
decoder resolves a C function address when it compiles the region. The
function runs the original outlined `RXVM_HANDLER` against the live register
frame and prepared operands. Success continues along the native edge.
Unadmitted effects leave the region at the original opcode. An arithmetic
guard exits before mutation. A helper that has already raised a Rexx
condition hands the VM the faulting instruction and its successor, preserving
the handler's skip semantics. External interrupts are polled at every
canonical boundary in this mode.

The two-, three- and four-register `NULLN` helpers check all live operands before
the interpreter handler resets them in bytecode operand order. Aliases may
share a cell. The reset releases reference retains, preserves storage
identities and keeps ordinary backing buffers for reuse. Missing bindings,
active attributes or native payloads return to the original instruction in
the interpreter. Set `CREXX_RXVM_JIT_GENERAL_NULLN=0` to compare the same
general compiler with all three forms disabled.

### Calls in a general loop

The general compiler follows resolved bytecode `CALL1` through `CALL4`,
one-argument `SWAPCALL`, and counted `CALL` with a known count producer.
It checks the live count and the caller’s argument window before changing
any bindings. A void return leaves the caller’s result intact. A register
return copies its value and preserves the callee source. It discovers branches and return sites
in each callee and connects them to the continuation of the calling
instruction. The same operation lowerings handle a caller that traverses
attributes, one that keeps a persistent receiver, and multiple return
instructions in the child. Set `CREXX_RXVM_JIT_GENERAL_CALLS=0` to run
the same-frame control. `CREXX_RXVM_JIT=general` enables calls by default.

The cross-call limits are 320 native nodes, 16 static frame contexts including
the root, and two nested calls. The VM checks the resolved target at the
call, reserves recycled frame storage, and preserves the active frame,
argument bindings, numeric context and canonical PC at an exit. Every
reached bytecode boundary retains its external-event poll. Unsupported
effects and recursive calls can resume in the interpreter with the child
active. A root loop that exhausts its node budget through call expansion
gets a second attempt with the same-frame decoder.

Within one native entry, a reserved child frame can be reactivated after
return. The decoder follows binding and permutation changes to all compiled
returns in every admitted call context using that procedure. The VM restores
slots that may differ from the entry mapping, resets `a0` and inherits the
caller's current numeric settings. It checks the call target on each
activation. Set
`CREXX_RXVM_JIT_GENERAL_REACTIVATE=0` to restore the whole register table and
refresh inherited fields on each activation for comparison.

An eligible `CALL1` to an already-bound child with clean slot mappings can
use prebound call metadata. It checks the live target, parent and return
address before updating the argument, result and numeric context. Cold calls
and calls that change the binding use the regular call helper. Set
`CREXX_RXVM_JIT_GENERAL_WARM_CALL1=0` to isolate this call path.

To reproduce the comparison, use the same optimized RXBIN, runtime
libraries and providers across three fresh-process cells per host. For
Bounce run stock, the frozen sweep at `3e335bfdd` with both direct
shortcuts, and general with `CREXX_RXVM_JIT_GENERAL_DIRECT=1`. For
canonical RexxCPS 2.2d, use no program arguments and compare stock,
the research executable with the JIT unset, and the enabled general
configuration. Use the workload's clauses/second for RexxCPS since it
calibrates its own iteration count.

For the frame-reactivation comparison, use the original general compiler
at `123601ff2` as the previous executable. In the candidate, compare full
refresh (`CREXX_RXVM_JIT_GENERAL_REACTIVATE=0`), selective refresh
(`CREXX_RXVM_JIT_GENERAL_WARM_CALL1=0`) and the default warm call. Use
3,200 and 32,000 Bounce repetitions with the same stock switch VM. Keep site
profiling in a separate process when checking warmed calls and guard exits.

The interpreter's `profile-30` panel includes 180 opcode forms across
five placement tiers. Selection reflects the interpreter workload mix.
The general compiler directly handles 52 integer, comparison and branch
forms, of which 36 are in that panel. For example, the `ISUB` and `BLE`
in the RexxCPS decimal loop become native instructions within one function.
LLVM can also inline an operation compiled from C if its IR is available
and the optimizer can resolve the call. A runtime address by itself supplies
no function body for inlining.
[LLVM linkage semantics](https://llvm.org/docs/LangRef.html#linkage-types).

One way to extend coverage is to extract a small operation into a C
function taking explicit operands and returning a value or a precise
exception outcome. The interpreter can call the same function. A JIT build
could compile it to matching-target bitcode, import its definition into
the loop module and optimize after fixing register numbers and literals.
This is an implementation option for sharing semantics. The current
general compiler uses explicit LLVM lowering and prebound C helpers.

Set `CREXX_RXVM_JIT_GENERAL_DIRECT=1` to additionally specialize `STRLEN`.
In a UTF-8 build, generated code can read a known character count and
write the integer result directly. It tests the source before writing the
destination, including when both names denote the same cell. A cold cache
uses the original VM handler to validate the string and count characters
or raise the Unicode condition. The site CSV counts direct hits and helper
fallbacks independently. A specialized node still counts as helper-capable
in the static graph. The dynamic totals attribute each retired instruction
to the path it actually took.

To inspect the generated machine code for a specific loop, set
`CREXX_RXVM_JIT_GENERAL_OBJECT` to a fresh absolute path such as
`/tmp/my-run/loop-{pc}.o`. The decimal header word replaces `{pc}`. Without
the placeholder the first compiled general loop owns the file. Use the
profiling-off executable for timing and sample addresses against a map from
the same process.

In the canonical RexxCPS decimal loop, the installed header can execute
both body trips together. After the `STRLEN` specialization, decimal
formatting, stem access and decimal comparison still call into the VM.
Mac sampling mapped generated return addresses back to individual RXAS
calls and identified decimal-to-string conversion as the largest remaining
helper group in that region. A substantial part of the whole program also
executes outside the region, including the enclosing loop and source calls.

On the develop toolchain, the enclosing 14-trip region also includes two
counted calls to `word()` and one four-argument source call per trip. The
fixture locates both loops from the current disassembly and checks native
iterations, completed calls and exact exits. The short inner loop can run
as its own region before the enclosing loop becomes hot. Its subsequent
work is counted inside the outer region.

#### Integer string conversions

Set `CREXX_RXVM_JIT_GENERAL_SMALL_ITOS=1` to bind a specialized C helper
for integer-to-string conversions in a compiled region. It handles signed
values from −99 through 99 when the active decimal precision can represent
two digits on the ordinary formatting path and both existing buffers fit.
It writes the canonical result and normalized scratch state, including
string lengths and UTF cache state. Other cases call the ordinary handler.
The generated code keeps the original instruction boundary and event poll.
The default resolver binds the ordinary helper. Compare both settings on
the same binary using canonical RexxCPS clauses per second.

Set `CREXX_RXVM_JIT_GENERAL_WIDE_ITOS=1` to select the wider experiment.
It formats the full signed 64-bit range at `NUMERIC DIGITS` of 18 or higher,
matching the VM's full-integer path and leaving its scratch intact. At lower
precision it writes exact plain notation and the normalized scratch only
when every digit fits. It uses the two-digit formatter when its guards pass.
Its warmed buffers retain the VM's string lengths,
UTF flags and register aliases. Cold buffers and cases requiring exponential
notation use the ordinary handler. Wide takes precedence when both switches
are set. Compare canonical, small and wide on the same executable.

Set `CREXX_RXVM_JIT_GENERAL_STOI=canonical` to run both forms of `STOI`
through their ordinary handlers inside a compiled region. Set it to `fast`
to parse one to nineteen ASCII digits with an optional leading sign directly
from the counted string. The fast helper writes only the destination integer
after validating every byte and the signed range. Other inputs use the ordinary
handler, which supplies the original `CONVERSION_ERROR` origin and continuation.
This includes whitespace, longer leading-zero forms and embedded NUL bytes.
The current stock handler's C-string scan accepts some prefixes before an
embedded NUL. The `STOI` reference describes a complete string parse, so this
experiment follows the existing handler for those inputs.

#### Measuring the retained assembler

For a real compiler workload, run the retained Level L `rrxas` command
image with its filesystem and RXBIN codec providers. Use `--opt-level 1`
to enable the legacy optimizer. Supply identical source bytes, input name,
options and providers to stock, research-off and research-on. Check the
emitted image against stock and execute the Sieve result (669 primes) as
an independent oracle. Compilation latency is part of the end-to-end
time for this command. The Level L [toolchain plan](../../level-l/toolchain/PLAN.md)
describes the retained assembler and its build boundary.

For a source build of that worker, use a disposable source export. The
three build-manifest substitutions keep the production checkout intact.

1. In the export's `lib/rxfnsl/CMakeLists.txt`, select the research
   `analysis`, `rxas` and `target` subdirectories under
   `research/level-l/toolchain/lib/rxfnsl` for the target-I/O build.
   Give them the binary directories `analysis`, `rxas` and `target`
   respectively, alongside the ordinary `rexx` and `execute` targets.
2. In the research analysis manifest, source `llireffects.crexx` from
   `lib/rxfnsl/analysis` in the repository root. Keep the other modules
   in the research analysis directory.
3. In the export's top-level target-I/O block, add
   `research/level-l/toolchain/langtools/rxas` with binary directory
   `langtools/research-rxas`. Configure Release with
   `CREXX_BUILD_TARGET_IO=ON`, `ENABLE_PARSER_MODE=OFF` and
   `BUILD_TESTING=OFF`, then build `rrxas_bytecode`. The native
   `rxllbincodec` and `rxfs` providers must match the execution host.
   The linked command image can be shared across the two ARM64 hosts.

Run the Sieve RXAS from `tests/benchmarks/awfy_sieve.crexx` or the generated
`lib/rxfnsl/target/io/rrxasrecords.rxas` through the actual command.
For the records module, the command accepts `--work 100000000`. Keep
the logical input filename constant across comparisons.

```sh
"$vm" --no-autoload "$command_image" "$filesystem_provider" "$codec_provider" \
  -a --opt-level 1 -o result.rxbin input.rxas
```

Use whole-command elapsed time for the assembler. Compare a short command
with a larger module to expose compile latency. Rank candidate regions by
sampled time in addition to backedge counts. The assembler can complete
millions of iterations in compiled word scans while most of a compiler
pass still runs in interpreted code.

The stock VM's selected procedure panel attributes calls to
`llirssa.persistent.reserve` to incoming bytecode PCs. This method charges
work and byte allowances and has no backedge on its usual path. The
call-site experiment selects the loop in `llirssa.persistent.vcanonical`.
It follows the checked charge and the integer return. When a charge needs
the allowance policy, it resumes at the callee instruction that prepares
`lllimits.admit`. That exit can dominate the records workload after the
default optimizer allowance is exhausted. The command warns once per metric
and continues to account for subsequent charges. Use an explicit
`--opt-work` comparison to distinguish the cost of these repeated checks.
Compare output, stage charges and warning behaviour within each setting.
On the records module, `llirssa.persistent.project` supplies most incoming
calls to `vcanonical`. An enclosing region there is a candidate for
amortizing native entry across several calls. Check the caller's dynamic
exits and available loop iterations before extending the decoder.
The [prebuilt experiment](#reuse-a-selected-caller-region-in-a-fresh-process) loads the same lowered
code in a later process.

Another repeated refusal
occurs at the two-argument `SWAPCALL` in `rrxaslegacy.runner.local`.
Qualify the count, swap, aliases and interrupted frame before admitting
that call family. Modules with an unenumerated ACPH jump table still need a
complete target set before the decoder can prove single-entry loops.

A next experiment is to share formatting work across `length(j as .string)`
and the following string comparison. The selected bytecode first formats a
decimal copy of `j`, then formats `j` itself. The stem update formats a
different value. The decNumber formatter can normalize the input in place, so
reuse needs proof of the same numeric context, unchanged input and equivalent
decimal state on both destinations. Preserve string cache metadata, visible
aliases and the exact state and PC at an intervening signal. Compare this
with stock and measure the individual formatting call sites again.

Use a same-executable control to measure one specialization. Compare the
ordinary stock executable with the same RXBIN to measure what an RXVM user
would gain. The transition-driven build also retains a legacy dispatch
control for isolating the disabled-entry overhead.

To admit another straightforward operation, inspect the existing handler for
operand types, cleanup, signals, frame changes and external callbacks. An
operation whose effects fit the helper contract can reuse that handler.
Operations worth lowering directly need an LLVM implementation and a check
against the canonical semantics, including overflow and aliases. Adding an
opcode in either category makes it available to other eligible graphs.
Deegen and CPython also reuse instruction descriptions across execution
tiers. [Deegen](https://compilers.stanford.edu/software/deegen/) and
[CPython JIT internals](https://github.com/python/cpython/blob/main/InternalDocs/jit.md).

## Reuse a selected caller region in a fresh process

On macOS and Linux, `CREXX_RXVM_JIT=call-region` selects a window in
the linked image. Set `CREXX_RXVM_JIT_CALL_REGION` to
`procedure:start:call:end[:depth]` using canonical word indices from its
disassembly. The same LLVM lowering runs through ORC and exports a
position-independent native object. Signals and native exits still go
through the VM dispatcher. The generated function gets helper and frame
pointers from the current execution.

The caller window includes `start` and excludes `end`. The VM counts
interpreted calls at `call` when the child reaches its method prologue.
At `CREXX_RXVM_JIT_HOT_THRESHOLD` (default 32), it tries the selected
window once and disarms call discovery. Only the prepared word at `start`
changes. Depth defaults to one, which follows the selected call only.
Depth two or three also follows eligible calls inside that child's graph,
including calls repeated by its loops. Other calls in the original caller
stay interpreted. The existing frame and instruction bounds apply. A reached
call that exceeds a bound or re-enters a procedure on the active native path
resumes in the VM at the canonical call instruction. A counted `CALL` with
zero arguments uses the ordinary checked count window and callee `a0`.

```sh
objects="$scratch/prebuilt"
mkdir "$objects"
export CREXX_RXVM_JIT=call-region
export CREXX_RXVM_JIT_CALL_REGION="$procedure:$start:$call:$end"

CREXX_RXVM_JIT_PREBUILT_EXPORT="$objects" \
  "$vm" --no-autoload "$command_image" "$filesystem_provider" "$codec_provider" \
  -a --opt-level 1 -o orc-result.rxbin input.rxas
python3 "$repo/research/rxvm-jit/vm/link_prebuilt.py" "$objects"

CREXX_RXVM_JIT_PREBUILT_DIR="$objects" \
  "$vm" --no-autoload "$command_image" "$filesystem_provider" "$codec_provider" \
  -a --opt-level 1 -o prebuilt-result.rxbin input.rxas
```

Use an absolute directory for each configuration and load only artifacts
from trusted directories. The platform loader checks the native target.
The VM checks the object against the exact executable and the current
canonical module and region data before entry. A missing or incompatible
artifact leaves execution in the interpreter. Setting
`CREXX_RXVM_JIT_PREBUILT_DIR` skips loading the LLVM backend.

Set `CREXX_RXVM_JIT_PROFILE` in both runs to check `native_source` and
actual native entries. `general_frame_counts` records committed calls and
returns per static frame as `frame@caller-module:call-pc>callee-module:entry-pc=calls:returns`.
The module numbers and word indices are canonical coordinates. A frame with
more calls than returns was active on one or more exits. Export a separate
unprofiled object for timings because profiling affects the emitted code and
its identity.

For the Level L assembler, select the window in `llirssa.persistent.project`
around its call to `vcanonical`. Depth three covers `vcanonical`'s own
canonicalization loop, its `reserve` calls, and `reserve`'s zero-argument
read of the active advisory request in `lllimits.advisoryrequest`. Use the
disassembly of the exact linked image to select the window. The VM resumes
at the caller's `projectspace` call on the common path after the three
frames return. The first warning and other paths that reach unsupported
instructions continue through the dispatcher at the reported instruction.

Use the VM's procedure and call-site panel to identify the upstream loops.
`project` calls `projectbody` on a cache miss, and `projectbody` can call
`project` again from its own loops. The selected window covers the loop
inside `vcanonical`. Compare its committed `reserve` calls and returns
with the `vcanonical` counts and use `general_exits_by_pc` to identify
where each native entry rejoins the interpreter.

### Recursive calls

`CREXX_RXVM_JIT=recursive` detects hot re-entry from ordinary bytecode calls.
An observed direct call heats a candidate only when the active frame chain
already contains the callee's canonical procedure entry. Separate invocations
that return before the next call do not contribute. The selector samples
frequently called acyclic entries after the first 16 probes and bounds the
stack walk and number of compilation attempts. Set
`CREXX_RXVM_JIT_RECURSIVE_PROCEDURE` to an exact procedure name to inspect one
entry, or set `CREXX_RXVM_JIT_RECURSIVE_BACKEDGES=1` to enable loop selection in
the same run. The default recursive mode measures call-triggered selection on
its own and requires neither procedure names nor word offsets.

Each compiled member has one native function. Recursive calls activate
ordinary VM frames and native child returns continue at their generated
caller. A depth guard, unsupported operation or interrupt leaves any active
frames with the dispatcher. Where available, patched continuations resume
native execution after the interpreter executes an unsupported operation.
Set `CREXX_RXVM_JIT_RECURSIVE_ENTRIES=cycle` to install interpreter entry
points only in the procedures observed in the recursive cycle. Direct
native calls to supporting procedures still use their compiled bodies.
Compare this with the default, which also installs entry points in those
supporting procedures. Their interpreted callers may reach them elsewhere
in the program.
The research compiler admits up to 16 procedure bodies and 1,800 canonical
instructions per group, with at most 512 in one body. After 128 nested
native calls, the VM handles the next call with its ordinary stack and
signal policy. Recursive groups use the live LLVM
backend; the prebuilt caller-region loader handles the separate
`call-region` experiment.

In the site CSV, `general-recursive` rows include sampled re-entry heat,
trigger call location, selected group members, peak native depth and depth
bailouts. The call-site census prints
`caller-module:procedure-pc:call-pc>callee-module:procedure-pc=calls:returns`.
It counts committed native calls and returns to generated callers. A native
entry's outermost return to the interpreter contributes to `general_returns`
and has no matching call-site return. The discovery budget fields count probes
that reached the candidate table or active-stack limit.

A cold or refused row describes the attempt to compile that procedure as
a root. Another compiled group can include the same procedure. To check
coverage of a tree walk, compare the exact child site's native returns to
its incoming call count from the ordinary VM's selected-procedure panel.
For `rrxas`, locate the call to `project` in `projectbody`'s PHI-input
loop in the disassembly of the current image.

#### Measuring one compiled traversal

Use the same VM, image, threshold, entry policy and exact procedure name for
the two `CREXX_RXVM_JIT_RECURSIVE_COMPARE` modes. Both run the same discovery
and LLVM compilation and disarm recursive discovery at the threshold decision.
`interpret` retains the compiled region until retirement and executes the
ordinary interpreter suffix. `native` installs the generated entries for that
suffix. Leave `CREXX_RXVM_JIT_PROFILE` unset and backedge selection disabled.

```sh
CREXX_RXVM_JIT=recursive \
CREXX_RXVM_JIT_RECURSIVE_PROCEDURE=project \
CREXX_RXVM_JIT_RECURSIVE_COMPARE=interpret \
CREXX_RXVM_JIT_RECURSIVE_COMPARE_OUTPUT="$scratch/interpret.csv" \
  "$build/bin/rxbvm_jit" "$image"
```

Run the same command with `native` and a separate output path. Check the
program output and status and match `module`, `procedure_pc`, `call_module`,
`call_pc`, `heat`, `threshold`, `members` and `bodies`. Both rows should have
`decision=compiled`, `compiled=1` and `retired_early=0`. The native row needs
positive `patches` and `entered=1`. Those fields should both be zero for the
interpreted row. `entered` witnesses one valid call into generated code without
instruction, helper or recursive call counts.

The monotonic `prefix_ns` includes interpreted work from arming discovery to
the threshold decision. `compile_ns` includes validation, decoding and LLVM
materialization. `setup_ns` includes the installation decision and any patching.
`suffix_ns` spans resumed dispatch through bytecode termination before normal
JIT retirement. `suffix_with_cleanup_ns` extends to the end of the owned VM
request, including JIT disposal, frame and signal cleanup and worker retirement.
`retirement_ns` is the JIT disposal part of that interval. Deferred
initialization reached by the request is included in the interval that
executes it. These durations are request phases and do not measure cumulative
time inside the recursive procedure alone.

The clock-free control uses `CREXX_RXVM_JIT_RECURSIVE_COMPARE_CLOCK=0` with the
same comparison and leaves all duration fields zero. On macOS and Linux this
control can also use `CREXX_RXVM_JIT_GENERAL_OBJECT` with a separate fresh
absolute path for each arm. Compare those objects' bytes to verify code
generation separately from timing. Keep object dumping disabled in the timed
runs.

Use elapsed time for the complete command and report paired differences
in `suffix_ns`. The suffix includes other interpreter work after the
selected call. To size a proposed optimization, sample a separate stock
run and attribute each CPU tick to the active guest call stack. For the
records input, count time below either `project` or `projectbody` once,
then count the union with `resolvestorage`. Storage queries can nest
inside projection. The call that first reaches the heat threshold can also
differ from the PHI child call that later dominates the call count.
Given a fraction `f` of baseline time in the selected scopes, eliminating
all of their work gives the ideal ceiling `1 / (1 - f)`, assuming equal
time elsewhere. For a CPU-bound command, guest stack samples estimate
this fraction. Check sampling overhead against a time-only control.

For the records command, measure `project`, `resolvestorage` and
`resolvecomponent` by assigning a bit to each exact procedure. Carry
the parent's bits across calls and restore them on return or unwind.
One process CPU sample then increments one combination, even when a
procedure recurs. Sum the combinations containing a given bit for the
individual share, or all combinations containing any selected bit for
the union. Keep samples outside active Rexx frames in the denominator,
including VM startup and retirement. Time the complete process separately.
Identify procedures by linked module and canonical PC. The enclosing
per-procedure optimizer, `rrxaslegacy.runner.runentry`, belongs to a
different module from the three persistent-analysis methods.

For a cold command, let `W` be stock elapsed seconds, `G` the estimated
stock seconds in the eligible subtree, `C` the compilation charge and
`k` the factor by which that work accelerates. With other costs fixed,
the projected elapsed time is `W - G + G/k + C`. To reach twice stock
throughput, compilation must fit within `G × (1 - 1/k) - W/2`. Estimate
`G` from stock process CPU time and the sampled share. If the VM was
descheduled, also check how the conclusion changes when the wait scales
with CPU time. Apply the budget to work that the generated code actually
executes. A native entry in an outer procedure can still hand its hot
descendants back to the interpreter.

#### Native stack calls within a recursive group

Set `CREXX_RXVM_JIT_RECURSIVE_STACK=1` with `CREXX_RXVM_JIT=recursive` to
enable the native stack experiment. The compiler selects at most one
supporting procedure in each group. It follows the canonical graph through
scalar operations and borrowed attribute updates, checking that each reached
register binding has a consistent storage class. It can inline a counted call
with no arguments to a leaf containing only `NUMSCI` and a return of a module
global. This uses the existing interpreter entry and dispatch for the main
program. Native callers within the compiled group can enter the selected
procedure after validating the call operands and a suitable recycled VM frame.

The selected function keeps private integers and status in LLVM scalar slots.
Borrowed arguments and receiver attributes continue to use their live value
cells. A successful call does not activate or retire a VM frame. Admission
still reads the recycler slot layout and checks its owned storage and argument
count cell. The inline leaf still checks its resolved target, frame
availability, pending events at the two canonical instructions, and the full
return value. Its scalar fast return requires all other components to have
their empty representation.

At a guard, unsupported operation or pending event, the function spills the
active scalar values and bindings before unwinding the generated stack. The VM
reconstructs the selected procedure and, if active, its inline child from the
checked recycled frames. The interpreter resumes at the exact canonical
instruction with preceding borrowed updates already committed. A full-value
return, including a nonempty string or the bit pattern of a signed floating
zero, runs through the ordinary VM when the scalar guard fails. A callee with
private borrowed registers uses the ordinary call path.

In separate correctness or attribution runs, set
`CREXX_RXVM_JIT_RECURSIVE_VIRTUAL_REPORT` to a fresh output path for counts of
activations, normal returns and materialized frames. The per-target field uses
`module:procedure=activations:returns:materializations:cycle:depth:layout:spare:backing:active-recycler`.
Use `CREXX_RXVM_JIT_GENERAL_OBJECT` to verify the generated `rxvm_stack_<pc>`
body, or `CREXX_RXVM_JIT_CODE_MAP` to locate it in the live image. Leave both
capture options, the count report and `CREXX_RXVM_JIT_PROFILE` unset in measured
runs. Use the recursive comparison above to check the common threshold and
execution interval with stack mode enabled and disabled.

`CREXX_RXVM_JIT_RECURSIVE_VIRTUAL=1` selects the experimental deferred-frame
control. It keeps boxed private register storage in an activation bank and
shares the cold frame materialization path. This control still initializes that
storage on each call. When both options are present, stack mode takes precedence.

#### Deferring the three owner-check frames

With the boxed `indexvalues` group below, set
`CREXX_RXVM_JIT_RECURSIVE_OWNER_FRAMES=1` to defer its three exact native
calls from `llirssa.persistent.ownerlive` to `llirgraph.index.matchesstamp`,
then to `llirgraph.index.valid`, then to `llir.module.identity`. The decoder
marks only resolved call edges in the named group. For a fixture, use
`CREXX_RXVM_JIT_RECURSIVE_OWNER_FRAME_CHAIN` to supply the exact procedure
names in comma-separated call order. The experiment uses ORC compilation
and boxed direct-root selection. Leave scalar stack, virtual frames and
direct-pair mode off. Builds that fully clear recycled local values on
reuse use ordinary frame preparation.

An eligible call uses the value backing of a suitable warm recycled frame
without removing it from the recycler. It initializes live register
bindings, the canonical `a0` count and the inherited numeric context.
The generated body determines whether to also initialize slot identities
and base argument bindings. Return destinations and metadata needed by the
ordinary dispatcher are recorded separately until publication. The existing
instruction polls, storage helpers and return copies still run. Boxed
siblings use ordinary preparation and inherit the same active parent view.
The JIT leaves before acquiring a frame that another active call still holds.

A generated return completes reference-lifetime cleanup and leaves the warm
backing in the recycler. A bailout publishes any deferred frames and their
remaining metadata before ordinary dispatch or signal handling. Use
`CREXX_RXVM_JIT_RECURSIVE_VIRTUAL_REPORT` to count deferred activations,
generated returns and frames published on bailout by canonical procedure.
Unset the report and site profile for paired timing. Compare against the
same executable and group with `CREXX_RXVM_JIT_RECURSIVE_OWNER_FRAMES=0`.

#### Inlining the three owner checks

Set `CREXX_RXVM_JIT_RECURSIVE_OWNER_INLINE=1` in the boxed
[`indexvalues` configuration](#continuous-calls-in-indexvalues). The decoder
requires the three distinct, resolved call sites in order. The same
`CREXX_RXVM_JIT_RECURSIVE_OWNER_FRAME_CHAIN` override selects a handwritten
fixture. Each callee must fit the bounded register map. A counted call checks
its live arity before changing the caller. Keep stack, virtual and direct-pair
modes off for this comparison.

ORC emits the instructions of `matchesstamp`, `valid` and `identity` as
branches inside the native `ownerlive` function. One allocation provides
their private value cells. The argument maps hold the actual caller cells,
including an aliased return destination. Normal execution uses these cells
without acquiring callee VM frames or consulting the recycler. Numeric
settings, whole-value copies, reference lifetime cleanup and canonical
instruction polls still execute. Some opcodes use the ordinary VM helper
through a temporary operand adapter. The calls from `valid` to
`module.error` and `edgeprofile.matches` have their own ordinary frames.
The backend emits standalone procedures for separate reachable calls and VM
entries, including the other caller of `module.identity` in the records image.

On an interrupt, synchronous signal or guard, the VM reconstructs only the
active inline scopes. It moves their private storage and target identities
into the new frames and repairs argument, result and active-cell bindings,
including those of a real sibling already on the stack. A returning handler
can change the interrupted computation at the original instruction boundary.

With `CREXX_RXVM_JIT_PROFILE` set, `recursive_owner_inline_counts` lists the
three caller coordinates and their entries, returns, reconstructed frames and
complete three-edge traversals. The complete-traversal count appears on the
outer edge. Compare the ordinary call counters at those same sites and
disassemble the generated owner object with `CREXX_RXVM_JIT_GENERAL_OBJECT`.
The synchronous and OS-signal tests also check a boxed sibling, including a
reference to private storage that moves during signal delivery.

For fresh-command timing, clear the site profile and object capture. Compare
frozen stock, boxed JIT, frame-lite JIT and the inline option on the same
input and verify the output bytes. Time the subset of `ownerlive` selected
under `indexvalues` separately from its interpreted calls. An outer call
sample includes its descendants and result transfer. The whole-command
comparison includes selection and compilation.

#### An interpreted caller entering a native callee

With recursive stack mode active, set
`CREXX_RXVM_JIT_RECURSIVE_CALL_ENTRY=1` to publish the selected scalar
entry to interpreted callers in the same running image. A counted `CALL`
or fixed `CALL1` through `CALL4` can enter it before activating an RXVM
frame. The counted form uses the argument count captured after module
initialization. Ineligible state and fused call forms use the ordinary
handler. A generation change invalidates the entry. A guard or signal
after admission materializes the required frames at the original PC.

Set `CREXX_RXVM_JIT_RECURSIVE_CALL_ENTRY_SITE=MODULE:PC` to select one
canonical call word, in decimal. That site caches the resolved callee and
its native entry. Add `CREXX_RXVM_JIT_RECURSIVE_CALL_ENTRY_PROBE=1` to do
the same lookup and take the ordinary call. Without a site filter each
eligible interpreted call checks the directory of published targets.
Neither setting discovers additional callee bodies.

Use `CREXX_RXVM_JIT_RECURSIVE_CALL_ENTRY_REPORT` in a separate run for
per-site native returns, refusals and reconstructed frames. Rank sites
while the existing JIT is running. A call made by generated code can no
longer benefit from an interpreter call-site cache. Compare the selected
site with the lookup-only control, the existing native-stack mode and
stock on the same command.

The incoming bridge currently initializes a general run context and JIT
state on each accepted call. The ARM64 Release builds zero both areas
before calling the scalar body and check the recycled register storage
again. The generated caller already has an active run context. Measure
these two entry paths separately. Reuse of a prepared context would need
to account for nested entries, signal delivery and frame reconstruction.

#### Why recursive compilation has limited reach on the assembler

A call can be expensive because its child performs substantial work, because
entry and return prepare many VM registers, or both. An inclusive sample at
a call site measures the entire subtree. Use exclusive samples in the
call, return and frame helpers to estimate the cost of the boundary itself.
For recursive calls or overlapping traversals, count each stock CPU sample
once when estimating the fraction of program time a proposed region covers.

The current selector starts from a recursive cycle and follows available
direct calls in graph order until the group is full. It emits a callable
body for every admitted procedure. Only one supporting procedure gets scalar
locals, and ordinary generated procedure bodies have LLVM's `noinline`
attribute. Their call and return helpers still make the register values
accessible through VM frames. LLVM can optimize the arithmetic it sees;
the emitter chooses which operations and values it exposes across a call.
Select hot caller–callee paths using measured time, then test whether their
private values can stay scalar across successive calls. Borrowed cells,
numeric context, precise signal resumption and whole-value returns constrain
which values can be kept private. This is the distinction behind type-feedback
inlining in Self and frame scalar replacement in Truffle.
[Self's adaptive optimizer](https://bibliography.selflanguage.org/urs-thesis.html)
and [Truffle partial evaluation](https://www.graalvm.org/dev/graalvm-as-a-platform/language-implementation-framework/PartialEvaluation/).

Remove the procedure and site filters to test automatic recursive
selection. Enable `CREXX_RXVM_JIT_RECURSIVE_BACKEDGES=1` to let loop
selection compete in the same run. These modes still enforce graph and
operation limits. For example, the records command's `componentbody`
has 801 RXAS instructions and 106 locals. That exceeds both the recursive
decoder's 512-instruction limit and the scalar tier's 40-local limit.
Its caller can be compiled while this call remains an exit. The focused
`project` comparison measures one decision and disables further discovery.
On the records input that group included `resolvecomponent` and
`tcanonical` without recording a generated call into either one under
the cycle-only entry policy. Check entry and call counts as well as the
list of emitted functions when deciding what a workload actually ran.

To measure a hot method directly, set
`CREXX_RXVM_JIT_RECURSIVE_DIRECT_ROOT=1` and give its exact runtime
name in `CREXX_RXVM_JIT_RECURSIVE_PROCEDURE`. Ordinary resolved calls
to the named method count toward the heat threshold. This experiment
uses the existing native-call and frame-reconstruction machinery and
can start at a method that has no recursive ancestor. The optional
`CREXX_RXVM_JIT_RECURSIVE_SUPPORT` is a comma-separated list of exact
callee names. Only a reachable direct call can admit a listed callee.
An explicitly selected supporting body can contain up to 1,024 RXAS
instructions. The group still has the ordinary total instruction and
procedure budgets.

`CREXX_RXVM_JIT_RECURSIVE_EXTENDED_GROUP=1` raises the group limit from
16 to 40 procedures and from 1,800 to 3,200 instructions. The larger budget
requires a named direct root and an explicit support list. Per-procedure
and runtime recursion limits still apply.

`CREXX_RXVM_JIT_RECURSIVE_OWNER_CHECKS=1` enables the boxed call paths used by
the owner and resource checks below. They use the canonical handlers for
reference validity and identity, initialization, same-graph type matching,
whole-value copy, string comparison, division, and lifetime and binding
operations. Cross-graph type matching can relink the image and stays with
the VM. Copies that could invoke native payload hooks also return to the VM.
A direct zero-argument CALL clears its result before entering the child,
including when the child returns an immediate integer.

This mode also admits `JUMPR` in a boxed procedure with a bounded set of
local table targets. The VM's canonical table lookup trims trailing spaces
from the current key and selects the target. The generated switch uses that
PC, or the following instruction for a missing key. Malformed tables and
external targets use the ordinary instruction's signal or transfer behavior.

Set `CREXX_RXVM_JIT_RECURSIVE_LOADSETTP2=1` to lower `LOADSETTP2` in
the boxed recursive group. The canonical handler writes the integer, including
payload cleanup, then applies the public flag write to the live status operand.
The generated path polls at the original instruction boundary and retires both
effects together. Leave the option unset for the same-executable control.

Set `CREXX_RXVM_JIT_RECURSIVE_MINLINKATTR1=1` to let a boxed recursive
region call the canonical register-plus-offset `MINLINKATTR1` handler for
attribute growth. The generated code still selects and binds existing children
directly. The handler owns allocation, clearing recycled slots, and binding
the selected child. It also owns zero-index and overflow signals, whose exit
uses the original instruction address and its selected continuation.

For the records traversal, use `llirssa.persistent.resolvecomponent`
as the root. Follow its call to `componentbody` and the fused calls
from there to `findcache`. Include the cache helpers and
`lllimits.advisoryrequest` when testing the common return path. The
default entry policy also patches supporting procedures for interpreted
callers elsewhere in the command. Compare it with
`CREXX_RXVM_JIT_RECURSIVE_ENTRIES=cycle`, which in the direct-root
experiment installs interpreter entries only in the named root.
Use `recursive_callsite_counts` to distinguish calls into a generated
callee from calls that return to the same generated caller.

`recursive_body_counts` reports generated function entries, directly
lowered instructions, successful runtime helper calls and generated RETs
per canonical module and procedure PC. Continuation entries can give one
VM activation several generated function entries. The counters for the
inlined getter and hash pair remain at their own call sites.
`recursive_rejoined_returns` names a generated RET that selected its actual
parent frame at an installed same-group CALL continuation, where generated
code then retired work. It records the caller module, procedure and CALL
PC, the callee module and procedure PC, and the continuation PC. A callee
can leave generated code for a helper, instruction or descendant and reach
this counter after a fresh native entry. `recursive_callsite_counts` keeps
its separate count of returns made in one generated invocation.

To measure an uninterrupted stretch in a boxed recursive group, leave
the scalar-stack and direct-pair tiers off and set
`CREXX_RXVM_JIT_RECURSIVE_STRETCH` alongside the site profile.
Supply decimal `module:procedure_pc:pc,pc,...`
with two to eight distinct instruction PCs in that procedure. Put the last
checkpoint at the instruction *after* the final operation of interest.
`recursive_stretch_checkpoints` counts the ordered prefixes reached before
polling at the listed PCs. The first checkpoint starts a fresh observation.
Each generated activation owns its progress, so an interpreted instruction,
signal exit or later re-entry cannot join two fragments. Direct calls to
generated children can return and continue the parent's stretch.
`recursive_stretch_ops`, `recursive_stretch_min_ops` and
`recursive_stretch_max_ops` count retired operations on completed stretches,
including direct operations, successful helpers, native calls and returns
in descendants. If a procedure recurses into another matching stretch,
both observations include the nested work. Timings use the same executable
with site profiling off.

`CREXX_RXVM_JIT_RECURSIVE_REFERENCE_COMPARE=1` lets the scoped recursive
tier use the canonical `IEQ reg,reg,int` helper when its destination holds
a reference descriptor. The helper consumes the live operand bindings and
releases the old descriptor through the normal VM setter. Ordinary integer
destinations use the direct comparison. Destinations with native payloads
still return to the VM for their cleanup.

On the frozen records workload, the dominant call out of `runentry` is
the typed call to `rrxaslegacyproof.session.semantic`. To reproduce the
narrow experiment, nominate `rrxaslegacy.runner.runentry` as a direct
root at threshold one. Enable the fused load and reference comparison
options above, leave the entry policy at its default and set
`CREXX_RXVM_JIT_RECURSIVE_SUPPORT` to
`rrxaslegacyproof.session.semantic,rrxaslegacyproof.session.completion`.
The caller's integer comparison can replace a reference left in its
destination by an earlier call setup. After `semantic` returns, the caller
must execute its original register swap. Compare the call-site, body and
rejoined-return fields together to see which parts executed natively.

The expensive descendant chain on this input leads through
`typedcopies` to `redirectable`. To rank children of a stock procedure,
carry its direct call site's identity down the active VM frame chain until
return or unwind. Count each process CPU sample once and record its
innermost procedure as well. This shows how much of an edge's inclusive
time the selected callee spends in its own instructions.
Enabling entries in supporting procedures
also admits native re-entry after an interpreted descendant returns.
Consequently a generated return to the right caller can coexist with
thousands of transfers elsewhere in the same subtree. For a matched
execution comparison use `CREXX_RXVM_JIT_RECURSIVE_COMPARE=interpret`
and `native` with identical support names. Both compile the same group.
Time a separate ordinary stock process to include the price of compiling it.

On records, each observed native call from `componentbody` to
`findcache` returns directly with both entry policies. Some complete
invocations of `componentbody` now return to `resolvecomponent` in
native code. Other paths leave at `valuephi`, at calls to `guardtruth`
in `componentupdate` and `clobbers`, or on layout checks in `makevalue`
and `addcache`. Restricting entry patches to the root gives a useful
way to reconcile each incomplete invocation with its first exit.

Check the value representation as well as the call counters. By default,
`bucket` calls the generated `nativepair` through VM frame setup and
reloads the boxed result. Its second hash call passes the first result
as both argument and destination. In `findcache`
the row index in `r7` is stored before the call to `reserve` and
reloaded after it. `reserve` itself uses the scalar tier and its
inline getter. A generic rule that reuses a saved caller integer from
an owned register must account for writable cell aliases. For example,
`LINKTOATTR1` can publish that cell as an attribute, and a callee's
`ISETATTR1` then changes the caller's integer. A guard or interrupt
inside an inlined hash call must also reconstruct the child's progress,
the argument bindings and the caller's aliased return destination.

The ordinary backedge selector scans branch targets once per module. It
uses the same checked ACPH table walker as the disassembler and validates
each target against the instruction boundaries. A malformed table still
invalidates the proof. A valid table in another procedure no longer hides
loops elsewhere in the module. On the records image, all four observed
backedges in `componentbody` now reach graph analysis. One runs as a
native loop. The remaining three share a header with an unsupported cycle.

In a Mac sensitivity test, admitting the entire `componentbody` made
native calls reach it. Before two-register `NULLN` was admitted, a clear
near entry returned control to the VM. Later native continuations also
exited on the fused call to `findcache`. Broadening the group increased compilation
time with little change in subsequent execution. Inspect the hot path
through its callee and return, including state kept in registers, before
increasing either graph limit. Compare dynamic operations per transition
between the VM and native code as well as aggregate bytecode coverage.
On the records command, automatic selection with backedges increased
the share of executed RXAS operations covered by generated code while
shortening the average native visit and increasing whole-command time.

The recursive backend builds one LLVM module for the group and runs a full
O2 pipeline before looking up its native entry. On a fresh assembler process
that expense is on the critical path. Split IR construction, optimization,
machine-code generation and linking from the subsequent execution when
comparing pipelines. A cheaper compiler earns its place only if the complete
command benefits. In the records experiment, retaining LLVM's normal
machine-code generation with a short scalar IR pipeline recovered most of
the execution quality of O2. Disabling machine-code optimization cut
compilation time further and slowed subsequent execution. V8 addresses this
compile-time trade-off with separate
fast and optimizing tiers. Its gain also varies markedly between hot
kernel and application workloads.
[Sparkplug](https://v8.dev/blog/sparkplug) and [Maglev](https://v8.dev/blog/maglev).

#### Continuous calls in `indexvalues`

Use the frozen records command with `rrxaslegacyproof.session.indexvalues`
as the direct root. The selected stretch starts at `settle`, continues
through `metrics`, `valuespace` and `charge`, and ends immediately after
`MINLINKATTR1`. The support list includes the ledger, live-owner and stamp
checks those calls make. Install entries only in the selected root to avoid
patching unrelated interpreter calls into shared helpers.

```sh
support=rrxaslegacyproof.session.settle,rrxaslegacyproof.session.valuespace
support=$support,rrxaslegacyproof.session.charge,rrxaslegacyproof.session.inputvalid
support=$support,llirssa.persistent.metrics,llirssa.persistent.status,llirssa.persistent.ownerlive
support=$support,llirssa.persistent.limitremaining,llirssa.persistent.tighten
support=$support,rrxasmachine.stream.settlechild,rrxasmachine.stream.spend
support=$support,rrxasmachine.stream.valid,rrxasmachine.stream.live,rrxasmachine.epoch.valid
support=$support,llirgraph.index.matchesstamp,llirgraph.index.valid
support=$support,llirgraph.edgeprofile.matches,llirgraph.edgeprofile.identity
support=$support,llirgraph.edgeprofile.ownerlive,llirgraph.edgeprofile.valid
support=$support,llir.module.identity,llir.module.error
support=$support,lllimits.remaining,lllimits.admit,lllimits.advisory,advisory
export CREXX_RXVM_JIT=recursive CREXX_RXVM_JIT_HOT_THRESHOLD=1
export CREXX_RXVM_JIT_RECURSIVE_DIRECT_ROOT=1 CREXX_RXVM_JIT_RECURSIVE_ENTRIES=cycle
export CREXX_RXVM_JIT_RECURSIVE_STACK=0 CREXX_RXVM_JIT_RECURSIVE_DIRECT_PAIR=0
export CREXX_RXVM_JIT_RECURSIVE_BACKEDGES=0
export CREXX_RXVM_JIT_RECURSIVE_PROCEDURE=rrxaslegacyproof.session.indexvalues
export CREXX_RXVM_JIT_RECURSIVE_SUPPORT="$support"
export CREXX_RXVM_JIT_RECURSIVE_LOADSETTP2=1 CREXX_RXVM_JIT_RECURSIVE_REFERENCE_COMPARE=1
export CREXX_RXVM_JIT_RECURSIVE_EXTENDED_GROUP=1 CREXX_RXVM_JIT_RECURSIVE_OWNER_CHECKS=1
export CREXX_RXVM_JIT_RECURSIVE_MINLINKATTR1=1
export CREXX_RXVM_JIT_RECURSIVE_STRETCH=3:43089:43282,43313,43324,43350,43386,43391
CREXX_RXVM_JIT_PROFILE="$scratch/indexvalues.csv" \
  "$vm" --no-autoload "$command_image" "$filesystem_provider" "$codec_provider" \
  -a --opt-level 1 --work 100000000 -o "$scratch/result.rxbin" records.rxas
```

Use `CREXX_RXVM_JIT_RECURSIVE_MINLINKATTR1=0` with the same group to
measure the growth handoff. Verify command output and RXBIN identity in
both arms. Clear the site profile and stretch observation for timing.

#### Inlining the two hash calls in `bucket`

Add `CREXX_RXVM_JIT_RECURSIVE_DIRECT_PAIR=1` to a recursive group that
already contains `llirssa.persistent.bucket` and its integer hash callee.
The caller must have both resolved `CALL2` sites, including the shared
argument and destination at the second site. The decoder checks the
callee's canonical operations, constants, data dependencies and return.
A bytecode change that breaks this match keeps the existing compiled calls.
Selection is specific to this caller and callee shape.

LLVM emits the hash arithmetic in the caller and keeps the child's private
integers in native registers. Each admitted call still checks the target,
the reusable frame's storage and the whole-value return conditions. An
unsupported value or frame takes the ordinary call. All thirteen child
instruction boundaries still poll for interrupts. A pending event activates
the child at the interrupted instruction with its live argument bindings,
the private integers already written and the applicable numeric settings.
The return writes into the original caller cell, including when that cell
supplied the first argument.

`rxvm_jit_recursive_direct_pair` checks both the native and boxed paths,
including an attributed destination and a changed hash constant.
`rxvm_jit_recursive_direct_pair_async` delivers a real `SIGUSR1` inside
the second hash. Its handler changes a partially computed value and the
resumed calculation must use that change.

In a diagnostic run, `recursive_direct_pair_counts` gives each caller
module, procedure PC and call PC, followed by admissions, direct returns,
boxed fallbacks and interrupt exits. Compare identical records invocations
with the switch unset and set in the same executable. A separate profile
and object dump show whether both sites ran inline. Sampling the ordinary
calls from just after the caller's poll through the restored return
estimates how much time eliminating both call windows could save.

To reproduce the records selection, use the release switch VM with the
ordinary VM profiler disabled, the default supporting entries and this
group. The unqualified `nativepair` is the name in the linked records image.

```sh
export CREXX_RXVM_JIT=recursive CREXX_RXVM_JIT_HOT_THRESHOLD=32
export CREXX_RXVM_JIT_RECURSIVE_STACK=1 CREXX_RXVM_JIT_RECURSIVE_DIRECT_ROOT=1
export CREXX_RXVM_JIT_RECURSIVE_PROCEDURE=llirssa.persistent.resolvecomponent
support=llirssa.persistent.descend,llirssa.persistent.reserve,llirssa.persistent.componentbody
support=$support,llirssa.persistent.tcanonical,llirssa.persistent.findcache,llirssa.persistent.bucket,nativepair
support=$support,llirssa.persistent.vcanonical,llirssa.persistent.componentupdate,llirssa.persistent.clobbers
export CREXX_RXVM_JIT_RECURSIVE_SUPPORT=$support,llirssa.persistent.makevalue,llirssa.persistent.addcache,lllimits.advisoryrequest
export CREXX_RXVM_JIT_RECURSIVE_COMPARE=native
export CREXX_RXVM_JIT_RECURSIVE_COMPARE_OUTPUT="$scratch/phase.csv"
export CREXX_RXVM_JIT_RECURSIVE_DIRECT_PAIR=1
"$vm" --no-autoload "$command_image" "$filesystem_provider" "$codec_provider" \
  -a --opt-level 1 --work 100000000 -o "$scratch/result.rxbin" records.rxas
```

## Build and run the tests

Use a CMake-configured LLVM installation with the native target, ORC and optimization passes. The executable uses the ordinary switch core and the selected handler panel. Its separate site profile requires a build with ordinary VM profiling disabled.

On macOS and Linux the research VM loads the adjacent ORC backend only when a
site passes selection and requests compilation. Keep the backend beside the
executable when copying it. If the backend is absent or incompatible, the VM
continues interpreting. The process retains the loaded module and each
execution disposes its generated code. Other build hosts use the direct link.

On a memory-constrained AArch64 guest, check the C compiler as well as the LLVM package. A guest with 9.2 GiB RAM and 4 GiB swap killed GCC 15 under memory pressure while it compiled the research dispatch translation unit at Release `-O3`, even with a single build job. Clang 21 built both the stock and research VMs on that guest.

```sh
# Run from the checkout. Set LLVM_CONFIG to the matching llvm-config if needed.
build=$(mktemp -d)
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Debug \
    -DCREXX_RXVM_JIT_TEST=ON -DCREXX_VM_PROFILING=OFF \
    -DLLVM_DIR="$("${LLVM_CONFIG:-llvm-config}" --cmakedir)"
cmake --build "$build" --target rxas rxbvm rxbvm_jit test_rxvm_jit_native_exits \
    benchmark_awfy_bounce_opt_artifact benchmark_rexxcps_levelb_opt_artifact
# On POSIX hosts, also build the external-signal test executable.
cmake --build "$build" --target rxbvm_jit_async
ctest --test-dir "$build" -R '^rxvm_jit_' --output-on-failure
```

`rxvm_jit_hot_signals` assembles each test image once. It compares the stock switch VM with the research VM disabled, enabled, and enabled with a threshold above the workload's heat. It checks caller-handler skip and unwind, the signal payload's integer and nested attribute, canonical origin, and the source location and process status of an unhandled signal. It requires the expected graph refusals, an unsupported loop and a compiled site whose aliased register prevents native entry. `rxvm_jit_native_exits` independently exercises generated code with deterministic pending-event polls at each instruction and checks overflow after earlier writes.

On POSIX hosts, `rxvm_jit_async_signal` sends a real `SIGUSR1` from a parent process. A test-only rendezvous places delivery after the third increment and before the following branch. The OS handler publishes the pending bit. The VM's ordinary dispatcher invokes the Rexx handler with the address of the branch to resume. That branch then leads to an explicit Rexx `SIGNAL`, which carries the committed counter and identifies its own instruction. The test checks both origins, one delivery of each event, the final counter and the native interrupt exit. The timed executable omits the rendezvous.

`rxvm_jit_call_region` exercises the one-call and three-deep selections on
the same RXBIN. It checks a nested loop through a zero-argument call, the
refusal write visible through the original alias, and each frame's native
call and return counts. On POSIX hosts, `rxvm_jit_call_region_async` delivers
`SIGUSR1` at the deepest return and verifies the committed local value and
canonical origin. The prebuilt tests replay the nested path through the same
entry point in a fresh process with no LLVM backend beside the executable.

`rxvm_jit_attribute_prefix` writes through a reference to an externally bound attribute, grows the array through the interpreter, and verifies that an extra entry blocks compilation. `rxvm_jit_stock_bounce` runs the existing optimized Bounce image on the stock and research VMs. It checks the result, the number of native attribute selections, and the branch taken when each sweep finishes.

`rxvm_jit_method_bounce` checks both returns and collision exits for every ball in an unmodified workload repetition. `rxvm_jit_method_fields` checks writes to an externally bound field against stock interpretation. It also forces an overflow after a write. The caller's Rexx handler sees the original add's PC and the committed field. Skipping the add preserves its destination. The POSIX `rxvm_jit_method_signal` test interrupts just after a field store, checks that the Rexx handler sees the new value and exact continuation, then verifies the remaining calls.

The method tests also alternate two direct call sites with a shared warmup
threshold and load another RXBIN after a positive cache hit. They check both
the visible values and the number of entries before retirement. On macOS and
Linux, `rxvm_jit_missing_backend` checks interpreter fallback with a detached
executable, even when the working directory contains the backend.

For timing, use a profiling-off Release build and the same optimized RXBIN
and libraries for each executable. From the prepared build's `bin`
directory the two workloads run as follows.

```sh
export CREXX_PROVIDER_PATH="$PWD/providers"
CREXX_RXVM_JIT=fused CREXX_RXVM_JIT_POLL=header ./rxbvm_jit ../tests/benchmarks/benchmark_awfy_bounce_opt.rxbin library.rxbin -a 3200
CREXX_RXVM_JIT=fused CREXX_RXVM_JIT_POLL=header ./rxbvm_jit ../tests/benchmarks/benchmark_rexxcps_levelb_opt.rxbin library.rxbin
CREXX_RXVM_JIT=general CREXX_RXVM_JIT_GENERAL_DIRECT=1 ./rxbvm_jit ../tests/benchmarks/benchmark_rexxcps_levelb_opt.rxbin library.rxbin
```

Use `CREXX_RXVM_JIT_POLL=strict` in the same executable for the strict comparison,
and `./rxbvm` for the stock switch control. Use one and 32,000 repetitions
for the short and extended Bounce comparisons. Canonical RexxCPS takes no
arguments and reports its own clause rate.

### Isolating the cost with JIT disabled

Configure the same profiling-off Release build with
`-DCREXX_RXVM_JIT_DISPATCH_CONTROLS=ON`. Build the controls explicitly.

```sh
cmake --build "$build" --target rxbvm rxbvm_jit rxbvm_jit_stock_dispatch rxbvm_jit_dispatch_request \
    rxbvm_jit_no_probes rxbvm_jit_no_request rxbvm_jit_no_backedge \
    rxbvm_jit_no_general rxbvm_jit_rejected_storage
```

From the prepared build's `bin` directory, use this command for each executable.
Set `vm` to the executable name and run the comparisons serially, rotating
the order across rounds. Check the reported benchmark result on each run.
Taken backedges and method entries deliver JIT requests after retiring the
originating instruction and checking for interrupts. Outlined handlers return
the same request to the switch owner as a distinct handler result. If all
pending interrupts are ignored, the selected instruction retains its request.
A delivered interrupt discards the request before changing execution state.

```sh
env -u CREXX_RXVM_JIT -u CREXX_RXVM_JIT_CALLER_LOOP -u CREXX_RXVM_JIT_PROFILE \
    "./$vm" ../tests/benchmarks/benchmark_rexxcps_levelb_opt.rxbin library.rxbin
```

Use the same environment for Bounce with its optimized image and selected
repetition count. A fresh process keeps the setup costs comparable. Report
RexxCPS's clause rate and Bounce's elapsed time in their own units.

- `rxbvm_jit_stock_dispatch` resolves the exact stock dispatch object from
  the switch archive, with the research CLI and dormant site front end linked
  into the executable. Compare with `rxbvm` to observe the link and placement
  change, then with `rxbvm_jit` to observe the research dispatch change in
  that link configuration.
- `rxbvm_jit_dispatch_request` checks for a pending request at every normal
  opcode dispatch. It supports the same JIT modes as `rxbvm_jit`, so both
  request delivery mechanisms can be compared on the same revision with JIT
  disabled and enabled.
- `rxbvm_jit_no_request` bypasses the pending JIT entry check on normal
  opcode dispatch in that control while retaining the entry and interrupt routes.
- `rxbvm_jit_no_backedge` omits JIT branch selection in inline and outlined
  handlers while retaining the pending JIT entry check.
- `rxbvm_jit_no_probes` applies both changes. All three probe controls retain
  method and call boundaries and private opcode handling. Run them with JIT
  disabled.
- `rxbvm_jit_no_general` omits the general native entry and continuation in
  the VM while retaining site code and the other experimental modes. The
  fused mode can also be compared with `rxbvm_jit` using the same settings.
- `rxbvm_jit_rejected_storage` moves the rejected-edge table from the switch
  owner's stack into the existing per-execution site allocation. The same
  cache policy and rejected-edge lookups apply in enabled runs.

Inspect linked `rxvm_run_owned_core` addresses, stack frames and hot dispatch
instructions beside timing. Each switch variant can change compiler register
allocation and linked placement. The measured difference includes both the
source change and the resulting layout and code generation.

Keep the previous research executable and its adjacent ORC module when
comparing revisions. First time both options disabled and each option
enabled in the **same** new executable. Then compare against the previous
research executable and frozen stock. The first comparison holds linked VM
layout fixed. The second includes the cost and placement of the new hooks
even when they never enter generated code. To inspect a physical change,
run these commands on each linked executable with the same LLVM tools.

```sh
llvm-objdump -h "$vm"
llvm-nm -n "$vm" | rg 'rxvm_run_owned_core|rxvm_handler_CALL1_REG_FUNC_REG'
llvm-objdump -d --no-show-raw-insn "$vm" > "$scratch/disassembly"
```

For a research-only edit, also compare the ordinary switch VM with a frozen
build using the same inputs, compiler and flags. Check every text symbol's
name and address and inspect any changed instruction bytes. Set `section=.text`
on ELF or `section=__TEXT,__text` on Mach-O before running the comparison.

```sh
for side in before after; do
    vm="$scratch/$side/rxbvm"
    llvm-nm -n "$vm" | awk '$2 ~ /^[tT]$/' > "$scratch/$side.symbols"
    llvm-objcopy --dump-section "$section=$scratch/$side.text" "$vm" "$scratch/copy"
done
diff -u "$scratch/before.symbols" "$scratch/after.symbols"
cmp "$scratch/before.text" "$scratch/after.text"
```

A changed text size or a moved handler is layout drift. Identical addresses
can coexist with changed instruction contents, such as a different immediate
carrying a diagnostic source line. Use disassembly to identify those changes.

Compare text section address and length, image-relative symbol addresses
and instructions at differences. A different executable hash can be as
small a change as a source-line immediate in an out-of-memory diagnostic.

For a matched measure of direct-call overhead, assemble
`tests/call_cost.rxas` with `rxas -n` and run that image with
`rxbvm call_cost.rxbin -a MODE COUNT`. Use `call-basic` and `inline-basic`
for the joint cost of call, frame handling and return. The `-checked` and
`-numsci` pairs add the receiver check and numeric setup. The `-copy` modes
exercise a linked return value and an explicit inline copy. Every mode warms
the same execution site before measurement and checks the final field and
return checksum. Divide the reported CPU ticks by the reported frequency
and iteration count for CPU seconds per trip. Time full processes separately.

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
| `fused_runtime_guards_by_reason` | Counts failed reservations by cause, including provider selection, callee identity, frame capacity and argument lifetime. A site may have compiled without entering any generated code. |
| `region_kind`, `attribute_links`, `around_exits` | The recognized lowering and its completed native attribute selections and loop-exit branches. `native_iterations` stays zero when only a prefix of the loop ran natively. |
| `attribute_pc`, `exit_pc`, `taken_pc` | For an attribute prefix these identify the guarded lookup, the original `MKREF` that consumes a successful lookup, and the continuation beyond the loop. |
| `method_visits`, `method_side_exits` | In `methods` mode the threshold counts calls reaching the checked prologue. A side exit resumes at a forward branch's fallthrough or after its compiled prefix. A normal exit resumes at the original `RET`. |
| `method_side_exits_by_pc` | Counts side exits at the actual canonical resume PC. A compiled side prefix moves the exit to the original call. |
| `method_side_entries`, `method_side_completions` | Native entries to the selected fallthrough and completions of its four operations. A guard or pending signal can end an entry before completion. |
| `method_call_cache_hits` | Visits that found an already compiled entry in the caller-site cache. The live receiver and frame guards still run. |
| `method_call_handoffs` | Warm direct calls that entered the native method through the callee-entry shortcut. |
| `caller_visits`, `caller_operations` | Returns observed at a candidate caller site and bytecode operations actually retired by its native continuation. A caller entry covers part of one trip. `attribute_links` counts resumes at `MKREF` and `around_exits` counts branches out of the loop. |
| `fused_installations`, `fused_frame_reservations`, `fused_frame_materializations` | Installed private headers, callee frames borrowed for native entries, and those made active on child exits. |
| `fused_operations`, `native_iterations`, `fused_side_exits`, `fused_max_unpolled` | In a fused row these count all retired original caller and callee instructions, inlined returns completed, transfers to child cold paths, and the graph-proved maximum distance between polls or exits. |
| `fused_fast_mkref`, `fused_fast_ret` | Canonical operations completed through the respective opt-in shortcut. Counts are collected only with site profiling enabled. |
| `general_direct_nodes`, `general_helper_nodes`, `general_exit_edges` | Static graph counts, including helper-capable nodes with a specialized path. |
| `general_direct_operations`, `general_helper_operations`, `general_strlen_direct`, `general_strlen_fallback` | Dynamic bytecodes retired directly and through a helper, and the paths taken at specialized string lengths. A helper that raises counts as a fallback attempt but does not retire the instruction. |
| `general_installations`, `native_iterations`, `general_max_iterations`, `general_multi_iteration_entries`, `general_exits_by_pc` | Header installations, native backedges, longest run in one entry, number of entries taking multiple backedges, and exit counts by reason and canonical PC. |
| `general_calls`, `general_returns`, `general_nested_calls`, `general_nested_returns` | Dynamic compiled call and return counts. The totals include the nested operations. A call returning through the interpreter records no compiled return. |
| `general_call_guards`, `general_return_guards`, `general_call_refusals_by_pc`, `general_budget_retry_pc` | Dynamic guard exits, static rejected targets with their coordinates and reasons, and the root PC where expanded code exceeded its budget. Child exits include module and procedure coordinates. |
| `general_reactivation_clean_frames`, `general_reactivation_partial_frames`, `general_reactivation_full_frames` | Static child call contexts needing no slot resets, selected slot resets or a full register-table reset on reactivation. |
| `general_warm_call1_hits` | Dynamic `CALL1` activations using an already-bound child with a clean slot mapping. |
| `jit_compile_ns` | Monotonic elapsed time for a profiled general or fused site compilation attempt. Site profiling also instruments the generated code, so use separate profiling-off runs for timings. |
| `native_retired_by_exit`, `native_retired_unknown` | Method and caller transfer counts grouped by outcome, canonical resume word and retired bytecode length. Each bin has the form `outcome@pc:length=count`. Unknown transfers have no valid length sample. |

Use `python3 profile_report.py "$build/sites.csv"` from this directory to
rank the paths and read entries, native-to-VM transfers and mean retired RXVM
bytecodes per transfer. Each sample covers only the generated instructions
that retired before that transfer. A method's side prefix counts the operations
before its branch and the side operations it executed. Use native timings or
sampling for elapsed-time attribution.

For bytecode coverage, collect a matched counts CSV with a stock switch VM
built with `CREXX_VM_PROFILING=ON`. Use the exact same RXBIN, loaded modules,
arguments and canonical dispatch as the JIT run. Verify successful completion
and matching results in both runs.

```sh
"$stock_vm" --profile=counts --profile-output "$build/stock.csv" "$image"
python3 profile_report.py --stock-profile "$build/stock.csv" "$build/sites.csv"
```

Pass the program's usual modules and arguments to the stock command too.
The report divides recorded native retired bytecodes by the stock instruction
count. Unmeasured transfers or active region kinds without a census make the
percentage a lower bound. A legacy JIT CSV with no recorded lengths for its
active sites shows coverage as unavailable.

To inspect what actually ran, set `CREXX_RXVM_JIT_METHOD_OBJECT` to an
absolute path for a new scratch file on macOS or Linux. ORC writes the
first compiled method, caller continuation or fused loop's relocatable object and uses
that same buffer for execution. Enable only the caller option to capture its
object specifically. Run `llvm-objdump -d --no-show-raw-insn` on the file and match
exit coordinates against the site profile and the same RXBIN disassembly.
Leave the variable unset for timings.

For CPU sampling on macOS or Linux, set `CREXX_RXVM_JIT_CODE_MAP` to a new
absolute scratch path. After linking each native region, the backend appends
its actual start and object symbol extent in hexadecimal, followed by a label
with the region kind, decimal canonical entry PC and process ID. For example,
Bounce's method has label `rxvm_method_pc_386_pid_<pid>` and the caller
continuation has `rxvm_caller_pc_741_pid_<pid>`. Fused Bounce uses `rxvm_fused_pc_712_pid_<pid>`.
For recursive code the map also lists the linked procedure bodies, labelled
`rxvm_procedure_<entry>_group_<root>_pid_<pid>`. LLVM can add a suffix to
the procedure symbol. Match sampled return addresses in those bodies to
the disassembly of the same generated object to attribute VM helper calls
to their callers. On macOS, start sampling
once the map contains the desired regions, then run the report from this
directory.

```sh
sample "$vm_pid" 3 1 -file "$scratch/sampled.txt"
python3 sample_report.py --calls "$scratch/sampled.txt" "$scratch/code.map"
```

The report subtracts immediate child counts from each node in the main-thread
call graph. It maps single unknown addresses and reports sample shares.
With `--calls`, it also counts samples below each generated return address.
Match the offset to the instruction following a call in the captured
object. In the fused loop, the immediate canonical PC passed to the helper
identifies the original operation. These callee counts are inclusive and
can overlap the exclusive leaf-symbol counts above them.
On Linux, use `perf record -- …` followed by `perf script -F pid,ip,sym` and
match the instruction addresses for that PID against the map's half-open ranges.

If `perf` is unavailable, a Python-enabled GDB with Linux pidfd support can
sample a benchmark it launches. From the prepared build's `bin` directory,
use an absolute repository path in `repo` and a fresh scratch directory.

```sh
(
  if CREXX_PROVIDER_PATH="$PWD/providers" CREXX_RXVM_JIT=methods \
     CREXX_RXVM_JIT_CALLER_LOOP=1 CREXX_RXVM_JIT_CODE_MAP="$scratch/gdb-code.map" \
     gdb -q -nx -batch -x "$repo/research/rxvm-jit/vm/gdb_sample.py" --args \
     ./rxbvm_jit ../tests/benchmarks/benchmark_awfy_bounce_opt.rxbin library.rxbin -a 26000 \
     >"$scratch/gdb-sample.txt" 2>&1; then
    sed -n -e 's/^.*\(benchmark=awfy_bounce .*\)$/\1/p' -e '/^PASS: AWFY Bounce$/p' \
      -e '/^PID [0-9][0-9]*: /,$p' "$scratch/gdb-sample.txt"
  else
    gdb_sample_status=$?
    tail -n 24 "$scratch/gdb-sample.txt" >&2
    exit "$gdb_sample_status"
  fi
)
```

The sampler waits up to 10 seconds for two mapped regions, then takes 1,600
randomly spaced PC samples and lets the program finish. Override these defaults
with `CREXX_RXVM_GDB_WARMUP_SECONDS`, `CREXX_RXVM_GDB_MAP_REGIONS`, and
`CREXX_RXVM_GDB_SAMPLES`. It verifies the sample count and process exit status.
The scratch transcript retains the debugger's stop notices and diagnostic output.
Debugger stops perturb execution, so use these shares for attribution and a
separate uninstrumented run for timing.

Use a fresh map for each sampled execution. A retired region's address can
be reused, so these records describe a run without changes to the code's
lifetime. A map write failure leaves the compiled region usable.

For a same-executable comparison of native block layout, set
`CREXX_RXVM_JIT_COLD_INTERRUPTS=1` to tell LLVM that the pending-event
branch in a method is unlikely. The default omits the branch weight.
On the AArch64 Bounce method, the hint lets the no-event path fall through
all 27 checks. Both layouts read the pending word before each operation
and return the exact bytecode PC on interruption.

Set `CREXX_RXVM_JIT_PRIVATE_TEMP=1` in either method mode to keep modified
frame-local register bindings in LLVM SSA values. A link to an attribute
still reads and writes the live attribute. The generated code materializes
the current bindings on each guard, interrupt and normal exit, and before
entering a compiled branch fallthrough. The native-exit tests check pointer
identity and visible values at each affected bytecode boundary.

Set `CREXX_RXVM_JIT_SIDE_PATH=1` in either method mode to try the first
forward `BRF` fallthrough. The stock Bounce exit census selected this
branch ordinal, whose fallthrough is word 440 in the experimental image.
The decoder accepts a matching four-op field store and argument setup
from ordinary RXBIN. Native execution resumes at the canonical
`SWAPCALL`, which retains the normal call and callee behavior. The
setting is independent of `CREXX_RXVM_JIT_PRIVATE_TEMP`.

## Workload audit and algorithmic-efficiency profiler

`rxbvm_audit` instruments the stock switch VM without JIT overhead to collect
two JSON datasets in separate runs (`CREXX_RXVM_AUDIT_OUTPUT=/path/to/out.json`):

- `CREXX_RXVM_AUDIT_SAMPLE=1` (`CREXX_RXVM_AUDIT_HZ`, default `1000`): a
  low-overhead (`~1%`) `ITIMER_PROF` statistical call-stack profiler recording
  exclusive leaf samples, inclusive call-stack samples, VM phase shares, and
  optional subtree attribution under `CREXX_RXVM_AUDIT_ROOT=<substring>`.
- `CREXX_RXVM_AUDIT_CENSUS=1`: a deterministic dynamic instruction, call-edge,
  backedge, value-representation (`RET_REG` scalar share, `REQ`/`RNE`
  non-numeric constant-string share), 4-way argument/result memoization-hit
  probe, and `CHAIN_COVERED` reference-slot scan census.

Combine both runs (and an optional emitted JIT `.o` file) into a compact text
report with `audit_report.py`:

```sh
python3 research/rxvm-jit/vm/audit_report.py \
  --sample "$scratch/sample.json" \
  --census "$scratch/census.json" \
  --jit-object "$scratch/auto-batch.o"
```

When `--jit-object` is supplied, `audit_report.py` disassembles the native
object with `llvm-objdump` and reports per-procedure instruction counts, memory
loads/stores, calls, branches, and AArch64 `ldapr`/`ldar` acquire-barrier
counts. Run `ctest -R '^rxvm_jit_audit$'` to verify the profiler and report.

## Automatic batch compilation

Set `CREXX_RXVM_JIT=auto` on `rxbvm_jit` to enable general-purpose, automatic
procedure and loop compilation on unchanged RXBIN without procedure lists or
manual region coordinates:

```sh
CREXX_RXVM_JIT=auto "$build/bin/rxbvm_jit" "$image" ...
```

- **Hotness, background ORC worker and per-procedure `.o` cache**: Procedures
  are pre-registered in deterministic module order up to 16,384 slots and
  accumulate execution weight (`+16` per call or taken backedge, with a 1-slot
  MRU backedge fast path). At each `CREXX_RXVM_JIT_AUTO_EPOCH` (default
  `600000`, doubling to `2400000`), eligible procedures with
  `heat >= CREXX_RXVM_JIT_HOT_THRESHOLD` (default `450000`) and bounded
  `span * (owned_locals + 1)` compile on a dedicated background worker thread
  (`CREXX_RXVM_JIT_ASYNC`, default `1`; set `0` for synchronous compilation)
  and publish entry pointers atomically without stalling interpretation. Each
  procedure (plus any embedded `alwaysinline` leaf callees) lowers to an
  ASLR-independent relocatable `.o` keyed by a 128-bit FNV-1a hash of the LLVM
  target, value layout, and canonical decoded IR, and persists atomically under
  `CREXX_RXVM_JIT_CACHE` (default `${TMPDIR:-/tmp}/crexx-rxvm-jit-cache-<uid>`,
  `0`/`off` to disable, or an explicit directory path).
- **Representation and ABI**: Compiled procedures use a 7-register C ABI
  `(rt, ret_cell, argc, a0..a3) -> {status, ret_i64}` with omitted-argument
  defaulting for read-only trailing formal parameters. Non-aliased local
  integers live in unboxed `i64` SSA registers (`Mem2Reg`), local link slots
  stay in SSA pointers, fixed unlinked globals and constant pools resolve via
  invariant runtime-table loads (so cached `.o` files carry zero process-local
  data pointers), and dead-local `MKREF -> LINKREF` pairs elide
  reference-identity creation. Procedures without boxed owned locals execute
  frame-free; others borrow pre-initialized per-depth `warm_frames` slots and
  only trigger reference-lifetime walks when `MKREF` cells are live. Both
  `AUTO_OP_ELIDED_LINKREF` (scoped per candidate local rather than vetoed by
  unrelated procedure `SWAP`s) and `OP_MKREF_REG_REG` (`O(1)` direct
  `unlinked_attributes[imm - 1]` check before fallback scan) avoid linear
  attribute scans on wide composite objects (`schema_ver = 9`).
- **Synchronous cold-call trampoline, signals and deoptimization**: Calls from
  compiled code to uncompiled procedures execute synchronously inside a bounded
  re-entrant interpreter sub-invocation (`JIT -> cold -> JIT`, depth up to 128)
  sharing the thread's signal scope without unwinding active JIT frames; a cold
  subtree may call back into compiled procedures directly. Escaping Rexx
  signals, `exit`, unsupported opcodes, arithmetic overflows, conversion errors,
  and `Monotonic`-polled external interrupts lazily reconstruct exact live
  `stack_frame` chains bottom-up from active shadow records so returning
  `sigcall` handlers, unwinding `sigbr` handlers, and non-local `mkref`
  lifetimes observe canonical bytecode boundaries.
- **Bytecode-proved pure memoization (`CREXX_RXVM_JIT_MEMO`)**: Enabled by
  default (`1`; set `0` to disable), a static fixed-point verifier over the
  module call DAG proves `PURE_SCALAR` and `PURE_READONLY` procedures with
  1–4 scalar/object parameters, scalar integer returns, and zero writes, links
  to caller arguments, calls to unproved targets, or signal raises. Eligible
  procedures probe a 128-entry direct-mapped cache validated against 8-bucket
  attribute-write epochs and `global_epoch` (`ENDLIFE`/frame retirement); any
  procedure with `< 32` hits after `256` probes auto-disables memoization.
- **Diagnostics**: Set `CREXX_RXVM_JIT_AUTO_STATS=1` (summary including
  `cache_hits`, `stall_ms`, `bg_compile_ms`, `sync_cold`, and `memo_*` counters)
  or `2` (per-batch `lower_ms`/`opt_ms`/`codegen_ms`, top `deopt_op`,
  `helper_op`, `rejected_proc`, `root_entry`, and `proc_deopt`), and
  `CREXX_RXVM_JIT_AUTO_OBJECT` to capture emitted `.o` files. Run
  `ctest -R '^rxvm_jit_auto$'` to verify cold/warm object-cache reuse,
  synchronous `JIT -> cold -> JIT` re-entrancy, pure/read-only memoization and
  invalidation, aliases, returning handlers, and asynchronous `POSIX_USR1`
  delivery.
- **Baseline status and open items**: On 5-round rotated Release panels across
  macOS (`arm64`) and Linux (`aarch64`), `CREXX_RXVM_JIT=auto` achieves
  `3.000×` Mac / `3.115×` Linux warm (`1.974×` / `1.713×` cold) on `rrxas`
  (`records.rxas`) and `1.352×` Mac / `1.433×` Linux warm geometric mean across
  the 14-benchmark RXVM suite (`1.191×` / `1.244×` cold, up to `3.912×` /
  `4.221×` on Queens), with all 56 `rxvm_jit` CTests passing. Remaining JIT-side
  lowering extensions are unboxed `double` float SSA (Mandelbrot), inline
  `BSET*` / constant-pool `BGET*_BINARY` / ASCII `FNDBLNK` (JSON, Base64),
  cold-helper lowering for `SAY`/`PARSE*`, and inline caches for `DCALL` /
  `SRCMETHODSEL`; deep-value-copy ceilings on DeltaBlue, Towers, and Storage
  belong to `copy_value` / `PERF-NEXT-01`. Product integration still requires
  `rxtvm` threaded-dispatch hooks, bounded `.o` cache eviction / short-exit
  batch cancellation, compile-failure injection, and `PERF-JIT-01-AC05`
  sanitizer/layout qualification.

The loop census covers executed direct backwards branches. The method census covers eligible prologues. Both measure frequency. A cycle profile is needed to estimate the cost of a site and its callees. Module relinking retires the execution's JIT state. Debug execution, interrupt handlers and sparse workers run in the interpreter. Threaded dispatch and compile-failure injection remain open in the [roadmap](../../../performance/ROADMAP.md#rxvm-performance-investigation--perf-jit-01).
