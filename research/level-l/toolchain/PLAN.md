# Level L comparative performance research and delivery

## Milestone B — incremental builds and assembler cutover

The installed `rxas`, `rxlink`, `rxdas` and `crexx-contract` are Level B
programs. The C99 `rxas-boot` command and `rxaslib` share one hand-written
assembler. Stage 0 builds private inputs, Stage 1 builds the Rexx tools and
the product stage uses those tools for public packages. Keep default
configure, build, QA and install independent of `research/`. Option A was
the transition through MB-STEP4A.

| Criterion | Acceptance |
|---|---|
| MB-AC1 | Isolate volatile Git, dirty and timestamp strings in the build identity implementation. Keep the installed version macros and SDK source contract. A no-op schedules no Ninja work. Changing just the SHA updates CLI versions and leaves bytecode untouched. Real tool, flag, generator, catalogue and configuration changes invalidate the affected consumers. Verify an installed plugin build. |
| MB-AC2 | Publish host images by comparing a complete sibling before atomic replacement. Preserve an identical file's timestamp and the last good image on failure. Stage compiler imports with exported declarations, types, providers and inline contracts (I4 through I7 and RXI1). Private implementation edits must relink full consumers without recompiling importers. Inline and signature edits must reach their consumers. Keep complete images for linking, GC, forging, packing, installation and execution. Debug uses fast packing unless explicitly forged. Release, MinSizeRel and bootstrap use stripped native Level L tools where supported, with a portable packer fallback. |
| MB-AC3 | Build a hand-written C99 `rxas-boot` without Lemon, re2c or optimizer passes. Preserve Option A and `ENABLE_PARSER_MODE`. Verify RXAS 1.0 and RXBIN 008 syntax, diagnostics, metadata, bootstrap inputs and execution against the maintained assembler corpus. |
| MB-AC4 | Build pure Rexx `llrxdas` and `llcrexx-contract` using the shared catalogue and binary reader. Check disassembly round trips, malformed inputs and contract parity. Audit `rxdb` Stage 1 dependencies, source mappings and debugger consumers before migration. |
| MB-AC5 | Build `stage-0-boot`, `stage-1-toolchain` and `stage-product` from declared inputs. Relocate a host-tools install made with `--component bootstrap`. Validate `CREXX_BOOTSTRAP_DIR` before use and refuse missing, incompatible or mixed host tools. Check a clean rebuild with no installed tool in the source dependency chain. |
| MB-AC6 | Require independent parity sign-off for assembler, linker, disassembly, contracts, self-build, both VMs, SDK and package inventory before switching the default assembler to pure Rexx. Keep the bootstrap path available. Production, platform and publication gates remain separate. |

