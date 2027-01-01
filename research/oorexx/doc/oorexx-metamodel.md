# Level O (`ooRexx`) Dynamic Metamodel, Garbage Collector & Unified Compiler Architecture

This document details the pure-Rexx internal runtime representation (`OoRef`, `OoHeap`, `OoBehaviour`), cycle-safe garbage collection, `.Class` bootstrap, C3/ooRexx mixin MRO, 2-way Polymorphic Inline Caches (PICs), per-defining-class Object Variable Pools (OVPs), and unified `llograph` -> `lloemit` / `llodynamic` execution pipeline.

All components described here are authored 100% in pure Rexx (`options levelb` compiled with `rxc-b -x --no-exe-import`), emitting **zero `refmake` (`MKREF`) instructions** across all runtime and standard-library modules (`_env`, `_heap`, and `_behav` live as direct module-global singletons without `RXVM_FRAME_REFERENCE_DIRTY` frame walks), keeping Level O free of C/RXPA shims while sustaining linear scaling ($\alpha \le 1.15$) on `rxbvm`, `rxtvm` (`--no-jit` & `--jit`), `rxlean`, and `rxforge -O2`.

---

## 1. Hybrid Value Representation (`OoRef`)

In ooRexx, everything — including strings, numbers, booleans, `.nil`, classes, methods, and collections — is an object capable of receiving `~` messages and participating in `.IdentityTable`. Allocating a heap object for every intermediate string slice or loop counter would create severe allocation churn in pure Rexx.

Level O solves this with a **hybrid unboxed/arena value descriptor** (`OoRef`):

```text
+-----------------------------------------------------------------------+
| OoRef                                                                 |
|   slot     : .int     -- 0 = unboxed .String/number | > 0 = OoHeap ID |
|   behav_id : .int     -- active OoBehaviour ID (BEHAV_STRING if 0)    |
|   id_hash  : .int     -- monotonic object identity token (lazy if 0)  |
|   flags    : .int     -- assigned / nil / numeric-hint status bits    |
|   scalar   : .string  -- UTF-8 payload when slot == 0 ('' if slot > 0)|
+-----------------------------------------------------------------------+
```

