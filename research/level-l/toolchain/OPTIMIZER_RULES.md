# Optimizer Scaling Constitution

## 1. Repository & Pipeline Map:

This is binding engineering policy for optimizer scaling and rrxas self-build.
Future agents MUST read it with `AGENTS.md` and the sole implementation/acceptance
plan, `research/level-l/toolchain/PLAN.md`. MUST, MUST NOT and OFF-LIMITS are
requirements. Only explicit user direction can relax them. Earlier tactical
priorities do not override this constitution; it is not a second backlog.
Use the existing checkout/branch selected by the plan; preserve unrelated work. This specification
records requirements, not a claim that current passes or bootstrap satisfy them.

Level L is authored as `options levell`; its implementation below is Level B
(`options levelb`) compiled by native `rxc`. rrxas self-assembly is distinct
from replacing the Level B source compiler or bootstrapping the grammar reader.
Production compiler, assembler, VM and linker paths below are repository-relative.
Research-only paths beginning with `lib/rxfnsl/target`, `langtools/rxas`,
`tools/opt_verify` or `performance/tools/run_rrxas_selfbuild` are relative
to this directory, as are the experimental `lib/rxfnsl/analysis` modules.
Historical build paths describe a prepared cohort. The full target build
is parked; the standard SDK and native tools do not prepare it.

| Pipeline owner | Exact source path and entry point |
|---|---|
| Native B compiler | `compiler/rxc_main.c`: `main` → `compiler/rxcp_frontend_full.c`: `rxcmain` → `compiler/rxcpmain.c`: `rxcp_driver_main`. |
| Native AST and optimization | `compiler/rxcp_ast.h`; `compiler/rxcp_ast_walk.c`; `compiler/rxcp_ast_rewrite.c`; `compiler/rxcp_opt.c`: `optimise`; `compiler/rxcp_flow.c`: `rxcp_flow_analyze`; `compiler/rxcpemit.c`: `emit`; `compiler/rxcp_emit_core.c`: emission helpers. |
| Level L AST and typed IR | `lib/rxfnsl/rexx/llast.crexx`: `tree`, `rewrite.finish`; `lib/rxfnsl/rexx/llir.crexx`: `builder.finish`; `lib/rxfnsl/rexx/llirservices.crexx`: `optimise`, `rewrite`, `lower`. |
| Research CFG and liveness | `research/level-l/toolchain/lib/rxfnsl/analysis/llirgraph.crexx`: `index.liveness`, `index.accessliveness`, `live.solve`. |
| SSA | `lib/rxfnsl/analysis/llirssa.crexx`: `graph.seal`, `graph.solve`, `persistent`; `lib/rxfnsl/analysis/llirssair.crexx`: `analysis.run`. |
| Research source compilers | `research/level-l/compilers/levelc/llccompiler.crexx`: `request.run`; `research/level-l/compilers/levelc/llcfrontend.crexx`: `request.run`; `research/level-l/compilers/levelc/llcrxas.crexx`: `compilation.run`; `research/level-l/compilers/levelg/llgcompiler.crexx`: `request.run`. |
| RXAS selection/register assignment | `lib/rxfnsl/rxas/llrxas.crexx`: `program.finish`, `assignment.finish`. |
| Typed target construction/control | `lib/rxfnsl/target/lltarget.crexx`: `draft.finish`; `lib/rxfnsl/target/lltargetcfg.crexx`: `graph.run`; `lib/rxfnsl/target/lltargetflow.crexx`: `analyse`, `analysis.solve`. |
| Shared target transformations | `lib/rxfnsl/target/lltargetcleanup.crexx`: `cleanup`; `lib/rxfnsl/target/lltargetnormalize.crexx`: `normalize`, `explicit`, `bindings`, `placement`, `codeview`. |
| Target proofs and effects | `lib/rxfnsl/target/lltargettransfer.crexx`; `lib/rxfnsl/target/lltargetsummary.crexx`; `lib/rxfnsl/target/rrxasssa.crexx`. |
| Rich text / linked-image optimization | `langtools/rxas/rrxasopt-cli.crexx` → `lib/rxfnsl/target/io/rrxasopt.crexx`: `service.optimise`; `langtools/rxas/rrxaspost-cli.crexx` → `lib/rxfnsl/target/io/rrxaspost.crexx`: `optimise`. |
| Level L physical assembly | `langtools/rxas/rrxas-cli.crexx` → `lib/rxfnsl/target/io/rrxasassemble.crexx`: `service`; machine binding in `lib/rxfnsl/target/io/rrxasmachine.crexx`. |
| Native assembler passes | `assembler/rxasmain.c`: `main`; `assembler/rxas_opt.c`: `rxasquev`, `optimise`, `flushopt`; `assembler/rxas_flow.c`: `rxas_flow_optimise`; `assembler/rxas_flow_pass.c`: pass routing; `assembler/rxasassm.c`: `backptch`. |
| Native graph/proof/rewrite | `assembler/rxas_flow_graph.c`, `assembler/rxas_flow_analysis.c`, `assembler/rxas_flow_signal.c`, `assembler/rxas_flow_ssa.c`, `assembler/rxas_flow_use.c`, `assembler/rxas_flow_proof.c`, `assembler/rxas_flow_rewrite.c`. |
| Linker and VM | `linker/rxlinkmain.c`: `main`; `interpreter/rxvmmain.c`: `main`; `interpreter/rxvmintp.c`: execution core; `interpreter/CMakeLists.txt`: concrete `rxbvm`/`rxtvm`, product `rxvm`. |

