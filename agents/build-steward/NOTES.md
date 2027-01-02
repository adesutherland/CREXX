# Operating notes

## Qualify the develop candidate

Read the [assignment](ROADMAP.md) and its plan. Confirm the checkout window,
publication authority and who owns each build tree in the Hub. Use the
[local build instructions](../../README.md#build) for prerequisites.

Run the commands below from the repository root. The steward and snapshot
commands run in Level B Rexx via `scripts/crexx-qa.sh`. Check the
[package build](../../.github/workflows/build.yml) and the separate
[delivery workflow](../../.github/workflows/delivery.yml) for the selected revision.
Apply the [script review](AGENTS.md#script-review-and-qualification) to
each replacement, including its callers. Verify the documented command
from an empty directory and again with reusable inputs before retiring
the previous command. Track the native compiler, bytecode producer and
Forge commands that actually ran.

```sh
pwd
git status --short --branch
git fetch origin develop
git log --oneline --left-right origin/develop...HEAD
bash scripts/crexx-qa.sh tools/steward/steward.crexx status --offline
```

Reconcile upstream changes and account for local edits. Freeze the agreed
`develop` commit. Reuse the Debug tree only with matching inputs. Run
the [product stages](../../cmake/CrexxBuildStages.cmake), smoke and affected
checks. Resolve any failure before proceeding.

```sh
sha=$(git rev-parse HEAD)
cmake -S . -G Ninja -B cmake-build-debug -DCMAKE_BUILD_TYPE=Debug
bash scripts/crexx-qa.sh tools/steward/steward.crexx preflight
cmake --build cmake-build-debug --target stage-product --parallel 10
cmake --build cmake-build-debug --target qa-smoke --parallel 10
```

## Publish to develop and check the downloads

Only push an authorised, qualified commit. Confirm the live branch rules
allow a direct update. Otherwise use the required review path. Check the
[build triggers](../../.github/workflows/build.yml) for the changed paths.
A package build checks the installed SDK on five hosts, runs CodeQL and
verifies unsigned downloads. Signing and snapshot publication need a separate
manual delivery request.

```sh
test "$(git branch --show-current)" = develop && test "$(git rev-parse HEAD)" = "$sha" &&
  git push origin "${sha}:refs/heads/develop"
gh run list --branch develop --event push --commit "$sha" \
  --json workflowName,databaseId,headSha,status,conclusion,url
```

Follow **cREXX build** to completion and check the jobs for the exact commit.
A green package run alone gives no source-suite result.

```sh
push_id=$(gh run list --workflow build.yml --branch develop --event push --commit "$sha" \
  --json databaseId --jq '.[0].databaseId // empty')
gh run watch "${push_id:?Wait for the push to appear}" --exit-status
```

For delivery, require successful smoke jobs on all five hosts. For optimiser
parity, use either the dedicated run or a complete `comprehensive` run on the
same SHA. The latter must include standard and additional tests on every host,
including both Intel Mac standard groups. A partial or nightly run does not
qualify. CMake checks the parity selection when registering tests.

Use `BOTH_VMS` with the required modes for tests of both VM implementations.
Each image runs once per available VM. The default executable has its own
`rxvm_product_entry_point` check.

The SDK runs both Classic provider modes. Standalone packaging runs them on
the Core ZIP. Reuse requires a byte comparison of each extracted `bin` tree
with a checked installation. Keep relocation, launch, driver and example
checks on every package.

## Verify the default source build

[Default source build and compiler checks](../../.github/workflows/source-build.yml)
runs once on Mac ARM for compiler, library and build changes on `develop`.
It starts without a packaged compiler, builds Ninja's `all` target and
prepares the smoke and optimiser checks in the same tree. Release mode
keeps the native VM fast during self-hosted compilation. The Rexx tests
select their own optimisation modes. On push, CTest runs
the `source-regression` selection defined in
[`CrexxQaTiers.cmake`](../../cmake/CrexxQaTiers.cmake). This covers the
promoted B/G and shared compiler suites on one VM, the focused optimiser
checks and affected consumers in both compiler modes where available.
Manual dispatch runs the full smoke and optimiser parity selection once.
Check these results separately from the installed SDK jobs.
For delivery, the full platform requirements above still apply.

## Reproduce a full Windows build

Use the full Windows builds only to troubleshoot a source build. Normal
publication checks the installed MSVC and MinGW SDKs using the portable
images built on Mac ARM. A timeout in a troubleshooting run does not
block publication or call for an automatic retry.

Select `windows-build` in **Functional QA** to build the default Ninja
`all` target from a fresh checkout on MSVC and MinGW. This manual Debug
check uses no downloaded SDK and publishes no packages. It configures
`-DCREXX_GRAMMAR_POOL_DEPTH=2` so the independent C and G grammar
generators can run together on the Windows runners. Use the default
depth of one when local memory is limited.

```sh
gh workflow run functional-qa.yml --ref develop -f tier=windows-build
```

To reproduce an earlier revision, add `-f windows_revision="$sha"` with
the full commit ID. Check the source SHA printed at configuration. Ninja
continues independent work after errors, so inspect every failed target.
Check the printed error counts in both `testrexx0` cases as well as the
exit status. The full functional test suite is a separate selection.

## Check a published snapshot

After a requested snapshot delivery, verify the remote tag and assets.

```sh
git ls-remote origin refs/heads/develop refs/tags/dev-snapshot 'refs/tags/dev-snapshot^{}'
gh release view dev-snapshot --json url,body,assets --jq '.url,.body,(.assets[].name)'
bash scripts/crexx-qa.sh tools/steward/steward.crexx verify-books dev-snapshot
```

Require all selected builds, extracted package checks, the verified
portable bundle and snapshot success. Check selected plugins and parity.
Match the remote branch, tag commit (peeled if annotated), release body and
run URL to the candidate. Check the [distribution](../../INSTALL-RUN.md)
against the release checksums. Binaries can publish despite a book failure.
Use Ghostscript to check all four [books](../../docs/BUILDING-DOCS.md)
against the published version.

```sh
version=$(gh release view dev-snapshot --json body --jq .body | awk -F'`' '/^- Version:/ {print $2}')
books=$(mktemp -d)
gh release download dev-snapshot --pattern 'CREXX-dev-snapshot-*.pdf' --dir "$books"
bash scripts/check-doc-pdfs.sh "$books" dev-snapshot "${version:?Set the published build version}"
```

## Verify the portable and sanitizer consumers

Check the [local gates](../../docs/QA.md#consumers-and-proof) before
pushing. When the push succeeds and develop still points to the same SHA,
run both dispatches and watch the returned IDs.

```sh
gh workflow run build.yml --ref develop -f lane=qa-laptop
gh workflow run sanitizers.yml --ref develop -f qualification=vm-only \
  -f daily_platform=both -f source_ref="$sha" -f source_run="$push_id"
```

Check the cache key, manifest, elapsed time and lack of producer work on
a warm Stage 1. Require the three primary laptop jobs and both fresh VM
sanitizer panels on Linux with leaks and Apple ARM64. Keep wider daily
and release gates separate.

## Promote develop to master

Reconcile any master-only commits on develop first. Qualify the resulting
develop commit and open a pull request against master. Confirm the manually
selected packages include the changes under review. A driver change needs
new portable tools, platform tools and distribution versions.
The [promotion workflow](../../.github/workflows/promotion.yml) builds the
core VMs from the proposed merge and tests the versioned SDK and examples.
It runs optimized and unoptimized single-source programs on the newly built
VM. The Linux x64, macOS ARM64 and Windows MSVC core jobs run as
`Build for Ubuntu`, `Build for MacOS` and `Build for Windows` to match branch
protection. Verify the checks on the current candidate and obtain the
required independent approval. Respect linear history and compare the
resulting master tree with the qualified develop tree. Verify that GitHub
lists the manual workflows on the default branch. Promotion does not
trigger a release. A numbered release requires separate tag authority.

## Recover and hand back

Use `bash scripts/crexx-qa.sh tools/steward/steward.crexx diagnose "$push_id"` and
`gh run view "$push_id" --log-failed` to locate the first failure. Check
progress before acting on a slow job. Preserve runs that can still pass.
For a confirmed failed build, cancel remaining work early unless needed for
diagnosis. Account for transfers close to completion. Never interrupt an
active snapshot replacement. Check terminal state after cancellation.

If only **Publish Dev Snapshot** failed because the GitHub connection
dropped, check the source SHA, artifact availability and failed job ID.
When the same candidate still heads `develop`, retry just that job.

```sh
gh run view "$push_id" --json headSha,jobs \
  --jq '.headSha, (.jobs[] | select(.conclusion=="failure") | [.databaseId,.name])'
test "$(git ls-remote origin refs/heads/develop | cut -f1)" = "$sha" &&
  gh run rerun "$push_id" --job "${job_id:?Set the failed snapshot job ID}"
```

The [publisher](../../scripts/publish_snapshot.crexx) reads the saved
transaction before replacing assets. Leave its journal, staged files
and backups intact. Follow the new attempt and repeat the snapshot
checks above. Confirm that no `crexx-snapshot-` assets remain and each
current download matches its release digest. A matching tag alone cannot
confirm recovery.

Keep strict replay failures open on missing or mismatched inputs. Recover
through the normal producer and repeat on the verified SHA. Keep the last
good snapshot and [local bootstrap tools](../../docs/qa-bootstrap.md#developer-builds).
For selector issues run
`gh workflow run build.yml --ref develop -f lane=base -f legacy_full_matrix=true`.
Separate promotion or tags follow the [release rules](../../AGENTS.md#checkout-branches-and-release-status)
and [Release 1 plan](../../docs/release-1-plan.md).

Remove only task-created scratch. Recheck branch, upstream and local changes.
Return the SHA, run links, verified gates, missing evidence, preserved edits
and next owner to the requester. Confirm handback in the original Hub task.

## Agent Hub continuity

The steward advertises `build-qa`, `deployment` and `branch-housekeeping`.
The durable inbox can accept work while presence is offline. If the session
has expired when this chat resumes, register the same agent ID and skills
with this chat as its wake target, then check the authenticated directory.
When moving hosts or replacing the chat, use the Agent Hub project's client
pairing guide to update the private binding.
