# Level B generation check

Compile `generation_sources.crexx` and `generation.crexx` with `rxc` and
`rxas`, then run:

```
rxbvm generation.rxbin generation_sources.rxbin library.rxbin rxfs.rxplugin \
  -a --build <prepared-build> --vm <rxbvm> --vm <rxtvm>
```

The prepared build supplies the four linked G0 tools, the generated
ISA catalogue source, and the `rxfs` provider and contract. The check copies
its source inputs into a temporary directory (or `--work <dir>`) and verifies
the pinned Unicode `SHA256SUMS` in pure Level B before building both
generations. The combined Level B and research RXAS build compiles the driver
under `llcompiler_b_generations_driver` and registers
`llcompiler_b_generations` when `CREXX_TEST_LEVELB_GENERATIONS` is enabled.

G0 produces G1 and G1 produces G2 through the switch VM. Within each generation
the compiler reads declarations from same-generation images and the prepared
`rxfs.rxbin` contract. The Level B library includes all members selected by
its owning build. The native ADDRESS declaration is a separate assembly input.
`generation_sources.crexx` identifies the standalone fixtures and superseded
assembly implementations outside that library. The Unicode property source
uses its existing Rexx generator and the pinned, checked Unicode data.

The check uses ordinary Level B compilation, RXAS level 0 with `RXI1`
inline-capsule sealing (`--seal-inline`) and `llrxlink` link-time splicing
(`PRESERVE INLINE` on library packages, `STRIP SOURCE` and `STRIP INLINE` on
root commands). It regenerates the Level L, Level B and RXAS grammar RXAS
through the previous generation's `rxlang`. The RXAS grammar uses the owning
build's four lexer workers and compact records profile. Both generations use
the same source names and compile, assembly and link settings. The assembler
uses explicit input and physical thresholds for the source corpus. Any warning
fails the check.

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
