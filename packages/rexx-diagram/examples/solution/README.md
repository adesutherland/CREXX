# How cREXX Diagram works

A diagram can pass every layout check and still leave its reader stuck.
Try tracing the way back from an unclear preview in the [authoring workflow](flow.diagram).
If that arrow disappears, has the process changed, or has the drawing hidden a step?

These four views import [one domain model](solution.model). They describe the
shared graph path in the source build. Each view chooses its own labels,
coordinates and ports. The model owns identities, descriptions and directions.

| View source | Question | Relationships to follow |
| --- | --- | --- |
| [Architecture](architecture.diagram) | Where is the layout computed and saved? | `project`, `request-layout`, `resolve`, then `inspect-scene` and `export-scene` |
| [Workflow](flow.diagram) | What happens if a preview is unclear? | `retry`, `recheck`, `preview`, `read-image`, then `accept` |
| [Deterministic checks](checks.diagram) | Which evidence can a command supply? | Follow each input through the named command to its question. |
| [Agent review](prompts.diagram) | How should a reviewer choose between two drafts? | Read the right column downwards. The left column supplies the evidence for each question. |

## Draw the example

From `packages/rexx-diagram` on an Apple Silicon development build, choose a
new destination. The [example test](../../tests/check_solution.cmake) copies
the editable sources, draws the views, exports four 640 px PNGs and runs the
workflow proofs, preflight, scan and assessment. It also creates two deliberately
altered inputs for comparison. Use a build with librsvg and `rsvg-convert`
so that the PNG measurements are available.

```sh
cmake -DCLI="$PWD/cmake-build-debug/bin/crexx-diagram" \
      -DOUT="$PWD/cmake-build-debug/solution-tour" -P tests/check_solution.cmake
```

For a repeatable check that removes its outputs on success, run
`cmake --build cmake-build-debug --target rexx_diagram_solution`.
The `rexx_diagram_review` target includes this check.

For a single view, work from this source directory with the current
`crexx-diagram` on your path. Use new output names on each pass.

```sh
crexx-diagram check flow.diagram
crexx-diagram preflight flow.diagram --width 640 --theme daylight --font "IBM Plex Sans"
crexx-diagram draw flow.diagram preview --placed --theme daylight --font "IBM Plex Sans"
crexx-diagram export preview preview.png --width 640
```

Read `preview.png` before looking at any scores. Then run the following on
the **drawing directory**.

```sh
crexx-diagram coverage preview --width 640
crexx-diagram inspect preview --edge retry
```

## One drawing supplies the inspector and the exports

A person or an agent in a host such as Codex edits the files and runs
`crexx-diagram`. The [launcher](../../alpha/crexx-diagram) selects a build
of the [same linked application](../../cmake/DiagramApp.cmake) for RXVM
or RXForge. It can run without an LLM.

1. The [Level L reader](../../rexx/diagram_v2_syntax.crexx) parses the
   declarations. The [Rexx model resolver](../../rexx/diagram_model.crexx)
   follows imports and selects the nodes and relationships in the view.
2. [Level B Rexx](../../alpha/diagram_alpha.crexx) chooses styles, asks for
   text measurements and [wraps labels](../../rexx/diagram_drawing.crexx).
   It calls the [native provider](../../native/diagram_rxpa.cpp) through
   RXPA, the interface between Rexx and the C++ library. The
   [engine](../../native/diagram_engine.cpp) supports Graphviz placement
   and libavoid routing. The four views deliberately pin their boxes.
3. Level B saves the resolved SVG, geometry in `diagram.json` and selected
   facts in `diagram.projection.json`. With `--placed`, the snapshot also
   contains source text. Check what it includes before sharing it.
4. The [inspector](../../alpha/diagram_assess.crexx) and
   [export command](../../alpha/diagram_export.crexx) read that drawing.
   `crexx-diagram export` can produce PNG, vector PDF or HTML Canvas
   without running layout again.

## Test the difference between a missing arrow and a bypass

Run these commands in the generated tour directory. The model separates
`exchange` for information and calls from `next-step` for the recommended
workflow. Follow only forward `next-step` relationships when asking whether
every route from the opening question to delivery goes through review.

```sh
crexx-diagram proof solution.model dominance --type next-step --direction forward \
  --from frame-task --to deliver --via review
crexx-diagram view-evidence flow.diagram retry --view-file omitted.diagram
crexx-diagram proof bypass.model dominance --type next-step --direction forward \
  --from frame-task --to deliver --via review
```

- **Baseline.** The result is `dominated`. The authoring recipe requires
  review on every path to delivery. The CLI itself allows a direct export.
- **Omitted arrow.** Removing `show retry` leaves the two boxes visible.
  The link from `review` to `revise` changes from `visible` to `absent`.
  The full model and its proof are unchanged. If the fact is missing from
  the model too, return to the source evidence.
- **Changed process.** Adding `skip` from `render` to `deliver` changes the
  result to `bypass`. The witness is `scope → validate-view → preview → skip`.
  A better layout cannot correct a faulty process.

The test also checks that each workflow stage is reachable and can reach
delivery. Reverse `consults` links associate each check family and reviewer
prompt with a workflow stage. Those links document intended use. They do
not establish that a reviewer actually performed the check.

## What the deterministic checks establish

| Command | Evidence and limits |
| --- | --- |
| `proof` and `view-evidence` | Paths in the declared model and whether a view shows, summarises or omits a named fact. Neither checks the truth of the source. |
| `check` and `preflight` | View validity and shaped label fit before SVG output. Inspect failed and unmeasured labels separately. |
| `scan` | Crossings, shared runs and nearby routes. Check [ownership](../alpha-ownership.md) before treating a common stroke as an error. |
| `assess --aesthetics` | Captions, alignment, gaps, box sizes and possible edits. The taller input in the checks view deliberately spans two rows. |
| `coverage DRAWING --width 640` | Combined scan and visual review. [Native PNG sampling](../../native/diagram_publication.cpp) from the saved SVG and geometry reports visible ink, clipping, occlusion and contrast. [Rule decisions](../alpha-assurance.md) identify gaps. Other viewers can render differently. |
| `scorecard` and `improve` | A [profile](../alpha-scorecard.md) sets explicit thresholds. [Bounded trials](../alpha-trials.md) compare candidate edits against the supplied objective and protected routes. A tie keeps the baseline. |

Read the command captions as well as the report. A long caption on a short
segment can end up far from its arrow without a finding. Here the two arrows
from `drawing` use aligned ports at 20% and 80% of its height. The example
test independently checks where the `assess --aesthetics` caption lands.

## Give the reviewing agent a question

The [review skill](../../../../.agents/skills/crexx-diagram-review/SKILL.md),
`brief --source flow.diagram`, `guide review graph` and `guide labels`
supply guidance to the host agent. The agent chooses the important route,
interprets the evidence and decides which edits to keep. Try this prompt.

> Explain to a new author what to do when a diagram is unclear. Read the
> unmarked image at 640 px first. Trace a successful delivery and a return
> for revision. Which arrow or label made you pause? Check the model and the
> inspector. Try a different composition in a copy, then polish the better
> one. Compare both at 640 px. Preserve the alternatives and explain any
> warning you keep.

For an independent reading, give a new reader only the workflow image, its
width and the intended audience. Ask **“What happens if the preview is
unclear?”** Withhold the other views, findings and expected answer. Look for
a return to editing, a new check and another preview before delivery. If a
reader misses any of those, revisit the drawing even when the report is clear.
