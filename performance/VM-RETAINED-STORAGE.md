# VM-RETAIN-01: lazy pressure relief for cached frames

Status: **five-millisecond soft slices accepted; selected local qualification complete with the peak-memory tradeoff accepted; broader platform and long-campaign acceptance open**.

This is the owning VM design and implementation plan. The
[performance roadmap](ROADMAP.md) records its selection state; Three Claims
SC-STEP40 retains its application/recovery acceptance criteria. Earlier
per-return budgets and extent-owner indexing are alternatives, not approved
requirements for the preferred design below.

## Outcome and selected direction

Adrian prioritises normal execution speed and permits occasional reclamation
pauses. Prefer **periodic owner-thread pressure checks followed by whole-frame
eviction** from existing procedure recyclers. Preserve lazy storage reuse
between collections. No register search occurs on an ordinary return, and no
tracking hook is added to allocation, free, MOVE or attribute growth.

The permitted steady-state addition is one retirement countdown and rare
zero branch. Ordinary opcode value allocation, resize, reset, MOVE and physical
free paths must receive no new tracking, tests, locks, TLS lookups or accounting.
Preserve baseline frame allocation geometry and established hot context-field
offsets on each qualified ABI. The implementation follows the approved revision
below. The selected ARM64 speed, resource and lifecycle checks are qualified;
wider platform and application acceptance remains open.

The initial return-path cost is a private worker countdown and rare branch.
Fresh physical frames receive zeroed private grace/roster flags; existing frame
reuse does not update those flags. Preserve the 176-byte `value`, fixed slab geometry and
existing ownership rules. No extent-holder index, root-owner forest, per-frame
LRU, reference-count change, public ISA or RXBIN change is proposed.

This is **soft pressure relief**, not an instantaneous cache or process-memory
cap. A large retirement may overshoot a threshold before the next check.
Active frames, live globals, native/plugin-pinned frames and native calls that
delay the safe point remain outside reclamation. Allocator-live memory and RSS
are separate observations; libc may keep pages resident after VM allocations
have been released.

Adrian accepted the reported peak-memory tradeoff on 21 November 2026 after
two matched, opposite-order campaign comparisons. Retain the sliced collector:
the shorter maximum visits justify the confirmed higher transient peak RSS
and managed capacity in this bounded screen. This accepts the reviewed
candidate, not a general waiver of future resource regressions or a claim of
bounded long-campaign memory. The ordinary launcher uses the accepted core.

## What other runtimes support

These are policy analogies, not evidence that their collectors can be copied
into cREXX or that a specific interval will be optimal.

