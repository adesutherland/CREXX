# Business diagram source reference

Use the same UTF-8, version, whole-line comments, IDs and caption conventions as
the [common diagram source](authoring.md). The Level L parser supplies the
Rexx builders with the accepted declarations, field boundaries and source
locations. Declare purpose, audience and questions in comments as shown in
the examples. Use `check` for syntax and `draw` for semantic validation,
SVG, native geometry and a reading brief.

## Swimlane activity

Start with `diagram 1 activity` and put `layout auto` first. In this mode
`initial ID`, `decision ID`, `merge ID`, `final ID` and `action ID LABEL`
omit grid coordinates. Use the usual `flow ID FROM TO [LABEL]` and
`route FLOW_ID straight|elbow|curved [horizontal|vertical]` declarations.
Write a literal bracketed guard on each outgoing decision flow.

Add `lane ID LABEL` in the desired left-to-right order. Use `inside NODE LANE`
once per activity node, including control symbols. Memberships may refer
forward. An empty lane remains visible. Without lane declarations, automatic
placement produces a single unpartitioned activity. Existing hand-positioned
activities retain their grid syntax. The checkout uses the same seven nodes,
seven flows and two guards in both views. [Plain checkout](uml/activity.uml) ·
[Partitioned checkout](business/checkout-lanes.diagram)

## Organisation

Start with `diagram 1 org-chart`.

| Declaration | Meaning |
| --- | --- |
| `role ID LABEL` | A position in the organisation. |
| `reports-to ID REPORT MANAGER` | A primary management relationship, drawn as a solid line. The manager sits above the report. |
| `advises ID ADVISER RECIPIENT` | A dashed directed advisory link. Its endpoints do not determine hierarchy rank. |

The primary relationships form a forest. A role has at most one manager,
and independent roots are allowed. IDs break ties between siblings. Follow
the solid line upwards for accountability and the advisory arrow towards its
recipient. [Library organisation](business/org-chart.diagram)

Direct reports share one horizontal bar. With an odd number of reports,
the middle report sits under its manager. Each relationship keeps its own
ID, including where several branches share a stem. Moving a role and
rerouting recalculates the bar halfway between the manager and its highest
report. An obstructed route returns a diagnostic naming the group.

`assess` measures the spread of bar heights and the horizontal jog on
the middle drop. Both allow one CSS pixel at the profile's reading size.
The evidence gives the coordinates in diagram points and identifies the
affected relationships. The shared-stroke check exempts only coincident
portions of the same primary stem or common bar. An advisory line that
crosses a branch still counts.

## Schedule

Start with `diagram 1 gantt`.

| Declaration | Meaning |
| --- | --- |
| `task ID START FINISH LABEL` | Work occupies the interval from START up to FINISH, which must be later. |
| `milestone ID DATE LABEL` | A diamond centred on a calendar date. |
| `depends ID PREDECESSOR SUCCESSOR` | The predecessor must finish by the successor’s start. Both endpoints may be milestones. |

Write four-digit Gregorian dates as `YYYY-MM-DD`. A task from 2028-02-28 to
2028-03-01 spans two days. The date axis has a uniform scale, including weekends.
Declared dates are authoritative. Dependency cycles are errors, including
cycles of milestones on the same date. Rows use start date, dependency order
and ID for ties. Dependencies reaching the same task attach at separate heights
along its calendar start edge. Reroute links on an existing drawing, or edit the
source and redraw to revise the schedule. [Catalogue migration](business/gantt.diagram)

## Strategy templates

Start with `diagram 1 strategy`. Supply one `template NAME`, one `title LABEL`,
and at least one finding or option. Template names, categories and values
determine which arrangement the Rexx builder draws. Supply the underlying
evidence in each caption.

