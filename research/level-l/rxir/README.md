# Native RXIR research boundary

This optional development target connects the existing research frontends to
a native MLIR pipeline and then reuses their RXAS selectors. The authoritative
scope, acceptance and widening order remain in the
[toolchain plan](../toolchain/PLAN.md#selected-increment--native-rxir-end-to-end-poc).

The selected Level L delivery strategy retains basic Level B capabilities
without LLVM and offers optional native acceleration and additional native-only
capabilities. Feature/performance parity across the two paths is not required.
The next priority is an optional RXPA provider containing statically linked
LLVM/MLIR components and their required native dependencies, so end users need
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
