# Review a drawing at delivery width

From the bundled `Shop` workspace, use new output paths to draw the original
and revised Checkout views. Both views use the same model.

```sh
../bin/crexx-diagram draw checkout-paths.diagram original
../bin/crexx-diagram draw checkout-paths-revised.diagram revised
../bin/crexx-diagram assess original --width 640
../bin/crexx-diagram assess revised --width 640
../bin/crexx-diagram export original original.png --width 640
../bin/crexx-diagram export revised revised.png --width 640
```

Follow Order handler to Order publisher and then Kafka. Separately, follow
Order handler to Money arithmetic. In `original`, the report identifies both
captions by relationship ID. The `dispatch` caption crosses the `price`
route, and the `price` caption crosses the `dispatch` route. The two routes
also share about 55 px of departure from `handler`. The `revised` view sends
pricing out of the south port while the publication path goes east. At the
same width, the report clears those findings. Read both exported images at
640 px and check that each arrow and caption answers the intended question.

Use `inspect DRAWING --edge ID` to look up ports, labels and alignment advice
for a reported relationship. Use `guide labels` when reviewing wording. If
you change the view source, draw to a new directory and repeat the comparison
at the intended width. You can also assess the `diagram.json` directly. Width
defaults to 640 px, and a successful report can contain findings.

## Short reports for agents

Start with `crexx-diagram assess DRAWING --width 640 --compact`. It runs
the same deterministic checks as the full report. It keeps every finding,
including the kind, IDs, measurements and trial values. It omits explanatory
sentences, routine observations and empty lists when coverage is complete.
If `coverage_complete` is false, read the lists of unresolved IDs before
drawing conclusions. Use the full report to investigate a finding or
compare the measured gaps on two drawings.

The command builds JSON locally. The `kind` field is the stable issue code.
Suggestions are fixed Rexx messages with values from the measurement.
An agent can choose an edit from the evidence without parsing that prose.

## Space beside a box

`edge-near-node` identifies a sustained pass along a side of a box that
the connector bypasses. Look for `relationship`, `node`, `side`, `gap_px`
and `parallel_px`. At the selected width, trace the named edge and judge
whether the spacing makes it look attached to the box.

* The check uses the rendered path, including rounded and flowing sections.
  It joins consecutive chords in one direction with a slope of at most
  1 in 10 relative to the side. The overlap must span at least three times
  the connector label size. Terminal boxes, shared trunks and reporting
  groups are excluded. It uses box bounds for custom shapes.
* `gap_pt` subtracts half of each stroke from the centreline distance.
  The native label size is 12 pt. A gap under 0.75 times the label size
  gives a warning. A gap from 0.75 to below 1.25 times merits review.
  These are design heuristics. The full `parallel_clearances` list shows
  nearby runs within three label sizes, including passes that look clear.
* `trial_clearance_pt` aims for 1.5 label sizes of visible space, rounded
  up after allowing for the strokes. If another box restricts the channel,
  `blocking_node` identifies it instead. This local estimate does not
  guarantee that the router can meet a request or that a caption will fit.

In a shared graph view, edit the existing `show` or `summary` for the
relationship. For example, append `clearance=20` to the `show reuse-details`
line in a copy of Clinic's `desk-proposal.diagram`. Keep the existing
ports and label. This setting specifies a minimum centreline distance
from unrelated node boxes in logical points, from 8 to 512 inclusive.
For a comparison edit the underlying view using the original relationship
ID. Check the new route and neighbouring arrows in the exported PNG.

## How to read the report

The fitted coordinates start at the upper-left of the drawing. Caption boxes
are `[x, y, width, height]` in pixels, and route segments are a pair of points.
`route_count` counts all graph edges. `measured_route_count` counts edges
with supported rendered paths, and `linear_route_count` counts the subset
that uses only lines.

- `caption-crosses-branch` gives the caption box and the first segment of a
  competing route that enters its interior. The two routes start on the same
  object and serve different targets, and the caption box clears its own
  route. Check the branches and consider separate ports or another caption
  placement.
- `shared-departure` estimates how much of their initial path two branches
  share. It follows coincident straight segments and identical emitted cubic
  commands until the routes split. Compare the two branches after the split.
- `small-caption-bounds` flags a fitted caption box under 12 px high as a
  prompt to read the actual export. `caption-outside-frame` flags a box
  beyond the view bounds. These use the renderer's caption rectangles.

The centreline check subdivides rendered cubic Bézier commands to a deviation
of at most 0.125 px per axis at the requested width. Shared curved lengths
use the resulting chords. Unsupported commands, malformed paths and paths
that exceed subdivision limits appear in `unmeasured_routes`. When a cubic
could touch the edge of a caption within the deviation bound, or a required
route is unavailable, the caption's relationship appears in
`unresolved_caption_relationships`.

For a drawing with a matching `diagram.projection.json` sidecar, the review
compares each projected role with the resolved role and stroke recorded in
`diagram.json`. `edge-style-mismatch` identifies a lost role or wrong stroke.
`edge-hierarchy-collapsed` flags an intended role drawn in the same colour as
the default stroke. `edge_style_observations` also gives the contrast ratio
against the canvas and the default connector colour. An opaque stroke below
3:1 against the canvas yields `low-edge-contrast`. For transparent drawings
the report identifies its assumed white background.

Read `coverage_complete` alongside `findings`. The individual completeness
flags identify gaps in route, caption or style evidence. Older or standalone
geometry can still yield measurements, with missing authored or resolved
colour evidence named in `unmeasured_style_edges`. Inspect glyphs, arrowheads,
stroke visibility over other fills, and the overall reading in the export.
