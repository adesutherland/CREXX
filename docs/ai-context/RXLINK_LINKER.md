# cREXX Linker Architecture (`rxlink`)

The `rxlink` tool combines one or more assembled `.rxbin` modules into a linked image that keeps module boundaries while deduplicating compatible constant-pool leaves into one shared pool.

## Purpose

Use `rxlink` when you want to:

- bundle a root module with the providers it needs
- turn a loose module set into one deployable linked image
- shrink downstream `rxcpack` / wrapped artifacts by removing duplicated pool entries
- optionally strip source/TRACE debug metadata from deployable images

This is now the normal native-packaging route for the shipped drivers too:
`crexx`, `crxc`, `rxpp`, and related wrapped tools link a deployable image
first and then pass that linked image to `rxcpack`.

`rxlink` is not a replacement for the VM loader. The output still contains multiple module records, and `rxvm` still performs the final runtime link/load work.

Procedure-level `.inlinedprivate rK,"exact-provider",gN` declarations retain
private provider storage through typed executable `META_INLINED_PRIVATE`
records (RXBIN007 feature bit 10). Selection uses the exact input module name,
never a basename or public export. The provider must exist uniquely and contain
`gN`; omission, ambiguity and an invalid global index fail before publication.
The linker seals the provider image identity and remaps both its selector and
owning procedure reference into the output pool. Relinking resolves an existing
seal within its original image before assigning new output ordinals. Source
and compiler-inline stripping preserve this ownership metadata. This adds no
initializer execution: readiness/poison/cycle remains a separate inliner proof.

`main() .locals=N .entry=program-default` emits typed `META_ENTRY_STATE`
(RXBIN007 feature bit 11, version 1, kind 1). The owning local PROC and entry
address are validated by the codec. Linking preserves and relocates this
runtime contract, including when stripping source/compiler inline metadata.
More than one selected marked main is ambiguous. The native linker rejects
an input in which that same PROC is also a module initializer through the
shared typed RXBIN validator. Program and initializer roles remain distinct.
The native linker also rejects
executable procedure targets that resolve locally, through an import, or through
an exact sealed image binding to marked main; the same check runs before and
after its trusted inline service. Handler targets use the canonical P-operand
rule. This metadata grants no permission to clone code.
At runtime the existing `rxvm_run` and `rxvml_run` supply checked program entry; ordinary
`rxvm_call` and child entry reject before initialization/preparation side effects.

`-E encoding` selects the external page for control files, link maps and
provider-requirements text before those files are opened. The shared platform
codec supplies the seven beta 3 native selectors; desktop behavior remains
UTF-8. RXBIN inputs and output remain raw binary bytes.

## Native-provider requirements

Selected `META_PROVIDER` records are preserved and checked against their
matching `META_FUNC` signatures. `rxlink` rejects the same callable when inputs
associate it with different stable providers, return types, or argument
signatures. Requiring-module provenance is retained for diagnostics.

Use `-p requirements-file`, or `PROVIDERS requirements-file` in a control file,
to write the packaging projection without loading native code:

```text
CREXX-RXPA-REQUIREMENTS 1
required<TAB>provider<TAB>callable<TAB>return-type<TAB>arguments<TAB>module
```

This is the authoritative input to `crexx -native`. Each provider value is the
canonical artifact stem: native packaging prefers `<provider>.a`/`.lib` and
falls back to the historical `<provider>_static.a`/`.lib` name. A native
package therefore does not maintain a second hand-written provider list.

Mandatory VM-core bindings (`rxparse` and `rxinvoke`) retain their provider
identities in the linked `META_PROVIDER` records and link map. They do not
appear in the external-archive projection. Binutils compiles the runtime
owners' existing `DECL_ONLY` tables once for both compiler imports and linker
classification; there is no second signature list or separate core-provider
archive. The linker checks provider id, callable, options, result and ordered
arguments against that catalogue. The shared RXPA signature equality retains
argument names and modifiers while normalizing whitespace and `[]`/`[*]`.
A claimed core id or callable with an unknown/conflicting contract fails
linking. Ordinary external-provider requirements remain unchanged.

## Packaged bytecode autoload hints

