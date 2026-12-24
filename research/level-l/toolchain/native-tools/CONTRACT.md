# Retained native adapter contracts

These research contracts describe source retained for review. The ordinary tools
do not expose these experimental commands. See [README.md](README.md) for the
current build and replay limit.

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
