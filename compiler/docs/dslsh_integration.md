# cREXX DSLSH Integration

The optional C editor adapter provides the DSL Syntax Highlighter (DSLSH)
protocol. The production Rexx compiler driver `rxc` rejects
`--syntaxhighlight`. Editors that allow a separate parser command can use
`rxc-legacy --syntaxhighlight` without changing the compiler used for builds.

With a sibling `DSL-Syntax-Highlighter` checkout, build the adapter and its
runtime modules together from the cREXX source root.

```sh
cmake -S . -B build-editor -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCREXX_BUILD_LEGACY_RXC=ON -DENABLE_PARSER_MODE=ON
cmake --build build-editor --target rxc-legacy library compiler_exit_bin
```

Keep `library.rxbin` and `rxcexits.rxbin` beside the parser in
`build-editor/bin`. Building just the executable can leave these modules
missing. The adapter parses the legacy dialect, so its diagnostics can
differ from the production compiler.

For the wider compiler pipeline and the exact point where the immutable source
tree is created, see [Parsing Pipeline Anatomy](parsing_pipeline_anatomy.md).
For the top-level toolchain overview, see
[cREXX Architecture](../../docs/ai-context/CREXX_ARCHITECTURE.md).

## Scope

This document covers the legacy compiler's parser-mode integration.

It does not attempt to describe:

- the general compiler pipeline in full,
- the assembler (`rxas`) highlighter,
- hypothetical future protocol designs that do not exist in the current code.

The active implementation lives primarily in:

- `compiler/rxcp_highlight_controller.c`
- `compiler/rxcp_source_tree.h`
- `compiler/rxcp_source_tree.c`

## Implemented Architecture

### Shared parser, separate responsibilities

cREXX does not have a separate highlighting grammar. Normal compilation and
parser mode share the same lexer, Lemon grammar, and early source-shaping
passes.

After the authored source shape and source spans are known, the compiler builds
an immutable `SourceNode` tree. From that point onward:

- `context->source_tree` is the canonical user-facing tree for authored
  structure, diagnostics, semantic sidecars, metadata anchors, and DSLSH
  projection.
- `context->ast` / `work_ast` remains the mutable compiler tree for import
  loading, exit dispatch, fixed-point rewrites, optimization, and emission.

This split is deliberate. The source tree is not a second mutable compiler AST,
and it must not be treated as the producer of later compile-time rewrites.

### Provenance and source-owned state

The mutable work tree carries explicit links back to source-owned state:

- each `ASTNode` has a primary `source_node` pointer,
- `source_provenance` records whether that mapping is exact, inherited,
  synthetic, or composite,
- transformed output paths can preserve additional reporting anchors where a
  removed authored construct still needs to appear in diagnostics or
  source-step metadata.

User-visible state lives on the source tree:

- `source_tree_sync_diagnostics()` rebuilds canonical source-owned diagnostics
  from the current AST and detached diagnostics,
- `source_tree_sync_semantics()` mirrors final symbol and type conclusions onto
  immutable `SourceNode` sidecars.

### Highlight controller

`rxc-legacy --syntaxhighlight` routes through `compiler/rxcp_highlight_controller.c`.

The controller emits DSLSH from `source_tree`, not from the rewritten
`work_ast`. It also owns parser-mode-specific retained state for import and
exit caching, token projection, comment recovery, and editor-facing diagnostic
overlay.

## Parser-Mode Request Lifecycle

The current request flow is:

1. The editor applies the current document state to a DSLSH `CodeBuffer`.
2. The highlight controller derives the authored document identity from the
   `CodeBuffer` document id and captures the document path, source directory,
   current working directory, executable path, search-path key, and configured
   exit module.
3. The controller either reuses or invalidates a retained master context based
   on those inputs and watched filesystem state.
4. A fresh child parse context is created for the current request.
5. Parser mode runs the options pre-scan, parses the document, and syncs
   source-owned diagnostics.