| Template and example | Declarations |
| --- | --- |
| [Strategic comparison](business/strategy-comparison.diagram) | Use the same row ID for three `item ID SLOT LABEL` declarations. The slots are `topic`, `current` and `proposed`. |
| [Strategic roadmap](business/strategy-roadmap.diagram) | Give each ID one `workstream` and at least one of `now`, `next` and `later`. |
| [Matrix](business/strategy-matrix.diagram) | Declare the columns in order, then add rows by ID. |
| [Transformation map](business/strategy-transformation.diagram) | Give the roadmap one destination and one to four workstreams. |
| [Outside-in assessment](business/strategy-outside-in.diagram) | Each ID needs `observation`, `hypothesis` and `test`. Add `action` when there is an option to discuss. |
| [SWOT](business/strategy-swot.diagram) | `item ID SLOT LABEL`, with slots `strength weakness opportunity threat`. |
| [Five Forces](business/strategy-five-forces.diagram) | `item ID SLOT LABEL`, with `rivalry` in the centre and `entrant supplier buyer substitute` around it. |
| [PESTLE](business/strategy-pestle.diagram) | `item ID SLOT LABEL`, with slots `political economic social technological legal environmental`. |
| [Ansoff](business/strategy-ansoff.diagram) | `option ID PRODUCT MARKET LABEL`. Use `existing` or `new` independently for each axis. |
| [BCG growth-share](business/strategy-bcg.diagram) | `plot ID RELATIVE_SHARE GROWTH_PERCENT LABEL`, with optional `threshold GROWTH_PERCENT`. |

### Choose views for a decision

Run `crexx-diagram guide suite` to see the available cases. For example,
`guide suite diligence` asks how to test an explanation.
`guide suite rollout` asks what changes first and when to expand.
An agent can combine cases if a second view answers a different question.
Use the [fictional referral exercise](referral/README.md) for a worked
example and the [model guide](referral/traceability.md) to check evidence.

The development CLI supports both versions of the strategy DSL.
Run `guide syntax strategy-matrix --version 2 --example` to print named
source. In the Mac alpha use the named syntax below and `guide strategy`.
The alpha includes the matrix, comparison, roadmap, transformation and
outside-in views. The other strategy templates and Gantt are available in
the development CLI.

### Compare current practice with a proposal

Use `crexx-diagram guide review strategy-comparison` to plan the rows.
For an editable example with named fields run
`crexx-diagram guide syntax strategy-comparison --version 2 --example`.

```text
diagram 2 strategy
template comparison
title label="How readers would collect reserved books"
item pickup slot=topic label="Collection"
item pickup slot=current label="Readers visit the desk during opening hours."
item pickup slot=proposed label="Readers could open a locker with a code, even after the desk closes."
```

Each ID needs exactly one of each slot, in any order. The first appearance
of each ID determines row order. Give the proposal the same scope as the
current practice. Keep evidence references in `//` comments. This is a
standalone view of authored statements. It does not import model facts.
Titles can contain up to 100 characters and each caption up to 240.

The Rexx layout wraps both sides independently, sizes the row to the
taller side and draws one horizontal arrow. Inspect a row by its ID.
At 640 px check that readers can identify the change and its conditions.
If either side takes more than four lines, the inspector suggests comparing
a shorter version. Preserve important qualifications even if it takes more room.

### Show a possible sequence of work

Choose `strategy-roadmap` when people need to agree what comes first.
Use [Gantt](business/gantt.diagram) for start dates, durations, milestones
and scheduling dependencies. A roadmap shows relative order only.

```text
diagram 2 strategy
template roadmap
title label="A possible rollout for the library locker"
item collection slot=workstream label="Collection"
item collection slot=now label="Check access to the locker entrance"
item collection slot=next label="Trial one locker"
item collection slot=later label="Extend to other branches"
item help slot=workstream label="Lost codes"
item help slot=next label="Offer help at the desk"
```

Use a stable row ID in both views if a topic becomes a workstream.
The first appearance of each ID sets row order. Supply each slot at most
once. Omit an unassigned horizon to leave the cell blank. A blank means
the author listed no activity there. It makes no claim about completion.
The title and caption limits match the comparison template.

