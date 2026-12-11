# cREXX Inlining Design

## Overview

Inlining in `rxc` is an AST rewrite performed during optimisation. The immediate goal is a buildable, staged implementation where the inliner only selects call sites whose rewrite strategy is already implemented.

That means selection is opportunity-based, not just callee-based. A procedure may be generally eligible for inlining, but only some uses of it may be rewritten in a given phase.

The selector is now best understood in terms of capability buckets rather than one-off scenarios:

- statement rewrites where the enclosing statement can be replaced directly
- eager value consumers such as `SAY` and `RETURN`

Contexts outside those buckets stay uninlined until their rewrite strategy exists.

## Current Strategy

### April 2026 review stance

The current implementation is not a completely generic AST rewrite engine, and
that is intentional. The general part is the reusable inline expansion core:

- bind actuals into an isolated inline scope
- duplicate callee-local scopes and symbols into that inline scope
- remap by-reference actuals, varargs, `§this`, and `§factory`
- clone the callee instruction tree
- rewrite returns according to the call-site bucket

The call-site buckets are deliberately specific. They are the points where
control-flow, expression value delivery, receiver copyback, and register
liveness differ. Treating those as "just tree copying" is unsafe, because a
syntactically valid copied tree can still change evaluation order, aliasing,
register lifetime, or object receiver state.

So the current direction is broadly correct: keep one reusable clone/bind core,
but keep explicit rewrite strategies for each parent-expression or statement
bucket. Future work should improve the clarity and test coverage of those
buckets rather than attempting one fully generic splice operation.

The fail-closed rule applies to mathematical or semantic uncertainty, not to
an implementation defect in an already supported bucket. If an accepted
inlined shape misbinds a scope, loses an assignment, changes evaluation order,
or emits an invalid register, repair the cloned/bound shape and add opt/no-opt
equivalence coverage. Do not make that shape silently stay as a call merely to
avoid the defect. A call site should remain uninlined only when the compiler
cannot yet prove that its rewrite preserves the ordinary call semantics.

### Supported scenarios

The currently supported scenarios are:

```rexx
x = func(a)
```

and

```rexx
call func(a)
```

and

```rexx
say func(a)
```

and

```rexx
return func(a)
```

```rexx
if func(a) then ...
```

More precisely:

- The call may be a local plain-procedure `FUNCTION`, a local class `MEMBER_CALL`, or a local class `FACTORY_CALL`.
- For assignment inlining, the call must be the entire RHS of the enclosing `ASSIGN`.
- For standalone call inlining, the enclosing statement must be `CALL func(...)`.
  Level B `CALL` accepts computed postfix member receivers; the statement
  rewrite applies the same evaluate-once locator and receiver-copyback proof as
  a whole-RHS method assignment.
- For expression inlining, the call is rewritten to a `BLOCK_EXPR` when the parent bucket is supported. Supported buckets now include direct single-value consumers such as `SAY`, `RETURN`, `IF`, `WHILE`, `UNTIL`, and loop bounds, plus eager operators, comparisons, concatenation, type casts/tests/`typeof`, short-circuit boolean operands, and function/factory/method argument positions. Dedicated statement rewrites still own standalone `CALL` statements and whole-RHS `ASSIGN` sites.
- The callee body must be available either as a local AST body or as a
  compatible imported `META_INLINE` template. Imported templates re-enter the
  same clone/bind/rewrite machinery as local bodies.
- Arguments and return values must stay within the currently implemented safe slice: scalars, object values, binary values, optional/default formals, and array-shaped formals/returns are now supported across local procedure and local class-call inlining.
- The callee must satisfy the existing safety checks: small body, no recursion cycle, and no unsupported vararg indexing. Value-producing procedures still require a final `RETURN`; void statement-call sites may inline through bare-return and fallthrough shapes.
- Procedure-level `expose` clauses are not inlineable yet. This is separate from `arg expose` / by-reference formals: a procedure-level expose changes global binding semantics and must stay as a real call until the clone/bind core models that environment explicitly.
- Callable bodies containing raw assembler aliasing statements such as `link`, `linkattr*`, `linktoattr*`, or `unlink` are not inlineable yet. Pure indexed string helpers such as `strchar` and `substring` read their source directly and require no hidden-state isolation. Content-mutating helpers such as `substcut` and `dropchar` are inlineable when they operate through ordinary formal/local symbol bindings: assembler operands are marked read/write and writable by-value formals are copied like a normal call prologue.
- Method and factory inlining evaluate and capture by-value actual arguments that read caller attributes before introducing the callee instance scope. When a method needs such captures, the receiver is captured first in the caller scope and then bound to inline `§this`; a factory initializes `§factory` with `setattrs` and `setobjtype` after the actual captures. Formal binding reads from the captured actual values. This preserves ordinary call semantics when an actual expression reads the caller's receiver attributes and the callee has same-named attributes on its receiver or new object.
- Method inlining binds the receiver once into the callee's internal `§this`
  object. Statement-owned rewrites copy a direct, non-attribute receiver symbol
  back after a mutating method body. Simple whole-RHS assignment rewrites can
  also materialise a variable-like indexed/stem receiver by capturing its
  locator children once, binding `§this` from that captured locator, and writing
  the mutated object back through the same locator. Mutating method calls in
  general expression position, receiver-producing expressions, and
  class-attribute receivers stay as normal calls until receiver copyback is
  modelled for those shapes.
  A method-entry `assertinitialized` is still cloned by default. Exact scalar
  accessors alone may omit it when the receiver is a direct factory expression
  or a non-aliased object local with one dominating factory assignment. Any
  argument, exposed/reference storage, replacement write, label or dynamic
  `SIGNAL` defeats that proof and retains the runtime guard.
- Named interface factory selector metadata must be preserved during cloning so `.iface.named(...)` still emits `srcfprocsel` with the named factory descriptor after inlining.
- `expose`/by-reference formals are supported when the actual argument is an aliasable variable-like target, including indexed and stem-style forms.
- For nontrivial by-reference actuals, the inline rewrite captures the locator expressions once into inline-scope temps so the callee still sees call-time binding semantics.
- Computed receiver copyback and nontrivial by-reference rematerialisation both
  use the shared remap-builder captured-locator pattern:
  `rxcp_remap_capture_locator_once()`,
  `rxcp_remap_materialise_selected_value()`, and
  `rxcp_remap_writeback_through_captured_locator()`. The inline layer keeps the
  guards and aliasing policy; the remap layer owns the reusable capture and
  materialisation mechanics.
- Inline-generated constants, assembler/copy instructions, assignment appends,
  `LEAVE_WITH` appends, semantic-shape copying, and ordinary replacement
  cleanup are now also shared remap-builder operations. The inline layer still
  decides when those operations are legal.
- Each call-site expansion is an ownership transaction. Its generated root
  and scope stay off-tree until the candidate has been bound, cloned, cleaned,
  costed, and accepted. A rejected or partially-built candidate disconnects
  every symbol connector created since the transaction began, removes its
  root scope from the caller's child-scope traversal, and releases any
  caller-scope temporaries owned by the attempt. This is required even for a
  normal fail-closed decision: leaving an orphan formal or speculative child
  scope visible can make later fixed-point optimizer passes inspect an AST
  node that was never attached to the executable tree.
- Optional formals now inline through the same rewrite path as other supported local plain-procedure calls, with omitted-actual/default-formal semantics preserved during binding.
- Reference operations and reference-bearing return classes remain deliberately
  fail-closed. The `reference_source_inline_lifetime` fixture is the canary:
  opt/noopt must agree that an object returned with a reference to a callee
  local contains an invalid reference, while an explicit factory-time snapshot
  remains valid.

Expression rewriting is still bucketed, but the `BLOCK_EXPR` bucket now covers composed expression parents whose evaluation order is already modelled by the emitter. The register allocator must not return a child register when the parent expression has adopted that same register as its own result; otherwise a later sibling, especially a nested `BLOCK_EXPR`, can reuse and clobber the value before the parent expression emits.

The same ownership rule has a deliberately narrower reverse form for an exact
packed getter: when a single direct final `LEAVE_WITH` returns the packed load
itself, crosses no runtime cleanup, and has no assignment-destination
coalescing opportunity, the load temporary becomes the `BLOCK_EXPR` result.
The final leave then performs its normal cleanup and falls through to the
immediately following block-end label. Early, nested and cleanup-crossing exits
retain a distinct result and branch.

The discriminator therefore keeps these sites out of the `BLOCK_EXPR` path:

- whole-RHS `ASSIGN` sites, which are rewritten as assignment statements rather than expression children
- standalone `CALL func(...)` statements, which use the statement-position rewrite
- receiver-position `MEMBER_CALL` expressions that require a general
  `BLOCK_EXPR` value/copyback proof
- mutating method expression sites that do not have a direct receiver copyback target

The current local proof is concrete rather than global: composed inline tests cover arithmetic, unary operators, comparisons, concatenation, type operators, nested call arguments, aggregate/object expression arguments, short-circuit side effects, and class-method sibling liveness. New composed buckets should get the same no-opt/opt runtime comparison before being opened.

The statement-position cases rewrite the enclosing statement. The expression-position case rewrites the call node itself to `BLOCK_EXPR`.

### Why selection must stay narrow
The inliner must not mark a procedure as globally "inline now" and then rewrite every call. That breaks the incremental rollout plan. Instead:

1. Identify procedures that are structurally inlineable.
2. Classify each call site by context capability bucket.
3. Rewrite only call sites whose bucket is already supported.

This preserves the ability to build and test the compiler while inlining support is still partial.

## Compiler-Added Statement Blocks vs `BLOCK_EXPR`

Both forms are still needed, but they no longer need separate node types.

### Compiler-added statement block

Use a compiler-added `INSTRUCTIONS` node for statement-position rewrites that need:

- scope isolation
- a sequence of injected statements
- no expression value of their own

This is the right tool for the current statement-position phases, because `x = func(a)` should become a statement block that contains:

1. argument binding
2. cloned callee body
3. `RETURN expr` rewritten to `x = expr`

The original assignment statement is replaced as a whole by the block.

### `BLOCK_EXPR`

Use this only when the inline expansion itself must remain an expression and yield a value to its parent expression tree.

This is now used for the first expression-position slice, and remains the path for broader later phases such as:

```rexx
x = func(a) + y
```

or other contexts where hoisting to surrounding statements would change semantics.

`BLOCK_EXPR` already has the compiler machinery for:

- scoped expression blocks
- `LEAVE_WITH` result propagation
- emitter support for yielding a register result

So for expression-valued inlining, the target form should be a `BLOCK_EXPR`, not a raw statement block.

### Decision

Do not collapse statement rewrites into `BLOCK_EXPR`.

Use:

- compiler-added `INSTRUCTIONS` for statement-only inlining rewrites
- `BLOCK_EXPR` for expression-valued inlining rewrites

Also avoid wrapping a `BLOCK_EXPR` around a compiler-added statement block unless a specific implementation need appears. For expression contexts, prefer constructing the final `BLOCK_EXPR` shape directly.

## AST Rewrite Plan

### Phase 1 rewrite: `x = func(a)`

Given:

```rexx
x = func(a)
```

rewrite the enclosing assignment into:

1. a compiler-added `INSTRUCTIONS` block
2. containing argument binding statements
3. containing the cloned callee statements
4. with the callee `RETURN expr` rewritten to `x = expr`

Important details:

- Formal parameter binding must target the formal variable node, not the `ARG` node.
- Actual arguments must be read from the real call shape used by `FUNCTION` nodes.
- The cloned body must use isolated local symbols and scopes.
- The result should be a valid statement tree without forcing a statement-only block into expression position.

### Phase 2 rewrite: `call func(a)`

Given:

```rexx
call func(a)
```

rewrite the enclosing call statement into:

1. a compiler-added `INSTRUCTIONS` block
2. containing argument binding statements
3. containing the cloned callee statements
4. with the callee `RETURN expr` rewritten so the expression is still evaluated even though the caller ignores the result

Important details:

- A bare `RETURN` with no expression can simply disappear in the inlined form.
- A `RETURN expr` must not be dropped, because the expression may still have side effects.
- The current implementation handles this by sinking the ignored return value inside the compiler-added block.

### Phase 3 rewrite: direct single-consumer expression inlining

Given:

```rexx
say func(a)
```

rewrite the `FUNCTION` node into:

1. a `BLOCK_EXPR`
2. containing argument binding statements
3. containing the cloned callee statements
4. with the callee `RETURN expr` rewritten to `LEAVE_WITH expr`

Important details:

