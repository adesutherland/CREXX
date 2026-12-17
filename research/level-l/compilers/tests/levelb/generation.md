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
final summary groups these times by generation and component. Add one or more
`--probe TARGET` arguments for a fresh, dependency-
closed G1 development run, for example `--probe library/time --probe @library`.
Probes share successful prerequisites in the same temporary directory and can
complete independent targets after a failure. They use a separate pass marker
and terminate before generation comparison.
