# Diagram palette

Choose a notation according to what the reader needs to find. Open this
folder in Codex or run these commands from it.

```sh
../bin/crexx-diagram guide palette
../bin/crexx-diagram check checkout-lanes.diagram
../bin/crexx-diagram draw checkout-lanes.diagram checkout-review
../bin/crexx-diagram export checkout-review checkout-review.png --width 640
```

| Source | Reading question | Expected reading |
|---|---|---|
| `cache-miss.diagram` | Which call fills the cache before the API replies? | The API sends `fill` to Cache and receives `cached` before replying to the Reader. |
| `checkout-lanes.diagram` | Who explains borrowing limits after eligibility is checked? | The restricted branch returns from the Lending service lane to Explain limits in the Library desk lane. |
| `copy-states.diagram` | What happens on check-in with a hold? | `returned` takes the copy from On loan to Awaiting pickup and names the notification effect. |
| `shop-order.diagram` | What happens before completion is published and where does the event go? | Checkout charges the card through Payment first, then sends completion to Order events. |
| `locker-swot.diagram` | Which weakness and threat could affect access? | A heavy lobby door is a weakness. A failed code is a threat. These statements are assumptions to validate before a trial. |

Use `guide sequence`, `guide swimlane`, `guide state-machine`, `guide c4` or
`guide strategy` for the notation. The same `check`, `draw` and `export`
commands apply to every example. Keep the original source beside the drawing.
The five examples produce an SVG, measured geometry in points and a notation
projection with the original source records and line numbers. The sequence
geometry records messages as spans. Use `inspect DRAWING --span ID` to check
the endpoints and label of a message such as `fill`, and use the SVG to
review order and activation bars. `inspect --edge` reports routed edges.

The alpha accepts standalone `diagram 1` and `diagram 2` forms of sequence,
activity, state-machine, C4 and strategy. The older `sequence 1` and
`uml 1 activity` or `uml 1 state-machine` headers also work. A swimlane is an
activity with `layout mode=auto` and lane membership in the named syntax.
C4 supports context, container, component, code, landscape, dynamic and
deployment views. Strategy supports comparison, roadmap, matrix, outside-in,
SWOT, Five Forces, PESTLE, Ansoff and BCG templates. The named strategy syntax
also supports `decision-table` and `service-blueprint`. Use shared-model graph
and Booking views for model and proof questions.

The `UML/` folder includes worked examples for class, component,
composite structure, deployment, package, profile, use case, activity,
state machine, communication, interaction overview and timing diagrams.
Each source gives reading questions. In `class.uml`, Loan holds the due
date and StudentMember specialises Member. In `object.objects`, `loan42`
is active and belongs to `ada`. A plain association links it to `copy7`,
whose barcode is B7. Use `guide object` for the instance notation.

The `Charts/` folder has a line, bar and pie chart. In `line.diagram`,
Thursday has the peak of 23 runs. The count falls from 19 to 15 on
Wednesday. In `pie.diagram`, 72 of the 100 attempts were confirmed.
`embedded.diagram` puts all three chart definitions in the Example test data
container. The Fixture runner and Report reader connect to Outcomes. Embedded
definitions can use positional or named chart syntax and are resolved relative
to the source diagram.

In `Planning/archimate-library.diagram`, the Service delivery view shows the
circulation assistant performing checkout. Checkout realizes library lending.
Use `guide archimate` or select the Application support view with
`draw Planning/archimate-library.diagram application-review --view application-support`.
It shows Eligibility check serving both checkout and the circulation application.

Run `guide kinds` to choose a notation or `guide review archimate` for reading
and polish checks. Use `brief --source Planning/archimate-library.diagram
--view application-support` to get the authored questions and source locations
as JSON. Add `--geometry application-review/diagram.json` to include drawing
owners and relationships alongside that source evidence.

In `Planning/org-chart.diagram`, Collections services manages
Digitisation. In `Planning/gantt.diagram`, Copy catalogue records and Map
catalogue fields both precede verification. The catalogue opens on
10 March 2028.