- The `BLOCK_EXPR` must preserve the original call node's value and target typing.
- The current implementation admits supported calls as direct single-value
  consumers and as supported composed expression children. This includes
  ordinary operators, comparisons, concatenation, type casts/tests/`typeof`,
  short-circuit boolean parents, and call/factory/method argument positions.
  Receiver-position member expressions remain excluded until receiver
  materialisation and copyback are modelled for that shape.
- For call/factory/method argument positions, argument expression output is emitted before the caller's argument-count register is loaded and before argument marshalling starts. This is required because an inlined argument `BLOCK_EXPR` may legitimately use temporary registers in the caller's call frame before the final `swap`/`call` sequence is assembled.
- Whole-RHS `ASSIGN` and standalone `CALL` sites still use dedicated statement-position rewrites instead of the expression path.

## Procedure Eligibility

For the current local-call slice, a callable is structurally eligible only if all of the following hold:

- not `main`
- a normal local procedure, a local class method, or a local class factory
- not a class-scope plain procedure
- local body available in the current compilation unit
- argument and return shapes stay within the implemented local-call slice, including aggregates, binary values, by-reference formals, by-value varargs, and the current constant-index vararg support
- value-producing procedures still satisfy the current return-shape proof used by the inliner
- body size is below the configured node threshold
- no recursion cycle is introduced by the inline ancestry chain
- no unsupported dynamic vararg access is required

Call-site selection remains separate from structural eligibility: an eligible callable may still have uninlined call sites if the parent rewrite bucket is not yet implemented or needs receiver copyback that the current expression rewrite cannot provide.

## Milestones

The milestone names below describe user-visible capability goals. They are intentionally broader than a single implementation slice, so each milestone is expected to contain several staged iterations.

### Milestone 1: all local procedures work

This milestone was delivered in two internal stages:

- `M1a`: local plain procedures within the current safe scalar slice, including fixed arguments, optional arguments, by-reference formals, and by-value varargs, across the currently supported call-site capability buckets
- `M1b`: local plain procedures beyond the current leaf restrictions, removing the temporary exclusions around nested calls, nested scopes, and single-trailing-`RETURN` only shapes

Notes:

- The current implementation now supports by-value varargs, nested-call local procedures, and nested callee scopes through a bounded fixed-point pass with explicit cycle blocking for self-recursive and mutually recursive expansions.
- Milestone 1 deliberately excluded methods/factories and class-scope procedures. Object by-value formals now follow the same split as normal calls: read-only formals alias the incoming binding, while writable formals materialise an isolated local copy. Array-shaped formals and returns are now handled by the same inline rewrite machinery as other supported local plain-procedure calls.
- Selection should remain opportunity-based throughout milestone 1: a structurally inlineable procedure may still have uninlined call sites if their rewrite bucket is not yet implemented.

### Milestone 1 review

Milestone 1 is now complete for local plain procedures.

That does not mean every syntactic use of a local procedure is now inlined. It means the remaining non-inlined cases are no longer caused by missing local-procedure body semantics such as varargs, nested calls, nested scopes, multi-return shapes, or aggregate value binding. Those local-procedure capability gaps are now closed.

The remaining discriminator behaviour at milestone-1 closure was intentional and milestone-driven:

- method and factory body inlining belonged to milestone 2
- imported callees belonged to milestone 3

So the milestone 1 closure is: local plain procedures are structurally and semantically covered; the remaining exclusions are later-milestone boundaries, not plain-procedure semantic gaps.

Decision taken at milestone-1 closure:

- keep the implementation on top of existing RXAS primitives rather than adding new VM or assembler instructions just for inlining
- use compiler-side capture and rewrite helpers to preserve evaluation-once and alias semantics
- support `.ref` / `expose` varargs for the common inlineable cases: `arg[]`, constant `arg[n]`, and constant `<argexists>(n)`
- keep forwarded constant `.ref` vararg elements semantically correct by allowing them to flow into inner `expose` calls while leaving those inner calls as normal calls instead of inventing a locator-table model mid-milestone
- defer dynamic vararg indexing (`arg[ix]`, `<argexists>(ix)`) to a later design iteration; this is now treated as a post-milestone enhancement, not a milestone-1 blocker

### Milestone 2: local class method and factory inlining

The current implementation admits local class methods and local class factories into the same fixed-point rewrite loop as local plain procedures.

Implemented behaviour:

- `MEMBER_CALL` and `FACTORY_CALL` sites participate in call-site selection alongside `FUNCTION` sites.
- Method bodies get an inline-scope `§this` binding and class attribute reads/writes resolve against that inlined receiver.
- Direct-receiver mutating method calls in statement position and simple whole-RHS assignment position copy the receiver object back after the cloned method body.
- Direct-receiver mutating method calls in supported single-consumer expression position copy the receiver object back before each generated `LEAVE_WITH`, so the returned value and receiver mutation are both preserved.
- A nested-`§this`, multi-return method may share the direct receiver when its
  body is call-free and never reads or writes a receiver attribute. This exact
  unused-receiver proof creates no receiver-owned link and therefore has no
  per-exit receiver cleanup to bypass.
- A nested-`§this`, multi-return method may share a direct receiver only for
  the bounded attribute-reading detached-guard shape (`LB-COPY-01`): one or more top-level `IF` statements whose
  Boolean conditions each contain at most one scalar or 1D-scalar-array receiver
  attribute read and whose bodies immediately return a plain scalar
  (`.boolean`, `.int`, `.float`, `.decimal`, or `.string`) containing at most
  one such receiver attribute read, followed by a final plain scalar return
  containing at most one such receiver attribute read. Each condition is first
  evaluated into compiler-owned scalar storage, and each scalar return unlinks
  any transient element link before `LEAVE_WITH`, so alias cleanup is complete
  before every branch or early exit.
- The detached-guard path rejects calls, writes, non-guard receiver reads,
  loops, references, nested-return blocks, assembler, callee-local signal
  constructs and same-caller-frame signal continuations. The cloned
  assignment/`IF`/`LEAVE_WITH` sequence and attribute-read count are validated
  again before the rewrite commits. `I6` transports this bounded scalar
  detached-guard shape and the reader repeats the same structural proof; the
  summary schema and runtime ABI are unchanged.
- Statement-inlined `RETURN` assignments propagate the destination scalar type
  to `ret_assign` (and untyped `ret_rhs` nodes) so typed scalar returns emit
  typed scalar copies (`icopy`, `fcopy`, `scopy`, `dcopy`, `bcopy`) and fuse
  with `attrlink` + `unlink` into `attrgeti`/`attrgetf`/`attrgets`.
- Single-exit `FACTORY` `BLOCK_EXPR` expansions (`LEAVE_WITH §factory`, not
  under `OP_REFERENCE` and without crossed cleanup exits) donate `§factory`'s
  permanent local register directly as `block_expr->register_num`, avoiding an
  extra whole-object `copy` out of the expression block.
- An already-bound, non-reference scalar object formal (including nested
  read-only `is_const_arg` object formals forwarded through direct-symbol
  `ref_entries`) may serve directly as a nested method receiver. Generated/captured storage, unremapped inline value aliases,
  array-shaped values, references and flow-substituted symbols remain excluded;
  their existing materialisation/copyback paths are unchanged.
- In straight-line top-level callable statements (`rxcp_flow.c`
  `flow_apply_readonly_object_borrows`), a single-assignment procedure-private
  plain object local initialized from a plain object attribute (`v = attr_`) or
  1D plain object array element (`v = arr_[idx]`) borrows the slot directly via
  `attrlink` (`flow_borrow_object_slot`) and emits `unlink` immediately after
  its last read (`flow_borrowed_unlink_head`) whenever every transitive use of
  `v` is a read-only inspection and no intervening statement exits, loops,
  traps signals, mutates any class attribute/array/reference/owner, or calls an
  object-reaching callable.
- Simple whole-RHS assignment of a value-returning mutating method can copy
  back through a computed variable-like receiver such as
  `saved = items[pickIndex()].setAndReport("changed")`. The receiver locator
  children are captured once before argument binding, then reused for both the
  `§this` binding and final writeback.
- Method and factory call actuals that read caller attributes are captured in the caller scope before the callee's `§this` or `§factory` scope is introduced. For methods, the receiver is captured first when this path is needed; factory bodies then get that `§factory` object initialized with the owning class's attribute count and concrete object type before the cloned factory body executes.
- Cloned `BLOCK_EXPR` and compiler-generated block associations are preserved so nested inline scopes continue to resolve `§this`, `§factory`, and `LEAVE_WITH` targets correctly.
- Whole-RHS calls assigned to aggregate or binary class attributes retain
  their inlined body. Their result is routed through the ordinary assignment
  emitter rather than the local-register copy shortcut, so the generated RXAS
  includes the receiver-slot `linkattr`/copy/unlink sequence. The
  `inline_test_binary_class_attr_assign` regression locks both the optimized
  shape and optimized/unoptimized execution.
- A string actual bound to an inlined `.binary` value formal retains the
  normal call's `stobin` conversion. The binding uses the ordinary typed
  assignment emitter before the private binary formal is consumed; the raw
  isolated-register copy remains limited to already-compatible values. The
  `inline_binary_formal_string_conversion` regressions lock both the retained
  inline shape and optimized/unoptimized execution.

Remaining guardrail:

- Mutating methods still stay uninlined when copyback would need a
  receiver-producing expression, class attribute receiver, or a general
  expression-position `BLOCK_EXPR` proof. Imported methods use the same
  receiver gate as local methods: read-only receiver expressions are evaluated
  once, while statement-owned mutating calls accept only direct receivers or
  variable-like locators with the established capture/copyback proof.

### Milestone 3: imported procedures and methods

Milestone 3 requires an explicit design phase before implementation.

The key open question is how inlineable callee bodies are made available across module boundaries. Current import handling is sufficient for signature-driven resolution, but not yet for general cross-module body cloning.

The main design options currently in scope are:

- metadata carries a reusable AST/symbol representation for inlineable imported bodies
- imported REXX source is used as the body source for inlining

Those options should be evaluated during the milestone 3 design phase. Additional approaches may emerge, but milestone 3 should not be treated as just another selector extension until body transport and ownership are understood.

Also note that imported sources are not all equivalent:

- source imports may plausibly provide full bodies
- metadata-only imports such as `.rxbin` and plugin-driven imports may only provide signatures or stubs

So milestone 3 should likely begin with the narrower target of source-imported procedures and methods whose bodies are definitely available.

### Cross-file inline body transport working design

The preferred cross-file direction is an explicit inline-body export format,
stored as metadata in the imported module and reconstructed by `rxc` before the
normal optimisation/inlining pass. The `META_FUNC.inliner` string was used only
for the `I4` proof of concept and is being retired before release. The durable
carrier is a first-class `META_INLINE` metadata record; `META_FUNC` keeps the
callable signature and procedure reference only.

The inline body should be a compiler-owned transport language, not source text
and not raw C struct memory. Source text is attractive for source imports, but
it is not enough for `.rxbin` imports and it reopens parse/validation drift.
Raw AST memory is not portable and cannot survive compiler version changes.

The original source language should be irrelevant by this stage. Level B,
Level C, exit-generated code, and other front-end inputs should all export the
same canonical inline format once they have been lowered into the common
validated AST. Source language, source file, and original text can remain as
debug/provenance fields, but they must not be required to reconstruct or prove
an inline body.

The next format should be understood as "AST plus semantic metadata", not just
"more AST node types". The AST records describe what tree to clone. The
metadata records describe what that cloned tree means after it is imported into
another compile context. This distinction matters for source locations,
residual function calls, member/factory calls, class contracts, and any later
debugging or tooling use.

The constant pool is the right long-term carrier for this data. `rxas` already
turns `.srcstep`, `.traceevent`, and `.meta` directives into linked metadata
records, and `rxlink` already rewrites, preserves, and strips those records by
kind. Inline metadata extends that path rather than introducing a separate
binary side channel. The RXAS source spelling is:

```rxas
.meta "fully.qualified.callable"=".inline" "I6;c,..."
```

The payload is still the compact compiler-owned inline transport. `rxas` stores
it as a `META_INLINE` record whose fields reference normal constant-pool string
entries, so the existing rxbin constant-pool compression path is used first.
Any later binary packing layer must be justified by measured size, validation,
or round-trip needs rather than by assumption.

Existing source metadata can be leveraged, but not by reverse-mapping old
instruction addresses. `META_SOURCE_STEP` is address-stamped after assembly; an
imported inline body is re-emitted at new addresses in a different caller. The
portable unit is therefore the AST source anchor:

- source file identity
- line and active column range
- whole source line used for the `.srcstep` payload
- source provenance, such as exact, inherited, synthetic, composite, or stripped

