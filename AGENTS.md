# Repository Instructions

`AGENTS.md` is the canonical repository instruction file. `GEMINI.md` refers
here; do not duplicate repository policy elsewhere.

Optimizer scaling and llrxas self-build sessions MUST also obey the
[Optimizer Scaling Constitution](research/level-l/toolchain/OPTIMIZER_RULES.md). It owns the explicit
asymptotic selection, structural invariants and two-attempt rollback rules;
the existing Level L toolchain plan remains the scope and acceptance owner.

## Project context

The CMake toolchain is `rxc` (REXX to RXAS), `rxas` (assembly to bytecode),
`rxlink` (shared-pool linking) and `rxvm` (register-based execution). `rxc-c`
owns Classic C; `rxc`/`rxclib` retain typed-language/editor compatibility.
Common/C code uses `compiler/rxcp_tokens.h`, checked against the typed grammar;
do not restore generated B parser headers to that closure. Binutils `rxcontract`
owns metadata reading; `rxcp_contract` adapts it to the common AST. Preserve
inline enum/payload identities and supported optimisation shapes under
`compiler/docs/metadata_conformance.md`. C-only typed imports/editor mode need
the installed owning `rxc`. `rxcc_parse` success precedes backend validation;
it does not implement INTERPRET.

## Mandatory Level L proof and cost limits

These rules MUST govern `research/level-l/`, `lib/rxfnsl/` and `langtools/`
work, including shared analyses, inlining and cleanup. They do not authorize
weakening stable program semantics or changing the ISA.

1. **Checkpoint before complexity.** Before extending proof machinery, the
   agent MUST state briefly: **edit; observable duty; weakest shared fact;
   excluded routes/state/cost; independent handwritten target**. Use existing
   commentary/owning plans, without new reports, forms or user-approval gates.

2. **Published duty first.** The agent MUST use owning language/VM/catalogue
   contracts and accepted SHRUGs, not conservative output or implementation
   accidents. Apply the independent hand-target review under Emitted-code quality.
   Extra instructions, lifetimes, context saves or call windows MUST follow a
   required published duty. Remove semantically redundant machinery; apply
   accepted SHRUGs where relevant or record a named repair gap. Captured output
   MUST NOT become the oracle.

3. **The VM owns signal delivery and unwind.** Level L MUST NOT require an
   exhaustive account of every signal origin, timing, policy path or destination
   for ordinary cloning or an optional edit. An ignored signal MUST retain its
   defined skip/continuation and action-phase effects. Signal possibility alone
   MUST NOT havoc scalar or binding state. Genuine instruction failures,
   selected handlers, payloads, reference expiry and numeric restoration still
   retain their published observable behavior.

4. **Keep only relevant continuations.** Known local handler targets/control
   and handler-visible values MUST retain suitable CFG entries, cold effects
   and liveness; resuming-handler effects belong at the continuation. Terminal
   and nonlocal exits leaving the analyzed procedure MUST remain boundary sinks,
   not inline exits to local handlers. Full local-frame propagation into a sink
   requires an actual consumer. Unresolved local flow MUST be unknown and pin/keep
   affected optional edits; it MUST NOT trigger exhaustive destination solving.

5. **Scope uncertainty to its obligation.** Unknowns MUST affect only the
   relevant fact, edit, owned root or observable closure. One MKREF MUST NOT
   veto unrelated cleanup for the whole frame; one uncertain root MUST NOT
   justify ENDLIFE for every owned root. Identity/escape/retirement duties,
   pointer-view stability and scalar/native COPY effects MUST be distinguished.
   Preserve a genuinely exposed closure; do not infer reference creation from
   pointer aliasing or demand whole-value emptiness for an identity-only duty.

6. **Demand before solve.** Cheap structural candidate/effect/ownership
   discovery MUST precede expensive point solving. Request only the facts the
   proposed edit needs, using shared Level L owners and reusable summaries
   checked against their exact owner/revision. A full solver MUST NOT be the
   prerequisite merely to discover that unrelated frame-wide gates reject all
   candidates. Do not add a private inliner proof framework, duplicate solver
   or per-opcode permission list. Unknown precision keeps the edit unchanged.
   Optional facts/certificates MUST follow an actual consumer; reuse exact-owner/
   revision-qualified results and lazily prepared immutable inputs instead of
   eagerly publishing unused sink detail. Required control, handlers and
   observations, stale-owner rejection and resource refusal remain binding.

