# Operating notes

## Qualify the develop candidate

Read the [assignment](ROADMAP.md) and its plan. Confirm the checkout window,
publication authority and who owns each build tree in the Hub. Use the
[local build instructions](../../README.md#build) for prerequisites.

Run the commands below from the repository root. Operational Steward,
preflight, seed, retention and snapshot commands run in pure Level B Rexx
via `scripts/crexx-qa.sh` with no Node.js or Python prerequisite under the
[Rexx build automation plan](../../docs/planning/overnight-qa-repair-2026-10-14.md#22-december-2026--rexx-build-automation).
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
bash scripts/crexx-qa.sh tools/steward/steward.crexx seeds status
```

Reconcile upstream changes and account for local edits. Freeze the agreed
`develop` commit. Reuse the Debug tree only with matching inputs. Run
the [product stages](../../cmake/CrexxBuildStages.cmake), smoke and affected
checks. Resolve any failure before proceeding.

```sh
sha=$(git rev-parse HEAD)
bash scripts/crexx-qa.sh tools/steward/steward.crexx preflight
cmake -S . -B cmake-build-debug -DCMAKE_BUILD_TYPE=Debug
cmake --build cmake-build-debug --target stage-product --parallel 10
cmake --build cmake-build-debug --target qa-smoke --parallel 10
```

## Publish and check the snapshot

Only push an authorised, qualified commit. Confirm the live branch rules
allow a direct update. Otherwise use the required review path. A normal
[develop push](../../.github/workflows/build.yml) runs Stage-1 `portable-donor`
on `macos-arm64`, builds the risk-selected host matrix (`legacy_full_matrix=true`
for all five hosts), and updates `dev-snapshot` incrementally with every newly
built asset while preserving untouched snapshot assets.

```sh
test "$(git branch --show-current)" = develop && test "$(git rev-parse HEAD)" = "$sha" &&
  git push origin "${sha}:refs/heads/develop"
gh run list --branch develop --event push --commit "$sha" \
  --json workflowName,databaseId,headSha,status,conclusion,url
```

Check the matching CodeQL push separately. Follow the **Build CREXX** push
to completion. Missing evidence leaves the check open.

```sh
push_id=$(gh run list --workflow build.yml --branch develop --event push --commit "$sha" \
  --json databaseId --jq '.[0].databaseId // empty')
gh run watch "${push_id:?Wait for the push to appear}" --exit-status
bash scripts/crexx-qa.sh tools/steward/steward.crexx verify-run "$push_id"
git ls-remote origin refs/heads/develop refs/tags/dev-snapshot 'refs/tags/dev-snapshot^{}'
gh release view dev-snapshot --json url,body,assets --jq '.url,.body,(.assets[].name)'
bash scripts/crexx-qa.sh tools/steward/steward.crexx verify-books dev-snapshot
```

Require all five builds, package readbacks and portable consumers, plugin
checks, optimizer parity, signed cache publication and snapshot success.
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

## Diagnose a component or prove reuse

For a targeted investigation, start with a [component plan](../../docs/QA.md#select-the-work).
Repeat with `mode=incremental` to build missing inputs or `mode=clean` to
compare with source. These manual runs leave the snapshot unchanged.

```sh
gh workflow run build.yml --ref develop -f lane=qa-component \
  -f host=linux-x86_64 -f component=vm -f mode=plan
```

For [reuse qualification](../../docs/QA.md#consumers-and-proof), first verify
that remote `develop` still points to `$sha` and the push succeeded. Use the
same `push_id` for both dispatches. Follow each returned run ID with
`gh run watch "$run_id" --exit-status` and check its SHA and job summaries.

```sh
gh workflow run build.yml --ref develop -f lane=qa-reuse -f source_run="$push_id"
gh workflow run sanitizers.yml --ref develop -f qualification=vm-only \
  -f daily_platform=both -f source_ref="$sha" -f source_run="$push_id"
```

Require all 67 package identities, installed consumers and five fresh
replays with zero compilations, archive builds, links and bytecode
generations. Report copies separately. VM-only requires the attested
suite, fresh Linux ASan/LSan and Apple ARM64 ASan results and no ordinary
producer build. Keep wider sanitizer and release gates separate.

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
good snapshot and [reviewed seeds](../../docs/qa-bootstrap.md#review-a-selection).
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
