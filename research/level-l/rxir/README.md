# Native RXIR research boundary

This optional development target connects the existing research frontends to
a native MLIR pipeline and then reuses their RXAS selectors. The authoritative
scope, acceptance and widening order remain in the
[toolchain plan](../toolchain/PLAN.md#selected-increment--native-rxir-end-to-end-poc).
The [performance roadmap](../toolchain/PERFORMANCE-ROADMAP.md) owns the fresh
performance queue; earlier generation and tuning backlogs are retired.

The selected Level L delivery strategy retains basic Level B capabilities
without LLVM and offers optional native acceleration and additional native-only
capabilities. Feature/performance parity across the two paths is not required.
After the selected diagnostic review, the delivery priority is an optional
RXPA provider containing statically linked LLVM/MLIR components and their
required native dependencies, so end users need
no LLVM installation. Its public interface will be CREXX-owned and versioned,
with capability discovery, opaque owners and bulk operations. Baseline images
must not eagerly import that optional provider. Static embedding of the same
provider is a separate packaging form.

That provider has not yet been implemented. The present development executable
links installed LLVM/MLIR shared libraries. The provider package must carry the
licenses and applicable notices for its exact linked closure; the independent
MIT core retains its license. The [LLVM licensing policy](https://llvm.org/docs/DeveloperPolicy.html#copyright-license-and-patents)
and the selected release's LLVM/MLIR and third-party license files own those
terms. Distributions embedding the provider carry those notices as well.

The first path exchanges the existing lossless LLIR version-2 binary image.
It preserves the registered schema, source bytes, origins, control records and
result identities. The native representation stays alive across its passes.
Export currently admits only exact checked integer folds with unchanged CFG
and result identities. Other operations retain their original records and
conservative native effects. This is a bounded transport and transformation
experiment; it does not establish general MLIR optimisation coverage or the
cost of optimising llrxas.

G supplies the first useful arithmetic transformation. Classic C supplies the
early condition control because the current G research profile has no authored
signal handlers. Integer overflow remains a runtime operation. C condition
delivery, policy state and continuations retain the existing frontend/runtime
owners. The native tool does not introduce a condition solver or change the ISA.
The overflow witness explicitly installs HALT before calling an exported G
routine; the canonical root overflow policy is IGNORE. Its independent expected
process status is signal code 4. The C witness checks NOVALUE delivery, live
state and one-shot policy disablement through unchanged native transport.

LLVM/MLIR is an external build dependency. Configure with `MLIR_DIR` pointing
to its installed `lib/cmake/mlir` directory. `CREXX_BUILD_RXIR_POC=ON` selects
the component from the root project. The component can also be configured
alone. Its default products remain separate from the shipped compilers.
The first local component build uses LLVM/MLIR 23.1 and ordinary Release tools.

For a prepared mixed C/G research build, select the development consumer with
`CREXX_RXIR_SEED_BUILD`. For example:

```sh
cmake -S . -B cmake-build-release -DCMAKE_BUILD_TYPE=Release \
  -DCREXX_BUILD_RXIR_POC=ON \
  -DCREXX_RXIR_SEED_BUILD=/absolute/path/to/prepared-build \
  -DMLIR_DIR=/absolute/path/to/llvm/lib/cmake/mlir
cmake --build cmake-build-release --target check-rxir-poc
```

`rxir-opt` builds the native tool. `rxir-research-driver` builds the bridge over
the prepared frontend closure. `check-rxir-poc` executes the focused complete
path and independent witnesses. The seed requires the existing mixed-frontend
import closure and ordinary Classic runtime products. Missing inputs fail at
configuration rather than silently commissioning a full compiler rebuild.

The development driver uses an explicitly selected prepared research compiler
build as its seed. It exports the frontend graph before optional Level L
optimisation. Selection reloads the transformed image against the same source's
registered contract and uses the existing RXAS backend. The first file-boundary
driver reconstructs that contract with another frontend request. Measure both
requests and the native process boundary separately; a future retained-session
binding can avoid that preparation once its contract is selected.

The agreed widening order is research frontend, then an optional main-compiler
RXIR backend with existing optional optimisations disabled, then RXAS import.
Post-PoC housekeeping must consolidate superseded architecture proposals and
remove disposable scaffolding while preserving independent expectations,
baseline controls and still-open acceptance.

## Diagnostic bridge

`rxir-diagnostic-bridge` builds the separate `rxir-diagnose-linked.rxbin` tool.
It runs the existing C frontend, checked LLIR loader, selector and atomic
publication without optimisation repairs. Its four arguments are source,
runtime-images directory, frozen LLIR image and RXAS destination. Use the
ordinary Release VM. Compare the entire result with the normal bridge before
using timings. The diagnostic reports source admission, graph transfer,
loading/validation, selector construction, selection and publication separately.
Its read-only geometry census is a separately marked diagnostic operation.

MTIME supplies local wall microseconds and XTIME supplies process CPU ticks.
Cross-check them against an external monotonic process duration. `ENDLIFE`
expires references; scope-exit markers do not isolate payload destruction.
Register overwrite, return and VM teardown can own that work. The named image
input and inserted calls can change temporary copies/register reuse, so inspect
the diagnostic RXAS and keep the unmodified bridge's counts authoritative.

`tests/prepare-selector-diagnostic.py --output <temporary-directory>` prepares
matching disposable control/observed copies of `llcrxas` and `llbinmeta`.
It leaves product sources and class layouts intact. Compile `llbinmeta` first,
then `llcrxas`, with identical producer options and isolated frozen imports.
The selector additionally requires the `rxcontract` provider declaration on its
compile import root. Link each arm against its own copies and compare complete
RXAS with the original control. The generated module-global observer reports
coarse selector phases and nested metadata/sizing/emission/finishing intervals.
Nested intervals overlap their parents. Field intervals exclude their final
text-return projection. Original error paths can leave incomplete intervals;
check calls, completions and open markers. Delete source overlays after use.

The existing counts profiler supplies instruction, call, allocation and value
operation evidence. Require successful execution, identical output, complete
views and no overflow/degradation. Count-profile elapsed time includes census
overhead. Generic value-helper payload totals can describe all source
components even for a typed copy; they do not establish actual bytes copied.
Correlate reached emitted copy sites with their source-component lengths and
use ordinary profiling-off native sampling to establish CPU relevance.

On the initial Unix development host, `rxir-native-import-control` calls the
existing native RXBIN reader over the same provider files. It includes all six
sections, semantic/executable admission and module materialisation, then reports
cleanup separately. It is a broader-work same-file control, without LLVM or a
second codec. The Level B metadata reader admits sections 3/4 only. These
boundaries prevent treating the native opaque-C MLIR transport, metadata
admission and complete RXAS selection as equivalent workloads.

The selected C diagnosis established whole-section-copy amplification at VALUE
slice arguments in metadata record-padding and name projections. The reader now
extracts validated owned spans directly, with the public VALUE helper unchanged.
The shared current-engine component-forwarding regression retains its resource
and handler precision boundaries. Compiler span lowering uses a strict check
before overlap-safe extraction. Repeated helper/class scans and byte-at-a-time
decompression remain separate costs. Graph/protocol, sizing/emission, allocation,
source mapping, target finishing and teardown were also reviewed after repair.
The authoritative plan retains the qualified scope and open feasibility work;
measurements belong in conversation, not a run archive.

## Native condition counterpart

[condition-c-native.c](tests/condition-c-native.c) is a hand-written native
counterpart of the standalone `condition-c.crexx` control. It preserves the
one-shot NOVALUE transfer, live saved value, disabled-policy name fallback and
exit status. Static context storage keeps modified values defined across
`longjmp`. Its fixed-name lookup is deliberately limited to this fixture;
it is not a general Rexx pool, parser or runtime implementation.

From the repository root, compile with ordinary optimisation and inspect the
compiler's own timing groups separately from process elapsed time and linking:

```sh
native_condition_dir="$(mktemp -d)"
clang -O3 -Wall -Wextra -Werror -ftime-report -c \
  research/level-l/rxir/tests/condition-c-native.c \
  -o "$native_condition_dir/condition.o"
clang "$native_condition_dir/condition.o" -o "$native_condition_dir/condition"
"$native_condition_dir/condition"
```

The independent expected output is `NOVALUE`, `OFF`, `7`, `SECOND_UNSET`, each
on its own line, with exit zero. Distinguish cold compiler startup, LLVM pass
and analysis timers, whole compilation and final link; their intervals need
not be disjoint. An ordinary compile without reporting calibrates reporting
overhead. The helper body is visible to LLVM here, permitting inlining and
constant-name simplification. The current opaque-call RXIR transport does not
establish the same optimisation coverage.

The native C RXAS assembler supplies a separate same-input physical-stage
control. Compare its disassembled output with Level L by procedure, actual
instructions, frames, calls, copies, control, cleanup and metadata. Exclude
library bodies and do not equate ARM instruction counts with RXAS counts,
binary size with speed, or one successful execution with full rule parity.
