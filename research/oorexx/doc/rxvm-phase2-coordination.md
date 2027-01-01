# Phase 2 RXVM Coordination Proposal: Intra-Execution Frame Fibers (`rxfiber`) & `OOMSG` Call-Site PIC

**Status:** **`RFAM-R1` `P0` (VM primitives) and `P1` (`ORX-STEP-06a` / `ORX-AC-10` ooRexx uptake) Implemented & Qualified** across `llorexx`, `rxbvm`, `rxtvm` (`--no-jit` & `--jit`), `rxlean`, and `rxforge -O2`; **`P2` `ICACHE` / `OOMSG` (`ORX-STEP-06b` / `ORX-AC-11`) remains gated on the profiling-off Release benchmark scorecard**.\
**Baseline Note:** `RFAM-R1` `P0` landed cooperative `rxfiber` (`FIBERFORK`, `FIBERPARK`, `FIBERYIELD`), `_rxroots.collect_handles` (`RXFLAG_HEAP_HANDLE`), and `_rxcheckpoint.arm` in `interpreter/`, and `ORX-STEP-06a` wired Level O's runtime, compiler, and stdlib onto those primitives with zero `refmake` dirty-frame walks.

---

## 1. Problem Statement: Shared-Nothing RXVM vs Shared-Heap ooRexx Concurrency

### 1.1 cREXX Non-Negotiable Concurrency Invariants
As established in [`docs/ai-context/CREXX_CONCURRENCY.md`](../../../docs/ai-context/CREXX_CONCURRENCY.md):
1. **Single-Owner `rxvm_context`:** One RXVM execution owns its globals, call frames, register files, references, and heap overlays. A live `value *`, object slot, or native handle **never** crosses to another OS thread.
2. **Canonical `ChannelValue` (`RXCV`) Boundaries:** Multi-core worker threads (`CHANOPEN`..`CHANRELEASE`, opcodes `513..518`, provider `1`) exchange immutable serialized `ChannelValue` trees and reconstruct receiver-owned objects.
3. **Portable `rxlean` / WebAssembly Support:** Single-threaded builds (`CREXX_VM_SINGLE_THREADED=1`) omit OS threads completely while preserving identical core RXVM frame and register semantics.

### 1.2 ooRexx 5.x Activity & `GUARD` Semantics
In ooRexx 5.x, concurrency is expressed over a **shared mutable object graph**:
- **`REPLY [expr]`:** Immediately returns `expr` to the caller activation while the **current method frame continues executing concurrently** from the clause following `REPLY`, retaining its live local variables and `SELF`!
- **`Object~start(msg, ...)` / `Message~start`:** Spawns a concurrent message invocation on an object living in the same `OoHeap`, returning a `.Message` future whose `~result` blocks the reader if not yet completed.
- **Per-Scope Variable Pool Locks & `GUARD ON/OFF [WHEN expr]`:** By default, methods are `GUARDED` — acquiring an exclusive re-entrant lock on the `(receiver.slot, defining_class_id)` Object Variable Pool (OVP), while `UNGUARDED` methods (or methods executing `GUARD OFF`) run without holding that OVP lock. `GUARD ON WHEN expr` (and `GUARD OFF WHEN expr`) suspends the current activity until `expr` evaluates to `.true`, **automatically waking and re-testing `expr` whenever another activity mutates an exposed variable in `(receiver.slot, defining_class_id)`**!

---

## 2. Evaluation of Three Stage 2 Concurrency Architectures

