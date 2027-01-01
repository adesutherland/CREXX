# cREXX Virtual Machine (Interpreter) Architecture

> Forward Release 1.0 architecture—including pre-Release-1 `RXAS 1.0` ISA rationalization, **RXVM Frontier**, **`rxforge`** (ahead-of-time native compiler), **`rxlean`** (minimal-footprint VM + WebAssembly dynamic profile), `Decimal128` / IBM hardware decimal backends, and COW value copy elision—is coordinated in [`../../interpreter/ROADMAP.md`](../../interpreter/ROADMAP.md). This guide documents the currently implemented runtime contract.

The `rxvm` interpreter is the runtime component of the `crexx` toolchain. It loads, links, and executes the compiled `.rxbin` bytecode. Its design supports portable switch dispatch and, on GNU/Clang-family compilers, direct threaded code (computed gotos), aggressive stack frame recycling, and a single-domain 1-cache-line tagged-union value struct (`UOR64`, `sizeof(value) == 64` bytes) to handle REXX dynamic typing with zero small-value heap allocations. The current `.rxbin` format is `009` (`cReXx009`), unifying all five VMs (`rxbvm`, `rxtvm`, `rxlean`, `rxwasm`, `rxnano`) and tools onto one 8-byte-aligned `uint16_t` width-flagged halfword & XIP container (`RXM9`/`RXQ9`/`RXC9`/`RXD9`/`RXG9`/`RXI9`) with no `008`/`007`/`006` reader and with VM-owned runtime capability inquiry (`rxvmcaps.h`). Its linker-sealed, text-backed/numeric-ID semantic graph, rule-neutral query surface, numeric type/member/factory operands, and follow-on cache/overlay design are specified in [RXBIN_SEMANTIC_GRAPH.md](RXBIN_SEMANTIC_GRAPH.md).

The CLI `-E encoding` selects the page for subsequently opened VM application
text files. It does not transcode RXBIN or explicit `.binary` streams. Native
platform builds use the shared seven-page selector; ordinary desktop selection
remains UTF-8.

The opt-in [minimal static-only `rxlean` port](../../ports/single-threaded/README.md)
(`bin/rxlean` and self-contained `bin/librxlean.a`) uses the same switch VM,
64-bit Rexx integers, `UOR64` 64-byte single-domain union registers, zero-copy
`segment.binary` dispatch (`CREXX_VM_COMPACT`), and `RXBIN 009`. `NTHREADED`
alone only selects switch dispatch and leaves ordinary OS workers enabled. In its freestanding single-threaded default
(`CREXX_VM_SINGLE_THREADED=1`), `rxlean` removes executors/OS workers, keeps
per-context execution-owner bookkeeping, nested active-context restoration and
allocator ownership, and must not be called concurrently across OS threads.
All valid little-endian `RXBIN 009` modules load without header capability rejection
(`-n` aliases `--no-autoload`); programs can inspect the active runtime profile
and capability mask proactively via `rxlean -v` or read-only `GETENV` keys
(`__CREXX_VM_PROFILE`, `__CREXX_VM_CAPS`, `__CREXX_VM_EXCLUDED_CAPS`,
`__CREXX_VM_DECIMAL`), and any excluded capability band (`NET_TLS`,
`CONCURRENCY`, `REFLECTION`, `CLOCK`, or opt-out `FS_IO`) raises catchable
`NOT_IMPLEMENTED` (12) with clean operand advance only if an excluded opcode
executes. Static decimal selection (`-DCREXX_DECIMAL_BACKEND=mc_dec64|ibm_bcd370|hw_dfp128`)
supports portable 62-bit Base-$10^{18}$ `mc_dec64` (including pure-`uint64_t`
WASM/32-bit C99), IBM S/370 Packed BCD (`ibm_bcd370`), and IEEE 754-2008
`Decimal128` (`hw_dfp128`). On richer POSIX/mobile embeddings such as
[`ports/mobile/`](../../ports/mobile/README.md) (Android Compose + JNI and iOS
SwiftUI + XCFramework), `rxlean` restores all 6 capability bands (`REFLECTION`,
`CLOCK`, `NET_TLS` via Apple `Network.framework` or Android JNI
`javax.net.ssl.SSLSocket` under `CREXX_TLS_ANDROID`, and in-process `pthread`
`CONCURRENCY` via provider `1` and `ByteEndpoint` under
`CREXX_VM_NO_PROCESS_SPAWN=1`) while keeping `dlopen` and child-process
spawning disabled for App Store / Play Store compliance.

The separate opt-in `CREXX_VM_CLASSIC_FULL_PROVIDERS` profile statically binds
the existing `rxcstream`, full `rxfs` and `rxcontract` providers into this same
single-thread core. CLI and RXVML register their immutable catalogues explicitly
and retain per-VM sessions. It leaves the reduced native Classic and parser-only
profiles unchanged. The intended browser host supplies Worker-local MEMFS with
no host mounts; ordinary stream/source/temporary-file operations use that
filesystem, while fileguard acquisition fails explicitly. Dynamic providers,
child processes, channels, sockets and clocks remain unavailable. The optional
execution-directory snapshot also fails unless the embedding supplies an
explicit command-resource owner; no ambient process cwd replaces it. See the
port guide for the exact option, resource-view and fileguard failure contracts.
The native browser-entry consumer and compiled Emscripten archives qualify the
CREXX side; THE's actual Wasm Worker host and browser integration remain pending.

