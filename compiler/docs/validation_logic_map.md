# Walker Cartography & Validation Logic Map

This document maps the validation passes and "magic" logic within `compiler/rxcpbval.c`.

## Execution Pipeline

The `validate_ast` function (in `rxcp_val_orch.c`) orchestrates the following sequence. Passes 5-13 run within a **Fixpoint Iteration Loop** (up to 16 iterations).

### 1. Pre-Loop Setup
1.  **AST Structure Fixup (`ast_structure_fixup_walker`)**:
    *   **AST Restructuring**: Fixes the unfinished flat AST produced by the parser into a logical hierarchy (e.g., hoisting procedures from the flat parser list to become children of the file/namespace and nesting their instruction bodies).
    *   *Note on Exits*: Suppresses the generation of implicit `RETURN` nodes for AST fragments coming from the exit framework to avoid `RETVAL_MISSING` conflicts when grafted into typed procedures.
    *   **Implicit Return Reachability**: A callable receives a compiler-added
        bare `RETURN` only when its body can reach the end. An unconditional
        `DO FOREVER` has no fall-through unless a reachable `LEAVE` exits that
        loop. Conditional exits count; statements after `RETURN` or `ITERATE`
        do not; and an unqualified `LEAVE` in a nested loop belongs to the
        nested loop. This keeps real value-return fall-through diagnostic while
        allowing typed routines that provably never return.

2.  **Source Location Tracking (`source_location_walker`)**:
    *   Sets token boundary pointers and source location metadata bottom-up for accurate error reporting.

3.  **Syntax Validation (`syntax_validation_walker`)**:
    *   Converts `OP_SCONCAT` to `OP_CONCAT` when no physical whitespace exists.
    *   Removes redundant `NOP` instructions.
    *   Validates `ASSEMBLER` mnemonics, operands, and `REPEAT` loops.

4.  **Float/Decimal Conversion (`float2decimal_walker` / `decimal2float_walker`)**: 
    *   Literal type normalization based on `OPTIONS` (Classic vs. Common).

5.  **Library Requirement Check (`needs_rxsysb_walker`)**: 
    *   Flags if the `_rxsysb` system library is needed (for certified exit instructions, `EXIT`, or `IMPLICIT_CMD`).

6.  **Library Injection (`add_rxsysb_walker`)**: 
    *   Injects `IMPORT _rxsysb` into the `PROGRAM_FILE` if needed.

7.  **Import Scanning (`rxcp_scan_imports`)**:
    *   Loads and parses imported files. This is **Idempotent**; once a file is imported, it is marked and subsequent calls return immediately.

--- 
### 2. The Fixpoint Loop (`do...while(context->changed_flags)`)

All walkers within this loop are **Idempotent**. Under debug mode `-d3`, the compiler forces at least 3 iterations and multiple calls per walker to verify this property and ensure AST/Symbol stability.

4.5. **Clear Node Types (`clear_node_types_walker`)**:
    *   Intelligently resets dynamically inferred node types at the start of each validation pass, cleanly erasing stale target types while preserving the types of intrinsic literals and structural blocks.

5.  **Exit Dispatch (`exit_dispatch_walker` - Pass A)**: 
    *   Consults the Bridge for `IMPLICIT_CMD` nodes. 
    *   Performs **Code Injection** if the plugin returns a Rexx string.
    *   Splices injected AST nodes and sets `context->changed_flags |= FLAG_VAL_PLUGIN`.
    *   Structured replacements are valid here, including nested `DO`, `IF`, and nested `INSTRUCTIONS` blocks. Freshly grafted fragments may still be missing final `SCOPE_LOCAL` attachments until the later symbol-structure rebuild.
    *   Replacement code from a registered certified exit is marked as a compiler-owned Level B fragment. Level-B-only lowering such as the certified `PARSE` exit's `parseplan` remains valid when the fragment is revalidated inside a Level G caller; authored Level G `ASSEMBLER` and uncertified replacement code remain rejected.
    *   Debug validation for this step is intentionally deferred until after `structure_symbols_walker` / `build_symbols_walker`, so valid structured exit output is checked only after its local scopes have been materialized.
    *   *Idempotency*: Guarded by `node->exit_obj_reg` to prevent re-processing.

