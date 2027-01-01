# cREXX Assembler Architecture (`rxas`)

`rxas` assembles RXAS 1.0 source into RXBIN 009 modules. The product command
uses the [Level B CLI](../../langtools/rxas/llrxas-cli.crexx)
and [assembly service](../../lib/rxfnsl/assemble/llrxasassemble.crexx). Physical
optimisation, RXI1 sealing and image construction run in Rexx. The compiler,
assembler and linker each own their transformations. The
[RXAS target guide](../../langtools/doc/rxas-design.md) describes the shared
catalogue, capsule format and linker admission rules.

### Bootstrap assembler

`rxas-boot` is the C99 seed assembler. Its [scanner](../../assembler/rxas_boot_scan.c)
and [line parser](../../assembler/rxas_boot_parse.c) use fixed token identities
and emit unoptimised RXBIN through the native assembler library. The scanner
recognises ASCII syntax and Unicode space separators and permits high bytes in
names. The parser diagnoses embedded NUL bytes and incomplete operand lists
and resumes at a later line or function header after malformed input. Assembly
errors preserve the previous output. The target builds without Lemon, re2c
or native optimisation passes. `rxaslib` shares direct emission and
backpatching with compiler import and CMS consumers. Only `rxas-boot`
links the optional editor adapter. The CMake alias `llrxas` resolves
to `rxas` and does not install another executable.

