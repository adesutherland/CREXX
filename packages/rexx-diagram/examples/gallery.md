# Offline diagram gallery

The public command includes the maintained examples. The output directory
must be new and its parent must exist.

```sh
crexx-diagram gallery "Diagram gallery"
crexx-diagram gallery "Checkout architecture" --section c4
```

To test edited examples, pass their directory before the new output directory.
Open `index.html` from the output directory. Every drawing has links to its
editable source, measured geometry, reading brief and 640 px assessment.
The gallery works from local files. The editable copies under `sources/`
include the model imports and chart definitions needed to redraw them.

Use `--section uml`, `business`, `c4`, `palette` or `shared` to generate one
section. The [corpus](gallery-corpus.json) fixes the authored examples,
expected notation and named ArchiMate views. It includes all fourteen UML
views, seven C4 views of Astronomy Shop, the original business examples,
the five Palette starters, standalone and embedded charts, and the Shop
and Booking shared views. The plain checkout and swimlane drawings are
shown at the same scale. The selected activity and state transitions have
links to alternate route styles and editable variants.

The command checks and draws each source through the regular CLI. It
checks C4 relationship IDs, endpoints, arrow directions and visible
captions against the corpus. Each assessment uses the same 640 px width
and includes [publication evidence](alpha-assess.md), [ownership](alpha-ownership.md)
and [composition](alpha-composition.md). Read the coverage fields before
comparing findings, especially on thin strokes in a wide view.

The driver writes the index only after checking every case. If a case fails,
the output directory contains the files produced up to that point for
diagnosis. Use a new output directory for the next run.
