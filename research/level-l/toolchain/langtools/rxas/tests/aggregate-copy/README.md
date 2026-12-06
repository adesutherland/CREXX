# Aggregate value-copy hand targets

These nine finite inputs and independently authored `.expected.rxas` targets
exercise the shared aggregate-copy consumer. Each `.output` states exact default
stdout, one value per line; successful execution returns zero. The targets
preserve procedure inventories, signatures, frame extents and required guards.
They are semantic and code-shape oracles, not captured optimizer output.

| Pair | Default stdout | Required copy/borrow duty |
|---|---|---|
| `argument-scalar-getter` | `21`, `caught` | The unknown incoming parent is stable during the scalar child read. Remove its whole-parent COPY, retain the real getter CALL and pre-read ASSERTINITIALIZED, and capture the integer child. The second call must still take the uninitialized-object cold exit. |
| `linked-scalar-getter` | `7` | A plain LINK extends the captured view before the child read. Keep discovery conservative when different local registers share a bucket and remove the ancestor COPY. |
| `owned-child-getter` | `7`, `9` | Retain both ancestor and selected-child COPYs: an inherited SIGCALL can change the original while resuming the authored post-capture initialization check. Keep the guard and owned return. Mutating the returned child still leaves the original nested value at 7. |
| `owned-update-writeback` | `9`, `41` | The locally constructed parent and its child storage are owned. No observer sees the old parent during update/commit. Replace snapshot/update/same-parent writeback with the direct child update; preserve the unrelated root integer 41 and the later initialization check. |
| `changed-source-retain` | `7`, `9`, `7` | Preserve the earlier snapshot when the source child changes before its read, both by an explicit write and by an inherited SIGCALL handler that mutates the original and resumes after the snapshot's initialization check. |
| `independent-copy-retain` | `7`, `3`, `7`, `256`, `512` | `b=a; b.child=3` leaves `a.child=7`. A second helper changes only its snapshot's compiler ABI flags from 256 to 512 while reading child 7; the original stays 256. Retain both independent value copies. |
| `linked-slots-retain` | `7`, `7`, `7` | Both destination slots point to the same cell. The snapshot owns separate children; ordered full writeback writes 3 then 7 to that shared cell. Direct update would produce 3. Retain both whole-value copies. |
| `handler-reuse-retain` | `41`, `7`, `9`, `7` | Local SIGBR skips normal UNLINKs before handler reuse, preserving the original root and child. A separate update commits child 9 on success, but a caught precommit initialization failure must still return the old child 7. Retain the snapshot and both update COPYs. |
| `call-escape-retain` | `7`, `41` | An earlier CALL1 lets its callee retain a weak reference to the caller's destination cell. The later ancestor COPY must write that same cell so DEREF observes root integer 41. Replacing COPY with LINK would leave the escaped cell at 99. |

The additional `argument-typed-scalar-getter` original/hand/output pair qualifies
the rich postlink owner's narrow typed-GET rule. It accepts consecutive executable
NULL/COPY/literal integer GET in one original source block, with a private owned
temporary confined to those spelled uses and no implicit-window or handler use.
Its main and CLI are unchanged from `argument-scalar-getter`. The original helper
checks initialization, clears its old temporary, copies the parent, then reads
child 1 with IGETATTR1. The independent hand target retains the guard and NULL
but reads that integer directly from the stable incoming parent. Keeping NULL
in both makes old temporary retirement independent of snapshot removal. The real
CALL, frame extent, `7*N` checksum and second uninitialized-receiver `caught`
exit remain binding. This pair remains outside the physical level-2 aggregate
registrations; its separate typed-GET integration is open. The LINKATTR/ICOPY
case above is already qualified there.

`typed-getter-retry-retain` is its independent retry negative. The retry
label checks the captured snapshot's attribute count with GETATTRS/ICHKRNG
before its trusted existing-child IGETATTR1; it never recaptures the parent.
Its first range failure grows and changes only the original parent. The
unchanged snapshot must fail again and return `2`; forwarding the checked read
to the changed original would incorrectly return `9`. The original and hand
target retain the snapshot COPY, explicit range admission on every retry and
bounded local handler. The check belongs to the snapshot, not the changed
original or a point before the retry label. These typed-GET controls run through
the rich postlink test; they are not physical level-2 registrations.

