# Behavioral and interaction UML sources

Use `diagram 1 KIND` as the first declaration. Give each model element and relationship a unique ID of one to 80
ASCII letters, digits, underscores or hyphens. IDs starting with `uml-` are
reserved for generated marks. The [diagram source reference](../authoring.md)
covers file conventions and rendering commands. Use the [sequence example](sequence.sequence)
when the reader needs to follow calls and replies in time order.

| Kind | Elements | Relationships |
| --- | --- | --- |
| [`use-case`](use-case.uml) | `system ID LABEL`, `actor ID COL ROW LABEL`, `use-case ID COL ROW LABEL` | `association ID ACTOR CASE`, `include ID BASE INCLUDED`, `extend ID EXTENSION BASE [CONDITION]` |
| [`activity`](activity.uml) | `initial`, `action`, `decision`, `merge`, `final` | `flow ID FROM TO [TEXT]` |
| [`state-machine`](state-machine.uml) | `initial`, `state`, `final` | `transition ID FROM TO [TEXT]` |
| [`communication`](communication.uml) | `participant ID COL ROW LABEL` | `link ID A B`, `message ID NUMBER LINK SENDER LABEL` |
| [`interaction-overview`](interaction-overview.uml) | `initial`, `interaction`, `decision`, `merge`, `final` | `flow ID FROM TO [TEXT]` |

Place one node per cell using `DIRECTIVE ID COL ROW` for `initial`, `final`,
`decision` and `merge`, and `DIRECTIVE ID COL ROW LABEL` for other grid nodes.
Columns and rows are integers from 0 to 15, increasing rightward and
downward. Write them in one to four decimal digits. The reader sizes cells and
their contents. Reassign cells to give long captions and converging branches
more room. System and node labels and rendered relationship captions are
limited to 120 characters, including generated keywords and message numbers
in captions.

- Each grid view needs nodes and relationships. Link ends and other node
  references in relationships can refer to nodes declared later.
- Declare one `system` before its use cases. Use `association` from actor to
  use case and `include` and `extend` between use cases. An optional `extend`
  condition needs literal brackets, such as `[membership expired]`.
- Activity, state machine and interaction overview each need one `initial`.
  An initial cannot receive arrows and its outgoing arrow labels must be
  empty. A `final` cannot send arrows. Outgoing `decision` flows require a
  bracketed guard, such as `[eligible]`. Other flow captions are optional.
  Only state transitions can return to their own source node.
- Transition captions such as `check in [hold exists] / notify member` display
  as written. The reader treats the trigger, guard and effect as caption text.
  An `interaction` displays its label inside a `ref` frame. Supply the name
  of the referenced interaction as the label.
- A communication `link` joins two distinct participants. Use at most one
  link per participant pair and declare it before its messages. Each message
  names its sender, and the other endpoint receives it. Supply at least one
  message. Its `NUMBER` is unique and uses positive decimal components
  separated by dots, such as `1` or `1.1`, without leading zeroes, up to 36
  characters. Numbers express the reading order. Arrows alternate alongside
  their link in declaration order, with captions on the outside.

### Line styles for flows and transitions

Activity, state machine and interaction overview accept one `route` per flow
or transition between distinct nodes. Reference the relationship ID before
or after its definition. The activity example gives the `explained` flow an
elbow, and the state machine uses a curve for `cancelled`.

```text
route explained elbow vertical
route cancelled curved
```

The syntax is `route RELATION_ID STYLE [AXIS]`. Choose `straight`, `elbow` or
`curved` for `STYLE`. The default path between distinct nodes is straight.
An elbow or curve starts along `AXIS` (`horizontal` by default, or `vertical`)
and approaches the target along the other axis. Aligned nodes still get a
straight path. An axis has no effect on `straight`. Self-transitions keep their
loop and do not accept `route`. The selected path follows the authored cells
and can intersect other marks. Inspect the resulting path and caption at the
size the reader will see.

### Timing

Declare one `axis ID END [UNIT]` before any changes. `END` is an integer
from 1 to 1000. The axis reads `Time` when `UNIT` is omitted, or displays
the supplied unit in parentheses. A unit can have up to 40 characters.

Declare one or more `lifeline ID LABEL` entries in top-to-bottom order.
For each lifeline declare its `level ID LIFELINE LABEL` entries after that
lifeline and before its first change. Their order sets the level heights
from top to bottom. Lifeline and level labels can have up to 60 characters.
Choose level IDs other than `name`, which the renderer uses for each
lifeline heading.

A `change ID LIFELINE TIME LEVEL` starts one of that lifeline's levels.
Each lifeline needs a first change at zero. Subsequent changes on the same
lifeline must increase in time and select a different level. Every change
precedes `END`. Write `END` and `TIME` in one to four decimal digits. A
level persists until the next change on its lifeline or the end. Lifelines
share a scale, and ticks mark zero, the end and each distinct event time.

The [timing example](timing.uml) puts the reminder in the queued state on
day 2 and sends it on day 8. Editing the send time changes the width of the
queued segment, the next transition and the tick on the axis.

For activity ownership and automatic placement, see [swimlane activity](../business.md#swimlane-activity).