6.  **Implicit Command Transformation (`rewrite_implicit_cmd_walker`)**:
    *   Rewrites non-handled `IMPLICIT_CMD` nodes.
    *   If the child is a `MEMBER_CALL`, `FACTORY_CALL`, or `FUNCTION`, it is promoted to a regular instruction.
    *   Otherwise, it remains on the certified `ADDRESS` path.
    *   Any implicit-address warning policy is owned by the `ADDRESS` certified exit rather than by the generic compiler walker.
    *   *Idempotency*: Mutates the node type, preventing re-execution on the same node.

7.  **Ordinal Assignment (`set_node_ordinals_walker`)**: 
    *   Refreshes execution order metadata (low/high range) for all nodes.
    *   *Idempotency*: Pure recalculation based on current tree state.

8.  **Symbol Harvesting (`build_symbols_walker`)**: 
    *   Constructs the Symbol Table and defines Scopes for the current tree state.
    *   **Block Scoping**: Creates `SCOPE_LOCAL` for simple `DO` groups, `BLOCK_EXPR` nodes, and `IF` branches that use a `DO` block (confinement).
    *   **Exit Fragment Scope Repair**: This is also the pass that creates missing `SCOPE_LOCAL` nodes for `DO`, `BLOCK_EXPR`, and nested `INSTRUCTIONS` introduced by exit fragment grafting.
    *   **Implicit-Main Compatibility State**: Procedure symbols inherit the AST `is_implicit_main` marker here. Later typing/emission use that symbol flag to reinterpret `OP_ARGS` / `OP_ARG_VALUE` as command-line argument access for the compiler-generated `main()` only.
        *   *Intentional Inconsistency*: Single-instruction `IF` branches (e.g., `if cond then x = 1`) execute in the parent scope, whereas `DO` blocks (e.g., `if cond then do; x = 1; end`) create a local scope. This is as designed.
    *   *Idempotency*: Uses existing scopes if already created; `sym_adnd` prevents duplicate symbols.
    *   *Resolution*: Uses **Specialized Resolvers** (`sym_rslv_local`, `sym_rslv_attribute`, `sym_rslv_global`) to prevent "accidental" linkage.
    *   **Symbol Lifecycle**: Every name encountered in the AST is assigned a `Symbol` with an explicit `SymbolStatus` (e.g., `SYM_STATUS_UNRESOLVED`, `SYM_STATUS_LOCAL_DEF`).
    *   **Shadowing Protection**: This replaces the previous "deferred creation" hack. By tracking `UNRESOLVED` vs. `LOCAL` status, the compiler can safely prioritize global resolution in later passes while respecting intentional local definitions.
    *   **Auto-Expose Mechanics**: `NAMESPACE` nodes are now explicitly processed. When a variable is listed in `namespace ... expose X`, the `X` symbol is instantly tagged as `exposed = 1`. Subsequent local uses or `DEFINE` statements (`X = .int`) automatically bind directly to the namespace global, eliminating the need for boilerplate `PROCEDURE EXPOSE X` declarations.

9.  **Function Resolution (`resolve_functions_walker`)**: 
    *   Links function calls to their definitions (including newly injected code).
    *   *Idempotency*: Guarded by `!node->symbolNode`.
    *   *Global Search*: If not found locally, it searches across all PROGRAM_FILE and IMPORTED_FILE roots (`sym_rvfc`).
    *   **Status Transition**: Transitions `SYM_STATUS_UNRESOLVED` symbols to `SYM_STATUS_RESOLVED_GLOBAL` and redirects the AST node to the global symbol if a match is found.

10. **Exposed Symbol Resolution (`exposed_symbols_walker`)**: 
    *   Handles variable exposure across procedure boundaries using `sym_hoist_to_namespace`.
    *   *Idempotency*: Guarded by `symbol->exposed` bit and namespace checks.

