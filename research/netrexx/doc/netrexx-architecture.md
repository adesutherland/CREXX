# Level N (`NetRexx`) Pure-Rexx Compiler & Runtime Architecture

This document describes the internal architecture of Level N (`rxc-n`), detailing how NetRexx's dual `nobinary`/`binary` type system, Java-style reference aliasing, single inheritance (`extends`) + multiple interface conformance (`implements`), deterministic overload mangling, and `do ... catch ... finally` unwinding are lowered onto RXVM (`rxbvm` and `rxtvm`) in **100% pure Rexx**.

---

## 1. End-to-End Pure-Rexx Level L Pipeline

Every module in `research/netrexx/compiler/` and `research/netrexx/runtime/` is authored in `options levelb` (`-x --no-exe-import`) over the shared Level L compiler framework (`lib/rxfnsl/`) and common compiler utilities (`langtools/compilers/common/`).

```mermaid
flowchart TD
  SRC[".nrx UTF-8 Source Files"] --> LXL["specs/leveln.rxl (LFP1 Lexer & Clause Parser)"]
  LXL --> ABUT["Clause Trees (llast) + _abut[] Adjacency + .srcmap"]
  ABUT --> FRONT["llnsymbols + llnfront (Script Main, - Continuations, Imports, Indirect Props)"]
  RXBIN[".rxbin Contracts (lltypedimports)"] --> FRONT
  FRONT --> TYPES["llntypes (nobinary/binary Scopes, Prefix Cast vs Concat, RxConverter Costs)"]
  TYPES --> GRAPH["llngraph (crexx.n LLIR v2 + Tier-1 llirgraph / llireffects / llirinline)"]
  GRAPH --> EMIT["llnemit (llrxas Catalogue-Checked RXAS Emitter)"]
  GRAPH --> DYN["llndynamic (rxc-n --run over llirexecute + rxinvoke)"]
  EMIT --> RXAS["bin/rxas (Tier-2 RXI1 Sealing) + bin/rxlink (--gc-procs)"]
  RXAS --> VM["Standalone .rxbin on rxbvm / rxtvm"]
  DYN --> VM2["Direct In-Memory Execution (Bounded Fuel/Memory)"]
```

### 1.1 Stage Ownership & Module Boundaries

| Stage / Module | Shared Level L / Common Dependencies | Responsibilities |
| --- | --- | --- |
| **`specs/leveln.rxl`** | `bin/rxlang`, `lib/rxfnsl/rexx/lllanguage` (`LFP1`), `llcomments` | Recognizes UTF-8 tokens, arbitrarily nested `/* ... */` block comments, `--` line comments, string/radix literals, and clause boundaries (`\r\n`, `\n`, `\r`, `;`). |
| **Layout & `_abut[]` Projection** | `llsource`, `llast`, `llsrcmap` | Stitches trailing `-` continuations across physical lines while preserving original byte/line/column coordinates in `.srcmap`, and computes `_abut[i] = 1` iff `token[i].startByte == token[i-1].endByte` (zero intervening spaces or comments). |
| **`compiler/llnsymbols.crexx` & `llnfront.crexx`** | `lltypedimports`, `llrxbin` | Synthesizes implicit script classes and `main($args = String[])` (with pre-bound `arg = Rexx`), maps `package` `.` to `_`, loads imported `.rxbin` contracts in pure Rexx without loading native plugins, expands `uses` static imports, synthesizes `properties indirect` JavaBeans getters/setters, and registers class hierarchies before body analysis. |
| **`compiler/llntypes.crexx`** | `llscalar`, `llcheck` | Tracks `nobinary` vs `binary` scopes, resolves local first-assignment type inference, disambiguates prefix type casts (`Type expr`) from blank (`' '`) and abuttal (`||`) concatenation using `_abut[]`, scores candidate overloads with the `RxConverter` cost matrix, rejects ties (`#AMBIGUOUS_OVERLOAD`), and checks `signals` declarations under `strictsignal`. |
| **`compiler/llngraph.crexx`** | `llir` v2, `llirservices`, `llirgraph`, `llireffects`, `llirinline` | Lowers typed ASTs into validated **`crexx.n` LLIR v2** modules; applies shared Tier-1 exact constant folding, `formalborrow`, `callabi`, constant-arm `switchplan` (`.jtable auto`), and non-recursive local inlining. Guarantees near-linear scaling ($\alpha \le 1.15$ across $N = 16..256$). |
| **`compiler/llnemit.crexx`** | `llrxas`, `bin/rxas`, `bin/rxlink` | Emits catalogue-validated RXAS 1.0 assembly with `RXG9` `.extends` / `.implements` metadata, devirtualizing `static`, `private`, `final`, constructor, and `super` calls while routing polymorphic calls through native RXVM `checktype` + `resolvemethod`, wrapping `iaddw`/`isubw`/`imulw` + `isext` + `iushr` (`>>>`) binary arithmetic, `sigpushm`/`sigcatchm`/`sigpopm` mask brackets, and `RXFLAG_HEAP_HANDLE` (`8388608`) tagging. |
| **`compiler/llndynamic.crexx`** | `llirexecute`, `rxinvoke`, `lldynamicbudget`, `lldynamicobserve` | Powers `rxc-n --run [--] file.nrx [args...]`: executes `crexx.n` LLIR v2 directly in memory (including cooperative `rxfiber` `java.lang.Thread` fibers spawning fresh `llirexecute..session` instances over the shared immutable `plan`), enforcing instruction/memory budgets and bridged calls into compiled `nrxrt` / `stdlib` / `rxunicode-core` `.rxbin` modules with zero `.rxas`/`.rxbin` disk artifacts. |

