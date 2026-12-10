# Steward roadmap

| Step | Status | Outcome |
| --- | --- | --- |
| 1. Establish the steward | Done | The production Hub card identifies CREXX Build Steward, the durable inbox is bound to its chat, and this directory provides continuity. |
| 2. Qualify and publish the RXVM integration on `develop` | In progress | Reconcile the [RXAS 1.0 / RXBIN 008 series](../../interpreter/ROADMAP.md) with upstream. Verify ordinary regression coverage and the macOS/Linux component-memory panel. Verify the hosted build, including Windows MSVC LLVM and Forge, documentation, CodeQL and the rolling development snapshot for the published revision. |

For work with an existing delivery plan, link the assignment to its numbered
step and keep acceptance criteria in that plan.

Step 2 is waiting on RXForge's native ASan instrumentation repair,
[SAN-QA-030](../../docs/SANITIZER-WORKLIST.md#san-qa-030--rxforge-native-standard-library-lacks-asan-instrumentation).
