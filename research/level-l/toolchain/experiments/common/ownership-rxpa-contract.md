# One-shot ownership RXPA research boundary

This is the first bounded STEP03 cell in the existing toolchain PLAN. It uses
the maintained native ownership equations and scheduling from one shared core.
The original C CLI and array/packed Rexx controls remain separate baselines.
The provider imports actual frozen facts; no fixture name or size preset selects
its answer. Full compiler source/profile/action decoding remains outside scope.

## Request, capabilities and limits

Private `rperfownership.solve(request=.binary)` returns an owned binary snapshot.
`rperfownership.capabilities()` advertises version 1, five facets, both schedules
and both root-index policies, and the bounds below. These are uninstalled
research contracts, not a stable native ABI or new VM/SDK service. LLVM is not
a dependency. The artifact/provider identity is `rxrperfownership.rxplugin` /
`rxrperfownership`; its imported procedure namespace is `rperfownership`. The
`rx` artifact prefix follows existing native-provider discovery. The optional
provider's absence fails explicitly; the consumer
does not silently substitute another backend.

All fields are canonical little-endian u64 words. Dimension, option, identity
and counter fields must fit nonnegative signed 64-bit integers; owner/revision/request IDs are
positive caller provenance. They are echoed and checked syntactically, not
proof of a live compiler owner, current revision or retained-handle authority.
The complete request is one immutable value snapshot for this call.

The request has 16 header words, in order: magic `RPOWN001`, version 1,
header_words 16, total_words, owner_id, revision, schema_id 1, request_id,
key_extent N, roots R, aliases A, payloads P, copies C, algorithm (0 sweep / 1 worklist),
index (0 linear / 1 dense), counts (0/1). Then follow R root rows of 7 words:
`(bank, index, I, P, V, W, C)`. Each root carries the five-facet tuple
`(I, P, V, W, C)` from the [ownership contract](ownership-contract.md). Alias, payload and COPY edge families follow in that order;
each row has destination ordinal, source ordinal. Ordinals identify the supplied
root rows, not native handles. NODE normalization is inserted once per root
after aliases and before payloads, exactly as in the maintained kernel.

Admission checks the entire length/version/schema/options before allocation or
address arithmetic. Require `1 <= N <= 4096`, `1 <= R <= N + 1`, banks 1/2 with indices
`0..N - 1`, bank 3 with index 0 and at most one exposed root, unique keys,
facets in `0..2`, and edge endpoints in `1..R`. Unowned roots must have
`V = C = 2`. Task count `T = A + R + P + C` must satisfy `T <= 4R`. With
E exposed and O owned roots, the exact dependency bound is
`D = 7A + 2R + E(1 + 3O) + P + C <= 16R + 16`. Unsupported projections refuse explicitly.
The importer performs the same root census and ordered endpoint lookups on
the supplied keys; it does not replace these operations with unchecked ID copies.

The five finite facets change at most `10R` times. Worklist activations are
bounded by the initial T tasks plus `2D` notifications (dedup can reduce them);
sweep iterations are bounded by `10R + 1`. Exposed-node scans remain explicit. No new per-node policy framework or
unproved linearity claim is introduced. Capabilities are 16 words: magic
`RPCAP001`, version 1, request header words 16, reply header words 16, counter
words 17, facets 5, maximum N 4096, maximum R 4097, task multiplier 4, dependency
multiplier 16, dependency constant 16, algorithm mask 3, index mask 3, one-shot
capability 1, retained-session capability 0, and reserved 0.

## Reply and independent checks

The success reply has 16 header words: magic `RPOUT001`, version 1,
header_words 16, total_words, echoed owner/revision/schema/request IDs, R, T,
actual dependency count (0 for sweep), A, P, C, counter_words 17, and option bits
(worklist 1, dense 2, counts 4). Next are 17 counters: census probes, edge probes,
lookups, creates, node/alias/payload/COPY applications, exposed probes, facet
changes, sweeps, pushes, pops, dedups, dependency visits, snapshot cells and
dependency arcs. Finally come `5R` final facets, one `(I, P, V, W, C)` tuple per root in
census order.
Disabled event counters are zero; structural dimensions remain authoritative.