11. **Symbol Validation (`validate_symbols`)**: 
    *   Checks for duplicate definitions and semantic symbol errors.
    *   *Idempotency*: Skips symbols whose type is already resolved (`TP_UNKNOWN`).
    *   **Shadowing Matrix**:
        *   *Variables shadowing variables* (e.g. from parent block scopes or globals): **Warning** (`#SHADOWING`).
            *Note*: This warning can be triggered by "forward shadowing" (a local created in a branch before a procedure-level variable is used later). Investigating these warnings is crucial as they may indicate that a variable intended to be global/procedure-wide is actually being isolated in a subscope.
        *   *Variables shadowing functions* (e.g. `pos`, `length`): **Silent** (allowed for developer ergonomics).
        *   *Functions shadowing imported functions*: **Warning**.
        *   *Classes shadowing imported classes*: **Warning**.
        *   *Same-namespace collisions*: Hard Error (`#DUPLICATE_SYMBOL`).
    *   **Disjoint-scope reuse**: When an implicit assignment or a taken-
        constant read creates a binding whose name was used in an earlier
        disjoint local scope, the compiler reports `#NOT_IN_SAME_SCOPE`. The
        program remains valid. An explicit declaration such as `x = .int`
        records deliberate creation of the separate binding and suppresses
        this warning; using an already-visible outer binding does not create a
        disjoint symbol and is also quiet. This is a lexical diagnostic rather
        than a control-flow proof: early returns and mutually exclusive paths
        do not suppress it.

12. **Exit Dispatch (`exit_dispatch_walker` - Pass B)**:
    *   Allows plugins to react to resolved symbols or types.

13. **Type Inference (`set_node_types_walker`)**: 
    *   Propagates types through the tree. Handles first-assignment inference.
    *   **On-Demand Contract Loading**: When a `MEMBER_CALL` receiver already has a resolved `TP_OBJECT` class name (or a `FACTORY_CALL` / `CLASS` references an external contract or qualified callable) that is not yet present in `context->ast`, `ensure_class_imported` / `sym_imfn` loads the contract immediately without waiting for `changed_flags == 0`, and populates the imported contract's member, factory, and formal parameter `Symbol` types in the same pass. Negative `MEMBER_CALL` fallbacks (`DOT-AS-INDEX` and `METHOD_NOT_FOUND`) remain deferred until `!context->changed_flags || context->is_final_pass`.
    *   *Idempotency*: Skips nodes that already have a resolved type. 

13.1 **ToString Rewrite (`tostring_rewrite_walker`)**:
    *   Detects `TP_OBJECT` nodes requiring `TP_STRING` conversion and verifies that the `.tostring()` method exists.
    *   Rewrites the AST to wrap the object expression in a `MEMBER_CALL("tostring")`.
    *   *Idempotency*: Modifies the AST, triggering the `FLAG_VAL_TYPE` loop continuation flag to re-evaluate types for the new structure.

13.2 **Type Safety (`type_safety_walker`)**: 
    *   Verification of type compatibility using the promotion matrix.
    *   **Block Expressions**: `BLOCK_EXPR` derives its value type from enclosed `LEAVE_WITH` nodes. Multiple `LEAVE_WITH` exits must agree exactly on value type and dimensions.
    *   **Block Exit Diagnostics**: `LEAVE_WITH` outside a block expression yields `#NOT_IN_BLOCK_EXPR`; plain `LEAVE` inside a block expression without a loop target yields `#LEAVE_WITH_REQUIRED`.
    *   *Idempotency*: Can run natively inside the fixed loop. Uses an `is_final_pass` flag to suppress type and argument-related errors inside the iterative resolution loop, only firing them during the final pass.

13.3 **Function Call Type Safety (`func_type_safety_walker`)**: 
    *   Validates arguments and reference parameters.

13.4 **Typed Flow Graph (`rxcp_flow_analyze`)**:
    *   Builds procedure-local reachability, liveness, definite-assignment,
        and reaching-definition facts after typed rewriting. An unconditional
        `DO FOREVER` has a body edge but no synthetic normal-exit edge; a real
        `LEAVE` contributes the explicit edge to the instruction after the
        loop. `DO FOREVER WHILE` / `UNTIL` and other conditional or bounded
        loop forms retain their possible normal-exit edge.

14. **Certified Exit Lowering and System Rewrite (`exit_dispatch_walker` / `rewrite_exit_walker`)**: 
    *   Lowers certified exits such as `ADDRESS` through the exit bridge and rewrites `EXIT` into the internal `_exit` call.
    *   If exits are disabled, certified primaries that fell back to `IMPLICIT_CMD` are diagnosed before `_rxsysb` import/hoisting.
    *   Certified exits may inject required runtime imports during `REPLACE`; `PARSE` uses this to add `rxfnsb`.
    *   Attached certified-exit objects are associated back to their registered exit entry before replacement is grafted, preserving the certified-fragment policy on that invocation path.
    *   Inline branch statements lowered from certified exits may be wrapped in synthetic `INSTRUCTIONS` blocks for structural safety; these wrappers can inherit the parent lexical scope so hoisted bindings stay visible after the branch.
    *   *Idempotency*: Exit lowering replaces the original node; `rewrite_exit_walker` mutates `EXIT` into a call.

