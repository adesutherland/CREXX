# Steward roadmap

| Step | Status | Outcome |
| --- | --- | --- |
| 1. Establish the steward | Done | The production Hub card identifies CREXX Build Steward, the durable inbox is bound to its chat, and this directory provides continuity. |
| 2. Qualify and publish the RXVM integration on `develop` | Done | Reconcile the [RXAS 1.0 / RXBIN 008 series](../../interpreter/ROADMAP.md) with upstream. Verify ordinary regression coverage and the macOS/Linux component-memory panel. Verify the hosted build, including Windows MSVC LLVM and Forge, documentation, CodeQL and the rolling development snapshot for the published revision. |
| 3. Qualify the [four-stage build](../../docs/planning/overnight-qa-repair-2026-10-14.md#23-december-2026--four-stage-build-and-delivery) | In progress | Apply P1–P7 on develop, preserve the live snapshot and verify the exact revision on hosted jobs. |
| 4. Review the `master` publication process | Open with Adrian | GitHub reported a protection bypass on the scheduler push. The three required build names match disabled legacy workflows. Before the next publication, verify the destination's live protection rules and use the required pull request and checks. Changes to protection require separate authority. |

For work with an existing delivery plan, link the assignment to its numbered
step and keep acceptance criteria in that plan.

The [sanitizer worklist](../../docs/SANITIZER-WORKLIST.md#san-qa-030--rxforge-native-standard-library-lacks-asan-instrumentation)
records the Forge repair and its qualification for step 2.