1. **MB-STEP1 (done, MB-AC1–2)**. Separate order from invalidation,
   stabilize publication, project import-only inputs and choose packaging per
   configuration. Count Ninja work on unchanged inputs, SHA change, private
   body, inline body, exported signature or provider, tool implementation or
   flags, and deletion or failed publication followed by clean-build comparison.
   Check Unix Makefiles and multi-config smoke builds, Debug product, parity,
   SDK, AOT, fixture integrity and hygiene. The [build guide](../../../docs/books/crexx_programming_guide/Building_cRexx.md#incremental-builds-and-level-l-tools)
   describes packaging and the runtime exception for compiler exits.
   Maintain the edit matrix in `incremental_build_graph`, the metadata
   contract in `compiler_import_image` and failure recovery in `rxbin_publication`.
2. **MB-STEP2 (done, MB-AC3)**. The C99 bootstrap assembler ships alongside
   the existing tools. Retain these checks for changes to the shared assembler.
   1. Move the STEP1 import and incremental tests to CMake, retaining the
      independent fixtures, edit matrix, execution and failure checks.
   2. Share token identities, literal conversion, RXAS emission, backpatching
      and RXBIN publication. Use a bounded byte scanner, a line parser and
      direct emission without optimizer queues. Preserve the existing
      `ENABLE_PARSER_MODE` service. Check the bootstrap target's complete
      build graph for generator, encoding-rule and optimizer dependencies.
   3. Compare RXBIN 008 bytes with `rxas -n` on maintained and generated
      inputs in `rxas_boot_parity`. Check malformed syntax, directive placement,
      recovery and failure without publication in `test_rxas_05_boot_diagnostics`.
      Exercise linked BIF, catalogue and grammar consumers on both VMs in
      `rxas_boot_pipeline`. The [assembler guide](../../../docs/ai-context/RXAS_ASSEMBLER.md#bootstrap-assembler)
      describes the scanner and diagnostic boundaries.
   4. Check the Debug product, parser clients, pure Rexx assembler and linker
      parity, installation alongside `rxas`, fixture integrity and hygiene.
      Report local platform limits. Leave bootstrap packaging to MB-STEP4.
3. **MB-STEP3 (done, MB-AC4)**. Both Level B tools install alongside the
   native commands. Keep the native parser services and RXPA header generator.
   1. Share RXBIN decoding, graph validation, named signatures and catalogue
      descriptions. Check projected imports against fresh projections and
      retain full executable images for compiler exits.
   2. The [disassembler](../../../langtools/doc/user-guide.md#inspecting-rxbin-008-images)
      shares the native round-trip panel. Retain the pool, graph, literal,
      malformed-input and publication checks and the Unicode library rebuild
      with three assemblers and both VMs.
   3. The [operation exporter](../../../langtools/contract/README.md) checks
      JSON against independent fixtures and the native command, including
      external consumers, field policies, compatibility and invalid inputs.
   4. [RXDB](../../../docs/ai-context/CREXX_DEBUGGING.md) loads the adjacent
      library before recording the client boundary. Keep the Stage 1 test of
      unstripped assembly and linking, source and TRACE mappings, stepping
      and recovery from missing or empty clients.
   5. Retain Debug packing, Release forging without size exclusions, product
      and install inventory, incremental, isolation and hygiene checks.
4. **MB-STEP4A (done locally, MB-AC5)**. The
   [staged build](../../../docs/books/crexx_programming_guide/Building_cRexx.md#bootstrapping-without-installed-crexx-tools)
   uses the STEP2 assembler and STEP3 tools. Keep the following checks in
   `bootstrap_stages_relocation` on native Unix hosts with both VMs.
   1. Load explicit unlinked Level B modules on rxbvm to link llrxlink.
      Build the Stage 1 tools without the native optimizing assembler or
      linker. Check the clean stage graph through the product with no
      installed cREXX tools and no research tree.
   2. Install the host tools separately with relative runtime lookup and a
      versioned, hashed manifest. Pin producer commands and dependencies
      together. Reject missing, mixed, corrupted and incompatible bundles
      at configure time before scheduling generation. Include the controller's
      hash provider in the bundle and the VM alias in the product.
   3. Move the bundle and compare fresh outputs and both VM executions.
      Rebuild after compiler and runtime edits with zero bytecode actions.
      Check Debug and Release, existing incrementality, parity, isolation,
      debugger, inventory and hygiene. Report platform limits.
5. **MB-STEP4B (done locally, MB-AC6)**. The RXAS
   coordinator and Build Steward reviewed the isolated candidate before the
   switch. Keep the DD-based CMS/TSO linker in the single-threaded port and
   the historical C rendering code in the uninstalled research experiment.
   Full regression, two-platform sanitizer qualification and hosted CI are
   separate publication gates for the combined Milestone B changes.
   1. Check the four Rexx commands against independent CLI, RXBIN and VM
      expectations. Cover default O1 and RXI1, explicit levels, input search,
      names, quiet success, diagnostic streams, failure without publication,
      stable identical output and editor protocol forwarding.
   2. Use the hand-written C99 assembler for the parser service and bootstrap
      library. Check the native caller, CMS text, syntax trees, malformed
      input, cleanup and the absence of generator and optimizer dependencies.
      Audit guest and research consumers before retiring superseded C code.
   3. Keep seed and Stage 1 inputs private. Use the resulting assembler and
      linker for product libraries and fixtures. Verify clean stage order,
      no target producer leakage with relocated hosts, portable Debug packing
      and stripped Release forging without procedure-size exclusions.
   4. Require GEN-01 byte convergence and both G2 consumers, staged SDK and
      install inventory on the reviewed inputs. Check Debug and Release tool,
      driver, debugger, platform, packaging and incremental suites including
      a research-absent build and independent installed consumer. Record
      remaining platform boundaries before the local handoff.
   5. Preserve captured storage across source rebinding. In the physical
      borrow pass, invalidate just the affected source-to-reference fact on
      catalogue alias creation or release. Require a matching binding at
      each rewritten REFLINK. Reuse the existing local map in constant time
      per instruction, without a new alias solver. The independent
      `attribute_reference_rebinding.rxas` caller must print the attribute
      then the local on both VMs in both modes. Keep the stable local borrow
      rewrite and check SIGNAL and ADDRESS via compiled exit consumers.
   6. Preserve REFERENCE_INVALID when the storage expires or the descriptor
      is cleared between REFMAKE and REFLINK. Invalidate the corresponding
      binding in the same bounded map. A cleanup after the final use must
      still allow the stable borrow. Use handwritten expired and cleared
      variants on both VMs at -n and O1, including exit status and signal.
      For indirect expiry use the existing link-target inventory. Restrict
      uncertainty to borrows spanning expiry, and remove only the lifetime
      boundaries of proven private roots. Include a linked expiry beside
      an independent elided borrow and the converse source binding.
   7. Preserve ordered `-l` output fallback for a bare assembler stem when
      the working directory cannot accept it. Share the staging choice with
      the linker, preserving its own search order. Check a directory collision,
      an explicit path refusal and the first usable output under both VMs.
      Never retry in a different location after writing starts.
   8. Keep the graph and publication helpers inside the bootstrap Level B
      subset. Use counted TO loops over adjacency spans, skip empty spans,
      and import the B signal routines explicitly. Check graph cycles, G0
      compilation of the affected modules and the full GEN-01 comparison.
   9. Validate a numeric jump key before conversion. Associate delayed
      failures with the offending key, declaration or dispatch, retaining
      the offset already recorded by the assembler. The handwritten invalid
      jump-table inputs must fail with a relevant location, no signal crash
      and no published image in both packed and forged commands. Use REQ
      against the same spelling prefixed by a horizontal tab. The numeric
      parser ignores that prefix and the fallback pads only with spaces.
      Check empty and tab-only input, numeric ranges, signed zero, NaN,
      infinity and hex spellings before accepting the conversion.
   10. Fold constant RSEQ with the same instruction used at run time. A
       Level B loose comparison can give a different result. Check padded
       strings, tabs and numeric spellings with both RHS forms in the
       handwritten instruction-gap fixture at -n and O1 on both VMs.
   11. Keep a returned reference to an owned attribute invalid after its
       owner returns, even if a nested call created it. Use existing actual
       storage identities and capture facts at capsule admission. Retain
       the call when an owned root can escape without a representable
       expiry. Do not infer capture from a write mask or require a new
       solver. Check the handwritten owner/borrower and forwarded-formal
       control with and without link inlining on both VMs.
   12. Omit module-private RXI1 seals from import projections only. Keep
       exported contracts, including I4 to I7 and binary payloads, and the
       complete executable inputs. Check exact authored bytes at -n, fresh
       public seals at O1 and no importer rebuild for a private body change.
   13. Check the reserved header flags and channel operand errors at the
       command boundary. Require a precise value or offending instruction,
       failure status and continued support for valid round trips.
   14. Exercise scalar byte-copy loops and independent handwritten guarded
       wide loops with three address forms, both VMs, interpreter, JIT and
       AOT. Check alias and cross-frame controls, scalar tails, frame bounds
       and live-outs. The Rexx physical optimiser does not yet form wide
       loops. Its owner should close this quality gap by matching the
       guarded witness on ordinary O1 inputs while retaining the controls
       and without increasing the frame or adding a separate alias solver.
   15. Preserve CLI compatibility through the assembler switch (MB-AC6).
       Check that a requested stem stays a stem in the RXBIN module header
       and an explicit suffix survives, including a source found via `-l`.
       Keep search directories out of the identity. Check the short help
       banner used by ADDRESS and the usage line expected by `--help`.
       Verify the disassembly, compiler import comments and ADDRESS output
       against independent expectations before publication.
   16. Preserve executable TRACE at O1 and O2 (MB-AC6). Use the existing
       register observation and relocation path for register-backed events.
       The authored stem and array cases must report the expected values in
       order, including the environment and batch cases. This adds no new
       diagnostic mapping or blanket ban on register reuse.
       Retain the linker's flat TRACE slot convention alongside bank-relative
       indices. Check local and global samples against the table splice oracle
       with inlining off and on.
   17. Preserve terminal range failures in dead-write cleanup (MB-AC6).
       The execution catalogue already distinguishes a terminal continuation.
       A dead destination cannot remove that obligation. Keep the handwritten
       out-of-bounds BSETU16 and BFILL operations and their VM errors. Check
       both engines, including the existing JIT and AOT controls. Keep safe
       dead writes removable without modelling signal destinations.
       For a dead scalar attribute read, discharge only a positive immediate
       index covered by a successful immediate SETATTRS on the same private
       local. Use a bounded same-block lookback at the existing DCE site.
       Retain the access across an unknown effect or possible count change.
       Check the independent duplicate-link targets, including different
       owners and a count reduced through an alias before a dead read.
   18. Reseal imported task uses on graph rebuild (MB-AC6). Match the exact
       80-byte previous binding of a metadata-owned target as well as the
       symbolic placeholder. Use the same staged index and conflict check.
       Verify the final digest at both definition and use after a second bind,
       preserve near-matches and leave all pools unchanged on alias conflict.
       Check imported task methods on thread and process pools in both VMs.
   19. Distinguish a terminal range check from a dead binary literal
       materialisation (MB-AC6). After immediate substitution, use the
       existing dead private destination proof and the catalogue's failure
       contract. Keep the range checks from step 17 and retain live loads.
       Add no new solver or handler model. Check the handwritten W15 target,
       including the surviving second literal and results 24 and 10, at O1
       and O2. Use O0 as the unoptimised execution control on both VMs.
   20. Bound physical record ownership during self-assembly (MB-AC6).
       A complete large RXAS module must pass from the private parser builder
       to its binding without copying the record tree at every factory,
       call and return. Use the existing Level B exposed destination and
       MOVE pattern. Preserve ordinary reader snapshots, identities, spans,
       budget failures and refusal without partial publication. Keep the
       assembler, optimisation levels, sealing and VM semantics unchanged.
       Verify the emitted transfer, independent snapshot and failure checks,
       the production `llrxi1splice` input on Linux, identical successful
       output against the original assembler and both execution engines.
       Require the hosted build and rolling snapshot on the repaired commit.

**Follow-up on emitted code (Rexx physical optimiser owner).** Keep the
handwritten targets in `tests/rxas_optimizer`. At the next optimisation step,
compare both VM results and the relevant instruction counts before extending
the pass. Inspect remaining comparison materialisation across counted call
windows, branch chains, joined-key hoisting beyond an extended basic block,
redundant LINK/UNLINK after dead scalar copies, loop-carried clears and
context-dependent conversions. A physical register number or the contents of
a recycled frame alone do not require an instruction. Keep observable reads,
binding changes, real signal effects and lifetime boundaries.

## First use of the Level L graph index

**GRAPH-AC01 — first query.** A valid indexed query on a fresh frozen graph
must return the same result as after a status check. For the handwritten
constant, action, store and return graph, the successor of operation 2 is
operation 3. The entry block is first in reverse postorder. Invalid IDs,
expired or replaced owners and exhausted budgets must still fail with the
existing diagnostics. Construction stays lazy and its charges remain unchanged.

**GRAPH-STEP01 — locally qualified, GRAPH-AC01.** Require the index before reading
any bound passed by value, including array counts. Share the range check and
preserve the public checked entry point. No new traversal, analysis, state,
ISA or proof rule is needed. Exercise independent first queries and failure
paths in the maintained graph checks on both full VMs and check a consumer
of the installed analysis package. The normal developer and hosted publication
gates apply.

## RXFORGE Stage 2B — Level B procedure size

Five procedures exceeded the native admission limits across three of the
four packed G0 tools at `82b88a3aa`. The Level B split preserves the algorithms,
decisions, binary contracts and failure paths. Native size limits and interpreter
code stay unchanged. No new optimizer pass is required.

1. **2B-01 (done locally)**. Split capsule verification and encoding, EBB transfer
   and control flow, DCE seams and the call DAG at existing phase boundaries.
   Borrow shared buffers and keep scratch private to its phase. Preserve
   linear work in cells, edges and payload bytes. Review emitted calls and
   check the unchanged handwritten RXI1 witnesses and RXAS/linker parity.
2. **2B-02 (done locally)**. Bound unpacked RXAS and Rexx grammar constructors with
   private helpers, including nested stage rules. Preserve order, exports and
   packed profiles. Check both output forms, bootstrap and SDK consumers.
3. **2B-03 (done locally)**. After both changes, require zero size exclusions in
   macOS ARM64 Release for `llrxas`, `llrxlink`, `rxlang` and `llrxc-b`.
   Compare snapshot and executable sizes and 25 fresh starts per tool with
   the same baseline. Use no arguments for `rxlang` usage because it treats
   `-h` as a filename. Check functional outputs, both VM AOT suites, shared
   pools, package closure, hygiene and GEN-01 byte equality and consumers.
   Other platforms, performance approval and publication remain separate.

## GEN-01 — Level B generation set

Adrian approved Option 3 on 12 December 2026. Preserve the current seed,
the previous unstaged handoff and the production/research boundary. This
local milestone covers the Level B generation set. Release 1 promotion,
other source languages, bootstrap retirement and publication stay open.

| Criterion | Acceptance and verification |
|---|---|
| GEN-AC01 | The native RXPA SDK tool captures declarations from a built plugin or a host-built declaration-only registration unit. Link only the existing binutils contract and image library plus the host loader. Use the five registration callbacks, validate metadata and refuse invalid input without publishing a partial output. No VM, procedure body or compiler pass participates. Check malformed declarations and deterministic RXAS stdout/file and RXBIN outputs for functions and objects. |
| GEN-AC02 | Native plugin builds emit declaration-only RXBIN 008 in `bin/contracts` with the provider ID as module name. Keep installed contracts out of executable search paths. Check the package, native and declaration-only parity, and [B provider import](../compilers/PLAN.md#llcomp-step07c--native-provider-contracts). |
| GEN-AC03 | In an isolated temporary directory use only the preceding generation's Rexx tools to compile, assemble and link the B library, Level L SDK, analysis and RXAS libraries, rxlang, llrxc-b, rrxas and llrxlink. Generate grammars using that generation's rxlang. Inventory all input sources against the owning package selectors, accounting explicitly for fixtures and duplicate exports. No native source compiler, assembler or linker participates after G0. |
| GEN-AC04 | Rebuild the same inputs using G1 under rxbvm. Refuse any missing, additional or byte-different RXAS or RXBIN artifact. Execute an independent G2 consumer under rxbvm and rxtvm, report compile, assembly and link times by stage, then remove task scratch. Keep this expensive CTest explicitly selectable. |
| GEN-AC05 | Run the affected B, assembler, linker and optimiser checks and review warnings, independent expectations and working-tree isolation. Keep each discovered defect with a focused regression at its owner. |

1. **GEN-01a** (AC01–02, done). Review the SDK boundary and ownership,
   implement and verify the emitter and installation without a circular dependency.
2. **GEN-01b** (AC02–03, done). After provider admission, freeze the G0
   inputs, establish source dependencies and exercise the generation harness.
   Set explicit bounded `--limit name=count` allowances for generated RXAS
   grammars above the default source or parser budget. Check positive,
   malformed and insufficient limits while retaining all other defaults.
3. **GEN-01c** (AC03–05, done). Resolve owner failures, then run both full
   generations, compare exact bytes and run the consumer and regression gates.
   A failed generation leaves convergence open.

The [SDK exporter](../../../rxpa/README.md) provides the native declarations.
The [generation check](../compilers/tests/levelb/generation.md) owns the
source inventory, isolation and byte comparisons. The ordinary G0 tools
use `rxas` at O1 with RXI1 sealing and `rxlink` with cross-module splicing.
The generation harness uses the logical image names `llrxas` and `llrxlink`.
Both generations include the shared publication helper. Compare all RXAS,
RXBIN and regenerated Unicode property files, then execute the G2 consumer
on `rxbvm` and `rxtvm`.

<a id="active-strategy"></a>

## Retained strategy and stream status

**On 10 December 2026 Adrian selected pure Rexx for the Release 1 compilers and
optimising RXAS toolchain.** The [Release 1 plan](../../../docs/release-1-plan.md#expanded-release-1-product-target)
sets the product scope and milestones. This plan owns the optimiser's scaling,
self-build and emitted-code criteria. The [compiler plan](../compilers/PLAN.md)
owns the source compilers.

- **Production target.** Promote the [`rrxas` sources](lib/rxfnsl/target) and
  [commands](langtools/rxas) into a production optimising `rxas` outside
  `research/`. Release 1 will ship the self-hosted B, G and Classic C compilers,
  the `crexx` wrapper (`crexx_build_worker`), `rxpp`, `rxlink`, `rxdas`,
  `crexx-contract`, `rxdb`, Level L `rxlang`/`rxfnsl` and profiling tools
  in pure Rexx. The Level L generator and SDK already build from Level B in [langtools](../../../langtools/README.md) and
  [lib/rxfnsl](../../../lib/rxfnsl/). Production promotion and qualification
  remain open. Level N (NetRexx) and Level O (ooRexx) follow Release 1.
- **Bootstrap target.** The only C bootstrap tools are a small Level B
  `rxc-boot` and `rxas-boot`. Both use handwritten C lexers and parsers with
  ASCII syntax and permissive UTF-8 high-byte pass-through. Retire Lemon and
  re2c from the bootstrap. Strict Unicode classification belongs to the
  production Rexx compilers. The bootstrap assembler will have no C optimiser.
  Until the Rexx linker is built, `rxvm` will load separate or concatenated
  `RXBIN 008` modules directly through `rxbin008`. The bootstrap needs no C
  `rxlink`, `rxdas`, `crexx-contract`, `rxdb` or profiler.
- **Performance.** Approximately 10× the cost of genuinely comparable native C
  is the interim ceiling. Preserve actual optimisation opportunities,
  handwritten RXAS targets and semantic results. Compare equivalent workloads,
  including preparation, and report emitted quality and generated-program
  benefit separately. Fix disproportionate pass work in its Rexx owner.
  Route measured language or execution weaknesses to the Rexx, `rxvm` or
  `rxforge` owner. The [Optimizer Scaling Constitution](OPTIMIZER_RULES.md)
  governs pass selection, the scaling check, the two-attempt limit and rollback.
- **Native boundary.** `rxvm`, `rxforge`, `rxlean`, `rxcpack`, `platform`, `rxpa` and
  `binutils` retain their native execution, AOT, packaging and infrastructure
  roles. Release 1 compiler and assembler passes will run in Rexx. C/RXPA kernels, LLVM/MLIR/RXIR
  adapters and the prepared LP1/`--inline-service` native inliner are retired
  from delivery. Their [adapters](native-tools), [RXIR prototype](../rxir/README.md)
  and [comparison fixtures](experiments/common/README.md) remain research
  references.

RPERF-AC06 records the architecture decision. R1-AC-03 covers functional
delivery and R1-AC-04 covers the measured product performance phase. R1-AC-05
requires the exact candidate's default build, ordinary QA and install to work
with `research/` absent. Existing production code and research proofs are the
starting point for these open release gates.

## Release 1 RXI1 inlining

Adrian’s 10 December 2026 decision assigns three stages to the pure-Rexx
toolchain. The [Release 1 RXI1 inlining contract](doc/inlining.md#release-1-rxi1-inlining-contract)
owns capsule eligibility, the binary seal and the semantic duties.

1. Pure-Rexx compilers use the shared LLIR v2 [`llirinline`](../../../lib/rxfnsl/analysis/llirinline.crexx)
   ([IR contract](../../../langtools/doc/ir-design.md#inline-resolved-procedural-ir))
   for in-module calls, including optional `arg expose` caller-slot aliasing.
   Frontends supply call meaning through LLIR. There are zero frontend-specific
   inlining templates. Today research Level B (`llbcompiler` / `llrxc-b`,
   including `arg expose` caller-slot maps) and research Level G
   (`llgcompiler`, by-value formals) invoke it, while research Level C links
   the package without invoking it. Wider frontend adoption belongs to the
   [compiler plan](../compilers/PLAN.md).
2. Optimising `rxas` ([`llrxi1capsule`](../../../lib/rxfnsl/rxas/llrxi1capsule.crexx),
   [RXAS contract](../../../langtools/doc/rxas-design.md#cross-module-rxi1-inline-capsules-and-batch-splicing))
   alone seals eligible procedures after intra-procedural optimisation. It
   writes a compact binary RXI1 capsule in RXBIN 008 `META_INLINE` tag 16, with
   the build catalogue’s ISA digest. The production default maximum is **40
   instructions** inclusive (retaining explicit `28`/`32` boundary checks in
   the PoC suites).
3. Pure-Rexx `rxlink` ([`llrxi1splice`](../../../lib/rxfnsl/rxas/llrxi1splice.crexx))
   checks the selected cross-module callee's RXI1 magic, `isa_digest_u32` and
   site eligibility in O(1), admits sites under a two-tier `O(|sites|)`
   **160-instruction** per-caller growth budget (small leaves `<= 12`
   instructions admitted in lexical order before medium bodies `13..40`
   instructions), splices eligible sites in one batch, and invokes shared
   `rxas` cleanup once per modified caller. Ordinary call resolution covers
   sites without a usable capsule. The callable procedure remains available.

**Acceptance.** `RXI1-STEP01..04` qualify the promoted shared `llirinline`,
`llrxi1capsule` and `llrxi1splice` library owners; the six Release 1 criteria
remain open at the CLI replacement milestone until pure-Rexx optimising `rxas`
and `rxlink` replace the transitional C binaries and non-scalar `rxas_smt`
`UNKNOWN` obligations are closed. The qualified LP1 and native RXIR research
cases retain their original scope.

| Criterion | Pass condition and check |
|---|---|
| **RXI1-AC01 — producer** | Seal in O(I) for I input instructions. Check admitted and retained handwritten bodies, the production default 40/41 boundary (and retained 28/29 PoC boundary), ISA digest, dead `numsci` elimination and `sigbr`/`sigcatch` normalisation preserving the handler’s `stack_marker`. Count visits and copied bytes over a size ladder. |
| **RXI1-AC02 — linker and cleanup** | Batch splice and clean up in linear work over input and emitted instructions. Check constant `brflags`/branch folding and reachability, single-use argument-marshaling copy and dead-`null` elimination, local-borrow-ref, and linear-scan local register compaction. Use repeated non-overlapping calls to check that `.locals` follows simultaneous live demand and does not grow monotonically per splice. Check the retained call for an absent or mismatched seal and verify that unmodified callers bypass cleanup. |
| **RXI1-AC03 — semantics** | Apply the contract’s five accepted SHRUGs and preserve all six observable duties. Compare off/on execution with `diff_oracle` and check admitted rewrites with `rxas_smt`. UNKNOWN leaves the SMT obligation open. Independently author and review handwritten RXAS witnesses for expansions, observable side effects and causal retained-call cases. See the [oracle guide](tools/opt_verify/README.md). |
| **RXI1-AC04 — generated program** | Show an inlining off/on speedup independently on `rxvm` and on standalone `rxforge` executables. Match inputs, settings and checked outputs within each engine. Require zero regression on the Richards and CD controls from POSTPERF-05 and report their results individually. |
| **RXI1-AC05 — build cost** | On matched profiling-off Release build workloads, keep elapsed-time scaling α ≤ 1.15 and pure-Rexx cost ≤ 10× genuinely comparable C work. Measure completed adjacent sizes with the same validation, optimisation and output duties. Include preparation and report build cost separately from AC04 execution. |
| **RXI1-AC06 — exposed arguments and delivery** | Extend shared `llirinline` to map an `arg expose` formal to the caller’s slot. Witness mutation through aliased actuals and preserve ordinary by-value behaviour. Verify B/G/C use the shared owner, promote it and the RXI1 toolchain outside `research/`, and check the default build, ordinary QA and install with `research/` absent. |

**Implementation sequence.** Steps share the same handwritten expectations
across the assembler, linker and execution checks.

| Step | Work, dependency and gate |
|---|---|
| **RXI1-STEP01 — PoC-1 producer** | **Done (PoC-1 verified).** Implemented pure-Rexx producer sealing and normalisation in [`lib/rxfnsl/rxas/llrxi1capsule.crexx`](../../../lib/rxfnsl/rxas/llrxi1capsule.crexx) and `tools/rxi1_poc/` (`max(ticks_alpha) = 1.0280 <= 1.15` over `N = 64..1024`, `14.3×` matched binary reduction vs legacy `I6`, and `rxbvm` execution witnesses for `sigbr`, `SIGNAL_BLOCK`, `CTX_SAVE_RESTORE`, `refexpire` and implicit-register/multi-`ret` normalisation). Native [`binutils/rxopmeta.c`](../../../binutils/rxopmeta.c) numeric-context independence for `STRPOS`, `FNDBLNK` and `FNDNBLNK` completed in STEP04. |
| **RXI1-STEP02 — batch splicer and cleanup** | **Done (PoC-2 verified).** Implemented pure-Rexx batch splicing and the four linear/bitset cleanup steps (ending with linear-scan local register compaction and handler-visible `O(B + E)` liveness) in [`lib/rxfnsl/rxas/llrxi1splice.crexx`](../../../lib/rxfnsl/rxas/llrxi1splice.crexx) and `tools/rxi1_poc/` (`max(ticks_alpha) = 1.0001 <= 1.15` over `N = 64..1024`, `.locals` flat at `8 → 11` across `129` spliced sites, `unmodified_caller_cleanup_ticks = 0`), upgraded `llrxi1capsule.crexx` with general intra-procedural [scalar attribute demotion](../../../docs/ai-context/RXAS_ASSEMBLER.md#read-only-scalar-attribute-loads), strict `(executioncontinuations(op) & 14) != 0` link discipline and `attributekind == SET` `formal_wmask` (`StringArrayList` `9/16` eligible at cap `28`, `10/16` including `29`-op `indexof` plus `30`-op `rxfnsb.arrayinsert` at cap `32`), and verified all 5 handwritten RXAS witnesses and 4 standalone `rxbvm` differential suites. |
| **RXI1-STEP03 — matched benchmarks** | **Done (PoC-3 verified).** Completed `RXD8` `META_PROVIDER` (`.provider` / `.provider.optional`) and `RXG8` `resolvefactory` (`gkind = 12`) reconstruction plus geometric pool-rehash sizing across `llrxi1capsule.crexx` and `llrxi1splice.crexx`; verified [AC03 scalar SMT witnesses](tools/rxi1_poc/smt_poc3/) with `rxas_smt` and `z3` (Calibration C, guard folding, exit-copy forwarding, register reuse and seeded fault; non-scalar `UNKNOWN` remains open); verified matched profiling-off Release `rxvm` and standalone `rxforge -O2` speedups (including `cap = 28` vs `cap = 32` comparison) and `POSTPERF-05` `Richards`/`CD` non-regression controls in `tools/rxi1_poc/rxi1_poc3.crexx` and `run_poc3.cmake` (AC04); and verified profiling-off Release scaling (`alpha <= 1.15`) and pure-Rexx cost `<= 10×` comparable native C `rxlink` + `rxas` work over `N = 64..1024` (AC05). |
| **RXI1-STEP04 — shared LLIR and promotion** | **Done (PoC-4 verified).** Extended [`lib/rxfnsl/analysis/llirinline.crexx`](../../../lib/rxfnsl/analysis/llirinline.crexx) with backwards-compatible `edit.select(opid, callee, formalInputs, ?callerSlots, ?calleeSlots)` for `arg expose` caller-slot aliasing and aliased actuals; recorded explicit `RXOP_CONTEXT_READ_NONE` for `STRPOS`, `FNDBLNK` and `FNDNBLNK` in [`binutils/rxopmeta.c`](../../../binutils/rxopmeta.c) while preserving conservative failure-flag signal contracts (`rxfnsb.pos` upgraded to `ctx_mode = 0`, `numsci_stripped = 1`); promoted `llirinline`, `llrxi1capsule` (default `max_insns = 40`) and `llrxi1splice` (two-tier `O(|sites|)` `max_growth = 160` plus `O(1)` `in_dirty_live` worklist deduplication) into production `rxfnsl-analysis.rxbin` and `rxfnsl-rxas.rxbin` with unit suites ([`ts_llirinline.crexx`](../../../langtools/tests/library/ts_llirinline.crexx), [`ts_llrxi1.crexx`](../../../langtools/tests/library/ts_llrxi1.crexx)), package-closure/install-inventory checks and isolated public-package consumers (`check-public-packages.py`); verified that the `llccompiler`/`llgcompiler` `service.ctl` closures link the shared owners (`5/5` compiler CTests; only `llgcompiler` invokes `llirinline`) and verified a physical `research/`-absent default `ALL` build (`2,886/2,886` targets), `418/418` ordinary QA CTests, `cmake --install`, and an isolated `<install>/bin` `rxc -> rxas -> rxlink -> rxvm` consumer (`output = 42`). |
| **RXI1-STEP05 — shared Rexx RXBIN 008 reader/writer** | **Done.** Added pure-Rexx [`lib/rxfnsl/rxas/llrxbin.crexx`](../../../lib/rxfnsl/rxas/llrxbin.crexx) (published in `rxfnsl-rxas.rxbin`, importing only `llrxascatalog`, `0` `wordpos` calls, zero C/RXPA helpers) with [`ts_llrxbin.crexx`](../../../langtools/tests/library/ts_llrxbin.crexx), verifying container/LZSS/module/code/constant/metadata (including binary `META_INLINE` tag-16 payloads)/semantic-graph decode and byte-identical re-encode on the 144-module `library.rxbin` and 5-module `rxfnsl-rxas.rxbin` images, isolated `rxbvm --no-autoload` execution of a Rexx-written image, and linear scaling (`alpha <= 1.15`); migrated the duplicate `RXBIN 008` decoders in [`llrxi1capsule.crexx`](../../../lib/rxfnsl/rxas/llrxi1capsule.crexx) and [`llrxi1splice.crexx`](../../../lib/rxfnsl/rxas/llrxi1splice.crexx) onto `llrxbin` (keeping `llbinmeta` RXAS-catalogue-free for the compiler-free dynamic/INTERPRET closure) and added `seal_rxbin` and `register_sealed_rxbin` for tag-16 `BINARY_CONST` `RXI1` capsules (`5/5` PoC-2 witnesses, `4/4` differential suites, `ticks_alpha = 1.0001`). |
| **RXI1-STEP06 — `rxas_smt` component model** | **Done.** Extended [`tools/opt_verify/rxas_smt.rexx`](tools/opt_verify/rxas_smt.rexx) and [`SMT.md`](tools/opt_verify/SMT.md) from integer-only SSA to per-register/cell components (`.int` BV64, `.flags` BV32 with catalogue `rxflags_public_write` band-replacement rules, `.string` SMT String + `scopy`/`concat`/`sconcat`/`strlen`, `.float` binary64 bit pattern, uninterpreted `count_of`/`children` attribute projection, `link`/`unlink`/`attrlink` bindings, `null`/`copy`, and `--live-out rN[.int|.flags|.float|.string]`) plus named terminal signal exit comparison (`OUT_OF_RANGE` raised `BEFORE_WRITES` on `attrlink`/`attrget*`). Verified all 14 legacy controls + 33 component checks ([`run_smt_components.cmake`](tools/opt_verify/run_smt_components.cmake), [`smt-fixtures/components/`](tools/opt_verify/smt-fixtures/components/)) + upgraded PoC-3 `smt5` (`rc=0`) and `smt6_borrow_ref_unknown` (`refmake` `RXSC_UNKNOWN`, `rc=2`) in [`run_poc3.cmake`](tools/rxi1_poc/run_poc3.cmake). |
| **RXI1-STEP08 — C bootstrap format acceptance** | **Done.** Updated [`binutils/rxbin008.c`](../../../binutils/rxbin008.c) (`RXBIN008_REF_STRING_OR_BINARY` on `META_INLINE.payload`), C `rxas` ([`assembler/rxasassm.c`](../../../assembler/rxasassm.c), `.meta "sym"=".inline" 0x52584931...` `BINARY_CONST` admission with `RXI1` magic validation), `rxdas` ([`disassembler/rxdadism.c`](../../../disassembler/rxdadism.c), `0x...` hex rendering in `.meta` directives and pool dumps), `rxc` ([`compiler/rxcpfunc.c`](../../../compiler/rxcpfunc.c), skipping `BINARY_CONST` `META_INLINE` payloads on `.rxbin` import, coordinated with `agy-compilers`), and `rxvm` ([`interpreter/rxvmhandlers_control.inc`](../../../interpreter/rxvmhandlers_control.inc), `METALOADDATA` binary payload reflection, coordinated with `crexx-rxvm-infra`), verified by [`check_binary_inline_roundtrip.cmake`](../../../disassembler/tests/check_binary_inline_roundtrip.cmake) (`rxdas_binary_inline_roundtrip`) across `rxas`, `rxdas`, `rxlink`, `rxc`, `rxbvm` and `rxtvm`. |
| **RXI1-STEP07 — pure-Rexx optimising `rxas` promotion (`Option A`)** | **Done (Option A verified 14–15 December 2026).** Promoted the minimal 5-module physical RXAS assembler library (`llrxasgrammar` from `rxas.rxl`, `llrxasrecords`, `llrxasprojection`, physical-only `llrxasinput`, and `llrxasassemble`, plus the 7 pure metadata/table helpers in [`lib/rxfnsl/rxas/llrxas.crexx`](../../../lib/rxfnsl/rxas/llrxas.crexx)) into [`lib/rxfnsl/assemble/`](../../../lib/rxfnsl/assemble/) (`bin/rxfnsl-rxas-assemble.rxbin`, core-SDK-separate from `rxfnsl-rxas.rxbin`, zero `rrxaslegacy` / `lltarget` / `llgraphobserve` dependencies) and promoted the alternate production CLI [`langtools/rxas/llrxas-cli.crexx`](../../../langtools/rxas/llrxas-cli.crexx) (`bin/llrxas`, packaged via `llrxlink --gc-procs` with configuration defaults defined in MB-STEP1), retiring duplicate research physical assembler files and porting touched isolation/install/closure/public-package/assembler checks to pure CMake/cREXX. Repaired `--gc-procs` signal-class/address retention (`llrxlink.crexx`), `bappend` vs `append` lowering (`llbir.crexx`), cyclic capsule worklist growth (`W10`), EBB copy propagation & linked-owner call invalidation (`W11`, `W11b`), linear-scan link-owner interval extension (`W12`, `W12b`), 32-word (`128`-reg) supermask sparse backward liveness + `<= 30`-arg / `< 4,500`-word `rxforge` AOT admission (`W14`, cutting `llrxc-b` `llrxi1capsule` `-O2` assembly `62.6 s -> 4.40 s`), and Rexx `DO`-bound Round-2 refinement (`W13`). Verified `17/17` `research/`-disabled Stage A Release CTests, all Stage B compiler & `rrxas_*` suites, and `GEN-01` (`llcompiler_b_generations`) across `--opt-level 1`, `--opt-level 2` (interpreted `rxbvm`), and `--opt-level 2 --forge-tools` (`LEVEL_B_GENERATION|PASS|files=430|rxas=210|rxbin=219`, forged `G1 = 186.7 s`, `rxbvm` & `rxtvm` `G2` consumers green). C `rxas` and C `rxlink` remain Stage-0 build defaults until `rxas-boot` and the Stage-0 -> Stage-1 flip qualify. |
| **RXI1-STEP07A — shared graph and resolved-image services** | **Done.** [`llrxgraph`](../../../lib/rxfnsl/rxas/llrxgraph.crexx) owns cREXX graph construction, RXTB task binding, binary64 conversion and bounded assembler records. Assembly supplies pool strings, and linking supplies each module’s source graph. Physical admission charges the portable 64-bit UTF-8 record layout and cells. Encoding also charges the final image. The [maintained suite](../../../langtools/tests/library/ts_llrxgraph.crexx) checks native graph sections and digests, runnable output, scalar and task values, failure and reservation boundaries, and work growth over 32–256 entries. STEP07B and STEP09 own assembler and linker adoption. |
| **RXI1-STEP07B — assembler integration** | **Done.** The opt-in `rrxas` assembles current Classic `rxc` output through `llrxgraph` and `llrxbin`. It binds task targets and source lines, rejects retired metadata kinds 23–29, and seals eligible procedures in tag-16 RXI1 binary records. The [compiler integration test](langtools/rxas/tests/check_classic_rxi1.crexx) covers sealing defaults and overrides, native linking, pure-Rexx splicing and VM execution. The assembler, bounded-effort, target, SDK, install and default production-isolation checks passed. |
| **RXI1-STEP09 — pure-Rexx `rxlink` with link-time splice** | **Done for the alternate command.** The production [link job](../../../lib/rxfnsl/rxas/llrxlink.crexx) and [alternate command](../../../langtools/rxlink/) use the generated core contracts, STEP05 codec, STEP07A graph and STEP04 cleanup. [Library checks](../../../langtools/tests/library/ts_llrxlink.crexx) cover selection, errors, shared leaves, RXTB bindings, a preserved package and 32–256 module work growth. [CLI parity](../../../langtools/rxlink/tests/check_llrxlink_parity.crexx) checks link-free bootstrap, native fixtures, both VMs, real package recipes and handwritten off/on witnesses including jump tables, TRACE registers and return components. Keep C `rxlink` as the build default until all build commands and replacement gates qualify. |
| **RXI1-STEP09A — retained windows (AC02, AC03)** | **Done.** Protect count cells, argument values, flags and aliases consumed implicitly after an unrelated splice. Compute the minimum local base from catalogue window operands once per caller. Bound that range by the original locals so cleanup can still remove private splice temporaries. The handwritten [counted arguments](../../../langtools/rxlink/tests/link-counted.rxas) and CLI parity checks cover retention and cleanup. The Level B numeric library consumer checks both linker modes on both VMs. |
| **RXI1-STEP10 — corpus measurements** | **Active under R1OPT-PHASE1..4.** Initial Release comparison (`BM1`..`BM5` + toolchain self-host scaling) identified: (1) `rxcpack` interpreter packaging vs `rxforge -O2` AOT (`7.3x` faster `llrxlink`, `2.3x` faster `llrxc-b`, `1.3x–1.6x` faster `rrxas -O0`), (2) quadratic epoch-rebuild cliff in `rrxaslegacy` (`alpha = 2.16`, `225 s` / `5.1 GB` on `llbsymbols`) vs linear `--opt-level 0 --seal-inline`, (3) oversized constant `u16` guard in `llrxi1capsule`, and (4) shared Level L IR/target optimisation opportunities scheduled in `R1OPT-PHASE1..4` below. |

### Approved Release 1 Toolchain & Shared Level L Optimisation Plan (`R1OPT-PHASE1..4`, 13 December 2026)

Adrian approved the four-phase optimisation and evidence-gate plan below, requiring reusable compiler and target passes to live in **shared `lib/rxfnsl/`** (`rxfnsl`, `rxfnsl-analysis`, `rxfnsl-rxas`) so Levels B, G, C, N and O plus `rxas` and `llrxlink` share one owner, and strictly enforcing the **No-Python Policy** across toolchain tools, benchmarks, generation runners and new/updated tests.

| Criterion | Observable pass condition and check |
| --- | --- |
| **R1OPT-AC01 (Capsule constant cap & implicit-namespace factory wire typing)** | `llrxi1capsule` refuses constants exceeding `MAX_CAPSULE_CONST_BYTES` (`4096`, well below the `u16` `65535` ceiling) or `> 65535` constant/word counts with deterministic `REJECT_CONST_SIZE_CAP` (`code = 11`) instead of raising `OUT_OF_RANGE`, verified in `ts_llrxi1` (including `llrxascatalog`). `llrxc-b` qualifies local class/interface wire types when `namespace` is omitted so `llrxlink` and `rxlink` validate interface factory implementations on both VMs. |
| **R1OPT-AC02 (`RXI1` self-host convergence & opt-in `rxforge -O2` CMake packaging)** | `generation.crexx` assembles with `rrxas --opt-level 0 --seal-inline` and links packages (`PRESERVE INLINE`) and commands (`STRIP SOURCE` + `STRIP INLINE`) with `RXI1` splicing enabled, achieving byte-identical `G1 == G2` fixed-point convergence across all `471` outputs and passing dual-VM `G2` consumer checks. Opt-in `CREXX_FORGE_LEVEL_L_TOOLS=ON` packages Level L CLI tools (`llrxlink`, `llperf`, `rxlang`, `llrxc-b`, `rrxas`) via `rxforge -O2 --emit-obj` + CMake native linking, passing CLI parity/smoke checks while preserving default `rxcpack` isolation. |
| **R1OPT-AC03 (Shared 3-pass $O(I)$ physical RXAS optimiser in `lib/rxfnsl/rxas/`)** | Replace `rrxaslegacy`'s per-edit `.llirssa..persistent` epoch-rebuild loop with a shared `rxfnsl-rxas` 3-pass linear pipeline (Pass 1: $O(I)$ forward EBB constant/flag/immediate/`checkinit`/`demote_attrlinks` specialiser; Pass 2: $O(I)$ backward 64-bit component liveness DCE, dead `numsci` strip & copy coalescer; Pass 3: $O(I+R)$ link-partitioned linear-scan `.locals` compactor preserving `rxforge` SSA). Verify scaling exponent `alpha <= 1.15` across `16..512` procs and `llbsymbols`, handwritten RXAS witnesses, and dual-VM parity. |
| **R1OPT-AC04 (Shared Level L IR `SELECT` `.jtable` & lean call/formal lowering in `lib/rxfnsl/`)** | Shared `lib/rxfnsl/` services (`llireffects`/`llirinline`/`llrxas`) provide: (1) certified read-only non-escaping formal parameter borrow summaries (eliding entry `scopy`/`bcopy`), (2) lean call-window marshalling (`setflags` emitted only for optional/vararg/`dcall` targets; `link`+`unlink` windows for `> 4` args), and (3) pure `.int` `=` and strict `.string` `==` constant-arm `SELECT` lowering to `.jtable auto` (`jumpi`/`jumps`), adopted in `llrxc-b` and reusable across G/C/N/O. Verify against handwritten RXAS targets and dual-VM execution. |
| **R1OPT-AC05 (Evidence-gated Phase 4 PoCs & residual assembly-gap PoCs before promotion)** | Each Phase 4 candidate runs a bounded cREXX/`llperf` PoC measuring correctness (`rxbvm`, `rxtvm`, `rxforge`), runtime gain and build-time cost before production promotion: **4A** bottom-up intra+cross-module `RXI1` call-DAG splicing with re-sealing; **4B** `--gc-procs` reachability census & `rxforge` compile-time gate; **4C** natural-loop read-only `attrlink`+`blen` / `resolvemethod` `LICM` (verifying `RXAS 1.0` signal/unwind and `rxforge` SSA safety); **4D** closed-world `RXG8` single-implementor devirtualisation census + `dcall -> call` PoC; **4E** post-Phase-3 residual census for 24-byte `RXS1` summaries (dropped if residual gain `< 2%`); **4F** residual assembly-gap PoC: same-partition move-biased linear-scan copy coalescing in `llrxi1splice` (`opt_compact_emit`) + simple upward `+1` counted-loop `bctp` lowering in shared Level L / `llrxc-b`. |
| **R1OPT-AC06 (`#766` Step C — Measured RXAS/RXLINK sub-stage attribution & minimal fixes under existing representations)** | Keep existing `.instruction`, `.record`/`.operand` and `llrxlink..relocation` architectures, `-O0/-O1/-O2` defaults, tiers, CLI, ABI, VM, public SDK signatures and exact allowance-refusal bounds unchanged (retaining columnar record migration, lazy views and side-registered capsules strictly as unapproved alternatives). Measure sub-stage costs on paired fixed `simula.crexx` (G & B) inputs alongside `agy-compilers`'s Steps A & B, report cause, measured cost and smallest justified fixes under the existing representation (such as missing `expose` borrows, misplaced loop/buffer allocations, or redundant pre-GC rebind) before applying only warranted small repairs, verify green `ts_llrxas`, `ts_llrxasassemble`, `ts_llrxgraph`, `ts_llrxi1`, `ts_llrxlink`, `check_llrxas_parity` and `check_llrxlink_parity`, and stop for Adrian's performance verdict. |

1. **R1OPT-PHASE1** (`R1OPT-AC01`, `R1OPT-AC02`, **done**): Repaired `llrxi1capsule` constant-size guard (`REJECT_CONST_SIZE_CAP`, `code = 11`) and `llrxc-b` implicit-namespace wire qualification (`llcompiler_b_implicit_ns_factory`), enabled `RXI1` sealing/splicing in `generation.crexx` (`@llrxlink` probe verified on `rxbvm` & `rxtvm`), and added `cmake/CrexxPackExecutable.cmake` (`CREXX_FORGE_LEVEL_L_TOOLS`).
2. **R1OPT-PHASE2** (`R1OPT-AC03`, **done; Release verdict approved 14 December 2026**): Delivered the shared 3-pass $O(I)$ physical RXAS optimiser (`optimize_rxbin` / `optimize_cells` in `lib/rxfnsl/rxas/llrxi1splice.crexx`: forward EBB specialiser with `RXOP_SEM_INDIRECT_WRITE` container-mutation invalidation `W5a/W5b`, 13-bit backward component+flag liveness DCE and dead `numsci` strip, and 5-partition linear-scan `.locals` compactor preserving `rxforge` scalar SSA), wired `rrxas --opt-level 1/2` onto `llrxgraph` + `llrxi1splice.optimize_rxbin` + `llrxi1capsule.seal_rxbin` (bypassing the quadratic `rrxaslegacy` epoch loop), and verified linear scaling, handwritten witnesses (`ts_llrxi1`) and all `rrxas_*` / `llrxlink_parity` checks.
3. **R1OPT-PHASE3** (`R1OPT-AC04`, **done; Release verdict approved 14 December 2026**): Delivered shared Level L `formalborrow`, `callabi` (`setflags` elision on fixed-required calls, `> 4`-arg `link`+`unlink` marshalling) and `switchplan` (`SELECT` constant-arm classifier) in `lib/rxfnsl/analysis/llireffects.crexx` plus `.jtable auto` (`jumpi` / `jumps`) emission in `lib/rxfnsl/rxas/llrxas.crexx`, adopted in `llrxc-b` (`llbir.crexx`, `llbbody.crexx`) and verified across `ts_llirgraph`, `ts_llrxas`, `llcompiler_b_phase3_lowering` and the full Level B compiler suite.
4. **R1OPT-PHASE4** (`R1OPT-AC05`, **done; Release verdict approved 14 December 2026**): Executed evidence-gated PoCs `4A..4F`:
   - **Promoted `4A` (bottom-up Tarjan SCC call-DAG `RXI1` splicing & zero-round-trip `rrxas`)**: Extended [`llrxi1splice.crexx`](../../../lib/rxfnsl/rxas/llrxi1splice.crexx), [`llrxi1capsule.crexx`](../../../lib/rxfnsl/rxas/llrxi1capsule.crexx) (rejecting frame-bound `linkarg` `296`/`297` with `REJECT_REFLECT`), [`llrxgraph.crexx`](../../../lib/rxfnsl/rxas/llrxgraph.crexx) (`bind_components`), and [`rrxasassemble.crexx`](lib/rxfnsl/target/io/rrxasassemble.crexx) so `llrxlink` splices intra-module and cross-module `RXI1` capsules in $O(V + E)$ Tarjan SCC topological order with in-memory re-sealing (`W7`, `W8a`, `W8b` in `ts_llrxi1`), while `rrxas --opt-level 1/2` runs intra-procedural `optimize_components` directly on bound `(modules, pools, graph)` without intermediate RXBIN round-trips.
   - **Promoted `4B` (`llrxlink --gc-procs` / `GC PROCS` closed-world RTA dead-procedure, stub & empty-module GC)**: Added $O(P + I)$ Rapid Type Analysis reachability, jump-table (`openhash`/`acph`) target scanning & relocation, `KEEP EXPORT` preservation, paired `META_REG`/`META_CONST`/`META_CLEAR` scope-boundary pruning, and reflection-opcode conservative bailout in [`llrxlink.crexx`](../../../lib/rxfnsl/rxas/llrxlink.crexx) and [`llrxlink-cli.crexx`](../../../langtools/rxlink/llrxlink-cli.crexx) (`ts_llrxlink`, `check_llrxlink_parity`).
   - **4B.1 (implemented, hosted verification open, R1OPT-AC05)**. Preserve the native provider requirement of a reachable indirect factory through procedure GC and subsequent linking. The C compiler emits the concrete callable and provider beside the caller without an implements edge. Use the existing index and work list to retain possible native targets only when the corresponding factory query becomes live. Preserve ordinary dead-provider pruning, the RXBIN format and the public compiler. Check a handwritten factory witness, an unrelated dead provider, a second link and the relocated packaged native consumer. Verify the affected hosts through development snapshot QA. No change to bootstrap selection or release authority.
   - **4B.2 (implemented, hosted verification open, R1OPT-AC05)**. A reachable sealed task must retain the runtime support callables resolved by name by the executor. Follow the existing RXTB kind and graph references through the linker work list. Retain only the required support for live bindings and leave unrelated procedures eligible for pruning. Keep the executor and task ABI unchanged. Compare a reduced task with and without procedure GC, test live and unused roots against an independent expectation, and run the packaged native consumer through shutdown on the affected platforms.
   - **4B.3 (implemented, hosted verification open, R1OPT-AC05)**. A late-bound native factory can call methods of an object passed to it without a Rexx call site. Follow the live external factory signature to the affected object type and retain the corresponding dispatch targets. Avoid a whole-image exemption and provider-specific lists. Check a handwritten case with an otherwise unreferenced method and unrelated dead target. Compare a packaged program with the optional provider absent, incompatible and present on the local backend and development snapshot hosts.
   - **Promoted `4C` (intra-block `attrlink` window coalescing `4C-1` + header-dominated natural-loop read-only `attrlink`+`blen` `LICM` `4C-2`)**: Binary census dropped `resolvemethod`, `getattrs` and standalone `blen` hoisting as near-zero incidence in `llrxc-b` code; promoted $O(I)$ single-block `pure_link_tmp` window coalescing and header-dominated single-exit read-only `attrlink`+`blen` loop hoisting with exit-block `unlink` emission and `P_LINK[(k-1)&7]` `rxforge` SSA preservation in [`llrxi1splice.crexx`](../../../lib/rxfnsl/rxas/llrxi1splice.crexx) (`W9a`, `W9b` multi-packet + 0-trip, `W9c` mutation guard in `ts_llrxi1`).
   - **Dropped `4D` (`RXG8` single-implementor devirtualisation) and `4E` (24-byte `RXS1` cross-module call summaries) on census evidence**: Closed-world toolchain binaries contain only `0..3` cold CHA (`2..7` RTA) monomorphic `dcall` sites (`< 0.1%` impact), and post-Phase-3 residual killed-arg EBB reloads after non-inlined calls fall below `0.5%` (`< 2%` gate).
   - **Promoted `4F` (15-class move-biased coalescing, `bctp` backedge fusion, `append`/`sappend`, and read-only inline `assembler` `formalborrow` + single-pass `readarg`)**: Repaired synthetic flag-bit `1024` loop-backedge liveness masking and non-integer `kill_m` facets in [`llrxi1splice.crexx`](../../../lib/rxfnsl/rxas/llrxi1splice.crexx), added 15-class `rxforge`-SSA-preserving move-biased linear-scan coalescing, `inc rX; br L -> bctp L, rX` (`W6a`) and `concat/sconcat -> append/sappend` (`W6b`), cell-mode post-splice constant/flag folding, and Level B read-only inline `assembler` formal-borrow unpinning + single-pass constant-default `readarg` + `+1` `advance` counted-loop lowering (`check_phase3_lowering`).
   - **Callee-captured reference & backing-owner lifetime repair (`RXI1-AC02`, `RXI1-AC03`, `R1OPT-AC03`)**: Compute per-procedure argument `may_capture` in $O(I + V + E)$ via a complete reverse-call-graph BFS in [`llrxi1splice.crexx`](../../../lib/rxfnsl/rxas/llrxi1splice.crexx) independent of `dag_build_topo`'s splicing filter: initialize all procedure summaries fail-closed (`may_capture = 1`), seed direct or arg-linked `refmake` on incoming formals, indirect/dynamic targets (`dcall`/`resolvefactory`), same-PC aliased procedure entries (`aliases[sw] != 0` or collapsed `pid_to_v = 0`), ambiguous multi-definition symbols, and unresolved non-`tag-20` external calls across both direct and transitive wrapper paths, clearing `may_capture = 0` only for unique unaliased defined procedures proven non-capturing or unresolved targets backed by a `tag 20` C RXPA `META_PROVIDER` record under `none-published-interface.v1` (with zero scalar-return/expose/arity shortcuts, and retiring obsolete `has_esc_args`/`esc_regs`/`_dag_mod_arg_rm` plumbing). In `opt_inventory` ($O(I + R)$ backward link propagation, distinct from the pre-existing counted-window liveness loops in `opt_liveness_solve` and `opt_backward_dce`), mark actuals of surviving may-capture `call1..call4` sites and the single procedure-minimum `cap_win_base .. win_pin_hi` range of surviving may-capture windowed calls with `call_arg_esc = 1`, `is_ref_taken = 1`, and `is_pinned_val = 1`, propagate protection backward across all `link`/`attrlink`/`load r,r` edges (`child -> parent`) even across `unlink` using a deduplicated `in_lk_q` BFS queue sized at `2 * state_cap + 8` entries (bounding the at most two monotone `0 -> 1` transitions `(is_ref_taken, call_arg_esc)` per slot), and carry `is_ref_taken` into `is_ref_holder` (`cls = 0`, `P_REF_ELIDE`) in `opt_compact_emit` so captured slots and backing owners preserve post-call writes through DCE and are never recycled while proven non-capturing calls remain compact (`W16a..e` including `N = 74` mixed `refmake`+`link` propagation and same-PC aliases in `ts_llrxi1`, `ts_llrxasassemble`, all six `llflow` assembly/link paths, `structured`, and `rexxscript1_resources` on `rxbvm` and `rxtvm`).
   - **Pre-call native/provider payload acquisition & retirement retention (`MB-AC6`, `RXI1-AC02`, `RXI1-AC03`, `R1OPT-AC03`)**:
     - *Proposed edit:* Scoped native/provider payload (`RXOP_COMPONENT_NATIVE_PAYLOAD`, bit `128`) acquisition and retirement retention in [`llrxi1splice.crexx`](../../../lib/rxfnsl/rxas/llrxi1splice.crexx) (`compute_proc_pure_domains`, `opt_liveness_solve`, `opt_backward_dce`, `opt_compact_emit`).
     - *Observable duty:* Native/provider payloads (`rxpa_native_payload_ops.{copy,finalize}`) acquire ownership on `COPY`/`MOVE` from a payload carrier and release ownership when a payload-holding register is cleared or overwritten by a catalogue payload-clearing instruction (`(_comp_fx[op * 6] & 128) != 0`, including `NULL`, `OBJUNINIT`, `COPY`, `MOVE`, value-setter `LOAD`/`SCOPY`/`FCOPY`/`BCOPY`/`DCOPY`, and `BRESIZE`). Any subsequent reachable call (`CALL`, `CALL1..4`, `DCALL`) along normal or handler edges can observe the live provider count before procedure `RET` (`sustained_vm_providers`), so payload acquisitions and releases preceding a reachable call must execute at their authored boundary rather than eliding to frame teardown or collapsing distinct live owners.
     - *Weakest shared fact:* `(1)` Bit `128` (`RXOP_COMPONENT_NATIVE_PAYLOAD`) in the existing `pure_comp_mask` computed by `compute_proc_pure_domains` and already forward-propagated across `COPY`/`MOVE`/`LINK` edges (`ce_src -> ce_dst`), keeping bit `128` on `call_w_cnt > 0` call/dynamic-call outputs unless narrowed to a pure non-payload scalar/reference domain (`rd_id` in `{1..4, 6}`) and keeping pure-Rexx `BCOPY` at `eff_m = 16` (so pure scalar/reference registers, `OBJUNINIT`-only temps, `LOAD_REG_BINARY` literals, and pure-Rexx `SETATTRS` containers retain `(pure_comp_mask & 128) == 0`); `(2)` the canonical catalogue clear mask `(_comp_fx[op * 6] & 128) != 0` plus a 1-line `move_hint_src` guard (`(pure_comp_mask[r_src] & 128) == 0`) preventing an un-nulled payload carrier from sharing its physical register across a later reset; and `(3)` bit `6` (`64`, `call_after`) in the existing `ctx_gen`/`ctx_kill`/`ctx_in`/`ctx_out`/`handler_ctx_u`/`ctx_live` backward bitmask (generated by `((sem & 6) != 0 | op = 41 | _window_operand[op] > 0)` and cleared only at terminal `flw = 3`).
     - *Excluded routes/state/cost:* Zero new arrays, queues, or passes; zero wholesale local pinning (`caller_reflect` / `pin_all_locals`) for `dcall`, `resolvefactory`, or OOP procedures; zero `Register x Instruction` scans; `OBJUNINIT`-only temporary `NULL`s, post-final-call trailing cleanups before `RET`, `W15` dead binary-literal elimination, and `W16c` non-capturing container compaction (`40 -> <= 7` locals) all remain active.
     - *Independent handwritten RXAS target:* Handwritten `W17a..b` RXAS witnesses in [`ts_llrxi1.crexx`](../../../langtools/tests/library/ts_llrxi1.crexx) (alongside `W11` opaque vs `drv_w11_pure` non-payload move-coalescing controls and real-provider execution in `sustained_vm_providers` / `provider_lifetime.rxas`) verifying (a) the no-`dcall` factory `call1 r2 -> copy r3, r2; null r2 -> counts() -> objuninit r5; copy r3, r5; null r5 -> counts()` shape plus post-final-call dead-clear and scalar DCE against independent expected RXAS targets at `O1` and `O2`, and (b) `attrgeti`-only object-result retention, `DCALL` register/PID non-confusion with scalar DCE, and un-nulled `move_hint_src` owner separation.
5. **R1OPT-PHASE5 (`#766` Step C — Measured RXAS/RXLINK sub-stage attribution & minimal fixes under existing representations, `R1OPT-AC06`, active)**:
   - **R1OPT-AC06 shared IR prerequisite (CC-STEP-11, Step A).** Mutable schema copies retain their numeric identity and can grow independently before freeze. Limit ordinal reuse in `llirservices..transform` to `optimise` and `rewrite`, which supply the source contract. Keep the existing type, family version, operation name and signature checks for every explicit `lower` target. This avoids comparing full manifests on the compiler path or changing public identity and handle semantics. In `ts_llirservices`, freeze divergent copies and check that a missing operation is retained without a lowerer and a changed signature is rejected, preserving the original graph in both cases. Keep the existing successful reconstruction and lowering controls.
   - **R1OPT-AC06 handoff from CC-STEP-11.** B and G leave zero-formal `.void` helpers as ordinary calls. Keep existing `rxas` RXI1 eligibility and `rxlink` growth and safety checks. A declined splice must still execute the original call. Verify the global write in the linked Simula translator on an `EndFile` input and compare with the retained-call control. Keep immediate and branch planning in the compilers because block-local assembly recovers only part of the benefit on the full input. These observations alone require no new assembler or linker pass.
   - **Frozen baseline evidence (`115382fdd`, profiling-off Release on `simula.crexx`, 10,983 lines)**:
     - On `rxc -n` + `rxas -O1` (`1.87 MB` `.rxas`), `rxas -n` (`level = 0`, zero optimiser passes) consumes `3.64 s / 4.83 s` (`75.4%` of `t_rxas`, `1,093 / 1,244 MiB` RSS) on G and `3.83 s / 5.25 s` (`73.0%`) on B, while the 3-pass $O(I)$ physical optimiser + `RXI1` capsule sealer adds `1.19 s` (G) / `1.42 s` (B). On bloated `3.83 MB` `default_matched` `.rxas` (prior to compiler `llirinline` deduplication), `rxas -O1` reaches `11.10 s` / `2,361 MiB` RSS and `rxlink` reaches `5.67 s` (G) / `5.17 s` (B).
   - **Design selection & architecture gate (`3402e641`)**:
     1. *Status quo:* Object-per-record/operand trees with value-passed `.record`/`.operand`/`.graph` helpers, per-token `.llir..intcodec()` allocations in `llrxasinput.number()`, pre-`select` `.buffer` allocations in `llrxasassemble.metadata()`, `llrxas..program.finish(0)` executing interval/loop-pinning scans before `if reuse = 0`, and `llrxlink..job.link` running a redundant pre-GC `rebind`.
     2. *Selected — Small measured fixes under the existing representations only where C.0 residual cost warrants them:* Keep `.instruction`, `.record`/`.operand` and `llrxlink..relocation` representations, `.rxas` / `RXBIN 009` formats, CLI flags, `-O0/-O1/-O2` tiers, intra-procedural `rxas` contract and all public SDK behaviours unchanged. First measure C.0 sub-stage costs on paired fixed inputs (including after `agy-compilers`'s Steps A & B remove bloated compiler-cloned `.rxas`), report cause, measured cost and smallest justified options (e.g. `expose` borrows on existing `.record`/`.operand`/`.graph` helpers, inline 1–18 digit `number()`, moving `body = .buffer` inside variable-length metadata arms, short-circuiting `finish(0)` before interval scans, or removing the redundant pre-GC `rebind`), and apply only small justified repairs.
     3. *Unapproved architectural alternatives (not for implementation without Adrian's decision):* (a) Columnar record migration and lazy `.record(i)` / `.operand(j)` SDK views across `llrxas..program` and `llrxasrecords..builder/module`; (b) new side-registered `RXI1` capsule architecture replacing `llrxlink..relocation` / `strip_capsules`; and (c) direct in-process binary IR/cell bridges bypassing `.rxas`.
   - **Analysis & verification sequence (coordinated with `agy-compilers` Steps A & B and `crexx-build-steward`)**:
     - **Step C.0 (diagnostic sub-stage attribution)**: Once `agy-compilers` finishes isolated Steps A & B and hands over the idle timing window, run the read-only sub-stage timer on paired fixed `simula` G/B inputs (`115382fdd` baseline and post-Step-B `.rxas`/`.rxbin`) to measure actual `lex`, `lr_parse`, `records_ingest`, `bind_encode`, `phys_opt_seal`, `llrxas..program` `finish(1)`/`finish(0)`, and `llrxlink` sub-stage costs.
     - **Step C.1 (report diagnosis & smallest justified options)**: Report measured sub-stage causes, residual costs after compiler Steps A & B, and the smallest justified existing-representation fixes via Agent Hub before editing `lib/rxfnsl/{assemble,rxas}`.
     - **Step C.2 (apply warranted minimal fixes & paired Release check)**: For only the small existing-representation fixes warranted by C.0/C.1, rebuild `cmake-build-compilers-release`, run `ts_llrxas`, `ts_llrxasassemble`, `ts_llrxgraph`, `ts_llrxi1`, `ts_llrxlink`, `check_llrxas_parity` and `check_llrxlink_parity`, remeasure paired fixed inputs, report results via Agent Hub, and stop for Adrian's performance verdict.

**Decisions (11 December 2026).** Adrian confirmed that C bootstrap tools,
compilers and the pure-Rexx toolchain migrate together without legacy-format
backward compatibility, so C bootstrap acceptance of binary `META_INLINE`
tag-16 payloads (`BINARY_CONST` with `RXI1` magic prefix, avoiding `STRING_CONST`
UTF-8 restrictions) precedes pure-Rexx `rxas` sealing directly with no interim
post-C-`rxas` sealer. `STEP05` and `STEP06` run first in parallel, followed by
`STEP08` -> `STEP07` -> `STEP09` -> `STEP10`. `rxas_smt` compares named terminal
signal exits between fragments; the "safety before equality" rule still applies
to all other signals.


The physical RXAS optimizer omits register-backed diagnostic TRACE values in
levels 1 and 2. Ordinary source steps, semantic metadata and executable handler
effects retain their published semantics. The physical range proof retains a
guard whose bound comes from `GETATTRS` or independent shifted `BLEN` results
when the catalogue cannot establish their scalar provenance.

**Target normalization follow-up.** A declared local used solely by an implicit
counted-CALL window can lack an explicit immutable slot. Entry NULL insertion
then refuses atomically with `normalization.owned.slot.missing`. The owner is
[`lltargetnormalize`](lib/rxfnsl/target/lltargetnormalize.crexx). Close the gap in
a normalization increment by materializing the slot for that exact frame and
checking its entry value, original-to-new mappings and failure atomicity.
STEP07B postlink cleanup consumes staged procedure sources. STEP09 edits
decoded cells across modules and rebinds the resulting image.

## Current continuation point

PoC-1 (`RXI1-STEP01`), PoC-2 (`RXI1-STEP02`), PoC-3 (`RXI1-STEP03`) and PoC-4 (`RXI1-STEP04`) are verified, with `llirinline`, `llrxi1capsule` and `llrxi1splice` promoted into production `lib/rxfnsl/` (`rxfnsl-analysis.rxbin`, `rxfnsl-rxas.rxbin`). The opt-in research `rrxas` now uses the promoted RXI1 producer directly. The alternate `llrxlink` command integrates batch splicing on decoded cells. Production assembler promotion (STEP07), build-wide linker replacement and the STEP10 corpus measurements remain open. The controls below
qualify earlier work and remain available for their stated cohorts.

For Release 1, resume from the verified controls below. Before selecting a
pass, reconcile the current Rexx owner and its imports, apply the scaling
constitution, and check a real module against its independent semantic and
handwritten code-quality expectations. RPERF-AC07 still needs generated-worker
benefit on a representative job. RPERF-AC08 must be checked again for a changed
cohort. The release bootstrap and promotion require their own product proof.

- **Established:** E1's selected current-image/parent-frame route is checked.
  E2's cheap numeric/inlined budget path and bounded exact
  charging are qualified for the prepared solver. E3's selected producer/rule
  improvements and ISA01's integer component/identity, trusted attribute and
  unsigned-byte contracts are committed with focused correctness and independent
  emitted-quality controls. Broader inlining and opcode review remain open.
- **VM comparison conclusion:** BGETU8 improves the independent byte-read loops and the
  solver comparison within one executable. Separate ordinary VM binaries showed
  a small repeatable solver regression. Both executed identical frozen RXBIN;
  extra compiler-emitted RXAS is excluded. Collateral native code context is the
  leading explanation, not a proved cache/predictor mechanism. Reuse this evidence;
  do not restart those completed diagnostics or promote the ineffective four-read
  hand candidate. The approximately 10x target is still unmet.
- **Done — lightweight oracles:** the seeded-fault calibrations, fast
  differential panel and capped scaling baseline qualify RPERF-VERIFY01.
  Production [`langtools/perf/`](../../../langtools/perf/README.md) (`rxbvm_audit`
  and `llperf`) adds zero-overlay CPU sampling, deterministic bytecode/value-shape/memo
  census, `.crexx`/`.rxas` anti-pattern scanning and subtree `alpha` scaling.
  On branch `rxvm`, bottom-up repairs across `lib/rxfnsl/`, `langtools/` and
  `research/level-l/toolchain/` (`expose` composite borrows, iterative `llirssa`
  `project`/`storagebody` stacks, fast work ceilings, settled frozen-root guard
  memoization, byte-scanned `rrxaslegacyproof`/`llrxas` descriptors, and removal
  of inlined receiver deep-copies) reduced `records.rxas` (`--opt-level 1 --work 100000000`,
  SHA-256 preserved) from `5.354 s` (`2.160B` bytecodes, `66.68M` calls) to
  `2.279 s` (`775.5M` bytecodes, `20.00M` calls) on stock `rxbvm` and `1.363 s`
  warm under `rxbvm_jit` (`CREXX_RXVM_JIT=auto`) on Mac `arm64`, without changing
  public contracts or closing open E4 self-build criteria below.
- **Done — `llrxas -> rrxas` naming separation, generalized SDK/target copy elision, and 66-module `G1 == G2` self-build (`rxvm` branch):**
  research assembler commands and modules (`rrxas`, `rrxasopt`, `rrxaspost`,
  `rrxaswarn`, `rrxasssa`, `rrxasinput`/`output`/`assemble`/`machine`/`legacy*`,
  `run_rrxas_selfbuild`) are renamed to `rrxas*`, keeping `ll*` reserved for
  production Level L SDK assets (`lib/rxfnsl/`, `langtools/`). Generalized
  reference-borrow, hash-bucketed `lllr` state/core dedup, single-pass string
  scanning across `lib/rxfnsl/` (`176/176` `level-l` CTests green), target-flow
  borrow helpers, `rxbvm_jit` `O(1)` `OP_MKREF_REG_REG` attribute checks +
  per-register `AUTO_OP_ELIDED_LINKREF` elision, and the general `ownedcopies()`
  pass in `lltargetcleanup.crexx` (read-only snapshot & `copy+ret` elision,
  dying-owned `copy -> move`, and dead-actual `settp 256 -> 768` `REGTP_NOTSYM`
  swap promotion over coalesced projected blocks) complete the frozen 66-module,
  6-package, 3-command `--capabilities all` self-build (`G0 -> G1 -> G2` under
  `rxbvm_jit` on Mac `arm64`) in `1,105.0 s` (`G1`) and `1,102.5 s` (`G2`) with
  byte-exact and ledger-exact `G1 == G2` convergence across all 66 modules
  (`alpha_wall = 1.03`, `alpha_shared = 1.08`, worst module `lltargetflow = 243.2 s`,
  `+1,648` `settp 768` swap handoffs, `+64` `copy -> move` rewrites, aggregate
  module `.rxbin` `18.17 MB -> 11.92 MB`). Wider ~10x native feasibility and
  delivery criteria remain open below.
- **Open — real-module diagnosis (E4):** RPERF-AC08 qualifies only the frozen
  66-module closure. RPERF-AC07 remains open: the last catalogue field-index
  change improved a generated worker against the preceding generated worker,
  not G0 against G1. Retain that catalogue change and its independent controls.
  The inventory register-count candidate is withdrawn because its saving did
  not reproduce in the balanced whole-worker comparison. Ownership snapshot
  reuse remains experimental; its provisional comparison is not promotion
  evidence. The remaining feasibility, generated-code and wider delivery
  criteria retain their existing owners and open status.

### RPERF-VERIFY01 — optimizer oracle tooling

This completed tooling increment built and calibrated
`tools/opt_verify/scale_probe`, `diff_oracle` and `rxas_smt.rexx` using prepared
tools, canonical readers and small independent fixtures. Optimiser repairs and
self-application are governed by E4.

1. `scale_probe`: intra-procedure and inter-procedure shapes, N=64,128,256,512,1024,
   actual pass-entry/primary-loop counts for existing passes. Enforce a hard
   **2-second cutoff per (pass, size) cell** and **15-second whole-tool cap**.
   Stop larger sizes only for the capped pass; keep completed observations and
   mark unrun sizes `STOPPED_AT_CAP`, distinguishing per-cell and total caps. Partial scopes must be labelled partial. Compute alpha only
   from completed comparable adjacent points; a timeout alone is not an exponent
   or a mathematical complexity proof. Meter ticks are visits, not logical fees
   or elapsed time; the constitution's ordinary-time gate is separate.
2. `diff_oracle`: a small representative regression/edge panel under **10 seconds
   total**, no-opt/full-opt execution on the same RXVM, exact stdout/status and
   actual nonempty TRACE comparisons, canonical typed RXAS/IR checks and ordinary/
   metered output/accounting parity. Batch identical validation duties; do not
   weaken them. `--bootstrap` is a non-executed future-work refusal only.
3. `rxas_smt.rexx`: Level B, RXVM executed, external z3/cvc5 via ADDRESS, with a
   **15-second whole-tool cap**. Preserve the admitted integer/control/opaque
   contract, explicit UNKNOWN for unsupported/errors, and concrete SAT witnesses.
   No custom solver, false proof by omitted effects, or assumed-away overflow.
4. Run only tiny calibrations: real nested-loop alpha near 2; a temporary
   optimized-register fault rejected by its named invariant; one valid and one
   invalid three-line RXAS rewrite through Z3. Immediately remove temporary
   faults. Reuse unaffected prior checks; no broader test matrix.
5. Run the fast differential panel and capped scale probe, save the unedited
   scale table to [BASELINE_SCALE.md](BASELINE_SCALE.md), then **STOP**. This artifact is the
   explicitly requested exception to result-retention policy. A capped partial
   baseline is permitted; missing points must remain explicit. No bootstrap is
   a required check or acceptance gate for this increment.

**Done for the consolidated lightweight-tool scope.** The three seeded-fault
calibrations, fast six-case differential panel, ordinary/metered parity and capped
per-pass probe are checked. The unedited [baseline table](BASELINE_SCALE.md)
contains partial results. Real-pass alpha is unresolved where no complete adjacent
pair exists. Expected cap stops are reported, never inferred exponents.
The tooling increment stopped after this delivery. Ordinary sources/images
contain no meter code; generated instrumentation writes only diagnostic-owned
state.

### Preparation and cohort boundaries

Portable preparation and commands remain in the
[experiment guide](experiments/common/README.md),
[optimizer verification guide](tools/opt_verify/README.md) and
[self-build guide](performance/README.md#historical-self-build-preparation).
The checked-in sources, schemas, authored fixtures and link recipes are the
maintained inputs. Generated workers, packets, profiles and overlays belong in
disposable build/scratch storage; old `/private/tmp` paths are not prerequisites
or an archive to restore.

- Reuse qualified native tools and bytecode only after checking their relevant
  inputs and imported-inline attribute layouts. Keep the VM and providers in
  the same semantic cohort.
- The source-pinned liveness/capture and prepared dense-solver arms describe
  their frozen algorithms. Their generators deliberately refuse unreviewed
  current owners. A sparse or otherwise changed owner needs an equivalent
  native arm and fresh matching captures before a new comparative claim.
- The self-build runner derives its inventory from owning package/link recipes.
  The number 66 identifies the qualified frozen E4 closure, not a hard-coded
  current inventory or standing convergence claim.
- The native comparisons and their [standalone ownership smoke](experiments/smoke-ownership.sh)
  are optional research controls. The source compiler has its own
  [implementation and conformance plan](../compilers/PLAN.md).

<a id="selected-increment--native-rxir-end-to-end-poc"></a>

## Existing native RXIR end-to-end PoC

**The first bounded end-to-end path is implemented and locally qualified.**

Existing research C/G frontend → checked LLIR v2 → native RXIR/MLIR → checked
LLIR export → existing RXAS selector → assembly/link → RXVM execution.

The retained research executable is C++ `rxir-opt`. Its development build
links the Homebrew LLVM/MLIR shared libraries. The self-contained RXPA provider
and adapter delivery steps were retired on 10 December.

| Surface | Verified implementation and boundary |
|---|---|
| Import/export | Registered MLIR RXIR dialect; checked LLIR v2 envelope, schema, source/origin data, operation/result identities and CFG preservation. Representation stays native across native passes. |
| Optimisation | MLIR canonicalisation with exact signed-i64 add/subtract/multiply folding and local integer slot forwarding. APInt overflow checks retain a failing operation. Unknown/effect/control anchors end local forwarding. |
| Positive control | `fold-g.crexx`: `6 * 7` becomes constant `42`; the selected RXAS multiplication disappears and execution prints `42`. |
| Arithmetic failure | `overflow-g.crexx`: safe multiplication folds, MAX_INT64 + 1 remains an IADD, and the independent root installs HALT and observes overflow status 4. |
| Conditions | `condition-c.crexx`: byte-identical C IR transport preserves NOVALUE delivery, the saved value, one-shot OFF policy and undefined-name fallback through execution. This is condition preservation, not native C-condition optimisation. |
| Failure/ownership | Maintained controls check no-opt byte identity, malformed/truncated images, unsupported source admission, preservation of existing output on refusal and temporary-publication cleanup. Independent handwritten G and shared signal witnesses remain. |

Add/subtract/multiply are implemented; the maintained positive scalar witness
specifically qualifies multiplication. Do not infer separate subtraction coverage
or general optimisation coverage from it. Other operations remain anchored and
preserved. The current path does not lower a complete Rexx program to LLVM IR,
optimise across C handler edges or implement native AOT/JIT execution.

Use the existing `rxir_poc_e2e` / `check-rxir-poc` control and an explicitly
prepared compiler closure; do not commission a full dependency rebuild merely
to replay the PoC. Separate preparation, frontend/schema work, native
import/optimise/export, RXAS selection, assembly, linking and execution.
The hand-written native C condition counterpart is a separate reference for
this fixture's behaviour, not a complete Rexx runtime or an RXAS emitter.

## Comparative research

The comparisons below contain historical controls and their admission rules.
C implementations provide matched reference costs. Where a step proposed
shipping a kernel or provider, its retirement is recorded against its original
ID. Reuse the independent oracles and the Rexx scaling method.

The review found both excessive work and costly execution mechanisms. Whole-section
VALUE snapshots, repeated root lookup, overbroad proof demand and repeated fact
construction must be distinguished from dispatch, checked access, allocation and
representation cost. A stopped implementation attempt does not establish a
language-wide feasibility limit. Historical measurements belong in conversation;
no fixed interpreter multiplier or complete native speedup has been established.

### Common experiment contract

- Reuse one checked semantic catalogue, canonical fixtures and independent
  handwritten expectations. A native reference is evidence, not the oracle.
- Freeze the same input graph, declared effects, candidate demands and required
  answers. Same-algorithm ports preserve scheduling and lookup choices initially.
  Identify any representation, validation or precision differences explicitly.
- Measure preparation/import, first query, repeated query, transform/export,
  publication and cleanup separately and inclusively. Use ordinary profiling-off
  Release and one concrete VM; reuse valid preparation and run timed arms serially.
- Count actual root probes, graph/edge visits, facet changes, queries, cache hits,
  allocated/copied bytes and invalidations where relevant. Existing logical fees
  are not interchangeable CPU units. Use the passive observer, RXVM counts,
  sampling, source/RXAS inspection and warning tool for attribution; measure their
  overhead separately and keep incomplete scans distinct from clean scans.
- Vary one input dimension at a time: roots, edges, history depth, joins, queries
  or payload bytes. Use a small size ladder and both favorable and adverse order.
  State the algorithmic bound and inspect growth; timings alone do not prove it.
- Compare cold and reused owners. Timer resolution must be adequate; a batched
  kernel must retain observable results and independently reset intended cold
  state. Time spent constructing compiler tools is preparation, not kernel work.
- Require correct values/control/ownership/errors and required positive rewrites.
  Same-algorithm cells compare exact normalized facts; different algorithms may
  differ in precision, which must be disclosed with retained/missed opportunities.
  No valid-output-only shortcut may disguise doing less required work.

### Bounded sequence

| Step | Question, scope and completion |
|---|---|
| **RPERF-STEP01 — execution calibration** | **Done for the bounded kernel control.** Extend the existing matched native/Rexx SSA kernel with a small transfer-chain and join/backedge size ladder. Retain identical queries and independent value/identity/no-repeat-growth checks. Compare dynamic visits as well as retained rows; account for validation and recursive versus explicit-stack differences. Establish kernel-specific execution/representation costs, not a universal VM multiplier. |
| **RPERF-STEP02 — algorithm crossover** | **Projected kernel comparison, small raw-target bridge and tiny liveness crossover checked; wider Rexx construction and scaling open.** Follow STEP02-A/B/C/D below before another implementation. Isolate ownership root census, reference/action/edge construction, closure and output/snapshot. First run the current algorithm in Rexx and a close C control. Then compare full sweeps against a dependency worklist in both languages over identical prepared facts. Preserve the five finite 0/1/2 facets and existing transfer equations, including exposed-root and cross-facet dependencies. Root-index replacement is a separate measured change. If closure is negligible, prioritize construction instead of integrating a fast but irrelevant closure. |
| **RPERF-STEP03 — optional bulk provider** | **Retired from delivery.** The one-shot C/RXPA ownership comparison qualified its measured request and refusal paths. The proposed retained-session kernel was never qualified. |
| **RPERF-STEP04 — useful native/LLVM widening and decision** | **Superseded.** The proposed native/MLIR COPY comparison and widening did not reach delivery. RPERF-AC06 records the pure-Rexx selection. |

The maintained controls and exact duties are in
[experiments/common](experiments/common/README.md). SSA calls the existing
owning solvers; the ownership experiment preserves the five-facet equations
on a frozen numeric projection and excludes source/profile/action decoding.
Independent per-cell/value oracles, query/cache expectations, snapshot
independence and refusal checks are implemented. Counted and ordinary timing
arms are distinct. The native and Rexx SSA solvers have different untouched-
location shortcuts; the additional matched-chain case aligns their demanded
requests without changing either solver.

The comparisons establish two separate opportunities: reducing unchanged
fixed-point transfers and root-key searches, and reducing the execution/
representation cost of equivalent requests. A worklist is not automatically
better when a few sweeps converge. Construction, exposed-root scans, dependency
setup, validation and snapshots retain separate ownership. Before selecting
a Rexx repair, attribute those costs on the selected real consumer; do not infer a
compiler-wide improvement from the synthetic closure.

STEP01 and the source/fixture preparation for STEP02 may proceed independently;
run their timing cells serially. Complete the first decisive comparison before
expanding the matrix. Native production changes, public ISA/ABI changes and
platform expansion retain their existing decision gates. Adrian has selected
RPERF-ISA01 for the measured hot operations; migrate their contracts explicitly
rather than treating implementation-added checks as immutable semantics. Threading is a later measured choice after serial attribution.

Established worklists are algorithm references, not automatic CREXX semantic
models. Start with the finite ownership lattice, whose equations are already
explicit, rather than porting LLVM's entire optimiser. A frozen
graph with finite-height monotone facets permits a bound in terms of state
changes and dependency edges; include graph construction and dynamic dependency
cost before making an overall linearity claim.

### Established controls and interpretation

The implementation details, independent oracles, packet formats and exact
preparation commands belong to [the experiment contracts](experiments/common/README.md),
not another backlog or result archive.

| Control | Established result and remaining limit |
|---|---|
| SSA scalar/batch | The owning native/Rexx solvers agree on required answers. Original history shortcuts differ; `matched-chain` aligns demanded requests/cache counts, not every validation or continuation mechanism. Batch owner checks and packet refusal are qualified. |
| Projected ownership | C/Rexx use the same five finite facets, seeds, transfer equations, sweep/worklist schedules and linear/dense choices at matching options. The worklist removes repeated unchanged transfers on chains; setup can lose on a short-converging graph. |
| Packed/borrowed storage | Generated variants retain the maintained algorithm and event counts. Packed storage helps; lexical attribute borrowing reduces traffic without a material selected elapsed gain. This does not select a general compiler rewrite or new opcode. |
| Direct C/RXPA | The same native packet processor performs admission/import/closure/export. The matched C wrapper includes corresponding capture/publication duties. Rexx caller/oracle and native caller/oracle costs differ; raw and historical standalone C remain separate denominators. |
| Real ownership bridge | Four small authored raw-target shapes agree on complete public results/accounting. Native sweep agrees on captured facets and transfer counts after Rexx construction. Native key import differs from production census; no native target/profile constructor was measured. |
| Current cost evidence | The real bridge spends its time in draft/profile construction and residual/inventory traversal; closure is too small to be a useful acceleration target there. Current VM counts show extensive checked accesses and text-list scans. Counts are not CPU shares; query-phase clocks include verification/formatting. |

Packed Rexx and bulk RXPA do not have identical timed harness duties: packed
snapshot-mutation checks occur per timed owner, while bulk mutation/refusal
controls are outside its timed batch. Both retain complete cell oracles. Their
inclusive ratios demonstrate the current experiment's improvement, not a pure
interpreter multiplier or production compiler speedup. Preserve both historical
boundaries rather than silently relabelling one as a new native baseline.

Existing IR tables are already packed, canonical domain hits indexed, body
inventories flat, contiguous reference/action ranges directly indexed, and module
preparation cached by revision. Repeated `prepare` invocations do not imply full
rebuilds. These are established mechanisms, not proof of a performance floor.
The selected raw draft route also pays authoring/slot work that managed producers
may avoid. Do not generalise that cost to every frontend.

### Focused sequence and decision points

**RPERF-ISA01 — minimal hot instructions and shared identities — focused results retained.**
Adrian approves revising opcode semantics to restore the trusted VM principle:
compiler/user logic owns valid operands and required checks; instructions do the
minimum stated operation. Only genuinely catchable language/instruction conditions
belong in optimisation signal effects. An uncatchable internal panic is not a
resuming-handler edge or permission to havoc ordinary state. This authority
supersedes preserving incidental generic-setter cleanup or redundant bounds checks
in the selected operations. It does not erase explicit resource lifetimes,
required language errors or the independent handwritten-code target.

Start with the observed scalar arithmetic/ICOPY discrepancy, then the measured
existing-child attribute and BGETU8 reads; inspect the same slice's copy/branch
instructions before widening. Keep implementation costs, optimiser preparation and generated execution
separate. Existing historical fixtures are migration inputs, not authority for a
superseded opcode contract. Do not add a proof framework to preserve removed duties.

- **ISA01-1 — integer component semantics: focused checks complete.** Integer add/subtract/
  multiply success writes only I, consistently with ICOPY; other destination
  components and payloads survive. Retain genuine overflow before mutation and
  leave general value setters, allocation, conversions and division unchanged.
  The weakest shared fact for multiplication by one or add/subtract zero is the
  literal integer identity itself. No destination ownership/emptiness fact is
  required. Independent target: one ICOPY, or no operation for a self-copy.
  Update the canonical opcode effects, shared simplification and maintained
  normal/alias/extreme/overflow/lifecycle controls together. Explicit cleanup
  remains the owner of reference/native retirement, including recycled slots.
  The seven native forms, ICOPY's exact I-only/no-flags catalogue effects,
  immediate rules in native and rich consumers, overflow and explicit cleanup
  controls are checked. Native metadata retention and rich cleanup's existing
  partial diagnostic-mapping policy remain distinct; no TRACE implementation
  change is selected by this increment.
- **ISA01-2 — hot existing-child reads: focused checks complete.** Compare the retained
  four-read solver hand candidate against the unchanged packets, full state,
  accounting and C control. Sealed prefix/member arrays and same-visit prepared
  successor arrays establish its existing-child precondition. This is a
  source-specific headroom comparison, not a general array rewrite.
  Select IGETATTR1 forms 665/666 as trusted existing-child I-only reads: caller
  admission owns a positive existing index; remove intrinsic range branches and
  catchable signals, without adding a runtime proof token or changing payload
  retirement. Preserve operand capture, aliases and hidden child/topology
  dependencies. Independent target is one direct getter with no intrinsic
  range branch. Existing checked negative controls use explicit GETATTRS and
  ICHKRNG at their actual entry/retry point, checking the snapshot owner rather
  than a subsequently modified original. Keep growing MINLINKATTR1 unchanged:
  ordinary source array indexing creates missing children and cannot blindly
  become a noncreating read. No general induction solver, global setter change,
  float/string getter migration or new opcode is selected. Reuse native
  attribute/metadata controls and the checked snapshot-retry witness, then
  compare the same ordinary VM/solver with bounds overhead separately from
  eliminated dispatches. The metadata, native attribute controls and maintained
  positive all-group/copies-only and checked snapshot-retry witnesses pass.
  Ordinary Release shows the intended shorter native handler but no established
  material solver gain; the four-read hand candidate remains unapplied because
  fewer dispatches did not provide reliable benefit. No general array rule is
  justified by this result. The selected BGETU8 migration is covered by ISA01-2B;
  broader binary migration is not implicit.
- **ISA01-2B — trusted unsigned-byte read: focused checks complete; local gain, product regression unresolved.**
  Under Adrian's trusted-opcode direction, migrate BGETU8 forms 585/603 together
  to raw existing-byte reads and I-only destination writes. The caller supplies
  a binary value and offset in `0..logical-length-1`; capture the byte and offset
  before writing I, including aliased operands. No intrinsic range branch,
  setter cleanup, allocation or catchable signal remains. Independent target:
  one byte load and one I-component store plus VM decode/dispatch. Other
  destination components survive until explicit lifetime cleanup. The weakest
  fact is the caller's admitted range, not an ownership or whole-VALUE proof.
  Deliberately migrate the directly lowered raw `<at..u8>` read and
  `<compare..u8>` contract to this trusted precondition; their former implicit
  range signal is superseded, not silently preserved by per-read compiler checks.
  Explicit BCHECKRANGE and checked input owners retain their required failures;
  other widths, writes, GETBYTE/BINBYTE sentinel behaviour and packed accesses
  are outside this change. Use the canonical catalogue for both forms and keep
  binary/offset dependencies while removing obsolete signal/retirement effects.
  Migrate the binary-memory negative controls to explicit checked admission.
  The byte-copy widening fixture now uses valid range/alias fallback cases and
  an explicit checked-boundary negative in place of superseded invalid raw reads
  and previous-byte reuse after a signal. Its scalar loop has no added per-read
  check; expected bytes and retained/widened shapes are independently authored.
  Reuse the component/alias/lifecycle harness and native metadata controls;
  inspect emitted source/bytecopy shapes before one unchanged-solver ordinary
  Release comparison against the immediately preceding VM and matched C.
  The native binary/component/lifecycle controls and exact maintained byte-copy
  widening/alias/cross-frame control pass with a current coherent producer.
  Ordinary Release native readback confirms removal of the bounds and cleanup
  guards, but the unchanged solver comparison and its single repeat show a small
  slowdown, not a speed gain. Retain this as the approved contract simplification;
  the separate product comparison does not establish a solver speedup or close
  feasibility. Independent read loops and the controlled same-executable solver
  comparison favor the direct body. Thus additional RXAS or an intrinsically
  slower local byte-read body do not explain the product regression. Collateral
  native code context is the remaining lead; its exact CPU mechanism is open.
  Keep the ineffective four-read hand candidate out. Preparation/check scope is
  the changed VM/catalogue and these directly affected controls only; wider
  product, platform and performance acceptance remain open.
- **ISA01-3 — signal and database simplification: selected integer, attribute
  and unsigned-byte families checked; remaining hot instructions open.** The selected identity has no possible
  overflow and its replacement carries no catchable failure. I-only operations
  no longer acquire generic whole-VALUE/flag may-effects. Distinguish explicit
  catchable failures, selected handler continuations and
  uncatchable runtime panics in the single catalogue and shared rules. Remove
  only effects made obsolete by the selected contract; maintain genuine failure
  ordering and real caller/handler state. No duplicate opcode policy table.
- **ISA01-4 — practical comparison: first VM-only comparison and independent
  code-shape controls checked; generation/target open.** The same frozen solver
  produces identical complete results and accounting, but removing native
  arithmetic retirement guards alone establishes no material elapsed gain.
  Both shared-rule consumers produce the independent ICOPY target and retain
  the existing all-group coalescing hand quality. Freeze source after focused
  contract and independent output-quality checks. Compare old/new ordinary profiling-off
  Release VM on the same prepared solver, then the actual all-group identity
  consumer, against the retained matched C control. Record complete results,
  accounting, opcode counts and elapsed cost in conversation. Separate VM-only
  effects from newly optimised images; a source repair is not self-application
  completion or proof of the 10x target. The frozen self-application attempt
  was superseded by the complete assembler comparison in E4 below. Broader
  initiative/platform QA stays open.

**ISA01 review coverage and slowdown diagnosis.** The complete scoped opcode
census is an inventory, not a completed performance review. Arithmetic/ICOPY,
trusted integer/byte reads and the four-read hand counterfactual have the focused
checks stated above. Calls/returns, ordinary copies/NULL and reference/link
lifecycle have partial mechanism reviews. Remaining comparisons/branches,
conversions, status/context, division/increment and other binary/attribute
operations retain an open performance review; do not mark them complete merely
because their contracts or counts were inspected.

The VM-only slowdown comparison executes the exact same frozen solver image;
compiler-emitted RXAS changes are excluded. Diagnose direct byte-read throughput
separately using matched ordinary VM loops with independently checked results
and an unchanged non-byte-read control. Review collateral native code generation
and actual destination-lifetime duties before attributing the whole-solver change.
Native code addresses/alignment are candidate mechanisms, not an established CPU
cause. The independent ordinary read loops favor the direct read; the unchanged
LOAD control has no stable direction. The checked private same-executable
comparison selects the old checked/retiring or trusted body once at core entry,
keeping all other code addresses fixed across timed arms. It also favors the
direct body, with exact solver state/accounting/output parity. Its extra selector
and common diagnostic layout preclude treating absolute times as production
performance or identifying a particular cache/predictor effect. No
per-instruction timing subtraction, new proof framework or long self-application
replay follows from this diagnostic.

**RPERF-STEP02-E — remove representation-preservation vetoes and reduce the
matched execution gap — open for the pure-Rexx optimiser.** The outcome remains approximately 10x the
comparable C implementation with all optimisation groups and independent
handwritten quality retained. A delegated blocker audit supports that outcome;
it must not replace the measured execution work with an expanding proof project.

- **E1 — current-image reflection checked; blocker dispositions recorded.**
  Native catalogue, quiet/code/parent-frame reflection, normalisation, remapping
  and raw-control checks pass; all-group coalescing retains its independent hand
  quality. Remaining implementation support gaps follow E3. Introspection
  describes the transformed running image. Numeric addresses, opcodes, instruction
  counts and descriptive frame/image information need not match the unoptimised
  image. Remove whole-module CODE/MODULE/UNKNOWN observation vetoes in shared
  normalisation and linked cleanup. Preserve raw executable-target relocation,
  operational parent-frame aliases, actual call/initializer effects and truthful
  metadata. Audit native B, shared Level L and research inliner blockers by their
  actual duty; remove representation-preservation-only rules, retain scoped
  operational obligations and name remaining implementation gaps. Do not require
  signal-receiver provenance merely to prove absence of image inspection.
- **E2 — budget execution: checked with the ordinary compiler and bounded
  domain charging.** The real prepared liveness solver retains identical complete state,
  fees and all-group emitted quality. Exact/strict limits, overflow and lifecycle
  boundaries are checked with current inline metadata. Use numeric internal
  status and an inlined normal debit path with no
  string comparison or helper subcall; preserve public status strings at the
  boundary. Keep exact fees, overflow/dimension checks, strict refusal and cold
  warning/error behavior. The trusted, projected, observer-off domain loop
  uses one arithmetic-safe block window. For D
  domains, B boundary entries and S successors with access counts Cj, its exact
  normal fee is D times F, where pinned F=1 and otherwise
  F=1+B+S+3*sum(Cj). Construct the bound with checked arithmetic during existing
  successor preparation; an unavailable bound falls back to ordered spend.
  Publish each performed debit at its original site, without precharging work.
  Strict shortage keeps the original operation/refusal point. Advisory shortage
  may warn at the block boundary; invalidate cached grant state before the cold
  callback, preserve callback counter changes and stop on terminal owner status.
  No callbacks or early exits occur inside the granted read-only traversal.
  Keep public spend and the owner layout unchanged. Match this protocol in the
  existing C control; distinguish old/new C denominators when reporting savings.
  The independent two-block/two-slot oracle checks facts and exact fees, strict
  refusal, overflow, bytes refusal, advisory scope and callback lifecycle; reuse
  the prepared tuples and all-group handwritten consumer for integration.
- **E3 — useful inlining and scalar rules: saved-call policy, literal bindings
  and direct integer IF lowering checked; shared-rule widening open.** The ordinary native B producer emits the independently
  reviewed inlined budget path without a helper-name exception or diagnostic
  override. The focused scalar-positive, heavy-negative and extra-object-copy
  controls pass. Extend the native B producer's
  observed scalar borrowing/helper shapes and shared Level L arithmetic/copy
  rules. Preserve actual receiver evaluation, mutation, lifetime and failure
  duties without demanding unused facts. The rich all-group postlink path has no
  generic call-inlining pass; name the actual producer/consumer for every change.
  Signal gateway type preservation and unresolved-inner-call support remain
  open. SIGBRV already supplies the concrete runtime_signal type; generic call
  analysis loses actual-to-formal context, and dynamic method selection lacks
  the demanded certificate consumer. The reviewed design projects unchanged
  formal-entry object types, preserves initializer ingress and uses indexed
  immutable RxGraph dispatch for only a demanded type/selector. It must retain
  every actual caller-context dependency, with no class/site cross-product,
  new solver or public schema. Unknown signal kinds alone are not a cloning
  veto; genuine access to the eliminated parent's storage is a scoped duty.
  A retained grandchild's access to its still-retained parent is different.
  The only identified provenance-dependent consumer is the retained research
  inliner, whose service image is unprepared and whose build closure is stopped.
  That issue is no longer a prerequisite for the selected spend self-application:
  the active rich postlink path has no generic inlining pass and E1 removed its
  obsolete image-inspection veto. Do not claim the broader signal capability is
  implemented; it remains open. No old broad preparation follows automatically.
  Any production inlining work needs a Rexx consumer with that operational duty.
  The final call-plus-body profitability decision may trade a removed call for
  fewer than ten added cheap-operation proxy units. Keep existing Pareto wins,
  cleanup-local comparisons and the existing node ceiling. This is a conservative
  cost policy, not a semantic permission or an RXAS instruction count. Apply the
  same saved-call allowance to scalar and object calls; separately retain a call
  when expansion adds unpriced full-VALUE transport or allocation beyond its
  ordinary ABI duties. Use actual passing modes and return ownership, with no
  callee-name exemption or new serialized cost schema. Independent scalar-positive,
  heavy-negative and added-object-copy witnesses qualify this new admission route.
  Check both the runtime-argument and exact-literal sites for the same mutating
  method. A change in capture cost can legitimately change admission. For
  frozen modules, compare native B default and no-opt RXAS with the original
  imports before attributing any call removal to the rich assembler.
  The independent VM/C instruction audit qualifies literal binding at the
  native B inline boundary. An already-normalized, exact-type integer/Boolean
  VALUE actual may become an explicit inline-scope constant when the existing
  formal summary proves read-only, exact shape and no escape/reference/vararg,
  and the shared assembler-form classifier permits substitution. Preserve all
  actual/default evaluation order, presence markers, conversions and receiver
  checks. Omitted/default, written, escaping and unsupported operand forms keep
  ordinary binding. Recheck compiler-generated optional constant bindings
  sequentially in the shared constant owner against the current assembler
  operands: two separately legal substitutions may be illegal together. If a
  later substitution conflicts, retain that literal initializer as an ordinary
  scalar assignment. Preserve mandatory source-constant behavior and reuse the
  existing compiler-added marker and shared form classifier, without a codec
  change. A two-formal ISUB control must retain one register operand.
  No capture/formal register is created for the admitted
  literal; do not invent retirement work for a nonexistent temporary. Reuse
  explicit constant folding and unchanged callable-entry safeguards. Local and
  imported positive controls, signed extremes, conversion/default/escape/ASM
  negatives, joint-form admission and a hand target qualify this shared rule.
  The qualified native B increment lowers an exact typed-integer comparison used directly by IF into
  branch control before register allocation, preserving operand evaluation and
  actual operand cleanup. A compared integer BLOCK_EXPR with exclusively literal
  integer LEAVE_WITH results may branch directly to the IF continuations after
  existing crossed cleanup, signal unwind and block-end cleanup. No result
  temporary is constructed merely to compare that literal. Retain ordinary
  lowering for conversions, nonliteral results and unsupported types; this does
  not migrate loop/Boolean-combinator lowering or add a CFG/proof schema. Use
  the maintained literal/control fixture and real cleanup/evaluation negatives.
  Retained opcode counts and ordinary producer output, not an ideal hand sketch,
  establish progress; post-RXAS removal retains its distinct real-destination
  retirement duties. Local/imported optimized and no-opt fixtures, selected
  signal unwind, complete prepared-solver state/accounting and the all-group
  hand-quality consumer are checked. The matched execution gap remains outside
  the research target; this qualifies producer improvement, not feasibility.
  The maintained loop witness selects a shared literal-forwarding repair:
  after equivalent register forwarding, query the immutable original read's
  existing integer fact rather than suppressing that query because its staged
  carrier changed. Require the existing owned-frame/read/component gates and
  catalogue-admitted immediate form; unknown retains the valid carrier rewrite.
  Preserve genuine overflow and alias/handler duties; arithmetic destination
  semantics now follow ISA01-1 rather than incidental generic-setter retirement.
  Add no solver, pass, catalogue policy or producer rewrite; existing dead cleanup
  retires unused producers. The independent loop and alias-modified controls
  must retain their values and safe immediate operand. The linked-view snapshot
  repair uses only an adjacent executable integer-copy/use pair: preserve the
  quiet complete transport and destination stability, require the existing
  committed normal successor with no independent/cold ingress, and retain every
  source mutation or nonneutral continuation. Borrow the CFG index directly in
  that existing structural query, without starting scalar production. This needs
  neither static value-ID equality nor new lifetime/resource facts. The original
  complete hand-shape assertion and alias-modified negative now pass with all
  groups enabled. Current adjacency is between projected record points, so
  intervening metadata can retain a copy; wider forwarding remains open.
  Existing small hand-arm arithmetic/field changes alone did not establish a
  material saving. Require useful emitted code and measure the resulting worker.
- **E4 — real-module diagnosis and rrxas self-build (active).**
  Use the maintained worker on named real RXAS modules with all six groups.
  Freeze the ordered RXAS, link recipes, metadata policy, worker, VM, providers
  and settings. Give each run a finite overall timeout and module or step cap.

  1. Measure ordinary profiling-off Release phase wall time, keeping
     preparation, rich optimisation, materialisation and physical assembly
     visible. Use separate passive observation and RXVM count or timing runs
     to trace the costly phase to its owning pass and outer loop. Count actual
     visits and repetitions, copies and payload bytes separately from logical
     fees. A cutoff identifies incomplete work.
  2. Use the constitution's size ladder to test the suspected growth.
     `scale_probe` uses synthetic shapes and isolated groups. If those shapes
     miss the real demand, run the bounded
     [`real_meter` procedure](tools/opt_verify/README.md#real_meter)
     on the frozen RXAS in ordinary and metered modes. Give each invocation an
     explicit finite cap and keep all writable diagnostic outputs outside the
     frozen input directory. Verify both rich RXAS checkpoints and the public
     rich result records against the ordinary worker before using the counts.
     Before proposing a repair, use the [impact reporting tools](performance/README.md#optimizer-impact-estimates)
     to rank the opportunities together. Record the ordinary unchanged-run
     spread, attributable time, eligible occurrences or bytes, and any overlap.
     Price removable work with matched, output-checked replay pairs, including
     replacement and setup costs. Show unpriced regions and bounds explicitly.
     Agree one scope under the constitution, then compare the forecast with the
     profiling-off real-module result. The approved tactical comparison retained
     the catalogue field index and withdrew inventory register-count reuse.
     Use the current pass profile and constitution to select the next repair.
     The constitution's exponent gate still applies to scaling repairs. Keep
     research measurements in conversation.
  3. Rebuild affected dependencies and replay the same real all-six input.
     Check the output image, public accounting, defined behaviour and
     independent emitted shape. A valid keep establishes completion. Report
     the matched scale-gate result and the ordinary real-module wall-time
     change separately from useful rewrites. Repeat for the next measured
     blocker or widen to the next useful workload.

  Projected writes use an owner-local index of demanded storage, built on
  first use. Merge static frame/global/borrowed roots with explicit incoming
  bindings and cells. Keep the dense public APIs, foreign-owner fallback and
  conservative unknown-frame result. The write/register ladder includes
  index construction and ordered consumption. Its selected-owner scaling
  and the frozen `lltargetcfg` replay are qualified. The matched all-six
  diagonal at W=R=64 and 128 has ordinary/metered rich RXAS and ledger
  parity and primary visits in the linear band. The earlier W=R=256 cell
  reached its cap, and wider whole-request scaling remains open.

  Ownership inventory constructs its dense private prefix once: argument
  count first, then declared locals in register order. Resolve their ordinals
  directly and retain sparse lookup for borrowed selectors. The fixed-body,
  increasing-local ladder, strict resource limits, ownership facets and
  frozen module replay qualify this repair.

  Cleanup appends owned access domains in increasing root/component order
  within each function. Preserve their names, ordinary named-key equality and
  shared resource limits. The matched admission ladder, handwritten shapes and
  frozen `lltargetcfg` replay qualify this construction.

  Earlier whole-pass Rexx/C captures retain their original domain admission
  and accounting. A current comparison needs matching C admission and sparse
  solve paths, and fresh captures of the exact owners, catalogue, access
  construction, result facts and logical work and bytes.

  Generic liveness groups common, boundary and exact-edge occurrences by
  domain, propagates each newly live input through its incoming edges once
  and packs true block/domain pairs. The bounded diagonal and independent
  write/domain ladders include cold inventory and packing. Independent
  graph and hand targets plus the isolated frozen `lltargetcfg` replay
  qualify the sparse change. Packed lookups use binary search. Genuine dense
  demand can still produce a block/domain product and uses more bytes per
  pair. The prepared C comparison remains a dense-solver calibration on its
  frozen producer and consumer. The combined repairs are in the qualified
  self-build. A matched sparse native comparison remains open.

  COPY forwarding checks the initial consumer prefix and, when a backedge
  reaches the consumer before the producer runs again, the remaining consumer
  block once. Preserve forwarding when each path refreshes the producer.
  The bounded loop-copy regression and the generated packed scanner exercise
  this distinction. A generated worker must pass a tiny physical and all-six
  assembly control before its wider second-generation work begins.

  Classic native `rxas` assembled the G0 seed with its default optimisations.
  On the same Release RXVM, G0 assembled G1 and G1 assembled G2 from the
  same original RXAS using all six rich groups and Level L physical level 0.
  All 66 module images, six packages and three commands matched byte for byte.
  Public ledgers and ordered advisories matched on every module. Both
  generated workers passed the independent handwritten and public controls.
  The fresh checkpoint-off `llirssa` pair showed no generated-worker benefit.
  The generated G1 also removed a private whole-object copy feeding IGETATTR1
  and retained the snapshot required on retry in the maintained controls below.
  For a classic C comparison, use the same original module for the default
  routes and the same frozen rich RXAS for a separate optimisation-off physical
  pair. Both comparisons produced different native and Level L images on
  `llirssa`. For the physical pair, the ordered disassembled RXAS agrees
  after matching disassembler-generated jump-table names and display padding.
  Keep raw byte comparison for generation convergence. Use the same input
  representation and a promptly reaped process for short route timings.

  The [paired generated-code test](langtools/rxas/tests/generated-quality/README.md)
  checks the BR-to-conditional shape from `llir.table.offset` and the INC/BR
  backedge from `llrecords.plan.prepare`. Both source and handwritten variants
  go through rich `all` and physical level 0. Check the final linked code and
  both branch outcomes. The optional manifest feeds the existing Level B
  evidence runner. Measure actual dispatches and ordinary elapsed time separately.
  Frozen `rrxasmachine.stream.fieldoffset` has the same extra branch. The
  Level L physical level-1 route fuses the guard on the matched small witness.
  Qualify that routing choice separately from timing the rich level-0 cohort.

  The projected-flow VALUE-row join in `lltargetflow.state.merge` is
  qualified on the frozen `llirssa` workload. For matching arenas and
  domains, walk both sparse predecessor lists in key order, join descriptors
  in their original admission order and insert right-only rows in one reverse
  merge. Include the temporary columns in the owner's scratch allowance.
  Preserve implicit defaults, masked explicit values, immutable predecessors
  and cross-arena translation. The cold ladder joins alternating explicit
  keys at increasing widths. The maintained `projectedsparsejoin()` test also
  checks one-sided and overlapping values through a real control-flow join.
  The native-built worker preserved the rich text and physical image. The
  generated worker preserved the physical image with checkpointing off and
  passed the independent hand-code controls. Its other 65 generated modules
  were reused from the verified cohort.

  For window SSA, build each local callee's may-effect summary from its
  ordered body records. Stop when the summary reaches unknown. Propagate
  unknown first, then global writes, over reverse local call edges. An
  unresolved callee stays unknown. Check propagation on private and mutating
  callees through an intermediate call. Charge the summary vectors and
  retained edges before publishing facts. Measure the whole window request
  from its shared, validated target/profile/CFG through the consumer, and
  report cold input construction and ordinary full-module time separately.

  Projected foreign resume builds ordered storage lists for the current frame
  and for globals and borrowed registers. Explicit bindings and incoming VALUE
  rows can add storage owned by another frame. Invalidate lifetime and capacity
  across that entire set. Only requested storage and domains need VALUE joins.
  Preserve the dense query for unknown frames and foreign catalogues. The
  `unknownvaluewrite()` regression checks an imported value, its unreachable
  neighbour and the original input.

  The two point solves consume different target revisions. Compare distinct
  slots accessed and changed, checkpoint detachments and rows copied at each
  transfer. Attribute native retirement visits to their procedure and register.
  The late solve exposed a large bucket array retained in the recycled frame
  of `cellarena.joined()`. A later call that borrows references can traverse
  that backing at return without resizing the table. Pure memo hits return
  before the borrow. The arena now grows and zeroes its own buckets, then
  relinks existing rows in insertion order. Check collision chains across
  growth, pure hits and non-resizing misses on the same frame.
  Preserve canonical IDs, resource charges and failure ordering.

  The full-route time target remains open. Fixed-point profiles identified
  three VALUE columns as the largest source of inactive backing visits across
  four measured state registers. The state now owns one host-local packed
  binary of (storage, domain, descriptor ID) rows. Its byte length covers
  exactly the logical rows. Insertions and merges move consecutive rows
  together. VALUE snapshots remain independent. Resource charges still use
  logical row counts. Exact admission, one-unit refusal and fresh retry were
  checked on the sparse-join fixture. The generated worker preserved rich
  RXAS, bytecode and public accounting on frozen all-six `llirssa`.

  A generated-worker experiment removed the `analysis.refstorage()` state
  argument copy on the matched ordinary register path. Address operands
  retained their resolver. On the packed worker, the change reduced inactive
  visits and gave a small elapsed saving in both run orders. Rich RXAS, bytecode,
  public charges, advisories and independent branch/COPY controls matched.
  The canonical source retains the original `refstorage()`. Treat packing
  and copy removal as overlapping savings.

  A temporary RXVM observer sampled search charging from caller setup through
  the post-return decision. All four search-chain helper frames took the clean
  retirement path on frozen packed `llirssa`. A wider census separated other
  flow helpers, window SSA charges and accounting in other modules. It
  excludes inlined debits and caller setup outside the selected call sites.

  **Window SSA register index — locally qualified.** The declared local,
  global and context banks occupy contiguous ordinals per function. Use the
  function base and bank extent for direct access, with an exact sparse key
  for residual references. Preserve the existing comparison's trailing-space
  semantics. Charge the old logical scan distance in batches, preserving
  strict refusal, first advisory, overflow and a retained child graph's first
  failed debit. New fields preserve existing compiled caller offsets.
  The maintained `target-ssa` size argument varies declared registers from
  64 through 1024 at a fixed two target instructions. Compare the same
  prepared owner, component result, pass visits and public ledger in each arm.
  The indexed owner passed the matched scaling gate. Ordinary Release runs
  in both orders on frozen all-six `llirssa` saved elapsed time. Separate
  rich checkpoints, identical RXBIN, exact ledgers, advisories, branch and
  COPY controls qualified the generated owner. The full-route time target is open.

  **RXVM profiling panel — implemented and locally checked.** The
  [user guide](../../../docs/books/crexx_programming_guide/profiling.md)
  and [VM guide](../../../docs/ai-context/RXVM_INTERPRETER.md#selected-bytecode-work-panel)
  define the counters, scope, sample selection and CSV columns. Use the
  complete panel when investigating a new owner:

  - Attribute exclusive dispatches, depth, return shape, logical and actual
    copy/move bytes, argument binding/staging, frame cleanup, growth/reuse and
    VM dispatch-cache activity to procedure and incoming call site. Report
    unresolved staging and unattributed work explicitly. Use invocation
    distributions and bounded tails. Use the existing timing mode for
    procedure self/inclusive time and ordinary Release for elapsed comparisons.
  - Map executed edges to loaded RXBIN. Select a natural loop and count its
    entries, completed traversals, exits and exclusive instructions. Optional
    calibrated sampling holds one outer clock across calls. Count-only
    profiles on both generated workers reconciled with total dispatches and
    frame retirements. Compare matching logical outputs before interpreting.
  - Use `target-flow --profile-state` for independent retained rows, changed
    rows, physical insertion order, unused locals and instruction padding.
    The fixture checks both branch results and publishes the flow owner's
    intern, join, alias-write and replay cache observations.

  **E4 state.putid — retain packed, contiguous VALUE rows.** Inserting
  descending storage IDs shifts exactly `24*N*(N-1)/2` bytes. A packed
  page index with subtree counts preserves sorted ordinals and insertion rank
  on mixed keys and reduces shifted bytes. The Release comparison through
  the largest real state size found higher search/maintenance cost and larger
  VALUE snapshots. Flat rows were faster in both run orders. Most real moves
  start above the first row. On the matched full input, sampled direct calls
  attributed more insertion time to clearing invalidation bits and finding
  the ordered key than to materializing the checkpoint. Measure those paths
  against invalidation density before changing the storage structure.
  Reopen the page proposal if a representative workload crosses a
  measured elapsed-time crossover. Preserve logical shift fees, failure order,
  linear ordered traversal and independent checkpoints in any alternative.

  **E4 cellarena.joined — retain the current miss path on the frozen worker.**
  Memo hits reuse the immutable result. On a miss the generated call to
  `cell.merged` stages the right descriptor by VALUE before constructing a
  new descriptor. The borrow experiment removed that recursive staging copy
  through a reference lasting only until `intern` can grow the arena. It
  preserved canonical IDs, warmed hits, public charges and the existing
  VALUE caller's semantics. Integer return transport is a separate cost.
  A shared wide literal discarded by the merge can make the avoided bytes
  grow with both literal width and miss count. On frozen `llirssa` the
  measured descriptor payloads were small and the ordinary native-built
  full-route comparison yielded no reproducible material elapsed gain.
  The candidate checkpoint matched frozen rich RXAS, RXBIN, public charges
  and advisories. Branch and COPY quality controls passed.
  The measured miss-time exponent reduction fell short of the scaling gate.
  Reopen for a representative wide-descriptor workload, using both width
  and distinct misses as axes. Check the cost of the VALUE entry's extra
  call/return and reference cleanup. The indexed generated worker remains
  the qualified baseline. Attribution of remaining inactive backing visits
  to their retiring frames remains open.

  **Integer-array review.** Inventory owning fields, local grow/reset sites,
  parameters, references and results separately. For a frequent procedure,
  follow emitted COPY, link, return and resize operations into the physical
  register and its child fields. Match the worker, solve revision and time
  window. A register can serve several source variables. Check growth-local
  bucket copies in `lltargetsummary.row.add()` and `llirssair.analysis.intern()`
  on workloads that exercise those owners. Compare direct owner construction
  with packing only where element references, signed range, index zero, array
  growth, copy semantics and charged limits can be preserved. Existing packed
  machine rows and true scalar side indexes serve different access patterns.

  <a id="vm-ref-retire-01"></a>
  **VM-REF-RETIRE-01 — ancestor marking locally qualified.** A second bit
  in the existing frame byte stops repeated marking at a covered ancestor.
  A locally owned reference can mark its own frame alone. The generated
  worker examined fewer ancestors on frozen `llirssa`, with identical backing
  visits, release counts, output and public charges. The focused reference,
  frame reuse and signal-unwind controls passed. Skipping clean backing at
  retirement remains a separate research question.
  For a storage-level flag, always handle the root's own identity and payload.
  Mark physical parents when a descendant acquires an identity or payload.
  Stop propagation at the first marked ancestor on a certified path. Retain
  marks across logical shrink and frame recycling. On aggregate MOVE, update
  the new owner's path even for an already marked child. Cover COPY, backing
  relocation, host writes and untracked ownership with an explicit fallback.
  Keep native finalization separate.

  Compare root-only gating with marked child groups in both flat and nested
  backing. Exercise clean, once-contaminated, sparse, dense and copy-heavy
  cases under the same frame gate. Include physical-owner lookup, growth,
  storage overhead and unmarked scalar traffic. A root stays marked after
  its first reference. This limits root-only savings on the hot state copies.
  Compare indices of marked child groups against scanning every child flag
  on wide flat tables. Check exact reference expiration and retain counts,
  then compare the ordinary Release generated worker on frozen input.

  Keep input, liveness, rebuild and emission visible in the whole-module
  comparison. Compare equivalent classic and Level L rules by counting
  candidates, fact builds, invalidations, revisits and useful edits. Retain a
  case where the stronger analysis earns its cost. A language-overhead
  comparison requires matched work and checked results.

  The shared rrxas optimiser owns VALUE-copy elision for simple producers.
  Use explicit source borrowing as a cost control. Check unchanged producer
  output after inlining and at surviving known calls. Preserve the value
  captured at argument evaluation through its last observable use, including
  mutations through aliases or a resuming handler. For surviving calls, check
  caller setup, callee ingress, flag observations and public entry behaviour
  together. Qualify an independently expected removable copy and a required
  snapshot before claiming a generated-worker saving.

  Keep the generation workload on one frozen source and execution cohort
  while qualifying later repairs independently. Check the emitted instructions,
  branch targets and frames in unchanged procedures when replacing an owner.
  If their code changes on recompilation, time an unedited owner built with
  the same compiler, imports and options as the candidate.
  After a bounded module stops,
  diagnose the last observed phase and continue other independent modules.
  Compare all generated modules, packages and command images before claiming
  full self-build convergence.

  Procedure-name resolution uses the sorted binding index on the validated
  target revision. Preserve strict internal spelling, the distinction between
  imports and local bodies, and the separate authority for export aliases and
  qualified calls. Cold validation owns construction and its charge, including
  on a module with no symbolic calls. Exercise lookup hits and misses together
  as procedure count grows, include index construction in the visit count,
  and retain the handwritten Leaf call and exact/short allowance controls in
  the target-bodyview fixture.

  Reuse a completed G1 module only with the same frozen G0 worker, exact RXAS
  and logical module identity, provider/VM cohort and settings, and a validated
  image and public ledger. Retain the last good image if a later attempt fails.
  A changed input requires regeneration for that module. A changed generating
  worker or execution cohort invalidates its cached outputs. Relink the affected
  packages/commands whenever their inputs or recipes change. A widened G1
  worker must generate G2 again for every module named in that comparison.
  Widen in batches and use a named G2 canary at interim checkpoints, leaving
  earlier G2 matches unverified for the wider worker until its batch or full
  closure is compared. A linked subset with native seed modules can test a
  generated change in context. Full acceptance requires a completely generated
  closure. Compare every G1/G2 module and final linked command byte for byte
  with `cmp` under the same ordered inputs, metadata, settings and runtime
  cohort. Record preparation and build costs separately from generated-worker
  execution.

  Distinguish missing semantics, incorrect analysis, excessive algorithmic
  work and VM execution cost before selecting the repair. Use an equivalent
  same-algorithm native control before attributing language overhead. Reuse
  the preserved incomplete run for diagnosis before another long attempt.
  Source/compiler improvements
  first benefit the native-built G0 worker after an affected rebuild. Level L
  emitted-code rules benefit its generated G1 implementation and therefore G1's
  execution when producing G2. Keep preparation, optimiser execution and generated
  execution separate. Reuse the prepared solver, matching C control and the tiny
  all-group consumer, then retry bounded genuine self-application. No full corpus
  rebuild follows automatically. Report complete facts, meaningful work/access/
  call counts, timings and the remaining native ratio; no kernel result closes
  whole-compiler feasibility. The current bounded self-application also exposes
  unused access-row construction: only allowed selected frames receive domains,
  yet the access builder scans fields and attribute aliases for other frames.
  Gate that heavy body on the existing allowed-frame fact, preserving empty
  access rows, complete coverage/seal validation, metadata and all selected
  duties. No new proof, CFG or owner schema is needed. Match the condition in
  the existing native full-pass control. Keep canonical matched inputs unchanged;
  one padded unselected-body variant must preserve its whole body and the
  existing selected handwritten target, alongside the maintained denied-frame
  witness. The selected/padded/denied-frame controls and fresh current-catalogue
  Rexx/C full-state and accounting comparisons are checked. Keep executable and
  capture catalogues/descriptors in the same semantic cohort; a stale capture
  provider must fail identity admission. Coarse stage markers are diagnostic;
  measure preparation separately from generated execution. Generated-worker
  benefit and the approximately 10x comparable-native target remain open.
  The current selected-body diagnostic exposes another whole-envelope cost:
  the read census initially queues every projected operation, and dead cleanup
  repeats census/CFG/record checks before rejecting unselected frames. The
  linked-provider validity chain amplifies each CFG getter by scanning every
  manifest procedure even when only a few provider bodies are loaded. First
  replace that scan with a sparse successful-load index, preserving root and
  every published provider's source validation, the canonical loading/failed
  state map and strict refusal. Charge each new ready index entry once before
  publication; profile-work diagnostics reuse the same index without counting
  it again. Reuse the existing quiet/frame, failed-provider, refusal and source
  replacement controls. Focused reuse, failed-provider, refusal, stale-root
  and frame-observation checks pass. The unchanged-target replay still stops
  in dead cleanup; removal of the catalogue-wide validity scan does not explain
  its dominant remaining cost. Keep scoped dead traversal and the exact point
  of any demanded proof open. The demonstrated full-prefix dequeue cost now
  selects function-scoped census admission: its existing build method accepts
  an optional borrowed function mask only before first construction. Cleanup
  derives that small mask from allowed frames, including zero-local bodies,
  and invokes build on the persistent receiver. Keep complete read/XOR and
  permanent-root counts over all rows; filter only the initial queue in global
  order and suppress excluded writer wakes with a distinct queued state. Pay
  the mask and membership work explicitly. No new owner fields, stored borrow,
  solver or operation-sized selection map is required. Default unscoped
  construction stays unchanged. Direct zero-domain queue admission, exact/short
  budgets, selected order/wakeups and permanent roots pass in the B/native
  controls. The selected zero-local handwritten target and untouched padded
  body pass with all groups; fresh matched Rexx/C pass and solver captures
  preserve complete state, accounting and final output. The unchanged-target
  diagnostic now completes the first dead traversal, but later liveness remains
  incomplete within its bounded cell. Its selected frame is denied because a
  foreign initializer-bearing call returned all ownership flags before inspecting
  the actual callee. The shared admission repair is checked: VM initializer
  execution enters a separate root activation, so initializer presence alone
  does not expose the suspended caller's registers. Retain conservative resource,
  global/escaped-reference, result and failure duties; derive only caller-frame
  access from the retained actual callee's direct canonical activation flags.
  A named `directparentstorage` query reuses the exact-owner provider/unit/profile
  boundary and its existing budget. Scan only the requested body, including its
  local branch-handler records; cache absence/presence in one appended vector,
  charging growth and actual visits before publication. Missing/stale bodies or
  refusal remain unknown. Do not change generic transitive observation queries,
  add a descendant solver, assume READY, suppress initialization or change capture
  order. A retained ordinary child or procedure handler can address its immediate
  parent's storage, not arbitrary ancestor indices. When composing its ownership
  summary outward, omit only that incoming parent-storage bit; retain the current
  body's direct bit and every actual/global/result/reference effect. Root-call
  and inherited-handler consumers still protect their actual observed frame.
  The independent hand targets preserve once-only global initialization and
  initializer-helper parent access while allowing quiet-call dead cleanup.
  Direct callee parent access retains caller storage; a grandchild observer keeps
  its own parent's layout without freezing the outer frame. Explicitly forwarded
  or escaped references retain their identity/pointee duties. Reuse existing
  initialization failure/cycle and stale-provider controls. Focused ordinary
  quiet/frame/code, initializer order/global state, nested-parent, transitive
  escaped-reference, refusal/retry/cache and source-replacement controls pass.
  Existing observation semantics and required object copies remain intact. This
  qualifies these admission boundaries; the actual generated comparison is open.
  The actual solver attempt reaches counted-window SSA without completing its
  bounded cell. The checked window-discovery repair filters requests before
  optional fact construction using
  the same immutable exact-target and initializer-free gates required by the
  existing window-count consumer. Keep rejected counts unknown and retain the
  existing conservative call-window pinning; do not change calls, startup,
  capture order, aliases or valid eligible requests. Check the cheap counted-call
  shape before materializing operands that this request cannot consume.
  Initializer quiet/frame and eligible exact/unknown-window controls pass,
  including observer/accounting parity and no rejected-window producer. Report
  changed requested endpoints and honest accounting separately from elapsed
  savings. Function-scoped SSA states do not establish function-scoped footprint
  preparation; isolate the existing preparation stages before selecting more
  algorithm changes. A post-timeout retirement sample is not compiler CPU data.
  Any no-consumer bypass must retain passive-observer noninterference and public
  accounting; an empty queue alone is not a proof or generated-worker benefit.
  The original selected spend body remains a cost-diagnosis baseline. The current
  native producer inlines that helper, so optimising the old exported helper
  cannot establish generated improvement for the current worker. The ensuing
  generated comparison must select actually executed current implementation code
  in its full checked module/provider envelope.
  The bounded cold-index increment separates the existing warm `prepare` guard
  from one unchanged cold-construction body. Cold scratch belongs only to the
  helper activation, so repeated prepared queries cannot retire its historical
  VALUE backing. Preserve the first `_prepared = 1` publication, owner/cache
  checks, construction/error/refusal order, exact logical fees and all cold
  region/private-binding/reanchor duties. The weakest fact is this existing
  prepared-state branch; add no semantic proof, layout field or ISA change.
  Do not combine the separate no-procedure-handler demand reduction. Require
  native-B emitted warm code to contain only the prepared guard and cold call,
  with no cold array/COPY locals or reinlined construction body. Reuse the
  independent cold-metadata, invalid-region, refusal and copied-owner controls;
  compare their existing values/regions/fees and selected current self-application
  before claiming a practical improvement. Focused cold-metadata, copied-owner
  and refusal controls pass, and emitted warm code excludes cold scratch. The
  unchanged-input ordinary self-application remains incomplete within its bounded
  cell; no completed generated image or end-to-end timing gain is established.
  The next bounded parent-exposure increment discovers authored procedure-handler
  seeds before building the whole call-observation closure. The already-prepared
  canonical installer inventory and existing handler selector suffice: if every
  installer operand has no procedure handler, the existing exposure closure has
  no seeds and its answer is zero independently of ordinary calls. Noncanonical
  profiles, unknown policy or an unresolved procedure handler retain the existing
  construction route; an unbuilt installer inventory is never absence evidence.
  Preserve exact-owner validation, the in-progress reentrant guard, refusal and
  cache publication; charge actual discovery visits and the admitted zero-vector
  construction. Publish no absence after partial/refused work. Direct parent
  storage, retained-child/rootcall duties, local branch handlers, inherited
  handler propagation and actual/global/reference effects stay separate and
  unchanged. Add no owner fields, solver or native semantic change. Reuse the
  real parent-write/branch-handler controls and check bounded empty-seed queries,
  refusal/retry, warm reuse and stale owners before the same current self-application.
  Focused absence/refusal/retry/cache/stale-owner and noncanonical/unresolved
  handler controls pass, as do the executable parent-write and local-handler
  witnesses with all groups. The emitted early path precedes the old closure.
  Current bounded self-application remains incomplete; generated-worker benefit
  and the overall feasibility target stay open.

**VM-PROC-EXTENT01 — focused repair and first Release comparison checked.**
The prepared solver's borrowing helpers repeatedly install branch-value signal
handlers. Ordinary native samples identify the per-installation scan for the
procedure's end, not delivery of an exceptional event. The observable duty is
unchanged: the target must be within the current procedure in its owning module,
with the existing signal/register checks and failure ordering. Its weakest fact
is immutable loaded bytecode extent, independent of invocation or signal state.
The hand target is the existing owner/start/image guards plus one end comparison;
no catalogue traversal belongs on that repeated normal path.

Compare the status quo's O(P) scan per check with lazy first-use extent caching
and eager extent preparation. Select eager preparation in the existing runtime
procedure-table builder: reuse its lookup storage for one additional O(P log P)
start sort and linear duplicate-start grouping, then restore the required offset
sort. Add one private size_t end per runtime procedure, with no new allocation,
public ABI, ISA or image-format field. Equal starts share the next strictly
greater owned start, capped by the segment end. Imported wrappers copy the
resolved owner's extent; native/unresolved entries retain no bytecode extent.
Owned segments and starts are immutable, so late imports add no new owned
boundary. Lazy caching avoids the extra startup sort but adds mutable first-use
state and possible alias cold scans; a signal-only index duplicates the same
procedure authority used by other checked VM entries. Keep startup cost and
memory explicit rather than claiming eager work is free.

The independent strict-next-start oracle, duplicate-start and foreign-import
signal controls, invalid next-procedure targets and ordinary error recovery pass.
Independent/shared-generation isolation, late binding and teardown controls pass.
The frozen native candidate reduces ordinary profiling-off Release cost on the
unchanged prepared solver while preserving complete state, fees and emitted
output; the native sample confirms that the scan has disappeared. The compiler
and generated worker are unchanged in this comparison. Wider product/platform
performance acceptance, startup-cost attribution and the approximately 10x
research outcome remain open. No universal Rexx execution multiplier follows.
The residual sample contains return/value transport and frame/reference cleanup
as well as common dispatch and inline handlers; its aggregated native PCs do not
establish exclusive opcode CPU shares. Continue E3/E4 on those measured limits.

The blocker audit distinguishes three remaining families. Operational duties
(selected handler effects, live parent/EXPOSE aliases, argument capture, numeric
restoration, reference expiry, raw-target relocation and atomic publication)
remain scoped to the edit. Reference-borrowing getters, wider imported codec
shapes and retained virtual calls are implementation support gaps, not semantic
impossibilities. Node/growth thresholds, recursion limits and profitability are
resource/cost policies, not correctness proofs. Diagnostic TRACE, code-layout
concealment and mere signal possibility must not be reintroduced as such duties.

This refines the existing numbered steps, without closing their open acceptance.
Freeze the current checked implementation as the baseline. Use ordinary Release
`rxbvm`, optimised producers and exact matching metadata/providers/runtime. Reuse
prepared tools/images and enumerate missing dependencies before building.
A replaced owner requires current executable field layouts and current transitive
inline-template exports: an old bundle must not reintroduce that owner's stale
metadata merely because its executable consumers call public methods. A local
research increment does not commission aggregate QA or a broad dependency build.

The selected consumer requires `all`: values, control, layout, dead, copies and
assignment. Preserve the ordinary AST/managed-target producer in the baseline.
The private postlink diagnostic derives orchestration from hash-checked owning
sources; it records broad CPU phases and separate inclusive wall time, with an
optional existing passive observer. If cleanup dominates, a generated private
cleanup image may time profile construction/status, CFG construction/status,
the remaining facts segments and internal rendering. The tiny all-group consumer
places most cleanup cost outside initial fact construction. Attribute the existing
top-level optimisation calls, including their lazy fact demands, before selecting
C0; a faster constructor alone cannot explain that consumer. Private call-site
intervals cover the existing runpasses calls and constructor, without changing
the pass schedule or timing every accessor. The diagnostic preserves source order,
charges and decisions, requests no additional proofs, and exposes attempted versus
completed intervals. Nested totals are not additive. Observer/ticks-off output
and ledger parity, plus the independent hand target, qualify these observations;
this diagnostic changes no product API or optimisation policy.

| Cell | Work and disposition |
|---|---|
| **RPERF-STEP02-A — real consumer first** | **Bounded coalescing anchor checked, including overflow/status negatives.** Run the maintained coalescing path from frozen input through actual cleanup, publication, native assembly/link and execution. Inspect selected RXAS before assembly so a later rewrite cannot hide a missed edit. Reuse `coalescing.expected.rxas`: both ICOPYs disappear, the chosen body uses one local, output is `9` then `7`. Record the enabled optimisation inventory and preserve its existing alias/handler/unknown negatives. Separate preparation, construction, analysis, transforms, export and execution. This is a complete postlink-consumer anchor, not a source-compiler claim. |
| **RPERF-STEP02-B — one material algorithm slice** | Use that consumer's profile to select a dominant optimisation pass with its lazy fact demands, or frozen operand decoding/ordered component-row construction only if its inclusive saving can matter. Compare B0/C0 for the current algorithm and B1/C1 for one revised algorithm/representation, with exact required work and output-quality controls. C0 must exist before claiming the cause of the current gap; comparing only a revised Rexx implementation with C is insufficient. Start with the tiny input; select one genuine medium llirssa procedure with relevant opportunities by cheap candidate discovery, preserving its envelope. Do not manufacture scale by repeating tiny diamonds. |
| **RPERF-STEP03-A — replace work in the consumer** | **Retired with STEP03.** The C/RXPA integration and retained sessions were proposals. The measured Rexx consumer and its handwritten targets remain comparison controls. |
| **RPERF-STEP04-A — useful outcome and stream decision** | **Superseded with STEP04.** RPERF-AC06 resolves the stream decision. The independent emitted quality and representative generated-program benefit checks remain with RPERF-AC05/07. |

For the selected liveness comparison, enter before metadata pinning, component
domain census and discardability preflight. Preserve each actual invocation's raw
records/operand vectors, existing edits/drop state, frames, windows, owner stamps,
budgets and cache warmth. Capture must not call `fields()` or request new semantic
answers. C0 includes current classification, validation, access construction,
readcensus and solving, plus frame/cache mutations and accounting. It must perform
any newly demanded lazy analysis or explicitly refuse that admission; supplied
pre-solved answers cannot replace that work. Compare complete resulting state and
independent live/dead cells, retaining the emitted hand target. Branch analysis and
other common stages stay visible outside this stage's native denominator.

The passive readiness audit qualifies the tiny consumer's three actual entries:
flow is already projected and settled, and liveness demands no callback/action
replay or new flow solve. C0 must still execute the first entry's uncached
discardability scans and the ordinary settle/accounting checks; later entries
retain their actual cache warmth. This admission is specific to this fixture.
A different input that demands an unimplemented lazy route must refuse explicitly,
not receive answers prepared by the Rexx arm. Capture includes raw inputs and
outputs for parity; it is not a timed arm or a replacement implementation.

The raw capture, checked native importer/current-pass control and bounded work
counters are qualified for this tiny consumer. Complete logical state includes
array lengths and cache mutations; source and emitted RXAS determine conditional
evaluation and validation frequency. Counted images remain separate from ordinary
timing images. Packet refusals, independent graph oracles and focused native
memory checks cover this experimental boundary, not a general native compiler.

**B1/C1 demand change checked:** in liveness access construction, request
`bindingdefinition` only for frame-kind-2 pointer-view operands, where its result
is consumed. Scalar-frame handling keeps its existing catalogue-derived facts.
Preserve required binding behavior, all six optimisation groups, the independent
hand target and complete post-state parity. The separate size-one maintained
loop hand target exercises a retained kind-2 binding domain and the LINK/read/
UNLINK path through both implementations. B0/C0 remain frozen comparison controls;
B1/C1 are explicit research variants. The later B3 shared traversal repair is
separate from this demand change.
Select further Rexx work from the remaining measured costs. This bounded demand
change leaves complete feasibility open.

**B2/C2 compact catalogue descriptors — bounded comparison checked.** Generate one
compact typed view from the existing immutable native catalogue owner for the
selected liveness query surface. Keep the shared semantic fingerprint, raw row/
field compatibility, named-getter guards, sentinels and fallback errors. Rexx and
C consume the same generated blob; no runtime cache, new opcode policy or public
ISA is introduced. Preserve B0/C0 and demand-revised B1/C1 controls, all six
optimisation groups, complete state/accounting and the independent coalescing and
retained-binding hand targets. Generated-image/storage growth and preparation
cost are separate from query savings. Keep immutable descriptor input separate
from frozen request snapshots so the existing baseline remains replayable.

Report a cumulative same-fixture comparison in conversation: original, demand-
revised and typed-descriptor pass CPU; Rexx whole-cleanup CPU and complete-consumer
wall time; matching native pass and import/admission/export/check/release costs;
and each matched pass ratio against the approximately 10x target. Do not combine
unrelated historical fixtures or CPU and wall intervals. Use a separate diagnostic
image with a few non-overlapping liveness section clocks plus work/copy counters
and source/RXAS or profiler evidence to explain the residual costs in both
languages. Ordinary timed images contain no inner getter clocks. A slice-native
denominator remains distinct from whole-compiler feasibility.

The selected named-query compatibility, complete coalescing state/accounting,
matched representation counters and retained kind-2 binding control are checked.
Rebuild affected imported-inline callers when changing the catalogue; relinking
its member alone does not replace embedded getter bodies. Descriptor reads use
fixed-width binary instructions without whole-descriptor copies. Shared raw
catalogue compatibility and the existing native admission boundary remain intact;
the retained-view entry with pending flow construction is still outside that
boundary. This is an opt-in research representation, not a default-provider or
whole-compiler feasibility qualification.

**B3/C3 checked entry and trusted traversal — bounded comparison checked.**
Replace repeated projection-owner validation inside read-census and projected
liveness before convergence tuning. Finish lazy preparation and qualify the exact
sealed input tuple once at kernel entry. During the synchronous observer-off
region, those owners, bindings, semantic health and lifetimes cannot change;
only disjoint result/work state is written. This invariant removes per-field and
exit owner revalidation within that region. Callback, transformation, rebinding
and external-reuse boundaries require fresh qualification. Own result completion,
status/resource checks and required arithmetic/bounds duties remain binding.
Combine each domain/kind read through private trusted access without allocating
row objects, copying input vectors, exporting an unchecked public API or adding
a mutable validation lease. Level B exports methods of public classes, so use
module-private kernels with explicitly named, same-source physical field mappings
for scoped RXAS borrowing; keep mappings and helpers coupled and preserve public
method access. Do not infer private visibility from underscore names or introduce
a capability-token framework. Preserve public stale-owner refusal, queue order,
accounting, all six optimisation groups and independent handwritten quality.
Retain checked access on any path lacking the closed-region proof.

Compare the frozen B2/C2 control with the same revised access discipline in Rexx
and C on the existing tiny all-group consumer. Reuse prepared Release inputs;
separate ordinary serial timing from work/profile diagnostics. Check complete
state/accounting, maintained graph lifecycle/bounds negatives and independent
coalescing/retained-binding hand targets. Report pass and whole-consumer saving,
remaining native ratio and causal residual costs in conversation. This qualifies
only this bounded shared repair. Medium scaling remains open. Repeated record-opcode
retrieval and operand-vector prefix rescanning remain separate candidates. Native convenience-validation counts are not matched
Rexx counts, and cached prepare calls are not repeated construction.

The shared traversal repair, private borrowing/RXAS shape, complete physical
attribute maps, graph lifecycle/refusal controls and checked-observer parity are
qualified for this increment. All-group consumer state/accounting and independent
coalescing/retained-binding quality are preserved; matched ordinary comparisons
are complete. The selected pass remains outside the approximately 10x target.
Access construction, metadata/component census and discard preflight are now the
material remaining sections on this fixture. First perform the approved prepared-
solver execution comparison in STEP02-C; then diagnose construction before any
further solver or queue tuning. Source-level borrow setup remains included in
measured costs.
Native phase probes that materially perturb the sub-millisecond pass do not
establish precise shares or deltas. RPERF-AC03 retains the medium scaling check.

**B4/C4 row-local opcode reuse — matched comparison and shared repair checked.**
The same all-group consumer preserves complete Rexx/C pre/post states, public
accounting and the independent coalescing target. Reuse each opcode from its
first checked demand to the end of that immutable census/preflight/access row;
preflight remains lazy. Public getters, first-demand errors, owner/lifetime
boundaries and fees remain binding. The promoted cleanup changes only this reuse;
its binding-demand and catalogue policy are unchanged. Matched research arms
retain their explicit B3 settings. Keep frozen uncached inputs replayable and
refuse a mislabeled baseline or duplicate rewrite. The
[experiment guide](experiments/common/README.md#row-local-opcode-counterfactual)
owns generation, counters, timing boundaries and capture compatibility.

Source-local reuse is not a generic redundant-getter elimination rule. Its
shared-rule opportunity needs receiver/owner stability and a returned-value or
read-location effect summary. Native B also blocks this getter's reference and
dereference AST below the size cutoff. A bounded scalar-return borrowing inline
shape must preserve receiver evaluation, owner errors and cleanup, admit no
escaping view, and demonstrate useful emitted code before promotion. Increasing
a size threshold alone cannot remove that gate.

**Remaining unmatched slice — projected call-state transfer.** The branch diagnostic
separates scan/rewrite, quiet/discard and point/settle windows without adding
nested totals. Its retained integer query returns unknown. A bounded passive
replay positively shows a pending projected run nested under that query, with
reconciled preparation/solve/query accounting. Call-state transfer, including
foreign resume joins, is a concrete remaining cost owner after the selected
matched-execution work in E2/E3. Attribute its capture,
resume, return and repeated-state work on the same consumer, alongside remaining
operand decoding, list copies and first-read access costs; do not stop at the
first finding. Logical work is not an exclusive CPU share. Observer loss limits
completeness/absence claims, but does not invalidate the retained parent/child
run. Query-event storage zero is a reserved header, not the requested register's
mapping. Unrequested scalar content can still support dominated-branch
constraints through storage identity. Preserve those opportunities and later
reuse before any query shortcut. The existing C comparison covers liveness, not
this producer; its next native counterpart must execute the admitted transfer
work rather than import solved answers. Do not repeat the global trace merely
to re-establish this causal chain.

The generated catalogue now reads the selected column by checked 16-bit
row-relative offsets. The generator checks the schema, delimiters and bounds
before publishing. Full-catalogue checks covered values and invalid access.
The frozen all-six `rrxasmachine` comparison verified the whole-worker
saving, output and accounting against the preceding generated worker. Retain
this catalogue change. This tactical comparison is not a native-built G0 versus
generated G1 benefit result and does not close RPERF-AC07.
Doubling row width with fixed-size results
leaves copied bytes per lookup constant. The bounded intra-procedure copies
ladder had identical visits. The nested plain register resolutions in
transfer have a smaller measured cost. Other
cleanup work and VALUE retirement retain open impact estimates.

Fact preparation runs before and after a rewrite into a fresh arena. The
canonical transfer builder consults the catalogue in both requests. Reprice
that work using the indexed worker before proposing cross-revision reuse.
A reusable local transfer description must admit exact operands and schema,
then bind operations, references and edges to the new owner. For
interprocedural facts, also check callees, providers, handlers and the
requested projection. Byte-identical procedure
bodies often have different IDs. A replay priced matching and ID translation on
preloaded data. Full payload reuse still needs a check of materialization,
rebinding, exact charges and first refusal.

Holding the first `registerrefs()` count preserves record visits, the first
refusal, generated output and public accounting. It saved time in the isolated
typed inventory, but a second balanced whole-module comparison did not
reproduce the first block's saving. The count-reuse candidate is withdrawn;
keep the current inventory implementation. Reopen only with evidence that
separates the incremental benefit from whole-worker timing variation on the
selected workload.
The same-profile `rrxasmachine.epoch.buildgraph` experiment published a
completed child ownership fact on its later direct request. An independent
slot kept its original profile and procedure identity. Replaying the historical
receipt passed both real revisions and the tested strict refusal boundaries.
A typed counterexample gives identical public facets with different cold and
warm debits because the donor constructed the parent-observation inventory.
Keep ownership reuse experimental. A production design must account for the
initial state and side effects of every dependency consulted by a reused fact,
bound combined retained storage and fall back before a different first
refusal. Provisional results remain ineligible.
Narrow window SSA preparation dominates the time spent computing call windows.
Eager operand collection for records with no local window has a small measured
ceiling on this module.

Defer a packed work queue for this module. A replay of both solves preserved
rank order, duplicate notifications, forced returns and the first refusal at
a skipped position. Dense initial sweeps and queue setup consumed most of the
gain on sparse final sweeps. For further solver work, measure active capture,
resume and return transfers as live width grows in one procedure. Vary
procedure count separately.

**RPERF-LOOP-LITERAL01 — existing emitted-quality gap.** The size-one kind-2 loop
retains LINK/read/UNLINK and passes the independent runtime oracle. Frozen
pre-repair and promoted cleanup emit identical RXAS/accounting, but both retain
a temporary literal LOAD before IADD and miss the maintained literal-forwarding
hand shape. The cleanup values/forwarding owner must explain the retained
transport and close that structural assertion without changing the independent
target. This remains distinct from the checked row-reuse repair.

**RPERF-STEP02-C — matched prepared-solver execution diagnosis — bounded comparison checked.**
Before changing access construction, measure the reviewed B3/C3 projected-liveness
solver on the same three sealed graph/access tuples from the all-six-group tiny
consumer. This is an execution/representation calibration, not a replacement
for the whole-pass comparison or medium scaling.
Keep the owning solver bodies, scheduling, transfer equations and resource fees
unchanged. The invariant is an immutable qualified input tuple for the complete
synchronous solve; fresh disjoint result/work state is released each iteration.

Reuse the existing snapshot schema to capture the ready boundary and completed
expected state. Native admission/import occurs once outside the solver interval;
report it separately and verify every relevant prepared field. The ordinary
matched batch includes checked entry, fresh result allocation/initialization,
complete solve, equivalent varying scalar result consumption and release. Full
IN/OUT, status, work/byte and input-immutability comparisons belong outside that
interval. Keep exact signed remaining limits and preserve refusal behavior.
Use outer batch clocks only; distinguish first-use observations from the matched
reused-input batch, and disclose receipt/driver costs without guessed subtraction.

Inspect the actual optimized C machine code and generated RXAS, VM handlers,
separate dynamic counts and, where supported, native sampling. Reconcile graph
visits, queue actions, data volumes, allocation/copying and checked-access duties;
counts are not CPU shares. Explain the remaining ratio against the approximately
10x target using measured work and execution mechanisms. Keep all optimisations,
complete public accounting and the independent coalescing/retained-binding hand
expectations. Reuse qualified unchanged controls; this diagnostic increment does
not commission a compiler/VM rebuild, new ISA or product optimisation.

The prepared comparison preserves complete result/input state, public accounting,
all-six-group consumer output and the independent hand shape. The declared source
work units agree with the native port; this tiny control has no requeue
amplification. Its current execution ratio remains outside the research target.
The baseline RXAS exposed repeated budget-helper calls, field loads, generic
string-status comparisons and integer identity arithmetic. E2/E3 remove the
hot budget-helper calls and string-status tests, batch domain charging and
simplify literal/control transport. Field access, reference setup, generic
arrays, remaining scalar transport, call/frame handling and result retirement
remain execution/representation candidates; native C retains ordinary scalar
fields and compiler simplification. These findings do not justify removing
validation or claiming that every remaining cost is unavoidable interpreter work.
Whole-image marginal VM counts include the driver's untimed receipt oracle;
bounded native samples do not supply exclusive Rexx procedure/opcode CPU shares.
Keep this limitation explicit, and use STEP02-D before treating current emitted
code as the best Rexx implementation. The independent instruction audit also
found that module initializers and nested native-to-bytecode run entries
rebuild profiling catalogues and overwrite the same output. Until the owning
profiler is repaired, a private root-run diagnostic suppresses
initializer and child instrumentation before setup. It includes ordinary
bytecode call frames but explicitly omits initializer and nested-run instruction,
call and branch counts. TLS allocation/value counts include nested activity
while the root profile is active; pre-root initialization is excluded. This is
a scoped solver census, not a whole-image report or timing baseline. The
corresponding opcode-timing diagnostic retains the existing clocks and reports
identity/retirement completeness; call/value attribution overhead can bias its
ranking, so ordinary native sampling and same-input Release runs remain decisive.
Preserve runtime execution and normal owner cleanup; do not infer
solver counts from a child callback's overwritten file. Medium scaling, actual upstream algorithm
comparison and complete consumer feasibility remain open.

**RPERF-STEP02-D — apply the improved optimiser to its own code — bounded attempt diagnosed; transformed comparison open.**
All-six-group fixture optimisation and optimisation of the optimiser's own RXAS
are different controls. STEP02-C uses implementation code compiled with the
prepared native B compiler and native RXAS assembler; it does not establish the
best code the improved Level L optimiser can produce for that implementation.
Its residual native ratio is therefore not an irreducible language multiplier.

Keep algorithmic work, emitted-code quality and execution primitives in one
comparison. Before extending a blocked proof framework, compare the same real
prepared solver using current RXAS, an independently reviewed hand target using
existing instructions, and the matched C implementation. Keep the same all-group
consumer, accounting, lifetime/refusal duties and independent assembler-quality
oracles. The hand arm measures code-generation headroom; it is not a production
optimiser or an exemption from operational frame/control contracts. Pure image
inspection follows E1 and describes the transformed image. Change one mechanism
at a time, then codify successful transformations in the shared rules. Only the
remaining measured operations can justify a proposal to the ISA owner. A
residual ratio alone cannot identify a missing opcode. The instruction
contracts themselves are reviewable: candidates may change ICOPY's cleanup
semantics, add a distinct retiring integer-copy variant, or simplify arithmetic
cleanup with explicit lifetime operations where required. Establish what current
cleanup protects and migrate any affected consumers and contracts deliberately;
do not treat current opcode behaviour as immutable or silently change it in a
hand comparison. Existing reference/native-retirement observations remain the
baseline until a concrete semantic change is selected.

Include whole-object VALUE copies whose temporary is used only to read an
attribute. Establish the actual copied payload and size-sensitive cost; COPY
counts alone do not distinguish large snapshots from small handles. Prefer a
shared direct-attribute-read rule when the temporary does not escape and the
original remains unchanged over the relevant interval. Preserve snapshot/value
independence, required owner/bounds checks, aliasing, observable clone/retirement
and getter effects; a raw typed field read is not an arbitrary method call.
Use the same selected consumer where this pattern occurs and a bounded payload
size ladder to distinguish constant access cost from whole-object copying.
Codify a useful repair in the shared rules and teach the warning tool the
remaining candidate shape where its evidence supports that diagnostic.
The maintained linked-child scalar getter already has an aggregate-copy rule.
The direct typed-GET control and narrow rich repair are checked. The current
all-group output now matches the independent direct-source IGETATTR1 target,
retaining the pre-read initialization guard, NULL cleanup, real call, checksum
and cold uninitialized-object error. The bounded parent-size ladder distinguishes
whole-parent copying from a scalar read. Required snapshots survive retry,
implicit-call-window, source-mutation and escaped-backing controls; the existing
coalescing hand target remains intact. Copies-only admission also remains valid.
This is a qualified local rule, not whole-compiler feasibility or arbitrary
getter elision. The rich postlink route calls lltargetcleanup directly and does
not use the physical assembler's aggregate pass. Canonical attribute metadata
and existing structural facts remain shared authorities. Physical integration
remains separate; do not duplicate a proof algorithm or build adapters
speculatively. The terminal placement avoids an extra global fact-rebuild round;
ordinary generated-program and optimizer-process costs remain separate measures.
No large parent snapshot was identified in the selected prepared solver itself.
The first rich repair is restricted to consecutive executable NULL/COPY/integer
GET in one checked source record.blockid(), with literal index, distinct source
and output, and unchanged records. Existing complete frame first/last-use and
slot-privacy/handler facts must prove the temporary private and confined to
this triple. Exclude all finite/unknown implicit-window membership using the
existing window census, recorded independently of scalar/resource pins; earlier
backing exposure remains binding. Normal canonical-control and codeview admission remain binding. Preserve NULL and GET,
including failures/provenance; publish GET object substitution and COPY removal
together in the terminal assignment phase, after late forwarding and before
existing final liveness/dead processing. Keep the values/copies gate outside
refine so copies-only requests remain admitted. Later assignment/layout/render
consume effective rows; do not force another global render/facts round solely
for this projection. A label entering COPY/GET rejects this scope, while a
loop entering the group recaptures. No new CFG walk, global solver or whole-value
emptiness proof is needed. The independent hand target, source-mutation/retry,
implicit-window and existing escape/mutation controls own this narrow scope. Physical aggregate integration and wider typed getters remain open.
The existing rootisolated query additionally requires absent payload duties;
COPY from an unknown argument therefore cannot satisfy it. Keep that query
unchanged for its current consumers. A separate rootprivate query reuses the
same owned/layout/identity/binding facts without asserting payload absence;
the confined-use rule itself discharges copied-content and retirement duties.
The window-membership witness is immutable input inventory, not a new analysis
or a change to existing allocation/census decisions. The implicit-call retention
negative complements the retry case.

ISA01-1 now owns literal multiply-by-one and add/subtract-zero: the selected
arithmetic operations and ICOPY write only I, so those identities require no
retirement-absence proof. Their shared native/rich rules and lifecycle controls
are checked. Division and IOR retain their separate setter contracts; neither
inherits this identity permission. In particular, IOR-zero is not an equivalent
replacement for a component-only multiplication when retirement is observable.
Instruction-count reduction is not a speed claim. Isolate helper calls or field
reloads next only if measured costs warrant it; observation-gate work must not
replace this optimisation-versus-ISA comparison.

The three narrow hand arms now preserve the current all-group consumer output,
complete prepared solver results, accounting and input immutability. The
arithmetic-only arm does not justify adoption; retained fields and clean-copy
changes do not establish a stable material gain. They do not explain the major
matched execution gap or justify a new opcode. These are bounded counterfactual
controls; their arbitrary generalisation remains unqualified. The selected
ISA01 component/lifecycle controls and E2 helper threshold/advisory/fallback
checks are complete within their stated scope. Keep constructor/call/representation costs and the separate
whole-object copy opportunity under investigation.

Preserve that qualified baseline. From the measured hot procedures, select one
representative, independently executable optimisation-tool slice and its required
closure. Estimate the improved rrxas preparation cost on this bounded input,
then compare the original and self-optimised code on the same consumer, with all
optimisation groups, complete facts/accounting and handwritten-quality targets
preserved. Inspect the changed calls, copies, attribute accesses and arithmetic;
measure resulting execution separately from optimisation/preparation cost. A
small real module or admitted procedure closure may establish feasibility for
widening; it does not commission a full tool rebuild or establish whole-tool
self-application speedup. Keep frozen inputs and reusable qualified images so the
comparison can be reversed without another checkout or plan.

The selected generated comparison is the actually executed `llirgraph.live.solve`
from the frozen qualified prepared-solver image. The earlier `live.spend` body is
only a cost-diagnosis baseline: the current producer already inlines that helper.
Edit duty: optimise the solver implementation without changing complete facts,
accepted/refused budget behavior, numeric context, owner fields or fees. The
weakest fact is the existing checked body and exact linked provider cohort; no
synthetic pure helper or analysis-only procedure projection substitutes for that
executable input. Keep the full module/procedure/metadata envelope. The graph-first
relink retains the marked driver main and all providers; its selected body is
identical and its all-group consumer preserves complete results/accounting/output.
Use that qualified ordering in both baseline and candidate, with existing root
replacement checks. The normal checked-entry worker performs self-optimisation;
the solver-capture worker is only its input and measurement consumer. All six
groups remain enabled. The private research driver explicitly admits 4 MiB
`source.bytes` for this full exported graph member; the historical 2 MiB setting
remains available for the earlier diagnosis. Other reader/cleanup limits, wall
protection and validation stay unchanged. The two explicit research bounds are
not product-default changes or permission for automatic limit increases. Report
preparation separately and retain the original frozen comparison package.

Native postlink export must produce legal metadata placement across an imported
declaration followed by a defined procedure. Preserve every class, attribute,
interface, member and clear record at its original instruction address; emit
pre-procedure structural metadata after the defining header when required by the
existing grammar. Repair the exporter with an independent import-plus-class
round-trip control; do not broaden reader admission or discard metadata. This
narrow compatibility repair is implemented with the maintained imported-module
round-trip regression.

The bounded input previously reached a whole-module observation refusal through
unselected `walkaccess` and `signalrelay(.signal)`. Losing the concrete receiver
at `problem.name()` made possible image inspection unknown. E1 supersedes that
layout-freeze policy: no precise receiver proof is required merely to permit
changed physical code representation. Preserve ordinary method effects and
scoped operational frame obligations. The existing raw-address fixture must
verify truthful transformed-image reflection and retained useful results;
raw jump-table relocation remains a distinct control. No transformed-worker
speedup is qualified until the bounded replay actually changes and runs the
implementation. Do not add an observation-only receipt just to make an obsolete
refusal cheaper.

Native export/link preparation precedes the first optimisation attempt. Record
whole-member preparation separately even though only one body is selected. The
initial attempt has a two-minute external wall guard; reaching it calls for cost
diagnosis, not weaker correctness or a wider selection. Independent obligations
include the maintained one-local/no-ICOPY target and output 9/7, complete solver
facts/fees, and the selected helper's genuine failure/threshold behavior. Inspect
arithmetic identities and other changed operations before timing the qualified
candidate. Wider hot-body selection follows measured preparation and benefit.

STEP02-B uses a causal 2x2, prepared in dependency order on the same frozen input:

| | Current algorithm/representation roles | One revised algorithm/representation |
|---|---|---|
| Rexx | B0: current owner | B1: revised Rexx owner |
| C | C0: faithful current-work reference | C1: same revised kernel in C |

C0 preserves traversal/scheduling, repeated decoding/searches, validation frequency,
logical allocation/copy duties and required publication. Predecoded C arrays or
direct struct fields must not silently replace Rexx's repeated decoding or generic
attribute lookup in this baseline. Count record/edge visits, lookups, validations,
materialised rows and copied bytes to check the correspondence. Use normal native
optimisation: C inlining/elimination is part of execution/code-generation efficiency,
not a reason to force identical machine calls. Disclose differences in integer
width, safety/lifecycle representation and any unmatched duties.

B0/C0 estimates the current same-work implementation/runtime gap. B0/B1 and
C0/C1 measure the organizational change in each language; B1/C1 measures the
remaining gap. Different gains reveal interaction between organization and
execution. If storage or batching changes too, call it an algorithm/representation
change. The historical RXPA arm measured inclusive boundary and caller/oracle
costs. For a matched comparison, exact rows, scheduling/index choices,
validation, required outputs and lifecycle must be declared before timing. All
arms retain the same handwritten output-quality targets and useful positive
rewrites. Equal final values alone do not prove equal work or equal code quality.

A whole-pass or feasibility reference must cover the dominant admitted pass and
its demanded work, not merely a convenient subloop after costly Rexx classification
or lazy analysis. STEP02-C deliberately isolates an already reviewed solver to
calibrate execution costs; its ratio cannot be relabelled as whole-pass feasibility. If the proposed mechanical
slice is not material in the consumer, select the substantial path rather than
claiming that the original language-versus-algorithm question is answered. Share
catalogue-derived semantics and explicitly refuse unimplemented features in the
bounded C reference; this does not require a full native compiler.

The boundary begins **before** the repeated rich construction. For revised B1/C1
operand decoding, read the same frozen variable-length vectors in one pass and preserve
IDs, order, text/bank/slot fields and bounds/error duties. For row materialisation,
B1/C1 use the existing canonical owner to emit compact ordered directives before `event()`
and action factories; a shared materialiser expands masks and appends consumed
rows. Keep catalogue-derived descriptors/generated recipes as the semantic owner,
not a second native per-opcode policy table. Choose one slice from evidence.
Do not serialize already-built action objects and count the native processing of
that packet as avoided construction. Do not recreate every rich B object after
native return. Untouched canonical policy, draft/freeze and other residual costs
stay visible and common in the integrated comparison.

The direct C denominator covers the selected matched slice only. It does not
become a whole-native-profile or whole-compiler baseline by addition of unported
Rexx stages. A complete native counterpart, if later needed, is a separately
bounded semantic scope. Keep full independent oracle checks and negative/lifetime
controls; distinguish their harness cost from required production validation.
Retain the inclusive full-control metric as well as any separately measured
required-work interval. Do not infer a cheaper interval by subtracting noisy
clocks or silently dropping verification.

**Decision rules:** stop a cell on wrong output, lost useful rewrites, unsupported
admission or a materially different producer route. Repair the duty/baseline
before more tuning. For the fixed proposed boundary, use non-overlapping costs
from the same workload, lifecycle, units and clock basis: total T, replaced work H,
replacement kernel K and incremental boundary overhead P. The model is T-H+K+P;
T-H+P is its optimistic zero-kernel-cost lower bound on elapsed time. Do not
subtract diagnostic CPU ticks from ordinary wall T. Reject a boundary that cannot
materially move the whole consumer; where a genuinely same-duty native total C
exists, compare that bound with approximately 10*C. A slice-only C time cannot
supply C for the whole consumer. Keep a stage-coverage account: paired native/Rexx
costs, matched work and the unexplained remainder. Do not claim the whole
language-versus-algorithm question answered while a dominant stage is unmatched.
If an admitted candidate remains above the target,
explain the remaining dominant work or retain a negative result; do not expand
into an open-ended queue of smaller microbenchmarks. Optional effort limits must
preserve valid output and report actual edits/benefit, not assert a percentage of
all possible optimisation. Keep required validation/errors binding.

**RPERF-MKREF-FAILURE01 — open precision review.** The shared failure catalogue's
unknown MKREF contract expands into may-write actions for every explicit operand
and component. The ownership projection therefore assigns payload/COPY-write
facets to the referenced input as well as the destination. This is current
failure-path conservatism, not an ordinary semantic payload-creation duty. Keep
it in matched algorithm controls, separate from the handwritten identity duty.
The shared catalogue/transfer owner must check published failure phases and VM
effects before narrowing it, preserving relevant failure/handler controls. This
is an algorithm/modelling candidate, not a measured repair or runtime-defect claim.

### Feasibility target and acceleration choices

Approximately 10× comparable native C cost is the interim ceiling for pure
Rexx. The historical RXPA reverse256/reverse4096 controls met that ratio for
their matched bulk requests. The short feedback control and packed Rexx missed
it. These bounded results leave whole-tool feasibility unverified.

For the Rexx implementation, prioritise measured repeated analysis, decoding,
validation and copies. Preserve row bounds, genuine failures and the required
optimisation opportunities. Where efficient Rexx still pays disproportionate
execution cost, use the existing `rxvm` or `rxforge` performance process.
Changes to public instructions retain their ISA decision gate. The compact
representations and lazy analyses explored in the comparisons may inform the
Rexx implementation.

### Modular boundary and retention

The historical C/RXPA experiment exchanged a frozen numeric projection of
CFG, effect and ownership facts with owner, revision and schema identity.
The one-shot provider checked input, computed closure and exported an owned
result. The provider interface was private. Retained native sessions and
cross-edit invalidation were proposals. RPERF-AC04 records the retirement
of provider delivery. Mandatory validation, continuations, VALUE independence and last-good output
on refusal remain duties of the corresponding Rexx owners.

### Research acceptance

| Criterion | Observable condition / state |
|---|---|
| **RPERF-AC01 — matched duties** | Maintained common inputs, independent outputs/facts and explicit capability/precision differences. **Array/packed/borrowed, scalar/batch and one-shot ownership controls plus tiny current/revised liveness state and work parity checked; wider real-consumer duties open.** |
| **RPERF-AC02 — causal costs** | Account for major elapsed costs with operation/volume evidence; distinguish execution, representation, algorithm and boundary effects. **Kernel, small raw-target, tiny liveness current/revised and prepared-solver work/code-generation comparisons checked; other major stages, exclusive opcode CPU attribution, wider production attribution open. Retained sessions were never measured.** |
| **RPERF-AC03 — scaling and algorithm choice** | Same-algorithm Rexx/native and same-language old/new comparisons, with size/order sensitivity and checked bounds. **Bounded SSA/ownership ladders and tiny liveness demand crossover checked; medium scaling, wider crossover and retained opportunity coverage open.** |
| **RPERF-AC04 — modular viability** | **Retired from delivery.** The one-shot C/RXPA boundary and refusal checks were demonstrated. Retained lifetime and integrated C kernels were never qualified. |
| **RPERF-AC05 — practical benefit** | Tiny executable and one medium admitted consumer; inclusive compilation cost and generated-code quality/runtime justify the selected capability. **Open.** |
| **RPERF-AC06 — stream decision** | **Closed by Adrian’s 10 December 2026 decision.** Deliver pure-Rexx passes. Keep C and LLVM/MLIR/RXIR comparisons as research controls. The measured feasibility and product delivery criteria remain open. |
| **RPERF-AC07 — rrxas self-build and generated-worker benefit** | The current rrxas module closure is processed by rrxas with all six groups, links to a usable generated worker and passes the selected independent correctness/accounting/code-quality controls. Compare baseline and genuinely generated workers on the same frozen representative input with matching VM/providers/settings; report complete preparation/build cost separately from execution benefit. A neutral or negative comparison does not close the generated-worker benefit objective. No timeout, selected-procedure success or microbenchmark substitutes for closure completion. Existing feasibility and wider delivery criteria remain binding. **Closure and controls checked on the frozen E4 cohort. Open for generated-worker benefit against G0 on the representative job; later tactical generated-worker improvements do not close it.** |
| **RPERF-AC08 — exact self-build convergence** | Under the constitution, Stage1/native-built G0 processes the frozen module RXAS to Stage2/G1; Stage2 processes the identical inputs to Stage3/G2. Preserve all six groups, identical ordered closure, metadata, settings, VM and providers. Every generated module and the final linked worker must compare byte-for-byte (`Stage2.rxbin == Stage3.rxbin`) without post-hoc normalization or native optimizer substitution. Retain independent semantic/accounting/handwritten-quality controls. Reader L1/L2 RXAS agreement is separate evidence. **Qualified only on the frozen 66-module E4 closure, including all six linked packages and three commands; current or widened cohorts remain unverified.** |

### Research stream organization

Use the existing branch and checkout. Folders are created with their
first implemented experiment; do not create empty scaffolding or move shared
libraries merely to make streams symmetrical.

| Location | Owner and disposition |
|---|---|
| `toolchain/experiments/common/` | Common experiment inputs, request schemas and independent expectations; reference existing canonical fixtures whenever possible. |
| `toolchain/experiments/rexx/` | Rexx experiment drivers and alternate algorithms; existing production owners remain in `lib/rxfnsl/` and `langtools/`. |
| `toolchain/experiments/native/` | Matched C controls, shared ownership core and the private optional non-LLVM RXPA packet provider. |
| `rxir/` | Retained LLVM/MLIR prototype and its native/driver/tests research controls. |
| `compilers/` | Existing source frontends and independently owned language scope. |

Use separate opt-in preparation targets/import closures, one common comparison
runner and per-stream capability descriptions. Retain the comparison sources, fixtures and their original admission
boundaries as opt-in research inputs. A production build must work with those
inputs absent.

Algorithm references: [MLIR dataflow](https://mlir.llvm.org/docs/Tutorials/DataFlowAnalysis/),
[analysis preservation](https://mlir.llvm.org/docs/PassManagement/#analysis-management),
[MemorySSA](https://llvm.org/docs/MemorySSA.html) and
[bounded canonicalisation](https://mlir.llvm.org/docs/Canonicalization/) and
[LLVM container choices](https://llvm.org/docs/ProgrammersManual.html#picking-the-right-data-structure-for-a-task).

## Provider delivery and widening

**RXIR-STEP06** proposed a self-contained static LLVM/MLIR RXPA provider, followed
by the main-compiler adapter (RXIR-STEP03) and RXAS import (RXIR-STEP04).
Adrian retired all three delivery steps on 10 December. The shared-library
prototype remains a local comparison control. Release 1 production packages
depend on the pure-Rexx passes and their ordinary runtime.

## Acceptance

These IDs describe the native research path. Completed entries qualify the
stated inputs. Retired entries carry no Release 1 delivery duty.

| Criterion | Observable acceptance and current state |
|---|---|
| **RXIR-AC01 — complete first path** | Source-to-native-transform-to-RXAS execution with independent expected results and explicit boundary refusal. **Done for the first local scalar path.** |
| **RXIR-AC02 — effects and conditions** | Preserve handler-visible state, continuations and retained failure while performing useful safe work. **Bounded overflow and C transport controls pass; wider native C-condition and cross-handler optimisation were unqualified when the delivery path retired.** |
| **RXIR-AC03 — cost and code evidence** | Inspect output against handwritten targets; separate all preparation/pipeline stages and instrumentation overhead. **First local PoC qualified; representative throughput and wider native optimisation remain unverified research questions.** |
| **RXIR-AC04 — successive adapters** | **Retired from delivery.** The proposed main-compiler adapter and general RXAS import would have fed native passes. |
| **RXIR-AC05 — housekeeping** | Keep one current plan, owning contracts and independent controls; remove superseded proposals and diagnostic archives. **Consolidation complete for the retained research controls.** |
| **RXIR-AC06 — self-contained provider** | **Retired from delivery.** The static LLVM/MLIR RXPA package, capability and lifecycle checks were proposed. The local prototype used shared development libraries. |
| **RXIR-AC07 — diagnostic bridge** | Explain the selected C bridge's major source/metadata/selection costs with complete scoped evidence and honest native-work comparisons. **Completed for the bounded control; no general compiler-performance claim.** |
| **RXIR-AC08 — VALUE-slice contract** | Preserve owned slices, validation and capture duties after removal of whole-section snapshots. **Existing bounded repair qualified; enduring contract remains in the owning guides.** |

## Steps

| Step | Dependencies and state |
|---|---|
| **RXIR-STEP01 — native boundary** | Research source path and useful native rewrite; AC01/03. **Done for the first local path.** |
| **RXIR-STEP02 — early effects** | Independent overflow and condition controls; AC02/03 after STEP01. **Done for the bounded research controls. Further native widening is outside delivery.** |
| **RXIR-STEP07 — diagnostic bridge** | Bounded C bridge explanation; AC07. **Done.** |
| **RXIR-STEP08 — VALUE-slice repair** | Independent capture/validation controls; AC08 after STEP07. **Done.** |
| **RXIR-STEP06 — native provider** | **Retired.** Static RXPA provider integration and packaging served RXIR-AC06. |
| **RXIR-STEP03 — main compiler** | **Retired.** The optional adapter depended on native provider delivery under RXIR-AC04. |
| **RXIR-STEP04 — RXAS input** | **Retired.** General native RXAS import depended on RXIR-STEP03 under RXIR-AC04. |
| **RXIR-STEP05 — consolidation** | Current authority, contracts and controls; AC05. **Consolidation complete for the retained research controls.** |

## Retained contracts

Code and independent fixtures remain; their component contracts are not replaced
by this plan. Genuine validation, arithmetic/format failure, explicit strict API
limits, owner/revision checks and atomic publication remain binding. Ordinary
tool policy thresholds retain their documented warning behavior.

- The [production IR design](../../../langtools/doc/ir-design.md) covers schema,
  checked owners, construction, transformations and saved forms.
- The [retained research IR design](langtools/doc/ir-design.md) covers persistent
  SSA, proof observation, inlining and the native RXIR boundary.
- The [production RXAS design](../../../langtools/doc/rxas-design.md) covers
  instruction records, canonical instruction views and register assignment.
- The [retained research RXAS design](langtools/doc/rxas-design.md) covers
  VALUE/LIVE, invocation, typed effects, component identity, metadata and
  descriptive diagnostic mappings.
- [Inlining contracts](../../../compiler/docs/inlining_design.md): independent
  source/hand-target duties, prepared expansion and explicit capability limits.
- [Five exit duties](doc/inlining.md#five-exit-duties) and
  [retained target acceptance](doc/inlining.md#complete-profile-tgt-acceptance--retained-ids):
  shared expansion obligations and open nonperformance capability checks.
- [VM contracts](../../../docs/ai-context/RXVM_INTERPRETER.md),
  [assembler](../../../docs/ai-context/RXAS_ASSEMBLER.md) and
  [linker](../../../docs/ai-context/RXLINK_LINKER.md): execution, format,
  ownership, publication and delivery boundaries.
- [Language research plan](../PLAN.md) and [C compiler plan](../compilers/PLAN.md):
  their existing language, consumer, platform and delivery acceptance.

No local native result closes wider compiler, platform, release or actual
sanitizer obligations. Report measurements in conversation; keep maintained
controls/build inputs and delete temporary reports, traces and overlays.

## Stopped approach

The former interpreted-assembler tuning programme was stopped in its
then-current form. On 10 December 2026 Adrian selected the pure-Rexx
optimising assembler for Release 1. Its [active plan](#active-strategy)
uses the frozen self-build results and the scaling constitution to guide
further work. The subsequent native accelerator and static LLVM/MLIR
provider proposals are retired from delivery.
