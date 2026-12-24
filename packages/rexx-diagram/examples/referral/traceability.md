# Which assumptions support a referral proposal?

Draw [outside-in.diagram](outside-in.diagram) to discuss the findings,
possible explanations, proposed tests and possible actions. The Progress,
Missing details and Appointments rows have the same topic IDs as the
[strategic comparison](strategy.diagram) and [roadmap](roadmap.diagram).
Each row has corresponding facts in [strategy.model](strategy.model).
For example, Appointments uses `contact-observation`, `contact-hypothesis`
and `contact-action`. The matrix gives readers a question to discuss. The
model records the claims and links behind that question.

Run these commands from the Referral starter in the alpha bundle.

```sh
../bin/crexx-diagram proof strategy-gaps.model strategy
../bin/crexx-diagram proof strategy.model strategy
```

The draft records evidence on both sides of `status-hypothesis`. Read
`status-supports` and `status-contradicts` before relying on the proposal to
show progress online. The revision narrows the hypothesis to patients who
call to confirm receipt when they cannot see it. It retains reassurance
calls as a separate observation. On Missing details, the revision adds a
fictional form walkthrough as declared evidence. On Appointments, it
connects the proposed one-clinic test to a hypothesis and intended outcome
and identifies what to measure by channel.

Start at `contact-outcome` in `outcomes`. The `contact-tracks` link names the
measure. The `contact-delivers` link names `contact-action` as the proposed
intervention. Find that intervention in `interventions` and follow its
`contact-addresses` link to `contact-hypothesis`. In `hypotheses`,
`contact-suggests` identifies the observation and `contact-supports` the
declared evidence. Each link includes its model endpoints and source
location.

## Author a trace for another decision

Use a valid `model 2` file with at least one hypothesis, intervention or
outcome. The proof reads the complete canonical model, including imports.
Declare the node and relationship types you use under their exact
case-sensitive names. Other types may coexist in the model. Missing role
instances and links are allowed so that a draft can expose gaps.

| Directed relationship | From | To |
| --- | --- | --- |
| `suggests` | `observation` | `hypothesis` |
| `supports` | `evidence` | `hypothesis` |
| `contradicts` | `evidence` | `hypothesis` |
| `addresses` | `intervention` | `hypothesis` |
| `delivers` | `intervention` | `outcome` |
| `tracks` | `measure` | `outcome` |

Declare roles with `meta=node` and links with `meta=relationship`. Add
`from-types` and `to-types` for ordinary model diagnostics at the endpoint.
The strategy question checks link direction and endpoint roles even when
those constraints are omitted. Keep each claim and link identified by a
stable fact ID. An intervention may address several hypotheses or name
several intended outcomes.

The report counts distinct observations with `suggests` links to each
hypothesis. Multiple named links from one observation count once and remain
visible as individual witnesses. Read each link group in the authored
direction. For an outcome's assumption chain, join `delivers.from` to the
intervention ID, then `addresses.to` to the hypothesis ID.

## Interpret the gaps

- A hypothesis needs an observation and declared support. Both supporting
  and contradicting links produce a conflict. Contradicting links alone
  leave the hypothesis without support.
- An intervention needs links to a hypothesis and an intended outcome.
  An addressed hypothesis with no support or with conflicting evidence is
  flagged on that particular `addresses` link.
- An outcome needs a proposing intervention and a measure.

Exit 0 returns a computed report with `traced` or `gaps`. Exit 1 returns
`unknown` with model diagnostics, including source locations for invalid
type and endpoint declarations. Exit 2 reports invalid command options.
The report describes author declarations and their links. Evidence can be
partial or inaccurate, and an omitted link leaves the corresponding claim
unresolved in the model. Assess real-world truth, causality, delivery and
results with independent evidence.
