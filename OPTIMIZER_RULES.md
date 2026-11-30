# Optimizer Scaling Constitution

## 1. Repository & Pipeline Map:

This is binding engineering policy for optimizer scaling and llrxas self-build.
Future agents MUST read it with `AGENTS.md` and the sole implementation/acceptance
plan, `research/level-l/toolchain/PLAN.md`. MUST, MUST NOT and OFF-LIMITS are
requirements. Only explicit user direction can relax them. Earlier tactical
priorities do not override this constitution; it is not a second backlog.
Use the existing checkout/branch selected by the plan; preserve unrelated work. This specification
records requirements, not a claim that current passes or bootstrap satisfy them.

Level L is authored as `options levell`; its implementation below is Level B
(`options levelb`) compiled by native `rxc`. llrxas self-assembly is distinct
from replacing the Level B source compiler or bootstrapping the grammar reader.
All paths below are repository-relative; generated artifacts live in the build.

| Pipeline owner | Exact source path and entry point |
|---|---|
| Native B compiler | `compiler/rxc_main.c`: `main` → `compiler/rxcp_frontend_full.c`: `rxcmain` → `compiler/rxcpmain.c`: `rxcp_driver_main`. |
| Native AST and optimization | `compiler/rxcp_ast.h`; `compiler/rxcp_ast_walk.c`; `compiler/rxcp_ast_rewrite.c`; `compiler/rxcp_opt.c`: `optimise`; `compiler/rxcp_flow.c`: `rxcp_flow_analyze`; `compiler/rxcpemit.c`: `emit`; `compiler/rxcp_emit_core.c`: emission helpers. |
| Level L AST and typed IR | `lib/rxfnsl/rexx/llast.crexx`: `tree`, `rewrite.finish`; `lib/rxfnsl/rexx/llir.crexx`: `builder.finish`; `lib/rxfnsl/rexx/llirservices.crexx`: `optimise`, `rewrite`, `lower`. |
| CFG and liveness | `lib/rxfnsl/analysis/llirgraph.crexx`: `index.liveness`, `index.accessliveness`, `live.solve`. |
| SSA | `lib/rxfnsl/analysis/llirssa.crexx`: `graph.seal`, `graph.solve`, `persistent`; `lib/rxfnsl/analysis/llirssair.crexx`: `analysis.run`. |
| Research source compilers | `research/level-l/compilers/levelc/llccompiler.crexx`: `request.run`; `research/level-l/compilers/levelc/llcfrontend.crexx`: `request.run`; `research/level-l/compilers/levelc/llcrxas.crexx`: `compilation.run`; `research/level-l/compilers/levelg/llgcompiler.crexx`: `request.run`. |
| RXAS selection/register assignment | `lib/rxfnsl/rxas/llrxas.crexx`: `program.finish`, `assignment.finish`. |
| Typed target construction/control | `lib/rxfnsl/target/lltarget.crexx`: `draft.finish`; `lib/rxfnsl/target/lltargetcfg.crexx`: `graph.run`; `lib/rxfnsl/target/lltargetflow.crexx`: `analyse`, `analysis.solve`. |
| Shared target transformations | `lib/rxfnsl/target/lltargetcleanup.crexx`: `cleanup`; `lib/rxfnsl/target/lltargetnormalize.crexx`: `normalize`, `explicit`, `bindings`, `placement`, `codeview`. |
| Target proofs and effects | `lib/rxfnsl/target/lltargettransfer.crexx`; `lib/rxfnsl/target/lltargetsummary.crexx`; `lib/rxfnsl/target/llrxasssa.crexx`. |
| Rich text / linked-image optimization | `langtools/rxas/llrxasopt-cli.crexx` → `lib/rxfnsl/target/io/llrxasopt.crexx`: `service.optimise`; `langtools/rxas/llrxaspost-cli.crexx` → `lib/rxfnsl/target/io/llrxaspost.crexx`: `optimise`. |
| Level L physical assembly | `langtools/rxas/llrxas-cli.crexx` → `lib/rxfnsl/target/io/llrxasassemble.crexx`: `service`; machine binding in `lib/rxfnsl/target/io/llrxasmachine.crexx`. |
| Native assembler passes | `assembler/rxasmain.c`: `main`; `assembler/rxas_opt.c`: `rxasquev`, `optimise`, `flushopt`; `assembler/rxas_flow.c`: `rxas_flow_optimise`; `assembler/rxas_flow_pass.c`: pass routing; `assembler/rxasassm.c`: `backptch`. |
| Native graph/proof/rewrite | `assembler/rxas_flow_graph.c`, `assembler/rxas_flow_analysis.c`, `assembler/rxas_flow_signal.c`, `assembler/rxas_flow_ssa.c`, `assembler/rxas_flow_use.c`, `assembler/rxas_flow_proof.c`, `assembler/rxas_flow_rewrite.c`. |
| Linker and VM | `linker/rxlinkmain.c`: `main`; `interpreter/rxvmmain.c`: `main`; `interpreter/rxvmintp.c`: execution core; `interpreter/CMakeLists.txt`: concrete `rxbvm`/`rxtvm`, product `rxvm`. |

