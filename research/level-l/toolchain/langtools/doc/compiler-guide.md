# Frozen Level L research: compiler examples

These sections describe the retained research source before its separation from
the production SDK. They are historical design contracts, not current build,
installation or qualification instructions. The former target-IO integration and
experimental native inline commands are unavailable in the production toolchain.
See the [research boundary](../../PLAN.md) and the
[production Level L guides](../../../../../langtools/README.md).

## Research C and G compilers

The research compilers are applications of Level L. Their hosts are written in
Level B and use Level L parsing, AST/IR, transformations and emission. Existing
native tools remain the implementation seed and assemble/link their output.
The explicitly selected commands are `llrxc-c` and `llrxc-g`; ordinary `rxc` and
`rxc-c` retain their product roles.

For Classic C, use the dedicated [compiler user guide](../../../compilers/doc/levelc-user-guide.md)
for building, options, complete examples, static providers, host integration,
INTERPRET, Rexx source calls and the embedding API. The
[C architecture overview](../../../compilers/doc/levelc-architecture.md)
explains the language/runtime boundary, while the
[conformance and known limitations](../../../compilers/doc/levelc-conformance.md)
states the research profile and unqualified capabilities. The
[C plan](../../../compilers/PLAN.md) owns the bounded Classic panel,
compact interactions and local closure. Select this compiler explicitly;
it is not the default compiler.

Research products require `CREXX_BUILD_RESEARCH_COMPILERS=ON` and
`stage-research-compilers`; normal `stage-product` supplies the SDK and tools.
`CREXX_RESEARCH_LANGUAGES=C` or `G` selects one research language. Build-tree
commands and packages live under
`BUILD/research/level-l/compilers/products/`. The separate `ResearchCompilers`
install component copies prepared products; installation does not build missing
ones. The research stage also prepares the selected C dynamic-runtime image and
the contract provider's native package required by that component.

G retains its admitted scalar research profile. The [frontend reference](../../../compilers/doc/frontends.md),
[backend reference](../../../compilers/doc/backend.md) and
[paired walkthrough](../../../compilers/doc/pipeline-walkthrough.md)
describe its language and services. A G request uses `.lltfrontend..request` for
checked IR and `.llgcompiler..request` for RXAS. Classic has its own frontend and
compiler services; do not select C by passing a language flag to the G service.

For a prepared G installation:

```sh
llrxc-g -i /path/to/bin -o demo.rxas demo-g.crexx
rxas -n demo.rxas
rxlink -o demo-linked demo.rxbin /path/to/bin/library.rxbin
rxbvm demo-linked.rxbin
```

The compiler's `-n` disables its IR optimisation; `rxas -n` independently disables
assembler optimisation. The native B seed's optimisation is a third stage.
Preserve linker debug metadata when investigating source locations.

A Level B host imports `llgcompiler` and uses its pure service:

```rexx
request = .llgcompiler..request(source,artifacts,'demo.crexx')
if request.status() <> 0 then say request.diagnostic()
else do
  output = request.output()
  say output.text()
end
```

`source` is binary and `artifacts` is one explicit runtime/import directory.
The optional trailing arguments are `budget=1000000`, `nesting=512`,
`bytes=67108864`, `registers=65536` and `optimise=1`. The service neither prints
nor publishes a file. `graph()` returns frontend IR; after successful compilation,
`emissiongraph()` returns the graph selected for emission. Link the service
package with core Level L and the B runtime. Exact closure and publication rules
are in the [backend reference](../../../compilers/doc/backend.md).

The implemented [compiler-prepared inlining contract](../../../compilers/doc/backend.md#ownership-and-public-surface)
uses this existing G static procedure profile. The implementation keeps each
normal callable, prepares an optional normalized form and uses shared Level L
capabilities for in-module cloning and normalized target entry/exit emission.
The language adapter supplies G's signature, presence and semantic settings;
the shared algorithms contain no G operation-name policy. Its selected functional
panel covers source expansion, normal/prepared forms and native link expansion,
including numeric restoration on normal return and before an outward handler.
This work adds no G syntax, research B
compiler, self-hosting or Classic C activation-call support; native B remains the
build seed. The stopped general RXAS inliner remains separate.

With compiler IR optimization enabled, the G adapter expands one original
generation of exact local static calls. Direct recursive calls and newly cloned
inner calls stay ordinary calls; this is not recursive bottom-up closure. `-n`
disables that IR expansion together with ordinary IR optimization. Both choices
retain normal procedures and emit LP1 prepared carriers for the existing routine
profile. Optional argument defaults remain with the provider and original
per-position presence remains distinct from the value.

For the existing separate-module [scalelib example](../../../compilers/examples/step07a/README.md),
assemble the provider and caller normally, then select native link expansion
explicitly. Run these commands from that example directory, with `BIN` naming
the prepared installation and `WORK` an existing writable directory:

```sh
llrxc-g -i "$BIN" -o "$WORK/scalelib.rxas" scalelib.crexx
rxas -n "$WORK/scalelib.rxas"
llrxc-g -i "$WORK" -o "$WORK/import-g.rxas" import-g.crexx
rxas -n "$WORK/import-g.rxas"
rxlink --inline-prepared --inline-policy all-legal -o "$WORK/demo-linked" \
  "$WORK/import-g.rxbin" "$WORK/scalelib.rxbin" "$BIN/library.rxbin"
rxbvm "$WORK/demo-linked.rxbin"
```

The independent expected output is `14`, then `21`. The compiler's `-i` still
names one explicit image directory; additional imported runtime images must be
available there. No source import or hidden native source compilation occurs.

`all-legal` applies one bounded original-site generation. The default policy
instead uses explicit hot-site selectors; `never` preserves calls. Missing or
unsupported optional prepared forms keep normal calls. No source compiler or
general RXAS proof engine runs at link time. The
[linker contract](../../native-tools/CONTRACT.md#compiler-prepared-native-splicing)
documents exact selector spelling, resource/growth limits, provider ownership,
metadata and atomic failure. Keep optimization policy separate from semantic
eligibility and from the compiler host/assembler optimization switches above.

## Optional arguments and separate G modules

The G scalar profile supports literal defaults and presence queries:

```rexx
options levelg
say scale(7)
say scale(7,3)
exit 0
scale: procedure = .int
  arg value = .int, factor = 2
  return value * factor
```

The expected output is `14`, then `21`. A literal default determines the scalar
type. `?name = .int` declares an optional integer with its primitive zero
default. Text defaults are empty, Boolean/float defaults are zero and an optional
primitive decimal retains its absent decimal value. `?name` in an expression
tests original presence even after assignment. A supplied empty string is
present and receives the ordinary conversion. Positional holes such as `f(,3)`
are allowed only for optional formals; a required later formal still needs a
value.

For separate G compilation, put `namespace scalelib expose scale` after the
provider's OPTIONS line and keep only routine declarations. The consumer writes
`import scalelib` and calls `scalelib..scale(7)`. Compile and assemble the provider,
make its image available through `-i`, compile the caller, then link both images
with `library.rxbin`. The provider owns the default: changing it requires
rebuilding the provider and relinking, without recompiling callers. The
[maintained module example](../../../compilers/examples/step07a/README.md)
gives complete commands and expected results.

Malformed imports, ambiguous/non-exported callables, missing required arguments,
unsupported parameter types and invalid defaults produce located errors and
preserve an existing output file. Arbitrary default expressions, references,
classes, arrays, source imports and module initializers are outside this G
profile. The [G call contract](../../../compilers/doc/STEP07A-CONTRACTS.md)
owns the precise profile; it does not limit the separately developed C compiler.

