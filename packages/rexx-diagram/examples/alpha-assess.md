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
also share the first 54.5 points from `handler`. The fitted pixel length
depends on the font and the resulting view width. The `revised` view sends
pricing out of the south port while the publication path goes east. Its
fixed widths put both pricing ports at x=64 pt, even if the font changes.
At the same width, the report clears those findings. Read both exported images at
640 px and check that each arrow and caption answers the intended question.

Use `inspect DRAWING --edge ID` to look up ports, labels and alignment advice
for a reported relationship. Use `guide labels` when reviewing wording. If
you change the view source, draw to a new directory and repeat the comparison
at the intended width. You can also assess the `diagram.json` directly. Width
defaults to 640 px, and a successful report can contain findings.

## Check labels before drawing

In a copy of `Referral/first.diagram`, replace the booking declaration with
`component booking label="Clinical intake team" width=124`. Save the copy
as `fixed.diagram`. Save a second copy as `automatic.diagram` with only
`width=124` removed. From the Referral directory run

```sh
../bin/crexx-diagram preflight fixed.diagram --font Menlo --width 640
../bin/crexx-diagram preflight fixed.diagram --font Helvetica --width 640
../bin/crexx-diagram preflight automatic.diagram --font Menlo --width 640
../bin/crexx-diagram draw automatic.diagram corrected --font Menlo
../bin/crexx-diagram assess corrected/diagram.json --width 640
../bin/crexx-diagram export corrected corrected.png --width 640
```

`preflight` lays out a graph and reports `phase=before-svg`. It writes no
drawing files. With the named Mac fonts available, the first report flags
`node-label-overflow` on `booking`. Look at the resolved family, required
width, overflow on each side and suggested trial width. The Helvetica
control fits the fixed box. Automatic sizing reserves at least 12 points
on either side and uses a 104-point minimum. Explicit sizes and pins stay
in force. A wider box can move other objects during layout.

To keep the original 124-point box, use the supplied `wrapping.diagram`.
It adds `wrap=balanced` to the booking declaration. Run

```sh
../bin/crexx-diagram fonts
../bin/crexx-diagram preflight wrapping.diagram --font Menlo --width 640
../bin/crexx-diagram draw wrapping.diagram wrapped --font Menlo
../bin/crexx-diagram export wrapped wrapped.png --width 640
```

Check `label_fit.wrapped` for “Clinical” above “intake team”. Try the
same commands without the font override to compare IBM Plex Sans.
The output width scales the diagram after layout. Changing it alone
does not change the line breaks.

Read `label_fit.unmeasured` and `custom_text_nodes` before drawing conclusions.
Fit covers centred node labels, including wrapped blocks. A viewer can substitute a font.
Check the final export at the requested width. Standalone Service graphs
use their own appearance and reject preflight style overrides.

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

## Alignment, spacing, type and colour

Run the extended review on the same drawing and width as the export.

```sh
crexx-diagram assess original --width 640 --aesthetics
crexx-diagram assess revised --width 640 --aesthetics --compact
```

- `box-guide-drift` identifies three neighbouring boxes with a common strip
  and two matching centre or edge coordinates. The signed offset says how
  far the third box is from the guide. Check `pinned_axis` before considering
  a move. `aesthetics.alignment` also lists exact guide pairs.
- `uneven-box-spacing` gives consecutive edge gaps along a row or column of
  three boxes. `aesthetics.spacing` adds their fitted bounds. Other sibling
  marks and frames can interrupt a run. `box-size-outlier` compares width or
  height with the median of same-shape siblings, using three or more peers
  and allowing for variation in the group. The layout review excludes
  notation markers and scaffolding such as dated Gantt marks.
- `crowded-connector-ports` lists competing arrivals or departures from the
  same node within 8 px, with both endpoint coordinates. For straight
  orthogonal tracks that overlap over at least 36 pt, `close-connector-tracks`
  and `shared-connector-track` report the gap after subtracting half of both
  strokes and the fitted extent of the overlap. The review recognises
  [verified shared segments](alpha-ownership.md) within the common interval.
- `aesthetics.typography` gives nominal rendered family, weight and fitted
  font size for node labels, text runs, frame titles and connector captions.
  `small-nominal-type` flags sizes below 12 px. `aesthetics.paint` gives body
  fill, outline, text paint and contrast ratios. `low-text-contrast` flags
  a nominal ratio below 4.5:1 against the label's background. Caption
  contrast uses the renderer's halo colour.

The optional `aesthetics` object names incomplete track, box, mark and paint
measurements. Nonorthogonal and curved pieces can leave the straight-track
review incomplete even when the caption review measures their routes. Use
the PNG at the same width to check actual glyph ink, clipping, arrowheads
and the effects of overlapping or transparent marks.

