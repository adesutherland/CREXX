# Can a referral skip the details check?

Open this folder in Codex. The clinic and booking process are fictional.
For a writable project, run `crexx-diagram init MyReferral` after installation.

## Start with one arrow

> Draw first.diagram at 640 px. Read the arrow as a sentence, then show
> the line of source that sets its direction.

The five lines in [first.diagram](first.diagram) define the view, two
participants and a handoff. The tool chooses the positions.

## Keep a narrow box readable

In [wrapping.diagram](wrapping.diagram), the clinic sends the referral to
the clinical intake team. The receiving box has a fixed width of 124 points.
Run `crexx-diagram preflight wrapping.diagram --width 640`, then
`crexx-diagram draw wrapping.diagram wrapped` and
`crexx-diagram export wrapped wrapped.png --width 640`. Look for “Clinical”
above “intake team”. Compare with a copy that drops `wrap=balanced`.
Use the same font for both. Menlo on a Mac makes the overflow easy to see.

## Choose a small set of views

> The service lead needs to decide which change to trial. Which
> explanations need checking? Which diagrams would you use and which
> could you leave out?

Run `../bin/crexx-diagram guide suite` for the selection questions and
`../bin/crexx-diagram guide suite diligence` to focus on the evidence.
Compare candidate trials in [the matrix](matrix.diagram). Use the
[outside-in assessment](outside-in.diagram) when the reader needs to
challenge a proposed cause. Its checks describe research to consider.
The separate [traceability exercise](traceability.md) shows how to
check the declared links in a fictional draft and a revised model.

## Explain the proposed service

> Draw strategy.diagram at 640 px. How would patients check progress?
> Could they still book by phone? Show me the row that answers this.

The [strategic comparison](strategy.diagram) is a standalone proposal.
It describes changes that go beyond the booking steps in the process model.
Use `../bin/crexx-diagram guide strategy-comparison` for a short example.
Use `inspect DRAWING --mark contact` to find the appointment row.

> Draw roadmap.diagram beside strategy.diagram. What would the clinic
> try first for online booking? Where is no later activity listed?

The clinic that sends the referral is the referrer. The specialist
clinic receives it and would host the booking trial.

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
