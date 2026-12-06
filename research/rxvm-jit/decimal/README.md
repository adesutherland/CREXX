# RexxCPS decimal increment experiment

The taken inner branch of `tests/benchmarks/rexxcps_levelb.crexx` reads a compound-variable string, converts to decimal, adds a decimal one and writes the formatted result. This experiment repeats that conversion and addition with scalar string state. Every result feeds the next iteration and contributes its formatted length to the reported checksum.

## Build and run

Copy the [research sources](../README.md) to scratch first. Run from this directory on AArch64 or x86-64. Set absolute paths for the checkout, a matching Clang/LLVM toolchain with ORC development libraries, and prepared cREXX tools and bytecode library.

```bash
export CREXX_REPO=/path/to/CREXX
export LLVM_CONFIG=/path/to/llvm-config
export DECNUMBER_LIB=/path/to/build/bin/libdecnumber.a
export CREXX_TOOL_BIN=/path/to/tool/bin
export CREXX_IMPORT_PATH=/path/to/imports
export RXVM_UNDER_TEST=/path/to/stock/rxbvm
export CREXX_LIBRARY=/path/to/library.rxbin

./build-native.sh
./build-rxvm.sh
./verify-decimal.sh

./decimal_jit aot 1000000 34
./decimal_jit jit 1000000 34
"$RXVM_UNDER_TEST" decimal.rxbin "$CREXX_LIBRARY" -a 1000000 34
```

Unset `DECNUMBER_LIB` to compile the same vendored decNumber sources locally when the prepared archive is unavailable. The AOT and ORC modes share the same helper objects on each host. Record which objects were used. The C kernel is compiled directly at O3 for AOT. At runtime ORC reads the same source's pre-optimization bitcode, verifies the module and checks for a kernel definition, runs LLVM's O3 passes, and materializes an entry point before either timed call. The driver rejects a null entry or one that resolves to the AOT address.

Both inputs accept decimal digits only. Count has at most eight characters and is in 0–20,000,000. Seed has at most nine characters and is in 0–900,000,000. Leading zeros are accepted and the seed is converted to its canonical integer spelling up front. Return status 2 means the CLI input was outside the supported range or syntax.

## Oracles and checks

The final string is the ordinary integer spelling of seed plus count. The checksum starts with count, because every output has at least one digit. For each crossed power of ten, add the number of outputs at or above that power. This reasoning does not use the decimal helpers.

| Count | Seed | Final value | Checksum |
| ---: | ---: | ---: | ---: |
| 0 | 34 | 34 | 0 |
| 1 | 000000008 | 9 | 1 |
| 2 | 8 | 10 | 3 |
| 3 | 99999998 | 100000001 | 26 |
| 1,000,000 | 34 | 1000034 | 5889075 |
| 0 | 900000000 | 900000000 | 0 |

The guard checks the table above and status 2 for `-1 0`, `3 900000001`, `20000001 0`, `1.0 8` and `1 0000000008` in all three modes. Inspect emitted RXAS around the loop for `STOD`, `DADD`, `DTOS`, and the checksum. In pre-optimization bitcode the three native decimal services appear as indirect calls through the service table. The optimized IR or AOT disassembly can confirm those calls remain in the loop.

## Measurement scope

Each mode reports its first and second run over freshly initialized state. Compare the second run across fresh processes. The native driver uses monotonic nanoseconds and the Level B fixture uses microseconds with midnight rollover. The native driver uses one worker, disposes of LLJIT after the two loop calls, and checks both outputs. Its ORC symbol resolver can see current-process exports to find compiler-emitted C library calls such as `strlen`. Use the locally generated bitcode. A compilation or materialization failure terminates the run.

The exact supported values remain finite, nonnegative and at exponent zero. With nine digits and the Classic rounding mode, none of the increments needs rounding. In this range mc_decimal's formatter takes the direct decNumberToString path. The native modes call decNumber's actual parse, add and format routines, use local decimal storage, and check the accumulated status at loop exit. RXVM also executes its normal value copies, decimal reserve paths, per-op diagnostics, and formatting metadata. The two native modes have the same helper boundaries, while the VM comparison includes differences in these runtime paths.

For an independent helper-residence check, sample a long AOT run or collect a call graph with `perf` on a Linux host where it is available. Count each stack once in the inclusive union of decNumberFromString, decNumberAdd and decNumberToString descendants. Report sample count and scope.

The fixture omits the original compound-variable access, other decimal operations and all other benchmark clauses. Its timings characterize only the repeated exponent-zero increment and the measured boundaries.