`typed-getter-window-retain` isolates implicit argument use. Its temporary is
spelled only in NULL/COPY/GET, then passed by a counted CALL window. The consumer
must return the copied parent's root integer `41`; deleting COPY would pass the
cleared temporary and return `0`. The rich rule rejects window membership
independently of scalar eligibility and retains this snapshot.

The handler case reuses the compact local-handler/normal-restoration-skipped
control idiom of the maintained `inliner2-outward-window.rxas` witness; it does
not modify or resume the old inliner.

Its update-recovery helper observes only the original parent's child after
success or a caught initialization failure. The handler never reads the
temporary or calls an output helper: retaining the two update COPYs preserves
the old parent through the precommit exit. Directly mutating the parent would
incorrectly return 9 on that failure instead of 7.

The source-change handler clears the original's initialization marker and
changes its child to 9, then returns normally to the instruction after the
snapshot's failed check. The snapshot must still yield 7. Restoring borrowed
pointers cannot restore those captured contents. Accordingly, the owned-child
hand target retains its ancestor COPY at the authored post-capture guard;
using LINK there would be an incorrect oracle under legal resuming-handler
semantics. The scalar getter's guard remains before capture in both targets.

The update pair retains a harmless fixed-actual CALL1 before parent
construction. That call has no counted argument window; indexing the whole
procedure must preserve that sentinel and still admit the later owned update.

The independent-copy helper also covers a flag-only snapshot write: SETTP
replaces the compiler ABI band with 512 after copying an incoming parent whose
band is 256. GETANDTP masks that band with 768, independently of private UTF8
or initialization bits. Child and snapshot-flag reads occur before any SAY;
the later callback is not the reason to retain this ancestor COPY. Replacing
it with a borrow would change the caller's observed original flag from 256 to
512 even though its child remains 7.

The call-escape witness observes the leaked reference before the caller's RET,
while its target cell is still alive. The callee's MKREF captures the caller's
actual cell, not the callee's argument-slot lifetime. The hand target retains
the one ancestor COPY: both child 7 and root integer 41 must reach that escaped
cell. This is an ordinary invocation/exposure duty, independent of transparent
native COPY hooks. Ordinary CALL actual and result handles contribute to the
whole-procedure backing-exposure census, including prior loop iterations.
That backing obligation is separate from a private child pointer slot's
ability to rebind safely without writing its old pointee.

The scalar getter accepts either no CLI arguments or two positive decimal
arguments: iteration count and parent attribute count. Defaults are 3 and 2;
for `N` successful iterations, its first line is the checksum `7*N`, followed
by `caught`. The iteration/count inputs must fit the VM's integer and attribute
extents, and the checksum must fit a signed 64-bit integer. This is the same
positive fixture with size parameters, retaining its real helper CALL. External
process control owns timing and memory measurement; the fixture has no timer,
benchmark controller or special optimizer allowances.

Structural review requires the direct scalar getter to remove its ancestor
COPY while retaining the original guard and child capture. The owned-child
getter retains its ancestor snapshot, post-capture guard and selected-child
COPY. Its result label and later parent reset remain in place. Level 0 keeps
the authored named TRACE event and its parent-register mapping. Physical
level 2 omits the register-sourced diagnostic.
Both retain procedure metadata, ordinary CALL/RET behavior and owned results.
The direct-update target removes both ancestor and writeback COPYs. Retained
targets keep their stated COPY duties. Equivalent
register/label spelling and unrelated ordinary local optimization are not
golden snapshots; required value independence and observations are binding.

Transparent native COPY hooks do not erase actual readable-flag, native
payload/handle, reference or lifetime effects. Native PARSE cursor/handle state
keeps its defined value semantics; the VM-private UTF8 lookup cache is never
RXAS-visible and creates no cache-reset proof or test obligation. These targets
make no blanket readable-flag or native-handle equivalence claim: each guard
keeps its original position. The scalar getter checks before capture, the
owned-child getter checks its captured parent, and the post-update guard
observes a locally constructed plain parent. Full COPY preserves the complete
source status word across native payload installation; standalone setters and BCOPY
keep their existing flag semantics. The approved contract removes hook
reentry and copy-count observations, not required selected-child ownership or
independent value copies.
