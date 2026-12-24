# Library study room booking

This fictional service lets a library member choose a time, review it and confirm a
booking. Confirmation checks that the time is still free. If another member
took the slot during review, the service offers a return to slot selection.

[booking.model](booking.model) records the screens, controls, actions,
requirements, acceptance criteria and test cases once. The four diagrams in
`views/` select facts from that file for screen flow, wireframe, requirement
trace and coverage. Each view owns its positioning and styling. Edit
`ac-check-slot` in the model and redraw the requirement trace and coverage
matrix to see the same criterion label in both.

## Model vocabulary

[booking-vocabulary.model](booking-vocabulary.model) defines the custom
types through the same `model 2` syntax as the booking facts. Another model
can import that vocabulary with `use` and give its own facts stable IDs.
`screen` and `control` describe what the user sees or uses. The built-in
`action` represents work the application performs.

| Link | Direction | Meaning |
| --- | --- | --- |
| `contains` | Screen → control | The screen presents the control. |
| `navigates` | Screen or action → screen or action | A permitted next step. The label can identify an event or outcome. |
| `depends-on` | Action → action | The source action requires the target as a prerequisite. |
| `specifies` | Requirement → criterion | The criterion states an observable acceptance condition for the requirement. |
| `satisfies` | Action or control → criterion | The model traces the criterion to the element intended to fulfil it. |
| `verifies` | Test case → criterion | The model declares a test case that covers the criterion. The case description identifies the expected result. |

The verification links are declarations of test coverage. Test runs
and results require separate evidence.

On a declared `relationship` or `containment` type, optional
`from-types` and `to-types` fields accept a node type ID or a quoted,
space-separated list of accepted IDs. IDs resolve in the scope of the type
declaration, including explicitly qualified imports and built-in node types.
Omitting a field permits any node type at that endpoint. The lists constrain
the written `from` and `to` even for symmetric relationships. The model
reader reports a wrong endpoint type at the endpoint reference and includes
the location of its type constraint. `model` exposes these constraints as
`from_types` and `to_types` arrays when declared.

## Try the model and its variants

From the installed `Booking` directory, use the sibling executable.

```sh
tool=../bin/crexx-diagram
"$tool" model booking.model
"$tool" draw views/screen-flow-polished.diagram screen-flow
"$tool" export screen-flow screen-flow.png --format png --width 640
```

In the baseline model, every `navigates` path from `choose-slot` to
`save-booking` goes through `validate-slot`.
`depends-on save-needs-check` states the prerequisite independently.
`ac-retry` has implementation evidence through `offer-retry` and no
declared test case in the baseline.

- [booking-broken.model](booking-broken.model) adds `bypass-check` from
  `review-booking` to `save-booking`. Follow `open-review` and then
  `bypass-check` to reach the save action without the check.
- [booking-repaired.model](booking-repaired.model) retains the checked route
  and adds the `test-retry` case and its `retry-flow` verification link.
  In a working copy of the broken model, remove `bypass-check` and add those
  two declarations to reproduce the repaired facts.

```sh
for model in booking.model booking-broken.model booking-repaired.model; do
  "$tool" proof "$model" dominance --type navigates --direction forward \
    --from choose-slot --to save-booking --via validate-slot
done
"$tool" proof booking.model coverage --type verifies --direction reverse \
  --source-type criterion --target-type test-case
"$tool" proof booking-repaired.model coverage --type verifies --direction reverse \
  --source-type criterion --target-type test-case
```

The direction changes halfway through the impact trace for a requirement.
First find its criterion. Then follow the incoming implementation and
verification links to the availability action and the two declared tests.

```sh
"$tool" proof booking.model impact --from req-available --type specifies --direction forward
"$tool" proof booking.model impact --from ac-check-slot --type satisfies --type verifies --direction reverse
```