Read down Now for the first actions, then across one row to see what
would follow. Check the result at 640 px. Both templates flag cells
over four lines for review. A more precise caption can earn the space.

### Compare options using your own columns

```text
diagram 2 strategy
template matrix
title label="How could readers collect reserved books?"
item columns slot=option label="Option"
item columns slot=access label="Access"
item columns slot=cost label="Annual cost"
item desk slot=option label="Staffed desk"
item desk slot=access label="During opening hours"
item locker slot=option label="Locker"
item locker slot=access label="Even after the desk closes"
```

The reserved row ID `columns` declares two or more named slots before
the data. Use distinct slot IDs of up to 64 characters and row IDs of up
to 240 characters. Each pair can use 254 characters in total. Every data row
needs the first slot and at least one more. The example omits both costs
because they are unknown. Keep measured zeroes explicit. Compare units,
assumptions and evidence before ranking options. Wider matrices expand to
fit their columns. Split them if the text shrinks too far at publication
width. In the alpha the projection preserves the column order separately
from each row's `cells`. The inspector counts lines by slot, including zero
for an omitted cell.

### Trace workstreams to one destination

Copy the editable roadmap. Change the template declaration to
`template transformation` and give the workstreams a shared destination.

```text
item goal slot=destination label="Collect books after closing"
```

Version 1 uses `item goal destination Collect books after closing`.
Preserve the workstream IDs and populated horizons. The transformation
map follows the sunshine chart convention, with Today at lower left and
the destination at upper right. Give each of up to four workstreams one
to three milestones. A coloured path crosses blank horizons without
drawing dots. A path joining the destination states an intended
contribution. Use explicit relationships for prerequisites.

Read the diagram at 640 px and follow each dot along its own path. The
milestone ID is `@HORIZON:ROW`, for example `@now:collection`. The alpha
reports the vertical distance from the last caption anchor to the dot
centre in points. A gap under 13 points or more than four lines calls for a
closer look. The gap describes anchors, not the ink boundary of each glyph.

### Test an outside-in explanation

```text
diagram 2 strategy
template outside-in
title label="Why might readers miss collection?"
item hours slot=observation label="Readers arrive after closing"
item hours slot=hypothesis label="Desk hours may clash with work"
item hours slot=test label="Compare work hours with desk hours"
item hours slot=action label="Trial evening collection"
```

Give alternative explanations separate rows even when they start from
the same observation. Each test should describe something that could
change the decision. Leave the action blank if the remedy is unclear.
The [strategy model](referral/strategy.model) records declared evidence
separately. In the Mac alpha run `proof FILE strategy` for source-located
links and gaps. Neither the proof nor the drawing establishes a cause.
These are editorial views. They share IDs by convention and do not
automatically synchronise changes with a model.

### Read a growth-share plot

