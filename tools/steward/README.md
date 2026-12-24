# CREXX Build Steward CLI

Read-only operational tooling for the [CREXX Build Steward](../../agents/build-steward/AGENTS.md),
implemented in pure Level B Rexx via [scripts/steward.crexx](../../scripts/steward.crexx) and the
CLI entry point [steward.crexx](steward.crexx) (with zero Python and zero Node.js dependencies).

## Safety Guarantees

- **Read-only by default:** `status`, `worktrees`, `preflight`, `diagnose`, `verify-run`,
  `verify-books` and `release-audit`
  never modify Git refs, worktrees, GitHub Packages, workflow runs, or repository settings.
- **Unavailable evidence fails closed:** When offline or when a token lacks permission to read
  live branch-protection rules or workflow runs, the CLI reports `UNAVAILABLE` explicitly rather
  than treating missing evidence as green.

## Quick Commands

```sh
# Local checkout, changed source directories, build trees, and open SAN-nnn blockers
bash scripts/crexx-qa.sh tools/steward/steward.crexx status --offline
bash scripts/crexx-qa.sh tools/steward/steward.crexx worktrees

# Fast Ninja graph preflight (zero product compilation)
bash scripts/crexx-qa.sh tools/steward/steward.crexx preflight

# Hosted run diagnosis, qualification, and 4-book PDF verification
bash scripts/crexx-qa.sh tools/steward/steward.crexx diagnose <run-id|sha>
bash scripts/crexx-qa.sh tools/steward/steward.crexx verify-run <run-id|sha>
bash scripts/crexx-qa.sh tools/steward/steward.crexx verify-books dev-snapshot

# Release promotion audit
bash scripts/crexx-qa.sh tools/steward/steward.crexx release-audit --target master
```

## Building and Running Directly Against a Built Tree

`bash scripts/crexx-qa.sh tools/steward/steward.crexx ...` automatically resolves or builds the
minimal Stage-0 runtime in `$TMPDIR` and links all required `scripts/lib/qa_*.crexx` modules. To
compile manually in a scratch directory outside the source tree:

```sh
CREXX_STAGE0_BUILD_DIR=<build-dir> bash scripts/crexx-qa.sh tools/steward/steward.crexx status --offline
```
