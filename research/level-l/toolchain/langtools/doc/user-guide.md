# Frozen Level L research: target-tool recipes

These sections describe the retained research source before its separation from
the production SDK. They are historical design contracts, not current build,
installation or qualification instructions. The former target-IO integration and
experimental native inline commands are unavailable in the production toolchain.
See the [research boundary](../../PLAN.md) and the
[production Level L guides](../../../../../langtools/README.md).

### Assemble RXAS with optimization OFF

With `CREXX_BUILD_TARGET_IO=ON`, build the `rrxas` target or use the installed
command:

```sh
rrxas -n -o program.rxbin program.rxas
rxlink -o application program.rxbin
rxvm application.rxbin
```

`rrxas` defaults to optimization OFF, so `-n` is optional. The output filename
is required and used exactly. The command accepts the current public RXAS
syntax, preserving physical procedure aliases/fallthrough, registers,
instructions, literal bits and metadata. No native assembler, optimizer,
point-flow analysis or register assignment runs on that default route.
The native toolchain bootstraps the research implementation.

`--opt-level 0|1|2` explicitly selects OFF, the fast shared Level L optimizer,
or legacy optimization followed by aggregate-copy optimization;
`-n` is an alias for 0. Repeated/conflicting level selectors are errors.
Level 1 preserves physical source admission and uses symbolic resolved records
before final layout; it does not delegate to native RXAS. Its local/CFG/semantic
families follow the native-default contract and bounds. Selected local family,
physical, runtime, limit/reuse and installed-consumer checks are qualified
for the local research scope described in the
[assembly reference](rxas-design.md#assemble-physical-rxas-with-optimization-off).
Larger authored inputs can require explicit larger optimizer requests than the
ordinary 1M work allowance. There is no automatic scaling, retry or completion
guarantee. Assembly cost and emitted-program runtime remain distinct, without a
general speed claim.
The separate text optimizer's `current|ssa` engines retain their explicit names;
they are not implied higher numeric levels.

Explicit level 2 runs the legacy optimizer first, then
a bounded consumer of captured COPY/attribute/use facts. It removes a stable
read-only getter's whole-parent snapshot while retaining any required owned
child copy. Locally constructed, unexposed owned updates can replace
copy/update/same-parent writeback with the direct child update. Genuine
independent value copies, linked child topology, source changes and unresolved
alias/control obligations keep their copies. A temporary borrow must close on
every actual exit; a handler that skips normal restoration is not safe.
Resuming SIGCALL handlers also matter: if one can change the source after
snapshot capture, the COPY remains necessary even when pointers are restored.
An initialization check keeps its authored position relative to capture.
An ordinary call may retain references to its actual or result cells, so an
earlier call can require a later COPY to keep writing the same backing cell.
The exposure check covers the whole procedure, including loops. Private child
pointer slots may still rebind under their separate ownership, alias and
closure checks. Counted-call windows narrow only after a complete coarse
exposure check proves the count private; unknown counts remain conservative,
and initialization stays before count capture. Supported canonical child
bindings need no additional exact-path identity proof.
This is a separate opt-in research increment, not the text optimizer's
`current|ssa` route. Its selected local macOS ARM64 qualification covers
independent hand/code-shape, affected lifecycle and installed-consumer checks.
The [assembly reference](rxas-design.md#assemble-physical-rxas-with-optimization-off)
owns the aggregate-copy contract; no general throughput or resource-readiness
claim follows.

Native COPY hooks uniformly clone/retain payload value and ownership only.
They cannot mutate other program-visible state, expose copy-count behavior,
reenter Rexx or queue/raise catchable signals. Required value independence,
readable flags, reference lifetimes and native-handle/PARSE semantics remain.
Full COPY preserves the complete source status word across native payload
installation; standalone setters and BCOPY keep their existing flag semantics.
The VM-private UTF8 lookup cache is not an observable cursor state.

`--work N` and `--bytes N` select positive decimal construction caps, defaulting
to 1,000,000 work units and 64MiB logical bytes. A larger authored input may
need an explicit larger cap; a refusal never retries with another allowance.
`--opt-work N` and `--opt-bytes N` separately bound a complete level-1 or level-2
optimizer request, also defaulting to 1M/64MiB. Level 2 shares that same allowance
across the legacy and aggregate stages and their immutable epochs; it does not
renew fuel between them. They do not raise or consume the assembly
owner's cap, and no optimizer owner runs at level 0. Command diagnostics report
both owners and their summed totals; an optimizer refusal has no OFF fallback.
Grammar/parser policy and the common codec's format/graph checks remain separate.
Reported logical work and bytes are not whole-process CPU or memory measurements.
Invalid input, limits and publication failure return nonzero and preserve an
existing destination. A successful result is a complete RXBIN 008 file.

For a library request, import `rrxasassemble`, use its
[`service.assemble` contract](rxas-design.md#assemble-physical-rxas-with-optimization-off)
and link the selected assembler image plus its documented dependency closure.
The installed library client can select the installed `bin/providers`
directory with the VM's `--provider-path`; the packed `rrxas` command already
contains its providers.
OFF, level 1 and level 2 have distinct contracts and qualification scopes.
Rebuild changed private library layouts, import metadata
and dependent callers together, using the matching corrected VM/core; do not mix
older compiled layouts. Wider optimization, new platforms and production replacement
remain separate future work.

<a id="rxas-cleanup-and-analysis-strategies"></a>

### RXAS cleanup and analysis strategies

For an opt-in file route, enable `CREXX_BUILD_TARGET_IO=ON` and build the
`rrxasopt` target. The existing optional target-I/O installation includes the
command and its library closure:

```sh
rrxasopt --engine none -o optimized.rxas input.rxas
rxas -n optimized.rxas
```

The first command uses the shared target services; the second remains native
encoding. Add `--procedure NAME` for each explicitly selected local procedure,
or omit it to select all local bodies. `--engine none` validates and renders the
basic route without cleanup or assignment. `--engine current|ssa` selects the
established cleanup strategy described below, with `current` still the default
when no engine option is present.
`--capabilities GROUPS` selects the shared mechanisms explicitly. For example,
`--capabilities "layout dead copies assign"` requests structural branches,
component/COPY cleanup and assignment without runtime predicate solving.
`all` remains the default; `control` also enables structural layout. This rich
text route can feed `rrxas -n -o program.rxbin optimized.rxas`, using Level L
assembly OFF. It is separate from numeric O1/O2; those selectors do not imply
that rich target cleanup ran.
Input preparation has a separate 5M-work threshold. `--prepare-work N` selects
a positive decimal threshold for that stage; it does not change the 1M cleanup
or rendering threshold. Each stage retains its own 64MiB logical-byte threshold.
`--work N` selects the cleanup and rendering work thresholds. Crossing one prints
a resource warning on stderr and work continues; the command does not restart
with a larger allowance. Direct library calls remain strictly bounded outside
the command's advisory scope. See [resource warnings](../../../../../langtools/doc/user-guide.md#resource-warnings).

Ordinary shared analysis uses the accepted SHRUG: authored normal control and
retained cold handler entries, with scoped handler reads/writes and actual
parent-frame observations. It does not enumerate implicit fault origins,
ambient delivery checkpoints or saved-policy histories. Authored SIGNAL and
payloads, handler bodies, normal values/aliases, real lifetimes, ABI and numeric
context behavior remain binding. Returning-handler writes affect their normal
continuation; signal possibility alone does not havoc the whole frame.
The [control contract](rxas-design.md#ordinary-control-and-the-accepted-shrug)
describes the API and uncertainty boundaries.

Dead-operation removal and retained writes have different obligations. An
unobserved pure division may disappear under the SHRUG. A retained divide by
zero that is ignored still preserves the old destination; a normal-success
write is not a definite kill. I/O, authored SIGNAL, pending/policy changes and
real ownership/context effects remain independently observable. Bound-handler
installation leaves its saved slot unchanged, while delivery defines its typed,
initialized value through the slot's then-active binding. Missing physical
identity precision does not erase those delivery-value facts or create owned
storage. Required executable cold restoration/expiry metadata stays unless a
cheap exact-owner structural check proves it unused; no unused-handler proof
is attempted.

`--bytes N` selects the logical-byte warning threshold for each owner. For example, an explicit
larger advanced job can use `--engine current --work 200000000 --bytes 268435456`;
this changes neither the defaults nor the ordinary regression sentinel.
Native `rxas` without `-n` separately selects its existing legacy optimization;
this external bridge is not a claim that Level L implements those algorithms.
The destination is required. Only complete changed/keep output is published;
invalid, unknown and hard resource/representation failures return nonzero and
preserve an existing destination. The diagnostic includes status, reason, engine and target
usage. A keep is explicit, not a claim of useful optimization.
The [composition reference](rxas-design.md#compose-target-optimization) specifies
the reusable API, existing per-owner allowances, aggregate usage and exact
physical-ingress profile limits.
This remains a research route. Selected local macOS ARM64 qualification covers
the disabled route, explicit `current` compiler/hand controls, owner/error
behavior and the opt-in installed command consumer. It establishes neither
full compiler/platform/sanitizer qualification nor a general generated-program
speed or analysis-cost claim.

Rich cleanup preserves the existing loader transport metadata descriptively:
opaque `.inline` strings, portable `.autoload`/`.provider` IDs (including the
required/optional aliases), and `.task1`–`.task3` 80-byte binary placeholders.
It validates their payload shapes without loading artifacts, selecting a
provider, binding a task or treating inline text as an effect proof. Unknown
dot options and malformed payloads reject atomically; the separate
`.initializer` form still requires a no-argument `.void` callable. These are
existing native metadata envelopes, with unchanged RXBIN encoding.

#### Declared jump tables in rich cleanup

The rich reader now represents procedure-local `.jtable` declarations and
same-line `.jcase` labels. For example, this exact-string dispatch distinguishes
`"A"` from `"A "` and has a real miss path:

```rxas
.globals=0
main() .locals=1 .entry=program-default
  .jtable route linear
  load r0,"A"
  jumps r0,route
  say "miss"
  ret 0
route: .jcase route "A"
  say "first"
  ret 0
second: .jcase route "A "
  say "second"
  ret 0
```

The table and the first ordinary label may both be called `route`; their
namespaces are distinct. Tables are local to a procedure, while ordinary labels
remain unique across the module. `jumpr` uses Rexx trailing-space equivalence,
so these two keys would be duplicates under that mode. `jumpi` uses signed
integer keys. Algorithms and key canonicalization use the existing shared
physical rules; the adapter adds no packing implementation or numeric level.

Every admitted symbolic dispatch carries all declared case successors plus
its lexical miss through checked target and operational graphs, including
AFTER asynchronous resumption. The opcode alone remains indirect/unknown;
declaration binding supplies this precision. Raw packed binary targets contain
module-absolute addresses, so cleanup preserves the entire module's executable
layout and relocation can explicitly keep/refuse the request. Use declared
symbolic tables when code must be rebuilt and reassembled.

Programmatic `bodydraft` producers predeclare the complete source-ordered label
list with `declaretable(name,targets)` before emitting a symbolic dispatch.
Publication rechecks it against the actual records and edges. Same-name
rebuilders can use `copytables(owner_ref,functionid)`; table renaming uses the
separate source-procedure-qualified remap binding. The
[typed-table reference](rxas-design.md#declared-tables-in-the-typed-target)
documents the immutable index queries and remaining cloning limits. The target
family is now version 3; RXAS, RXBIN, ISA, defaults and ordinary allowances are
unchanged. Selected normal Debug/rxbvm table runtime/API qualification is
complete. Complete compiler, platform and delivery acceptance remains separate
under the [retained contracts](../../PLAN.md#retained-contracts).

Choose the service for the question your application needs answered:

| Service | Purpose |
|---|---|
| `lltargetflow.analysis`, `.scoped`, `.scopedroots` | Retained point-flow facts and full or selected-procedure entry/ABI duties. |
| `lltargetflow.analysis.projected` | Retained point-flow solver restricted to selected roots and fact families. |
| `lltargetflow.analysis.contracts` | Structural construction/ownership contracts; no scalar point solve. |
| `lltargetflow.analysis.relational` | Compatibility alias for the current mode; it adds no relational refinement. |
| `rrxasssa.analysis` | Explicit RXAS endpoint requests over the native-derived persistent SSA kernel. |
| `llirssa.graph` / `.persistent` | Generic def/use graph and persistent storage/version kernel, respectively. |
| `llirssair.analysis` / `.persistentanalysis` | Typed-IR adapters to those separate generic services. |

For ordinary target cleanup, `lltargetcleanup..cleanup` already accepts
`engine='current'` or `engine='ssa'`. `current` is the preferred default.
`ssa` selects the native-derived storage/component and COPY-use proof route.
Both keep the same structural ownership, effects, handler, liveness and final
assignment duties. The selected finite functional controls pass for both;
SSA's elapsed-time replacement gate remains unmet. There is no automatic
strategy heuristic or coverage router.

This fragment assumes `source` is RXAS text and demonstrates the public selector:

```rexx
import rrxasinput
import rrxasoutput
import lltargetcleanup

frontend = .rrxasinput..reader()
parsed = frontend.parse(source as .binary,'client.rxas','client:target')
if parsed.status() <> 0 then say parsed.diagnostic()
else do
  module = parsed.result()
  affected = .string[]; affected[1] = 'main'
  engine = 'ssa' /* Use 'current', or omit the final argument, for the default. */
  cleaned = lltargetcleanup..cleanup(reference module,affected,1000000,67108864,1000000,,0,engine)
  say cleaned.status() cleaned.message()
  result = cleaned.result()
  emitted = rrxasoutput..render(reference result)
end
```

The [installed-only client](../../tests/target-installed.crexx)
is a complete example exercised with each engine against an independent hand
target. Compile with `rxc -x --no-exe-import -i /chosen/prefix/bin`, assemble
with `rxas`, and link the client with `library`, core, analysis, RXAS, target,
target-I/O and `llrxastext` images from that installed directory.

Cleanup never retries `current` after an SSA refusal. `invalid`, `unknown` and
`limit` preserve the original validated module; debit `usedwork()` and
`usedbytes()` even on refusal. A stage needing no point facts constructs neither
point producer. Retained whole-COPY consumers and passive compatibility fact
wrappers do not switch the selected producer. The normal result has no engine
field: keep the requested selector in your application. Optional persistent-SSA
observer events can confirm actual construction when present; missing or
truncated events do not establish a different route. Compiler IR optimization
and its optimize/`-n` controls are separate from this cleanup selector and from
native assembler optimization.

### Inspect RXAS performance shapes without optimization

The build-only `rrxaswarn` command gives advisory hints for LLMs and humans.
It reads **RXAS**, not B/G/C source or RXBIN, through the existing shared
UTF8/comment lexer. A small newline/token-shape recognizer selects structural
hints; it constructs no LR parse, physical records, AST, target model, CFG or
proof. Both `syntax_validity` and `assembly_validity` are `not_checked`.
False positives are intentional; a warning never authorizes removing a copy,
changing VALUE semantics or ignoring aliases, lifetimes or required errors.

In a disposable source export, the [retained assembler build recipe](../../../../rxvm-jit/vm/README.md#measuring-the-retained-assembler)
assigns the research targets the binary directory `langtools/research-rxas`.
The following commands use an export configured in `cmake-build-debug`.

```sh
cmake --build cmake-build-debug --target rrxaswarn_bytecode
cmake-build-debug/bin/rxbvm --no-autoload \
  cmake-build-debug/langtools/research-rxas/rrxaswarn-command-linked.rxbin -a input.rxas
```

The VM's `-a` separates application arguments. Use `-a --format text input.rxas`
for human text, `-a --help` for readable usage, or `-a --help-json` for structured
help. No installed launcher or extra native provider is introduced.

Default output is deterministic JSONL with schema `rrxaswarn.v1`: `header`,
`warning` and `summary` records; a failure supplies `error`. Every record names
`analysis: "structural"` and `proof: "not_requested"`. Findings contain a stable
rule code, reason, suggestion, source positions, procedure and explicit evidence.
Unknown sizes/counts/costs are `null`, not zero; `runtime_cost` and
`elimination_safe` are always `null`. Existing observer/proof conclusions are
not consumed. Structured help uses `rrxaswarn.help.v1` and includes each option's
name, type, default, bounds and purpose, the rules, evidence and output schema.

The three initial rules are deliberately narrow:

- **PW001 — loop-value-copy:** COPY, SCOPY or two-operand BCOPY within a lexical
  interval from an unconditional BR to an earlier same-procedure label. This
  establishes neither reachability nor a runtime iteration count. Conditional,
  indirect and table-driven loops are not discovered; ICOPY/FCOPY and offset
  BCOPY are excluded. A required or unreachable copy may still warn.
- **PW002 — value-slice-helper:** a recognized instruction references
  `rxfnsb.binsubstr` or `rxfnsb.substr` with a function token. This is an API
  reference hint, not proof of an executed call, actual VALUE capture, small
  result or callee ABI. Function references/overrides may warn; indirect or
  renamed helpers are missed.
- **PW003 — repeated-large-literal:** an earlier unambiguous named `.const` S/B
  has at least two symbolic instruction references and meets `--large-bytes`.
  B thresholds use decoded byte size inferred from the lexer's paired-hex token.
  S thresholds use **raw quoted source-spelling bytes**, including quotes and
  escapes; `decoded_bytes` is `null`. Static uses/extents do not establish
  repeated allocation: pool sharing may be cheap. Metadata/debug references,
  unused/single-use/forward/ambiguous aliases and equal unnamed literals are
  excluded. Literal contents are never decoded or compared.

The recognizer handles leading function tokens, one or more leading labels,
selected `.const`/`.srcstep` shapes and instructions with single-token,
comma-separated operands. Other shapes are counted and skipped. Symbol tokens
above 1024 source bytes are not matched. Lexically valid malformed RXAS can
complete and may warn; successful inspection is not a syntax or assembly proof.

RXAS spans are exact zero-based half-open byte positions. Source file/line/column
is the last recognized `.srcstep` in that procedure and is labelled as an
association, including when it points to generated source. Only filenames for
displayed warnings are decoded, with a 1024-byte source-token bound; unsupported
filenames fall back to the RXAS span with a display flag. Metadata never causes
a source file to be opened. Variable display fields are limited to 256 Unicode
characters with a flag; literal contents are never printed.

Defaults are `--read-work 20000000`, `--read-bytes 67108864`,
`--scan-work 20000000`, `--max-records 100000`, `--max-warnings 200` and
`--large-bytes 65536`. The byte bound is checked before grammar construction or
lexing. Shared lexer/source work and bytes are logical allowances, not elapsed
time, RSS or whole-process memory caps. `--max-records` counts nonempty logical
records, including ignored directives and each leading label; it is **not** a
token limit. The scanner retains only sparse scalar evidence, labels, aliases
and backward-branch endpoints, without metadata-sized arrays. Existing source preparation checks UTF8 and masks comments without changing
byte positions. A borrowed shared scanner supplies one owned token snapshot;
the request layer and its additional token recopy are not used. Scan work counts token, record,
operand, key and sparse-event visits plus bounded displayed filename decoding;
it never resets or retries. `--max-warnings 0` reports only the census.

The summary distinguishes lexical completion, advisory `scan_complete` and
`output_truncated`. It reports source bytes, tokens visited, logical records,
sparse events, skipped directives, unrecognized shapes and scanner work. The
shared lexer exposes no settled work/byte ledger, so `reader_work` and
`reader_bytes` are `null`. Output truncation still permits a completed scan.
Exit 0 means help or a completed advisory scan, including findings; malformed
options return 2 and input, lexical or resource failures return 1 with
`scan_complete: false`. Inputs and generated artifacts are never transformed.
A structural hint still needs ordinary measurement to establish runtime cost.

