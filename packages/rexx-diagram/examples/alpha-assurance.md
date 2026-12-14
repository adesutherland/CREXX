# How to read inspection coverage

Run `crexx-diagram rules --json` for the rule catalogue. Use
`crexx-diagram coverage DRAWING --width 640 --compact` on the chosen layout.
Read the picture at the same width before inspecting the results.

## What a report can establish

Each row names a rule and its target. A `pass` means that the named check
ran within its stated scope. A `finding` asks you to review evidence. Both
count as measured. An `unmeasured` target lacks reliable evidence. A
`not-implemented` target has no adapter or evaluator. Both stay in the
denominator and prevent a complete result. An `inapplicable` target has no
matching feature. An `excluded` check belongs to another stage or falls
outside the selected profile. Both carry reasons and stay outside the
denominator. Investigate exclusions that matter to the brief.

`assurance.measured` and `assurance.required` count decisions, including
per-object and drawing-wide decisions. They measure the review's scope.
Treating the fraction as a quality score would reward adding easy objects.
Read `coverage_complete`, `findings`, the measurement sections and the
rows together. A mark can fail a size limit and also lack the pixels for
a contrast reading. Keep both conclusions.

`preflight` checks a graph before SVG. Plain `assess` checks retained
geometry. Add `--aesthetics` for composition and PNG evidence. `coverage`
also scans paths. A reading profile can focus contact checks on a particular
walk. A selected route is still compared with its neighbours. The remaining
captions and publication marks stay in scope. An empty scan cannot prove a
path clear. A table without routes can still complete the applicable checks.

## Which evidence answers each question?

| ID | Question | Evidence and limits |
| --- | --- | --- |
| H01 | Does the picture preserve the required facts? | Declare the facts first. Use `proof`, `proof-compare` and `view-evidence` for reachability, direction, omissions and counterexamples. A single drawing cannot establish the intended facts. |
| H02 | Who owns a stroke or group? | Inspect `ownership.checks` and `intended_contacts`. Verify a reporting bar, shared trunk or compound symbol before accepting contact. Review a reporting split or central jog over 1 px and an assignment dot below 4 px. |
| H03 | Which route does the caption name? | Match each labelled edge or span by ID to `publication.associations`. Look for distance, competing geometry, clipping or missing ink. |
| H04 | Can I trace the path? | Inspect `scan.routes`, crossings, shared strokes, close runs and curve bounds. The default neighbourhood is 12 pt. `contact_exclusions` names guides, axes and owned components. For graph geometry, also inspect caption interference, near-box clearance, port departures and style loss. |
| H05 | Does the layout help comparisons? | Read `composition`, including footprint, explicit guides, inferred alignments, uneven gaps, corridor spacing and avoidable bends. Try an edit on a copy. Pins, obstacles and semantic positions constrain it. |
| H06 | Does the text fit and survive export? | `label_fit` measures centred labels in world points. `publication` samples visible text, clipping, occlusion and arrows at the requested PNG width. Default minimum extents are 8 px for glyphs and 6 px for arrowheads. |
| H07 | Does the visual hierarchy hold? | Review spacing, nominal text below 12 px, same-role variants, fill separation and contrasts. Default painted contrast limits are 4.5 for text and 3 for graphics. Confirm that important distinctions survive without colour. |
| H08 | Which positions have meaning? | `composition.status` reports the placement policy. Check time order, lanes, activation nesting, cells, chart values or common comparison positions against the source. A protected policy suppresses generic move suggestions. It cannot establish correct chronology or values. |
| H09 | Did the edit preserve the other obligations? | Use `branch`, `replay` or `improve` on the same baseline, guard important routes and compare at one width. Preserve identities, ports and pins. Reject a trial that loses required evidence. |
| H10 | Can the intended reader answer the question? | Use `guide review KIND`. Ask an independent reader to trace the normal case and one exception from the unannotated export before revealing the expected answer or the inspector results. |

## Interpreting the measurements

The caption check measures the distance from the visible text rectangle
to its own route. It uses segment bounds for bends and bounded subdivision
for curves. A lower bound above two glyph heights deserves attention.
For a gap above half a glyph height, look for another visible route less
than half a glyph height away and at least half a height closer. A nearby
unrelated rectangular node within a third of a height can also compete.
A guide has a different purpose. The two ends of the named route are
legitimate neighbours. Read the actual label before moving a line.

A clear label can still point to the wrong arrow. A short path can cross
a more important one. A minority style can be deliberate. Review these
trade-offs with the question in mind. In `aesthetics.type_peers` and
`paint_peers`, deviations require a strict majority within a role.
`delta_e_ok` compares distinct opaque fills in Oklab, where the distance
between black and white is one. The nearest-colour search stops above
128 distinct fills. It gives no universal pass mark. An authored stroke
colour and its visible contrast on a translucent guide answer different
questions.

The native sampler examines the same rendering used for PNG export.
Keep the matching SVG and geometry together. A missing file, unsupported
mark, curve uncertainty or a stroke without core pixels can leave evidence
open. Check a delivered PDF, Canvas or a different SVG viewer separately.
