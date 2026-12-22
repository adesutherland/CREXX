# Steward roadmap

| Step | Status | Outcome |
| --- | --- | --- |
| 1. Establish the steward | Done | The production Hub card identifies CREXX Build Steward, the durable inbox is bound to its chat, and this directory provides continuity. |
| 2. Qualify and publish the RXVM integration on `develop` | Done | Reconcile the [RXAS 1.0 / RXBIN 008 series](../../interpreter/ROADMAP.md) with upstream. Verify ordinary regression coverage and the macOS/Linux component-memory panel. Verify the hosted build, including Windows MSVC LLVM and Forge, documentation, CodeQL and the rolling development snapshot for the published revision. |
| 3. Implement and qualify the [self-hosted QA transition](../../docs/planning/overnight-qa-repair-2026-10-14.md#18-december-2026--qa-for-the-self-hosted-transition) | Hosted QA passed | QA-01 through QA-10 cover reproducibility, native memory, language and product checks, package reuse and hosted delivery. Both schedules are deployed. Manual checks from `master` exercised the pinned book workflow and VM-only qualification against `develop`. |
| 4. Review the `master` publication process | Open with Adrian | GitHub reported a protection bypass on the scheduler push. The three required build names match disabled legacy workflows. Before the next publication, verify the destination's live protection rules and use the required pull request and checks. Changes to protection require separate authority. |

For work with an existing delivery plan, link the assignment to its numbered
step and keep acceptance criteria in that plan.

The [sanitizer worklist](../../docs/SANITIZER-WORKLIST.md#san-qa-030--rxforge-native-standard-library-lacks-asan-instrumentation)
records the Forge repair and its qualification for step 2.