6. If the source tree is syntax-clean, parser mode runs semantic validation and
   mirrors semantic conclusions back onto source-owned state. If syntax errors
   already exist, parser mode stays source-structure-only for that request.
7. The controller projects the source tree into a DSLSH tree, recovers comment
   and punctuation spans that are absent from the parser token stream, overlays
   diagnostics onto final leaf owners, and serializes the result.
8. DSLSH reconstructs the tree and flattens it into per-character editor
   attributes.

When the editor sends a DSLSH hypothesis request, the DSLSH transport applies
the supplied transactions to a scratch copy of the current document session and
then calls the same cREXX parser-mode entry point. The committed parser mirror
and the editor's real `CodeBuffer` version are not advanced. This is intended
for completion previews and similar "what would this look like?" queries.

Before the initial parse completes, `rxc-legacy` answers DSLSH's `C|EP` request with
seed rules for `.rexx`, `.rex`, `.crexx`, `.crx`, and `.the`. This parser-owned
configuration is the bootstrap path for a new or empty buffer. Rules learned
from an authoritative parse remain local to that document's `CodeBuffer`, as
defined by DSLSH's emergency-parsing contract.

## Manual Parser-Mode Testing

To check the adapter outside the editor, pass the bare executable path to
DSLSH's `parser_tester`. The helper adds the parser-mode option itself.

```sh
cmake --build build-editor --target parser_tester
build-editor/dslsyntax-tools/parser_tester \
  -q \
  -p build-editor/bin/rxc-legacy \
  -s compiler/tests/rexx_src/01_assign.crexx \
  compiler/tests/highlighting/dump_ast.txt
```

For a real editor integration such as THE, configure the full parser command.
Add `-d` only for parser-mode debug logging.

```sh
/path/to/CREXX/build-editor/bin/rxc-legacy --syntaxhighlight
```

For `.rxpp` editor buffers, the prototype parser command is `rxpp-sh`. It writes
the active RXPP buffer to a temp file, runs RXPP, parses the generated CREXX
through the compiler parser, and maps source-map diagnostics back onto the
original RXPP buffer.

`rxpp-sh` now emits an authoritative shallow RXPP token pass over the original
editor buffer before applying generated-code diagnostics. That token pass
recognizes RXPP directive keywords, local `##define` / `##MACRO` macro names,
macro calls to those local names, compile-time directive constants, `{name}`
macro variables, comments, strings, ordinary CREXX keywords, identifiers,
numbers, and operators. It is not yet a full RXPP semantic model and does not
project generated CREXX semantic tokens back onto authored RXPP text.

`rxpp-sh` honors `RXPP_SH_RXPP` and `RXPP_SH_MACLIB` overrides. Without those
overrides it first uses the build-tree `rxpp` and staged `maclib.rexx` when
available, then falls back to `rxpp` and `maclib.rexx` on the process search
path/current directory. The wrapper redirects RXPP stdout/stderr away from the
DSLSH protocol stream.

The `.rxpp` emergency parser configuration still uses DSLSH's generic
`prefix_tokens` and `span_tokens` rules so `##` directive lines and `{name}`
macro variables have fast feedback while the full RXPP/rxc parse runs. It
deliberately does not treat every `#` as a line comment because that masks RXPP
directives.

Level C parser-mode support now uses the dedicated Classic REXX scanner, glue,
Lemon grammar, and validation path documented in
[Level C Syntax Highlighting And Integration Plan](levelc_syntax_highlighting.md).
Use `OPTIONS LEVELC` at the top of manual Classic REXX smoke tests unless you
are intentionally checking headerless parser-mode defaulting.

## DSLSH Features Used

cREXX parser mode currently uses these DSLSH concepts:

