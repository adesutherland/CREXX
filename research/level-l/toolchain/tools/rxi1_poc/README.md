# PoC-1 (`RXI1-STEP01`): Pure-Rexx `RXI1` Inline Capsule Producer & Scaling Probe

This directory contains the verification runner, synthetic RXAS fixtures, handwritten witness target, and automated CMake test harness for **`llrxi1capsule`** (`research/level-l/toolchain/lib/rxfnsl/rxas/llrxi1capsule.crexx`).

## Overview

`llrxi1capsule` extracts procedures directly from `RXBIN 008` (`cReXx008`) images (`RXM8`, `RXQ8`, `RXC8`, `RXD8`, `RXG8`) in `O(P log P + W)`, pre-caches all 530 opcode facts from `llrxascatalog` in a dense `<packed..int>` table, evaluates the six `RXAS 1.0` inline duties (`DUTY-REFLECT`, `DUTY-NUMERIC` + dead-`numsci` strip, `DUTY-SIG-POLICY` Subcase A `O(1)` wrap & Subcase B `O(B + E)` abstract-stack verifier, `DUTY-REFLIFE`, `DUTY-ALIAS`, and `DUTY-MODULE-SCOPE`) in linear `O(I)` passes, and encodes compact little-endian binary `RXI1` capsules (36-byte fixed header + constant-reference table + normalized instruction stream).

## Running the Suite

From the repository root (with `cmake-build-debug` already built):

```sh
cmake -P research/level-l/toolchain/tools/rxi1_poc/run_poc1.cmake
```

All temporary compiled `.rxas`/`.rxbin` outputs are written strictly under `cmake-build-debug/scratch/rxi1_poc/` so the Git working tree remains completely clean.

## Suite Components

- `rxi1_poc.crexx`:
  - `--corpus <build_dir>`: Evaluates `rxfnsb` (`length`, `c2d`, `pos`, `max`, `arrayinsert`, `value`, `symbol`, `sourceinfo`, `strip`, `_address`) and `StringArrayList`, verifying deterministic eligibility/rejection, round-trip `RXI1` binary decoding, and `RXI1` vs legacy `I6` `META_INLINE` byte sizes.
  - `--fixtures <fixtures_dir> <scratch_dir>`: Verifies synthetic signal-policy and normalization fixtures (`fixtures/*.rxas`), checks the rendered standalone witness against the independent handwritten oracle `fixtures/implicit_norm_multiret.expected.rxas`, and emits spliced caller harnesses executed on `rxbvm`.
  - `--gen-scale` / `--run-scale`: Runs intra-procedure (`1` proc of `N` instructions) and inter-procedure (`N` 10-instruction procs in `1` module) scaling ladders for `N in {64, 128, 256, 512, 1024}` and asserts `max(ticks_alpha) <= 1.15`.
