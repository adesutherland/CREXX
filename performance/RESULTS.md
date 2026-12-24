# Current performance results and release closeout report

Date: 2026-12-06 (August 2026 cross-runtime scorecard retained; December 2026 RXVM engine closeout added)

Status: **RXVM engine closeout complete on Apple ARM64 (`develop`); hosted Linux gate and April 2027 RC1 candidate refresh (`PERF-RELEASE1-01`) scheduled**

Sections 1–4 below preserve the frozen 2026-08-18 cross-runtime scorecard
(`81f15918676d92a7d3e88954d94779ed759e9db8`) without pooling across source
revisions. Section 5 records the December 2026 RXVM engine closeout scorecard
on merged `develop` (`interpreter/jit/` `--jit` and `.rxnative` AOT,
`VM-FUSION-OWNERSHIP-01`, and `PERF-JIT-01-AC03` handler placement). Use
[`ROADMAP.md`](ROADMAP.md) for remaining non-VM tracks (`COMP-PIPE-01`,
`PERF-NEXT-01`, Level L `E4`) and release verification (`PERF-RELEASE1-01`).

## Executive summary

The current cREXX performance position is strong overall. All 89 tested cells
produced the expected result, and the main comparable Rexx score shows cREXX
well ahead of ooRexx. cREXX is also ahead of genuine NetRexx on the aggregate
of the four workloads that can currently be compared fairly, although NetRexx
wins Permute individually.

The broader results are deliberately not presented as “cREXX wins every
benchmark”. Modern CPython is competitive: cREXX is faster on seven of the
fourteen Python controls and CPython is faster on seven. The workloads where
cREXX is weaker provide useful evidence about object handling, containers,
ownership and some complex programs.

The formal Linux disposition for the frozen scorecard remains open. Current
product and performance scheduling belongs in [ROADMAP.md](ROADMAP.md):
Level G ownership/container contracts serve Beta 5, and bounded mechanism
reviews serve the selected Beta 6 Performance Beta. Old scorecard findings do
not authorize implementation or a new beta 3 optimization programme.

The scorecard does not itself authorize another optimization programme, and
none of these performance findings is currently a correctness defect or an
automatic release blocker. A correctness defect discovered during release
work remains a mandatory fix.

## Headline scorecard

The two cREXX columns are the direct-threaded (`rxtvm`) and portable
(`rxbvm`) execution engines. A result above 1.0 means cREXX completed the
agreed work faster.

| Comparison | Direct engine | Portable engine | Reading |
| --- | ---: | ---: | --- |
| cREXX versus ooRexx, common five | **5.47x** | **5.68x** | Strong overall cREXX result across Sieve, Permute, Bounce, Richards and Base64. |
| cREXX versus genuine NetRexx, common four | **1.32x** | **1.36x** | cREXX leads overall, although NetRexx remains faster on Permute. |
| cREXX versus CPython, equivalent common four | **1.21x** | **1.25x** | cREXX has a roughly 21–25% overall advantage on the cleanest common comparison. |

## RexxCPS scorecard

RexxCPS is reported separately in its own native unit: millions of nominal
Rexx clauses per second (MCPS). Higher is better.

| Runtime | Result | Comparison with cREXX direct | Comparison with cREXX portable |
| --- | ---: | ---: | ---: |
| cREXX 2.2d, direct (`rxtvm`) | **44.494834 MCPS** | — | — |
| cREXX 2.2d, portable (`rxbvm`) | **44.155513 MCPS** | — | — |
| ooRexx, canonical 2.2 | 39.328025 MCPS | cREXX is **13.14% faster** | cREXX is **12.27% faster** |
| Regina, canonical 2.2 | 32.589867 MCPS | cREXX is **36.53% faster** | cREXX is **35.49% faster** |
| genuine NetRexx 2.2n | 46.538486 MCPS | cREXX is **4.39% slower** | cREXX is **5.12% slower** |

This is a strong result: both cREXX engines are ahead of canonical ooRexx and
Regina and are close to the genuine NetRexx result. RexxCPS nevertheless stays
outside the common-workload aggregate because cREXX 2.2d and NetRexx 2.2n are
documented language adaptations rather than one identical source form. Keeping
it separate makes the comparison visible without overstating equivalence.

## Full timing view

These are median elapsed times in seconds, so lower is better. A dash means
that no fair, qualified result is available; it does not mean zero performance
or that the language is incapable. Java and CPython are controls and do not
enter the Rexx aggregates.

