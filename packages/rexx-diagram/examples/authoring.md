# Diagram source reference

Pick the view that answers the reader's question, then copy the corresponding
example. Keep model IDs stable when changing labels, placement or presentation
so geometry and review questions still point to the same elements.

| Source | Header | Examples and declarations |
| --- | --- | --- |
| Service-style routed graph (`.diagram`) | `diagram 1 graph` | [Service](service.diagram) and [graph declarations](#routed-graphs-and-object-snapshots) |
| UML object snapshot (`.objects`) | `diagram 1 object` | [Library object snapshot](uml/object.objects) and [object labels and ports](#object-cards) |
| UML sequence (`.sequence`) | `diagram 1 sequence` | [Library loan sequence](uml/sequence.sequence) and [sequence declarations](#sequences) |
| Business and enterprise views | `diagram 1 org-chart`, `gantt`, `strategy`, `archimate` | [Chart declarations, strategy templates and projection rules](business.md) |
| Pie, bar and line charts | `diagram 1 chart` | [Chart data, units, placement and inspection](#reusable-charts) |
| C4 architecture views | `diagram 1 c4-KIND` | [System context and container](#c4-system-context-and-container) · [Component, code, landscape, dynamic and deployment](#c4-components-code-and-supporting-views) |
| UML structural views (`.uml`) | `diagram 1 KIND` | [Class, component, composite structure, deployment, package and profile](uml/structural.md) |
| UML behavioral and interaction views (`.uml`) | `diagram 1 KIND` | [Use case, activity, state machine, communication, interaction overview and timing](uml/behavioral.md) |

Use [swimlane activity](business.md#swimlane-activity) for a process whose handoffs matter.

Use `diagram 1 KIND` as the first declaration in every new source. The kind
selects the vocabulary and renderer. Existing sources can keep their headers:
`diagram 1` selects a routed graph (or an object snapshot for a `.objects`
source), `sequence 1` selects a sequence, and `uml 1 KIND` selects one of the
twelve structural or behavioral readers. The explicit kind also works with a
generic `.uml` filename.

## Named fields and shared models

Use `crexx-diagram guide syntax KIND --version 2` for the fields and defaults
of a particular kind. Add `--example` to obtain source you can draw or
`--json` for machine-readable help. To migrate a v1 file, run
`crexx-diagram convert old.diagram > new.diagram` and keep its file-relative
dependencies available at the new location. Conversion retains exact v1
placements through explicit pins.

Version 2 accepts named fields in any order. Use double quotes for labels and
descriptions containing spaces. Inside double quotes, escape a quote with
`\"` and a backslash with `\\`. In a graph view, `x=` and `y=` request soft
positions in world points. To fix one axis, write `pin kafka y=222`. The
other axis stays available for automatic positioning. A version 1 file
continues to use its original positional syntax and literal quote rules.

The [shared Shop model](astronomy-shop/shared/shop.model) gives stable IDs to
Checkout, its two components, Kafka and their relationships. A declared
`type publishes meta=relationship` lets an agent recognise the relationship
and read its definition. The [overview](astronomy-shop/shared/overview.diagram)
selects two boxes and requests one derived publication arrow. The
[drill-down](astronomy-shop/shared/detail.diagram) selects the publisher
and the real `emit` relationship. Each view can override a description,
choose ports or set its own pins. An edit to a shared fact reaches both.

A custom relationship or containment type can restrict its endpoints with
`from-types` and `to-types`. Each field takes one node type ID or a quoted
list, for example `from-types="screen action"`. The model resolves the
names in scope of the type declaration and reports a mismatched endpoint at
its authored value. Omit an endpoint field to accept any node type there.
See the [library booking vocabulary](booking/README.md#model-vocabulary)
for typed navigation, dependencies and verification.

From the package directory, use the configured tool and a fresh output directory.

```sh
tool=cmake-build-debug/bin/crexx-diagram
shop=examples/astronomy-shop/shared
"$tool" check "$shop/overview.diagram"
"$tool" model "$shop/overview.diagram" --projection
"$tool" query "$shop/overview.diagram" between checkout kafka
"$tool" view-evidence "$shop/overview.diagram" publisher emit kafka \
  --view-file "$shop/detail.diagram" --question "Which component publishes the completed order to Kafka?"
"$tool" draw "$shop/overview.diagram" overview
"$tool" draw "$shop/detail.diagram" detail --placed
"$tool" placed-replay detail/diagram.placed detail-replayed
```

### Wrap a graph label

Keep a node narrow with `component booking label="Clinical intake team" width=124 wrap=balanced`.
Use `show receive width=112 wrap=word` to change a node in one graph view.
The model keeps the original label.

| Policy | How the tool chooses lines |
|---|---|
| `wrap=none` (default) | Keep one line. Omit width to size the box to the label. |
| `wrap=word` | Put as many words as fit on each line. |
| `wrap=balanced` | Start with word wrapping, then move words down when that shortens the wider of two adjacent lines. |

The last two policies need a width in points. Allow 12 points on either
side. Only a single ordinary space between words can become a break.
Repeated spaces and non-breaking spaces stay together. The limit is 128
lines. Leave height automatic to accommodate the measured lines with two
points between them. A fixed height stays fixed. Check `preflight` for
`node-label-overflow` if a word is too wide or a block is too tall.

### Set connector clearance

In a shared graph view, `show emit clearance=22.5` requests more routing space
around unrelated boxes for the `emit` relationship. A `summary` can set the
same field. Use decimal logical points from 8 to 512 inclusive. The normal
clearance is 8 points. Pins and ports stay fixed. An infeasible request reports
the relationship and its field location so you can lower the clearance or move
the blocking box. Drawings keep the requested clearance for inspection and
placed replay.

Rexx consumers can keep a loaded model and reuse its indexes across queries.
The methods return JSON objects with the same fields as the CLI. Inspect the
`diagnostics` array before using the result.

```rexx
options levelb
import diagram_model

extra_views = .string[]
extra_views[1] = "examples/astronomy-shop/shared/detail.diagram"
shop = diagram_model..load("examples/astronomy-shop/shared/overview.diagram", extra_views)
say shop.projection()
say shop.query("between", "checkout", "kafka", "descendants")
needed = .string[]
needed[1] = "publisher"
needed[2] = "emit"
say shop.view_evidence(needed)
```

The query returns the underlying relationship IDs. Follow `emit` into the
detail to find its actual source. Use `query ... children checkout` to inspect
the hierarchy or `query ... analysis` to review which details the view exposes.

For `view-evidence`, choose the required fact IDs from the starting view or
model. A starting view counts as the first candidate. With a model file,
supply at least one `--view-file`. The optional question records why the
caller selected those IDs. Each entry in a candidate's `items` gives the
requested fact, its status and the marks that represent it.

| Status | Evidence to inspect |
| --- | --- |
| `visible` | A mark directly represents the fact. Use its view-local ID and label in the drawing. Any summary arrows carrying the same relationship are also listed. |
| `summarized` | One or more summary arrows explicitly include this relationship. Each names its displayed endpoints and the source of the summary. |
| `absent` | The view has no mark for this fact. An enclosing box or a summary's hidden endpoint does not give a component a visible mark. |

The top-level `targets` identify the model declarations. A mark's `source`
identifies its authoring location. This is a comparison of version 2 shared
graph projections. Use `draw` and `assess` to check whether the marks can be
read at the intended size; supplying another view file only compares it.

To try a position, copy the inputs and render that copy first. The following edit takes its starting coordinate from the
measured drawing. It fixes the publisher's new x coordinate in that view.
The earlier drawing remains available for comparison.

```sh
cp -R "$shop" shop-edit
"$tool" draw shop-edit/detail.diagram edit-start --placed
"$tool" place-edit shop-edit/detail.diagram edit-start/diagram.placed nudge publisher --dx 30 --pin
"$tool" draw shop-edit/detail.diagram detail-adjusted
```

Use `adopt publisher --axis y --pin` in place of the nudge to adopt just the
measured y coordinate. A changed source or model makes an earlier drawing
stale for edits. Use a [geometry branch](alpha-branch.md) with `reroute`
to preserve measured positions. Ordinary reflow computes a fresh layout
from the authored pins and preferences. Standalone v2 notations also export
their measured scene. Their own semantic fields control edits to dates,
sequence order and other meaningful positions. Shared-model drawing and
placement edits currently target generic graph views. A strict notation
projection can be queried for its selections and checked for type mappings.

### Trying a shared-view source edit

Use `view-edit SOURCE PLACED CANDIDATE` when the edit changes what a reader
sees, such as a selection, local label or port. Start from a drawing of
SOURCE and edit a separate UTF-8 copy. The command interprets relative
imports from SOURCE's directory and checks the candidate as the same named
view. It resolves the DSL and runs layout before replacing the view file.
It prints the source diff. If the edit is rejected, the
diagnostic identifies the problem and the working view and earlier drawing
remain available.

The Shop checkout-paths example adds the pricing branch from the
[Checkout component diagram](astronomy-shop/c4-component.diagram). A maintainer
can trace the publication route and check who receives the separate pricing
call. From the package directory, with the configured `tool` and `shop`
variables above, run the comparison in a temporary working copy.

```sh
work=$(mktemp -d)
cp -R "$shop" "$work/shop"
source_view="$work/shop/checkout-paths.diagram"
"$tool" draw "$source_view" "$work/before" --placed
"$tool" view-edit "$source_view" "$work/before/diagram.placed" "$shop/checkout-paths-revised.diagram"
"$tool" draw "$source_view" "$work/after"
"$tool" export "$work/before" "$work/before.png" --width 640
"$tool" export "$work/after" "$work/after.png" --width 640
"$tool" placed-replay "$work/before/diagram.placed" "$work/recovered"
```

Compare the two PNGs at 640 pixels and trace each changed connector.
A placed snapshot includes the view and its imported model text. Keep it
private if those files contain information the reader should not see. Use
a fresh `draw --placed` for snapshots created by the old development tool.

## DSLSH highlighting for the named DSL

The build-tree parser command is `crexx-diagram --syntaxhighlight`. It reads
the current editor buffer over DSLSH's stdio protocol. The diagram Level L
grammar supplies tokens and the same Rexx declaration checker that serves
`crexx-diagram check FILE` supplies field diagnostics and suggested spellings.
Use the CLI for the full check of imported models, relationships and layout.
The editor protocol measures offsets in Unicode characters. CLI locations use
one-based lines and columns with an exclusive end column.

To enable the endpoint, point the diagram build at the four bytecode modules
from DSLSH's `dslsh_crexx_core` target built with the matching cREXX SDK.
Supply the DSLSH `parser_tester` executable to enable the live-edit check.
From the already configured diagram package directory, run

```sh
cmake -S . -B cmake-build-debug \
  -DREXX_DIAGRAM_DSLSH_MODULE_DIR="$DSLSH_BUILD/crexx/modules" \
  -DREXX_DIAGRAM_DSLSH_PARSER_TESTER="$DSLSH_BUILD/tools/parser_tester"
cmake --build cmake-build-debug --target rexx_diagram_dslsh_check
```

To build only the parser, select `rexx_diagram_highlight`. To run the Shop
edit check directly after building the trial, use the following command.

```sh
bash tests/check_dslsh.sh "$DSLSH_BUILD/tools/parser_tester" \
  cmake-build-debug/bin/crexx-diagram
```

The test opens a temporary copy of the Shop checkout detail and puts Unicode
text before `x=111` on the publisher line. Insert an extra `x` and both tools
identify the two characters of `xx` and suggest `x`. Undo that edit and the
error clears. Removing the closing quote of the label marks the opening quote
and leaves the next declaration highlighted. Restoring it clears the error.

## Source conventions

- Save UTF-8 text with LF or CRLF endings. Write one declaration per line. All
  readers accept blank lines or whole-line comments before the header,
  and up to 1,024 physical lines including comments. The Level L request
  accepts up to 1 MiB of UTF-8 source after line endings are normalized to LF.
- The readers split fixed fields into whitespace-delimited words. Keywords,
  names and IDs are case-sensitive. A trailing `LABEL`, `TEXT` or `UNIT` takes
  the remaining text on that line. Quotes are literal, and backslashes have
  no escape or continuation meaning. Square brackets in syntax tables mark
  optional fields. Write literal brackets for a `decision` guard or an `extend`
  condition.
- A line whose first word starts with `//` is a comment. Place comments on
  their own lines. A `//` in a caption is visible text. Extra words on a
  fixed-field declaration can make it invalid.
- Level L reports syntax errors as `path:line:column: reason`. The Rexx
  model readers report semantic errors as `path:line: reason` and return
  no document on failure. Errors involving several declarations can be
  attached to the header or the declaration involved. The shared document
  provider caps a drawing at 128 nodes, 256 routed edges and 256 spans.
  Generated marks such as lifelines, triangle tips, timing steps and tick marks
  also use the span budget. Native node labels and span captions allow up to
  4,096 UTF-8 bytes. Individual profiles can apply tighter text limits.

## C4 system context and container

Use `diagram 1 c4-context` to show who uses a software system and which other
systems interact with it. Use `diagram 1 c4-container` to open that system and
show its applications and data stores. Give the focal system the same ID and
name in both files. A reader can then follow a capability in the first view
to the application responsible for it in the second.

| Declaration | Where and how to use it |
| --- | --- |
| `system ID X Y NAME` | Context. Place the focal system at these top-left coordinates in points. |
| `system ID NAME` | Container. Name the automatically fitted boundary around the system's members. |
| `person ID X Y NAME`, `external-system ID X Y NAME` | Both. Place a person or an interacting system outside the focus. |
| `container ID X Y NAME`, `data-store ID X Y NAME` | Container. Place an application or data store. Declare its membership with `inside ID SYSTEM`. |
| `description ID TEXT`, `technology ID TEXT` | Give every card a short responsibility. Give each internal application or data store its implementation technology. |
| `relationship ID FROM SIDE TO SIDE LABEL` | Both. Draw a directed relationship. Name the operation, and include the protocol where it helps a container reader. Use `north`, `east`, `south` or `west` on each card. |
| `caption-offset ID DX DY` | Both. Move the caption relative to its default position in points. |
| `route ID straight\|elbow\|curved [horizontal\|vertical]` | Both. Select how the span runs between its two attachments. |

Attach to the midpoint with a side name, or use a percentage from 1 through
99, such as `east@30`. The `relationship` caption is the remaining text on
the line. The same applies to card names, technologies and descriptions.
The renderer wraps card text at word boundaries and diagnoses text that
exceeds the available space.

The [Shop context](astronomy-shop/c4-context.diagram) treats the Load Generator
as a client of the shopping system. The [container view](astronomy-shop/c4-container.diagram)
follows a human shopper and selects five internal containers for the checkout
path in the full demo with Kafka enabled. Other services participate in an
order. This selection lets a reader distinguish the payment request from
publication of the order event. Both calls occur in the upstream
[Checkout handler](https://github.com/open-telemetry/opentelemetry-demo/blob/449b6a4a4761e71848a6e70230a30022c48c7d09/src/checkout/main.go).

## C4 components, code and supporting views

These views use the [C4 card, description, relationship and routing declarations](#c4-system-context-and-container).
Coordinates are the top-left of each card in points. A fitted frame takes its
bounds from its members. Place neighbouring elements outside it.

| Header suffix | Scope and declarations |
| --- | --- |
| `c4-component` | Name the container with `focus-container ID NAME`. Declare its collaborating parts with `component ID X Y NAME`, `technology ID TEXT`, `description ID TEXT` and `inside ID FOCUS`. Show a neighbouring container or data store as a positioned card outside that boundary. |
| `c4-code` | Open one component with `focus-component ID NAME`. Use `code-element ID X Y ROLE NAME` and `inside ID FOCUS` for its symbols. The roles are `module`, `class`, `interface`, `function`, `method` and `type`. Preserve the names used in source. |
| `c4-landscape` | Place multiple peer systems, external systems and people using `system`, `external-system` and `person`. Give their relationships direction and a verb. |
| `c4-dynamic` | Place the participants and declare `interaction ID NUMBER FROM SIDE TO SIDE LABEL`. Start at 1 and use each consecutive number once. A new interaction can reuse an earlier sender and recipient. Its ID, attachment and caption remain independently editable. |
| `c4-deployment` | Declare deployment nodes with `host ID NAME` and the applications they run with `logical-container ID NAME` or `logical-system ID NAME`. Use `instance ID X Y LOGICAL_ID NAME` and `inside INSTANCE HOST`. Connect running instances. Multiple instances can realise the same logical element. |

Use the same ID and name when opening a container or component from another
view. The Shop [component](astronomy-shop/c4-component.diagram) and
[code](astronomy-shop/c4-code.diagram) views group implementation responsibilities
inside a single Go process. The [dynamic](astronomy-shop/c4-dynamic.diagram)
view numbers selected interactions on one successful path with Kafka enabled.
The [deployment](astronomy-shop/c4-deployment.diagram) view shows the Docker
containers from the upstream Compose configuration. The
[landscape](astronomy-shop/c4-landscape.diagram) places the shopping and
observability systems in their wider environment.

## Reusable charts

Use a pie chart for shares of one total, a bar chart to compare categories
on a common baseline, or a line chart to follow ordered observations. The
[pie](astronomy-shop/charts/pie.diagram), [bar](astronomy-shop/charts/bar.diagram)
and [line](astronomy-shop/charts/line.diagram) examples use fictional checkout
test data. The [graph example](astronomy-shop/charts/embedded.diagram) draws
those same three definitions inside one frame and connects the outcome chart
to the surrounding graph.

| Declaration | Meaning |
| --- | --- |
| `chart ID pie\|bar\|line TITLE` | Declare one chart. The title is visible above the marks. |
| `unit UNIT` | Declare one visible unit such as `attempts` or `cases`. |
| `datum ID VALUE LABEL` | Supply one numeric value and visible category or observation label. Data order controls the legend, bar order or line sequence. |

Each chart requires one to 24 datum rows. A line chart requires at least two.
Chart and datum IDs use ASCII letters, digits, hyphens and underscores. Datum
IDs are unique within the chart. Title, label and unit limits are 128, 80 and
48 UTF-8 bytes respectively. Values are decimal literals of up to 20 characters
without exponents. Pie values are nonnegative and their total must be positive.
A zero slice keeps its labelled legend entry. Bar and line values may be signed.
Line charts space the ordered observations evenly.

In a `diagram 1 graph` source, `chart ID FILE` loads a chart definition from a
file relative to that source. Declare the selected `theme` first. Give each
instance a unique graph ID. That ID may match the definition's ID. Use `inside`
to attach the instance to a frame and `place` to position it explicitly.
Ordinary connectors use the chart node's ports and route around its measured
bounds. Keep the referenced chart files alongside the source when sharing it.

Use `crexx-diagram guide syntax chart-pie`, `chart-bar` or `chart-line` to get a
working source. The `guide review` commands give reading and appearance checks
for each chart. Inspect an individual mark by its chart and datum IDs.

```sh
crexx-diagram draw astronomy-shop/charts/embedded.diagram checkout-output
crexx-diagram inspect checkout-output --mark outcomes:declined
```

The inspection returns the actual rendered mark with its label, value, unit,
position and pie share where applicable. The mark keeps the same ID when the
chart moves. Assessment at the intended width includes the chart's visible text
and named data marks. To move a containing frame on a geometry snapshot, use
`branch` with a `move` operation and `layout` set to `reroute`.

## Routed graphs and object snapshots

`diagram 1 graph` uses registered shapes, a selected palette and named ports. The
Service example registers `rectangle` and `cylinder` and selects `daylight`
if the palette argument is omitted. Its `midnight` palette changes paint.

| Declaration | Meaning |
| --- | --- |
| `theme NAME CANVAS FRAME_FILL FRAME_STROKE CONNECTOR TEXT` | Declare a unique palette. Each colour has six hexadecimal digits after `#`. The connector colour applies to lines and arrowheads. |
| `paint THEME ROLE FILL STROKE` | Declare a unique role within an already declared theme. Both colours use `#RRGGBB`. A node's role must already be declared in the selected palette. |
| `routing STYLE SPACING` | Optional, once per file. `STYLE` is `square`, `rounded` or `flowing`. `SPACING` is `compact` or `adaptive`. The default is `square compact`. |
| `node ID SHAPE ROLE LABEL` | Create a node with a registered shape. The shape measures the label and supplies the drawing and ports. |
| `chart ID FILE` | Create a measured chart node from a source-relative chart definition. |
| `container ID PADDING LABEL` | Create a fitted frame with nonnegative padding in points. Node and container IDs share one namespace. |
| `inside CHILD CONTAINER` | Assign an already declared node or container to a declared container. Each child has at most one membership declaration. Containment cycles are rejected. |
| `port OWNER NAME SIDE FRACTION` | Add a named port to an already declared node or container. `SIDE` is `west`, `east`, `north` or `south`; the decimal fraction is from `0` to `1`, inclusive, along that side. Existing shape ports remain available and names must be unique on the owner. |
| `edge ID SOURCE SOURCE_PORT TARGET TARGET_PORT [ALTERNATE_PORT]` | Join named ports on two distinct, already declared endpoints. Edge IDs are unique. The caller selects primary or alternate target ports for the entire read. In alternate mode an omitted alternate falls back to `TARGET_PORT`. |
| `trunk GROUP EDGE EDGE...` | Declare one directed fan-out of at least two already declared edges. All members must have the same source and source port and distinct targets. Each edge can belong to one group; group IDs are unique. See the supported geometry below. |
| `head EDGE HEAD` | Set an already declared edge's arrowhead to `none`, `filled` or `open`. The default is `filled`. |
| `place ID X Y` | Supply a node's top-left world coordinates in points. With any `place`, supply exactly one for every node. Without `place`, dot positions the nodes. Frames fit their contents. |
| `pin ID X Y` | Constrain an individual node to top-left world coordinates. Each node can be pinned once. |
| `above ID UPPER LOWER GAP` | Constrain two distinct nodes to share a horizontal centre with an exact nonnegative gap between the upper node's bottom and the lower node's top. Give each constraint its own ID. |

Use decimal numbers for padding, coordinates and gaps. A leading `+` or `-`
is allowed, within each field's range. Keep the number to at most 20
characters and omit exponents. `place`, `pin` and `above` are applied after
the declarations are read and can refer forward to nodes. Pins and above
constraints refine the automatic placement. With explicit `place` records,
the positions must already satisfy those constraints. Node, container, edge
and constraint IDs are single words up to 256 UTF-8 bytes.

The Service shapes provide `west` and `east` midpoint ports. The cylinder's
`from-cache` and `from-worker` ports sit on its west side at 25% and 75% of
its height. The Service command with an explicit source file selects the
alternate ports where supplied. The multi-render example also produces a
primary-port comparison.

### Shared trunks and independent tracks

Use a trunk when several directed relationships intentionally share one visible
departure and bus. Keep every relationship as an edge with its own ID, target
and arrowhead, then name those edges in one `trunk` declaration:

```text
edge to-cache gateway east cache west
edge to-worker gateway east worker west
trunk requests to-cache to-worker
```

The supported geometry has an east or west source port and aligned,
opposite-facing receiver ports. Receiver attachments share an x coordinate,
lie at least 16 points forward of the source attachment and have at least
16 points between their y coordinates. The bus sits halfway between the
source and receiver x coordinates. Its vertical range includes the source
and every receiver attachment. The source stem, bus and receiver branches
must pass the ordinary node and frame clearance checks. A reroute after a
move repeats those checks; an unsupported or blocked arrangement returns a
diagnostic and preserves the last successful result. It does not substitute
independent routes. A trunk member's source port cannot be rebound separately.

Trunks use square segments even with `rounded` or `flowing` routing. Each
member retains a complete source-to-target path, and identical overlaid
strokes produce one visible stem and clear tees. Geometry records contain
the declared group, its members, stem and bus; SVG paths carry the matching
group identity. The inspector verifies the rendered paths before treating
their shared ink as intentional. Merely overlapping ordinary edges does not
declare a trunk. Unrelated crossings and crowded arrivals remain findings.

For independent tracks, give each edge a distinct attachment and omit `trunk`.
For example, on a 48-point-high source these fractions put departure points
12 points apart:

```text
port gateway upper east 0.25
port gateway lower east 0.5
edge to-cache gateway upper cache west
edge to-worker gateway lower worker west
```

Choose fractions and placements for the intended display size, then inspect
the rendered routes: separate ports alone do not guarantee clearance along
their whole length. Ports added at a corner retain their declared side in
geometry, so replay preserves the direction as well as the point. A native
Rexx caller uses `document.add_port(owner,name,side,fraction)` and
`document.add_trunk(group,edges)`, where `edges` is a `.string[]` of edge IDs.

### Object cards

The object runner uses the same reader with the `object` shape, the `daylight`
palette and primary ports. Declare a `daylight` theme and the paint roles you
use, then write one `node` per instance. This loan has two slots.

```text
node current-loan object record copyLoan : Loan | borrower = Sam | dueOn = 12 June
```

Use exactly one `:` in the heading and one to three slots separated by `|`.
Each slot needs a nonempty name and value separated by its first `=`. The card
underlines the instance heading and displays the slot values as text. Class
names and slot values need no declaration. Use `head EDGE none` for plain
instance links. The object shape has ports `east`, `west`, `east-upper`,
`east-lower`, `west-upper` and `west-lower`. Omit `place` to use dot, as in
the [Library example](uml/object.objects).

## Sequences

| Declaration | Meaning |
| --- | --- |
| `participant ID LABEL` | Add a lifeline in declaration order from left to right. Declare each participant before its first message reference. |
| `activations on` | Optional, once before the first message. Enable synchronous activation bars and matching calls and replies. By default messages are independent and activation bars are absent. |
| `call ID SENDER RECEIVER LABEL` | Append a solid message with a filled arrowhead. |
| `reply ID SENDER RECEIVER LABEL` | Append a dashed message with an open arrowhead. |

Include at least one message. Message IDs are unique across calls and replies.
Messages are drawn in file order from top to bottom. A self-message loops to
the right and takes extra height. The reader fits the columns around the
participant headings, captions, loops and activations. The content of a
message label is displayed as text.

With activations enabled, each call opens an execution bar on its receiver.
While a call is open, only its receiver can make the next call or reply to
its caller. Replies close the latest open call by matching its endpoints in
reverse. Use the same nesting for self-calls. Every call must be answered.
The subset covers synchronous calls and replies. Combined fragments and
concurrent executions are outside its vocabulary.

IDs are single words. The document limit is 256 UTF-8 bytes per ID, including
the generated `lifeline-` and `activation-` prefixes. Participant IDs can
use 247 bytes and activated call IDs can use 245. Choose message IDs distinct
from generated mark IDs.

## Render and review from the source checkout

From the configured `packages/rexx-diagram` directory, build the tools and
render into a fresh directory. Replace the sequence path with any example
linked above for the UML views.

```sh
cmake --build cmake-build-debug --target rexx_diagram_tools
tool=./cmake-build-debug/bin/crexx-diagram
"$tool" check examples/uml/sequence.sequence
"$tool" draw examples/uml/sequence.sequence loan-sequence
"$tool" brief --source loan-sequence/source.sequence
```

The renderer writes the SVG, geometry JSON, copied source, brief and reading
profile. Use `inspect --span ID` for a UML relationship or message and
`inspect --edge ID` for a routed graph edge. The UML commands recognize
`// Purpose: …`, `// Audience: …` and repeated `// Question: …` comments for
the brief. Put these after the header. They leave the drawn model unchanged.
The same `draw` command opens a graph source, using the Service shape registry
and its daylight palette. For custom shapes and palettes, use the Rexx entry
points in the [package guide](../README.md#local-component-build-and-run).

## How the readers work

One [Level L grammar](../grammar/diagram.rxl) owns the shared source syntax.
The build runs `rxlang` and `rxas` to produce a grammar module. The small
Rexx adapter runs it with the Level L SDK. Use `crexx-diagram check FILE`
to ask the same syntax checker used by the renderers. Syntax errors include
the source path, line and column. `draw` also checks model meaning before
rendering, including named endpoints, legal ownership, balanced activations
and increasing event times. Those diagnostics identify the declaration
responsible.

The Level B model readers construct the typed RXPA document:
`diagram_text..read_diagram` owns the routed graph and object shapes,
`diagram_sequence..read_sequence` owns sequences, and
`diagram_uml_structure..read_structure` and
`diagram_uml_behavior..read_uml_behavior` own the other UML kinds.
The behavioral UML readers and business readers consume `diagram_syntax..parse_file`,
which projects Level L’s accepted tree into ordered declarations. Its
`field`, `caption`, `size`, `line` and `column` methods expose original
spelling, whitespace and physical source locations. Business semantics live
in Rexx. Graph, object, sequence and structural readers still consume the
original records after Level L validation. A class operation or transition
effect remains display text. The shared cREXX application selects the
reader and extracts the optional reading brief. The native provider renders
the document into SVG and geometry.

For the syntax tools and their diagnostic facilities, see the source
repository's [Level L user guide](../../../langtools/doc/user-guide.md).
