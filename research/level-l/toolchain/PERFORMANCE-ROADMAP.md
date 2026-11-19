# Level L performance roadmap

This is the sole active Level L performance backlog. Adrian approved this reset
on 19 November 2026, starting from the repaired `4de22fb23` baseline. It replaces
the previous generation, optimiser-tuning, threshold and warning-campaign queues
in [PLAN.md](PLAN.md). Their unfinished performance gates are **retired,
not passed**. Existing implementations, independent fixtures, frozen inputs and
language, correctness, lifecycle, resource, platform and delivery contracts remain.
The toolchain and compiler plans retain those nonperformance authorities.

## Outcome and boundaries

Make inclusive compilation practical and demonstrate worthwhile generated-program
improvement on real admitted workloads with the selected optimisations enabled.
Separate preparation, compilation and generated-worker execution. Use a small
maintained fixture for short diagnosis cycles, followed by a medium representative
module before commissioning a full self-build. Another generation campaign is
not an automatic continuation of the retired queue.

Retain a useful Level B baseline with optional native capabilities, following the
approved RXIR/LLVM delivery strategy. Share semantic contracts and algorithm
owners; do not require full parity between every backend. LLVM provider packaging
is a separate delivery track and is not a prerequisite for an independent native
codec experiment. No new public format, ISA, language or ABI is selected here.