| Dimension | Option A (Recommended): Intra-Execution VM Frame Fibers (`rxfiber`) + `ChannelValue` Workers | Option B: OS-Thread Single-Mutator Kernel Lock ("GIL") | Option C (Rejected): Free-Threaded `rxvm_context` / `OoHeap` Locking |
| --- | --- | --- | --- |
| **`CREXX_CONCURRENCY.md` compliance** | **100% preserved** — `OoHeap` and all `value *` stay inside one `rxvm_context` on one OS thread; multi-core work uses `CHAN*` (`513..518`) + `ChannelValue` | **Violates Invariant #1** if multiple `pthread`s mutate one shared Level B `OoHeap` or migrate `rxvm_context` across TLS | **Violates Invariants #1, #2, #3** across the entire VM |
| **Data-race & ASan/TSan safety** | **Zero C-level races by construction** — deterministic single-thread fiber switching at explicit RXAS yield/park points | Prone to TLS, signal-mask, native-stream, and callback re-entrancy bugs across threads | High deadlock, ABA, and stop-the-world mark-sweep GC barrier risk |
| **Single-thread cost on B / G / C / N** | **Zero** — non-fiber programs never allocate fiber stacks or touch locks | Lock acquire/release on I/O & scheduler boundaries | Atomic/mutex overhead on every register/array/string write |
| **`rxlean` / WebAssembly portability** | **Works everywhere**, including `CREXX_VM_SINGLE_THREADED=1` / Wasm! | Fails on single-threaded / freestanding Wasm hosts | Fails on single-threaded hosts |
| **`GUARD WHEN expr` wake cost** | **$O(1)$ deterministic** — checks OVP `mutation_epoch` dirty list purely in user/VM scheduler without OS `pthread_cond_broadcast` storms | Expensive OS condvar wake/sleep round-trips on every exposed attribute write | Very high fine-grained per-OVP mutex + condvar contention |
| **True multi-core CPU parallelism** | Provided cleanly via Level O `TaskService` / `ChannelValue` bridge over RXVM provider `1` & `2` | **None** for Rexx code (serialized by GIL); only overlaps blocking C syscalls | Parallel, but at unacceptable VM complexity and single-thread slowdown |

### Why Option C (Free-Threaded `rxvm_context` Locking) Is Rejected
RXVM's register model (`value` structs with inline integer/float/decimal fields, COW UTF-8 string buffers, and unboxed array pointers) and `rxforge`'s C codegen assume exclusive single-thread ownership of every frame and global register. Introducing fine-grained locks or atomic reference counts into `value` or Level B arrays would slow down all five cREXX compilers (B, G, C, N, O) and require stop-the-world safepoints in `rxvm` and `rxforge`. Option C is unconditionally rejected.

### Why Option A Beats Option B (OS-Thread Single-Mutator GIL)
In upstream ooRexx, 99% of `REPLY` and `GUARD WHEN` usage is cooperative state coordination (producer/consumer queues, active objects, asynchronous `.Message~start` pipelines, `.Alarm` timers) rather than CPU-parallel shared-memory number crunching (which upstream ooRexx itself serializes heavily on interpreter kernel locks!). Option B (an OS-thread GIL) pays OS thread creation, stack memory, TLS migration, and `pthread_cond_t` syscall costs without delivering multi-core Rexx speedup — and breaks `rxlean`/Wasm. Option A (`rxfiber`) executes the exact same `REPLY`, `Message~start`, `Alarm`, and `GUARD WHEN` semantics in microseconds inside one `rxvm_context`, while delegating genuine multi-core parallel workloads to cREXX's existing `CHANOPEN`/`CHANSTART`/`CHANWAIT` worker pools via `ChannelValue`!

---

## 3. Recommended Design: Intra-Execution VM Frame Fibers (`rxfiber`)

### 3.1 VM Execution Model
An `rxvm_context` gains an optional lightweight **`rxvm_fiber_table`** (allocated lazily on the first `FIBER*` opcode so non-fiber Level B/G/C/N programs incur zero memory or dispatch cost):

```text
rxvm_context (1 OS thread, 1 shared globals[] + OoHeap)
  +-- active_fiber_id : uint32_t (0 = root main fiber)
  +-- fibers[] :
        fiber[0] (Root):   [frame_0 -> frame_1 -> caller_of_reply]  (RUNNABLE)
        fiber[1] (Child):  [detached_reply_method_frame -> ...]     (PARKED on OVP #42 epoch)
        fiber[2] (Async):  [Message~start frame -> ...]             (RUNNABLE)
```

Because RXVM frames are already heap-allocated/recycled structs (`stack_frame` linked via `prev_frame` with per-frame register vectors rather than native C `alloca` frames!), switching fibers inside `rxbvm` / `rxtvm` does **not** require platform-specific assembly (`makecontext`/`ucontext` or x86/ARM stack switching)! Switching from `fiber[a]` to `fiber[b]` simply saves `(current_frame, pc)` into `fibers[a]` and loads `(current_frame, pc)` from `fibers[b]` inside the main interpreter dispatch loop!

