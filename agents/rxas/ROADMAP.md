# RXAS Agent roadmap

| Step | Status | Outcome |
| --- | --- | --- |
| 1. Establish the RXAS Agent | Done | Registered `crexx-rxas` (`RXAS Agent`) on the Sutherland Agent Hub bound to its durable conversation inbox, verified peer directory boundaries (`agy-compilers`, `crexx-rxvm-infra`, `crexx-build-steward`, `crexx-development`), and stored role instructions and operating notes in `agents/rxas/`. |
| 2. Reconcile mainline and research toolchain docs | Done | Audited mainline RXAS/binutils/linker/disassembler/debugger/contract/cpacker, programming-guide toolchain chapters, production `langtools/` + `lib/rxfnsl/`, and `research/level-l/toolchain/` + `rxir/`; updated 30 Markdown guides to align links, `RXAS 1.0` mnemonics, `RXBIN 008` container layout and `llgenerate..request` signatures with `develop`. |
| 3. Follow-up non-doc toolchain hygiene | Awaiting direction | Review bounded code/CMake candidates surfaced during the doc audit: (a) add `.jtable`/`.jcase` keywords to `assembler/rxas_dsl.c` syntax highlighting and prune retired pass-census enums in `assembler/rxas_flow_pass.c`; (b) verify `jumpn` synthetic NaN case round-trip ordering when `rxas` reorders labels before `rxdas`; (c) align `debugger/rxdb.crexx` interactive `library` lookup path and negative load return checks; (d) update opt-in `research/level-l/toolchain/experiments/` CMake paths to retained research `lib/rxfnsl` sources after `langtools` promotion. |

For work governed by an existing component plan (such as
[research/level-l/toolchain/PLAN.md](../../research/level-l/toolchain/PLAN.md)),
link assignments to its stable step and criterion IDs and keep acceptance
criteria in that owning plan.
