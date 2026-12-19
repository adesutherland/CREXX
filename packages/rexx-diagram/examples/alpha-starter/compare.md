# Compare two versions of a workflow

Use two editable `diagram 2 graph` views for a side-by-side comparison.
For a written summary, use `guide strategy-comparison`. To compare what
the full models permit, run `proof-compare`.

1. Import each model in its own view. Give each `view` a short `label`
   for its panel heading. Keep a shared node's ID, size and relative
   position stable. Use the same pins and widths for the shared set.
   A common translation is fine. Use matching connector style and spacing.
2. Name the difference on its route even if colour is unavailable.
   Try `show reuse-details style=warning label="Repeat riders only"`.
   A thicker stroke marks a relationship present in only one panel or
   one whose endpoints or arrowhead changed. The difference is between
   visible selections. Verify changes against the full models.
3. Check and draw each view. Then compare them with an optional title and
   note. This example runs from Clinic.

```sh
crexx-diagram compare current.diagram proposal.diagram pair --theme lagoon --font Helvetica --title "Can a repeat rider skip pickup confirmation?" --note "How would the desk spot a changed pickup point before assigning a ride?"
crexx-diagram inspect pair --edge after.reuse-details
crexx-diagram assess pair --width 1280
crexx-diagram export pair pair.png --width 1280
```

Use `before.ID` and `after.ID` with inspect. Both original projections are
under `panels` in `diagram.projection.json`. The first and second panels use
the same bounds, including space for an extra route. Neither source changes.
Retain the command with the views. At 640 pixels total width, check label
size. If needed, also deliver the two individual 640 px exports.

Keep the native PNG unaltered. After the user accepts it, offer wider
artwork or a redraw only as a separate option. Wait for their request.
