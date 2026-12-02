# Bounce through one RXPA call per repetition

This experiment adapts the Level B AWFY Bounce workload from
`tests/benchmarks/awfy_bounce.crexx` at `7fb850099`. The benchmark still
creates 100 `BounceBall` objects through the original `AwfyRandom` class and
seed 74755 on each repetition. A Rexx pass over the object array serializes
each ball's two coordinates and two velocities as signed host-native RXVM
integers. One RXPA call copies and validates the batch,
then runs all 50 sweeps in native code. The packed return contains the
bounce total, first ORC materialization time, the final 400 state fields,
and the 50 per-step event counts. The pack pass, validation, and returned
proof data are changes specific to this experiment. Native code updates the
packed state in place. The original Rexx workload updates Rexx objects
and uses interpreted method dispatch for all 5,000 ball updates.

Both modes run the same Rexx program, RXPA provider, representation,
validation, and output copy. Clang emits optimized bitcode and `llc -O=2`
uses it to emit the AOT object. ORC LLJIT loads the same bitcode
and materializes the same `bounce_kernel` function on first use. Its
lookup must return an address distinct from the linked AOT function.
The function implements all 50 sweeps, including the edge comparisons,
clamps, velocity changes, state writes and bounce accumulation. The JIT entry
executes that entire kernel locally. The LLVM machine pipelines may still
differ in relocation and linking.

Run one VM and one worker per process. The provider publishes its stable
identity with legacy RXPA serialization and keeps one process-shared LLJIT
entry. It releases that entry when the provider unloads. The bitcode path is
an experiment input and should point to the artifact built locally from
`bounce_kernel.c`. The provider copies both payloads across the VM boundary.

## Build

Copy the [research sources](../README.md) to scratch first. Use compatible
Release `rxc`, `rxas`, `rxlink`, `library.rxbin`, `rxcexits.rxbin` and an
`rxvm` built for the same RXBIN/VM ABI. The generated include directory
must contain `crexx_version.h`. The script generates only files under this
scratch directory. Build locally on each host to ensure the bitcode and
the provider use the correct native target and LLVM version.

```sh
# macOS with Homebrew llvm@23
LLVM_CONFIG="$(brew --prefix llvm@23)/bin/llvm-config" \
  bash build.sh /path/to/CREXX /path/to/tool/bin /path/to/fresh-build/generated

# Linux with clang/LLVM 21 developer packages
LLVM_CONFIG=llvm-config-21 \
  bash build.sh /path/to/CREXX /path/to/tool/bin /path/to/fresh-build/generated
```

Both produce `out/bounce_linked.rxbin`, retained provider requirements
in `out/bounce.providers`, the trusted application-local provider in
`out/providers`, and host-specific bitcode and disassembled IR in `out`.
To reuse an existing compatible RXBIN, copy it to `out/bounce_linked.rxbin`
and set `CREXX_BOUNCE_NATIVE_ONLY=1` when building on the new host. Pass
`-` for the unused tool-bin directory argument in that mode.

## Run and verify

```sh
rxvm=/absolute/path/to/fresh-build/bin/rxvm
export CREXX_BOUNCE_BITCODE="$PWD/out/bounce_kernel.bc"

"$rxvm" "$PWD/out/bounce_linked.rxbin" -a 4200 aot dump > out/aot-proof.txt
"$rxvm" "$PWD/out/bounce_linked.rxbin" -a 4200 orc dump > out/orc-proof.txt
python3 reference.py out/aot-proof.txt out/orc-proof.txt
```

RXVM requires result 1331, a positive ORC materialization value on the
first ORC batch, zero for AOT and every later batch, and identical state
and count bytes across all repetitions. The independent Python reference
reconstructs generation and all steps from the seed and compares each
returned integer field, with its materialization field zeroed. The digest
uses little-endian serialization even on a big-endian host.

The three invalid inputs must produce RXPA `INVALID_ARGUMENTS` with the
corresponding details. With `CREXX_BOUNCE_BITCODE` unset, ORC must raise
`FAILURE` and AOT must reach the pass marker.

| Arguments after `-a` | Expected detail |
| --- | --- |
| `1 bad_size` | Bounce requires exactly 400 packed integer fields |
| `1 bad_state` | Bounce position or velocity is outside the supported range |
| `1 bad_backend` | Bounce backend must be 0 (AOT) or 1 (ORC) |
| `1 orc` with bitcode unset | set CREXX_BOUNCE_BITCODE to the matching Bounce kernel bitcode |

For timing, omit `dump` and use fresh RXVM processes in paired order.
Both modes load the same LLVM-dependent provider before main. A process
timer includes loader, module, console and shutdown costs. RXVM's
`first_ns` includes the first object's construction and batch transfer.
The nested `orc_materialization_ns` includes file read, bitcode parse, ORC
setup, code generation and linking. Clang front-end and IR optimization
run during experiment build. `hot_ns` covers the remaining 4,199 full
RXVM repetitions and state checks, and includes a final clock call.
`total_ns` includes first and hot phases. A stock canonical Bounce timing
compares the canonical workload with this adapter. Pair the adapter's AOT
and ORC runs to isolate the native materialization choice at this boundary.
