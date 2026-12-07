# Behavioral and interaction UML sources

Start the file with `uml 1 KIND`. Give each model element and relationship
an ID. An ID is independent of the visible caption, so edits can keep the
same reading questions and inspector selections. Blank lines and `//`
comments are accepted. A trailing `LABEL` or `TEXT` occupies the rest of
its line.

| Kind | Elements | Relationships |
| --- | --- | --- |
| `use-case` | `system ID LABEL`, `actor ID COL ROW LABEL`, `use-case ID COL ROW LABEL` | `association ID ACTOR CASE`, `include ID BASE INCLUDED`, `extend ID EXTENSION BASE [condition]` |
| `activity` | `initial`, `action`, `decision`, `merge`, `final` | `flow ID FROM TO` with an optional guard such as `[eligible]` |
| `state-machine` | `initial`, `state`, `final` | `transition ID FROM TO` with optional text such as `check in [hold exists] / notify member` |
| `communication` | `participant ID COL ROW LABEL`, `link ID A B` | `message ID NUMBER LINK SENDER LABEL`. The other participant on the link receives the message. Nested numbers such as `1.1` appear on the drawing. |
| `interaction-overview` | `initial`, `interaction`, `decision`, `merge`, `final` | `flow ID FROM TO` with an optional guard. Each interaction node names the referenced interaction. |

Place nodes using `DIRECTIVE ID COL ROW`, with column and row integers
from 0 to 15. Supply a label for actions, states, actors, participants, use
cases and referenced interactions. The reader sizes the cells and their
contents. It draws spans between attachments. Reassign cells to give long
transition captions and converging branches more room.

### Timing

Declare one `axis ID END [UNIT]` with an integer end time from 1 to 1000.
Declare each `lifeline ID LABEL` followed by its `level ID LIFELINE LABEL`
entries in top-to-bottom order. A `change ID LIFELINE TIME LEVEL` starts
that level at the given integer time. The first change on each lifeline
must occur at zero and subsequent times must increase and precede the
axis end. Each level persists until its next change or the end. The
horizontal scale is common to all lifelines and ticks identify the event
times, including simultaneous changes.

The [timing example](timing.uml) puts the reminder in the queued state on
day 2 and sends it on day 8. Editing the send time changes the width of the
queued segment, the next transition and the tick on the axis. The
[sequence example](sequence.sequence) uses the existing message and
activation language for questions about calls and replies.
