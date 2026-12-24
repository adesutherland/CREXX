# PoC-1 (`RXI1-STEP01`), PoC-2 (`RXI1-STEP02`) & PoC-3 (`RXI1-STEP03`): Pure-Rexx `RXI1` Capsule Producer, Batch Splicer, 4-Step Linear Cleanup & Release Benchmarks

This directory contains the verification runners, independent handwritten RXAS target witnesses, differential `rxbvm` harnesses, profiling-off Release `rxvm` & standalone `rxforge -O2` benchmarks, `POSTPERF-05` non-regression controls, Release build-cost scaling probes, and CMake automation scripts for:

- **`llrxi1capsule`** (`lib/rxfnsl/rxas/llrxi1capsule.crexx`) — Pure-Rexx `RXBIN008` procedure extractor, `RXG8` type/member/factory (`gkind` `10..12`) operand resolver, `O(I)` read-only scalar `attrlink -> attrget{i,f,s}` demoter, strict-ISA 6-duty verifier, and binary `RXI1` capsule encoder (production default `max_insns = 40`; PoC-1..3 scripts pass explicit `28`/`32` caps to keep historical benchmark and witness cohorts deterministic);
- **`llrxi1splice`** (`lib/rxfnsl/rxas/llrxi1splice.crexx`) — Pure-Rexx `O(1)` hash-indexed `RXI1` capsule registry, call-site seal/scope/duty gate with two-tier `O(|sites|)` per-caller growth budget admission (production default `160`: Tier 1 leaves `<= 12` ops before Tier 2 medium bodies `> 12` ops), one-pass batch splicer (`0` splice/cleanup ticks on unmodified callers), 4-step `O(|F'|)` linear/bitset post-inline cleanup & bucket linear-scan local register compactor, and `RXAS 1.0` module emitter (preserving classes, attributes, interfaces, members, initializers, autoloads, and required/optional `META_PROVIDER` records).

## Running All Three Suites

From the repository root:

```sh
# PoC-1 & PoC-2 (defaulting to cmake-build-debug/bin/, scratch in cmake-build-debug/scratch/rxi1_poc/):
cmake -P research/level-l/toolchain/tools/rxi1_poc/run_poc1.cmake
cmake -P research/level-l/toolchain/tools/rxi1_poc/run_poc2.cmake

# PoC-3 (defaulting to profiling-off cmake-build-release/bin/, scratch in cmake-build-release/scratch/rxi1_poc3/):
cmake -P research/level-l/toolchain/tools/rxi1_poc/run_poc3.cmake
cmake -DPOC3_CD_AIRCRAFT=100 -P research/level-l/toolchain/tools/rxi1_poc/run_poc3.cmake
```

All scratch compiled `.rxas`, `.rxbin`, and forged native binaries stay strictly inside `cmake-build-*/scratch/rxi1_poc*` so `git status -sb` remains clean.

## PoC-1 (`RXI1-STEP01` + Strict-ISA & `attrget*` Upgrade)

- **Strict Catchable Continuation Mask (`(exec_cont & 14) <> 0`)**: Distinguishes catchable continuations (`2=SKIP | 4=HANDLER | 8=UNWIND`) from untrappable `16=TERMINAL` VM panics while enforcing strict zero-link discipline across every catchable instruction.
- **Truthful `formal_wmask`**: Tracks direct, indirect/attribute (`setattrs`, `minattrs`, `attrset*`, `attrins`, `attrdel`), `refmake`, and `call*` argument mutations on `a_k` and any local `rTmp` linked to `a_k`.
- **Reusable `O(I)` Read-Only Scalar `attrlink -> attrget{i,f,s}` Demotion (`demote_attrlinks`)**: Demotes balanced read-only single-scalar `attrlink` spans (`152 -> 414/416/418`, `153 -> 413/415/417` with `[rTmp, idx, rObj]` operand swap) and tombstones matching `unlink` instructions, lifting `StringArrayList.rxbin` to **9 / 16 eligible methods** at `cap = 28` (`10 / 16` including `indexof` at `cap = 32`).

## PoC-2 (`RXI1-STEP02` — `llrxi1splice.crexx`, `rxi1_poc2.crexx`, `run_poc2.cmake`)