| DSLSH feature | Used by cREXX | cREXX mapping |
| --- | --- | --- |
| `PARSE_TREE_FILE` root | yes | whole document |
| Structural container nodes | yes | projected from immutable source-tree containers |
| Leaf token categories | yes | projected from lexer tokens, with semantic overrides |
| `identifier_id` | yes | mirrored from source-owned semantic state |
| `severity` | yes | syntax and validation diagnostics |
| `message` | yes | syntax and validation diagnostic text |
| `SYNTAX_ERROR` nodes | yes | explicit diagnostic nodes in the serialized tree |
| `message_code` | not yet | not populated by cREXX |
| `PARSE_TREE_COMMENT` blocks | not yet | comments are emitted as leaves only |

There is no separate hover, completion, code-action, or streaming side channel
in the current integration. The editor receives one parse-result snapshot per
request.

## Coordinate Model

DSLSH `CB_Node.pos` and `CB_Node.length` are editor character positions in the
current `CodeBuffer`, not byte offsets. cREXX source-map diagnostics are being
projected into that model, so the required contract is:

- byte offsets are compiler/lexer internals only;
- source-map columns and diagnostic columns crossing into DSLSH must be Unicode
  scalar offsets in the authored source line;
- THE display columns and grapheme width are a separate UI concern;
- all byte-to-character conversion must happen at explicit compiler/DSLSH
  boundaries.

ASCII source-map tests are reliable today. Non-ASCII column behavior remains a
known baseline blocker across RXPP source maps, diagnostics, `.srcstep`, RXAS
style/source-step output, and THE ranges until the remaining compiler-side
byte-pointer call sites are converted to that contract. The cREXX parser-mode
highlighter itself now performs its repeated whole-source projections through
the indexed, exact-boundary path described below; that does not by itself close
the broader source-map audit.

### Position and token indexing

Parser mode constructs a DSLSH `CB_UTF8PositionIndex` for each immutable source
used during one request. ASCII sources use direct byte/codepoint identity and
allocate no boundary vector. Unicode sources store exact codepoint boundaries
and use order-independent binary lookups. The index preserves the existing
rejection of a span boundary that falls inside a multibyte character.

The controller also projects the authoritative cREXX token list once into a
position-sorted vector. The missing-token callback then performs a binary
lookup at the requested DSLSH position instead of restarting at
`context->token_head` and reconverting every preceding token. Both indexes are
request-local and are freed before the parse context or source storage is
released. If index preparation cannot allocate, the controller retains the
compatible stateless conversion/token-scan fallback.

This indexing is part of parser-mode correctness and responsiveness, not a
wire-protocol change. Parser adapters with only a few byte spans may continue
to use `cb_utf8_byte_span_to_codepoint_span()` directly; adapters projecting a
whole token stream should reuse a `CB_UTF8PositionIndex`.

## cREXX to DSLSH Mapping

### Root and container structure

The controller now projects structure from the immutable source tree rather than
from the rewritten work AST.

Current source-node to DSLSH container mapping:

| cREXX source node | DSLSH container |
| --- | --- |
| file root | `PARSE_TREE_FILE` |
| `CLASS_DEF` | `PARSE_TREE_STRUCTURE` |
| `PROCEDURE`, `METHOD`, `FACTORY` | `PARSE_TREE_FUNCTION` |
| `INSTRUCTIONS`, `DO`, `SELECT`, `WHEN`, `OTHERWISE` | `PARSE_TREE_CODEBLOCK` |
| `IF`, `ASSIGN`, `CALL`, `RETURN`, `EXIT`, `EXIT_EXTENDED`, `IMPLICIT_CMD`, `SAY`, `PULL`, `PARSE` | `PARSE_TREE_STATEMENT` |
| `BLOCK_EXPR` and infix operators | `PARSE_TREE_EXPR` |

These container nodes are the basis for:

- fold discovery,
- outline-style navigation,
- subtree-aware selection,
- future scope-aware editor features.

Parser mode only emits a structural container when that source node has its own
authored span. Empty helper nodes must not fall back to a parent span for DSLSH
projection, because a zero-content structural node would otherwise become a
leaf token and overwrite real token highlighting during DSLSH flattening.