When an inline body is imported, the reader should restore those source anchors
onto the reconstructed AST. Normal code emission can then emit fresh
`.srcstep` directives at the new instruction addresses, and `rxas` can continue
to populate the constant pool through its existing metadata machinery. This
keeps panic reports, tracing, and debugging tied to the original inlined source
without treating old instruction addresses as stable.

Cross-file inlining must remain subset-based. The exported subset may grow over
time, but the first rule is that a scenario which cannot be proved safe locally
must not become eligible merely because the callee came from another file. The
writer and reader therefore both have eligibility responsibilities:

- The writer exports inline-body metadata only for callables that are locally
  structurally inlineable independent of a particular call site.
- The reader reconstructs the imported callable as a template and still runs
  the normal inliner eligibility, arity, recursion, argument, and call-site
  bucket checks before rewriting a specific call.
- A callable can be exportable but not inlineable at a particular target site.
  For example, the callee body may be safe, while the caller uses it under an
  unsupported composed expression parent.
- A callable that fails writer-side structural gates should not carry inline
  metadata at all, because the metadata consumes space and cannot be used
  correctly by any reader.

Writer-side export should happen after local optimisation has reached its
inline fixed point. If a procedure has locally inlined another procedure, the
exported body for the outer procedure should include that already-inlined AST
shape, subject to the same total node-count and safety gates. This is required
so cross-file inlining can naturally support "inlining an already-inlined
function" without inventing a second expansion model.

The first implemented dependency slice follows that rule rather than
serializing unresolved nested calls. A callable whose nested helper call has
already been rewritten locally may export the resulting final AST. A callable
that still contains a `FUNCTION`, method, or factory call in its payload remains
fail-closed until the dependency-list format and reader-side resolution rules
are designed.

Compiler-added statement blocks produced by local inlining may still carry an
association back to the local callee definition as inline provenance. That
association is not a runtime control-flow edge and is intentionally omitted
from the cross-file payload. Other associations, such as loop-control targets
or `BLOCK_EXPR` / `LEAVE_WITH` links, remain fail-closed until their target
serialization is explicit.

Each callable still owns its own export decision and, if eligible, its own
exported body. For example, if `b()` inlines `c()` locally and `a()` inlines
`b()` locally, the writer may export the final body of `a()` and the final body
of `b()` separately, with each body containing whatever local inlining was
accepted before export. The node-count limit applies to each exported final
body, not merely to the original source body before local inlining.

This also means AST serialization and local tree surgery must agree on a stable
post-optimisation shape. Export must not serialize transient call-site state,
inline ancestry stacks, or mutable template nodes that the local fixed-point
pass still expects to revisit.

All procedures may eventually have serialized AST payloads for tooling,
diagnostics, or future compiler uses, including `main`. That is separate from
inline-body eligibility. A payload for `main` or another non-inlineable callable
must not be marked as an inline-consumable body unless the writer-side gates say
it is structurally inlineable and the reader-side call-site gates also accept
the target use.

A compact text form is used for the implementation slice. It is versioned and
structured as a preorder tree walk with explicit file, source, scope, symbol,
argument, and body records. It is not JSON and it is not raw source text. `I6`
remains the active format for the original portable slice. `I7` is emitted only
when a body needs the extended receiver-storage proof or an exact residual
member dependency described below. The `I1` through `I5` and
`META_FUNC.inliner` variants were internal prototypes; none of the inline
formats has been released, and the development team can rebuild all source
artifacts. Older bodies remain recognizable metadata but cannot open inlining
because they lack the current versioned proof summary.

`I6` uses semicolon-separated records. Text fields are hex encoded so the
payload remains safe inside an RXAS quoted metadata string without carrying an
escaping sub-language. Dimension lists use colon-separated integers, and `-`
means absent or zero-dimensional.

```text
I6 | I7
;c,<summary-schema>,<formal-count>,<result-type>,<result-dims>,<result-flags>,<control-flags>,<context-flags>,<structural-nodes>,<assignments>,<branches>,<calls>,<inline-temp-definitions>[,<formal-type>,<formal-dims>,<formal-flags>...]
;f,<file-id>,<hex-source-file-name>
;u,<source-id>,<file-id|-1>,<line>,<active-start-column>,<active-end-column>,<SourceProvenance>,<hex-whole-source-line>
;q,<scope-id>,<parent-scope-id|-1>,<ScopeType>
;s,<symbol-id>,<scope-id>,<hex-name>,<SymbolKind>,<ValueType>,<dims>,<dim-base-list>,<dim-elements-list>,<hex-class>,<flags>,<register-type>,<register-number>
;d,<dependency-id>,<hex-fully-qualified-callable>,<hex-return-type>,<hex-arg-signature>[,<dependency-kind>]
;a
;>,<scope-id>,<source-id|-1>,<NodeType>,<value-type>,<target-type>,<value-dims>,<target-dims>,<value-base-list>,<value-elements-list>,<target-base-list>,<target-elements-list>,<hex-value-class>,<hex-target-class>,<flags>,<symbol-id|-1>,<dependency-id|-1>,<symbol-read>,<symbol-write>,<int>,<bool>,<float>,<hex-node-string>,<hex-decimal>
;<
;b
;>,<scope-id>,<source-id|-1>,<NodeType>,<value-type>,<target-type>,<value-dims>,<target-dims>,<value-base-list>,<value-elements-list>,<target-base-list>,<target-elements-list>,<hex-value-class>,<hex-target-class>,<flags>,<symbol-id|-1>,<dependency-id|-1>,<symbol-read>,<symbol-write>,<int>,<bool>,<float>,<hex-node-string>,<hex-decimal>
;<
```

The scalar `<float>` field preserves finite values with 17 significant digits.
Exceptional values use `inf`, `-inf`, canonical `nan`, or
`nan(<16 hexadecimal IEEE binary64 bits>)` for an exact NaN sign/payload or
signaling bit. Existing C-style signed bare NaN fields remain readable.
Record arity, enum/payload identities and I6/I7 versions are unchanged.

The `c` record is an immutable pre-inline proof surface. Formal flags cover
by-reference, optional/default, vararg, body-proved read-only/write/escape and
exact shape; result and context flags cover the currently proved return,
source/TRACE and numeric-context obligations. The reader rebuilds the summary
from the transported body and checks the result against the separately parsed
callable declaration. Missing, old-version, malformed or mismatched evidence
retains the normal call. A valid summary may open a narrowly proved case even
when an older emitter hint is absent; the direct scalar-binding regression is
the first such evidence-open gate.

Validation boundary: these checks concern the transported, annotated AST and
the callable declaration. Symbol read/write usage is serialized in node records
and restored by `inline_meta_import_node`; summary reconstruction traverses
those annotations. This is not an independently derived proof from the
executable instruction body. RXAS stores `META_INLINE` without interpreting its
AST or summary, and importing RXC does not establish AST/bytecode equivalence.
The current mechanism consequently depends on the producer keeping the two
representations coherent. Editing a library's executable assembly while keeping
an old template can change non-inlined calls without changing inlined calls.
The [2026-09-18 audit](../../docs/planning/release-1/optimization-boundary-audit-2026-09-18.md)
retains that reproduction and separates proposed integrity policy from existing
behavior.
Adrian accepted this RXC-owned boundary on 2026-09-18: keep imported inlining
and its documented producer-coherence obligation. Do not treat the deliberate
inconsistency probe as an open request to remove the transport or replace the
compiler's structured AST-rewrite machinery.

The important point of the `>` / `<` stream is that it lets the importer reconstruct
the tree without depending on pointer addresses. Symbol records precede the
tree records and give the importer enough `Symbol` data for the current clone
and remap paths. The final register fields are used for class attributes in
imported member bodies, where the method body must still address the owning
object's attribute slot after the template is reconstructed. Node records also
carry the original symbol-node read/write usage; this is semantically important
for nodes such as loop `BY`, where the node is not a `VAR_TARGET` but still
writes the loop control variable.

The `a` section contains the callable `ARGS` tree. Carrying that tree is
required for binary imports because ordinary function metadata captures arity
and type signatures but not default-expression ASTs for optional formals. The
`b` section contains the callable `INSTRUCTIONS` body.

Dependency records precede the tree records. `I6` retains the original narrow
slice: a residual direct `FUNCTION` node may refer to a namespace-exposed plain
`PROCEDURE` by dependency id. `I7` appends a dependency-kind field: `f` for the
same plain-function dependency and `m` for an exact concrete member dependency.
The member form is accepted only when the receiver is a non-reference concrete
object, its class contract is available and is not an interface, the target is
an ordinary non-default `METHOD`, and the receiver class is the method's exact
owning class. The writer records the fully-qualified callable name plus the
normal metadata return type and argument signature. The reader resolves the
dependency through the appropriate function or exact class contract, verifies
its signature, reconstructs the node and repeats the exact-member proof before
attaching the template. Any mismatch retains the ordinary outer call.
Statement-position `CALL` is transported as its wrapper node plus the child
`FUNCTION` dependency. `FACTORY_CALL` and dynamic/interface member dispatch
remain closed.

The source table is deliberately separate from node records so repeated source
anchors and file names deduplicate naturally. Callable namespace identity is
not stored as a scope table entry; it is carried by the metadata key
(`.meta "fully.qualified.callable"=".inline" ...`) and the ordinary callable
signature metadata.

The source-anchor proof deliberately serializes only safe source spans: short
text spans with a valid start/end order and no embedded NUL bytes. Unsafe or
oversized spans are omitted from the inline payload and the reader treats the
affected node as having no portable source anchor. The emitter also refuses to
write invalid or pathological source spans as `.srcstep` directives. This keeps
the proof robust while still preserving the useful debugger/tracing case:
ordinary callee source lines from imported inline bodies are re-emitted at the
caller's new instruction addresses with the original source file.

Factory dependencies and non-exact member dependencies still need richer proof
data: selector or `match` contracts, dynamic/interface dispatch requirements,
and object-lifetime facts. They should not be unlocked merely because exact
concrete member dependencies are now safe.

Scope id `0` is the imported procedure scope. Additional `q` records currently
describe local child scopes only; the node flags mark the node that owns each
scope so the normal clone path can duplicate scoped locals instead of flattening
them into the procedure.

The first reader/writer subset is intentionally narrow:

- exposed, optimized procedures
- source- or binary-imported methods whose body and receiver-storage contract
  can be reconstructed and revalidated. Imported call sites then use the same
  receiver rules as local methods: read-only receiver expressions are
  evaluated once, and statement-owned mutating calls require a direct receiver
  or a captured variable-like locator
- local methods and factories, including simple scalar getters and setters
- RXAS/RXDAS transport and binary consumption of eligible class method
  metadata for the proved scalar, packed-accessor and I7 receiver-storage slices
- scalar, array-shaped, binary, and object-class shapes are transported for
  plain procedures
- optional/default formal argument trees are transported so omitted-actual
  binding works for binary imports as well as source imports
- by-value trailing varargs are transported for `arg[]`, constant `arg[n]`,
  and constant existence/value nodes that are already proven safe by the local
  inliner. Dynamic vararg indexing is transported by the codec but rejected by
  the writer/reader eligibility gates: `arg[ix]` must preserve call-time
  OUT_OF_RANGE behaviour for zero or short vararg tails, and the current
  materialised-tail array proof is not complete for that shape.
- non-aliasing raw `ASSEMBLER` nodes are transported as ordinary AST nodes.
  The writer and reader still reject aliasing assembler such as `link`,
  `linkattr*`, `linktoattr*`, and `unlink`.
- simple `IF` and simple loop control flow is supported for multi-return
  procedures, including `IF ... THEN DO ... END`, counted `DO`, and
  `DO WHILE` / `DO UNTIL` blocks with local temporaries. `LEAVE` and
  `ITERATE` remain excluded by the association gate until jump-target
  serialization is designed.
- no general serialized associations yet, so `BLOCK_EXPR`, `LEAVE_WITH`,
  loop-control associations, class/interface dispatch, imported factory bodies,
  and unsupported nested calls are not exported or consumed in this slice
- simple expression/assignment/return/say nodes and ordinary scalar, array,
  binary, and object symbols

The reader reconstructs a detached compiler template. It does not attach the
body or its body-local symbols to the imported declaration in the caller AST,
so emission still produces a normal external declaration. The imported body is
only used as the symbol's `ast_template` during the optimiser and is cloned
into accepted call sites like local inline templates.