- **`O(1)` Capsule Registry & Site Gate**: Verifies `magic == 'RXI1'` and `isa_digest == local_isa_digest` directly on the 36-byte capsule header, enforces `cross_module` `(flags & 14) == 0`, caller `DUTY-REFLECT`, `DUTY-NUMERIC` (`ctx_mode` `0`, `1`, `2` with `getnum*/setnum*` brackets where required), arity, non-self-call, and two-tier `O(|sites|)` per-caller growth budget (`production default 160`, explicit `96`/`160`/`256` in PoC-2 witnesses), supporting `call` (`39, 40`), `call1..call4` (`256..259`), and constant-loaded counted `call` (`41`).
- **One-Pass Batch Splicing & 4-Step `O(|F'|)` Post-Inline Cleanup (Modified Callers Only)**:
  1. **Step 1**: `demote_attrlinks` + constant `brflags` & integer-guard branch folding + 4-hop jump threading + `M00` forward CFG reachability + fallthrough `br` elision;
  2. **Step 2**: Chained single-use & multi-arm staged-return copy forwarding + 1-word 60-bit multi-block / exact single-block backward dead-`null` & dead-write elimination;
  3. **Step 3**: Single-block local borrow-ref elision (`refmake + reflink + unlink + refexpire -> link + unlink`);
  4. **Step 4**: Loop-cluster-extended `O(|F'| + R_temp)` bucket linear-scan local register compaction keeping original caller locals `0 .. orig_locals - 1` pinned and `.locals` flat across repeated call sites.
- **Verification Gates**: 5 independent handwritten RXAS witnesses (`fixtures_poc2/witness_*.expected.rxas`) assembled via `rxas -n`, 4 differential `rxbvm` harnesses (`RXI1-AC03`), and `N = 64..1024` scaling (`max(ticks_alpha) <= 1.1500`, `unmodified_cleanup_ticks == 0`).

## PoC-3 (`RXI1-STEP03` — `rxi1_poc3.crexx`, `run_poc3.cmake`, `fixtures_poc3/*`)

- **Metadata Completeness**:
  - `RXD8` `META_PROVIDER` (`rec_kind == 20`): Preserves both required `.meta "<sym>"=".provider" "<prov>"` and optional `.meta "<sym>"=".provider.optional" "<prov>"` declarations so spliced modules (such as `awfy_cd`'s 3 `"rxfloat"` provider directives) auto-discover native providers in both `rxvm` and `rxforge`.
  - `RXG8` Factory Descriptors (`gkind == 12`, `resolvefactory`): Reconstructs `"rxsig1|<target>|<ret>|<args>"` directly from `RXG8` `types`, `members`, and `factories` tables for both default (`* -> <iface>`) and named (`<mname> -> <iface>..<mname>`) interface factories.
- **Matched Execution Benchmarks (`RXI1-AC04`) & `POSTPERF-05` Controls (`1` Warmup + `7` Interleaved Pairs/Triplets)**:
  - **Workload A (`bench_bifs_oop.rxas`)**: Cross-module BIF (`length`, `c2d`, `pos` with omitted `?start`) + `StringArrayList` (`§factory`, `init`, `add`, `set`, `get`, `size`, `contains`) hot loop (`off` vs `on@28`, both assembled with Release `rxas` `optimise = 1`, and `rxforge -O2` forging explicit `-O2` callee `.rxbin` modules into `off` for matched LLVM `-O2` fairness).
  - **Workload B (`bench_cap28_vs_32.rxas`)**: `28` vs `32` instruction-cap comparison across `StringArrayList.indexof` (`29` normalized ops), `rxfnsb.arrayinsert` (`31` normalized ops), and `rxfnsb.length` (`3` normalized ops) on both Release `rxvm` and standalone `rxforge -O2`.
  - **Controls C & D (`POSTPERF-05` `awfy_richards` & `awfy_cd`)**: Full Release stdlib seal (`144` `rxfnsb` + `53` `classlib` = `197` single-module `.rxbin` capsules -> `709` registered capsules at `cap = 28`), spliced and verified individually on Release `rxvm` and standalone `rxforge -O2` (`Richards(20)` and `CD(10)` fast gate / `-DPOC3_CD_AIRCRAFT=100` canonical `CD(100)`).
- **Release Build-Cost Scaling & Matched Native C Denominator (`RXI1-AC05`, `N in {64, 128, 256, 512, 1024}`, `R = 20` Cold-Reset Runs)**:
  - Reports callee capsule-sealing preparation vs C `rxas` separately, enforces `max(ticks_alpha) <= 1.1500` and Release wall-clock `max(time_alpha) <= 1.1500` (`unmodified_cleanup_ticks == 0`), compares Pure-Rexx kernel & inclusive (`llrxi1splice` + `rxas -n`) cost against Native C `rxlink` + `rxas` (`optimise = 1` on matched pre-expanded `scale_expanded_N.rxas`, enforcing `<= 10.0x`), and reports a supplementary forged native `rxi1_poc3_forge` (`rxforge -O2`) datapoint.
- **SMT checks.** With Z3 installed, the runner checks Calibration C and six handwritten rewrites or controls in [smt_poc3](smt_poc3/). The fifth preserves the mandatory attribute bounds check and forwards the supplied integer directly. The sixth keeps reference creation, borrowing and expiry outside the proof (`UNKNOWN`). Run the SMT section alone with `cmake -DPOC3_SMT_ONLY=ON -DSCRATCH_DIR=/path/to/scratch -P research/level-l/toolchain/tools/rxi1_poc/run_poc3.cmake`. Set `SMT_IMAGE` to reuse a compiled verifier.
