# Level L LLVM/RXIR strategy and delivery

## Active strategy

The active work is LLVM/RXIR and an optional RXPA provider containing statically
linked LLVM/MLIR libraries. The provider supplies native optimisation and may
supply capabilities that require it. Users must not need an LLVM installation.
Existing basic capabilities remain available without the provider; complete
feature or performance parity between backends is not required.

Use one semantic catalogue and shared RXIR contracts. Keep upstream C++ APIs
private behind a versioned CREXX C/RXPA interface, opaque owners and bulk
operations. Advertise admitted capabilities and report an explicitly requested
unavailable capability. Automatic selection must not silently substitute an
impractical backend. Preserve mandatory validation, checked arithmetic, runtime
ownership, source provenance, condition continuations and atomic publication.
The VM owns signal delivery and unwind; ordinary optimisation does not require
an exhaustive solver for every possible signal origin or destination.

This is the authoritative implementation and delivery plan. The
[native component guide](../rxir/README.md) owns build and control instructions.
The [compiler plan](../compilers/PLAN.md) retains the separate C research scope,
known language limits and wider delivery criteria.

## Selected increment — native RXIR end-to-end PoC

**The first bounded end-to-end path is implemented and locally qualified.**

Existing research C/G frontend → checked LLIR v2 → native RXIR/MLIR → checked
LLIR export → existing RXAS selector → assembly/link → RXVM execution.

The current native component is the C++ `rxir-opt` executable. Its development
build links the Homebrew LLVM/MLIR shared libraries. It is the working prototype;
the self-contained RXPA provider is the next delivery step.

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

## Provider delivery and widening

The immediate implementation step is **RXIR-STEP06**: package the working native
owner behind the versioned RXPA boundary with a pinned, minimal static LLVM/MLIR
closure. Capability discovery, opaque-owner lifetime, independent owned outputs,
refusal and cleanup are binding. Qualify execution without external LLVM/MLIR
libraries and inspect the package for development-machine dependency paths.
Keep provider imports out of baseline images and load the adapter when selected.

License/NOTICE inventory belongs to the provider's exact included dependency
closure. Ship LLVM/MLIR Apache-2.0 WITH LLVM-exception and applicable third-party
notices with the provider or any embedding executable. The independent core
retains its MIT license. The current shared-library development build is not
self-contained delivery proof.

After this delivery step, widen the same owner in the agreed order:

1. Continue the research-compiler path in bounded, independently checked slices,
   including actual useful work around conditions.
2. Add the optional main-compiler RXIR adapter with its existing optional
   optimisations disabled, retaining mandatory lowering and validation.
3. Add RXAS import into RXIR, preserving its storage, alias, call and runtime
   contracts; measure inclusive optimisation on representative workloads.

Use the existing branch and opt-in targets. Existing default products remain
controls. Native machine-code/JIT backends, mixed-execution ABI and new
language/ISA/platform decisions require their separate owning decisions.

## Acceptance

These IDs retain their meaning; local qualification is not broad delivery proof.

| Criterion | Observable acceptance and current state |
|---|---|
| **RXIR-AC01 — complete first path** | Source-to-native-transform-to-RXAS execution with independent expected results and explicit boundary refusal. **Done for the first local scalar path.** |
| **RXIR-AC02 — effects and conditions** | Preserve handler-visible state, continuations and retained failure while performing useful safe work. **Bounded overflow and C transport controls pass; C-condition and cross-handler optimisation remain open.** |
| **RXIR-AC03 — cost and code evidence** | Inspect output against handwritten targets; separate all preparation/pipeline stages and instrumentation overhead. **First local PoC qualified; representative throughput and wider native optimisation remain open.** |
| **RXIR-AC04 — successive adapters** | Main-compiler adapter precedes RXAS import; reuse the same native owner and semantic contracts. **Open.** |
| **RXIR-AC05 — housekeeping** | Keep one current plan, owning contracts and independent controls; remove superseded proposals and diagnostic archives. **Current consolidation complete; update with later widening.** |
| **RXIR-AC06 — self-contained provider** | Optional statically bundled RXPA provider, versioned capabilities, owned bulk services, cleanup/refusal, baseline operation without LLVM, execution without external toolchain installation and included-license proof. **Open; next delivery milestone.** |
| **RXIR-AC07 — diagnostic bridge** | Explain the selected C bridge's major source/metadata/selection costs with complete scoped evidence and honest native-work comparisons. **Completed for the bounded control; no general compiler-performance claim.** |
| **RXIR-AC08 — VALUE-slice contract** | Preserve owned slices, validation and capture duties after removal of whole-section snapshots. **Existing bounded repair qualified; enduring contract remains in the owning guides.** |

## Steps

| Step | Dependencies and state |
|---|---|
| **RXIR-STEP01 — native boundary** | Research source path and useful native rewrite; AC01/03. **Done for the first local path.** |
| **RXIR-STEP02 — early effects** | Independent overflow and condition controls; AC02/03 after STEP01. **Done for bounded controls; widening open.** |
| **RXIR-STEP07 — diagnostic bridge** | Bounded C bridge explanation; AC07. **Done.** |
| **RXIR-STEP08 — VALUE-slice repair** | Independent capture/validation controls; AC08 after STEP07. **Done.** |
| **RXIR-STEP06 — native provider** | Versioned RXPA integration and static dependency/package qualification; AC06 after STEP01/02. **Open; immediate next step.** |
| **RXIR-STEP03 — main compiler** | Bounded adapter with optional compiler optimisation off; AC04 after provider delivery. **Open.** |
| **RXIR-STEP04 — RXAS input** | Existing workloads enter the same native owner; AC04 after STEP03. **Open.** |
| **RXIR-STEP05 — consolidation** | Current authority, contracts and controls; AC05. **Current cleanup done; maintain during widening.** |

## Retained contracts

Code and independent fixtures remain; their component contracts are not replaced
by this plan. Genuine validation, arithmetic/format failure, explicit strict API
limits, owner/revision checks and atomic publication remain binding. Ordinary
tool policy thresholds retain their documented warning behavior.

- [IR design](../../../langtools/doc/ir-design.md): schema, checked owners,
  construction, transformations, native RXIR boundary and saved forms.
- [RXAS design](../../../langtools/doc/rxas-design.md): VALUE/LIVE, invocation,
  typed effects, component identity, metadata and descriptive diagnostic mappings.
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

The interpreted-assembler performance programme was stopped because it was
found to be infeasible.
