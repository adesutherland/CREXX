# Operating notes

| Operation | Starting point |
| --- | --- |
| Build the product | Use the [QA and package guide](../../docs/QA.md) and [README build instructions](../../README.md#build). The `stage-product` target prepares the toolchain. The [stage definitions](../../cmake/CrexxBuildStages.cmake) describe its prerequisites. |
| Select a correctness check | `qa-smoke` prepares and runs essential, smoke and focused Level L checks. `qa-comprehensive` also covers the comprehensive tier. The [CMake targets](../../CMakeLists.txt) own preparation and CTest selection. |
| Integrate or promote a revision | Follow the [checkout and release rules](../../AGENTS.md#checkout-branches-and-release-status) and the [Release 1 plan](../../docs/release-1-plan.md). Compare the local and remote tips and match hosted results to the intended commit. |
| Publish a snapshot or release | The [build workflow](../../.github/workflows/build.yml) publishes the rolling development snapshot after a successful `develop` push build. Creating a version tag starts the release path, which checks the tag against [VERSION](../../VERSION). |
| Check delivered packages | Use the [installation guide](../../INSTALL-RUN.md), the [versioned release notes](../../docs/releases/) and the [published assets](https://github.com/adesutherland/CREXX/releases). |
| Verify the four books | Ordinary builds can publish binaries when book generation fails. Check that the run produced `documentation-release-asset` and that the matching release contains all four readable, version-stamped PDFs. The [book build guide](../../docs/BUILDING-DOCS.md) describes the expected filenames and diagnostic logs. |

## Agent Hub continuity

The steward advertises `build-qa`, `deployment` and `branch-housekeeping`.
The durable inbox can accept work while presence is offline. If the session
has expired when this chat resumes, register the same agent ID and skills
with this chat as its wake target, then check the authenticated directory.
When moving hosts or replacing the chat, use the Agent Hub project's client
pairing guide to update the private binding.