Bootstrap and existing controls MUST be reused, not reinvented:

- `langtools/CMakeLists.txt` owns `rxlang_bootstrap`; native tools and the B
  library build L0 from `langtools/bootstrap/seed-reader.inc`, then generated
  L1/L2 readers. It compares **L1/L2 `llsyntax.rxas`**, not rrxas worker RXBIN.
  `langtools/doc/bootstrap.md`, `langtools/bootstrap/CMakeLists.txt` and
  `langtools/bootstrap/build-local.sh opt|noopt` own standalone preparation.
  `CREXX_LEVEL_L_NOOPT=ON` controls compiler/assembler optimization there.
- `langtools/rxas/CMakeLists.txt` owns `rrxas_bytecode` and
  `rrxas_self_assemble`; `langtools/rxas/tests/self-assemble.crexx` is the
  one-module client. Preparing this target does not launch a corpus build.
- `performance/tools/run_rrxas_selfbuild.crexx` freezes native-produced RXAS,
  assembles G0→G1→G2, links workers and compares module bytes/public ledgers.
  Its default omits two groups: explicitly select `--capabilities all`.
  Explicitly authorized E4 sessions MAY reuse these mechanisms as bounded
  benchmark/debug workloads outside `diff_oracle` (10s) and `scale_probe` (15s).
  Wrappers retain their caps and never launch self-build; RPERF-VERIFY01's
  completed tooling exclusion does not prohibit such Section 4 workloads.
  The owning Level L toolchain plan records the qualified generation scope.