With `ENABLE_PARSER_MODE=ON`, the same front end supplies the
[DSLSH service](../../assembler/rxas_dsl.c). The product CLI starts its
adjacent `rxas-boot` for editor requests and passes the original arguments
and standard streams. The [bootstrap stages](../books/crexx_programming_guide/Building_cRexx.md#bootstrapping-without-installed-crexx-tools)
use the seed assembler before the pure Rexx tools are available.

### Source encoding

The product command reads UTF-8 assembly. Both `-e` and `-E` accept `UTF8` or
`UTF-8`, case-insensitively. An unsupported or missing encoding exits with status 2.
The C99 bootstrap on CMS/TSO raw profiles also supports the
[platform text codecs](../planning/beta-3/text-boundary-2026-09-28.md).
Conversion applies to source text at that platform boundary. RXBIN files use
binary I/O.

### Command-line interface

`rxas [options] source_file` accepts a filename or a stem. A bare name is looked
up in the working directory, then the semicolon-separated directories supplied
with `-l`, then the executable directory. A name containing a directory separator
selects that path directly. A filename without an extension gains `.rxas` for
file lookup. The RXBIN module name and description keep the requested basename.
For example, `rxas -l lib stem` records `stem` and `rxas lib/stem.rxas` records
`stem.rxas`. Neither form embeds the search directory.

| Option | Behaviour |
| --- | --- |
| `-O1`, `-O` (default) | Apply physical optimisation and seal eligible RXI1 inline capsules. |
| `-n`, `-O0` | Assemble without physical optimisation or automatic inline sealing. |
| `-O2` | Run the additional physical refinement round and seal eligible capsules. |
| `-o stem` | Write a file ending in `.rxbin`. An existing suffix is recognised case-insensitively. By default, use the requested input path with its `.rxas` suffix replaced by `.rxbin`. |
| `-l directories` | Search for bare input names and try bare output names in the working directory first, then the listed directories in order. Explicit paths bypass the list. Once a staging file is open, any write or commit failure ends the request. |
| `-E encoding`, `-e encoding` | Select the source encoding. |
| `-d`, `--stats` | Print the assembly and optimisation stage counters. Ordinary successful assembly is silent. Diagnostics go to standard error. |
| `-a`, `-i` | Print the running VM's host platform and pointer width, or the source-visible instruction inventory. |
| `-h`, `-?`, `--help` | Print usage. The short forms print `cREXX Assembler` first for ADDRESS clients. The long form starts with the usage line. |
| `-c`, `--license`, `-v`, `--version` | Print the licence or version. |
| `--syntaxhighlight [--stdio \| --port N] [file]` | Start the configured editor service. The default transport is stdio. |

`--opt-level 0|1|2` selects the same levels. `--seal-inline` and
`--no-seal-inline` override sealing. The CLI accepts `--limit name=count`,
`--work`, `--bytes`, `--opt-work` and `--opt-bytes` for advisory thresholds.
The library's `assemble` API retains its explicit allowances and defaults to level zero.

## 1. Assembler Pipeline

1. The [RXAS grammar](../../lib/rxfnsl/assemble/rxas.rxl) and physical input reader
   recognise procedure headers, labels, directives, literals and instruction
   operands. The parser projects them into source records with offsets for
   diagnostics. Hex literals contain zero or more paired hexadecimal digits.
   `.task`, task-valued `.const` and `.line` carry callable and source-location
   metadata. A `.line` anchor carries the RXBIN authored and exact flags (17).
   Omitting the filename reuses the preceding filename. The source-visible catalogue selects the opcode for each mnemonic
   and complete operand signature.
2. `llrxasassemble` inventories the module, records symbol and procedure
   definitions, constructs instructions and metadata, and resolves references.
   Each assembly request owns its symbol tables, buffers and result.
   The private builder moves completed records into a fresh module. The
   service transfers that module to the binding after checking admission.
   This keeps one record tree live across the handoff even for large
   self-hosted inputs. The reader's public `records()` result remains an
   independent snapshot. A refused request exposes diagnostics and no rows.
3. `llrxgraph` binds instructions, pool records and graph references to RXBIN
   components. At positive levels `llrxi1splice` optimises those components
   and `llrxi1capsule` seals eligible procedures. Level zero bypasses the
   physical passes.
4. The service serialises the completed module using `llrxbin`. The CLI
   publishes a staged output after successful assembly. Failed assembly or
   publication reports a diagnostic and preserves the previous image.

The catalogue has 544 opcode slots (`0..543`, retiring all 22 legacy 1-operand
`"R"` `XTOY_REG` instructions so every conversion uses a 2-operand
whole-register-killing `"RR"` `XTOY_REG_REG` overload alongside
whole-register-killing `LOAD_REG_DECIMAL` and `.string`-only `FREADCDPT_REG_REG`).
The VM-internal `INULL`, `INTERRUPT` and `IUNKNOWN`
entries have no RXAS source spelling (`541` source-accepted opcodes). The VM
profile determines availability across the core (`0..444`), decimal (`445..493`),
filesystem (`494..504`), networking (`505..526`), concurrency (`527..532`) and
reflection (`533..543`) capability groups. RXBIN 009 retires container-level
feature flags and uses header offset `12..15` (`format_flags`) solely for
wire endianness (`bit 0 = BIG_ENDIAN`) and debug-strip state (`bit 1 = STRIPPED`).

### Release 1 capsule production and caller cleanup

The [Release 1 plan](../release-1-plan.md#expanded-release-1-product-target)
assigns in-module inlining in B, G and C to the shared LLIR v2
[`llirinline` pass](../../langtools/doc/ir-design.md#inline-resolved-procedural-ir).
Source compilers emit ordinary procedures and calls without exporting
AST templates. The optimising pure-Rexx `rxas` (backed by
`llrxi1capsule` in `rxfnsl-rxas.rxbin`) is the sole producer
and trust root for cross-module `RXI1` capsules. It derives each capsule from
the callee's final optimised instructions.

After optimisation, `rxas` scans a candidate in `O(I_proc)`, where `I_proc` is
the procedure's instruction count. The default size limit is **40 instructions**
inclusive. The assembler demotes eligible read-only scalar `attrlink` spans to
`attrget{i,f,s}`, rewrites implicit-register forms such as `inc0`
through `dec2` with explicit register operands for remapping, removes dead
`numsci` setup (including `STRPOS`-based helpers such as `rxfnsb.pos`), and
normalises returns to a single normal exit. It preserves
live numeric effects and the duties on abrupt exits.

For a balanced B/G `SIGNAL_BLOCK`, the assembler remaps the local labels and
reuses the block's existing saves. For admitted unbracketed handler changes
such as `sigbr` or `sigcatch`, it emits one `sigpush` per affected tag at
entry, before any handler installation, and reverse-order `sigpop` at normal
exit. On a branch to a handler, the VM unwinds younger saves to the handler's
`stack_marker` even in the same physical frame. If the assembler cannot
represent the required exit duties, it omits the capsule. See the
[VM signal contract](RXVM_INTERPRETER.md#signal--interrupt-handling).

The assembler seals the normalised instruction cells and pool references in
one compact binary `RXI1` capsule under `RXBIN 009` `META_INLINE` (tag 16).
Its `isa_digest_u32` identifies the build's `llrxascatalog` instruction
catalogue derived from `rxops.h`. This is
the only Release 1 cross-module inline-body carrier. The pure-Rexx linker
(`llrxi1splice` in `rxfnsl-rxas.rxbin`) admits eligible call sites under a
two-tier **160-instruction** per-caller growth budget (admitting small leaves
of at most 12 instructions in lexical order before medium bodies of 13–40
instructions), splices admitted capsules in one batch, and invokes the
assembler's cleanup on **changed callers only**. The four steps use linear
scans and bitsets.

1. Demote eligible read-only scalar `attrlink` spans, forward EBB copies and redundant pure 2-operand `XTOY` conversions, hoist loop-invariant `attrlink` and pure `itos`/`dtos` conversions (`ctx_w == 0`), fold constant `brflags` and other determined branches, and remove unreachable code.
2. Fuse adjacent `<copy/tcopy> rDst, rSrc; <2op-xtoy> rDst, rDst` self-aliased pairs into `<2op-xtoy> rDst, rSrc` conversions when unpinned, eliminate same-domain single-use copies, and strip dead `null` instructions without merging distinct value domains onto one register.
3. Apply `local-borrow-ref` to eligible non-escaping local references.
4. Compact local registers by linear scan across 22 single-domain storage classes (separating `.int`, `.float`, `.string`, `.decimal`, `.binary`, `.object`, link buckets, non-recycled reference holders, and non-recycled polymorphic residuals) while preserving call-window constraints.

The [Release 1 RXI1 inlining contract](../../langtools/doc/rxas-design.md#cross-module-rxi1-inline-capsules-and-batch-splicing)
owns capsule admission, trust and relocation.

## 2. Core Internal Data Structures

The Rexx assembly service builds module records, pools and a semantic graph. The C99 bootstrap keeps its native buffers in `Assembler_Context` until it writes the same portable RXBIN format.

### Instruction Stream

The VM and C99 bootstrap represent decoded instructions with `bin_code` cells (defined in `binutils/include/rxdefs.h`). An instruction is represented by an opcode element, immediately followed by elements representing its operands.

The canonical operand format in `rxops.h` is a NUL-terminated signature: one
kind code (`R`, `I`, `S`, `L`, and so on) per operand. Consumers iterate that
signature instead of switching over a closed `FMT_*` enum. The in-memory
`no_ops` field remains a 32-bit `int`, preserving the eight-byte `bin_code`
cell; the practical operand-count bound is therefore the bytecode stream's
existing `INT_MAX`, not a small instruction-format ceiling.

The native `rxopmeta` view owns target-tool call and return descriptors,
ordered binding recipes, typed operand relocations and separate numeric-context
read/write masks. Recipe operand selectors are one-based, with zero denoting
absence. Fused call prefixes execute before result/count/argument-pointer
capture, within one instruction observation boundary. The `CALL R,P` form
clears its result before target resolution; counted and fixed forms do not.
Fixed `CALL1` through `CALL4` work across local/imported bytecode procedures and
native RXPA plugin functions. The generated Level L
catalogue projects these native contracts rather than maintaining another
instruction admission table.
`rxop_attribute_contract()` separately identifies strict one-based typed child
accesses. Its generated Level L queries are `attributekind`, `attributeobject`,
`attributeindex`, `attributevalue`, `attributecomponent` and `attributeflags`
(appended columns 134–139). Selectors are one-based; kind is 0 outside this
family, 1 for GET and 2 for SET. Container ATTRIBUTE_COUNT and register-index
INTEGER reads do not stand in for the selected child's typed access.
Shared flow reports a reached fixed call's encoded arity independently of
pointer-identity precision. Each captured argument still reports unknown active
storage/slot bindings when its snapshot cannot prove them. Counted windows keep
their separate count/presence and preparation requirements.

The same generated catalog projects the VM-owned `rxvmentry.h` default-entry
inventories through `programdefaultcontract()`, `programdefaultsignals()`,
`programdefaultresponse(name)` and `programdefaultnumeric(contextBit)`.
Responses use exact whole canonical names and return `unknown` for invalid,
wildcard, compound, padded or case-variant names. Numeric queries require one
exact canonical numeric-context mask and return -1 otherwise. These values
describe `program-default.v1`; they are not proof that a particular instruction
still has entry policy or that an initializer succeeded. VM inventory,
signal-code and numeric-default owners are part of the shared catalog
fingerprint and generation dependencies.

Direct inlining emits ordinary `RXAS 1.0` instructions; a site that cannot be
expanded retains its ordinary `CALL` / `CALL1..CALL4`. Hidden-execution inline
metadata directives and records (`.inlineexit`, `.inlineregion`, `.inlinerange`,
`.inlinedprivate`, `@module::proc()` `QPR1`/`QGR1`, `.inlineframe`, `.inlinemap`,
and `.entry=program-default`) are retired. The `.rxas` instruction stream is
self-describing. The transitional C source compiler's optional `META_INLINE` compiler
AST summaries are strippable build-time metadata.

Conservative component/flag may-effects describe possible access and never
prove a definition or kill. Successful-normal definitions, transport source
availability, literal sources and conversion dependencies are separate optional
facts. Unknown signal names and unresolved context dependencies remain unknown.
String character lookup caches in `rxvalue` are VM-private implementation state;
they are not published RXAS cursor components. `STRPOS` reads and writes its
first operand's integer component for the start position and result.

Owned locals begin semantically dirty on every normal procedure entry, even
when recycled storage contains physical bytes. A defined component with
unknown contents is distinct from dirty entry-dependent state. Argument
binding borrows the caller's availability and never initializes a dirty actual.
Whole register return transports components; the caller's typed use observes
them. A dirty observed component needs the standard diagnostic/clear or an
explicit unproved result.
Shared normalization clears only proved dirty reads at the owning entry.
Shared Level L normalization uses bounded normal control, retained handler cold
entries and scoped handler may-read effects. It does not enumerate exact policy
or saved-handler histories. Relevant unresolved values, bindings and physical
owners remain unknown; an unavailable implicit-signal route census alone does
not invalidate an independently proved normal value or owned-entry observation.

### Constant Pool

Strings, binary and floating-point literals, procedure mappings, debug metadata and exported symbols occupy typed pool records. In the native bootstrap and VM representation, each record starts with a `chameleon_constant` header carrying its type and size. The on-disk image uses portable record IDs.
Types include: `STRING_CONST`, `BINARY_CONST`, `FLOAT_CONST`, `PROC_CONST`, `EXPOSE_REG_CONST`, `EXPOSE_PROC_CONST`, `META_FUNC`, `META_INLINE`, `META_REG`, etc.

Native-callable provenance uses `META_PROVIDER`, paired by callable symbol with
the canonical `META_FUNC` signature:

```rxas
.meta "namespace.callable"=".provider" "stable-provider-id"
.meta "namespace.optional"=".provider.optional" "stable-provider-id"
```

`.provider.required` is accepted as an explicit alias of `.provider`. Provider
IDs are platform-independent and restricted to ASCII letters/digits followed by
letters, digits, `.`, `_`, or `-`. The assembler stores only symbol, provider
ID and required/optional flags in this record; it does not duplicate the
callable signature.

Packaged bytecode provenance uses `META_AUTOLOAD`, also paired by callable
symbol with the canonical `META_FUNC` signature:

```rxas
.meta "namespace.callable"=".autoload" "packaged-library"
```

The payload is an exact platform-independent `.rxbin` filename stem, never a
path. It must start with an ASCII letter or digit and may then contain ASCII
letters, digits, `.`, `_`, or `-`. RXAS stores the symbol and artifact stem as
typed string references.
The VM may use the record only if that callable remains unresolved after the
already loaded module set has linked.

Module initialization uses a dedicated `META_INITIALIZER` record:

```rxas
.meta "example.boot"="b" ".void" boot() ""
.meta "example.boot"=".initializer" ".void" boot() ""
```

The five-field shape deliberately resembles callable metadata so generated
RXAS and `rxdas` round trips retain the namespace-qualified diagnostic symbol
and the local procedure reference. The assembler requires `.void`, an empty
argument signature, and a local bytecode procedure. It stores the symbol and
procedure as typed constant-pool references rather than treating the label as
an exported callable. Multiple records are valid and their metadata-chain order
is execution order.
The linker requires the matching ordinary callable metadata above, with the
same symbol, local procedure, `.void` result and empty argument list. Neither
record exposes the procedure as a public callable.

The serialized `expose_head` chain includes both `EXPOSE_REG_CONST` and
`EXPOSE_PROC_CONST` records. Runtime linking and other module-local walkers now
rely on that chain instead of scanning the whole constant pool.

The interface/callable-contract and initializer work extend that same metadata
path rather than introducing a second binary header mechanism. In addition to
`META_CLASS` and `META_ATTR`, the assembler now serializes:

- `META_INTERFACE` for one interface header
- `META_IMPLEMENTS` for one concrete-class-to-interface link
- `META_MEMBER` for one interface method or factory declaration

The transitional C source compiler uses this metadata path for cross-file compiler
inlining. Callable signatures remain in `META_FUNC`. Its separate
`META_INLINE` template has this RXAS spelling:

```rxas
.meta "fully.qualified.callable"=".inline" "I6;c,1,..."
.meta "fully.qualified.callable"=".inline" 0x52584931...
```

The `I6`/`I7` string payloads are the transitional C compiler-owned inline transport
described in `compiler/docs/inlining_design.md`, while hex `0x52584931...`
(`BINARY_CONST` starting with the 4-byte `'RXI1'` magic) carries Release 1 binary
`RXI1` capsules sealed by optimising `rxas` without UTF-8 string restrictions.
`rxas` stores either payload in `META_INLINE`, and `rxdas` emits string payloads
back as `"I6;..."` and binary payloads back as `0x52584931...`. Linked final
images normally strip `META_INLINE` (`rxlink -i` / `PRESERVE INLINE` preserves it).
Transitional C `rxc` inspects only `STRING_CONST` `META_INLINE` payloads (`I6`/`I7`)
and ignores `BINARY_CONST` `RXI1` capsules when importing `.rxbin` modules, while
`METALOADDATA` reflection exposes `BINARY_CONST` payloads through the `.binary`
facet of `.meta_inline` child `2`. For `I6`/`I7`, the leading `c` record is a versioned callable
proof summary; `rxc` reconstructs its facts from the transported body and
requires exact agreement before enabling imported inlining.
The importing C compiler checks consistency between its annotated IR and the
declaration. Agreement with the executable body is outside that check. The
C and pure-Rexx (`llrxbin`) RXBIN 009 readers accept `STRING_CONST` for `symbol`
and either `STRING_CONST` or `BINARY_CONST` for `payload`. Handwritten
assembly and other producers can omit this optional extension.
The [boundary audit](../planning/release-1/optimization-boundary-audit-2026-09-18.md)
retains a template/body disagreement probe and the published entry-alias
optimizer repair. Adrian's 18 September 2026 decision covers the native
compiler's transport and the public status-bit assertion contract. The
Release 1 capsule described above requires coordinated producer and reader support.

The research-only `LP1;prepared=NAME;arity=N;result=0|1` convention uses the
same opaque `.inline` string envelope and ordinary local RXAS procedures.
RXAS assembles both bodies as ordinary code and carries the string unchanged.
The research producer is responsible for their semantic equivalence and for
preserving or invalidating the prepared contract across transformations.
Its stable borrowed input slots, result COPY, final void-RET seam and
experimental linker splicer belong to the retained native research adapters under
`research/level-l/toolchain/native-tools/`.

Source/debug metadata now has two separate identities:

- `.srcstep` `step-id` is a module-local id for one concrete source anchor:
  pooled file name, whole source line, active range, and provenance flags. It is
  not an instruction address or a source line number.
- `.srcstep` and `.traceevent` `clause-id` is a module-local grouping key for
  all anchors and semantic events that belong to one logical authored clause.
  Simple clauses often use the same value for both ids; split clauses, generated
  helper code, loop pieces, or inlined fragments may use several step ids for one
  clause id.

`0` means there is no source/clause anchor. In a linked image, consumers should
treat identity as module plus id because ids are only local to their original
module.

The RXAS spellings are:

```rxas
.srcstep <step-id> <clause-id> <flags> "<file>" <line> <start-col> <end-col> "<whole-source-line>"
.traceevent "<kind>" <mode-mask> "<value-source>" "<value-type>" "<register-type>" <value-ref> <source-step-id> <clause-id> <flags> "<symbol>" "<resolved-name>"
```

(The earlier experimental `.inlineframe`, `.inlinemap`, `.inlineregion`,
`.inlinerange`, `.inlineexit`, `.inlinedprivate`, and `.entry=program-default`
metadata directives were retired in `ISA-1.0`: all runtime unwind, numeric
restoration, and reference expiry duties are expressed directly in visible RXAS
instructions.)

TRACE event records deliberately store compact codes, not presentation strings.
Current event kinds include `A` assignment, `V` variable read, `C` resolved
compound name, `L` literal, `O` binary operation, `P` prefix operation, `F`
function result, and `M` message. The TRACE exit handler maps those to classic
prefixes such as `>=>`, `>V>`, `>C>`, `>L>`, `>O>`, `>P>`, `>F>`, and `+++`.
The mode mask controls visibility in modes such as Results and Intermediates.
In current RXAS source, use `value-source` `R` for a register or `N` when no
value is attached. The former `K` source form used an integer native
constant-pool byte offset and is retired: assemblers reject it regardless
of that integer, including `-1`. There is no portable-symbol replacement or
shadow native-offset map. Register-backed events must name an actual available
register at that address; handlers must not infer values from source text or
scope metadata.

An executable TRACE handler can read a caller's register-backed events.
The optimiser retains these events in modules using `BPON` or `LINKPARENT`.
Each index is relative to its local, argument or global register bank, so
growing the local frame leaves argument and global indices unchanged.
Legacy flat slots, including the `i` spelling, follow the frame expansion
when they address storage beyond the original locals.
Passive diagnostic mappings may be lost during optimisation.

Metadata-only modules are valid. For example, an interface contract file may
compile to `.rxas` containing `.meta` records and no function bodies; `rxas`
must still emit a `.rxbin` so import and runtime factory resolution can load
the contract metadata.

For interface methods, the member-kind string now distinguishes:
- `method` for an abstract interface method
- `method final` for a Level B final/default interface method body

### Jump Tables

Procedure-local `.jtable` declarations and same-line `.jcase` label decorations
resolve to the instruction coordinates in the emitted module. The assembler emits the resulting table
as a host-layout-independent `BINARY_CONST`; `jumps`, `jumpr`, `jumpn`,
`jumpb`, `jumpbs`, and `jumpi` operands are patched to that pool entry.
`jumps` uses exact bytes, `jumpr` canonicalizes trailing-space-padded Rexx text,
and `jumpn` canonicalizes numeric strings through the shared parser in
`binutils/include/rxnumparse.h`. Release 1 packed algorithms are
`linear`, `openhash`, and `acph`. `auto` uses linear for one case. Larger tables
use open hashing for average key lengths up to two bytes; tables of at least 256
cases also use it for averages up to four bytes. Remaining tables use ACPH.
Shared format constants and hash functions live in
`binutils/include/rxjtable.h` and must remain common to the assembler and VM
readers.

The complete packed layout, canonicalization, corruption, disassembly, and
ownership contract is in [RXBIN_JUMP_TABLES.md](RXBIN_JUMP_TABLES.md).

### Floating-point literals

Finite literals retain their decimal/exponent spelling. Binary64 exceptional
values use case-insensitive `inf`, `+inf`, `-inf` and `nan`. Bare `nan` is the
canonical positive quiet NaN (bits `7ff8000000000000`).
`nan(<16 hexadecimal IEEE binary64 bits>)` preserves another NaN's sign,
payload and signaling bit; the exponent must be all ones and the fraction
nonzero. For example, `nan(fff8000000001234)` is a negative quiet NaN.
These are FLOAT operands and retain the original opcode overload, constant
pool type and RXBIN layout. They are RXAS literals, not new Rexx keywords.
Bare `inf` and `nan` are numeric tokens. Function names such as `inf()` and
label definitions such as `inf:` retain their existing tokens, but a bare
branch target or constant alias with either name is now a float literal;
choose another symbol name for those operands. Quoted strings are unchanged.
Decimal overload promotion normalizes exceptional FLOAT operands to provider
text (`inf`, `-inf`, `nan`); binary NaN payloads have no decimal counterpart.
RXDAS emits the same literal forms so reassembly preserves exact float bits,
including signed zero through the existing finite formatter.

### Binary Literals

RXAS binary literals are written as byte-paired hex with a `0x` or `0X`
prefix. `0x00ff` stores two bytes (`00 ff`) in a `BINARY_CONST`, and `0x`
stores an empty binary constant. `rxdas` emits the canonical lowercase
`0x...` spelling. Operand rendering is dynamically sized: a binary constant
may be much larger than the disassembler's ordinary stack line buffer and must
still round-trip in full. For an oversized binary used directly by one or more
instructions, ordinary `rxdas` output emits the value once as a private
`§rxdas.const.<pool-offset>` `.const` alias and uses that alias at each operand;
valid jump-table binaries retain their procedure-local `.jtable` form. The
explicit `-p` constant-pool dump still prints each complete value.
`encode_binary_to_hex()` is a bounded
`snprintf`-style formatter; do not reintroduce pointer or remaining-length
arithmetic that advances beyond the supplied buffer.

`load rDst,0x...` uses `LOAD_REG_BINARY` and loads the VM register's binary
slot, not its string slot. Binary-memory VM instructions exposed at RXAS are:

- `blen rOut,rBin`
- `blen rOut,0x...`
- `bresize rBin,rLength`
- `bclear rBin`
- `bfill rBin,rByte`
- `getbyte rOut,rBin,rIndex`
- `setbyte rBin,rIndex,rByte`
- `bcopy rDst,rSrc`
- `bcopy rDst,rSrc,rOffset`
- `bcopy rDst,0x...,rOffset`
- `bgetu8 rOut,rBin,rOffset`
- `bgeti8 rOut,rBin,rOffset`
- `bgetu16 rOut,rBin,rOffset`
- `bgeti16 rOut,rBin,rOffset`
- `bgetu32 rOut,rBin,rOffset`
- `bgeti32 rOut,rBin,rOffset`
- `bgeti64 rOut,rBin,rOffset`
- `bgetf32 rOut,rBin,rOffset`
- `bgetf64 rOut,rBin,rOffset`
- `bgetu8 rOut,0x...,rOffset`
- `bgeti8 rOut,0x...,rOffset`
- `bgetu16 rOut,0x...,rOffset`
- `bgeti16 rOut,0x...,rOffset`
- `bgetu32 rOut,0x...,rOffset`
- `bgeti32 rOut,0x...,rOffset`
- `bgeti64 rOut,0x...,rOffset`
- `bgetf32 rOut,0x...,rOffset`
- `bgetf64 rOut,0x...,rOffset`
- `bsetu8 rBin,rOffset,rValue`
- `bseti8 rBin,rOffset,rValue`
- `bsetu16 rBin,rOffset,rValue`
- `bseti16 rBin,rOffset,rValue`
- `bsetu32 rBin,rOffset,rValue`
- `bseti32 rBin,rOffset,rValue`
- `bseti64 rBin,rOffset,rValue`
- `bsetf32 rBin,rOffset,rFloat`
- `bsetf64 rBin,rOffset,rFloat`
- `pgeti rOut,rBin,rIndex`
- `pseti rBin,rIndex,rValue`
- `pgetf rOut,rBin,rIndex`
- `psetf rBin,rIndex,rFloat`
- `bcheckrange rBin,rOffset,rLen`
- `bgets rString,rBin,rOffset`
- `bgets rString,0x...,rOffset`
- `bsets rBin,rOffset,rString`
- `bsets rBin,rOffset,"literal"`
- `bmove rDst,rSrc,rLen`
- `bmemmove rBin,rDstOffset,rLen`
- `bcmpb rCmp,rBin,rNeedle`
- `bcmpb rCmp,0x...,rNeedle`
- `bcmpb rCmp,rBin,0x...`
- `bcmpb rCmp,0x...,0x...`
- `bcmps rCmp,rBin,rString`
- `bcmps rCmp,rBin,"literal"`
- `bcmps rCmp,0x...,rString`
- `bcmps rCmp,0x...,"literal"`
- `bconcat rDst,rLeft,rRight`
- `bappend rDst,rRight`
- `bslice rDst,rSrc,rStart,rLen`
- `bupdate rDst,rOffset,rSrc`
- `stobin rDst,rSrc`
- `bintos rDst,rSrc`

Indexes, offsets, and lengths are bytes and zero-based. The typed `bget*` and
`bset*` instructions use canonical little-endian storage order; they do not use
host-native struct layout, alignment, or padding. Under `ISA-1.0-STEP07`,
every typed binary-memory read and write (`bgetu8..bgetf64`, including both
register and binary-constant `bgetu8` forms, and `bsetu8..bsetf64`) enforces a
mandatory bounds check (`bset*` also checks integer domain against the target
storage width) and terminates execution with an untrappable VM instruction
error (`RXSC_TERMINAL` `OUT_OF_RANGE`) on violation before modifying the
destination. On a valid read, `bgetu8` captures one unsigned byte and writes
only I, preserving unrelated destination components. `getbyte` retains its `-1`
result for out-of-range reads, while `bcheckrange` raises trappable
`OUT_OF_RANGE` so checked callers can validate dynamic spans before issuing
low-level typed reads or writes. `bgeti64`/`bseti64` are the Release 1 `.int`
storage form. `bgetf32`/`bsetf32` store IEEE binary32 values and widen/narrow
through the VM float register; `bgetf64`/`bsetf64` store IEEE binary64 values.

`pgeti`/`pseti` and `pgetf`/`psetf` are the distinct Release 1 host-native
packed-item surface. Their index is a zero-based item number rather than a byte
offset. Integer items have the exact host `rxinteger` representation and float
items have the exact host VM `double` representation. They deliberately do not
provide endian or width conversion, and the same binary bytes may be viewed as
either item type on different accesses. A negative index, index multiplication
overflow, or an item that does not fit wholly inside the binary's logical byte
length terminates with an untrappable VM instruction error (`RXSC_TERMINAL`
`OUT_OF_RANGE`) before a write. RXAS accepts register operands for
these operations; the compiler materializes a readable binary constant into an
aligned runtime binary register before emitting `pgeti` or `pgetf`.

`bresize` sets the logical byte length and zero-fills newly exposed bytes. The
VM may keep a larger private physical capacity, grown in blocks and reused
across later logical resizes; `blen` reports only the logical length. Negative
lengths raise `OUT_OF_RANGE`, and allocation failure raises `FAILURE`.
`bclear` sets the logical byte length to zero. `bfill` fills the
current logical byte range and terminates with an untrappable VM instruction
error (`RXSC_TERMINAL` `OUT_OF_RANGE`) for bytes outside `0..255`.

`bcopy rDst,rSrc,rOffset` copies exactly the current logical length of `rDst`
from a binary register or constant source at a byte offset. `bcheckrange` is a
strict side-effect-free range check for `rOffset..rOffset + rLen`; negative
offsets, negative lengths, and ranges past the logical binary length raise
trappable `OUT_OF_RANGE`. `bgets`/`bsets` read and write zero-terminated UTF-8 fields in
binary memory, including the stored NUL on writes but excluding it from the
Rexx string value on reads.
`bcmpb` and `bcmps` compare without materializing a temporary copy; the compare
register supplies the input source offset and is overwritten with `-1`, `0`, or
`1`.

`bslice rDst,rSrc,rStart,rLen` performs explicit zero-based extraction without
mutating the source. The former binary cursor instructions are retired and
their numeric opcode slots remain reserved; old RXBIN images using them are
not compatible with this instruction set. Any build directory or auxiliary
worktree first built before this cursorless change must therefore be cleaned
and rebuilt before use; mixing retained generated RXBIN with current tools is
unsupported. Release 1 source lowering also uses
target-sized `bcopy`, typed reads/writes, and zero-copy compares where a
materialized slice is unnecessary. `setbyte` and `bupdate` are strict and
raise `OUT_OF_RANGE` for invalid indexes, bytes outside `0..255`, or overlay
writes past the destination length. `stobin rDst,rSrc` copies `rSrc`'s string
bytes directly into `rDst.binary` (whole-register kill, supporting
`rDst == rSrc`). `bintos rDst,rSrc` validates `rSrc`'s binary bytes as UTF-8
(`BEFORE_WRITES`) and copies them into `rDst.string` (whole-register kill);
invalid bytes raise `UNICODE_ERROR` in UTF builds.

The explicit string form is
`substring rDst,rSrc,rStart,rLen`, where positions and lengths count Unicode
characters. A negative start clips to zero and a non-positive length produces
the empty string. `bslice` likewise clips a negative start to zero, but a
negative binary length raises `OUT_OF_RANGE`. Both operations are safe when
destination and source name the same storage. A required allocation either
completes before the destination changes or raises `FAILURE`; the opcode signal
metadata records these failure-before-write contracts.

Level B exposes these byte-buffer instructions through the `rxfnsb` binary
helpers (`binlength`, `binbyte`, `binsetbyte`, `binsubstr`, `binconcat`,
`binoverlay`, `bininsert`, `bindelstr`, `binpos`, `bincompare`, `bin2x`,
`x2bin`). The source-level `||` operator also lowers to `bconcat` when either
operand is `.binary`; blank concat remains a text-only operation.

### Attribute Array Helpers

RXAS 1.0 standardizes exclusively on one-based attribute indexing (`1..num_attributes`)
and two-tier register borrowing:

- `getattrs rOut,rArray` / `getattrs rOut,rArray,offset`
- `setattrs rArray,rCount` / `setattrs rArray,count` / `setattrs rArray,rCount,offset`
- `minattrs rArray,rCount` / `minattrs rArray,count` / `minattrs rArray,rCount,offset`
- `attrlink rAlias,rArray,index` (unboxed Tier-1 stack-register borrow; heap
  attribute slots never store external `value*` pointers, and `attrlinkto` /
  `attrunlink` are retired)
- `attrins rArray,index,count` and `attrdel rArray,index,count` (one-based)

Bulk insert accepts a one-based index in `1..num_attributes+1` and inserts
before that position. Bulk delete is strict: the requested range must fit inside
the current attributes (`OUT_OF_RANGE` on invalid ranges; passing a count of
zero is a no-op when the index is valid).

Typed scalar access uses `attrgeti`, `attrgetf`, `attrgets`
`destination,index,object` and `attrseti`, `attrsetf`, `attrsets`
`object,index,source`. Indexes are one-based integer literals or registers; SET
sources are registers or matching typed literals. Under `ISA-1.0-STEP07`, all
typed attribute getters and setters plus `attrlink` enforce mandatory bounds
checks (`1..num_attributes`) and raise an untrappable terminal VM panic
(`OUT_OF_RANGE`, `RXSC_TERMINAL`) on violation before any destination write.
The getters and setters leave bindings intact. `attrlink` rebinds the local
slot. To grow an array, use `minattrs` before `attrlink` or `attrset*`.
Index and source are captured before a destination can overwrite either.
I/F access changes only the selected integer/float component. S access owns
bytes and logical metrics, resets its private lookup cache, and transfers only
UTF-valid/count and normalization certificates; it preserves object-init and
all unrelated status, native/reference, numeric and child state. There is no
whole-value cleanup or native COPY hook.

Consumers must retain hidden child reads/writes and string-status effects.
Level L profiles
publish an `attribute1` addressed reference; unresolved addresses retain the
selected component/flag uncertainty. Cleanup also observes its coarse
whole-value content shadow, so unrelated whole-value edits can be retained
even when component domains are masked. This does not imply identity,
lifetime or native-payload exposure. Compact local/aggregate rewrites stop at
these accesses. These are precision limits, not extra runtime effects.

#### Read-only scalar attribute loads

The pure-Rexx assembler can demote a read-only attribute link to a typed
load during ordinary intra-procedural optimisation, before RXI1 capsule
selection. Replace `attrlink rTmp,rObj,idx` (150 RRR or 151 RRI) at its
original site with a typed getter using operands `rTmp,idx,rObj`, and remove
the matching `unlink rTmp` (153). The getter puts the one-based index **before**
the object. Its literal/register opcode pairs are `attrgeti` 399/400 (INT),
`attrgetf` 401/402 (FLOAT) and `attrgets` 403/404 (STRING), with forms
RIR/RRR respectively. The original
bounds check and its terminal `OUT_OF_RANGE` outcome stay at the load site.

Use a private frame-owned temporary on its base binding. Require a balanced
link/unlink region, read-only use of one scalar component, and a dead
temporary after unlink on all continuations. Its base storage must have no
other observer. Check that no intervening operation, alias, call or handler
can mutate the object's attributes. Keep the link for a write, escape,
identity observation or use of
status beyond the getter's component contract. In particular, a string
getter transfers bytes and text certificates while preserving unrelated
destination flags.

This gives un-inlined object methods an ordinary scalar register that the
JIT or `rxforge` can promote to unboxed SSA where supported. It can also
remove the link that would otherwise cross a catchable instruction in an
RXI1 candidate. The [ISA binding contract](../reference/rxas/instructions/08-arrays-attributes-references-and-objects.md#attrlink)
and [RXI1 alias duty](../../langtools/doc/rxas-design.md#six-assembly-time-summary-duties)
govern both cases.

### Reference Helpers

RXAS 1.0 exposes the unified `ref*` storage-reference family (Tier-2 boxed
escaping references):

- `refmake rRef,rSource` creates a reference value to the storage currently named
  by `rSource`, after existing local links have resolved to their target
  storage.
- `refcopy rDest,rRef` copies the current referenced value into `rDest`. This is
  a snapshot copy, including nested attributes, not a live alias.
- `reflink rLocal,rRef` links a local register to the referenced storage until
  `unlink rLocal` restores its base storage.
- `refvalid rOut,rRef` stores `1` when the reference is still valid and `0`
  otherwise.
- `refsame rOut,rRefA,rRefB` stores `1` when both references retain the same
  identity cell (without dereferencing) and `0` otherwise.
- `refexpire rLocal` invalidates references targeting `rLocal` and its nested
  attribute storage at lexical scope exit.

Invalid reference use raises `REFERENCE_INVALID`; `refvalid` and `refsame` are
the non-raising probes. A reference becomes invalid when its target storage
lifetime ends, such as deleted/shrunk attribute storage, `refexpire`, or
frame-owned local storage after return. Plain overwrite of still-live storage
keeps the reference valid. Assigning a scalar value or `null rRef` into the
register holding a reference clears that register's reference payload without
invalidating the referenced target storage.

In UTF builds, RXAS string constants are text, not byte containers. Hand-written
string operands are unescaped and validated before entering the constant pool;
invalid UTF-8 is an assembly error with guidance to use `0x...` binary
literals. Use `load rDst,0x...`, `freadb`, `fwriteb`, `sockrecvb`, or
`socksendb` for arbitrary bytes.

Single-quoted CHAR operands denote exactly one decoded byte. Accepted spellings
reuse the existing string escape decoder, so `say '\n'` encodes newline byte
10, while plain `say 'A'` encodes byte 65. Unknown escapes or a decoded width
other than one byte are errors. This repairs the former native token constructor
that returned a leading backslash without decoding; no character-token grammar
or ISA change is introduced. RXDAS uses its existing quote/escape owner to render
the accepted mapped byte escapes, including newline, back into character source.

### Symbol tracking

The Rexx assembly service indexes definitions and pooled values in request-local
tables. A `.const` declaration defines a module-wide alias, including after an
import or inside a procedure. Each alias name must be unique within the module.
Procedure and label references can precede their definitions. The C99
bootstrap uses AVL trees for its symbol and literal pools.

## 3. Two-Pass Resolution (Backpatching)

`llrxasassemble` records procedure declarations, labels, table declarations,
aliases and instruction positions before binding their uses. A branch to an
undefined local label is an assembly error. Calls may reference explicitly
declared external procedures for resolution by the linker. The graph writer
resolves local procedure and member references and emits dense IDs. The native
bootstrap patches its own forward references before writing the module.

## 4. Binary Emission (`.rxbin`)

After successful binding, the assembler writes a single-module RXBIN 009 (`cReXx009`) container.

The structural output consists of:

1. **Magic Header, Version & Format Flags**: Validates the `cReXx009` envelope (`format_flags` bit 0 = `BIG_ENDIAN`, bit 1 = `STRIPPED`).

2. **Module Directory and Section Sizes**: the module identity (`RXM9`), global-register count, six fixed section ranges, and exact stored sizes.

3. **XIP-Indexed Constants and Metadata**: `RXC9` carries an 8-byte-aligned `O(1)` `pool_first[]` + `slot_off[]` directory and NUL-terminated text/symbol records; `RXD9` carries canonical metadata records with `hw_pc`-mapped addresses.

4. **Width-Flagged Halfword Bytecode and Semantic Graph**: `RXQ9` encodes instructions as 16-bit width-flagged halfword headers (`op | (w1<<10) | (w2<<12) | (w3<<14)`, with `w1 == 3` escape halfwords for 4..8 operands) and pre-mapped `hw_pc` branch, procedure-start, and `.jtable` targets, while `RXG9` (8-byte aligned after its string table) and `RXI9` store semantic graph facts and search indexes.

As of format version `002` and later, float operands are no longer stored inline as raw
`double` payloads in operand slots. Instead, the operand slot carries an index
to a deduplicated `FLOAT_CONST` record in the constant pool.

`rxdas` emits float operands and `FLOAT_CONST` pool entries with enough
significant digits to distinguish binary64 values that would otherwise share a
six-decimal rendering, while keeping integer-looking values parseable as RXAS
float tokens (for example, `-0.0` rather than `-0`).

The RXBIN 009 container has section magics `RXM9` through `RXI9` and `format_flags` (`BIG_ENDIAN = 1`, `STRIPPED = 2`) at header offsets `12..15`. By default (`compress = 1`), hot XIP sections (`RXM9`, `RXQ9`, `RXC9`, `RXG9`) are stored raw and 8-byte-aligned for zero-copy `mmap`/Flash/DCSS execution while cold sections (`RXD9`, `RXI9`) are LZSS-compressed when smaller (`compress = 0` stores all six sections raw; `compress = 2` tries LZSS on all six sections). Earlier `008`/`007`/`006`
containers are rejected. The container and semantic graph are specified in
[RXBIN_SEMANTIC_GRAPH.md](RXBIN_SEMANTIC_GRAPH.md).

The fixed direct-call forms `call` (two-operand zero-argument form) and `call1`
through `call4` name each caller argument register explicitly and work
universally across local bytecode, imported `.rxbin`, and native RXPA C targets;
counted `call` / `dcall` with a count register handles higher arity (`> 4`) and
dynamically selected targets.

The product graph writer and the bootstrap graph builder use class, interface,
implementation, member, callable, factory and signature facts to construct
the indexed module graph. They resolve local procedures and preserve unknown
external types and members as complete opaque nodes. Each assembler writes a
one-entry module directory in the sectioned format used for linked images.

Parameter and return types remain canonical text on type nodes, including
preseeded built-in nodes such as `.float`; signatures refer to those nodes with
module-local dense IDs. Type-, member-, and factory-bearing serialized
instruction operands also use module-local graph IDs. RXAS/RXDAS text syntax
remains human-readable and descriptor based.

## 5. Current Interface-Dispatch Additions

Interface dispatch and object lifecycle use the following assembler-visible instructions
and the metadata records above:

- `objtype rX,"fully.qualified.class"` stamps a newly created object value
  with its concrete runtime class identity and clears any uninitialized-object
  marker
- `objuninit rX,"fully.qualified.class"` writes a typed object placeholder
  and marks it uninitialized; the compiler uses this for bare object class
  defaults such as `.SomeClass`
- `checkinit rX` raises `OBJECT_NOT_INITIALIZED` if `rX` is a typed
  uninitialized object value
- `isinit rOut,rX` stores `0` for a typed uninitialized object and `1`
  otherwise
- `resolvemethod rProc,rObj,"rxsig1|member|return_type|args"` resolves a
  concrete procedure from an object value plus a method descriptor
- `resolvefactory rProc,"rxsig1|fully.qualified.interface|return_type|args",rArgs`
  resolves the default `*` factory provider for an interface
- `resolvefactory rProc,"rxsig1|fully.qualified.interface..factory_name|return_type|args",rArgs`
  resolves a named factory provider for an interface
- `typeof rOut,rObj` returns the canonical source type name of an object value
- `istype rOut,rObj,"type"` checks an object value against an interface,
  class, or `.object`
- `checktype rObj,"type"` raises `CONVERSION_ERROR` if the object value does
  not match the requested interface, class, or `.object`

`istype` and `checktype` check only object/class/interface compatibility.
Initialization is a separate lifecycle check. `checkinit` is the
raising check; `isinit` is the non-raising probe.

`resolvefactory` supports both the default `*` surface and named factory
selectors. Provider selection is a VM concern: the assembler simply emits the
opcode and the interface/class metadata needed for runtime lookup. The selector
string is a callable descriptor (`rxsig1|name|return_type|args`), which lets the
VM and linker reject providers whose metadata has the right name but the wrong
signature.

For `call ... , rArgs`, `dcall`, and `resolvefactory ... , rArgs`, the trailing
register operand names the argument-count register. The actual argument values
are taken from the contiguous registers immediately after that count register.
That hidden contiguous argument block is semantically part of the instruction
use set, so optimiser passes must treat those opcodes as barriers unless they
fully model the implicit register consumption.

The opcode metadata inventory is split deliberately without duplicating facts.
`rxops.h` remains authoritative for the dense opcode list, operand format,
control flow, opcode flags and source-mnemonic status.
`binutils/include/rxopeffects.h` is the one-to-one semantic sidecar: it has one
ordered entry for every opcode slot, including reserved and internal slots.
`binutils/include/rxopsignals.h` is a second one-to-one sidecar for signal
capability, failure phase, signal-name source, failure-visible writes,
dependencies, continuations and observability properties. The former coarse
`RXOP_SEM_MAY_THROW` flag has been retired; generic effects no longer duplicate
or approximate signal behavior. Handler-policy instructions additionally name
their normal-path action (`ignore`, halt, branch/call/return, breakpoint,
push/pop), exact static or literal signal-name source and source operand. An
unknown signal set is distinct from an unknown policy write: a known call may
have conservative signal behaviour without changing its caller's handler
table.
`binutils/rxopmeta.c` combines both sources through the stable
`rxop_effects()` and `rxop_signal_contract()` C APIs; their count functions
expose the mechanically checked inventory sizes.
Here "sidecar" means a checked-in C table compiled into the tools. Neither
table is an extra per-program file emitted by RXC or a transported producer
assertion.

The RXAS 1.0 handler contracts record `STRLEN` as a string
read with failure-atomic `UNICODE_ERROR` before its integer write, all `IADD`,
`ISUB`, `IMULT`, `INC`, `DEC`, `BCT`, `BCTNM`, `BCF`, and `BCTP` forms as
writing their deterministic 64-bit two's-complement wrapped integer result
before raising `OVERFLOW_UNDERFLOW` (`AFTER_WRITES`), low-level primitive
bounds/invariant checks (`ATTRLINK*`, `ATTRGET*`, `ATTRSET*`, `SETATTRS*`,
`MINATTRS*`, `BGETU8..BGETF64`, `BSETU8..BSETF64`, `PGET*`, `PSET*`, `BFILL`,
`ISHL*`, `ISHR*`, `LINKARG*`, `LINKPARENT`, and index bounds on
`CONCCHAR`/`HEXCHAR`/`TRANSCHAR`) as untrappable terminal panics
(`RXSC_TERMINAL`), and the three-form loose `REQ` through `RLTE` family as
non-signalling string reads with an integer result. Integer arithmetic uses
field-only integer writes (`"f"`/`"f00"`) preserving unrelated destination
components; loose comparison uses the VM integer setter and therefore clears
reference/native payload components; `STRLEN` preserves other destination
components.

Dead-write elimination must preserve terminal range checks even if no
instruction reads the destination. This duty is independent of whether a
handler can catch the error.
The catalogue marks uncatchable instruction errors with
`RXOP_SIGNAL_PROP_STATIC_NAMES_TERMINAL`. A general continuation mask can
also include termination when an ordinary signal goes unhandled. Once
binary consumers use literal operands, a dead private load of that literal
can disappear. Live loads and observable reference or native cleanup remain.
For a dead scalar attribute read the optimiser may omit a check when a
preceding `SETATTRS` on the same local proves that the slot exists and
the count is still valid.

The `INC; BR` fusion to `BCTP` retains both operations' continuation duty.
Increment overflow writes the wrapped two's-complement integer before raising
`OVERFLOW_UNDERFLOW`; ignored overflow still takes the
branch, while an installed handler may select its own destination. The VM owns
that delivery/continuation contract, so assembler cleanup need not disable this
fusion or reproduce the former fall-through defect.

`RxOpEffects` uses the following guarantees:

- `state` is `CLASSIFIED`, `CONSERVATIVE`, `RESERVED`, or `INTERNAL`.
  Conservative, reserved, internal and unknown/out-of-range queries are
  optimizer barriers and never claim a kill.
- `reads` and `writes` are conservative possible-access sets over explicit
  operand positions. Existing instructions retain the compact three-bit masks;
  wider instructions use one-bit-per-operand signature strings. Consumers use
  `rxop_effect_reads_operand()` and `rxop_effect_writes_operand()` rather than
  interpreting either representation directly. A consumer must account for
  two positions naming the same physical register.
- Each explicit write has a value-writer kind: `SETTER` for a reviewed
  resource-releasing setter, `FIELD` for a direct field/copy write, and
  `UNKNOWN` for hidden, indexed, conditional or unreviewed implementations.
  `NONE` means no explicit write. The canonical effect row owns this kind;
  `rxop_value_writer()` and the generated Level L catalogue expose it per
  operand. A setter can release an old reference/native payload and run its
  finalizer. Conforming finalizers perform native cleanup without Rexx reentry
  or catchable signals; resource release remains a value/ownership effect.
  Stem string reads remain unknown because a successful output/source alias
  skips the release, so no unconditional clear may be inferred.
- Callback inventory is independent of intrinsic signals and opaque-effect
  barriers. `RXOP_EFFECT_KNOWN` rows certify a complete route inventory;
  ordinary rows retain an unknown route. `rxop_callback_obligations()` combines
  that completeness with selector, host, invocation and other executable
  callback routes. The reviewed `STOI RR`, `STOF RR`
  and packed `BSETI64 RRR`/`BSETF32 RRR` bodies have no Rexx callback route;
  their intrinsic failure, attribute binding and binary mutation obligations
  remain independent and may still be unknown. Transparent native COPY hooks
  only clone/retain payload value and ownership: private allocation/refcounts
  and destination installation
  are allowed; source/other program-visible mutation, copy-count dependence,
  Rexx reentry and queued/catchable signals are forbidden. COPY/BCOPY source
  hooks, RETURN result/root copyback and retained-capacity cleanup therefore add
  no Rexx callback route. Actual component, reference, readable-flag,
  native-handle/value and lifetime transfers remain binding. Full COPY
  preserves the complete source status word across native payload installation;
  standalone setters and BCOPY retain their existing flag behavior. Native
  PARSE cursor/handle identity
  keeps its type-defined semantics; the VM-private UTF8 lookup cache is never
  RXAS-visible and supplies no cache-reset proof obligation.
  ABI-3 numeric synchronization is total and non-reentrant,
  so it adds no callback cause at numeric setters or call ingress. Zero proves
  no Rexx callback; a
  nonzero mask is an obligation, not permission to discard or reorder work.
  Return-source and root external copyback retain value/ownership effects,
  without a hook-generated pending event or post-RET handler/skip route.
  The shared rich ABI certificate still describes physical RETURN/retirement,
  not the separate ROOT_RETURN active-argument copyback-read program. An
  unproved root certificate reports
  `target.abi.root.copyback.footprint.unrepresented`; consumers retain that
  actual storage/liveness boundary. It is not COPY-hook reentry uncertainty.
  A checked internal invocation can discharge the external-root classification
  without changing the physical ABI rows or their order.
  The three EXIT forms finish the execution directly after selecting the
  integer process status. Their complete inventory has no Rexx callback or
  caller-result COPY; the VM still performs its ordinary once-only frame and
  native-resource cleanup. EXIT does not acquire RETURN semantics or a local
  skip/handler continuation from that cleanup.
  Explicit host, selection,
  invocation and unresolved-provider routes retain their separate obligations.
  Counted-call bounds likewise require an owned local count and unchanged
  entry alias/reference effects to exclude initializer mutation. A later
  scalar write does not restore that coarse no-escape proof; encoded fixed
  calls retain their exact actual window without this count premise.
  Reviewed raw numeric-context getters can have an empty inventory while
  remaining opaque for other optimizer purposes. SAY/SAYX retain host routes.
  `rxop_callback_preserves_signal_policy()` and generated catalogue
  `callbackpreservessignalpolicy` separately describe complete public callback
  routes that preserve the suspended physical frame's structural handler table.
  SAY/SAYX bytes-output routes qualify; they can still
  reenter through a new public VM entry and queue an interrupt. This fact does
  not preserve register values/bindings, remove HOST/observer/output effects,
  suppress pending signals or replace explicit instruction policy writes.
  Under a checked inherited HALT policy, a queued signal stays terminal;
  authored local handlers and backward edges remain ordinary CFG alternatives.
  Handler-table COW installation/push/pop and pending-breakpoint updates do not
  invoke their registered procedures during the update. Checked pointer/attribute
  binding and raw scalar/status recipes likewise have no value hook; their
  intrinsic range/overflow signals remain. Explicit substring writes only its
  string buffer/cache, unlike alias-sensitive CONCAT's buffer-replacement path.
  Unreviewed CONCAT implementations retain an unknown intrinsic callback
  inventory; buffer replacement alone no longer creates a finalizer route.
- `rxop_signal_contract()` describes intrinsic instruction signals.
  The canonical context read/write inventory is independent: reviewed numeric
  getters/setters, SAY/SAYX and REFMAKE have declared intrinsic context access.
  SAY/SAYX byte output and REFMAKE reference identity work access no numeric
  fields even while their intrinsic signal inventory remains unresolved.
  The reviewed SAY/SAYX family also has no intrinsic operand/component writes
  on failure. Its explicit empty failure footprint keeps unknown names,
  delivery and checkpoints; unknown delivery alone cannot invent a descriptor
  write into the input value. The execution wrapper's conservative callback
  footprint remains unchanged.
  Output locale/external dependencies, reference ownership and callback
  envelopes remain separate; Level L still includes a possible callback's
  complete numeric footprint. Unreviewed context access stays unknown.
  `rxop_execution_signal_contract()` additionally accounts for ordinary callbacks that may
  request an interrupt in the active context. Native CFG snapshots retain both
  contracts; operation-caused callback edges use unknown names/checkpoints.
  Callback normal and failure continuations invalidate current storage/value,
  policy and effect versions. No post-setter constant or clear is attached to
  a potentially rebound register. Local ENTRY provenance does not establish
  absent resources on recycled backing. Transparent COPY is not a callback
  source; native payload presence still carries value/ownership duties.
  Resource-release obligations stay independent, including ownership in inactive capacity.
  The bounded normal-return public-ABI profile for reviewed callbacks preserves the
  suspended frame's pointer coordinates and structural handler policy while
  invalidating pointees and retaining pending interrupt/control uncertainty.
  The former cleanup-only setter postwrite callback profile is empty: conforming
  finalizers cannot reenter to rebound its receiver or create reference state.
  This describes normal return from a callback. Delivered handlers and resumed exceptional edges have their own effects.
- Component-write knownness is separate from those access masks: a pointer-slot
  restore such as `UNLINK` has a known empty pointee-write set and does not
  acquire value-copy or finalizer hooks from restoring the slot binding.
- `kills` is a proof set: every named operand is definitely overwritten
  without reading its previous value. It is always a subset of `writes` and is
  deliberately narrower than possible writes.
- `implicit` covers fixed local-register read/modify/write, integer-coded local
  copy/target registers, argument-register indexes and the runtime-sized local
  range after operand 3 used by `call`, `dcall`, and `resolvefactory`.
- `branch_targets` identifies explicit label operands through the same generic
  query representation. Packed jump-table
  instructions instead carry `RXOP_SEM_INDIRECT_BRANCH`.
- `semantics` covers direct and dynamic call boundaries, returns, alias
  creation/release, reference creation/read/write/release, storage-lifetime
  end, indirect writes, indirect branches and opaque side effects. Signal
  behavior comes only from `RxOpSignalContract`.
- `flow` and `optimizer_barrier` are returned in the same object but are
  derived from the canonical `rxops.h` flow/flags. A non-classified state also
  forces the returned barrier bit.

The current `RXAS 1.0` inventories each have 544 contiguous entries (`0..543`):
541 source-accepted opcodes across the six `RxOpCapability` blocks and three
internal handlers (`INULL`, `INTERRUPT`, `IUNKNOWN`), with zero `RESERVED_*`
tombstones. Inventory sizes come from `test_rxop_metadata`; coverage is not
inferred from an instruction name or format. The tests mechanically validate
table alignment, operand-mask legality, flow/branch/call/implicit consistency,
source coverage, internal-entry treatment and fail-closed unknown queries; they
do not claim to parse arbitrary C handler bodies formally.

The [RXAS target guide](../../langtools/doc/rxas-design.md#cross-module-rxi1-inline-capsules-and-batch-splicing)
describes the physical passes and the contracts for moving or removing
instructions. Argument and global coordinates may alias. A rewrite must
preserve value and binding observations, hidden call windows, signal
continuations, released references, native handles and executable TRACE.
Descriptive metadata can describe the transformed layout. Typed copies
(`icopy`, `fcopy`, `scopy`, `dcopy`, `bcopy`) replace the destination's active
value domain (union-only register transition) while preserving surviving status
flags per `rxop_flag_contract`. Full `copy` and source-destructive `move` have
distinct ownership effects. In particular, `bcopy` transfers the binary payload
without copying public, compiler or library status flags.

Signal support adds action-aware and dynamic-name forms:

- `sigtrap handler(),"NAME"` installs an action-aware call handler whose return
  marker is interpreted by the VM as `skip` or `fail`; the unused non-standard
  `retry` action has been retired
- `sigpush "NAME"` saves the current handler entry for `NAME` on the current
  frame's handler stack
- `sigpop "NAME"` restores the most recent saved handler entry for `NAME`
- `sigcatch label,rSignal,"NAME"` installs a branch handler that wraps the raw
  interrupt object as a Level B `.signal` value in `rSignal` before branching
- `signal rName` raises a signal whose name is read from a string register
- `signal rName,rPayload` raises a dynamic-name signal with a payload object
- `sigraiseat "NAME",rPayload,rOrigin` raises with the complete typed value
  in `rPayload` and module/address from a VM-bound `.runtime_signal` created by
  `sigcatch`. Preserve attributes and explicit text/binary length, including NUL,
  with ordinary register-payload SIGNAL copy semantics. The requested tag may
  differ from the origin tag. Invalid names and origins terminate the current
  VM run with `INVALID_SIGNAL_CODE`/`INVALID_ARGUMENTS` at the current instruction;
  ordinary `signal` keeps its existing source and payload behavior

Unknown dynamic names, including a valid prefix followed by embedded NUL bytes,
terminate the current VM run with `INVALID_SIGNAL_CODE`. Signal-management
instruction misuse, unmatched named POP, allocation and native-mode failures
likewise bypass installed handlers and retain embedding cleanup. A valid
requested SIGNAL remains catchable; untaken conditional forms do not validate
or raise their name. The canonical signal property
`RXOP_SIGNAL_PROP_STATIC_NAMES_TERMINAL` marks terminal `static_names`
alternatives separately from an operand-selected requested event. Pure policy
setters have normal/terminal continuations; bare BPON/BPOFF retain pending-bit
behavior. SIGRET is retired; source and stale pre-`009` binaries are rejected.
SIGCALLBR remains supported.

Opcode arity is defined by the complete format string rather than a
three-operand ceiling. RXAS parsing, RXBIN writing and reading, disassembly,
link relocation, VM decoding, metadata inspection, compiler emission, and the
`rxc` `ASSEMBLE` path all iterate that declared operand sequence. Adding
another arity does not require a new fixed-width transport structure. (The 34
compound NR-09 superinstructions and the `parsewords3*`/`parsepos2` variants
were retired in `ISA-1.0` in favor of RISC primitives such as `call1..call4`,
`attrgeti/f/s`, `attrseti/f/s`, `substring`/`bslice`, and `parseplan`.)

`parseplan` (catalogued in `docs/reference/rxas/instructions/06-strings-and-characters.md`)
carries a compiler-generated versioned descriptor in an ordinary
string-constant operand without adding any RXBIN section or relocation form.

The native-stem family is catalogued under arrays, attributes, references, and
objects (`08-arrays-attributes-references-and-objects.md`). `steminit`,
`stemget`, `stemset`, `stemreset`, `stemget2`, `stemset2`, `stemsize`,
`stemkeyat`, and `stemvalueat` use ordinary register operands; the receiver's
private hash-table bytes remain ordinary process-local VM value state and are
never serialized as an RXBIN section. Two-segment forms stream
`left || "." || right` during lookup and materialize a canonical key only for a
proved new insertion.

`typeof`, `istype`, and `checktype` are object-contract operations. Compiler
generated code uses them for object casts/tests/introspection; scalar
`typeof`/`is` cases are folded earlier by `rxc`.

Interface default methods use that same path. The assembler does not introduce
new opcodes for them; it simply carries `META_MEMBER` kind `method final` and
emits the interface method body as an ordinary procedure. The VM method
registry then decides whether `resolvemethod` should bind `class.member` directly
or fall back to the interface's emitted default-body procedure.

At the current Level B stage, the runtime selection rule is:

- each provider row may carry an optional resolved class-side `§match` or
  `§match.member` procedure
- `resolvefactory` causes the VM to call that effective `match` on every candidate
  with the same argument list that will later be passed to the selected
  factory
- if no explicit `match` exists, the candidate behaves as if it had an
  implicit `match` returning `1`
- candidates with score `<= 0` are rejected
- the highest positive score wins
- tied highest scores break alphabetically by fully qualified concrete class
  name

## 6. Core Socket Instructions

Core TCP sockets are exposed as normal RXAS mnemonics generated from
`binutils/include/rxops.h`. They use VM-managed integer handles rather than OS
file descriptors or pointers, so programs cannot accidentally retain a native
socket after the VM context is freed. All socket instructions are
`FLG_OPT_BARRIER` because they perform external I/O or mutate context-owned
handle state.

The current instruction surface is intentionally raw TCP with optional client
TLS connect support:

- `socknew rSock`
- `sockclose rRc,rSock`
- `sockconnect rSock,rHost,rPort`
- `sockconnecttls rSock,rHost,rPort`
- `sockbind rSock,rHost,rPort`
- `socklisten rRc,rSock,rBacklog`
- `sockaccept rClient,rServer`
- `sockshutdown rRc,rSock,rHow`
- `sockstarttls rRc,rSock,rHost`
- `socksend rBytes,rSock,rText`
- `socksendb rBytes,rSock,rBin`
- `sockrecv rText,rSock,rMax`
- `sockrecvb rBin,rSock,rMax`
- `sockpending rBytes,rSock`
- `socktimeout rRc,rSock,rMillis`
- `sockblocking rRc,rSock,rFlag`
- `socknodelay rRc,rSock,rFlag`
- `sockkeepalive rRc,rSock,rFlag`
- `sockpeer rText,rSock`
- `socklocal rText,rSock`
- `sockstatus rStatus,rSock`
- `sockerror rText,rSock`

`sockconnect`, `sockconnecttls`, and `sockbind` keep the socket handle in their
first operand and record the result in the handle's status slot; use
`sockstatus` or `sockerror` immediately after those operations. The higher-level
`rxsocket.rexx` wrapper turns these into function return codes for ordinary
Level B code.

`sockconnecttls` is the portable client TLS connect primitive. It connects to
`rHost:rPort`, starts TLS before any application bytes are exchanged, and uses
`rHost` for SNI and certificate name verification. `sockstarttls` remains the
lower-level true STARTTLS primitive for protocols that exchange clear-text bytes
before TLS; backends that cannot upgrade an existing connection in place return
a negative unsupported status instead of reconnecting behind the caller.

Both TLS instructions are present in all builds. When no TLS backend is
compiled in, they record a negative socket status; `sockstarttls` also returns
that code in `rRc`. Backends are selected at CMake configure time. Fresh builds
default to `CREXX_ENABLE_TLS=NETWORK` on Apple platforms (macOS and iOS),
`CREXX_ENABLE_TLS=ANDROID` on Android (`javax.net.ssl.SSLSocket` via JNI with
automatic worker `pthread` attachment and RFC 6125 `HTTPS` endpoint
verification), `CREXX_ENABLE_TLS=OPENSSL` on non-Android/non-Windows Unix-like
platforms, and `CREXX_ENABLE_TLS=SCHANNEL` on Windows. The Network and Android
backends use the native OS trust store for `sockconnecttls`. The OpenSSL and
SChannel backends support both direct TLS connect and true STARTTLS.

## 7. Core Channel Instructions

Core concurrency and future transport providers use one transport-neutral RXAS
family. Level B classes must use these instructions;
there is no parallel RXPA task-start/task-wait ABI and providers do not add
provider-specific opcodes.

The current public instructions are:

| Opcode | RXAS form | Outputs | Inputs |
| ---: | --- | --- | --- |
| `527` | `chanopen rStatus,rChannel,rProviderType,rRequiredCapabilities,rConfiguration` | status, channel | provider type `.int`, capability mask `.int`, canonical RXCV `.binary` |
| `528` | `chanstart rStatus,rTicket,rChannel,rEnvelope,rWaitMicroseconds` | status, ticket | channel `.int`, RXCV envelope `.binary`, relative wait `.int` |
| `529` | `chanwait rStatus,rCompletion,rChannel,rWaitMicroseconds` | status, completion | channel `.int`, relative wait `.int` |
| `530` | `chancancel rStatus,rChannel,rTicket,rReason` | status | channel/ticket `.int`, RXCV reason `.binary` |
| `531` | `chanclose rStatus,rChannel,rMode` | status | channel `.int`, mode `.int` |
| `532` | `chanrelease rStatus,rChannel,rTicket` | status | channel/ticket `.int` |

The two-output forms require distinct output registers. Outputs may alias input
registers because the VM snapshots inputs before writing failure defaults or
results. A failed operation returns a status and leaves the companion output at
`0` or empty binary; the instructions have `RXSC_NONE` signal contracts.

All six instructions are `FLG_OPT_BARRIER` with classified opaque
effects. Optimizers must not move, duplicate, fold or remove them. TRACE,
debugger and profiler identity remains the canonical opcode. The handlers are
outlined/cold under the current `profile-20` policy.

Under `RXBIN 009`, container-header `feature_flags` remain retired; runtime
capability advertisement (`__CREXX_VM_CAPS` / `__CREXX_VM_EXCLUDED_CAPS`) is
owned by the executing VM profile (`rxvmcaps.h`), and RXAS/RXDAS round trips
preserve the six mnemonics and operand order.

Observation does not release request authority. `chanrelease` succeeds only
after successful terminal observation, destroys the provider request, and
invalidates the ticket while leaving the channel and saved completion binary
valid. Pending/unobserved requests return status `10`; later use of a released
ticket returns stale status `13`. Release is provider-neutral and never needs
another ticket. See the lifecycle reference for cleanup-failure retry rules.

`rProviderType` is one mutually exclusive implementation code;
`rRequiredCapabilities` is a bit mask. Type `0` is invalid; type `1` is the
core local-thread provider, type `2` is the isolated-process provider, type
`3` remains the reserved open-host provider, type `4` is the reusable byte
endpoint and type `5` is the structured child-process provider. Extension
codes begin at `65536`. Type `1` advertises bounded admission (`0x0001`), cancellation
(`0x0002`), deadlines (`0x0004`) and completion-order observation (`0x0008`).
Unknown required bits fail instead of being ignored. A private validated
registration seam and fake-provider conformance fixture exist; no public
provider-plugin ABI is implied.

Configuration, envelopes, reasons and completions are canonical versioned RXCV
documents. The current implementation includes the complete value tree, typed
task register images, provider-owned deadlines/scopes, Level B classes and
Level G lowering over sealed task procedure, transferable receiver and
`.taskwork` factory targets.
Assembler `.task` metadata (`META_TASK_TARGET` kinds 1, 2, and 3) carries an 80-byte binding;
RXAS resolves its image, callable, signature and adapter identity and RXBIN
validation rejects malformed or stale bindings. Raw
channel/ticket integers are execution-local capabilities, not transferable
values. Concurrent HTTP/TLS is a Level G library consumer, not an opcode or
provider type. Exact status codes, RXCV layouts and lifecycle rules are in
[`CREXX_CONCURRENCY.md`](CREXX_CONCURRENCY.md) and the per-instruction
[RXAS reference](../reference/rxas/instructions/09-io-sockets-processes-and-time.md).
