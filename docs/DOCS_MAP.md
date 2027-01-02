# CREXX Documentation Map

This map defines the purpose of each documentation area. It is intended to keep
release documentation, implementation notes, agent context, and project history
from drifting into one another.

## Trust Order

For current implementation facts, trust sources in this order:

1. Code and tests.
2. `docs/ai-context`.
3. Current release docs under `docs/books`.
4. `compiler/docs` when the question is compiler-internal.
5. `docs/ROADMAP.md` for current portfolio order and future direction.
6. The wiki only for vision, direction, and history.

If two documents disagree about implemented behaviour, verify against tests or
code before editing user-facing docs.

## Areas

| Area | Purpose | Audience | Contents | Tone |
| --- | --- | --- | --- | --- |
| `README.md` | GitHub front door | New visitors, contributors | What CREXX is, current baseline, build/run, links | Short and welcoming |
| `docs/index.md` | GitHub Pages landing page | Users and contributors | Release documentation index | Clear and navigable |
| `docs/QA.md` | Routine and hosted QA | Contributors and release maintainers | Local incremental checks, qualification stages and portable bundle admission | Keep checks with the affected owner |
| `docs/qa-bootstrap.md` | Bootstrap and developer presets | Contributors | Local host tools, source generations and the [portable exporter](../scripts/portable_bundle.crexx) | Task-oriented guidance |
| `docs/BUILDING-DOCS.md` | Documentation build guide | Maintainers and contributors | Source/generated classification, generation scripts, dependencies and verification limits | Procedural and explicit |
| `docs/release-1-plan.md` | Live Release 1 plan | Maintainers, contributors | Rebaselined beta cadence and release gates with current scope tiers, dependencies, owners and acceptance criteria | Planning-oriented and explicit |
| `docs/ROADMAP.md` | Consolidated project roadmap | Maintainers, contributors, interested users | Current portfolio order, below-cut queue, future direction, and explicit non-commitments | Directional and conservative |
| `docs/releases` | Release notes | Users, packagers, contributors | Milestone summaries, release scope, signing status, known beta limitations | Concise and release-focused |
| `docs/packaging` | Distribution operations | Maintainers, release engineers | Signing, notarization, packaging setup, GitHub secret setup | Procedural and security-conscious |
| `docs/books/crexx_language_reference` | Language reference | CREXX programmers | Syntax, types, statements, classes, libraries | Formal, as-implemented |
| `docs/books/crexx_programming_guide` | Practical guide | Users and integrators | Build, run, tools, host integration, plugins | Practical and task-oriented |
| `docs/books/crexx_vm_spec` | VM and bytecode reference | Implementers | VM model, instruction set, platform notes | Precise and technical |
| `docs/reference/rxas` | Human RXAS reference source | RXAS authors, VM/toolchain implementers | 1-to-1 human `RXAS 1.0` instruction and syntax reference (333 mnemonics, 527 forms) | Reader-focused and structured |
| `concurrency` | Concurrency control plane | Maintainers and contributors | Live task/channel/provider worklist, accepted decisions and current qualification summaries | Status-oriented and explicit |
| `rexxscript/doc` | RexxScript product docs | Users, integrators, RexxScript developers | User guide, developer guide, runtime/product source of truth | Product-owned and current |
| `docs/ai-context` | Current implementation context | Agents and maintainers | Architecture facts, debugging, Level B authoring, library/runtime notes | Operational and explicit |
| `compiler/docs` | Compiler implementation notebook | Compiler maintainers | Parser, validation, emitter, exits, inlining and current worklists | Maintained contracts and unresolved scope |
| `docs/bifs`, `docs/functions`, `docs/instructions` | Data and generation assets | Maintainers | Reference inputs and old generation data | Source material, not prose docs |
| GitHub wiki | Vision, direction, and history | Project followers | Why CREXX exists, where it is going, historical milestones | Contextual, not current technical reference |
| `AGENTS.md` | Repository working rules | Agents and contributors | Required trust sources, workflow rules, debug discipline | Canonical and concise |

## Promotion Rules

- User-facing facts belong in `docs/books` and are linked from
  `docs/index.md`.
- Product-owned docs, such as `rexxscript/doc`, may be the master source for a
  distinct product area. In that case, `docs/index.md` and relevant books
  should link to the product docs instead of duplicating the full content.
- Release milestone summaries belong in `docs/releases` and may be copied into
  GitHub Releases.
- Fixed-date release plans belong in `docs/release-1-plan.md`. When a plan is
  rebaselined, preserve unmet criteria explicitly in the current plan; use Git
  for superseded schedules and completed execution records. Product ordering belongs in
  `docs/ROADMAP.md`; concrete work belongs in GitHub issues.
- Future direction that should survive discussion cleanup belongs in
  `docs/ROADMAP.md`. A roadmap entry is not a release promise; create an issue
  only when the work is concrete enough to track.
- Implementation facts needed by agents belong in `docs/ai-context`.
- Live concurrency capability, portability and publication status belongs in
  `concurrency/WORKLIST.md`; performance timing remains under `performance/`.
- Deep compiler mechanisms belong in `compiler/docs`; promote summaries into
  public docs only when they help users or integrators.
- Keep only enduring contracts and current plans with unresolved scope.
  Consolidate lasting findings into their owner and delete completed notes.
