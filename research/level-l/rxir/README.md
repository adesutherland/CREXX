# Native RXIR research boundary

The [toolchain plan](../toolchain/PLAN.md#active-strategy) owns the comparative
Rexx/native/LLVM strategy, acceptance and integration order. Its llrxas
comparative/self-build stream is paused. This directory retains the separate
LLVM prototype and open optional-provider outcome; kernel boundary selection
precedes provider packaging. Its
[selected PoC](../toolchain/PLAN.md#selected-increment--native-rxir-end-to-end-poc)
connects the existing research frontends to native MLIR passes and their existing
RXAS selectors, followed by ordinary assembly, linking and execution.

Basic Level B capabilities remain available without LLVM. Optional native
acceleration and additional native-only capabilities need not have feature or
performance parity with that baseline. The selected delivery form is an optional
RXPA provider containing statically linked LLVM/MLIR and required native
dependencies, with a CREXX-owned versioned interface, capability discovery,
opaque owners and bulk operations. End users should not need an LLVM installation;
baseline images must not eagerly import the provider. Static embedding of that
provider is a separate packaging form.

The provider is not implemented. The current development executable links an
installed LLVM/MLIR shared-library closure and is separate from shipped compiler
products. A provider distribution must carry the licenses and notices for its
exact linked closure; the independent MIT core retains its license. The
[LLVM licensing policy](https://llvm.org/docs/DeveloperPolicy.html#copyright-license-and-patents)
and the selected release's LLVM/MLIR and third-party license files own those terms.

## Current prototype

The file boundary exchanges the existing lossless LLIR version-2 binary image,
preserving the registered schema, source bytes, origins, control records and
result identities. The native representation stays alive across its passes.
MLIR canonicalisation folds exact signed-int64 G addition, subtraction and
multiplication, including the `crexx.g.iadd` alias, only when no overflow occurs.
Block-local integer slot forwarding exposes constants to those folds. Export
replaces admitted arithmetic rows with constants while preserving CFG, operation,
result and origin identities; it appends constant payloads and rebuilds operand
ranges. Other operations retain their original records and conservative native
effects. Native machine-code generation is outside this prototype.

The maintained G checks exercise `6 * 7` becoming `42` with no selected `IMULT`,
and an overflowing addition retaining `IADD`. Subtraction and the `iadd` alias
are implemented but have no separate positive fixture here. Classic C provides
the early condition-transport control because the current G profile has no
authored signal handlers. The C native arm performs no condition optimisation;
its frontend/runtime retain delivery, policy and continuation ownership.
The G overflow harness explicitly installs HALT before calling an exported
routine, since canonical root overflow policy is IGNORE; its expected signal
status is 4. The C witness independently expects `NOVALUE`, `OFF`, `7`,
`SECOND_UNSET`, each on its own line, and exit zero.

The development driver exports the frontend graph before optional Level L
optimisation. Selection reconstructs the same source's registered contract,
reloads the native result and uses the existing selector's validation. This
file-based prototype therefore pays a second frontend request. The selected
widening order remains research frontend, optional main-compiler RXIR backend
with existing optional optimisations disabled, then RXAS import.

## Build and check

LLVM/MLIR is a development build dependency. Set `MLIR_DIR` to its installed
`lib/cmake/mlir` directory. `CREXX_BUILD_RXIR_POC=ON` selects this component from
the root project; it can also be configured alone. For the complete consumer,
select an existing mixed C/G research build with `CREXX_RXIR_SEED_BUILD`:

```sh
cmake -S . -B cmake-build-release -DCMAKE_BUILD_TYPE=Release \
  -DCREXX_BUILD_RXIR_POC=ON \
  -DCREXX_RXIR_SEED_BUILD=/absolute/path/to/prepared-build \
  -DMLIR_DIR=/absolute/path/to/llvm/lib/cmake/mlir
cmake --build cmake-build-release --target check-rxir-poc
```

`rxir-opt` builds the native tool; `rxir-research-driver` builds the prepared
frontend/selector bridge. The seed needs its mixed frontend import closure,
common output helper, C/G grammars and ordinary Classic runtime products.
Missing prepared inputs fail configuration rather than commissioning a full
compiler rebuild. `check-rxir-poc` exercises the complete path with independent
handwritten RXAS witnesses, retained overflow, malformed images, no-opt identity
and unchanged C condition transport.

The native CLI is `rxir-opt INPUT.llir OUTPUT.llir [--no-opt] [--emit-mlir FILE]`.
The linked research driver accepts:

```text
export-g|export-c source.crexx runtime-images output.llir
select-g|select-c source.crexx runtime-images input.llir output.rxas
```

## Maintained controls

These controls remain available for the native boundary and its existing owners.

`rxir-diagnostic-bridge` builds `rxir-diagnose-linked.rxbin`. Its four arguments
are source, runtime-images directory, frozen LLIR image and RXAS destination.
Run with the ordinary Release VM and compare the entire result with the normal
bridge. MTIME is local-midnight wall microseconds and XTIME is process CPU ticks;
use an external monotonic total. Nested spans overlap, and scope-exit markers do
not isolate payload destruction.

`tests/prepare-selector-diagnostic.py --output <temporary-directory>` generates
paired disposable selector/metadata overlays. Compile `llbinmeta` before
`llcrxas` with identical producer options and frozen imports; the selector needs
the `rxcontract` provider declaration. Require complete matching RXAS and closed
observation counts, then delete overlays. The Unix `rxir-native-import-control`
uses the existing native RXBIN reader as a separate full-admission control; its
work differs from the metadata reader and opaque C transport.

[condition-c-native.c](tests/condition-c-native.c) is an independently written
native counterpart of the C witness. Its fixed-name lookup is fixture-specific,
and static context storage preserves modified state across `longjmp`. For example:

```sh
native_condition_dir="$(mktemp -d)"
clang -O3 -Wall -Wextra -Werror -ftime-report -c \
  research/level-l/rxir/tests/condition-c-native.c \
  -o "$native_condition_dir/condition.o"
clang "$native_condition_dir/condition.o" -o "$native_condition_dir/condition"
"$native_condition_dir/condition"
```

Expect the same four C output lines and exit zero. Keep compiler pass timers,
process elapsed time and linking distinct. This counterpart exposes helper bodies
to LLVM; opaque-call RXIR transport does not establish equivalent optimisation
coverage. Native C RXAS assembly is a separate same-input physical-stage control.
