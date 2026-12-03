# Frozen Level L research: target architecture

These sections describe the retained research source before its separation from
the production SDK. They are historical design contracts, not current build,
installation or qualification instructions. The former target-IO integration and
experimental native inline commands are unavailable in the production toolchain.
See the [research boundary](../../PLAN.md) and the
[production Level L guides](../../../../../langtools/README.md).

### Typed RXAS analysis and cleanup

The separate target package stores checked RXAS records over core IR.
`lltargettransfer` interprets the catalogue's ordered effects and explicit
adapter premises; `lltargetcfg` preserves actual control edges and phases.
The retained `lltargetflow` producer and demand-driven `llrxasssa` producer serve
target consumers with different internal algorithms. Cleanup's existing
`engine` argument selects `current` or `ssa`; `current` remains the preferred
default. An unavailable or refused fact keeps an optional edit unchanged.
The shared SSA kernels and typed-IR adapters are reusable qualified capabilities;
the forced-SSA cleanup integration still has an unmet elapsed replacement gate.
No automatic strategy or full-budget fallback is implemented. See the
[target strategy recipe](user-guide.md#rxas-cleanup-and-analysis-strategies) and
[target contract](../../../../../langtools/doc/rxas-design.md).

Text parsing/emission belongs to `llrxasinput`/`llrxasoutput` in the separately
selected target-I/O image. These producer libraries are not runtime dependencies
of the static application they emit. `llrxasinput` exposes distinct physical
records and strict typed-target adapters over one prepared grammar.
The separate `llrxasassemble` image binds physical records directly, preserving
same-start procedures and fallthrough without optional analysis. It selects
symbols/constants/metadata/layout/fixups in Level L and passes only resolved
cells and existing RXC7/RXD7 records through the private `rxllbincodec` binding
to common `rxbin`. The `llrxas` command packs this closure, including its native
providers; ordinary invocation needs no native assembler. Optimization defaults to OFF:
no cleanup, point flow, assignment or register renaming runs. The existing typed
and text consumers do not acquire the codec provider. See the
[physical assembler contract](rxas-design.md#assemble-physical-rxas-with-optimization-off).
OFF remains the default. Explicit level 1 uses the separate assembler image's
`llrxasmachine`/`llrxaslegacy`/`llrxaslegacyproof` composition: one symbolic
resolved queue, bounded native-family edits and demand-driven existing shared
graph/persistent facts precede the binder's final layout. Its optimizer allowance
is separate from physical assembly; the typed-reader/text-optimizer image and
native codec contract remain independent.
Selected local macOS ARM64 family, physical, runtime, resource/lifecycle and
installed-consumer checks qualify this explicit level. The maintained generated
G input and Sieve refuse at the 1M optimizer cap; an explicit larger request
does not guarantee completion. Construction cost remains
distinct from emitted-program runtime; no general native-gap, platform or
release qualification follows.
The target-I/O image's `llrxasopt` service composes those owners with existing target
cleanup and assignment. The optional `llrxasopt` command adds file input and
atomic publication, with no optimizer of its own. Input preparation has a separate
5M-work profile. Cleanup and rendering each default to 1M work; the command can
select explicit work caps without retrying. Each owner retains a 64MiB logical-byte
cap, and usage reports their sum. Grammar/lexer/parser policies remain separate.
`engine=none` uses only validated input, admission and rendering; cleanup,
assignment and point solving are not constructed. Native legacy RXAS optimization
remains an external baseline control, distinct from the Level L higher engines.
Native `rxas -n` is still the encoding bridge after this text transformation.
This optional composition is locally qualified on macOS ARM64 normal Debug with
one application VM, independent compiler/hand values, metadata/failure controls
and an installed command consumer. Disabled cleanup/native legacy correctness
and explicitly budgeted higher cleanup are separate qualified routes. Full
optimization beyond the OFF assembler, optimization tiers and broader qualification remain
future work. Large compiler cleanup cost remains an open shared-owner algorithmic
defect, and residual loop staging/branch work is an optimization limit rather
than an extra semantic duty.