*(For `rxforge` AOT C emission, methods containing `REPLY` or transitive `GUARD WHEN` compile as state-machine continuations or delegate their fiber entry through the embedded `rxvm` frame runner while leaf pure-compute methods remain direct C functions.)*

### 3.2 Proposed Minimal RXAS Opcode Band (`rxfiber`)
Three capability-gated instructions (under `RXOP_CAP_FIBER` or `RXOP_CAP_CONCURRENCY`):

| Proposed RXAS Form | Semantics |
| --- | --- |
| `fiberfork status, child_fiber_id, mode, payload_reg` | **`mode = 1` (`REPLY` split):** Detaches the *current* `stack_frame` as the root frame of a new runnable fiber `child_fiber_id` whose PC resumes at the instruction after `fiberfork`; simultaneously returns `payload_reg` to `current_frame->prev_frame` on the **calling** fiber without pausing the caller!<br>**`mode = 2` (`Message~start` spawn):** Allocates a new runnable fiber seeded with an invocation frame for the target dispatcher procedure. |
| `fiberpark status, wake_channel_or_tag, timeout_us` | Suspends `active_fiber_id` (`STATE_PARKED` on `wake_channel_or_tag` and optional monotonic deadline `timeout_us`, supporting `.Alarm`/`.Ticker` and `GUARD WHEN`!) and immediately switches `rxvm_context` to the next runnable fiber. If no fiber is runnable and active `CHAN*` I/O or timer deadlines exist, waits via the `rxvm_context` event poll (`chanwait`); if all fibers are deadlocked with zero pending timers/channels, returns deterministic deadlock status (`SYNTAX 99.9xx`) rather than hanging forever! |
| `fiberyield status, wake_tag` | If `wake_tag > 0`, marks any fibers parked on `wake_tag` (e.g., an OVP `(slot, defining_class_id)` ID whose exposed variable just mutated, or a completed `.Message` ID) as `STATE_RUNNABLE`. Optionally rotates `active_fiber_id` to the tail of the runnable queue after a bounded clause quantum (e.g., every $Q = 256$ clauses when `runnable_count > 1`) so compute loops after `REPLY` interleave fairly. |

### 3.3 Deterministic `GUARD ON / OFF [WHEN expr]` Protocol over `rxfiber`
Each `(slot, defining_class_id)` OVP record in `OoHeap` adds three integers:
- `owner_fiber_id` (`0` = unlocked)
- `lock_depth` (re-entrant lock count for `owner_fiber_id`)
- `waiter_count` (number of fibers currently parked on this OVP)

1. **Guarded method entry / `GUARD ON`:** If `owner_fiber_id == 0` or `owner_fiber_id == active_fiber`, increment `lock_depth`. Otherwise increment `waiter_count` and execute `fiberpark status, ovp_wake_tag, -1`.
2. **`GUARD OFF` / method exit (`FINALLY` unwind):** Decrement `lock_depth`; when `lock_depth == 0`, set `owner_fiber_id = 0` and if `waiter_count > 0`, execute `fiberyield status, ovp_wake_tag`.
3. **Exposed variable write in OVP:** Fast integer test `if ovp.waiter_count > 0 then fiberyield status, ovp_wake_tag` — **zero cost (`waiter_count == 0`)** whenever no `GUARD WHEN` fiber is waiting on that specific OVP!
4. **`GUARD ON WHEN expr`:** Acquires the OVP guard, evaluates `expr`; while `expr` is `.false`, releases the OVP guard, parks on `ovp_wake_tag` (`waiter_count += 1`), and upon wake re-acquires the OVP guard and re-evaluates `expr`!

### 3.4 Multi-Core Parallelism via `ChannelValue` Worker Services
When an ooRexx application wants true multi-core CPU parallelism across 8+ cores (beyond cooperative `REPLY` concurrency):
- Level O Stage 2 exposes `.WorkerPool` (backed directly by RXVM provider `1` local-thread pool and provider `2` isolated-process pool via `CHANOPEN`..`CHANRELEASE` `513..518`).
- Submitting work serializes immutable `.String`, `.Bytes`, `.Array`, `.Directory`/`.StringTable` (JSON/RXCV-compatible value graphs) into `ChannelValue`, runs an independent Level O worker `rxvm_context` on an OS thread pool, and integrates completion seamlessly with `fiberpark` on the controller's `chanwait` handle — uniting ooRexx ergonomics with 100% of `CREXX_CONCURRENCY.md`!