Binary, RXAS, and source import paths all feed the same metadata reader for
plain procedures. Binary and RXAS imports read `META_INLINE`; source imports run
the same writer while scanning exposed dependency procedures and store the
result in the import registry alongside the signature. `rxas` and `rxdas`
round-trip the same `.meta ... ".inline" "I6;c,..."` or I7 spelling, and the binary
cross-file test deliberately reassembles the RXDAS output before importing it
so source/RXAS/binary drift is caught. Imported member-body templates are
attached from source and binary contracts only for the structurally proved
layouts. Arbitrary aggregate/escaping member bodies and factories deliberately
remain normal calls until their class-layout, dispatch and lifetime proofs grow.

Full register allocation state should not be transported:
register assignment is a downstream compiler concern and must run after import
as it does for local source.

Full scope objects probably should not be serialized directly. Scope is mostly
derived from the tree and can be rebuilt by the normal fixup/validation
pipeline, provided the transport marks the nodes that introduce procedure,
class, method, factory, block, and generated local scopes. If later import work
finds a scope property that cannot be derived, add that property explicitly
rather than snapshotting the whole in-memory `Scope` structure.

Required contents as the cross-file subset grows:

- callable kind, fully qualified name, return type, argument signature, and
  inlining format version
- the callable body under its `INSTRUCTIONS` node
- local symbol table entries, including argument/ref/const/varg flags,
  aggregate dimensions, object class names, and default-init requirements
- scope-boundary markers sufficient for downstream walkers to rebuild
  procedure, generated-block, nested-block, method, factory, and class context
- associations needed by class/interface calls, `BLOCK_EXPR`, and generated
  `LEAVE_WITH` targets
- source anchors where available, with a clear flag for synthetic or stripped
  source
- a dependency list for any nested calls that remain as calls after inlining

Initial implementation status:

1. `rxc` writes `I6` payloads through first-class `META_INLINE` records. Its
   callable summary is reconstructed and declaration-checked before a reader
   may attach the imported template.
   `META_FUNC` remains the callable signature and procedure-reference record.
2. The writer emits `f` and `u` source-anchor sections plus a per-node
   `source-id` field. The reader restores `file_name`, line, active column
   range, source provenance, and whole source line for imported inline
   templates.
3. Emission preserves source-file identity inside inlined code by emitting
   self-contained `.srcstep` records whose file field is the original callee
   file.
4. The focused cross-file fixture validates a non-aliasing assembler helper and
   asserts that optimized caller RXAS contains meaningful callee `.srcstep`
   source text rather than empty source markers.
5. The same fixture validates source import, RXAS assembly, RXDAS disassembly,
   reassembly, binary-only import, and runtime output. It covers plain
   procedures, nested local scopes, early returns, counted and conditional
   loops, scalar/array/object/binary shapes, optional defaults, by-reference
   formals, by-value varargs, class method transport, and fail-closed callable
   signatures for unsupported bodies.
6. Only after this proof should the format grow the next table. The likely next
   table is a dependency table for residual direct `FUNCTION`/`CALL`
   dependencies. Member and factory dependencies should remain a later step
   because they need richer class/interface proof metadata.

The initial `META_INLINE` implementation deliberately stores the payload as a
normal string-pool entry referenced by metadata. This assesses the existing
rxbin constant-pool compression path in production rather than adding a second
packing scheme prematurely.

Dedicated round-trip coverage keeps the metadata transport from drifting
between source, RXAS, and binary paths. The harness proves:

- `rxc` emits `META_INLINE` for exportable callables and does not put inline
  payloads in `META_FUNC`
- `rxas` assembles the RXAS source spelling into `META_INLINE`
- `rxdas` emits `META_INLINE` back into the same logical RXAS spelling
- `rxc` can import the binary metadata and reconstruct the same inlining
  template used by source imports
- source anchors survive import and are re-emitted as new `.srcstep`
  directives at the caller's instruction addresses
- unsupported nodes may be transported by the codec only when explicitly
  supported by the writer, and inlining still fails closed at reader/call-site
  gates

The expansion rule is intentionally stepwise: add one metadata table or one
node-family capability, prove it locally and cross-file, update diagnostics and
goldens, then move to the next gate. A payload that is richer than the reader
can fully prove should still fail closed.

Import behaviour:

1. `rxc` reads the existing function metadata as it does today.
2. If the imported function has a compatible inline-body payload, the compiler
   reconstructs an imported AST template, rebuilds symbol/scope information
   through the normal downstream walkers where possible, and attaches the
   resulting read-only template to the imported symbol as `ast_template`.
3. The reconstructed template must be good enough to re-enter the same
   validation, optimisation, clone, bind, and emitter assumptions used by local
   templates. Any missing data should fail closed at import time.
4. The normal `identify_inlinable_walker()` and call-site selection logic
   should not need a special imported-callee path beyond ownership checks and
   compatibility gates.
5. If the payload is missing, stripped, malformed, too new, or semantically
   incomplete, the compiler fails closed and treats the import as signature
   only.
6. A synthetic imported declaration may contain a compiler-created implicit
   `main` before its explicit callable. Payload attachment deliberately skips
   that wrapper and selects the explicit procedure. Class-factory payloads are
   held until the synthesized contract supplies the real `FACTORY` node,
   because the generic registry procedure returns the object reference while
   the factory body itself has initializer/void-return semantics.

Linker/strip behaviour:

- Library-oriented artifacts should preserve inline-body metadata by default,
  because they are intended to support downstream compilation and optimisation.
- Final linked binaries should strip inline-body metadata by default. It has no
  runtime purpose once linking is complete and it can consume significant
  space.
- The linker should expose explicit options for all three useful policies:
  preserve inline metadata, strip inline metadata, and use the default for the
  selected output kind.
- `STRIP INLINE` should remove inline-body payloads while preserving callable
  signatures.
- `STRIP SOURCE` may remove source/TRACE debug metadata without removing
  inline-body metadata, unless a stronger deployable-strip mode is requested.
- Stripping inline metadata should remove `META_INLINE` records while leaving
  `META_FUNC` callable signatures intact.

Compatibility gates:

- inline-body format version must match a compiler-supported reader
- AST schema/compiler ABI must match or be explicitly declared compatible
- imported inline bodies must be treated as read-only templates and cloned
  into the caller, never mutated in place
- the writer must have proved the body is locally structurally eligible before
  exporting metadata
- the reader must independently prove the imported template is usable and the
  specific call site is supported before rewriting
- exported body dependencies must either be inlined before export or, after the
  future dependency table exists, remain resolvable as imports in the caller
  output. The current writer fails closed on residual calls.

This design keeps cross-file inlining at the optimiser/inliner level: imports
produce callable templates, then the existing local inliner machinery does the
actual rewrite.

## Current Status

The implementation now covers:

- local plain procedures in statement and expression buckets across the current scalar slice
- local class methods and factories in the supported statement, assignment, and expression buckets
- optional/default formals with omitted-actual binding preserved in the inline body
- a production inline body cutoff of 300 AST nodes for local inlineable callables
- by-value trailing varargs with count and constant-index access
- nested-call local procedures via repeated identify-and-inline passes until a bounded fixed point is reached
- nested callee-local scopes with duplicated scope and symbol remapping
- multi/early-return procedures, including branch returns and void fallthrough in statement-call sites
- object-typed returns and by-value object formals
- array-typed formals and array-valued returns, including assignment, expression, and temp-materialised return sites
- non-symbol aggregate actuals and non-symbol aggregate return expressions via inline temp materialisation
- broader aliasable by-reference actuals, including computed indexed/stem locator children
- `.ref` / `expose` varargs for `arg[]`, constant `arg[n]`, and constant `<argexists>(n)`, using existing RXAS argument/link primitives plus compiler-side capture helpers
- assignment-site inlining when the LHS itself has child selectors, by falling back to the RHS `BLOCK_EXPR` path
- binary-typed local plain procedures across the current statement and expression rewrite machinery
- conversion-bearing string actuals for binary value formals, preserving the
  normal call's `stobin` promotion without abandoning the inline rewrite
- preserved default-init requirements for duplicated inline locals and inline-created aggregate temporaries
- explicit cycle blocking so self recursion and mutual recursion do not expand indefinitely
- receiver copyback for direct-receiver mutating method calls in statement, simple assignment, and supported single-consumer expression rewrites
- captured-locator receiver copyback for local or imported mutating method
  calls in simple whole-RHS assignment rewrites, including computed index
  children that are evaluated once before argument binding
- factory object initialization for inlined class factories
- conservative emission-time pruning of private local plain procedures once no surviving local call node still targets them
- source, RXAS, and binary imported plain procedures when the imported module
  carries compatible, body-validated `I6` or `I7` inline metadata
- cross-file transport of non-aliasing raw `ASSEMBLER` statements, so helpers
  built on instructions such as `strlen` can export and inline
- cross-file transport and inlining of by-value vararg plain procedures when
  the body only needs count or constant-index vararg access
- expression inlining under type casts, type tests, and `typeof`, where the
  type operator consumes the call result directly and has no live value sibling
  that can clobber a `BLOCK_EXPR` result
- RXAS/RXDAS round-trip preservation of class method inline metadata, with
  source-imported getter bodies and binary-imported scalar getter/setter
  method bodies consumable by the inliner
- I7 cross-file method bodies that use direct one-dimensional indexed
  integer/Boolean/float/string attributes or exact non-reference concrete-object
  arrays
- I7 read-only concrete-object attributes used directly as the receiver of an
  exact residual method dependency
- I7 ordinary child `.binary` values borrowed only by an immediate portable
  `<at..type>` or host-native `<packed..type>` read/write; the binary cannot
  escape, be passed, be returned or be replaced as a whole

The implementation still excludes:

- imported callees that have no compatible inline-body payload
- binary-imported factories and non-scalar member layouts outside the explicit
  I7 receiver-storage slice until class-layout, factory-selection, and
  object-lifetime metadata is rich enough to prove them
- procedures with procedure-level `expose` clauses
- callables containing raw assembler aliasing statements
- dynamic-index vararg access (`arg[i]`, `<argexists>(i)`) until the
  lowering proves both register liveness and exact OUT_OF_RANGE semantics for
  every vararg tail length
- mutating methods whose receiver copyback needs an unsupported target shape,
  such as a class-attribute receiver or receiver-producing expression
- receiver-position and expression-position inlining that needs general
  parent-expression liveness, materialisation, and copyback proof beyond the
  statement-owned whole-RHS assignment slice
- remaining expression parent shapes whose `BLOCK_EXPR` cannot yet be proved as
  a direct single-value consumer with call-equivalent side-effect order

## Post-Hardening Status

The temporary hardening phase for local plain procedures is complete.

The work that was previously fail-closed during broad-cutoff exploration is now part of the normal supported slice:

- scope/symbol duplication preserves default-init requirements for cloned locals and inline-created aggregate temporaries
- optional/default formals inline with omitted-actual/default-formal semantics preserved
- array-typed formals and array-valued returns inline in assignment, expression, and temp-materialised contexts
- whole-variable aggregate assignment emission preserves copy semantics for array and binary values in inline-expanded paths

The current production stance is:

- keep the 300-node body cutoff for local inlineable callables
- treat imported callees without compatible payloads, unsupported
  mutating-method receiver copyback shapes, and dynamic-index `.ref` /
  `expose` vararg access as milestone-boundary exclusions, not temporary
  hardening gaps
- keep debug-visible inline rejection and rewrite diagnostics available for
  future tuning and milestone work. `-d2` and higher also emit
  `DEBUG_INLINE_EXPORT` reasons when a callable does not receive exported
  inline metadata.

Validation for the current cutoff and supported slice:

- debug top-level `ctest` matrix passed
- release compiler suite passed
- debug and release `performance` label runs passed
- additional compiler gold drift exposed by the broader cutoff was refreshed only after the matching runtime tests stayed green

Future tuning in this area should prefer better profitability modeling over reintroducing structural fail-closed exclusions for already-supported local plain procedures. In particular, any later experimentation with larger limits should bias toward call-site-sensitive policy, such as hot/cold or loop-sensitive thresholds, rather than undoing the milestone-1 semantic coverage.

## Discriminator Review

The inline discriminator is now best understood as a two-stage filter.

Stage 1: structural procedure eligibility

- `identify_inlinable_walker()` answers whether a procedure body is inline-capable in principle
- it rejects `main`, class-scope plain procedures, unsupported vararg shapes, invalid value-return shapes, oversized bodies, and malformed vararg access
- it does not decide that every call must inline; it only marks the callee as structurally available

Stage 2: call-site capability selection