---
### 3. Post-Loop Finalization

15. **Diagnostic Pruning (`rxcp_collect_and_prune_diagnostics`)**:
    *   Collects all `WARNING` and `ERROR` nodes from the AST and moves them to a detached list in the `Context`.
    *   This ensures the AST remains structurally clean for the emitter, while preserving all reported diagnostic information.

16. **Final Type Inference (`set_node_types_walker`)**:
    *   Restored right before the final `type_safety_walker` invocation, ensuring values and arguments retain their expected state before code generation.

17. **Final Type Safety (`type_safety_walker` / `func_type_safety_walker`)**:
    *   Invoked with `is_final_pass` set to true to emit any remaining type compatibility or argument errors.

18. **Decimal Configuration (`decimal_parameters_walker`)**: 
    *   Sets precision and format parameters per scope.

---
## Scope Hierarchy and Symbol Resolution

The compiler enforces an explicit scope hierarchy (defined in `rxcp_ast_val.c` and `rxcpsymb.c`) to prevent incorrect symbol linkage.

### 1. Scope Types (`ScopeType`)
*   `SCOPE_UNIVERSE`: The root of all compilation (owns global files).
*   `SCOPE_NAMESPACE`: File-level or explicit namespace scope.
*   `SCOPE_CLASS`: Class definition scope (contains attributes and methods).
*   `SCOPE_PROCEDURE`: Procedure, Method, or Factory body.
*   `SCOPE_LOCAL`: Nested blocks (e.g., `INSTRUCTIONS` now; `DO`, `IF` in the future).

### 2. Resolution Rules (Tiered Resolution)
Symbol resolution follows a strict tiered search via `sym_rslv_tiered`:
1.  **Local**: Searches upward from the current scope but stops at the `SCOPE_PROCEDURE` boundary (`sym_rslv_local`).
2.  **Attribute**: If inside a method/factory, jumps to the nearest `SCOPE_CLASS` to find class attributes (`sym_rslv_attribute`).
3.  **Global**: Walks upward through the `SCOPE_NAMESPACE` chain to `SCOPE_UNIVERSE` (`sym_rslv_global`).

### 3. Validation Invariants
The AST/Symbol validator (`rxcp_validate_ast_and_symbols`) asserts these rules in every compiler pass (under `-d2`):
*   `SCOPE_LOCAL` parent must be `SCOPE_PROCEDURE` or `SCOPE_LOCAL`.
*   `SCOPE_PROCEDURE` parent must be `SCOPE_NAMESPACE` or `SCOPE_CLASS`.
*   `SCOPE_CLASS` parent must be `SCOPE_NAMESPACE`.
*   `SCOPE_NAMESPACE` parent must be `SCOPE_UNIVERSE` or `SCOPE_NAMESPACE`.
*   `node->symbolNode->symbol->node == node` (Bi-directional linkage).

## Namespace and Import Behavior

### 1. The `import` Instruction
*   `import` brings an entire **namespace** into the local resolution scope.
*   It does **not** simply include a file; it populates the `importable_function_tree` in the `master_context` with all symbols exposed by that namespace.
*   **Resolution Order**: Local -> Attribute (if in class) -> Current Namespace -> Imported Namespaces.
*   **Qualified Names**: Qualified access (e.g., `Namespace.Function()`) is **NOT supported**. All calls must be direct.

### 2. Exposing Symbols
*   Only symbols explicitly listed in the `expose` clause of a `namespace` instruction are visible to other files.
*   **Syntax**: `namespace name expose sym1 sym2 sym3` (Space-separated, commas are **NOT** used).
*   **Surprises**:
    *   **Variables**: Global variables are eagerly resolved across all imported namespaces. However, they must be explicitly promoted to the namespace scope via an `expose` or `namespace ... expose` clause in the defining file to be visible to importers (due to late hoisting).
    *   **Runtime**: `rxvm` requires all involved `.rxbin` files to be provided on the command line to resolve symbols at runtime.

### 3. Class Imports
*   Classes are imported as **Stubs**. The compiler parses the imported file, extracts the class signature (methods, factories), and injects a stub definition into the `master_context`'s AST.
*   **On-demand import** resolves both explicitly named classes and inferred
    receiver types. A class stub supplies member and formal parameter types
    immediately, including when validation discovers it late.