| Primary source | Relevant mechanism and implication |
| --- | --- |
| [CPython GC documentation](https://docs.python.org/3.14/library/gc.html) | Full collection also clears several built-in type free lists. Cache reuse during normal execution can coexist with occasional cache flushing. |
| [Oracle G1 periodic collection](https://docs.oracle.com/en/java/javase/26/gctuning/garbage-first-g1-garbage-collector1.html) | Periodic collection is configurable and can be gated by elapsed time and system load. An event count need not be the only collection trigger or throttle. |
| [Go GC guide: memory limit](https://go.dev/doc/gc-guide) | A soft memory target permits overshoot to avoid spending excessive CPU attempting an impossible target. Pressure relief needs a low-yield/thrashing policy. |
| [jemalloc manual](https://jemalloc.net/jemalloc.3.html#background_thread) | Background threads purge already-unused pages; decay trades CPU cost against memory retention. Language/value detachment and backend page release are distinct stages. |

The cREXX inference is to keep normal reuse cheap, sample pressure sparingly,
perform ownership-sensitive cleanup on the owner thread, and consider backend
free/purge offload only after measuring where collection time is spent.

## Review findings and selected revision

The read-only source/native audit against `45ace36f6` found:

- Ordinary value/slab/extent allocation, resize, release, reset and cleanup
  implementations are unchanged. Sampled ordinary Release helper instruction
  streams also match after normalizing relocation targets. This is structural
  evidence, not a proof of unchanged end-to-end timing.
- The provisional normal return performs the countdown plus a separate generic
  pending check. The intended inner path needs only the countdown/zero edge.
- Frame owner/grace additions enlarge the normal ARM64 frame from 184 to 200
  bytes. With one local, two globals and nominal argument capacity, the request
  crosses from 1,016 to 1,032 bytes, changing the 1 KiB allocator class to 2 KiB.
- Cold reaper state inside the first context member enlarges the worker from
  40 to 312 bytes and shifts subsequent context fields by 272 bytes. These
  layout effects are possible contributors to the observed slowdown; its full
  cause has not been isolated.
- The provisional cold service reads pressure before its one-second timer.
  Below-pressure checks do not arm a timer deadline. It therefore does not yet
  implement the requested counter, two-second timer, pressure, cleanup sequence.
- Unconditional depot trim after a productive pass discards warm reserve that
  is already excluded from worker-live pressure. Remove this optional purge
  from ordinary pressure relief unless separate evidence warrants it.

Prefer the completed-return countdown below. Returning a due token from generic
frame retirement is feasible but needs emitted-code proof against extra token
materialization/spills. A register-local execution-loop counter could be
shorter, but requires publish/reload around arbitrary native reentry and
outlined-handler transfers; extra register pressure could add work to other
opcodes. Defer that complexity unless the simpler revised path fails its gate.

## Approved staged policy

The following are the approved initial policy, not measured optima or public
configuration commitments. The two-second service and restored layouts pass
the selected local correctness and performance gates; wider qualification
remains separate.

| Item | Selected initial policy |
| --- | --- |
| Sparse pressure poll | Approved trial **524,288 frame retirements** on the worker; subject to representative speed and campaign-memory checks |
| Pressure metric | Existing owner-local **live allocation capacity**; oversized capacity reported separately |
| High/low watermarks | **256 MiB / 192 MiB per worker**, provisional |
| Timer admission | At least **two seconds** for new-cycle pressure admission; unfinished-cycle continuations use the separate duty deadline below |
| Grace | A newly allocated physical frame survives its first pressure-pass encounter |
| Low-yield retry | **Two/four/eight seconds**; material net growth can bypass four/eight, never the base two seconds. First mark-only grace is not failed collection. |
| Collector | Synchronous owner-thread whole-frame work in **five-millisecond soft slices**; a finite cold roster, no persistent frame/value pointer |

The counter admits the clock check; the clock admits the pressure check.
For new cycles, advance the next pressure-sampling deadline even when pressure
is low or a longer retry blocks cleanup. Deadlines start at completion, so slow
work does not return with an already-expired cooldown. Growth may bypass the
longer whole-cycle retry, never the new-cycle base deadline or continuation
duty deadline. Unfinished cycles use the separate sparse-count and duty policy
under the approved slice design below.

Pressure is sampled only after both sparse-count and timer admission. Use the
existing owner-local live-capacity/oversized counters. The cold accessor may
retain its ownership check; no new hot-path accounting is required.
`rxvm_memory_get_stats()` locks and aggregates other workers and is not this
interface. Do not query process RSS, OS pressure or system load on each return.
The timer remains necessary because 524,288 returns can complete in
milliseconds in a small-call benchmark. This is a minimum sampling interval,
not a two-second wall-time collection guarantee.

There is no existing O(1) measure of reclaimable cache waste. Live capacity
includes active values/globals, oversized capacity includes useful storage,
and slab slack includes fragmentation and headers. Cumulative allocation
traffic or peak-minus-live is not a waste measure. Use pressure, previous
collection yield and timed retry; establish eligibility only during the rare
canonical recycler/owned-tree walk. An empty cache can be detected by its
heads during that walk, without a separate full pre-scan. Small frame blocks
can own huge sidecars and must not be treated as evidence of little waste.

Hysteresis stops unnecessary work once capacity falls below the low watermark.
After a complete eligible scan releases nothing, extend retry time to avoid
repeatedly walking storage held by active frames or pinned resources. Retry is
still timed: existing ownership can change without any new allocation. A new
increase of at least the high-minus-low gap can request an earlier retry at the
next sparse check. A first pass that only grants collection grace is not an
unproductive failed collection.

Thresholds are pressure triggers, not estimates of reclaimable cache bytes.
They apply per worker; aggregate process use and constrained-host defaults
require explicit platform qualification. Reaping cannot force live application
state below either threshold.

## Scheduling and common-path cost

Restore generic frame retirement to its baseline cleanup/recycler operation.
At each completed continuing RETURN, after result transfer, required copyback,
invocation/reference cleanup and continuation selection, execute only:

```c
if (--worker->retirement_countdown == 0) {
    worker->retirement_countdown = 524288;
    context->reaper.pending = 1;
    reaper_try_cold(context);
}
```

This is design pseudocode, not an implemented API. A memory-backed counter
normally means load/decrement/store/branch on ARM64, not literally two machine
instructions. Verify one logical zero branch and no separate pending/depth
load on ordinary returns. Do not add a per-instruction dispatch poll.

Cover RET, RET_REG, RET_INT, RET_FLOAT, RET_STRING and continuing signal
returns. Count exceptional/unwind retirements in their cold path but defer
service until caller mappings and handlers are fully restored. Terminal
teardown already destroys all cached frames, so it needs no extra collection.
Normal compiler-emitted inverse SWAPs retain their existing order.

Keep pending drains at completed native and unwind boundaries. The direct
native signal-handler path needs an explicit drain after outcome processing.
Native payload copy/finalize callbacks can reenter outside ordinary CALL
wrappers: on nested execution leaving depth two for one, pending work may
shorten the canonical countdown to one. Never collect at that exit, because
the enclosing callback/value operation may still be live. The next completed
outer RETURN then uses its existing zero edge; native/unwind completion may
service it sooner. Cover normal and failed-prepare execution exits. Consuming
pending work rearms the canonical counter, avoiding a redundant follow-up
poll if a native completion already consumed the promoted request.

The noinline cold service must:

1. Verify owner/outermost execution and absence of native callout, unwind or
   recursive collection. Preserve pending when unsafe.
2. Consume the request, rearm the counter and preserve native error state.
3. Read the monotonic clock. Before the new-cycle base deadline or unfinished
   cycle's duty deadline, return without reading pressure or traversing recyclers.
4. At an admitted timer event, read existing owner-local capacity, update
   hysteresis, and apply retry/growth policy. Arm the next sampling deadline
   even if no collection is needed.
5. Under eligible pressure, perform a synchronous whole-frame chunk under the
   soft budget and set deadlines from completion. Resume only with fresh lookup
   and proof. Preserve application signals on optional scratch/clock failure.

No-next-return/native wait remains a latency limitation. The counter and cold
state survive nested entries, without new hooks in allocators, MOVE, reset,
attribute growth or payload callback wrappers.

## Restore layout and allocation geometry

Remove the redundant frame creator-worker pointer and restore the baseline
`frame_f` signature/guard. During collection, existing
`rxvm_memory_owner(frame)` can validate the actual allocator owner. Put the
persistent grace byte in existing flag padding before `caller_arg_base`;
combine fresh initialization with already-required flag initialization where
possible. Never clear grace on reuse. The zero-extra-allocation-work check must
verify that fresh flag initialization folds into required stores; otherwise
simplify that initialization before claiming this criterion. Verify frame
size, offsets, requested sizes and allocator classes; padding alone does not
prove identical code.

Move cold reaper state, deadlines, scratch and metrics to the context tail
before optional profiling fields. On the audited 64-bit ABI, the explicit
32-bit countdown can consume the worker's existing four-byte tail padding,
preserving its 40-byte size and established context-field offsets. ABIs
without that padding need a context-tail counter accessor instead of silently
enlarging the worker prefix. These are compile-time/layout qualifications,
not public RXBIN/value ABI changes. Internal-header consumers must rebuild.

Cold-state initialization and scratch disposal consequently belong to context
construction/failure/teardown; the worker retains only its canonical counter
where supported. Retain the 176-byte value, allocator headers/classes and all
ordinary allocation/free/resize helper code. Inspect representative opcode
call sites too: unchanged helper text alone does not rule out new spills or
layout effects in its caller.

## Whole-frame work within a collection cycle

Walk existing canonical procedure recyclers only:

```c
procedure->frame_free_list == &procedure->frame_free_list_head
```

Imported aliases share the owning recycler and must be skipped. An active
frame has already been removed from its recycler; membership supplies the
inactive ownership boundary. Do not infer eligibility from a creator-frame
tag or walk active/suspended call stacks as collection targets.

Use a temporary pointer-to-pointer list walk. For a selected victim, establish
eligibility completely, unlink it from its procedure recycler, then call the
existing `completely_free_frame()`. This invokes `clear_frame()` and releases
the combined frame allocation. It handles ordinary and oversized register
storage, nested backing arrays and frame maps together.

No frame/value/list-link cursor survives interpreter execution between chunks.
Thus reactivation, module unloading and nested execution cannot invalidate a
saved collector pointer. Finish the cycle when the low watermark is reached
or its finite roster has been examined; partial chunks preserve only cold
numeric catalogue positions and roster flags, as specified below.
No user callback may intervene while a selected frame is being inspected and
destroyed.

### One collection's grace

Initialise `grace_seen = false` only for a new physical frame. At its first
pressure-pass encounter, set it and leave the frame cached. A later eligible
pass may evict it whenever it is in the recycler.

**Do not reset this bit on activation or reuse.** A hot helper can contain a
giant stale checkpoint buffer while most subsequent calls use small values.
Resetting on every call could preserve that unused capacity indefinitely.
Likewise, permanently keeping one frame per procedure could retain hundreds
of giant frames. Grace is not a claim that a frame is cold or least-recently
used; it permits reuse between infrequent pressure collections while retaining
eventual progress for otherwise eligible cached frames.

The trade-off is intentional: genuinely useful large caches can be discarded
under sustained pressure. Repeated-large-call allocation churn and throughput
are decisive first-verdict guards.

### Eligibility and native/plugin pins

Before unlinking, establish all of the following:

1. The frame still belongs to its canonical recycler and has completed the
   existing invocation, handler and reference-lifetime retirement obligations.
2. Neither `decimal_loaded_here` nor `unicode_loaded_here` is set. Unexpected
   frame-owned plugin state is retained rather than finalised earlier.
3. No value anywhere in any physically owned base local or `a0` has native
   payload operations, including zero-length payloads and inactive descendants.
4. No live VM-owned decimal instance still borrows this frame's numeric context.

Classification follows owned `baselocals` and all
`unlinked_attributes[0..max_num_attributes)`. Globals and incoming `a1+`
arguments are borrowed and excluded. Do not follow active pointer maps, linked
attribute targets, reference targets, cached `parent` or return pointers.
Do not repeat external-argument copyback/free during collection; retired
argument entries can be borrowed or stale.

Native-bearing frames stay cached, preserving current finalizer timing. Use
iterative read-only classification with reusable owner-thread scratch before
unlinking. If scratch cannot grow, leave the frame unchanged, count the skipped
classification and retry later. Do not throw or replace an application signal.
Existing recursive value destruction remains unchanged, with its existing
supported nesting and possible pause verified by the focused tests.

Secondary cold simplifications are to recognize native/ordinary leaf values
before pushing traversal scratch and accumulate visited-node metrics locally
before updating cumulative totals. Preserve every pin and failure behavior.
Do not add an exact-waste pre-scan before this eligibility pass. Existing
allocator ownership/interior-pointer validation remains required; unchanged
validation is not a reason to introduce a second unvalidated allocator route.

### Borrowed decimal-context guard

`frame_f()` can point the shared decimal instance's `num_context` at a child's
frame state. Ordinary `RET` and value-return paths now restore the surviving
parent's numeric context (and `free_frame()` finalizes local native payloads on
retirement), but the collector retains both cold checks as defense-in-depth so
any residual attachment to cached frame storage pins rather than dangles.

The shipped VM uses one context-owned instance per plugin type, and children
inherit its decimal instance. During the rare collection, **peek** the existing
decimal instance without loading a provider. Skip any candidate for which
`decimal->num_context == &frame->num_context`. Check any additional supported
instance path found in the implementation audit; unknown borrowed plugin
state means retain, not guess.

This is a cold-pass safety guard, not a new per-return binding scan or a hidden
numeric-context repair. It can pin a frame holding substantial memory, so
report the pin. A separate binding-restoration fix needs its own reproducer
and focused correctness review if that retained frame becomes material.

## Slabs and an optional background stage

Whole-frame destruction already returns slots/extents through the existing
allocator. When a slab becomes completely empty, normal handling retains one
warm slab per worker/class and sends further empties to the central depot.
The depot is bounded at 32 slabs, about 2 MiB. The reviewed revision leaves
that reserve warm instead of unconditionally trimming it after collection;
those already-free slabs are outside worker-live pressure. Explicit quiescent
trim remains available for a separately justified use. Partially used slabs
cannot be released, and this is not object/slab compaction.

Keep the initial system frees synchronous. A helper thread cannot call
`clear_frame`, inspect VM values or invoke `rxvm_memory_release` on another
worker's storage. Current arena affinity deliberately rejects such access.

A later background stage is feasible only after the owner has completely
detached unreachable raw allocations, cleared all value ownership, removed
allocator list membership and updated accounting. The helper could then do
only backend system frees or purge already-empty raw pages. It would need a
bounded queue, pending-byte metrics, a queue-full synchronous fallback and
draining/joining before allocator/runtime destruction. It cannot offload the
ownership proof, native classification or semantic cleanup.

Add that protocol only if measurement shows raw system free/purge time is a
material part of the pause. Otherwise it adds synchronization and lifecycle
cost to work the owner still has to perform. This proposal does not authorise
a background thread or remote-free exception.

## Approved five-millisecond soft slices

Adrian approved the **five-millisecond soft slice target** after the extended
review. Ten milliseconds remains an alternative, not the selected policy.
Neither is a hard pause bound
with the current implementation. A complete candidate includes membership
validation, native/plugin/decimal checks, its full owned-tree classification
and recursive destruction. Any one of these operations can exceed the target.
Checking the clock after a frame cannot interrupt that frame's cleanup.

The budget also requires suitable clock resolution. The current Windows
helper uses `GetTickCount64`, whose documented typical resolution is
[10–16 milliseconds](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-gettickcount64).
It is adequate for the existing two-second gate, but cannot support a
five-millisecond slice target reliably. A Windows slice implementation needs
a cold high-resolution monotonic source such as
[QueryPerformanceCounter](https://learn.microsoft.com/en-us/windows/win32/api/profileapi/nf-profileapi-queryperformancecounter),
checked conversion and failure tests, while retaining native error state.
Do not change global system timer resolution to implement this collector.

The approved first stage preserves the existing ownership/destruction
algorithm and stops starting candidates when the slice deadline expires.
It is appropriate for reducing multi-frame batch pauses; individual-frame
overruns remain explicit. Keep all new state and checks cold, with no new
allocation/free hooks or pending test on ordinary returns.

The selected continuation mechanism is a **constant-space cold roster stamp**.
Use the existing grace byte as private flags: GRACE bit `1`, roster mask `6`,
alternating nonzero tags `2`/`4`. Keep the existing fresh-zero initialization,
reuse/free behavior and frame geometry; require native-code proof that ordinary
stores remain unchanged. All grace tests/updates become masked cold operations
that preserve the roster bits.

At cycle admission, walk current canonical cache headers once, validating
membership and allocator ownership before stamping that finite roster. During
slices, resolve catalogue indices and current cache heads afresh, seek a
matching tag and clear only its roster bits before processing. Recheck every
eligibility condition and classify the current owned tree before any eviction.
A stamp never means inert or safe to free. No frame/value/list-link pointer or
eligibility proof survives RXAS execution. Ordinary cache order is preserved.

Fresh physical frames have zero roster bits and are excluded until the next
census, preventing new allocations from indefinitely enlarging the cycle.
Processed frames stay unrostered on reuse. Rotate procedures after each work
item; finish after a complete catalogue round finds no matching cached roster
items. Stable continuously cached candidates progress despite pinned prefixes.
Old active frames returning with a matching stale tag may join conservatively,
but still need fresh proof. Catalogue churn can invalidate coverage and must be
reported separately from a genuine completed zero-yield cycle.

This avoids vector allocation, item limits and head-truncation starvation. It
still has an initial O(cached frames) header pass and potentially quadratic
header-prefix rescans. Header enumeration/search and one complete candidate
can overrun five milliseconds. Charge all of that work to the slice, and allow
one matching work item after a search consumes its budget so searches alone
cannot prevent progress. A hard pause bound is not implied. A weak-integer
worklist with fresh membership lookup remains an alternative, but needs an
explicit memory limit and overflow/fairness protocol before selection.

Spreading reclamation can increase transient peak capacity: old cached buffers
may remain allocated while execution creates or grows other buffers. Matching
live capacity at closed turn boundaries does not establish matching peaks
between them. Evaluate this headroom tradeoff separately from pause duration,
total collector time and eventual teardown.

Pacing must distinguish an unfinished cycle from existing safety-deferred
`pending` work. On budget yield, retain `cycle_active`, clear `pending`, and
rearm the ordinary counter to 524,288. Only a later real countdown zero edge
requests continuation; a native boundary or nested-exit promotion must not
resume solely because the cycle is unfinished. N returns guarantee return
progress, not a fixed instruction count or CPU share.

Admission is two seconds plus pressure for **new cycles**, followed
by continuation only after both N returns and a completion-based cold
deadline. The approved initial pacing is
`max(100 ms, 19 * previous slice elapsed)`, targeting roughly five percent of
elapsed time rather than a CPU quota. Keeping two seconds between every slice
is an unselected simpler alternative, with slower memory relief. These are
initial tuning choices, not measured optima. At continuation admission, reread owner-local
live capacity and stop the cycle at or below LOW. Faster continuation pressure reads
are an explicit exception to AC10's new-cycle two-second gate; growth
must not bypass the continuation duty deadline. A large atomic overrun cannot
be prevented by the pacing formula; it receives longer recovery time afterward.
This recovery floor applies to the final chunk too: a completed cycle retains
its two-second new-cycle minimum and whole-cycle retry policy, extended when
the final chunk's duty deadline is later.
Sparse polls that arrive before that deadline must not postpone it further.
Partial chunks and aborted/incomplete coverage do not count as failed
collections: aggregate release/grace results and apply two/four/eight-second
zero-yield backoff only when the complete cycle ends. Record chunk pause time
separately from cycle wall time, which includes interpreter execution.

If individual-frame work dominates, a later stage needs **incremental
destruction of a fully proven-inert, detached victim**. It must retain exclusive
collector ownership and any required metadata until completion, and drain or
safely transfer that state on unload, nested finish and context teardown.
Refactor shared release primitives with explicit child-array/buffer ownership
transfer; do not create a second ad-hoc general destructor. Postorder calls to
existing `clear_value()` still rewalk wide child arrays and are insufficient.
Reference identity/payload order and scratch failure after partial destruction
need separate proof. One allocator/system free remains indivisible.

Pausing classification while a frame stays reusable needs exact invalidation;
a hot helper can repeatedly invalidate progress. Quarantining a not-yet-proven
native-bearing frame can change reuse/finalizer timing. Neither is selected
for the first stage. A strict cooperative bound cannot be promised by a timer
patch to the present recursive cleanup, and ordinary OS scheduling/free calls
do not provide a hard real-time guarantee.

Implement this frame-atomic stage first; incremental destruction remains
outside this approval. Required checks
cover deadline stopping/overruns, pinned-prefix and cross-procedure fairness,
reuse/unload/nested-cache destruction, address reuse, no native-boundary
shortcut, N-return progress, whole-cycle backoff, clock/scratch failures and
cleanup. Preserve normal Release performance and measure pause distributions,
time returned to the interpreter, membership/snapshot cost and memory relief.

## Alternatives and scope decisions

| Approach | Current disposition |
| --- | --- |
| Periodic whole-frame pressure relief | **Implemented; selected local gates pass**, wider platform/application acceptance open |
| Per-return flagged root scan / exact idle-byte budget | Deferred; provides tighter admission control at higher common/candidate cost |
| Extent holder registry / ownership forest | Deferred; useful if later evidence requires finer-grained cleanup without tree discovery |
| Per-frame LRU or per-procedure warm-frame floors | Not needed for first candidate; a permanent floor can retain the diagnosed accumulation |
| Time-sliced reaping | Approved five-millisecond soft frame-atomic slices using a cold stamped finite roster and duty pacing. Value cursors/incremental destruction require a separate ownership protocol. |
| Background VM-value/frame cleanup | Incompatible with current owner-thread contract |
| Background free of fully detached raw blocks | Optional later measured optimisation, separately approved |

The former immediate 64 MiB idle-cache bound is explicitly superseded by the
user's periodic pressure-relief direction. There is no hard byte bound between
passes and no strict pause bound: a single whole frame may own a large graph.
Record maximum pass/destruction time, bytes returned, frames evicted, grace and
native/plugin skips, classification failures and low-yield retries. The
selected twenty-tick continuous campaign screen passes locally. It does not
establish a total-memory bound or full campaign acceptance: resident memory
still grows during that screen, while allocator-live capacity fluctuates.
The extended closed-turn screen distinguishes modest net managed-capacity
growth from much larger resident growth. Cached frames dominate managed live
capacity, owned globals also grow, and reusable OS pages explain a substantial
resident component. VM slab slack/reserve is separately measured and cannot
explain the whole RSS gap. Capacity, residency and physical-footprint counters
are different dimensions, not additive ownership categories. Global-root
capacity is not a measurement of semantically useful game payload, and neither
cumulative pin skips nor native-node counts quantify currently pinned bytes.

Extended clock-only memory screens retain standing strategy and follow the
ordinary side-bound UI protocol: read and acknowledge received HQ alerts at
closed turn boundaries before requesting another step. A pause, refused step
or terminal outcome must be classified promptly rather than polled as if a
model request were active. This authorises no fabricated officer response,
strategic order or referee-state edit. Preserve the input save and use a
separate continuation; restarting resets the system allocator's residency and
must not be joined into one in-process memory series.

The clock projection must distinguish preparation from closure: the game tick
increments at `prepare_roles()` before officer resolution. Add backward-compatible
read-only `resolving` and controller-scoped `queued_steps` clock fields under
the existing SC-MODE-1 contract. Preserve all clock-command authority and game
rules. First qualify initial/queued/resolving/closed views, side-2 masking and
the alert-close/re-step case in the focused game fixture. The driver clears old
queued steps with normal pause, completes any saved in-flight turn before its
baseline, and then waits for both the target tick and `resolving=false` at every
marker. These are observable completion checks, not a new referee access path.
The closed boundary includes every due officer decision and successful legal
admission of its orders within that logical tick; same-tick clarification must
not advance simulation time. Later inability on physical delivery/execution is
a separate event carried through the ordinary reporting path.

## Acceptance criteria

The table owns the complete acceptance scope. Completed steps qualify only
their named configurations; wider platform and application criteria remain
open until their checks pass. Design review and runtime analogies alone
establish no speed result.

| ID | Observable condition and verification |
| --- | --- |
| VRS-AC01 | Ordinary execution adds only the approved worker retirement countdown/rare branch; no new allocation, free, MOVE or register-access tracking. No ordinary return traverses registers, takes a lock or allocates collector metadata. Inspect source/emitted native shape and verify zero collection visits below pressure. |
| VRS-AC02 | Periodic checks use owner-local counters, high/low hysteresis, cooldown and low-yield retry. A mark-only grace pass is not treated as failed collection. Stable active/global/native pressure cannot cause a whole-cache scan at every sparse poll. Test pressure transitions, clock/backoff edges and ownership changes without new allocation. |
| VRS-AC03 | Under sustained eligible cache pressure, later passes destroy previously graced inactive frames, including one giant cached frame per procedure and hot helpers with stale giant buffers. Preserve useful reuse between passes. Demonstrate pressure reduction/progress in a continuous invocation; report overshoot and exempt live/pinned state instead of claiming a hard budget. |
| VRS-AC04 | Results, copyback, caller mappings, weak-reference lifetime, globals/borrowed arguments and native callback timing match the baseline. Native/plugin pins and the borrowed decimal numeric-context guard prevent unsafe frame destruction. Test nested/inactive owned values, pointer-map aliases, native markers with zero-size payloads and decimal binding. |
| VRS-AC05 | Canonical recycler enumeration, victim unlink/destruction, signal unwind, nested same-worker execution, failed activation, unload and worker/context teardown remain safe and owner-thread-only. No frame/value/list-link pointer or eligibility proof survives interpreter execution between slices. Scratch failure leaves the victim untouched and preserves the application signal. |
| VRS-AC06 | After minimum correctness, freeze and run the first matched ordinary profiling-off Release verdict: scalar return overhead, hot repeated-large calls, hot-small calls after a giant call, cold frame accumulation, wide/deep/inactive trees, pinned/zero-yield pressure and a frozen deterministic continuous campaign. Report throughput, allocation churn, scan work, maximum pause, allocator-live/oversized capacity and RSS separately under existing performance governance; stop for Adrian's verdict. |
| VRS-AC07 | After that verdict is accepted, complete affected both-engine regressions, focused maintained native-memory sanitizer checks, supported platform/embedding qualification and the selected twenty-tick continuous campaign recovery screen. Keep unverified delivery/platform gates open and enduring guidance current. |
| VRS-AC08 | Deferred with extent-led alternatives: exact facet/owner/generation tracking, ownership-ingress closure and narrower extent-only accounting are not part of periodic whole-frame implementation. Do not add those hooks or claim those guarantees incidentally. |
| VRS-AC09 | Ordinary opcode allocation/free/resize/reset/MOVE routes have no additional tracking, branches, TLS, locks or accounting. Preserve value/slab/extent geometry and restore baseline frame allocation size/classes and qualified hot context offsets. Verify source and normalized emitted helper/opcode paths, including fresh-frame and reuse cases; distinguish structural identity from measured timing. |
| VRS-AC10 | Count admission precedes a monotonic two-second timer gate for new cycles, which precedes owner pressure reads and recycler traversal. Continuations require another real sparse countdown and their completion-based duty deadline; early polls do not postpone it and growth cannot bypass it. Low-pressure/backoff-only new-cycle probes also advance the deadline. Mock-clock/pressure oracles verify no early getter/walk, two/four/eight whole-cycle retry, late eligibility without allocation, growth override and clock/native-error preservation. No exact waste claim without a cold ownership walk. |
| VRS-AC11 | Ordinary continuing returns have one countdown/zero edge and no separate pending/depth test. All return spellings, terminal cleanup, completed unwind, raw native signal completion, normal/failed nested exits and payload-callback reentry preserve debt. Nested debt promotion triggers the next completed outer return without hooks in value operations, recursive cleanup, counter underflow or redundant polling after earlier service. Inspect inline/outlined/sparse native shape. |
| VRS-AC12 | Continue the saved game for another twenty continuous ticks, preserving the input save. Record allocator-live/oversized capacity, RSS, OS physical footprint/reusable memory where available, cached-frame storage and collector pauses. Distinguish fresh-process reset from in-process growth, rooted capacity from useful game payload, and measured attribution from lower bounds/unassigned bytes. Bound diagnostic scratch and work; do not introduce hot tracking hooks or count diagnostic census time as collector pauses. |
| VRS-AC13 | Implement the approved five-millisecond soft frame-atomic slices with finite cold roster membership, fair procedure rotation and safe fresh eligibility proof across reuse/unload/reentry. Unfinished cycles alone cannot trigger native/nested pending drains; continuation requires real sparse-return progress plus the duty deadline. Test budget stopping/atomic overruns, roster/grace preservation, catalogue churn, whole-cycle backoff and low-pressure cancellation. Measure chunk pauses separately from cycle wall time and report indivisible overruns without claiming a hard bound. |

## Steps and approval

| ID | State | Work and gate |
| --- | --- | --- |
| VRS-STEP01 | done; approved | Source/ownership and other-runtime review; synchronous periodic whole-frame policy, provisional tuning and native/plugin guard contract approved by Adrian. |
| VRS-STEP01E | deferred by periodic direction | Extent-category/ownership comparison is not a prerequisite or an authorised parallel implementation. Retain only the useful alternative and safety boundaries above. |
| VRS-STEP02 | done; focused qualification complete | Restored frame geometry/hot context offsets and baseline retirement/creation helpers; implemented one completed-return countdown edge, rare deferred debt handling, and timer-first two-second pressure sampling. Focused AC09-11 oracles pass in both engines, and ARM64 native shape/layout checks pass. Broader lifecycle/platform criteria remain open. |
| VRS-STEP03 | done for selected ARM64 gate | The frozen revision passes the scalar and representative Release guards, repeated-large and large-then-small pressure controls, and fixed-policy continuous campaign comparison against the unchanged baseline. Final Union player snapshots match and teardown returns owned live capacity to zero. Broader performance/platform claims remain unverified. |
| VRS-STEP04 | local checks done; broader gates open | Selected normal ownership/lifecycle checks, focused Apple address-sanitizer rows and a real twenty-tick continuous campaign pass; tracked live allocations return to zero on context teardown. A separate zero-decision restore reopens the final save and produces its valid Union snapshot; it does not establish full referee/both-side equivalence. The normal launcher uses the revised core. Commit reviewed scope. Full maintained sanitizer/platform qualification, long-campaign memory acceptance and publication remain open under AC07. |
| VRS-STEP05 | done; revised design approved | Source and existing-native audit selected the staged two-second revision above. Adrian approved implementation and the conditional performance, QA and campaign sequence. A bounded same-layout counter-disabled diagnostic may separate layout/code-placement cost if needed; it is not a product option or a performance result for the enabled reaper. |
| VRS-STEP06 | done; bounded local diagnostic | Serve AC12 with the unchanged collector and twenty fully closed real LLM turns from the copied tick43 state. Initial saved work is completed before baseline; side-bound alerts are acknowledged only after closure. Selected cached/global walks complete with explicit residuals; OS reuse and VM slab capacity are measured separately. Preserve the successful continuation, report numbers in conversation and remove scratch. No RSS plateau or total-memory bound is established. |
| VRS-STEP07 | done; selected local proof | Implemented five-millisecond soft frame-atomic slices, finite cold roster stamps and completion-based pacing. The forty-phase fixture passes in both normal engines, covering budget/debt, real-return progress, fresh arrivals, native-prefix/tail fairness, fresh proof, incomplete coverage, nested cache drain, LOW cancellation, catalogue changes and clock recovery. Source/native inspection preserves hot routes and qualified ARM64 layouts. |
| VRS-STEP08 | done; selected ARM64 speed preservation | Frozen unsliced/sliced ordinary profiling-off Release products pass the six selected speed guards after the governed paired series, with identical retained benchmark images and source/TRACE. Buffer controls match peak capacity and allocation/free counts. Speed direction is inconclusive; this is no speedup claim or campaign/RSS verdict. |
| VRS-STEP09 | done for selected local acceptance; broader gates open | Selected normal ownership/lifecycle checks and focused Apple AddressSanitizer checks pass, including the forty-phase fixture in both engines. The maintained daily inventory rejects unrelated absent rows in this external-fixture checkout, so the validated instrumented targets use the documented direct-CTest fallback; no daily/full/LSan qualification is claimed. Two unchanged matched campaign pairs in opposite arm order preserve the Union view and safe teardown and reduce maximum collector visits. Adrian accepted their confirmed peak-RSS/managed-capacity tradeoff on 21 November 2026. No concrete source defect was found; exact at-peak contents remain unmeasured. Owning guidance and the normal launcher use the accepted core. Diagnostic scratch and the superseded temporary baseline are removed; original saves and reusable current builds are preserved. Wider platform and long-campaign acceptance stay open. |

Adrian approved the decrement/zero, two-second timer, pressure and cleanup
revision with restored layouts and zero extra opcode allocator overhead. Run
performance first, then the selected QA and campaign memory/pause screen when
performance is acceptable. This continuation needs no fresh confirmation for
results inside the agreed guards; approval does not accept an arbitrary
slowdown. Previous failed candidates do not establish the revision's performance.
Report the first Release result before proceeding along that sequence. A result
that remains adverse or uncertain against the regression guard needs a
disposition before broader QA; uncertainty about the direction of a small
change wholly inside that guard does not require a claimed speed improvement.
Background freeing, exact owner indexing,
numeric-context semantic repairs and a total-memory limit remain separate
decisions. An adverse first verdict can require rework or rejection.