- `inline_validate_call_site()` answers whether a particular call is safe for the current rewrite machinery
- it applies recursion blocking, arity/varg checks, and the concrete binding rules for actual arguments
- statement rewrites then decide whether the enclosing node shape is one of the implemented buckets
- expression rewrites additionally pass through `inline_classify_expr_context()`, which admits the proven `BLOCK_EXPR` buckets: direct single-value consumers, eager operators with stable or captured left operands, comparisons, concatenation, type casts/tests/`typeof`, short-circuit boolean operands, and call-like argument positions. Receiver-position expressions and unproved mutating-method copyback shapes still fail closed.

This split is the right shape for later milestones:

- new procedure semantics should extend stage 1 only when the cloned body model grows
- new parent-expression contexts should extend stage 2 without weakening structural safety checks

That separation is what keeps the inliner opportunity-based instead of turning `is_inlinable` into an over-broad “inline everywhere” flag.

Inlining is recursive in the ordinary fixed-point sense. `optimise()` runs up
to eight inline passes; each pass first re-identifies inlineable bodies and then
rewrites currently supported call sites. If `outer()` contains `inner()`, an
early pass may inline `inner()` into `outer()` and a later pass may inline the
now-rewritten `outer()` at its caller. This is intentionally different from
unbounded recursive expansion: self-recursive and mutually recursive call
cycles are detected by `inline_call_is_recursive()` and remain normal calls.

### Known fail-closed local cases

The currently known local fail-closed cases are not all the same kind of gap.
They should be tracked separately so that future work fixes the right layer:

- Composed expression parents are now supported for the proven local buckets:
  arithmetic, unary operators, comparisons, concatenation, short-circuit
  boolean operands, and call-like argument nodes. Any new composed bucket still
  needs a register-liveness and evaluation-order test before it is opened.
  Call-like argument tests must include a nested inlined argument expression so
  the caller's argument-count register cannot be loaded too early and then
  clobbered by the child expression.
- Short-circuit parents with by-reference side effects are supported for the
  same local call slice as other `BLOCK_EXPR` expression sites. They remain a
  useful regression focus because the original language semantics include both
  evaluation order and aliasing.
- Receiver-position expressions that need copyback through a produced receiver:
  non-mutating receiver chains such as `buildBox("seed").getName()` and
  `.Box("direct").prefix("q")` are covered by the current local slice, but
  mutating variants still need the receiver-producing expression to be
  evaluated once, materialised, and then used as the method receiver without
  clobbering siblings or losing copyback.
- Mutating methods in unsupported expression shapes: direct single-consumer
  sites such as `say box.setAndReport("epsilon")` are supported for direct
  receivers, and simple whole-RHS assignments can use captured locator
  copyback. Mutating methods still stay uninlined when the receiver cannot be
  copied back through a supported target or when the call appears under an
  unsupported parent expression.
- Procedure-level `expose` clauses: these are deliberately distinct from
  `arg expose` reference formals. The latter is call-argument aliasing; the
  former changes the callee's global binding environment and remains a normal
  call until inline scope cloning models it directly.
- Raw assembler aliasing statements: callables using instructions such as
  `link`, `linkattr`, `linktoattr`, or `unlink` remain normal calls because
  those instructions can create aliases that are not represented as ordinary
  variable or receiver writes in the AST. Non-aliasing assembler does not by
  itself block inlining.
- Residual member/factory dependencies in exported inline payloads: an exact
  concrete `MEMBER_CALL` dependency is supported by I7 and re-proved on import;
  dynamic/interface member calls and `FACTORY_CALL` dependencies still need
  richer selector, lifetime and dispatch proof data.

The first implementation target should be chosen by semantic risk, not by how
often a fail-closed debug line appears. In particular, a repeated
`DEBUG_INLINE_FAILCLOSED` line can be caused by the fixed-point pass revisiting
an intentionally excluded site.

### Priority: Inline Helper Register Classification

The current register allocator deliberately treats generated `__inline*`
symbols as non-recyclable. That is safe, but too broad for the next
register-pressure pass: the inliner already knows the semantic role of each
helper when it creates the AST, while later allocation mostly sees only the
name prefix.

This should be handled as a priority companion item to the `BLOCK_EXPR` scoped
reuse work. Do not solve it by inferring meaning from helper names in the
allocator. Preserve the helper role on the generated symbol, for example as a
small enum or explicit lifetime class, so allocation, metadata emission, and
lifetime cleanup can make the same decision.

Initial semantic split:

- call-frame or alias-visible helpers stay fixed for the inline body:
  `__inline_method_receiver`, `__inline_scoped_arg`, `__inline_ref`,
  `__inline_ref_varg`, `__inline_varg`, and `__inline_varg_array`
- order-sensitive value materialisation helpers are possible reuse candidates
  only after their live range is explicit: `__inline_bind`, `__inline_ret`,
  and `__inline_leave`
- pure evaluation-order/index/sink helpers should be the first reuse
  candidates once `BLOCK_EXPR` helper lifetimes are modelled:
  `__inline_arg_ix`, `__inline_lhs`, and `__inline_unused`

Until that classification exists, keeping the blanket `__inline*` exclusion is
the correct conservative behaviour. The exclusion is therefore not semantically
closed; it is a tactical fence around missing inline-helper lifetime metadata.

### Inline gate inventory

This inventory is the working tracker for closed inline paths. It separates
writer/export gates from caller/call-site gates because the fix is often at a
different layer. A body can be locally inlineable but not exportable, and an
exported body can still be rejected at a particular call site.

The May 27, 2026 inventory was gathered from the release compiler and current
release artifacts. The source-module counts use the CMake module lists:
124 Level B BIF modules, 20 classlib modules, and one Level G `llm` module.
The linked-artifact counts were verified with `rxdas` against
`cmake-build-release/bin/library.rxbin`, `classlib.rxbin`, and `rxfnsg.rxbin`.

`DEBUG_INLINE_FAILCLOSED` and `DEBUG_INLINE_EXPORT` lines are raw visitor
diagnostics. The fixed-point pass can revisit the same source site, so those
counts are useful as a shape signal, not as a callable denominator. The stable
progress denominator is the number of importable `.inline` records preserved in
the final linked artifact.

| Source set | Sources | Source callable defs | Source files with `.inline` | Source `.inline` records | Linked `.inline` records | Assessment |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Level B BIFs (`rxfnsb`) | 124 | 614 | 59 | 209 | 209 | The core linked library already preserved inline metadata. Coverage is concentrated in address/trace/signal/socket/http helpers plus many one-record classic BIF wrappers; large BIFs, procedure-level expose, assembler aliasing, dynamic varargs, and some generated associations remain the main blockers. |
| Class library (`classlib`) | 20 | 259 | 20 | 142 | 142 | Every classlib source now contributes inline metadata to the final linked artifact. The remaining blockers are mostly oversized collection methods, non-scalar class attribute layouts, generated `BLOCK_EXPR` associations, and factory dependency transport. |
| Level G (`rxfnsg`) | 1 | 62 | 1 | 25 | 25 | The `llm` module contributes useful metadata after linked-artifact inline preservation. Remaining blockers are mostly object-valued/provider class state, residual member calls, generated `BLOCK_EXPR` associations, and one oversized generator. |
| Total | 145 | 935 | 80 | 376 | 376 | This is the current linked-artifact baseline for tracking library inline coverage. |

The same sweep's raw diagnostic shape was:

| Source set | Structural/export reject lines | Caller fail-closed lines | Dominant remaining signals |
| --- | ---: | ---: | --- |
| Level B BIFs (`rxfnsb`) | 1077 | 2846 | Body cutoff, procedure-level expose, assembler aliasing, argument binding, and dedicated-statement contexts. |
| Class library (`classlib`) | 139 | 98 | Generated `BLOCK_EXPR` associations, body cutoff, non-scalar class attributes, factory transport, and dedicated-statement contexts. |
| Level G (`rxfnsg`) | 26 | 103 | Non-scalar/provider class state, residual member calls, generated `BLOCK_EXPR` associations, body cutoff, and mutating-method copyback. |

Current tests give good coverage for the open slice: 56 local `inline_test_*`
compiler tests cover the supported statement/expression buckets, refs,
varargs, recursion negatives, nested scopes, aggregate/object/binary returns,
class methods/factories, and known negative buckets. The cross-file fixture
then covers source import, RXAS assembly, RXDAS disassembly, reassembly,
binary-only import, source-anchor preservation, class method metadata
round-trip, and fail-closed callable signatures.

Reason classes:

- `semantic dependency`: blocked until a missing language/runtime/compiler model exists
- `policy`: intentionally closed unless the project changes the export/visibility policy
- `profitability`: semantically possible but needs a cost/size decision
- `codec/transport`: blocked by inline metadata format coverage
- `safety`: must remain closed or tightly guarded
- `complete`: opened for the current proven slice

