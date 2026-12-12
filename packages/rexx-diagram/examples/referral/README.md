# Can a referral skip the details check?

Open this folder in Codex. The clinic and booking process are fictional.
Keep this starter beside the package’s `bin` directory.

## Start with one arrow

> Draw first.diagram at 640 px. Read the arrow as a sentence, then show
> the line of source that sets its direction.

The five lines in [first.diagram](first.diagram) define the view, two
participants and a handoff. The tool chooses the positions.

## Explain the proposed service

> Draw strategy.diagram at 640 px. How would patients check progress?
> Could they still book by phone? Show me the row that answers this.

The [strategic comparison](strategy.diagram) is a standalone proposal.
It describes changes that go beyond the booking steps in the process model.
Use `../bin/crexx-diagram guide strategy-comparison` for a short example.
Use `inspect DRAWING --mark contact` to find the appointment row.

> Draw roadmap.diagram beside strategy.diagram. What would the clinic
> try first for online booking? Where is no later activity listed?

The [roadmap](roadmap.diagram) reuses the three topic IDs. It shows one
possible order for the work. No dates have been agreed. Use
`../bin/crexx-diagram guide strategy-roadmap` to change the plan.

## Follow the same referral through two views

> Draw overview.diagram and corrections.diagram side by side. Which facts
> does the first view leave out? Trace the clinic’s reply back to the check.

Both views select facts from [referral.model](referral.model). The overview
shows a complete referral. The detailed view adds the request for missing
information and the clinic’s reply. Each `show` selects an ID. The pins fix
the top left corners. Equal widths keep the vertical arrows straight.

> In a copy of corrections.diagram, change the width of ask from 144 to 120.
> Inspect the incomplete arrow. Compare square, rounded and flowing styles.
> Can you remove the step without moving a pin?

The port centres now differ by 12 points. Restoring the width lines them up.
Run `../bin/crexx-diagram guide graph` for the visual and wording review.

## Test a proposed shortcut

> Can the team offer a slot without checking details? Ask the tool about
> referral.model, then shortcut.model. Show the path that changes the answer.

Run this from the starter folder and repeat with `shortcut.model`.

```sh
../bin/crexx-diagram proof referral.model dominance --type next-step \
    --direction forward --from receive --to offer --via check-details
```

In the original model every path to an offer passes through the check.
[The proposal](shortcut.model) adds one direct path from receipt to offer.
The proof considers all declared next steps, including those omitted from
the drawing. It describes the model. It cannot establish what staff do in practice.
