# Compare bounded routing trials

Start with a reader's question. Draw the view, then assess and scan at the
width where the reader will use it. Use the report and the relationship IDs
to choose the smallest objective that answers the question.

```sh
crexx-diagram draw Shop/checkout-paths-revised.diagram checkout
crexx-diagram assess checkout --width 640 --compact
crexx-diagram scan checkout --width 640
```

Save the following task as `dispatch-task.json`. The objective concerns the
order dispatch route. The second route is the independent pricing branch.
A growth allowance of zero protects its current length.

```json
{
  "version": 1,
  "task": "Trace Order handler to Order publisher while preserving its route to Money arithmetic.",
  "intent": {
    "purpose": "Explain how orders reach Kafka",
    "rationale": "Distinguish publication from price calculation",
    "priority_path": ["dispatch", "emit"]
  },
  "objective": {"metric": "route_length", "id": "dispatch"},
  "protect_routes": {"price": 0}
}
```

```sh
crexx-diagram improve checkout trial --task dispatch-task.json --width 640 --limit 6
crexx-diagram replay trial/selected/replay.json reproduced
```

The optional `intent` records the reader's purpose, the rationale and the
priority path. You may add an audience and `"kind":"graph"`. The command
checks that each relationship leads to the next and that the objective
is on the path. For arrival separation it checks the target node.

Use a measured drawing directory or its `diagram.json`. You can also pass a
shared graph source and choose its appearance with the drawing options.
Trials use the same geometry and edit operations as
[branch](alpha-branch.md). If the branch renderer cannot reconstruct a
geometry, use the source-level placement workflow.

| Objective | ID | Selection |
| --- | --- | --- |
| `route_length` | Relationship | Minimise rendered centreline length in points. |
| `routing_detour` | Relationship | Minimise excess length over the straight distance between its attachments. |
| `arrival_separation` | Node or frame | Maximise the smallest gap between tips of at least two incoming connectors. |

Length trials try moving the target halfway toward the source along each
unpinned axis and rebinding the target to a nearby port. Arrival trials
try one side of the target at a time, keeping the approaching branches in
order. Set `--limit` from 1 to 16. Each candidate starts on the same baseline.

Supply `candidates` in the task when inspection suggests a particular edit.
Each entry is an ordered [branch request](alpha-branch.md). For example,
these requests compare one rebind with the unchanged graph.

```json
"candidates": [
  {"edits": [{"op": "rebind", "id": "dispatch", "target_port": "west"}]},
  {"edits": []}
]
```

Read `decision.json` for each request, its measured value and bounds, the
status and reason, and the selected index. Index 0 keeps the baseline, and a
tie keeps the earlier drawing. Curved length uses lower and upper bounds
from `scan`. Selection requires an improvement beyond the uncertainty.
An unresolved contact on a changed route leaves the trial incomplete.
Baseline and selected contact coverage are recorded in the decision.

Meaning, existing pins and constraints, measured findings, and route
contacts guard the decision. `protect_routes` adds length-growth limits
in points. Supply `--profile PROFILE.json` to preserve passing path checks
from the same [assessment profile](alpha-assess.md), at the same width.
Look at rejected and incomplete trials when deciding whether to adjust the
edit, use a different objective or inspect the drawing yourself.

Open `comparison.svg` to overlay the measured route or arrivals in a common
world viewport. Read the full drawings in `baseline` and `selected` at the
requested width. Each includes its assessment and scan. Use
`selected/edits.json` with the baseline for further branching, or replay the
selected result from `selected/replay.json`. Original inputs stay intact.

To try automatic connector clearance on a shared graph, omit `--task`.
That workflow continues to emit an editable view source and a placed replay.
