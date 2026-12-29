# Maintained research inputs

These are live regression inputs, not saved runs. `config-*` and `consumers-*`
are independent recognition/value oracles; `recovery-*`, `lexrecovery-*` and
`lrrepair-*` specify deterministic damage/search corpora. `script-*` records
RexxScript input/expected observations. `pika-core-*`, `c14-*` and
`squirrel-expected.txt` provide algorithm comparison oracles. `migration/` and
`rexxfront/expected.txt` are closed-corpus projections used by the AST migration
consumers. Their scope is narrower than full compiler equivalence.

The adjacent Rexx generators compare expected content by default.
From the repository root, run
`bash scripts/crexx-qa.sh research/level-l/cases/check_reference_fixtures.crexx MODE`
with `config`, `config-sections`, `lrrepair`, `recovery`, `lexrecovery` or `script`.
Run `check_consumer_fixtures.crexx` from the same directory through the
same runner for the five language fragments. Use `check_rexxfront.crexx`
for initial compiler trees and add `--migration` for the three raw and
fixup projections. Review a changed oracle before using `--update`.
Native compiler controls never override
an independently specified language contract automatically. Raw traces and
intermediate JSON are generated temporarily and deleted.

The pinned `mike-sources.json` identifies external/reference source revisions.
RexxScript controls use explicitly selected current runtime inputs, never an
archived binary snapshot. Their output must be compared with the maintained
oracle before making a new equivalence claim.
