# Steward roadmap

| Step | Status | Outcome |
| --- | --- | --- |
| 1. Establish the steward | Done | The production Hub card identifies CREXX Build Steward, the durable inbox is bound to its chat, and this directory provides continuity. |
| 2. Qualify and publish the RXVM integration on `develop` | In progress | Reconcile the [RXAS 1.0 / RXBIN 008 series](../../interpreter/ROADMAP.md) with upstream. Verify ordinary regression coverage and the macOS/Linux component-memory panel. Verify the hosted build, including Windows MSVC LLVM and Forge, documentation, CodeQL and the rolling development snapshot for the published revision. |

For work with an existing delivery plan, link the assignment to its numbered
step and keep acceptance criteria in that plan.

For step 2, the macOS ARM64 and GitHub Ubuntu x64 component-memory gates are
complete. The [sanitizer worklist](../../docs/SANITIZER-WORKLIST.md#san-qa-030--rxforge-native-standard-library-lacks-asan-instrumentation)
records the Forge repair and its qualification. The steward verifies normal
publication workflows and the contents of the rolling snapshot against the
published revision, then reports the outcome on the original Hub task.
