# Can the transport desk assign a ride before confirming pickup?

The clinic and its transport desk are fictional. Start with the two short
[service notes](service-notes.md). To work in an editable copy, run
`crexx-diagram init "Clinic review" --example Clinic` and open the new folder
in Codex. Run the examples from the project root.

## Five minutes with a new case

Ask Codex to read the handover and change proposal and use this question.

> Can the desk assign a ride before confirming the pickup point and contact
> number? Show the claimed rule, the path that would break it, and the source
> lines. What do we still need to ask the desk lead?

First draw the [initial view](initial.diagram) and read the branches at the
size a colleague will see.

```sh
../bin/crexx-diagram draw initial.diagram first-drawing
../bin/crexx-diagram assess first-drawing --width 640
../bin/crexx-diagram export first-drawing first.png --width 640
```

Which caption appears next to the arrow to **Request details**? Trace both
arrows from **Confirm pickup**. The original layout puts the wrong caption
next to each branch. The finding identifies the two routes by their model IDs.

## Challenge what the overview leaves out

[The current model](transport.model) gives the handover steps stable IDs.
[The draft](repeat-riders.model) imports those steps and adds the shortcut.
Compare the complete models even though the initial view omits the shortcut.

```sh
../bin/crexx-diagram proof-compare transport.model repeat-riders.model dominance \
    --type next-step --direction forward --from receive --to assign --via confirm
../bin/crexx-diagram view-evidence initial.diagram reuse-details \
    --view-file exception.diagram --question "Where does the proposed shortcut appear?"
../bin/crexx-diagram draw exception.diagram exception-drawing
../bin/crexx-diagram export exception-drawing exception.png --width 640
```

In the current model, every assignment path from `receive` passes through
`confirm`. In the draft, `reuse-details` goes from `receive` to `assign`
directly. It is absent from `initial.diagram` and visible in
[exception.diagram](exception.diagram), which also shows where a reply goes.
Trace it along the top of the exception view. The draft says when the team
would consider using the shortcut. The graph establishes the declared path.
Ask the desk lead how they would detect changed pickup details before an
assignment, and what evidence would let them evaluate a trial.

## Compare the two workflows

[Current practice](current.diagram) and [the proposal](proposal.diagram)
show the same four steps. They stop at assignment. Both full models also
include sending the details to the requester. The draft adds one labelled
route that skips the check. The amber line and arrowhead reinforce the
label. A heavier stroke signals a difference between these two selections.

Run `crexx-diagram guide compare` for the full example. Read both panels
at 1280 pixels, or export the individual views at 640 pixels each.

```sh
crexx-diagram compare current.diagram proposal.diagram pair --theme lagoon --font Helvetica --title "Can a repeat rider skip pickup confirmation?" --note "How would the desk spot a changed pickup point before assigning a ride?"
crexx-diagram inspect pair --edge after.reuse-details
crexx-diagram assess pair --width 1280
crexx-diagram export pair pair.png --width 1280
```

### Make the ordinary route easier to trace

In the [desk view](desk-current.diagram) and [draft desk view](desk-proposal.diagram)
the ordinary steps share a horizontal centre line. A reply loops back
underneath. The taller confirmation box emphasises the check and gives the
shortcut more room to turn above the two end boxes. Compare the exports
at the same width. Trace a booking with missing details in each panel.

```sh
crexx-diagram compare desk-current.diagram desk-proposal.diagram desk --theme lagoon --font Helvetica --title "Could the desk skip confirmation for repeat riders?" --note "How would staff spot a changed pickup point or contact number before assigning the ride?"
crexx-diagram assess desk --width 1280
crexx-diagram export desk desk.png --width 1280
```

Try `crexx-diagram assess desk --width 640` to see which captions become
too small when both panels have to fit in one narrow column. For that
width, draw and export each view separately.

## Compare the same drawing at the same width

[The preferred view](preferred.diagram) gives the two branches different
ports. [The polished view](polished.diagram) brings the main sequence closer
together, emphasises the check and uses “Details missing” for the exception.
Both keep the same model IDs and question as the initial view. Draw, assess
and export each version at 640 px.

```sh
for edition in preferred polished; do
    ../bin/crexx-diagram draw "$edition.diagram" "$edition-drawing"
    ../bin/crexx-diagram assess "$edition-drawing" --width 640
    ../bin/crexx-diagram export "$edition-drawing" "$edition.png" --width 640
done
```

Have a reader follow the normal assignment path, identify the destination of
the missing-details branch and find the shortcut in the exception view. If
you review your own work, say so. For a desk briefing, decide which view
answers the immediate question and keep the exception view handy for the
proposed change.

## Read the rules and the work behind them

[Pickup rules](pickup-rules.diagram) is a decision table for **Confirm
pickup** under the current rule. At 640 px, find the action when the pickup
point is confirmed and the contact number is missing. Then find what happens
when both details are missing. `check pickup-rules-overlap.diagram` points
to two conflicting actions for the same answers. Each of the four distinct
pairs of Yes and No has a single action in a complete table.

[The desk blueprint](desk-blueprint.diagram) follows the same case through
the requester’s actions, work the requester can see, and behind-the-scenes
work. Which internal action precedes sending pickup details? Who sees the
message once it is sent? `check desk-blueprint-gap.diagram` identifies a
stage with missing internal work. Like the graph, each table records what its
author entered. The decision table is a two-condition review of the stated
rule and the blueprint is a summary in the author’s stage order.

## Follow the records

The separate [records model](records.model) adds a design proposal.
The handover does not establish these data rules. Test them with the desk.

- [Entities](entities.diagram) shows a proposed relationship between
  requesters, requests and assignments. Read the source end first. Each
  requester can raise zero or more requests. One request has at most one
  assignment. Ask how the team records a reassignment.
- [Lineage](lineage.diagram) traces the proposed dispatch list back through
  the grouping operation to the confirmed requests. Check the origin and
  destination of `write` in the inspector. Decide whether an unconfirmed ride
  should reach this list before accepting the shortcut.