Selected `META_AUTOLOAD` records are runtime convenience metadata. `rxlink`
remaps and preserves their callable-symbol and packaged-filename-stem
references, but does not use them to discover linker inputs. Explicit link
inputs and ordinary symbol/signature selection remain authoritative.

It is safe to retain a hint whose provider has been selected into the linked
image. At runtime the VM links all explicit and embedded modules first and
follows only hints attached to callables that are still unresolved. Thus a
deployable linked image does not reopen or duplicate a dependency merely
because the original separately compiled consumer recorded its package stem.

## Module initializers

Selected `META_INITIALIZER` records are runtime contract metadata. `rxlink`
checks that each record names a local `META_FUNC`/procedure with `.void` return
and no arguments, remaps its symbol and procedure references into the output
pool, and preserves metadata order. Initializers do not make their procedures
exports or selection roots.

Linked images retain their individual module records. This is essential for
the once-per-mutable-module-instance state machine: multiple initializers in
one module retain declaration order, while the VM can still initialize and
poison each module overlay independently. Source and inline stripping never
removes initializer metadata.

## Output Format

RXLINK reads and writes only RXBIN 007. The complete toolchain moved atomically;
006 inputs are rejected and rebuilt rather than decoded through a compatibility
path. The format and semantic graph design are in
[RXBIN_007_SEMANTIC_GRAPH.md](RXBIN_007_SEMANTIC_GRAPH.md).

The 007 output is one fixed-width sectioned container with a module directory,
module instruction ranges, shared constant/canonical metadata data, and one
image-wide semantic graph. The current shared-pool/module record stream is not
carried forward.

Milestone 1 retains metadata-driven module selection. For the selected modules
RXLINK rebuilds canonical text-backed type/member/callable/factory
nodes, preserves declaration origin, assigns new image-local dense IDs,
rewrites graph-bearing instruction references, and rebuilds every adjacency,
name, declaration, dispatch, callable, factory, and provider index. It never
concatenates module-local indexes.

Callable imports compiled without their provider may carry `.unknown` in a
return or parameter type. When the selected defining module is linked, RXLINK
refines only those unresolved imported fields from the definition. Known types,
arity, and parameter flags remain strict contracts, and duplicate definitions
remain errors.

Source-import class stubs must therefore preserve `expose` on writable
arguments when they emit their imported `META_FUNC` projection. The compiler's
callable registry and call ABI already retain that property; dropping it only
from the emitted projection creates a false reference-mode conflict when
RXLINK rebuilds the graph. RXLINK continues to reject a genuine value/reference
mismatch and adopts the selected definition's complete descriptor and
procedure reference only after the import contract matches.

The common `rxbin` graph library owns structural merge, remap, validation, and
fast rule-neutral traversal. Future language-policy adapters may decide
inheritance, assignability, override/default conflicts, and provider selection
without embedding those language rules in RXBIN itself.

## Selection Model

Inputs are read as a container stream, so one input file may contain a linked
multi-module container or concatenated standalone library containers. Module
selection then happens in this order:

1. apply `OMIT`
2. apply `INCLUDE`
3. apply explicit `ROOT`
4. if no roots were chosen, select modules containing `main`
5. if there is still no root, select modules from the first input file
6. walk imports, exact sealed inline/procedure/global references, `srcfprocsel`
   interface references, and interface relationships to pull in required providers
7. reject duplicate selected exports

Selectors match by:

- full module name
- basename
- filename stem with trailing `.rxas` removed
- `input_path::member`

Existing feature-gated `INL1`, `QGR1` and `QPR1` operands retain the identity of
their original RXBIN image graph and member. Those typed dependencies retain
private providers without an export, and an omitted/missing original provider
is an error. Relinking precomputes the complete selected-module map, validates
each old recipe against its procedure operand, then rewrites module/procedure
ordinals through that exact original owner. A new root or a same-name private
procedure cannot rebind them; separate input images with old member zero stay
distinct. Self-relative globals remain self-relative. Unsealed foreign operands,
invalid ordinals and recipe/procedure disagreement are rejected before output
publication rather than repaired by resealing.

