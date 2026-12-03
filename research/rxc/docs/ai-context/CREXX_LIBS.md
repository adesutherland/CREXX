# cREXX Standard Libraries and Built-In Functions (BIFs)

The `crexx` toolchain implements its Standard Libraries and Built-In Functions (BIFs) using a hybrid approach. Some core functions are implemented natively in C via the **cREXX Plugin Architecture (RXPA)**, while many standard library functions (like those in Classic REXX) are actually implemented in cREXX itself.

Libraries are housed in the `lib/` directory, which is divided into domains like:

- `lib/rxfnsb/` (Classic REXX Built-In Functions for Level B)

- `lib/rxfnsb/unicode/` (separately built B Unicode executors and canonical
  pinned data; `rxunicode-core.rxbin` supplies the 23 existing public
  `rxunicode` procedures and retains the private `_rxunicode` ABI. G owns
  its collection/iterator classes; Classic adapters own BIF policy. Large
  Unicode tables do not enter the minimal bootstrap `library.rxbin`.)

- `lib/rxfnsg/` (Level G class-shaped general-purpose interfaces)

- `lib/rxfnsl/` (Level L SDK implementation, with separately linked neutral
  analysis/execution and RXAS target packages; public guides, examples and
  independent consumers live in `langtools/`)

- `lib/rxfnsc/` (shared Level C/RexxScript runtime foundation, housing the
  Rexx value, stem, and variable-pool classes plus directly callable Classic
  BIF implementations; compiled Level C uses the named direct-entry table and
  shared context/error builder. `rexxclassicbif_call` is retained for legacy
  compatibility clients/tests; RexxScript owns its own intrinsic allow-list)

- `lib/plugins/float/` (native scalar binary-float mathematics)

- `lib/plugins/stats/` (packed-float native statistics)

- `lib/plugins/vector/` (exact packed-vector computation and explicit portable
  float32 conversion)

- `lib/plugins/hash/`, `id/`, `fs/`, and `platform/` (narrow declarative
  native providers replacing the historical mixed `rxmath` and broad `system`
  bundles)

`rxfs` also provides `pathkind` (no-follow final-path inspection), `abspath`,
non-overwriting `copy`/`hardlink`/`move`, and the C-bound `.rxfs..fileguard(path,
mode)` owner. Modes are explicit `exclusive` (nonblocking lock-file acquisition)
and `lease` (existing-file write/delete sharing on Windows; cooperative flock on
Unix). Use `held()`, `busy()`, `status()` and explicit idempotent `close()`; copies share
the resource, and last-value/VM teardown finalizes it. Lexical scope exit is not
a promise of immediate finalization. Guards are VM-local and cannot be worker
message handles. Reuse these main-library facilities in tools instead of adding
private OS plugins or shell wrappers. See the human `rxfs` reference and
`lib/plugins/fs/rxfs_test.crexx` for executable ownership/failure controls.

