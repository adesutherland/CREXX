# Steward roadmap

| Step | Status | Outcome |
| --- | --- | --- |
| 1. Establish the steward | Done | The production Hub card identifies CREXX Build Steward, the durable inbox is bound to its chat, and this directory provides continuity. |
| 2. Qualify and publish the RXVM integration on `develop` | Done | Reconcile the [RXAS 1.0 / RXBIN 008 series](../../interpreter/ROADMAP.md) with upstream. Verify ordinary regression coverage and the macOS/Linux component-memory panel. Verify the hosted build, including Windows MSVC LLVM and Forge, documentation, CodeQL and the rolling development snapshot for the published revision. |
| 3. Implement and qualify the [self-hosted QA transition](../../docs/planning/overnight-qa-repair-2026-10-14.md#18-december-2026--qa-for-the-self-hosted-transition) | In progress | QA-01 through QA-10 cover reproducibility, native memory, language and product checks, package reuse and hosted delivery. |

For work with an existing delivery plan, link the assignment to its numbered
step and keep acceptance criteria in that plan.

The [sanitizer worklist](../../docs/SANITIZER-WORKLIST.md#san-qa-030--rxforge-native-standard-library-lacks-asan-instrumentation)
records the Forge repair and its qualification for step 2.