The optional inline service applies that same original-image identity rule
before disassembling a previously sealed input or discovering its direct call
bindings. It validates old recipe/procedure agreement and exact selected
providers, then uses bounded private module views with rebased typed leaves;
the input modules and ordinary binary constants remain unchanged. Existing
procedure/metadata offsets and semantic graph operands stay owned by the input
snapshot. Only the checked inline operand references in the private instruction
view change. Missing or ambiguous old providers reject before invoking the
service, and failed reprocessing preserves the prior output. A successful
candidate is sealed against the final selected image, while an unchanged
member still follows ordinary relocation from its original owner.

## What The Linker Reads From Metadata

### Compiler-prepared native splicing

`--inline-prepared` opts into one native relocation generation after ordinary
module selection, constant relocation and semantic-graph construction. It does
not invoke the stopped general inliner or the optional B/L service. The normal
link path remains the default. `--inline-policy never` disables expansion;
`all-legal` considers eligible original calls within the fixed bounds. The
default policy uses the existing explicit `CREXX_L_INLINER_HOT` selectors:
`0/procedure/call-ordinal[;...]`, with selected root image zero and one-based
ordinals counting original invoking calls in that local procedure. No profile
or automatic hotness inference is implied. Selectors must identify original
sites uniquely; a missing site is an error. Prepared carrier procedures and
newly cloned calls are not another expansion generation.
These are physical call ordinals in the selected assembled input, including
retained/dynamic invoking calls, rather than source-call or IR operation IDs.
Same-start aliases name the same physical inventory. With no explicit hot site,
the default policy does no optional body/control analysis; `never` likewise
leaves optional forms unconsumed.

The language-neutral optional producer convention uses the existing
`META_INLINE` envelope:

```rxas
.meta "qualified.normal.callable"=".inline" "LP1;prepared=llp2;arity=2;result=1"
```

The symbol resolves to the exact normal callable in its original selected
provider. `prepared` names one local ordinary RXAS procedure in that same
provider; `arity` is its fixed supplied-slot count, including optional positions,
and `result` is zero for a void result or one for a value. The independent
ordinary signature must agree; reference/exposed and vararg formals are not
this normal form. No new RXBIN record or opcode is involved. Native RXC's I4–I7
recognizer ignores LP1, preserving its independently valid ordinary call.
Unknown optional versions provide no expansion; malformed or inconsistent LP1
fails before output publication.
An entry-only program procedure cannot provide either side of an LP1 binding;
its existing `META_ENTRY_STATE` child-call restriction remains authoritative.

LP1 is a trusted compiler calling convention. `a1..aN` are stable borrowed
actual pointers and retain their ordinary presence flags. The producer reads
them only for required by-value/presence ingress into fresh owned locals; it
does not write/rebind them or capture escaping identities. Repeated actuals
retain their aliases. `a0` is solely the captured result receiver, written by
the producer's return COPY after ingress; it never denotes the private argument
count. Thus result/actual aliases are valid. All early returns branch through
compiler-owned cleanup to one final void RET, the removable splice seam. A
CALL without a result receiver omits only the prepared result COPY, matching
ordinary ignored-result RET. A two-operand result CALL retains its exact NULL
ingress. Counted calls use the bounded count-final producer form: its literal
count definition follows every possible integer writer, callback and control
entry; status-only SETTP instructions may follow it. When this fact is
unavailable, the ordinary call remains with `dynamic-count`; this reason does
not assert that the actual count varies at runtime. CALL1–CALL4 and fused call prefixes use the canonical
opcode calling/relocation recipes and preserve prefix-before-capture order.

The producer owns numeric setup/restoration, lifetime and signal cleanup,
including existing executable inline-exit metadata where required. Integer
bodies do not acquire a numeric save stack merely because the normal compiler
entry installs defaults. The linker checks structural bounds and obvious
calling-convention violations; it does not infer language semantics or solve
signal/alias paths. Removing a cross-module CALL must not skip reached module
initialization: a foreign provider with module initializers retains its call.
Borrowing a foreign provider with initializers is likewise unavailable because
frame-entry borrowing could advance initialization. The already-active caller's
own module does not introduce that foreign ingress. The current G producer has no authored initializer
surface; other producers must meet the same published contract.