Bootstrap and existing controls MUST be reused, not reinvented:

- `langtools/CMakeLists.txt` owns `rxlang_bootstrap`; native tools and the B
  library build L0 from `langtools/bootstrap/seed-reader.inc`, then generated
  L1/L2 readers. It compares **L1/L2 `llsyntax.rxas`**, not llrxas worker RXBIN.
  `langtools/doc/bootstrap.md`, `langtools/bootstrap/CMakeLists.txt` and
  `langtools/bootstrap/build-local.sh opt|noopt` own standalone preparation.
  `CREXX_LEVEL_L_NOOPT=ON` controls compiler/assembler optimization there.
- `langtools/rxas/CMakeLists.txt` owns `llrxas_bytecode` and
  `llrxas_self_assemble`; `langtools/rxas/tests/self-assemble.crexx` is the
  one-module client. Preparing this target does not launch a corpus build.
- `performance/tools/run_llrxas_selfbuild.crexx` freezes native-produced RXAS,
  assembles G0→G1→G2, links workers and compares module bytes/public ledgers.
  Its default omits two groups: explicitly select `--capabilities all`.
  Reuse its mechanisms under E4; do not blindly relaunch the stopped campaign.
- Rich optimization groups are **values, control, layout, dead, copies, assign**.
  `all` enables all six; this does not imply a generic call-inlining pass.
  `llrxasopt --engine none|current|ssa` and `llrxas --opt-level 0|1|2` are
  distinct controls. Native `rxc -n` and `rxas -n` independently disable their
  optional optimization. `rxc -n` still performs mandatory lowering/analysis.
- Reuse `tests/rxas_optimizer/check_optimizer.cmake`,
  `langtools/rxas/tests/check-optimizer.py`,
  `research/level-l/toolchain/tests/check-optimization-confidence.cmake`, and
  maintained `langtools/rxas/tests/postlink/` independent handwritten witnesses.
  Library analysis checks live in `langtools/tests/library/`; bootstrap checks
  in `langtools/tests/check-bootstrap.py` and `check-bootstrap-lifecycle.py`.
- VM profiling: `CREXX_VM_PROFILING=ON`; `--profile=counts` or
  `--profile=timing`, `--profile-output PATH` (CSV by suffix).
  `interpreter/rxvmprofile.c` and `interpreter/rxvminstrument_profile.h` own it;
  `docs/books/crexx_programming_guide/profiling.md` documents resource/sequence
  views too. Counts, instrumented timing and ordinary Release timing differ.
- Passive causal observer: `lib/rxfnsl/analysis/llgraphobserve.crexx`, documented
  in `langtools/doc/ir-design.md`; `langtools/rxas/tests/aggregate-observe.crexx`
  is the bounded census client. No observation may demand additional proofs.
- Structural warning tool: `langtools/rxas/llrxaswarn-cli.crexx`, target
  `llrxaswarn_bytecode`, JSONL/text and structured help. Check completion and
  truncation; a clean scan proves neither correctness nor absence of costly
  copies/literals. TRACE is a semantic/debug facility, not a timing substitute.
  `debugger/rxdb.crexx`, `debugger/rxdb_gui.crexx` and
  `docs/ai-context/CREXX_DEBUGGING.md` own existing stepping/TRACE tooling.
- Matched Rexx/C kernels, packed/bulk RXPA controls, phase/count preparation and
  liveness solver controls already live under
  `research/level-l/toolchain/experiments/{common,rexx,native}/`;
  `common/README.md` owns commands, flags, boundaries and equivalent duties.
  Reuse observer-off `--ticks 0` / `--timers 0` modes where documented for
  ordinary timings; native assembly/RXAS inspection complements attribution.

## 2. Asymptotic-First Law (Hard Ban on Premature Tactical Tuning):

Current oracle tooling uses N=64,128,256,512,1024, a hard 2-second (pass, size)
cutoff and 15-second CLI cap (diff: 10 seconds). Stop doubling that pass at its cap;
mark larger sizes `STOPPED_AT_CAP`. Report only available completed ratios.
This bounded baseline does not require the full research ladder below.