- The wiki must not contain current command syntax, grammar, VM internals,
  build recipes, or API facts. Link to release docs instead.

## Source ownership

The [Release 1 plan](release-1-plan.md) calls for self-hosted Level B, G and C
compilers, the `crexx` wrapper, `rxpp`, optimising `rxas`, `rxlink`, `rxdas`,
`crexx-contract`, `rxdb`, Level L tools and profilers in pure Rexx. Their
production sources must support the default build, ordinary QA and install
with `research/` absent. Level N (NetRexx) and Level O (ooRexx) are later
dialect targets.

| Source owner | Responsibility |
| --- | --- |
| `compiler/boot`, `assembler` | Hand-written ISO C99 Stage-0 bootstrap compiler ([rxc-boot](../compiler/boot/README.md)) and bootstrap assembler (`rxas-boot`). |
| `compiler` | Optional legacy C compiler (`rxc-legacy`, `CREXX_BUILD_LEGACY_RXC=ON`) and editor `--syntaxhighlight` parser service, plus historical compiler contract notebooks (`compiler/docs`). |
| `langtools/compilers` | Promoted pure-Rexx production compilers (`rxc-b`, `rxc-g`, `rxc-c`, `llrexx`, `rxc`), per-compiler guides, and the [Definitive Compiler Comparison Matrix](../langtools/compilers/doc/compiler-comparison-matrix.md). |
| `linker`, `disassembler`, `contract` | Maintained consumer tests for [rxlink](../langtools/rxlink/), [rxdas](../langtools/rxdas/) and [crexx-contract](../langtools/contract/README.md). Command implementations live in `langtools` (alongside optimising [rxas](../langtools/rxas/)). Shared graph and encoding services live in `lib/rxfnsl/rxas`. |
| `interpreter`, `preprocessor`, `debugger`, `cpacker` | VM execution, preprocessing, debugging and native packaging, with their component tests |
| `binutils`, `platform`, `rxpa`, `messages` | Shared binary/platform/provider contracts and diagnostic data |
| `driver` | `crexx`, build worker, supported `crxc` wrapper and driver tests |
| `langtools` | Level L tool implementation, common tool libraries, guides, examples, and Level L SDK/tool tests (`langtools/tests/`) |
| `lib/rxfnsl` | Generic Level L SDK libraries and build inputs (SDK and tool tests live in `langtools/tests/`) |
| `research/level-l/compilers`, `research/netrexx`, `research/oorexx` | Core compiler plan (`PLAN.md`), remaining historical Level C research notes/fixtures, and post-Release-1 pure-Rexx Level N (`NetRexx`) and Level O (`ooRexx`) compilers. |
| `research/level-l/toolchain`, `research/level-l/rxir` | The toolchain plan (`research/level-l/toolchain/PLAN.md`) owns the pure-Rexx assembler work leading to production promotion. Native adapters and the LLVM/RXIR prototype remain comparative research. |
| `research/rxc`, `research/rxvm-jit` | Dormant native compiler experiment and standalone hot-region LLVM JIT experiments |
| `agents` | Role instructions, operating notes, and roadmaps (`agents/build-steward`, `agents/rxas`) |
| `tools/rxbuild`, `tools/build-system/{levelg,audit}`, `tools/texttools` | Named build tools, build-graph observation and document generation |
| `third_party` | Vendored re2c, Lemon, AVL and UTF-8 inputs. Release 1 retires re2c and Lemon once handwritten bootstrap parsers replace them and remaining consumers, including Classic Unicode data generation, use independent inputs. |
| `examples`, component `tests`, `tests` | User examples, component regressions, cross-component regressions |
| `packages` | Independently distributed source packages; each owns its specification, variants, examples, fixtures and packaging |
| `research/pipes` | The unshipped pipe proposal and its two prototypes |
| `ports` | Maintained constrained-host build/package adapters |
| `scripts`, `packaging`, `.github` | Automation, packaging assets and workflow definitions |

`bin/` is a build/install destination, not a source owner. Component CMake
files explicitly register published targets and bytecode; provider manifests
select their dependency closure. Files left in a shared build output directory
do not thereby become installable products. Native support archives deliberately
remain in installed `bin/` for `crexx -native`.

`ports/single-threaded` owns the minimal `rxlean` / `librxlean.a` static-only VM
leaf and maintained CMS/TSO build and package recipes; `ports/mobile` owns the
shared UTF-8/ANSI console host plus the native Android (Compose + JNI) and iOS
(SwiftUI + XCFramework) applications; `ports/ui-web-wasm` owns the converged
`rxwasm` / `crexx_ui_vm` and `librxlean_forge_wasm.a` WebAssembly builds; and
`platform` owns shared services and explicit target selection. The obsolete
S370 Docker/GCCLIB route and its legacy compiler hooks are retired. No archive
or duplicate `ports/cms` subtree replaces them. Guest qualification remains
separate from desktop and source-layout checks.

Current plans, supported documentation, maintained inputs and concise results
belong in HEAD. Raw logs and completed run bundles do not. Book-local symlinks,
figures and required generation inputs remain governed by
[BUILDING-DOCS.md](BUILDING-DOCS.md). Historical published material is recoverable
from Git; no archive tree replaces deleted output.
