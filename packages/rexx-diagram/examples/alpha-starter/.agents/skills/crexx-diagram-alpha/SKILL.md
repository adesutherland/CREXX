---
name: crexx-diagram-alpha
description: Select strategy views and proofs, draw and inspect cREXX diagrams in the Apple Silicon starters, and export them offline.
---

Work in the starter project. Its sibling `../bin/crexx-diagram` is the
installed tool. Use the bundled command even when another copy is on PATH.
Run its help to discover the commands supported by this build.

For a strategy decision run `../bin/crexx-diagram guide suite`, then
`../bin/crexx-diagram guide suite CASE` for the closest case. Use its
questions and the fictional Referral examples to choose the smallest
suite supported by this build. Say which source facts and IDs the views
must preserve, which alternatives add little to the decision and which
missing facts could change it. Use `guide strategy` for template names and
`proof FILE strategy` to inspect the authored links and gaps in a full model.

Read `../bin/crexx-diagram guide KIND` using the kind in the diagram header.
Apply its wording check to every title, caption and label. Use `guide labels`
to repeat just that check offline. For a first drawing, try `first.diagram`
in Referral. For another view substitute its filename in the Shop example below.

To compare current practice with a proposal, use `guide strategy-comparison`
and the Referral starter’s `strategy.diagram`. Give every topic, current
practice and proposal in a row the same ID. Lead with the decision that
matters to the reader. Check qualifiers against the source. Use
`inspect DRAWING --mark ID` to check the row and read it across at 640 px.

To explore order across workstreams, use `guide strategy-roadmap` and
the Referral starter’s `roadmap.diagram`. Reuse the comparison IDs where
they apply. Check what starts now and what follows. A blank horizon means
no work is listed. The order alone cannot establish dates, dependencies
or commitments.

1. Run `../bin/crexx-diagram check checkout-paths.diagram`. The view selects
   facts from the adjoining model files. A source diagnostic gives the
   author a place to start correcting an edit.
2. Run `../bin/crexx-diagram draw checkout-paths.diagram drawing`. Use a
   fresh output directory for each iteration so comparisons remain possible.
3. Run `../bin/crexx-diagram inspect drawing` to read the overall geometry.
   For a question about a handoff, read the model IDs, select the relevant
   connector and run `../bin/crexx-diagram inspect drawing --edge ID`.
   Quote the actual endpoint IDs and the measured evidence in your answer.
4. Run `../bin/crexx-diagram export drawing checkout.png --format png --width 640`.
   Read the PNG at the intended width and show it to the user. Distinguish
   measured findings from any suggestions based on how the drawing looks.

To try an edit, copy the source files together to preserve relative imports.
Edit the copy, run the checks again, and compare the same route at 640 px.
Read each edge's `dogleg` advice even if there is no collision warning.
For a column try equal widths, for a row equal heights. Preserve pins and
meaningful ports. Compare the same style first, then judge the curves.
Explain any deliberate exception. Regenerate the final image with the tool
and link the editable view. Identify any separate slide or external artwork
and say which rendering you inspected.