| Workload | cREXX direct | cREXX portable | ooRexx | genuine NetRexx | Java control | CPython control |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Sieve | 1.283 | 1.221 | 7.719 | 2.056 | 0.086 | 1.403 |
| Permute | 1.953 | 1.919 | 16.251 | 1.055 | 0.103 | 3.274 |
| Bounce | 1.830 | 1.774 | 4.481 | 1.964 | 0.068 | 1.872 |
| Richards | 0.333 | 0.327 | 1.833 | 1.084 | 0.056 | 0.387 |
| Towers | 1.744 | 1.772 | 1.204 | — | 0.045 | 0.123 |
| Storage | 1.356 | 1.353 | 0.053 | — | 0.043 | 0.042 |
| List | 1.270 | 1.264 | 4.661 | — | 0.057 | 0.599 |
| Mandelbrot | 0.179 | 0.170 | — | — | 0.060 | 0.462 |
| Full JSON | 0.045 | 0.042 | 0.076 | — | 0.052 | 0.059 |
| DeltaBlue | 0.448 | 0.457 | — | — | 0.053 | 0.031 |
| CD | 4.797 | 4.774 | — | — | 0.068 | 0.424 |
| Havlak | 3.606 | 3.604 | — | — | 0.133 | 1.474 |
| Queens | 1.302 | 1.284 | 10.798 | 1.933 | 0.074 | 1.716 |
| NBody | 1.728 | 1.658 | 27.328 | — | 0.046 | 0.631 |
| Base64 | 2.026 | 1.884 | 14.673 | — | — | — |

Some very short-running measurements remained noise-labelled under the formal
rules. They are retained honestly in the detailed evidence and should not be
used to justify small performance claims. The broad conclusions above do not
depend on removing any sample.

## Questions arising from the scorecard

### What do “failed” and “unresolved” mean?

They are different:

- **Failed** means a completed port reached building, execution or formal
  checking but did not pass its declared gate.
- **Unresolved** means no qualified port was completed, while the review also
  found no evidence that the language could not support it.

All current heavy missing ooRexx and NetRexx ports are unresolved, not failed.
For example, ooRexx can express the mathematics and objects needed by CD, but
no complete, checked red/black-tree port was finished. Genuine NetRexx Full
JSON is also unresolved: using Java collections to perform the main work would
make it a Java/JVM control rather than evidence of NetRexx language capability.

This is different from ooRexx Mandelbrot, where an executable attempt exists
but the arithmetic adaptation does not preserve the canonical result. That
cell is therefore “not comparable”. NetRexx Towers also executes, but its main
work uses primitive Java representations, so it is reported as a Java/JVM
control rather than genuine NetRexx capability.

### Is CPython the same as Python, and should Python be expected to be slow?

Python is the language; CPython is the particular implementation measured.
The control was an optimized CPython 3.14.6 build with profile-guided and
link-time optimization. It used the normal interpreter rather than the
experimental JIT.

The old assumption that “Python is slow” is not a useful reading of these
results. cREXX and CPython each have the lower median on seven of the fourteen
controls. cREXX leads on the clean common-four comparison and on Mandelbrot,
Full JSON and Queens. CPython leads particularly strongly on several
object-and-container workloads.

That pattern is informative. Python's ordinary lists and object references
map naturally onto those benchmark algorithms. Current cREXX sometimes needs
additional owner objects, arenas or numbered handles to express the same
relationships. Those differences are real product findings, but they also
mean that combining all fourteen rows into one “language speed” number would
be misleading.

### Where does cREXX currently struggle?

| Workload | Plain-language finding | Intended horizon |
| --- | --- | --- |
| CD | Its indexed map and object work is much slower than the Python and Java controls. The exact balance of copying, calls, allocation and mathematics still needs measuring. | Beta 6 bounded review; select only a safe, general and material mechanism. |
| DeltaBlue | Current value behaviour requires numbered handles and separate planning arrays for a complex object graph. | Beta 6 bounded review; otherwise defer. |
| Towers | Earlier evidence showed unusually high object copying, clearing and allocation. The current product needs confirming measurements. | Beta 6 bounded review; otherwise defer. |
| Havlak | This complex graph workload remains slower than Python, and optimized code is unexpectedly slower than the unoptimized form. | Beta 6 bounded review; preserve the honest benchmark. |
| Storage | The current language surface requires an extra owner object around each logical child array. This is known additional work. | Beta 5 Level G ownership/container design input. |
| List | Weak references require an extra ownership arena to keep list nodes alive. | Beta 5 Level G ownership/container design input. |
| NBody | cREXX is much faster than the ooRexx adaptation but behind CPython; floating-point, object and native-math costs have not yet been separated. | Beta 6 evidence queue. |
| Permute | cREXX beats ooRexx and CPython but remains behind genuine NetRexx on this recursive workload. | Beta 6 call/value evidence queue. |

