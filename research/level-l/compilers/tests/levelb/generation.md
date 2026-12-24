# Level B generation check

Compile `generation_sources.crexx` and `generation.crexx` with `rxc` and
`rxas`, then run:

```
rxbvm generation.rxbin generation_sources.rxbin library.rxbin rxfs.rxplugin \
  -a --build <prepared-build> --vm <rxbvm> --vm <rxtvm>
```

The prepared build supplies the four linked G0 tools (`rxlang`, `llrxc-b`,
`llrxas` and `llrxlink`), the generated ISA catalogue source, and the `rxfs`
provider and contract. The harness keeps the logical names `llrxas` and
`llrxlink` for the linked images in both generations. The forged G0
commands are `bin/rxas` and `bin/rxlink`.
The check copies its source inputs into a temporary
directory (or `--work <dir>`) and verifies the pinned Unicode `SHA256SUMS` in
pure Level B before building both generations. Every source unit comes from the
promoted `'ordinary'` production packages (`library`, `rxfnsl`, `rxfnsl-rxas`,
`rxfnsl-analysis`, `rxfnsl-rxas-assemble`), promoted `langtools/` tools
(`rxlang`, `llrxas`, `llrxlink` and shared `common` modules) and the Level B
compiler (`llrxc-b`), with zero dependency on `research/level-l/toolchain/`.
The Level B compiler build compiles the driver under
`llcompiler_b_generations_driver` and registers `llcompiler_b_generations` when
`CREXX_TEST_LEVELB_GENERATIONS` is enabled.

G0 produces G1 and G1 produces G2 through the switch VM. Within each generation
the compiler reads declarations from same-generation images and the prepared
`rxfs.rxbin` contract. The Level B library includes all members selected by
its owning build. The native ADDRESS declaration is a separate assembly input.
`generation_sources.crexx` identifies the standalone fixtures and superseded
assembly implementations outside that library. The Unicode property source
uses its existing Rexx generator and the pinned, checked Unicode data.

The check uses ordinary Level B compilation, `llrxas` physical RXAS
optimisation at `-O1` (or `-O0` / `-O2`; positive levels seal eligible `RXI1`
inline capsules by default) and `llrxlink` link-time call-DAG `RXI1` splicing
(`PRESERVE INLINE` on library packages, `STRIP SOURCE`, `STRIP INLINE` and
`GC PROCS` on root commands). With `--forge-tools`, G1 tools are AOT-forged via
`rxforge -O2 -s --no-stdlib` before building G2. It
regenerates the Level L, Level B and promoted RXAS (`lib/rxfnsl/assemble/rxas.rxl`)
grammar RXAS through the previous generation's `rxlang`. The RXAS grammar uses
the owning build's four lexer workers and compact records profile. Both
generations use the same source names and compile, assembly and link settings.
`llrxas` supplies production-scale default CLI advisory thresholds so large
generated modules assemble cleanly with `-O1` without boilerplate `--limit` or
`--work` flags; any unexpected warning fails the check.

The G1 tools first compile, assemble and link the maintained nested-arithmetic
fixture and run it on `rxbvm`. `LEVEL_B_GENERATION|PASS` also requires byte-
identical generation artifacts and the maintained SDK consumer's expected
output on both VMs. Each construction operation reports elapsed seconds. The
final summary groups these times by generation and component. Elapsed time
is diagnostic only. Older invocations can still pass a positive `--timeout`
value without imposing a deadline. Add one or more
`--probe TARGET` arguments for a fresh, dependency-
closed G1 development run, for example `--probe library/time --probe @library`.
Probes share successful prerequisites in the same temporary directory and can
complete independent targets after a failure. They use a separate pass marker
and terminate before generation comparison.

## Reusable generations for QA

The **Check GEN-01 changes** pull request workflow runs the source build
on Linux when the generation inputs change. The workflow invokes
`scripts/qa-generations.sh`, which runs the Level B generation packager.
Ordinary production, installation and QA do not require the research tree.

Linux x64, Apple ARM64, Intel macOS and Windows MinGW use both concrete VMs.
MSVC supplies only `rxbvm`. Its lanes stop after G1 and the nested arithmetic
check. MSVC never establishes GEN-01 convergence or a two-VM result. An external
interruption leaves that host's result open.

The research seed `compiler-g0` contains the four linked images, the native
VMs, the generation driver and its library, the generated catalogue and the
native `rxfs` provider with its separate declaration. The generation profile
uses Release bytecode with JIT, llama and the external editor parser disabled.
The grammar generation inside GEN-01 still runs. The seed probe compiles and
assembles `library/time` in isolated scratch. The driver owns a fresh
subdirectory separate from its seed and the retained packages. Its phase
timings are diagnostic. Only ordered probe, comparison, consumer and
completion markers establish success.

Before either reuse or a cold build, the Windows Actions job restores the
indexed text of the generation inputs. Windows checkout conversion can turn
one LF after a continuation comma into two separators in the Level B
frontend. The job accepts a line-ending repair only when the resulting
bytes match the Git blob. The source identity covers the restored text,
including the SDK fixture and Unicode checksum list. Pinned Unicode data
and binary files remain untouched. This checks the repository sources and
does not qualify the compiler's handling of arbitrary CRLF input.

`toolchain-g1` and `toolchain-g2` retain the nine linked products, module
RXAS and RXBIN files and regenerated Unicode source. G1 consumes G0. G2
consumes G1 and must reproduce its bytes before the SDK observation on both
VMs. Retained packages exclude transient import directories, controls and
logs. Each `generation.json` records the file digests, source input digest,
optimisation level, host and predecessor identity. Only reuse trusted
local outputs. A local manifest alone cannot authenticate a download.

### Local commands

Use a new output directory for each invocation. In the example `build`
and `out` are private, disposable directories outside the checkout.

```sh
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCREXX_BUILD_RESEARCH_COMPILERS=ON -DCREXX_RESEARCH_LANGUAGES=B \
  -DCREXX_PREPARE_LEVELB_GENERATIONS=ON -DCREXX_ENABLE_JIT=OFF \
  -DENABLE_LLAMA=OFF -DENABLE_PARSER_MODE=OFF
cmake --build "$build" --target llcompiler_b_generations_prepare --parallel 4
bash scripts/crexx-qa.sh scripts/qa_generations.crexx --generation G0 --build "$build" --output "$out/seed"
bash scripts/crexx-qa.sh scripts/qa_generations.crexx --generation G1 --build "$out/seed" --output "$out/first"
bash scripts/crexx-qa.sh scripts/qa_generations.crexx --generation G2 --build "$out/seed" --g1 "$out/first" --output "$out/second"
```

For a fresh comparison on a two-VM host, replace the last two commands
with the following command. The original CTest remains available through
`-DCREXX_TEST_LEVELB_GENERATIONS=ON` and still requires both VMs.

```sh
bash scripts/crexx-qa.sh scripts/qa_generations.crexx --generation G2 --fresh --build "$out/seed" \
  --g1-output "$out/first" --output "$out/second"
```

To recheck a trusted G1 or G2, add `--reuse PATH` naming that generation to
the corresponding staged command and select a new output. A G2 replay still
requires `--g1`. G0 replay takes `--reuse PATH` in addition to the build
argument and runs without accessing the original build. An incompatible
package returns status 3 before execution. An actual driver, comparison
or consumer error fails the job.
Only a full fresh G1/G2 construction may emit `LEVEL_B_GENERATION|PASS`.
The runner keeps the original probe and separate package and replay markers.
Run its packaging checks with
`bash scripts/crexx-qa.sh scripts/tests/test_qa_wave2b_rexx.crexx`.
