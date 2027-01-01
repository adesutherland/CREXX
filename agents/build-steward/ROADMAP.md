# Steward roadmap

## Current work

### RXBIN 009 publication

Qualify the combined UOR64 and RXBIN 009 change under
[the VM plan](../../interpreter/ROADMAP.md) sections 11 and 12. Check the
cold bootstrap and compare two successive generations. Refresh the affected
manual package versions together, verify both Windows source builds, the
hosted SDKs and the macOS and Linux memory checks. Keep the
[distribution proposal](../../docs/planning/release-1/distribution-layout.md)
separate from the current installation contract.

### Shared Level B and G compiler core

`agy-compilers` owns implementation. The Build Steward owns architectural
review and independent final QA under the [compiler plan](../../research/level-l/compilers/PLAN.md)
(`LLCOMP-R1`, `CC-STEP-03` through `CC-STEP-09`) and the
[shared compiler boundary](../../docs/ROADMAP.md#compiler-profiles-and-low-latency-compilation--comp-pipe-01)
(`CP-AC-02`).

- Review the plan before product edits. Trace shared rules through both
  compilers and direct G execution. Review each replacement and the first
  representative RXAS while the change is still small.
- At handoff, independently check values, diagnostics and cleanup against the
  language contracts, even when the compilers agree. Compare the
  [generation inventory](../../research/level-l/compilers/tests/levelb/generation_sources.crexx)
  with the actual shared inputs before accepting a byte-for-byte match.
  Verify B/L can bootstrap without G and exercise a packaged G consumer of B
  declarations. Check the direct interpreter's own package separately from
  the [compiler packages](../../langtools/tests/check_package_closures.cmake).
  Report outstanding gates separately.

### Build documentation

Check build instructions against the current [workflows](../../.github/workflows)
and [package versions](../../.github/versions). Update instructions that
still assume retired workflows or automatic snapshot publication.

## Previous work

| Step | Status | Outcome |
| --- | --- | --- |
| 1. Establish the steward | Done | The production Hub card identifies CREXX Build Steward, the durable inbox is bound to its chat, and this directory provides continuity. |
| 2. Qualify and publish the RXVM integration on `develop` | Done | Reconcile the [RXAS 1.0 / RXBIN 008 series](../../interpreter/ROADMAP.md) with upstream. Verify ordinary regression coverage and the macOS/Linux component-memory panel. Verify the hosted build, including Windows MSVC LLVM and Forge, documentation, CodeQL and the rolling development snapshot for the published revision. |
| 3. Qualify the [four-stage build](../../docs/planning/overnight-qa-repair-2026-10-14.md#23-december-2026--four-stage-build-and-delivery) | Done | Apply P1–P7 on develop, preserve the live snapshot and verify the exact revision on hosted jobs. |
| 4. Refresh both Mac snapshots and promote develop | Paused | Apply P8–P9. Verify the Apple Events provider on both architectures and follow the [protected promotion process](NOTES.md#promote-develop-to-master). Changes to protection require separate authority. |

For work with an existing delivery plan, link the assignment to its numbered
step and keep acceptance criteria in that plan.

The [sanitizer worklist](../../docs/SANITIZER-WORKLIST.md#san-qa-030--rxforge-native-standard-library-lacks-asan-instrumentation)
records the Forge repair and its qualification for step 2.
