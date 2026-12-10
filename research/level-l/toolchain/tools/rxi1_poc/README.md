# PoC-1 (`RXI1-STEP01`) & PoC-2 (`RXI1-STEP02`): Pure-Rexx `RXI1` Capsule Producer, Batch Splicer & 4-Step Linear Post-Inline Cleanup

This directory contains the verification runners, independent handwritten RXAS target witnesses, differential `rxbvm` harnesses, scaling probes, and CMake automation scripts for:

- **`llrxi1capsule`** (`research/level-l/toolchain/lib/rxfnsl/rxas/llrxi1capsule.crexx`) — Pure-Rexx `RXBIN008` procedure extractor, `O(I)` read-only scalar `attrlink -> attrget{i,f,s}` demoter, strict-ISA 6-duty verifier, and binary `RXI1` capsule encoder;
- **`llrxi1splice`** (`research/level-l/toolchain/lib/rxfnsl/rxas/llrxi1splice.crexx`) — Pure-Rexx `O(1)` hash-indexed `RXI1` capsule registry, call-site seal/scope/duty/budget gate, one-pass batch splicer (`0` splice/cleanup ticks on unmodified callers), 4-step `O(|F'|)` linear/bitset post-inline cleanup & bucket linear-scan local register compactor, and `RXAS 1.0` module emitter (`rxas -n` ready, zero C optimizer help).

## Running Both Suites

From the repository root (reusing prebuilt `cmake-build-debug/bin/`):

```sh
cmake -P research/level-l/toolchain/tools/rxi1_poc/run_poc1.cmake
cmake -P research/level-l/toolchain/tools/rxi1_poc/run_poc2.cmake
```

All scratch compiled `.rxas`/`.rxbin` outputs are written strictly under `cmake-build-debug/scratch/rxi1_poc/` so `git status -sb` stays completely clean.

## PoC-1 (`RXI1-STEP01` + Strict-ISA & `attrget*` Upgrade)

- **Strict Catchable Continuation Mask (`(exec_cont & 14) <> 0`)**: Distinguishes catchable continuations (`2=SKIP | 4=HANDLER | 8=UNWIND`) from untrappable `16=TERMINAL` VM panics while enforcing strict zero-link discipline across every catchable instruction.
- **Truthful `formal_wmask`**: Tracks direct, indirect/attribute (`setattrs`, `minattrs`, `attrset*`, `attrins`, `attrdel`), `refmake`, and `call*` argument mutations on `a_k` and any local `rTmp` linked to `a_k`.
- **Reusable `O(I)` Read-Only Scalar `attrlink -> attrget{i,f,s}` Demotion (`demote_attrlinks`)**: Demotes balanced read-only single-scalar `attrlink` spans (`152 -> 414/416/418`, `153 -> 413/415/417` with `[rTmp, idx, rObj]` operand swap) and tombstones matching `unlink` instructions, lifting `StringArrayList.rxbin` to **9 / 16 eligible methods** (`§factory`, `init`, `size`, `isempty`, `get`, `set`, `add`, `append`, `contains`).

## PoC-2 (`RXI1-STEP02` — `llrxi1splice.crexx`, `rxi1_poc2.crexx`, `run_poc2.cmake`)

- **`O(1)` Capsule Registry & Site Gate**: Verifies `magic == 'RXI1'` and `isa_digest == local_isa_digest` directly on the 36-byte capsule header, enforces `cross_module` `(flags & 14) == 0`, caller `DUTY-REFLECT`, `DUTY-NUMERIC` (`ctx_mode` `0`, `1`, `2` with `getnum*/setnum*` brackets where required), arity, non-self-call, and per-caller growth budget (`default 96`), supporting `call` (`39, 40`), `call1..call4` (`256..259`), and constant-loaded counted `call` (`41`).
- **One-Pass Batch Splicing & 4-Step `O(|F'|)` Post-Inline Cleanup (Modified Callers Only)**:
  1. **Step 1**: `demote_attrlinks` + constant `brflags` & integer-guard branch folding + 4-hop jump threading + `M00` forward CFG reachability + fallthrough `br` elision;
  2. **Step 2**: Chained single-use & multi-arm staged-return copy forwarding + 1-word 60-bit multi-block / exact single-block backward dead-`null` & dead-write elimination;
  3. **Step 3**: Single-block local borrow-ref elision (`refmake + reflink + unlink + refexpire -> link + unlink`);
  4. **Step 4**: Loop-cluster-extended `O(|F'| + R_temp)` bucket linear-scan local register compaction keeping original caller locals `0 .. orig_locals - 1` pinned and `.locals` flat across repeated call sites.
- **Verification Gates in `run_poc2.cmake`**:
  - `llrxi1splice.rxas` clean compile/assemble inspection (`0` warnings, `0` `wordpos`);
  - **5 Independent Handwritten RXAS Target Witnesses** (`fixtures_poc2/witness_*.expected.rxas`) assembled directly via `rxas -n`: `length -> strlen`, `pos` with omitted `?start`, 10-call `c2d` + `StringArrayList` flat `.locals`, `local-borrow-ref` elision, and retained-call controls (`cleanup_ticks == 0`);
  - **Differential `off` vs `on` `rxbvm` Execution (`RXI1-AC03`)**: BIFs + `NUMERIC DIGITS 50` `c2d("")` signal preservation + `ctx_mode=2`, `arrayinsert@32` `expose` mutation + aliased `call1 r0, f(), r0`, full 9-method `StringArrayList` cross-module workout, and unbracketed `sigbr` + balanced `SIGNAL_BLOCK` inside outer `sigcatch`;
  - **Scaling Probe (`N in {64, 128, 256, 512, 1024}`)**: Asserts `max(ticks_alpha) <= 1.1500` and `unmodified_caller_cleanup_ticks == 0`.
