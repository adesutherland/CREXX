# Level L generation: frozen and prepared definitions, lexical construction reuse

The [generic Level L plan](../../research/level-l/PLAN.md) owns the acceptance
and sequence for these separate mechanisms. Trusted frozen generated definitions
are implemented under LFP; its bounded qualification and remaining programme
criteria stay there. The checked scanner/nonregional LR1 prepared-definition profile is locally qualified under LDP; broader Level L
acceptance remains open. Lexical construction reuse is locally qualified under
LRUSE. This contract belongs to generic language tooling, not to one research
source-language compiler.

## Trusted frozen definitions (LFP1)

Generated scanner-only and nonregional DFA/LR1 modules embed read-ready LFP1 data
and call `lllanguage..compiled(image=.binary)`. Both source and RXAS output use the
same build-time constructor and encoder. The RXAS call reserves its complete
physical formal window; source uses a procedure-local named binary constant.
Auxiliary property/flow/services and other parser backends keep their existing
generation route.

`definition.frozenimage(bytes=.int=67108864)` performs normal checked admission
at encode time, then writes all fixed rows, offsets, signatures, CFG nullable/FIRST
facts, LR directories and AST field lists. Existing immutable loaded main/shield
DFA and LR owners are required. `compiled()` consumes only these trusted,
prevalidated artifacts: a short magic/version/profile/extent/fixed-directory
check precedes native section copies and scalar binding. It does not perform
runtime UTF-8/schema/CFG/DFA/LR validation, hydrate per-row arrays or construct
indexes. Arbitrary external bytes are outside this entry's contract; use the
checked [LDP1 loader](#prepared-definitions-ldp1) for them.

LFP1 uses the same portable little-endian `u32`/`i64` conventions and twelve
section IDs listed below, with magic `LFP1` in the 20-byte header. Scanner images
omit IDs 2–5. Grammar includes its exact canonical signature; CFG includes
precomputed facts. Text and blob pools use section-relative `u32 offset,length`
spans, with no pointers or executable state. Main metadata sections have a
32-byte magic/version/count/auxiliary/rows/auxiliary-rows/index/pool header:

| Section | Read-ready layout |
|---|---|
| Comments (`FCMT`) | 72-byte rows and owned shield blobs. Auxiliary header preserves the original checked-export ready flag; compiled rules are always frozen. |
| Stages (`FSTG`) | Initial state/limit then 72-byte rows, preserving first-match order and word normalization. |
| Projection (`FPRJ`) | 24-byte name/kind/arity rows. |
| AST schema (`FAST`) | 24-byte mapping rows, 40-byte field rows and per-mapping `u32` field-ID lists. IDs retain global declaration order; mappings sharing a kind remain distinct. |

Construction owns each component's individual subsection, not another full
outer image per child. Accessors borrow anchored fields while reading. No weak
reference into encoder/constructor locals survives. Collection-returning and
explicit export APIs may still make their ordinary owned copies; B values are
not assumed to be copy-on-write. No per-input AST arena packing is introduced.

Frozen builder attempts signal ERROR with `LL_FROZEN_DEFINITION:` detail and,
if handled, return the existing failure result without poisoning readable data.
Header refusal signals INVALID_ARGUMENTS with `LL_LANGUAGE_IMAGE:` detail and
returns a typed absent definition if handled. Trust does not add a new malformed
input guarantee beyond that header. Explicit `image()` reads the frozen getters
and reconstructs the checked LDP1 form when requested, preserving original raw
labels, revision, token holes, metadata order and comment-export readiness.

Use frozen definitions for repeated parsing, immutable result arenas for tree
consumption, and separate mutable builders/drafts, annotations and IR for
construction or analysis. Rewrites publish a new tree. Immutability and packed
storage are distinct; selecting one does not imply the other.

## Request-local comment execution

`llcomments.processor` validates its owned policy snapshot, then prepares private
immutable rule descriptors and byte-dispatch data once for that request. This
runtime execution data is separate from LFP1/LDP1 loading and is not serialized;
the existing comment rows, shielding images and validation authority stay
unchanged. Default quote shielding shares one group. Custom shields share a
group only after exact equality of their existing canonical DFA-image bytes,
not a guessed equivalence of patterns or matching prefixes. The private equality
helper borrows the two owned binaries read-only for that synchronous call.

Group end positions belong to the current source. A protected-span jump uses
the earliest end only while every group protects that position. Otherwise the
processor checks candidate openers in authored order with strict longest
selection, then uses the existing comment-body masker and trivia owner.
Different custom shields, incomplete matches, nested/unclosed diagnostics,
newline masking and source coordinates retain their contracts. Mutable/request
override policies start from their own snapshot; there is no global cache or
weak reference into a constructor/another request.

Descriptor copies, vector preparation, image export and equality work are
charged to the same `scan.work` allowance before the corresponding work.
`llmunch.automaton.imageextent()` preflights the size of its existing `image()`
export after normal validation, so reservation precedes copying. It returns
zero for a prior error or invalid/nonrepresentable dimensions and does not
replace `verify()`, change the image format or add an admission rule.
Exhaustion publishes no successful partial scan and
does not reset fuel or retry with a larger allowance.

## Tree-free semantic records

An LR definition can prepare a shared `llrecords.plan` from its existing
production layout and `then tree` mappings. This is an optional output mode of
the same LR action/goto engine, not another recognizer. Numeric recipes preserve
named-capture visibility, text spans, token mappings, ordered repeated children
and each mapping's cardinality checks. Existing schema admission still requires
one kind to have the same ordered field names, text-versus-child shape and
cardinalities; different
rules may select those fields from different captures.

The shared LR engine calls the table owner's single lookup directly, retaining
public action/target wrappers and packed/mutable/merged behavior. No separate
execution view or query-result cache is created. Lookahead scalars are reused
until a shift; reduction start anchors are queried only for epsilon rules,
and nonempty reductions keep their child-derived spans.

The recording route discards transparent grammar wrappers during reductions.
It retains compact semantic record and operand rows, source spans and temporary
capture frontiers, without constructing a derivation tree, named tree view or
AST arena. Final field occurrences occupy contiguous indexed ranges, so reading
the nth item of a module list does not traverse its preceding items. The ordinary
derivation and AST APIs keep their separate output route.

After existing validation and semantic-descriptor preparation, one prepaid
production pass classifies identity recipes. A flag occupies the spare word at
`+12` in the existing internal 16-byte production row: RHS count must be one,
and the referenced descriptor's named, capture, mapping and group words must
all be zero. Recording mode may then retain the current semantic slot without
reset/merge/vector stores, while LR pop/goto/push and the ordinary tree path
remain unchanged. The flag is derived internal plan data, not user metadata,
an ISA instruction or a serialized LFP1/LDP1 field.

Classification prepays one work unit per production with no additional row or
program storage. Preparation usage can therefore increase truthfully under the
same allowance; parser logical work/entry frontiers and program length do not
change. Existing validation order and failure publication are preserved.

Preparation has an explicit separate default allowance of 1M work and 64 MiB
logical bytes. Immutable artifact dimensions supply omitted grammar policy;
explicit policies still apply. Recognition, semantic frontier/field walks and
one owned numeric-program transfer use the existing per-input `parse.work`
allowance, while `tree.entries` bounds stack and semantic storage. The RXAS
physical-construction allowance remains its separate unchanged 1M-work/64-MiB
owner. These are logical reservations, not CPU or process-memory bounds.

A definition's grammar/mapping snapshot identity survives value copies and
changes on mapping mutation attempts, including setters that invalidate the
schema's error state. A stale or foreign plan is refused before
recognition. Plans retain owned numeric data rather than references into a
factory receiver; successful results own their source and complete numeric
records after the request ends. Failure exposes no partial root or rows and
selects no fallback. The plan is derived at runtime from the existing prepared
sections: LFP1/LDP1 formats, grammar semantics and existing validators are
unchanged.

The semantic recipe is the grammar's output declaration: which record kind and
fields to construct, which captures supply them, and what source spans and
cardinalities to retain. The generic LR engine executes the prepared numeric
descriptors at reduction time; it does not execute the parsed program or its
RXAS instructions, or run a CFG optimizer. Native Lemon uses generated compiled
C reduction actions instead. These are different execution mechanisms for
constructing useful output, not different meanings of the input grammar.

Numeric recipe execution is the default, not a requirement of shared Level L.
`--record-actions generated` selects executable semantic actions for static
nonregional LR RECORD consumers, in either canonical or compact profile. The
dynamic-grammar route remains generic. Selection is explicit; unsupported
generation or resource refusal does not silently choose another executor.

The private primitive `lllrgen` emitter owns one finite LR control program and
its B/RXAS lowerings. Native B bootstraps that `rxfnsb`-only tool and a receiving
build driver before the L core. The driver replaces the single kernel marker
in the maintained `lllr` template using private staging; CMake publishes only
successful output. The same program supplies the generic core body and static
grammar bodies. Generated copies are build artifacts, not separately maintained
recognition algorithms, and user generation never invokes a source compiler.
Only the generator tool carries `lllrgen`; generated modules import existing
runtime owners. No prepared format, RXBIN, VM or ISA change is involved.

Static actions use literal mapping/field/cardinality choices. A mapped reduction
scans its capture frontier once into reusable selector buckets, then emits fields
in declaration and encounter order. Identity, named/capture barriers, group spans,
epsilon anchors, cardinality errors and atomic result publication remain duties.
The generated whole-parse engine has no per-field or per-reduction callback.
Generation, code size, loading, preparation and inclusive consumer costs require
separate measurement; specialization alone establishes no saving.
The static executor still owns one prepared plan/program snapshot per request
for production/control metadata; specialized field actions do not remove that
cost or the ordinary owned result publication.

## Generated compact RECORD profile

`--records compact` generates an optional sibling after canonical LR admission;
the default remains canonical. Private versioned LRC1 contains exact canonical
grammar/CFG/AST pairing data, an RCF1 derived layout, packed LR tables and their
directory. It is embedded in the existing generated grammar module and loaded
by `compiledrecords`; no input request rebuilds LR tables. Canonical LFP/LDP
exports and ordinary CFG/raw-tree/AST behavior remain unchanged. These are
generated-data contracts, not a new external prepared-image interchange route.

The emitted grammar-definition factory loads frozen lexer/LR/mapping constants
through the shared definition loader. With default generic actions, the shared
B runtime performs table-driven LR recognition and reads numeric semantic recipes.
Generated actions instead execute the specialized body described above. Native
Lemon is also table-driven, with generated compiled C reduction actions. No input
request constructs the grammar or LR tables.

Ordinary LR tree/AST consumers retain the canonical recognizer and separate
derivation/projection APIs. This compact record profile is one selected route,
not a claim that every Level L tool or AST transformation interprets its input
program. This does not describe every generated artifact: typed
annotation facades already contain generated B accessor/construction code and
delegate their storage algorithms to generic owners. AST construction uses its
separate schema projector; later walks, rewrites and lowering are ordinary B
algorithms over the resulting tree, not the LR record-recipe loop.

Compaction splices unobserved token and anonymous single-use sequence/choice
helpers, retaining semantic, named, capture, group, nullable, recursive and
shared boundaries. Choice chains become alternatives without distribution
through sequences. Layout/recipe work is bounded by grammar nodes/edges, with
existing generation/table limits. Nonapplicable, conflicting or limited compact
generation fails explicitly; canonical execution remains separately selected.

The same LR engine consumes a compact `llrecords.plan` under its own profile
epoch. RXAS prepares canonical and compact plans under one existing cumulative
preparation allowance. Only compact syntax/record-semantic rejection obtains a
throwaway canonical RECORD replay on the same tokens, after failed scratch is
released. Replay shares remaining `parse.work` and `tree.entries`, using the
parser's scalar `usedentries()` result; bytes are aggregated reports, not a
parser byte cap. Resource/owner/configuration failures never replay, and replay
never publishes fallback success. Canonical acceptance is a compact inconsistency.

`compiledactions(canonical,bundle,engine,profile,bytes)` uses those same loaders
and binds one stateless `lllr.recordengine` for canonical profile zero or compact
profile one. Its four-part exact manifest contains the existing grammar/CFG/AST
record key, selected LR image and directory, and compact derived layout or the
canonical marker. It excludes unrelated lexer bytes. `recordmanifest` is the
cold generation convenience over these prevalidated artifacts; checked external
data loading remains separate. Compact loading and exact extent/BINEQ pairing
share one preparation byte budget.

Execution borrows the request's actual anchored token stream, including any
consumer-supplied synthetic tokens. One whole-parse call fills a caller-owned
`recordreport`; a scoped result-slot link publishes the existing semantic result
once. The request retains that report and exports owned records only when asked,
without caching an extracted copy of its vectors. Parser work and entry limits
remain binding; reported parser bytes are not a new quota. Canonical rejection
replay releases the failed report and uses the remaining existing allowances.

The sibling supplements rather than replaces the canonical prepared artifact,
so a smaller execution layout does not imply a smaller generated module or
cheaper loading. Runtime and preparation costs require consumer measurements.

## Generated AST text views

The independent `--ast-text-views` flag defaults off. A tool-only `rxfnsb`
helper, `llastviewgen`, receives the existing FAST schema bytes plus primitive
kind/field/ordinal arrays. It owns both B/RXAS facade layouts. Its single owned
fragment separates an RXAS class/attribute declaration prefix from callable
bodies; generation publishes those declarations before procedure bodies, without
maintaining another layout in `llgenerate`. The generator tool carries this
helper; generated modules import the existing `llast` owner, not the emitter.

The emitted `ast_textviews` factory binds the exact frozen AST schema after the
tree reaches a stable receiver. Schema copying and the runtime contract debit
one supplied preparation allowance. Cached kind IDs and one view per selected
node support literal-ordinal text getters for mixed kinds such as `Entry.name`
and `Number.spelling`. They retain original strings, owned-return behavior and
the required owner/kind/field checks. Child/list reads, walks, rewrites, lowering
and AST construction remain generic. No second AST store, numeric parsing cache,
per-field binding object or getter quota is introduced. Bind-inclusive consumer
cost and generated code size remain measurement obligations.

## Prepared definitions (LDP1)

The checked SDK data route is `definition.image()` followed by
`lllanguage..prepared()`. It remains available for external data and explicit
exports independently of generated modules' trusted entry. The loader does not
replay public graph/schema/stage setters; it validates local candidates and
hydrates owned storage before publishing. A direct RXAS call reserves all three
physical formal slots, including both omitted optionals, and explicitly sets
their presence flags using the native B ABI.

Version 1 supports scanner-only and nonregional DFA/LR1 definitions. Main and
custom shielding DFAs, and LR tables when present, must already be immutable
owners from the existing `loaded()` APIs. Encoding a mutable table owner signals
ERROR with `LL_LANGUAGE_IMAGE` detail; it does not change that owner's mutation
behavior. Other parser backends keep their existing generation route. There is
no implicit conversion of an unsupported profile or fallback after a malformed
prepared image.

The public operations are:

- `definition.image(bytes=.int=67108864) -> .binary`: an owned image of the
  supported definition; existing poisoned metadata cannot serialize success.
- `lllanguage..prepared(image=.binary, ?limits=.lllimits..policy,
  bytes=.int=67108864) -> .lllanguage..definition`: validate local candidates,
  then publish one complete owner. This is a namespace procedure, not a factory.

Failure signals INVALID_ARGUMENTS with an `LL_LANGUAGE_IMAGE:` message prefix;
explicit resource exhaustion signals OUT_OF_RANGE, and an unsupported definition
profile uses ERROR. Original typed owner failures retain their payload and
origin. If a caller handles or ignores failure, `prepared()` returns a typed
absent definition. It does not return a partial object or replace another owner.

### Portable envelope and sections

`LDP1` is a versioned data representation, not a native object-memory dump. All
integers use portable little-endian encoding: unsigned 32-bit lengths, counts,
IDs and flags; signed 64-bit grammar operands, revisions and scalar settings.
Binary values have a `u32` byte length; text has the same framing and must be
valid UTF-8, including length-bearing embedded NUL. Literal and character-set
bytes remain binary. No process address, weak reference, executable state,
request, native binding or global cache is serialized.

The fixed 20-byte header is magic `LDP1`, version 1, total byte extent, profile
(0 scanner, 1 LR1) and section count. Each 12-byte directory row is section ID,
absolute byte offset and byte length. Rows are strictly ordered by ID, contiguous
and exhaustive: no duplicate IDs, gaps, overlap or trailing bytes. Scanner
images omit sections 2–5; every other section is present even when its metadata
collection is empty.

| ID | Owned section |
|---|---|
| 1 | Backend, encoding/Unicode, lexical/EOF/recovery settings and field presence. |
| 2 | Grammar profile, exact raw labels, lines, operands, literal/set bytes and revision. |
| 3 | Canonical CFG productions and RHS layout, bound to grammar/root identity. |
| 4 | Existing immutable sparse LR image. |
| 5 | Exact per-state LR action/goto row directory. |
| 6 | Existing immutable main DFA image. |
| 7 | Comment rules, freeze state, source coordinates and custom shielding DFAs. |
| 8 | Ordered token stages, declaration order and original mutation limits. |
| 9 | Token names, empty holes and original extent. |
| 10 | Projection schema. |
| 11 | AST mapping and ordered field schema. |
| 12 | Authored diagnostics and context masks. |

Small metadata sections carry their own magic/version and bulk-hydrate checked
arrays. Grammar/CFG rows retain packed storage; existing mutation boundaries
materialize only the affected owned value. Raw empty labels stay distinct from
`label()`'s display fallback, and a revision is not inferred from clause count.
A normal LR definition retains no nominal public `grammar()` object and keeps
zero `root()`; its tables own the CFG/source grammar. Scanner definitions acquire no
fabricated parser, operators or regional owner.

### Validation, ownership and limits

Lengths, minimum physical row sizes, integer arithmetic and the complete
section directory are checked before allocation or indexed reads. One existing
CFG expansion authority checks supplied productions/RHS/maxima against the
source graph. The existing DFA/LR validators remain authoritative; a supplied
LR directory must match every real sparse group, including empty rows. No
supplied offset or signature substitutes for these checks. Validation establishes
representation consistency, not artifact authenticity or independent proof that
a producer chose the intended language.

One operation-local checked budget is shared by all codecs. It reserves wire,
owned-copy and logical decoded storage, plus bounded cold metadata-comparison
work, before the corresponding allocation/traversal. It is not an RSS or elapsed
time guarantee. Omitted policies use artifact dimensions rather than a parser
request's default source-byte or construction-state allowances. Explicit policies
retain connected grammar/CFG, DFA/LR and stage constraints. Recognition work and
source acquisition remain governed by their existing request/host limits.
Generation uses the SDK's default 64 MiB logical image budget independently of
the generation request's `bytes` cap, which still belongs to emitted output text.
The hexadecimal-size preflight and existing output writer enforce that text cap;
increasing it does not automatically increase the prepared profile's storage cap.

Every returned component owns its bytes/arrays. No budget, reader or
constructor-local weak reference survives loading. Existing value getters,
comment freeze state, case/order/duplicate rules and mutation errors retain their
meaning. Borrowed readers still require an anchored live owner; loading does not
create a new cache, ownership service or VM mechanism. The existing SDK and
bootstrap source/stamp closure include the codec without a reverse compiler edge.

## Lexical construction reuse

**Implemented and locally qualified.** The
[LRUSE plan](../../research/level-l/PLAN.md#current-action-lexer-reuse) owns its
remaining wider acceptance boundary. A lexical reuse capsule is advisory build
input; LFP1 is the trusted generated runtime artifact, while LDP1 is its checked
external/export counterpart. Their failure and
fallback rules are deliberately different.

## Intended outcome and ownership

Avoid rebuilding an unchanged lexer when only parser/AST productions change.
Reuse immutable main and outside-comment-shield DFA construction only. Keep
SDK/runtime algorithms, C/B semantics and generated-language behavior unchanged.
Generated languages remain self-contained, with no cache/provider dependency.
The existing `llregular`, `llmunch` and `lllanguage` public APIs stay unchanged.

`llgenerate` remains a pure service with owned results and no file I/O. Every
request freshly checks source/encoding, frontend admission, parser construction,
comment policy, stages, diagnostics and output. A hit cannot bypass those
checks, current limits or publication rules. Cache state is not grammar policy.

## Service contract

The request factory takes `source`, `format='rxas'`, `filename='<source>'`,
`limits=.lllimits..policy()`, `rxl=0`, `bytes=67108864`, optional
`?lexical=.binary`, and trailing `workers=0`. Workers accepts 0, 1, 2, 4 or 8;
it changes only cold DFA construction scheduling. The capsule queries are:

| Call / input | Required behavior |
|---|---|
| `lexical` omitted | Existing cold behavior, with no capsule key/encoding construction overhead. |
| Present empty binary | Cold build; make its current reusable capsule available on success. |
| Present nonempty binary | Try checked reuse; any candidate miss falls back to cold construction. |
| `lexical() -> .binary` | Owned candidate only after successful opted-in `rxas`/`crexx` generation; otherwise empty. |
| `reused() -> .int` | 1 only after successful generation used the admitted complete DFA set; disabled/cold/graph/error requests return 0. |
| `workersused() -> .int` | Actual cold-build shard count; graph inspection and a complete capsule hit return 0. |

Queries join the existing once-only request evaluation; repeated queries neither
rerun generation nor change results. A tentative hit followed by any current
admission/output error exposes no output or capsule and reports `reused()=0`.
Graph output does not construct/use capsules. Unstamped manual builds stay cold,
returning empty `lexical()` and zero `reused()` even when opted in.

The existing request `bytes` cap also bounds key construction and capsule
encoding/decoding. Stop canonical key construction at the cap and disable
reuse/capsule production for that request, preserving ordinary cold admission
and output; do not materialize an unbounded key and check size afterward. Reject
an oversize candidate as a miss before decoding. If successful cold generation
cannot encode its capsule within that cap, omit the candidate; generated output
still obeys its ordinary cap. No new high-water or resource-limit API is added.

## Private capsule and identity

Use a private versioned, data-only capsule: no executable code, new installed
provider or public format-stability promise. It contains the immutable main DFA
and every required shield DFA as **all-or-miss**, plus the construction counts
needed to reproduce existing generated headers. Validate image dimensions and
NFA/DFA counts against the exact matching limits. Reconstruct current policy,
source associations and emitted metadata from the new document.

The key covers:

- The private automated generator-source stamp and image/encoding/Unicode identities.
- Canonical ordered reachable lexical graph topology, operations, ordered
  members/operands and literal bytes, actual emitted/skip IDs and rule priorities.
- Ordered shield roots and associations, covering every outside-comment pattern.
- Exact effective `nfa.states` and `dfa.states` construction limits.

Deterministically renumber reachable graph nodes from ordered roots/edges;
exclude incidental raw graph IDs, source lines/labels, parser/AST productions,
source filename and unused/non-emitted token declarations. A declaration change
that changes an actual emitted ID still changes the key. Preserve ordering and
topology; this is not an algebraic equivalence or language-minimization pass.
Do not change `llcore.signature` or add a generic fingerprint API.

Changing lexical construction limits requires cold checks, even if a previous
image happens to fit. Lower limits must never inherit admission from a previous
higher-limit build. Other current policies/limits are freshly applied normally.

## Admission, failures and trust boundary

Missing, stale, malformed or oversize candidate data gives cold construction
with `reused()=0`. Decoder validation checks bounded lengths, overflow, counts,
duplicates and entire input consumption, then admits every image through the
current immutable loader. Partial main/shield reuse is not allowed.

A candidate failure must not leak cache diagnostics into current specification
admission. Source, budget, construction and output failures still fail normally
and expose no artifacts. This does not promise recovery from unrelated host
failures or that every valid-looking bit flip is detected by the service.

The candidate is a trusted host-owned compilation artifact, not authentication
or proof against maliciously rewritten semantics. The service checks structure
and key. Exact SHA256 integrity of persisted bytes belongs to the persistence
host: direct callers reuse owned service outputs or validate stored bytes
externally. Do not introduce a new `rxhash` bootstrap/provider dependency.
The CMake wrapper checks the capsule checksum before supplying a candidate.

## CLI transport

Use `--lexer-in PATH` and `--lexer-out PATH`, at most once each, for `rxas`
and `crexx` only; reject either with `--graph`. Paths must be mutually distinct
and must not designate the source path. Reject exact `stdin`, `stdout` and
`stderr` transport names before I/O. Lexical spelling normalization and a
conservative input/source-byte equality guard are not full filesystem
canonicalization. Create `--lexer-out` scratch exclusively with existing `wbx`
I/O, refusing every existing destination, including symlink/hardlink aliases;
never truncate an input. This is transport, not a second cache
policy or a public capsule format.

Read/write bounded binary data through existing B I/O primitives, without
`rxfs`, `rxhash` or another provider import. The wrapper handles missing/stale/
damaged persistent caches; explicit CLI transport I/O errors fail. Successful
generated stdout remains unchanged. Finish and successfully close any requested
scratch capsule output before writing generated stdout, so a capsule I/O failure
emits no generated artifact. The lexical output path is caller-owned scratch:
direct CLI writes have no atomic publication guarantee; the wrapper owns publication of real products.

## CMake persistence and atomic publication

Use boolean `REUSE_LEXER=ON` for `generate.cmake`. Derive one private cache
location from `OUTPUT`; do not accept a freely shared cache path. The research
C grammar and optional target RXAS grammar opt in. Global, user and bootstrap
caches stay disabled by default. The persistent ignored-build artifact is owned
and cleaned by its generation target; it is not a log, receipt or retained
diagnostic bundle.

For `REUSE_LEXER=ON`, lock the canonical output producer and its derived cache before reading,
generating or publishing. Use unique owned staging, never another invocation's
`.tmp`. A missing cache is not an output prerequisite and must not force an
otherwise up-to-date generation command to run. Maintain one output producer.
Reuse-disabled generation still uses unique staging and atomic rename, without
shared cache state or a persistent cache lock.

The private manifest records SHA256 of the actual `rxlang` executable, or the
ordered VM plus linked-image pair, the wrapper identity and capsule checksum.
The prepared RXAS grammar build may instead pass its checked
`generator.identity` as the wrapper's generator fingerprint. That identity
hashes the maintained Level L source closure, library/SDK images, seed compiler,
assembler, VM and C packer, the native C compiler and flags, RXPA shim, the
compiled `rxlinkmain` object and `rxdaslib`. It deliberately omits the separate
inline-service object: generation invokes ordinary `rxlink -s` without an
inline-service selection, and that path returns before entering the service.
An inline-service-only relink therefore may reuse a capsule; changing the
linker main object or any listed dependency invalidates it. Callers without a
prepared identity retain the exact executable fingerprint contract.
The `.rxl` source is not the persistence key: parser-only edits must be able to
reuse matching lexical construction after fresh full admission.
Reuse assumes unchanged generator/stamp artifacts. A normal post-commit version
relink can change seed-tool hashes and the actual executable fingerprint, causing
an intentional miss even when lexical semantics did not change; reuse across
such artifact changes is not promised.

Run generation and validation entirely before publication. Failed generation
changes neither prior output nor cache. Replace staged cache data and manifest
atomically per file, with the manifest last as commit marker; an interrupted or
inconsistent pair is a miss on the next invocation. Do not rewrite an equal
capsule or equal generated output. Publish changed output atomically as the real
product. The prepared RXAS grammar, bootstrap L1/L2 syntax and Unicode lexer
each own a successful-generation stamp and the generated RXAS as its byproduct,
then assemble that RXAS in a separate rule.
An equal RXAS therefore does not force reassembly, while the success stamp
prevents repeated no-op generation after a relink. Non-Ninja generators run a
cheap missing-byproduct guard because Make does not rebuild an absent RXAS from
an intact success stamp; that guard uses the same generation owner only when
the file is absent. A cache
may remain independently valid if final output publication is interrupted;
there is no claim of a multi-file filesystem transaction across all products.

## Automated stamp and bootstrap closure

Use one private automated content stamp shared by L0/L1/L2. Its explicit,
checked source-closure manifest covers stable logical paths plus content hashes
of maintained generator/frontend/SDK/property data and build transforms. Include
the existing pre-L0 `library.rxbin`, `rxfnsl.rxbin` and native seed tool identities/
flags needed to bind the direct service's construction implementation. These
are already-built prerequisites and introduce no reverse bootstrap edge.
Build dependencies cover the whole declared closure, including new modules;
a manual version bump alone is insufficient.

Exclude downstream/stage-generated outputs and grammar/linked images, the stamp
itself, timestamps and absolute paths. Inject the same private generated literal
through supported CMake, standalone and bootstrap source preparation. Unprepared
manual source disables reuse rather than sharing a placeholder identity. The
wrapper's actual executable or VM/image fingerprint additionally detects native,
backend or other build changes not represented by a source stamp alone.
No dependency points back to research, and no new native provider or bootstrap
cycle is introduced. Check the source manifest/dependency coverage and narrow
L0/L1/L2 fixed point; do not silently rely on stale prepared source.

## DFA frontier MapReduce construction

The Level L regex builder owns the NFA, byte classes, closure and canonical
subset keys. Its serial construction now emits only accepted `(class, target)`
pairs before reducing each class in the established state order. A parallel
worker may calculate the complete closure and canonical key for an assigned
state/class range from an immutable, worker-owned NFA snapshot. It must return
data only: no DFA ID, shared register/value pointer or publication authority.
The reducer consumes results in original state then class order, checks exact
subset equality after bucket selection, applies the existing state limit at the
same first failing transition and publishes only a complete result. A worker
failure cancels its frontier and leaves the ordinary serial path available.

The bootstrap generator is Level B. VM task workers provide isolation and
copied messages; the Level L controller supplies each worker's immutable NFA
snapshot and bootstrap-safe callable binding. The B `.tasktarget.binding()` is
compiler-reserved, and the Level L bootstrap deliberately has no classlib
dependency. One single-worker pool per shard
provides stable worker ownership without relying on the provider's private
round-robin scheduling. The internal `lllextransport` RXAS module supplies the
bootstrap-safe boundary: authored `.task1` metadata names its
binary worker wrapper, and RXAS/RXBIN own the callable ID, image digest and
signature digest in the sealed 80-byte binding. The wrapper calls the ordinary
B `llregular.worker(request=.binary)->.binary` procedure. The shim encodes RXCV
binary arguments and checks completion schema, ticket, successful state and
binary result; it does not interpret lexer packets or implement closure.

Each shard has a one-worker/admission-one channel and one outstanding request.
The controller releases every successfully observed request. Partial setup,
submission, worker, packet or reducer failure cancels and closes every opened
channel before generation returns, and publishes no partial output or capsule.
The internal transport procedures are `open()`, `start(channel,request)`,
`wait(channel,ticket)`, `release(channel,ticket)` and `close(channel,cancel)`;
nonzero `cancel` selects cancelling close. Status failures raise `ERROR` with
an `LL_LEXER_WORKER` diagnostic containing operation and status. The raw private
packet cap is 16 MiB minus 4096 bytes, leaving room for RXCV envelopes and completions.

`LNF1` encodes a version, NFA count, class count, ordered class representative
bytes as u32 values and exactly 272 bytes per NFA state. `LLW1` carries an INIT
snapshot once per shard or bounded WORK rows containing source-state ID, class
range and consuming NFA IDs. `LLR1` returns complete ordered rows of nonempty
class/canonical-subset pairs. All header/ID fields are little-endian u32. The
Level L owner validates extents, IDs, ordering, sequence and coverage, with at
most 4096 state/class pairs per request. Workers retain only their own immutable
snapshot; the reducer alone assigns DFA IDs and checks deterministic limits.
Within each frozen frontier, one-state/class-interval tiles use the same checked
packet format. Their worst reply is `32 + class-span * (8 + 4 * NFA-count)`
bytes. Serial construction uses the full class interval and writes the same
kernel's keys directly, skipping local packet encode/decode and any transport
ceiling, so worker framing cannot reduce the serial input domain. Parallel
intervals also adapt toward two to four tiles per
worker per frontier. Sorted class-list lower bounds restrict candidate work to
the requested interval; narrow intervals can scan their masks directly.
Only compact descriptors are queued. Each worker owns at most one outstanding
request; rotating completion polls release and refill ready slots immediately.
When no worker is ready, a finite wait prevents spinning. The internal
`observe(channel,ticket,waitus)` returns empty only for WOULD_BLOCK (10) at zero
wait or TIMEOUT (11) at positive microseconds. These outcomes retain the pending
ticket. Every successful tile is validated once before the original ordered
reducer, preserving canonical IDs and the first failing DFA-limit transition.
The builder's `tilesused()` reports actual WORK submissions/executions; a single
expensive pair can still limit parallelism.
The kernel's shared sparse/dense membership encoder writes exact ascending
signed-i32 NFA IDs without sorting each transition queue. Sparse block marks
are worker-local reusable scratch, cleared only for touched blocks; dense sets
use linear scanning. Sparse work is `O(K + N/32 + 32*T)` for K queued states
and T touched blocks, while dense work is `O(N)`. Keys are encoded and their
unique member counts checked before every queued active cell is cleared.
The public arbitrary-queue `subsetkey` keeps its existing sorting semantics.

`--lexer-workers 0|1|2|4|8` selects serial or actual worker shards; zero remains
the CLI and callable default. An explicit nonzero cold build uses pools or
fails, with no silent serial fallback. The callable request appends `workers=0` and exposes actual
`workersused()`; graph inspection and complete capsule reuse use zero workers.
The CMake cache option `CREXX_LEVEL_L_LEXER_WORKERS` defaults to zero and forwards
the general selection to maintained generators without a target-specific
profile; direct generation wrappers accept `-DLEXER_WORKERS`.
Scheduling is excluded from lexical semantic identity, so serial/worker RXAS
and capsule bytes must agree. Compare one, two, four and eight workers on the
same grammar; retain serial execution when worker setup, copying or memory
cost dominates. The adapter source is part of the generator stamp and linked
Level L library used by each bootstrap stage.

The approved narrow build policy defaults only the single maintained RXAS
grammar owner to four workers, through
`CREXX_RXAS_GRAMMAR_LEXER_WORKERS=4`; set this option to zero for serial
construction. This selected owner has same-source serial/worker RXAS and
capsule parity; it does not qualify a parallel default for other grammars.
The snapshot cap admits at most
61,662–61,665 NFA states, depending on class count,
while the ordinary NFA allowance is 65,536; a general worker default would
reduce the admitted domain. Concurrent four-worker generators each own their
worker contexts, NFA copies and scratch. Evaluate aggregate build scheduling
separately from one generator's elapsed time and resident memory; neither the
packet cap nor the generation byte allowance bounds process memory.

## Qualification boundary

The maintained generic controls cover identity hits/misses, fresh parser errors,
source/RXAS parity, priority, Unicode/spans/comments, malformed or oversized
capsules, lowered limits and atomic output/cache publication. Worker controls
use independent DFA/token targets, ordered serial/worker parity and raw transport
failure cases. Compiler consumers retain their separate language regressions.
These bounded component contracts do not establish arbitrary-grammar speedup,
aggregate build-memory safety, authenticity of persisted data or wider platform
acceptance. Current acceptance and future work belong to the generic plan.
