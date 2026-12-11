# RXAS Agent roadmap

| Step | Status | Outcome |
| --- | --- | --- |
| 1. Establish the RXAS Agent | Done | Registered `crexx-rxas` (`RXAS Agent`) on the Sutherland Agent Hub bound to its durable conversation inbox, verified peer directory boundaries (`agy-compilers`, `crexx-rxvm-infra`, `crexx-build-steward`, `crexx-development`), and stored role instructions and operating notes in `agents/rxas/`. |
| 2. Reconcile mainline and research toolchain docs | Done | Audited mainline RXAS/binutils/linker/disassembler/debugger/contract/cpacker, programming-guide toolchain chapters, production `langtools/` + `lib/rxfnsl/`, and `research/level-l/toolchain/` + `rxir/`; updated 30 Markdown guides to align links, `RXAS 1.0` mnemonics, `RXBIN 008` container layout and `llgenerate..request` signatures with `develop`. |
| 3. Document Release 1 Pure-Rexx & C Bootstrap strategy | Done | Recorded Adrian's 10 December 2026 Release 1 architectural migration (pure-Rexx compilers `B/G/C` + future post-Release-1 `N/O`, pure-Rexx optimising `rxas`, `rxlink`, `rxdas`, `crexx-contract` with no C helper shims and `~10x` interim ceiling; zero-`lemon`/zero-`re2c` hand-written-parser C bootstrap `rxc-boot` + `rxas-boot` with link-free `rxvm` bootstrap loading) across `release-1-plan.md`, `ROADMAP.md`, `CREXX_ARCHITECTURE.md`, `RXAS_ASSEMBLER.md`, `RXLINK_LINKER.md`, `DOCS_MAP.md`, `AGENTS.md` and Level L plans. |
| 4. Build `rxas-boot` (hand-written C lexer/parser, no `lemon`/`re2c`/optimizer) | Planned (Release 1) | Replace `rxasscan.re` + `rxasgrmr.y` with a small hand-written C scanner/parser (minimal ASCII + permissive UTF-8 pass-through) and strip the C optimizer out of the bootstrap path once pure-Rexx `rxas` takes over optimisation. |
| 5. Deliver pure-Rexx `rxas`, `rxlink`, `rxdas` and `crexx-contract` | Planned (Release 1) | Promote and fix algorithmic bottlenecks in pure-Rexx optimising `rxas` (under `OPTIMIZER_RULES.md`, no C/RXPA shims), port `rxlink`, `rxdas` and `crexx-contract` to pure Rexx outside `research/`, and switch bootstrap build stages to link-free `rxvm`/`rxbin008` multi-module loading until Stage-1 Rexx `rxlink` is built. |
| 6. Targeted toolchain bug/hygiene fixes | Awaiting direction | Review bounded audit candidates where still relevant under the Release 1 plan: `jumpn` synthetic NaN case round-trip ordering, `debugger/rxdb.crexx` interactive `library` lookup and negative load return check, and opt-in `research/level-l/toolchain/experiments/` CMake paths. |

The [Release 1 RXI1 plan](../../research/level-l/toolchain/PLAN.md#release-1-rxi1-inlining)
owns acceptance for the following work.

| Plan step | Status | Outcome |
| --- | --- | --- |
| RXI1-STEP01 | Done | PoC-1. Implemented and verified pure-Rexx `llrxi1capsule.crexx` + `tools/rxi1_poc/` (`max(ticks_alpha) = 1.0280`, `14.3x` smaller than `I6`, `sigbr`/`SIGNAL_BLOCK`/corpus/`rxbvm` witness suite green). |
| RXI1-STEP02 | Done | PoC-2. Implemented and verified pure-Rexx `llrxi1splice.crexx` + `rxi1_poc2.crexx` (`max(ticks_alpha) = 1.0001 <= 1.15`, flat `.locals`, `0` unmodified-caller cleanup ticks, 5/5 handwritten RXAS witnesses, 4/4 standalone `rxbvm` differential suites) and general `rxas` scalar `attrlink → attrget{i,f,s}` demotion + strict `(cont & 14) != 0` link rule (`StringArrayList` `9/16` at cap `28`, `10/16` + `arrayinsert` at cap `32`). |
| RXI1-STEP03 | Done | PoC-3. Completed `META_PROVIDER` and `RXG8` `resolvefactory` support, verified `rxas_smt` (`z3`) scalar proofs (`smt_poc3/`, non-scalar `UNKNOWN` open), matched profiling-off Release `rxvm` and standalone `rxforge -O2` speedups (`cap = 28` and `32`) plus `Richards`/`CD` non-regression controls, and `N = 64..1024` Release build scaling (`alpha <= 1.15`) well within `10x` comparable C `rxlink` + `rxas`. |
| RXI1-STEP04 | Done | PoC-4. Extended `lib/rxfnsl/analysis/llirinline.crexx` for `arg expose` caller-slot aliasing, recorded `RXOP_CONTEXT_READ_NONE` for `STRPOS`/`FNDBLNK`/`FNDNBLNK` in `binutils/rxopmeta.c` (`rxfnsb.pos` `ctx_mode = 0`), promoted `llirinline`, `llrxi1capsule` (`default max_insns = 40`) and `llrxi1splice` (two-tier `default max_growth = 160`) into production `rxfnsl-analysis.rxbin` and `rxfnsl-rxas.rxbin`, verified `llccompiler`/`llgcompiler` shared-owner `service.ctl` closures (`5/5` compiler CTests), and verified the physical `research/`-absent default build (`2,886/2,886`), `418/418` ordinary QA CTests, `cmake --install`, and an isolated `<install>/bin` `rxc -> rxas -> rxlink -> rxvm` consumer. |

For work governed by an existing component plan (such as
[research/level-l/toolchain/PLAN.md](../../research/level-l/toolchain/PLAN.md)),
link assignments to its stable step and criterion IDs and keep acceptance
criteria in that owning plan.
