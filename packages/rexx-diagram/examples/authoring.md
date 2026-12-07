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
| UML structural views (`.uml`) | `diagram 1 KIND` | [Class, component, composite structure, deployment, package and profile](uml/structural.md) |
| UML behavioral and interaction views (`.uml`) | `diagram 1 KIND` | [Use case, activity, state machine, communication, interaction overview and timing](uml/behavioral.md) |

Use [swimlane activity](business.md#swimlane-activity) for a process whose handoffs matter.

Use `diagram 1 KIND` as the first declaration in every new source. The kind
selects the vocabulary and renderer. Existing sources can keep their headers:
`diagram 1` selects a routed graph (or an object snapshot for a `.objects`
source), `sequence 1` selects a sequence, and `uml 1 KIND` selects one of the
twelve structural or behavioral readers. The explicit kind also works with a
generic `.uml` filename.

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
| `container ID PADDING LABEL` | Create a fitted frame with nonnegative padding in points. Node and container IDs share one namespace. |
| `inside CHILD CONTAINER` | Assign an already declared node or container to a declared container. Each child has at most one membership declaration. Containment cycles are rejected. |
| `edge ID SOURCE SOURCE_PORT TARGET TARGET_PORT [ALTERNATE_PORT]` | Join named ports on two distinct, already declared endpoints. Edge IDs are unique. The caller selects primary or alternate target ports for the entire read. In alternate mode an omitted alternate falls back to `TARGET_PORT`. |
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
original records after Level L validation. A class operation or transition effect remains display text. The
local Python command dispatches to the appropriate Rexx program and
extracts the optional reading brief. The native provider renders that
document into SVG and geometry.

For the syntax tools and their diagnostic facilities, see the source
repository's [Level L user guide](../../../langtools/doc/user-guide.md).