---

## 4. Optional Stage 2 Dispatch Acceleration: `OOMSG` 4-Way VM PIC

### 4.1 Stage 1 Pure-Rexx Baseline & Empirical Gate
In Stage 1, `lloemit` emits a **2-way call-site `behav_id` PIC** in pure Level B Rexx together with an inline `slot == 0` unshadowed `.String` operator fast path (`+`, `-`, `*`, `/`, `=`, `<`, `>`, `||`, `' '`).

Under `AGENTS.md` ("Extend the ISA only when instruction-level execution or operand integration is justified"), **no `OOMSG` VM opcode will be proposed for implementation unless `ORX-STEP-06` Release measurements (`rxbvm`, `rxtvm`, and `rxforge -O2`) on `awfy_richards`, `awfy_bounce`, `awfy_list`, `awfy_queens`, `awfy_storage`, and `rexxcps_2_2` demonstrate that pure-Rexx 2-way PIC lookup remains a dominant bottleneck.**

### 4.2 Candidate `OOMSG` Design (If Justified by `ORX-STEP-06` Profiling)
If empirical profiling justifies VM-level dispatch support, a single dialect-neutral dynamic-dispatch hook (reusable by Level O `ooRexx` and dynamic interface/protocol dispatch) can avoid intermediate Level B call-wrapper frames on PIC hits:

```text
oomsg      result_reg, recv_reg, selector_const, caller_scope_const, argc, arg1..argN
oomsgsuper result_reg, recv_reg, selector_const, super_class_reg,    argc, arg1..argN
```

- **Per-PC 4-Way Inline Cache Table (`rxvm_pic_slot`):**
  Keyed on `(behav_id_int, caller_scope_const)` -> `(target_rxvm_proc_ptr, method_def_class_id, flags)`.
- **Why Zero Global Cache Invalidation Is Needed:**
  Because Level O `OoBehaviour` is **Copy-on-Write with strictly monotonic `behav_id` integers**, `Class~define` and `Object~setMethod` allocate a new `behav_id` rather than mutating an old `behav_id` in place. Stale `(behav_id, ...)` PIC entries simply age out naturally via 4-way round-robin replacement without ever returning a wrong method target!
- **Slow-Path Fallback:**
  On a 4-way miss, `oomsg` invokes a module-registered pure-Rexx resolver procedure `oo_resolve_and_cache(...)` which performs MRO lookup, `PRIVATE`/`PACKAGE` visibility validation, or `UNKNOWN` / `NOMETHOD` routing, and returns the resolved `(proc_id, def_class_id)` to populate the 4-way cache slot.

---

## 5. Coordination Status & Remaining `ORX-STEP-06b` (`P2`) Gate

1. **Completed (`ORX-AC-01`..`ORX-AC-10` / `ORX-STEP-06a`):**
   - `RFAM-R1` `P0` landed `rxfiber`, `RXFLAG_HEAP_HANDLE` + `_rxroots.collect_handles`, and `_rxcheckpoint.arm` in RXVM / `rxforge`.
   - `ORX-STEP-06a` delivered 5-way-parity `REPLY` (using `_may_reply` + `FIBERFORK RRPR` + `OoReplyBox` so `llorexx`, `rxbvm`, `rxtvm` `--jit`, `rxlean`, and `rxforge -O2` share one exact implementation), per-OVP re-entrant `GUARDED` locks, basic-block `GUARD ON/OFF WHEN` loops with simple & exposed-stem OVP wakes, `Object~start`/`Message~start`, `.Alarm`, `.Ticker`, `RXFLAG_HEAP_HANDLE` `OoHeap` GC + `_rxcheckpoint` `UNINIT`, and zero-`refmake` runtime/stdlib modules defaulting `rxc-o --forge` to `-O2`.
2. **Next (`ORX-STEP-06b` / `ORX-AC-11`):**
   - Measure profiling-off Release timings (`rxbvm`, `rxtvm --jit`, `rxforge -O2`, and static-linked `rxnano` XIP) across `tests/benchmarks/cross-runtime/oorexx/*.rex` and `rexxcps_2_2.rex`.
   - Present the empirical Release scorecard to **Adrian** and **`crexx-rxvm-infra`** before any `P2` `ICACHE` / `OOMSG` addition to `RXAS 1.0`.