7. **Stop on pathological cost.** A roughly 100-instruction RXAS case taking
   tens of seconds (including the 10–30 second range) or millions of unexplained
   work units in ordinary observer-off analysis MUST remain an active
   algorithmic defect. Separate preparation/build and instrumentation costs,
   but MUST NOT dismiss it as Debug overhead or a tiny, difficult program.
   Before more proof complexity, the agent MUST stop and simplify using the
   causal explanation below. Existing overstrong-demand evidence MUST NOT
   trigger another trace merely to repeat that diagnosis.
   Budgets/timeouts are diagnostic, never repairs; this trigger adds no timing gate.

8. **Explain opcode-rule amplification.** The agent MUST connect opcode
   name/ID and source site -> specific catalogue/effect/transfer/proof rule
   (function/file) -> added fact families, alias fanout, signal edges, joins or
   materialization -> actual edit duty and necessity -> completed call/work
   counts, graph/state/iteration dimensions, repetition/copies -> minimal shared
   repair or owner-contract simplification. Use already available bounded
   counters, witnesses or source conditions; reconcile counters when used.
   Counts are not CPU time. Overlapping inclusive totals or a global first
   unknown unrelated to the writer do not establish causality. The agent MUST
   distinguish genuine opcode duties from overbroad modelling/repeated solving
   or copying: a hot opcode list alone is not a cause. When the link is unproved,
   the agent MUST state the exact gap and next bounded experiment in conversation,
   not add proof complexity or claim cause/performance diagnosis complete.
   Add no archive, run report or tests merely to produce this explanation.

9. **Simplify rather than accumulate.** For impossible/disproportionate proof,
   the agent MUST promptly surface the concrete legal case and an owning
   contract/VM or shared-analysis simplification. Do not silently accumulate
   conservative machinery. Real semantics MUST remain binding under existing
   owner/user decision gates. Add tests/opcode combinations only for a distinct
   actual risk; reuse maintained controls/hand targets under the existing
   lifecycle.

   When a published language or VM guarantee materially increases optimiser
   work or blocks a measured opportunity, explicitly propose a semantic
   alternative to Adrian. Give a minimal program that distinguishes the two
   behaviours, identify which compilers, runtimes or users rely on the current
   guarantee, and state which proofs and costs would disappear or remain.
   Distinguish a measured saving from a hypothesis. Include a narrower option
   that preserves existing behaviour when one exists. Continue work under the
   current contract until Adrian approves a change.