A plot value of `1.6 19` means 1.6× relative share and 19% growth. Relative
share increases to the left and growth increases upwards. The vertical
division is 1× share. The example's configurable horizontal division defaults
to 10% growth. A value on a boundary counts towards the high side. Numbered
points link to their printed values in the key. The BCG and Five Forces
examples use their respective framework conventions.
[BCG](https://www.bcg.com/about/overview/our-history/growth-share-matrix) ·
[Harvard Business School](https://www.isc.hbs.edu/strategy/business-strategy/Pages/the-five-forces.aspx)

### Define categories from Rexx

Use `diagram_strategy..build_category_template(data, document, name, arrangement,
slots, headings)` with the declarations returned by
`diagram_syntax..parse_file(path, error)` and a fresh `.diagram..document()`.
Use a distinct ASCII ID for `name` and the matching `template NAME` in the
source. Supply a space-separated list of slot IDs and a parallel `.string[]`
of display headings. Each finding uses `item ID SLOT LABEL`.

A `grid` takes one to six slots in row order. A `radial` template takes five
slots ordered north, west, centre, east and south. The four outer panels connect
to the centre. The builder returns an empty string on success and a
line-and-column diagnostic on failure. Read SVG and geometry through
`document.last_result()`. The standard CLI offers the built-in templates.

The [Rexx caller](../tests/strategy_extension.crexx) renders the
[four-pressure library example](../tests/strategy-extension.diagram) as
both a radial view and a grid.

## ArchiMate enterprise views

Start with `diagram 1 archimate`. Author a single model and select the
elements and relationships each audience needs. The first declared view is the
default. Use `--view ID` with `draw` or `brief --source FILE` to select
another view. Use `// Question: …` for a shared reading question and
`// Question[VIEW_ID]: …` for questions answerable from a particular view.

| Declaration | Meaning |
| --- | --- |
| `element ID TYPE LABEL` | Define an enterprise element. |
| `relationship ID TYPE FROM TO` | Declare a directed relationship. |
| `view ID LABEL` | Define a named projection of the model. |
| `show VIEW_ID MEMBER_ID` | Include an element or relationship. A visible relationship requires both endpoints in the same view. |

The supported ArchiMate 4 direct relationship subset is listed below. All
views are validated, including those outside the requested projection.

| Relationship | Supported source → target |
| --- | --- |
| `assignment` | `business-actor`, `application-component` or `node` → `role`. Also `role` → `process`. |
| `realization` | `process` → `service`, or `artifact` → `application-component`. |
| `serving` | `service` → `role`, `process` or `application-component`. |
| `triggering` | `process` → `process`. |

The `1` in the header identifies the cREXX source format. Element types and
triples above refer to the ArchiMate 4 specification, Appendix B.5.
[Shared library model](business/archimate-library.diagram) ·
[The Open Group specification](https://publications.opengroup.org/c260)

The Rexx renderer includes each selected relationship's kind and endpoints
in the reading profile. `assess` checks that an assignment dot is attached
to its source and that a hollow realization triangle meets its target. It
measures the painted symbol's size and contrast as a whole, and checks
that its component strokes remain visible. Missing, malformed or detached
pieces produce a structural finding. Crossings with unrelated marks and
captions that cut a shaft or a symbol remain eligible. Older profiles use
the typed endpoints and strokes present in their native geometry.

The assignment dot uses five strokes across a filled decagon measuring
9.5 pt between opposite sides. Its centre follows the shaft as it leaves
the source. The inspector also recognises the earlier five parallel strokes,
so old drawings can be rescored at the same width.

For a documentation column, pass its width in CSS pixels to `assess`. The
scorecard fits the original SVG within that width and the profile's height
limit. Read `symbol-ink-extent` for the smaller visible dimension of each
dot or triangle, and `glyph-extent` for the actual height of the lettering.
The supplied profile asks for at least 4 px and 7 px respectively.

## Gallery and commands

From the configured package directory:

```sh
cmake --build cmake-build-debug --target rexx_diagram_business_suite
tool=./cmake-build-debug/bin/crexx-diagram
"$tool" draw examples/business/checkout-lanes.diagram checkout-lanes
"$tool" draw examples/business/archimate-library.diagram application --view application-support
"$tool" assess application/reading-profile.json application/diagram.svg application/diagram.json --width 640
"$tool" draw examples/business/archimate-library.diagram delivery --view service-delivery
"$tool" assess delivery/reading-profile.json delivery/diagram.svg delivery/diagram.json --width 640
```

Open `cmake-build-debug/slice/business/index.html` for the common-scale
checkout comparison, the family examples, editable sources and geometry.
From Rexx, use `diagram_uml_behavior..read_uml_behavior(path, error)` for
either activity and `diagram_business..read_business(path, error, view)` for
the other four kinds. The optional `view` argument selects an ArchiMate view.
Pass a fourth string variable to receive the selected ArchiMate relationship
inventory as JSON.
