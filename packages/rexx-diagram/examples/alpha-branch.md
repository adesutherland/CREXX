# Branch and replay a measured graph

A branch starts from the geometry produced by `draw`. Use a drawing
directory or its `diagram.json`, an ordered edit file and a new output
directory.

```sh
crexx-diagram draw Shop/checkout-paths-revised.diagram before
crexx-diagram branch before edits.json trial
crexx-diagram replay trial/replay.json reproduced
```

This request unpins the Order publisher, moves it down by 36 points and
then pins its vertical position at 36. The other graph anchors and the
identities of the nodes and connectors are preserved.

```json
{
  "layout": "reroute",
  "edits": [
    {"op": "unpin", "id": "publisher"},
    {"op": "move", "id": "publisher", "dx": 0, "dy": 36},
    {"op": "pin-axis", "id": "publisher", "axis": "y", "value": 36}
  ]
}
```

Coordinates are in diagram points, increasing right and down. `reroute`
keeps the edited positions. `refine` reconciles the active constraints and
preferred axes. `reflow` recalculates eligible positions around the pins.

| Operation | Fields besides `op` |
| --- | --- |
| `move` | `id`, `dx`, `dy` |
| `pin` | `id`, `x`, `y` |
| `pin-axis` | `id`, `axis`, `value` |
| `unpin` | `id` |
| `unpin-axis` | `id`, `axis` |
| `above` | `id`, `upper`, `lower`, `gap` |
| `alignment` | `id`, `axis`, `first`, `second` |
| `separation` | `id`, `axis`, `first`, `second`, `gap` |
| `edge-length` | `id`, `edge`, `length`, `weight` |
| `remove-constraint` | `id` |
| `movement-weight` | `id`, `weight` |
| `prefer-axis` | `id`, `axis`, `value`, `weight`. Requires `refine`. |
| `rebind` | `id` and at least one of `source_port` or `target_port`. |
| `edge-style` | `id`, `style` |
| `edge-clearance` | `id`, `clearance` |
| `spacing` | `mode` |

Axes are `x` or `y`. A node move carries its existing pins; moving a frame
fails if a descendant has a pin on the displaced axis. Rebinding changes
named ports while retaining connector endpoint owners.

The output includes baseline and edited SVG and geometry files.
`comparison.json` lists moved nodes and frames and identifies changed
connector paths and port bindings. `replay.json` includes the original
measured geometry and ordered edits. It can reproduce the branch
without the original files.

Branching verifies that the renderer can reconstruct the measured state
before accepting the result. Use the source-level command for anchored
spans, chart marks, reporting groups, comparison drawings and geometry
with transient preferred-positioner goals. Older geometries with named
ports need explicit port definitions. To change what a shared view
shows or to publish view-local pins to an editable diagram, use the
revision-bound placement workflow described in `guide workflow`.