The built-in VM service `.rxparse..cursor(source=.string, plan=.binary)` uses
native RXPA bindings for object dispatch, metadata and lifetime. Its incremental
packed-PARSE Field/Input events preserve visible-write/live-read ordering.
The development implementation is locally qualified in normal Debug and focused
Apple ASan, without a speed claim; real platform proof remains open.
Source/plan snapshots and shared alias-close ownership belong to the cursor,
while source acquisition, section normalization and live pool writes remain
consumer policy. The shared VM kernel is mandatory core infrastructure, with
no runtime template-source parser or optional/dynamically loaded plugin. See the
[cursor API, lifecycle, errors and limits](RXVM_INTERPRETER.md#native-parse-cursor).
Its `rxparse` native identity remains in callable metadata for exact runtime
binding. As with mandatory `rxinvoke`, native packaging uses the VM archive;
it does not require a `providers/rxparse` or `providers/rxinvoke` archive. The
linker derives this distinction from the shared declaration-only catalogue,
preserving provider/signature validation.
Packed v3 adds cursor-only Classic sections; `parseplan` continues to admit only
v1/v2. The same VM kernel owns matching/positions; no new callable is added.
The shared `rexxclassicparse.execute(context=reference
.rexxclassiccontext..RexxClassicContext, source=.rexxvalue..RexxValue,
program=.binary)->.void` owns LCP1 validation, live pool reads/writes and word
distribution using the existing Classic CharacterScan blank policy. The C host
constructs/adopts packets independently and never imports this target executor.
The research `llctarget.parsesource` adapter returns one raw acquired value and
retains errors/NOTREADY in caller-owned BIF-context storage; generated C performs
the typed condition checkpoint before executing the template. Opted-in C bundles
also permit exact post-effect PARSE field/drop observations in R/I text mode.
The same executor owns distribution and observation order; shared
`rxfnsb._trace_write_value(prefix,value)` owns quoting/output for these records
and generated scalar TRACE. Disabled bundles make no trace-state calls and retain
the all-dot fast path; observed dots allocate no RexxValue. LLM retains its
existing partial event scope. Complete instruction/delivery and real platform
proof retain their [integration gates](../../research/level-l/compilers/doc/levelc-architecture.md#proposed-c-parse-integration).

- `lib/rxfnsg/rexx/integer.crexx` and `decimal.crexx` (Level-G standard
  integer and decimal mathematics authored in Level B)

- `lib/plugins/` (General-purpose extensions like `fileio`, `regex`, `strings`, `socket`, etc.)

- `lib/ui/` (experimental backend-neutral event/effect/view contracts, a
  portable TUI driver, and an optional GTK driver)

Same-named Level B and Level C functions are separate APIs. For example,
`lib/rxfnsb/rexx/value.crexx` is a read-only, immediate-caller metadata helper,
whereas `lib/rxfnsc/RexxClassicBifValue.crexx` implements the Classic
old-value/optional-assignment contract over `RexxValue` and
`RexxVariablePool`. Direct Level C harnesses and compiled lowering call the
named entries through the shared BIF context, without name-based
`rexxclassicbif_call` dispatch.
`RexxBifCallContext` owns its default pool and character configuration. It
resolves their interior references on the persistent receiver, so an ordinary
factory return or prepared context copy does not retain a retired source
receiver. Copies own independent defaults; same-layout COPY assignment preserves
surviving destination attribute storage identities. Issued references identify
those slots and expire when their owner storage retires. `setCallerPool` and `setConfig` instead
select borrowed handles whose exact identity and expiry survive context copies.
An expired explicit handle never silently selects an owned default.
The [detailed compatibility layer](../../compiler/docs/levelc_compatibility_layer.md)
maps each current entry, actual test path and outstanding contract. A same-named
standalone string wrapper or legacy unit is not automatically the compiled path.

`rexxclassiccontext.RexxClassicContext` in `rxfnsc` bundles three existing,
caller-owned references: `RexxActivationArguments`, `RexxVariablePool` and
`RexxClassicConfig`. Its required factory arguments are `activation`, `pool`
and `config`; `activation()`, `pool()` and `config()` return checked references,
and `bindPool(pool)` replaces only the receiving bundle's binding. It allocates
no owner, selects no character policy and has no Level L dependency. Copies
share referents but have independent pool bindings; pass the authoritative
bundle by reference when rebinding must remain visible. Empty/expired references
raise `REFERENCE_INVALID` before mutation. Explicit signal-skip recovery returns
an unbound factory result or empty getter result and leaves a rejected rebind
unchanged. Keep all owners initialized and in stable storage while borrowed.
`enableParseObservations(enabled)` and `parseObservations()` control a default-off
bundle-local observation flag. A compiled C observer saves/restores the incoming
flag on normal, EXIT and fatal cleanup; direct B/native/RexxScript callers remain
disabled unless explicitly opted in. The bundle owns no observer or source state.

The research C target has one namespace, `llctarget`, in `llctarget.rxbin`.
Its borrowed-context/result/loop/PARSE adapters call the existing shared B
implementations. Its current 36 exports include ordinary CALL transport;
EXIT uses the existing activation program-root methods directly. Compiler policy
remains in `research/level-l/compilers`; shared B classes own no compiler or
VM policy. Generated C source units take `(context, entry)` and share one body.
Callers own fresh child activations and bundles, borrowing current pool/config;
only an executed PROCEDURE creates a private pool. Numeric adapters inherit VM
settings and generated C installs validated activation settings in its frame.
Earlier research C images/IR must be rebuilt; there is no compatibility bridge.
See the [current C contract](../../research/level-l/compilers/doc/levelc-architecture.md#current-c-family-contract)
and [CALL binding contract](../../research/level-l/compilers/doc/levelc-architecture.md#call-contract).

The CMake build treats each `rxfnsc` member as an isolated source compilation.
Its own source and only its declared transitive `rxfnsc` source dependencies
are copied into a member-private, dependency-keyed source root under
`lib/rxfnsc/members/`. External `library.rxbin`, `classlib.rxbin`, and
`rxcexits.rxbin` imports are copied into the separate curated
`lib/rxfnsc/imports/` root, and `rxc` runs with `--no-exe-import`. This gives
each namespace one intended source or RXBIN provider while the library is
being built; neither stale member files nor an older public `rxfnsc.rxbin` are
eligible through the compiler executable directory. All members may build in
parallel from the declared source dependency graph. `rxlink` writes the
consolidated image under `lib/rxfnsc/linked/`, after which one publication
action replaces `bin/rxfnsc.rxbin` through a temporary-file-and-rename step.
Member actions never delete or rewrite another member's output or the public
image.

The certified TRACE exit emits a helper that imports `rexxvalue.RexxValue`
from this consolidated runtime. TRACE consumer compilation must depend on
`rxfnsc` and its published RXBIN; depending only on `compiler_exit_bin` can
fail with `CLASS_NOT_FOUND` in a clean parallel rebuild. Keep that dependency
on the consumers: the exit bundle is a bootstrap prerequisite of `rxfnsc`.

The coherent source route is deliberate. The previous shared work directory
could resolve some internal dependencies from source and others from generated
RXBIN metadata depending on what was already present. Source/RXAS/RXBIN route
parity is a separate compiler and metadata qualification obligation; do not
restore mixed candidate visibility merely to reproduce an old linked-image
hash.

`lib/rxfnsb/rexx/binary.crexx` provides the Level B binary helper surface. It
contains the older Classic-style, 1-based, copy-returning helpers such as
`binlength`, `binbyte`, `binsubstr`, `binoverlay`, `bininsert`, `bindelstr`,
`binpos`, `bincompare`, `bin2x`, and `x2bin`. It also contains the Release 1
packed-memory helper surface, which is zero-based and mutates the first binary
argument through `arg expose`: `binresize`, `binclear`, `binfill`,
`binfillat`, `bincopy`, `binmemmove`, `binappend`, `binupdate`, `binmakegap`,
and `bindrop`. These helpers are public fallbacks; compiler or inliner
recognition for direct RXAS lowering should be added only for measured hot
paths.

RexxScript is a first-class runtime product under `rexxscript/`, not a Level B
BIF hidden inside `lib/rxfnsb`. It builds `bin/rexxscript.rxbin`, exposes the
`rexxscript` namespace (`rexxscript_evaluate`,
`rexxscript_evaluate_exposed`, `rexxscript_output`, `rexxscript_value`, and
`.rexxscriptevaluator`), and carries the compatibility `rxfnsb.evaluate`
facade for callers that still use the original prototype API. The `crexx`
driver includes `rexxscript.rxbin` in its default runtime set; direct VM runs
using the `REXXSCRIPT` compiler exit or compatibility `evaluate()` surface must
load `rexxscript.rxbin` at runtime in addition to `library.rxbin`.

The same source directory also builds the standalone `bin/rexxscript`
executable, which packages a file runner around an isolated
`.rexxscriptevaluator()` instance.

The CMake build gives each RexxScript source member a private work directory
under `rexxscript/members/`. Each primary source is copied to an isolated
source root there, so sibling RexxScript sources cannot take precedence over
the member RXBIN dependencies declared by CMake. Compiler imports are copied
into the curated `rexxscript/imports/` staging directory, and `rxc` is invoked with
`--no-exe-import` so an older executable-directory `rexxscript.rxbin` cannot
be selected while its replacement is being built. The members are linked to
the private `rexxscript/linked/rexxscript.rxbin` image. One publication action
then replaces `bin/rexxscript.rxbin`; member actions do not delete or rewrite
that shared product. The standalone runner has its own isolated source and
curated import root containing only the four linked libraries it packages.
This separation is a build-graph ownership rule: generated RXAS/RXBIN metadata
remains owned by the action that generated it until the consolidated image is
published.

The product master documentation is in `rexxscript/doc/`.

`lib/ui` contains the experimental Level G UI tracer architecture. Its public
cREXX library, drivers, applications, launchers, and tests explicitly use
`OPTIONS LEVELG`; the native GTK/RXPA C plugin remains lower-level mechanism.
`ui.rxbin` owns logical views; `ui_contract.rxbin` owns typed messages,
effect collections, component/driver interfaces and owner-driven sessions.
The line, ANSI and optional GTK hosts all implement `uidriver.run(session)`
directly. Each supplies `capabilities()`; there is no scalar adapter.
With `ENABLE_GTK=ON`, `ui_gtk.rxbin` and `rx_ui_gtk_native` provide GTK.
Nodes use stable IDs and relative `root`/`below`/`right` placement.
RXPP's single `UI_LAUNCHER` composes every host with the same session factory.
GTK signals enter an owning idle mailbox; dialog responses are deferred, and
close intent is distinct from destruction. RXPA calls remain synchronous:
the callback receiver holds a weak reference to the live host only for the
duration of native run. See `lib/ui/README.md`, `lib/ui/EXTENDING.md` and
`examples/ui/text-inspector/README.md` for the lifecycle and executable trail.

The first full-screen terminal host is `ui_ansi.rxbin`, using `ui_contract`
directly. `ui_dialogs`, `ui_terminal_view` and `ui_local_resources` are Level G
modules for standard confirmation/file selection, cell projection and scoped
file grants. `lib/plugins/console` supplies the independent Level B `rxconsole`
C provider: explicit console lease, timed key/text/paste input, resize, mouse,
batched output and restoration. It has no ncurses or GTK dependency. RXPP's
`UI_LAUNCHER` composes the same Text Inspector feature with this host.
See `lib/ui/TERMINAL.md` for the lifecycle, precise limits and platform QA boundary.

`lib/rxfnsb/rexx/rxjson.crexx` contains the first JSON foundation library module
for Level B web-service and transport work. It is implemented in Rexx, ships in
`library.rxbin`, and intentionally exposes string-oriented helpers first:

- `jsonvalid(json)`
- `jsontype(json, path)`
- `jsonget(json, path)`
- `jsoncount(json, path)`
- `jsonmembers(json, path, names[])`
- `jsonquote(text)`
- `jsonunquote(json)`
- `jsonarray(values[])`
- `jsonobject(keys[], values[])`

Paths are Rexx-friendly and one-based for arrays, for example
`choices.1.message.content`. This is enough to build LLM-style request JSON and
extract common response fields without introducing a full object mapper yet.
The parser internals use the binary-memory surface for the JSON source scan:
the input is converted to `.binary` once per public helper call, structural
bytes are read with direct `<at..u8>` lowering, and unescaped object keys are
matched with binary compare before any string materialization. Repeated
extraction from the same large document still reparses per helper call; a parsed
or indexed JSON handle remains the next product-level performance question.

For the full API contract, path syntax, examples, limits, and test location, see
`lib/rxfnsb/rexx/rxjson.md`.

`lib/rxfnsb/rexx/rxsocket.crexx` provides the Level B wrapper for the VM's core
TCP socket instructions. It ships in `library.rxbin` and exposes a small raw
socket API for loopback clients, servers, and future web-service work:

- `socketcreate()`, `socketclose(sock)`
- `socketconnect(sock, host, port)`
- `socketconnecttls(sock, host, port)`
- `socketbind(sock, host, port)`, `socketlisten(sock, backlog)`,
  `socketaccept(sock)`
- `socketsend(sock, text)`, `socketrecv(sock, maxbytes)`
- `socketsendb(sock, data)`, `socketrecvb(sock, maxbytes)`
- `sockettimeout(sock, milliseconds)`, `socketblocking(sock, enabled)`,
  `socketnodelay(sock, enabled)`, `socketkeepalive(sock, enabled)`
- `socketpending(sock)`, `socketshutdown(sock, how)`
- `socketpeer(sock)`, `socketlocal(sock)`, `socketstatus(sock)`,
  `socketerror(sock)`

The default library path is raw TCP and does not attempt HTTP parsing. Its core
value is deployment stability: VM opcodes use platform socket APIs directly,
avoiding dynamic `.rxplugin` discovery. Optional client TLS is exposed through
the same VM-managed handle model as `socketconnecttls(sock, host, port)`, which
connects and starts TLS before application bytes are exchanged. The instruction
exists in all builds; without a TLS backend it returns a negative socket status
rather than signalling. True STARTTLS remains a lower-level RXAS/VM instruction
for future protocol-specific libraries and is not exposed by the public Level B
`rxsocket` wrapper. Fresh CMake configurations select a TLS backend by platform:
`NETWORK` on Apple platforms, `OPENSSL` on non-Windows Unix-like platforms, and
`SCHANNEL` on Windows. `NETWORK` uses macOS Network.framework,
Security.framework, CoreFoundation.framework, and the system trust store,
`SCHANNEL` uses Windows SChannel/SSPI and the Windows trust store, and
`OPENSSL` uses OpenSSL with default verification paths and hostname checks.
`CREXX_ENABLE_TLS=OFF` can be used for dependency-minimal builds.
`CREXX_TLS_STATIC_OPENSSL=ON` asks CMake to prefer static OpenSSL libraries when
the OpenSSL backend is selected. For API details, status codes, and examples,
see
`lib/rxfnsb/rexx/rxsocket.md`.

The older OpenSSL-backed dynamic socket plugin is deprecated and no longer
builds by default. Developers who still need it can configure with
`CREXX_BUILD_LEGACY_SOCKET_PLUGIN=ON`; otherwise source builds avoid that
plugin's OpenSSL discovery and distribution burden.

The Level G CMake build does not scan the shared product `bin/` directory.
Each module compiles from a source root containing only its primary source,
with `library.rxbin` and `classlib.rxbin` copied to a curated base import root.
The HTTP members receive separate roots containing only their declared private
HTTP prerequisites; the current public HTTP member is staged as
`rxfnsg.rxbin` for the same-namespace server and LLM consumers. Every compile
uses `--no-exe-import`, so an older consolidated `rxfnsg.rxbin`, a sibling
source, or an unrelated plugin cannot supply build-time metadata. The Level L
build follows the same rule with its narrower `library.rxbin`-only import root.

`lib/rxfnsg/rexx/httpcore.crexx` is the private Level B `_rxhttpcore` backend
for binary HTTP framing, parsing and codecs. It is shared by the Level G client,
server and LLM providers and is not a public convenience client. The public
pre-release HTTP surface is intentionally Level G so that policy, bounded task
lifecycle and typed request/response values are not duplicated at two language
levels.

`lib/rxfnsb/rexx/trace.crexx` provides the Level B trace/debugger internals used
by `rxdb` and by the `TRACE` certified compiler exit:

- `.tracecontroller`: breakpoint enable/disable, module/procedure helpers,
  source/ASM lookup, default runtime/debugger filtering, and shared
  structured trace-event metadata lookup
- `.tracecontext`: immutable per-event module/address/source/ASM/procedure
  snapshot
- `.trace_interrupt_raw`: internal register-mapped view of the VM interrupt
  object used by breakpoint handlers
- `_trace_set(mode)`, `_trace_set_from_env(allow_output)`,
  `_trace_set_format(format)`, `_trace_set_output(target)`,
  `_trace_current_mode()`, `_trace_mode_from_option(option)`,
  `_trace_needs_breakpoints(mode)`,
  `_trace_context_from_raw(raw)`, `_trace_should_trace_context(event)`,
  `_trace_should_emit_key(key)`, `_trace_capture_result_target(module, addr)`,
  `_trace_pending_parent_register(module, type, value)`,
  `_trace_supply_parent_value(value)`, `_trace_pending_result()`,
  `_trace_pending_prefix()`, and `_trace_clear_pending_result()`: the
  compiler-exit-facing runtime surface for setting trace mode/format/output,
  normalizing dynamic `TRACE VALUE` options, applying explicit `TRACE ENV`
  `CREXX_TRACE` / `CREXX_TRACE_TO` environment settings, coordinating simple
  `TRACE R`/`TRACE I` parent-frame value reads, and servicing `BREAKPOINT`
  events. `.tracecontroller` owns the trace-event metadata lookup and pending
  value state so other trace/debug users can share the same interpretation. The
  exit
  still emits caller-frame assembler to enable/disable breakpoints, install the
  handler, and perform the actual `metalinkpreg` read for a pending register,
  because VM signal tables and `metalinkpreg` are frame-sensitive. Register
  reads are driven only by `.traceevent` metadata; `.meta_reg` remains
  scope/register-placement metadata, not a value-change stream.
- `_trace_command_before(environment, command)` and
  `_trace_command_after(environment, command, rc, condition)`: ADDRESS dispatch
  hooks used by `TRACE C`, `TRACE E`, `TRACE F`, and quiet/default `TRACE N`.

Classic text and LLM trace formatting belong to the generated TRACE exit
handler. The shared runtime provides controller/filter helpers and output
plumbing; RXDB and other debugger UIs should make their own presentation and
stepping choices from the structured metadata.
`_trace_set_output` accepts `stdout`, `stderr`, or a file path; file targets are
opened in append mode per trace record.

The helpers rely on VM metadata instructions such as `metaloaddata`,
`metaloadinst`, `metadecodeinst`, and `metaloadedmodules`, so deployable linked
images that strip source/TRACE debug metadata may still provide ASM/module data
while source-line and trace-event lookup return empty. Debugger UI text and
menu rendering belong to `debugger/rxdb_gui.crexx`, not the library trace
internals.

Trace contexts cache their metadata. Breakpoint events resolve procedure data
for namespace filtering first, then load source/instruction content only after
the event is accepted. Namespace matching operates on already-normalized
stored components, and trace escaping scans/appends code points directly.
Invalid direct `_trace_set` modes raise `INVALID_ARGUMENTS`; failure to open a
configured output target raises `NOTREADY`. VM metadata/module queries retain
their zero/empty status protocols.

`lib/rxfnsb/rexx/_address.crexx` owns the Rexx-side ADDRESS protocol. In
addition to command dispatch, redirects, sandboxes, and function calls,
`addressrequest.get_binding_value(name)` gives Rexx providers a simple way to
read scalar bindings auto-exposed from ADDRESS host-variable anchors such as
`:name` and `${name}`. Anchor interpretation remains provider-specific; the VM
only carries binding values and write-back updates.

**Open integration issue for existing ADDRESS callers.** A provider may write
directly to a bound stem or sandbox during dispatch. The caller must see those
writes even when the provider returns zero update records. VALUE copies of a
request can detach a linked map from the storage the caller reads afterwards.
The Rexx-side ADDRESS owner and native request decoder must preserve that
storage identity throughout the synchronous call. Keep both a previously
compiled caller and a freshly compiled caller in the compatibility check.
`crexxsaa_variables` covers native stem and sandbox writes.
`testRexxClassicAddressCommand` covers direct growth, shrink and update order.

The repair contract is a retained original request plus a private dispatch
copy. Internal dispatch binds the original as writable storage; the copy's
stem/sandbox adapters contain typed references into that retained owner's maps
or an explicit caller sandbox. Ordinary VALUE copies preserve those reference
capabilities without changing generic COPY or the provider's request signature.
Native decoding validates and unwraps only these private adapters before
publishing a callback view, preserving standard context-free GET and refusing
expired owners through the existing reference failure. Original public object
attributes and C request/response layouts remain unchanged. Qualification keeps
old compiled callers, newly compiled callers, direct Rexx growth/shrink, native
reads/writes and expired-reference refusal as separate checks.

The internal `_address_apply_response_*` write-back helpers bind their output
storage explicitly with `ARG EXPOSE`: scalar `target`, `sandbox`, `stem`, or
`request` as appropriate. Their response input remains an ordinary value.
The `_ref` workers instead borrow explicit references for the duration of the
call. Generated ADDRESS stem updates name a writable request temporary; a
plain by-value request or stem formal would update only a private snapshot.
Ordered matching, last-update wins, explicit empty writes and no-match
preservation remain the same contracts. The maintained
`ts_address_protocol` fixture covers both ordinary and borrowed entry points.

`lib/rxfnsg/rexx/llm.crexx` contains the Level G LLM integration surface. The
module is `options levelg`, builds into `rxfnsg.rxbin`, uses `rxjson`, and sends
through the public Level G `.httpclient` plus the shared private `_rxhttpcore`.
It exposes a class-shaped interface in the `rxfnsg` namespace:

- `.llm.open(.llmconfig(driver,model))`: common generation client for Ollama,
  OpenAI, Anthropic, Gemini and optional in-process llama.
- `.llm(model,host,port,timeout)`: compatible factory, always Ollama.
- `.ollama`, `.openai`, `.anthropic`, `.gemini`: existing concrete HTTP clients.
- `.llmrequest`, `.llmchunk`, `.llmresult`: requests and owned common output.
- `.embedding.open(config)`, `.embeddingresult`: independent packed embeddings.

The [common guide](../../lib/plugins/llama/common.md) defines setup, truthful
capabilities, statuses/finishes and optional-plugin NOTREADY handling. The
[implementation plan](../planning/llm-provider-interface.md) retains acceptance
evidence and outstanding platform checks. Native C RXPA bindings implement
internal `.llmnative`; do not require common consumers to import the optional
provider. ADDRESS generation uses the common client and explicit `LLM_NATIVE`
configuration while retaining existing aliases and HTTP helpers.

The first provider posts JSON to a local Ollama `/api/generate` endpoint with
`stream:false`. It keeps reconstructed HTTP diagnostics plus the decoded JSON
body available. Hosted providers are also Rexx implementations: they use
environment-variable API keys by default, build provider-specific JSON request
bodies and authentication headers, and send through the same pooled client with
TLS enabled. Each provider closes its owned HTTP pool through `close()`.
`examples/llm/llm_address_environment.crexx` layers a Rexx ADDRESS
provider over these clients so scripts can use model-shaped environments such
as `ADDRESS LLM_GPT_4_1`, `ADDRESS CLAUDE_SONNET_4_5`, and
`ADDRESS GEMMA4_LATEST`; the provider caches by environment instance and routes
through a small driver registry of exact aliases and prefixes. See
`lib/rxfnsg/rexx/llm.md` and `examples/llm/`.

`lib/rxfnsg/rexx/http.crexx` and `httpserver.crexx` are the initial Level
G HTTP surface. The transferable
`.httpclient.pooled(origin, connections, admission, maximum_response, ?policy)`
supports buffered `request`, `get` and `post` task methods plus endpoint-backed
`post_stream`. It exposes `.httpheaders`, `.httppolicy`, `.httpbody` and
independent typed `.httpresponse` values. Each long-lived `.taskwork` connection
owner holds at most one reusable socket. Fixed-size admission descriptors and
type-4 byte endpoints carry canonical references and bytes, never socket
integers or live VM values. The client provides safe headers, bounded budgets,
verified TLS, same-origin 307/308 and idempotency-key replay policy, ambiguity
history, fixed/chunked request streams, identity-encoded response streams and
bounded gzip/zlib/raw-DEFLATE decoding for buffered responses.

The clear-text buffered `.httpserver` owns every accepted socket on its
controller and sends only complete `.httprequest` records to sealed
`.httpservice .taskwork` targets. Handlers return `.httpresponse.text(...)` or
`.httpresponse.binary(...)`; the controller revalidates the result against its
limits. This does not use or implement `.taskscope.ask()` or `.serviceref`.
Server TLS, HTTP/2, WebSockets, background lifecycle and streaming handlers are
outside the current contract. See the
[concurrent HTTP client/server guide](../books/crexx_library_reference/concurrent_http.md)
and the both-VM `lib/rxfnsg/tests_functional/ts_http_*` fixtures.

`langtools/examples/tinyexpr/tinyexpr.crexx` is the hand-written generated-shape
teaching example for packed tables, binary token records and a small precedence
parser. It is compiled separately as `tinyexpr.rxbin`, with namespace `tinyexpr`,
and is not part of the SDK. The actual generator is `rxlang`; see the
[TinyExpr explanation](../../langtools/examples/tinyexpr/README.md).

## Level L ownership

The generic Level L SDK is `lib/rxfnsl/`, delivered as `rxfnsl.rxbin`. Tool
implementation, bootstrap and command code live in `langtools/`; clients of
`llfront` or `llgenerate` explicitly import/link `rxlanglib.rxbin`. Generic tool
helpers have their own `llrxastext`, `llbinmeta` and `llfileoutput` packages.
With `CREXX_BUILD_TARGET_IO=ON`, the separate research assembler image
`rxfnsl-rxas-assemble.rxbin` supplies `llrxasassemble` and the packed `llrxas`
command. Level B owns physical assembly; its private `rxllbincodec` provider
reuses the common compiled `rxbin` semantic graph and encoder. The existing
typed-reader/text-optimizer image and minimal RXAS catalogue retain their
separate closures. See the [RXAS service ownership](../../langtools/doc/rxas-design.md#assemble-physical-rxas-with-optimization-off).
Experimental C/G compiler packages belong to `research/level-l/compilers/` and
are not dependencies of the SDK or generator. See the
[SDK user guide](../../langtools/doc/user-guide.md) and
[research build/install instructions](../../research/level-l/compilers/README.md).

## 1. BIFs Implemented in cREXX (`lib/rxfnsb/rexx/`)

A significant portion of the Classic REXX Built-In Functions (such as `abs()`, `date()`, `length()`, `substr()`) are written entirely in cREXX. These are located in `lib/rxfnsb/rexx/`. 

This approach minimizes the VM footprint and demonstrates the capability of the cREXX compiler to handle system-level logic.

For repo-native Level B authoring patterns, argument signature examples, and
wayfinding to real `.crexx` examples, see `docs/ai-context/CREXX_LEVELB_AUTHORING.md`.

`lib/rxfnsb/rexx/fileio.crexx` exposes the sequential Level B text file BIFs
`linein`, `lineout`, `charin`, `charout`, and `lines`. These are UTF text
functions over `.string`: `linein` reads one line without its line terminator,
`lineout` writes text plus a newline, `charin` reads UTF-8 codepoints, and
`charout` writes text without adding a newline. They are not the binary byte
I/O surface. On `stdin`, `linein` returns as soon as the line terminator is
read; it does not probe for a following byte. A trailing line terminator at
physical EOF does not create a synthetic empty `linein` record; physical blank
lines are still preserved.
`lines(name)` returns `-1` when the named stream cannot be opened so callers can
distinguish missing/unreadable input from an empty file.

The same module exposes the deliberately small whole-file binary surface
`readbinary(path) -> .binary` and
`writebinary(path, data = .binary) -> .int`. `readbinary` accumulates exact
bytes in 32 KiB chunks; `writebinary` replaces the target and returns the byte
count. Both use binary file modes and the VM `freadb`/`fwriteb` path, so
embedded NUL and bytes that are not valid UTF-8 are preserved without newline
translation. I/O failure raises `NOTREADY`. These are whole-value operations,
not an incremental `rxio` stream abstraction, so callers remain responsible
for choosing files that sensibly fit in memory.

### Build And Debugging Rules

The Rexx BIF library build is a bootstrap build. `lib/rxfnsb/rexx/CMakeLists.txt`
compiles most Rexx BIF modules with `rxc -x --import-rxas`, which disables
certified compiler exits while building the library used by those exits. An
explicit `TRACE`, `PARSE`, `ADDRESS`, or other certified-exit statement added
directly to a BIF source file will fail with `#CERTIFIED_EXIT_DISABLED`.

Do not debug BIFs by adding `TRACE RESULTS` inside `lib/rxfnsb/rexx/abs.crexx`
or another library source file. Use one of these instead:

- a normal scratch program or functional test that imports `rxfnsb` and calls
  the BIF with compiler exits enabled;
- `TRACE UNSUPPRESS NAMESPACE rxfnsb` (or `rxfnsg`, `rxfnsl`, `rxfnsc`) when
  library frames should be visible despite the default system-namespace filter;
- `TRACE ASM` or `TRACE LLM` from the caller for lower-level metadata checks;
- `crexx -native --link-keep-source` or an unstripped `rxlink` image when
  debugging native/linked output, because stripped linked images drop
  `META_SOURCE_STEP` and `META_TRACE_EVENT`.

Useful focused checks for this area:

```sh
cmake --build cmake-build-debug --target testbifs
ctest --test-dir cmake-build-debug -R '^ts_.*_(noopt|opt)$' --output-on-failure
ctest --test-dir cmake-build-debug -R '^test_system$' --output-on-failure
ctest --test-dir cmake-build-debug \
  -R '^(trace_event_metadata|test_trace_|ts_trace_|rxlink_format_check|rxlink_rxdas_strip_smoke)' \
  --output-on-failure
```

The standard Level B array helpers live in `lib/rxfnsb/rexx` and are preferred
over the legacy `lib/plugins/arrays` RXPA plugin. Current array BIFs include
`arrayfind`, `arrayinsert`, `arraydelete`, `arraysort`, `arraycopy`,
`arraydrop`, `arrayhi`, `arraymove`, `arrayappend`, `arrayprepend`, `arraypop`,
`arrayshift`, `arrayget`,
`arrayset`, `arraycontains`, `arrayindexof`, `arrayreverse`, and `arrayjoin`.
The former diagnostic `arraydump` and `arrayformat` procedures are deployed as
the `arrayformatdemo` module under `examples/functions/array-formatting`; they
are demonstration support rather than Level B or Level G library contracts.
These `array*` helpers are currently the `.string[]` helper family, not generic
or numeric typed-array helpers. For `.object[]`, use the separate
`objectarray*` family below. For raw one-dimensional dynamic typed arrays,
including numeric arrays, Level B now has core `rxc` statement forms:
`append array with value`, `insert array with value at index`,
`remove array at index [for count]`, `remove array at first to last`, and
`clear array`. These are compiler syntax, not exits or public helper BIFs, and
lower directly to VM array attribute opcodes.
Object-shaped mutating helpers are exposed separately as `objectarrayinsert`,
`objectarraydelete`, `objectarrayappend`, `objectarrayprepend`, and
`objectarraydrop`, plus `objectarraymove` for block moves. Insertion, deletion,
movement, append, prepend, pop, shift, gap-growing set, and the object-array
insert/delete/append/prepend/drop/move helpers
use VM bulk attribute instructions so the logical array pointer list can be
shifted without a Rexx-level per-element copy loop. Mutating array BIFs must
declare the array with `arg expose`. To clear an existing array object through
the helper surface, use `arraydrop` for `.string[]` and `objectarraydrop` for
`.object[]`; `clear array` is the source-level raw dynamic-array clear
statement.

Container naming is intentionally split by shape:

- Arrays/lists are ordered, one-based, duplicate-preserving sequences using
  `array[0]` as the high water mark. Classic code should use the `array*` BIFs;
  OO code should expose the same semantics through `StringArrayList`/`StringLinkedList`
  methods such as `add`/`append`, `insert`, `remove`, `get`, `set`, `size`,
  `clear`, `contains`, and `indexOf`.
  The Release 1 Rexx-first iterator direction is explicit: `iterator()` returns
  an unsynchronized live iterator over the current collection, while
  `snapshotIterator()` returns an iterator over a factory-time snapshot.
- Maps/stems are keyed containers. Do not overload `array*` for keyed lookup;
  use `stem*` or `map*` BIF names and class methods such as `put`, `get`,
  `containsKey`, `remove`, `keys`, and `values`. The current pure-Rexx
  classlib map iterators are factory-time snapshots built from key/value
  arrays. Do not infer `StringArrayList.iterator()` live-reference semantics
  for maps.
- Sets are uniqueness containers. Use `add`, `contains`, `remove`, `size`,
  `clear`, and `toArray`/`fromArray` semantics consistently across classic and
  class-shaped APIs. The current pure-Rexx classlib set iterators are also
  snapshot iterators.

`lib/rxfnsb/rexx/stem.crexx` is the Level B keyed-container implementation.
Its public hash method retains the conventional Rexx-facing polynomial hash,
but factory/get/set/default-reset/size/key/value methods use the NR-15 native
stem instructions. The private D2-hybrid runtime layout keeps hash metadata in
the receiver binary and strings in ordinary VM values; callers must not inspect
or persist those bytes. The compiler may lower exact calls on a proved simple
concrete `rxfnsb.stem` receiver directly. Class attributes, computed receivers,
and other shapes keep normal call/copyback behavior unless their storage proof
is equally strong. Multi-tail source expressions retain canonical construction
where conversion, evaluation order, or TRACE observation has not proved the
two-segment form equivalent.

`lib/classlib/Concurrency.crexx` is the explicit Level B concurrency surface.
It ships in `classlib.rxbin` and implements the
pool, scope, task, target/work/context, completion, channel/request,
`ChannelValue`/codec, byte-endpoint, service-reference and transfer-buffer
interfaces. Local and isolated-process pool paths reach RXVM only through
authored `chanopen`, `chanstart`, `chanwait`, `chancancel` and `chanclose`
instructions; there is no RXPA task-start path or procedure-name-string
dispatch. Level G task procedures/methods, task expressions and `DO PARALLEL`
lower through these classes, including receiver-side `.taskwork` factories.
The syntax is gated by `OPTIONS LEVELG`; Level B programs may use the explicit
classes directly. Service `ask` and pool statistics deliberately signal
unsupported status `19`. `.taskcontext.endpoint()` reconstructs a worker-local
byte endpoint from a transferable type-4 provider reference and has a direct
public-contract test through the full toolchain and both VM variants.
Functional tests are in `lib/classlib/tests_functional/testConcurrency.crexx`;
`testTaskContextEndpoint.crexx` and imported task method/`.taskwork` tests
exercise `rxc`, `rxas`, `rxlink` and both VMs. The enduring architecture and
status boundary is
[`CREXX_CONCURRENCY.md`](CREXX_CONCURRENCY.md).

Level B classlib collection names carry their value contract because the
language does not yet have generics. Current public classlib containers and
iterator interfaces are therefore explicitly tagged:

- `String...` classes store string values, for example `StringIterator`,
  `StringIterable`, `StringArrayList`, `StringHashMap`, `StringTreeMap`,
  `StringStack`, and related iterator/set/list classes.
- `Object...` classes store object values where no key contract is involved,
  for example `ObjectIterator`, `ObjectIterable`, `ObjectArrayList`,
  `ObjectLinkedList`, and `ObjectStack`. Callers explicitly upcast concrete
  class instances with `as .object` when storing them.
- `StringObject...` map classes use string keys and object values, for example
  `StringObjectHashMap` and `StringObjectTreeMap`. They store keys in Rexx
  string arrays and values in Rexx object arrays.

The current public classlib collection surfaces are Rexx-only. `StringHashMap`,
`StringTreeMap`, `StringHashSet`, `StringTreeSet`, `StringLinkedList`, and the
string-key/object-value map variants no longer require the historical native
`treemap` or `llist` plugins. `StringTreeMap` is backed by an AVL node pool in
parallel arrays; `StringOldTreeMap` retains the previous array-backed map only
for comparative benchmarks. Temporary `StringTreeMapV2`/`V2A`/`V3`/`V4`
experiments were used to measure binary-memory and source-shape alternatives,
then removed because none improved on the production `StringTreeMap` overall.
String-key lookup uses strict equality so empty string keys and blank string
keys remain distinct.

The core `classlib.rxbin` CMake build gives each of its 53 members a private
work directory under `lib/classlib/members/`. External `library.rxbin` and
`rxcexits.rxbin` inputs are copied into a curated import root, and every `rxc`
invocation uses `--no-exe-import`. Internal providers have an explicit route:
`CLASS_DEPS_*` entries are private generated RXBIN inputs, while
`CLASS_SOURCE_DEPS_*` entries are copied into the member's dependency-keyed
source root. The split is required because some current class cycles and
interface signatures remain source/RXBIN-route-sensitive. A member sees only
its declared providers; an unrelated member that happens to finish first and
an older public `classlib.rxbin` are never candidates.

After all member actions complete, `rxlink` writes the core image under
`lib/classlib/linked/main/`. One publication action then replaces
`bin/classlib.rxbin` through a temporary-file-and-rename step. Member actions
do not delete or rewrite the public image or another member's output. Keep the
source and RXBIN dependency tables separate until permanent route-parity tests
prove that a single route is semantically interchangeable.

`Id`, `KeyDB`, and `Os` are intentionally kept out of the core
`classlib.rxbin` image so products such as RexxScript can use the class
library without pulling in unrelated native plugins. They are built and tested
as the opt-in `classlib_native.rxbin` adapter image and depend on the `id`,
`keyaccess`, and `system` plugins respectively. Build, test, and package
changes that expose these classes must include their native plugin runtime
modules. Do not rewrite these wrappers in Rexx merely to avoid native code;
classify or remove the underlying capability explicitly if it is not part of
the intended release surface.

The native adapter build uses the same ownership discipline as the core
classlib. `library.rxbin` and `rxcexits.rxbin` are staged in a curated base
import root, while every adapter receives a dependency-keyed private source and
plugin root. `Id` sees only `rxid.rxplugin`, `KeyDB` sees only
`rx_keyaccess.rxplugin`, and `Os` sees only `rxfs.rxplugin` and
`rxplatform.rxplugin`. Each member runs `rxc --no-exe-import` and `rxas` in its
own directory. `rxlink` writes the complete image under
`lib/classlib/linked/native/`, and one temporary-file-and-rename action
publishes `bin/classlib_native.rxbin`. Do not add a plugin to a broad shared
search directory; declare it against the adapter that imports it.

Bare collection names such as `Iterator`, `Iterable`, `ArrayList`, `HashMap`,
`TreeMap`, and `Stack` are intentionally left free for future Level G generic
or generic-like surfaces. Object-key maps and object sets are also deferred
until the language has a clear object equality/hash/ordering contract.

Imported Rexx BIF calls inline only when the imported artifact carries
`META_INLINE`. `rxlink` strips `META_INLINE` by default, so the standard-library
link explicitly uses `PRESERVE INLINE`. Release linked libraries also use
`STRIP SOURCE`, keeping inline bodies available to downstream optimisation while
dropping source-level debug metadata: `META_SOURCE_STEP` file/source-line
records and `META_TRACE_EVENT` semantic TRACE value records. Debug linked
libraries keep both inline bodies and source/TRACE metadata. Class-library hot
paths that rely on this should inspect generated `.rxas` when changing import
paths or link-strip policy.

RXAS review matters for performance-sensitive Level B classlib code. The
`StringTreeMap` AVL rewrite showed that an inlined private lookup helper still
left block-expression scaffolding in generated RXAS; writing `get()` and
`containsKey()` as direct loops cut Release lookup time for 2,500 entries from
about 200 ms to about 2.3 ms on the local arm64 development machine. Keep hot
lookup/update loops direct unless RXAS inspection proves the helper shape is
equivalent.

The binary-backed treemap trials showed that packed metadata can be expressed
cleanly with `.binary` and direct binary-memory lowering. Source-shape caching
helps both the array/register and binary versions; a packed `.u32`/`.u8` binary
layout improves the binary variant versus the first 64-bit-field cut. The
current optimized `.int[]` AVL metadata remains the best overall shape for this
workload. The measurements are retained in
[`docs/planning/beta-3/notes/string-avl-treemap-trial.md`](https://github.com/adesutherland/CREXX/blob/108257c3d5ecfed961471fc79fa4c955dfd4eb7c/docs/planning/beta-3/notes/string-avl-treemap-trial.md) as evidence for
binary-surface ergonomics and missing intrinsics, not as live classlib APIs.

The focused `binary_fastpath_compare` benchmark isolates scalar binary-memory
instructions from collection algorithms. In Release builds, direct `.u8`,
`.u32`, and `.int` binary reads/writes are substantially faster than indexed
`.int[]` attribute-array access. A VM fast-path change keeps strict bounds
checks and canonical little-endian semantics, but replaces byte-by-byte
fixed-width load/store loops with `memcpy`-based 1/2/4/8-byte helpers plus
byte-swap only on known big-endian hosts. A temporary unsafe no-upper-bound
experiment showed only modest gains, so Release 1 should keep strict checked
binary access. See
[`docs/planning/beta-3/notes/binary-fastpath-research.md`](https://github.com/adesutherland/CREXX/blob/108257c3d5ecfed961471fc79fa4c955dfd4eb7c/docs/planning/beta-3/notes/binary-fastpath-research.md) for timings and user
guidance.

`lib/plugins/arrays` is deprecated and retained only as a legacy plugin smoke
test. New Level B code should import `rxfnsb` and use the standard BIFs.

### Anatomy of a cREXX BIF
Functions written in cREXX follow standard language rules, utilizing namespaces and type enforcement:

```rexx
/* lib/rxfnsb/rexx/abs.crexx */
options levelb

namespace rxfnsb expose abs

abs: procedure = .string
  arg number = .string
  if left(number, 1) = '-' then number = substr(number, 2)
  return number
```

**Key Features:**

1. **Namespaces:** Functions must declare `namespace rxfnsb expose <function_name>` so they correctly bind into the Standard Library space that user scripts import.

2. **Inline Assembly (`assembler`)**: When low-level access is required (such as fetching the current system time in `date.crexx`), cREXX BIFs can drop down into inline bytecode using the `assembler` keyword.

3. **Compilation:** These `.crexx` files are compiled into `.rxbin` bytecodes during the build process and are packaged or shipped exactly like user-compiled binaries.

4. **Explicit Late Load:** `loadmodule(path) -> .int` wraps the VM's
   `METALOADMODULE` instruction. Use it when Rexx code deliberately loads a
   `.rxbin` or `.rxplugin` provider before calling imports supplied by that
   file. The VM relinks immediately after a successful load.

5. **ADDRESS Public Helpers:** `addressenv(name) -> .addressenvironment`
   returns the cached environment object, including `environment_name()` and
   `environment_id()` for the traditional `SYSTEM`/`PATH` environments and for
   Rexx/native providers. `addresscall(env, name, ...) -> .string` wraps the
   lower-level `_address_function(env, name, args[])` request object path.
   `_address_call(...)` and `_address_call_response(...)` remain internal
   compatibility spellings for code that needs the raw response object.

## 2. RXPA (cREXX Plugin Architecture)

For functions requiring native performance or access to C-level system libraries (like cryptography or sockets), `crexx` provides the RXPA framework. This macro-driven C API (defined in `rxpa/crexxpa.h` and `rxpa/rxpa.h`) allows developers to write REXX-callable functions without interacting directly with the VM's internal `stack_frame` or `value` structures.

Plugins can be compiled in two ways:

1. **Dynamic Plugins (`.rxplugin`)**: Recommended for user extensions. The
   compiler discovers declarations on binary import roots. At runtime an
   explicitly loaded legacy plugin still uses module search paths, while a
   compiled native dependency is resolved declaratively through a trusted
   `<provider-id>.rxplugin` artifact.

2. **Static Plugins**: Built directly into the `crexx` binaries. These are typically reserved for core Standard Libraries to guarantee they are always available.

### RXPA concurrency contract

An unmodified RXPA plugin remains valid in a multi-VM process. The host treats
it as a **legacy process-shared plugin**. While the process has only one VM that
has loaded a legacy plugin, its procedures use a direct legacy adapter that
records callback entry and exit on the current thread. Loading a legacy plugin
into a second VM starts one cold, sticky transition: the host waits for existing
direct legacy execution to leave its VM execution boundary, rebinds every live legacy procedure to one
process-wide recursive compatibility lock, and publishes the new load only
after rebinding. A VM that loads only process-reentrant plugins does not trigger
the transition. Once concurrent legacy mode has been entered, later legacy
loads remain locked for the rest of the process lifetime.

This is conservative because the existing initializer ABI has no way to prove
that the plugin's C statics, its dependencies, or its error paths tolerate
concurrent entry. Recursive locking allows a legacy plugin to make a nested
call that reaches another legacy RXPA procedure without deadlocking. The cold
transition can wait for a long-running legacy-capable VM invocation to return
or reach the attached-worker startup boundary; plugin load must not assume
that publication is instantaneous.

Attached-worker startup temporarily parks every active VM on the calling
thread, including nested VM execution, so a child can finish the transition
while the parent waits. Startup from inside a live legacy callback or protected
initializer/payload callback fails with the existing worker-start/channel
provider-failure result: shared C state cannot safely be parked mid-callback.
All success and failure paths restore the parent's execution state. This does
not change the procedure ABI or the separate process-reentrant/session-affine
dispatch paths. See the [interpreter protocol](RXVM_INTERPRETER.md) and
[S3-D01 repair record](../planning/native-inference-worker-transition-proposal.md).

An audited plugin that is safe for concurrent entry can opt in by adding one
file-scope declaration after including `crexxpa.h`:

```c
#include "crexxpa.h"

RXPA_PLUGIN_PROCESS_REENTRANT
```

The declaration is plugin-wide and must appear exactly once in a dynamic
plugin. It exports an optional versioned manifest; it does not change
`_initfuncs(rxpa_initctxptr)`, `rxpa_libfunc`, `ADDPROC`, the language-level
option string, RXAS, or RXBIN. Older hosts ignore the extra symbol. New hosts
treat an absent, malformed, unsupported, or unknown manifest as legacy mode.
Static plugins use the same source declaration and are associated with their
rebuild-together `PLUGIN_ID`.

`PROCESS_REENTRANT` means that all procedures published by that plugin may be
entered concurrently and still have defined behavior. It does **not** mean
side-effect-free. Synchronized logging or I/O, atomics, and calls into
documented thread-safe services are fine. Before adding the macro, audit:

- every writable file-scope/static variable;
- lazy initialization, caches, random-number state, locale and error buffers;
- all libraries and OS APIs called by every published procedure;
- cleanup and failure paths, including calls made during nested execution; and
- any assumption that one call completes before the next starts.

A function that uses only stack locals, immutable tables and RXPA helpers is a
typical candidate. A plugin that increments an ordinary static counter, reuses
one static work buffer, changes process locale, or relies on an undocumented
non-thread-safe library is not; leave it unmarked or add its own synchronization
first. Plugin maintainers should make the assertion wherever this audit passes:
the binding then remains permanently direct, regardless of how many other VMs
or OS threads the process starts.

The P1 capability applies to procedure calls. Native-payload `copy` and
`finalize` callbacks remain on the recursive compatibility lane because they
can run outside the originating procedure and need a separate lifetime claim.

Plugins with mixed policy can instead export the V2 procedure query:

```c
static uint32_t procedure_capabilities(const char *name) {
    if (strcmp(name, "example.stateless") == 0) {
        return RXPA_PROCEDURE_CAP_PROCESS_REENTRANT;
    }
    return 0u; /* conservative legacy lane */
}

RXPA_PLUGIN_PROCEDURE_CAPABILITIES(procedure_capabilities)
```

The query runs while the plugin is loaded and returns exactly one of `0`,
`RXPA_PROCEDURE_CAP_PROCESS_REENTRANT`, or
`RXPA_PROCEDURE_CAP_SESSION_AFFINE`. Unknown bits, both known bits together,
or a session-affine result without a complete session hook set fail closed to
legacy behavior. The host stores the selected invoker in the procedure at load;
ordinary calls do not repeat the query or branch on the capability.

A plugin whose mutable native resources belong to one VM uses
`RXPA_PLUGIN_SESSION_AWARE(create, destroy, enter, leave, query)`. The host
creates one session per VM/plugin load, rejects the load if creation fails,
enters that session around each session-affine procedure call, and destroys it
after VM values/modules are released but before the plugin DSO closes. `enter`
must store the previous thread-local session in its output cookie and `leave`
must restore it, so nested native calls are safe. Session callbacks themselves
must not retain VM-owned `value *` or register handles after the call.

The optional V2 symbol does not change `_initfuncs`, `rxpa_libfunc`, `ADDPROC`,
RXAS, or RXBIN. Older hosts ignore it and call the unchanged procedures as a
legacy plugin. A session-aware plugin that promises old-host compatibility must
therefore provide its own process-default session when no V2 `enter` callback
has selected a per-VM session; ODBC is the reference implementation.

Current bundled classification is deliberately conservative:

| Classification | Bundled examples | Rule |
| --- | --- | --- |
| Plugin-wide process-reentrant | `cipher`, `rx_hash`, `rxfloat`, `rxid`, `rxplatform`, `stack`, `strings`, `getpi` | Audited/repaired and marked with `RXPA_PLUGIN_PROCESS_REENTRANT`. `rxfloat` also publishes direct `rxmath` scalar compatibility names; the historical `inlinec`, statistics, hash and UUID mixture and the broad `system` provider are removed. |
| Mixed V2 procedures | `rxstats`, `rxfs`, `rxvector` | `rxfs` filesystem functions are process-reentrant; native fileguard factories/methods are VM-session-affine. Scalar statistics and immutable `linearfit` accessors remain process-reentrant. The C `linearfit` factory and regression result publication use the owning VM's checked type service through session-affine calls. The four original `rxvector` packed procedures are process-reentrant; its immutable `vectorindex` factory, import procedures and methods use VM-session host services. |
| Per-VM session | `odbc`, private `rxcstream` | Classic transport handles and methods are session-affine with native finalization; database procedures are session-affine; `odbc.show_message` is process-reentrant; old hosts use the plugin's default session. |
| Unqualified | All other bundled plugins | Remain legacy and serialized until their complete state, dependencies, failure paths and teardown have been audited. |

ODBC testing has two layers. The test-only mock driver is always built when
`BUILD_TESTING` is enabled and deterministically covers failure injection,
retained parameter pointers, concurrent per-VM sessions, teardown and the
old-host default session. When `ENABLE_ODBC=ON` and a `sqlite3odbc` library is
discoverable, CMake also generates a private SQLite `:memory:` DSN and adds
`odbc_sqlite_prepared_rxbvm` and `odbc_sqlite_prepared_rxtvm`. Those tests load
the real unixODBC plugin/driver and cover prepared binds, independent active
statements, reset/re-execute, fetch, transactions, metadata and diagnostics.
Set the `CREXX_SQLITE_ODBC_DRIVER` CMake cache path explicitly when the driver
is installed outside the standard Unix, `/usr/local`, or Homebrew locations.

## 3. Writing a Native Function

A native C function meant to be exposed to REXX is defined using the `PROCEDURE` macro. 

### Argument Access and Returns

The VM passes arguments as opaque handles mapped to internal VM registers. The RXPA headers provide macros to extract native C types from these registers and to write results back:

- `NUM_ARGS`: The count of arguments passed from REXX.

- `ARG(n)`: Retrieves the opaque handle for the *n*th argument.

- Complete UTF-8 text (including U+0000): session plugins may use
  `RXPA_PLUGIN_SESSION_WITH_HOST(old_create, destroy, enter, leave, capabilities,
  create_with_host)`. Check `rxpa_host_has_string_view(host)` before retaining the
  immutable callback in the session. `host->string_view(value, &data, &bytes)`
  returns zero and a borrowed read-only view on success; it allocates/copies
  nothing and makes no NUL-termination promise. Its lifetime ends at value
  mutation/reentrant mutation or native-call return. Copy any retained input into
  provider-owned bounded storage. The V2 manifest tail is size checked on dynamic
  and static paths; the unversioned initializer and old factories are unchanged.
  A service-requiring plugin must return NULL from its old factory and reject
  calls without a session on pre-V2 hosts, rather than silently using GETSTRING.
- Complete UTF-8 output: `SETSTRINGLENGTH(host, value, data, byte_length)` is the
  checked, optional `string_set` host service. It copies into VM-owned storage,
  accepts embedded U+0000 and requires no terminator or padding. Length counts
  bytes; the VM validates UTF-8 and maintains codepoint counts. NULL data is
  valid only at length zero. Invalid/oversized text or an unavailable service
  returns -1 without modifying the destination. A borrowed destination view is
  also safe as input. Use `rxpa_host_has_string_set` to negotiate the complete
  sized tail; require it for operations that publish arbitrary complete text.
  Borrowed views remain counted, without a terminator guarantee. The legacy
  C-string getter provides one trailing NUL; extra NUL padding would not make
  C-string consumers preserve embedded U+0000.
- `GETINT()`, `GETFLOAT()`, `GETSTRING()`: Extracts the native C value from a register handle.

- `SETINT()`, `SETFLOAT()`, `SETSTRING()`: Writes a native C value into a target register.

  `SETSTRING()` copies the supplied NUL-terminated bytes into VM-owned value
  storage. The plugin retains ownership of the source buffer and must release
  it after `SETSTRING()` when that buffer was allocated by the plugin.

- `SETNATIVEPAYLOAD()` / `GETNATIVEPAYLOAD()`: Attach or read binary payload
  storage. This is the RXPA path for ordinary `.binary` arguments and results,
  as used by `rxhash.sha256()`. Object-shaped native payloads additionally
  require a clear copy/finalizer contract; Rexx code never sees a C pointer.

- `ISINITIALIZED()`: Non-raising test of the language-level typed-object
  initialization flag. Payload-consuming functions use this before treating a
  zero-length object payload as an initialized empty value. RXPA does not reject
  bare typed objects automatically because ordinary procedures may legitimately
  accept one in order to inspect its initialization state.

- `RETURN`: The specific target register designated for the function's return value.

Procedure arguments and `RETURN` are borrowed opaque value handles. `ARG(0)`
is the first actual argument, or the receiver for a method; it is distinct from
`RETURN`. Supported setters mutate the pointed-to value. Replacing entries in
the C argument array is not a supported way to rebind the caller's register
coordinates. Supported nested calls restore the outer VM context before native
execution resumes. The fixed `call1` through `call4` bytecode forms do not invoke
native targets; ordinary counted calls retain the native-provider path.

### Error Handling

Errors are thrown using the `RETURNSIGNAL` macro, which halts execution and raises a specific `RXSIGNAL_*` exception within the VM. Successful execution must conclude with `RESETSIGNAL`.

### Example Native Function

```c
#include "crexxpa.h"

// Example: Add two integers together
PROCEDURE(add_integers)
{
    int result;

    // 1. Validate argument count
    if (NUM_ARGS != 2) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS, "2 arguments expected")
    }

    // 2. Extract values and perform logic
    result = GETINT(ARG(0)) + GETINT(ARG(1));

    // 3. Set the return value
    SETINT(RETURN, result);

    // 4. Clear the signal state and exit
    RESETSIGNAL
}
```

## 4. Registering Functions with the VM

Once the C functions are written, they must be registered so the REXX compiler (`rxc`) and interpreter (`rxvm`) can map REXX namespace calls to the native C function pointers. 

This is accomplished using the `LOADFUNCS` mapping block, which binds the C function pointer to a REXX namespace, declares its return type, and defines its expected argument signature.

```c
// Publish functions to the cREXX compiler and VM
LOADFUNCS
//       C Function       REXX Namespace & Name      Opt  Return Type   Argument Signature
ADDPROC( add_integers,    "rxexample.add_integers",  "b", ".int",       "i1 = .int, i2 = .int" );
ADDPROC( string_concat,   "rxstr.string_concat",     "b", ".string",    "s1 = .string, s2 = .string" );
ENDLOADFUNCS
```

### Registration Breakdown:

1. **C Function**: The literal name of the C function defined by `PROCEDURE(...)`.

2. **REXX Namespace & Name**: How the function will be called from REXX code (e.g., `import rxexample; x = add_integers(1, 2)`).

3. **Option**: The target cREXX language level (`"b"` for Level B, `"c"` for Level C).

4. **Return Type**: A string literal dictating the exact cREXX type returned (`".int"`, `".string"`, `".void"`).

5. **Arguments**: The exact type signature expected by the compiler. It supports standard types, array syntax (`.int[]`), and reference passing (`expose`). 

During compilation, `rxc` parses this block to strictly enforce type safety when
the REXX code invokes the native plugin. It also retains the manifest's stable
provider ID and emits `.provider` metadata for used native declarations. During
execution, `rxvm` resolves that ID to an already linked static provider or a
trusted `<provider-id>.rxplugin`, verifies the binary's provider identity and
signature, and only then links the callable into the execution space. No Rexx
wrapper is required.

For a provider with both delivery forms, use the build helper after declaring
the targets:

```cmake
add_dynamic_plugin_target(_example example.c)
add_static_plugin_target(_example example.c)
add_rxpa_provider_package(_example)
```

It publishes `bin/providers/rx_example.rxplugin`, the canonical native archive
`rx_example.a` (or `rx_example.lib`), and the compatibility archive
`rx_example_static.a` (or `.lib`). `crexx -native` reads the same RXBIN
requirements via `rxlink -p`, prefers the canonical archive, falls back to the
compatibility name, and retains its static registration automatically. Tests
and application-local package builds may pass
`OUTPUT_DIRECTORY`; omitting it deliberately selects the standard
build/install provider directory.

A deliberate alternate implementation, such as a mock provider, may retain a
distinct CMake target while publishing the same stable manifest identity:

```cmake
add_dynamic_plugin_target(_example_mock PROVIDER_ID rx_example mock.c)
```

Its delivered artifact must still use the canonical `rx_example.rxplugin`
stem. `PROVIDER_ID` is not an aliasing mechanism: the runtime requires the
requested artifact stem and embedded manifest identity to agree.

### Standard `rx_hash` provider

`rx_hash` is a B+G standard/default provider, not compiler or VM core. It is
built and installed in dynamic and static forms and publishes one-shot,
incremental, hexadecimal, and bounded-memory file SHA-256 plus four named
32-bit hash/checksum procedures:

```rexx
import rxhash

digest = rxhash..sha256(data)
hex_digest = rxhash..sha256hex(data)
state = rxhash..sha256init()
state = rxhash..sha256update(state, data)
stream_digest = rxhash..sha256final(state)
file_digest = rxhash..sha256file(path)
table_hash = rxhash..djb2(data)
seeded_hash = rxhash..murmur3(data, seed)
fnv_hash = rxhash..fnv1a(data)
checksum = rxhash..crc32(data)
```

The exact SHA-256 family is `sha256(data = .binary) = .binary`,
`sha256hex(data = .binary) = .string`, `sha256init() = .binary`,
`sha256update(state = .binary, data = .binary) = .binary`,
`sha256final(state = .binary) = .binary`,
`sha256finalhex(state = .binary) = .string`,
`sha256file(path = .string) = .binary`, and
`sha256filehex(path = .string) = .string`, all in namespace `rxhash`. Raw
results are exactly 32 bytes and direct hex results are exactly 64 canonical
lowercase characters. Embedded zero and invalid UTF-8 bytes are data.

Incremental state is a 152-byte versioned, big-endian, pointer-free binary
value containing a canonical header, byte count, chaining words, pending-byte
prefix/zero padding, and an integrity digest. Updates and finalization decode a
validated copy; updates return a new state and finalization is repeatable.
Malformed states raise `INVALID_ARGUMENTS`. File calls use the same engine with
fixed 32 KiB binary reads; open/read/close failures raise `NOTREADY`, while
filesystem selection, cancellation, and application size ceilings remain
caller policy. See the maintained
[rxhash reference](../books/crexx_library_reference/rxhash.md) for the exact
layout, signal categories, and examples.

`djb2`, `fnv1a`, and `crc32` accept one `.binary`; `murmur3` also accepts an
`.int` seed. Each returns the algorithm's unsigned 32-bit bit pattern
represented in `.int`. Inputs are not mutated. No historical `rxmath` aliases
are retained.

`rxc` records provider ID `rx_hash` in RXBIN metadata for a retained call.
`rxvm` and `rxbvm` then find the trusted `rx_hash.rxplugin` automatically,
while `crexx -native` selects `rx_hash.a` (or `.lib`) and retains its
registration anchor. No Rexx declaration wrapper or explicit runtime provider
argument is required in a standard build or installation.

### RCC-5D through RCC-5F providers

The remaining RCC-5 providers use the same declarative dynamic/static
delivery route:

| Provider ID | Public namespace and procedures | Contract note |
|---|---|---|
| `rxstats` | `rxstats.mean`, `stddev`, `covariance`, `correlation`, `regression` | Level G statistics over borrowed read-only `.packedfloat` payloads. Compensated shifted-origin accumulation plus a compensated second pass protects ill-conditioned central moments; regression returns immutable `.linearfit`. Boxed arrays, `.packedint`, and raw `.binary` are not production overloads. |
| `rxvector` | `rxvector.decodef32le`, `encodef32le`, `cosine`, `topkcosine`; `.vectorindex`, `openindex`, `decodeindex` | Level G exact vector computation. The original borrowed packed-payload procedures remain stateless and process-reentrant. The session-affine immutable float32 owner adds RXVIDX/1 binary import/export, exact search and independent copy/close lifetime, with no USearch/C++ dependency. ANN remains separate. See the [rxvector reference](../books/crexx_library_reference/rxvector.md). |
| `rxid` | `rxid.uuid4`, `uuid7`, `ulid`, `nanoid`, `snowflake`, `base58` | Bundled optional Level G identifier strings, callable from B when installed; random forms use platform cryptographic randomness and generation failures signal. |
| `rxfs` | `rxfs.cwd`, `loadpath`, `chdir`, `isdir`, `mkdir`, `rmdir`, `delete`, `rename`, `isfile`, `listdir`, `append`, `pathkind`, `abspath`, `copy`, `hardlink`, `move`; `.fileguard` | Narrow filesystem operations plus non-overwriting publication primitives and owning locks/leases. Return/status contracts are documented in the library reference. |
| `rxplatform` | `rxplatform.uptime`, `user`, `host`, `osname`, `sleep` | Bundled optional Level G host/platform information and millisecond sleep, callable from B when installed. Clipboard, beep, process-global and developer functions from the old draft `system` surface were retired. |
| `rxunicode` | `version`; four normalization transforms and predicates; `toUppercase`, `toLowercase`; full/simple/Turkic folding; typed `encode`, `decode`, and codec predicates; grapheme count, substring, position, reverse, and `.graphemes` | Shared Level B Unicode 17.0.0 procedures over `.string` plus explicit `.binary` codec boundaries; G retains collections/iterators. The core and G aggregate expose the same procedural bodies over private B executors and immutable tables; select one provider per image. See the [Unicode library reference](../books/crexx_library_reference/unicode.md) and [implementation context](CREXX_UNICODE.md). |

The source CMake target for `rxplatform` is named `_platform` to avoid a target
collision, but `PROVIDER_ID rxplatform` makes its manifest, artifact stem,
RXBIN dependency, runtime lookup, and native archive identity consistently
`rxplatform`.

### `rxllama` native inference lifecycle

The optional `ENABLE_LLAMA` build adds the session-aware llama.rexx / `rxllama`
provider. `import llama` exposes typed configuration, runtime, model, embedding
and generation sessions/requests, owned results/chunks and diagnostics directly
implemented in C RXPA.
Load and prepare once, then process repeated inputs or batches using private
contexts over shared compatible model weights. CPU/GPU discovery, inspection
and cleanup remain explicit. Generation uses bounded prefill/decode units,
ordered incremental complete UTF-8, token deltas and explicit finish reasons.
Use the negotiated counted output service, not a C-string or Rexx conversion
facade. See `generation_toolchain.py` and `generation_package_consumer.py` for
explicit generation checks; do not register their nested aggregates before
STEP-06 establishes Debug/sanitizer scheduling.
Use [the installed provider guide](../../lib/plugins/llama/README.md),
[installation](../../lib/plugins/llama/installation.md),
[model provisioning](../../lib/plugins/llama/models.md),
[operating reference](../../lib/plugins/llama/reference.md) and
[example walkthrough](../../lib/plugins/llama/examples/README.md) as the current
human/agent contract. The [qualification page](../../lib/plugins/llama/qualification.md)
distinguishes trained-model CPU/Metal evidence, multi-platform fixture/package
checks and remaining real-device/model acceptance. SAN-009 is closed in the
sanitizer worklist; its old STEP-06 handoff is historical. The
[historical STEP-07 ledger](https://github.com/adesutherland/CREXX/blob/70e8c300f94c2c8e9698d5789491a8e8f80f3746/docs/qa/native-inference-step07/README.md) retains documentation
coverage and [STEP-05](../planning/native-inference-step-05.md) retains the local
generation evidence. Preserve those evidence boundaries at takeover.
Do not interpret the historical STEP-01 Rexx-facade proposal as authority to add
wrappers. Do not silently re-pin models to close the recorded conversion
provenance gap. CPU/Metal proof does not qualify Windows/Linux/CUDA/Vulkan.
The common [LLM API](../../lib/plugins/llama/common.md) now selects all five
drivers through `.llm.open(.llmconfig(driver,model))`. Core-only applications do
not import llama: the internal `.llmnative` factory is late-loaded from a trusted
explicit provider path or beside the executable. Missing/incompatible providers
raise catchable NOTREADY with stable provider_unavailable/provider_incompatible
message categories. The same native bridge supplies separate `.embedding` results.
General `generation`/`embedding` profiles validate model geometry and explicit
preprocessing, with dynamic dimensions and conservative model-dependent admission.
Native common setup needs only `.llmconfig("llama", path)` for model selection.
The optional `sha256` pins expected bytes; omitted/empty computes identity during
opening before the existing shared-weight lookup, with one synchronous file read.
Explicit hashes retain background verification; tensor loading stays asynchronous.
The direct `runtime.model` API accepts an empty hash for the same behavior.
The two BGE/Smol presets retain their original strict hashes and behavior.
Keep the fixed `.llmchunk` RXPA attribute layout and fully qualified factory/type
signatures synchronized with `common_driver.h`. `[*]` is the native unbounded
array descriptor. The common adapter must reuse existing checked owners and
registries; do not add a parallel model registry or Rexx native owner facade.
[LLM-API-01](../planning/llm-provider-interface.md) records acceptance and evidence.

The candidate binary-delivery work is tracked by numbered CI-OUT/CI-AC/CI
steps in [the pipeline plan](../planning/native-inference-ci.md). Ordinary source
builds default to `ENABLE_LLAMA=OFF`; explicit opt-in includes CPU, defaults to
Metal on Apple, and leaves CUDA/Vulkan as separate SDK-dependent choices. The
approved release design first builds four llama-free core archives, then builds
only the optional provider/dependency/helper targets and tests them against
those exact core artifacts. Windows has one MSVC/`rxbvm` base for Vulkan or CUDA.
Core inventory permits the owned `examples/llm/ollama_generate.crexx` HTTP-service
source example; its name does not imply a native llama dependency. The exception
applies only to that regular source file at that exact path. Native llama
payloads, similarly named binaries and GGUF models remain rejected, with the
offending package-relative path in the diagnostic.
CI-D03 makes Vulkan the general Windows/Linux download and CUDA an optional
separate download that remains mandatory to build/package/smoke for every full
release build, including beta. Otherwise CUDA runs only on explicit manual
GitHub Actions requests; ordinary pushes, PRs and development snapshots must
not automatically select it, even for relevant input changes. Smoke means
bounded checks inside that selected CUDA build, not a separate routine trigger.
Valid compiler-cache reuse is allowed. CI-06 implements the cadence and both
asset collectors; manual dispatch defaults to `base` and requires explicit
`all`/CUDA selection for CUDA. Do not interpret optional installation
or a skipped routine lane as permission to omit full-release CUDA qualification.
ARM Mac ships CPU/Metal; Intel Mac ships CPU only (`CREXX_LLAMA_METAL=OFF`).
CI-D02 explicitly excludes Intel Metal from this delivery after repeated
compiler-service startup stalls. Do not restore that backend or claim its
failure repaired from a successful CPU package check. Source defaults still
enable Metal on Apple; Intel builders must explicitly disable it.
A fifth Windows/MinGW core-only gate checks both VM variants, retains QA
evidence without binaries, and must pass before plugin jobs. Core jobs own
core QA; backend jobs own llama-specific QA. Core sanitizer jobs
use `ENABLE_LLAMA=OFF` and never compile CUDA. Adapter sanitizer checks concern
first-party code and may link an uninstrumented upstream engine. The separate
core/plugin delivery is still under qualification; do not claim it released.
CI-D04 adds separate optional Mac/Windows plugin installers which must locate
and verify a matching installed core before copying plugin-owned files. Track
INST-AC-01–05 in the pipeline plan; native Mac lifecycle evidence exists for
ARM and Intel. Later retained candidate checks also cover signed/notarized Mac
installers, fresh-host offline Gatekeeper and signed Windows lifecycle; use the
[historical pipeline evidence ledger](https://github.com/adesutherland/CREXX/blob/70e8c300f94c2c8e9698d5789491a8e8f80f3746/docs/qa/native-inference-ci/README.md) for exact inputs
and results rather than treating an older pending note as current. Staple the Mac package
ticket; do not disable quarantine/Gatekeeper or promise no Apple network access.
Windows coexistence is approved: both variants are stored separately with one
explicitly active. Either installer supplies the shared `crexx-llama` native
executable written in cREXX, using `rxjson`, `rxhash` and the expanded standard
`rxfs`. The PowerShell manager is removed. `status`/`use vulkan`/`use cuda`
do not load inference, invoke a shell, compile source or use a first-run cache.
Keep the command while either variant remains installed. Portable ZIP paths
still collide and cannot simply be overlaid. INST-04 has actual Windows native
installer proof from run `35119980116` at `182516b4a`, covering both backends,
switching, reinstall and removal. That is the earlier unsigned functional
lifecycle baseline. Later candidate signing/offline checks are recorded in the
ledger; full release and later snapshot publication remain separate claims.
The small generated-fixture smoke does not relax the public model
hash/profile gate or replace retained BGE/Smol qualification. Keep helpers and
fixture weights outside the user payload. Rehash declared provider manifests
only after a trusted staging/signing step has verified signatures, before
final-payload smoke; runtime consumers must still reject changed hashes.

`add_rxpa_provider_package` accepts optional `LINK_TARGETS`, `LINK_FILES`, `RUNTIME_TARGETS`,
`BACKEND_TARGETS`, `RUNTIME_FILES`, `RUNTIME_SEARCH_DIRECTORIES` and `ENGINE_ID`.
Search directories locate redistributable SDK dependencies at build time only;
they are not runtime search overrides or user manifest paths. Its runtime-package target
writes relative, hashed `.native.json` and `.runtime.json` files. The native
driver invokes `crexx-provider-package` only for selected providers carrying
metadata; the helper validates dependencies before copying or emitting linker
arguments. Native project caching also revalidates the selected package bytes.
Providers without this metadata retain the established archive-only delivery.
The generic `crexx-provider-package` executable is owned by core RXPA and is a
dependency of the driver/product even with `ENABLE_LLAMA=OFF`. It reuses the
unchanged shared manifest validator/copier and a local, pinned MIT-licensed
nlohmann header; core builds do not fetch or build inference to supply it.
`LINK_FILES` supplies concrete import/archive paths, including generator
expressions, when an INTERFACE SDK target such as PkgConfig::GTK3 has no
`TARGET_LINKER_FILE`. Declared runtime `.rxplugin` modules are scanned like
shared libraries for dependent DLLs/dylibs/so files. Explicit product selections
must depend on the provider's static target and its `_runtime_package` target;
the latter's `ALL` membership alone does not put it into `stage-product`.
When a partially staged runtime closure resolves the same published library
through package and SDK paths, the writer accepts only identical SHA-256 bytes
and stages the full discovered closure. Different bytes under the same name or
an unresolved dependency fail packaging; one published runtime identity remains.

### `rxsqlite` typed database provider

`rxsqlite` is a standard session-aware RXPA provider rather than an incubator
or demo. It owns opaque database/statement native payloads, gives every VM its
own handle registry and diagnostic state, and marks its procedures
`SESSION_AFFINE`. Copied payloads retain their resource; explicit close,
finalization, stale/wrong-kind/cross-session rejection and session teardown are
all provider-owned.

The provider preserves SQLite NULL, signed 64-bit integer, real, UTF-8 text and
exact binary blob types. Its public surface covers prepared statements and
metadata, modes, busy timeout, WAL checkpoint, bounded online backup and
integrity checking, changes/row identity, and primary plus extended errors.
The separate `rxsqlite_address.rxbin` Level G module implements SQL commands
and named host bindings only through that typed API.

The source-controlled SQLite 3.53.2 amalgamation is compiled with
`SQLITE_THREADSAFE=1`, `SQLITE_ENABLE_FTS5=1`, FULLMUTEX connections and the
documented extension/security policy. It is embedded in
`rxsqlite.rxplugin` and the canonical `providers/rxsqlite` static archive, so
installed native packaging requires no downstream SQLite SDK or extra link
metadata. See the maintained [rxsqlite
reference](../books/crexx_library_reference/rxsqlite.md).

### Level G packed numeric owners

The `rxfnsg` Rexx library publishes `.packedfloat` and `.packedint` as the
comfortable Release 1 Level G owners of the Level B host-native packed numeric
surface:

```rexx
import rxfnsg

values = .packedfloat(3)
call values.set(2, 100.0)
say values.get(2)

indexes = .packedint(16)
call indexes.fill(-1)
```

Both classes provide `*(size)`, `fromBinary(data)`, `size()`, `get(index)`,
`set(index, value)`, `resize(size)`, `fill(value)`, and `binary()`. Counts and
indexes are item-based and zero-based. Construction and growth zero-fill;
`fromBinary` is an explicit inbound copy boundary. `binary()` returns a weak
mutable `reference .binary`: `dereference` creates a scoped live alias without
copying, while `snapshot` is the explicit outbound copy boundary. The packed
owner must outlive the reference.

The owned storage is the class object's `register.0.binary` component rather
than a separate Rexx binary attribute. Native providers may therefore receive
a declared `.packedfloat` or `.packedint` argument and consume its payload
directly; the caller does not invoke `binary()` and no intermediate Rexx byte
copy is required. The payload remains host-local and must use the raw encoded
binary route for files, persistence, wire formats, or incompatible hosts.

RXPA's `ISINITIALIZED(value)` helper lets such a provider preserve the ordinary
typed-object `OBJECT_NOT_INITIALIZED` boundary before borrowing the payload.
`ISINITIALIZED` and the later `CALLMETHOD` callback helper are appended to
`rxpa_initctx`, so earlier field offsets remain stable, but the initializer
context has no negotiated size. These pre-release extensions are therefore a
rebuild-together boundary: do not mix a plugin compiled against the current
`crexxpa.h` with an older host binary. The compiler scan stub and both dynamic
and static VM initializer contexts must populate every appended helper.

The classes deliberately wrap the existing `<packed..float>` and
`<packed..int>` Level B instructions. They do not change ordinary `.float[]`
or `.int[]` arrays and do not yet provide `x[index]` syntax; both are
post-release language work.

## 5. Declaring Native Classes and Interfaces

RXPA can also publish class/interface contract metadata to the compiler and VM.
Use this when a native or hybrid provider needs to expose the same class-shaped
contract that Rexx source would normally declare. The following snippet declares
an interface only. For executable concrete factories and methods, use the C
bindings in [Constructing and binding objects entirely in C](#constructing-and-binding-objects-entirely-in-c).

```c
LOADFUNCS
ADDINTERFACE("demo.environment");
ADDFACTORY("demo.environment", "*", ".demo..environment", "name=.string");
ADDMETHOD("demo.environment", "describe", ".string", "");

ENDLOADFUNCS
```

Rexx source factories omit return types (`*: factory`). RXPA declaration
macros still carry a return-type string because they emit low-level metadata
directly; use the owner contract type for that metadata until RXPA grows an
owner-derived factory helper.

Available declaration macros:

- `ADDCLASS(name)` and `ADDCLASSX(name, option, type)`

- `ADDINTERFACE(name)` and `ADDINTERFACEX(name, option, type)`

- `ADDIMPLEMENTS(class_name, interface_name)`

- `ADDFACTORY(owner, member, return_type, args)`

- `ADDMETHOD(owner, member, return_type, args)`

- `ADDDEFAULTMETHOD(owner, member, return_type, args)`

- `ADDMEMBER(owner, kind, member, return_type, args)` for the generic form

These declarations are consumed from both dynamic `.rxplugin` modules and
static `DECL_ONLY` declaration libraries. They make contracts visible for type
checking and runtime metadata discovery.

### Calling back into a cREXX object

A native procedure can synchronously invoke a method on an object received
from cREXX with `CALLMETHOD`:

```c
PROCEDURE(invoke)
{
    rxpa_attribute_value method_args[1];
    method_args[0] = ARG1;
    if (CALLMETHOD(ARG0,
                   "rxsig1|on_value|.int|value=.int",
                   1, method_args, RETURN) != 0) {
        return; /* CALLMETHOD has populated SIGNAL */
    }
    RESETSIGNAL
}
```

The receiver must be a live, initialized cREXX object. When a plugin forwards receiver changes to its caller, declare the native
procedure parameter as `expose receiver=.callback` in its `ADDPROC` signature.
A VALUE parameter gives the callback a local copy. The descriptor is the
canonical `rxsig1|name|return_type|arguments` form, with fully qualified user
types in the argument signature, and is checked against the
concrete receiver class at runtime. The argument array and result are borrowed
RXPA handles; the call copies the result into the supplied result slot and
copies receiver/argument mutations back before it returns. `CALLMETHODX` is the
same operation with an explicit signal handle for native callbacks outside the
lexical `PROCEDURE` body.

A signal escaping a nested cREXX or C method is propagated through the RXPA
signal handle. A catchable callback signal does not print a terminal panic;
an uncaught outer program signal retains the ordinary panic diagnostic. Ordinary non-zero `.int` and `.boolean` method results remain
ordinary results rather than being confused with signal status codes.

The call is same-thread, synchronous, and valid only while an RXPA procedure is
active. A plugin must not retain the receiver, argument, result, or signal
handles after that outer call returns. The VM preserves the outer external-call
trampoline and recursively enters the existing worker lifecycle, so the cREXX
method may itself call RXPA procedures. Legacy plugin calls use the recursive
compatibility lane, which prevents that nested native re-entry from deadlocking.

### Constructing and binding objects entirely in C

Use the RXPA CMake linker helpers for static and declaration providers. They
retain the platform whole-archive/init-symbol flags and track archive changes
as relink inputs. A build-order dependency alone can leave an executable with
an older provider; the installed SDK regression checks incremental relinking.

Declare the class before dependent signatures, bind C bodies with the member
macros below, then publish the concrete class with `SETOBJECTTYPE`. A typed
return declaration alone does not establish runtime class identity. Publish
these bindings directly from the provider; a duplicate Rexx factory or
forwarding class is unnecessary. Existing Rexx classes with their own behavior
remain valid implementations. This surface is implemented; platform/sanitizer qualification
is tracked in [RXPA native objects](../planning/rxpa-native-objects.md).

```c
/* active_host comes from this VM's session_create_with_host(host) callback.
 * Require rxpa_host_has_object_set_type(host) when creating the session. */
PROCEDURE(make_counter)
{
    SETNUMATTRS(RETURN, 1);
    SETINT(GETATTR(RETURN, 0), GETINT(ARG0));
    if (SETOBJECTTYPE(active_host, RETURN, "demo.counter") != 0) {
        RETURNSIGNAL(SIGNAL_FAILURE, "Cannot publish demo.counter")
    }
    RESETSIGNAL
}
METHODPROCEDURE(add_counter)
{
    rxinteger total = GETINT(GETATTR(ARG0, 0)) + GETINT(ARG1);
    SETINT(GETATTR(ARG0, 0), total);
    SETINT(RETURN, total);
    RESETSIGNAL
}
LOADFUNCS
ADDCLASS("demo.counter");
ADDFACTORYPROC(make_counter, "demo.counter", ".demo..counter", "initial=.int");
ADDNAMEDFACTORYPROC(make_counter, "demo.counter", "from", ".demo..counter", "initial=.int");
ADDMETHODPROC(add_counter, "demo.counter", "add", ".int", "amount=.int");
ENDLOADFUNCS
```

The consumer can use `.demo..counter(10)`, `.demo..counter.from(10)` and
`counter.add(2)`, with ordinary type identity, casts and interface dispatch.
The complete executable session, ownership and callback example is
[`tests/rxpa/rxpa_objects.c`](../../tests/rxpa/rxpa_objects.c), with its
[Rexx consumer](../../tests/rxpa/rxpa_objects.crexx).

| Binding | Declaration and body |
| --- | --- |
| `ADDMETHODPROC(fn, owner, member, type, args)` | Concrete method; use `METHODPROCEDURE(fn)` |
| `ADDDEFAULTMETHODPROC(fn, owner, member, type, args)` | Interface default method; use `METHODPROCEDURE(fn)` |
| `ADDFACTORYPROC(fn, owner, type, args)` | Default factory; use `PROCEDURE(fn)` |
| `ADDNAMEDFACTORYPROC(fn, owner, member, type, args)` | Named factory; use `PROCEDURE(fn)` |
| `ADDMATCHPROC(fn, owner, args)` | Default factory selection score; use `PROCEDURE(fn)` |
| `ADDNAMEDMATCHPROC(fn, owner, member, args)` | Named factory selection score; use `PROCEDURE(fn)` |

Owner/member/type/argument strings in these macros are string literals.
Owners use metadata names such as `demo.counter`; user types in signatures use
fully qualified source names such as `.demo..counter`. These bindings emit both
metadata and callable symbols and work with dynamic, static and `DECL_ONLY`
providers. Keep C bodies/session code under `#ifndef DECL_ONLY`, as in the
fixture. `ADDFACTORY` and `ADDMETHOD` remain useful for interface declarations
that have no body. Default interface implementations use the existing final
method metadata. An implementing class's match body supplies an integer score
for interface factory selection; a nonpositive score rejects that candidate.

An interface-only factory consumer also retains each known native factory's
ordinary callable/provider dependency. It does not need an earlier concrete
constructor or an unrelated native call to load the provider. Native array
member descriptors use the canonical unbounded spelling `[*]`; ordinary source
declarations may still use `[]`.

A native method receives the implicit receiver in `ARG0`; declared arguments
start at `ARG1`. Use `METHODPROCEDURE` to enforce the ordinary
`OBJECT_NOT_INITIALIZED` receiver guard before the body touches its attributes.
Factories and match bodies have no implicit receiver: their declared arguments
start at `ARG0`, and factories construct `RETURN`. Receiver mutations and
`expose` arguments follow the existing call/copyback rules. Native payload
copy/finalize hooks still govern resources; the type service adds no ownership
registry and does not make VM value handles transferable between workers.

The typed [llama.rexx example](../../lib/plugins/llama/README.md) uses this C
surface for configuration/runtime/model/session/request owners, diagnostic
snapshots and owned packed results. Its persistent and four-worker examples
retain the same VM ownership and existing packed/vector representation.

`SETOBJECTTYPE(host, value, name)` returns zero on success and -1 on failure.
It is an optional, size-checked tail in `rxpa_host_services_v1`, obtained through
`RXPA_PLUGIN_SESSION_WITH_HOST`; it does not extend `rxpa_initctx`. Check
`rxpa_host_has_object_set_type(host)` before requiring the feature. Prefix-only,
partial-tail, unknown-version and null-service hosts are rejected safely.
Existing plugins that only use earlier host services continue to work.

The operation requires an active owning VM call and a borrowed live value.
It resolves a loaded concrete class (`demo.counter` or `.demo..counter`),
preserves the value's payload/attributes and other flags, and clears the
uninitialized-object marker. It neither allocates fields nor calls a factory:
the C provider must construct a valid representation first. Unknown classes,
interfaces, builtins, missing arguments and calls outside an active VM fail
without changing the destination. On construction failure, clean up any
provider-owned resources not yet attached to a managed value and report the
signal/status appropriate to the public API. Do not retain the value handle.

Native module type graphs are created lazily on the first successful lookup
and retained by that VM's module. Repeated construction reuses the graph;
there is no graph rebuild for each method call. This is not a new model-loading
or inference boundary.

Ordering matters when a native procedure signature references a class or
interface type. Put the relevant `ADDCLASS`/`ADDINTERFACE` metadata before the
dependent `ADDPROC` so the compiler knows the type before it validates the
procedure signature:

```c
LOADFUNCS
ADDINTERFACE("demo.environment");
ADDMETHOD("demo.environment", "describe", ".string", "");

ADDPROC(make_env, "demo.make", "b", ".demo..environment", "");
ENDLOADFUNCS
```

### Optional native declaration view

`rxpa_host_services_v1.native_declaration` is an optional size-checked tail;
use `rxpa_host_has_native_declaration(host)` before calling it. It accepts an
explicit `.rxplugin` artifact, exact canonical callable name, logical byte/work
allowances and a sized `rxpa_native_declaration_v1` output record. The record
contains the real manifest provider identity, canonical name, flags, result and
argument text, owner, kind (0 procedure, 1 method, 2 factory) and task flag.
Returned strings are borrowed only for the current synchronous native call.

The existing native loader owns initialization, provider sessions and retained
declarations. The view queries the immutable manifest and uses that loader's
metadata; it installs no second `LOADFUNCS` scanner and reads no sidecar.
Same-context reentrant queries are refused; calls require the active owning
worker. Return codes are 0 success, 1 invalid/missing, 2 allowance exhausted,
3 allocation failure and 4 unavailable. Failure publishes no partial record;
diagnostic strings have static lifetime. Optional used-byte/work outputs count
logical input, metadata scan and selected output work. These allowances do not
bound trusted provider initialization or claim CPU/RSS limits.

The optional research compiler-host `rxcontract` provider projects these fields
through the existing binutils decoder. Its versioned owned-vector layouts and
packaging boundary are documented in [langtools](../../langtools/README.md#compiler-host-contract-projection).
No native C frontend, Level L bootstrap or ordinary application gains this
dependency merely by using metadata adapters.

### Native payload ownership

When a native implementation needs to hide a C-side handle inside a Rexx object,
the preferred physical storage is the value's binary payload. Attach shared
static payload operations with `SETNATIVEPAYLOAD()` if the payload owns native
resources.

Native COPY hooks are transparent value-cloning/retention operations. They may
allocate private storage, retain private resource references and install the
destination payload. They must preserve the source and the payload type's
defined value semantics. A handle type may retain its existing shared resource,
including a shared PARSE cursor; this rule does not invent independent cursor
or stream positions. Hooks must not mutate other program-visible state, expose
copy counts as program behavior, reenter Rexx, queue interrupts, or raise
catchable/resumable Rexx signals. Do not write ordinary scalar, flag or attribute
components from the hook. Ordinary explicit native procedures and methods keep
their separate callback, mutation and signal contracts.

This applies uniformly to native payload copies, including compiler-introduced
copies and copies made by RETURN, SIGNAL and value APIs. A program may depend on
the copied value, independence required by its type, ownership and lifetime,
but not on an incidental number of hook calls. Optimizers must still preserve
the actual value/component and reference effects of a transfer. Full `COPY`
preserves the complete source status word across destination payload
installation, including UTF8 certificates and object-initialization status.
Standalone `SETNATIVEPAYLOAD()` still clears VM-private flags for a nonempty
payload; full-value COPY preservation does not change standalone setters or
`BCOPY`. Native handle/cursor value semantics remain unchanged.
Documented resource-failure outcomes remain unchanged.

```c
static const rxpa_native_payload_ops env_payload_ops;

static void env_finalize(rxpa_attribute_value value) {
    EnvHandle **slot = (EnvHandle **)GETNATIVEPAYLOAD(value, NULL, NULL, NULL);
    if (slot && *slot) env_release(*slot);
}

static void env_copy(rxpa_attribute_value dest, rxpa_attribute_value source) {
    EnvHandle **slot = (EnvHandle **)GETNATIVEPAYLOAD(source, NULL, NULL, NULL);
    EnvHandle *copy = slot && *slot ? env_retain(*slot) : NULL;
    SETNATIVEPAYLOAD(dest, &copy, sizeof(copy), &env_payload_ops, 0);
}

static const rxpa_native_payload_ops env_payload_ops = {
    "demo.EnvHandle",
    env_copy,
    env_finalize
};
```

The ops object is provided by the native module and shared across instances;
the value stores only a pointer to it. The VM owns the per-value binary payload
buffer. `SETNATIVEPAYLOAD()` mallocs VM-owned storage, copies the supplied
payload bytes into it, and records the shared ops pointer and flags. Copy hooks
must install the destination payload through `SETNATIVEPAYLOAD()` rather than
storing externally allocated memory directly in the destination value. On
`clear_value()`, the finalizer runs before the VM frees the binary buffer; the
finalizer releases nested native resources but must not free the payload buffer
itself. On `move_value()`, the buffer and ops pointer move together. On
`copy_value()`, the VM calls the copy hook if set; if it is not set, the VM
byte-copies the payload and copies the ops pointer. That fallback is only safe
when the payload was deliberately designed to tolerate duplicate finalization,
such as a registry handle or refcounted pointer. Use
`RXVM_NATIVE_PAYLOAD_FLAG_BITCOPY_SAFE` to document that intent on such
payloads.

The finalizer is a last-resort native cleanup hook, not a Rexx callback. It
may run at an unspecified point, including retirement of an enclosing frame,
with no defined Rexx execution context. It must not reenter Rexx, rely on the
current signal/numeric context, or raise a catchable or resumable Rexx signal.
If cleanup cannot complete, the finalizer may log to a host diagnostic channel
and continue, or use an unconditional terminal host path. Neither path selects
a Rexx handler; timing and diagnostic frame are unspecified. Use explicit
close/dispose methods for ordered release and recoverable errors. A provider
must tolerate native resource release being delayed until ownership ends.

## Classic Unicode and streams (2026-10-09)

Compiled Level C rxfnsc now provides all 70 catalogued Classic names and 23
explicit Unicode BIFs using the shared B `rxunicode-core` algorithms. RexxClassicConfig owns stream
values, positions and codec selection; local calls share configuration, while
independent root configurations own separate handles. The private rxcstream
RXPA provider uses checked C factories/method bindings and session-affine
native payload ownership. Copies share a handle; explicit close closes aliases
and finalization closes remaining resources. No forwarding construction class
or VM opcode is added. Dynamic metadata and static archives are packaged through
the ordinary provider catalogue; rxfnsc stages exact `rxunicode-core`, rxcstream
and rxfs imports. It retains external Unicode imports rather than embedding
another copy. Standalone C uses the B core; combined products use the same
members already embedded in G, selecting only one aggregate per linked image.
`stage-c-rexx-tools` explicitly builds `cstream_static` as well as the dynamic
provider selected by those imports. Fresh product payloads need both
`bin/providers/rxcstream.rxplugin` and `rxcstream.a` (`.lib` on MSVC); a dynamic
Classic import alone does not build the native archive. The core ZIP smoke
compiles and relocates `tests/rxpa/classic_stream_package.rexx`, verifying decoded
text and exact Windows-1252 bytes before accepting the archive for plugin jobs.

Read [the Classic contract](../../compiler/docs/levelc_unicode_and_streams.md)
for raw ordinals versus decoded text, ENCODING, strict/replacement failures,
default streams and whole-file conversion cost. Typed B/G APIs and RexxScript
keep their existing value and sandbox boundaries.

Classic BIF `WHOLE` validation normalizes operands to canonical signed-64-bit
integer text. Consume that text with the checked `as .int` conversion. Adding
zero first selects binary floating arithmetic and can round INT64_MAX to 2^63
before narrowing, causing a host-dependent conversion error. Ordinary numeric
arithmetic and Classic numeric-context normalization keep their own contracts.

RXVML descriptor entry calls require a bytecode procedure. A direct native
provider descriptor returns an entry-validation error; compiled bytecode calls
perform RXPA native dispatch. The two-session Classic stream lifecycle harness
checks this failure boundary and uses RexxClassicStream's compiled behavior.

Classic embeddings that load `rxfnsc` must configure the runtime/provider
directory with the existing `rxvml_create(runtime_bin_directory, ...)` option.
An empty library path supplies no dynamic-provider search directories. The
packaged runtime includes `rxcstream`, `rxfs` and Unicode support (standalone
`rxunicode-core`, or the existing combined G aggregate); explicit bytecode
module paths do not themselves configure the provider search path. The SAY,
ADDRESS, ARG and CALL embedding fixtures now exercise this installed layout.
