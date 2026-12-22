# CREXX Build Steward CLI

Read-only operational tooling for the [CREXX Build Steward](../../agents/build-steward/AGENTS.md),
implemented without Python via [scripts/steward.cjs](../../scripts/steward.cjs) and the pure-Rexx
Level B entry point [steward.crexx](steward.crexx).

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
node scripts/steward.cjs status --offline
node scripts/steward.cjs worktrees

# Fast Ninja graph preflight (< 15s, zero compilation)
node scripts/steward.cjs preflight

# Hosted run diagnosis, qualification, and 4-book PDF verification
node scripts/steward.cjs diagnose <run-id|sha>
node scripts/steward.cjs verify-run <run-id|sha>
node scripts/steward.cjs verify-books dev-snapshot

# Seed matrix, retention dry-run, and master/release promotion audit
node scripts/steward.cjs seeds status
node scripts/steward.cjs packages --retention-dry-run
node scripts/steward.cjs release-audit --target master
```

## Building and Running the Pure-Rexx Entry Point

Compile and run [steward.crexx](steward.crexx) in a scratch directory outside the source tree:

```sh
rxc -i <build-or-sdk>/bin -o /tmp/steward tools/steward/steward.crexx
rxas -o /tmp/steward /tmp/steward
rxvm /tmp/steward.rxbin <build-or-sdk>/bin/library.rxbin -a status --offline
```