### 1.1 Zero-Heap Scalar Fast Path (`slot == 0`)
- Every ordinary `.String` (including integer and decimal numbers, `.true` `'1'`, and `.false` `'0'`) is represented with **`slot == 0`**, **`behav_id == BEHAV_STRING`**, and its UTF-8 text stored directly in `scalar` (backed by RXVM's copy-on-write string/decimal register machinery).
- Arithmetic loops (`i = i + 1`), string concatenation (`s || t`), substring extraction (`s~substr(2, 4)`), and BIF calls allocate **zero `OoHeap` slots** and put **zero pressure** on the mark-sweep collector.
- **Unassigned sentinel:** An unassigned variable slot carries `flags == FLAG_UNASSIGNED` (`slot == 0`), distinguishing dropped/uninitialized variables (`VAR('X') == 0`, `NOVALUE` eligible) from the empty string `''` and from `.nil` (`SLOT_NIL > 0`).

### 1.2 Monotonic `id_hash` Across Both Paths
- Every `slot > 0` object receives a strictly increasing positive 64-bit `id_hash = (next_id_hash += 1)` upon allocation in `OoHeap`. Because `OoHeap` slots are indexed integers and `id_hash` is immutable for the object's lifetime, `.IdentityTable` hashes and `obj~identityHash` remain permanently stable across GC sweeps and slot reuse.
- For `slot == 0` unboxed `.String` values:
  - Strict equality `a == b` compares character-exact `.String` contents (matching ooRexx `.String` `==` semantics, where `'abc' == 'abc'` is `.true`).
  - When `s~identityHash` or `.IdentityTable` observes an unboxed string's object identity, `id_hash` is assigned monotonically from `next_id_hash` and preserved across `OoRef` variable copies, while singleton `.String` instance enhancements (`s~setMethod(...)`) promote the enhanced instance into an `OoHeap` slot (`slot > 0`) with its own Copy-on-Write `behav_id`.

### 1.3 `OoHeap` Structure-of-Arrays Arena (`slot > 0`)
Stateful instances (`Object`, `Class`, `Method`, `Routine`, `Package`, `MutableBuffer`, `Stem`, `Array`, `Directory`, `Table`, `Stream`, `DateTime`, user `::CLASS` instances, etc.) reside at 1-based indices `slot > 0` inside an `OoHeap` arena built from parallel Level B 1-D arrays:

| Parallel Array | Element Type | Purpose |
| --- | --- | --- |
| `mark_state[slot]` | `.int` | `0` = unmarked, `1` = live, `2` = free-list member |
| `class_slot[slot]` | `.int` | Defining `.Class` heap slot (`OoRef` class pointer) |
| `behav_id[slot]` | `.int` | Current `OoBehaviour` table ID (class default or COW singleton) |
| `id_hash[slot]` | `.int` | Immutable monotonic identity hash |
| `has_uninit[slot]` | `.int` | `1` if `OoBehaviour` defines `UNINIT` and `UNINIT` has not yet run |
| `ovp_head[slot]` | `.int` | Head index into the `(slot, defining_class_id)` OVP chain (`0` if none) |
| `payload_kind[slot]` | `.int` | Built-in backing tag (`PK_NONE`, `PK_CLASS`, `PK_METHOD`, `PK_ARRAY`, `PK_MAP`, `PK_STEM`, `PK_BUF`, `PK_STREAM`, ...) |
| `payload_idx[slot]` | `.int` | Index into the type-specific dense backing store (`arrays[]`, `maps[]`, `buffers[]`, ...) |
| `free_next[slot]` | `.int` | Intrusive free-list link when `mark_state[slot] == 2` |

Using flat integer-indexed Structure-of-Arrays tables avoids deep recursive Level B object pointer graphs, keeps allocation $O(1)$ off `free_head`, and makes GC traversal an iterative integer array walk.

---

## 2. Exact `RXFLAG_HEAP_HANDLE` Root Scanning, Mark-Sweep GC & `_rxcheckpoint` `UNINIT`

ooRexx object graphs routinely form reference cycles: doubly-linked `.List` nodes, bidirectional parent/child user objects (`awfy_list`, DOM trees), and `.Package <-> .Class <-> .Method` metadata rings. Level O manages `OoHeap` (`ORX-STEP-06a` / `O2`) with an **iterative worklist mark-sweep collector** driven by exact VM/C-frame **`RXFLAG_HEAP_HANDLE` (`8388608` / `0x00800000`)** scanning (`_rxroots.collect_handles`) and **`_rxcheckpoint.arm` deferred `UNINIT` delivery** — eliminating per-clause `allocsSinceGc()` polling and `_temp_roots` push/pop traffic.

### 2.1 4-Slot Single-Domain `.OoRef` Handle Tagging & Cycle-Safe Internal Graph Storage
1. **Child-Attribute Handle Tagging (`llo_ref_heap`):** `OoRef` uses 4 single-domain attributes (`_htag: .int`, `_meta: .int`, `_str: .string`, `_dec: .decimal`) fitting inline in `rxnano`'s 4-slot `nano_obj` with unified lazy string↔decimal memoization. Every heap-backed `OoRef` (`slot_id > 0`) stores `htag = (idh * 2^30) + slot_id` in child attribute 1 (`_htag: .int`), tags child attribute 1 with `RXFLAG_HEAP_HANDLE` (`8388608` / `0x00800000`) via `attrlink`/`setflags`, and sets `RXFLAG_HEAP_HANDLE` on the outer `.OoRef` `.object` status word (with zero `icopy` on the outer `.object` register). `_rxroots.collect_handles` and `rxnano_rxpa` recursively harvest integer child-attribute handles while `COPY`, `MOVE`, `RET`, `FIBERFORK`, and `rxforge -O2` propagate frame handle-dirty tracking and `rxvm_clear_frame_heap_handles` clears exited frames with **zero false retention**.
2. **Untagged Internal Heap Edges:** When an `OoRef` is stored inside `_heap._cell_val` or `_heap._buckets` (`OoBucket`), `llo_untag_ref` clears `RXFLAG_HEAP_HANDLE` on the internal cell (and `llo_retag_ref` restores it on load), ensuring `_rxroots.collect_handles`'s module-global scan never falsely roots unreachable object cycles inside `_heap`.
3. **Synchronous `newInstanceOf` Collection (`execution_depth == 1`):** When `_allocs_since_gc >= 2048` (and `_in_uninit == 0`, `_c_pin_depth == 0`), `OoEnv.newInstanceOf` invokes `collectGarbageOnly()` synchronously before `allocObject`, combining `_rxroots..collect_handles(hbuf)` (active bytecode frames, `rxforge -O2` warm C frames, parked/runnable `rxfiber` frames, and globals) with raw `.int` slot roots from `OoEnv`, all live `OoActivity` stacks, active `OoPoolMeta` owners/scopes, and `_uninit_q`.

### 2.2 Two-Pass Sweep & Safe `_rxcheckpoint` `UNINIT` Delivery
- **Sweep Pass 1 (`UNINIT` Rescue):** Unmarked slots with `has_uninit[s] == 1` clear `has_uninit[s] = 0` (at-most-once `UNINIT`), enqueue onto `_uninit_q`, and transitively mark `s` and its reachable subgraph live until `s~uninit` runs.
- **Sweep Pass 2 (Reclamation):** Remaining unmarked slots release their OVP chains and backing payloads (`Array`/`Bucket`/`Stream`) back to `_heap` free lists.
- **Execution-Depth-Safe `UNINIT` Drain:** Whenever Pass 1 queues finalizers, `OoEnv` sets `_uninit_pending = 1` and arms `_rxcheckpoint..arm('llodispatch.llo_on_checkpoint')`. Inside `llo_on_checkpoint` (`_c_pin_depth` bracketed): if `_live_extra_fibers == 0`, `drainPendingUninit()` runs immediately; if `_live_extra_fibers > 0`, `_uninit_pending` remains set and drains at the next `execution_depth == 1` `llo_exec_line` / `llo_send` boundary so `GUARDED` `UNINIT` methods can safely execute `rxfiber` operations.

---

## 3. `.Class` (`METACLASS Class`) Circular Bootstrap

In ooRexx's object model:
1. Every object is an instance of a `.Class` (`obj~class`).
2. `.Object` is the root of the inheritance hierarchy (`Object~superClasses` is empty).
3. `.Class` is a subclass of `.Object` (`Class~superClass == .Object`), so every `.Class` object responds to all `.Object` instance methods (`~string`, `~identityHash`, `~isA`, `~setMethod`, etc.).
4. `.Class` is **its own metaclass** (`Class~class == .Class` and `Object~class == .Class`).

`runtime/oobootstrap.crexx` ties this metacircular knot in four deterministic steps without dynamic lookup cycles:

1. **Reserve Fixed Kernel Slots & Behaviour IDs:**
   - Slots: `SLOT_NIL = 1`, `SLOT_OBJECT_CLASS = 2`, `SLOT_CLASS_CLASS = 3`, `SLOT_METHOD_CLASS = 4`, `SLOT_STRING_CLASS = 5`, `SLOT_PACKAGE_CLASS = 6`.
   - Behaviours:
     - `BEHAV_OBJECT_INST = 1` (instance methods of `.Object`)
     - `BEHAV_CLASS_INST  = 2` (instance methods of `.Class`, i.e., class methods available on every class object; inherits `BEHAV_OBJECT_INST`)
     - `BEHAV_OBJECT_CLS  = 3` (singleton class behaviour of `.Object` itself; inherits `BEHAV_CLASS_INST`)
     - `BEHAV_CLASS_CLS   = 4` (singleton class behaviour of `.Class` itself; inherits `BEHAV_CLASS_INST`)
     - `BEHAV_STRING_INST = 5` (instance methods of `.String` — used for all `slot == 0` unboxed `OoRef`s; inherits `BEHAV_OBJECT_INST`)
2. **Wire Circular Pointers Directly in `OoHeap`:**
   - `class_slot[SLOT_OBJECT_CLASS] = SLOT_CLASS_CLASS`, `behav_id[SLOT_OBJECT_CLASS] = BEHAV_OBJECT_CLS`
   - `class_slot[SLOT_CLASS_CLASS]  = SLOT_CLASS_CLASS`, `behav_id[SLOT_CLASS_CLASS]  = BEHAV_CLASS_CLS`
   - `class_payload[SLOT_OBJECT_CLASS].super_list = []`, `instance_behav = BEHAV_OBJECT_INST`, `metaclass = SLOT_CLASS_CLASS`
   - `class_payload[SLOT_CLASS_CLASS].super_list  = [SLOT_OBJECT_CLASS]`, `instance_behav = BEHAV_CLASS_INST`, `metaclass = SLOT_CLASS_CLASS`
3. **Populate Intrinsic Kernel Method Descriptors:**
   - Install intrinsic Level B method descriptors onto `BEHAV_OBJECT_INST` (`INIT`, `COPY`, `CLASS`, `STRING`, `MAKESTRING`, `REQUEST`, `DEFAULTNAME`, `IDENTITYHASH`, `HASHCODE`, `ISA`, `ISINSTANCEOF`, `HASMETHOD`, `INSTANCEMETHOD`, `INSTANCEMETHODS`, `RUN`, `SETMETHOD`, `UNSETMETHOD`, `SEND`, `SENDWITH`, `=`, `\=`, `==`, `\==`, `||`, `' '`, `OBJECTNAME`, `OBJECTNAME=`) and `BEHAV_CLASS_INST` (`NEW`, `ID`, `BASECLASS`, `METACLASS`, `SUPERCLASS`, `SUPERCLASSES`, `SUBCLASSES`, `SUBCLASS`, `MIXINCLASS`, `INHERIT`, `UNINHERIT`, `DEFINE`, `DEFINEMETHODS`, `DELETE`, `METHOD`, `METHODS`, `ENHANCED`, `ISSUBCLASSOF`, `SUBCLASSOF`, `QUERYMIXINCLASS`, `DEFAULTNAME`, `PACKAGE`, `ANNOTATIONS`, `ANNOTATION`).
4. **Construct Remaining Tier 1–3 Built-in Classes via Normal `.Class~subclass` / `.Class~mixinClass`:**
   - Once `Object`, `Class`, `Method`, and `String` are live, `Routine`, `Package`, `RexxContext`, `MutableBuffer`, `Stem`, `Supplier`, `NilObject` (`SLOT_NIL`), `VariableReference`, `Unicode`, `Graphemes`, `Bytes`, `Encoding`, `Collection` mixins, Tier 2 collections, and Tier 3 classes register cleanly into `.ENVIRONMENT`.

---

## 4. Copy-on-Write `OoBehaviour` Tables (`define` vs `enhanced` / `setMethod`)

An `OoBehaviour` (`behav_id > 0`) is an **immutable-once-published flattened dispatch dictionary** together with an explicit **MRO ancestor list**:

```text
OoBehaviour[behav_id]:
  owning_class_slot : .int          -- primary .Class (0 if instance-singleton)
  is_singleton      : .boolean      -- 1 for Object~enhanced / setMethod
  mro_classes[]     : .int[]        -- linearized [Self, ..., Object] class slots
  flat_methods      : map<name, MethodEntry>
  scoped_methods    : map<(class_slot, name), MethodEntry>  -- for :super & FORWARD CLASS
```

Each `MethodEntry` records `(method_slot, defining_class_slot, defining_package_slot, visibility_scope, guarded_flag, intrinsic_id)`.

### 4.1 Class-Level Mutation (`Class~define`, `Class~delete`, `Class~inherit`)
- When a class's method dictionary is mutated dynamically at runtime (`MyClass~define('FOO', m)`):
  1. The class updates its declared method map and recomputes a **new `OoBehaviour`** with a fresh monotonic `new_behav_id = (next_behav_id += 1)` for itself and any transitive subclasses.
  2. Existing non-singleton instances observe the updated class `instance_behav_id`, while any call-site PIC caching the previous `behav_id` automatically misses once and refreshes to `new_behav_id`.
  3. If `.String~define(...)` overrides an arithmetic, comparison, or concatenation operator (`'+'`, `'-'`, `'*'`, `'='`, `'||'`, `' '`, etc.), the runtime clears the corresponding bit in `string_unshadowed_mask`, routing subsequent `slot == 0` operations through full message dispatch.

### 4.2 Instance-Level Singleton Mutation (`Object~enhanced`, `Object~setMethod`, `Object~unsetMethod`)
- `Class~enhanced(methodsDir [, arg1, ...])` allocates a new instance, clones the class's `instance_behav` into a **private singleton `OoBehaviour`** (`is_singleton = 1`, fresh `behav_id`), overlays `methodsDir` entries with instance-singleton scope (`defining_class_slot = 0`), and sends `INIT(arg1, ...)`.
- `inst~setMethod(name, methodOrSource [, 'FLOAT'|'OBJECT'])` clones `inst`'s current `OoBehaviour` on write into a fresh `behav_id` assigned **only** to `OoHeap.behav_id[inst.slot]`.
- **Zero collateral overhead:** Sibling instances of `MyClass` retain the shared class `behav_id` and remain monomorphic at every PIC call site.

---

## 5. C3 / ooRexx `MIXINCLASS` MRO Linearization & `:super`

ooRexx combines single primary superclass inheritance (`SUBCLASS Super`) with ordered multiple inheritance of mixin classes (`MIXINCLASS BaseClass` + `INHERIT Mixin1 Mixin2 ...`).

### 5.1 Mixin Base Compatibility Invariant
Every `::CLASS M MIXINCLASS Base` (where `Base` defaults to `.Object`) records `M~baseClass == Base` and `M~queryMixinClass == .true` (a `SUBCLASS` of a `MIXINCLASS` is not itself a mixin unless also declared `MIXINCLASS`; its `baseClass` is its closest non-mixin ancestor).

Before `TargetClass` may `INHERIT M`:
1. `M~queryMixinClass` must be `.true` (`SYNTAX 98.943` otherwise).
2. `TargetClass~isSubclassOf(M~baseClass)` must be `.true` (`SYNTAX 98.942` otherwise).
3. `M` must not equal `TargetClass` or form an inheritance cycle (`SYNTAX 98.945`).

### 5.2 Linearization Order (`mro_classes[]`)
For class $C$ with primary superclass $S$ (`Object` by default) and inherited mixins $M_1, M_2, \dots, M_k$:

1. Build the effective parent constraint list $P$: include $S$ ahead of $M_1, \dots, M_k$ whenever $S$ is a specialization below $M_i$'s `baseClass` (i.e., $M_i$ is **not** a subclass of $S$); when $S$ is already an ancestor of $M_i$ (e.g., $S = \text{Base}$ and $M_i$ is `MIXINCLASS Base`), $M_i$ specializes $S$ and therefore precedes $S$.
2. Compute C3 merge over $L(S), L(M_1), \dots, L(M_k)$ and $P$:
   $$L(C) = [C] + \text{C3Merge}\big(L(S), L(M_1), \dots, L(M_k), P\big)$$

Representative MRO outcomes matching ooRexx 5.x:
- `::CLASS Widget INHERIT Mix1 Mix2` (`S = Object`, `Mix1`/`Mix2` are `MIXINCLASS Object`):\
  $L(\text{Widget}) = [\text{Widget}, \text{Mix1}, \text{Mix2}, \text{Object}]$.
- `::CLASS Base`, `::CLASS Mix1 MIXINCLASS Base`, `::CLASS Mix2 MIXINCLASS Base`, `::CLASS Widget SUBCLASS Base INHERIT Mix1 Mix2`:\
  $L(\text{Widget}) = [\text{Widget}, \text{Mix1}, \text{Mix2}, \text{Base}, \text{Object}]$.
- `::CLASS Sub SUBCLASS Base`, `::CLASS Widget SUBCLASS Sub INHERIT Mix1 Mix2`:\
  $L(\text{Widget}) = [\text{Widget}, \text{Sub}, \text{Mix1}, \text{Mix2}, \text{Base}, \text{Object}]$ — `Sub` specializes `Base`, `Mix1` and `Mix2` follow in `INHERIT` order, and shared `Base` is searched only after all three specializations.

### 5.3 Cooperative `SUPER` and Explicit `:(TargetClass)` Overrides
- **Dynamic `SUPER` special variable (`OoBehaviour.superScope`):** When executing a method defined on class $D$ with receiver `SELF`, `SUPER` binds to the **immediate successor of $D$ in `SELF`'s linearized `mro_classes[]`**. Thus `self~log:super` chains cooperatively through `Widget -> Mix1 -> Mix2 -> Base -> Object` without mixins needing to hardcode sibling mixin names.
- **Explicit `:(TargetClass)` scope:** Writing `self~log:(.Base)` (or `FORWARD CLASS (.Base)`) locates `.Base` in `SELF`'s `mro_classes[]` and resolves `LOG` starting **at `.Base`** (`scoped_methods[(.Base, 'LOG')]`), bypassing intermediate mixins when direct ancestor access is intended. If `TargetClass` is not an ancestor of `recv`, runtime raises `SYNTAX 97.1` / `98.9xx`.

---

## 6. 2-Way `behav_id` Call-Site PIC & Unshadowed `.String` Fast Path

### 6.1 2-Way Polymorphic Inline Cache (PIC)
Every static message-send site (`OO_SEND` / `OO_CASCADE`) owns a compact 2-entry inline cache in module static state (and per IR node in `llodynamic`):

```text
PicSite[site_id]:
  b1 : .int, entry1 : MethodEntry   -- MRU slot
  b2 : .int, entry2 : MethodEntry   -- 2nd slot
```

1. **Fast hit ($O(1)$ integer compare):** Extract `b = (recv.slot == 0 ? BEHAV_STRING : heap.behav_id[recv.slot])`. If `b == site.b1` (or `b == site.b2`), check cached visibility flag (`PUBLIC` needs zero further check; `PACKAGE`/`PRIVATE` verifies caller package/class or `recv == self`) and jump directly to `entry.target`.
2. **Cache miss & `UNKNOWN` fallback:** Look up `MSG_NAME` in `OoBehaviour[b].flat_methods`:
   - If found, validate `PUBLIC` / `PACKAGE` (`SYNTAX 97.3`) / `PRIVATE` (`SYNTAX 97.2`), shift `slot1 -> slot2`, populate `slot1`, and invoke.
   - If **not found**, check `OoBehaviour[b].flat_methods['UNKNOWN']`: if defined and visible, invoke `recv~unknown(msgName, argsArray)`!
   - Otherwise raise `NOMETHOD` (falling through to `SYNTAX 97.1` `'Object ... does not understand message ...'` if untrapped).

### 6.2 Unshadowed `slot == 0` `.String` Arithmetic & Comparison Fast Path
In tight numerical and string loops (`awfy_nbody`, `awfy_queens`, `awfy_richards`, `base64_roundtrip_v2`, `rexxcps_2_2`), `lloemit` emits an inline guard before general PIC dispatch on binary `+`, `-`, `*`, `/`, `%`, `//`, `=`, `\=`, `<`, `<=`, `>`, `>=`, `==`, `\==`, `||`, and `' '`:

```text
if (lhs.slot == 0) & (rhs.slot == 0) & ((string_unshadowed_mask & OP_BIT) != 0)
  -> execute direct RXVM decimal/string operation under frame NUMERIC DIGITS
else
  -> dispatch lhs~'<op>'(rhs) through 2-way PIC
```

This delivers native RXVM scalar register speed on ordinary Rexx expressions while remaining 100% faithful to ooRexx dynamic operator overriding if user code mutates `.String` via `.String~define`.

---

## 7. Encapsulated Object Variable Pools `(slot, defining_class_id)`

Unlike languages with a single flat per-object field dictionary, ooRexx isolates instance variables **by defining class**:

```text
OoHeap.ovp_head[slot]
   |
   +--> OvpScope { class_slot: Sub,   vars: { 'STATE' -> 'running', 'ITEMS.' -> Stem#9 }, next }
           |
           +--> OvpScope { class_slot: Mixin, vars: { 'STATE' -> 'clean' }, next }
                   |
                   +--> OvpScope { class_slot: Base,  vars: { 'STATE' -> 'ready' }, next: 0 }
```

- **Zero Cross-Class Name Collision:** A method compiled on `Base` carries `method.defining_class_slot = Base`. Its `EXPOSE state` resolves exclusively inside `OvpScope(self.slot, Base)`, completely isolated from `Sub`'s `EXPOSE state` and `Mixin`'s `EXPOSE state`.
- **Instance-Singleton Methods (`defining_class_slot == 0`):** Methods attached via `Object~setMethod` or `Class~enhanced` bind `EXPOSE` against scope `0` (or the explicitly selected `'OBJECT'`/`'FLOAT'` scope: `'FLOAT'` shares the active caller's `defining_class_slot` when invoked via `run` or shares the instance's leaf class scope per ooRexx `setMethod` scope rules!).
- **Dynamic Introspection & References:** `INTERPRET`, `VALUE()`, `DROP (list)`, `.context~variables`, and `.VariableReference` (`>exposedVar`) inside an active method operate directly on the live `(self.slot, active_defining_class_slot)` `OvpScope`, so dynamic assignments and by-reference mutations persist immediately on the instance.

---

## 8. Unified `llograph` -> `lloemit` (AOT) & `llodynamic` (`llirexecute`) Pipeline

Level O forbids maintaining two divergent evaluators for compiled vs dynamic code:

```mermaid
flowchart TD
  Src[".rex / .cls Source\n or INTERPRET / Method~new String"] --> Parse["lloparse\n(specs/levelo.rxl)"]
  Parse --> Front["llofrontend\n9-Phase Directive Loader,\nEXPOSE / USE LOCAL / Scope Analysis,\nOperator -> Message Lowering"]
  Front --> IR["llograph\nValidated Level O Semantic IR"]
  IR --> Emit["lloemit (rxc-o)\nAOT RXAS Codegen + 2-Way PIC\n-> rxas -> rxlink -> rxbvm / rxtvm / rxforge"]
  IR --> Dyn["llodynamic (llorexx & runtime eval)\nDirect IR Execution over llirexecute"]
  Emit <-->|"Shared OoHeap, OoBehaviour,\nActivation Stack & Package Registry"| Dyn
```

### 8.1 Seamless AOT <-> Dynamic Interoperability
1. **`llorexx` / `rxc-o --run`:** Loads the entry `.rex` and transitive `::REQUIRES` packages directly into `llograph` and executes them through `llodynamic` (`llirexecute`) against `runtime/`.
2. **`rxc-o` (AOT RXAS / RXBIN):** Emits deterministic RXAS procedures for the prolog, every `::ROUTINE`, and every `::METHOD`, plus a Phase 1–9 package-bootstrap initializer procedure that registers all compiled method entry points (including static `_may_reply` flags) into `OoBehaviour`.

---

## 9. Cooperative `rxfiber` Multi-Activity Runtime (`OoActivity`, `OoReplyBox` & Per-OVP Locks)

- **Per-Fiber `OoActivity` State (`runtime/lloenv.crexx`):** Activation frame stacks (`_top`, `_f_*`, `_arg_stack`, `_f_ovp_pool`, `_f_is_guarded`, `_f_reply_box`, `_f_replied`), `_parent_borrowing_act`, unwind registers (`_unwind_*`), and `_timer_anchor_us` reside in per-fiber `OoActivity` instances indexed by `_active_act` (`1` = primary fiber). `.RexxContext` snapshots `activeActivityId()` in `objInt2` (`~thread`).
- **5-Way `REPLY` Parity via `_may_reply` + `FIBERFORK RRPR` + `OoReplyBox`:** Only methods whose AST contains `STMT_REPLY` or `STMT_INTERPRET` set `_may_reply = 1`. Normal methods (`_may_reply = 0`) execute inline in `llo_send` with zero fiber overhead; `_may_reply = 1` methods spawn `llo_fiber_entry(child_act_id)` (`_parent_borrowing_act = caller_act_id`) and park the caller on `OoReplyBox`'s wake tag until `llo_exec_reply_stmt` (or pre-`REPLY` return/exception) wakes it.
- **Per-OVP Re-Entrant Locks & Mutation Epochs:** Each OVP pool tracks `(owner_act_id, lock_depth)`, `cond_waiters`, and `mutation_epoch` (`_cell_owner_pool[cid]` on simple cells and `_obj_int1[stem_slot]` on exposed `.Stem` payloads), waking `GUARD WHEN` waiters in $O(1)$ only when `cond_waiters > 0`.
3. **Runtime Dynamic Code Inside AOT Binaries:** Because the pure-Rexx `lloparse` + `llofrontend` + `llodynamic` library links cleanly into `rxc-o` binaries (or loads on demand), an AOT-compiled class can call `Method~new('compute', sourceLines)`, attach it with `self~setMethod('compute', m)` or `MyClass~define('compute', m)`, and invoke `self~compute(42)` — seamlessly calling from an AOT RXAS frame into a `llodynamic` method frame and back over the **exact same `OoRef` registers, `OoHeap`, and `CONDITION('O')` stack**!
