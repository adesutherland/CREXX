# Operating notes

| Area | Starting point |
| --- | --- |
| Mainline RXAS assembler (`rxas`) | Architecture and optimizer rules live in [RXAS_ASSEMBLER.md](../../docs/ai-context/RXAS_ASSEMBLER.md); human syntax and the 333-mnemonic / 527-form reference live in [docs/reference/rxas/](../../docs/reference/rxas/README.md). Sources live in `assembler/`. |
| Shared ISA & `RXBIN 008` (`binutils`) | `binutils/include/rxops.h` (530 contiguous opcodes `0..529`), `rxopeffects.h`, `rxopsignals.h`, `rxbin.h`, `rxbin008.c` and `rxgraph.c`. Guides: [RXBIN_SEMANTIC_GRAPH.md](../../docs/ai-context/RXBIN_SEMANTIC_GRAPH.md) and [RXBIN_JUMP_TABLES.md](../../docs/ai-context/RXBIN_JUMP_TABLES.md). |
| Linker (`rxlink`) | [RXLINK_LINKER.md](../../docs/ai-context/RXLINK_LINKER.md) and `linker/rxlinkmain.c`. Produces a single six-section `RXBIN 008` (`cReXx008`) container with shared constant/metadata pools. |
| Disassembler & debugger (`rxdas`, `rxdb`) | [CREXX_DEBUGGING.md](../../docs/ai-context/CREXX_DEBUGGING.md), `disassembler/` (`rxdamain.c`, `rxdadism.c`) and `debugger/` (`rxdb.crexx`, `rxdb_gui.crexx`). |
| Operation contracts & C packing | `contract/` builds `crexx-contract` over `binutils/include/rxcontract.h` ([operation_contracts.md](../../docs/books/crexx_programming_guide/operation_contracts.md)); `cpacker/` builds `rxcpack` ([rxcpack.md](../../docs/books/crexx_programming_guide/rxcpack.md)). |
| Production Level L (`langtools`, `lib/rxfnsl`) | [langtools/README.md](../../langtools/README.md) and [langtools/doc/architecture.md](../../langtools/doc/architecture.md). Built in Level B (`stage-l-libraries`, `stage-l-tools`) with zero dependency on `research/`; `tools/generate-rxas-catalog.c` generates the 530-opcode `llrxascatalog`. |
| Research Level L toolchain & RXIR | Governed by [research/level-l/toolchain/PLAN.md](../../research/level-l/toolchain/PLAN.md), [OPTIMIZER_RULES.md](../../research/level-l/toolchain/OPTIMIZER_RULES.md) and [AGENTS.md proof limits](../../AGENTS.md#mandatory-level-l-proof-and-cost-limits). `rrxas*` self-build stream is currently paused; `research/level-l/rxir/` holds the opt-in `rxir-opt` LLIR v2 / MLIR bridge. |
| Verification & layout gates | Build prerequisites via `stage-c1-toolchain`, `stage-l-libraries` or `stage-l-tools` ([CrexxBuildStages.cmake](../../cmake/CrexxBuildStages.cmake)). Run `langtools/tests/check-layout.py` and `check-compiler-isolation.py` when touching Level L boundaries, and focused component CTest regexes in a fast normal Debug tree. |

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
   verify every item on return to catch early GPT-6.2 turn exits.
