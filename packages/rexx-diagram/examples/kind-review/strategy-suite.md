# Choose a strategy suite

Use the brief and sources to identify who decides what, when and within
which scope. Separate evidence from assumptions. Ask only about gaps
that could change the decision or the choice of views.

Lead with the view that answers the main question. Add views or proofs
for distinct questions the decision depends on. Explain each choice and
any omissions. Name the supporting sources and IDs. Preserve qualifiers,
blanks, units and dates in editable source.

### Cases

Run `crexx-diagram guide suite CASE` with the closest case.

- `current` — Understand current practice and proposed change.
- `diligence` — Test an explanation or inspect the evidence behind a proposal.
- `investment` — Decide what to fund and under what conditions.
- `rollout` — Agree what comes first or follow paths to a shared destination.
- `delivery` — Check dates, dependencies and delivery risk.
- `external` — Understand competitive forces or changes outside the organisation.
- `alternatives` — Compare options against agreed criteria.

### Combine cases when the decision calls for it

For each proposed view, name the question it answers and what the reader
could decide differently. For example, a sponsor deciding whether to fund
online updates may need to see why people call (`diligence`) before comparing
the costs of trials (`investment`). A team asked to explain the agreed
sequence may need only the `rollout` view. Skip a second view that answers
the same question.

### Work with the available views

In the Apple Silicon alpha, `guide strategy` lists the strategy templates.
`guide KIND` also covers graph, screen flow, wireframe, requirement trace
and coverage matrix. Try the fictional `Referral/` starter with its
`../bin/crexx-diagram`. Use `proof FILE strategy` on the complete model and
compare its witnesses with the underlying observations and results.
The proof checks declared links. It cannot establish causation, the truth
of a claim or the return on an investment.

Development adds `guide kinds`, `guide review KIND` and
`guide syntax KIND --version 2` for the wider catalogue. Check and draw the
source. Inspect rows with `inspect DRAWING --mark ID` in the alpha or
`inspect DRAWING/diagram.svg DRAWING/diagram.json --node ID --output crop.svg`
in development. Use `export DRAWING FILE --format png --width 640` to review
at reading size.

## current

What do staff and users do today? What would change for them, and which
exceptions would still apply? Use the comparison in `Referral/strategy.diagram`
for a service lead deciding whether to support the proposal. Add a graph
from `Referral/overview.diagram` or `Referral/corrections.diagram` if a handoff
or recovery path matters. Preserve the topic IDs and phone booking option.
Leave out rollout views if implementation order is outside the decision.

## diligence

Which observation supports the explanation? What check could change that
explanation or rule out an action? Use `Referral/outside-in.diagram` to keep
observation, hypothesis, test and possible action distinct. Add the strategy
proof when a reviewer needs to trace an action through outcomes to measures
or find a gap. Compare `Referral/strategy-gaps.model` with `Referral/strategy.model`.
Read the link witnesses as authored claims and keep the status of the
tests visible. Leave out investment rankings until the evidence supports
comparable judgements.

## investment

Who can commit funds? Which outcomes, costs, risks and decision criteria
can they compare on the same basis? Start with a matrix and use
`Referral/matrix.diagram` to try its layout. That example compares trials.
For a funding decision add baseline, cost and risk columns. Give estimates a source,
date, units and any range that might change the decision. Use the outside-in
assessment if the proposed benefit depends on a disputed cause. Add the strategy
proof when the decision depends on the declared links to intended outcomes
and measures. Keep unsupported estimates blank or explicitly unknown.
Leave out a roadmap unless sequencing changes the funding choice.

## rollout

Which capability should come first, and how will the team decide to expand?
Use `Referral/roadmap.diagram` for relative horizons across workstreams.
Try `Referral/transformation.diagram` with the same topics when the reader
needs to follow milestones toward a shared destination. Show one of these
views when it answers the whole question. Preserve workstream IDs and empty
horizons. Choose the delivery case if calendar dates govern the decision.

## delivery

Which dates are commitments? Which dependencies and scheduling assumptions
govern them? With the development CLI, use Gantt for work with stated dates
and dependencies. Read `guide syntax gantt --version 2` and the catalogue
launch example in `examples/business/gantt.diagram`. Add a graph if
ownership or a dependency chain needs its own view. In the alpha, use a
matrix for a dated summary or a graph for dependencies. Gantt requires the
development CLI. Leave out a relative roadmap if the reader needs only the
dated schedule.

## external

Which market, geography and time period matter? Which pressures could
change the choice? Use Five Forces for industry structure or PESTLE for
broader external changes when available in the development CLI. In the
same CLI, use SWOT when the decision turns on how the organisation’s
capabilities match those pressures. In the alpha, use a matrix for sourced
comparisons or an outside-in assessment
when competing explanations need testing. Keep the date, source and scope
of every observation. Leave out frameworks that add categories without
changing the decision.

## alternatives

Which options are feasible, including keeping current practice? Which
criteria would change the choice, and which advantage depends on an
assumption? Use a matrix for several options against common criteria.
Use comparison for a decision about one proposal against current practice.
In the development CLI, try Ansoff for growth through new products or
markets. Use BCG only with comparable market growth and relative share data.
Preserve constraints and trade-offs and label options assessed on different
evidence. Add outside-in if a disputed assumption needs testing. Leave
out rollout until timing affects the choice or an option is selected.
