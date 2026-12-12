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

## How to read the report

The fitted coordinates start at the upper-left of the drawing. Caption boxes
are `[x, y, width, height]` in pixels, and route segments are a pair of points.

- `caption-crosses-branch` gives the caption box and the first segment of a
  competing route that enters its interior. The two routes start on the same
  object and serve different targets, and the caption box clears its own
  route. Check the branches and consider separate ports or another caption
  placement.
- `shared-departure` measures how much of the initial orthogonal stroke two
  branches share. A shared start makes it harder to follow their distinct
  destinations. Compare the two branches after the split.
- `small-caption-bounds` flags a fitted caption box under 12 px high as a
  prompt to read the actual export. `caption-outside-frame` flags a box
  beyond the view bounds. These use the renderer's caption rectangles.

`unmeasured_routes` lists routes outside the linear centreline checks, including
curved routes. The report covers edge captions and geometry. Review glyphs,
arrowheads, contrast, node text, other marks and the overall reading in the
exported image.