### Leaf token mapping

cREXX starts from compiler lexer categories, then refines those leaves with
source-owned semantic state.

| cREXX token or semantic case | DSLSH leaf token |
| --- | --- |
| unknown or generic authored identifier | `LEXER_IDENTIFIER` |
| resolved function, procedure label, or call | `LEXER_FUNCTION_IDENTIFIER` |
| resolved type or class identifier | `LEXER_TYPE_IDENTIFIER` |
| resolved constant identifier | `LEXER_CONSTANT_IDENTIFIER` |
| strings | `LEXER_STRING_LITERAL` |
| numeric literals | `LEXER_NUMBER_LITERAL` |
| keywords and flow syntax | `LEXER_KEYWORD` |
| imports, namespace, and options | `LEXER_PREPROCESSOR` |
| assignment | `LEXER_OPERATOR_ASSIGN` |
| arithmetic operators | `LEXER_OPERATOR_ARITHMETIC` |
| logical and comparison operators | `LEXER_OPERATOR_LOGICAL` |
| punctuation | `LEXER_SEPARATOR`, `LEXER_LH_EXPR`, `LEXER_RH_EXPR`, `LEXER_STATEMENT_SEPARATOR` |
| comments recovered from source gaps | `LEXER_COMMENT` |

Important implementation details:

- semantic state can override raw lexer categories,
- authored procedure labels that lex as `TK_UNKNOWN` can still project as
  semantic function identifiers,
- repeated uses of the same authored symbol can share one non-zero
  `identifier_id`,
- dotted stem-tail segments are projected explicitly rather than being left to
  accidental gap filling.

### Comment and gap recovery

The compiler lexer intentionally skips comments rather than emitting them as
normal parser tokens. Parser mode therefore recovers missing spans from source
gaps during projection.

That recovery currently covers:

- nested `/* ... */` block comments,
- configured line-comment styles from parsed source options,
- punctuation or separators that are not represented by a direct projected leaf
  token.

## Diagnostics As Implemented

### What cREXX emits

cREXX emits diagnostics in two forms:

1. explicit `SYNTAX_ERROR` nodes in the DSLSH tree,
2. mirrored `severity` and `message` attributes on overlapping projected leaf
   tokens.

The second form exists because DSLSH flattens the parse tree into one final
owner per character for rendering. Without the overlay step, a later token leaf
can replace the per-character diagnostic severity from an earlier explicit error
node. cREXX therefore keeps the explicit diagnostic nodes and also mirrors the
best overlapping diagnostic onto the final leaf owner.

Current diagnostic mapping:

| cREXX state | DSLSH mapping |
| --- | --- |
| source-owned or detached `ERROR` | `CB_ERROR` plus message |
| source-owned or detached `WARNING` | `CB_WARNING` plus message |
| internal or generated-code diagnostic | message text explicitly labelled so the editor can treat it as generated-context reporting |

When multiple diagnostics overlap one leaf, the controller currently chooses:

1. higher severity first,
2. then the narrowest span,
3. then the earliest position.

### Current limitations

- `message_code` is not populated.
- DSLSH effectively exposes one diagnostic owner per character after flattening.
- Multiple overlapping diagnostics at the same position cannot all survive as
  separate editor-visible leaf states.
- There is no related-location or note chain for secondary spans.

## Caching and Invalidation

Parser mode keeps a retained master context inside the highlight controller so
repeated highlight requests in one parser process do not start from an empty
import and exit world on every keystroke.

Retained state currently covers:

- import inventory,
- loaded external symbol state carried by the retained root context,
- exit discovery readiness and loaded exit module state,
- watched directories and watched files used for invalidation.

The cache is invalidated when relevant inputs change, including:

- document identity,
- effective search-path key,
- configured exit-module name,
- watched import or module timestamps and sizes.

