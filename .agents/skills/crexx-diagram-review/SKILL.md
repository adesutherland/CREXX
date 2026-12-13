---
name: crexx-diagram-review
description: Choose a cREXX diagram for a reader’s purpose, inspect the rendered figure at publication size and compare edits using the guidance for that view.
---

Start with the decision the reader needs to make. Recover the audience, purpose and any requested notation from the commission or source. For an open choice run `crexx-diagram brief --purpose "…"` or `crexx-diagram guide kinds`. Compare plausible views by asking which marks will carry the answer. Ask the user only when the available evidence leaves a consequential choice unresolved.

For a strategy decision, run `crexx-diagram guide suite` and then `crexx-diagram guide suite CASE` for the closest case. Use its questions to choose the smallest set of supported views and proofs. Explain which decision each choice serves, which source facts and IDs it preserves and why other candidates can be omitted.

For an existing source run `crexx-diagram brief --source FILE`. Follow its `review_command`. For a new drawing, use `crexx-diagram guide review KIND` for the selected view’s composition, polish and preservation rules, and `crexx-diagram guide syntax KIND` for the language and a runnable example. Check the source with `crexx-diagram check FILE`, then render with `crexx-diagram draw FILE OUT`. The output includes the editable source, brief, reading profile, SVG and matching geometry.

For a v2 shared-model view, run `crexx-diagram model FILE --projection` to see
the selections and local overrides. Use `query FILE between A B` for the
relationships behind a collapsed boundary. Choose summaries using the reading
question and the member IDs. Before adjusting placement, choose the model
node and relationship IDs the reader needs. Run
`crexx-diagram view-evidence VIEW ID... --view-file OTHER --question "..."`.
Compare the direct marks and summary arrows across the supplied views. A
summary can answer a question about a transfer while concealing the component
that makes it. Follow the returned mark IDs into the drawing at publication
width. After drawing, inspect `diagram.placed` for actual
positions and authored requests. Use `place-edit` with that drawing to nudge
or adopt an axis in the view, then redraw and compare at the same width.
For an edit to the authored shared graph, keep the starting view and drawing.
Edit a separate copy of the view DSL. Submit it with
`crexx-diagram view-edit SOURCE BEFORE/diagram.placed CANDIDATE`, read the
source diff, then draw SOURCE into a new output directory. A rejected edit
preserves SOURCE. Use `placed-replay` to recover a prior drawing, and the
saved `inputs/` to recover its authored sources.
For two authored versions of the same view, use
`compare BEFORE/diagram.json AFTER/diagram.json OUT --view-edit` to see
changed, added and removed marks.

For a question about change impact, unreachable steps, a mandatory checkpoint
or missing verification, use the [graph proof skill](../crexx-diagram-proofs/SKILL.md)
with the installed Apple Silicon alpha. It identifies the model facts behind
the result. Select the witness IDs in a view if the reader also needs a diagram.

For a publication-format comparison, draw once and export each format from
that directory with `crexx-diagram export DRAWING FILE --format png|pdf|canvas --width 640`.
Read the SVG and the actual output side by side at the requested CSS width.
Rasterize the PDF page at 96 dpi for that comparison. In the HTML Canvas,
select a visible mark and check its ID against the inspector at a second
viewport width. Use the authored view for changes to the diagram.

**Choose the composition.** Read the unannotated drawing at its intended size. Answer the main question, then trace a plausible competing route, or check a second item, category or value. Use the brief to decide what deserves space. If the hierarchy is unclear, try a different arrangement and keep the source of the one that best serves the reader.

**Polish the selected drawing.** Read that version again, then run the ordinary inspector at the same display width.

```sh
crexx-diagram assess OUT/reading-profile.json OUT/diagram.svg OUT/diagram.json --width 640 --hints
```

Use the actual publication width in place of 640. The report returns the relevant review rules together with design suggestions, appearance observations and any failed or unmeasured checks. Inspect the named marks and the evidence behind each finding. A contrast minimum locates the weakest sampled ink. The count below threshold helps distinguish a single joint from a faint stretch of line. With an empty profile path, the assessment includes all eligible relationships.

Read every `review_prompts` entry even when all checks pass. For a `connector-dogleg`, compare the centres of the ports. If the pins permit it, try matching box widths for a column or heights for a row. Keep the style constant for this trial. Judge curves separately against the style guide, traceability and label clearance. Explain any step kept for spacing or meaning.

Try a source edit that preserves the facts and respects the view’s positioning rules. Where geometry is editable, `alignment_review.edit_trials` gives the order of proposed moves and competing alignments. Use `--guides FILE` to track an intentional reference. For routed-graph optimisation, give `improve` the purpose, priority edge IDs and a rationale, and protect other important routes. Use `inspect --edge ID` for a routed edge or `inspect --span ID` for an authored relationship. Use the full assessment or `--aesthetics` for detailed evidence.

Compare the unannotated control and trial at the same width and thresholds. Give a fresh reader the primary purpose before the secondary question, without scores or version labels. If those tasks favour different drawings, record the trade-off and choose for the intended audience. Recheck any new findings and explain deliberate exceptions or disagreement. The [package guide](../../../packages/rexx-diagram/README.md) documents the commands and the replayable examples.

Apply the wording review in `guide review KIND` to all visible copy. Make all layout and styling changes in the editable source. Regenerate and deliver its unaltered native export with the source. For an unsupported effect, describe the limit and show the closest native result. After the user accepts the base you may offer a wider composition or artistic redraw. Wait for their explicit request, keep the native original and review and label any derivative separately.

When the graph inspector flags a crowded connector group, follow its notation-specific comparison guidance and ask the reader to trace the two closest routes independently.
