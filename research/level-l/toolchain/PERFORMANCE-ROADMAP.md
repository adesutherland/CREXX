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
The suggested compact representation with directly indexed side structures is
an **evaluation hypothesis**, not an approved representation or implementation.
Do not infer redundancy from record volume or absence of executed TRACE events.

## Selected priorities

| ID | Item and owner | Disposition / next bounded action |
|---|---|---|
| **LP-01** | Metadata traversal — `llbinmeta` | **First local increment qualified.** One lazy source-ordered directory serves callable and supported field kinds, with legacy comparisons/error order and query folding at its first original comparison. The unchanged C fixture and malformed/ownership/budget controls pass. Repeated FUNC-name projection and typed-selector cache writeback remain later measured options. |
| **LP-02** | Opcode failure precision — native catalogue and shared transfer projection | **Bounded review and BGETU8 repair qualified.** Binary LOAD, BGETU8 and resize are reviewed from VM behavior through failure-write projection to the optional edit. BGETU8's canonical descriptors now enable the isolated direct-read control; LOAD/resize retain reviewed partial-write boundaries and require focused failure qualification before changes. Do not add a new solver around coarse contracts. |
| **LP-03** | Source/TRACE representation and production — compiler, IR/target and runtime metadata owners | **Evaluate.** Map existing storage/indexes and required consumers, audit demonstrated duplication, and assess compact stable IDs plus indexed side structures through final emission. Include remapping, ordering, lifetime, error/TRACE observations and executable inline metadata. Measure a bounded prototype only after a design is selected. |
| **LP-04** | Bulk decoding/admission — existing native RXBIN owner and RXPA boundary | **Bounded experiment.** Reuse the native codec and compare inclusive admission with the Level B path on identical provider files. Include ownership, malformed input, cleanup and boundary overhead. No duplicate codec or LLVM dependency is required for this experiment. |
| **LP-05** | Repeated field decoding/validation — shared IR and target owners | **Roadmap.** At a measured consumer, reuse a compact projection or successful validation tied to the exact owner/revision. Preserve raw/foreign-owner fallback and first required errors. Avoid commissioning a complete storage rewrite first. |
| **LP-06** | Rebuilding facts after local edits — shared analysis owners | **Roadmap; designed, unimplemented.** Select one analysis and consumer. Recompute changed procedures/dependencies, retain surviving mappings and use fresh analysis when dependencies are unknown. Passing the graph alone does not preserve analyses. |
| **LP-07** | Repeated pipeline work — frontend, selector and rich/physical boundary | **Roadmap.** Measure contract reconstruction, sizing versus emission, and text formatting/reparse separately. Remove one material duplication through a shared plan or retained typed owner; preserve validation, recovery and explicit text interfaces. |
| **LP-08** | Optional optimisation effort — optimisation owner | **Roadmap.** Bound optional effort and publish only validated completed work. Mandatory validation/publication remain binding. Compare total compilation cost with generated-program benefit; effort limits do not repair pathological algorithms. |
| **LP-09** | Diagnostic attribution — profiler and `llrxaswarn` | **Small capability backlog; census limitation reproduced.** The LP-01 C counts run reports live binary-length census saturation and global degraded views; exclude it from complete-count/byte claims. Capture the first overflow counter/caller and value snapshot before choosing a repair. Ordinary correctness/timing remain separate. Add site/component copy attribution when useful. PW003 covers repeated large named literals; direct/unnamed literals remain a limitation. No blanket warning-completion objective. |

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
payload and is not a generic scalar setter. Complete its callback inventory and
qualify partial retirement with focused failure injection before selecting a fix.
The current coarse write-versus-clear representation may still prevent ownership
certificates after truthful failure-mask narrowing.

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
No VM implementation change or all-family performance result follows.

Source review also flags a 32-bit extreme resize-capacity rounding concern.
It needs a bounded allocator/width reproducer before any cross-platform resize
claim; no sanitizer finding or platform qualification follows from this review.

## LP-03 evaluation inputs

The current pipeline already has compact source/origin tables and byte pools,
packed physical records, stable record/anchor indexes, sparse metadata overrides
and captured payload reuse at final assembly. C selection caches source bytes
and line indexes. A replacement should first establish what these owners lack.

Three options remain suggestions: add a missing direct map to an existing owner;
carry a compact internal diagnostic table keyed by stable operation/source IDs
and materialise the ordinary runtime form at emission; or index runtime address
lookups independently. An internal side structure need not be an external file.
An external sidecar or RXBIN format change requires a separate selection.

Concrete source candidates are repeated VALUE source-line slicing in `llcrxas`,
forward next-instruction anchor searches in `lltarget.record.addressid`, and
runtime metadata-chain scans used by tracing, sourceinfo and the debugger.
Their remaining costs are unmeasured; absence of executed TRACE in the C fixture
cannot establish their runtime performance.

Preserve source/clause identities, byte spans, same-address event order,
body-end anchors, register and final-PC relocation, copied-owner/revision
qualification and owned public outputs. Inline frame/map diagnostics and
executable region/range/exit/private-linkage metadata have distinct duties.
The smallest later experiment would project already checked records into a
request-local compact table and replay final emission, measuring storage,
visits, remapping and phase cost before selecting a pipeline-wide representation.

## Acceptance and execution

| Criterion | Observable completion |
|---|---|
| **LP-AC01 — semantics and ownership** | Each selected repair passes independent positive and required-retention/error controls, preserving VALUE/LIVE, source/TRACE, handler, lifetime and publication duties. Update the shared owner rather than a private consumer solver. |
| **LP-AC02 — metadata indexing** | Queries traverse the relevant kind's rows in original order; setup is lazy and reused, changed catalogues invalidate it, and resource refusal exposes no usable partial directory. The C fixture retains complete output; accounting changes are explained by actual new work/storage. **Done for the bounded local C/metadata increment.** |
| **LP-AC03 — opcode review** | For each selected opcode, connect actual normal/failure behavior, canonical descriptor, transfer projection and affected optional edit. State whether a contract fix is proven or precision must remain unknown. Selected fixes receive focused failure/continuation and hand-target checks. **Done for the bounded LOAD/BGETU8/resize review and selected BGETU8 repair; LOAD/resize changes remain unselected pending failure qualification.** |
| **LP-AC04 — TRACE evaluation** | Present the current representation and consumer map, compact/side-structure alternatives, remapping/observation obligations and a measurable experiment. Record selection or rejection explicitly; evaluation alone does not authorize a new format. **Open.** |
| **LP-AC05 — useful performance** | Use ordinary profiling-off Release, frozen matching inputs/providers/settings and inclusive timing. Confirm complete output/behavior first. Report a scoped comparison and remaining profile; a medium real workload must establish useful optimisation before a full self-build is recommissioned. **Open for the new programme.** |
| **LP-AC06 — scope and closeout** | Record durable contracts/limits and simple todo/done here; report measurements in conversation, delete diagnostic scratch and commit reviewed paths. Keep broader functional, platform, release and actual SAN obligations in their owning plans. |

1. **LP-STEP01:** create this replacement authority and retire the old performance
   queue without closing nonperformance criteria. **Done.**
2. **LP-STEP02:** implement and qualify LP-01; serves AC01/02/05/06. **Done for
   the local C/metadata increment; broader value criterion remains open.**
3. **LP-STEP03:** perform LP-02 review and qualify any proven bounded repairs;
   serves AC01/03/06, after STEP02. **Done for the bounded review and BGETU8 repair.**
4. **LP-STEP04:** present LP-03 evaluation; later work follows the selected
   priorities and measured residual costs. **Open.**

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
