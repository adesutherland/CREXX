# Inspector regression matrix

Build and run the deep qualification in the configured macOS diagram build.

```sh
cmake --build packages/rexx-diagram/cmake-build-debug --target rexx_diagram_matrix
```

The [cREXX fixture generator](../tests/inspection_matrix.crexx) writes geometry
and graph sources from fixed coordinates. The [runner](../tests/check_inspection_matrix.sh)
uses the public `crexx-diagram` launcher and checks reports by kind, IDs,
measurements and evidence status. It takes absolute paths to the launcher,
RXVM and linked generator. Pass `smoke` for three geometry cases and the narrow
and wide rightward drawings. Pass `deep` for the full matrix. The same fixture
generator can exercise a relocated RXForge launcher.

The caption rectangle spans `[75,95]` by `[40,50]` points in a 180-point
square. The test selects all valid pairs of four directions, three rendered
path shapes and four contact regimes in 16 cases. The rectangle interior is
open. A straight segment at `y=40` is a clear boundary touch. A cubic whose
apex reaches `y=40` has a possible touch within the deviation bound and must
leave the caption unresolved. The same cubic peaking at `y=41` enters the
rectangle decisively. A separate unsupported path preserves the branch ID
in `unmeasured_routes` and the caption ID in `unresolved_caption_relationships`.

Translation moves the geometry and view box together. The fitted rectangle
and route IDs remain invariant. Reflection and axis exchange change the
expected bounds by known amounts. With a 10-point caption, delivery widths
of 215, 216 and 217 pixels exercise just below, exactly at and just above
the 12-pixel caption threshold. These cases use geometry and leave rendered
publication evidence to the authoring cases.

The authored graphs pin two 104-point boxes and preserve their facing ports.
The narrow rightward and leftward routes displace the long caption. The
vertical routes, a 150-point horizontal route and a shorter label in the
original gap are controls. Offset boxes yield a real elbow in square mode
and cubic commands in rounded mode. The flowing route past a queue box is
a readable detour. The test checks the route form and caption association
through `draw`, `inspect` and `assess --aesthetics`. An isolated geometry
file must retain the caption ID and show that publication evidence is missing.

The runner removes the definite branch-interference finding from a copy of
the public report. The same finding gate must reject the changed report
even with both routes still measured. This exercises loss of a detection
at the report boundary without a production switch. These deterministic checks
complement the [publication checks](alpha-assess.md) and image-only reading.

## Extending the framework

Start with the [hazard catalogue](alpha-assurance.md). A new drawing should
usually need a new example or a better classification of an existing mark.
A new deterministic rule needs a reproducible failure, a measurable
quantity and an example where the similar-looking feature is intentional.

1. State the reading error and the independently expected result. Give the
   expected owner IDs, limits, units and allowed exceptions. Identify which
   check should expose the error and what would count as missing evidence.
2. Choose the smallest relevant set of factors. Include the layout's
   direction, mark and route families, declared ownership, position policy,
   width and evidence source. Keep material triples such as curved path,
   near contact and missing ink. Avoid combinations the notation cannot use.
3. Make a bad case, an acceptable neighbour and a missing-input case.
   Reverse or reflect only when the semantics permit it. Moving the origin
   must leave distances unchanged. Changing width can cross a pixel threshold.
   A time axis, reporting bar or matrix column cannot be freely rotated.
4. Register the rule in [diagram_assurance](../alpha/diagram_assurance.crexx).
   Enumerate targets from the drawing or other independent contract. Index
   observations by owner. Neither an absent finding nor a skipped routine
   is evidence of a pass. Check full and compact output and mutate a result
   to demonstrate that the test would catch a broken detector.
5. Add the notation to the [palette gate](../tests/check_inspector_palette.cmake).
   It reconciles the advertised selectors with independently stated route,
   caption and position expectations. The strategy shortcut shares its
   comparison case. The second ArchiMate view and the graph with embedded
   charts are distinct scenarios. A new selector without a scenario fails.
6. Run the focused target first, then the public bundle and parity checks.
   An independent reader should see the export before the inspector output.

### What the earlier checks became

The table identifies the owner of each capability formerly spread across
the Python inspector, reading, layout, style and editing utilities. The
current contracts use the public application. Names of historical JSON
fields, browser pixel counts and internal helper APIs are outside the contract.

| Hazard | Current evidence owner | Independent check or counterexample |
| --- | --- | --- |
| H01 | `diagram_proofs`, `diagram_evidence` | [Hidden relationship and bypass](../tests/check_solution.cmake), [model queries](../tests/check_alpha_evidence.sh) |
| H02 | `diagram_ownership` | [Separate unintended overlap from named sharing and components](../tests/check_alpha_ownership.sh) |
| H03 | `diagram_assess` checks rectangle intrusion. `diagram_publication` checks distance to visible captions | [Curves, loops, rivals and missing ink](../tests/check_alpha_publication.sh), the generated matrix and the narrow solution view |
| H04 | `diagram_assess` scans routes and contact pairs. `diagram_composition` examines detours, arrivals and spacing | [Crowding and curved uncertainty](../tests/check_alpha_aesthetics.sh), [box clearance](../tests/check_alpha_clearance.sh), [selected walk against peers](../tests/check_alpha_assess.sh) |
| H05 | `diagram_composition` and the box review in `diagram_assess` | [Guides, constraints, inferred alignment and protected positions](../tests/check_alpha_composition.sh) |
| H06 | `diagram_drawing`, Pango and the native PNG sampler via `diagram_publication` | [Missing and overflowing runs](../tests/check_alpha_preflight.sh), [font and wrap choices](../tests/check_alpha_fonts.sh), clipped or covered output |
| H07 | `diagram_style` groups strict peer majorities and compares opaque fills. The sampler measures effective contrast. `diagram_scorecard` evaluates declared roles | [A tie, black and white and a missing adapter](../tests/check_alpha_assurance.sh), [profile comparisons](../tests/check_alpha_scorecard.sh) |
| H08 | Notation readers and `diagram_composition` | Palette gate, ordinary and lane-based activity, time, activation, chart, table and wireframe controls |
| H09 | `diagram_branch`, `diagram_improve` and replay | [Undo and altered inputs](../tests/check_alpha_branch.sh), [guarded improvement, ties and rejection](../tests/check_alpha_trials.sh) |
| H10 | Review skill and notation questions | [Independent reading protocol](../tests/inspector_reading.md) |

The two H03 tests can both apply. Text can cross a competing route
while staying close to its own line. Conversely, it can float far from
every line without touching any of them. A single score would conceal
that distinction. The same principle applies to preflight fit versus
painted ink, and nominal colours versus local contrast.

The palette gate permits missing core-pixel contrast evidence for the
thin strokes in use case, sequence, timing, Gantt and five forces. It
rejects other missing measurements, undisclosed exclusions and lost
adapters. Better sampling can close these gaps. A new exception needs
the smallest distinguishing case and an explanation of its scope.
