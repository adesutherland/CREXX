# cREXX Linker Architecture (`rxlink`)

The `rxlink` tool combines one or more assembled `.rxbin` modules into a linked image that keeps module boundaries while deduplicating compatible constant-pool leaves into one shared pool.

The product [command](../../langtools/rxlink/llrxlink-cli.crexx) calls the
[pure Rexx link job](../../langtools/doc/rxas-design.md#linking-rxbin-images).
It owns selection, relocation, graph binding and inlining. The first link
runs under `rxbvm --no-autoload` with the unlinked CLI, its declared seed
modules and the host filesystem provider. The resulting command links the
other Stage 1 tools and the product. A relocated bootstrap supplies its
own VM, provider and producers.

The [freestanding guest](../../ports/single-threaded/README.md) still uses
[its own DD-based linker](../../ports/single-threaded/rxlink_guest.c) for
CMS and TSO jobs. That source is confined to the guest port. Replacing it
requires a guest Rexx launcher and DD staging.

## Purpose

Use `rxlink` when you want to:

- bundle a root module with the providers it needs
- turn a loose module set into one deployable linked image
- shrink downstream `rxcpack` / wrapped artifacts by removing duplicated pool entries
- optionally strip source/TRACE debug metadata from deployable images

This is the normal bytecode-packaging route for native wrappers and multi-module
projects: `crexx -native`, `crxc`, `rxpp`, and related wrapped tools link a
deployable `RXBIN 009` image via `rxlink` first and pass that linked image to
`rxcpack`, while project AOT builds (`crexx --program --forge`) link the project
image via `rxlink` before invoking `rxforge`. By contrast, single-source AOT
compilation (`crexx --forge <source>`) assembles its primary `.rxbin` and passes
that `.rxbin` plus any explicit module inputs directly to `rxforge` without an
intermediate `rxlink` step; `rxforge` embeds non-canonical `.rxbin` dependencies
and links the pre-forged standard-library archive (`librxstdlib_forge.a` or
`librxstdlib_forge_wasm.a`, or `librxlean_forge_wasm.a` in lean WebAssembly
builds) depending on `--target`, archive availability, and `--no-stdlib`.

For bootstrap execution before the pure-Rexx linker is built, the Release 1
plan uses the existing VM loader. For example, `rxvm root.rxbin library.rxbin`
loads both input files before running the program. The CLI passes each filename
to `rxldmod()`. The RXBIN reader yields each module in a container's directory,
then reads the next complete container in the same file until EOF. A file may
therefore hold one standalone module, a linked multi-module image, or several
complete `RXBIN 009` containers concatenated byte for byte. Each container
retains its own graph and pool on disk. See the [VM CLI](../../interpreter/rxvmmain.c),
[module loader](../../interpreter/rxvmload.c) and `binutils` RXBIN 009 reader.

The two planned C bootstrap tools are the Level B compiler `rxc-boot` and
assembler `rxas-boot`. There is no C bootstrap linker, disassembler, contract
tool, debugger or profiler. Once built, the Rexx linker produces the deployable
six-section `RXBIN 009` (`cReXx009`) container with one shared pool and one
rebuilt graph for all selected modules. The VM performs final runtime linking
and loading in either case.

Research-only hidden-execution and entry-state metadata records
(`.inlinedprivate` / `META_INLINED_PRIVATE`, `.entry=program-default` /
`META_ENTRY_STATE`, `.inlineregion` / `.inlinerange` / `.inlineexit`, and
`.inlineframe` / `.inlinemap`), together with container-header `feature_flags`,
were retired in `ISA-1.0` and remain retired in `RXBIN 009`. At runtime, `rxvm_run` and `rxvml_run`
supply checked program entry directly.

### Command-line invocation

`rxlink [options] [input_file ...]` accepts case-insensitive
options (`-o`, `-c`, `-r`, `-m`, `-p`, `-l`, `-E`, `-s`, `-i`, `-d`, `-h`, `-?`)
before any positional input files:

- `-o output_stem`: linked output stem or `.rxbin` path (an explicit output via
  `-o` or control-file `OUTPUT` is required, along with at least one input via
  positional arguments or control-file `INPUT`)
- `-c control_file`: read link directives from `control_file` (opened directly
  at the given path; `-l` does not locate control files)
- `-r root_member`: add an explicit root module selector (repeatable)
- `-m map_file`: write a text link map listing selected modules, unresolved
  imports, and native providers
- `-p providers`: write the native-provider requirements projection for packaging
- `-l dirs` supplies semicolon-separated search locations for RXBIN,
  map and provider files. Control files use their explicit paths.
- `-E UTF8` or `-E UTF-8` selects desktop text encoding. Unsupported
  encodings fail before linking. RXBIN files always use raw bytes.
- `-s` or `--strip` removes source, inline, and TRACE debug metadata
  (`META_SOURCE_STEP`, `META_TRACE_EVENT`), setting `format_flags` `STRIPPED` (`bit 1`).
- `--keep-lines`, when combined with `-s`/`--strip`, retains `.srcstep`
  (`META_SOURCE_STEP`) line mappings while stripping `META_TRACE_EVENT` and `META_INLINE`.
- `--xip` or `--no-compress` stores all six `RXBIN 009` sections uncompressed for full XIP.
- `--compress` enables LZSS compression across all six sections when smaller (the default
  policy keeps hot XIP sections `RXM9`, `RXQ9`, `RXC9`, `RXG9` raw and LZSS-compresses
  cold `RXD9` and `RXI9`).
- `--endian=le|be` selects canonical little-endian (`le`, default) or big-endian
  (`be`, setting `format_flags` `BIG_ENDIAN` `bit 0` for S/370 CMS DCSS / BE XIP) wire encoding.
- `-i` preserves inline capsules in library output.
- `-d` is accepted for compatibility.
- `-h`, `--help`, `-?`, `-v`, `--version` and `--license` report information.

The command stages output in a sibling location. A failed write preserves
the previous image and an identical image keeps its timestamp.

Use `--no-inline` or a standalone `NOINLINE`
control directive to disable intra/cross-module `RXI1` call-DAG expansion,
and `--gc-procs` or `GC PROCS` (with `--keep-export sym` / `KEEP EXPORT sym`)
to run closed-world Rapid Type Analysis dead-procedure, dead-import-stub,
dead-provider, and empty-module garbage collection on executable builds.
`crexx_add_packed_executable` (`cmake/CrexxPackExecutable.cmake`) runs
`rxlink -s --no-inline --gc-procs` automatically before both `rxforge` and
`rxcpack` CLI packaging unless a dynamic source-run host passes `NO_GC_PROCS`,
and passes `-s` (`--strip`) plus host dead-section GC and symbol stripping to
Release `rxforge` builds unless `NO_STRIP` is specified.
Inlining and procedure selection are independent of stripping.
The [command guide](../../langtools/doc/user-guide.md)
describes the bootstrap invocation.

## Native-provider requirements

Selected `META_PROVIDER` records are preserved and checked against their
matching `META_FUNC` signatures. `rxlink` rejects the same callable when inputs
associate it with different stable providers, return types, or argument
signatures. Requiring-module provenance is retained for diagnostics.

An indirect factory call can require a native provider even when the image
has no local implementation of the requested interface. The compiler emits
the native factory imports beside the caller. For each live factory query,
`--gc-procs` keeps this module's imported native factories with the requested
selector. A default query selects `§factory` and a named query selects
`§factory.name`. The return type alone cannot identify the implemented
interface. The same query in another module has its own candidates. A second
link must preserve both the provider and its required or optional status.

A native factory may also call methods on object arguments. For a live
query with an imported factory or matcher, or no exact provider in the image,
keep the dispatch methods of the argument types, including inherited methods
and implementations from instantiated subtypes. Unrelated types and dead
queries do not acquire this obligation.

Use `-p requirements-file`, or `PROVIDERS requirements-file` in a control file,
to write the packaging projection without loading native code. Each row records
whether the dependency is `required` (`.provider` / `.provider.required`;
dominates if a module declares both) or `optional` (`.provider.optional`):

```text
CREXX-RXPA-REQUIREMENTS 1
<required|optional><TAB>provider<TAB>callable<TAB>return-type<TAB>arguments<TAB>module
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

`META_INITIALIZER` records are runtime contract metadata. As input containers
are loaded—before module selection runs—`rxlink` validates every loaded input
module's `META_INITIALIZER` entries against a matching local `META_FUNC` and
`PROC_CONST` with `.void` return and an empty argument signature. For selected
modules it remaps the symbol and procedure references into the shared output
pool and preserves metadata order. Initializers do not make their procedures
exports or selection roots.

Linked `RXBIN 009` images preserve logical per-module boundaries in the decoded
module directory and section ranges. This is essential for
the once-per-mutable-module-instance state machine: multiple initializers in
one module retain declaration order, while the VM can still initialize and
poison each module overlay independently. Source and inline stripping never
removes initializer metadata.

## Output Format

RXLINK reads and writes only RXBIN 009 (`cReXx009`, section magics `RXM9`..`RXI9`,
with header offset `12..15` carrying `format_flags` bit 0 = `BIG_ENDIAN` and
bit 1 = `STRIPPED`; container-level `feature_flags` remain retired and runtime
capability ownership lives in the executing VM profile via `rxvmcaps.h`).
Earlier `008`/`007`/`006` inputs are rejected immediately at header
validation rather than decoded through a compatibility path. The format and
semantic graph design are in
[RXBIN_SEMANTIC_GRAPH.md](RXBIN_SEMANTIC_GRAPH.md).

The linker reads and writes RXBIN as raw bytes regardless of the text
encoding chosen with `-E`. It must reject malformed section extents, invalid
record references and inconsistent graph indexes under the same
[RXBIN validation rules](RXBIN_SEMANTIC_GRAPH.md#32-validation-limits).

The `009` output is a single six-section container (`cReXx009`: `MODULES`,
`INSTRUCTIONS`, `CONSTANTS`, `METADATA`, `GRAPH_FACTS`, `GRAPH_INDEXES`) with
one module-directory row and instruction range per selected module, shared
constant and canonical metadata storage, and one image-wide semantic graph.
Historical separate shared-pool and module record streams are retired on disk;
logical shared-pool and selected-module boundaries exist through the decoded
directory and section views.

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

For native consumers the common `rxbin` graph library owns structural
merge, remap, validation, and fast rule-neutral traversal. Future
language-policy adapters may decide inheritance, assignability, override/default
conflicts, and provider selection without embedding those language rules in
RXBIN itself.

## Selection Model

Inputs are read as a container stream, so one input file may contain a linked
multi-module container or concatenated standalone library containers. Module
selection then happens in this order:

1. apply `OMIT` (failing if a selector matches no loaded module)
2. apply `INCLUDE` (selecting matching non-omitted modules as roots and suppressing implicit root fallbacks)
3. apply explicit `ROOT` (selecting matching non-omitted modules as roots)
4. if neither `INCLUDE` nor `ROOT` selected any roots, select non-omitted modules containing `main`
5. if there is still no root, select non-omitted modules from the first input file
6. walk reachable procedure imports (`expose_head`), `META_INTERFACE` /
   `META_IMPLEMENTS` relationships, `resolvefactory` interface references, and
   `resolvemethod` member names across non-omitted modules: an ordinary imported
   procedure with no provider among the link inputs remains unresolved for
   runtime/native binding (and is listed under `unresolved:` in `-m` link maps),
   whereas multiple non-omitted providers for the same imported procedure fail
   selection immediately
7. reject duplicate exports among all selected modules

Selectors match by:

- full module name
- basename
- filename stem with trailing `.rxas` removed
- `input_path::member`

## What The Linker Reads From Metadata

The linker selects modules using `RXBIN 009` metadata, procedure/exposure
chains, and graph-bearing `resolvefactory` / `resolvemethod` operands (former
pre-`ISA-1.0` sealed `INL1`, `QGR1`, and `QPR1` inline/global/procedure
relocations are retired). The installed linker and the Release 1 Rexx port
exclude experimental B/L service invocation (`--inline-service`) and
compiler-prepared `LP1` splicing (`--inline-prepared`). Those adapters live only
under `research/level-l/toolchain/native-tools/` when `research/` is present.

`rxlink` does not need all metadata equally:

- `proc_head` is used to find procedures and detect `main`
- `expose_head` is used to discover procedure imports and exports
- `meta_head` is scanned for `META_INTERFACE`, `META_IMPLEMENTS`, `META_MEMBER`,
  `META_FUNC`, and `META_INITIALIZER` so interface definitions, implementations,
  declared/exposed member names, and module initializers are validated and pull
  in required providers
- the instruction stream is scanned for `resolvefactory` operands (decoded via
  the module's semantic graph to canonical descriptors) so modules referenced
  only through runtime interface-factory lookup are still retained
- the instruction stream is scanned for `resolvemethod` member names. Because the
  receiver's concrete class can be known only at runtime, modules that expose
  or declare a matching member name are selected conservatively.
- selected class/interface contracts are then checked against callable
  descriptors so a provider with the right name but wrong return or argument
  signature is rejected before output is written.

The linker preserves the metadata chain in output because the VM and tooling
still consume it at runtime. This includes packaged bytecode autoload hints;
they are transport metadata, not linker discovery instructions.

Task metadata is also runtime contract metadata. `.task` entries (`META_TASK_TARGET`
kinds 1, 2, and 3) carry an 80-byte sealed `"RXTB"` binding containing the
rebuilt graph digest, target `RxCallableId`, callable-descriptor SHA-256 digest,
and an optional 1-based auxiliary adapter callable slot. Rebuilding the
semantic graph assigns new callable IDs. Both the native `binutils` writer
and the Rexx linker must therefore validate
each selected `META_TASK_TARGET` record's shape (`kind` in `1..3`,
valid `STRING_CONST` symbol reference, and 80-byte `BINARY_CONST` binding
reference), resolve the target callable in the rebuilt graph, and regenerate
the sealed bytes for that graph. Kind `1` binds an
ordinary procedure (no adapter); kind `2` requires and relocates the owner's
`§factory.from_channel(.channelvalue) = <owner>` receiver factory whenever the
target callable has an owning type (`owner_type != RX_GRAPH_NONE`); and kind `3`
requires and relocates the returned `.taskwork` class's
`run(.channelvalue, .taskcontext) = .channelvalue` adapter. Missing, malformed,
or adapter/signature-incompatible `META_TASK_TARGET` definitions fail the link.
An imported task call carries a deterministic 80-byte symbol-derived placeholder
constant without duplicating the defining module's `META_TASK_TARGET`, so when
the defining module is selected, the writer reseals both the metadata binding
and every matching placeholder `BINARY_CONST` across the shared pool. When
inlining or graph reconstruction changes a seal, the Rexx linker also updates
uses matching the defining slot's entire previous 80-byte binding. At
runtime, the VM executor (`rx_graph_task_binding_validate_digest`) verifies the
supplied 80-byte sealed identity (`RXTB` magic/version, active graph digest,
callable ID, descriptor digest, and required adapter slot) before execution,
rejecting stale, malformed, or unresealed placeholder bindings rather than
falling back to procedure-name dispatch.

Procedure collection follows the live binding into the
[executor](../../interpreter/rxvmexecutor.c) as well as the explicit calls
in bytecode. Task work needs the channel decoder, task context factory and
channel encoder. A bound method can need receiver decoding. Object arguments
and results can require additional channel conversions. Preserve candidate
factories when an unqualified lookup would otherwise lose its ambiguity.
An unused task binding alone does not retain those procedures.

### Release 1 cross-module inlining

In the [Release 1 plan](../release-1-plan.md#expanded-release-1-product-target),
source compilers handle in-module calls through the shared LLIR v2
[`llirinline` pass](../../langtools/doc/ir-design.md#inline-resolved-procedural-ir).
The optimising pure-Rexx assembler uses `llrxi1capsule` to seal eligible
callees (up to 40 normalized instructions by default) after optimisation.
`llrxlink` passes selected procedure IDs to `llrxi1splice.splice_cells`
for cross-module inlining. The selected provider's ordinary callable remains
available.

After provider selection, the linker checks the `RXI1` magic, build ISA
digest and site eligibility in O(1). The digest identifies the instruction
schema. Admission requires a valid assembler-sealed capsule bound to the
selected callee. Its summary must admit the site's reflection, numeric,
signal-policy, reference-lifetime, aliasing and module-scope duties.
An absent, stale or non-`RXI1` capsule, or an ineligible site, leaves the
ordinary call in place. The linker still validates the RXBIN container and
its references.

The linker admits eligible sites under a two-tier **160-instruction** per-caller
growth budget in `O(|sites|)` time — admitting small leaves (`<= 12`
instructions) in lexical order before medium bodies (`13..40` instructions) so
setup helpers cannot starve hot-loop leaves — and splices admitted sites in a
single pass, remapping the capsule's instruction cells, registers, targets and
pool references. It neither reparses RXAS nor interprets the callee to
reconstruct its semantics. It then invokes the assembler-owned linear and
bitset cleanup only on callers changed by the batch. See the
[assembler's four cleanup steps](RXAS_ASSEMBLER.md#release-1-capsule-production-and-caller-cleanup)
and the [Release 1 RXI1 inlining contract](../../langtools/doc/rxas-design.md#cross-module-rxi1-inline-capsules-and-batch-splicing).

## Constant-Pool Rewriting

Leaf constants are deduplicated across selected modules when their serialized bytes match:

- `STRING_CONST`
- `BINARY_CONST` (except jump-table `.jtable` `BINARY_CONST` operands of `jumps`,
  `jumpb`, `jumpbs`, `jumpi`, `jumpr`, and `jumpn`, which receive module-private
  slots so per-module `word_pc -> hw_pc` target remapping never collides across modules)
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

`META_INLINE` carries optional build-time information. Both linkers strip it
by default (`STRIP INLINE`). Pass `-i` or `PRESERVE INLINE` to keep legacy
template strings or binary RXI1 seals. The callable name is a string.

The Release 1 pure-Rexx linker applies the same output policy **after** it
uses eligible capsules. Final images strip `META_INLINE` by default. With
`-i` or `PRESERVE INLINE`, linked libraries retain the assembler's compact
binary `RXI1` capsules under `META_INLINE` (tag 16) for downstream links.
The output metadata refers to the relocated symbol and binary constant.
Capsule operands reference the seal's own constants and symbolic names.
Only a later expansion resolves them to the consuming image's pool IDs.

It intentionally does not remove runtime contract metadata such as:

- `META_CLASS`
- `META_ATTR`
- `META_INTERFACE`
- `META_IMPLEMENTS`
- `META_MEMBER`
- `META_INITIALIZER`
- sealed `.task` (`META_TASK_TARGET`) bindings

That keeps interface/class dispatch and metadata-aware tooling behaviour stable
while removing `.srcstep` (`META_SOURCE_STEP`) source-line/file-path records and
`.traceevent` (`META_TRACE_EVENT`) TRACE value metadata. Note the split across
`REFLECTION` BIFs: Level B `symbol()` and `value()` inspect retained variable
metadata (`META_REG`, `META_CONST`, `META_CLEAR`) and continue to work under
`-s`, whereas `sourceinfo()` requires `.srcstep` (`META_SOURCE_STEP`) to report
source filenames and line metadata (and module `name` / `description` strings in
the `RXM9` module directory remain unstripped and can still carry path or module
names).

## Control Files

Supported directives are:

- `INPUT path`
- `ROOT selector`
- `INCLUDE selector`
- `OMIT selector`
- `OUTPUT path`
- `MAP path`
- `PROVIDERS path`
- `STRIP SOURCE`
- `KEEP LINES`
- `STRIP INLINE`
- `PRESERVE INLINE`
- `NOINLINE`
- `XIP` / `NOCOMPRESS`
- `COMPRESS [NONE|XIP|DEFAULT|ALL]`
- `ENDIAN LE|BE`
- `GC PROCS`
- `KEEP EXPORT symbol`

## Testing Guidance

For the Rexx linker, run `ts_llrxlink_opt_rxbvm` for the public job,
cell witnesses, task binding and module work ladder. Run
`llrxlink_parity_rxbvm` for unlinked bootstrap, the packed command,
independent fixture checks and real SDK link recipes. The latter exercises
both VM implementations when available. It redirects each recipe's output
to a private directory, then runs consumers against those new libraries.

When changing `rxlink`, keep three layers of coverage in mind:

1. format tests: `RXBIN 009` single six-section container (`cReXx009`) layout,
   module-directory boundaries, shared constant/metadata storage, and rebuilt
   semantic graph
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