| ID | Layer | Gate | Reason class | BIF signal | Assessment | Next review |
| --- | --- | --- | --- | --- | --- | --- |
| `W1` | Writer/export | Residual callable nodes in payload: direct `FUNCTION`, statement `CALL`, and exact concrete `MEMBER_CALL` dependencies are supported when proof data exists; dynamic/interface member calls, `FACTORY_CALL`, and generated associations such as `BLOCK_EXPR`, `LEAVE`, `ITERATE` remain closed | mixed: complete for direct function and exact concrete member calls with proof data, semantic dependency for the rest | Current raw diagnostics still show residual function dependencies, generated associations, and member/factory nodes. Use the linked-artifact table above, not pass-noisy debug lines, as the progress denominator. | I6 direct procedures and I7 exact members use the `;d` dependency table, kind-aware resolution, signature validation and reader-side re-proof, so imported inline bodies may retain the required inner call after the outer body is inlined. | Keep factory, dynamic/interface member and generated-association families closed until their richer proof data exists. Treat each family as its own gate. |
| `W2` | Writer/export | Class attribute shape must be portable for method/factory payloads; I6 covers scalar integer/boolean/float/string attributes and the exact `register.0.binary` view, while I7 additionally covers direct one-dimensional scalar/exact-object array access, exact concrete-object receiver forwarding, and bounded nonescaping child-binary access | mixed: complete for the named I6/I7 layouts, semantic dependency for wider layouts/factories | The I7 slice removes the Level L receiver-storage blockers without treating arbitrary aggregates as portable. | Writer and reader both validate each attribute use. Arrays require one direct integer index and no reference target; object values require an exact non-reference concrete class with no reference attribute; child binary access must be the immediate bounded at/packed-at operation and cannot escape or be replaced. | Leave multidimensional/stem/reference/escaping or whole-value aggregate access and factory payload consumption closed until separately proved. |
| `W3` | Writer/export policy | Callable must be namespace-exposed to carry `.inline` metadata | policy | Still present, mostly in Level B helper-heavy modules. | Mostly deliberate. Private helpers should not be exported individually just to improve metadata counts. If an exposed procedure locally inlines a private helper, the helper's final AST is already folded into the exposed export. | Leave closed for standalone export. Revisit only with a dependency-table design or if tooling wants non-inline AST payloads distinct from inline-consumable bodies. |
| `W4` | Structural/export | Body cutoff: `INLINE_MAX_NODES` is 300 for the release slice | profitability | Still the largest raw structural/export signal, especially in Level B and classlib. | Valuable but not a semantic proof issue. The cutoff is intentionally a profitability/metadata-size policy, not a safety proof. Raising it admitted the near-threshold BIFs while leaving very large helpers closed. | For post-release work, consider call-site-sensitive profitability, loop-sensitive thresholds, or a library-only export threshold rather than treating 300 as semantically special. |
| `W5` | Structural/export | Procedure-level `expose` clauses are not inlineable/exportable | semantic dependency | Still concentrated in runtime-state helpers. | Semantically real. `arg expose` is already modelled; procedure-level `expose` changes global/caller environment binding. | Leave closed until inline scope cloning explicitly models procedure expose. Good candidate for a design note before code. |
| `W6` | Structural/export | Raw assembler aliasing through `link`, `linkattr*`, `linktoattr*`, `unlink`; mutating non-aliasing helpers rely on call-prologue-equivalent copy isolation | semantic dependency | Still a major Level B structural signal. Explicit-position string reads have no hidden cursor dimension; content writes remain covered by formal read/write binding tests. | Aliasing remains correctly closed because it creates storage identity not represented in normal AST symbol links. Pure `strchar`/`substring` helpers can read formals directly, while `substcut` and `dropchar` may inline when writable operands are ordinary formals/locals and no aliasing instruction is present. | Keep aliasing closed until assembler instruction effects can be modelled per operand and locally proved. |
| `W7` | Writer/export codec | Decimal/numeric-control AST nodes such as `DEC_STANDARD`, `DEC_FUZZ`, `DEC_FORM`, `DEC_DIGITS`, `DEC_CASE` are not transported | codec/transport | Low current signal. | Likely low-risk codec work, but only useful for the few numeric-control helpers. | Candidate for a small later slice if numeric BIF coverage matters. Add focused transport tests first. |
| `W8` | Writer/export codec | Unsupported scope/symbol/node families outside the current whitelist | codec/transport | Low signal beyond the named gates. | Keep whitelist-based. Expanding the codec is cheap only when the downstream imported template can still be validated and emitted. | Add one node family at a time with source/RXAS/RXDAS/binary tests. |
| `C1` | Caller/call-site | Composed-expression `BLOCK_EXPR` inlining | mixed: complete for proven parent shapes, semantic dependency for the remaining expression parents | Raw diagnostics still show dedicated-statement contexts and a smaller set of direct-consumer gaps. | Opened for the local proven slice: arithmetic, unary operators, comparisons, concatenation, type operators, short-circuit operands, and call-like argument positions. Raw residual counts must be reviewed by parent shape because fixed-point revisits inflate them and some contexts are intentionally handled by separate rewrites. Receiver-position expressions remain separate. | Keep covered through the composed-expression runtime tests; add one no-opt/opt runtime test for each new composed bucket. |
| `C2` | Caller/call-site | Receiver-position inlining remains closed for general copyback cases | semantic dependency | Covered by existing negative tests; BIF impact appears through `MEMBER_CALL` export rejects | Non-mutating receiver chains and simple whole-RHS assignment copyback through captured variable-like locators are covered for both local and imported methods. Receiver-producing mutating chains still need a parent-expression liveness and materialised receiver/copyback proof. | Leave general receiver-producing copyback closed until receiver reference/move/materialisation semantics are agreed. Do not keep revisiting as a generic inliner gap. |
| `C3` | Caller/call-site | Mutating method inline requires a supported receiver copyback target | semantic dependency | Still visible in Level G and some Level B raw diagnostics. | Direct non-attribute receivers are supported; simple whole-RHS assignment or statement calls can also capture indexed/stem-style locator children once and assign the mutated object back through that locator. Imported and local templates use the same call-site proof. Other non-direct receivers remain correctly conservative. | Open one receiver shape at a time with explicit capture/materialise/copyback tests. |
| `C4` | Import/call-site | Source/binary imported scalar and exact packed-accessor methods plus the I7 receiver-storage slice are supported with local/imported receiver parity; imported factories and wider member layouts remain closed | mixed: complete for the proved scalar, packed-accessor and I7 shapes, semantic dependency for the rest | Cross-file tests prove source import, RXAS/RXDAS round-trip, binary-only import, optimized/no-opt controls, read-only factory-produced and indexed receivers, evaluate-once indexed receiver copyback and both concrete VMs. Negative controls retain whole-array replacement and escaping binary calls. | The I7 path resolves direct indexed arrays, exact concrete-object forwarding and bounded child binary operations through the reconstructed class contract, and repeats exact residual-member ownership proof after import. The call site then applies the same receiver gate as a local body. It does not claim general binary return/escape, reference aggregates, dynamic dispatch or factory payload semantics. | Keep the remaining member/factory cases tied to their explicit W2/C2/C3 dependency notes. |
| `C5` | Caller/call-site | Dynamic vararg indexing is closed for both by-value and `.ref` / `expose` varargs | semantic dependency | Still appears as unsupported vararg access and argument-binding diagnostics in Level B. | Semantically important. Reference varargs need locator arrays or per-index alias capture. By-value dynamic access currently lowers through generated expression blocks and captured arrays; the April 2026 regex regression showed that float comparison parents can alias a generated result register and change `max(1, len)` into an unsafe advance. | Leave closed until dynamic vararg access is lowered without BLOCK_EXPR register-alias risk, or until the expression/register allocator has a proof that parent result registers cannot clobber child values. |
| `C6` | Safety | Recursive inline cycles are blocked | safety | Still present in raw diagnostics where library helpers call through cycles. | Must remain closed as a safety gate. | Keep. Only consider bounded/manual inline hints much later. |
| `C7` | Validity/safety | Value-producing callees need valid return shape; arity must match; vararg required indexes must be provided | safety | Covered by existing positive/negative inline tests and current argument-binding diagnostics. | These are language/semantic validity checks, not optimisation opportunities. | Keep. Improve diagnostics only if needed. |

### Plain-English gate guide

The remaining gates can be understood as a small set of ordinary situations:

- The candidate is too large. A big BIF such as a parser, formatter, HTTP
  helper, or JSON helper may be valid to inline, but exporting the whole body
  would create too much metadata and too much duplicated caller code.

  ```rexx
  jsonget: procedure = .string
    /* many branches and helper calls */
  ```

- The helper is private. This is usually fine. The private helper should inline
  into an exposed wrapper in the same source file; it should not be advertised
  as a standalone cross-file inline target unless we deliberately change the
  visibility policy.

  ```rexx
  namespace sample expose public

  private_helper: procedure = .int
    return 1

  public: procedure = .int
    return private_helper()
  ```

- The procedure changes its binding environment with procedure-level `expose`.
  That is not the same as an exposed argument. The inliner must understand the
  environment binding before it can replace the call.

  ```rexx
  state = .int

  next: procedure = .int expose state
    state = state + 1
    return state
  ```

- The body uses assembler aliasing. Instructions such as `link`, `linkattr`,
  `linktoattr`, or `unlink` can make two registers refer to the same storage.
  That cannot be cloned as ordinary variables until the inliner has an explicit
  operand-effect model.

  ```rexx
  assembler link target, source
  ```

- The class method depends on an unproved non-scalar object layout. I7 admits
  direct one-dimensional scalar/exact-object indexes, exact concrete-object
  receiver forwarding, and immediate nonescaping child-binary accesses.
  Multidimensional arrays, stems, references, whole-value replacement/escape
  and other aggregate uses still need class-layout and copy/reference proof.

  ```rexx
  _items = .string[]

  items: method = .string[]
    return _items
  ```

- The method or exported body needs factory or dynamic member-call proof. An
  exact concrete residual member call is now an I7 dependency. Classlib
  iterators remain an obvious closed example when constructing and returning
  another object crosses into factory selection, `match`, and lifetime
  semantics.

  ```rexx
  iterator: method = .iterator
    return .arrayListIterator()
  ```

- The receiver is not a supported direct or variable-like locator target.
  Simple whole-RHS assignment now captures locator children once and writes
  back through that locator. Other cases, such as mutating a receiver produced
  by a factory or helper call in a larger expression, still need a reference,
  move, or broader materialisation design.

  ```rexx
  say makeBox().setAndReport("x")
  ```

- The call is in an expression parent that has not been proved. Many expression
  contexts are open, but each new parent shape must prove where the inlined
  value lands and whether any side effects happen in the same order as a real
  call.

  ```rexx
  say prefix() || suffix()
  ```

- The helper uses dynamic vararg access. Fixed-index varargs are test-covered,
  but dynamic indexing needs a safe locator/capture design, especially for
  reference varargs.

  ```rexx
  pick: procedure = .string
    arg which = .int, ... = .string
    return arg[which]
  ```

- The body carries loop/control-flow or numeric-control nodes that the inline
  metadata codec does not yet transport. These are likely incremental codec
  slices, but each one still needs source, RXAS, RXDAS, binary-import, and
  runtime tests.

  ```rexx
  numeric digits 20
  ```

Recommended order for future review tasks:

1. Treat the wider `W2/C4` class-layout/factory/receiver family as a design
   item, not a quick inliner patch. It moves the classlib and Level G needle
   most, but it depends on object layout, factory selection, copyback, and
   reference/move semantics.
2. Review `C1` residual expression contexts by parent shape, opening only
   shapes that can prove a single destination and call-equivalent side-effect
   order.
3. Review `W4` body-size/profitability after semantic gates settle. This may
   improve BIF metadata coverage, but it should not hide correctness work.
4. `W5` procedure-level expose, as a separate environment-binding design.
5. `W6` assembler aliasing effects, tied to the broader
   register/reference alias and operand-effect design.
6. `W7` decimal/numeric-control nodes, as a small codec expansion if it blocks
   a useful BIF.

### Local follow-up: assembler effect register mapping

The local inliner should eventually support a safe subset of assembler-backed
helpers, but only after the register, lifetime, and operand-effect model is
explicit.

The current unsafe classes are:

- instructions that make one register an alias of storage owned by another
  register or object, especially `link`, `linkattr*`, `linktoattr*`, and
  `unlink`
- instructions that mutate value contents through operands not protected by
  ordinary formal/local copy semantics

The issue is register/effect mapping, not assembler text in general. The
clone/remap core must be able to answer:

- what storage the linked destination register refers to after callee symbols
  have been remapped into the caller's inline scope
- whether the target storage outlives the inlined block
- whether an `unlink` must be preserved, moved, or paired with copyback
- whether the alias can observe mutations from both the caller and callee in
  the same order as a real call
- whether the linked register can be represented as an ordinary symbol/locator
  in the current inline machinery
- for mutating instructions, whether the destination is caller-owned,
  callee-local, or an isolated by-value copy

String position is now explicit in indexed `strchar` and four-operand
`substring`; no cursor is stored as logical value state. These pure reads can
therefore survive inlining without a defensive source copy. Helpers such as
`substcut` / `dropchar` still mutate string contents. Real calls get a frame
boundary and argument binding semantics, so inlining those writes must preserve
the boundary by proving the affected register is callee-local or by
materialising the ordinary by-value copy. Return handling remains unchanged:
the VM moves true local return values and copies potentially aliased return
values, carrying logical contents but no hidden cursor metadata.

Getter/setter-style methods that do not use these aliasing instructions should
remain inlineable. Cross-file inlining should inherit the same rule: do not
export or consume inline-body metadata for aliasing assembler bodies until the
local proof exists.

### Pruning fully inlined local callables

`rxcp_inline_prune()` now performs a conservative emission-time pruning pass
for private local plain procedures.

The safe pruning rule is deliberately conservative:

- never prune `main`
- never prune exposed procedures, methods, factories, class/interface contract members, imported stubs, or anything referenced by metadata needed at runtime
- never prune procedures with procedure-level `expose` clauses
- never prune a procedure while any remaining `FUNCTION`, assembler-operand `FUNC_SYMBOL`, `MEMBER_CALL`, `FACTORY_CALL`, or equivalent callable AST reference still targets it
- prune only local, private plain-procedure definitions whose body is no longer reachable after the fixed-point inlining pass

The important safety check is not whether the procedure was marked inlineable
in principle. It is whether all local call sites that target that procedure
have actually been rewritten. If even one surviving local call node still
resolves to the procedure symbol, pruning must leave the procedure emitted.

The implementation is a mark-and-sweep style loop:

1. Collect callable symbols reached from remaining AST call nodes and assembler function-symbol operands, skipping already-pruned callable bodies.
2. Mark private local plain procedures as pruned only when their symbol is absent from that live set.
3. Repeat until pruning one private helper no longer makes another private helper dead.

Physically removing AST definitions is more invasive because symbol tables,
metadata emission, and source provenance must be kept coherent. A lower-risk
first slice is therefore used: an emitter-visible prune flag tells procedure
emission to skip pruned private callable definitions. Physical tree removal can
come later if needed.

Each later iteration in this area should continue to use a full build, the compiler regression suite, the top-level `ctest` matrix, and the focused `performance` label as its validation gate:

- `cmake --build cmake-build-debug -j4`
- `ctest --test-dir cmake-build-debug/compiler/tests --output-on-failure`
- `ctest --test-dir cmake-build-debug --output-on-failure`
- `ctest --test-dir cmake-build-debug -L performance --output-on-failure`

## Symbol and Scope Handling

Inlining requires duplicating callee-local AST, symbols, and scopes into a new isolated scope under the caller.

The immediate goal is not a fully general subtree cloning framework. For phase 1, the duplication logic only needs to be correct for the supported procedure shape used by the first rewrite.

Requirements:

- caller-visible symbols must continue to resolve to the caller
- callee locals must be duplicated as fresh symbols
- duplicated nodes must link to duplicated symbols, not the original callee symbols
- nested local scopes inside the cloned body must remain isolated

If the existing generic duplication helpers are not yet sound for that, the phase 1 implementation should use a narrower remapping path rather than pretending the generic case is solved.

## Optimisation Pipeline

Inlining still happens during optimisation, after the main validation/fixup pipeline.

However, the implementation should not assume that any arbitrary post-validation AST mutation is automatically safe. The rewrite must produce a tree compatible with the downstream emitter and optimisation passes for the supported phase.