Splicing remaps fresh owned locals, borrowed global suffixes, actual/result
slots, labels and binary jump-table targets. It preserves executable cold
actions, source/TRACE records and logical inline frames with fresh identities.
Fresh clone-owned locals form a prefix of size C: original R coordinates shift
by C, including an existing borrowed suffix. New borrowed slots of size K follow
that original R bank, so original G/A coordinates shift by C+K. Without K every
original packed call window therefore stays contiguous. When K or a prepared
actual map breaks contiguity, a plain counted CALL with a proven count 1–4 and
an exact selected bytecode target may use the existing explicit CALL1–CALL4 ABI.
That fallback cannot cross a foreign initializer capture checkpoint. Other
unrepresentable windows retain the affected prepared or borrow-introducing
edit with `prepared-window-layout` or `caller-borrow-window-layout`; they do not
discard unrelated scalar expansions.

Identical-layout same-start PROC aliases share one emitted instruction interval;
every alias header and required private-global entry binding receives the same
frame growth. Different local/owned/private-binding layouts retain the selected
shared-interval calls with `caller-alias-layout` or `prepared-alias-layout`.
An expansion introducing executable inline regions into multiple local aliases
retains its call with `caller-alias-cold-owner`: those regions bind an exact
runtime PROC owner, and the current codec does not represent overlapping sibling
range copies for separate alias owners. Ordinary scalar alias expansion remains
available. This is an exact executable ownership limit, not signal-origin proof.

META_REG stores a packed physical coordinate regardless of its option spelling.
R-source TRACE `value_ref` is also physical; `register_type` is a presentation
hint and stays unchanged. Both metadata-only observations participate in global
borrowing even when no executable operand reads that global. Executable inline
exit operands retain their separate explicit bank/index contract.
Private bytecode child calls use exact sealed QPR1 targets; native/unresolved
children acquire the caller import and provider/autoload metadata they require.
Original selected modules/dependencies remain retained. The common semantic
graph is rebuilt once after all splices, with operands remapped from one exact
old graph owner. No forwarding procedure or nested expansion is introduced.

One request admits at most 32 sites, a 4096-cell prepared body and 32768 cells
of total prepared-body growth, and has a cumulative 1M-work/64MiB adapter
allowance. These are refusal/growth bounds, not performance claims or whole
native-linker memory accounting. The ordinary common graph builder and RXBIN
writer retain their own ownership. Successful selected/retained reasons and the
adapter ledger publish only alongside successful linker output.

`rxlink` does not need all metadata equally:

- `proc_head` is used to find procedures and detect `main`
- `expose_head` is used to discover imports and exports
- `meta_head` is scanned for `META_INTERFACE` and `META_IMPLEMENTS` so interface definitions and implementations pull each other in
- the instruction stream is scanned for `srcfprocsel` descriptor strings so
  modules referenced only through runtime interface-factory lookup are still retained
- the instruction stream is scanned for `srcmethodsel` member names. Because the
  receiver's concrete class can be known only at runtime, modules that expose
  or declare a matching member name are selected conservatively.
- selected class/interface contracts are then checked against callable
  descriptors so a provider with the right name but wrong return or argument
  signature is rejected before output is written.

The linker preserves the metadata chain in output because the VM and tooling
still consume it at runtime. This includes packaged bytecode autoload hints;
they are transport metadata, not linker discovery instructions.

Task metadata is also runtime contract metadata. `.task1`, `.task2` and
`.task3` entries carry an 80-byte sealed binding containing image digest,
callable id, signature digest and the optional adapter callable slot. Because
RXLINK rebuilds and renumbers the semantic graph, it must regenerate these
bindings from the linked graph rather than copy module-local bytes. Kind `2`
relocates the receiver `from_channel` factory and kind `3` relocates the
`.taskwork.run` method. Missing, malformed, stale or signature-incompatible
bindings fail the link; they are never weakened to procedure-name dispatch.
An imported task call contains the deterministic 80-byte relocation
placeholder but does not duplicate the defining module's `META_TASK_TARGET`.
The RXBIN writer therefore reseals both the metadata binding and every matching
placeholder constant across all selected constant pools. This is required for
separately compiled task-method clients: copying the defining module's old seal
would retain the wrong final graph digest, while leaving the use-site
placeholder would fail the `RXTB` magic check.

