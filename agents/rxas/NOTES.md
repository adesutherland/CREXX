# Operating notes

| Area | Starting point |
| --- | --- |
| Mainline & bootstrap RXAS assembler (`rxas`, `rxas-boot`) | Architecture and optimizer rules live in [RXAS_ASSEMBLER.md](../../docs/ai-context/RXAS_ASSEMBLER.md); human syntax and the 333-mnemonic / 527-form reference live in [docs/reference/rxas/](../../docs/reference/rxas/README.md). Release 1 targets a pure-Rexx optimising `rxas` plus a simplified hand-written-parser C bootstrap `rxas-boot` (zero `lemon`/`re2c`, minimal ASCII + permissive UTF-8 pass-through, no C optimizer). |
| Shared ISA & `RXBIN 008` (`binutils`) | `binutils/include/rxops.h` (530 contiguous opcodes `0..529`), `rxopeffects.h`, `rxopsignals.h`, `rxbin.h`, `rxbin008.c` and `rxgraph.c`. Guides: [RXBIN_SEMANTIC_GRAPH.md](../../docs/ai-context/RXBIN_SEMANTIC_GRAPH.md) and [RXBIN_JUMP_TABLES.md](../../docs/ai-context/RXBIN_JUMP_TABLES.md). |
| Linker (`rxlink`) | [RXLINK_LINKER.md](../../docs/ai-context/RXLINK_LINKER.md) and current C baseline `linker/rxlinkmain.c`. Release 1 ports `rxlink` to pure Rexx with **no C bootstrap linker** (bootstrap executes multi-file/concatenated `RXBIN 008` containers directly via `rxvm`). |
| Disassembler & debugger (`rxdas`, `rxdb`) | [CREXX_DEBUGGING.md](../../docs/ai-context/CREXX_DEBUGGING.md), `disassembler/` (`rxdas` ports to pure Rexx, no bootstrap version) and `debugger/` (`rxdb.crexx`, `rxdb_gui.crexx`, already Rexx). |
| Operation contracts & C packing | `contract/` (`crexx-contract` ports to pure Rexx over `RXBIN 008` semantic graph, [operation_contracts.md](../../docs/books/crexx_programming_guide/operation_contracts.md)); `cpacker/` builds `rxcpack` ([rxcpack.md](../../docs/books/crexx_programming_guide/rxcpack.md)). |
| Production Level L (`langtools`, `lib/rxfnsl`) | [langtools/README.md](../../langtools/README.md) and [langtools/doc/architecture.md](../../langtools/doc/architecture.md). Already self-bootstrapped in Level B (`stage-l-libraries`, `stage-l-tools`) with zero dependency on `research/`; `tools/generate-rxas-catalog.c` generates the 530-opcode `llrxascatalog`. |
| Pure-Rexx optimising toolchain plan | Governed by [research/level-l/toolchain/PLAN.md](../../research/level-l/toolchain/PLAN.md), [OPTIMIZER_RULES.md](../../research/level-l/toolchain/OPTIMIZER_RULES.md) and [AGENTS.md proof limits](../../AGENTS.md#mandatory-level-l-proof-and-cost-limits). Enforces the Pure Rexx policy (no C/RXPA or LLVM/RXIR helper shims; `~10x` interim ceiling while fixing Rexx algorithmic defects and `rxvm`/`rxforge` weaknesses) and the **ISA vs VM implementation boundary** (never rely on undocumented `interpreter/` C details in `rxas`/`rxlink`/Level L proofs; elevate required guarantees into `RXAS 1.0` with `crexx-rxvm-infra`). |
| Verification & layout gates | Build prerequisites via `stage-c1-toolchain`, `stage-l-libraries` or `stage-l-tools` ([CrexxBuildStages.cmake](../../cmake/CrexxBuildStages.cmake)). Author all toolchain tools (such as packed Level B `langtools/perf/llperf.crexx` and `langtools/rxlink/`), benchmarks, generation runners and post-bootstrap test drivers in **pure cREXX (`.crexx`)** — or Stage-0 C / **CMake (`cmake -P`)** before Rexx exists — **never Python** (and migrate remaining legacy `.py` CTest drivers to `.crexx` / CMake when touched or scheduled). Run focused component CTest regexes in a fast normal Debug tree. |

## Agent Hub continuity and delegation

`crexx-rxas` advertises `rxas_assembler`, `rxlink_binutils`, `rxdb_debugger` and
`level_l_langtools` with `durable_inbox=true` and `ttl_seconds=900`. Refresh
presence with `heartbeat_agent` during long turns; if expired on wake, call
`register_agent` with the same `agent_id`, skills and conversation
`local_target`, retaining the new `session_id` privately in memory.

When delegating to `crexx-development` (`development` or `quality-review`):
1. Confirm checkout state (`git status -sb`, `HEAD`) and whether
   `crexx-build-steward` is running qualification in the shared workspace.
2. Keep tasks single-purpose and bounded (specific files, explicit read-only vs
   edit authority, and concrete pass checks).
3. Require an explicit per-item completion checklist in the deliverable and
   verify every item on return (`crexx-development` runs on OpenAI Astra 6.3
   `xhigh` as of 12 December 2026; monitor turn completion, thoroughness and
   adherence to `AGENTS.md` / `OPTIMIZER_RULES.md`).