That is another reason phase 1 should replace the enclosing assignment statement with a statement block, rather than replacing an expression node with a statement-only node.

## Argument Semantics During Inlining

Inlining must preserve the same argument semantics as a normal call:

- `.ref` / `expose` formals must continue to alias the caller target selected at the call site.
- By-value formals that are written in the callee must behave as isolated locals, even if the VM's native call mechanism is by reference.
- Read-only by-value formals may reuse the incoming value when that is already allowed in the non-inlined path.
- Non-symbol temporaries may reuse storage when no caller-visible binding exists to preserve, but that remains an implementation choice, not a semantic change.

For validation purposes, any inline rewrite that changes whether a caller variable, array, or object binding can be observed after the call is wrong even if the emitted code is smaller or faster.

## Later Phases

### Next Phase
The next meaningful extensions are now milestone-driven rather than milestone-1 cleanup work:

- broader cross-file coverage for remaining local-safe bodies
- broader receiver copyback for mutating methods outside the direct-symbol and
  simple captured-locator assignment slice
- any later reconsideration of dynamic vararg indexing

Recommended order from the April 2026 review:

1. Harden the existing local model with better fail-closed diagnostics and
   tests around the known excluded buckets. This keeps future inliner work
   auditable.
2. Implement one remaining local fail-closed capability gap, chosen by semantic
   risk rather than diagnostic frequency.
3. Extend cross-file inline-body export/import only for cases already proved
   locally. Do not thread special imported-only cases through the current
   selector.

Outside milestone 2 and 3, the remaining exclusions now split cleanly into:

- post-milestone enhancements that may or may not be worth the complexity, such as dynamic vararg indexing
- safety and cost controls that should remain in some form: recursion-cycle blocking and body-size gating
- non-goals or structural policy exclusions: `main`
- language-validity constraints that are not extra inline restrictions: arity mismatches and invalid non-void fallthrough/value-return shapes

## Verification

The local inlining design should be considered established when:

- the compiler rewrites `inline_test1`, `inline_test_call`, `inline_test_expr`, `inline_test_concat_expr`, `inline_test_say_expr`, `inline_test_return_expr`, `inline_test_unary_expr`, `inline_test_compare_expr`, `inline_test_call_arg_expr`, `inline_test_call_like_arg_expr`, `inline_test_nested_call_expr`, `inline_test_ref_opt`, `inline_test_ref_indexed`, `inline_test_ref_stem`, `inline_test_class_methods`, and `inline_test_computed_receiver_copyback` using the supported strategies
- excluded cases such as large procedures, imported callees without compatible
  payloads, and unsupported mutating method expression calls remain uninlined
  under optimisation
- unsupported by-reference/short-circuit combinations such as those in `inline_test_ref_negative` remain uninlined under optimisation
- stateful string assembler helpers such as `inline_test_stateful_assembler`
  inline only when call-prologue-equivalent copy isolation is visible in the
  generated code
- the resulting AST is structurally valid under `-dp`
- optimised codegen succeeds
- positive and negative compiler tests lock down the selector behaviour

## Non-Goals For The Current Design Boundary

- arbitrary imported callees without compatible inline-body metadata
- imported member bodies from binary-only class metadata
- mutating methods in unsupported expression positions until receiver copyback
  can be emitted before `LEAVE_WITH` for each parent bucket
- aggressive pruning of fully inlined procedures
- claiming fully generic scope/symbol cloning before it is proven

<a id="future-inlining-boundary-review"></a>

## Future inlining boundary review

