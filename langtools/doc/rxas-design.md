# Level L RXAS target package

`rxfnsl-rxas` is an optional Level L package for programs that select RXAS
instructions or seal and splice cross-module `RXI1` inline capsules. It supplies
`llrxascatalog` for the canonical instruction description, `llrxas` for checked
target records, whole-register assignment and RXAS rendering, `llrxi1capsule`
for `O(I)` six-duty `RXI1` capsule production, and `llrxi1splice` for `O(1)`
capsule registry gating, single-pass batch call-site splicing and four-step
linear post-inline cleanup. `llrxbin` reads and writes multi-module RXBIN 009 images,
including compressed sections, typed pool references and semantic graph indexes.
`llrxgraph` builds those facts and binds instructions and task targets to them.
`llrxlink` selects modules and links them into a single shared-pool image.
A compiler, assembler, linker, code generator or
another tooling program can use it independently of the research Classic compiler.

The general IR, graph analysis and semantic proof services have their own
[IR guide](ir-design.md). Source-language evaluation rules belong to their
frontend. RXAS encoding, instruction execution and runtime algorithms retain
their existing owners. This package adds no opcode, load-file format, runtime
interpreter, source-language feature or assembler replacement.

The separate frozen research reference under
`research/level-l/toolchain/langtools/doc/rxas-design.md` (when `research/` is
present) retains typed-target analysis, SSA cleanup, text assembly, prepared
`LP1` inlining and structural advisories. The production link job and
`rxlink` command require no research targets. The
[bootstrap](user-guide.md#link-rxbin-modules-with-llrxlink) uses `rxas-boot`
and runs the unlinked linker modules on `rxbvm` to build `rxlink`.

## Build, import and link

Build the optional image explicitly:

```sh
cmake --build cmake-build-debug --target rxfnsl_rxas
```

The result is `cmake-build-debug/bin/rxfnsl-rxas.rxbin`. A Level B consumer
imports `llrxas` for record selection and register assignment, `llrxascatalog`
for instruction queries, and `llrxi1capsule` / `llrxi1splice` for `RXI1`
capsule production and call-site splicing. For binary I/O, construct
`.llrxbin..image()`, pass the input bytes to `decode(bytes)`, and check its
return value. On failure, `error()` gives the diagnosis. On success,
`encode(0)` writes all six sections uncompressed for full XIP, `encode(1)`
(the default) keeps hot XIP sections (`RXM9`, `RXQ9`, `RXC9`, `RXG9`) raw and
uses LZSS on cold sections (`RXD9`, `RXI9`) when smaller, and `encode(2)` tries
LZSS across all six sections. `moduledata()`, `pooldata()` and `graphdata()` expose
the decoded structures in logical `word_pc` cell coordinates while `llrxbin`
translates `RXQ9` halfword instructions, `RXC9` `slot_off[]` directories and wire
NULs, `RXG9` 8-byte alignment padding, and `LE`/`BE` endianness (`compose_options` /
`encode_options`) internally. Use `compose(modules,pools,graph,compress)` to
serialize edited snapshots or freshly built components. It checks module
heads and instruction operands against the supplied pools and graph.
Module and record IDs are zero-based. A tag-16 inline record can reference
a string (kind 0) or a binary payload (kind 1), including NUL and high bytes.
STEP08 in the [toolchain plan](../../research/level-l/toolchain/PLAN.md)
tracks native bootstrap support for binary inline payloads. The codec checks
graph table bounds, references and index rows. Language-level graph policy
remains with the graph's producer and native loader.
The package's runtime link includes
`rxfnsl-rxas.rxbin` and `library.rxbin`. The package does not require a source
compiler or the general analysis package at runtime.
It is separate from the core `rxfnsl.rxbin` image and grammar bootstrap. Normal
bytecode installation installs the separately named image; `stage-l-libraries`
prepares it alongside core, analysis and execution packages. This distribution
selection does not introduce those other packages into an RXAS consumer.

The build-time native extractor links the existing `opdata.c` and
`rxopmeta.c`. Its generated B module is a checked view of `rxops.h`,
`rxopeffects.h`, `rxopsignals.h` and `rxdefs.h`, including the native component
and signal algorithms. The fingerprint input list in
`cmake/CrexxRxasCatalog.cmake` also covers shared flag, local-rule and VM
entry/signal/value contracts used by the view. Changing an owner regenerates
the view. Compile requests
read this prepared image; they do not invoke native source-compiler services.

## Semantic graphs and task bindings

For assembly input, pass one NUL-terminated binary module name, its global
count, procedure/exposure/metadata heads, physical instruction cells, expanded
RXC9 and RXD9 sections (or internal flat resolved buffers), and the byte cap in that order. An absent head accepts
`-1` or the wire sentinel `4294967295`. Each instruction starts with a
little-endian u32 opcode and u32 operand count. Each operand occupies one
eight-byte cell. A graph operand names a STRING record in the module pool.

`llrxgraph..validate_resolved(...,cap,error,reservedbytes)` admits the physical
records before optimization. `llrxgraph..encode_resolved(...,cap,image,error,reservedbytes)`
also resolves metadata, emits the graph and produces a complete RXBIN 009 image.
Both return 0 on success, 1 for invalid input and 2 for an exhausted byte cap.
The portable reservation uses the 64-bit UTF-8 record layout with eight-byte
alignment, plus the instruction cells. Encoding also charges the final image.
The encoder clears the output on failure.

For multiple modules, create a `.llrxgraph..binding()` and call
`bind_modules(modules,pools,sourcegraphs,origins)`. Give each module a zero
origin when its graph operands still name pool strings. A positive origin
selects a one-based source graph from which the service recovers the names
of already resolved operands. On success the service returns 1, rewrites
instruction cells, seals matching task binding slots across pools, and
exposes the merged graph through `graphdata()`. Pass it to
`image.compose(modules,pools,graph,compress)`. On rejection, inspect
`error()`. The input cells and pools retain their original values.

`f64(text,bits,error)` accepts a complete numeric byte span and returns 0
with eight little-endian bytes rounded to nearest, ties to even. It preserves
signed zero and rounds underflow and overflow at the binary64 boundaries.
`sha256(bytes)` returns 32 digest bytes. `graph_digest(graph)` hashes the
canonical facts and indexes. `task_placeholder(symbol)` creates an 80-byte
relocation value consumable by `materialize_task_bindings(pools,graph,error)`.

## Construct one function

This complete Level B program emits a small RXAS program. The virtual frame
has five cells. The two disjoint integer temporary lifetimes can share one
physical cell, allowing a four-cell output budget.

```rexx
options levelb
import llrxas

main: procedure = .int
  target = .llrxas..program(5,4)
  call target.record('main()','.locals=5')
  call target.candidate(1,'integer')
  call target.candidate(3,'integer')
  call target.record('load','r1,1')
  call target.record('itos','r2,r1')
  call target.record('say','r2')
  call target.record('load','r3,3')
  call target.record('itos','r4,r3')
  call target.record('say','r4')
  call target.record('ret','0')
  result = target.finish()
  if result.valid() = 0 then do
    say result.error()
    return 1
  end
  do i = 1 to result.records()
    say result.text(i)
  end
  return 0
```

Compile this producer with an import directory containing the prepared
`library.rxbin` and `rxfnsl-rxas.rxbin`; assemble it and link those two images.
Run the producer to save its stdout as `demo.rxas`. The ordinary `rxas demo`
and `rxvm demo` route then prints `1` and `3`. The resulting target program uses
only VM instructions; the producer's compiler/allocator package is not needed
by that static program.

`program(virtualLocals,registerBudget,workBudget=1000000)` owns one bounded
function. `virtualLocals` bounds input local identities; `registerBudget`
bounds the validated physical result. Allocation can therefore admit a virtual
frame larger than the physical budget. Work exhaustion is a separate atomic
failure, rather than evidence of a language error.

`record(mnemonic,operands='',origin=0)` admits each selected instruction before
allocation. `recordline(text,origin=0)` is the corresponding adapter for a
producer with one selected instruction per line. It strips surrounding
indentation and separates the mnemonic, then performs the same admission.
Neither method reparses completed output or delegates instruction selection
to the assembler. Operand kinds, virtual local cells, fixed argument/global
locations, labels, source metadata and numeric TRACE observations are recorded
at this boundary. Quoted bytes are preserved exactly.

`finish(reuse=1)` seals the program and returns an `allocation`. Check
`valid()` or `error()` before using `records()`, `text(i)`, `origin(i)`,
`locals()` and `assigned(virtualRegister)`. Record queries are one-based;
virtual and physical local registers are zero-based. The function header's
`.locals=` token is rewritten; other declaration metadata remains intact.
Inserted scalar resets retain the defining record's origin. Failure publishes
no text or assignment, and a finished program cannot be extended or finished
again. `finish(0)` validates and renders the exact physical identity profile.

## Storage and allocation constraints

Every local cell starts with a unique storage identity. A producer may declare
`candidate(register,'integer')` or `'boolean'` for plain scalar storage whose
language contract permits reuse. This declaration does not override machine
constraints. `pin(register)` retains a unique cell lifetime while permitting
whole-cell relocation before execution. `fixed(register)` also retains its
exact physical number. Register zero is fixed by default.

`window(base,count)` reserves a contiguous group including its count register.
For example, a count cell plus four argument cells has `count=5`. The current
conservative implementation reserves the complete suffix beginning at `base`;
implicit CALL windows are recognized from the canonical instruction contract.
Exact argument-presence flags, result separation, receiver swaps and cleanup
remain real instructions in the target stream. Their operands participate
before allocation.

The allocator uses deterministic first-fit assignment over inclusive record
intervals. An input and result used by the same instruction interfere. It
reuses only admitted scalar cells with a known non-reading initial definition
and a lifetime contained in one basic block.
A later occupant receives a `null` reset before that definition, clearing stale
payload/status components. Managed text, objects, references, addressed cells,
flag observations and failure-visible results retain distinct lifetimes;
their required releases are not advanced. All hidden helper and cleanup
instructions must be submitted before calling `finish`.

Intervals crossing a label retain unique cells: textual first-definition order
does not prove dominance of every entry. Backward-edge extents additionally pin
overlapping candidates. Signal-policy
or asynchronous/indirect control and numeric indirect local addressing use an
identity profile when a stronger whole-function proof is unavailable. Unknown
instruction semantics cannot authorize reuse. In particular, the native
catalogue deliberately marks several arithmetic signal contracts UNKNOWN;
their operands remain conservative. No component packing, speculative alias
coalescing or invented spilling is performed.

The assignment checker independently reconstructs intervals from the original
records and checks frame bounds, fixed locations, unique pinned cells,
interfering shared cells and contiguous windows. It does not trust the colour
heuristic or its cached endpoints. `program.validate(reference mapping,locals)`
also exposes this diagnostic check: `mapping[virtual+1]` is the assigned physical
number. A nonempty result rejects the assignment. This method does not publish
a program or authorize a caller-supplied map as executable output.

Record construction and checks have bounded work. First-use buckets avoid a
whole-frame scan for each instruction; the checker compares members sharing a
physical cell. Finalization indexes exact label spellings once, preserving the
first target for repeated spellings and every label's storage boundary. Label
index construction and branch lookup charge bounded key work rather than
rescanning every label per branch. Dense interference can still require
quadratic comparisons and may exhaust the request budget. Admission and
finalization work failures retain their resource-limit identity; only a genuinely
absent target has an unresolved-label record error. A rejected request can leave
a producer's previously published output intact.

## Query the canonical instruction view

```rexx
import llrxascatalog
catalog = .llrxascatalog..catalog()
opcode = catalog.find('icopy','RR')
if opcode >= 0 then do
  say catalog.reads(opcode,2)
  say catalog.writecomponents(opcode,1)
end
```

`find(mnemonic,signature)` returns the canonical opcode, or `-1` for an unknown
or non-source instruction. Signature characters are the owning RXAS operand
kinds: `R` register, `I` integer, `F` floating, `D` decimal, `S` string, `C`
character, `B` binary, `L` label and `P` procedure. An empty signature describes
a no-operand instruction. Do not duplicate opcode numbers in consumers.

The named query surface is:

| Queries | Meaning |
|---|---|
| `count()`, `version()`, `fingerprint()` | Complete native slot count, SDK view profile and owning-source identity. |
| `mnemonic(op)`, `signature(op)`, `sourcevisible(op)` | Source spelling, operand kinds and source availability. |
| `flow(op)`, `classification(op)`, `implicit(op)`, `semantics(op)`, `barrier(op)` | Native flow/effect classification, implicit register rule and semantic flags. |
| `reads(op,i)`, `writes(op,i)`, `kills(op,i)`, `branch(op,i)` | Conservative operand effects, proven value kills and label operands. Operand positions here are one-based. |
| `readcomponents(op,i)`, `writecomponents(op,i)` | Native component masks; a scalar payload write is not a complete register-cell reset. |
| `signalstate(op)`, `signalphase(op)`, `signalsource(op)`, `signalsourceoperand(op)`, `signalnames(op)` | Completeness, failure timing and signal identity source. Native source-operand indices are zero-based, with `-1` when absent. |
| `failurewrites(op,i)`, `failurecomponents(op)`, `failurecontext(op)` | Writes potentially visible on a failure continuation. |
| `signaldependencies(op)`, `continuations(op)`, `signalproperties(op)` | Intrinsic numeric/plugin/policy dependencies and admitted failure outcomes/observations. Properties distinguish structural `POLICY_WRITE` (8), `PENDING_WRITE` (32), and static signal-name validation failure `STATIC_NAMES_TERMINAL` (64); an explicitly requested valid signal remains catchable. |
| `executioncontinuations(op)`, `continuationmask(name)` | Callback-inclusive execution continuation mask and native selectors `normal`, `skip`, `handler`, `unwind`, `terminal`, `all`. Invalid execution opcodes return conservative ALL; an unknown selector name returns zero, not a proof about an instruction. |
| `policyeffect(op)`, `policysource(op)`, `policysourceoperand(op)`, `policyname(op)` | Typed structural-policy or pending-delivery transfer, selected by `signalproperties`. `BPOFF` clears a pending BREAKPOINT bit and retains its typed name/effect; it does not remove an installed handler or establish IGNORE. |
| `unbounded(op)` | Native indirect-write/branch or asynchronous-entry flags require conservative frame handling. |

Operand presence and component projections are separate contracts. The actual
read/write bits are columns 9/10 (`reads`/`writes`); columns 13/14/31 describe
component types and precise successful write/clear projections. A nonzero
component mask alone does not establish an operand access: a string destination
can have a STRING projection without being read. Gate explicit component reads
with `reads`, and writes/clears with `writes`, before constructing value histories
or uses. Binding recipes, failure continuations, callbacks and conservative
may-effects retain their separate contracts.

Numeric enums and masks are those in `binutils/include/rxdefs.h`; this package
does not assign another numbering. A proven value kill, a component write and
a failure-visible write answer different questions. Missing or UNKNOWN signal
knowledge must not become a non-failing assumption. `field(op,column)` exposes
the versioned low-level catalogue row for tooling; prefer the named methods.

Signal producers keep separate contracts: intrinsic events use `continuations`,
callbacks use `executioncontinuations`, and independent ambient events are not
restricted by an intrinsic NONE contract. Physical return callbacks cannot
resume after that RET or enter its departed procedure's handler; normal return,
outward exits and ABI/COPY/lifetime effects remain. This is native execution
contract integration, not a RET opcode permission list or scalar/flag coupling.

Typed one-based scalar attribute access is projected from the native
`RxOpAttributeContract`, not an opcode list in a consumer. Appended catalogue
columns 134–139 expose `attributekind`, `attributeobject`, `attributeindex`,
`attributevalue`, `attributecomponent` and `attributeflags`. Kind 1 is GET,
kind 2 is SET, and zero is outside this strict, no-growth family. Operand
selectors are one-based. Root attribute-count and register-index integer
dependencies remain separate from the selected child's component/flag access.

## Linking RXBIN images

Import `llrxlink` from `rxfnsl-rxas.rxbin` with `library.rxbin`. Create a
fresh `.llrxlink..job()` per output. Add each file with `input(path, bytes)`.
The path identifies the original file for selectors and diagnostics. The
bytes can hold several complete containers. Use `root(selector)`,
`include(selector)` and `omit(selector)` as needed. Each operation returns
1 on success. A failed input or link leaves the outputs empty and `error()`
reports the first failure. A link closes the job.

```rexx
options levelb
import rxfnsb
import llrxlink

main: procedure = .int
  job = .llrxlink..job()
  ok = job.input('main.rxbin',readbinary('main.rxbin'))
  if ok then ok = job.input('lib.rxbin',readbinary('lib.rxbin'))
  if ok then ok = job.link()
  if \ok then do
    say job.error()
    return 1
  end
  image = job.image()
  if writebinary('app.rxbin',image) <> <blen>(image) then return 1
  return 0
```

`link(strip_source, preserve_inline, enable_inline, gc_procs, keep_lines, compress_mode, big_endian)`
defaults to `(0,0,1,0,0,1,0)`.
Use `(0,1,1)` for a reusable library or `(0,0,0)` for an ordinary-call
comparison. `image()` returns one RXBIN 009 container (`cReXx009`), isolating
jump-table `.jtable` `BINARY_CONST` slots per module and setting `format_flags`
bits for `BIG_ENDIAN` (`bit 0`) and `STRIPPED` (`bit 1`). `map_text()` lists
the selected members, unresolved names and providers. `providers_text()`
projects external archive requirements. Mandatory core declarations in
`llrxascatalog` come from the build's `rxparse` and `rxinvoke` tables.

Selection and validation follow the [linker contract](../../docs/ai-context/RXLINK_LINKER.md).
Each source pool has a distinct relocation range. The job interns leaves by
kind and exact payload, then binds graph operands from their original graphs.
After a splice or removal of consumed seals it rebuilds the final graph and
RXTB task bindings. `accepted_sites()`, `modified_callers()` and
`unmodified_cleanup_ticks()` describe the edit. `work()` counts structural
visits through decoding, selection, relocation, graph binding and splicing.
Compression and final serialization are outside that counter.

## Cross-module RXI1 inline capsules and batch splicing

In-module procedural call expansion belongs to
[`llirinline` in `rxfnsl-analysis.rxbin`](ir-design.md#inline-resolved-procedural-ir).
For cross-module bytecode boundaries, `llrxi1capsule` and `llrxi1splice` in
`rxfnsl-rxas.rxbin` implement the Release 1 `RXI1` binary inline-capsule
producer, verifier, batch splicer and post-inline caller cleanup:

```rexx
import llrxi1capsule
import llrxi1splice

producer = .llrxi1capsule..service()
sealed = producer.seal_rxbin(callee_rxbin)
if <blen>(sealed) = 0 then do; say producer.seal_error(); return 1; end

sp = .llrxi1splice..service()                /* independent consumer */
registered = sp.register_sealed_rxbin(sealed)
if registered < 0 then do; say sp.last_error(); return 1; end
splice_res = sp.splice_rxbin(caller_rxbin)
```

`seal_rxbin(image, compress = 1)` accepts one RXBIN 009 module. It appends
one binary constant containing the `RXI1` capsule for each eligible local
procedure and identifies it through a tag-16 `META_INLINE` record in the
module's metadata chain. The symbol is the exposed name, or
`module#procedure` for a private procedure. Sealing again reuses identical
seals and refreshes changed capsules. An existing compatible seal whose
procedure has become ineligible causes an error. The result remains executable
on the native VM. Use
`compress = 0` to write an uncompressed image. On failure the method returns
an empty binary and `seal_error()` gives the reason.

`register_sealed_rxbin(image)` accepts either that image or a linked image
with multiple modules. After decoding the container through `llrxbin`, it
walks each module's metadata chain and checks the referenced constant's kind,
`RXI1` header and ISA digest. A matching seal goes directly into the registry
in amortized constant time. The consumer needs no callee instruction analysis.
The return value counts accepted seals. Zero is valid for an image with no
matching seals. A malformed image or metadata chain returns a negative result
with a diagnostic in `last_error()` and preserves the previous registry.

For in-memory analysis, `sp.register_module_result(svc.analyze_rxbin(image))`
continues to accept the producer's analysis result directly. For malformed
section contents, the analysis and splice results report the shared reader's
diagnostic under `LL_RXI1_IMPORT` and `LL_RXI1_SPLICE`, respectively.

`svc.analyze_rxbin(image, max_insns = 40)` inspects each local procedure in a
single-module `RXBIN009` image in `O(I)` time, demotes eligible balanced
read-only scalar `attrlink` spans to typed `attrget{i,f,s}` loads, expands
implicit-register forms (`inc0`..`dec2`) to explicit register operands, strips
dead numeric prologues, normalizes returns to per-exit assignments followed
by a shared continuation, and
seals eligible procedures of at most `max_insns` normalized instructions
(**default `40` inclusive**) into a compact binary `RXI1` capsule. The 36-byte
little-endian `RXI1` header carries `'RXI1'` magic, the 32-bit `isa_digest` of
the build's `llrxascatalog` fingerprint, arity, `max_formal`, `has_result`,
`ctx_mode`, `temp_locals`, `insn_count`, flags and bitmasks for numeric writes,
signal policy protection, formal mutations and local `refexpire` obligations.

The link job calls `sp.splice_cells(pools, modules, graph, providers)` on
decoded modules with one shared pool. The provider vector uses packed native
integers indexed by imported procedure ID. Zero means unresolved. Otherwise
the value is the selected definition ID plus one. The method stages cell,
frame, jump-table and metadata changes together, validates the result, and
replaces the exposed objects on success. The caller must rebind the graph
after edits. Capsule constants are stored in the seal's own namespace.
Preserving a seal relocates the metadata's symbol and binary references.
Expansion resolves the local tokens against the new caller. No text
disassembly or reassembly is involved.

The standalone `sp.splice_rxbin(image, max_growth = 160)` finds registered
capsules by name in a hash table. Both paths verify `'RXI1'` magic and
`isa_digest` directly on the 36-byte capsule header, validate the reserved
return slot once per decoded seal and evaluate structural, module-scope and six-duty
compatibility across every direct call site (`call`, `call1..call4` and
constant-loaded counted `call`) in one linear pass. To prevent medium setup
calls at the top of a procedure from exhausting the growth budget and starving
small hot-loop leaf helpers lower down, budget admission runs in **two `O(|sites|)`
linear tiers** over eligible sites within `max_growth` (**default `160` added
instructions per caller procedure**):

1. **Tier 1 (Small leaves, `insn_count <= 12`)**: admitted in lexical order
   first while within `max_growth`.
2. **Tier 2 (Medium bodies, `insn_count > 12`)**: admitted in lexical order
   within the remaining `max_growth` budget; excess sites retain their ordinary
   call and increment `rejected_budget_sites()`.

Callers with zero admitted sites bypass splicing and cleanup immediately (`0`
splice ticks and `0` cleanup ticks). Modified callers splice all admitted sites
in one pass and execute the four linear/bitset post-inline cleanup steps:

1. Read-only scalar `attrlink -> attrget{i,f,s}` demotion, constant `brflags`
   and integer-guard branch folding, EBB 4-slot redundant pure 2-operand `XTOY`
   forwarding (`<xtoy> rDst2, rSrc -> copy rDst2, rDst1`), bounded jump
   threading, forward CFG reachability pruning, fallthrough `br` elision, and
   `O(I + B + E)` natural-loop `ITOS_REG_REG` / `DTOS_REG_REG` LICM hoisting
   (`opt_hoist_loop_xtoy`, hoisting loop-entry-dominating conversions when
   `ctx_w == 0` and `rSrc` is loop-invariant via in-loop backedge retargeting
   and rewriting duplicate in-loop `(op, rSrc)` conversions to `scopy`).
2. Single-domain clobber-checked copy forwarding across `copy`, `icopy`,
   `fcopy`, `scopy`, `dcopy` and `bcopy`, `<copy/tcopy> rDst, rSrc; <2op-xtoy> rDst, rDst -> <2op-xtoy> rDst, rSrc`
   self-aliased conversion fusion over the 544-opcode union-only ISA (using
   `llrxascatalog.find()` cached opcodes rather than hardcoded slot numbers),
   and backward elimination of dead `null` and other dead writes using
   component and flag liveness. Retained counted and fixed-argument calls can
   read the old result components.
3. Single-block local borrow-ref elision (`refmake + reflink + unlink + refexpire -> link + unlink`).
4. Loop-cluster-extended `O(|F'| + R_temp)` 22-class single-domain bucket linear-scan local register compaction (keeping `.int`, `.float`, `.string`, `.decimal`, `.binary`, and `.object` registers strictly isolated by domain, leaving reference holders and multi-facet/polymorphic residuals non-recycled, and bounding `.locals` by per-domain live demand).

### Five approved inlining SHRUGs

| ID | Allowed change and retained observation |
|---|---|
| **SHRUG-TRACE** | Diagnostic TRACE may omit the inlined call/return frame boundary and describe transformed instructions and registers while preserving available `.srcstep` coordinates and executable TRACE effects. |
| **SHRUG-SIG-FRAME** | A signal inside an expansion reports the physical caller frame and PC with callee source coordinates where available; handler selection, payload and continuation follow the VM contract. |
| **SHRUG-SIG-DEAD** | Removing dead unobserved computations or dominated redundant guards may remove their trap; explicit `signal` and required live checks keep their effect. |
| **SHRUG-SIG-ORDER** | Hoisting invariant constants or forwarding pure typed copies may shift relative check PCs while preserving data/control dependencies and authored `sigcatch`/`sigtrap` boundaries. |
| **SHRUG-INTROSPECT** | Instruction counts, physical register numbers and PCs describe the transformed program; reflective parent-frame access is governed by `DUTY-REFLECT`. |

### Six assembly-time summary duties

1. **DUTY-REFLECT**: Rejects callees with nonzero `rxop_observation_mask(op)`
   (including `linkparent` and `metaloadcalleraddr`) or calls to reflective BIFs
   (`value`, `symbol`, `sourceinfo`), and bypasses callers that inspect their
   own frame reflectively.
2. **DUTY-NUMERIC**: Strips a dead numeric prologue to `ctx_mode = 0` when no
   subsequent instruction reads numeric context (`(ctx_read & 543) == 0`,
   including `STRPOS` / `rxfnsb.pos`). `ctx_mode = 1` (`CTX_DEFAULT_NUMSCI_18`)
   elides entry `numsci 18,1,1` inside default-18 callers and retains
   potentially signalling calls when caller numeric settings changed.
   `ctx_mode = 2` brackets non-signalling custom numeric writes with
   `getnum*`/`setnum*`, rejecting signalling custom numeric mutations.
3. **DUTY-SIG-POLICY**: Remaps balanced `SIGNAL_BLOCK` labels locally
   (`signal_protect_mask = 0`), brackets admitted unbracketed maskable policy
   changes (codes `2..31`) with entry `sigpush` and reverse normal-exit
   `sigpop` (relying on VM `stack_marker` unwind on handler branches), and
   rejects `KILL` policy edits or unbalanced CFG save stacks.
4. **DUTY-REFLIFE**: Appends `refexpire` at the single normal exit for
   non-signalling callees that create references to owned locals, and rejects
   potentially signalling callees with local reference creation. A surviving
   call can also capture a reference to a local actual or one of its
   attributes and then unwind. Retain the owning frame in that case, both
   when sealing and when accepting previously sealed capsules. A formal
   write mask does not prove absence of capture. Zero-argument calls and
   calls forwarding only caller-owned arguments do not create this duty.
   After a nested call is eliminated, resealing checks the resulting body.
5. **DUTY-ALIAS**: Binds borrowed formals `a1..aN` directly to caller actuals
   (preserving `arg expose` and recording direct/attribute mutations in
   `formal_write_mask`). An aliased destination such as `call1 r0,f(),r0`
   must preserve actual reads before the result write. A register return
   transfers the value, a literal updates its component, and a void return
   writes no result. At each normalised return the splicer maps the reserved
   result slot to the caller's destination. This keeps a whole-register
   `COPY` or typed `LOAD` on the exit that performs it. A shared exit copy
   would overwrite untouched components. Two-operand `CALL` clears the
   destination before entry.
   That clear can remain observable on a void return, through an untouched
   component, or when a signal precedes a result write. The producer requires
   **zero active Tier-1 links** (`link`, `attrlink`, `linkarg`,
   `reflink`) across any catchable instruction (`(executioncontinuations(op) & 14) != 0`).
6. **DUTY-MODULE-SCOPE**: Rejects cross-module expansion when the capsule uses
   module globals, belongs to a module with an initializer, or calls a
   module-private procedure (`(flags & 14) != 0`).

## Maintained checks and current boundary

[`langtools/tests/library/ts_llrxas.crexx`](../tests/library/ts_llrxas.crexx) supplies independent target examples,
live-frame reduction, inclusive interference, resets/origins, windows, TRACE
locations, unknown signals, loops, corrupted assignments and atomic refusal.
[`langtools/tests/library/ts_llrxi1.crexx`](../tests/library/ts_llrxi1.crexx)
independently verifies `STRPOS` `ctx_mode = 0` dead-`numsci` stripping, exact
handwritten RXAS splice witnesses, the default `max_insns = 40` boundary (`39`
and `40` admitted, `39` rejected at explicit `28`, `41` rejected at default
`40`), two-tier `max_growth = 160` small-leaf-first budget admission, zero-tick
unmodified-caller bypass and `O(1)` tampered-digest seal rejection.
[`ts_llrxlink`](../tests/library/ts_llrxlink.crexx) checks the public link
job, projection failures, shared leaves, task binding, two-hop splicing
and structural work growth. The [CLI parity suite](../rxlink/tests/check_llrxlink_parity.crexx)
compares native and Rexx links and runs off/on witnesses on the available
VMs, including three packed jump-table layouts and relocated TRACE operands.
The native `tests/test_rxop_metadata.c` remains the owner of metadata alignment,
component and signal checks. The maintained native flow fixtures, including
`storage_identity_flow.rxas`, `signal_contract_runtime.rxas`,
`successful_guard_flow.rxas` and `swap_round_trip_flow.rxas`, retain their native
ownership and are the crosswalk for shared contracts.

The initial allocator deliberately retains conservative execution profiles for
complex ownership and exceptional control. This is a reusable target facility,
not a claim that all C/B/G compiler paths have optimal frames or that full
compiler, platform, delivery or performance qualification is complete.