The first four are bounded mechanism reviews, not promises to change
production code. Use current residual-cost evidence, semantic proof and the
first ordinary Release verdict before selecting an improvement.

## Release disposition

The [closeout plan](PERFORMANCE-CLOSEOUT-PLAN.md) records the December 2026
dispositions closing `PERF-CLOSEOUT-01` and the RXVM engine performance queue
([`DECISIONS.md`](DECISIONS.md)). Sections 1–4 above describe
`81f15918676d92a7d3e88954d94779ed759e9db8`; Section 5 below records the
December 2026 `develop` RXVM closeout panel on Apple Silicon (`arm64` Release).
Current release status is determined by tags and the
[release notes](../docs/releases); it is not inferred from these measurements.

---

## December 2026 RXVM Engine Closeout Scorecard (`develop`, macOS ARM64 Release)

Measured on merged `develop` (AppleClang `-O3 -DNDEBUG`, `CREXX_VM_PROFILING=OFF`,
default `profile-20` handler panel, balanced pairwise forward/reverse rounds,
every workload oracle verified). Precompiled `.rxnative` bundles execute with
zero runtime LLVM dependency.

### 1. Throughput, `.rxnative` Artifact Cost, and Peak RSS (`portfolio-v3` + 66-module `rrxasopt`)

Executable sizes: `rxtvm` `2,328,824 B` (`2.22 MiB`), `rxbvm` `2,328,680 B`
(`2.22 MiB`), optional `librxvm_jit_orc.so` `289,136 B` (`282 KiB`).

| Workload | `.rxnative` (build) | `rxtvm` stock (s) | `rxtvm` `--jit` cold / warm (s) | `rxtvm` `.rxnative` (s / speedup) | `rxbvm` stock (s) | `rxbvm` `.rxnative` (s / speedup) | `rxtvm` Peak RSS stock / `--jit` / AOT (MiB) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Sieve (5,500) | 33.5 KiB (0.07s) | 1.392 | 0.607 / 0.601 | **0.618 (2.25x)** | 1.244 | **0.631 (1.97x)** | 17.6 / 43.5 / 18.8 |
| Permute (5,000) | 33.5 KiB (0.06s) | 2.322 | 0.910 / **0.922** | **0.974 (2.38x)** | 2.214 | **0.976 (2.27x)** | 16.1 / 42.4 / 17.3 |
| Bounce (4,200) | 33.6 KiB (0.08s) | 1.968 | 0.576 / 0.563 | **0.521 (3.78x)** | 1.835 | **0.525 (3.50x)** | 16.6 / 43.1 / 17.6 |
| Richards (20) | 82.4 KiB (0.20s) | 0.357 | 0.215 / 0.145 | **0.124 (2.87x)** | 0.339 | **0.126 (2.69x)** | 16.4 / 42.9 / 17.5 |
| Towers (100) | 33.6 KiB (0.07s) | 2.143 | 1.933 / 1.958 | **1.938 (1.11x)** | 2.146 | **1.927 (1.11x)** | 16.5 / 42.8 / 17.7 |
| Storage (20) | 33.6 KiB (0.07s) | 1.637 | 1.562 / 1.536 | **1.454 (1.13x)** | 1.644 | **1.460 (1.13x)** | 206.4 / 370.0 / 207.5 |
| List (2,000) | 33.7 KiB (0.08s) | 1.496 | 0.953 / **0.940** | **0.966 (1.55x)** | 1.431 | **0.962 (1.49x)** | 16.4 / 43.0 / 17.6 |
| Mandelbrot (500) | 33.5 KiB (0.05s) | 0.172 | 0.184 / 0.185 | 0.177 (0.97x) | 0.181 | 0.183 (0.99x) | 16.1 / 42.1 / 17.3 |
| Full Json (10) | 163.3 KiB (0.50s) | 0.034 | 0.071 / 0.032 | **0.015 (2.29x)** | 0.032 | **0.014 (2.22x)** | 17.9 / 44.4 / 19.1 |
| DeltaBlue (500) | 163.5 KiB (0.28s) | 0.365 | 0.370 / 0.369 | **0.349 (1.05x)** | 0.369 | **0.352 (1.05x)** | 42.9 / 69.0 / 43.9 |
| CD (100) | 98.3 KiB (0.27s) | 3.626 | 3.643 / 3.603 | 3.636 (1.00x) | 3.614 | 3.612 (1.00x) | 21.3 / 51.2 / 22.5 |
| Havlak (1, 50) | 114.9 KiB (0.32s) | 0.443 | 0.431 / **0.380** | **0.384 (1.15x)** | 0.440 | **0.362 (1.22x)** | 93.1 / 121.2 / 93.7 |
| Queens (4,000) | 33.7 KiB (0.08s) | 1.430 | 0.188 / 0.156 | **0.140 (10.19x)** | 1.373 | **0.141 (9.75x)** | 16.5 / 42.8 / 17.5 |
| NBody (250,000) | 33.5 KiB (0.07s) | 1.537 | 1.574 / 1.574 | 1.565 (0.98x) | 1.381 | 1.377 (1.00x) | 16.4 / 42.5 / 17.6 |
| Base64 v2 (18,000) | 33.7 KiB (0.09s) | 2.030 | 0.199 / 0.166 | **0.138 (14.74x)** | 1.896 | **0.137 (13.87x)** | 16.3 / 42.4 / 17.4 |
| `rrxasopt` (66-mod `llearley.rxas`) | 7.32 MiB (4.91s) | 4.287 | 7.108 / **2.976** | **3.331 (1.29x)** | 4.224 | **3.305 (1.28x)** | 1090.0 / 1146.6 / 1098.9 |
| **16-workload geometric mean** | — | **1.00x** | **1.56x / 1.84x** | **1.98x** (`3.86x` common-5) | **1.00x** | **1.93x** (`3.58x` common-5) | **+1.1 MiB AOT / +26 MiB JIT** |

