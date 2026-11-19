# cREXX Emitter Architecture

This document describes the architecture and internal logic of the modular code generator for the cREXX compiler (`rxc`), which is split into functional modules.

The current VALUE/LIVE lowering is qualified under
[RECV](../../research/level-l/toolchain/PLAN.md#current-action--receiver-and-argument-semantics).
That action also owns the reviewed, unapproved argument-copy-elimination
candidate. Review recommends deferral; neither that decision nor an ingress
borrowing implementation is selected. Current lowering remains the baseline.

## 1. High-Level Execution Flow

The emission process transforms the validated Abstract Syntax Tree (AST) into cREXX Assembly (`.rxas`). It is initiated by the `emit()` function (in `rxcp_emit_core.c`) and consists of two primary passes using the standard `ast_wlkr` mechanism.

### Pass 1: Register Assignment (`rxcp_emit_reg.c`)
- **Walker**: `register_walker`
- **Direction**: Both `in` (Top-Down) and `out` (Bottom-Up).
- **Purpose**: Assigns virtual registers to AST nodes and symbols.
- **Logic**: 
    - Determines if a node can reuse a symbol's register or needs a temporary one.
    - Implements "don't assign" optimization (`DONT_ASSIGN_REGISTER`) to avoid redundant copy instructions for constant-to-variable assignments.
    - Handles register pressure by interacting with the `scope` (via `get_regs`).

### Pass 2: Code Emission (Modular Walkers)
- **Walker**: `emit_walker` (Orchestrated by `rxcp_emit_core.c`, implemented across `rxcp_emit_*.c`).
- **Direction**: Both `in` (Top-Down) and `out` (Bottom-Up).
- **Purpose**: Generates assembly text fragments.
- **Logic**:
    - **Top-Down (`in`)**: Used for block-level initialization (e.g., `INSTRUCTIONS` node triggers `add_scope_initiators` in `rxcp_emit_proc.c`).
    - **Bottom-Up (`out`)**: Each node type generates its corresponding assembly by concatenating fragments from its children and adding its own instructions.
    - **Finalization**: The root node (`REXX_UNIVERSE`) calls `print_output()` during its `out` phase. Finalization flattens the fragment chain, applies compiler-owned exact-template combinations, and writes the resulting assembly to the output file.

## 2. State Map

The emitter avoids most global variables by storing state directly in the `ASTNode` structure or passing it via the `walker_payload`.

| State Element | Location | Purpose |
| :--- | :--- | :--- |
| `emit_promotion` | Static Global | 9x9 matrix mapping `(ValueType, TargetType)` to conversion opcodes (e.g., `itof`, `stod`). |
| `node->output` | `ASTNode` | Primary linked list of `OutputFragment` for the node's code. |
| `node->cleanup` | `ASTNode` | Fragments for register unlinking or cleanup after an expression. |
| `node->loop...` | `ASTNode` | Specialized fragments for loops: `loopstartchecks`, `loopinc`, `loopendchecks`. |
| `node->register_num` | `ASTNode` | The assigned register index. |
| `node->register_type` | `ASTNode` | The register type prefix (`i`, `s`, `f`, `d`, `a`, `o`, `b`). |
| `node->deferred_register_mark` | `ASTNode` | The deferred-register boundary captured before a statement's descendants are allocated. |
| `payload->file` | `walker_payload` | The output `FILE` pointer. |
| `payload->globals` | `walker_payload` | Counter for global variables. |
| `symbol->constant_alias` | `Symbol` | Reference-counted payload and compiler-private RXAS name for an explicit named binary constant. Exact propagated uses borrow this one value. |

### Named binary constants

Explicit named `.binary` constants are captured during language constant
propagation. The owning `ConstantAlias` holds one payload; exact-type AST uses
borrow it rather than allocating a copy per use. Cloned symbols retain the same
reference-counted alias. Converted uses receive ordinary private folded values.

During operand formatting, a surviving exact use marks the alias live and emits
the compiler-private `§rxc.const.<ordinal>.<name>` identifier. `PROGRAM_FILE`
then writes each live alias once, immediately after `.globals`, before any
function body. Repeated emission resets the live/emitted state first. Constant
metadata records the short alias name rather than duplicating the payload.
RXAS resolves every alias operand directly to the assembler's deduplicated
binary constant-pool entry; no runtime register, initialization instruction, or
table copy is introduced.

### Implicit constant initialization

Implicit constant promotion in `implicit_constant_entry_initializer()` requires
the defining store to be a proven callable-entry initializer. Later stores in
lowered SELECT/block expressions and cloned by-value argument bindings remain
runtime work when that bounded proof does not apply. Their values and authored
control flow must be preserved; a source literal alone does not establish a
procedure-wide constant. Further path-sensitive folding belongs to compiler
dataflow optimization, independently of capture-register lifetime/recycling.

## 3. Logic Categorization (Modular Structure)

### Core & Marshalling (`rxcp_emit_core.c`)
- **Functionality**: Linked list management for `OutputFragment`, file I/O, and the `emit_promotion` matrix.
- **Key Functions**: `output_concat`, `output_append_text`, `print_output`, `emit`.

### Expressions & Operators (`rxcp_emit_expr.c`)
- **Functionality**: Handling binary/unary operators, constants, and function calls. 
- **Complexity**: High. Significant code handles combinations of constant vs. register operands.
- **Optimization**: Implements "don't assign" register optimization to reduce assembly `copy` instructions.
- **Expression Blocks**: `BLOCK_EXPR` emits its enclosed statement block and then yields the register allocated for the block result.
- **Key Functions**: `type_promotion`, `format_constant`, `type_to_prefix`.

### Control Flow (`rxcp_emit_flow.c`)
- **Functionality**: Generating branch logic and labels for `IF`, `DO`, `LOOP`, `LEAVE`, `LEAVE_WITH`, `ITERATE`, and `SELECT`.
- **Labeling**: Uses `node->node_number` combined with suffixes (e.g., `l123dostart`, `l123iffalse`).
- **Block Exit Convention**: `LEAVE_WITH` copies its expression result into the parent `BLOCK_EXPR` register and branches to `l%dbexprend`.
- **Crossed cleanup**: `flow_emit_crossed_cleanups` copies cleanup for exited
  lexical scopes, counted loops and already-live `IF` conditions before a
  structured branch. An `IF` condition stays live through its THEN/ELSE body;
  `ITERATE`, `LEAVE`, `LEAVE_WITH` and frame branches must detach its temporary
  links when they bypass the normal IF end. The ancestor walk tracks the crossed
  child so an exit during condition evaluation does not release an unfinished
  condition. The target is excluded: ITERATE keeps its loop active, while LEAVE
  and LEAVE_WITH reach the target's normal cleanup. Exit paths copy fragments
  rather than consuming the fall-through chain. This permits ordinary register
  reuse and scalar-accessor inlining without leaving a destination register
  linked to a previous condition's object attribute.
  A BLOCK_EXPR with a return crossing an IF body reserves its result before
  allocating the condition subtree, as for crossed loop cleanup. This keeps
  return storage distinct from linked condition/helper registers and preserves
  inlining. Direct final packed-load returns retain their result donation.
  `iterate_condition_cleanup` covers all four RXC/RXAS opt/noopt combinations;
  `frame_control_ast` checks nested branch paths, cleanup ownership and target
  preservation. The imported-guard return case is covered by
  `inline_receiver_detached_guard_opt`. Repair `a415090dc` closed AC-01–05:
  15 focused Debug checks, all four baseline/repair optimizer combinations,
  the engineering modal-loop controls and the 1,837-case compiler sweep
  (seven reviewed goldens replayed separately) provided the local boundary.
  That published repair does not imply new Windows or sanitizer qualification.

### Procedures & Program Structure (`rxcp_emit_proc.c`)
- **Functionality**: Logic for `PROCEDURE`, `PROGRAM_FILE`, and `REXX_UNIVERSE`.
- **Key Functions**: `add_scope_initiators`.
- Factory entry clears its new receiver before allocating attributes; returned
  storage may still contain a prior invocation's value. Inline expansion keeps
  the same clear after actual-argument capture. Its synthetic receiver reset
  remains part of executable and serialized costs, while the tiny-helper body
  classification excludes that implicit ABI setup. Ordinary authored clears
  and the strict profitability checks for larger helpers keep their full cost.

### Metadata & Symbols (`rxcp_emit_meta.c`)
- **Functionality**: Emitting `.meta` directives and symbol-related metadata.
- **Key Functions**: `meta_set_symbol`, `add_global_variable_metadata`, `meta_narg`.

### Compiler-owned large instructions (`rxcp_emit_super.c`)

- **Functionality**: Combines exact generated templates whose intermediate
  registers, aliases, cleanup, or overwritten side effects are known to be
  compiler-owned. These are the NR-09 Class 2 transformations that RXAS cannot
  safely infer from arbitrary authored assembly.
- **Boundary**: This pass runs only over rxc's completed output. Source-step
  directives and labels are hard barriers. Metadata and trace directives may
  remain between component instructions only where the combiner preserves
  their ordering and retargets a trace reference when the removed temporary
  instruction was its subject.
- **Typed-input rule**: A combination is selected from the actual parsed
  emitted mnemonic and operands, not from an AST node's declared type,
  provenance, target history, or expected lowering. For example, alias cleanup
  fusion requires an emitted `icopy`; integer provenance is not proof that the
  completed output contains an integer copy. This boundary prevents string
  conversion paths such as C2d/X2d from being rewritten as integer operations.
- **Preference**: Emit a large instruction directly in the owning AST-node
  path only when that node owns the complete semantic unit and the exact
  emitted operation type is already fixed. Alias/copy/cleanup combinations
  remain in the final typed-instruction combiner. The combiner is also the
  bounded fallback for generated templates that span emitter fragments or
  adjacent AST nodes.
- **Non-goal**: This is not a general assembly peephole. Effect-clean Class 1
  sequences remain RXAS-owned backstops, so authored assembly receives the
  same safe optimization without relying on compiler provenance.
- **Key Function**: `rxcp_combine_superinstructions`.

## 4. Register Allocation (`rxcp_emit_reg.c`)

The register allocation logic is isolated in `rxcp_emit_reg.c`. It performs the first pass over the AST to ensure every node that requires a virtual register has one assigned before code emission begins.

Cloned by-value formals own local capture storage even when the generated
inline block shares its parent's register namespace. Scalar captures with no
reference target, exposure, shared alias or use escaping that block through a
surviving call/assembler operation use the ordinary recyclable pool. They are
released at that block's allocation boundary; a live block-expression result
remains reserved for its enclosing expression. Aggregate and unproved escape
lifetimes retain their existing storage. This changes allocation only: constant
promotion, runtime clearing, reference expiry and cleanup ordering are separate.

`typed_attribute_access_prefix()` is shared by emission and register planning.
Ordinary positive scalar class slots use typed component GET/SET operations;
reads have detached result storage and need no linked-field scratch, and direct
stores need no destination locator register. Root/flag views, explicit storage
consumers, other payload types and indexed arrays retain their existing paths.
An exact detached typed GET at a direct final inline return uses the existing
scalar-producer donation hook to become its expression block's result. The
hook preserves assignment-target precedence and refuses preassigned results,
conversions, early/nested exits and crossed cleanup. It removes only the
redundant component transfer, not an argument snapshot or return COPY.
When the existing assignment winner is an owned generated VALUE capture, the
GET writes that reserved capture directly; the subsequent formal binding and
its existing transport remain unchanged. Other generic result-slot and formal
copies are current emitted cost, not permission to weaken VALUE capture or a
claim that every such instruction is semantically necessary. General argument
copy elision remains deferred under RECV.
An exact scalar literal SET can encode its source directly, without a literal
register or its separate TRACE `L` event. Source spans and the surrounding
value/assignment events remain; this is an accepted TRACE presentation
difference from the former LOAD-plus-store sequence.
The exact boundary is owned by
[attribute access](attribute_access_keyhole_approach.md).

Variable-size binary reads use `BCHECKRANGE source,offset,length` followed by
`BSLICE result,source,offset,length`. The strict check precedes destination
writes; the owned slice is safe when result and source share a register.
Resizing the destination before a target-sized copy is invalid for self-slices
and changes handler-visible prior state on a range fault. Constant span sources
are materialized for these register-only instructions; fixed-width accesses
retain their literal-source forms. Evaluation, conversions and cleanup remain
in source order. Instruction-level signal resumption remains the VM's duty.

## 4.1 Argument Copy Semantics

The VM calling convention is register-by-reference for all procedure calls. User-visible pass-by-value is therefore implemented by the compiler and emitter, not by the VM itself.

Current rules:

- Implicit METHOD receivers and `ARG expose ...` formals use live selected caller storage. Explicit references/native handles retain their declared sharing semantics.
- Indexed METHOD receivers, including class-array elements, use the same captured-locator materializer as EXPOSE. Converted selectors execute once before user actuals; the captured storage reference binds the inline receiver through scoped LINKREF/UNLINK. Scoped value formals do not justify copying that selected receiver. Direct symbols and object slots retain their alias/link paths; evaluated owned receiver results and explicit dereferences retain their existing capture/binding semantics.
- Plain VALUE actuals retain independent evaluated values before later actuals or callee effects can change the source. Fresh owned results may already supply that capture.
- `mark_const_args()` in [`compiler/rxcp_opt.c`](../rxcp_opt.c) supplies the `is_const_arg` effect hint. It does not authorize borrowing caller storage or sharing ingress under the current lowering.
- Plain VALUE formals use private local storage even when read-only. The `ARG` emitter in [`compiler/rxcpemit.c`](../rxcpemit.c) retains COPY/SWAP ingress; the existing scalar overwrite-before-first-read proof may omit an unused ingress copy.
- Status partitions are centralized in [`binutils/include/rxflags.h`](../../binutils/include/rxflags.h). `REGTP_VAL` is `0x00000100`, and `REGTP_NOTSYM` is `0x00000200`; the low byte is VM-private, while the remainder of that former compiler byte is a separate protected language band. Compiler call setup must preserve it.
- For large values (strings, arrays, objects, binaries), an owned caller capture carries `REGTP_NOTSYM`. The callee can swap that private value into its formal instead of cloning it again; other ingress is copied defensively.
- Small VALUE formals use typed copies unless the existing overwrite-before-read proof discharges the ingress value. Read-only classification alone does not remove this work.

This is semantic copy elision, not a change in language semantics. Any optimisation is valid only if the caller still observes pass-by-value behaviour.

## 4.2 Direct Call Lowering

The emitter has two direct-bytecode call paths with the same callee-visible
contract:

- a locally defined bytecode procedure, method, factory, or match with one to
  four actuals may use `CALL1` through `CALL4`, naming each actual register
  explicitly;
- the existing two-operand `CALL` remains the zero-argument form; and
- imported/native, dynamic/interface-selected, higher-arity, and unsupported
  repeated-status sites retain the counted contiguous-window path.

The fixed forms capture the named caller value pointers before frame
activation and bind them as the ordinary callee `a1...aN` registers. Procedure
code therefore cannot determine which call form entered it and must continue
to rely only on the established argument-register and status contract.
`REGTP_VAL` and `REGTP_NOTSYM` setup remains required and is emitted as
standalone `SETTP` work for fixed calls. If repeated actuals share one physical
register but need independent per-formal status, the emitter falls back to the
counted path and its snapshots. Fixed calls do not change NR-06 register
affinity, frame allocation/recycling, pass-by-value isolation, `.ref`, optional
argument, signal, or return semantics.

VALUE argument slots are reserved before evaluating descendants and remain
disjoint from caller-visible symbols. Each converted actual is captured before
the next actual executes. LIVE actuals retain their once-selected storage,
using existing balanced LINK/UNLINK where a physical call slot needs it.

Call results must remain outside a counted window that carries LIVE actuals
until its borrowed slots are unlinked: RETURN assigns before that cleanup.
`call_result_needs_private_register()` shares the emitter's existing fixed-call
and direct-operation decisions with register planning. After resolving deferred
actual bindings, the allocator reserves the result before releasing the window,
including when Boolean, assignment or default-result placement was deferred.
Dynamic dispatch retains its private selection/result cell. Fixed calls and
all-VALUE counted calls keep their existing safe late-placement opportunities.
`deferred_live_call` checks both executing Boolean paths and retained receiver
contents against an independently authored counted-call target.

The serialized forms require RXBIN 007 feature bit
`RXBIN007_FEATURE_FIXED_CALLS`. RXAS/RXLINK derive that bit from the emitted
instruction stream, and readers reject a fixed-call opcode without it. See
`docs/ai-context/RXAS_ASSEMBLER.md`,
`docs/ai-context/RXBIN_007_SEMANTIC_GRAPH.md`, and
`docs/ai-context/RXVM_INTERPRETER.md` for the assembler, format, and runtime
contracts.

## 4.3 Nested Deferred-Register Lifetimes

Indexed and property reads can leave registers linked until the owning
statement emits its cleanup. A nested statement must therefore not return an
enclosing condition's or assignment target's deferred registers to the free
pool. The register walker records the current deferred-register boundary on
entry to every statement and, on exit, releases only registers added after
that boundary. The enclosing statement retains its prefix until its own exit.

This is an ownership rule, not a register-pressure preference. Reusing an
enclosing linked register can make an ordinary local assignment or call result
write through the link and corrupt attribute storage before `unlink` runs.
`deferred_register_outer_if_lifetime` covers direct outer-`IF`, typed-loop, and
loop-plus-`IF` shapes in both no-opt and optimized modes.

## 4.4 Block Signal Handler Priority

**SIGPRI vision:** block handlers select the first matching source clause.
A trailing catch-all is a fallback; its expanded tags must not overwrite an
earlier named handler or its bound signal object. RXAS signal instructions,
signal identities and payload/origin transport stay unchanged.

`SIGNAL_BLOCK` previously emitted a second registration for a named tag also
present in a later catch-all, replacing the specific branch. Save each canonical
tag once, register only its first source claimant, and restore that same unique
sequence on ordinary completion, handler entry and RETURN/LEAVE unwinding.
The shared name collector must deduplicate for control-flow unwinding as well.

- **SIGPRI-AC01 — done:** one minimal Level G fixture selects a named
  `TASK_FAILURE` handler and the catch-all for another condition, retaining both
  bound names/codes and exact message payloads. Existing Level B signal controls
  retain their behavior; one product VM is sufficient because RXVM is unchanged.
- **SIGPRI-AC02 — done:** representative RXAS saves/registers each tag once;
  early return and loop leave restore the enclosing handler correctly.
- **SIGPRI-AC03 — done:** the unchanged mixed HTTP cleanup handlers complete
  failed-child scope/pool cleanup and relay the original `TASK_FAILURE`.

Steps: **SIGPRI-STEP01 — done:** establish source priority and restoration
contract before the emitter change. **SIGPRI-STEP02 — done:** bounded emitter
repair and permanent regression. **SIGPRI-STEP03 — done:** independent source
and RXAS review, focused fixture/existing signal controls and HTTP replay;
the final ordinary baseline remains a separate agreed gate.

## 5. Risk Registry

| Risk | Description | Mitigation |
| :--- | :--- | :--- |
| **Structural Interference** | `WARNING` or `ERROR` nodes attached to expressions would break child-count assumptions in the Emitter. | Resolved: `rxcp_collect_and_prune_diagnostics` removes all diagnostic nodes from the AST before emission. |
| **Memory Leak** | `f_output` only frees a single fragment node, failing to traverse the `after` chain. | Update `f_output` to recursively free or iterate the chain. |
| **Validator Coupling** | Emitter depends on `target_type` and other fields being correctly set by the Validator. | Add assertions or validation checks in Emitter "in" passes. |
| **Manual Formatting** | Hardcoded `mprintf` strings for assembly templates are brittle. | Resolved: Potential bridge collisions avoided by renaming interpreter symbols to `rxvm_mprintf`. |
| **Label Collisions** | Relies on `node_number` and suffix conventions. | Formalize label generation into a dedicated utility. |
| **Duplication** | Operator emission is duplicated for constant vs. register cases. | Refactor into a unified `emit_op(op, target, left, right)` helper. |
| **Register Assignment Pressure** | Discarded standalone-call results and temporary member-call receivers are explicitly recycled and regression-capped by `rxc_call_statement_register_reuse`; broader inlining and future callable-lifetime attribute locals still need a clearer register lifetime model than per-node temporaries alone. | TODO: reserve long-lived locals explicitly, keep call-frame temporaries from clobbering them, and add diagnostics explaining remaining register growth. |
| **Typed Emission Drift** | AST provenance or an expected target type can differ from the operation actually emitted after conversion. | Match large-instruction templates only against the final parsed typed mnemonic/operands; require direct AST emission sites to own and fix the complete operation. |

## 6. AST Assumptions
The Emitter operates on a "clean" AST. Following the validation finalization phase, the tree is guaranteed to have:
*   All symbols resolved to their final definitions (no `UNRESOLVED` symbols remain).
*   All diagnostic nodes (`WARNING`, `ERROR`) removed and stashed in the `Context`.
*   All high-level system instructions (like `ADDRESS` or `EXIT`) rewritten to internal calls.
