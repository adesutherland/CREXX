# Repository Instructions

This file governs cREXX development and QA. `GEMINI.md` points here.
Use the [ownership map](docs/DOCS_MAP.md#source-ownership) to find the component,
contract, guide and maintained tests for a change.

## Priorities and acceptance

Protect observable behaviour and published contracts first. Within those
constraints, choose the simplest design the owning component can maintain.
Before closing the work, review the implementation, its documentation and
the verification evidence that applies to the delivered inputs.

| Review | Accept the change when |
| --- | --- |
| Code | The normal entry point produces the independently expected result. Existing callers and existing data still work except where the contract changes. Control flow, names, error handling and resource lifetime are clear. The affected build is warning-free. |
| Architecture | The change lives with the component that owns the behaviour. Callers use its existing interface or a deliberately revised contract. Shared algorithms and representations have a named owner. Dependencies respect the production/research boundary. |
| Code documentation | A reader can find the contract, ownership and failure behaviour at the interface, and the reason for a non-obvious invariant beside the implementation. Update affected API docs, examples, architecture or user guidance in the same change. Preserve surviving RexxDoc content. |
| Test coverage | Map each changed observable behaviour and distinct failure risk to a maintained check with an independent expectation. Exercise the normal path and relevant boundary inputs, errors, state changes and cleanup. Verify a changed component boundary through a representative consumer. Report what passed and name any unverified criterion. |

## Checkout, branches and release status

Before editing a shared checkout, establish its absolute path, branch, HEAD,
upstream and local changes. If work overlaps the [Build Steward’s](agents/build-steward/AGENTS.md)
edits or qualification of a release candidate, agree on paths and timing
before edits. Hand off the commit and checks for publication. Recheck the branch
and staged paths before committing.

Use the existing synchronized `develop` checkout for ordinary work. Reconcile
local and upstream changes, preserve others’ work and ask before discarding it.
Reserve `hotfix` for urgent repairs promoted to `develop`. Ordinary development
and QA use no extra branches or worktrees. Qualify the exact `develop` commit,
promote it to `master`, then tag it. Verify release status against tags,
`docs/releases/`, README and release notes. Report disagreements. Staged beta
content is WIP until tagged and released, then `develop` is WIP for the next beta.

## Plans, acceptance and continuity

Before changing compiler logic, syntax, scoping or architecture, record the
implementation plan in the existing owning plan. Keep stable numbered criteria
and steps. State the complete outcome, capabilities, platforms, delivery,
constraints and approved exclusions. Give each criterion an observable pass
condition and check, including failure, lifecycle and packaging where applicable.
Link steps to criteria, dependencies and decision gates. Ask Adrian about
unapproved design changes. Only Adrian can change the agreed acceptance scope.

On takeover or after compaction, read this file and the plan’s entire vision
and criteria. Reconcile the checkout and current work. Handoffs name the plan,
decisions, open criteria, blockers and next steps. Maintain simple todo/done
status and keep later milestone QA open until verified.

## Agent models and escalation

Prefer `gpt-6.2-astra` or `gpt-6.2-sol` at `xhigh` for coordination, design,
implementation, review, builds, test execution, QA and diagnostics.
GPT-6.2 agents tend to end a turn with agreed work still outstanding.
Coordinators and workers state their scope, deliverables, observable finish
conditions and required checks up front. Before ending a turn, verify each
condition and continue any authorised work that can still advance it.
Give each worker its checkout and assign one owner for shared preparation.
Workers continue through verification, repair in-scope failures and finish
independent work when blocked. The coordinator checks each result against the
assignment and follows up on early exits. At an explicit stop or genuine
dependency, report what passed, what remains and what is needed to proceed.

Escalating to the older `gpt-6-astra` at `xhigh` requires Adrian’s explicit
approval for a substantial blocker or key design decision. Explain the question.
Use available account access. If the active model cannot be switched, report
the limit and preserve the chat, checkout, processes and results for continuation.
Distinguish an explicit cybersecurity rejection from a tool, build or test failure.
Report the role, action and restriction, preserve completed work, and continue
independent work. Use supported approval or access channels for the rejected
action. Model changes must respect the same authorisation and safety requirements.

## Development, testing and delivery lifecycle

1. **Scope the increment.** State the stage, later QA, chosen checks, rationale
   and expected cost in conversation, including preparation, review and retest.
   Reuse unchanged inputs and valid results. If QA grows disproportionately,
   reduce, batch or restructure it while preserving the oracle. Ask for direction
   only if a concrete unresolved risk requires substantial extra scope.
2. **Check the changed mechanism.** Build the component and prerequisites in one
   fast normal configuration and one VM by default. Extend maintained fixtures
   for uncovered risks. Start complex bugs with a minimal cREXX reproducer where
   practical. A repaired toolchain defect requires a permanent focused
   regression. Add modes, native dialect comparisons, VMs, platforms, install
   checks or sanitizers when a changed mechanism or unresolved risk warrants it.
   Use focused native checks for changes to native ownership. Running native
   tools on B/L sources alone does not require an instrumented rebuild.
3. **Review early and freeze.** Establish independent expectations, review
   coherent source and the first representative RXAS, batch material fixes, then
   freeze. Recheck only affected inputs after a fix. Documentation, formatting
   and history-only merges preserve applicable product results. Fix wrong values,
   control, ownership, state and required errors. Document accepted minor
   TRACE/presentation deviations.
4. **Schedule nested tests.** Reuse a representative normal Debug timing or take
   the smallest one needed. Serialize costly groups and reuse prepared inputs.
   Follow [QA scheduling](docs/QA.md#waiting-for-correct-results). Keep ordinary
   builds, test processes and CI jobs free of project time limits. Preserve
   checks whose subject is timeout, cancellation, concurrency or a required
   performance bound. Diagnose suspected hangs from process and progress
   evidence. If an external limit interrupts a test, replay it in isolation
   and fix scheduling or preparation before repeating the wider suite.
5. **Qualify at the agreed stage.** Reserve broad QA for a named integration
   milestone or initiative completion. Cover the agreed compiler, modes, concrete
   VMs, platforms, delivery and sanitizers there. At a library integration or
   delivery milestone run a representative consumer through `rxc`, `rxas`,
   `rxlink` and `rxvm`.
   For a full functional baseline, repair and replay failing cells, freeze inputs,
   run the complete ordinary regression suite once to green, then the bounded
   two-platform component-memory panel and any agreed small performance screen.
   Actual sanitizer findings can require earlier focused diagnosis. Run overnight
   deep/stress/build-graph/full-sanitizer assurance only when expressly required.
6. **Close and hand off.** Verify every agreed criterion for this increment,
   report revision, checks, results and limits, and commit authorised paths.
   Publication requires a current core build, affected checks and normal hosted
   CI (release smoke, optimizer parity and CodeQL). Prepare lasting docs and
   publication status before pushing. Repair CI failures and link hosted results
   in conversation. Local commits do not trigger publication gates or CI-status
   commits. Explicit user, performance-verdict and sanitizer gates still apply.

## Scripting language

Write project scripts in **Rexx**. This covers local development, code
generation, build and CI automation, QA harnesses and fixtures, packaging,
installation, publication, maintenance and documentation tooling. Use C
only for a bootstrap step that must run before Rexx is available. Document
why that step runs early and where it hands control to Rexx.

Do not introduce Python, JavaScript, Node.js or another scripting runtime
for this work. Apply the rule to inline code, wrappers, generated scripts
and tools reached indirectly. Keep CMake and workflow files focused on
declaring dependencies and invoking tools. Put project logic in Rexx.
Keep current prerequisites documented while migrating existing callers.
A wrapper that still launches Node.js leaves the migration open.

The [Build Steward](agents/build-steward/AGENTS.md) enforces this rule
during review, qualification and publication. Verify the commands that
actually run, including the first build on a machine without cREXX.

## Working and documentation rules

Group findings by reproduced cause, component, repair, approval path or
cross-cutting impact. Keep distinct repairs reviewable. Compatible changes
may share qualification on the same revision. Fix warnings at their source
and avoid needless regeneration on unchanged inputs.

Keep enduring contracts, known limits and decisions in their owners. Remove
superseded notes, plans and handoffs. Report measurements and results in
conversation. Do not archive logs, traces, dumps, timing tables, samples,
receipts or hash bundles in Git or elsewhere. Preserve maintained fixtures,
oracles, referenced examples, licensed data and build inputs. Check references
before deleting assets. Capture verbose builds, `rxc -d*` and traces in
`mktemp` files, inspect diagnostics and delete scratch after diagnosis.
For cleanup, remove only exact task-created files. Verify the path and
ownership of a task-created directory before removing its contents. Treat
an already absent file as clean. Avoid `rm -f`, `rm -rf`, globs and
suppression of other errors.

Preserve RexxDoc `/** ... */` blocks, parameters, returns, authors, examples
and notes for surviving APIs. Update changed signatures and behaviour in the
same edit. Compare tag coverage for large library refactors and explain removal
when the API itself goes away.

## Project context

Follow the [architecture guide](docs/ai-context/CREXX_ARCHITECTURE.md). In the
transitional C baseline, the bytecode path is `rxc` (REXX to RXAS; `rxc-c` for
Classic C, with `rxc`/`rxclib` retaining typed/editor compatibility over
`compiler/rxcp_tokens.h`, `binutils` `rxcontract`/`rxcp_contract`, and
`rxcc_parse`, which precedes backend validation and does not implement
INTERPRET), `rxas` (assembly), `rxlink` (shared-pool linking) and `rxvm`
(register-based execution). Preserve inline enum/payload identities and
supported optimisation shapes under the
[metadata contract](compiler/docs/metadata_conformance.md).

Under Adrian's **10 December 2026 Release 1 Self-Hosted Pure-Rexx & Simplified
C Bootstrap Architecture**, Release 1 ships **Rexx implemented in Rexx**:
production compilers (**Levels B, G, and C**; future post-Release-1 **Level N
`NetRexx`** and **Level O `ooRexx`**, coordinating Level O dynamic
message/concurrency ISA extensions with RXVM when scoped), `crexx`
(`crexx_build_worker`), `rxpp`, and the RXAS toolchain (**optimising `rxas`,
`rxlink`, `rxdas`, `crexx-contract`, `rxdb`, Level L `rxlang`/`rxfnsl`, and
profiling tools**) all migrate to **pure Rexx** promoted into production
directories outside `research/`. Ship **no** C/RXPA or LLVM/RXIR acceleration
shims for compiler or optimising `rxas` passes (`~10x` slower than native C is
acceptable in the interim while fixing Rexx algorithmic defects or
Rexx/`rxforge`/`rxvm` weaknesses at their owners). Native execution/AOT/packaging
engines (`rxvm`, `rxforge`, `rxlean`, `rxcpack`, `platform`, `rxpa`, `binutils`)
remain C/C++, while C Level B `rxc` and C `rxas` simplify into hand-written
zero-`lemon`/zero-`re2c` bootstrap tools (**`rxc-boot`**, **`rxas-boot`**) with
minimal ASCII + permissive UTF-8 pass-through (strict Unicode class validation
lives in pure-Rexx compilers via Rexx Unicode libraries; `third_party/lemon`,
`third_party/re2c`, and `platform/encoding.re` retire) and link-free
`rxvm`/`rxbin008` multi-module loading (no C bootstrap `rxlink`, `rxdas`,
`crexx-contract`, `rxdb`, or profiler).

## Core knowledge sources

Read the owning docs before changing or describing syntax, AST, validation or
runtime behaviour. Consult the language reference on [classes and interfaces](docs/books/crexx_language_reference/classes_and_interfaces.md),
[data types](docs/books/crexx_language_reference/data_types.md) and
[statements](docs/books/crexx_language_reference/statements.md). Component guides cover
[debugging](docs/ai-context/CREXX_DEBUGGING.md), [Unicode](docs/ai-context/CREXX_UNICODE.md),
[RXAS](docs/ai-context/RXAS_ASSEMBLER.md), [RXLINK](docs/ai-context/RXLINK_LINKER.md)
and [RXPP](docs/ai-context/RXPP_PREPROCESSOR.md).

For Level B `.rexx`/`.crexx` work, first read the [B authoring guide](docs/ai-context/CREXX_LEVELB_AUTHORING.md)
and follow its repository examples. Use strict scalar comparisons or existing
numeric codes for internal tags and explicit mappings/sentinels for ordinals.
Reserve BIFs such as `WORDPOS` for genuine text/list processing. ADDRESS uses
the environment object/function protocol and `rxvml_address_register_callback_environment`.
The compiler auto-exposes `:name` and `${name}` anchors. The environment gives
them command meaning. See the [VM guide](docs/ai-context/RXVM_INTERPRETER.md).

Native object providers use C RXPA factories/method bindings and checked
`SETOBJECTTYPE`. `rxpa_classdecl` is metadata-only. Keep Rexx behaviour with
its owner, remove replaced forwarding/construction shims and build entries,
and update human and agent guides together. See the [library guide](docs/ai-context/CREXX_LIBS.md),
[RXPA example](tests/rxpa/rxpa_objects.c) and [llama bindings](lib/plugins/llama/typed.h).

## Production and research boundaries

The Level L generator, SDK and public packages are production components.
The default build, ordinary QA and install must work with `research/` absent.
Place independent fixes and regressions with their main tool. Experimental
compiler changes belong under `research/rxc/`. Research can remain source-only
and have explicitly selected smoke checks.

## Build and installation constraints

- Linux defaults to `$HOME/.local`. `cmake --install cmake-build-release` needs
  no sudo. Bytecode, plugins, helpers, `libcrexxsaa.so` and static archives
  share `bin/`. Moving archives requires `crexx -native` packaging proof.
  ELF `crexxsaa` finds its adjacent library via `$ORIGIN`.
- For broad Debug CTest on macOS ARM64 use deliberate parallelism (typically
  30), and normally at least 10 on other Unix hosts when resources permit.
  Prove parallel stability before removing the syntax-highlighter `RESOURCE_LOCK`.
  Inspect memory, swap and concurrent VM-core compilation when Release builds slow.
- Preserve shared `rxtvm_core_objects` and `rxbvm_core_objects`. Only the latter
  defines `NTHREADED`. `rxvm` is a symlink/copy. MSVC builds only the rxbvm core.
  Keep `rxvm_platform_objects` and the RXPA harness’s single `rxvm_platform_notls_objects`.
  Replacing sharing needs measured Release build impact and Debug/Release proof.
- On Windows serialize builds/tests sharing a tree, stop leftover processes
  after interruption, and retry cleanup-lock failures serially when necessary.
  Assign one owner for shared-tree preparation.

## Actual sanitizer findings and diagnostic output

Record every first-party ASan/LSan or maintained sanitizer finding, including
pre-existing defects, before unrelated closeout. Assign `SAN-nnn` in the
[sanitizer worklist](docs/SANITIZER-WORKLIST.md) with reproducer, concise
diagnostic, revision, owner, next action and closure check. Open items block
release and sanitizer-clean claims. Only Adrian can assign outstanding platform
proof to a named release QA gate for bounded phase closure. List each open
item, repair evidence and owner. The finding remains open.

Use `tools/asan-run.sh` for build, test, status and kill. For unattended work
reuse/request runner-prefix approval. Use broad hand commands only to diagnose
or bypass a broken runner. Fix the fault and retain its permanent regression.
Run focused normal Debug before the matching maintained sanitizer check, replay
the original workload or a focused equivalent preserving the native failure
mechanism, then run the appropriate platform component-memory gates. Instrument
the fault owner, including native producers where implicated. Record platform
limits (e.g. Apple LSan) and keep supported Linux leak detection. Suppressions,
exclusions, supported-platform leak-off wrappers and time waivers require
Adrian’s explicit approval and remain open release blockers until repaired and
requalified.

The [ASan guide](docs/ai-context/CREXX_ASAN_TESTING.md) and worklist own daily
coverage, preparation, fallback, platform gates and release scope. Daily runs
include Sunday. Compiler, assembler and linker memory checks stop at their own
output. VM checks use ordinary producers. Extend to a full original-producer
sweep only for a concrete mechanism that focused checks cannot faithfully
qualify, or an explicit broad gate from Adrian. Record the unresolved boundary
and smallest necessary expansion first. Finding closure qualifies the repair
and selected panel. Full release qualification has its own gate.

## Emitted-code quality

Inspect representative RXAS early, including a simple case where extra work
is conspicuous. Separate metadata from instructions and caller work from
helpers. Inspect calls, copies, frames, registers, branches, allocations and
context setup. Distinguish compiler optimisation from assembler optimisation.
Check dialect/VM controls only where relevant. Resolve disagreement against the
contract, identifying a compiler, runtime or oracle defect as appropriate.
Before adding a proof or guard, apply accepted SHRUGs, discard irrelevant
effects and request the weakest shared fact for the published duty. Establish
the call, numeric and lifetime obligations before removing those operations.

Every inlining or optimisation test, existing or new, requires an independent
handwritten target. For emitted code, retain a small RXAS witness with required
metadata and retained procedures. Tests of the same contract may share a witness.
For retained cases specify the retained shape and causal blocker. Analysis-only
tests may use an independently constructed graph and explicit facts. An LLM
reviewer compares output with the target initially and after each golden change.
Explain differences by required semantics, an accepted SHRUG, a named implementation
gap or a defect in the target. Never bless captured output as the oracle.

Resolve unusual VM behaviour against valid handwritten RXAS, the published or
owner-clarified contract, plausible reliance and hot-path cost. Recycler contents,
invalid inputs and incidental allocation timing establish no duty. Preserve
truthful spans, clauses, provenance, control-entry mappings and executable TRACE
and error observations. Use stable logical source names and deliberate resolution.
Avoid repeated identical metadata and diagnostic updates. Prefer structural
assertions to register snapshots. Repair direct emission and representable
inlining, ownership and copyback defects. Retain a call when equivalence cannot
be proved. Justify necessary ABI, lifetime and numeric work, and give remaining
quality gaps an owner, closure check and step in the plan. Production replacement
readiness retains its agreed resource and performance budgets.

## Mandatory Level L proof and cost limits

These rules bind `research/level-l/`, `lib/rxfnsl/` and `langtools/`, including
shared analysis, inlining and cleanup. For optimizer scaling or llrxas self-build,
also apply the [Optimizer Scaling Constitution](research/level-l/toolchain/OPTIMIZER_RULES.md)
on asymptotic selection, structural invariants and two-attempt rollback. The
[toolchain plan](research/level-l/toolchain/PLAN.md) owns scope and acceptance.
Keep current semantics and ISA throughout.

1. **Before extending proof machinery**, state the proposed edit, observable
   duty, weakest shared fact, excluded routes/state/cost and independent
   handwritten target in conversation or the owning plan.
2. Derive duties from language, VM and catalogue contracts. Apply accepted
   SHRUGs before proving more. Justify every extra instruction, lifetime, context
   save and call window. Remove redundant machinery or record a named repair gap.
3. The VM owns signal delivery and unwind. Ordinary cloning and optional edits
   need no exhaustive signal-origin, timing, policy or destination model. An
   ignored signal preserves its skip/continuation and action-phase effects.
   Mere signal possibility leaves scalar and binding facts intact. Preserve
   genuine failures, selected handlers, payloads, reference expiry and numeric
   restoration.
4. Keep known local handler entries/control, cold effects and handler-visible
   liveness. Place resuming-handler effects at the continuation. Terminal and
   nonlocal exits leaving the procedure are boundary sinks. Propagate full
   local-frame state into a sink only for an actual consumer. Unknown local
   flow pins the affected optional edit without exhaustive destination solving.
5. Scope unknowns to the affected fact, root, edit or observable closure.
   Distinguish identity/escape/retirement, pointer-view stability and scalar/native
   COPY. A single MKREF must not block unrelated cleanup. Require ENDLIFE only
   for roots that need it. Preserve an exposed closure. Pointer aliasing alone
   creates no reference descriptor. An identity-only duty needs no whole-value
   emptiness proof. A restored setting needs no further context save.
6. Discover candidates, effects and ownership cheaply before expensive point
   solving. Use shared owners, exact-owner/revision summaries and lazily prepared
   immutable inputs. Request only facts consumed by this edit. Keep stale-owner
   rejection, resource refusal and required observations. Unknown precision
   retains the edit’s original code. Avoid eager sink certificates, private
   inliner frameworks, duplicate solvers and per-opcode permission lists.
7. Roughly 100 RXAS instructions taking 10–30 seconds or more, or millions of
   unexplained work units in ordinary observer-off analysis, are an algorithmic
   defect. Separate build/preparation and instrumentation costs. Stop adding
   proof complexity. Use available evidence to simplify. Budgets and timeouts
   serve diagnosis only. Do not rerun traces merely to rediscover overstrong demand.
8. Trace the opcode name/ID and source site to the catalogue/effect/transfer/proof
   rule (function/file). Identify which facts, aliases, signal edges, joins or
   materialisations it adds and which the proposed edit really needs. Reconcile
   completed calls/work, graph/state sizes, iterations, repetition and copies
   before selecting the minimal owner repair. Counts alone do not measure CPU.
   Hot opcode lists, overlapping inclusive totals or unrelated unknowns cannot
   establish cause. If the chain is incomplete, report the gap and next bounded
   experiment in conversation. Add no test or archive solely for this explanation.
9. For disproportionate proof, surface the legal case and a simpler owner
   contract, VM or shared analysis. When a language/VM guarantee imposes material
   work or blocks a measured opportunity, propose an alternative to Adrian.
   Give a minimal distinguishing program, affected compilers/runtimes/users,
   proofs and costs removed or retained, and a behaviour-preserving option
   where possible. Label measured savings and hypotheses. Record the durable
   decision in the owning plan/docs. Continue under the current contract pending
   approval. Extend regression combinations only for a distinct risk.
10. Optimised diagnostic address/source and register/name mappings may be partial.
    Use existing transformation mappings, omit lost associations and clear stale
    names on register reuse. Preserve executable TRACE expressions/settings and
    actual SIGNAL, control and semantic source effects. Descriptive diagnostics
    alone justify no extra instructions, registers, lifetimes or proofs. See
    [Diagnostic TRACE and optimization](research/level-l/toolchain/langtools/doc/rxas-design.md#diagnostic-trace-and-optimization).
11. Introspection describes the transformed image and stack. Addresses, opcode
    sequences and counts can change. Possible inspection through an unresolved
    call imposes no whole-module veto. Preserve values, aliasing, call/initializer
    effects and executable-address relocation. Operational parent-frame access
    may need a scoped adapter or retained call. Physical-layout dependencies
    require no-opt execution or supported relocation.

## Level L compiler delivery authority

On **10 December 2026**, Adrian expanded the 19 October 2026 Classic C research
increment into the **Release 1 Self-Hosted Pure-Rexx Architecture**: separate
pure-Rexx **Level B, Level G, and Level C** compilers, `crexx`, `rxpp`, and the
pure-Rexx RXAS toolchain (optimising `rxas`, `rxlink`, `rxdas`, `crexx-contract`,
`rxdb`, Level L tools, profiling tools) promote into production directories
outside `research/` (with **Level N `NetRexx`** and **Level O `ooRexx`**
post-Release-1), seeded solely by zero-`lemon`/zero-`re2c` hand-written C
`rxc-boot` and `rxas-boot` over link-free `rxvm`/`rxbin008` bootstrap loading
(`lib/rxfnsl` and `langtools` are already bootstrapped from Level B). Update and
follow the [compiler plan](research/level-l/compilers/PLAN.md) and
[toolchain plan](research/level-l/toolchain/PLAN.md) under normal plan and
review gates as each slice promotes. Pure-Rexx compilers and optimising `rxas`
use L parsing, IR, transformation and emission, must never delegate to legacy C
source-compiler services, and obey the Pure Rexx Policy (no C/RXPA or LLVM/RXIR
pass helpers; `~10x` native C interim ceiling). INTERPRET and Rexx source
calls use the approved same-frontend IR contract.

Use the existing Classic instruction/BIF panel, compact interaction panel and
maintained Classic fixtures for INTERPRET and source calls. Keep independent L
expectations and identify native defects. Legacy C coverage and approved practical
TRACE are comparison inputs. Keep known defects in conformance/known limitations.
Preserve enduring contracts in the user guide, architecture and conformance
statement, then remove superseded C planning and review material.

Record exact contracts in the owning plan and obtain internal coordinator review
before product edits, promotion outside `research/`, or C bootstrap retirement.
Preserve B/G/C interfaces and one owner for each shared algorithm and data
representation across compiler policy, generic L, shared B runtime/Unicode and
RXAS/VM infrastructure. Necessary B/G/C/L/shared runtime, `rxc-boot`/`rxas-boot`
simplification and RXAS/VM interfaces within approved plan increments are in
scope; unrelated native changes, publication and new host/platform scope require
separate authority. API/ISA, language, platform, production performance and
actual SAN gates apply.

## Performance governance

Follow the [performance instructions](performance/AGENTS.md),
[roadmap](performance/ROADMAP.md), [governance](performance/PERFORMANCE-GOVERNANCE.md)
and [decisions](performance/DECISIONS.md). Complete the agreed diagnostic scope.
Cover relevant preparation, data movement, repeated analysis, cold/warm state,
exceptional paths and cleanup. Reconcile times, visits and volumes with their
algorithms. After repair, remeasure the unchanged workload and investigate
remaining costs. Keep a checklist in conversation or the existing plan. Present
all recommendations together, with evidence, disposition, priority, implementation
order and outstanding proof. Track approved items through completion or Adrian’s
scope decision. Keep only durable decisions/capability limits in HEAD and
report measurements in conversation.

Level L research has no formal performance completion or publication gate
(Adrian, 15 October 2026). Select functional, resource-limit and code-quality
checks. Label incidental timings and investigate pathological cost. Formal
Release samples, AC power and production verdicts apply at their agreed production
or replacement gates. Actual SAN findings retain their obligations. Use the
[permanent passive observer](research/level-l/toolchain/langtools/doc/ir-design.md#passive-graph-and-proof-observation-implementation-contract)
for Level L graph/proof performance. It must preserve allowances and proof
decisions without requesting extra proofs or changing solver work. Its evidence
can support an approved simplification of proof demands or algorithms.

For an approved production optimisation, run minimum focused correctness checks,
freeze the candidate, build ordinary profiling-off Release and compare the
smallest decisive end-to-end workload with a valid unchanged-input baseline.
Report the result and stop for Adrian’s verdict before broad Debug, sanitizer,
install, harness or closeout work.
