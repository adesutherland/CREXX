# Read and refine the booking views

All twelve sources load [the same booking model](../booking.model). Each view
selects the marks that answer one reading question. The attached labels,
positions, ports and styles belong to the view. Use the model for changes to
the service, requirements or verification declarations.

| View | Ask at 640 px | What changed across the retained sources |
| --- | --- | --- |
| [Screen flow](screen-flow-polished.diagram) | What happens when the slot is taken and where does the recovery route lead? | The [initial](screen-flow-initial.diagram) layout lets dot place the graph. The [preferred](screen-flow-preferred.diagram) version gives the two outcomes different sides of the check. The polished version highlights the check and conflict screen. |
| [Wireframe](wireframe-polished.diagram) | What triggers the availability check, and what can the reader do after a conflict? | The [initial](wireframe-initial.diagram) version shows the controls. The [preferred](wireframe-preferred.diagram) version includes the actual feedback. The polished version distinguishes the affected screen and its primary control. |
| [Requirement trace](requirement-trace-polished.diagram) | Which action enforces availability, and which control implements recovery? | The [initial](requirement-trace-initial.diagram) layout assembles the same typed links automatically. The [preferred](requirement-trace-preferred.diagram) version lines up each requirement with its own criterion and implementation. The polished version emphasises the criterion where the arrows meet. |
| [Coverage matrix](coverage-matrix-polished.diagram) | Which criterion has no declared verification, and which requirement does that leave exposed? | The [initial](coverage-matrix-initial.diagram) view shows one test. The [preferred](coverage-matrix-preferred.diagram) view adds the second test. The polished version identifies the requirement beside each criterion. |

From the bundled `Booking` directory, use the commands below. Keep the
initial and preferred drawings in separate directories to compare them
with the polished one. Use `guide screen-flow`, `guide wireframe`,
`guide requirement-trace`, or `guide coverage-matrix` before selecting a view.

```sh
../bin/crexx-diagram draw views/screen-flow-polished.diagram flow
../bin/crexx-diagram export flow flow.png --width 640
../bin/crexx-diagram inspect flow --edge choose-again

../bin/crexx-diagram draw views/wireframe-polished.diagram wireframe
../bin/crexx-diagram export wireframe wireframe.png --width 640
../bin/crexx-diagram inspect wireframe --mark change-slot-button

../bin/crexx-diagram draw views/requirement-trace-polished.diagram trace
../bin/crexx-diagram export trace trace.png --width 640
../bin/crexx-diagram inspect trace --edge enforce-check

../bin/crexx-diagram draw views/coverage-matrix-polished.diagram coverage
../bin/crexx-diagram export coverage coverage.png --width 640
../bin/crexx-diagram inspect coverage --mark accept-free
../bin/crexx-diagram inspect coverage --mark @status:ac-retry
```

The screen flow follows the authored direction of `navigates`. Read
`specifies` from requirement to criterion and `satisfies` from an implementing
action or control to its criterion. `inspect --edge` reports route endpoints
and measurements in points. In the wireframe, `inspect --mark` exposes the
control box and its owning screen. Inspect the screen's text runs to find
feedback and their actual anchors. `diagram.projection.json` carries the
selected fact IDs, local overrides and source locations.

The coverage matrix shows a row for each selected criterion and a column for
each selected test. A dash means this pair has no declared verification. A
filled cell means the model declares one or more `verifies` links from that
test to the criterion. A single link gives the cell its relationship ID.
Other cells have IDs of the form `@cell:criterion:test` and status boxes use
`@status:criterion`. The row label also carries its selected `specifies`
context. The status uses the complete model, so selecting fewer tests can
leave a row *Linked outside this view*. *No verification linked* identifies a
criterion with no direct declared test link. The matrix reports declarations.
An execution result requires separate evidence.

The wireframe automatically positions screens, feedback and controls from
their selected containment. The matrix uses roles to assign rows and columns.
Use the shared graph views for authored pins and ports. For an unfamiliar
model, use the same screen, control, action, requirement, criterion and
test-case roles and the matching typed links. Select the evidence that
answers the reader's question and export at the intended display width.
