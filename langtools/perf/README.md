# Level L Performance Toolkit (`rxbvm_audit` & `llperf`)

The Level L toolkit packages two zero-LLVM performance and algorithmic-efficiency tools alongside `rxlang` in `bin/`:

1. **`rxbvm_audit`** — an O(1) switch-VM profiler supporting low-overhead `ITIMER_PROF` statistical CPU call-stack sampling (`CREXX_RXVM_AUDIT_MODE=sample`, ~1% overhead), bounded hang/runaway diagnostics (`CREXX_RXVM_AUDIT_MAX_INSNS=<N>` and `CREXX_RXVM_AUDIT_WALL_SEC=<S>` with active-stack + JSON dump on stop), and deterministic bytecode, call-edge, recursion-depth, value-shape (`COPY_REG_REG` / `RET_REG` / loose `REQ` string shares), reference-retirement scan, and 64-way pure-call memoization-redundancy census (`CREXX_RXVM_AUDIT_MODE=census`), without source overlays or `CREXX_VM_PROFILING` rebuilds.
2. **`llperf`** (`langtools/perf/llperf.crexx`) — a packed pure Level B cREXX CLI for static Level L / Level B / RXAS anti-pattern scanning, dynamic profiling, and source-overlay-free asymptotic scaling (`alpha`) measurement.

## Quick usage

```sh
# 1. Static Level L / Level B / RXAS scan (safe read-only expose borrows, loose '=' tag checks,
#    word()/wordpos() BIFs & quadratic word loops, '||' tuple keys, recursion, and inlined
#    receiver/member object deep-copy hazards in emitted .rxas):
build/bin/llperf scan lib/rxfnsl langtools
build/bin/llperf scan lib/rxfnsl/rexx/llir.crexx --kind safe-expose-arg,quad-word-loop
build/bin/llperf scan build/langtools --include-rxas --kind inlined-self-copy,inlined-member-copy

# 2. One-shot dynamic CPU + bytecode census profile on any RXVM workload:
build/bin/llperf profile -- build/langtools/bootstrap/L2/rxlang-linked.rxbin -a langtools/grammar/levell.levell --rxas

# 3. Bounded hang / runaway diagnosis (prints active call stack and writes partial JSON):
CREXX_RXVM_AUDIT_MODE=census CREXX_RXVM_AUDIT_WALL_SEC=3 CREXX_RXVM_AUDIT_JSON=/tmp/hang.json \
  build/bin/rxbvm_audit prog.rxbin build/bin/library.rxbin -a

# 4. Subtree-scoped asymptotic scaling exponent (alpha = log2(Insns(2N)/Insns(N))):
build/bin/llperf scale --sizes 64,128,256,512 --root my_pass -- prog.rxbin build/bin/library.rxbin -a "{N}"
```

The smoke tier checks static scanning, dynamic profiling and quadratic `alpha` detection.
To run just this check from the repository root using a configured build tree, use

```sh
cmake --build build --target qa-prep-smoke --parallel 8
ctest --test-dir build -R '^langtools_perf_toolkit$' --output-on-failure
```
