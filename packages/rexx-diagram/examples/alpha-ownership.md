# Check shared lines and relationship marks

Run the same assessment at the width where readers will see the drawing.

```sh
crexx-diagram assess drawing --width 640
crexx-diagram scan drawing --width 640
```

The `ownership` section identifies each decoration's relationship,
endpoint owner and expected strokes. It records the manager and reporting
branches for an organisation chart, and the directed source, port and
members of an explicit graph trunk.

- An ArchiMate assignment dot belongs to the source. A realization
  triangle belongs to the target. UML component realization and class
  generalization triangles also belong to the target. The check uses each
  stroke's direction, width for assignment dots, endpoint offsets and
  position relative to the shaft. A mark that moves away from its shaft
  still fails when its offsets move with it.
- A reporting branch must rise from the centre of the report's top edge
  to the centre of the manager's bottom edge, with at most one horizontal
  bar on the way. The report measures
  separation between bar heights and the jog of a distinct middle report
  against a one CSS pixel limit. Coincident stems can be intentional even
  when the bars split.
- A declared graph trunk must join the same source port to distinct
  targets. It must follow the recorded stem and bus before turning
  directly toward each target. Check the group's member IDs, facing port
  attachments and consistent stroke paint and width in its evidence.

Each `intended_contacts` entry names the exact pair permitted to touch.
A trunk or reporting entry also gives the shared interval in points.
Missing, detached or foreign members receive diagnostics. Other contacts
between routes, including strokes belonging to a different group, remain
subject to the ordinary scan. An unavailable measurement reports
`unmeasured` and explains which evidence was required.

The review uses retained point geometry and its optional sibling
`diagram.projection.json`. Keep the projection with an ArchiMate drawing to
retain relationship declarations when a shaft is absent. The assignment
dot's extent is a conservative geometric footprint at the requested CSS
width. Browser visibility, rendered ink contrast and SVG edits require
their own evidence.

## Apply your own thresholds

Use these metrics in a [version 1 scorecard profile](alpha-scorecard.md).

| Metric | Arguments | Value |
| --- | --- | --- |
| `symbol_structure` | Symbol ID | Issue count |
| `assignment_dot_extent` | Assignment symbol ID, delivery width in CSS pixels | Nominal dot extent in CSS pixels |
| `reporting_branch_shape` | Manager node ID | Invalid branch count |
| `reporting_bar_split` | Manager node ID, delivery width in CSS pixels | Separation in CSS pixels |
| `reporting_central_jog` | Middle report's relationship ID, delivery width in CSS pixels | Jog width in CSS pixels |
| `shared_trunk_structure` | Trunk group ID | Issue count |

For example, an assignment dot rule with `args` set to
`["@dot-branch-assistant",640]`, `op` set to `ge` and `threshold` set to
`4` requires a 4 CSS pixel extent in a 640 CSS pixel drawing.