The Rexx consumer and direct-C bulk control construct the same maintained
forward/reverse/feedback fact packets and check every returned cell against the
independent oracle in the [ownership contract](ownership-contract.md). Mutated seeds/edges and a small
nonpreset fact request check that actual facts influence the result. Digests
alone are insufficient. Direct bulk executes the same checked packet import,
core, export and cleanup function used by RXPA. Preparation, export and caller
oracle costs stay visible; the historical direct CLI has different duties.

## Lifetime, refusal and publication

Every call owns its native root/task/dependency/queue state. Request pointers
and RXPA value handles are borrowed only during the synchronous call and are
never retained. Import all facts and finish the independent native reply before
publishing anything. Release partial or complete owners on every path; malformed
input and allocation failures must not call exit/abort or expose partial facts.
Validation errors raise INVALID_ARGUMENTS; allocation/internal failures raise
FAILURE through the existing RXPA mechanism.

The adapter never preclears RETURN. On success it calls SETNATIVEPAYLOAD once
with the complete reply and frees its native buffer after that call. The current
setter clears its destination before allocating replacement storage; a direct
reused native RETURN therefore has no allocation-failure atomicity guarantee.
No new VM/SDK API is added to hide this limitation. The Rexx consumer stages a
fresh candidate and commits last-good output only after complete validation.
Inspect its emitted CALL destination and test argument/result aliasing rather
than assuming return-slot isolation. Normal validation failure performs no
setter and must preserve the input and last-good caller data. Export allocation
failure may damage only the explicitly staged candidate under this usage.

Focused checks cover truncation/version/options/bounds/duplicates/facets/edges,
full cell and deterministic-counter parity, seed/edge influence, independent
owned replies, validation failure then successful retry, last-good preservation,
argument/result aliasing, repeated fresh calls and explicit provider absence.
Native cleanup gets source review and the selected focused execution checks;
this does not assert unrun allocation-fault or sanitizer qualification.

This one-shot cell measures import/solve/export/cleanup first. STEP03 retained
session reuse, explicit close/stale-handle checks and cross-edit preservation
remain OPEN in the authoritative plan. No unused payload object is introduced.

## Comparison boundary

`ownership-bulk-direct` and `ownership-rxpa.crexx` share the fixture/options
`--size 8..4096 --case forward|reverse|feedback --algorithm sweep|worklist
--index linear|dense --counts 0|1 --iterations 1..4096 --checks 0|1`. Focused
controls run after the timed batch. The independent full-cell and structural
counter checks run inside every timed owner. Packet dimensions and row order
match the original fixture; provider code does not receive a fixture selector.

The direct control additionally selects `--boundary matched` (default) or
`--boundary raw`. Matched explicitly captures the input, publishes a separate
reply and commits a separate checked caller result. These allocations/copies
correspond to the Rexx VALUE call, RXPA byte publication and caller staging
duties. Raw retains the owned process reply directly and is a lower-bound
reference for the shared checked packet function. Both use the same core,
optimisation and symbol visibility. The saved historical native executable
remains the original low-level anchor: extracting CLI helpers into separate
translation units and adding controlled allocation errors can change inlining
and native cost, so the new shared CLI is a drift control rather than a
replacement historical baseline.

`batch.wall.us` includes all owners, packet construction, input capture/import,
solve/export, caller oracle, checked publication and cleanup. `first.owner.us`
is the first owner within that total; `first.native.us` is only additional
first-call attribution. This is a single interval and the Rexx clock service
overhead can dominate it; it is not a decisive native-call cost. The primary
comparison uses adequately batched inclusive totals with inner per-phase
timers absent. The B first call can include provider resolution and
initialisation after process/image startup; runtime startup that precedes main
is outside these clocks. `steady.wall.us` subtracts the explicitly reported
first owner and covers the remaining fresh owners. Do not silently discard the
first call or compare first-call and steady scopes. Normalise batch totals by
iterations, and steady totals by iterations minus one only when at least two
owners ran. One-shot owners are always fresh; steady does not imply retained
analysis reuse. Native nanosecond and Rexx integer-microsecond clocks have
different resolution, so use adequately batched inclusive observations and
withhold ratios for unresolved tiny intervals.

This bounded kernel is non-representative of the performance portfolio. It
compares one admitted ownership projection, and does not close complete
compiler construction, replacement or RXIR delivery criteria.