**Separate architecture proposal; implementation and migration are not yet
approved.** The current AST inliner and all its supported shapes retain their
contracts above. The [Level L compiler plan](../../research/level-l/compilers/PLAN.md#emission-simplifications-and-conformance-choices)
retains future optimisation decisions outside the bounded C research closure. This review
does not commission formal compiler QA or a production performance campaign.

### Present implementation

The native `rxc` and `rxc-c` entry points share the backend containing
`rxcp_opt.c` and the `rxcp_inline_*` clone/bind/rewrite implementation. Classic
source first lowers into that backend's typed AST; admitted calls then use the
same optimizer. Local bodies and imported
`META_INLINE` templates use that same route. The optional template is compiler
transport, not an assembler proof that it matches executable bytecode.
The earlier accepted RXC-owned template boundary remains the current contract;
this user-requested review considers the future strategy without changing it.

The compiler services written in B do not currently implement function-body
inlining. `llccompiler` and the retained typed `llgcompiler` invoke
`llirservices.optimise`, whose current transformations are private-slot
propagation, registered constant evaluation, branch selection, reachability and
unused pure-operation removal. Their selectors still emit calls. The typed
research frontend is a limited profile, not the complete native B replacement.
Native B may inline implementation methods while building these compiler
services; that is distinct from those services inlining their target programs.
The dynamic selector's explicitly written inline dispatcher is also distinct
from an automatic function inliner.

Native RXAS has procedure-local CFG, storage/component/value, signal and
observation analyses, plus checked transformations. It has no general
callee-body expansion pass. `flushopt` optimizes and emits one procedure, and
`rxasproc` flushes the preceding procedure before beginning the next. General
forward-call expansion therefore needs retained module-level bodies or another
explicit body source. Cross-module calls additionally need imported executable
bodies and dependency/global/provenance remapping. RXLINK presently selects and
links modules; it is not an interprocedural optimizer. The optional B-written
`llrxas` package likewise owns one function's records and conservative allocation,
not a module body catalogue or a general register allocator for native RXAS.

### Bound caller context is an input to the proof

At a resolved call site the compiler knows the callee contract, receiver and
actual bindings, argument presence and the relationships between caller and
callee contexts. Inheritance is useful knowledge even when a context's concrete
runtime value is not a constant. Expansion can bind the same context directly,
specialize known settings and remove equivalent setup. The native inliner's
`inline_numeric_setting_compatible` already treats inherited settings as
compatible and compares explicitly selected settings with the caller.

The initial expansion should be conservative and correct before cleanup.
Fresh callee-local identities and argument/result transport are a useful
starting point. Required call-boundary behavior must also be represented:

- Evaluate the receiver, actuals and captured locators once in source order;
  retain omission/default semantics and both return-conversion boundaries.
- Preserve by-value isolation, exposed aliases, argument entry bindings,
  `LINK`/`UNLINK` base identities, mutations and copyback on the required exits.
- Retain numeric state changes and restoration, handler installation and
  restoration, cleanup and reference invalidation on normal and abrupt exits.
- Preserve module globals, initialization dependencies, provider identities,
  logical source/inline origins, TRACE observations and declared stack/caller
  introspection behavior. An operation that explicitly observes a physical
  frame needs an admitted virtual-frame equivalent or must remain a call.

These are proof obligations, not blanket reasons to reject inlining. Unknown
or mutated state can retain explicit save/restore and cleanup. Proved inherited,
unchanged or unobservable state can omit them. Existing instructions may suffice
for a bounded profile; a new VM primitive is not assumed necessary. Profitability
and resource growth are separate from semantic legality.

The VM currently implements numeric inheritance/restoration and reference expiry
through real child frames. Merely moving a numeric-setting instruction into the
caller changes its later state. Merely relocating a callee local into the caller
extends an escaping reference's lifetime. Explicit restoration and `ENDLIFE`
can express the respective obligations for suitable expanded bodies. RXAS proof
passes can simplify exposed copies, but current passes do not establish that
all expansion scaffolding or excess frame cells will disappear.

### Comparison and proposed ownership

| Expansion layer | Strength | Remaining work / limit |
|---|---|---|
| Existing native AST | Already has typed binding, local/imported bodies, receiver/default/copyback rules and extensive maintained fixtures. | Tree cloning remains coupled to lexical scopes, symbol remapping and parent-expression/emitter lifetime rules. Repairing an admitted shape is still required. It is not the reusable boundary for the B/L compiler set. |
| Semantic Level L IR | Explicit operands and identities can finish name/receiver binding before expansion. One transformation can serve compiled and interpreted consumers, with language-owned legality/context adapters. | No generic call interface or inliner exists yet. Current values are block-local; multi-block expansion needs explicit slot/continuation transport. Invocation-wide protection and cleanup cannot be copied into the caller without a scoped contract. Imported B helper bodies are not available in this representation today. |
| RXAS / lowered target IR | Uses the executable body and already resolved register/attribute operations, supports independent producers, and exposes copies and machine constraints to existing RXAS proofs. | Needs call-frame expansion semantics, fresh labels/metadata, argument/base/global remapping, accessible bodies and growth/allocation control. Assembly-only placement does not benefit runtime semantic IR execution. Cross-module bodies can be imported during compilation or collected at link time. |

RXAS is where the different producers and existing library bodies come together,
including independently authored DSLs. The proposed common boundary is therefore
**producer-independent inlining of RXAS instruction bodies through checked
target IR**. Assembler-level
and IR-based inlining are compatible choices: expand structured instruction/CFG
records, not rendered text or a source-language AST. Bind the caller context,
create fresh private identities and preserve the full call boundary, then use
machine proofs to simplify the correct expansion. Semantic IR remains useful
for earlier language-specific specialization and interpreted consumers, without
becoming a second mandatory body format for ordinary libraries.

A DSL producer should need correct instruction lowering, the ordinary callable
contract and appropriate source metadata to participate. It should not need to
export a cREXX AST, duplicate its implementation in another language or implement
its own general inliner. Source evaluation order and language semantics remain
with the producer; instruction expansion, storage/context legality and machine
cleanup belong to the shared target layer. Existing public instruction and
status-bit contracts remain authoritative for independent producers.

The shared call/callable view must identify the exact executable callee body,
ordered actuals/presence, incoming storage bindings, result and exit contracts,
context requirements, module dependencies and provenance. The target service
owns bounded CFG cloning, register/label/metadata mapping, return/continuation
reconstruction and atomic publication. Default behavior for an unresolved or
unproved boundary is the existing call. Receiver identity is already resolved
into operands here, avoiding later rediscovery through an enclosing source AST.
Legality, body availability, growth policy and profitability remain separate
decisions. Precise interfaces, implementation language and packaging need their
own approval; the present native queues and optional L target records do not
yet implement this module-level service.

For multi-block expansion, split the caller at the call, clone private storage
and labels, preserve the argument entry map and optional presence, and join
returns at an explicit continuation. Recompute owner-bound analyses after
publication. Source-step and TRACE register references need the same checked
remapping as executable operands. Preserve the call's source relation and the
body's contributing origins; ordinary composite provenance alone must not be
assumed to define an inline stack. Unsupported scope/protection boundaries
remain calls until their precise expansion is implemented and qualified.

MLIR's [generic inliner with explicit interfaces](https://mlir.llvm.org/docs/Tutorials/Toy/Ch-4/#inlining)
is a useful precedent for separating the cloning engine from the legality of
the represented call, not a reason to require high-level IR or adopt MLIR.

### Bodies, modules and delivery

Most existing shared B libraries are built by native B and deliver executable
bytecode plus optional native AST inline templates. They do not deliver Level L
semantic IR. Using the actual instruction body avoids making a new B/G-to-L
exporter or full B self-hosting a prerequisite to optimizing their calls. It
also avoids a second, independently supplied inline implementation of each BIF.
`META_INLINE` remains opaque compiler transport rather than machine proof input.
A hash can bind artifact identities; it does not prove semantic equivalence
between independently supplied implementations.

An assembler that selects and expands calls itself needs retained procedure
bodies or another body source for forward calls. Compiler-driven expansion can
instead supply an already expanded caller to the existing procedure-at-a-time
assembler. Cross-module bodies can be imported during compilation or collected
when the linker selects modules. A separate pre-link stage is not a prerequisite.
Assembled bytecode can be admitted into the same instruction representation under
the canonical ISA without reparsing RXAS text. Native RXPA bodies and unresolved
or dynamic callees remain opaque; expanding a bytecode caller can still retain
such inner calls when their boundaries are represented correctly.

Cross-module expansion must retain original global bindings, initializer and
provider dependencies, and source identity. A callee's `gN` is not the caller's
`gN`; copying its integer operand is not a global-binding map. Existing loader
and linker owners must supply or verify those relationships. Do not weaken
Classic callers' source-level prohibition on accessing B/G globals.

The future B-written assembler/linker and the current native tools should
consume an explicit shared target contract. Select one long-term expansion
owner and a deliberate migration, rather than maintaining separate general
inliners for each source language. Broader semantic IR inlining can be added
for an independent interpreted-consumer need; its missing call and scope
interfaces are not prerequisites for this common target-level design.

### Compiler-driven expansion and link-time optimization

**Unresolved design work.** The proposals below do not commission an expansion
service, optimizer refactor, phase/default switch or new metadata/API contract.
The separately approved native seed repairs preserve the present AST framework.

The representation and algorithm owner are separate from the phase that requests
expansion. The proposed reusable pair consists of two independent services:

- **Target expansion:** a bound caller/callee contract and instruction bodies
  produce a correct conservative expanded target graph with fresh private
  identities, glue, dependencies and observations.
- **Target optimization:** a target graph, canonical effects and checked facts
  produce a validated simplified graph. Post-inlining cleanup is a supported
  profile, while ordinary generated code can use the service without expansion.

Compiler, assembler and linker adapters can orchestrate the same pair together
or independently. Shared instruction/analysis owners remain below these drivers;
neither service depends on a source frontend. Exact package boundaries, adapters,
analysis ownership and invocation policy remain to be designed and approved.
Neither is the current native AST template mechanism: today's `META_INLINE`
payload contains compiler IR, not a ready-to-splice RXAS instruction body.

| Driver | Proposed operation | Main tradeoff |
|---|---|---|
| Compiler / target emitter | Acquire a local or imported executable body, bind the call, allocate fresh private identities, and insert the body with conservative call-boundary glue into the caller's target records. Emit ordinary RXAS and let the assembler optimize the expanded procedure. | Preserves the existing compile/assemble workflow and exposes caller constants before RXAS cleanup. Needs a canonical imported-body reader and dependency/source remapping. A compiler's signature projection alone does not supply an instruction body. |
| Linker | Resolve the selected module set and stable targets, import chosen bodies into callers through the same service, then run the shared machine optimizer on changed procedures before writing the image. | Sees the actual selected bytecode providers and works for producers that emitted ordinary calls. Adds optimization cost and instruction/analysis adapters to a linker that currently only selects/remaps; module-state and source boundaries still require explicit treatment. |

For the first proposed feasibility increment, prefer compiler-driven conservative
expansion and existing RXAS cleanup, including one real imported helper. Correct
expanded RXAS must execute with assembler optimization disabled; the optimizer
must not be required to repair an invalid expansion. Expand instruction records
through the shared target service rather than teaching each frontend how to
concatenate assembly strings. This can preserve the current streaming assembler
and avoid a new mandatory link-time optimization stage.

An imported expansion requires a stable target/body binding and ordinary build
freshness. It must not assume that an unresolved, overrideable or dynamically
selected provider is the body imported earlier. Retain needed module/global,
initializer and provider dependencies even after the original call disappears.
Already optimized bodies can still be expanded, but prior lowering may have
discarded opportunities; no general recovery of higher-level information is
promised.

A later linker driver should invoke the same expansion and machine-proof owners,
not duplicate assembler optimization in linker-specific rewrites. Interleave
expansion and cleanup under explicit recursion, code-growth and work limits;
do not recursively inline everything or iterate without a bound. Final body
placement, addresses, relocations, graph indexes and observation metadata must be
rebuilt after transformation. Link-time invocation can be integrated into the
ordinary link command without an extra user-visible pre-link operation.

Other toolchains demonstrate both body-delivery strategies. GCC documents
[header-visible definitions for compile-time inlining](https://gcc.gnu.org/onlinedocs/gcc/Inline.html).
Rust libraries carry [optional encoded MIR alongside compiled code and metadata](https://rustc-dev-guide.rust-lang.org/backend/libs-and-metadata.html),
and its [inline guidance](https://std-dev-guide.rust-lang.org/policy/inline.html)
describes making annotated bodies available to referencing codegen units.
These are precedents for exposing a dependency body before final linking,
not recommendations to import source ASTs into this design.

At link time, [LLVM LTO](https://llvm.org/docs/LinkTimeOptimization.html) lets the
linker resolve symbols and invoke the optimizer/code generator over bitcode;
[ThinLTO](https://clang.llvm.org/docs/ThinLTO.html) uses a combined summary index
and imports selected bodies into backend optimization. Microsoft's
[/LTCG](https://learn.microsoft.com/en-us/cpp/build/reference/ltcg-link-time-code-generation?view=msvc-170)
likewise has the linker invoke compiler optimization, including cross-module
inlining. The reusable optimizer need not be implemented as part of symbol
resolution itself. cREXX's executable virtual instructions offer a candidate
common representation; they do not make the missing expansion contracts automatic.

### Re-optimization and post-inlining performance: unresolved

An optimizer that reaches a fixed point on one unchanged input has no further
rewrites under that same model, but a bounded practical pass pipeline need not
be idempotent. More importantly, independently optimized caller and callee
bodies do not imply that their expansion is optimized. Binding an actual value,
joining control flow and adding call-boundary glue create new facts and uses.
Constant/presence propagation can remove callee branches, and a constant return
can simplify code outside the inserted region. Correctness remains independent
of whether cleanup is enabled.

Previously simplified bodies may reduce copied input size and repeated local
rewrites across consumers. This is an expected algorithmic opportunity, not a
bound on optimizer elapsed time or a guarantee of equivalent final code versus
expanding before optimization. Graph construction and alias/value/lifetime
analysis may still scan the enlarged caller. Inlining increases register/block
demand and can encounter current RXAS semantic-analysis scale bounds. Earlier
lowering, heuristic choices and phase ordering can also change later opportunities.

The proposed post-inlining profile starts with argument/result/context glue
cleanup, constant/presence propagation and branch simplification, then propagates
changes through dependent uses and control. Rebuild or correctly update required
analyses; do not reuse facts merely because their source fragment was previously
optimized. The first correctness baseline may analyze the entire changed caller.
Incremental worklists, preserved analyses and summary caches need their own
invalidation/version/binding contracts. Reconsider storage reuse after cleanup;
retain actual ownership, signal and observation obligations in every rewrite.

Open decisions include pass ordering, affected-region versus whole-caller
analysis, interleaving expansion/cleanup, termination and work/growth budgets,
body/summary freshness and the cost of driver adapters. Compare optimizer cost,
peak resources and generated-program execution separately on representative
local/imported/DSL cases before selecting a default. No benchmark campaign or
production performance verdict is commissioned by recording this proposal.

### Tactical repairs and strategic follow-up

`B-SEED-ALIAS` was a register-interference defect in native indexed-receiver
emission, independent of AST inlining. Its repair reserves live receiver and
multidimensional link storage before descendant temporaries and call windows.
`B-SEED-INLINE-RECEIVER` was an AST binding defect: its repair follows explicit
caller callable provenance through lexical scopes before using a generated
callee receiver. `B-SEED-CLASSIC-CATCHALL` was an independent signal-tag emission
omission; its repair includes both admitted Classic tags in the balanced
catch-all list. Isolated value, effect, origin/cleanup and RXAS regressions
retain the supported shapes. Their broader baseline qualification remains in
the authoritative compiler plan; the maintained C/L consumers remain intact.

`B-SEED-CALL-WINDOW` covers two ordinary caller contracts independently of
inlining. A repeated actual used by value and once by EXPOSE carries caller
storage through the exposed occurrence's swap/restore path. Marshal shared
sources once, then snapshot value occurrences from their primary call slots
and establish each snapshot's argument status. Copying before the primary
swap is insufficient when a value occurrence already occupies its own slot.
Only duplicate-bearing counted calls materialize the final preparation before
those snapshots; ordinary counted and fixed calls retain their existing fused
paths. Interface method/factory selection writes an owned result register
outside the live argc/argument window, even when an enclosing inline argument
would otherwise propagate its destination. The selector cell becomes the call
result; no separate selector scratch cell or ABI change is needed. The
authoritative plan retains affected and broader baseline qualification.

`B-SEED-OBJECT-ACTUAL` repairs the supported local-procedure binding for a
read-only object formal receiving a computed object. **Implementation: done;
qualification: todo.** The alias shortcut is valid only for an aliasable actual;
a factory or function result instead uses the existing typed assignment into
inline-owned formal storage. Evaluate the expression once before the cloned
body, retain the value through its last use and release it with the inline
scope. Direct variable aliases and `ARG EXPOSE` lvalue requirements stay intact.
The selector/result remains disjoint from its live argc/argument window.
Closure requires the existing interface fixture's values, factory/method
observation order, exactly-once count and short-circuit effects in opt/noopt,
plus structural rejection of surviving bare or namespace-qualified consumer
calls. Matcher controls must reject missing snapshots, wrong counted targets
and both residual-call spellings. Full ordinary baseline and the agreed bounded
memory/measurement qualification remain open; this is no speed claim.

The strategic repair is to expand already bound receiver, value/storage,
call-context and exit identities at the common target boundary, reducing repeated
reconstruction from source-tree position. That direction complements rather
than replaces the immediate seed repairs. The AST choice was reasonable for a
compiler whose available typed representation was the AST. The common RXAS
representation and Level L target tooling now support a more reusable direction,
once their missing call-scope, module-body and expansion contracts are supplied.

Proposed sequence for approval:

1. Specify the RXAS bound-call/context, lifetime, presence, result/exit, module
   and provenance contracts and the compiler/imported-body acquisition path,
   retaining a driver-neutral interface for later link-time use. Preserve
   current APIs, metadata and supported native shapes while this is designed.
2. Retain the separately approved native seed repairs and their isolated
   regressions while evaluating the replacement design. Those tactical repairs
   are implemented independently; their baseline qualification is not approval
   to prototype or replace the inliner.
3. Prototype compiler-driven checked single-block local instruction-body
   expansion with an independent handwritten/DSL-style producer, then scalar
   defaults, nested calls and multi-return control. Inspect initial and simplified
   records, register demand and source observations before expanding the profile.
4. Prove representative existing imported B helpers through compile-time body
   acquisition, retaining their actual module/global identities and ordinary ABI.
   Assess the incremental value and cost of invoking the same service at link
   time. Do not require another semantic IR export or full B self-hosting first.
5. Extend supported scope/ownership/condition/TRACE boundaries deliberately,
   retain recursion and code-growth limits, then select migration and default
   policy from correctness, resource and code-quality evidence. Research
   feasibility is not a production speed or replacement verdict.

### Receiver scopes in rewritten assignments

A rewritten return assignment keeps its destination in the caller's receiver
scope and its returned attribute reads in the callee's mapped receiver scope.
Attribute-node scopes survive nested clones, and a store selects its owner
from the left-hand storage node. A captured unqualified attribute locator also
retains its authored caller receiver. Distinct objects of the same class do
not share storage. The independent `inline_receiver_argument_owner` and
`inline_receiver_return_target` fixtures cover selected/indexed arguments,
direct/computed returns, exposed scalar writeback and block-local shadowing.

### Implicit scalar initialization dominance

Implicit constant promotion requires the initializer to precede every
substituted value read in one straight-line instruction region. The region
must be the callable body or the instruction region owned by the symbol's
actual lexical scope (`INSTRUCTIONS`, `BLOCK_EXPR` or `DO`). A folded conditional
may retain a plain instruction carrier with parent-owned symbols; an unbroken
chain of `INSTRUCTIONS` to the callable body proves that carrier unconditional.
A live conditional or loop does not supply that certificate. This includes
fresh inline bindings without giving a conditional/loop write to parent storage
an entry certificate. Every value use must remain inside that region
and after the initializer; scope membership and instruction order establish
this proof, not the number of writers alone. The existing factory construction
contract clears its owned receiver before its synthetic fixed attribute resize.
That distinct, unaliased receiver in the same inline scope cannot expose a
private scalar formal. The resize retains its complete construction/lifetime
work without becoming an incoming-edge veto for that scalar initializer.

A direct initializer may follow earlier work only for private local storage
without argument, exposure, global, reference-target or shared inline-alias
identity. This proves dominance when execution reaches a read; it does not
hoist earlier work or move an observable initializer evaluation. Earlier reads
or early returns that observe the default, conditional/zero-trip-loop first
writes and alternate labels/branches/handlers retain runtime storage. Authored
assembler uses the existing canonical exact-form catalogue: unknown forms,
non-fallthrough control, opaque/callback/indirect effects, signal-policy changes
and implicit-register effects cannot establish entry. Failure alone is an
outgoing edge, so an exact receiver guard does not create a new entry after an
initializer. Exact pointer bindings on other storage do not expose a private
scalar; bindings naming the candidate still pin its identity. Explicit data
reads/writes and legal immediate forms remain binding. Captured reference
mutation remains observable and prevents constant
promotion. `implicit_constant_entry` keeps these positive/default/escape
controls together.

One known cost of the lexical scope check appears in
`inline_test_object_return_assign`. A literal crosses two nested inline
factory scopes and retains an extra scalar `SCOPY` at each of the two call
sites. Eliminating these copies would require proving the binding across scopes.