*Separate native-rate control (`RexxCPS 2.2d`, post-`rxfnsc` `TRACE VALUE` runtime)*:
`rxtvm` `30.87 MCPS` (`1.636 s` stock / `1.636 s` `.rxnative`), `rxbvm`
`31.58 MCPS` (`1.634 s` stock / `1.632 s` `.rxnative`); reported separately and
not pooled with the pre-`rxfnsc` August `2.2d` rate.

### 2. Static Fusion Ownership (`VM-FUSION-OWNERSHIP-01`, Stock Interpreter)

| Workload | `rxtvm` R1+R2 on (s) | `rxtvm` R1 off (s) | `rxtvm` R2 off (s) | `rxtvm` both off (s) | `rxbvm` R1+R2 on (s) | `rxbvm` both off (s) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Bounce | **1.949** | 2.134 | 1.958 | 2.128 (`1.09x`) | **1.834** | 1.974 (`1.08x`) |
| List | **1.484** | 2.238 | 1.564 | 2.324 (`1.57x`) | **1.446** | 1.996 (`1.38x`) |
| `rrxasopt` (66-mod) | **4.243** | 4.406 | 4.243 | 4.384 (`1.03x`) | **4.196** | 4.310 (`1.03x`) |
| Sieve / Richards / Towers / Storage / DeltaBlue | neutral | within ±1% | within ±1% | within ±1% | neutral | within ±1% |

### 3. Handler Placement Panel (`PERF-JIT-01-AC03`, Stock Interpreter)

- Binary sizes: `profile-20` `rxtvm` `2,328,824 B` / `rxbvm` `2,328,680 B`;
  `profile-30` `rxtvm` `2,441,736 B` (`+110 KiB`) / `rxbvm` `2,458,200 B` (`+126 KiB`).
- Median timings (`profile-20` vs `profile-30` on `rxtvm`): `Richards` `0.360 s`
  vs `0.382 s` (`profile-20` `+6.1%`), `Queens` `1.421 s` vs `1.537 s`
  (`profile-20` `+8.2%`), `Sieve` `1.395 s` vs `1.430 s` (`profile-20` `+2.5%`),
  `Mandelbrot` `0.173 s` vs `0.175 s`, `DeltaBlue` `0.364 s` vs `0.367 s`,
  `Bounce` `1.961 s` vs `1.940 s`, `rrxasopt` `4.274 s` vs `4.122 s`, `Base64 v2`
  `1.992 s` vs `1.497 s` (superseded by `0.138 s` `.rxnative` AOT). Peak RSS
  differs by `<= 0.15 MiB` across all workloads.

## Detailed sources

- [Portfolio and comparison contract](portfolio/manifest-v3.md)
- [Performance roadmap](ROADMAP.md)
- [Performance closeout plan](PERFORMANCE-CLOSEOUT-PLAN.md)