- Before editing, freeze the pass, input family, algorithm, all-six-group
  configuration, output oracle, VM/providers and measurement boundaries.
  Use **N = 125, 250, 500, 1000, 2000** and all four adjacent doubling pairs:
  `alpha = log2(Ticks(2N) / Ticks(N))`.
- `Ticks(N)` means measured elapsed monotonic-clock ticks for one complete
  invocation of that pass, including demanded callees and first-use preparation.
  Use ordinary profiling-off Release and serial matched runs for the time gate.
  Use the same counter/frequency and adequate resolution; normalize batches by
  invocations, with identical explicitly reset cold/reuse state in both versions.
  Existing logical budget fees are NOT ticks or CPU work.
  Keep preparation of tools, process startup, observers and output separately
  visible; no guessed overhead subtraction or overlapping inclusive totals.
- Define N's scaled dimension before running. Report instructions I, referenced
  registers R, blocks, CFG edges, operand occurrences, queries and payload bytes;
  hold other independent dimensions fixed or state their growth. Exercise the
  real self-build shape and adverse order, not only an easily folded chain.
- Use the **maximum** adjacent-pair alpha across admitted shapes as pass alpha.
  Retain the four values in the conversation. Missing, noisy, truncated,
  timed-out or zero-work cells are unresolved, never evidence of linearity.
  Confirm time growth with actual visits, dispatches, copies/bytes and source
  loop bounds. Finite-range alpha is empirical evidence, not a complexity proof.
- **Any pass with alpha <= 1.25 is OFF-LIMITS for optimization edits.**
  **While ANY pass has alpha > 1.25, constant-factor micro-optimizations are
  strictly forbidden**, including helper inlining, leaf-lookup tuning and
  unrolling. Unmeasured passes do not grant tactical-tuning permission.
- A flat leaf-profiler ranking MUST NEVER justify a helper change. Trace upward
  to its callers, outer loop/cross-product, multiplicity, repeated proof demand
  and copied volume. Identify the shared owner of the excessive work first.
  Do not disguise a helper-tuning project as an algorithmic repair.
- Compare the selected algorithm in Rexx and C with equivalent validation,
  scheduling, precision and lifecycle. A faster different algorithm or a tiny
  LLVM kernel is not evidence of language overhead for the complete pass.
  Preserve the plan's approximately 10x comparable-native target as a separate
  outcome; a reduced exponent alone does not establish feasibility.

## 3. cREXX Level B / Level L Scalable Data-Structure Idioms:

- **No `Register x Instruction` Dense Scans.** RXVM registers have no small
  architectural fixed-count bound; R can scale with I. NEVER scan `0..R`
  inside `0..I`. Use sparse component-aware SSA def-use chains, or touch only
  operands of the current instruction. Do not materialize R-by-I fact tables.
- **No Restart-From-Top Fixpoints.** Ban `do while changed` sweeps that restart
  the entire AST/RXAS stream after a local rewrite. Use dirty-node/register FIFO
  worklists with head/tail indices and deduplicated membership. Enqueue actual
  dependents only when facts change; document the monotone lattice/termination
  bound. A queue without bounded enqueue/transfer counts is not a scaling proof.
- **O(1) Dense Integer Indexing Over Linear Search.** Map dense node/reg/block
  IDs directly to typed `.int[]` arrays (`def_site`, `use_count`, predecessor
  offsets), never repeated symbol/label/instruction-list searches. Rexx element
  indices are one-based: map zero-based IDs with `id + 1`; index 0 is cardinality,
  not storage. Compact sparse IDs once, rather than allocating to maximum ID.
  Use the B authoring guide; string-array helpers are not numeric-array APIs.
- **Tombstone + Single-Pass Compaction.** Never shift remaining array elements
  for each deletion. Mark dead instructions as internal NOP/tombstones; compact
  once in O(N) at pass exit, updating labels and references with one remap.
  Never build output with repeated `buf = buf || ...` inside loops. Collect
  chunks or use a capacity-managed builder and materialize once. Account for
  bytes copied, not just append calls. Tombstones must not erase required effects.
- **Precomputed Structural Queries.** Build predecessor lists and use counts
  once when demanded, in O(N) per unchanged graph; here N includes vertices, edges and operand
  occurrences. Index an established dominator tree with DFS entry/exit numbers
  in O(N), so dominance queries are O(1). Ordinary CFG DFS numbers do NOT prove
  dominance. Dominator-tree construction needs its own justified algorithm and
  scaling evidence; interval numbering alone is not a linear-construction proof.
  The admitted construction must meet the required linear bound, or remain a
  named blocker rather than a falsely asserted invariant.