---

## 2. The 2-Slot `nrxrt._heap` Reference Handle Model

### 2.1 The Semantic Mismatch on Raw RXVM Registers
In Level B on RXVM, `.class` values live directly inside procedure frame registers:
1. Assigning `b = a` without `expose`/reference discipline can copy slot state rather than share identity, or tie lifetime to the allocating stack frame.
2. Storing objects inside dynamic collections (`ArrayList`, `HashMap`, `RexxNode` stem graphs) or returning freshly constructed instances across arbitrary call depths requires heap survival beyond the creator's register window.
3. NetRexx requires distinct `null` checks (`a = null`), constant-time reference identity (`a == b`), value equality (`a = b` -> `.equals`), and runtime polymorphic upcasting (`Object o = Dog()`).

### 2.2 Two-Slot Handle Carrier (`nrxrt.Ref`) & Heap Arena (`nrxrt._heap`)
Level N represents every reference value (user objects, arrays, boxed wrappers, `String`, and `Rexx` handles when stored polymorphically as `Object`) via a lightweight **2-slot handle** paired with the pure-Rexx heap manager in `namespace nrxrt`:

```text
  NetRexx Variable / Parameter Handle (2 integer/value slots):
  +-------------------+-----------------------+
  | Slot 1: _id (.int)| Slot 2: _type (.int)  |
  +-------------------+-----------------------+
            |
            |  (_id == 0  ==>  null; _type == 0)
            |  (_id >= 1  ==>  index into nrxrt._heap)
            v
  nrxrt._heap Arena (geometric growth, O(1) free-list recycling):
  +-------+----------------------+----------------+------------------+
  | _id   | _payload (.object)   | _rtti (.int)   | _gc_mark (.int)  |
  +-------+----------------------+----------------+------------------+
  |   0   | <reserved null slot> |       0        |        0         |
  |   1   | SavingsAccount$state |  TYPE_SAVINGS  |        1         |
  |   2   | Array1D_T$state      |  TYPE_ARR1_T   |        1         |
  +-------+----------------------+----------------+------------------+
```

#### Core Invariants & Fast Paths
1. **`null` representation:** The canonical `null` reference is `(_id = 0, _type = 0)`. Testing `ref = null` is a single scalar register comparison `_id == 0` with zero heap dereference.
2. **Null-pointer trap:** Every instance field access, array subscript, or virtual call emits an inline guard on `_id == 0`, transferring immediately to `nrxrt..throw_npe(line, col)` (`java_lang.NullPointerException`) before touching `_heap`.
3. **Reference aliasing & identity:** Assignment `b = a` copies the two integer slots `(_id, _type)`. Consequently:
   - Mutating `b.balance = 500` updates `_heap[a._id]._payload`, which is immediately visible through `a.balance`.
   - Identity comparison `a == b` compiles to a single integer comparison `a._id == b._id`.