*   **Shadowing and imported definitions**. `validate_symbol_in_scope` checks
    definitions authored in the consumer for shadowing. Looking up a standalone
    function for a method declared in an imported class can attach unrelated
    inline dependencies after the last type pass. The resulting incomplete
    parameter types conflict with the provider's declarations at link time.
    `inferred_member_import_chain_contract` checks that only the requested
    method is used when its name also identifies a free function.
*   **Import Precedence**: When multiple importable artifacts share the same module stem, the scanner prefers `.rexx` over `.rxas`, and `.rxas` over `.rxbin`. The compiler also skips generated side-products for the module currently being compiled so stale build artifacts cannot shadow the active source file.
*   **Metadata Type Identity**: Imported callable metadata may spell the same
    nominal class as source-qualified `.namespace..class` or internal
    `namespace.class`. Contract checks normalize those spellings and resolve
    them to the loaded class symbol before comparing them. Array shape and
    reference/value form still have to match exactly; unrelated classes remain
    a hard `#TYPE_MISMATCH`. This also prevents a source artifact and its
    matching binary side-product from being reported as inconsistent merely
    because their return-type text uses the two different spellings.
*   **RXPA Signature Validation**: Native `ADDPROC` return and argument metadata
    is parsed as a synthetic Level B declaration before it is grafted into the
    importing AST. Empty components and statement separators are rejected at
    the metadata boundary. Other malformed return/argument declarations are
    classified from the failed synthetic parse and reported at the consumer
    call site as `RXPA_IMPORT_SIGNATURE_INVALID`, with the plugin, routine,
    field, original declaration, and reason retained as structured parameters.

## Business Rule Inventory ("The Magic")

| Behavior | Logic Location | Description |
| :--- | :--- | :--- |
| **Array Length Intrinsics** | `set_node_types_walker` | `arr[]` or `arr[..., void]` is automatically typed as `TP_INTEGER` (returning the array length). |
| **Implicit Main `arg` Compatibility** | `rxcp_val_check.c`, `rxcp_val_sym.c`, `rxcp_val_type.c`, `rxcpemit.c` | Compiler-generated implicit `main()` carries `is_implicit_main`; `arg[]` / `arg[n]` in that routine are redirected onto the hidden VM command-line argv array, while ordinary procedures keep normal vararg semantics. |
| **Implicit IMPORT Injection** | `add_rxsysb_walker` | Automatically adds `import _rxsysb` if a certified system exit, `EXIT`, or `IMPLICIT_CMD` needs it. |
| **ADDRESS Certified Exit Lowering** | `exit_dispatch_walker` | Lowers `ADDRESS` through the certified exit bridge into the `_address(...)` call shape. |
| **EXIT Instruction Rewrite** | `rewrite_exit_walker` | Transforms `EXIT` into a call to the internal `_exit` function. |
| **SCONCAT Normalization** | `syntax_validation_walker` | Converts "space concatenation" tokens to standard concatenation if no physical space exists. |
| **Automatic Type Inference** | `set_node_types_walker` | Variables are typed upon first assignment; subsequent assignments to different types trigger errors. |
| **Type Promotion** | `validate_node_promotion` | Uses a hardcoded `promotion` matrix to determine if one type can be implicitly cast to another. |

## State Coupling (Global Variables & Shared State)

| Global / Shared State | Pass(es) | Access Mode |
| :--- | :--- | :--- |
| `Context *context` | All | Read/Write. Main carrier of compiler state (current scope, current procedure, options). |
| `static const ValueType promotion[9][9]` | `set_node_types_walker`, `type_safety_walker` | Read-only. Defines rules for type compatibility and promotion. |
| `context->need_rxsysb` | `needs_rxsysb_walker`, `add_rxsysb_walker` | `needs` writes 1, `add` reads it to perform injection. |
| `node->value_type` / `node->target_type` | `set_node_types_walker` onwards | `set_node_types` writes; subsequent passes read for validation. |
| `context->current_scope` | Almost All | Managed by walkers to track the active symbol scope. |
| `symbol->is_implicit_main` | `structure_symbols_walker`, `set_node_types_walker`, emitter helpers | Copied from the synthesized procedure node during symbol harvest, then read later to decide whether classic `arg` nodes mean VM command-line argv access or ordinary vararg access. |
