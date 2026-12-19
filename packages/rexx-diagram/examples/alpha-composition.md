# Compare alignment and composition at publication width

Use a retained drawing to measure position and evaluate specific source edits.

```sh
crexx-diagram draw examples/kubernetes/overview.diagram overview
crexx-diagram assess overview --width 640 --aesthetics
crexx-diagram assess overview --width 640 --guides examples/kubernetes/polish-guides.json
```

The `composition.footprint` report gives the drawing and box extents, drawing
margins, coverage and area-weighted balance. The union of eligible box
rectangles counts overlapping area once. Frames, decoration, text ink and
connector ink are outside that footprint. A single box gives no peer balance
measurement. Margins are in left, top, right, bottom order. The report uses
drawing points for editable coordinates and fitted pixels for the requested
width. `--compact` retains values and trial moves.

The `composition.edit_trials` report describes supported alignments and
gap adjustments. A linked continuation needs one peer on each side of its
reference and matching relationship roles. A parallel-branch trial needs
distinct corresponding peers and a shared connection in their neighbourhood.
A larger stagger requires two terminal branches with comparable offsets
at both ends. When moves belong together, read the array in order.
A margin trial needs two nearby exposed edges on the same guide. An equal
gap trial holds its outer boxes fixed.

Supply a guide file to assess an intended row or column at any separation.

```json
{"guides":[{"id":"provider-row","anchor":"bottom","reference":"runtime","members":["etcd"]}]}
```

Choose `left`, `centre` or `right` for a column and `top`, `middle` or
`bottom` for a row. References and members must be eligible siblings in
the same frame. Each member has a signed deviation from its reference,
and a permitted move reverses that deviation. A pinned or constrained
coordinate, swept-box obstruction, frame boundary or missing geometry
can prevent a trial. Sequence, scheduling, chart and strategy positions
with layout meaning are protected. Assessment never changes the drawing.

`composition.routing` gives direct routes for facing, collinear ports when
a detour has adequate savings and a clear candidate. For a short two-turn
step at centred ports, the independent alternatives are box-centre moves.
Where a straight UML usage qualifies, a same-side port trial can reduce
oblique arrival while keeping both box positions. The route trial checks
peer centrelines and uses conservative control bounds for curved peers.
The corridor report measures stroke gaps over the common straight span
of three neighbouring links. It identifies parallel spacing below 6 px
or adjacent gaps that differ by more than 1.5 px. Directed trunks and
organisation bars have separate ownership evidence.
Compare a redrawn trial at the same width. Captions, arrowheads, surrounding
routes and reading order still need inspection. Missing geometry is listed
under `unmeasured`.
