# CREXX Build Steward CLI

Read-only operational tooling for the [CREXX Build Steward](../../agents/build-steward/AGENTS.md),
implemented in pure Level B Rexx via [scripts/steward.crexx](../../scripts/steward.crexx) and the
CLI entry point [steward.crexx](steward.crexx) (with zero Python and zero Node.js dependencies).

## Safety Guarantees

- **Read-only by default:** `status`, `worktrees`, `preflight`, `diagnose`, `verify-run`,
  `verify-books`, `seeds status`, `seeds diff`, `packages --retention-dry-run`, and `release-audit`
  never modify Git refs, worktrees, GitHub Packages, workflow runs, or repository settings.
- **Unavailable evidence fails closed:** When offline or when a token lacks permission to read
  live branch-protection rules or workflow runs, the CLI reports `UNAVAILABLE` explicitly rather
  than treating missing evidence as green.
- **Reviewed local seed updates only:** `seeds promote` and `seeds rollback` require explicit
  `--confirm-reviewed`, write only `.github/qa/approved-seeds.json` under `.lock`, and never stage,
  commit, or push.

## Quick Commands

```sh
# Local checkout, package-owner mapping, build trees, and open SAN-nnn blockers
bash scripts/crexx-qa.sh tools/steward/steward.crexx status --offline
bash scripts/crexx-qa.sh tools/steward/steward.crexx worktrees

# Fast Ninja graph preflight (zero product compilation)
bash scripts/crexx-qa.sh tools/steward/steward.crexx preflight

# Hosted run diagnosis, qualification, and 4-book PDF verification
bash scripts/crexx-qa.sh tools/steward/steward.crexx diagnose <run-id|sha>
bash scripts/crexx-qa.sh tools/steward/steward.crexx verify-run <run-id|sha>
bash scripts/crexx-qa.sh tools/steward/steward.crexx verify-books dev-snapshot

# Seed matrix, retention dry-run, and master/release promotion audit
bash scripts/crexx-qa.sh tools/steward/steward.crexx seeds status
bash scripts/crexx-qa.sh tools/steward/steward.crexx packages --retention-dry-run
bash scripts/crexx-qa.sh tools/steward/steward.crexx release-audit --target master
```

## Building and Running Directly Against a Built Tree

`bash scripts/crexx-qa.sh tools/steward/steward.crexx ...` automatically resolves or builds the
minimal Stage-0 runtime in `$TMPDIR` and links all required `scripts/lib/qa_*.crexx` modules. To
compile manually in a scratch directory outside the source tree:

```sh
CREXX_STAGE0_BUILD_DIR=<build-dir> bash scripts/crexx-qa.sh tools/steward/steward.crexx status --offline
```