4. **Fast RTTI / `instanceof` without Heap Chase on Null:** Carrying the concrete runtime type ID `_type` directly in Slot 2 allows `x instanceof T` and checked casts `(T) x` to reject `null` (`_id == 0 -> 0` for `instanceof`, `null` for cast) and test `nrxrt..is_subtype(x._type, TYPE_T)` in $O(1)$ without touching `_payload`.
5. **Automatic Cyclic Mark-Sweep Garbage Collection (`RXFLAG_HEAP_HANDLE` + `_rxroots` + `_rxcheckpoint`):**
   - Every `_heap[1.._heap_top]`-backed `.object` handle tags **both** the outer `.object` register (so RXVM `COPY`/`RET`/`FIBERFORK` marks frames `RXVM_FRAME_HEAP_HANDLE_DIRTY` and clears dead recycled register slots) and `attr 1` (`_id`, collected by `_rxroots..collect_handles(buf)` across all active and parked fiber stacks) with `RXFLAG_HEAP_HANDLE` (`8388608` = `0x00800000`). Non-`_heap` value handles (`> 10^9`) and `_sbuf` handles are never tagged.
   - Internal `.object` references stored inside `nrxrt._heap` (and `java_util` collection backing arrays) swap the `RXFLAG_LIBRARY_MASK` band from `8388608` (`0x00800000`) to internal heap-edge marker `4194304` (`0x00400000`) via `untag_for_heap` on write and restore `8388608` via `retag_from_heap` on read, preventing module-global `_heap` storage from self-rooting dead cycles.
   - Whenever `_heap_live_count >= _gc_threshold` (at `execution_depth == 1` inside `heap_alloc` / `heap_alloc_payload`) or `System.gc()` is called, `nrxrt..gc_collect()` gathers stack/parked-fiber roots via `_rxroots..collect_handles`, adds `_active_exc`, `_stat_objs[]`, `_main_thr_obj`, and live `_thr_obj[]`/`_thr_target[]`, traverses reachable object graphs with an `O(1)`-stack iterative worklist (`O(1)` skip on primitive `ArrayState`), sweeps unreachable cyclic subgraphs onto `_free_head`, and arms `_rxcheckpoint..arm('nrxrt.gc_checkpoint')` so the next VM safe point compacts unlocked free monitor entries.

> **Value-Type Optimization for Non-Escaping `String` and `Rexx`:** Purely local `String` and unindexed `Rexx` scalars that do not escape into `Object` containers or associative `RexxNode` stems are eligible in `llngraph` to stay directly in native RXVM `.string` registers, boxing lazily into `nrxrt._heap` only at `Object` upcasts, stem indexing (`getnode`), or virtual `CharSequence`/`Comparable` boundaries.

---

## 3. Single Inheritance (`extends`), Interfaces (`implements`) & Prefix-Flattened `$state`

Level B provides `class` records and `.interface` contracts (`implements`), without multi-level `extends` syntax. Level N compiles full NetRexx single inheritance (`class Sub extends Base implements I1, I2`) onto Level B cleanly using **prefix-flattened `$state` records** and **transitive `.Class$type` interface closures**:

### 3.1 Prefix-Flattened Instance Layout (`$state`)
For any class hierarchy `Object -> Account -> SavingsAccount`:

```text
  Account$state:
    slot 1: _hdr_id      (.int)
    slot 2: owner        (.string / Ref)
    slot 3: balance      (.int)

  SavingsAccount$state:
    slot 1: _hdr_id      (.int)          \  Exact prefix match
    slot 2: owner        (.string / Ref)  > with Account$state!
    slot 3: balance      (.int)          /
    slot 4: rateBps      (.int)          -- SavingsAccount extension
```

Because `SavingsAccount$state` begins with the exact slot sequence of `Account$state` (and recursively `Object$state`), any inherited non-overridden method compiled against `Account` accesses `owner` (slot 2) and `balance` (slot 3) at identical slot offsets without offset translation thunks.

### 3.2 Native `RXG9` `.extends` Hierarchy & Inherited `resolvemethod` (`N1`)
1. `llnemit` emits all `.class` (`c_<rxname>`) and `.interface` (`t_<rxname>`) headers first (covering pre-registered stdlib, imported `.rxbin`, and user types, including `abstract` classes and zero synthetic `t_<cls>` mirror interfaces for classes), followed by direct `.meta "child"="parent" .extends` (`META_EXTENDS = 23`, both `CLASS -> CLASS` and `INTERFACE -> INTERFACE`) and direct `.implements` (`CLASS -> INTERFACE`) edges.
2. Subclasses inherit superclass virtual methods directly through RXVM's `RXG9` class hierarchy (`resolvemethod` walks `.extends` chains natively without subclass forwarding stubs, and `rxforge -O2 -s` strips uninstantiated sibling class overrides via Rapid Type Analysis).
3. **Devirtualization (`NRX-AC-08`):**
   - Calls to `static` methods, `private` methods, constructors (`ClassName(...)`, `this(...)`, `super(...)`), explicit `super.method(...)` invocations, `final` methods, and all methods on `final` classes emit **direct static RXAS `call` instructions** with zero dynamic dispatch overhead.
   - Polymorphic virtual calls emit `checktype r1, "<ns>.c_<cls>"` (for open/abstract classes) or `checktype r1, "<ns>.t_<ifc>"` (for interfaces) followed by `resolvemethod` + `dcall`.