10. **Diagnostic mappings are descriptive.** Runtime instruction-address to
    source and register-to-variable mappings may be partial after optimisation.
    Use existing transformation mappings for a reasonable source association;
    omit a lost value/name association or report unknown. Do not preserve work,
    registers or lifetimes, or add semantic proof machinery, solely to maintain
    unoptimised diagnostic correspondence. Known associations must not advertise
    stale values in reused registers. Executable TRACE expressions/settings,
    actual SIGNAL/control effects and semantic source operations retain their
    ordinary duties. The owning contract is
    [Diagnostic TRACE and optimization](research/level-l/toolchain/langtools/doc/rxas-design.md#diagnostic-trace-and-optimization).

11. **Optimisation need not hide itself.** Physical instruction addresses,
    opcode sequences, instruction counts and descriptive call-stack/image
    information may change under optimisation. Introspection describes the
    transformed running image; no rule, proof or test may require the original
    representation merely to conceal the transformation. Possible image
    inspection, including through an unresolved call, is not a whole-module
    veto. Preserve actual values, aliasing, call/initializer effects and
    executable-address relocation. Operational parent-frame access is distinct
    from descriptive frame inspection and may require a scoped adapter or
    retained call. Hard-coded physical-layout assumptions need no-opt execution
    or supported relocation. Before strengthening any blocker, name its real
    observable duty; an existing conservative test is not that duty.

## Production and research boundaries

The Level L generator, SDK and their public packages are production components.
The default build, ordinary QA and install must work with `research/` absent.
Independent fixes and their regressions belong with the main tool they repair.
Keep experimental compiler changes under `research/rxc/`. Research may have
its own explicitly selected smoke checks and may be retained as source only.

## Checkout, branches and release status

Use the existing synchronized `develop` checkout for ordinary development,
documentation and QA. Reserve existing `hotfix` for urgent repairs promoted to
`develop`. Reconcile local changes with the current remote branch; preserve
unrelated work and ask before discarding it. Do not create ordinary topic/QA
branches or extra worktrees. Qualify the exact `develop` commit to be promoted.
`master` is the release line: update it from qualified `develop`, then tag it.

Do not infer release status from `develop`. Check tags, `docs/releases/` and
README/release notes together. Report disagreement; staged beta content is WIP
until its tag/release exists, then `develop` is WIP for the following beta.

## Core knowledge sources

Consult relevant owning docs before changing or describing syntax, AST,
validation or runtime behavior. Read only what the task needs:

- `docs/ai-context/CREXX_ARCHITECTURE.md`, `CREXX_DEBUGGING.md`,
  `CREXX_LEVELB_AUTHORING.md` and `CREXX_UNICODE.md`.
- `docs/books/crexx_language_reference/{classes_and_interfaces,data_types,statements}.md`.
- `docs/ai-context/{RXAS_ASSEMBLER,RXLINK_LINKER,RXVM_INTERPRETER,RXPP_PREPROCESSOR,CREXX_LIBS,CREXX_ASAN_TESTING}.md`.

For Level B `.rexx`/`.crexx` edits, start with the B authoring guide and copy
referenced repository patterns. Follow its fixed-vocabulary rule: internal tag
membership uses strict scalar comparisons or existing numeric codes, and ordinal
decoding preserves explicit mappings/sentinels rather than general `WORDPOS`.
Retain BIFs for genuine text/list processing. For ADDRESS, use the current environment
object/function protocol and `rxvml_address_register_callback_environment` in
the VM guide; the old command-only callback is retired. `:name` and `${name}`
are compiler auto-expose anchors; the environment owns their command meaning.

## Development, testing and delivery lifecycle

1. **Identify the stage first.** Is this a development increment, an agreed
   integration milestone or final acceptance? State whether broader QA is
   planned later. A feature or local commit is not full-solution QA. Keep full
   initiative acceptance and milestone QA open in the existing plan; do not
   create another plan or per-step run report. Explicit user-required gates
   remain binding unless the user revises them.
2. **Select the smallest meaningful development checks.** Build the changed
   component and necessary prerequisites. Test changed behavior and directly
   affected contracts, including meaningful negative, state and cleanup cases;
   use a small integration check when a boundary needs it. Default to one fast
   normal configuration and one VM. Add modes, native B/G/C comparisons, VMs,
   platforms, sanitizers, installation or compiler-wide suites only for a
   specific changed mechanism or unresolved risk. Broader registered regressions
   may remain for milestone QA/normal CI without execution at every step.
3. **Budget the whole cost.** In commentary, name the selected scope, expected
   preparation/check cost and reason; this does not require fresh approval for
   each feature. Include rebuilds, fixture compilation, review and retesting,
   considering increment size, complexity, risk and later formal QA. If QA
   dominates a small change or expands unexpectedly, stop expanding and reduce,
   batch, reuse or restructure it autonomously; explain why. Seek user scope/
   budget direction only when substantial expansion remains necessary beyond
   the agreed scope, with its concrete unresolved risk. Use no arbitrary ratio,
   weakened oracle or claim of unrun proof.
4. **Review early, qualify the feature once.** Establish independent expected
   behavior, review coherent source and first representative RXAS early, batch
   material fixes, then freeze. Later fixes receive only affected review/checks;
   formatting and documentation do not trigger code reruns. Reuse unchanged
   prepared compilers/images and valid results, checking relevant inputs rather
   than restarting a review/test/review loop. History-only merges do not
   invalidate results. Document accepted minor TRACE/presentation deviations;
   fix material wrong values, control, state, ownership or required errors.
5. **Keep native and source-only risks distinct.** cREXX/B/L edits do not require
   per-step sanitizer rebuilds/runs merely because native tools execute them.
   Native memory/ownership changes may justify focused native checks, not an
   automatic full campaign. Actual first-party ASan/LSan findings retain every
   worklist, closure and no-suppression rule below.
6. **Schedule slow tests proportionately.** For new/expanded nested tests, use
   the smallest representative normal Debug timing needed for safe scheduling,
   reusing valid timings. Registration does not require running the full
   aggregate, mode matrix or sanitizer suite. Use generous hang-protection
   timeouts and serialize costly nested groups; preserve intentional concurrency,
   explicit timeout/cancellation tests and governed Release criteria. For a
   timeout-only failure, first check logs for sanitizer/other defects, then
   replay the unchanged timed-out check once in isolation. If it passes, repair
   scheduling/timeouts before broader repetition; do not invent a product bug.
7. **Reserve broad QA for named agreed integration milestones or initiative
   completion only.** Finishing an instruction, feature or local commit does
   not create a milestone. At the agreed milestone, deliberately cover the whole
   compiler, optimisation modes, concrete VMs, platforms, delivery and sanitizers
   as agreed. Publication needs
   a current core build (reuse unchanged valid inputs), affected correctness
   checks and normal automatic CI; a local commit does not invoke publication
   gates. Release smoke, optimizer parity and CodeQL are normal workflows;
   local success does not establish hosted success. Do not dispatch or wait for
   overnight deep/stress/build-graph/full-sanitizer assurance unless expressly
   required. Production performance verdicts and actual SAN closure keep their
   separate explicit gates.
   For an agreed full functional baseline, repair and replay failing cells,
   freeze inputs, then run the complete ordinary regression suite once. Only
   after that suite is green, run the bounded two-platform component-memory
   sanitizer panel and any agreed small performance/resource screen. An actual
   sanitizer finding may require earlier focused Debug and maintained-sanitizer
   diagnosis, but does not commission an instrumented functional matrix.
8. **Finish the increment when selected checks pass.** Report input identity,
   scope, outcomes and limits in conversation, commit authorized paths and move
   on. Do not add reassurance tests or close unverified initiative criteria.
   Prepare enduring docs and publication status before pushing; do not wait for
   normal CI to make a status-only follow-up commit. Repair actual CI failures
   and link hosted results; never commit merely to mark CI green or archive
   workflow metadata. Keep plans to contracts, known limits and simple todo/done.

The sanitizer profile/preparation strategy belongs to `docs/SANITIZER-WORKLIST.md`
and `docs/ai-context/CREXX_ASAN_TESTING.md`. Daily component memory assurance
runs every day, including Sunday; compiler/assembler/linker memory producers
stop at their own output, and VM panels use ordinary producers. Daily assurance
cannot certify full release/original-producer scope. Finding closure uses
focused repair proof and appropriate bounded platform component-memory gates,
as recorded in the sanitizer worklist; it does not certify a full run. Those
guides own schedules, conservative fallback and runner details.
After ordinary functional QA, do not rerun the whole functional matrix under
ASan merely to repeat correctness proof. Select the owned native-memory panel
and focused regressions. A full original-producer sweep is required only when
a concrete finding cannot be reproduced or qualified faithfully in focused
form, or Adrian explicitly names a broad gate. Record that unresolved boundary
and the smallest necessary scope before expanding. Full release qualification
retains its separate gate.

## Emitted-code quality

Correct execution and emitted-code quality both matter. Use the lifecycle above
to select a small representative RXAS inspection, including a simple case where
unnecessary machinery is conspicuous; retain useful structural assertions.

- Set independent expectations before native comparisons. Use appropriate
  dialects/modes only where the changed mechanism needs a control; distinguish
  compiler and assembler optimisation. Classify disagreement in the new compiler,
  native compiler, runtime or oracle; never copy a native defect for parity.
- Establish the actual semantic duty before proving its detailed preservation.
  Apply accepted SHRUGs first, then request the weakest canonical shared fact
  sufficient for that duty. Exclude irrelevant state families and routes with
  cheap compositional effect facts before requesting detailed binding, path or
  symbolic-value analysis. An unrelated unknown must not invalidate that fact;
  conservative generated machinery is not evidence that an obligation exists.
  Ordinary pointer aliasing does not itself create a reference descriptor, and
  an adequately restored setting is not an outstanding context change. Review
  the owning contract before adding disproportionate proof or hot-path machinery.
- Every existing and future inlining or optimisation test needs an independently
  handwritten target solution for review. For emitted-code tests, maintain a
  small RXAS witness, including required metadata and retained procedures; tests
  may explicitly share a witness covering the same contract. Retained/negative
  cases state the expected retained shape and causal failure instead of inventing
  a successful expansion. Analysis-only controls may use independently constructed
  target graphs and explicit expected facts. An LLM sanity review must compare
  generated results with that target initially and after every golden change,
  explaining material differences by required semantics, accepted SHRUG, an
  implementation/analysis gap or a defect in the handwritten target. Never create
  the independent target by blessing captured output. Apply this requirement to
  existing tests as well as new tests; select execution scope separately through
  the development lifecycle rather than expanding a combination matrix.
- Before preserving an unusual VM behavior in an inliner/optimizer proof,
  emitted guard or test oracle, identify the valid RXAS input and intended
  observable contract, including an unwritten contract clarified by its owner.
  Ask whether a handwritten RXAS author could reasonably rely on the behavior
  and assess likely use and hot-path cost. Native output alone is evidence, not
  the contract: unchecked invalid input, recycler contents, internal allocation
  timing and implementation shortcuts do not become obligations by accident.
  If a legal case demands disproportionate machinery, review the opcode/VM
  contract and a simpler owner repair before coding special handling. Record
  a durable causal decision in the owning plan/docs, then continue other normal
  cases; rarity or cost alone never waives a legal semantic duty. Ambiguity is not
  a reason for an indefinite fail-closed rule or a new per-opcode permission list.
  Select regression cases by distinct contract risk and failure mechanism;
  do not grow an opcode-combination matrix without a new causal obligation.
- Separate metadata from instructions and caller work from helpers/libraries.
  Inspect calls, copies, frames/registers, branches, allocations and context
  setup. Line counts alone establish neither speed nor total cost.
- Preserve truthful spans, clause/provenance and TRACE/error observations,
  including control-entry mappings. Avoid repeated unchanged records/diagnostic
  updates. Use stable logical source names, with deliberate source resolution,
  rather than leaking checkout or temporary paths.
- Fix direct construction/emission defects. Classify necessary ownership/ABI
  work, admitted conservative costs and named later optimisation. Do not remove
  numeric, call or lifetime operations without proving their obligations.
- Give unresolved quality findings owners, closure checks and steps in the
  authoritative plan. Prefer structural assertions to register snapshots.
  Replacement readiness needs agreed resource/performance budgets under the
  applicable governance; ordinary research correctness is not a speed claim.

## Level L compiler delivery authority

Adrian narrowed this initiative to C on 19 October 2026. Its authoritative plan
is `research/level-l/compilers/PLAN.md`. New B/G features, proper B self-hosting
and combined replacement are outside this increment; retain their unverified
criteria and existing consumer regressions. Native B builds the implementation
and L libraries; new C requests use L parsing, IR, transformation and emission,
never native source-compiler services.

Research C closure uses the existing Classic instruction/BIF panel and a compact
interaction panel, extending maintained Classic fixtures for INTERPRET and source
calls. Known defects may remain explicitly recorded in the conformance and known
limitations document. The user guide, architecture and conformance statement own
the enduring C account; remove superseded C planning and review material after
preserving its useful contracts. Broader delivery/platform qualification,
optimisation, default replacement and release are future work, not prerequisites
for this research closure. Actual SAN findings retain their worklist obligations.
Native C's implemented coverage and approved practical TRACE scope are comparison
inputs, not correctness oracles. Keep independent L tests and native defects
explicit. Compiler policy,
generic L, shared B runtime/Unicode and RXAS/VM infrastructure have separate
owners, preserved G/C interfaces and one algorithm/data owner.

Standing authority covers reviewed local commits for the agreed C research
closure. INTERPRET and Rexx source calls are implemented under their approved
same-frontend IR contract.
Record exact contracts and obtain internal coordinator review before product
edits; select reviews/checks through the lifecycle above. Necessary C/L/shared
runtime and RXAS/VM interfaces are covered within that architecture. It does not
authorize native C frontend edits, publication, new platform/host scope, a second
runtime algorithm or unrelated native changes. Preserve explicit API/ISA,
language and platform decision gates outside this authority; the user remains
the final authority. Production performance edits retain their verdict gate.

## Working and documentation rules

- Before compiler logic, syntax, scoping or architectural edits, record the
  implementation plan described below. Ask about unapproved design changes;
  do not repeat approval requests within existing authority. For complex
  crashes/bugs, start with a minimal cREXX reproducer where practical.
- Keep findings together unless a distinct reproduced cause, component, repair,
  approval path or cross-cutting impact warrants separation. Keep distinct
  repairs reviewable; compatible publication may share exact-head QA.
- Keep owning architecture, contracts, guides, known limits and todo/done plans
  current. Fold lasting conclusions into them; remove obsolete notes, duplicate
  plans and completed handoffs. Do not retain result/timing tables, run reports,
  logs, traces, dumps, samples, receipts or hash bundles in Git or another archive.
  Ignored directories are not retention policies. Report verification in
  conversation, with hosted links when useful; delete scratch after diagnosis.
  Preserve maintained fixtures/oracles, referenced examples, licensed data and
  build inputs with named purposes; check references before deleting assets.
- Keep successful builds warning-free. Fix emitting sources and causes; do not
  hide/filter diagnostics or blanket-suppress warnings/notices. Avoid needless
  generator work on unchanged inputs.
- For temporary-file cleanup in shell tool calls, do not use `rm -f` or `rm -rf`:
  automatic review repeatedly rejects those command forms. Delete exact known
  task-created files with Python `Path(path).unlink(missing_ok=True)`. For a
  task-created temporary directory, verify its exact scope before using
  `shutil.rmtree`; never broaden cleanup with globs or suppress other errors.
- Native object providers use C RXPA factories/method bindings and checked
  `SETOBJECTTYPE` from `CREXX_LIBS.md`; examples are `tests/rxpa/rxpa_objects.c`
  and `lib/plugins/llama/typed.h`. `rxpa_classdecl` is metadata-only. Do not add
  duplicate construction/forwarding shims; preserve Rexx behavior owners. Remove
  replaced shim/build entries and update human/agent guides together.
- At library integration/delivery milestones, exercise a representative
  compile/assemble/link/run consumer through `rxc`, `rxas`, `rxlink` and `rxvm`,
  reusing unchanged prepared stages. Ordinary library edits use the development
  checks above. A repaired toolchain defect needs a focused permanent regression.
- Repair supported inlining rewrite/ownership/copyback shapes. Keep an ordinary
  call only when equivalence cannot be proved; broad fail-closed guards are not
  the final fix for a representable inline shape.
- Preserve existing RexxDoc `/** ... */` blocks, parameters, returns, authors,
  examples and notes when APIs survive. Update changed behavior/signatures in
  the same edit. Compare tag coverage for large library refactors; explain
  intentional removal when the API itself is removed.

## Plans, acceptance and continuity

Use the existing authoritative plan, written before implementation, with:

1. **Vision/outcomes:** the complete user outcome, capabilities, platforms,
   integration/delivery, constraints and approved exclusions.
2. **Stable numbered acceptance criteria:** observable pass conditions and
   verification methods, covering failure, lifecycle and packaging/platforms
   where applicable. Keep unverified criteria and later milestone QA open.
3. **Stable numbered steps:** criteria served, dependencies and decision gates;
   distinguish an increment/local commit from full initiative completion.

Keep IDs and simple current todo/done status, not run history. Name the plan in
handoffs; do not create competing scope records. After compaction/takeover, read
AGENTS and the whole plan's vision/criteria, then reconcile checkout/context.
Handoffs name accepted decisions, open criteria, blockers and next steps.
Do not weaken, defer or reinterpret outcomes because of context loss, difficulty,
time or partial delivery. Only explicit user scope changes alter acceptance;
completion requires every criterion in the currently agreed scope to be verified.

## Performance governance

**Complete the agreed diagnostic scope.** Do not stop a performance review at
the first hotspot, defect or successful repair. Examine every stage of the
agreed workload and its relevant corners, including preparation, data movement,
repeated analysis, cold/warm state, exceptional paths and cleanup where they
can affect the result. Reconcile measured time, visits and data volumes with
the owning algorithms; distinguish explained costs, independent candidates
and unresolved gaps. After a repair, remeasure the unchanged workload and
investigate the remaining costs before declaring the diagnosis complete.
Keep a concise checklist in the existing authoritative plan or conversation.
Present the full set of recommended changes together, including the evidence,
disposition and remaining verification for each item. Prioritise and sequence
implementation explicitly. Keep every approved item visible through completion
or a scope decision by the user.
This is a completeness rule within the agreed scope; it does not commission
an unbounded search, a new plan/archive or broader QA without a concrete need.

Level L research, including `research/level-l/compilers`, has no formal
performance completion/publication gate (Adrian, 15 October 2026). Do not require
Release benchmarks, fixed sample counts, AC power or a performance verdict for
ordinary research increments. Select functional/resource-limit/code-quality
checks through the lifecycle. Label incidental timings; investigate pathological
cost without automatically launching a benchmark campaign. This exception does
not waive actual SAN findings or agreed production-replacement gates.

Shared Level L graph/proof performance work uses the qualified permanent passive
observer specified by its [owning IR guide](research/level-l/toolchain/langtools/doc/ir-design.md#passive-graph-and-proof-observation-implementation-contract).
Use its bounded causal evidence to select the repair. The observer itself must preserve
ordinary allowances and proof decisions: it must not ask extra proofs or alter
solver work. This observer-only noninterference does not prohibit an approved
simplification of proof demands or algorithms.

For performance work, read `performance/AGENTS.md`, `performance/ROADMAP.md`,
`performance/PERFORMANCE-GOVERNANCE.md` and `performance/DECISIONS.md`. Keep only
durable decisions/capability limits in HEAD; report measurements in conversation.
Outside the research exception, an approved production optimisation remains
provisional: after minimum focused correctness, freeze, build ordinary
profiling-off Release, make the smallest decisive end-to-end comparison against
a valid unchanged-input baseline, report it and stop for Adrian's verdict.
Broad Debug/sanitizer/install proof, harness refinement and closeout follow that
verdict, not precede it.

## Build and installation constraints

- Linux defaults to `$HOME/.local`: `cmake --install cmake-build-release` needs
  no sudo. Runtime bytecode/plugins/helpers, `libcrexxsaa.so` and static archives
  intentionally share `bin/`; do not move archives without `crexx -native`
  packaging proof. ELF `crexxsaa` uses `$ORIGIN` to find its adjacent library.
- When broad Debug QA is selected, macOS ARM64 uses deliberate CTest parallelism
  (typically 30); other Unix hosts normally at least 10 subject to resources.
  Preserve the syntax-highlighter RESOURCE_LOCK and prove parallel stability
  before removing it. Check memory/swap and concurrent VM-core compilation when
  Release builds slow down. These notes do not commission a broad run.
- Preserve shared `rxtvm_core_objects`/`rxbvm_core_objects`; `NTHREADED` belongs
  only to the latter. `rxvm` is a symlink/copy, not a third core; MSVC builds
  only rxbvm core. Preserve `rxvm_platform_objects` and the RXPA harness's one
  `rxvm_platform_notls_objects`. Replacing sharing requires measured Release
  build impact and appropriate Debug/Release correctness proof.
- On Windows, do not overlap builds/tests in one tree. After interruption,
  stop leftover processes before retrying generated artifacts; cleanup-lock
  failures may need a serial retry. Shared-tree preparation is centrally owned.

## Agent models and escalation

Adrian prefers **GPT-6.2 Sol Extra High** (`gpt-6.2-sol`, `xhigh`) and
**GPT-6.2 Astra Extra High** (`gpt-6.2-astra`, `xhigh`). Either model is
authorised to coordinate or work as a subagent, including design, implementation,
review, build and test execution, QA and diagnostics. The coordinator assigns
execution ownership and manages shared preparation and reuse of valid results.

GPT-6.2 agents tend to end turns before completing the assigned scope. For each
assignment, the coordinator states the scope, deliverables, observable finish
conditions and required checks up front. Coordinators and workers continue
authorised work and checks through completion, verifying each finish condition
before reporting success. If a blocker or a decision for Adrian prevents part
of the work, continue any independent authorised work. If work ends early because
of that dependency or an explicit instruction to stop, state which conditions are
verified, what remains and why. Keep the work within the agreed scope and follow
the development, testing and delivery lifecycle above, including its gates for
broad QA.

The earlier **GPT-6 Astra Extra High** (`gpt-6-astra`, `xhigh`) still requires
Adrian's explicit approval for escalation on a substantial blocker or key design
decision. Explain the question and why that escalation is needed.

Use models available under the account's configured access. If the client cannot
change the active coordinator model, report that limit and preserve the chat,
checkout, running processes and completed results for continuation with the
requested model.

The coordinator inspects its own and subagent failures for explicit cybersecurity
rejections, distinguishing them from tool, build and test failures. Identify the
affected role and action, report the restriction, preserve completed work and
continue independent authorised work. Resolve rejected actions through supported
access or approval channels; do not change models merely to bypass a security
rejection or weaken task authorisation or safety requirements.

## Actual sanitizer findings and diagnostic output

Every first-party ASan/LSan or maintained sanitizer finding is a repository
blocker, including independent/pre-existing findings. Before unrelated closeout,
record `SAN-nnn` in `docs/SANITIZER-WORKLIST.md`: reproducer, concise diagnostic,
revision, owner/next action and closure check; inspect then delete temporary logs.
Never substitute a dated note or ownerless deferral.

No release/sanitizer-clean claim is allowed with open first-party SAN items.
Only explicit user assignment of outstanding platform proof to a named release
QA gate can close a bounded phase; list every open SAN item, repair evidence
and owner. It does not close/downgrade the item. Closure requires a permanent
regression for the original fault, the same focused normal Debug and
maintained-sanitizer build/test shape, replay of the original failing workload
or a focused equivalent preserving its native failure mechanism, and the
appropriate bounded platform component-memory gates in
`CREXX_ASAN_TESTING.md`. Instrument the component that owns the fault, including
native producers when implicated. Record unsupported capabilities such as
Apple LSan and retain supported Linux leak detection. A finding does not
automatically require the full functional suite under instrumentation; expand
only for an unresolved failure mechanism or an explicitly named broad gate.
Closure qualifies the repair and selected panel, not full original-producer or
release assurance. SAN-014/SAN-015 closed after current-code hosted `daily`
passed on both platforms, with Linux leaks on, as recorded in the sanitizer
worklist.

No first-party suppression, exclusion, supported-platform leak-off wrapper or
time waiver without explicit user approval; approved exceptions remain open
release blockers until repaired/requalified. Use `tools/asan-run.sh` and its
owning guide for sanitizer build/test/status/kill actions; broad hand commands
are allowed only when debugging/bypassing a broken runner. After sanitizer
repairs run the focused normal command before the matching maintained command.
For unattended work, reuse/request runner-prefix approval rather than stalling.

Redirect verbose/unbounded output (builds, `rxc -d*`, parser/fixed-point and
syntax-highlighting traces) to `mktemp` files, inspect relevant excerpts and
report conclusions. Do not filter away diagnostics or copy logs into evidence
archives; delete task-created output after updating lasting contracts, limits
or active SAN findings in their owning documents.