DSLSH can keep multiple document sessions in one parser process. cREXX's
retained parser-mode cache is still keyed by document identity and search-path
inputs, so switching documents may invalidate and rebuild the retained root
context. The protocol-level document session prevents buffer content from being
cross-applied between files; a future optimization can shard the retained cREXX
cache per document if cross-file switching becomes too expensive.

The controller also remembers when exit discovery has already completed for a
generation, including the valid "no exits discovered" case, so it does not
rediscover exits unnecessarily.

Each request still gets a fresh child parse context. The cache reduces setup and
discovery churn; it does not turn parser mode into one long-lived mutable work
tree.

## Folding Contract

DSLSH folding is not driven by a separate fold-range protocol. It is derived
from structural parse-tree nodes:

- the editor sees `PARSE_TREE_*` nodes,
- DSLSH marks the first character of a subtree with `subtree_type`,
- DSLSH records subtree height in `subtree_lines`.

This means folding needs support on both sides.

### cREXX side

cREXX must emit stable container nodes that reflect authored structure. That now
exists for file, structure, function, code block, statement, and expression
regions.

### Editor side

The editor decides which subtree types are actually foldable. In practice,
folding will usually want:

- `PARSE_TREE_STRUCTURE`,
- `PARSE_TREE_FUNCTION`,
- `PARSE_TREE_CODEBLOCK`,
- optionally `PARSE_TREE_COMMENT` if cREXX starts emitting grouped comment
  blocks later.

`PARSE_TREE_STATEMENT` and `PARSE_TREE_EXPR` are useful as structural markers
but are not usually good default fold targets.

### Folding gaps

- cREXX does not yet emit `PARSE_TREE_COMMENT`, so grouped multi-line comment
  folding is missing.
- There is no explicit fold kind or fold label beyond the DSLSH subtree type.
- There is no parser-supplied region name for folds such as procedure
  signatures or class headers.

## Implementation Map

The current implementation is spread across a small number of files:

| File | Responsibility |
| --- | --- |
| `compiler/rxcp_highlight_controller.c` | parser-mode entry, retained cache, DSLSH projection, comment recovery, diagnostic overlay |
| `compiler/rxcp_source_tree.h` / `compiler/rxcp_source_tree.c` | immutable source tree, source-owned diagnostics, source-owned semantic sidecars |
| `compiler/rxcp_val_orch.c` | build order for source-tree creation and validation pipeline |
| `compiler/rxcpmain.c` | normal compiler path sync of source-owned diagnostics and semantics |
| `compiler/rxcpcscn.re` / `rxcpcpar.c` / `rxcpcgmr.y` | Level C scanner, contextual adapter, and Lemon grammar |
| `compiler/rxcpcdiag.c` / `rxcpcval.c` / `rxcpcsym.c` | Level C standard diagnostics, source-tree preparation, and symbol helpers |
| `compiler/tests/src/test_highlight_cache.c` | retained-cache regression coverage |
| `compiler/tests/src/test_source_semantics.c` | semantic sync and `identifier_id` coverage |
| `compiler/tests/src/test_highlight_editor_diagnostics.c` | real editor-path diagnostics coverage |

## Level L C frontend and browser integration (design only)

This direction is unimplemented. The current delivered integration remains the
native `rxc-legacy` parser mode described above. Highlighting and running source are
separate capabilities: an editor adapter should reuse the Level L C frontend,
without loading the RXAS selector, IR executor or application host services.
A frontend supplied as B/L RXBIN still needs RXVM; it is not itself a native
WebAssembly parser.

`llcparse` owns C token classification, layout, grammar and source-map admission.
An adapter must reuse that owner rather than introduce a highlighting grammar.
Clean buffers can project the owned AST; semantic diagnostics can use the
frontend's checks without executing source. The missing editor surface is an
owned token/diagnostic snapshot for incomplete buffers. Today the executable
C frontend rejects failed or recovered trees. Generic L flat-record recovery
does not establish recovery for unfinished nested C constructs. Editor results
must keep their failed/recovered classification and never authorize execution.

