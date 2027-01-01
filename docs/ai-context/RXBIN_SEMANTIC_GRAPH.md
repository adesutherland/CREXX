# RXBIN 009 semantic graph and universal XIP container design

Status: T6 logical design retained; C3-style/R1 process-local views,
one-time VM callable/factory binding, generation-guarded site caches, and
universal compressed halfword / XIP container layout active; container magic
bumped to `009` (`cReXx009` / `RX*9`) unifying `RXBIN 008` and `.rxnbin`
(`rxnano-pack.crexx` retired) across all five VMs (`rxbvm`, `rxtvm`, `rxlean`,
`rxwasm`, `rxnano`) and tools alongside the `UOR64` `64`-byte single-domain
union register layout (`24 B`/`16 B` on `rxnano`); graph-seed compaction and
late-overlay work remain

Date: 2026-12-31

Implementation review: the rejected milestone-1 code allocated and walked
relationships per query, duplicated four type fields on every VM value and
rescanned VM modules/procedures while resolving dynamic targets. The selected
first repair preserves the portable six-section seed but materializes dense
assignability/dispatch/factory/provider views and stable `RxGraphTypeRef`
descriptors inside `rxbin` after graph build or deserialization. Under `UOR64`
(`RXVM_VALUE_LAYOUT_NAME == "UOR64"`, `RXVM_VALUE_ABI_VERSION == 4` in
`interpreter/rxvalue.h`), `rxvm` and `rxlean` registers are single-domain
1-cache-line tagged unions statically asserted at `sizeof(value) == 64` bytes
(with inline `RXVM_VAL_OBJ` storing `RxGraphTypeRef *` directly, `43 B` inline
`RXVM_VAL_SSO` + UTF-8 rune cursor, and inline `RXVM_VAL_CSTR` literal views,
while `rxnano` uses its `24 B` LP64 / `16 B` ILP32 `nano_value` union). The VM binds
every portable callable ID to `proc_runtime *` once per semantic generation,
materializes bound factory/provider rows, and owns generation-guarded
method/factory instruction-site caches. `RXBIN 009` (`cReXx009`) keeps hot
runtime sections (`RXM9`, `RXQ9` `uint16_t` width-flagged halfword bytecode
with native `hw_pc` offsets, `RXC9` with an `O(1)` `pool_first[]`+`slot_off[]`
XIP slot directory and NUL-terminated strings, and 8-byte-aligned `RXG9` graph
facts) raw and 8-byte aligned by default for zero-copy `mmap`/Flash/CMS `DCSS`
XIP execution on `rxnano` and fast single-pass `bin_code[]` decoding on
`rxvm`/`rxlean`/`rxwasm`/`rxforge`, while LZSS-compressing cold `RXD9` metadata
and `RXI9` graph search indexes on disk by default (with `--compress` for full
per-section LZSS and `--endian=be` for pre-swapped big-endian XIP). The graph seed is still broader than the minimum runtime view. Measurements and repair options are in
[`performance/NR-04A-RXBIN-007-IMPLEMENTATION-REVIEW.md`](https://github.com/adesutherland/CREXX/blob/108257c3d5ecfed961471fc79fa4c955dfd4eb7c/performance/NR-04A-RXBIN-007-IMPLEMENTATION-REVIEW.md); the first repaired
evidence is in [`performance/evidence/2026-07-16-nr-04a-c3-candidate/`](https://github.com/adesutherland/CREXX/tree/108257c3d5ecfed961471fc79fa4c955dfd4eb7c/performance/evidence/2026-07-16-nr-04a-c3-candidate) and the
bound/cache gate is in
[`performance/evidence/2026-07-16-nr-04a-bound-cache/`](https://github.com/adesutherland/CREXX/tree/108257c3d5ecfed961471fc79fa4c955dfd4eb7c/performance/evidence/2026-07-16-nr-04a-bound-cache).

## 1. Decision and scope

RXBIN 009 (`cReXx009`, superseding `008` and retiring `.rxnbin` /
`tools/rxnano-pack.crexx`) is a deliberate format break. `rxas`, `rxlink`,
`rxdas`, `rxvm`, `rxbvm`, `rxlean`, `rxwasm`, `rxnano`, `rxforge`, `rxc` binary
imports, `llbinmeta`, `crexx-contract`, `rxdb`, `rxcpack`, tests, and other
RXBIN consumers move together. A `009` reader rejects `008`, `007`, and `006`
at the 8-byte magic header check with no backward-compatibility fallback.
Repository and installed RXBIN artifacts must be rebuilt.

The format adds a first-class semantic graph for fast type, member, callable,
factory, class, and interface traversal. The graph stores facts and indexes;
it does not define language rules for inheritance linearization, override
selection, default conflicts, visibility, assignability, or factory scoring.
Those decisions remain with the linker/VM language policy or a registered
language runtime.

The selected architecture is T6:

- an immutable, linker-built graph and optional resolved views for a packaged
  image;
- numeric graph operands and image-local identities on ordinary runtime paths;
- an append-only runtime overlay for late-loaded and native definitions;
- generation-guarded monomorphic/polymorphic instruction-site caches; and
- one query surface across the sealed seed and overlay.

Milestone 1 originally implemented the portable six-section container in `007`
(now `008`), sealed semantic graph, link-time graph rebuild/re-ID, numeric graph
operands, runtime type identities, indexed relationship/member/factory queries,
checked reader, and RXDAS graph validation. The process-local resolved views,
callable/factory binding and sealed-image instruction-site caches are now
implemented. The append-only late-load overlay and compact portable
policy-view/seed schemas remain T6 follow-on work; measurements in section 7
select their physical representation.

This design deliberately optimizes the whole lookup path. Minimizing the
number of changed components is not a selection objective.

```mermaid
flowchart LR
    A["RXAS: module facts"] --> B["009 local graph, hw_pc halfwords & numeric operands"]
    B --> C["RXLINK: select, merge, validate, re-ID, reindex"]
    C --> D["009 sealed XIP image graph & hot/cold sections"]
    D --> E["RXVM/RXLEAN/RXNANO/RXFORGE: XIP or bound ProcRefs"]
    F["Late 009 or native facts"] --> G["Append-only context overlay"]
    G --> E
    H["Language policy adapter"] --> C
    H --> E
    E --> I["Generation-guarded instruction-site caches"]
```

## 2. Text-backed nodes, not text-only edges

Parameter and return types remain text-flexible, but runtime relationships do
not repeatedly compare that text.

Every distinct canonical type spelling has a type node. A node contains its
canonical UTF-8 text and a kind such as:

- built-in;
- class;
- interface;
- opaque/external; or
- language-defined type expression.

Member records embed their return-type `RxGraphId` and a contiguous range of
`RxGraphParamRecord` entries (`type` `RxGraphId` plus reference, optional, and
variadic parameter flags rather than separate type names), while callable
records store their canonical symbol and descriptor text alongside optional
owner/member IDs and portable procedure identity.
The type node makes canonical text recoverable for diagnostics, `typeof`,
tooling, and a language-policy callback while dense IDs make traversal and
comparison cheap.

Built-ins such as `.void`, `.object`, `.boolean`, `.int`, `.float`, `.decimal`,
`.string`, and `.binary` are ordinary preseeded type nodes with a built-in flag. They do
not require a separate runtime type path. A language runtime may seed
additional built-ins before graph finalization.

An unknown referenced type becomes an opaque node rather than a dangling text
reference. `rxlink` may merge that node with a class or interface declaration
of the same policy-canonical key. If it remains opaque, the graph still
preserves and indexes it; the active language policy decides whether that is
valid and what operations it permits.

IDs are never public or stable across files:

- RXAS assigns module-local dense IDs;
- RXLINK assigns new linked-image IDs and rewrites every graph and instruction
  reference;
- the VM may assign context/overlay IDs while binding a sealed image; and
- canonical text plus declaration origin is the portable identity.

Graph IDs and table indexes are fixed-width 32-bit values, with
`UINT32_MAX` reserved for `RX_GRAPH_NONE`. Section file offsets and byte sizes
are 64-bit. An image exceeding the graph-ID space is rejected rather than
silently widening the runtime hot representation.

## 3. RXBIN 009 container

RXBIN 009 (continuing the six-section architecture introduced in `007`/`008`
while adopting `rxnano`'s compressed width-flagged `uint16_t` halfword bytecode
and 8-byte-aligned XIP layout) uses one fixed-width container (canonical
little-endian by default, or pre-swapped big-endian XIP when linked with
`rxlink --endian=be` under `RXBIN009_FLAG_BIG_ENDIAN`). The same shape
represents a standalone RXAS result and a linked image; a standalone result
simply has one module.

The header contains the magic/version (`cReXx009`), header size (`64`), structural
`format_flags` (`RXBIN009_FLAG_BIG_ENDIAN = 1`, `RXBIN009_FLAG_STRIPPED = 2`),
total file size, section count (`6`), module count, and section-directory offset
(`64`). Each directory entry contains a section kind, flags, alignment, file
offset, stored byte size, and expanded byte size. No serialized structure
contains C `size_t`, native pointers, or compiler padding.

The six-section vocabulary is:

1. **module directory (`RXM9`)** — module names, descriptions, flags, globals,
   and ranges into module-owned halfword instruction/procedure/exposure/metadata
   data;
2. **instructions (`RXQ9`)** — `uint16_t` width-flagged `[w3:2 | w2:2 | w1:2 | op:10]`
   halfword instruction streams (`w1 == 3` escape halfword for `4..8` operands)
   with native halfword (`hw_pc`) branch, `.jtable`, `PROC_CONST.start`, and
   metadata addresses;
3. **constant data (`RXC9`)** — an 8-byte-aligned `O(1)` XIP slot directory
   (`pool_first[0..pools]` + `slot_off[0..total_slots-1]`) followed by ordinary
   constants (with explicit trailing NUL bytes on `STRING_CONST`, `PROC_CONST`,
   `EXPOSE_PROC_CONST`, and `EXPOSE_REG_CONST` for zero-copy C string views);
4. **canonical metadata (`RXD9`)** — ordered metadata required by generic
   introspection, compiler import, `RXI1` inlining capsules, source/TRACE,
   RexxDoc, and tools;
5. **semantic graph (`RXG9`)** — normalized nodes, signatures, declared facts,
   portable `hw_pc` procedure references, and graph-local text padded to
   `align8(48 + string_bytes)` before 8-byte-aligned fact rows;
6. **semantic indexes (`RXI9`)** — materialized search, adjacency, dispatch,
   factory, and provider indexes.

Optional versioned policy views, such as resolved dispatch or assignability
tables, are a future extension. They are not a seventh base section and cannot
be emitted under the frozen six-section schema without a feature/schema change.

Source/TRACE and inline stripping (`rxlink -s`, setting `RXBIN009_FLAG_STRIPPED`)
operate on `RXD9` and do not remove the semantic graph required by execution.
By default, hot sections (`RXM9`, `RXQ9`, `RXC9`, `RXG9`) remain raw and
8-byte-aligned (`flags = 0`) so `rxnano` (and `rxcpack --c-array` embedded
`.rodata` images) mount `.rxbin` directly zero-copy in place (`0 B` bytecode or
literal heap allocation), while cold sections (`RXD9`, `RXI9`) use deterministic
LZSS compression on disk when smaller (`--compress` enables optional LZSS across
all six sections for archival transfer). `rxvm`, `rxlean`, `rxwasm`, and
`rxforge` decode `RXQ9` in a single pass into `bin_code[]` while remapping
`hw_pc` addresses to `word_pc`.

A linked image owns one semantic graph for all selected modules. It does not
repeat a per-module graph beside a shared pool. Module origin is retained on
declarations and portable procedure references so diagnostics and policy code
can recover provenance.

### 3.1 Frozen base container layout

All integers below are unsigned little-endian unless `RXBIN009_FLAG_BIG_ENDIAN`
(`1u << 0`) is set in `format_flags` (note that `.jtable` `BINARY_CONST`
payloads always keep explicit little-endian target halfwords). File offsets and
byte sizes are `u64`; IDs and counts are `u32`; signed values are
two's-complement. The writer emits canonical zero bytes for reserved fields,
8-byte `RXC9`/`RXD9`/`RXG9` alignment padding, and 8-byte inter-section
alignment gaps; the reader rejects non-zero bytes in reserved fields, padding,
and inter-section gaps. Section starts are eight-byte aligned.

The 64-byte file header is:

| Offset | Width | Field | Required value |
|---:|---:|---|---|
| 0 | 8 | magic/version | ASCII `cReXx009` |
| 8 | 4 | header size | `64` |
| 12 | 4 | `format_flags` | `0`..`3` (`bit 0` = `BIG_ENDIAN`, `bit 1` = `STRIPPED`) |
| 16 | 8 | total file size | exact container byte count (8-byte aligned) |
| 24 | 4 | section count | initially `6` |
| 28 | 4 | module count | at least `1` |
| 32 | 8 | section-directory offset | initially `64` |
| 40 | 24 | reserved | zero |

Container-level VM capability flags remain retired (since `008`): offset
`12..15` carries only structural wire-encoding flags (`BIG_ENDIAN` and
`STRIPPED`), while optional host capabilities (`DECIMAL`, `FS_IO`, `NET_TLS`,
`CONCURRENCY`, `REFLECTION`, `CLOCK`) are owned and announced by the executing
VM profile (`rxvmcaps.h`, `GETENV("__CREXX_VM_*")`, and catchable runtime
`NOT_IMPLEMENTED` on excluded opcodes). Unknown bits (`format_flags & ~3u`) are
rejected at header validation.

Each 40-byte directory row contains `kind:u32`, `flags:u32`,
`alignment:u32`, `reserved:u32`, `file_offset:u64`, `stored_size:u64`, and
`expanded_size:u64`. Directory rows are sorted by kind and initially contain
exactly one each of `MODULES=1`, `INSTRUCTIONS=2`, `CONSTANTS=3`,
`METADATA=4`, `GRAPH_FACTS=5`, and `GRAPH_INDEXES=6`. A section may be empty
only where its schema permits it. Sections may not overlap the header,
directory, one another, or the end of file. A raw section has flags zero and
`stored_size == expanded_size`. A compressed section has
`RXBIN009_SECTION_LZSS`, `stored_size < expanded_size`, and contains the
bounded 4-KiB-window LZSS stream used by the shared RXBIN codec.

The module section begins `RXM9`, schema `1`, module count, and constant-pool
count, followed by one 88-byte record per module and then its UTF-8 name and
description bytes. A record contains, in order:

| Width | Field |
|---:|---|
| 8 | name offset within module section |
| 8 | name byte size including NUL |
| 8 | description offset within module section |
| 8 | description byte size including NUL |
| 8 | instruction byte offset (`hw_off * 2`) within `RXQ9` |
| 8 | packed instruction byte size (`hw_len * 2`) |
| 8 | expanded `bin_code` word count (`inst_words`) |
| 4 | constant-pool index |
| 4 | module flags |
| 4 | signed globals count |
| 4 | procedure-head constant ID or `RX_GRAPH_NONE` |
| 4 | exposure-head constant ID or `RX_GRAPH_NONE` |
| 4 | metadata-head ID or `RX_GRAPH_NONE` |
| 8 | reserved zero |

The instruction section begins `RXQ9`, schema `1` (16-byte header), then the
2-byte-aligned per-module `uint16_t` halfword ranges named above. Each
instruction begins with `[w3:2 | w2:2 | w1:2 | op:10]` (`0` = 1 halfword,
`1` = 2 halfwords / 32-bit, `2` = 4 halfwords / 64-bit; `w1 == 3` introduces an
escape halfword encoding operand count `4..8` plus 2-bit widths for all
operands). Constant-bearing operands contain pool-local constant IDs,
graph-bearing operands contain graph IDs, and branch/`.jtable` targets carry
module-local halfword offsets (`hw_pc`).

The constant section begins `RXC9`, schema `1`, pool count `P`, and constant
record count, followed at `+16` by `pool_first[0..P]` (`u32`, `pool_first[0] == 0`,
`pool_first[P] == total_slots`) and `slot_off[0..total_slots-1]` (`u32` byte
offsets from `RXC9` start, `0` for metadata/unallocated IDs), zero-padded to an
8-byte `dir_end` boundary before the 24-byte-enveloped (`pool:u32`, `id:u32`,
`kind:u32`, `flags:u32`, `payload_size:u64`) constant records. Metadata begins
`RXD9`, schema `1`, pool count, and metadata record count, with 24-byte
envelopes starting directly at `+16`. IDs share one namespace within a pool
across `RXC9` and `RXD9`. `STRING_CONST`, `PROC_CONST`, `EXPOSE_PROC_CONST`, and
`EXPOSE_REG_CONST` include an explicit trailing NUL byte in `payload_size` (not
included in `STRING_CONST` `byte_len` / `char_len`) so XIP consumers can borrow
NUL-terminated C strings directly from `.rodata` / `mmap`. Metadata begins with
`prev:u32`, `next:u32`, and `instruction_address:u64` (in `hw_pc` units).

A procedure without a code address uses `UINT64_MAX` in its serialized start
field and native `SIZE_MAX` after loading.

Graph facts begin `RXG9`, graph schema `1`, with `_strings` zero-padded to
`align8(48 + string_bytes)` before 8-byte `_frows` (`ProcRef.procedure_offset`
in `hw_pc` units); materialized indexes begin `RXI9`, index schema `1`. Both
sections repeat their relevant counts and the reader requires exact agreement
before publishing a graph.

Existing library archives remain concatenations of complete standalone `009`
containers. The reader accepts back-to-back containers and validates and owns
each independently. A linked image is different: it is one container with one
graph and one shared pool covering all selected modules.

### 3.2 Validation limits

The reader checks the declared extent before allocating a seekable file image
and checks counts and arithmetic before allocating derived tables. Compressed
sections must reduce size, may expand by at most the codec's 18-byte match
bound, consume their stored stream exactly, and reconstruct exactly their
declared expanded size. It rejects
overflow, identities outside the fixed-width space, module `name` or
`description` fields over 16 MiB (`rxbin008_section_text`), non-zero record
padding or inter-section alignment gaps,
truncated/trailing records or sections, wrong record kinds, module ranges
outside their section, instruction ranges that do not consume exactly their
declared bytes/word count, and graph/index invariant failures. The frozen base
reader requires exactly six sections. A later schema may define at most 32,
with a lower configurable file/resource limit if measurement requires one.

Milestone fixtures cover one-module, concatenated archive, and linked
multi-module containers; exact base header/directory invariants; 006 rejection;
facts/index disagreement; wrong-kind metadata references; undersized declared
files; unknown compression flags, malformed compressed streams, inconsistent
stored/expanded sizes; and RXDAS graph diagnostic text. Additional fuzz/property coverage for
all out-of-range IDs, overlap/truncation combinations, and resource ceilings is
part of the post-milestone hardening queue. Hash load factor and optional
policy-view encoding remain measurement-selected details.

## 4. Semantic graph contents

The normalized graph has three layers.

### 4.1 Nodes and signatures

In `binutils/rxgraph.c`, serialized facts use the following normalized records:

- **type nodes** (`RxGraphTypeRecord`) hold canonical UTF-8 text offset and
  length (`name_offset`, `name_length`), `kind`, `flags`, and 64-bit FNV-1a
  `hash` (declaration provenance lives on edge, declaration, and provider
  records rather than on the type node);
- **member nodes** (`RxGraphMemberRecord`) hold canonical method/factory name
  and descriptor text offsets, embedded signature `return_type` (`RxGraphId`)
  and parameter-range (`parameter_first`, `parameter_count` into
  `RxGraphParamRecord` entries carrying parameter `type` `RxGraphId` and `flags`),
  member `flags`, and `hash`;
- **callable nodes** (`RxGraphCallableRecord`) hold canonical symbol and
  descriptor text offsets, optional `owner_type` and `member` IDs, portable
  `ProcRef` (`module_index`, `procedure_offset`), `flags`, and `hash`;
- **factory records** (`RxGraphFactoryRecord`) identify an
  `(interface_type, member)` factory bucket (`RxFactoryId`); and
- **provider records** (`RxGraphProviderRecord`) associate an interface type and
  factory member with a concrete class, factory callable, optional match
  callable, `origin_module`, and `ordinal`.

A `MemberId` is the selector node ID, not merely a hash of its name. Its key
includes the canonical name and signature so the same selector can be shared
across declaring types and the representation admits future overloading without
changing the graph. Ownership, declaration kind, and origin live on declaration
facts. A `FactoryId` identifies an interface/factory-member bucket. A serialized
`ProcRef` is portable module/procedure identity; loader binding creates a
separate process-local pointer table.

### 4.2 Typed facts

The core relation vocabulary initially includes:

- class `implements` interface;
- class `inherits-class` class (representable, no current semantics selected);
- interface `extends-interface` interface (representable, no current semantics
  selected);
- type `declares-member` member;
- type `provides-member` member;
- member `implemented-by` callable; and
- class `provides-factory` interface factory member.

Edges retain declaration origin and ordinal. Exact identities are canonicalized
structurally; conflicting callable identities, duplicate serialized identities,
inconsistent relationship kinds, invalid provider/factory pairs, and class or
interface inheritance cycles are rejected. Language-level collision groups and
their resolution belong to a future policy adapter, never implicit
first/last-wins behavior.

### 4.3 Materialized indexes

A generic edge list is not the runtime fast path. Finalization (`binutils/rxgraph.c`)
materializes sorted serialized indexes plus post-validation process-local dense views:

- sorted 64-bit hash indexes (`RxGraphHashIndex`: `type_index`, `member_index`,
  `callable_index`) searched via binary search followed by a hash-match walk
  (`rx_graph_find_callable` returns one matching `RxCallableId` or `RX_GRAPH_NONE`);
- sorted outgoing and incoming relationship indexes (`RxGraphEdgeIndex`:
  `(type, relation, other, edge)`), where adjacency lookup binary-searches
  `(type, relation)` and walks contiguous matching rows;
- a sorted per-owner declaration index (`RxGraphDeclarationIndex`:
  `(owner, member, declaration)`), binary-searched by `owner` and walked across
  matching declarations;
- sorted dispatch, factory, and provider indexes (`RxGraphDispatchIndex`,
  `RxGraphFactoryIndex`, `RxGraphProviderIndex`); and
- process-local dense views materialized on `RxGraph` after validation
  (`assignability_view` bitsets, `dispatch_view`, `factory_view`,
  `provider_first_by_factory` / `provider_count_by_factory`, and stable
  `RxGraphTypeRef` runtime descriptors).

Outgoing and incoming indexes make both of these proportional to the answer,
not to the size of the image:

- "which interfaces does this class directly claim?"; and
- "which classes claim this interface?".

Member and provider indexes similarly support:

- declared/provided methods for a type;
- candidate implementations of a method for a class;
- whether a resolved policy view says a type supports a member; and
- every factory provider for an interface/factory across classes.

The distinction between a declared fact, a candidate set, and a policy-resolved
answer is explicit. The graph library never answers an ambiguous semantic
question by inventing a language rule.

## 5. Common binutils ownership

The shared implementation belongs in a compiled binutils library, not another
header-only serializer. Its repository-internal component boundary is:

- `binutils/include/rxbin.h` — declarative `009` container types and limits;
- `binutils/rxbin009.c` — checked `cReXx009` section codec (`RXM9`/`RXQ9`/`RXC9`/`RXD9`/`RXG9`/`RXI9`), halfword <-> `word_pc` translation, and validation, with
  `binutils/rxbin.c` retaining format-independent helpers;
- `binutils/include/rxgraph.h` — builder, immutable view, query, remap, and
  policy-adapter API; and
- `binutils/rxgraph.c` — graph construction, deduplication, 8-byte-aligned `RXG9`
  serialization, indexes, merge, and checked read-only traversal.

The build exposes one `rxbin` library used by `rxas-boot`, `rxvm`,
`rxbvm`, `rxlean`, and `rxc-boot` (while pure-Rexx `llrxbin.crexx` and
`llbinmeta.crexx` implement the matching pure-Rexx `cReXx009` producer/reader
surface for `rxas`, `rxlink`, `rxdas`, `crexx-contract`, and the Level B/G/C
compilers). Existing shared helpers
such as signature parsing are compiled into this target rather than duplicated
across consumers. `platform` remains the OS-specific library; `rxbin` includes
the portable fixed-width integer definition but does not link `platform`.

The optional research `llrxas` assembler shares this same boundary. Level B
owns parsing, operand selection, symbols/constants/metadata, layout and fixups.
A private call-only binding borrows resolved cells and complete existing
RXC8/RXD8 record buffers, materializes them through this owner, and returns
fresh RXBIN 008 bytes. It is not another source parser, serializer, graph
algorithm, public SDK or persistent format. The ordinary native writer and
this memory-output route share checked graph construction, section encoding,
compression and container construction.

The signature helper retains source parameter names for build-time tooling,
while contract comparison continues to use parameter types and flags. Argument
separators are commas at bracket depth zero; commas inside array dimensions,
such as `.string[2,3]`, are part of the type. Relative object spellings remain
valid selector identities. Tooling that needs a portable external type identity
must resolve them against the owning namespace and reject ambiguous matches;
`crexx-contract` performs that step in its private RXBIN adapter.

An imported callable may contain `.unknown` return or parameter types when its
source module was compiled before the defining module was available. During a
link, those fields are unresolved placeholders: a selected definition may
refine them to concrete types. Arity, reference/optional/variadic flags, and
every known imported type must still match. The linked callable adopts the
definition's complete descriptor and procedure reference. This refinement does
not reconcile two definitions or two contradictory known import contracts.
Compiler-generated source-import class stubs preserve each `expose` qualifier
in their `META_FUNC` projection so this strict comparison sees the same
reference contract that drove call generation.

These headers and the `rxbin` archive are not an installed external SDK. The
supported external metadata surface is the deterministic
`crexx.operation-contract/1` artifact produced by `crexx-contract`; RXBIN graph
IDs, structs, and acquisition details remain private and may evolve behind that
adapter.

The policy-neutral query surface provides operations equivalent to:

- find type/member/callable identities by canonical key;
- obtain node text, kind, flags, signature, origin, and portable procedure
  reference;
- enumerate typed incoming/outgoing edges;
- enumerate members by owner/name/signature;
- enumerate implementing classes for an interface; and
- enumerate factory providers for an interface/factory.

A future optional `RxGraphPolicy` adapter can receive normalized facts,
canonicalize language-specific keys, compute closures, choose
member/default/override outcomes, and build a versioned resolved view. Core
RXBIN/RXGraph code owns structure and bounds safety only. A VM can then use the
cREXX adapter or hand the normalized view to another registered language
runtime.

## 6. Producer and consumer responsibilities

### RXAS

Native `rxas` builds its normal in-memory `bin_code[]` instruction stream and
raw constant/metadata pool through parsing, optional flow optimization, and
backpatching, then hands the completed `module_file` image to `write_module()`
in `binutils/rxbin008.c`. The `rxbin008` writer invokes `rx_graph_build_crexx()`
to construct, finalize, and validate the semantic graph, materializes `.task`
bindings, rewrites graph-bearing operands, and emits a one-module `008`
container. Referenced external types/members are represented by opaque nodes, so
an RXAS module graph is complete even before link selection.

Type-, member-, and factory-bearing instruction operands use module-local graph
IDs in `008` (`rx_graph_operand_kind` in `binutils/rxgraph.c`): object
stamping/type tests (`objtype`, `objuninit`, `istype`, `checktype`) store a
type-node `RxGraphId`; `resolvemethod` stores a member-node `RxMemberId`; and
`resolvefactory` stores a factory-bucket `RxFactoryId`. Human-readable RXAS and
RXDAS syntax remains descriptor/text based.

### RXLINK

RXLINK reads only 008 inputs. Milestone 1 retains the proven metadata-driven
module-selection pass, then merges normalized graph facts by canonical identity,
preserves origin for diagnostics, assigns fresh image-local IDs, and rewrites
all graph-bearing instruction references.

Factory instruction remapping compares signature type spellings semantically,
not by raw source text. In particular, a source-short class type such as
`.lookup24` must resolve to the same declared factory member as its canonical
fully qualified spelling. When structurally equivalent buckets exist during
input normalization, operand resolution prefers the provider-backed bucket.
The real-image graph-operand audit reports providerless factory sites so linked
fixture tests can reject accidental orphan remaps without making providerless
buckets universally invalid for future late-binding scenarios.

It rebuilds every search and adjacency index for the selected image rather than
concatenating module indexes, validates the cREXX structural invariants, and
emits one sealed graph. The cREXX graph view admits only structurally
signature-eligible factory/match candidates; provider scoring and tie-break
policy remain in the VM. Moving link selection and further policy checks onto
the input graph is a measured follow-on optimization.

### RXVM and RXBVM

On container load, `rxbin008` and `rxgraph` deserialization validate section
bounds, graph IDs, flags, 64-bit hashes, sorted index order, edge/declaration
ranges, and typed constant-pool references once (serialized `ProcRef` fields
carry portable `module_index` and `procedure_offset` values), then materialize
the sealed graph's process-local `RxGraphTypeRef` descriptors, transitive
assignability bitsets, dense numeric dispatch/factory views, and direct provider
ranges. The VM loader and linker bind executable `proc_runtime *` procedures
separately when modules are loaded and linked into a `rxvm_context`. Canonical
metadata remains available for generic introspection and compatibility fallbacks.

Object values carry one immutable `RxGraphTypeRef *`. The descriptor owns the
canonical name/length plus graph/ID identity, so exact identity is pointer
equality and support/dispatch reaches the precomputed graph view. VM-only
synthetic object types use static descriptors with no graph. Numeric
type/member/factory operands provide the sealed-image fast path.

The VM builds one dense callable-target array per materialized graph while
linking a semantic generation. That cold pass resolves portable callable IDs to
`proc_runtime *` and materializes bound provider rows containing factory and
optional `match` targets. Sealed-image method selection uses an inline
descriptor dispatch load followed by the dense bound-target load. Factory
selection reads the bound bucket directly and has a direct path for a single
provider with no user `match`.

Runtime modules (`interpreter/rxvmload.c`) allocate a sparse
`rxvm_dynamic_site_cache` entry array sized only to the module's dynamic
`resolvemethod` and `resolvefactory` sites, paired with a dense
instruction-word-to-slot table (`uint32_t dynamic_site_cache_slots[inst_size]`,
`UINT32_MAX` for non-cached words) when at least one dynamic site exists. Method
sites have a two-way type/target cache; factory sites cache the bound bucket or
direct target. Both carry the semantic generation and clear on mismatch.
Serialized bytecode remains immutable. Wider small-polymorphic/megamorphic
policies are future workload-driven refinements, not prerequisites for the
current direct sealed path.

Currently, each loaded `008` container retains its own `RxGraph` and
container-local numeric graph operands, and the VM binds callables/factories per
materialized graph while falling back to canonical text across separate graphs.
In the planned T6 unified-context overlay, the first sealed image may retain its
dense IDs as the initial context-ID range while a late image supplies a
local-to-context remap during cold load into a runtime operand view, keeping the
serialized image immutable for `rxtvm`, `rxbvm`, `rxlean`, and `rxforge`.

### Late-loaded and native definitions

The T6 late-load design remaps late 008/native definitions into an append-only
overlay built by the same graph library. The current implementation preserves
the existing late/native compatibility path using canonical text when graph
identities do not share an image, then rebuilds complete process bindings and
increments the semantic generation after successful late linking. The
incremental overlay model below remains the next lifecycle implementation.

If a late declaration matches an existing opaque or declared canonical key,
its local node remaps to the existing context identity and new declaration
facts live in the overlay. The sealed node is not rewritten. Genuinely new keys
append context IDs.

An update is built and validated off to the side, then published coherently and
increments the semantic-universe generation once. Existing site caches fail the
generation check and refill. The first implementation may rebuild derived
closures/views for correctness; affected-row incremental rebuild is the
performance target. Removal, replacement, concurrent publication, and
generation wrap require explicit lifecycle rules before those capabilities are
enabled.

## 7. Measurements and implementation gates

> Historical `RXBIN 007` baseline evidence: the measurements and CTest counts in
> this section record the 2026-07-16 `NR-04A` `RXBIN 007` qualification gates
> that selected the six-section layout, C3 process-local views, bound
> callable/factory tables, site caches, and per-section LZSS compression later
> carried forward unchanged into `RXBIN 008` when `RXAS 1.0` compacted the ISA
> to 530 opcodes and retired container `feature_flags`.

T6 fixes the architecture, not every physical encoding. Short PoCs select the
fastest representation within it:

Milestone 1 was validated on 2026-07-16 with a complete Debug rebuild of all
generated RXBIN artifacts, focused graph/interface/runtime/wrapper coverage
(121/121), the complete RXLINK/RXDAS group (33/33), and all 1,846 Debug CTests.
A temporary-prefix install also proved that the installed `crexx -native`
surface finds `librxbin.a`, links a native executable, and runs it. These are
correctness and packaging gates, not performance results; no layout, cache, or
overlay choice is inferred from them.

The subsequent process-view/binding gate proves the sealed runtime target:
descriptor support/dispatch and direct factory/provider access are at
approximately control cost, final `RESOLVEMETHOD` and `RESOLVEFACTORY`
(historically `SRCMETHODSEL` / `SRCFPROCSEL`) attribution
is about 14 ns per instruction, and the focused final `rxvm` process is
70.54-76.05% faster than exact 006 evidence. Focused Debug coverage passes
82/82. The following section-compression slice reduces the retained interface
image from 126,972 to 37,458 bytes and retained RexxCPS from 869,908 to 273,858
bytes. Its same-cell interface and canonical RexxCPS Release results remain
within run noise of the bound/cache gate. Runtime performance and portable
size remain separate gates; compression closes the gross size defect while
compacting the graph seed remains optional follow-on work.

Size candidates should be iterated primarily through the separately buildable
`rxbin` library and `rxgraph_bench`: record serialized section bytes, retained
bytes/allocations, load/materialization time and the same control-cost hot
controls: sub-nanosecond descriptor support/dispatch/direct-target access and
approximately 1-ns bucket access. Each candidate must also assemble one real
RXAS image and link the fixed shared-image fixture, because canonical
constants/metadata and graph sections are codec/producer output rather than
graph heap.
Rebuilding the full compiler/VM is deferred until a candidate wins these
seconds-scale library/producer cells. The selected section compression changes
file/load cost without changing the materialized hot view; a compact graph seed
must prove that it reconstructs exactly that same view.

1. **008 codec/container:** file size, encode/link time, validation time,
   compression effect, aligned borrowability, and deterministic golden files.
2. **Graph layout:** construction time, retained/serialized bytes, positive and
   negative name lookup, incoming/outgoing traversal, member lookup, and
   provider enumeration for hash/adjacency alternatives.
3. **Resolved views:** bitset versus sorted/small-inline assignability and dense
   slots versus compact hashes for class/interface dispatch.
4. **Numeric operands and caches:** cold resolution plus monomorphic, bimorphic,
   small-polymorphic, and megamorphic sites in both VM modes.
5. **Late overlay:** update/publish cost, affected rows, invalidations, first
   post-load miss, and refilled steady state.
6. **End-to-end:** link/load-to-first-result, steady-state portfolio time,
   memory, image size, native/late-load behavior, tooling, and Debug/sanitizer
   correctness.

The comparator A/A-prime/C evidence remains useful, but none is a production
fallback for 006. Implementation proceeds in reversible measured slices; a
slower sub-encoding is replaced without reopening the T6 ownership model.

## 8. Deliberately unresolved language questions

RXBIN 008 can represent future class inheritance and interface inheritance,
but this design does not choose:

- single versus multiple class inheritance;
- interface inheritance rules;
- linearization or ancestor order;
- overriding, final/default, and conflict rules;
- visibility/access rules;
- structural versus nominal conformance; or
- new factory-provider selection semantics.

Those require separate language-design approval. The graph exposes the facts
and candidate sets needed to implement them quickly once selected.