## Constant-Pool Rewriting

Leaf constants are deduplicated across selected modules when their serialized bytes match:

- `STRING_CONST`
- `BINARY_CONST`
- `DECIMAL_CONST`
- `FLOAT_CONST`

Structured constants are rewritten into the shared pool with all referenced offsets updated:

- procedures
- exposed register/procedure entries
- metadata entries
- instruction operands that point into the pool

Instruction rewriting derives its operand count and kind from the canonical
variable-length opcode signature. Linker scans and remaps therefore have no
three-operand format switch; wide instructions retain every inline operand
while constant and graph references are rewritten normally.

## Strip Support

Current conservative strip support has two independent axes:

- CLI: `-s`
- control file: `STRIP SOURCE`
- CLI: `-i`
- control file: `PRESERVE INLINE` / `STRIP INLINE`

`STRIP SOURCE` removes:

- `META_SOURCE_STEP`
- `META_TRACE_EVENT`

Trace-event metadata is source-level debugging metadata. Without source-step
anchors, classic `TRACE` value events are not coherent enough to keep in a
deployable stripped image, and they may still expose variable names, compound
names, constants, or live values. Keep the linked image unstripped when TRACE,
RXDB source stepping, or source-level diagnostics are needed.

Inline-body metadata is different from runtime contract metadata. It is useful
to libraries consumed by `rxc`, but it is not needed once a final linked image
has been built. `rxlink` therefore strips `META_INLINE` by default. Use `-i` or
`PRESERVE INLINE` only for diagnostic/tooling builds that need to inspect the
inline transport after linking.

It intentionally does not remove runtime contract metadata such as:

- `META_CLASS`
- `META_ATTR`
- `META_INTERFACE`
- `META_IMPLEMENTS`
- `META_MEMBER`
- `META_INITIALIZER`
- `META_INLINE_REGION`, `META_INLINE_RANGE` and `META_INLINE_EXIT`
- sealed `.task1`/`.task2`/`.task3` bindings

That keeps interface/class dispatch and metadata-aware tooling behaviour stable while still removing source text/file path payloads and source-level TRACE value metadata.

Executable inline exits require RXBIN 007 feature 12. They are independent of
diagnostic inline frames/maps and survive both source and compiler-inline
stripping. Shared-pool linking relocates the region's owning PROC reference;
code coordinates and typed r/g/a indices remain module-local. Relinking retains
fragmented ranges, phase/order and every numeric/lifetime/binding operand. The
checked codec rejects invalid ancestry, cross-procedure/overlapping sibling
ranges, action phases/orders and owned-base bounds before output publication.

## Control Files

Supported directives are:

- `INPUT path`
- `ROOT selector`
- `INCLUDE selector`
- `OMIT selector`
- `OUTPUT path`
- `MAP path`
- `STRIP SOURCE`
- `STRIP INLINE`
- `PRESERVE INLINE`

## Testing Guidance

When changing `rxlink`, keep three layers of coverage in mind:

1. format tests: shared-pool/shared-module record layout
2. behavioural tests: linked images run correctly through product `rxvm`; add
   the concrete `rxbvm`/`rxtvm` dispatch contract only for execution-image or
   dispatch-sensitive changes
3. toolchain tests: `rxdas` can still disassemble linked images, including stripped ones

For broader confidence, the runtime `_opt` path is now wired through linked
images in normal `ctest` coverage. For a focused rerun, use:

- `cmake --build <build-dir> --target qa-prep-linked-opt-runtime`
- `ctest --test-dir <build-dir> -L linked_opt --label-exclude
  '^performance-measurement$' --output-on-failure`
- `cmake --build <build-dir> --target linked_opt_sweep`

The first two commands expose preparation and execution as separate stages;
`linked_opt_sweep` is the convenience target that performs both in that order.

Be conservative with stripping. If a proposed change removes anything beyond
the current source-level debug set (`META_SOURCE_STEP` and `META_TRACE_EVENT`),
verify both runtime contract lookup and metadata introspection in `rxvm` before
assuming it is safe.