Source/TRACE information supplies runtime tracing, debugging and source-line
lookup. Preserve those duties throughout transformation and final publication.
Diagnostic PC-to-source and register-to-name associations may be partial after
optimisation: reuse available origin/relocation information, otherwise omit the
association or report unknown. A reasonable source mapping does not require
exact unoptimised correspondence, retained computations or new semantic proofs;
never advertise a stale value through a reused register. Executable TRACE,
SIGNAL and semantic source operations retain their ordinary effects. The
[RXAS design contract](../../../langtools/doc/rxas-design.md#diagnostic-trace-and-optimization)
owns this distinction.
The suggested compact representation with directly indexed side structures is
an **evaluation hypothesis**, not an approved representation or implementation.
Do not infer redundancy from record volume or absence of executed TRACE events.

## Current approved increment

**Scope correction:** the native LLVM/RXPA path is the delivery priority.
Continued performance tuning of the interpreted assembler is not current work.
The completed LP-10/11/12 repairs improve the retained B baseline and shared
analyses; they do not implement or qualify the LLVM-backed assembler. Do not
treat those named repair approvals as renewal of the rejected interpreted
performance programme. LP-13 is parked. Preserve the completed code and
independent controls; Gen1 remains cancelled. The approved basic-B/optional-native
capability boundary remains, without a requirement for full backend parity.

Adrian approved working through LP-03 TRACE/source evaluation, the remaining
LP-02 LOAD/resize failure qualification, and LP-09 census overflow diagnosis,
in that order. Evaluate alternatives before edits, preserve runtime behavior,
and measure each selected fix separately. The selected native repairs are
qualified on the development host; the qualified positive module-name cache
is committed.
Further runtime procedure-cache work is parked as an unqualified prototype;
the subsequent bounded compilation profile covers the maintained RXIR C
condition fixture, CURRENT/all rich cleanup and physical level 2. Its principal
finding is physical typed-copy proof demand, described below. No further
runtime cache or full generation campaign is selected.
The first LP-10 demand-order repair is locally qualified on this fixture;
remaining physical and rich-stage defects are still open, not feasibility proof.
LP-11 compare/branch proof demand and LP-12 completed ownership-fact reuse now
have qualified first local repairs. Supported positive rewrites and required
observations remain; each repair was measured separately on the same fixture
with CURRENT/all and physical level 2, followed by a remaining-cost review.
Reuse ordinary prepared Release inputs and focused controls; medium-workload
useful performance remains open and no full self-build is commissioned.
A pipeline-wide compact representation or
sidecar remains an unselected option; runtime lookup indexes reuse existing rows.
Use focused maintained controls and ordinary Release comparisons, retaining
broader initiative acceptance. Gen1 remains cancelled.

The separate TRACE runtime control exposed a material metadata-search cost.
Ordinary native sampling identifies METALOADDATA's canonical prefix traversal,
separately from required result materialisation. Reliable census diagnosis is
therefore a supporting dependency of the TRACE review rather than a reason to
stop it. Its registered-address reuse reproducer fails before the repair and
passes afterwards; the real C fixture again produces complete profile views.

**LP-09 checkpoint:** initialise all census-visible fields before the first
possible registered-address snapshot in `value_init`. **Duty:** preserve the
ordinary empty-value state, live-value/reset observations, payload cleanup and
counter saturation for genuine overflow. **Weakest fact:** fresh raw storage
has no valid lengths or object type until initialised; census entries are keyed
by reusable address. **Excluded work:** no overflow suppression, counter reset,
private value layout or synthetic replacement measurement. **Independent
target:** poisoned scalar backing at a registered address with a separate live
one-byte binary, followed by exact sane current/peak totals and cleanup.

## Selected priorities

| ID | Item and owner | Disposition / next bounded action |
|---|---|---|
| **LP-01** | Metadata traversal — `llbinmeta` | **First local increment qualified.** One lazy source-ordered directory serves callable and supported field kinds, with legacy comparisons/error order and query folding at its first original comparison. The unchanged C fixture and malformed/ownership/budget controls pass. Repeated FUNC-name projection and typed-selector cache writeback remain later measured options. |
| **LP-02** | Opcode failure precision — native catalogue and shared transfer projection | **Selected repairs locally qualified.** BGETU8 has before-write range failure; LOAD and resize have destination-only partial-failure descriptors, qualified reference/native retirement and ordinary-buffer failure states. Resize capacity rounding refuses before allocation. Clear-only failure precision remains a named limit; do not add a private solver around it. |
| **LP-03** | Source/TRACE representation and production — compiler, IR/target and runtime metadata owners | **Evaluation and selected local repairs qualified.** Source-line spans remove avoidable whole-source VALUE copies, with neutral bounded elapsed results. A module-owned sparse canonical address/source index removes measured runtime prefix scans while preserving output, ordering, clear anchors, ownership and fallback. The positive module-name cache is qualified and committed. Remaining projection work is a later measured option; the unqualified procedure-cache prototype is parked and a pipeline-wide compact representation is not selected. |
| **LP-04** | Bulk decoding/admission — existing native RXBIN owner and RXPA boundary | **Bounded experiment.** Reuse the native codec and compare inclusive admission with the Level B path on identical provider files. Include ownership, malformed input, cleanup and boundary overhead. No duplicate codec or LLVM dependency is required for this experiment. |
| **LP-05** | Repeated field decoding/validation — shared IR and target owners | **Roadmap.** At a measured consumer, reuse a compact projection or successful validation tied to the exact owner/revision. Preserve raw/foreign-owner fallback and first required errors. Avoid commissioning a complete storage rewrite first. |
| **LP-06** | Rebuilding facts after local edits — shared analysis owners | **Roadmap; designed, unimplemented.** Select one analysis and consumer. Recompute changed procedures/dependencies, retain surviving mappings and use fresh analysis when dependencies are unknown. Passing the graph alone does not preserve analyses. |
| **LP-07** | Repeated pipeline work — frontend, selector and rich/physical boundary | **Roadmap.** Measure contract reconstruction, sizing versus emission, and text formatting/reparse separately. Remove one material duplication through a shared plan or retained typed owner; preserve validation, recovery and explicit text interfaces. |
| **LP-08** | Optional optimisation effort — optimisation owner | **Roadmap.** Bound optional effort and publish only validated completed work. Mandatory validation/publication remain binding. Compare total compilation cost with generated-program benefit; effort limits do not repair pathological algorithms. |
| **LP-09** | Diagnostic attribution — profiler and `llrxaswarn` | **Census repair locally qualified; small capability backlog remains.** Raw reused addresses were sampled before lengths/object type were initialised. The deterministic lifecycle reproducer and real C profile now pass without suppressing overflow; the earlier degraded run remains excluded. Add site/component copy attribution when useful. PW003 covers repeated large named literals; direct/unnamed literals and native helper algorithms remain outside that RXAS hint. No blanket warning-completion objective. |
| **LP-10** | Physical copy-proof demand — `llrxaslegacyproof` and shared persistent facts | **First local repair qualified; wider performance open.** Discover the existing nonrewritable implicit-call observation before source-component/global-use demand, using the existing isolation/captured-call facts and the lazy epoch-local structural view below. Reuse the same visibility predicate as the exact use census, including its uncertain windows. Uncertain structural continuity retains the original proof and its valid positive rewrites. Preserve real VALUE/alias/lifetime/handler duties; no frame/coordinate veto or second solver. |
| **LP-11** | Compare/branch demand — shared physical proof owner | **First local repair qualified; wider performance open.** A lazy coordinate footprint proves the narrow sole-branch-use case before unrelated component resolution. K04 positives and real alias, implicit-call, handler and later-read refusals retain the exact fallback. The unchanged condition fixture no longer requests a global component-use census; its remaining physical cost belongs to point facts and separate families. |
| **LP-12** | Completed ownership-fact reuse — shared transfer profile | **First local repair qualified.** One settled profile retains a completed stable child-refinement fact for lazy independent direct inventory. Useful completed unknown facets, provider/lifetime checks, result independence, resource accounting and recursive/depth precision remain. The same condition fixture confirms one cold construction followed by an actual hit. Cross-edit reuse remains LP-06, not an implemented capability. |
| **LP-13** | Persistent point-fact amplification — shared `llirssa` owner | **Parked; no implementation authority.** Existing source evidence identifies target guards evaluated before target-root relevance, including on some cache hits; its CPU contribution is unmeasured. Preserve the finding without continuing interpreted-assembler tuning. |
| **LP-14** | Native comparison boundary — RXIR fixture and physical assembler | **Bounded controls qualified.** The maintained hand-written C condition counterpart preserves the standalone trap/live-state/fallback result under Clang `-O3`; distinguish LLVM timers, process startup and linking. Native C assembly over the identical frozen RXAS provides a separate physical-stage/output-quality control. Neither establishes complete native Rexx/LLVM optimisation parity or a pure-B performance ceiling. |

## LP-10 implementation checkpoint

**Edit:** add a lazy local-suffix structural eligibility view to the existing
physical proof owner, before M05 requests source components and global value
uses. **Duty:** retain a copied component consumed by a fixed implicit CALL
actual, while preserving all existing provable explicit-use substitutions.
**Weakest shared facts:** the existing complete escape census and destination
isolation, canonical component-write/clear and binding/capture effects, exact
epoch block/ordinal ownership, and the already captured call count/unsafe
facts. Keep `prepareuses` and isolation in their present order.

Select one reverse epoch pass with ordinal-stamped sparse-coordinate touches
and a row-to-following-call locator. CALL itself starts a separate block under
its signal contract: associate its input use only with its unique ordinary
fallthrough setup predecessor. Keep the CALL failure/control block intact;
joins, labels and other boundaries use the original proof route. This avoids
both the status quo's premature
domain-wide solving and repeated per-candidate body walks. Build only for an
actual isolated typed-copy candidate; charge checked work/storage before writes
and publish readiness only after completion. Source-side LINK/reference capture,
component kills, binding changes, touched staged rows, control boundaries and
unclassified effects prevent early retention. The existing call visibility
predicate owns known and uncertain counts; unsupported prefix mappings fall
back to the unchanged exact proof. The suffix excludes the candidate's own
write. After the first successful M05 edit, bypass the view for later candidates
instead of reusing a potentially stale plan view or repeatedly rebuilding it.

**Excluded work:** no new scalar/binding/call solver, opcode whitelist, general
cross-block search, cross-epoch cache, whole-coordinate/frame veto or semantic/ISA change.
**Independent handwritten targets:** retain the live CALL-argument copy with
result 14; remove the earlier explicit-use copy despite overwrite and later
reuse of that coordinate, with result 107. Preserve alias/reference, handler,
zero-argument-call and integer/float/string positive controls. The maintained
CALL-entry control must also assert that the shortcut actually activates;
unchanged output alone does not establish reduced proof demand. Qualify with the
same maintained C fixture under CURRENT/all and physical level 2, then review
the remaining physical and rich-cleanup costs; wider LP-AC05 remains open.

## LP-11 implementation checkpoint

**Edit:** add a lazy structural observation footprint to the existing physical
proof session before K04 asks for the complete component-use census.
**Duty:** remove only a private comparison Boolean whose sole observation is
the adjacent branch; keep every real later, implicit, alias and handler use.
**Weakest shared facts:** existing owned-BASE isolation and escape census,
canonical explicit/implicit operand observations and captured CALL bases, plus
the existing boundary observation rules. A coordinate mentioned only by the
comparison and its branch, outside all possible implicit windows, needs no
unrelated scalar-value resolution. This narrow success route is not a general
coordinate substitute for ValueId use tracking.

Build one charged epoch footprint lazily after an actual structural K04
candidate passes isolation. Missing implicit scope, other coordinate mentions,
binding/alias acquisition, PHI-dependent cases and staged edits that invalidate
the footprint retain the existing exact `selectuses` fallback. Publish readiness
only after complete construction. K04 moves its source mentions onto the branch
and drops only its private result mentions, so the original footprint remains
a conservative upper bound through that family's own edits. Reset it for each
new consumer invocation; earlier-family touched rows retain the exact fallback.
**Excluded work:** no new alias, PHI or liveness solver, cross-epoch reuse,
opcode permission list, frame-wide optimisation veto or semantic change.
**Independent handwritten targets:** fuse a private Boolean despite an unrelated
higher CALL window; retain a hidden-actual observation and an alias-observed
Boolean; preserve the all-path-overwrite positive through the exact fallback.
Check actual fast-route activation, existing K04 positives/refusals and identical
complete output on the maintained all-optimisations condition fixture.

## LP-12 implementation checkpoint

**Edit:** retain one completed stable child-refinement ownership fact in its
existing transfer profile and reuse it inside a later fact's lazy `build`.
**Duty:** preserve identity/payload/layout/COPY facets, useful complete unknowns,
VALUE independence, owner/provider staleness, unprepared receipt behavior and
strict resource refusal. **Weakest shared facts:** final proved/unknown state,
exact-profile/function matching and absence of consumed provisional recursion
or depth-cut conclusions.

Only the otherwise-discarded child-refinement result is moved into the slot;
ordinary direct inventories remain with their existing flow cache. Keep one
slot and use prospective checked logical retention/copy extents under the
existing profile/request grants. Charge new retention metadata and independent
snapshot work/storage once; do not replay the historical construction charge.
If optional retention or a snapshot cannot be admitted, keep the original cold
route rather than introducing a warm-cache-only refusal. Logical reservations
are not native allocation sizes or RSS claims.

A saturating provisional generation on the existing budget fact follows foreign
provider traversal too. Mark active recursion, depth cuts and reads of cached
unstable child flags; propagate nested full-fact provisional state to its parent
budget. Admit the retained full fact only after stable child-summary completion.
**Excluded work:** no point/CFG/value solver, context/dependency graph,
cross-profile cache key, general eviction framework, borrowed public result or
frontend/ISA change. **Independent graph expectations:** cold/warm completed
facets agree, fresh receipts stay unmatched until queried, independent copies
do not alias, stale owners/providers refuse, tiny budgets publish no useful
partial fact, and recursion/depth-provisional summaries cannot seed a hit.
Keep supported complete unknown facets reusable; no blanket unknown veto.

## Compilation diagnosis and next selection

The maintained condition fixture separates frontend/schema recovery and RXAS
selection from optional rich cleanup and physical optimisation. Runtime TRACE
timings are a separate workload. Complete output and public accounting agree
between ordinary and observed physical workers; independent execution preserves
the condition-handler result. The new handwritten CALL-window witness and
seven maintained storage runtime controls pass, including actual shortcut
activation, positive rewrites, alias and handler behavior. Older shared structural
checks still require native TRACE retention that the documented L levels 1/2
omit. Their unchanged-baseline images match the repaired images; they are not
a green structural panel. The shared-checker owner must distinguish the L
diagnostic contract in a focused harness correction, retaining native and
level-zero expectations. This is bounded development evidence, not the
medium-workload or generated-worker acceptance in LP-AC05.

The original physical bottleneck was use discovery and lazy component resolution
demanded by typed-copy forwarding. History construction alone did not explain it.
Copies into fixed CALL argument windows are concrete required-retention cases:
the current forwarding transaction edits explicit operand fields and cannot
rename an implicit actual argument. LP-10 now discovers the same possible
observation before requesting global value uses; its shortcut removes that
typed-copy census demand without suppressing a valid M05 rewrite. LP-11 now
also avoids that census for K04's structurally sole-use Boolean; complex K04
positives and real required observations keep their exact route. Complete
images remain unchanged on the condition, maintained compare/branch, mixed
semantic-transaction and metadata-epoch controls. The new independent
hidden/alias/overwrite controls and actual activation pass. The older
comparison panel's native TRACE-count assertion remains a documented baseline
harness mismatch. No global use census remains in the condition fixture's
measured physical passes. Constant and NULL redundancy checks still request
component facts; permutation storage/restoration and aggregate preparation are
separate costs. Saved demand can move to later consumers, so do not sum isolated
family savings as end-to-end improvement. The next physical diagnosis belongs
to these actual point-fact duties before another solver or cross-epoch cache.
Per-session caches already exist; edits
create fresh epochs and lose their resolved facts. Cross-epoch reuse remains
LP-06, not an assumed implementation or authority to reuse stale facts.

LP-13 is the next bounded physical diagnostic candidate. The remaining few
public storage/component/constant/presence queries can expand predecessor
tuples, joins, guarded updates and COPY sources. Shared component cache hits
also recheck update/clobber guards; outer guard projections use fresh
generations to avoid stale provisional results. The source evaluates some
target guards before establishing target-root relevance. Measure tuple/PHI
creation, parent/join visits and guard/projection visits separately before
changing that order. Aggregate public query totals do not distinguish constant
projection from resource-absence checks or establish their CPU shares; hash
collisions are not demonstrated.

Permutation searches and aggregate-copy preparation are separate residual costs.
K01 resolves storage before its later matching-SWAP search and reachable
observation slice. A CALL receiver is a concrete required observation; distinguish
its early structural discoverability from the identity-SWAP and exact-restoration
duties. Worst-case suffix-search complexity alone does not establish its measured
hot path; storage, discovery and observation traversal still need attribution.
The aggregate consumer retains the fixture's scratch observations; no new
precision rule or weakening of opaque observations follows from its cost.
Diagnostic register mappings do not explain this fixture: its retained
directives contain no register operands. General metadata policy and executable
CALL/handler duties must remain distinct.

The separate rich stage builds its initial facts once. Its structural transfer
profile and owned-tree inventory, repeated liveness projection and final rebuild
remain material consumers; point solving and carrier-metadata scans do not
explain that stage. Owned-tree construction includes residual completeness
checks, checked reference/action projection, linear selector lookup and
alias/payload/COPY closure. Nested returned-ownership summaries are distinct
from the direct procedure cache. Child-summary preparation previously discarded
the larger procedure's full ownership fact after retaining scalar flags; direct
inventory then constructed it again. LP-12 now retains that completed stable
child value and admits an independent snapshot at the lazy direct query.
Bounded route observation confirms one full construction followed by a hit,
with unchanged complete rich text, physical bytecode and ordinary/observed
public accounting. The dedicated graph fixture qualifies complete unknowns,
strict/advisory admission, lazy and independent receipts, failed-first retry,
source replacement and recursive/depth provenance. Generated RXAS confirms
borrowed validation, admission before the sole whole-fact COPY, receipt rebinding
and real MOVE publication. Initial structural construction remains material;
closure convergence does not dominate this fixture. This is same-profile reuse,
not preservation across transformations or a completed LP-06 programme.

Before physical optimisation, provider metadata still exposes scalar LZSS
expansion, hex-string construction for zero-padding checks, binary searches for
cross-section uniqueness despite sorted section keys, and repeated legacy
symbol projection/folding across queries. These are separate LP-04/05
counterfactuals, preserving validation order, owned output and bounded refusal.
The native codec's broader same-file admission control does not establish an
equivalent RXPA projection or an LLVM compilation comparison.

Calibrate instrumented modes before applying them to the slow physical cell.
Use ordinary phase clocks, native samples and bounded passive counters when
whole-VM census/sequence overhead is disproportionate; incomplete captures
remain incomplete and their elapsed time is not ordinary performance.
Reuse ordinary prepared worker/input products for a selected follow-up;
discard diagnostic overlays, profiles, samples and transient reports after
attribution.

## LP-01 implementation checkpoint

**Edit:** replace repeated metadata-wide lookup/field traversal with a lazy kind
directory containing compact row locators, without eager payload/name decoding.
**Duty:** keep source order, legacy padded name comparison, export/ambiguity
checks, sticky errors, owned results and selected/deferred malformed-data behavior.
`lookup` and `classify` retain their distinct contracts.
**Weakest fact:** `recordref` already admits immutable row kind, order and extent.
**Excluded work:** no folded-name/error-frontier framework, metadata stripping,
new format, proof solver or generation rebuild.
**Independent oracle:** maintained handwritten metadata RXAS plus explicit
before/after-match malformed rows, ambiguity, field early return, mutation,
ownership and budget expectations.

Build the directory only at an actual supported query, charge its scan and
retained storage, and publish its ready state only after completion. Invalidate
it with the owning catalogue's record/image changes. Valid-query accounting may
reflect the new algorithm; retain monotonic reservations and required resource
refusal/validation precedence, including invalid API calls. Reuse the existing
classification index machinery only where its semantics match.

The directory's local qualification covers legacy/classification and attribute
consumers in both compiler modes, source-order/deferred-error and strict-budget
controls, mutation invalidation and unchanged C output. The measured saving is
bounded; it does not establish all-consumer or all-on self-build performance.
The C consumer retains its updated catalogue. The typed selector's separate
local VALUE catalogue writeback limitation remains an unselected follow-up.

## LP-02 reviewed boundary and first repair

Binary LOAD releases a destination reference before reserving storage; LOAD and
resize can retire native/binary payload before allocation failure. They cannot
be described as universally failing before writes. Resize preserves reference
payload and is not a generic scalar setter. Its callback inventory and partial
retirement are now qualified with focused deterministic allocation failures.
The current coarse write-versus-clear representation may still prevent ownership
certificates after truthful failure-mask narrowing.

**Approved follow-through checkpoint:** qualify binary LOAD and resize partial
failure using the existing native value harness's deterministic allocation
seams, then narrow only truthful shared descriptors. **Duty:** retain reference
release versus preservation, once-only native retirement, ordinary-buffer
failure state, actual signals and selected continuations. **Weakest fact:**
the existing helper's mutation order, not a new path solver. **Excluded work:**
no failure-clear schema, opcode-family sweep or platform matrix. **Independent
target:** explicit before/after I/S/B/R/N, flags/identity and cleanup-count
expectations; negative resize still writes nothing. A present-host capacity
rounding reproducer must refuse before any zero-sized allocator call; it does
not qualify a 32-bit product.

**First selected edit:** BGETU8 register form's canonical read/result/failure
projections. **Duty:** invalid range raises OUT_OF_RANGE before destination writes;
normal extraction reads source B and offset I, then uses the integer setter.
That setter clears destination reference/native state and may clear B only when
native payload exists. **Weak fact:** the reviewed range/read/setter contracts.
**Excluded work:** no LOAD/resize implementation change, new ISA, failure-clear
schema or private proof engine. **Independent target:** checked successful byte
read, preserved destination on failure and a shared copy control with a
resource-isolated owner and a direct byte observation. Review alias safety and
native retirement through the existing setter and canonical projection.
Model normal may-writes I/B separately from guaranteed integer definition.

**Local qualification complete.** The native descriptor check, maintained binary
memory fixture and five-case shared forwarding control pass, with the latter
caller compiled in both ordinary optimisation modes. The independent handwritten
target retains the source-change, handler and literal-LOAD capture cases. The
new direct-read case removes the redundant snapshot and preserves an ordinary
binary component in the integer destination. A focused native failure case
checks unchanged destination I/B, source B and offset on OUT_OF_RANGE.
Conditional native retirement is source/descriptor-reviewed; these selected
execution fixtures do not install native payloads.
The canonical correction removes spurious intrinsic source/resource writes from
the isolation proof; selected handlers and real destination retirement remain.
The BGETU8 increment changed no VM implementation and establishes no all-family
performance result.

The LOAD/resize follow-through qualifies reference release versus preservation,
once-only native cleanup, ordinary storage/flags after failed growth and the
shared descriptor projections. A present-host SIZE_MAX reproducer demonstrated
capacity rounding to zero before allocation; the shared reserve helper now
refuses that overflow. This does not qualify a 32-bit product or imply a
sanitizer finding. No throughput gain or automatic literal-copy deletion is
claimed from these descriptor/correctness repairs.

## LP-03 evaluation inputs

**Selected first repair checkpoint:** replace the two whole-source VALUE
`binsubstr` calls in C source inventory and source-anchor text extraction with
the existing owned bounded binary span. **Duty:** retain exact physical lines,
empty lines, CRLF, UTF-8 byte offsets/scalar columns, mapped-source precedence,
owned results and unchanged emitted/runtime metadata. **Weakest fact:** the
physical-line scan or checked source index already establishes each range.
**Excluded work:** no sidecar, new representation, runtime opcode or anchor
index without a measured consumer. **Independent target:** maintained
SOURCELINE/TRACE expectations with blank/CRLF/multibyte/EOF boundaries and
existing SRCMAP controls. Measure each call-site substitution separately.

The current pipeline already has compact source/origin tables and byte pools,
packed physical records, stable record/anchor indexes, sparse metadata overrides
and captured payload reuse at final assembly. C selection caches source bytes
and line indexes. A replacement should first establish what these owners lack.

Three options were evaluated: add a missing direct map to an existing owner;
carry a compact internal diagnostic table keyed by stable operation/source IDs
and materialise the ordinary runtime form at emission; or index runtime address
lookups independently. The runtime lookup option is selected below; a broader
pipeline representation is not. An internal side structure need not be an external file.
An external sidecar or RXBIN format change requires a separate selection.

The two VALUE source-line slices in `llcrxas` are repaired. Their measured copies
are small relative to the selected fixtures' remaining work; do not claim a
material elapsed gain. The forward next-instruction search in
`lltarget.record.addressid` has no demonstrated production consumer and remains
parked. Active TRACE, independently from the C compilation control, exposes the
runtime canonical prefix scans selected below.

Preserve source/clause identities, byte spans, same-address event order,
body-end anchors, register and final-PC relocation, copied-owner/revision
qualification and owned public outputs. Inline frame/map diagnostics and
executable region/range/exit/private-linkage metadata have distinct duties.
The smallest later experiment would project already checked records into a
request-local compact table and replay final emission, measuring storage,
visits, remapping and phase cost before selecting a pipeline-wide representation.

**Selected runtime repair checkpoint:** add a private module-owned sparse
address-to-first-canonical-row directory for METALOADDATA. **Duty:** preserve
every same-address record in canonical order, exact absence, owned boxed output,
source/TRACE/debugger observations, module lifetime and allocation-failure
behavior. **Weakest fact:** a frozen module's admitted, nondecreasing-address
chain permits binary search over first-row offsets; descending chains retain
the old search without new rejection or sorting. **Excluded work:** no nearest-
source semantics, BIF backward-search redesign, metadata compaction, sidecar,
RXBIN/RXPA format or new public ISA. **Independent target:** canonical linear
lookup on synthetic ordered/descending chains, same-address types, absence,
allocator refusal/cleanup and independent modules, plus maintained active TRACE
values/source and breakpoint ordering.

The status quo's per-query prefix scan is the measured runtime hot path. A sparse
directory changes setup to O(M), retained storage to O(G), and exact lookup to
O(log G), followed by the unchanged required O(K + payload) projection. G is the
number of address groups, M metadata rows and K returned rows. A dense PC map
would retain space proportional to code size, while a pipeline-wide compact
diagnostic representation would broaden remapping and publication duties; neither
is selected. Build after module materialisation and release with its existing
owner; allocation refusal must fall back rather than create a new product error.

**Selected residual native source lookup:** reuse the same directory's spare
integer slot for the last SOURCE_STEP offset through each complete address
group. **Duty:** preserve the native resolver's LAST same-address source,
including synthetic/cleared anchors, and its independent requirement that any
source in the canonical prefix belongs to the physical procedure. **Weakest
fact:** the module and source row kinds are immutable after publication.
**Excluded work:** no change to Rexx sourceinfo's FIRST-at-address choice,
generic metadata projection, formatting or a pipeline-wide representation.
**Independent target:** same-PC last/clear selection, no-source and between/end
addresses, procedure boundaries, plus descending-chain fallback where an earlier
in-procedure source exists but the last source has a lower address. Ordered
lookups use the cached source offset; fallback computes both old scan results
in one unchanged early-stop traversal. Measure against the first indexed VM.

**Observed cross-event query amplification:** the repaired count
profile shows repeated procedure-name searches and full module-name snapshots
before namespace/source filters reject most breakpoints. Event-local VALUE
contexts cannot retain these facts across events. Existing procedure-enumeration
opcodes expose different PROC names and no equivalent META_FUNC address/alias
contract, so they are not drop-in replacements.

**Module-name cache checkpoint:** retain positive module-ID/name results
in VM-local library globals. **Duty:** preserve owned return values,
standalone controller isolation, empty names, live latest-module count and
visibility of newly appended modules; future-ID misses are never cached.
**Weakest fact:** published module IDs and names are immutable within a VM
context; loads append and globals are independently owned by that context.
Controller layout and mutable VALUE state remain unchanged. **Excluded work:** no event VALUE/writeback change,
new opcode/provider, eager full-PC sweep or namespace-gate reorder.
**Independent target:** repeated positive names, caller-result mutation,
independent controllers and a previously missing future ID becoming available.
The positive module-name cache is locally qualified. No controller affinity
assumption or cache copying is introduced.

**Parked, unqualified procedure-name cache prototype:** a completed backward search proves
the exact FIRST alias over its observed interval. Retain disjoint intervals in
the same VM-local owner, sorted by module/low address, and binary-search once
per query. Stop a miss at the nearest established lower interval; extend only
observed coverage. Cap retained rows/names at 256: lookup uses at most nine key
probes, cold insertion/rotating eviction shifts at most 256 rows, and eviction
only loses optional reuse. Shift integer name-slot IDs rather than copying
string payloads through the sorted table. Without eviction each observed cell
needs one metadata query; eviction forfeits that global amortised bound.
The original cold scan remains untruncated. A private busy flag sends reentrant
queries to that raw scanner during updates; nonlocal exit may conservatively
leave caching bypassed without changing signal delivery/unwind. Initialise
metadata caches without activating TRACE or reading environment policy.
**Independent target:** FIRST aliases versus PROC names, empty versus absent
coverage, forward/backward/gap queries, modules/late load, one cap/eviction
fixture and a legal nested query. No new ISA, provider or private proof solver.
The source prototype has not been compiled or tested; its proposed controls do
not establish qualification. Do not expand it while the analysis-side
TRACE/SIGNAL scope is under review.

## Acceptance and execution

| Criterion | Observable completion |
|---|---|
| **LP-AC01 — semantics and ownership** | Each selected repair passes independent positive and required-retention/error controls, preserving VALUE/LIVE, source/TRACE, handler, lifetime and publication duties. Update the shared owner rather than a private consumer solver. |
| **LP-AC02 — metadata indexing** | Queries traverse the relevant kind's rows in original order; setup is lazy and reused, changed catalogues invalidate it, and resource refusal exposes no usable partial directory. The C fixture retains complete output; accounting changes are explained by actual new work/storage. **Done for the bounded local C/metadata increment.** |
| **LP-AC03 — opcode review** | For each selected opcode, connect actual normal/failure behavior, canonical descriptor, transfer projection and affected optional edit. State whether a contract fix is proven or precision must remain unknown. Selected fixes receive focused failure/continuation and hand-target checks. **Done for the selected BGETU8/LOAD/resize scope; clear-only failure precision and broader platform qualification remain open.** |
| **LP-AC04 — TRACE evaluation** | Present the current representation and consumer map, compact/side-structure alternatives, remapping/observation obligations and a measurable experiment. Record selection or rejection explicitly; evaluation alone does not authorize a new format. **Done for the bounded evaluation, owned source spans and runtime indexes. Broader representation, projection and platform work remains unselected.** |
| **LP-AC05 — useful performance** | Use ordinary profiling-off Release, frozen matching inputs/providers/settings and inclusive timing. Confirm complete output/behavior first. Report a scoped comparison and remaining profile; a medium real workload must establish useful optimisation before a full self-build is recommissioned. **Open for the new programme.** |
| **LP-AC06 — scope and closeout** | Record durable contracts/limits and simple todo/done here; report measurements in conversation, delete diagnostic scratch and commit reviewed paths. Keep broader functional, platform, release and actual SAN obligations in their owning plans. |

1. **LP-STEP01:** create this replacement authority and retire the old performance
   queue without closing nonperformance criteria. **Done.**
2. **LP-STEP02:** implement and qualify LP-01; serves AC01/02/05/06. **Done for
   the local C/metadata increment; broader value criterion remains open.**
3. **LP-STEP03:** perform LP-02 review and qualify any proven bounded repairs;
   serves AC01/03/06, after STEP02. **Done for the bounded review and selected BGETU8/LOAD/resize repairs.**
4. **LP-STEP04:** present LP-03 evaluation; later work follows the selected
   priorities and measured residual costs. **Done for the bounded evaluation and selected source/runtime repairs; LP-09 census repair also qualified.**
5. **LP-STEP05:** implement and qualify the selected LP-10 shared eligibility
   repair against independent retained/positive controls and the unchanged
   all-optimisations C fixture; serves AC01/05/06. **Done for the first local
   repair and bounded remaining-cost review.** Remaining exact-use/component
   demand and the separate CURRENT/all rich-stage costs remain open; wider
   AC05 and full initiative acceptance are not closed.
6. **LP-STEP06:** implement and qualify LP-11 on independent Boolean-use controls
   and the unchanged all-optimisations condition fixture, then attribute the
   remaining physical cost; serves AC01/05/06. **Done for the first local repair
   and bounded profile.** Wider AC05 remains open.
7. **LP-STEP07:** after STEP06, implement and qualify LP-12 with complete-fact,
   recursion, stale-owner and resource controls, measure its rich-stage saving
   separately, and review the inclusive pipeline; serves AC01/05/06. **Done for
   the bounded local repair and remaining-cost review.** Broader AC05, platform
   and initiative acceptance remain open.

After a repair, remeasure and review the remaining scoped stages. Promote an
experiment only when its benefit repays preparation, memory, boundary and
maintenance cost. Keep incomplete scans distinct from clean results. Do not turn
minor warnings or every missed optimisation into a mandatory repair queue.

## Retired and parked work

The previous Gen1/Gen2 completion run, old inliner CPU/default-budget acceptance,
SSA replacement percentage target, old effort-tuning matrix and mandatory
64-input warning campaign have no continuing execution authority. Preserve their
useful implementations and correctness tests; do not mark unrun proof passed.
Mixed old criteria retain their functional, accounting, atomicity and delivery
duties in the owning contracts.

Park lexer inlining, minor getter/eager-index tuning, presently cheap label
searches and row-zeroing experiments without end-to-end benefit. Reopen only
when a relevant new profile changes their priority. Instruction counts, dead-code
removal and register shrinking are evidence about code shape, not success criteria
by themselves. The stopped general RXAS inliner remains stopped.