- Rich optimization groups are **values, control, layout, dead, copies, assign**.
  `all` enables all six; this does not imply a generic call-inlining pass.
  `rrxasopt --engine none|current|ssa` and `rrxas --opt-level 0|1|2` are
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
- The [passive causal observer](langtools/doc/ir-design.md#passive-graph-and-proof-observation-implementation-contract)
  lives in `research/level-l/toolchain/lib/rxfnsl/analysis/llgraphobserve.crexx`.
  `research/level-l/toolchain/langtools/rxas/tests/aggregate-observe.crexx` is
  the bounded census client. No observation may demand additional proofs.
- Structural warning tool: `langtools/rxas/rrxaswarn-cli.crexx`, target
  `rrxaswarn_bytecode`, JSONL/text and structured help. Check completion and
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

- **Use N=64,128,256,512,1024 and/or `scale_probe --cell MODE N PASS` for
  immediate triage and structural refactoring.** Do not wait for N=125..2000
  or a complete five-size run. Keep 2s per-cell and 15s tool caps; stop a series
  at its cap and retain partial output. Larger ladders are optional scoped work.
- Before editing, freeze the pass, input family, algorithm, capability mode,
  output oracle, VM/providers, cold/reuse state and measurement boundaries. Isolated-group
  census is valid; keep all six groups in differential/quality and self-build
  controls. Record scaled instructions I, referenced registers R, blocks, edges,
  operand occurrences, queries and payload bytes; state other growing dimensions.
- `alpha = log2(Ticks(2N) / Ticks(N))`. For `scale_probe`, Ticks are actual
  primary-loop/pass-entry visits, including demanded input, preparation and
  dependencies by summing exclusive counts. They are a valid immediate selection
  and refactoring metric; reject logical fees and incomplete or zero-work cell counts.
  Separate elapsed-time alpha uses ordinary profiling-off Release, monotonic
  elapsed ticks and serial matched runs. Never compare visit alpha with time alpha
  or claim visits are CPU shares. Keep startup/tool preparation visible separately.
- Pick the worst observed alpha > 1.25 or an actually attempted pass/size cutoff
  (`STOPPED_AT_CAP` with `PASS_SIZE_CAP`) using counts and the responsible outer
  loop/dependency. A row unrun because of `TOTAL_WALL_CAP` is unmeasured, not a
  demonstrated slow pass; use a targeted bounded `--cell` to investigate it.
  An actual cutoff permits structural diagnosis/refactoring without a numeric
  alpha. A timeout is not an exponent; never assign one or infer linearity from it.
- Use the maximum completed adjacent-pair alpha over admitted shapes; report pairs and gaps.
  The >=0.6 reduction gate in Section 5 MAY use this bounded visit ladder:
  compare before/after maxima over the SAME completed pairs, shapes, tick units,
  capability mode and inclusive duties. Obtain comparable baseline/candidate
  points with bounded `--cell` calls where necessary (including smaller N).
  No common completed pair means reduction is unverified; merely removing a
  cutoff cannot satisfy >=0.6. Inspect newly completed larger points separately;
  never compare different surviving maxima.
- A pass with measured alpha <=1.25 and no actual pass/size cutoff is OFF-LIMITS
  for optimization edits. While any pass has alpha >1.25 or an unresolved actual
  cutoff, constant-factor micro-optimizations remain forbidden: helper inlining,
  leaf-lookup tuning and unrolling. Unmeasured passes grant no tactical permission.
- A flat leaf-profiler ranking MUST NEVER justify a helper change. Trace callers,
  outer loops/cross-products, repeated proof demand and copied volume to the
  shared owner of excessive work. Confirm growth with source bounds and actual
  visits/dispatches/bytes. Finite-range alpha is evidence, not a complexity proof.
- Compare Rexx and C with equivalent algorithm, validation, scheduling, precision
  and lifecycle. A faster different algorithm or tiny LLVM kernel does not show
  whole-pass language overhead. Keep the plan's approximately 10x comparable-native
  target separate; reducing an exponent alone does not establish feasibility.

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
- **Explicitly authorized bounded rrxas self-build is permitted as a benchmark/
  debug workload outside the lightweight oracle wrappers.** E4 qualified the
  frozen 66-module closure after earlier full runs stopped incomplete. Each
  newly selected cohort still requires a strict finite overall timeout and
  module/step cap before each run; terminate owned workers at the cap and report
  incomplete work. Do not blindly replay a full run or treat a cap as a repair.
  A session MAY start with `rrxas_self_assemble` or a named small subset before
  attempting the full closure; identify generated modules and unchanged seed inputs.
- **Convergence target: `Stage2.rxbin == Stage3.rxbin`.** Stage1/native-built G0
  processes frozen original RXAS into Stage2/G1; G1 processes the SAME RXAS into
  Stage3/G2. Use `--capabilities all`, matching ordered inputs, metadata policy,
  settings, VM and providers; no native optimizer fallback may supply work
  claimed as rrxas self-application. Compare completed matching G1/G2 modules
  and linked workers byte-for-byte with `cmp`, without stripping/normalization.
  Keep preparation cost separate from optimizer/generated-worker execution.
- A completed module/subset comparison qualifies only that scope. Full closure,
  linked-worker convergence and generated-worker benefit remain open until their
  own criteria complete; timeouts, unrun stages and reader-bootstrap equality
  cannot close them. Self-build is not a mandatory fast-oracle or per-pass exit
  check. Retain atomic publication and last-good artifacts on refusal/failure.

## 5. Two-Strike Rollback Protocol:

- **One pass per session. Maximum two edit attempts.** Before attempt one,
  record its clean checkpoint, exact owned paths, baseline ladder and oracle
  set in the existing plan/conversation. Preserve unrelated edits. One attempt
  is one coherent candidate plus its checks; do not reset the count by renaming
  helpers, splitting patches or moving to another session on the same blocker.
- Accept only if `alpha_before - alpha_after >= 0.6` exponent points on the
  same completed-pair set and metric defined in Section 2, with all required
  oracles passing. Lower wall time, fewer instructions or alpha <=1.25 alone
  cannot replace the 0.6 gate.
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
