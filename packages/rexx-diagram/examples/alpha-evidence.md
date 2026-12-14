# Compare a proof and find its evidence in a view

Start in a writable copy of the bundled `Referral` project. In the commands
below, `crexx-diagram` is the bundled tool. With the bundle's original folder
layout, use `../bin/crexx-diagram` from `Referral`.

## Can a referral skip the details check?

The overview shows the complete-referral path. Copy it and change its import
to the proposed model, keeping the same selection of marks.

```sh
sed 's/"referral.model"/"shortcut.model"/' overview.diagram > overview-hidden.diagram
crexx-diagram proof-compare overview.diagram overview-hidden.diagram dominance \
  --type next-step --direction forward --from receive --to offer --via check-details
```

The baseline says `dominated`. The revision says `bypass` and the
counterexample points to `shortcut` at `shortcut.model` line 4. The path runs
from `receive` to `offer`. Both proofs follow `next-step` in the authored
direction. They include imported declarations even when the drawing omits them.

Use the witness ID to check where a reader can find that declaration.

```sh
crexx-diagram view-evidence overview-hidden.diagram shortcut receive offer
```

`shortcut` is `absent` from the view and the two endpoints are `visible`.
Make a separate view that shows the bypass. Compare the same declaration
across the two views.

```sh
{
  cat overview-hidden.diagram
  printf '%s\n' 'show shortcut'
} > overview-shown.diagram
crexx-diagram view-evidence overview-hidden.diagram shortcut \
  --view-file overview-shown.diagram --question 'Which link bypasses the check?'
crexx-diagram draw overview-shown.diagram shown-bypass
```

The target's `source` identifies the model declaration. The visible mark's
`source` identifies the `show` declaration. Proofs on either revised view still
give the same bypass because both import `shortcut.model`.

## Read the comparison and evidence reports

`proof-compare BASELINE REVISION QUESTION` applies the same options to each
file. Use `proof --help` for selectors. The complete reports under `baseline`
and `revision` retain model names, resolved source paths, scopes, witnesses,
warnings and limits. Check `same_outcome`, `same_sources` and
`relationship_count_change` for a first reading. The source flag compares the
ordered list of resolved paths. The count measures selected relationships.
Compare the witness IDs and scopes even when those summary values match.

Each side has its own status and diagnostics. The command exits with the
larger of the two statuses. When either side fails, the comparison fields are
`null` and the other side's report remains available.

`view-evidence FILE ID [ID ...]` looks up the selected declarations by their
source identity. Supply one or more shared graph views with `--view-file`.
When `FILE` is itself a shared graph view, the report includes it first.
`visible` means the view selects the fact. `summarized` means the relationship
belongs to a shown summary and the reported mark gives that summary's ID.
`absent` means the candidate view has no mark for that declaration. A matching
text ID declared in a different source file does not establish the same origin.
Use `model VIEW --projection` and read a summary's `members` for its full list
of underlying relationships. An unrecognized target ID produces a diagnostic.

## Check missing evidence in the model

```sh
crexx-diagram proof-compare strategy-gaps.model strategy.model strategy
```

The baseline reports gaps and conflicting support, including the link
`status-contradicts`. The revision traces the declared intervention, outcome,
assumption and measure links. Read `gaps`, `hypotheses`, `interventions` and
`outcomes` in both reports. A missing link in the complete model differs from
a declaration that a view omits. A declared support link records the author's
claim. An observed outcome requires separate evidence.