### 3.3 `O(1)` Inline `istype` / `checktype` (`instanceof` & Checked Downcasts)
- Non-array `expr instanceof Target`: emits 1 instruction `istype dest, src, "<rxtype>"` (returning `0` on `null` and testing RXVM's `RXG9` subtype matrix in `O(1)`). Covariant array `instanceof` retains `nrxrt.is_instance_qname`.
- Non-array downcast `(Target) expr`: emits an inline null-safe `getattrs == 0` bypass followed by `checktype dest, "<rxtype>"` (RXVM `CONVERSION_ERROR` `"Cannot cast ..."` is translated by `nrxrt.catch_signal` into `java.lang.ClassCastException`).

### 3.4 Binary Wrapping Arithmetic, `isext` & `>>>` (`N2`)
- `options binary` integer `+`, `-`, `*`, and unary `-` lower directly to non-trapping 64-bit two's-complement `iaddw`, `isubw`, and `imulw` (with `-1` divisor guard on 64-bit `idiv`/`imod` so `Long.MIN_VALUE % -1 == Long.MIN_VALUE` and `Long.MIN_VALUE // -1 == 0`).
- Signed narrowing to `byte`, `short`, and `int` lowers inline to 1-instruction `isext dest, src, 8|16|32` (while `char` narrowing retains UTF-32 `0..0x10FFFF` surrogate rejection).
- Unsigned logical right shift `>>>` lowers to masked `iushr` (`rhs & 63` for `long`; `(lhs & 4294967295) >>> (rhs & 31)` + `isext 32` for `int`), while `<<` and `>>` remain NetRexx strict comparisons.

---

## 4. Deterministic Namespace & Overload Mangling

RXVM procedure symbols are flat within a cREXX namespace. Level N maps NetRexx packages and overloaded method/constructor parameter lists deterministically into collision-free RXAS callable names (`PLAN.md` §3):

### 4.1 Package -> Namespace Mapping
- Dots `.` in NetRexx `package` clauses map to single underscores `_`:
  - `netrexx.lang` -> `netrexx_lang`
  - `netrexx.unicode` -> `netrexx_unicode`
  - `java.lang` -> `java_lang`
  - `java.nio.charset` -> `java_nio_charset`
  - Unnamed default package -> `nrx_default`
  - Low-level runtime support -> `nrxrt`

### 4.2 Method & Constructor Symbol Grammar
```text
<MangledCallable> ::= <ClassName> "__" <MemberKindOrName> "__" <ParamTagList>
```
- Constructors use `<MemberKindOrName> = "$init"`.
- Zero-parameter methods use `<ParamTagList> = "V"` (e.g., `CsvDocument__ok__V`).
- Parameter tags concatenate without separators except inside array/class delimiters:

| NetRexx Parameter Type | Tag |
| --- | --- |
| `boolean` | `Z` |
| `byte` | `B` |
| `short` | `S` |
| `char` (UTF-32 scalar) | `C` |
| `int` | `I` |
| `long` | `J` |
| `float` | `F` |
| `double` | `D` |
| `netrexx.lang.Rexx` | `R` |
| `java.lang.String` | `T` |
| `java.lang.Object` | `O` |
| 1-D array `Elem[]` | `A1_<ElemTag>` |
| 2-D array `Elem[,]` / `Elem[][]` | `A2_<ElemTag>` |
| Class or interface `ns.Cls` | `L<ns>__<Cls>__` |

#### Worked Mangling Examples
- `rexxcsv.Csv.parse(String)` -> `rexxcsv..Csv__parse__T`
- `rexxcsv.Csv.write(CsvRow[])` -> `rexxcsv..Csv__write__A1_Lrexxcsv__CsvRow__`
- `java.lang.StringBuilder.append(CharSequence, int, int)` -> `java_lang..StringBuilder__append__Ljava_lang__CharSequence__II`
- `nrx_default.json_parser.main(String[])` -> `nrx_default..json_parser__main__A1_T`

Under `nostrictcase` (default), method names in user classes canonicalize to their declared spelling at resolution time so `obj.fieldCount(1)` and `obj.FIELDCOUNT(1)` bind to the single emitted symbol `CsvDocument__fieldCount__I`.

---

## 5. Structured Exceptions & `finally` State-Machine Unwinding

### 5.1 Exception Signaling & Multi-Signal Bitmask Brackets (`sigpushm` / `sigcatchm` / `sigpopm`)
NetRexx `signal excExpr` evaluates `excExpr` (verifying non-null; `signal null` throws `NullPointerException`), records the thrown `Throwable` handle in `nrxrt._active_exc`, and triggers structured RXVM signal unwinding (`SIGNAL` / LLIR unwind edge).

Each protected function arms and disarms all 12 catchable RXVM signals (`FAILURE`..`UNICODE_ERROR`, `REFERENCE_INVALID`..`NOTREADY`, `OTHER` -> mask `536928766` = `0x2000E1FE`) in 3 single instructions (`sigpushm 536928766`, `sigcatchm lbl_disp, r5, 536928766`, `sigpopm 536928766`) guarded by per-frame `$sig_armed` (`r4`) so `try` blocks inside tight loops maintain `O(1)` signal stack depth (`<= 1`) and `ret` never executes an unmatched `sigpopm`.

---

## 6. Re-Entrant `protect` Monitors & Cooperative `rxfiber` Concurrency (`N6`)

- **`protect` Lowering:** `method ... protect` (locking `self` on instance methods/constructors, or canonical `java_lang..Class__forQName(qname)` on `static` methods, unified with `Cls.class`), `do protect term ... end`, `select protect term ... end`, and `loop protect term ... end` lower via `enter_monitor_guard` / `exit_monitor_guard` (`SK_MONITOR_ENTER` before entering a synthetic `try..finally` frame whose `finally` always executes `SK_MONITOR_EXIT` across normal exit, `return`, `leave`, `iterate`, and thrown exceptions).
- **Runtime Monitors & Cooperative `Thread`:** `nrxrt` maintains `(tid, oid)`-keyed re-entrant monitors `(owner_fid, depth, waiters, wake_tag)` using `fiberpark` on contention and `fiberyield` with `wake_tag` on release, saving and restoring `_cur_fiber_id` around every suspension point. `java.lang.Thread` (`Thread(Runnable)`, `extends Thread`, `start()`, `join()`, `Thread.yield()`, `Thread.currentThread()`) executes over `fiberfork` in both AOT (`java_lang.thread_fiber_entry`) and `--run` (`llndynamic.dyn_thread_fiber_entry`, running a fresh `llirexecute..session` over the shared immutable `plan`).

### 5.2 The `finally` Pending-Completion State Machine
A `finally` block must run **exactly once** regardless of how control leaves the `do` or `catch` region. `llngraph` lowers `do ... catch ... finally ... end` without code duplication explosions by introducing three local control registers per `finally` scope:
- `$fin_action (.int)`: pending completion tag
- `$fin_ret` (method return register type, if non-void)
- `$fin_exc (nrxrt.Ref)`: pending uncaught `Throwable` handle

| Exit Route from `do` / `catch` | State Recorded Before Jumping to `$finally_entry` | Action After `$finally_body` Completes Normally |
| --- | --- | --- |
| Normal fallthrough | `$fin_action = 0` (`FIN_NORMAL`) | Continue to statement after `end` |
| `return expr` | `$fin_ret = expr`; `$fin_action = 1` (`FIN_RETURN`) | `sigpop` any outer local handlers, then `return $fin_ret` |
| `leave L` | `$fin_action = 2 + target_idx` (`FIN_LEAVE_k`) | Branch to target `L`'s exit label (propagating through outer `finally` scopes if `L` encloses them!) |
| `iterate L` | `$fin_action = 100 + target_idx` (`FIN_ITER_k`) | Branch to target `L`'s advance label (propagating through outer `finally` scopes if needed) |
| Uncaught exception (from `do` or thrown inside `catch`) | `$fin_exc = exc`; `$fin_action = -1` (`FIN_RETHROW`) | Re-arm `nrxrt..rethrow($fin_exc)` to unwind outer frames |

If the `finally` body itself executes `return`, `leave`, `iterate`, or throws a new exception, that new abrupt completion naturally bypasses the post-`finally` `$fin_action` dispatch switch, matching standard NetRexx and Java `finally` override semantics.
