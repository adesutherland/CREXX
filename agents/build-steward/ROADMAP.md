# Steward roadmap

| Step | Status | Outcome |
| --- | --- | --- |
| 1. Establish the steward | Done | The production Hub card identifies CREXX Build Steward, the durable inbox is bound to its chat, and this directory provides continuity. |
| 2. Qualify and publish the RXVM integration on `develop` | In progress | Reconcile the [RXAS 1.0 / RXBIN 008 series](../../interpreter/ROADMAP.md) with upstream. Verify ordinary regression coverage and the macOS/Linux component-memory panel. Verify the hosted build, including Windows MSVC LLVM and Forge, documentation, CodeQL and the rolling development snapshot for the published revision. |

For work with an existing delivery plan, link the assignment to its numbered
step and keep acceptance criteria in that plan.

For step 2, Adrian selected GitHub's Ubuntu 24.04 x64 runner for the remaining
Linux memory gate after the local ARM64 syntax-highlighting driver timed out.
All other local panel checks passed. The steward verifies the Linux-only
`daily` workflow and normal publication workflows on the published `develop`
commit and reports their outcomes on the original Hub task.
The [sanitizer worklist](../../docs/SANITIZER-WORKLIST.md#san-qa-030--rxforge-native-standard-library-lacks-asan-instrumentation)
owns the outstanding Forge qualification.