DSLSH already offers `ParserFunction(CodeBuffer *)` and
`create_inproc_communication_functions()` alongside stdio/TCP. An adapter can
preserve its document/version, delta, noncommitting hypothesis and Unicode
codepoint contracts while changing transport. Protocol stdout must remain
separate from program output and TRACE. A native frontend-only adapter is the
bounded first integration; it can exercise empty, incomplete, Unicode and
multidocument buffers through the existing parser/editor boundary.

THE's existing browser UI serves a native THE process over HTTP/WebSocket; it
is not a WebAssembly port. A fully browser-local THE/RXVM host additionally
needs an in-memory macro/ADDRESS bridge, browser driver and explicit resource
policy. Long parsing or execution belongs off the UI thread. Keeping THE and
the VM in one worker preserves synchronous callbacks but can block that editor
worker; separate workers require an explicit asynchronous call contract.
RXVM's current interrupt request is execution-owner-only, not a cross-thread
cancellation API. Terminating a worker is a hard reset, not orderly cleanup.

Emscripten's [threading model](https://emscripten.org/docs/porting/pthreads.html)
requires COOP/COEP for pthread shared memory; a message-only worker need not
select that model. Browser input, TRACE prompts and host calls may need an
[asynchronous bridge](https://emscripten.org/docs/porting/asyncify.html).
Files require an explicit [virtual filesystem and persistence policy](https://emscripten.org/docs/api_reference/Filesystem-API.html).
Native providers must be compiled for that host or supplied as compatible
[Wasm side modules](https://emscripten.org/docs/compiling/Dynamic-Linking.html),
not copied from host `.so`, `.dll` or `.rxplugin` files. These host changes are
separate from the current C research qualification and add no G development.

## Capability Gaps and Roadmap

### Available in DSLSH, not yet used by cREXX

- `message_code` for stable diagnostic identifiers,
- broader use of `identifier_id` for more symbol categories and editor actions.

### Available in DSLSH and used by `rxpp-sh`

- emergency parser `prefix_tokens` for same-line directive-like constructs,
- emergency parser `span_tokens` for same-line delimited constructs such as
  RXPP `{name}` macro variables,
- macro token kinds for authoritative RXPP source tokens:
  `LEXER_MACRO_IDENTIFIER`, `LEXER_MACRO_VARIABLE`, and
  `LEXER_MACRO_CONSTANT`.

### Likely needs DSLSH protocol or editor-model work

- multiple diagnostics per position or per leaf,
- related-location diagnostics and secondary notes,
- hover payloads with symbol or type details,
- go-to-definition and find-references data,
- rename support that reuses `identifier_id` plus scope metadata,
- completion items, signature help, and completion documentation,
- code actions or fix-its with replacement ranges,
- richer semantic token kinds than the current DSLSH leaf enum,
- progressive analysis updates instead of one parse-result snapshot,
- parser-request debounce/cancellation and generated-source dependency
  invalidation hooks,
- multi-buffer diagnostic overlays for included RXPP source files,
- projection of generated CREXX semantic tokens back onto authored RXPP source
  spans,
- AI-driven editor messages that arrive in several updates or revisions.

### Likely cREXX follow-up work

- populate `message_code` from stable parser and validator identifiers,
- decide which fold kinds should be promoted from editor heuristics to explicit
  emitted structure,
- add grouped comment containers if multi-line comment folding is wanted,
- keep Level C parser-mode fixtures in lockstep with tree-surgery lowering so
  the highlighter remains the static syntax canary,
- expand source-owned semantic metadata so hover, completion, and navigation can
  reuse the same source-tree path,
- replace the shallow `rxpp-sh` RXPP token pass with a richer RXPP source model
  if macro-aware semantic highlighting needs definition-site, expansion-site,
  and generated-CREXX provenance in one tree.