On native CMS/TSO builds, UTF READLINE/FREADLINE/FREADCDPT decode IBM1047
stdin through `platform_text_getc`. File text streams already retain their
selected codec. SAY and UTF text stdout/stderr writes use
`platform_console_text_write`, independently of `-E`; BYTE reads and byte/binary
instructions remain raw. Native diagnostics, including allocation-free panic
output, use the same external console page. Default SAY/SAYX and UTF console
FWRITE/FWRITECDPT raise `UNICODE_ERROR` for conversion failure and `NOTREADY`
for output/flush failure. SAY/SAYX carry the VM operand's explicit byte length
to the default console writer. `rxvml_set_context_say_exit_bytes` installs a
context-local callback receiving the complete byte span (including SAY's LF);
the span remains valid for that callback only. `rxvml_set_say_exit_bytes` and
RXPA `SET_SAY_EXIT_BYTES` use the same `(const char *, size_t)` contract.
Setting a callback to NULL restores normal routing. The former terminated-text
callback API was removed on 2026-10-04; native hosts using it must rebuild
against the current headers. Custom callbacks own their output policy. See
[the mainframe text guide](../../ports/single-threaded/CMS-TEXT.md) for
sequential stream and SDK limits.

Embedded hosts may instead install
`rxvml_set_context_output_writer(ctx, writer, userdata)`. The writer receives
`RXVML_OUTPUT_STDOUT` (1) or `RXVML_OUTPUT_STDERR` (2), a pointer and an exact
byte length, then consumes or copies the whole span synchronously. NUL is
content; the pointer is borrowed only during the callback. The host retains
ownership of userdata until reset or context destruction. Registration and
callbacks belong to the context's owning thread; the writer must not re-enter
or destroy that context or change its output registration. Zero means complete
success. Any nonzero return means failure, with no retry or native fallback:
SAY and console text instructions raise `NOTREADY`, while native ADDRESS emit
helpers return -1. `NULL` restores the existing routes for that context alone.

The context writer handles SAY/SAYX, console FWRITE/FWRITECDPT (including TRACE
to stdout/stderr), native ADDRESS emit fallback and synchronous built-in CREXX
command fallback. SAY includes its LF in one callback span; TRACE may write the
record and LF separately. An existing SAY exit takes precedence on the SAY
route, and explicit ADDRESS redirects keep their normal owner. FFLUSH of a
callback-owned console succeeds immediately because writes are synchronous.
Without a writer, native console conversion, flushing and BYTE-mode behavior
remain unchanged. File TRACE targets, raw binary writes, native panic/debug
diagnostics, child-process descriptors and stdin retain their existing owners.
This API neither suspends PULL/LINEIN nor changes synchronous ADDRESS commands
such as THE READ. `crexxsaa_set_output_writer` exposes the same contract through
the facade; see [the host guide](../books/crexx_programming_guide/crexxsaa.md).

The VM reserves signal code 28 as `CLASSIC_SYNTAX` for compiled Level C syntax
conditions and code 29 as `CLASSIC_CONDITION` for the other six Classic
condition names. Both are distinct from VM `ERROR` (code 3); existing Level B
`SYNTAX` source spelling still aliases `ERROR`. The shared Classic BIF result
bridge raises code 28 with its recorded `RXC-LC-40.*` identity. Code 29 carries
a typed `RexxClassicConditionEvent` payload with condition ID and Unicode
description; the VM event supplies its source. This uses the remaining free
code in the existing `sig_atomic_t` mask without reclassifying Level B errors.
The Level C condition dispatcher and producers remain under the whole-SIGNAL
instruction review.

## Running and linking programs for RXNano

The [RXNano engine](../../interpreter/ROADMAP.md#8-rxnano-ultra-compact-freestanding--xip-engine-rxnano-01-approved-2026-12-27)
mounts `RXBIN 009` (`cReXx009`) `.rxbin` containers directly in place with zero
bytecode or literal RAM copies (the separate `.rxnbin` sidecar format and
standalone `rxnano-pack.crexx` tool retired with `RXBIN 009`). The ordinary
`stage-product` install provides `bin/rxnano`, `librxnano.a`, and
`include/rxnano.h`.

For a linked, self-contained XIP program, link with `rxlink -s` (adding
`--endian=be` when pre-swapping an XIP `.rxbin` for big-endian S/370 CMS `DCSS`
or `RXNANO_XIP_ONLY` big-endian targets; cross-endian hosts without
`RXNANO_XIP_ONLY` byte-swap automatically at load time):

```sh
"$bin/rxlink" -s -o program program.rxbin "$bin/library.rxbin"
"$bin/rxnano" --no-autoload program.rxbin
```

For embedded firmware or C `.rodata` arrays, `rxcpack --c-array <symbol>` emits
an 8-byte-aligned `const unsigned char[]` `cReXx009` image ready for
`rxnano_mount_xip()`.

For [Nano-Forge](../../INSTALL-RUN.md#nano-forge-on-develop), both Core and
the SDK ship `include/rxnano_forge_rt.h` alongside the `bin/` tree. Generated
C90 includes that header and links against the matching RXNano archive.
For an input named `.rxbin` with no filename stem, `rxforge --emit-obj`
uses `rxforge_pkg_pkg` unless the caller sets `--package-symbol`.
The C90 and CMS370 emitters work without LLVM. Native LLVM emission requires
the JIT backend, and WebAssembly object emission also requires its wasm32 target.

## Built-in VM services

For foundational capabilities on which the toolchain depends, prefer a built-in
VM service using existing native RXPA bindings when ordinary calls can express
the contract. Such services must be available in the mandatory core, including
static/embedded builds; RXPA supplies bindings and resource lifetime, while one
explicit semantic owner implements the behavior. This is independent of optional
plugin packaging. Extend the ISA only when instruction-level execution or
operand integration is justified. Each new capability still requires its own
scope and exact-contract approval; this principle authorizes no unrelated work.

### Checked ordinary invocation

`rxvm_run` and `rxvml_run` establish the canonical logical root signal policy
and numeric state DIGITS 18, FUZZ 0, SCIENTIFIC, LOWER and COMMON upon entering
a program root frame. The contract does not imply clean recycled local storage
or hide later callbacks, debugger policy changes or pending delivery.
Initializer bodies receive that same observable default entry view through
their existing typed `META_INITIALIZER` owner, with separate once-only
readiness, failure poison and checked initialization-lineage rules.

The internal default-entry data owner is `interpreter/rxvmentry.h`: complete
31-name signal-response and five-field numeric X-macro inventories consumed
by root-frame setup and the generated Level L RXAS catalog. Existing numeric
default constants remain owned by `rxvalue.h`. The response inventory preserves
the VM's mixed IGNORE/HALT/SILENT_HALT policy, including default `HALT` on
`OVERFLOW_UNDERFLOW`, ignored `INVALID_SIGNAL_CODE` and silent-halt `CANCEL`;
`RXSIGNAL_MAX` is an invalid sentinel rather than a named default.
Low-level primitive bounds/invariant faults (`ATTRLINK*`, `ATTRGETI/F/S`,
`ATTRSETI/F/S`, `SETATTRS*`, `MINATTRS*`, `BGETU8..BGETF64`, `BSETU8..BSETF64`,
`PGET*`/`PSET*`, `BFILL`, `ISHL*`/`ISHR*`, `LINKARG*`, `LINKPARENT`, and index
bounds on `CONCCHAR`/`HEXCHAR`/`TRANSCHAR`) raise untrappable VM panics
(`RXVM_SIGNAL_INSTRUCTION_ERROR`) rather than entering user `SIGTRAP`/`SIGBR`
handlers, and non-breakpoint resuming signal handlers (`is_interrupt != 0 &&
is_interrupt != RXSIGNAL_BREAKPOINT`) panic on `LINKPARENT` so caller owned
locals remain isolated across resumed handlers. This shared data introduces no
new entry permission, metadata or readiness assertion. The catalog fingerprint
includes these owners; unknown names/masks never become a known default.

The built-in `rxinvoke` service supports a checked ordinary procedure call from
an interpreter or another runtime adapter. A catalogue seals exact loaded
callable names, complete result/argument metadata and native provider identities;
it does not search source files or invent language conversions. A binding is
valid only for its owning execution and module generation. Methods, factories,
tasks and true reference arguments need their owning explicit adapters.

`prepare(binding, scalarCells, presence, extent, bytebudget)` validates the
complete request before entry and owns its argument/return window. Presence and
the original extent survive independently of optional defaults, which remain
callee-owned. Exposed scalar cells are disposable copies. Scalar capsules retain
exact strings/binary bytes, numeric types and checked nominal values.
The physical window contains `max(originalExtent,fixedFormalCount)` cells;
the fixed count excludes a trailing vararg marker. Omitted cells retain absence,
and exposed scalar cells use private storage, with no copyback to the adapter.

`invoke(request)` submits the request through the ordinary native-call epilogue.
The VM enters a real child frame after the callback returns; it does not recurse
into a VM worker. All ordinary/fused call forms, RET forms, unwind and terminal
cleanup share this boundary. The request owns its target result separately from
the service's void return cell, and retains the original fault/CANCEL event.
Interrupted service windows use the existing caller argument mapping restoration.
Requests are sealed and single-use; teardown releases their frame/window owners.
Failed and void completions release private raw target result storage before
resumption, while a failure retains its first owned original event. Direct
native, CALLMETHOD or embedding entry without the scoped service boundary
cannot consume a sealed request.
The Classic adapter owns RexxValue conversions and source/control semantics.

For a built-in provider without a plugin file, the existing metadata service
accepts the explicit locator `provider:<id>` (for example `provider:rxinvoke`).
It inspects already loaded native declarations through the same bounded
function/member/provider reader and full contract check. It never loads a
library on this route. `rxcontract.acquire` and its existing projection adapter
remain the single metadata path for compiler clients, including factories.

The optional RXPA host `resource_view` tail returns the active execution
context's working directory into an owned value. Its size/ABI guard is mandatory;
unavailable views fail rather than falling back to the process working directory.
The filesystem provider's exact bounded regular-source reader supplies bytes and
typed found/absent/error/limit outcomes; language search order remains outside it.
Acquisition closes its descriptor before publishing owned bytes. The source,
context-cwd and locator-comparison services enter the provider session to access
the correct execution host.

## 1. VM Lifecycle

The execution of a program within `rxvm` is handled in discrete phases (as defined in `interpreter/rxvml/rxvm.h`):
1. **Creation**: `rxvm_create()` allocates the root `rxvm_context`.
2. **Loading**: `rxvm_load()` ingests one or more `009` (`cReXx009`) containers, validates the fixed 64-byte header and six sections (`RXM9`, `RXQ9`, `RXC9`, `RXD9`, `RXG9`, `RXI9`), materializes portable constants/metadata and the semantic graph, decodes width-flagged `uint16_t` halfword instructions (`hw_pc` -> `word_pc`) into the normal runtime image, and loads each module directory entry into an internal `module` struct. A linked container shares one materialized pool and graph across its modules; concatenated archive containers remain independently owned.
   File and buffer loads each keep one caller-owned `rxbin_reader` through the
   complete operation, closing unread state on every exit. Delivered modules
   transfer to the VM independently of that reader. Concurrent contexts do not
   use the serial-only legacy convenience-reader lists. `rxbin_last_error()`
   returns calling-thread borrowed text until that thread's next RXBIN operation;
   this does not make the legacy cursor wrappers safe for concurrent callers.
3. **Dependency resolution and linking**: `rxvm_link()` first resolves declared
   `META_PROVIDER` dependencies, then traverses newly loaded modules to resolve
   exports and external imports into a unified memory map. After that ordinary
   link pass, unresolved callable imports with `META_AUTOLOAD` hints may load
   their exact packaged RXBIN stems. Linking and hint resolution repeat to a
   fixed point. The call is dirty-checked, so repeated bridge/runtime entry
   points become fast no-ops when no module state changed.
4. **Dispatch preparation**: Ordinary execution prepares a linked module on
   first use, including entry into an initializer. An embedder can call
   `rxvm_prepare()` explicitly to prepare all linked modules in one pass.
   In **RXVM Frontier** (`rxtvm` and `rxbvm`), it builds an owned per-module
   `execution_image`: operand cells are copied, direct function operands are
   rebound to process-local `proc_runtime *` values, computed-goto `rxtvm`
   stores process-local handler pointers (`&&label`) in instruction cells, and
   switch-dispatch `rxbvm` keeps canonical opcodes in instruction cells. In
   compact builds (`CREXX_VM_COMPACT`, used by **`rxlean`** / `ports/single-threaded`
   and dynamic **`rxwasm`**), preparation performs zero `execution_image`
   allocation and executes directly from the immutable `segment.binary`
   (`PROC_OP(n)` resolves `proc_runtime *` from the module's runtime procedure
   index). Canonical `segment.binary` always remains immutable and is the
   serialization, reflection, source/profile, debug, and JIT decoding identity.
5. **Module initialization**: `rxvm_initialize()` runs every declared
   `META_INITIALIZER` once for its mutable module instance. Initializers run
   after provider resolution and linking, before the instance
   can be entered by `main`, an embedded public call, or a persistent worker
   request.
6. **Execution**: `rxvm_run()` / `rxvm_call()` invoke a target procedure
   (typically `main`) and launch the main interpreter loop.

The C API returns `-1` for a missing `main`. A program can also return that
value, including when a wide integer narrows to a C `int`. The VM command
and standalone Forge executables report a negative launch failure as status
`2` until the command's `main` frame is entered. Initializer entry does
not count. After entry they pass signed RETURN and EXIT results through to
the host, which exposes the low eight bits on POSIX.

Each module overlay carries an initializer state of `UNINITIALIZED`,
`INITIALIZING`, `READY`, or `FAILED`. Multiple initializer records in one
module execute in metadata/source declaration order. A failure poisons that
module instance and is not retried automatically. Initializer procedures have
ordinary namespace-qualified diagnostic identities but are not exposed as
public call targets.

Unrelated modules begin in stable loaded-module order. During initialization,
a bytecode call into another unready module first initializes the callee's
module. Calling back into an `INITIALIZING` module detects a cycle and fails the
involved initialization rather than observing partial state. Once the complete
module set is ready, ordinary calls pay only the fast published-module-count
comparison and do not invoke the slow initialization helper.

`initialized_module_count` is the published ready prefix. A successful
initialization pass advances it to `num_modules`. If initialization of a
late-loaded suffix fails, previously published modules remain callable while
the failed/unpublished modules remain inaccessible. A fresh context whose
initial module set fails has an empty published prefix and cannot enter
`main` or a public bytecode procedure.

Runtime code can explicitly late-load another `.rxbin` or `.rxplugin` through
the debugger-style `METALOADMODULE` instruction. The public rxfnsb wrapper is
`loadmodule(path) -> .int`; it returns the last loaded module number, or a
non-positive value on failure. A successful `METALOADMODULE` immediately calls
`rxvm_link()` and prepares the execution image so existing unresolved imports
can bind to procedures/classes in the newly loaded file. The new module remains
pending until the next execution boundary initializes the unpublished suffix.
Undeclared late loading remains explicit; there is no
generic native-library directory sweep. A declared native callable is
different: `META_PROVIDER` causes provider-stem resolution before procedure
linking.

Packaged bytecode autoload is a narrower, default-on convenience. A consumer
compiled against `some-library.rxbin` may carry `META_AUTOLOAD` records naming
the exact stem `some-library`. The VM first gives explicitly loaded, linked and
embedded modules the opportunity to satisfy each callable. Only a callable
that is still unresolved can trigger a search for `some-library.rxbin` in the
ordinary module roots (`-l`, or the current directory when no location is
set). Newly loaded packages are linked and their own unresolved hints are
processed to a fixed point. There is no namespace scan, wildcard search,
source lookup or path in the metadata.

`--autoload` states the default explicitly; `--no-autoload` retains fully
explicit loading for diagnostics, packaging checks and compatibility.
Embedders can make the same choice with `rxvm_set_autoload()`.

The extended `rxvme` and `rxbvme` products embed the shipped core bytecode
images: the Level B library, class library and native-provider declarations,
the Level C compatibility library, the Level G library, and RexxScript. This
embedded bundle is independent of metadata-driven native-provider discovery.
Application bytecode libraries can be supplied explicitly, linked into the
image, or found by an exact packaged-stem autoload hint. They are never found
by sweeping compiler import roots or by guessing a filename from a namespace.

The static catalogue is checked first. Dynamic fallback opens only
`<provider-id>.rxplugin` in, in order, the application-local `providers`
directory, `--provider-path`, `CREXX_PROVIDER_PATH`, and the installed
`bin/providers` beside `rxvm`. The embedding API can use
`rxvm_set_provider_path()`; `rxvml_create(location, ...)` treats its explicit
location list as trusted provider directories as well as module roots.

The metadata provider ID is the canonical artifact stem. Before `_initfuncs`
is called, the loader verifies that the RXPA binary manifest publishes that
same stable provider ID. The native module then publishes `META_FUNC` and
`META_PROVIDER` records for every registered function, allowing the resolver to
verify provider, callable, language option, return type, and arguments before
normal linking. Signature comparison canonicalizes RXPA's source-like lexical
spelling (`[]`/`[*]`, insignificant whitespace around punctuation) to the RXAS
form; provider ID, callable and actual type shape remain exact contracts. A
required provider-resolution failure stops `rxvm_run()`
before `main`. An optional record permits provider discovery to miss, but does
not suppress the ordinary unresolved-procedure checks if the callable is
actually required by the program.

Native interface factories retain concrete callable/provider dependencies even
when the consumer has no direct call to an implementing class. Runtime factory
selection still chooses among loaded candidates; discovery uses the same
checked provider metadata and trusted roots as other native imports.

The internal `rxvm_run_external_status()` boundary is used by typed worker
execution and Rexx callbacks from `CALLMETHOD`. Its callers provide a fresh
external return cell. It captures unhandled signals separately and reports zero
for successful returns, including nonzero/wide integers and strings or objects
whose independent physical integer field is nonzero. Startup and nonzero EXIT
failures remain failures. The historical `run()` process-status contract is
unchanged. Permanent controls include `tests/rxpa/rxpa_objects_text_worker.crexx`
and the existing real signal/unwind and worker executor tests.

RXVML descriptor entry keeps its existing failure return and NULL response for
an unhandled captured signal. `rxvml_last_error()` then supplies a bounded
context-owned summary containing that call's numeric signal code, canonical
signal name and external procedure name, followed by a bounded signal-message
prefix and the captured module number/canonical instruction PC. Long procedure
names and messages use marked UTF-8 prefixes; unavailable coordinates are
reported as unknown. These details are copied synchronously before frame/signal
cleanup into a private caller-owned record, whose optional sink is restored on
nested return. No VM payload object or source/frame/procedure pointer escapes.
The returned text is borrowed until that context updates its error
or is destroyed; another context cannot overwrite it. This is not a payload,
public origin or captured-stack API and does not infer an event from cached signal
state. Signal routing, frame cleanup, nested entry and successful-call behavior are
unchanged; recovered embedding calls remain silent.

## 2. Core Internal Structs

### `rxvm_context`
The root state of the VM environment. It houses the loaded modules, global configuration, and debugging state.
```c
typedef struct rxvm_context {
    char *location;
    char *provider_location;
    unsigned char autoload_enabled;
    size_t num_modules;
    module **modules;
    struct avl_tree_node *exposed_proc_tree;
    struct avl_tree_node *exposed_reg_tree;
    char link_dirty;
    char interface_method_registry_dirty;
    char interface_factory_registry_dirty;
    struct rxvm_socket_registry *socket_registry;
    char debug_mode;
    // ...
} rxvm_context;
```

`link_dirty` is raised when new modules are loaded. The separate
`interface_method_registry_dirty` and `interface_factory_registry_dirty` flags
track when the interface method and factory caches need rebuilding. This keeps
repeated `rxvm_link()` calls cheap while still supporting late module loading.
Because linked images may share one constant pool across multiple modules,
module-local runtime walkers now follow `proc_head`, `expose_head`, and
`meta_head` chains instead of sweeping the entire pool.

Compatibility method/factory registry rebuilds use a private, optional
`rxvmlinkindex` lookup index over these metadata chains. Each rebuild passes
the index explicitly to procedure/signature, interface relationship and member
lookups. It owns only temporary worker-allocated tables and borrows metadata
and procedure pointers from that context; no TLS pointer, context field or
persistent cache is added. The index is freed before the rebuild returns.
Cleanup binds the owning worker through the existing allocator enter/leave
scope and restores the previous worker, including when another context is active.
Allocation or size-check failure frees partial index storage and selects the
original ordered metadata walks, so failure of this optional acceleration
does not skip registry population. Procedure lookup retains case-insensitive
first-match behavior; member owners and class/interface pairs retain exact
matching and module/metadata order. Signature, factory/default selection and
dispatch policy remain with the existing VM code. An index from another
context also selects the ordered fallback. This changes rebuild cost without
changing the public rebuild APIs, dirty flags or canonical graph authority.

Under RXBIN 009 the loader validates and retains the materialized sealed-image
semantic graph. During linking it builds one process-local graph binding with a
dense callable-ID-to-`proc_runtime *` array and bound factory/provider rows.
Numeric type/member/factory operands and graph indexes avoid rediscovering
those relationships by scanning canonical metadata. Modules also own compact
side tables for dynamic method/factory instruction sites; their entries are
guarded by the context semantic generation. Generic, source/debug, RXVML, and
cross-image/native compatibility paths continue to traverse the canonical
module-local `meta_head` chain where needed. The T6 append-only overlay remains
future work; current late linking rebuilds the complete bindings and advances
the generation coherently.

`socket_registry` is the context-owned table for core TCP sockets. Rexx and
RXAS code see small positive integer handles, not native descriptors. The
registry closes every live socket during `rxfremod()`, which keeps sockets out
of `value` payload ownership and avoids stale OS resources after a VM context
is destroyed.

### `proc_runtime`
Serialized `PROC_CONST` entries now remain metadata-only. During module load,
`rxvm` builds a parallel `proc_runtime` table that carries execution-only
state such as resolved code ownership, prepared entry addresses, and frame
recycling lists.

```c
typedef struct proc_runtime {
    proc_constant *definition;      /* Serialized procedure metadata */
    int locals;                     /* Resolved local-register count */
    bin_space *binarySpace;         /* Owning code segment, or NULL for native */
    stack_frame **frame_free_list;  /* Shared frame recycler head */
    stack_frame *frame_free_list_head;
    size_t start;                   /* Resolved code address / native entry */
    size_t end;                     /* Exclusive bytecode bound; 0 for native/unresolved */
    char *name;                     /* Cached pointer to definition->name */
} proc_runtime;
```

The loader prepares bytecode extents once: declarations at the same start share
the next strictly greater owned start, capped at the segment instruction size.
An extra start-order sort reuses the existing procedure lookup storage before
its offset order is restored. Imported wrappers copy the defining owner's
extent when linked; late binding adds aliases of existing owned entries rather
than new code boundaries. Signal target validation retains its owner, lower and
upper checks without scanning the procedure table at each installation.

### `stack_frame`
To minimize heap allocation overhead, the VM uses a custom call stack model. `stack_frame` structs maintain scope, local variables, and return state. When a function returns, the `stack_frame` is not immediately freed; it is placed onto a `frame_free_list` associated with the procedure, allowing the VM to rapidly reuse stack blocks for repeated calls.

```c
struct stack_frame {
    rxvm_invocation *invocation;     /* Owned checked-call pin, never caller storage */
    stack_frame *prev_free;          /* Pointer to next free recycled frame */
    stack_frame *parent;             /* Caller stack frame */
    proc_runtime *procedure;         /* Executing runtime procedure state */
    bin_code *return_pc;             /* Program Counter to return to */
    size_t signal_parent_address;    /* Suspended PC for a real signal handler; SIZE_MAX otherwise */
    value *return_reg;               /* Target register for return values */
    size_t number_locals;            /* Number of local registers */
    size_t nominal_number_locals;    /* Procedure-declared local count */
    size_t number_args;              /* Argument count for the frame */
    unsigned char reference_lifetime_flags; /* Reference retirement and ancestor marks */
    unsigned char is_interrupt;      /* Signal currently being handled, or zero */
    unsigned char is_interrupt_action; /* Interrupt handler return value is action-aware */
    unsigned char reaper_grace_seen; /* Private grace/roster flags in existing padding */
    uint32_t caller_arg_base;        /* First caller call-window argument, or UINT32_MAX */
    interrupt_entry *interrupt_table; /* Shared or frame-owned signal policy */
    unsigned char interrupt_table_owned; /* Frame owns and must free the table */
    char decimal_loaded_here;        /* Whether this frame loaded decimal support */
    interrupt_saved_entry *interrupt_stack; /* Block-scoped signal handler saves */
    numeric_context num_context;     /* Numeric context for the procedure */
    struct decplugin *decimal;       /* Decimal plugin context */
    struct uniplugin *unicode;       /* Unicode plugin context */
    char unicode_loaded_here;        /* Whether this frame loaded Unicode support */
    value **baselocals;              /* Array of initial / fixed pointers */
    value **locals;                  /* Active pointer map to variable values */
};
```

Frame recycling is a performance feature, not a semantic shortcut. When a
frame is reused, the VM relinks local register pointers back to their base
storage, relinks globals, and resets the argument-count register. `a0` therefore
contains the current argument count at entry even if the previous activation
left another component on its private backing. Incoming
arguments do not own value storage, but their entry pointers are recorded in
both `baselocals` and the active `locals` map. This makes `UNLINK` well-defined
for argument registers and preserves the frame-entry mapping needed when a
nested call uses `a1...` as its call window. Ordinary
return finalizes native payloads that remain in owned local backing, `a0`, or
owned attribute backing, then places the frame on the procedure recycler. A
returned value is assigned before frame cleanup. Register RETURN has logically
COPY-equivalent value semantics; internal buffer transfer is an optimization
only where it preserves the surface contract or an explicitly accepted
variance applies. The current register-return path uses `copy_value()`, retaining
the destination's storage identity and copying source active attributes into
destination backing. Source target identities remain at their original storage
and expire with the callee. Returned descriptors still name their original
target, so returning a descriptor cannot extend a callee-owned target lifetime.
Native COPY hooks only clone/retain the payload's value and ownership; their
call count, reentry or other program-visible side effects are not a program
contract. Actual value/component and reference effects remain binding. General
storage-relocation MOVE retains its own semantics. Other dirty contents and
reusable storage remain until the recycler is drained. One bit in each
frame requests reference-lifetime cleanup. Creating a reference to an owned
local can set that bit on the current frame alone. A helper can also execute
`REFMAKE` on borrowed storage. That path marks the active ancestor chain.
A second bit records that the whole chain has already been marked, so
subsequent walks can stop there. Both bits reset before the next activation.
Only frames marked for cleanup run the reference-lifetime walk on return,
invalidating
frame-owned local and `a0` storage plus nested attribute storage without freeing
reusable buffers. Incoming `a1+` pointers are borrowed and never released by
the callee's frame cleanup; a linked global or external value retains its own
lifetime. A register return that may carry reference state also marks surviving
ancestors, so copied descriptor retains are released by their destination owner.
The guard captures the callee reference flag or a returned root identity,
descriptor, aggregate or native COPY hook before assignment; ordinary scalar
returns require no ancestor walk or tree search.
Lexical scopes that own local storage emit `refexpire` for each
storage-owning local before block metadata is closed and, when eligible, before
the compiler returns those registers to the reuse pool. Register reuse is more
conservative than lexical cleanup: arguments, `.ref` arguments,
receiver/factory pseudo-locals, exposed symbols, reference-targeted storage,
and compiler-generated inline scaffolding are not packed into the scoped reuse
pool. Generated trace-helper locals are not a normal-program hot path; they may
still receive ordinary block `refexpire` / metadata closeout inside the generated
TRACE helper, but they are excluded from scoped reuse allocation. This is the
same lifetime invalidation operation as frame cleanup, but scoped to the
storage whose block lifetime has ended.
`clear_frame()` performs full storage cleanup, remaining signal-handler stack
cleanup, releases any frame-owned private interrupt table, and performs any VM
plugin instance cleanup when a frame is finally destroyed. Signal-stack
cleanup never allocates while unwinding or destroying a frame.
The `SAFE_RECYCLED_STACKFRAMES` build-time debug guard can additionally zero
locals on reuse.

Long-running invocations also have synchronous owner-thread pressure relief
for inactive cached frames. Each continuing return decrements a private
32-bit counter; its zero edge, every 524,288 retirements, enters a cold service.
New collection cycles check a monotonic two-second deadline before reading
existing owner-local allocation capacity. The initial high/low watermarks are 256/192
MiB. These are internal policy values, not public tuning controls or a hard
memory cap. Ordinary value allocation, resize, reset, MOVE and free routes
have no collector tracking hooks. On the qualified 64-bit layout the counter
uses worker padding, cold state lives at the context tail, and frame geometry
and established hot context offsets are preserved.

The reaper walks only canonical procedure recyclers. A new physical frame
survives its first encounter; reuse does not reset that grace. Before eviction,
the service checks all physically owned local and `a0` backing trees, including
inactive attribute capacity. It excludes borrowed globals/arguments and never
follows links or reference targets. Native payloads, frame-owned plugin state,
borrowed decimal numeric contexts and unresolved retirement state pin a frame.
Incomplete scratch classification leaves the candidate intact. Eligible
victims are unlinked before ordinary `completely_free_frame()` destruction.

Collection uses five-millisecond **soft slices**. One cold header census stamps
a finite roster in the existing grace byte, preserving the grace bit. Fresh
physical frames remain outside that roster until a later cycle. Each chunk
resolves current catalogue indices and cache heads afresh, rotates procedures
after a work item, and establishes eligibility again before unlinking. No
frame/value/list-link pointer or inspection proof is carried across interpreter
execution. Scratch failure leaves storage intact and marks incomplete coverage;
it cannot count as a completed zero-yield cycle. Catalogue changes abort
continuation before the saved numeric position is used.

The clock stops admission of further candidates after the budget. An initial
header walk, prefix search or one whole frame's classification/destruction may
overrun; at least one matching work item is allowed for progress. Windows uses
checked high-resolution `QueryPerformanceCounter` conversion. The collector
preserves native error state and does not change system timer resolution.

Native/unwind completion drains deferred work. An explicit nested
`rxvm_prepare()` has its own execution exit. A call into an already initialized
module enters directly, so there is no separate preparation exit before its
first instruction. A nested execution exit can
shorten the outer countdown to one, allowing its next completed return to
service debt without collecting inside a payload callback or adding a pending
test to every return. An unfinished cycle alone creates no pending debt and
cannot trigger a native/nested shortcut. Continuation requires another real
524,288-return countdown and a completion-based delay of
`max(100 ms, 19 * previous chunk elapsed)`. This targets roughly five percent
of elapsed time, without a CPU quota or wall-time service guarantee. Early
polls do not postpone that deadline; memory growth cannot bypass it. A completed
cycle retains its two-second minimum, extended by the final chunk's duty
recovery when longer. Only completed zero-yield cycles back off to four/eight
seconds; growth can bypass that longer retry after the base deadline. Chunk
pause time and logical-cycle wall time are separate metrics.
There is no background value collector or strict pause
bound: active/pinned storage remains live and one cached frame can own a large
tree. Released allocator capacity and process RSS are separate measurements.
The design, qualification boundaries and deferred alternatives are in
[VM-RETAIN-01](../../performance/VM-RETAINED-STORAGE.md).

Counted argument-bearing bytecode calls record the first register in the
caller's contiguous call window. `CALL R,P,R` and `DCALL R,R,R` capture the
integer count once after initializer return and before frame allocation/reset.
That checked snapshot drives allocation, frame-failure telemetry and argument
binding. Ordinary retired frames have no finalizer-bearing `a0` payload; the
snapshot also protects against private host injection into recycled backing. Invalid
integer/window bounds use the existing call-frame failure path. Result-pointer
capture stays before allocation; actual pointers are still bound afterward.
Normal return still executes the
compiler-emitted reverse swaps and pays no restoration scan. If a branch-style
signal handler discards the callee before those instructions run, the unwind
path uses that one index plus `number_args` to restore the caller's active
In `ISA-1.0`, `OP_SWAP_REG_REG` and per-frame `local_identity[]` permutation
tracking were retired: all register borrowing and call-argument binding use
explicit `LINK`/`UNLINK`, direct `CALL` (0-arg) and `CALL1..CALL4`, or counted
`CALL`/`DCALL` windows.

`CALL` (0-arg) and `CALL1` through `CALL4` are universal direct-call forms for
arities `0..4` across local bytecode procedures, imported `.rxbin` procedures,
and native RXPA C functions. They capture their explicitly named caller value
pointers before frame activation and bind them as the callee's ordinary
`a1...aN` entries (or pass them directly to the RXPA native bridge). No caller
pointer permutation exists, and the callee cannot distinguish the call form from
a counted `CALL`. Dynamic and higher-arity (`> 4`) calls use the counted
`CALL`/`DCALL` path.

Native calls have no child frame; their cold branch path recovers the counted
window from the interrupted `CALL`, `DCALL`, or `RESOLVEFACTORY`
factory-selector instruction (or the explicit operand slots of `CALL1..CALL4`).

### Signal / Interrupt Handling
The VM signal model is implemented directly in the interpreter loop. A root
frame owns an initialized `interrupt_table[RXSIGNAL_MAX]`; a child frame starts
by sharing its parent's table pointer. This makes the common procedure-entry
path pointer inheritance rather than a 1,280-byte policy copy. Before the first
frame-local mutation, the child makes a private copy and marks it owned, so
handlers installed by a caller are visible to later callees while child changes
still cannot mutate the caller's policy. The LIFO call-frame lifetime keeps a
shared parent table live until its children return. Returning restores the
caller's signal state by returning to the caller frame. Retiring a child with
a private table reapplies the surviving parent's native interrupt modes after
discarding the child's saved entries and private table. This includes unsaved
SIGIGNORE changes on both normal return and owner-directed unwind. A recycled
child releases any private table before it is reused.
Native enable/ignore transitions retain the first captured host disposition;
run cleanup restores its handler, mask and flags rather than an intermediate VM
mode.

Each frame also owns an `interrupt_stack` used by block-scoped handlers. The
`sigpush` and `sigpop` instructions save and restore individual handler entries
on that stack. Any instruction that must change the frame's handler policy
first uses the common copy-on-write helper. A signal instruction's own invalid
tag/handler/target/origin, unmatched POP, allocation failure or native-mode
installation failure terminates the current VM run with its error status and
ordinary embedding cleanup; installed handlers cannot catch that self-error.
Validate and allocate before publishing changed handler entries or saves. A
valid SIGNAL's requested event remains catchable through the ordinary policy.
Bare BPON/BPOFF only change pending bits. Frame cleanup clears pushed entries and
discards their saved table values without forcing a private copy, which gives
block-scoped handling a safety net for frame exit and frame recycling without
allocating during cleanup.

Branch handlers retain the current interrupt-stack marker. Delivery unwinds
entries pushed after that marker. To protect several tags in one scope, emit
all `sigpush` instructions before installing any `sigbr`/`sigcatch` handlers;
each handler then retains the same complete saved stack. Pair normal exits
with reverse-order `sigpop` instructions. Interleaving push and installation
can restore later tags prematurely when an earlier handler is delivered.
When a named `sigpop` removes a saved entry, or branch delivery unwinds one,
the VM moves same-frame active and saved handler markers that named that entry
to its next older boundary before releasing it. This also covers repeated
delivery during a multi-tag pop sequence and removal below the stack head.
Inherited parent-frame markers remain owned by the parent. Whole-frame teardown
discards the stack without allocating or rebasing the table that dies with it.
Rebasing does not make `sigpop` idempotent: popping a name without a remaining
save still terminates the run with `INVALID_SIGNAL_CODE`.

Signal codes are defined in `interpreter/rxsignal.h`. The handler responses are
`IGNORE`, `HALT`, `SILENT_HALT`, `BRANCH`, `BRANCH_VALUE`, `CALL`,
`CALL_ACTION` and `CALL_BRANCH`, exposed in RXAS as `sigignore`, `sighalt`,
`sigshalt`, `sigbr`, `sigcatch`, `sigcall`, `sigtrap` and `sigcallbr`. SIGRET and
the physical-frame RETURN response are retired; source and stale pre-`008`
binary inputs are rejected. `KILL` is always
halt-only. `BREAKPOINT` is the debugger/trace signal rather than an ordinary
error condition.

`REFERENCE_INVALID` is the dedicated signal for a reference value whose target
storage has been destroyed or invalidated. It defaults to halt, participates in
normal signal handling, and can be probed without raising through the RXAS
`refvalid` instruction. RXAS `refsame` is also non-raising: it compares the
retained reference-identity cells without dereferencing, so copied references
remain identical after target expiry while empty references compare false.
Raising operations include `refcopy` and `reflink`; using a non-reference value
with those operations is treated as an invalid reference. `refexpire rLocal` is
the RXAS storage-lifetime primitive used by compiler-generated scope cleanup.
It invalidates references to `rLocal` and nested attribute storage, and releases
any reference payload held by that register, but it does not clear ordinary
register contents.

`OBJECT_NOT_INITIALIZED` is the dedicated signal for a typed object value that
has not completed factory initialization. It defaults to halt and participates
in normal signal handling. The raising check is `checkinit`; the
non-raising probe is `isinit`. Type compatibility remains separate:
`istype` and `checktype` can succeed for a typed uninitialized object.

`sigtrap` installs an action-aware call handler. It receives the same raw
five-attribute interrupt object as `sigcall`, but the handler's return string
is interpreted as a VM action marker:

- `__rxsignal_skip`: resume after the signal point
- `__rxsignal_fail` or any missing/unknown action: fall through to the default
  panic path, including the closest preceding source location

The Level B `SIGNAL` compiler exit hides those internal marker strings behind
`.signalaction.skip()` and `.signalaction.fail()`. Instruction-level retry was
retired on 2026-08-03: it is not a standard REXX trap continuation, had no
production users, and cannot safely repeat instructions with partial writes or
external side effects. A legacy `__rxsignal_retry` return is unknown and
therefore follows the fail path. Source code that needs retry uses an explicit
loop or wrapper procedure.

Pending signals are held in one worker-VM-owned execution-local
`pending_interrupts` word. The active context publishes that word's address to
native raisers only while the execution is live. `DISPATCH` checks the direct
local word after each instruction when the current frame is not already inside
an interrupt handler. The VM scans signal codes in
numeric order, clears ignored signals during the scan, and clears the selected
non-breakpoint signal before handling it. `BREAKPOINT` remains pending until
`bpoff`, which lets the debugger/trace path keep stepping.

IGNORE invokes no Rexx handler and adds no handler writes or pointer rebinding
before continuation. This delivery property does not mean the source instruction
succeeded: synchronous failures retain the before/partial/after write contract
in `binutils/include/rxopsignals.h`. A continuation after such a failure can
skip work or retain partial writes. Only asynchronous after delivery follows an
already selected normal successor. Static clients must preserve the source
instruction's own possible effects separately from handler-free delivery.

An asynchronous signal handler must not depend on delivery occurring before
or after a surrounding call's numeric settings, signal policy, register
bindings or other program state are set or restored. Delivery can occur
between ordinary instructions, so the handler may see work in progress. A
handler that needs stable settings must establish them itself. This rule does
not change the faulting instruction or source attribution of synchronous
signals. The VM must still present internally valid state, preserve pending
events, and perform required cleanup when a handler leaves a call or inline
body without returning through its normal path.

For `CALL` and `CALL_BRANCH` handlers the VM passes a raw object-like argument
with five attributes:

1. signal code
2. module number
3. address in module
4. signal name
5. payload/message object

This raw shape is used by debugger/runtime code. Level B maps it through small
raw interop classes with explicit `with register.N` attributes, rather than
requiring library code to hand-write `attrlink` for each slot.

Level B's `rxfnsb.runtime_signal_raw` maps the five raw VM slots, and
`rxfnsb.runtime_signal` wraps that mapped raw object behind the public `.signal`
interface. Its normal factory keeps the public `.signal(name, message)` shape,
and generated handler wrappers attach the raw VM object through the internal
`set_raw` method before invoking user code typed as `.signal`. Branch-value
handlers installed with `sigcatch` perform the same wrapping in the VM before
branching to the handler label, so compiler-generated block handlers can bind an
`as name` local directly as a user-facing `.signal` value.

The VM completes the raw event's COPY, including native payload copy hooks,
in private storage before publishing the wrapper. It then clears the active
destination, sets the runtime-signal type, six-attribute layout and raw-valid
marker, and moves the completed raw value into place. Native copy hooks only
clone/retain payload value and ownership; they cannot reenter Rexx or mutate
other program-visible state during this private construction.

`sigraiseat "NAME",rPayload,rSignal` raises a signal with the complete value
in `rPayload` and the source module/address carried by a VM-bound runtime event.
Payload copying is identical to register-payload `signal`: preserve type,
attributes and explicit text/binary length, including embedded NUL, without
message conversion or UTF8 validation. Validate the literal name first, then
the bound-event representation before reading its raw slots. Unknown names
terminate the run with `INVALID_SIGNAL_CODE`; invalid origins terminate with
`INVALID_ARGUMENTS`, both at the current instruction. These self-errors bypass
installed handlers. The requested name may deliberately differ from the
origin event's name. Capture the source before copying the payload, so the two
register operands may alias. The override is per raised condition and consumed
once by dispatch; ordinary `signal` retains its current-instruction source.
Level C uses this form for typed outward relay and a missing delivered
handler's 16.1, retaining the causing event rather than the generated
handler-entry location.

(The earlier experimental `.inlineregion`/`.inlinerange`/`.inlineexit` and
`INLINE_FRAME`/`INLINE_MAP` metadata records were retired in `ISA-1.0`: all
runtime unwind, numeric restoration, and reference expiry duties are expressed
directly in visible RXAS instructions.)

#### Terminal caller-context transport

The [Classic architecture](../../research/level-l/compilers/doc/levelc-architecture.md#source-identity-inventory-and-diagnostics)
describes how generated code uses this transport; its
[known limitations](../../research/level-l/compilers/doc/levelc-conformance.md#qualification-limits)
separate research checks from wider platform qualification. Raw condition provenance and
terminal diagnostic context have separate purposes. Preserve the original
code, payload and module/address; a relayed helper fault must still be able to
show its original authored callers after those frames unwind.

Capture the complete ordinary caller chain before first unwind, including
suspended same-context native/initializer callouts. Validate canonical return
addresses and reuse existing source resolution; signal-entry pseudo-call edges
are not ordinary calls. The immutable detached snapshot owns its length-bearing
names/source text and coordinates. It retains no live frame, module, worker,
metadata or value pointer. Private diagnostic callout scopes are independent
of checked-invocation authorization and restore on every exit.

Copies and `SIGRAISEAT` retain the detached context after unwind. Ordinary
execution adds no logical-scope state, per-call allocation or diagnostic
instructions. The raw signal value layout is unchanged. Both the snapshot and
its value-side descriptor survive worker teardown; descriptor publication reuses
the allocator's existing detached extent scope.

The raw container's existing native-payload resource hooks own this context;
the five raw attributes, payload value, public wrapper and value ABI stay
unchanged. Copies and `SIGRAISEAT` retain the particular event's context, with
alias-safe transfer before payload mutation. Fresh signals replace it; handled,
ignored and completed executions release pending owners. Explicit captured-empty
and unavailable witnesses prevent a stored rethrow from acquiring a later stack.
Size/retain checks and diagnostic allocation failure preserve the original
signal, with no arbitrary truncation or diagnostic-induced replacement fault.

Render only inside the existing HALT/fail-action reporter guards, after native
callback and initializer capture decline. Print one PANIC and raw origin; the
captured chain replaces the live-caller fallback. Recovered/hosted paths remain
silent. The legacy CALLMETHOD bridge keeps its existing generic message and
outer origin; its immediate private adapter may transfer only that callback's
diagnostic owner after existing setters. Public code-only callback APIs gain no
cached failure inference. Event-carrying checked calls retain their existing
full-event behavior.
The raw origin can coincide with a captured caller coordinate, particularly
through CALLMETHOD; both roles remain visible without a duplicate PANIC.
An initializer's newly captured owned event also replaces its generic loader
failure summary; ordinary unowned initialization errors retain that summary.

Address semantics matter. VM-raised fault signals stamp the faulting
instruction address before dispatch advances. `BREAKPOINT` and native or
asynchronous interrupts use the next-instruction/resume address. Panic/error
reporting should resolve closest preceding source metadata for a fault address;
REXX-level stepping should usually use exact-address `.meta_source_step`
metadata so it stops on authored clause boundaries or debugger-selected active
ranges.

`metaloaddata` exposes structured metadata records to Level B handlers as
pure single-domain `RXVM_VAL_OBJ` values (matching `metaloadedmodules` and
`metaloadedprocs`, whose array length is read via `getattrs`). Each record's
runtime type tag is read via `typeof` (`".meta_source_step"` or
`".meta_trace_event"`), and numbered 1-based attributes carry the payload:

- `.meta_source_step`: `[step_id, clause_id, flags, file, line,
  active_start_column, active_end_column, whole_source_line]`
- `.meta_trace_event`: `[kind, mode_mask, value_source, value_type,
  register_type, value_ref, source_step_id, clause_id, flags, symbol,
  resolved_name]`

The trace-event code fields are compact numeric character codes in the VM
payload. TRACE handlers map them to presentation prefixes later and may read
frame-local registers only when `value_source` names a register and `value_ref`
is non-negative.

Several ordered trace events may share one executable address after compiler
or assembler optimization. When that address is reached, the trace controller
collects every visible result event at that exact boundary into an ordered
pending batch. The generated TRACE exit drains the complete batch before
execution continues, preserving event count, metadata order and the component
value named by each record. Delivery does not scan an address range and does
not infer that skipped, branched-over or signal-bypassed instructions ran.
Consequently an executable `cnop` or conversion is not required merely to keep
two metadata events at distinct addresses.

This guarantee applies to the events retained in the optimised image. Diagnostic
value events do not require optimization proofs, value keepalive or an otherwise
unnecessary instruction. An optimizer may omit register-backed value events
instead of reconstructing their availability after transformation. Executable
TRACE configuration and value-expression evaluation, source/control provenance
and actual user-handler or I/O effects retain their separate duties. It does
not require the optimiser to preserve an event for an operation or value that
it removes or moves. Optimised TRACE may therefore differ from the no-opt
event stream, while every retained event must remain safe and ordered. Use
compiler and assembler no-opt mode for source-correspondent tracing.

Unstripped images may expose trace-event metadata. `metaloaddata` treats
optional trace-event strings such as `symbol` and `resolved_name` defensively:
absent or invalid references are reported as empty strings rather than causing
metadata inspection to fail. Linked images built with `STRIP SOURCE` do not
carry `META_SOURCE_STEP` or `META_TRACE_EVENT`; they are not source-level TRACE
or RXDB debug artifacts.

### `value` (Single-Domain 1-Cache-Line Tagged Union — `UOR64`)
Classic REXX is dynamically typed, and all 544 opcodes in `RXAS 1.0` obey a
strict single-domain register invariant. The Release 1 register layout across
Frontier `rxvm` (`rxbvm`, `rxtvm`), `rxlean`, `rxwasm`, `rxpa`, decimal plugins,
and `rxforge`/ORC JIT is `RXVM_VALUE_LAYOUT_NAME == "UOR64"` with
`RXVM_VALUE_ABI_VERSION == 3` (`sizeof(value) == 64` bytes — exactly one CPU
cache line on both LP64 and ILP32, statically asserted in
`interpreter/rxvalue.h`; `rxnano` uses its `24 B` LP64 / `16 B` ILP32
`nano_value` union).

Each 64-byte `value` holds a 16-byte header (`status`, `kind`, `val_flags`,
`dec_exp` / `type_id`, `byte_len`, `char_len`) followed by a 48-byte domain
union `u`:

- **`RXVM_VAL_NONE`**: empty / reset register (`0` heap bytes);
- **`RXVM_VAL_INT64`**: signed 64-bit integer `u.int_val.v` plus an optional
  inline canonical decimal-text memo (`u.int_val.memo_str[24]`,
  `RXVM_VAL_FLAG_MEMO_STR`) accelerating repeated `ITOS`/`STOI` without heap
  traffic;
- **`RXVM_VAL_FLOAT64`**: IEEE-754 binary64 float `u.f64`;
- **`RXVM_VAL_DEC_FAST`**: inline `mc_dec64` coefficient (`u.dec_coeff`),
  exponent (`dec_exp`), and active/digits/sign bits in `val_flags` (`0` heap
  bytes for `DIGITS <= 18`);
- **`RXVM_VAL_SSO`**: inline Short-String Optimization storing up to `43` UTF-8
  bytes + NUL directly inside the register (`u.sso.buf[44]`) together with
  16-bit `(byte_len, char_len)` and an inline `(cache_byte_pos, cache_char_pos)`
  UTF-8 rune cursor (`0` heap bytes);
- **`RXVM_VAL_CSTR`**: zero-copy immutable constant-pool string view (`u.cstr.ptr`)
  with 32-bit `(byte_len, char_len)` and inline `(cache_byte_pos, cache_char_pos)`
  UTF-8 rune cursor (`0` heap bytes);
- **`RXVM_VAL_OBJ`**: inline object header (`attributes`, `num_attributes`,
  `max_num_attributes`, `type_ref`, `native_ops`) directly in the 48-byte union
  (`0` object-box sidecar allocations); and
- **Heap box variants** (`RXVM_VAL_STR` for mutable/COW strings `> 43 B` with an
  optional lazy `STOI` memo integer, `RXVM_VAL_BIN`, `RXVM_VAL_DEC_HEAP`,
  `RXVM_VAL_REF`, and `RXVM_VAL_STEM`) allocated from the worker slab arena.

Whole-register writes (`ICOPY`, `IADD`, `ISUB`, `IMULT`, `INC*`, `DEC*`, `BCT*`,
`LOAD`, and all 22 `XTOY_REG_REG` conversions) transition `v->kind` cleanly to
the target domain, releasing any active reference target, diagnostic attachment,
native finalizer, or COW/heap box when present while taking a lock-free inline
fast path on clean scalar/`SSO`/`CSTR`/`DEC_FAST` registers. `IADD`, `ISUB`, and
`IMULT` still write the deterministic 64-bit two's-complement wrapped result
before raising `OVERFLOW_UNDERFLOW` (`RXOP_SIGNAL_PHASE_AFTER_WRITES`).

`clear_value()` / `destroy_value_storage()` runs native finalizers, destroys
nested attribute values, and returns owned heap boxes to the worker slab
allocator. `rxvm_memory_trim()` remains an explicit quiescent operation that
releases the central depot's empty slab reserve.

The register structure is an internal, rebuild-together VM ABI, not an RXBIN
format or transport envelope. The compiler, RXVM/RXVML, `rxlean`, RXPA, bundled
decimal plugins and any native consumer including `rxvalue.h` must be rebuilt
together when `RXVM_VALUE_ABI_VERSION` changes. A `value` pointer must never be
serialized or sent to another process or host.

### Worker Slab and Sidecar Allocation

One `rxvm_memory_context` owns a synchronized central depot; each
`rxvm_memory_worker` owns its local slabs, extents and statistics. The selected
S0 geometry is fixed at 64 KiB aligned slabs with a private 80-byte, version-2
header and 16-byte-aligned payload:

- byte classes are powers of two from 16 bytes through 16 KiB;
- typed value-array classes cover 1, 2, 4, 8, 16, 32 and 64 values without
  rounding each value to a generic byte class;
- reference cells have their own typed class; and
- larger byte requests and value arrays use exactly tracked, 16-byte-aligned
  oversized extents.

Within a slab, allocation first pops a worker-local returned-slot list. If that
list is empty it advances the slab's bump area: the contiguous sequence of
slots that has never yet been handed out. This is just pointer arithmetic plus
one counter, not a search or system allocation. The central lock is used only
when a worker acquires or returns a whole slab. One empty slab per worker/class
is kept local; additional empty slabs return to the depot, which retains at
most two per class and 32 overall before returning excess to the system.

Worker-owned slabs and each class's available slabs have independent previous/
next links. Head insertion repairs the old head's previous link; arbitrary
removal updates the predecessor or head and the successor, then clears both
links. Both unlink operations take constant time, including non-LIFO return
and worker teardown. The available flag remains the membership authority.
Unowned depot slabs reuse only `class_next` as a singly linked chain, with
`class_prev` zero; preparation resets the complete private header before reuse.
Worker teardown consumes the owned head through ordinary depot return without
clearing its links first. Oversized extents retain their existing doubly linked
ownership list.

The private header contains seven pointers and 24 scalar bytes on 64-bit hosts;
32-bit hosts add seven 32-bit padding words to retain the same 80 bytes. Its
16-byte increase is about 0.0244% of each 64 KiB slab. Default 16/32/64-byte
classes lose one slot per slab; larger byte classes retain their slot counts,
including three slots at 16 KiB. Per-allocation capacities, `rxvalue` layout,
owner/generation checks, poisoning, statistics, reserve and locking policies
are unchanged. This private consistency version is not a value ABI version.

`rxvm_memory_enter()` binds the active worker in thread-local storage so value
helpers can use the correct arena without threading an allocator parameter
through every opcode. Ownership is recovered from the aligned slab or extent
header. A release under a different active worker is rejected and counted as a
wrong-owner free; allocator families are never guessed. Each registered arena
also records the OS thread that created it. Entering or destroying that arena
from a different thread is rejected before its thread-local binding or local
slab lists can be changed.

A worker arena is single-thread-owned execution state, not a lockable heap
handle. It must never be entered concurrently by two OS threads. Every thread
that allocates VM-managed storage needs its own registered worker arena. An I/O
helper may instead use a deliberately independent non-VM allocation domain and
transfer its result after synchronization. The central depot is the
synchronization boundary for whole slabs; adding a lock around ordinary
allocation would hide an ownership error and defeat the local fast path.
Managed-only metadata services such as `rxvm_memory_capacity()` must likewise
receive a pointer from this allocator family. Injected or foreign allocators
retain an explicit requested-capacity contract instead of being probed for
slab metadata.

Structured child-process redirection uses that independent-domain option. A
redirect reader or writer receives a private libc-owned single-shot completion, not an RXVM
worker, register or `value *`. String and line-array input is flattened into an
immutable byte snapshot before its writer starts. stdout and stderr readers
grow separate byte buffers, publish exactly one terminal state, and may finish
in either order without sharing mutable state. Joining the helper is the
publication/acquire boundary. Only then does the receiver thread append bytes
or construct lines in its own destination register under its currently entered
worker. Broken pipe, child/launch/thread failure, partial output and abandoned
request paths use the same join-before-destruction contract. POSIX uses
close-on-exec completion descriptors and Windows uses private non-inheritable
handle duplicates; neither platform hands a parent worker to an I/O thread.

`rxvm_runtime` owns the memory context and central whole-slab depot. Each
`rxvm_context` embeds one `rxvm_worker`, which owns its allocator arena, thread
identity and lifecycle. The compatibility CLI and ordinary RXVML paths create
one runtime/worker pair. Channel providers create additional isolated contexts
over a shared sealed program generation; they do not share registers, globals
or other writable execution state.

The worker lifecycle is idle, running, draining and stopped. Only the owning
thread may start/end execution or begin teardown. Nested RXVML calls on that
same thread are depth-counted and retain the running state until the outermost
call returns; a foreign thread is rejected without changing the lifecycle.
Common context initialization clears preparation-only mode and the scoped
callback-signal destination, including when the caller supplies nonzero storage.
Teardown is permitted only from idle, moves through draining, destroys the
worker arena, unregisters it from the runtime and then destroys the now-empty
runtime domain. Debug teardown continues to abort on any live allocation.

The worker-owned active-state record in `rxvm_context` preserves the offsets of
earlier context members. This is not a guarantee that the C compiler will
retain an identical flattened-core stack/register layout; the direct execution
slot is deliberately local to `run()`. A checked thread-local
locator identifies the owning context during execution and native load
callbacks, but the mutable RXVML/RXPA binding, RXPA copy-out pool, SAY route and
CREXX command state live in the context. Its active interrupt field points to
the sole execution-local pending word while the VM is running and is null at
teardown. Nested same-worker execution transfers pending bits to its direct
slot and restores them to the suspended slot on return. The standalone product
designates its main VM context as the sole OS-addressable interrupt target.
POSIX signal and Windows console callbacks map the event and set a bit in that
context's own pending word; they do not create a second queue or make every
worker poll process-global state. Other contexts retain only their local word.
Propagation to multiple workers uses explicit channel communication outside
the raw OS callback.

For a Windows console close, the callback signals TERM and waits for the
main process to exit. Returning immediately lets Windows terminate the
process before the program can return its status. The Windows console
shutdown deadline still applies. Ctrl+C and Ctrl+Break return immediately
after signaling. If Windows refuses to launch a child, the process provider
reports the original `CreateProcessW` error number to the caller.

Every concurrently executing worker has its own stack/register set, frame
recycler, module globals, native/plugin instances, reference/socket registries
and procedure-affine state.
`move_value()` is currently an owner-local operation:
moving its pointers into another worker would leave them owned by the source
arena and later fail the ownership check. Cross-worker communication must
therefore copy into receiver-owned storage, use an explicitly transferable
immutable buffer, or transfer ownership of a whole suitably isolated block at
a defined safe point. Process and cross-host channels must use a versioned
serialized envelope. None may expose a raw `value` or silently mutate a
register owned by another worker. The Rexx-visible envelope
is register-centric: one logical typed scalar or binary register image may
contain ordered child-register images. That `ChannelValue` is a transport
description, never the internal `value`; the receiver materializes it into its
own register tree. Large binary content may later select immutable chunks or a
bounded stream capability beneath the same logical surface.

The channel contract keeps mechanism below messaging policy. The VM provides
bounded submission/completion queues, wait/wakeup, cancellation, terminal
status and receiver-owned `ChannelValue` materialization. Event buses,
publish/subscribe topics, routing, fan-out, replay, retained delivery and
acknowledgement belong to Rexx worker classes or RXAS libraries built on that
substrate; they are not VM instructions or VM-owned global state.

Any future cross-host channel must use an open, versioned wire protocol that a
non-Rexx actor can implement without CREXX headers or RXVM knowledge. Its eventual
specification must cover framing and types, capability negotiation, endpoint
and correlation identity, ordering/delivery guarantees, deadlines and
cancellation, terminal errors, streaming/chunking, flow control, extensibility
and security hooks. No raw `value`, `proc_runtime *`, native pointer or
process-local opcode/handler identity may cross that boundary. The encoding and
network transport remain future design and publication work; provider type `3`
does not currently advertise such a transport.

The RXPA runtime makes the existing surface safe for multiple live VM contexts
without changing its initializer or procedure signature. Static constructor
registrations are retained as an owned, synchronized process catalogue and are
replayed into a distinct native module for every VM; the first VM no longer
consumes the list. A dynamic load returns an explicit DSO reference. Each VM
retains its references until its procedure frame caches, module globals,
reference values, native payloads, modules and provider instances have been
destroyed, so no reachable function or payload-operation pointer outlives its
code.

Every native `proc_runtime` carries an internal capability word in the 64-bit
alignment slot after `locals` and a load-selected invoker. A procedure from a
plugin with a valid version-1 `PROCESS_REENTRANT` manifest binds permanently to
the direct adapter. An unmarked procedure binds a direct legacy adapter while
exactly one legacy-capable VM is live. That adapter records callback entry/exit
in thread-local state. Registering a second legacy-capable VM quiesces
direct legacy execution, rebinds all live legacy invoker slots to the recursive
locked adapter and makes that mode sticky for the process lifetime. A
reentrant-only VM is not registered with this legacy coordinator and cannot
cause the transition.

`run()` announces and leaves the VM execution boundary to the cold coordinator;
each thread retains an allocation-free list of its active contexts, including
nested A -> B -> A execution. Synchronous attached-worker startup parks every
context on that thread without changing its execution depth, allowing a child
to complete a cold legacy transition. Every success/failure path resumes the
parent after any transition, including cleanup/join of partially started workers.
Startup inside a live legacy callback or while holding the recursive
compatibility lock returns `RXVM_EXECUTOR_WORKER_START_FAILED`, mapped to channel
provider failure. Such callbacks can still hold shared plugin state and cannot
be declared quiescent. This covers protected initialization and native-payload
callbacks as well as procedure callbacks; ordinary recursive legacy calls remain
supported. Process-reentrant and session-affine procedure adapters retain their
separate call paths.

Load and teardown register or remove owned invoker slots. Ordinary native calls
load the already-selected invoker and contain no capability branch, catalogue
lock or coordinator lock. Plugin initialization remains serialized because
legacy dynamic plugins copy the helper table into the DSO-static
`_rxpa_context`; repeated `dlopen`/`LoadLibrary` calls do not imply private DSO
statics.

Native-payload `copy` and `finalize` operations remain serialized even when the
originating procedure plugin is process-reentrant. The runtime also provides a
separate optional versioned query for per-procedure policy and per-VM sessions while
leaving the installed initializer and call ABI unchanged. Procedure invokers
remain load-bound; session-affine calls enter the VM-owned session selected at
load, and old hosts continue through the plugin's default session. The public
author contract and opt-in macros are documented in
`docs/ai-context/CREXX_LIBS.md`.

### Sealed Program Generations

Correctness tests retain two fully independent loads of the same RXBIN as the
control for shared program storage. The focused internal
control runs against the compiler-selected `rxvml`, explicit switch-dispatch
`rxbvml` and, where supported, a test-only direct-threaded RXVML executable. It
proves byte-equivalent but pointer-distinct canonical instruction cells and
constant pools, independent
allocator workers, modules, globals, procedure runtimes, execution images,
bindings and caches. Mutating a module global in one VM is invisible in the
other. Late-loading another RXBIN advances only the receiving context's module
table and semantic generation; the second context changes only when it loads
the same image itself. Both contexts then execute equivalent procedures and
tear down without live allocation diagnostics.

The audit classifies the current storage as follows:

- expanded canonical RXBIN instruction cells, constant/metadata pools,
  semantic graphs, module directory data, names and descriptions are immutable
  candidates once a complete generation has been validated and sealed;
- `module` and `bin_space` cannot be shared unchanged because they mix those
  pointers with a worker allocator, a local module back-pointer, lifecycle and
  link state;
- globals and their ownership maps, `proc_runtime` records and frame recyclers,
  execution images, exposed-symbol registries, graph callable/factory bindings,
  interface registries, dynamic-site caches, semantic-generation counters and
  dirty flags remain worker-owned overlays;
- prepared execution images remain local because they contain direct
  `proc_runtime *` operands and either process-local handler addresses or
  VM-private opcodes;
- native modules remain outside the first sharing slice. The process catalogue
  and DSO/factory metadata can be retained by a runtime, but per-VM procedure
  policy, sessions, payload lifetime and plugin/module overlays stay local.

The internal bytecode-only API implements that model. An `rxvm_runtime` may own
one synchronized program catalogue containing
reference-counted, append-only `rxvm_program_generation` records. Sealing
adopts the complete validated bytecode prefix from one worker VM. Attaching
another worker VM materializes new local `module` overlays over the same
generation-owned `module_file` images. The generation therefore owns canonical
instructions, constant/metadata pools, semantic graphs, names and descriptions;
the worker still owns globals, `proc_runtime` and frame recyclers, execution
images, graph/interface bindings and dynamic caches.

Late loading appends a derived sealed generation. Its prefix retains the same
immutable image objects, and advancing a worker appends only new overlays, so
existing module, procedure and global addresses remain stable for active
frames. A worker pins its current generation until it advances or tears down.
Superseded generations are reclaimed when they are no longer current and no
worker pins them; shared image storage remains until every generation that
contains it is gone. Catalogue and reference-count synchronization is confined
to cold lifecycle operations. No instruction handler or dispatch iteration
acquires a generation lock.

Native/plugin modules are rejected by the seal operation and continue to use
the process catalogue, DSO, procedure-policy and per-VM session lifetimes.
Ordinary public `rxvm_create()` contexts still create their own one-worker
runtime. The shared-runtime context factory and generation operations remain
internal and are used by core providers rather than exposed as a public worker
API. They add no RXPA threading ABI or canonical-image change. Sharing the
current `module` or prepared image behind locks, mutating a published generation in place, and
treating a raw file mapping as the complete solution remain rejected.

### Native Doorbell and Sparse Interrupt Fallback

The macOS implementation provides prompt foreign-thread cancellation without
adding a poll, worker-count test, targetability branch, atomic read or loop
selector to the ordinary dispatch edge. A persistent executor gives each
worker its own context and sealed-generation overlay. A producer publishes
the request state under the request mutex and uses `pthread_kill()` with private
`SIGURG` to ring the selected worker. The signal handler performs only a
bounded lookup of a pre-registered worker stack range and ORs `RXSIGNAL_CANCEL`
into that worker's existing execution-local `sig_atomic_t` interrupt word. The
next ordinary dispatch check enters the existing cold interrupt route.

The executor blocks the private signal while a worker is idle, while
`rxvm_signal_enter_execution()` publishes its current stack-local interrupt
word, while `rxvm_signal_leave_execution()` restores a nested predecessor and
during teardown. A late pending doorbell is drained while the request mutex is
still the arm/disarm authority, preventing it from cancelling the next request
on the persistent VM. Apple Clang TLS is deliberately absent from the handler:
the rejected TLS form emitted a Mach-O TLV resolver call. The retained fixed
64-slot stack-range scan has no handler call, allocation, log, lock or runtime
graph traversal.

This physical-delivery mechanism is internal, not a public worker API. A
provider first publishes a correlated request and generation, then uses one
internal doorbell bit to enter the cold route, validate the active request,
drain published work and preserve `KILL`/shutdown priority.

The portable owner model distinguishes targetability from native-delivery
capability. Non-targetable/local contexts always use the direct owner.
Targetable workers use that same owner when POSIX thread signals or Windows
special APCs provide prompt native delivery. Only a targetable worker without
native delivery selects a second owner, immutably and before its execution
image is prepared; an executing worker never changes owners.

That compatibility owner is sparse, not an every-instruction polling switch.
It acquire-loads the stable external event word at request entry, taken
backedges (including resolved indirect/table backedges), bytecode call and
return boundaries, and after a native/plugin call returns to bytecode. These
points cover loops and recursion while leaving forward finite instruction runs
unpolled. An uncooperative native/plugin call remains uninterruptible while it
is executing. The original sparse experiment was functionally effective, but
its source and exact opcode ledger were not retained. The current semantic
classification and provenance are recorded in
[`performance/PERF3-13-E5-NATIVE-DOORBELL-DESIGN.md`](https://github.com/adesutherland/CREXX/blob/108257c3d5ecfed961471fc79fa4c955dfd4eb7c/performance/PERF3-13-E5-NATIVE-DOORBELL-DESIGN.md) and must be kept aligned
with `rxops.h` and private execution-image rewrites.

Windows 11 qualification covers this owner under MinGW GCC, MSVC and Clang
with the MSVC ABI. The exact sparse fixture covers conditional, counted and
indirect backedges plus every bytecode return form; the persistent-worker
fixture covers unconditional-loop and recursive-call cancellation, worker
reuse, stress and teardown. The forced-fallback latency floor is 2.9-3.0 us
median over 1,000 samples per concrete engine on the qualification host.
The four core products build in each compiler configuration. The MSVC and
Clang/MSVC-ABI builds disable the optional parser-mode dependency because its
sibling project remains POSIX-only; that does not change VM qualification.

`rxinimod_common()` must initialize `active.compatibility_interrupts` to NULL.
Callers are not required to zero stack or malloc-backed `rxvm_context` storage,
and an indeterminate value selects the sparse owner and is dereferenced on
request entry. `test_rxvmactive` deliberately poisons the context before
initialization to enforce this invariant.

### Allocator Ownership and Scale Qualification

Every allocation owned by an `rxvm_memory_worker` is confined to the thread
that created that worker. Standard-slab, oversized-extent, value-array and
reference-cell allocation, resize and release all consult the worker's recorded
owner-thread token before mutating owner-local lists or statistics. Passing an
explicit worker from a foreign thread is rejected even when that thread has no
entered allocator TLS. Overflow handling follows the same rule and cannot use
a foreign request to increment owner-local failure telemetry.

Wrong-owner allocation, resize and free counts are cold diagnostic state in
the shared memory context and are updated under its mutex. This synchronization
is confined to rejected operations. Successful owner-local allocation and free
remain lock-free, retain one empty slab per active class locally and return
additional empty slabs through the existing synchronized depot policy.

The strict owner-local policy was selected after measuring and rejecting
automatic owner-idle slab reclaim and a test-only owner-drained remote-free queue. Live VM
values and worker storage still never cross workers; normal transfer must
materialize receiver-owned data or use a separately owned immutable/moved
buffer. The executor qualification covers compute and allocation
churn at one, two, four and eight workers on each available concrete VM and
asserts that the requested maximum concurrency is reached. This allocator
policy adds no public worker/channel API, plugin ABI or scheduling contract.

### Channel, Level B and Level G Task Substrate

The public RXAS channel boundary is implemented without exposing a
public RXPA threading ABI. Opcodes `513..518` (`RXOP_CAP_CONCURRENCY`) implement
`chanopen`, `chanstart`, `chanwait`, `chancancel`, `chanclose`, and
`chanrelease` in the shared VM core, so `rxbvm`, `rxtvm`, and multi-threaded
`rxlean` embeddings execute the same logical behavior. They return operation
statuses rather than VM signals (except in freestanding `rxlean` builds without
`CONCURRENCY`, where executing a `CHAN*` opcode raises catchable
`NOT_IMPLEMENTED` `12`), remain opaque optimizer barriers, and are
outlined/cold under profile-20. Under `CREXX_VM_NO_PROCESS_SPAWN=1` (used by
mobile `rxlean` ports), in-process local-thread provider `1` and byte-endpoint
provider `4` are active while child-process providers `2` and `5` are omitted.

Each `rxvm_context` owns a generation-checked table of channel and ticket
capabilities. Handles encode their execution owner, kind, slot and generation;
wrong-owner, wrong-kind and stale uses are rejected. They are local authority,
not transferable `ChannelValue`. Context teardown cancel-closes every live
channel, joins its workers and releases all tickets/requests before the runtime
provider state and sealed generation are destroyed.

Successful observation retains ticket ownership until explicit `chanrelease`
or channel close. Release requires observation, destroys the provider request
with physical thread/worker detachment, and only then recycles its slot.
Destruction failure preserves ownership for retry. Slots retire on generation
wrap. A free list plus per-channel live/unobserved lists bounds lookup work by
the current request set; provider lists support direct unlink. A failed request
destructor during close leaves the closing channel retryable instead of
discarding still-owned request state.

The runtime-owned provider registry validates complete private descriptors,
rejects duplicate names/codes atomically, pins provider/module lifetime and is
seeded with the core type `1` local-thread descriptor. An internal fake
extension fixture proves register/open/operate/close/unload sequencing without
publishing a plugin ABI. `chanopen` validates its canonical RXCV pool
configuration, required capabilities and the controller's sealed bytecode
generation, then creates an attached executor over that same generation.

Native modules remain outside the immutable generation. Each attached worker
inherits the controller's trusted provider location, resolves the generation's
declarative `META_PROVIDER` requirements into a fresh native overlay, and then
links, prepares and initializes its own VM. RXPA V2 therefore creates a normal
context-local provider session for every worker. A missing or invalid declared
provider fails pool construction as provider unavailable; a live provider
handle or diagnostic state is never copied from the controller. The generic
CRI-17 session fixture and the real `rxsqlite` attached-task tests cover both
VM modes and optimized/non-optimized images.

The core type `1` provider advertises bounded admission, cancellation,
provider-owned deadlines and completion-order observation. Task envelopes name
a semantic-graph callable ID and carry typed copied register images; they never
carry a procedure-name string, live `value`, reference, frame, native payload
or worker pointer. Completion is encoded into receiver-owned canonical RXCV binary and is
marked observed only after controller-worker-owned storage has been allocated
and populated. Encoding or allocation failure therefore leaves the terminal
completion available for a later wait. Queue-full/backpressure,
finite/nonblocking waits, queued/running cancellation, fail-fast/collect-all
scopes, terminal observation, drain/cancel close and deterministic teardown are
implemented. RXCV validation and encoding cover null/boolean, integer, float,
decimal, string, binary, ordered arrays and schema-tagged records with
canonical limits/order/flags/NaN.

`lib/classlib/Concurrency.crexx` supplies the executable Level B pool, scope,
task, target, context, completion, channel, value/codec, endpoint,
service-reference and transfer-buffer surface. Inspection proves its runtime
bridge is only the six channel instructions. Its full-ticket index reuses and
clears released entries; saved completions have independent value ownership.

Core provider type `4` implements bounded C-owned byte endpoints and
type `5` as structured child-process execution. Endpoint storage owns copied
bytes, backpressure, cancellation, EOF and half-close state; background I/O
never retains a live Rexx register/value. Execution-local CSPRNG references
carry validated direction rights and resolve through the type `4` registry,
not through native payloads or transferable OS handles. The child provider
snapshots command/arguments, logical working directory, merged environment,
CREXX bindings and three optional endpoint references before launch. Ordinary
synchronous POSIX children inherit the caller's process group. A
cancellable/deadline-controlled POSIX child receives a provider-owned process
group only when its terminal-facing streams are redirected or headless. A
controlled child that inherits a real terminal stream remains in the caller's
terminal job so foreground ownership is preserved; cancellation then targets
the direct child rather than an unowned group. The equivalent controlled
Windows children receive a provider-owned job. Group/job ownership is recorded
explicitly and is used for bounded tree termination. A controlled POSIX child
that stops unexpectedly is terminated with a diagnostic instead of leaving a
wait loop stalled. Controller-mode CREXX execution remains synchronous where
it must preserve command-environment state.

On POSIX, redirect shutdown can let a controlled child exit between a
nonblocking wait and the group termination signal. Darwin may report `EPERM`
while the child is exiting, before a nonblocking `waitid` can report its
terminal state. The termination path retries the signal against the still-owned
direct child; a successful direct signal confirms delivery or an already exited
child. If that signal is also denied, only
`waitid(WEXITED | WNOHANG | WNOWAIT)` confirmation of the owned child's exit
can accept the result. A denied direct signal without that confirmation remains
an error. The PID remains reserved until ordinary `waitpid` reaps it, then the
existing group-only descendant cleanup runs. There is no direct-PID fallback
after reaping.

Concurrent launches inherit only their selected standard streams. POSIX redirect
and launch-status pipe creation protects both ends with close-on-exec under the
same short launch mutex used by fork; pipe descriptors stay above 0..2. The
child duplicates its own endpoints onto stdio before exec. Windows creates
private pipes and uses spawn-owned inheritable standard-handle duplicates with
an explicit HANDLE_LIST for every redirection combination, including inherited
standard streams; no valid streams means inheritance is disabled. Parent stream
flags are never changed. Startup cleanup releases duplicates on every path.
Legacy string/array and byte-endpoint redirects share pipe creation and cleanup.
POSIX child setup failures report the fixed stage/errno record with short-write
and `EINTR` handling before `_exit(127)`; a fatal status-pipe failure retains
that exit fallback, while the parent rejects a partially delivered record.
FOPEN creates private files atomically (Windows N or exclusive descriptor flags,
Linux e, Darwin O_CLOEXEC), so no sibling can capture a temporary file in an
open-to-clear interval.
Exclusive `wbx` must create an absent file, including paths containing spaces,
without inheritance, and reject an existing file without changing its contents.
On Windows, the standard exclusive forms `wx`, `wbx`, `w+x`, `wb+x` and `w+bx`
use atomic exclusive, noninheritable CRT descriptor creation, then transfer the
descriptor to a stream using the same mode without `x`. Binary and update
semantics are retained; modes without `b` keep the CRT's default translation
policy. Other `x`-bearing forms fail with `EINVAL` before opening. Failed stream
creation closes the descriptor and preserves errno. Non-exclusive modes retain
their existing CRT validation/extensions, and paths retain the existing narrow
CRT filename boundary; this does not add a Unicode-path conversion policy.
See `docs/planning/issue-701-resource-inheritance.md` for ownership and evidence.

The certified ADDRESS exit and `_address.crexx` now adapt classic string/array
redirects onto these two providers and apply captured output only on the
controlling execution. The retired source mnemonics `spawn`, `redir2str`,
`redir2arr`, `str2redir`, `arr2redir` and `nullredir` are rejected; numeric
slots `466..471` are reserved handlers that halt stale RXBIN with
`UNKNOWN_INSTRUCTION`.

Provider type `2`, `crexx.core.isolated-process`, uses capability mask
`0x010f`. Opening a process pool writes the controller's sealed bytecode-only
generation to a provider-owned temporary RXBIN archive. Each distinct semantic
graph remains its own concatenated 007 container, with modules from that graph
written together, so numeric callable/member identities are preserved. Native
modules make the generation ineligible rather than being exposed through a
new process ABI.

The snapshot retains declarative `META_PROVIDER` requirements, including those
in the embedded core libraries. The process pool also snapshots the controller's
existing trusted provider search path and passes it through the private worker
launch. Each request's fresh executor uses that path for its source context and
worker contexts, resolving fresh native provider sessions as the local provider
does. No native handles or sessions cross the process boundary, and no additional
ambient search directories are introduced. The older file-backed executor entry
point retains its empty provider-path default; internal callers that need declared
providers use `rxvm_executor_create_with_provider_path` explicitly.

The provider owns a bounded set of warm child VMs and a bounded admitted
request count. Its private version-1 protocol uses
`READY`/`INVOKE`/`STARTED`/`RESULT`/`CANCEL`/`SHUTDOWN` frames carrying the same
canonical RXCV task/completion documents as the local provider. A worker
process may be reused, but every request creates a fresh executor and context;
module globals and other live VM state therefore do not spill between tasks.
Cancellation/deadline first interrupts cooperatively and then may terminate
only the isolated process after a 250 ms grace. Pre-`STARTED` loss is
`TRANSPORT_LOST`, post-`STARTED` loss is `UNKNOWN_OUTCOME`, terminal publication
is exactly once and a dead worker is replaced. Private POSIX protocol writes
contain `SIGPIPE` locally instead of changing the host's process-wide signal
disposition. Pool teardown joins all provider threads/processes and removes
the temporary snapshot.

Local and process dispatch validate an 80-byte sealed binding.
Kind `1` identifies a task procedure, kind `2` reconstructs a transferable
receiver through its sealed `from_channel` factory, and kind `3` constructs a
receiver-side `.taskwork` factory target and invokes its sealed `run` method.
The binding cache keeps that first-use check and caches only successful
resolution within the validating executor worker. The worker graph binding lazily retains the
immutable graph digest, and a fixed four-set, two-way cache uses the complete
binding plus requested result mode to retain worker-local procedure/adapter
pointers. A miss follows the unchanged validator; failures are never cached,
collisions only evict, and worker/context teardown invalidates every entry.
Task arguments/results and factory arguments remain receiver-materialized
RXCV; no live VM value crosses. For a typed object result, the executor invokes
the sealed result class's `to_channel()` method, canonicalizes the returned
`.channelvalue`, and publishes that document. The controller-side compiler
lowering reconstructs a new object with the same class's `from_channel`
factory. Level G task/parallel syntax lowers through the
Level B classes and is accepted only under `OPTIONS LEVELG`. Concurrent HTTP is
implemented as a Level G Rexx library above the same channel and endpoint
substrate. Unsupported Level B operations report status `19` rather than
simulating success. A public provider-plugin ABI and provider type `3` remain
reserved. The exact current/future boundary is recorded in the
[concurrency implementation status matrix](../../concurrency/IMPLEMENTATION-STATUS.md).

Variables (`locals` arrays) consist of arrays of `value*` pointers managed
strictly by the VM frames. There is no automated background Garbage Collector
(GC). Frame-bound variables are either recycled for later calls or
deterministically cleared (`clear_value`) when a `stack_frame` is finally
destroyed. Reference identities for frame-owned storage are invalidated on
ordinary frame exit for frames that own referenced storage, even if the
reference was created by a callee helper. Recycled stack storage therefore
cannot keep an escaped weak reference valid.

RXVM enforces a unified **Two-Tier Aliasing** model:

- **Tier 1 (Unboxed Register Borrow):** `LINK`, `ATTRLINK`, `REFLINK`, and
  `expose` parameters rebind only stack-frame register pointers
  (`frame->locals[r]`), while `frame->baselocals[r]` preserves the frame's owned
  backing `value*` for `UNLINK` and frame recycling. Heap attribute slots never
  store raw external `value*` aliases (`ATTRLINKTO` and `ATTRUNLINK` are
  retired).
- **Tier 2 (Boxed Escaping Reference):** First-class `reference` values
  (`REFMAKE`, `REFLINK`, `REFCOPY`, `REFVALID`, `REFSAME`, `REFEXPIRE`) are the
  sole heap-storable and returnable alias representation across object
  attributes, array slots, and procedure return values. Copying an object or
  attribute preserves its `reference_value` handle cleanly across `copy_value()`.

Attribute arrays therefore use a single pointer array `attributes` (`0..max_num_attributes - 1`), where every slot points permanently to its VM-owned child `value*` (`sizeof(value)` is `64` bytes under the `UOR64` single-domain union register layout). `set_num_attributes()` owns allocation and capacity growth. Bulk attribute insert/delete instructions (`ATTRINS` and `ATTRDEL`, 1-based index) rotate the single `attributes` pointer array directly and clear the recycled VM-owned child slots.

`ATTRLINK` marks the parent object with `RXVM_OBJ_FLAG_HAS_ATTRLINK`.
When the parent changes type or the VM tries to shrink its storage, the VM
checks whether a register or argument still points to one of its child slots.
This includes interpreter frames, diagnostic callouts, parked fibers and
JIT or Forge frames that report links. Each nested object owns the same
check for its own children.

On a type change, `MKREF` identities expire immediately. The VM releases
unborrowed storage and keeps any storage still in use on a thread-local
list. If visibility is incomplete, for example during unwind or with an
older Forge package lacking `RXVM_FORGE_PKG_FLAG_WF_LINKS`, the VM keeps
the storage. Periodic checks reclaim it after the last borrow ends. The
outermost VM exit releases the remainder. If the VM cannot allocate a
list entry, it raises `RX_PANIC_OOM` to protect any surviving aliases.

`ATTRGETI`/`ATTRGETF`/`ATTRGETS` and `ATTRSETI`/`ATTRSETF`/`ATTRSETS`
access one existing one-based child directly, without a temporary pointer
binding or count growth. Under `ISA-1.0-STEP07`, all six typed attribute
accessors enforce mandatory bounds checks (`1..num_attributes`) and raise an
untrappable terminal VM panic (`RXSIGNAL_OUT_OF_RANGE`, `RXSC_TERMINAL`) on
violation before any destination write; user-level growing/checked dynamic
access uses `GETATTRS` / `MINATTRS` explicitly in bytecode. Each instruction
captures register indexes and sources before destination mutation, including
self/linked aliases.
Integer/float forms touch only that scalar field. String forms own exact bytes
and byte/character metrics, reset the private lookup cache and replace only
UTF-valid/count and normalization certificates. Object initialization, other
status bands, native/reference payloads, other scalar facets and children stay
unchanged; neither the native COPY hook nor whole-value setter cleanup runs.
The literal installer uses existing constant metrics; NUTF8 builds infer no
UTF/count or normalization certificates. See the [RXAS attribute contract](RXAS_ASSEMBLER.md).

Initialized typed class-field emission already supplies existing slots and
needs no additional per-access growth check. Growing array indexing emits
`MINATTRS` explicitly before `ATTRLINK` or `ATTRSET*` when it must create
missing children; neither `ATTRLINK` nor the typed getters/setters ever
extend `num_attributes` implicitly. Out-of-bounds indexes violate the
instruction precondition and raise an untrappable terminal `OUT_OF_RANGE`
panic without introducing a resuming-handler edge in the catalogue.

`status.all_type_flags` is a partitioned 32-bit status word stored as
`uint32_t`. The masks live in `binutils/include/rxflags.h` so
compiler-emitted RXAS and VM code agree:

- `0x000000FF`: VM-private/read-only outside the VM
- `0x00000300`: compiler call ABI flags
- `0x0000FC00`: protected language metadata (`0x00003C00` is the four
  normalization certificates and `0x0000C000` is reserved)
- `0x00FF0000`: stable library/runtime ABI flags
- `0x7F000000`: user/experimental flags
- `0x80000000`: reserved

The VM-private allocations cover UTF-8 validity, codepoint-count validity and
object lifecycle. `SETFLAGS` cannot write that band.
Trusted RXAS can explicitly assert language-owned normalization certificates
with two-operand `setflags reg,flags`; compiler ABI writes preserve them, and
`setflags reg,0` clears ordinary public flags while retaining protected language
facts. `GETFLAGS` (`getflags dst,src,mask`) returns selected readable flags
intersected with `RXFLAG_READABLE_MASK`, and `BRFLAGS` (`brflags label,src,mask`)
branches when any selected readable status bit is set; passing a public-band
mask excludes VM-private and protected language metadata so neither cache
changes public-flag branch checks.
Status flag instructions still take normal `rxinteger` operands in RXAS/RXBIN;
the VM applies only the low 32 bits when reading a flag mask.

Level B register flag views expose masked status-word partitions for
system-programmer classes. VM-private, compiler call-ABI, protected-language,
and all-readable views are read-only at source level. Library and user views are writable; a public
write view covers library and user flags only, not compiler flags. Source-level
flag-view writes replace only the selected masked band and must preserve all
other status bits. The compiler emits three-operand `setflags target,value,mask`
for these writes; the VM applies `(old & ~mask) | (value & mask)` after
restricting the mask to source-writable library/user bands. `.flags.language`
observes the protected language band without granting ordinary source writes.

Normalization certificates are independent positive bits for NFC, NFD, NFKC
and NFKD. Shared logical string-length publication clears them, as do the
same-length in-place writers. Exact string/value/stem copies and owner-local
moves preserve them. Empty and known-ASCII strings set all four. NFKD implies
NFD and NFKC implies NFC when a normalization algorithm publishes a result or
a successful predicate certifies its exposed source. RXPA validation clears
opaque non-ASCII native state before revalidating, and non-ASCII channel
materialization starts unknown.

In normal UTF builds, `RXFLAG_VM_UTF8_VALID` and
`RXFLAG_VM_UTF8_COUNT_VALID` mean the string byte span is known well-formed
UTF-8 and `string_chars` is a validated codepoint count. Constant loads mark
the cache as trusted, bounded string setters and text reads validate before
marking it, copy/move/string-copy preserve it, and codepoint-safe concat/slice/
truncate/append paths propagate it. Level B text ingress rejects invalid UTF-8:
public RXVML setters return failure, `freadline`/`freadcdpt` and `bintos` raise
`UNICODE_ERROR`, socket text receive reports an invalid text status, and RXPA
native calls recursively validate returned values plus updated argument and
signal trees after the callback returns. Raw VM helpers can still clear the
cache for internal materialization, but arbitrary bytes belong on the `.binary`
path. `CREXX_RXPA_DISABLE_UTF8_CHECKS=1` disables the RXPA post-call check for
developer migration/debugging; normal builds should leave it enabled.

UTF instruction loops must use the matching metric: byte-span scans use
`string_length`, while character-index iteration and cache seeks use
`string_chars`. In particular, `POSCHAR` iterates over `string_chars` in a UTF
build; using byte length as its character bound can seek beyond the last
codepoint and turn a stale decoded value into a false match. `NUTF8` keeps the
single byte-count model.

The `object_type` descriptor pointer is the Level B hook for object identity,
type tests and interface dispatch. Graph-backed descriptors are materialized by
`rxbin` when a checked graph is built or loaded; they contain canonical
name/length plus graph/ID identity and reach precomputed assignability and
dispatch views. VM-only synthetic types use immutable static descriptors.
Class factories stamp object values with `objtype`, and later VM lookups use
that concrete descriptor when resolving interface member calls. C providers
publish the same identity through the sized RXPA `object_set_type` host service.
It resolves a loaded class before modifying the destination; native module
metadata is materialized into a checked graph lazily and retained by that VM's
module. Unknown/interface targets fail without changing the value; publication
preserves the provider's representation and clears the uninitialized marker.
Copy, move and zero operations therefore transfer or clear one pointer rather than duplicating
name, length, graph and ID fields on every value.
Bare object class defaults are represented as ordinary object type metadata plus
the VM-private `RXFLAG_VM_OBJECT_UNINITIALIZED` flag. `objuninit` creates
that state, while `objtype` clears it when a factory has produced an
initialized object. The VM-private flag partition keeps this lifecycle marker
out of public register flag writes such as `settp`.
RXPA post-call UTF-8 validation refreshes text certificates without clearing
this initialization marker, including on receivers/children untouched by a
failing native method. String-writer helpers that reset value state must not
be used for that validation-only operation.
In UTF builds, `string_length` is the byte length while `string_chars` is the
codepoint count. Any instruction that synthesizes or truncates a string must
keep both in sync and reset the VM-private UTF lookup cache to the start of the
new value. The cache is acceleration state only: RXAS cannot observe it, value
copies do not preserve it, and optimizer metadata must not model it as a
logical read or write.

In-place string-byte writers use the private completion helpers rather than
assigning `string_length` alone. `finish_string_write()` resets the lookup cache,
validates/recounts an arbitrary UTF-8 byte span and replaces only the
VM-private UTF validity bits. `finish_ascii_string_write()` records the exact
byte/codepoint count for known ASCII output. Both preserve compiler/public
type flags, other scalar/decimal/binary/object representations, buffer
capacity and reference identity. This contract applies even when conversion
materializes a string through a linked value: the referenced storage remains
the owner, but stale codepoint validity from the previous byte span must never
survive. The PERF2-07 V3 regression covers `DCOPY; DTOS; STRLEN`, Unicode and
typed-null destinations, a live reference alias and sibling numeric writers
on both VMs and both optimization modes.

`DCOPY` treats decimal absence as a total copy of decimal absence: it clears
the destination's logical decimal length, preserves reusable backing storage
and unrelated value components, and does not signal. `DTOS` is likewise total:
decimal absence formats as `nan`, plugin diagnostics are cleared at the
conversion boundary, and the completed ASCII write refreshes string length/count
and validity metadata. Checked `INC`/`DEC` forms and both `SETNUMFUZ` forms
validate into temporary state and signal before mutating the observed integer
or numeric context.

`BCTP` preserves the fused `INC; BR` continuation: overflow leaves the prior
integer unchanged, records the signal at the BCTP source and selects the branch
target before delivery. IGNORE (including an inherited policy) continues at that
target; a selected branch/call handler retains its ordinary control authority.
This does not make the failed increment successful or change other counted-loop
instructions' continuation contracts.

The `xtos` family of scalar-to-string conversions is allowed to mutate the
destination value to materialize its string representation. This is acceptable
for linked values, including object attributes, as representation
materialization rather than user-visible assignment. The current VM does not
maintain a validity flag for a cached string representation, so repeated
conversions still perform the conversion work and the compiler does not rely on
string-form reuse.

### Loose String Comparison Numeric Prefilter

Loose string comparison first attempts binary64 conversion of both operands;
when either conversion fails, it performs the existing blank-padded byte
comparison. `rxvm_loose_string2float()` avoids calling the copied `strtod()`
path only for an empty span or a leading byte that cannot begin a numeric
subject. Digits, signs, whitespace, common radix bytes, `inf`/`nan` initials,
high bytes and the active locale radix initial all fall through to the exact
existing `string2float()` converter. The helper therefore changes conversion
ownership and cost, not comparison grammar or results.

Keep the helper private and out of line so `rxvm_loose_compare_text()` remains
inlineable. The no-inline spelling must cover GCC/Clang and MSVC. Do not extend
this optimization into a public opcode, serialized RXBIN form, JSON-specific
path or value cache without a separate design and invalidation/lifecycle proof.
The selected implementation and governed contract/performance evidence are in
[`performance/PERF3-03-WORKLIST.md`](https://github.com/adesutherland/CREXX/blob/108257c3d5ecfed961471fc79fa4c955dfd4eb7c/performance/PERF3-03-WORKLIST.md).

### Decimal Plugin Runtime

`.decimal` values are stored in the co-allocated worker-owned header/payload
sidecar described above. The payload bytes contain the selected plugin's
decimal representation; the plugin must obtain or grow that storage through
the host `reserve_decimal` service and must not call `free(decimal_value)`.
The VM loads the default decimal plugin for the worker before executing the
first frame. Ordinary child frames borrow the plugin instance and attach it to
their numeric context; the published VM and plugin interfaces do not install a
frame-owned decimal or Unicode plugin. Child entry attaches the borrowed decimal
instance to the child's numeric context. Every return to a live parent,
including a void return or returning signal handler, reattaches it to that
parent before retiring the child. An owner-directed signal unwind does the same
for each crossed real frame, so the destination handler uses its owner's
settings. Reattachment is required even when the values match: later setters
and decimal operations read the live context through that pointer. These
transitions synchronize effective settings; the ABI also permits the host to
omit a redundant synchronization when effective numeric settings are unchanged.
The legacy `decimal_loaded_here` and `unicode_loaded_here` cleanup checks are defensive;
their flags remain unset on published entry and instruction paths. This
ownership fact does not imply that plugin values, context, callbacks or
external observations are unchanged.

The decimal plugin interface is the boundary between VM instructions and the
concrete decimal engine. The current `decplugin` API covers numeric-context
sync, required string sizing, conversion to and from string, integer, and
double values, coefficient/exponent extraction, arithmetic operations
(`add`, `sub`, `mul`, `div`, `pow`, `neg`), comparisons, zero testing,
truncate, and round. Decimal instructions in `rxvm` should go through that API
rather than depending on one decimal backend's internal representation.
Both decimal backends map a failed text parse to `CONVERSION_ERROR`; the decNumber
backend maps conversion-syntax and invalid-operation status bits explicitly,
while the long-double backend maps its invalid parsed value. Decimal conversion
instructions then raise that through the ordinary catchable VM signal path.
The decimal-plugin interface and `value` layout are one tightly coupled
internal contract: bundled/static/dynamic decimal plugins and their host must
be rebuilt together for ABI version 3. The `decplugin` and `value` layouts do
not change in this revision; its new registration gate establishes semantics
that an old binary cannot silently acquire. It does not change RXBIN decimal
semantics or create a stable third-party wire ABI.

ABI 3 `syncNumericContext` has the mandatory
`value-only-nonreentrant.v1` contract. It reads only numeric setting values (or
the documented defaults when `num_context` is null) and updates only private
cached effective settings. It is total for valid contexts, performs no
allocation/resource operations or I/O, cannot signal or exit abnormally, and
cannot change plugin diagnostics. It must not invoke VM/native/host callbacks,
reenter execution, access register/value state, mutate the supplied context,
retain or observe its pointer identity, or expose synchronization call count
or order. Equal effective values at distinct context addresses are equivalent.
Other decimal operations and frame/value cleanup keep their ordinary effects;
this contract does not certify those operations as callback-free.
Decimal operations must leave the synchronized effective configuration intact
between sync calls, including when they temporarily adjust private precision.
The bundled mc comparison path restores arithmetic precision before returning
from its FUZZ-adjusted comparison; a subsequent operation needs no repair sync.

A rebuilt decimal provider explicitly uses `REGISTER_DECIMAL_PLUGIN(factory)`.
Dynamic providers export `_register_rxvm_decimal_plugin_v3`; static providers
use `register_rxvm_decimal_plugin_v3`. The checked descriptor supplies exact
structure size, ABI version 3, decimal type, the mandatory sync contract, factory
name and factory. The loader checks this versioned registrar first and, when
it succeeds, also accepts a legacy Unicode registrar in the same library and
atomic transaction. It validates the complete transaction before publication;
malformed declarations, wrong returned
types and missing sync callbacks fail. Published catalogue descriptors retain
the checked contract when creating private VM instances. The bundled db/mc
factories both opt in and only update their existing private numeric caches.

Legacy `_register_rxvm_plugin`/`register_rxvmplugin` continues to admit Unicode
providers. A decimal factory through either legacy path is rejected before the
host writes any decimal extension fields. Dynamic compatibility failures return
`RXVMPLUGIN_LOAD_INCOMPATIBLE` (`-4`) with an explicit ABI diagnostic; they leave
the catalogue and existing private instances intact and release all unpublished
descriptors and the rejected dynamic-library handle. An invalid versioned
declaration never falls back to legacy registration. Rebuild old decimal
providers with the ABI 3 contract and registration macro.

### Copy, Move, and Native Payloads

Rexx objects are not user-visible native pointers. A Rexx object value is still
a VM `value`: it may have attributes, a concrete `object_type` descriptor,
scalar storage, and an optional binary payload. Class/interface dispatch is
based on the stamped object type plus the semantic graph, not on exposing a C
pointer to Rexx code.

The VM has two distinct value-transfer paths:

- `copy_value(dest, source)` preserves the source and duplicates the current
  value state into `dest`. Strings, decimals, ordinary binaries, and attributes
  are copied into destination-owned storage.
- `move_value(dest, source)` transfers ownership of allocated buffers and
  attribute arrays into `dest`, then reinitializes `source`. Here "ownership"
  means owner-local value ownership; it does not retag worker slabs or authorize
  a cross-worker move. This is the explicit storage-relocation path; reference
  identity follows the moved storage.
- Rexx `RET_REG` assigns with COPY semantics for local and borrowed sources.
  It preserves source/descriptor targets and destination storage identity,
  invokes required native COPY hooks, then retires callee-owned lifetimes.
- Rexx procedure calls initially link caller argument registers into callee
  locals. The compiler/emitter is responsible for adding defensive copies for
  by-value writable formals when required by the language contract.

Native-backed objects should use the binary slot as their physical payload
carrier, but only with an explicit `rxvm_native_payload_ops` descriptor when
the payload owns native resources. The descriptor is normally a static provider
object shared by many values; the value stores just a pointer to it plus flags,
so there is no per-instance ops allocation.

Ordinary `.binary` payloads should be built through the shared helpers in
`rxvmvars.h`: `reserve_binary_buffer()`, `prep_binary_buffer()`, `set_binary()`,
`append_binary()`, `append_binary_value()`, `concat_binary()`, and
`slice_binary()`. These helpers keep `binary_length` and
`binary_buffer_length` consistent, reuse existing capacity where possible, and
clear native payload finalizers before replacing a native-backed object with an
ordinary byte sequence. Binary values carry no logical cursor.

RXAS-level binary opcodes operate only on the binary slot. `LOAD_REG_BINARY`
loads a `BINARY_CONST` from `0x...` RXAS syntax. `BCOPY_REG_REG` copies only
the binary payload; it deliberately does not copy
public/compiler/library status flags. `GETBYTE` reads zero-based binary
offsets and returns `-1` for out-of-range reads. `SETBYTE` and `BUPDATE` are
strict and raise `OUT_OF_RANGE` for invalid byte indexes or fixed-size overlay
writes past the destination length. `BCONCAT` and `BAPPEND` build ordinary byte
buffers. When `BAPPEND` replaces a native payload, it reads the prefix and
suffix before finalizing the old payload, including for self-append.
`BSLICE_REG_REG_REG_REG` takes explicit destination, source, start,
and length registers and clips the requested byte range to the source length.
These byte operations clear VM-private UTF cache flags on the destination.
In a UTF-8 VM, `BINTOS` validates the bytes before conversion and preserves
them across native finalization. `BCHECKRANGE` validates a zero-based byte offset and
length without mutating either register; negative values and ranges that do not
fit inside the current logical binary length raise `OUT_OF_RANGE`.

Typed binary memory opcodes are fixed-width views over the same binary
slot. `BGETU8`, `BGETI8`, `BGETU16`, `BGETI16`, `BGETU32`, `BGETI32`,
`BGETI64`, `BGETF32`, and `BGETF64` read from zero-based byte offsets, with
register and binary-constant source forms where the source is read-only.
`BSETU8`, `BSETI8`, `BSETU16`, `BSETI16`, `BSETU32`, `BSETI32`, `BSETI64`,
`BSETF32`, and `BSETF64` write to zero-based byte offsets. These opcodes use
canonical little-endian storage order and do not use host-native struct layout,
alignment, or padding. `BGETU8` is a trusted read as specified below; other
typed reads and all typed writes check their ranges. Invalid checked ranges,
negative offsets, and integer values outside the target storage type raise
`OUT_OF_RANGE`. `BRESIZE` preserves
existing bytes, zero-fills growth, sets only the logical byte length, and may
reuse/grow the private physical binary capacity in blocks. It raises
`OUT_OF_RANGE` for negative lengths. `BCLEAR` sets the logical binary length
to zero. `BFILL`
fills the current logical byte range and requires a byte value in `0..255`.

Both `BGETU8` forms trust the caller/compiler to supply
`0 <= offset < source logical byte length`. They capture the unsigned byte
before writing only the destination I component, including when the destination
aliases the source or offset. No bounds check, catchable condition, allocation,
conversion or payload retirement occurs. Other scalar components, status,
binary storage, attributes and reference/native ownership remain unchanged.
Explicit cleanup retains its retirement duty. A checked owner may admit a
complete span with `BCHECKRANGE` and must skip its reads if that check fails.
`GETBYTE` remains the sentinel-returning alternative; invalid offsets return
`-1`. Invalid trusted operands violate the instruction precondition and do not
introduce a resuming-handler edge in the catalogue.

Level B `<at..u8>` reads and `<compare..u8>` use this trusted contract directly,
without a compiler-added per-read check. Their owners validate a requested span
or maintain valid loop bounds. Other binary-memory source forms retain their
existing contracts.

`LOAD_REG_BINARY` releases an old destination reference payload before reserving
binary storage. Both binary LOAD and `BRESIZE` retire an old native carrier before
allocation; a failed allocation can therefore leave its binary storage empty and
its native payload absent. LOAD reports `FAILURE` with possible destination B/R/N
changes. Resize preserves reference payloads and reports `OUT_OF_RANGE|FAILURE`
with an aggregate partial B/N footprint: invalid lengths fail before any writes,
while allocation failure may follow native retirement. Ordinary failed growth
preserves its existing bytes, length and capacity. Neither failure path clears
VM-private status flags; successful binary writes clear them. Other scalar,
attribute, type and reference-identity state is preserved.

Binary capacity rounding rejects an unrepresentable capacity before calling the
allocator, using the same `FAILURE` route. Native retirement and LOAD's reference
release still precede that refusal. The canonical failure footprint records
possible writes, not clear-only resource facts, so it does not by itself establish
resource isolation for optional copy removal.

The packed numeric opcodes are a separate host-native view over ordinary binary
storage. `PGETI`/`PSETI` access exact `rxinteger` items and `PGETF`/`PSETF`
access exact VM `double` items. Their integer operand is a zero-based item index,
not a byte offset. The VM checks negative indexes, checked multiplication by the
host item width, and the entire item range against the logical binary length
before reading or writing. It transfers each item with `memcpy`, so the access
is strict-aliasing safe even though ordinary binary allocation supplies the
required host alignment. These opcodes do not tag the binary or change RXBIN
metadata: a caller selects the interpretation on each access. Binary constants
are readable only after compiler materialization into ordinary aligned runtime
binary storage; no packed setter accepts a constant destination.

The Release 1 binary-memory VM surface also includes target-sized copy from a
byte offset (`BCOPY`), zero-terminated UTF-8 text fields (`BGETS`/`BSETS`),
string-constant extraction (`SGET`), different-register and same-register
memory moves (`BMOVE`/`BMEMMOVE`), and zero-copy compares
(`BCMPB`/`BCMPS`). `BCMPB` and `BCMPS` use the compare register as an input
source offset and overwrite it with `-1`, `0`, or `1`.

`FREADB` reads bytes with `fread(ptr, 1, n, file)`, so `binary_length` is the
actual byte count read, not a C item count.

On frame retirement, the VM scans owned local backing, `a0`, and owned
attribute backing when the execution thread has admitted a native payload ops
descriptor, and finalizes any payloads still carrying a finalizer.
It leaves other dirty components and reusable storage intact. Transferred
return values have a new owner before this scan; incoming `a1+` arguments,
globals and foreign private bindings remain borrowed and are not scanned as
callee-owned storage. A payload is finalized once when its ownership ends.
Programs and provider hooks must not use incidental cleanup timing to order
program work: an optimizer can change when a value is last retained or moved.
Explicit value operations retain their documented effects and ordering.

One private thread-local admission bit skips only those payload-scan loops
while no native ops descriptor has entered that thread. Setters, receiving
COPY/BCOPY paths and custom copy hooks mark every non-null descriptor, including
one without a finalizer. The bit never resets on payload release, frame reuse,
context teardown or worker changes; the first admission permanently restores
the existing scan on that thread. Owner-local MOVE retains that history, and
ordinary external arguments are copied on entry. Supported contexts and worker
arenas remain bound to their owning thread; any future raw cross-thread value
ingress must invalidate the certificate. Signal, reference, invocation and
other frame cleanup still execute on every retirement.

Native payload finalizers are last-resort resource cleanup. Their execution
point and Rexx execution context are unspecified: an optimization may retain
an owned payload until its enclosing frame retires. A finalizer must not
reenter Rexx, depend on the active frame, handler or numeric context, or raise
a catchable/resumable Rexx signal. In particular, a signal named `FAILURE` or
`CANCEL` is not necessarily terminal because a handler may intercept it.
On cleanup failure, a finalizer may make a best-effort host diagnostic log and
continue, or use an unconditional terminal host path. Neither path selects a
Rexx handler; the timing and diagnostic frame are unspecified. A finalizer may
release native resources and run nested native cleanup, but program code must
use explicit close/dispose
operations when it needs ordered release or a recoverable error. A provider
that relies on program-visible finalizer timing or Rexx signal delivery is
outside this contract.

When `native_payload_ops` is set:

- `clear_value()` calls the payload finalizer, if any, before freeing the
  `binary_value` buffer.
- `move_value()` transfers both the binary buffer and the ops pointer to the
  destination and clears the source, so finalization still happens exactly once.
- `copy_value()` calls the provider copy hook if one is supplied. If no copy
  hook is supplied, the VM falls back to the same byte copy used for ordinary
  `.binary` values and copies the ops pointer as-is. A copy hook is responsible
  for installing the destination payload, normally by calling
  `SETNATIVEPAYLOAD()` or the corresponding internal helper.
- A copy hook is a transparent payload clone/retain operation. It may allocate
  private storage and update private ownership refcounts, but must not mutate
  the source or other program-visible state, expose copy-count behavior,
  reenter Rexx, queue interrupts, or raise catchable/resumable signals. It must
  not change ordinary scalar, flag or attribute components. Preserve the
  payload type's defined value semantics: shared native handle/cursor identity
  remains shared where that is already the type's contract. Required owned
  results and value independence remain real duties. This rule applies to
  every native payload copy, including RETURN, SIGNAL, value APIs and
  compiler-introduced transfers; ordinary explicit native callbacks retain
  their separate execution effects.
- The VM must own every `binary_value` buffer through its allocator family.
  Copy hooks should never install
  externally allocated memory directly into `binary_value`; they should call
  `SETNATIVEPAYLOAD()` / `rxvml_set_native_payload()` with the bytes to store.
  The helper allocates receiver-owned destination storage, copies those bytes,
  and records
  the shared ops pointer.
- Standalone installation of a nonempty payload clears
  `RXFLAG_VM_PRIVATE_MASK` through `set_binary()`. Full `copy_value()` restores
  the source VM-private flags after the copy hook, preserving the complete
  source status word, including UTF8 certificates and object-initialization
  status. This full-value COPY contract does not change standalone setters,
  `BCOPY`, or native handle/cursor value semantics. The private UTF8 lookup
  cache may still reset; it is not an observable cursor. Documented
  resource-failure behavior is unchanged.
- Scalar/string setters clear an attached native payload before replacing the
  visible value, so stale native resources are not accidentally copied after a
  register is reused as an integer, float, or string.

Ordinary supported public callbacks expose value handles, not writable suspended
caller `value **` slots. Unlike transparent COPY hooks and finalizers, an ordinary
resource callback may reenter Rexx through a separate root activation and may
mutate pointees, resources, lifetime state, context
and pending signals. On normal return it preserves the suspended frame's
`locals` and `baselocals` pointer coordinates and structural
signal-handler policy. Nested handler-table changes belong to the child/COW
activation. This statement does not cover ordinary invocation/return/scope ABI
mapping or a delivered handler/resumed exceptional path. It is not a nonreentry or no-signal promise:
`rxvml_request_interrupt()` can queue an interrupt from the active native
callback. Native analysis must retain those separate control obligations.

That fallback is intentional but dangerous for unique native ownership. A
provider that supplies a finalizer but no copy hook must ensure bit-copied
payloads are safe to finalize more than once, for example by storing a shared
registry handle or a refcounted object. Providers that store raw pointers,
file descriptors, sockets, thread handles, or other unique resources must
provide a copy hook that retains/clones/duplicates the resource, or avoid
value-owned native payloads and use a context-owned registry handle instead.
Finalizers release the nested native resource referenced by the payload; they
must not free the `binary_value` buffer itself, because the VM frees that
buffer after the finalizer returns.

### Core Socket Registry

Core sockets deliberately follow the context-owned registry pattern described
above. `interpreter/rxvmsock.c` implements a small TCP wrapper over POSIX
sockets on Unix-like platforms and Winsock2 on Windows. The default TLS backend
is platform-selected: Network.framework on Apple platforms, OpenSSL on
non-Windows Unix-like platforms, and SChannel on Windows. Windows builds link
the platform `ws2_32`, `secur32`, and `crypt32` libraries for socket and TLS
support.

The VM supports IPv4/IPv6 name resolution through `getaddrinfo()` and creates
TCP streams on demand during `sockconnect` or `sockbind`. Timeouts, blocking
mode, `TCP_NODELAY`, and `SO_KEEPALIVE` are properties of the VM socket entry
and are applied to the native descriptor when one is open. Accepted sockets
inherit timeout and blocking mode from the listening socket.

Every socket entry carries a last-status slot and last-error string:

- `0` means success
- `1` means EOF/peer closed
- `2` means timeout
- `3` means the operation would block
- negative values are VM or OS errors such as invalid handle, DNS failure,
  bad argument, or socket-not-open

`sockstatus` reads the numeric slot and `sockerror` reads a short diagnostic
string. Operations that return data or byte counts still update the status
slot, so callers can distinguish an empty receive from timeout/EOF by checking
status afterwards.

Client TLS is layered under the same registry entries. `sockconnecttls` is the
portable client path: it connects to the host and port, starts TLS before any
application bytes are exchanged, and uses the host operand for SNI and
certificate name verification. After a successful TLS connect, `socksend`,
`socksendb`, `sockrecv`, `sockrecvb`, and `sockpending` use the active TLS
session. The instruction is available in all builds and records a negative
status when no TLS backend is compiled in.

`sockstarttls` remains a lower-level true STARTTLS instruction for protocols
that must exchange clear-text bytes before TLS. Backends that cannot upgrade an
existing connection in place return a negative unsupported status rather than
silently reconnecting.

TLS backends are selected with `CREXX_ENABLE_TLS`. Fresh CMake configurations
default to `NETWORK` on Apple platforms, `OPENSSL` on non-Windows Unix-like
platforms, and `SCHANNEL` on Windows. `OPENSSL` uses OpenSSL with default
verification paths and hostname checks, and supports both direct TLS connect
and true STARTTLS. `SCHANNEL` uses Windows SChannel/SSPI and the Windows trust
store, performs hostname verification, and supports both direct TLS connect and
true STARTTLS over an existing Winsock stream. `NETWORK` is macOS-only and uses
Network.framework, Security.framework, and CoreFoundation.framework so
certificate validation goes through the operating system trust store and VM
binaries have no OpenSSL runtime dependency. The Network.framework backend
supports `sockconnecttls` and reports true `sockstarttls` as unsupported because
the public framework API does not upgrade an existing BSD socket in place.

### Nested rxvml Calls

The public `rxvml_call_procedure_descriptor()`,
`rxvml_call_factory_descriptor()`, and `rxvml_call_method_descriptor()` entry
points run Rexx callables by installing a temporary external-call trampoline
(`ext_proc`, `ext_argc`, `ext_args`, and `ext_ret`) and then entering `run()`.
The descriptor form is mandatory as of `RXVML_ABI_VERSION` 8. Descriptors use
`rxsig1|name|return_type|args`; for example,
`rxsig1|pkg.proc|.int|name=.string`. The runtime resolves the name and checks
the return/argument signature against metadata before invoking. These calls are
allowed from native callbacks, including ADDRESS environment callbacks, while
another `run()` invocation is already active.

Nested `rxvml` calls must save and restore both the external-call trampoline
and the active `rxvml_context`. Without that preservation, a callback that calls
back into a Rexx method can overwrite the outer callback invocation state and
cause the original `run()` to return through the wrong procedure or with the
wrong argument/return vector.

RXPA exposes the same nested runtime capability as `CALLMETHOD` (and the
explicit-signal `CALLMETHODX`) in `crexxpa.h`. The VM derives the concrete class
from the receiver's runtime type, resolves and signature-checks the canonical
method descriptor through the ordinary runtime method registry, prepends the
receiver to the argument vector, and invokes the resolved body. Bytecode methods
enter the owning worker recursively; native methods and factory match functions
use the procedure's loaded RXPA session/legacy policy without creating a bytecode
frame. The helper is synchronous and requires the current same-thread `rxvm_active_context`; it does
not create a background VM or permit plugins to retain VM value handles.
The callback entry saves/restores a separate signal outcome in active state.
A signal escaping a nested Rexx method is returned to the native caller before
terminal reporting, so an outer Rexx handler can catch it without a false panic.
Native method signals likewise remain separate from integer results, even if
the two numbers coincide. Callback integer results retain their full `rxinteger`
width despite the legacy `run()` process status being an `int`. Outermost
uncaught signals retain normal panic/location reporting.

The ADDRESS sandbox/stem helpers use direct VM-layout mutation for the standard
`.standardaddresssandbox` and `.standardaddressstem` classes, with nested method
dispatch reserved as the fallback for non-standard interface implementations.
This keeps repeated native callback writes stable while still allowing future
custom Rexx objects to implement the same ADDRESS interfaces.

### Embedded owner-thread interruption and clocks

`rxvml_request_interrupt(ctx)` queues `POSIX_INT` in the existing active
execution word and returns zero. It requires `ctx` to be the current executing
RXVML context on its owning thread. This includes a native callback or a host
OS-signal handler delivered on that thread. An inactive, different or
foreign-thread context returns -1 without changing its pending word. The host
keeps the context alive. This entry does not grant cross-thread RXVML access;
a host that uses OS delivery must target the actual executing owner thread.
There is no new dispatch poll or interrupt queue. The standalone VM retains its
single designated process-main OS target.

`TIME`, `MTIME` and `XTIME` preserve their existing civil-time/timezone and UTC
arithmetic. A failed system sample, local-time conversion, timezone query or
processor-clock query raises `FAILURE` rather than using uninitialized data.
Local-time conversion uses caller-owned `struct tm` storage through
`localtime_r`/`localtime_s`. Windows, including MinGW, selects `localtime_s`;
POSIX targets select `localtime_r` independently of the compiler-specific clock
backend. On Windows, the VM calls `_tzset` before querying the standard UTC
offset. MinGW targeting MSVCRT reads `_timezone` because that runtime lacks
`_get_timezone`. MSVC and MinGW targeting UCRT use the getter. To exercise
the MSVCRT path, link `rxbvm` in MSYS2 `MINGW64` and run the `ts_time_noopt`
and `ts_time_opt` tests.
Configured Classic clocks are owned by the shared
Classic host/runtime facade; the VM instructions introduce no clock-policy ABI.

### ADDRESS Environment Objects and Functions

`ADDRESS` environments are normal Rexx objects implementing
`_rxsysb.addressenvironment`. The runtime registry caches those objects by
normalised environment name. Rexx callers should use `addressenv(name)` to get
the cached object for direct use. The older `_address_environment(name)` helper
remains as the internal/runtime entry point.

Two optional sibling interfaces carry the prototype environment-context
extension:

- `_rxsysb.addressenvironment` includes the public `environment_name()` and
  `environment_id()` identity methods for system, path, Rexx, and native
  environments.
- `_rxsysb.addressinstance` is retained as the internal bind hook for providers
  that let the runtime attach a host-supplied instance id.
- `_rxsysb.addressfunctionenvironment` lets a provider handle generic
  environment-scoped function calls through an `addressfunctionrequest` /
  `addressfunctionresponse` pair.

Native `rxvml` hosts register command and/or function callbacks with
`rxvml_address_register_callback_environment(ctx, name, id, command_cb,
function_cb, userdata)`. The pre-release command-only
`rxvml_address_register_callback_environment(ctx, name, command_cb, userdata)`
signature was retired; pass `NULL` for `id` or `function_cb` when those features
are not needed. The native provider object stores the callback handle and
instance id, so both `ADDRESS env "command"` and explicit
`(addressenv(env) as .addressfunctionenvironment).invoke(...)` reach
the same host environment instance.

For exact-length content, register with
`rxvml_address_register_callback_environment_spans(ctx, name, id, command_cb,
function_cb, userdata)`. This additive API shares the same registry and Rexx
environment provider. Its sized request/response structures use
`rxvml_text_span { data, length }` for command, scalar binding values, function
arguments/results and diagnostics. Content is UTF-8 and may contain NUL;
protocol names and flags remain NUL-terminated, NUL-free UTF-8. Function
arguments here are all present strings; Classic omission/presence remains in
the Classic host request/frame protocol.

Request strings are read-only owned snapshots valid through the synchronous
callback, including nested same-context VM calls. Endpoint, sandbox and typed
binding-value handles remain borrowed from that context for the callback.
Response strings are copied synchronously before return. An optional
`release(release_userdata)` is called exactly once after the copy attempt,
including refusal of invalid spans or a callback error; NULL permits static or
caller-owned buffers. Each request snapshot and response copy admits at most
`RXVML_ADDRESS_SPAN_MAX_BYTES` (64 MiB) of logical payload/auxiliary storage.
Oversized, malformed or invalid UTF-8 responses raise `FAILURE` after release.
A nonzero callback return supplies the response rc only when its rc is zero.

The span function response has explicit `has_result` (0 or 1), distinguishing
an absent result from present empty text. Shared `addressfunctionresponse`
retains its original five attributes and adds presence as its sixth attribute;
`set_result` marks presence and `clear_result` clears it. Legacy callback APIs
retain their original C layouts and always produce a present result, including
when their result pointer is NULL.

Native ADDRESS text uses the same Level B UTF-8 boundary as RXVML. CREXXSAA
validates variable setter values before buffering write-back records, and the
lower RXVML ADDRESS helpers validate command text, output/error text, sandbox
updates, and stem updates before copying them into VM strings. Invalid bytes
should be passed through `.binary` or native payload APIs rather than through
text callbacks.

Windows does not change that internal contract. cREXX command lines,
environment names/values and logical paths remain UTF-8; the platform adapter
converts them to UTF-16 for `CreateProcessW` and other Win32 `W` APIs, then
converts returned UTF-16 text to UTF-8. It must not change a process-global
console code page or C locale to simulate worker-local UTF-8. Child standard
streams remain byte streams: a provider must apply an explicit encoding
converter when a child does not speak UTF-8, and the later channel envelope may
carry that encoding metadata without changing its binary payload.

As of `RXVML_ABI_VERSION` 7, native `rxvml_address_request` also carries
`stdin_endpoint`, `stdout_endpoint`, and `stderr_endpoint` VM values. Native
providers should use `rxvml_address_emit_output(ctx, request, text)` and
`rxvml_address_emit_error(ctx, request, text)` rather than reaching into those
redirect values. These helpers write to `ADDRESS ... output/error` redirects and
finalize them so Rexx array/string captures are readable when the callback
returns; without a redirect they write to the normal VM stdout/stderr path.

ADDRESS redirect endpoint values are native payloads with the internal type name
`rxsysb.redirect_endpoint`. The payload stores a refcounted native endpoint cell,
so ordinary VM value copies retain the cell instead of byte-copying raw OS handle
values. Its private completion contains the endpoint handle, independently
allocated bytes, diagnostics and one terminal state; it contains no worker or
VM value pointer. Input endpoints snapshot their source before thread creation.
Output endpoints are consumed only after join, when the receiver worker copies
the bytes into the Rexx string or array. The last finalizer closes native
handles, joins any owned redirect worker thread and discards an unconsumed
completion. `SPAWN` resolves these native endpoint payloads before dispatching
to `rxspawn.c`; it does not accept plain raw `REDIRECT` binary buffers. Existing
bytecode remains compatible because redirect values are created by runtime
instructions, not stored as durable `REDIRECT` struct bytes in `.rxbin` files.
New runtime code should not inspect `binary_value` directly for redirect
endpoints; use the redirect helper path or the public RXVML emit helpers.

ADDRESS command text may contain host-variable anchors whose meaning belongs to
the selected environment handler. The compiler auto-exposes visible Rexx scalar
variables named by `:name` inside string-literal command text, and by `${name}`
inside command text that reaches the ADDRESS exit. The scanner also exposes
stems for `:name[]`, `:name.`, `${name[]}`, and `${name.}`. The command string
itself is not interpolated by the VM. Rexx providers read exposed scalar values
from `addressrequest.get_binding_value(name)` and stem values from
`get_binding_stem_value`; native providers can use
`rxvml_address_binding_get(request, name, out, out_len)` for scalar bindings.
Handlers that write a host variable return a normal updated binding, so the
existing ADDRESS write-back path handles both explicit `EXPOSE` variables and
auto-exposed anchors.

The built-in command environments split into four spawn modes:

- `CREXX` is the default command environment. `_address.crexx` routes it to
  `SHELLSPAWN_MODE_CREXX`, implemented by `interpreter/rxcrexxcmd.c`. This is a
  cREXX-defined command set with stable behavior across supported operating
  systems, not a shell. It owns worker-local persistent
  `cd`/`pushd`/`popd` and environment overrides,
  file/text/process/time/network commands, `batch`, and `run` for direct
  executable dispatch. Without an output or error redirect, both built-in
  command text and a nested `run` child's corresponding stream inherit the
  normal VM stdout or stderr stream and are flushed immediately rather than
  being held until child or task completion. An explicitly redirected stream
  retains the requested string/array capture semantics. CREXX expands
  host-variable scalar anchors
  to one command argument and stem anchors to zero or more command arguments
  after its own command parsing; `run :argv[]` therefore launches the child
  through an argv vector rather than by flattening the array to a command
  string. Relative file commands use the worker's logical directory. Child
  launch receives immutable merged working-directory/environment snapshots;
  the parent process directory and environment are never temporarily changed.
- `SYSTEM`, `COMMAND`, and `CMD` route the command string through the platform
  command processor so shell built-ins and command syntax work consistently.
  On POSIX, the VM invokes standard `sh -c`; it finds `sh` from `_CS_PATH`
  (the C interface for the standard utility path that `getconf PATH` exposes),
  then falls back to `/bin/sh` and finally ordinary `PATH`. Do not use the
  user's `SHELL` environment variable here; that names an interactive login
  preference, not the standard command processor. On Windows, the VM invokes
  `%COMSPEC% /D /S /C`, falling back to `cmd.exe` if `COMSPEC` is unset.
- `PATH` is the direct executable environment. On POSIX it parses the command
  into an argv vector, resolves the executable through the process `PATH`, and
  calls it directly; on Windows it uses direct `CreateProcessW` command-line
  dispatch. This route intentionally does not provide shell built-ins, pipes,
  redirects, or shell expansion.
- `SHELL` is configured shell dispatch. The VM reads `CREXX_ADDRESS_SHELL` for
  the shell executable and `CREXX_ADDRESS_SHELL_ARGS` for the arguments placed
  before the command text. If unset, it falls back to the same command-processor
  defaults as `SYSTEM`.

`CREXX` multiple-command handling is intentionally explicit: command text is a
single CREXX command and shell operators such as `;`, `&&`, `||`, and pipes are
usage errors. Use repeated `ADDRESS` statements or `ADDRESS CREXX "batch"` with
input lines. `batch` skips blank lines and `--` comments and stops at the first
non-zero return code.

`examples/native/sqlite/` is now an ordinary consumer of the installed
`rxsqlite_address` Level G environment. The façade claims `SQLITE` and
`SQLITE3`, treats SQL named parameters such as `:name` as handler-specific uses
of ADDRESS host-variable bindings, and delegates every database operation to
the generic typed `rxsqlite` RXPA provider. There is no ADDRESS-specific native
SQLite implementation.

`examples/llm/llm_address_environment.crexx` shows the same idea for Rexx-hosted
providers. One Rexx environment class claims a family of model-shaped
environment names (`LLM_GPT_4_1`, `CLAUDE_SONNET_4_5`, `GEMINI_2_5_FLASH`,
`GEMMA4_LATEST`) and routes internally to the `rxfnsg` LLM drivers. This keeps
model dispatch cheap: `_address.rexx` caches the constructed environment object
by normalised name after the first lookup, and the provider performs a small
registry lookup over driver-contributed exact aliases and prefixes rather than
probing every driver on every command.

For Rexx callers, `addresscall(env, name, ...) -> .string` is the simple
string-returning convenience surface over `_address_function(...)`. `_address_call`
remains as the internal/runtime spelling for existing code. Use
`_address_call_response(env, name, ...) -> .addressfunctionresponse` when the
caller needs the function rc, condition, or diagnostics. This helper layer is
provider-neutral: Rexx and native ADDRESS environments see the same
`addressfunctionrequest` protocol underneath.

## 3. The Execution Loop

The core execution engine lives in `run()` within `interpreter/rxvmintp.c`. 

### Product and concrete dispatch executables

The build has one stable product entry point and up to two concrete engines:

- `rxbvm` is the portable `switch(opcode)` engine and is always built;
- `rxtvm` is the direct-threaded computed-goto engine and is built only by
  GNU/Clang-family compilers; and
- `rxvm` is the compiler-selected product entry point. It is a relative
  symlink on Unix-like systems and a copied executable on Windows.

Clang and AppleClang select `rxbvm`; GCC selects `rxtvm`; MSVC builds only the
switch engine and copies `rxbvm.exe` to `rxvm.exe`. The broad correctness and
smoke suites execute `rxvm`. A small explicit dispatch-contract test runs each
concrete engine that exists, so the non-default engine does not become an
unbuildable blind spot.

`rxvme` and the `rxvml` embedding library follow the same compiler-selected
engine. `rxbvme` and `rxbvml` remain explicit switch-dispatch forms.

### Threaded vs switch dispatch
The VM uses conditional compilation (`#ifdef NTHREADED`) to flip between two execution models:
1. **Direct Threading (`rxtvm`)**: Preparing a module for dispatch
   copies its canonical instruction slots into an
   owned runtime image. Operand cells remain unchanged and each instruction
   cell stores the C `void*` for its `&&label`. Target selection loads
   `next_pc->handler`, and dispatch uses `goto *next_inst;`. The runtime image
   is process-local, is never serialized or exposed through reflection, and is
   refreshed safely after a late link.
2. **Switch Dispatch (`rxbvm`, `NTHREADED`)**: Executes through a C
   `switch(opcode)` statement. In **RXVM Frontier** (`rxbvm`), instruction cells
   hold canonical opcodes in `execution_image` with pre-bound `proc_runtime *`
   function operands. In compact builds (`CREXX_VM_COMPACT` — **`rxlean`** and
   dynamic **`rxwasm`**), switch dispatch executes directly from immutable
   `segment.binary` with zero `execution_image` allocation.

Neither source form is assumed to be universally faster. Generated performance
depends on compiler transformations, architecture, branch prediction, code
layout, and the cost of locating the next handler. The current Release 1
investigation is tracked in
[`docs/planning/beta-3/notes/vm-dispatch-performance-investigation.md`](https://github.com/adesutherland/CREXX/blob/108257c3d5ecfed961471fc79fa4c955dfd4eb7c/docs/planning/beta-3/notes/vm-dispatch-performance-investigation.md).

### Active-frame and dispatch contracts

Every frame change passes through `VM_ACTIVATE_FRAME` (or its nullable
counterpart). That boundary refreshes the active frame, binary space, module,
execution base, canonical base, constant pool, and locals as one coherent
state change. Debug builds assert that all cached pointers agree with the
active frame. Operand and branch macros consume only that coherent state.

Instructions select their next target through intent macros. Sequential flow
uses `VM_ADVANCE`, canonical indices use `VM_SELECT_INDEX`, and already
resolved execution pointers use `VM_SELECT_POINTER`. Computed-goto and switch
differences stay inside these macros, and handler resolution still happens
before the current handler body completes. For example:

```c
#define VM_ADVANCE(n) do { next_pc = pc + (size_t)(n) + 1; VM_RESOLVE_SELECTED(); } while (0)
#define DISPATCH do { pc = next_pc; if (pending_interrupts && !current_frame->is_interrupt) goto INTERRUPT; VM_DISPATCH_TARGET(); } while (0)
```
`DISPATCH` actively checks the current VM's sole direct pending-interrupt word to
immediately branch into signal exception handling if an error occurred
natively. Internal signal-raising macros stamp `interrupted_pc` with the
faulting instruction before dispatch advances `pc`; breakpoint and
asynchronous interrupts leave it unset so their handlers continue to receive
the next instruction/resume address. The default fallback panic report uses
the stamped address when present to print the module/address and, when
`META_SOURCE_STEP` metadata is present, the closest preceding REXX source line.
Linked images built with source stripping have only the module/address for this
fallback context.
The location is printed whether or not the signal carries a message. If the
fault occurs in a called procedure, the report also prints the immediate
caller's return site using the caller module's retained source metadata. This
lets a runtime-library signal show the authored call site without copying
source text into its payload. These lines diagnose an unhandled signal;
handler delivery and signal identity are unchanged.

Each frozen runtime module may retain a private sparse index over canonical
metadata addresses. `METALOADDATA` uses its first-row offsets, then counts and
projects every same-address record in the original order. Native diagnostics
reuse the last SOURCE_STEP through an address, including clear anchors, while
retaining the separate check that a source belongs to the physical procedure.
This does not change Rexx `sourceinfo`'s first eligible record at an address.
The index holds offsets rather than copied payloads and is released with its
module. Ineligible chains or allocation refusal retain the canonical search;
there is no new RXBIN format, external sidecar or signal behavior.

VM signal codes 1 through 31 map to the non-sign `sig_atomic_t` mask bits 0
through 30. `RXSIGNAL_MAX` is a sentinel and has no mask bit. All producers and
consumers use the validated `rxsignal_mask()` helper, and the interrupt scan
stops before the sentinel bit; this keeps invalid codes from shifting by a
negative count or into the signed high bit.

`INTERRUPT` is the internal dispatch target used by this macro, not a source
instruction. `INULL` and `IUNKNOWN` are runtime sentinel handlers that raise
`UNKNOWN_INSTRUCTION`; `rxas` intentionally rejects all three names as source
mnemonics.

### Handler definitions and placement policy

Every public opcode handler and both runtime sentinels have one semantic
definition behind `RXVM_HANDLER(...)`. The definitions are split by concern
across `rxvmhandlers_core.inc`, `rxvmhandlers_control.inc`,
`rxvmhandlers_numeric.inc`, `rxvmhandlers_string.inc`,
`rxvmhandlers_system.inc`, and `rxvmhandlers_channel.inc`; `run()` no longer
owns a second copy of any handler body. A definition keeps the
instruction-entry/debug code and its implementation together.

The definition files are expanded twice. At file scope they produce
force-noinline `rxvm_handler_NAME(rxvm_handler_state *)` functions. Inside the
dispatch owner, handlers selected inline by `rxvmhandlerpolicy.h` expand the
same implementation body directly. The internal lowering of outlined handlers
is compiler-specific because Clang and GCC generated materially different hot
dispatch from the same source:

- Clang emits only the selected inline switch cases or computed-goto labels.
  All outlined public identities share one cold owner entry and function table.
  That edge snapshots scalar values into `rxvm_handler_state`, invokes the
  selected handler through a cold no-inline trampoline, and commits the result.
- Real GCC retains the R2 per-identity label/case and direct outlined call with
  the pointer facade. GCC optimizes that shape better than the shared-cold form;
  using the Clang repair under GCC reverses the measured benefit.

Both forms return the same small `rxvm_handler_result`: normal dispatch,
interrupt dispatch, interrupted-instruction resume, interrupt-table OOM, or
terminal cleanup. The Clang snapshot is deliberately value-based because the
earlier pointer-rich facade made owner locals addressable whenever any outlined
handler was reachable, changing Clang register allocation and stack shape even
when no outlined handler ran. The all-inline panel preserves the exact R2
pointer-facade source shape so compiler heuristics and generated owner layout do
not move merely because dead facade scaffolding was deleted; the optimizer
eliminates that facade and no shared function table or trampoline is emitted.

In the Clang shared-cold form, threaded dispatch obtains an outlined public
opcode from the immutable canonical image because its execution-image
instruction cell contains a handler address; switch dispatch reads the numeric
execution-image opcode. Label ownership, interrupt polling and final dispatch
remain in `run()` in every lowering.

The CMake cache setting `CREXX_VM_HANDLER_PANEL` selects the internal build
shape:

- `profile-20` (the provisional product default) expands the frozen 20%
  prefix while honoring the never-inline ledger;
- `all-inline` expands every handler inside `run()` and remains the literal
  source-shape/performance control;
- `all-outline` calls every handler, providing the minimum-owner/maximum-call
  control;
- `profile-5`, `profile-10`, `profile-15`, `profile-20` and `profile-30`
  expand successive prefixes of the frozen Apple public-handler heat ranking;
  and
- `max-eligible` expands every normal eligible handler while keeping the
  reviewed host-bound, reserved and sentinel classes callable.

Every handler has one central tier rather than one definition per panel. The
`NEVER` class covers provider channels, sockets, console I/O,
clocks/environment access, file I/O and dynamic module loading. It is a reviewed code-
placement attribute: literal `all-inline` deliberately ignores it to remain
the exact equivalence control, while every profile and `max-eligible` honors
it. A later profile can justify an explicit tier change, but a percentage
threshold cannot silently override it.

The `RXAS 1.0` table has 530 dense opcode slots (`OP_MAX_INSTRUCTIONS = 530`),
including the two reserved runtime sentinels (`INULL` and `IUNKNOWN`), plus the
owner-internal `INTERRUPT` target. `INTERRUPT` has an explicit owner-only,
always-inline tier.

The panel setting changes no RXAS/RXBIN encoding or public/plugin ABI. Adrian
selected common `profile-20` as the provisional product default after the R5
Apple comparison. Existing CMake build directories keep their cached panel; use
a fresh build tree or set `-DCREXX_VM_HANDLER_PANEL=...` explicitly when
comparing handler placement profiles.

The complete sequence of accepted and rejected source shapes, the Clang/GCC
code-generation differences, and the current rules for preserving maximum
observed C optimisation are recorded in the
[VM and C Compiler Optimisation Report](https://github.com/adesutherland/CREXX/blob/108257c3d5ecfed961471fc79fa4c955dfd4eb7c/docs/planning/release-1/vm-c-compiler-optimisation-report-2026-08-09.md).

Load-time superinstruction rewriting (`PRIVATE_R1_RELINK` and
`PRIVATE_R2_COPYATTR1`) was retired in `RXVM-CLEANUP-01`: the two patterns were
superseded by direct two-tier register borrowing (`LINK` / `ATTRLINK` /
`REFLINK` + `ATTRGET*` / `ATTRSET*`), were completely bypassed by automatic
`--jit` and `rxforge`, and prevented zero-copy `segment.binary` execution in
compact `CREXX_VM_COMPACT` (`rxlean` / `rxwasm`) builds. Non-rewriting runtime
inline caches on `RESOLVEMETHOD` and `RESOLVEFACTORY` remain active.

### Instruction Flow Example
The assembler passes operands inline sequentially in the binary array. A
handler definition is written once and the placement policy supplies its
dispatch label/case:
```c
RXVM_HANDLER(IADD_REG_REG_REG,
    VM_ADVANCE(3)
    DEBUG("TRACE - IADD R%lu,R%lu,R%lu\n", REG_IDX(1),
          REG_IDX(2), REG_IDX(3));
    REG_RETURN_INT(op2RI + op3RI)
    DISPATCH
)
```
In this example:
- `VM_ADVANCE(3)` specifies that this instruction consumes 3 operand blocks.
- `op2RI` grabs the integer struct value mapped to Operand 2.
- `REG_RETURN_INT` maps the result back into the memory of Operand 1.
- `DISPATCH` safely jumps the Program Counter (`pc`) to the next instruction.

`VM_ADVANCE(n)` and `REG_OP(n)` accept any operand position represented by the
opcode signature; handlers are not restricted to the traditional three named
operand aliases.

### Opcode effects inventory

The VM handlers are also the semantic evidence for the machine-readable opcode
effects inventory consumed by RXAS and future data-flow work. The canonical
structural inventory remains `binutils/include/rxops.h`; the complete ordered
semantic sidecar is `binutils/include/rxopeffects.h`; and
`rxop_effects()` in `binutils/rxopmeta.c` exposes their consolidated C API.
Effects cover explicit and implicit register access, proven overwrites,
branch-target operands, calls/returns, aliases, references and storage
lifetimes, possible exceptional transfer, indirect effects and conservative
barriers.

The inventory is an audited contract, not a parser for arbitrary handler C.
Handler-sensitive classifications are checked against the implementations in
this instruction region and representative semantic tests. Every opcode slot
must have an entry. Reserved/internal slots, explicitly conservative entries,
and unknown/out-of-range API queries fail closed: they remain barriers and
offer no kill proof. NR-04 does not change VM execution or serialized RXBIN and
does not enable a new optimizer transformation.

### Private native stem representation

NR-15's `stem*` handlers share `interpreter/rxvmstem.h` in both dispatch modes.
The D2-hybrid representation uses the receiver's ordinary binary buffer for a
versioned little-endian header, 256 bucket heads, and 16-byte
hash/next/generation entries. Ordinary VM attributes own the keys, values, and
default string, so normal deep copy, move, reference lifetime, and destruction
continue to own all string storage. Bucket and next indexes are one-based; zero
is the chain sentinel. Entries stay in insertion order.

The layout is private process-local state, not public ABI and not serialized
into RXBIN. Each runtime receiver is validated for magic, version, exact size,
capacity/count consistency, attribute coverage, and bounded chain traversal.
Allocation-reporting paths commit logical insertion, update, reset, or output
replacement only after their required storage succeeds; reserved private
capacity may remain reusable after a failed insertion. Generation overflow,
capacity overflow, invalid extraction indexes, and corrupt metadata are
translated to VM signals by the shared handler macro.

`stemget2` and `stemset2` hash and compare two string registers with one `.`
separator without constructing a hit/miss key. `stemset2` constructs the
canonical joined key once, and only after absence is proved. Compiler direct
lowering is intentionally limited to proved simple-storage concrete
`rxfnsb.stem` receivers; complex or reference-sensitive receiver shapes keep
the normal method path, whose library body invokes the same native operations.

`interpreter/rxvminstrument.h` is the compile-time instrumentation contract for
both VM modes. A backend can observe VM begin/end, instruction begin plus
retire or terminal, frame activation, call/return transitions, and interrupt
selection/entry/resume/terminal paths using canonical module/instruction
coordinates. The contract also exposes native-call boundaries and module-set
changes needed by callable profiling. With no backend selected, every hook
preprocesses to a no-op and does not evaluate its arguments, branch, access
state, or call a function.

### Timing/count profiling

`CREXX_VM_PROFILING` selects the timing/count instrumentation backend for a
dedicated VM build. The option is off by default, so ordinary builds retain the
fully preprocessed no-op hook contract. Configure a Release profiling build
with:

```sh
cmake -S . -B cmake-build-profile \
  -DCMAKE_BUILD_TYPE=Release \
  -DCREXX_VM_PROFILING=ON
cmake --build cmake-build-profile --config Release \
  --target rxvm rxbvm rxtvm rxvme rxbvme rxseq
```

Omit `rxtvm` when the configured compiler does not support GNU-style
labels-as-values (notably MSVC).

The command-line surface is compiled into compiler-selected `rxvm`, concrete
`rxbvm`, optional concrete `rxtvm`, and the embedded-standard-library variants
`rxvme` and `rxbvme`. Timing profiling remains off at
runtime until `--profile`, `--profile=timing`, or `--profile-output` is passed.
`--profile=counts` selects the same diagnostic census with clock reads disabled
and all timing fields zero, so repeated counts-only reports are deterministic.
By default the report is written as a human-readable table to standard error.
Use `--profile-output file` or `--profile-output=file` to write it to a file.
An output filename ending in `.csv`, case-insensitively, selects CSV; every
other filename selects the table format. The output option also enables
profiling.
Profiling options are parsed before the first RXBIN filename; ordinary program
arguments continue to follow `-a`.

```sh
rxvm --profile program.rxbin
rxvm --profile-output profile.txt program.rxbin
rxbvm --profile-output profile.csv program.rxbin
rxvm --profile=counts --profile-output counts.csv program.rxbin
```

The instruction table measures monotonic wall time from instruction entry to
retire or terminal. The transition table measures retire to the next
instruction entry and distinguishes same-frame sequential/branch transitions,
call frame entry, return frame exit, interrupt entry/resume, external entry,
and termination.

Each instruction row also reports the effective handler placement as
`inline`, `outline`, or `mixed`. Profiling records placement at the actual
handler-entry boundary while retaining canonical public-opcode timing/count
attribution, so a private fused handler cannot silently inherit an incorrect
label from its serialized opcode. `mixed` means the same canonical opcode was
observed through both placements. CSV schema 5 writes this in the existing
`value` column; ordinary profiling-off builds still preprocess the added hook
argument away without evaluating it.

The same report contains procedure/method and call-mechanics tables. Callable
names, return types, and argument signatures come from `META_FUNC`; a
module/procedure fallback is used for older binaries without that record. The
procedure table classifies runtime rows as procedure, method, factory, or
native and reports calls, normally completed calls, calls discarded by an
exceptional unwind, elapsed call time, inclusive body time, and self time.
Rows are sorted by elapsed time (native total for native rows). Inclusive body
time includes nested bytecode calls, so rows overlap; self time does not.
Each bytecode row also reports `native_child`, the observed native-call time
removed from self time. It is already inside inclusive body time and must not
be added to elapsed time.
Inlined calls have no runtime frame and therefore remain attributed to their
containing procedure rather than appearing as separate rows.

For bytecode calls, the normal-return boundaries are:

```text
caller call-instruction entry
    -> callee first-instruction entry       entry overhead
    -> callee return-instruction entry      inclusive body
    -> caller next-instruction entry        exit overhead
```

Elapsed time covers the whole outer span. These are observed VM call-mechanics
spans, not an estimate of the speed-up from inlining. External entry and
terminal return are measured against their nearest available VM boundary.
Dynamic calls are attributed to the concrete runtime procedure.

The same profiling-only backend also records the NR-05 dynamic call census at
authoritative VM boundaries. It distinguishes direct/dynamic bytecode and
native calls, external/root entry, signal-handler entry, failed/unresolved
attempts, exact actual arity, callable metadata kind, and fresh/reused/no-child
frame disposition. `RET_REG` records its value copy in `ret_reg_copy`; the
reserved legacy local-move counter remains zero. Void, ignored, immediate,
terminal, and unwind domains
remain distinct. `RESOLVEMETHOD` and `RESOLVEFACTORY` record
attempt/success/failure separately from the later `DCALL`.

Call-window attribution uses a dynamic backward slice of the executed
straight-line trace, not source names or adjacency. The NR-04
`rxop_effects()` kill/flow facts stop the slice at proven
definitions. Reached `LINKARG` / `LINKARGS` operations are call-window bindings
and reached whole-value `COPY_REG_REG` definitions are defensive
argument copies. All remaining executed copies stay unclassified. The cold
signal paths report discarded frames and restored bytecode/native call windows
without changing the restoration algorithm.
Reference cleanup records work at the existing retirement boundary. A flagged
frame accumulates its owned roots and recursive physical attribute visits
locally, then publishes the counts once under the retiring frame's profile ID.
Standalone lifetime ends also contribute to run totals. See the
[profiling guide](../books/crexx_programming_guide/profiling.md#reading-the-table-report)
for the distinction between logical extent, physical capacity and actual
reference releases.

Native plugin calls are listed with call count and total time around
`rxvm_callfunc`. Body/self and entry/exit breakdowns are intentionally omitted
because the VM cannot observe the native implementation's internal phases.
Native time remains part of its calling instruction's instruction timing, but
is removed from the bytecode caller's self time to avoid double attribution in
the procedure view. The instruction, transition, and procedure sections are
overlapping views and must not be summed together.

Every retired hot-loop instruction also increments the interrupt-poll count.
Taken interrupt scans and the mechanics from selection to the first handler
instruction, resume, or terminal outcome are reported as sub-phases. These
sub-phases overlap the complete interrupt transition time and must not be added
to it. The no-pending poll itself remains inside ordinary transition time; the
profiler intentionally does not add another pair of timer reads around that
check.

CSV output retains the original columns in their original order and identifies
the format as schema version 5. Schema 5 preserves the same 24-column header:

```text
section,name,value,id,count,total_ns,average_ns,min_ns,max_ns,percent,selected,entries,resumes,terminals,module,kind,completed,unwound,return_type,args,bytes,max_bytes,high_water,status
```

Procedure rows use `value` to distinguish `elapsed`, `inclusive_body`, `self`,
`native_child`, `entry_overhead`, `exit_overhead`, and `native_total` metrics.
There are multiple metric rows per bytecode callable rather than one
denormalized row.

Schema 5 retains all schema-4 rows and adds explicit per-domain `status` rows,
`value_operation` rows for whole-value/typed transfer and teardown helpers,
`frame_entry` rows split by fresh/reused frame source, and canonical `branch`
site rows. For a branch row, `selected`, `entries`, `resumes`, and `terminals`
carry taken, fall-through, same-module backward-target, and cross-module-target
counts. For a frame-entry row, `id` carries phase units. Schema-5-aware readers
must continue to accept schema 4 and treat these new domains as unavailable
rather than fabricating zeroes.

Schema 4 retained the schema-3 `allocation` rows and added
`census` aggregates, exact `call` rows,
`return` placement, `dynamic` selection,
`mechanics` attribution, and `unwind` restoration rows.
For `call` rows only, the existing `bytes`,
`max_bytes`, and `high_water` columns carry setup swaps,
normal restoration swaps, and defensive argument copies. Summary and row
status expose overflow or degraded tracking; zero-count categories are
retained.

The allocation counters are private profiling instrumentation, active only
between profile begin/end, and count successful requests rather than live
heap:

- `frame_blocks` counts fresh combined frame/pointer/local-value blocks;
  `frame_activations` counts fresh plus recycled activations, records maximum
  simultaneous active frames in `high_water`, and `frame_reuses` identifies
  recycler hits;
- `standalone_values` counts successful `value_f()` allocations;
  `attribute_value_blocks` and `attribute_pointer_storage` cover VM-managed
  object-attribute capacity;
- `string_buffers` and `binary_buffers` cover VM value-buffer allocations and
  capacity changes, with successful reallocations charged at their requested
  new capacity;
- `value_slots` totals counted standalone, frame-local/a0, and attribute
  `value` structs. Its byte fields overlap their containing allocation rows by
  design.

The allocation scope excludes loader state, profiler/RXSEQ bookkeeping,
plugin-private/native-payload ownership, reference-lifetime payloads, OS/TLS,
and temporary native conversion storage. Allocation rows carry `complete`,
`overflowed`, or `degraded`; summary rows retain counter overflow plus
procedure/allocation tracking availability. A non-zero active-frame balance
degrades the frame-activation row.

Timing values are raw instrumented wall times. The report includes the minimum
positive adjacent clock-read interval and zero-delta calibration count, but
does not subtract them from short instructions. Compare instruction shares
within equivalent profiled runs rather than treating the values as the
uninstrumented VM's absolute cost. Instruction and transition counters use
fixed per-run arrays; those counter updates perform no allocation, locking,
callbacks, sorting, or output formatting. Allocation accounting itself is
fixed-state TLS-local addition at the existing allocation/frame boundaries.
The procedure activation array is
allocated once per run and grows only if call depth exceeds its current
capacity. Bytecode procedure timing reuses the existing instruction
timestamps; native-call and frame-entry phase timing add dedicated timer reads,
and exceptional stack unwinds add a timestamp outside the ordinary path.

Branch sites use a private hash index of stable row ordinals; reporting retains
first-observation order, and allocation refusal marks the branch census partial.
The complete census still has a separate scalability limit: call-row lookup
scans accumulated rows linearly on each event. Activation traces and
call-window attribution also allocate temporary storage, even when
the VM reuses the underlying bytecode frame. This bookkeeping can strongly
perturb call-heavy programs. It is included in instrumented procedure self and
instruction/transition times; for example, branch-row lookup after the retire
timestamp falls into the following transition. Counts mode removes clock reads,
but retains this census work. Check domain completeness, invalid-event and
overflow status before using counts; these do not establish uninstrumented CPU
shares. Attribute ordinary execution
with profiling-off native sampling or a controlled same-input comparison;
neither a hot instruction count nor an instrumented self-time ranking alone
establishes its ordinary CPU contribution.

Do not use an inactive profiling build as the uninstrumented performance
baseline: the enabled backend still contains inexpensive runtime guards. Only
a build configured without `CREXX_VM_PROFILING` has the compile-time no-op
shape.

### Selected bytecode work panel

Use `--profile=panel` with exact callable names from runtime `META_FUNC` and
a CSV output path. A comma-separated filter accepts up to 32 names. Use
the metadata symbol as written, for example `rrxasssa.analysis.reg`.
The corresponding disassembly may put a section sign before the symbol.
Selection is resolved in the loaded image. A missing name or non-bytecode
match fails before the program root executes.

```sh
rxbvm --profile=panel --profile-select=rrxasssa.analysis.reg \
  --profile-output=work.csv program.rxbin
```

The panel describes one program-root run and its bytecode frames. It
suspends both instruction and VALUE accounting for initializer runs and
nested VM entries. Native plugin implementation internals and other
threads are outside the panel. The panel can observe instrumented VALUE
helpers called by the active root on the same thread. Each selected frame
uses the preassigned callable ID. The current activation supplies its
exclusive work without an accumulated call-row search or per-frame
call-window trace allocation. Call-site and edge rows use keyed lookup.
The build without `CREXX_VM_PROFILING` preprocesses the panel hooks away.

The schema-6 panel uses the existing 24 CSV columns. Normal timing and
census output retain schema 5. The `selected` column holds a one-based
callable ID. `panel_module` maps module IDs to loaded module names.
`entries` and `resumes` hold source module ID and canonical RXBIN word
index. `panel_procedure,entry_coordinate` identifies the selected callee
entry. Separate loaded entries with the same callable name have separate
IDs and coordinates. `panel_call` describes the observed incoming call site,
where zero coordinates denote a root entry. `panel_edge` records actual transfers
at branch sites, including executed switch edges. Its `terminals` and
`high_water` fields hold target module and word index. Procedure/site
work rows overlap by design. `panel_run` and `panel_unattributed`
reconcile selected and remaining dispatches and frame activations.
Compare complete rows and inspect partial or overflowed status before
using counts.

`panel_procedure` reports `recursive_entries` and `max_simultaneous_activations`
in the `count` column. A recursive entry starts while an activation of the
same loaded procedure is still live, including through an intervening callee.
Return and unwind both retire activations. The maximum counts simultaneous
instances of that procedure and includes its first activation. A procedure
called serially can have many calls with zero recursive entries and a maximum
of one. An uncalled procedure reports zero for both metrics.

Entry depth starts at one. `panel_depth` and `panel_invocation` bucket
depth and exclusive dispatches by `bit_length`. Bucket zero means zero
and bucket `n` covers `2^(n-1)` through `2^n-1`. The invocation sample
retains up to eight completed or unwound activations with the most
exclusive instructions, retaining earlier observations on a tie. It
reports eligible and retained totals. It is a tail of exclusive work,
with per-invocation measured transfer bytes and depth, and has no per-call
clock reads.

A bytecode argument mapping binds pointers and transfers no VALUE
payload. The panel observes actual copies made for external entry and
return assignment at those VM boundaries. For ordinary staged arguments
it can additionally prove that a recent whole-VALUE copy's destination
is an actual argument at the same executed call site. The proof window
covers up to eight instructions and 32 actual slots and follows only
admitted copies, pointer swaps and direct call forms. Opaque operations,
unsafe overlaps and other possible copy candidates remain unresolved.
`staged_argument_copy_actual_bytes` is a subset of
`body_copy_candidate_actual_bytes`, which is itself a subset of
`body_copy_actual_bytes`. Use `other_body_copy_actual_bytes` and
`unresolved_copy_candidate_actual_bytes` to see the remaining split.

Logical copy and move sizes count flat string, binary, decimal and
attribute-pointer extents for each observed VALUE helper invocation.
They are estimates. Actual byte rows tally explicit scalar field
assignments, payload transfers at the instrumented seams, successful
binary move/zero-fill operations and relocation copies. A backing
ownership move can have a logical extent with no payload bytes copied.
Binary growth uses requested capacity added and reuse uses the requested
nonzero length that fit existing backing. Binary release records owned
capacity at its release boundary. Reference metrics count visited
owned/active/inactive slots and actual descriptor or payload release
events. Return placement and shape are recorded before retiring the
callee frame. Final recycler teardown is observed in unattributed
resource rows. Native payload copy and finalization hooks are counted as
events, with plugin-private byte volume outside the measured seams. Logical
VALUE estimates apply to the selected procedures. Resource rows usually
appear when an event occurs. An absent row in a complete applicable scope
means zero observed events at those instrumented seams.

In a return row, the shape in the id column uses these values.

| ID | Shape |
|---|---|
| 0 | Empty |
| 1 | Scalar |
| 2 | String |
| 3 | Binary |
| 4 | Decimal |
| 5 | Reference |
| 6 | Object |
| 7 | Native |
| 8 | Compound |

Method lookup reports cache hits, misses, and bypass. Bypass includes a
missing site cache or a graph mismatch that uses the legacy lookup.
Factory lookup reports cached target hits and cached binding hits separately,
along with misses, bypass, and the number of general resolution calls.
A cached binding reuses the binding lookup result while general resolution
can still evaluate providers. These counters describe the VM dispatch caches.
Level L pass-specific caches have their own counters.

#### Measuring a natural loop

Set `CREXX_PROFILE_LOOP=first` or a header offset in RXBIN words relative to
the selected procedure entry. An explicit offset accepts decimal or `0x` hex.
For each selected callable the panel constructs the normal control-flow graph
once from the loaded instructions and opcode metadata. It verifies that the
header dominates each admitted latch, then includes their predecessor paths.
`first` tries the lowest reachable backward target. An unsupported successor
or a selection without a natural loop produces a status row. `loop` rows
use the absolute module word index of the selected header in the `id` column.

Entries, completed backedges, normal exits, returns, unwinds and side entries
are separate counts. Exclusive instructions exclude called procedures. Divide
`completed_cycle_instructions` by `completed_backedges` for mean work on a
completed header-to-header traversal. The final partial iteration contributes
only to the overall instruction count.

`CREXX_PROFILE_LOOP_TIME=0` is the count-only default. Set a power of two
to time roughly one in that many header visits using a reproducible selector.
A sampled span includes callees. At most one loop clock is open per panel run.
`nested_samples_suppressed` reports skipped nested samples. Completed cycles
and exit segments have separate sample counts and elapsed nanoseconds.
Compare duration with the reported clock-pair calibration before interpreting
short intervals. Measure end-to-end elapsed savings in a profiling-off build.

The Level L `target-flow` fixture accepts
`--profile-state RETAINED CHANGED DESCENDING UNUSED_LOCALS PADDING`. It
checks the resulting join values and reports explicit hits and misses from
the flow owner's intern, join, alias-write and replay caches. Vary one axis
at a time. Use a panel on `lltargetflow.state.putid` to measure physical
suffix movement for the same inputs.

### Dynamic instruction-sequence profiles

The same `CREXX_VM_PROFILING` build can extract executed windows of two,
three, or four instructions. This is a separate run mode from timing profiling
and must be given an `.rxseq` output file:

```sh
cmake --build cmake-build-profile --target rxvm rxbvm rxtvm rxseq

rxvm --sequence-count=2 --sequence-output run.rxseq program.rxbin
rxbvm --sequence-count 4 --sequence-output run.rxseq program.rxbin
rxtvm --sequence-count 4 --sequence-output run.rxseq program.rxbin
```

`--profile` and `--sequence-count` are intentionally mutually exclusive.
Ordinary builds configured without `CREXX_VM_PROFILING` contain neither
runtime surface.

The VM records dynamic execution counts against `(module, canonical starting
instruction slot, window length)`. At run start it allocates one 64-bit counter
per expanded instruction slot in every loaded module; the on-disk result is
sparse. A window continues only across actual sequential fall-through
transitions between adjacent canonical instructions in the same module and
frame. A private handler that skips canonical instructions ends the current
window at its first public opcode. Its fallback can extend the window when
the next canonical instruction actually dispatches. Taken branches,
bytecode-frame calls and returns, interrupt entry/resume, external frame
entry, and termination break it. A native call that returns normally remains
within its CALL instruction and can participate in a sequential window. A
branch may be the last instruction in a window, but a window never crosses the
branch when it is taken. Loop iterations increase the recorded site count.

The extractor writes a versioned binary instruction-sequence execution profile.
It starts with the eight-byte `RXSEQBIN` magic. Its fixed 48-byte header uses
little-endian integers and records the format version, header size, sequence
length, VM result, flags, module count, and sparse site count. Each module
record contains a variable-length ID, fixed little-endian 64-bit
expanded-content hash, variable-length instruction size, and a length-prefixed
UTF-8 name. Each site stores `(module ID, start slot, count)` as canonical
unsigned LEB128 values, so common records take only three to five bytes. The
format contains no process-sized integers, native structure padding, or
host-endian fields.

The VM deliberately does not decode or normalise operands in the interpreter
hot loop. It writes only non-zero aggregated sites, so repeated loop executions
increase a 64-bit count rather than increasing the file length.

Run the offline second stage with the same RXBIN module set:

```sh
rxseq run.rxseq program.rxbin library.rxbin
rxseq run.rxseq program.rxbin library.rxbin --output candidates.csv
```

Module argument order does not matter. Every code-bearing profiled module and
every supplied RXBIN module must match one-to-one by exact name, content hash
and instruction size; no input may be reused and extra inputs are rejected.
Repeated identical instances require matching multiplicities. The profile
also records zero-instruction runtime provider entries. Unmatched zero-code
entries need no RXBIN and cannot have sequence sites. Format version 1 has no
native-kind field, so this exemption is based on zero code, not a filename or
verified native identity. If an empty same-name RXBIN is supplied, its hash and
size must still match. Modules with code but no nonzero site still require their
exact RXBIN. Consequently, a capture made with `rxvme` or `rxbvme`
also requires the exact RXBIN image corresponding to its embedded standard
library. Prefer `rxvm`/`rxbvm` with explicit inputs or a single linked image
when a self-contained sequence-analysis workflow is needed.

For each site, `rxseq` decodes the emitted RXBIN instructions and
alpha-renames operands by first occurrence across the whole window. Registers
use `r1`, `r2`, and so on; every other encoded operand (literal, pool
constant, label, or procedure reference) uses `c1`, `c2`, and so on.
Reuse is retained:

```text
IADD_REG_REG_REG(R17,R5,R9) | COPY_REG_REG(R5,R22)
    -> IADD_REG_REG_REG(r1,r2,r3) | COPY_REG_REG(r2,r4)
```

Sites with the same normalised pattern are clustered, and their dynamic counts
are summed. The report includes execution count, static site count, module
count, one concrete mapping/example, and `candidate` status. Operand
normalisation and mapping text are dynamically sized, so candidates are no
longer screened out merely for having more than three distinct symbols. This is only candidate
extraction: control-flow, liveness, aliasing, exceptions, interrupt behaviour,
and other transformation safety must be reviewed separately before defining a
combined opcode or optimiser rule. The table heading also reports the window
length, cluster/site counts, and counter-overflow status. An output name ending
in `.csv`, case-insensitively, selects CSV; otherwise `rxseq` writes the
human-readable report format. Candidate CSV uses:

```text
rank,count,sites,modules,symbols,status,pattern,mapping,example_module,example_start
```

### Frozen PARSE execution

`parseplan` (`RXOP_CAP_CORE`; the earlier `parsewords3`, `parsepos2`, and
`parsewords3d` variants were retired in `ISA-1.0`) executes a compact descriptor from a string constant into a reusable
result vector. Version 1 stores frozen item kinds, store/drop flags, literal
bytes plus character lengths, fixed-width numeric movement, and the declared
item/result counts. Version 2 additionally stores indexed dynamic delimiter and
position references. A reference selects either an earlier completed capture
or an external operand that compiler-generated code placed temporarily after
the public result slots. The handler consumes those values without textual
plan decoding and shrinks the vector to its public result count on success.
In the 12-byte version-2 header, byte 10 bit 0 selects the Classic numeric
position error policy; all other bits of byte 10 and byte 11 must be zero.
Version-1 plans have no policy flag.

The handler bounds-checks the header, reference indexes, and every item; rejects
trailing or structurally inconsistent data with `INVALID_ARGUMENTS`; and raises
`CLASSIC_SYNTAX` with `RXC-LC-26.4` for an invalid dynamic numeric position
when the policy bit is set. An unflagged version-2 plan retains
`CONVERSION_ERROR`. Counted numeric operands must be whole strings; an embedded
NUL cannot terminate a valid prefix and hide a suffix. It uses Unicode code-point
positions in UTF builds and byte positions under NUTF8. There is no load-time
cache: the opcode and native cursor use one private kernel with owned,
fully checked per-invocation execution state.
For a backward relative control without a literal-pattern anchor, the pending
field is stored from its capture start while the next field begins at the
moved cursor. A backward control using a literal-pattern anchor retains the
pattern's capture start. These distinct cursor rules are covered by the
compiled PARSE regression and frozen-plan linked-image contract.

Compiler eligibility remains fail-closed: every supported compiled `PARSE`/`ARG`
form lowers through `parseplan` (paired with a zero-heap stack workspace,
decoded-plan cache, and ASCII word/positional fast path in `rxvmparse.c`),
including logging/TRACE and explicit `INTO`. Ordered source-level assignments remain
outside the VM primitive, preserving repeated targets, source aliases, trimming,
and TRACE source metadata. There is no runtime textual PARSE executor.

### Native PARSE cursor

**Development interface; locally qualified in normal Debug and focused Apple
ASan. Real platform proof remains open.** The
built-in VM service `.rxparse..cursor(source=.string, plan=.binary)` exposes the
same packed kernel incrementally: v1/v2 retain their existing contracts, and
v3 supplies raw section matching for ordered higher-level consumers. Both
factory arguments are required.
Native RXPA bindings provide its factory/method dispatch, metadata and resource
lifetime; parsing belongs to the shared VM kernel. The service is mandatory core
code, including CLI/embedded and constructorless static registration, rather
than an optional or dynamically loaded plugin. Field/Input checkpoints let a
consumer perform visible writes before later live operand reads; this is a
correctness boundary, not a speed claim. It accepts a compiled descriptor, not
template source. This prerequisite does not implement the research compiler's
C PARSE/ARG source integration.

`next() -> .int` returns `0` Done, `1` Field or `2` Input. For a Field,
`item() -> .int` gives its 1-based packed target item and `slot() -> .int` its
1-based stored-result index; a drop has slot zero. `text() -> .string` lazily
returns a fresh owned text copy. Process the field before calling `next()`
again, which acknowledges it. Ignoring a drop requires no text allocation or
target write. Completion follows the packed descriptor: it is not necessarily
completion of an authored Classic template section. Higher-level consumers own
section normalization and ordered visible assignments.

V3 is cursor-only: the `parseplan` opcode refuses it. Its 12-byte header and
literal/numeric/external payload layouts follow v2, but kind 1 denotes a raw
section. Kind 6, numeric-overlay flags and captured-reference flags are invalid;
adjacent section targets are invalid. Source positions are codepoints in UTF8
builds, and the existing byte units under NUTF8. The kernel tracks the preceding
match's start/end: relative controls start at the former, ordinary captures at
the latter. Backward/equal numeric controls capture the suffix before moving;
an empty or missing pattern consumes the remaining section. Every control,
including targetless controls, updates this state and requests its dynamic
operand at the actual transition. Existing v1/v2/direct instruction behavior is
unchanged. The exact versioned layout/transitions and independent controls are
documented in the [section contract](../../research/level-l/compilers/doc/levelc-architecture.md#proposed-c-parse-integration).
Word/blank policy and pool/TRACE/source policy remain outside the generic VM
matcher; Classic consumers reuse their shared B character scanner.

For an Input, `item()` identifies that physical dynamic occurrence and `slot()`
its 1-based external-operand index. Call `supply(text=.string) -> .void` exactly
once before `next()`. Supply snapshots/converts the value, clears the event and
returns the cursor to Ready. Distinct occurrences request independently even
when their slot repeats; internal lookahead cannot read future values early.
Earlier completed packed fields precede later Input, while an Input needed to
finish a pending field precedes that field. Captured-reference operands resolve
inside the kernel only after their capture is complete.

`text()` is valid only for Field. Wrong-phase `next`, `text` or `supply` raises
`INVALID_ARGUMENTS` and makes a live Ready/Field/Input cursor Failed. Done,
Failed and Closed remain terminal; Done's `next()` repeatedly returns zero.
`item()`/`slot()` do not advance: they return zero in Ready/Done/Closed and retain
the failing IDs in Failed. `close() -> .void` is nonraising/idempotent for a
successfully constructed current-VM cursor and clears those IDs. Normal
uninitialized, forged or foreign-receiver guards still apply.

Source, plan and supplied operand storage is owned; no borrowed RXPA handle or
string view survives a native call. Returned text survives later events, source
mutation and close. Copying a cursor aliases one session-affine resource rather
than cloning execution; closing any alias closes them all. Independent cursors
can interleave. Explicitly close on normal and error paths; last-owner/VM
finalization is fallback cleanup, without a prompt lexical-finalization promise.
A failed factory publishes no initialized cursor: preserve its original failure
and do not mask it by calling a method on the unconstructed result.

The factory validates the complete plan/source before publication or any event:
nonzero item count, version/flags, boundaries/counts, exact trailing length,
literal text/counts and external/completed-capture indexes. Malformed plans,
protocol misuse and forged/foreign receivers raise `INVALID_ARGUMENTS`; an
uninitialized receiver raises `OBJECT_NOT_INITIALIZED`. Invalid Unicode raises
`UNICODE_ERROR`, unrepresentable storage extents/products `OUT_OF_RANGE`, and
allocation/publication failures `FAILURE`. Dynamic numeric failures retain the
v2 policy described above, leave earlier acknowledged writes visible and stop
later events. Consumer-side pool failures remain the consumer's event to
preserve after closing its constructed cursor.

Unicode builds retain strict UTF8/codepoint units; NUTF8 retains byte units.
State owns source/plan copies, bounded item/capture data, active operands and an
O(codepoints) offset index for non-ASCII Unicode input. Existing 16-bit descriptor
counts, 32-bit literal counts and checked native sizes bound representation;
there is no new configurable work/space quota. Native calls retain existing
allocation/OOM and interruption limits, with dispatch HALT checks between calls.
Local constructorless static smoke and kernel-only NUTF8 tests do not establish
real 31-bit/CMS/TSO/Windows runtime qualification. Apple LeakSanitizer is
unsupported; Linux LeakSanitizer and hosted proof remain unverified. See the
[owning contract](../../research/level-l/compilers/doc/levelc-architecture.md#proposed-parse-cursor-contract)
and [qualification limits](../../research/level-l/compilers/doc/levelc-conformance.md#qualification-limits).

### Pooled float operands

As of `rxbin` format `002` and later, float literals are loaded from the constant pool
instead of being stored inline in operand slots. The bytecode still keeps the
same instruction formats (`FMT_F`, `FMT_R_F`, `FMT_R_R_F`, etc.), but the
operand slot now contains an index into a `FLOAT_CONST` record in
`const_pool`, and the interpreter resolves that record when a float operand is
read.

The RXBIN 009 loader decodes the `RXQ9` halfword instruction stream into
`bin_code[]` and builds the native constant pool before `run()` starts.
Graph operands remain dense graph IDs. The compact `rxnano` VM executes
directly from the same image. See the [container layout](RXBIN_SEMANTIC_GRAPH.md)
for the alignment and compression rules.

## 4. Current Interface Dispatch in the VM

The current Level B interface runtime slice adds these VM-facing pieces on top
of the older object model:

- `OBJTYPE_REG_STRING` uses its serialized type ID to store one immutable
  `RxGraphTypeRef *` on an object value
- `RESOLVEMETHOD_REG_REG_STRING` uses its member ID, the receiver descriptor's
  dense dispatch row, the graph's bound callable array and a two-way
  generation-guarded instruction-site cache
- `RESOLVEFACTORY_REG_STRING_REG` uses its factory-bucket ID and a cached bound
  provider range; a single-provider/no-match bucket has a direct-target path
- `TYPEOF_REG_REG` returns the canonical source type name of an object value
- `ISTYPE_REG_REG_STRING` tests an object value against an interface, class,
  or `.object`
- `CHECKTYPE_REG_STRING` raises `CONVERSION_ERROR` on a failed object cast

`resolvemethod` and `resolvefactory` both return a `proc_runtime *` in a normal
register, and the existing `dcall` path performs the actual invocation. Human
RXAS/RXDAS uses callable descriptors (`rxsig1|name|return_type|args`), but a
linked 009 instruction carries a numeric graph member/factory ID. Signatures
are validated while the graph and bindings are built, not reparsed on the
sealed success path.

### Current `resolvemethod` semantics

The current graph fast path is:

- every graph callable is resolved to `proc_runtime *` once during a semantic-
  generation binding rebuild
- the receiver descriptor provides a dense member-to-callable row, and the
  callable ID indexes the bound target array
- a two-way site cache is keyed by receiver descriptor and semantic generation
- if a concrete `class.member` procedure exists, that wins
- otherwise, if the interface member kind is `method final`, the VM binds the
  interface's emitted default-body procedure instead
- cross-graph/native compatibility may still use the legacy sorted registry,
  but the sealed numeric path does not

### Current `resolvefactory` semantics

The current graph fast path is:

- it handles both the default `*` interface factory surface and named factory
  selectors
- each factory ID indexes a prebound provider range; every row contains the
  concrete class name, factory target, optional match target and match-required
  flag
- the instruction-site cache retains that binding across calls and is cleared
  by semantic-generation mismatch
- a one-provider bucket with no explicit `match` returns its direct target
  without running the general scoring loop
- `resolvefactory` calls the effective `match` on every candidate with the same
  argument list that will later be passed to the selected factory, even when
  only one candidate exists
- if a candidate has no explicit `match`, the VM behaves as if it had an
  implicit `match` returning `1`
- candidates scoring `<= 0` are rejected
- the highest positive score wins
- ties are broken alphabetically by fully qualified concrete class name
- if no provider exists, the VM raises `FUNCTION_NOT_FOUND`

Graph construction matches source-short and canonical class-type spellings in
factory signatures. This prevents a valid source descriptor from creating a
duplicate providerless factory bucket during RXAS/RXLINK remapping. The
standalone graph harness audits the numeric IDs embedded in executable
instructions in addition to measuring a known-valid bucket.

Runtime module loading matters here as well. `METALOADMODULE` marks the
VM link state dirty and immediately calls `rxvm_link()` after a successful
load, so later `resolvefactory`, `resolvemethod`, and direct imported calls can
see the new provider without an automatic filesystem sweep.

The `crexx` driver keeps bare `-l` names as packaged libraries below
`CREXX_HOME/bin`, but any `-l` value containing `/` or `\\` is an exact path.
Late-loading applications should pass the intended `.rxbin` filename to
`loadmodule()` explicitly; neither the driver regression nor the VM late-load
path searches user-controlled directories for a provider.

## 5. Production Automatic JIT and `rxforge` Ahead-of-Time Compilation (`RXFORGE-01`)

Both `rxtvm` (direct-threaded) and `rxbvm` (portable switch dispatch), together
with `rxvm`, `rxvme`, `rxbvme`, `rxvml`, and `rxbvml` (in ordinary non-profiling,
multi-threaded builds) and single-threaded `librxlean_forge.a`
(`CREXX_VM_FORGE_RUNTIME=1`), embed the pure-C11 bytecode-to-SSA runtime and
static forged-package binder under `interpreter/jit/`:

- **Core runtime (`rxvm_jit_auto.h`, `rxvm_jit_auto.c`, `rxvm_jit_loader.c`)**:
  pure C11 with zero LLVM link dependency. External `.rxnative` sidecar probing,
  `dlopen` sidecar loading, `--native`, `--no-native`, and `--compile-aot` are
  retired (`RXFORGE-01`). When neither `--jit` nor a statically registered
  `rxvm_forge_package_v1` package is active, `jit_auto == NULL` and steady-state
  interpretation pays only a predictable null-pointer check on taken backward
  branches and calls. During native execution, `ctx->reaper.jit_pin_depth` pins
  the periodic frame reaper so lazy warm frames and unboxed local `value` slots
  remain undisturbed.
- **Target-neutral 32-bit/64-bit `rxvm_auto_runtime_abi`**: all fixed-width
  scalar fields (`num_ctx`, `fast_dec_lim`, `is_builtin_mc`, `trace_mask`, and
  the `pure_cache` arrays) occupy identical byte offsets (`0..65623`) on both
  64-bit native hosts and 32-bit `wasm32`, while pointer-sized fields begin at
  `RXVM_AUTO_ABI_PTR_BASE_OFFSET` (`65624`) and scale by `lay.ptr_size` (`4` or
  `8`). Runtime helpers are exported as direct C symbols (`rxvm_auto_cb_*`),
  eliminating dynamic callback-table binding.
- **Bound RXPA calls** use a procedure ordinal in the caller's module. JIT
  and forged code pass live boxed cells, including links and counted argument
  windows, through the interpreter's diagnostic and invocation boundary.
  Ordinary returns stay in generated code. A synchronous fault identifies the
  call and continues at its successor after delivery. The checked submission
  service `rxinvoke.invoke` enters the interpreter before invoking the provider
  so it can initialize and run a bytecode child exactly once.
- **Dynamic calls** enter an available compiled body after module initialization.
  `DCALL` captures the argument count once and uses the same checked argument
  window as a counted direct call. An unsupported window falls back to the VM.
- **Optional LLVM ORC backend (`rxvm_jit_orc` / `librxvm_jit_orc`)**: controlled
  by `-DCREXX_ENABLE_JIT=AUTO|ON|OFF` (`AUTO` enables it on Darwin/Linux when
  `LLVM` is installed and sanitizers/profiling/single-thread mode are inactive;
  links LLVM `WebAssembly` and `object` components when available for
  cross-target `wasm32` object and GNU static-archive emission). Loaded lazily
  via `dlopen()` strictly from the directory adjacent to the running VM or
  `rxforge` executable (`exefqname()`), never from `cwd` or untrusted search
  paths. If absent, runtime JIT falls back silently to bytecode interpretation.
- **Runtime JIT CLI / Environment**:
  - `--jit` (or `CREXX_RXVM_JIT=auto`): enables hotness tracking, background ORC
    compilation, pure-function memoization, and content-addressed `.o` caching
    (`CREXX_RXVM_JIT_CACHE`, disabled with `0`/`off`).
  - `--no-jit` (or `CREXX_RXVM_JIT=0`): disables runtime JIT compilation and
    bypasses pre-forged native entries (forcing pure bytecode interpretation).
- **Native Forge in [hosted builds](../QA.md#reusing-build-inputs)**. The
  workflow sets `CREXX_QA_FORGE_CPU=x86-64` for x64 runners. For native AOT
  emission this keeps the OS and ABI and clears builder-specific CPU features.
  Forge confirms the selected target on standard error after writing each
  object. Other nonempty values and an incompatible native target fail
  emission. An unset or empty value preserves the local host selection.
  This setting leaves runtime JIT and WebAssembly unchanged.
- **Pre-Forged Standard Library Static Archives (`librxstdlib_forge.a` &
  `librxstdlib_forge_wasm.a`)**:
  - Built during the SDK build via `rxforge --emit-lib` over the 7 shipped
    standard-library packages (`library`, `classlib`, `classlib_native`,
    `rxfnsc`, `rxfnsg`, `rxfnsl`, `rexxscript` — 3,942 procedures, deterministic
    per-package archive members `library.o` .. `rexxscript.o` and
    `library.wasm.o` .. `rexxscript.wasm.o` using reserved procedure ID slots
    `8192..16383`).
  - Each `rxvm_forge_package_v1` object embeds both the raw `RXBIN` module image
    (for metadata, constant pools, reflection, and signal/trace deopt) and
    precompiled `rxvm_auto_fn` machine functions matched by 128-bit FNV-1a
    per-module digest and `rxvm_auto_layout`.
  - `rxvme` links `librxstdlib_forge.a` (`LINK_CREXX_FORGE_STDLIB=1`) directly,
    executing standard-library BIFs as native machine code from call 1 with zero
    sidecar files or runtime JIT warm-up.
- **Standalone `rxforge` AOT Compiler (`interpreter/rxforgemain.c`,
  `interpreter/rxvmforge_entry.c`, `crexx --forge [--lean] [--target=wasm32]`)**:
  - `rxforge [options] <app.rxbin> [extra.rxbin ...] -o <output>` (or
    `crexx --forge [--lean] [--target=wasm32] <src.rexx>`) compiles RXBIN closures,
    lowering string/decimal/binary constants directly into deduplicated `.rodata`
    globals (`rxvm_auto_cb_load_rodata_str`) and matching modules via 32/64-bit
    architecture-neutral constant-pool ordinal digests, into:
    1. **Standalone zero-LLVM native executables** (default): emits `app.o`
       containing `rxvm_forge_pkg_app` plus an LLVM-generated `main` calling
       `rxvm_forge_entry_main()`, automatically discovers required static RXPA
       plugin archives from `META_PROVIDER` records, and links against
       `librxstdlib_forge.a` + `librxvml.a` (or compact single-threaded
       `librxlean_forge.a` with `--lean`), allowing the host linker to
       dead-strip unused stdlib packages automatically.
    2. **Standalone WebAssembly & pure-WASI executables** (`--target=wasm32`,
       paired with `ports/ui-web-wasm` `librxlean_forge_wasm.a` +
       `librxstdlib_forge_wasm.a`): links `-o app.js` (CLI/Node), `-o app.mjs`
       (ES6 modularized Browser / Web Worker / Node factory), or `-o app.wasm`
       (100% pure zero-JS `wasi_snapshot_preview1` binary via `-sPURE_WASI=1`).
    3. **Relocatable native or `wasm32` objects and static archives**
       (`--emit-obj`, `--emit-lib`, `--target=native|wasm32`, `-O0..-O3`),
       producing standard native PIC objects or V8-validatable
       `wasm32-unknown-emscripten` relocatable WASM objects/archives with
       inline WASM `i64` 62-bit decimal and `f64` float lowering.
  - With `-s`, closed native snapshots compact each shared constant pool
    after removing unused bytecode. Retained operands, procedures, exposures,
    initializers and observable metadata keep their targets. Graph IDs remain
    independent of pool offsets. The forge builder owns the relocated copy
    and keeps the original literals alive through object emission. If a pool
    cannot be validated or copied, it remains intact.
  - AOT selection and stripping share a walk from the program entry,
    initializers and task targets. Reachable dynamic calls add interface and
    provider targets. Each reachable RXG8 method selector adds its dispatch
    targets across receiver types. A graph's callable table alone does not
    establish reachability. Procedure enumeration, runtime module loading
    and checked invocation by name keep all interpreter continuations.
    Exact address-based metadata lookup also preserves code positions.
  - Before native entry is available, the VM needs complete bodies for
    each initializer, each primary and auxiliary task entry and their
    transitive callees. Other procedures in those modules remain eligible.
    After initialization, an interpreted caller can enter a compact direct
    callee with fixed arguments or a proven count. The count must come from
    a local integer load in the same block, with no alternate entry or
    intervening change. The entire window must fit in owned locals and
    supply every written formal, with at most 32 arguments. Unknown counts,
    omitted written arguments and indirect entries retain fallback code.
  - A stripped program still binds its required native entries with runtime
    compilation disabled. A compact entry polls before guest work. At entry
    and subsequent polls the VM consumes ignored events in signal order and
    continues at the selected native instruction. A selected non-ignored
    event survives frame reconstruction and transfers to VM delivery.
  - The decoder marks VM helpers that finish all valid inputs synchronously.
    A stripped body retains the instruction and operands for fault replay.
    A populated destination or a repeated register uses the interpreter's
    write order. For example, `STOI` and `STRLEN` update the integer component,
    `ISTYPE` resets its destination before testing the receiver, and
    `REFVALID` and `REFSAME` read the references before resetting the result.
    Decimal comparisons replace reference and native payloads through
    `set_int`. Formatting and extraction write only their result components.
    A paired `ATTRLINK` stays next to `REFMAKE` for the owner check.
  - A native caller can shed its counted-call continuation when the same
    local count proof at the original call address shows that the argument
    window fits. This applies to direct calls and bound RXPA calls. The
    generated count guard stays in place. A runtime count, an alternate
    entry, a possible intervening write or a count above 32 keeps the full
    continuation. Failure to obtain the proof also keeps it.
    A callee that can return through the interpreter still requires the
    caller chain, even with a proven count. Examples include an omitted
    writable argument and a cold callee that uses `LINKARG`. Stem helpers
    and unclassified helpers also keep their complete continuations.
    Moving a retained procedure translates its linear, open-hash
    and ACPH table targets and the corresponding native switch and poll PCs.
    Only dispatch operands use the translated pool record. A raw binary
    operand or metadata alias keeps its original bytes. If a table layout or
    local target cannot be verified, the module keeps its original layout.
    Reachable resuming handlers preserve the interpreter call chain.
    Ancestor `SIGCATCH` and `SIGBR`
    unwind to the handler, so native descendants can compact. The VM replays
    retained checks such as `ICHKRNG`. For removed instructions, compact
    native guards identify the signal and the procedure's diagnostic anchor.
    Integer overflow commits its wrapped result before delivery. Primitive
    bounds violations remain terminal VM errors. Polls and ordinary JIT
    execution use plain addresses. The private v5 ORC entry point prevents
    older backends from reading a guard identifier as a bytecode address.
  - A synchronous cold call runs bytecode below a sentinel for the suspended
    native caller. A branch handler in this subtree unwinds locally, so the
    native caller can finish even if its bytecode continuation was stripped.
    An outer handler, a resuming call or an unhandled signal requires the VM
    to reconstruct the native frames. Each dispatcher temporarily owns the
    pending mask for the VM, native polls and RXPA. They share the event's
    payload, original location and saved callers across a re-raise. Diagnostic
    walks can cross the sentinel to the suspended interpreter call site.
    Beyond 128 nested calls the VM allocates scratch cells for the duration
    of each extra call. Pool exhaustion alone never forces reconstruction.
  - `CREXX_RXVM_JIT_AUTO_STATS=1` reports snapshot code words and pool bytes.
    The stripped count excludes bodies preserved in a jump-table prefix.
    Level `2` also lists owned procedures exceeding the AOT size limits,
    including cold bodies. A procedure can stay interpreted for other reasons.
- **Converged WebAssembly Runtime (`ports/ui-web-wasm/`, `RXWASM-01`)**:
  - **`rxwasm`** (`rxwasm.js` + `rxwasm.wasm`, `377 KiB` raw / `145 KiB` gzipped
    in `MinSizeRel` LTO + `emmalloc`) executes `.rxbin` closures dynamically on
    `librxlean.a` (`UTF8=ON`, `INT64=ON`, 64-bit WASM `i64` `mc_dec64`).
  - **`crexx_ui_vm`** (`crexx_ui_vm.mjs` + `crexx_ui_vm.wasm`) shares the same
    `librxlean.a` core with Asyncify `stdin` suspension for browser UI Workers.