- Maintain structural facts incrementally on splice, with explicit affected
  dependencies and owner/revision validity. Edge changes can affect nonlocal
  dominators; if no sound bounded update exists, block the transformation and
  report it. NEVER query stale facts, recompute a whole graph inside a getter,
  or hide repeated global rebuilds behind invalidation. Include handler/resume
  edges. Unknown flow pins affected edits; it is not an absent edge.
- Borrow immutable owners across helpers; do not copy a whole tree/record to
  read one attribute. Checked entry establishes validity for a mutation-free
  region; trusted access reuses it. Update use-def counts for removed and added
  operands, preserve unchanged facts, and charge actual changed dependencies.
  Representation changes must preserve VALUE semantics and explicit lifetimes.

## 4. Mandatory Structural & Semantic Invariants:

Every pass exit MUST preserve these invariants; no speed result waives them:

- Valid explicit RXVM component/register types, required conversions, numeric
  context, overflow/failure ordering and destination retirement. VM values may
  carry multiple components; do not invent a single-type-per-register contract.
- Accurate use-def/use counts, valid owner/revision facts, branch labels and
  control targets, including selected signal handlers and resume continuations.
  Update or explicitly invalidate affected analyses before any consumer runs.
- Identical defined RXVM runtime output and observable values/control/errors/
  ownership between no-opt and opt. Compare complete results and accounting
  under their contracts; do not require identical charges across changed work.
  Preserve independent handwritten quality/positive-rewrite oracles. The accepted
  descriptive TRACE/address/introspection SHRUGs still apply; executable TRACE
  and SIGNAL semantics remain binding. Identical instruction layout is not required.
- **Future self-hosting target: `Stage2.rxbin == Stage3.rxbin`.**
  Bootstrap is NOT the current baseline or a current tooling/pass-exit check.
  Do not build or execute Stage2/Stage3 until a future scope explicitly selects it.
  For this llrxas scope, Stage1 is the native-built seed (runner G0); Stage1
  processes frozen original module RXAS into Stage2 (G1); Stage2 processes the
  SAME RXAS into Stage3 (G2). Link the identical ordered module closure with
  identical providers, metadata policy, settings and all six groups. Compare
  every generated module and the final linked worker byte-for-byte (`cmp`),
  without post-hoc stripping/normalization to manufacture equality. No native
  optimizer fallback may supply the work claimed as llrxas self-application.
- Keep future bootstrap acceptance unverified; reader-bootstrap equality or
  one module cannot establish it. Current lightweight tools must not launch it.
  Retain atomic publication and last-good artifacts on refusal/failure.

## 5. Two-Strike Rollback Protocol:

- **One pass per session. Maximum two edit attempts.** Before attempt one,
  record its clean checkpoint, exact owned paths, baseline ladder and oracle
  set in the existing plan/conversation. Preserve unrelated edits. One attempt
  is one coherent candidate plus its checks; do not reset the count by renaming
  helpers, splitting patches or moving to another session on the same blocker.
- Accept only if `alpha_before - alpha_after >= 0.6` exponent points on the
  same maximum-pair measure and all required oracles pass. A lower wall time,
  smaller instruction count or alpha <= 1.25 alone cannot replace the 0.6 gate.
  This strict requirement can reject a near-linear candidate; agents MUST NOT
  silently relax it. Missing required measurements are not passes.
- If improvement is less than 0.6 after the allowed attempts, or any oracle
  validation fails on two attempts (even for different oracles), STOP and restore
  the session baseline. Any unaccepted candidate after attempt two is rolled
  back. A first failure may use the remaining attempt; no third attempt or WIP.
- Use path-scoped `git checkout <checkpoint> -- <owned tracked paths>` only
  after verifying those paths were clean at baseline and contain no intervening
  unrelated changes. Remove only session-created untracked files. NEVER use
  repository-wide checkout/reset/clean or discard another session's work.
- Write exactly the following **10-line Root-Cause Blocker Summary** into the
  existing plan's current blocker entry, filling values without extra lines;
  report it in conversation. No new plan or run-report archive. Preserve only
  the reproducible cause/next action, not raw logs or timing tables.

```text
1. Pass and canonical source owner:
2. Baseline checkpoint and restored paths:
3. Input family, N ladder and scaled dimensions:
4. Tick source and measurement boundaries:
5. Baseline alpha and causal loop/cross-product:
6. Attempt 1 mechanism and outcome:
7. Attempt 2 mechanism and outcome (or not used):
8. Failed oracle or unmet 0.6 gate:
9. Root cause established; remaining uncertainty:
10. Smallest next diagnostic or user decision required:
```