## What survives at the delivery width

Use `assess DRAWING --aesthetics --width 640` on an exported drawing with
its original SVG. The common [composition review](alpha-composition.md)
reports possible edits. The separate `publication` result samples the same
librsvg/Cairo rendering used for PNG delivery. Its transparent areas are
read against white. It cannot certify how an external SVG viewer,
PDF reader or browser will resolve the same fonts.

Read `publication.checks` for glyph height, maximum arrow dimension,
text contrast and graphic contrast. Defaults are 8 px, 6 px, 4.5 and 3.
Each mark has its own measurement. The minimum of the measured marks is
reported for each check. Full reports include alpha-weighted pixel areas
for isolated, clipped and visible ink. Compare them to distinguish
clipping from overpainting and from text protruding beyond a box.
The review tolerates subpixel variation and normal arrow-tip contact
with an outline. Overpainting above 0.75 pixel and 15% of an arrow's
clipped area, or 3% for text, produces a covered-mark finding.

Contrast compares the final image with the same mark hidden. It uses
the 90th percentile ratio among pixels with at least half coverage
to reduce the influence of antialiasing. This is a reading aid.
Inspect weak patches, patterns and transparent backgrounds directly.
Small strokes can have no such pixels. Check `publication.unmeasured`
for these cases, missing glyphs, substitutions and mismatched text.
Incomplete evidence stays explicit even when a different mark fails.
Oversized or unsupported input, absent SVG and unavailable renderer
produce an unmeasured result. The sampler accepts the native export
dialect up to 2 MiB, 256 marks and 4 megapixels with additional work
limits for isolated crops. A mismatched drawing can fail export validation.

For each labelled edge or notation span, `publication.associations`
compares visible glyph bounds with the actual segments of its route.
`caption-association` can identify a gap over two glyph heights, a
competing route or an unrelated box. Read the owner, reason and gap
bounds before deciding whether to move the label or change the layout.
Corners, loops and curves use the same test. Review unresolved bounds
at the export width. Run `guide hazards` for scope and exceptions.

Use `coverage DRAWING --width 640` to combine the extended review and
route scan. In both full and compact output `assurance.rows` records
the applicable rule, target and disposition. A path's geometry, caption
and visible ink have separate results. The original `caption_count` and
`caption_measurement_complete` fields cover graph rectangles only.

## Scan routes and a reading path

```sh
crexx-diagram scan revised --width 640
crexx-diagram scan revised --path handler publisher --width 640
crexx-diagram assess revised --profile reading-profile.json --width 640
```

`scan` reports routed edges and visible notation spans. Each selected
route has its endpoints, rendered length and excess over direct distance.
Cubic lengths use the subdivided chord sum. `arc_length_bounds_pt` gives
the chord sum and the total length of the corresponding control polygons,
which enclose the arc length. Use
`--path SOURCE TARGET` to select a directed path with the fewest
relationships. A version 1 reading profile can name a specific ordered
path by relationship IDs. An empty profile path selects the whole drawing.

Crossings and shared centrelines retain the two route IDs and fitted
coordinates. The scan bounds the separation of the cubic pieces from
their chords. `curve_gaps` gives a near miss when the whole distance
interval lies within the requested range and above zero. It names
intervals that straddle the range threshold or include possible contact.
Possible curve contacts, internal joins and missing paths remain
unmeasured. Nearby
orthogonal tracks require at least 36 pt of common run. Use `--near-pt`
to change the centreline distance from its default of 12 pt.

A profile compares selected routes with competing routes. Its
`max_crossings` and `max_shared_stroke_px` thresholds can fail on
definite measured contacts. Incomplete evidence below the threshold
yields `unmeasured`. Shared dashed centrelines are reported without
claiming shared ink. Verified trunk contacts are excluded from the
shared-ink threshold. The profile's optional viewport height further
constrains scale. Supply the matching SVG for glyph, arrow and rendered
contrast measurements. `contact_budget_exhausted`
indicates that the scan stopped collecting contacts at its bounded
comparison or evidence limit.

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
  object and serve different targets. With `--aesthetics` the check also
  tests other routes (`caption-crosses-route`), even when the label masks
  its own line. On a two-way loop, `loop-caption-on-line` asks you to
  check that both captions still read with the intended arrows. Try two
  parallel horizontal tracks. Recheck each arrow and the return path.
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
flags identify gaps in route, caption or style evidence. Check
`label_fit.unmeasured` for missing text runs or glyphs. Older or standalone
geometry can still yield measurements, with missing authored or resolved
colour evidence named in `unmeasured_style_edges`. Inspect glyphs, arrowheads,
stroke visibility over other fills, and the overall reading in the export.
