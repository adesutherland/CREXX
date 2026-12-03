# Attribute Access Keyhole Approach

Status: accepted implementation note for the current Level B/RexxValue slice.

The broader callable-lifetime attribute-link proposal was rejected. Attribute
access remains locally safe at the compiler emission point, and repeated
safe-access cleanup belongs in the RXAS keyhole optimiser.

## Principles

- Ordinary scalar value reads and writes of positive class slots use
  `igetattr1`/`fgetattr1`/`sgetattr1` and their SET counterparts. Boolean fields
  use the integer component. These operations transfer only the declared
  component, without a field `link`/`unlink` or a linked-field scratch register.
  Existing receiver initialization, source evaluation, conversion and TRACE
  duties remain compiler work; the instructions do not initialize an object,
  convert a value or grow attributes.
- Storage selections, including explicit references, EXPOSE actuals and raw
  assembler operands, retain the existing short-lived locator model. Root
  `register.0` views, flag views, aggregate/reference fields and the other
  payload types keep their existing lowering. Indexed arrays also retain their
  existing growth, base adjustment and selected-cell behavior. No
  method-lifetime aliases are introduced.
- Complex typed register views are copied by payload view only. A
  `register.0.string`, `register.0.int`, or duplicate typed view over a
  physical `register.N` slot reads the requested component. Positive scalar
  slots use direct typed attribute access; retained root and other payload
  views use their short-lived link, typed copy and unlink. The compiler must
  not use `acopy` as hidden RexxValue cache-flag
  maintenance for these views. A future explicit compiler flag-copy semantic
  would have to lower to `acopy`, but there is no current compiler use case.
- A binary-memory instruction is the deliberate narrow exception to that
  detached-value rule. When its base is an exact `register.0.binary` view, the
  compiler passes the receiver register directly to the one consuming
  instruction. A child binary attribute is linked only for that instruction
  and then unlinked. The borrow cannot escape into an ordinary expression or
  survive a call, return, resize, or later instruction; all other complex-view
  reads retain the detached-copy rule above.
- `RexxValue` owns its cache coherency. The VM value fields for string, binary,
  integer, float, decimal, object, and the public status-flag bands are
  independent storage. A library method that materializes or invalidates a
  representation must update its own library/user flags explicitly.
- Flag views are status-word views, not payload views. `.flags.vm`,
  `.flags.compiler`, `.flags.language`, and `.flags.readable` are read-only. Writable source views
  lower to `settpmask`, and the VM masks the requested write to the
  source-writable flag bands. Compiler-generated call setup may still update
  compiler-reserved flags through its own internal instructions.
- Calls retain the canonical VALUE/LIVE protocol. Owned snapshots may be
  consumed through `swap`; live slots retain selected pointers or scoped
  links. Attribute, array, argument-index and explicit assembler storage
  selections keep their own locators and cleanup.
- `RET_REG` assigns with COPY semantics for local and borrowed values, then
  retires callee-owned lifetimes. Direct typed reads produce scalar expression
  values before that boundary. They do not change return ownership or give
  permission to relocate a caller's selected cell.

## Current Optimisation Shape

The compiler emits correct, direct sequences first. RXAS then removes local
redundancy when the queue hazard model proves it safe:

- A simple initialized method receiver can read or write positive scalar slots
  directly, including positive duplicate typed views of one physical slot:

  ```rxas
  assertinitialized a1
  igetattr1 r0,1,a1
  fgetattr1 r1,2,a1
  sgetattr1 r2,3,a1
  isetattr1 a1,1,r0
  fsetattr1 a1,2,r1
  ssetattr1 a1,3,r2
  ```

  String transfer owns its bytes and preserves unrelated destination facets
  and status. No hidden public flag maintenance accompanies these operations.
  An exact detached typed GET at a direct final inline return donates its
  scalar register to the containing expression block. It does not copy an
  already-owned string or numeric component into a second result temporary.
  Existing assignment-target placement takes precedence: a selected owned
  VALUE capture can receive the GET directly and remains reserved for its
  later formal binding. The snapshot and existing capture-to-formal transport
  remain; this placement does not borrow the original actual. Conversions,
  early exits and cleanup-crossing shapes retain their established result path.
  `typed_attribute_access` retains an independent handwritten target, normal
  method calls and an inlined loop over an array-owning receiver.

- Packed and encoded binary-memory operations over `register.0.binary` need no
  keyhole cleanup: source emission already names the receiver directly (for
  example `pgetf result,a1,index`). A direct final inlined packed load donates
  that scalar register to its `BLOCK_EXPR` and falls through to the block-end
  label, so the getter adds neither a scalar copy nor a branch. Its setter
  writes the receiver directly. An exact accessor may also omit the ordinary
  method-entry `assertinitialized` when the caller proves a direct factory
  receiver or a non-aliased local with one dominating factory binding;
  unknown and uninitialized shapes retain the guard.

- `copy rA,rB` followed immediately by `acopy rA,rB` keeps the full `copy` and
  drops the redundant status-only copy because VM `copy_value()` already copies
  the value status word. The compiler should not emit this pair; the rule is a
  cleanup for hand-written or legacy RXAS, not hidden permission to attach
  `acopy` to typed payload copies.
- Duplicate linked reads over the same owner register may reuse the first
  detached copy:

  ```rxas
  link r1,r0
  scopy r2,r1
  unlink r1

  link r3,r0
  scopy r4,r3
  unlink r3
  ```

  can become:

  ```rxas
  link r1,r0
  scopy r2,r1
  unlink r1

  scopy r4,r2
  ```

- The same duplicate-read rule applies to `linkattr1` only when both the owner
  register and the one-based attribute slot match. Two child attributes on the
  same object are independent values and must not be merged.

The keyhole rules are intentionally conservative. Any barrier instruction or
intervening use of a register mapped by the rule blocks the rewrite. Broader
optimisation should be added as separate RXAS rules with focused noopt/opt
tests, not by making source emission depend on global callable analysis.

## Open Follow-Ups

- Add explicit register-assignment work so compiler-generated repeated
  attribute access tends to use stable locals that the keyhole optimiser can
  recognise.
- Keep indexed-array growth and selected-cell return coverage independent of
  the scalar class-slot path; a strict typed attribute instruction does not
  replace those duties.
- Revisit assembler-level hot paths in `RexxValue` methods after the first
  operator surface is stable. Hand-tuned methods may use direct views, but must
  leave library/user cache flags as explicit RexxValue operations.
