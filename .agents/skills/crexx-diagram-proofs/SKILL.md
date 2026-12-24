---
name: crexx-diagram-proofs
description: Answer change-impact, reachability, mandatory-step and evidence-coverage questions about a cREXX shared model. Use for workflows, UI, dependencies or assurance wherever the model defines the relevant relationships.
---

In a packaged starter, use `../bin/crexx-diagram`. Otherwise use the project's
built `crexx-diagram` executable. Run `proof --help` for the available options.

Start with the question in the reader's words. Run `model FILE` and read the
type descriptions, direction and endpoint IDs. A dependency might point from
the consumer to its prerequisite. To find consumers affected by a change to
that prerequisite, follow the dependency in reverse. A navigation arrow usually
points from the current state to the next, so follow it forward. Ask for
clarification if the declarations leave two materially different readings.

| Reader's question | Operation | What to look for |
| --- | --- | --- |
| What might a change affect? | `impact` | A witness path from a changed ID to each candidate. |
| What is unreachable or can get stuck? | `reachability` | For each node, check whether at least one supplied entry can reach it and whether it can reach at least one supplied goal. A reachable node with no route to any goal is stranded. Use `--node-type` to narrow the report. |
| Must every route pass a checkpoint? | `dominance` | Supply all relevant entry IDs and a target. Every path from those entries to the target must visit the gate. A bypass returns a path that avoids it. An unreachable target leaves the question open. |
| Which items have declared evidence? | `coverage` | Set `--source-type` to the population under review and `--target-type` to the evidence type. If the model points from evidence to subject, use `--direction reverse`. Only direct links count. |
| Which assumptions underpin a proposed outcome? | `strategy` | Use the six directed relationships described in the Referral starter. Follow the outcome to its intervention, the hypothesis it addresses and the evidence on both sides. |

For a strategic decision, first run `guide suite diligence` or
`guide suite investment` in the alpha. From Referral, compare
`../bin/crexx-diagram proof strategy-gaps.model strategy` and
`../bin/crexx-diagram proof strategy.model strategy`. This question uses
the fixed role names in `Referral/traceability.md` without additional flags.
Explain what the links claim and which observations might change the
decision. A structurally complete argument can still be wrong. Use the
general graph questions for other vocabularies.

For example, from the Booking starter:

```sh
../bin/crexx-diagram proof booking-broken.model dominance \
  --type navigates --direction forward \
  --from choose-slot --to save-booking --via validate-slot
```

Read the JSON outcome even when the process exits successfully. Report the
model, edge types, directions, entry points and relevant IDs. For a bypass,
cite the relationship IDs on the counterexample so the author can find the
source declarations. For a gap, say exactly which direct link is missing.
A declared test case needs a separate execution result to establish a pass.
For a path with conditional edges, check the guard conditions before making
a claim about runtime behaviour.

For a proposed fix, edit a copy of the model and repeat the identical query.
Compare the outcome, witnesses and warnings. To explain the result visually,
choose a view that shows the cited IDs. A view can hide a witness that still
exists in the imported model. Open the installed `Graph-proofs/README.md`
for worked examples using document release and library booking.
