# Full-screen terminal tracer

The full-screen driver uses the same Text Inspector feature and UI contract as
the GTK and line-TUI tracer. It adds a standard confirmation dialog and an
Open/Save file selector. This is a bounded first terminal UI, not a complete curses
replacement, debugger frontend, or finished cross-platform GUI toolkit.

The [UI expansion plan](PLAN.md) treats this ANSI host as the full-screen
terminal track alongside GTK and a proposed browser host. Graph editing may
use a labeled node/edge list or bounded cell viewport, and a strategy map may
use a bounded cell viewport with keyboard selection and actions. These are
semantic alternatives rather than 2D graphics. Unsupported complete views
receive `ui.view.refused` before replacement; the application may select one
supported fallback while the last valid frame and its hit geometry remain.

## Responsibilities and lifecycle

| Layer | Owns | Does not own |
| --- | --- | --- |
| Level B `rxconsole`, implemented in C | Terminal lease, raw input, timed reads, UTF-8/VT decoding, mouse/resize, output batches, restoration | Widgets, JSON, application callbacks, dialog policy |
| Level G `ui_terminal_view` | Cell projection, layout, frame output, focus traversal and hit geometry | Native console state or application model |
| Level G `ui_dialogs` | Confirmation and file-picker state, editing, directory navigation, logical views | Native windows or an event loop |
| Level G `ui_local_resources` | Session-local read/write grants and bounded text execution | Application policy |
| Level G `ui_ansi` | One owner loop, input routing, modal lifetime, effect execution and correlation | Text Inspector-specific actions or counters |
| Application component | Model, update, view, requested work | Terminal escape sequences and filesystem handles |

The launcher creates a session with implemented capabilities, registers the
feature and commands, then gives it to the host. The host acquires the console,
posts `ui.ready` and the viewport, pumps admitted input, executes requested
effects, and renders when state changes. Idle waits do not redraw the screen.

A dialog is a **deferred effect**. The host keeps the originating request and
routes input to the dialog while it is active. The original loop continues to
service resize and other queued work. There is no nested blocking `ask()` loop
and no reentrant call into a feature's `update()`.

On acceptance/cancellation, the host posts exactly one correlated outcome and
restores the previous focus. The application receives the result through its
ordinary update path. On accepted close, the host restores the terminal before
completing `ui.closed`, then releases the session. An unexpected VM exit also
has provider-session cleanup; the usual OS limitations on uncatchable death and
foreground ownership still apply.

## Events and effects in this slice

- Resize becomes `ui.viewport.changed` with `unit="cells"`, including while a
  dialog is active. A terminal below 32x10 displays a resize prompt, preserves
  dialog state and suppresses accidental activation. Ctrl-C remains available.
- Native key/text/paste records become `ui.input.key`, `ui.input.text` and
  `ui.input.pasted`. Paste never invokes application shortcuts.
- Mouse input becomes `ui.pointer.changed`; wheel input becomes `ui.scrolled`.
  Activation requires left-button press/release on the same drawn control.
  Clipped nodes are absent from hit-testing and Tab traversal.
- `ui.dialog.confirm` produces the first standard OK/Cancel dialog. OK completes
  `ui.dialog.accepted` with response `ok`; Cancel/Escape produces
  `ui.effect.cancelled`.
- `ui.resource.choose` with purpose `open` or `save` produces the local file selector.
  Acceptance becomes `ui.resource.selected` with an opaque resource grant.
  The resulting `io.text.read`/`io.text.write` is resolved through the grant registry, never by
  trusting a display name supplied in a request.

The current catalogue names remain authoritative. No terminal-specific event
names leak into the feature. A second simultaneous dialog is reported as
`dialog_busy`; unsupported effects/purposes get explicit failure, not false
success. The current host handles admission errors by stopping cleanly; it is
not an unbounded, concurrent event service.

## Responsive semantic workspace

UIX-STEP14 adds nested `group`, `document`, `collection` and `textarea`
projection. Qualification stays open in [the existing plan](PLAN.md); a source
fixture or local library result does not establish campaign/human acceptance.
Legacy flat views retain their row/column projection. Semantic views use one
virtual column root inside the viewport, below the title and above the key
help; application groups supply all further composition. No layout branch
treats 80 columns or 24 rows as a preferred size.

A group uses `layout="column"`, `row`, `responsive` or `deck`; `parent` names an
earlier group. Bounded `minWidth` and `minHeight` use character/line measures,
`grow` allocates spare space and `gap` separates children. A group's `minHeight`
is a lower bound; its intrinsic heading/control height still applies. Responsive layout
chooses a row when child minima fit both axes, otherwise a fitting column,
otherwise a one-child deck. Deck arrows select stable child IDs; a compact
selected caption remains visible when all tab captions do not fit. Hidden
children have no drawn focus, hit or presentation ranges. Explicit nonresponsive
rows/columns clip within their parent; applications should place adaptive
workspace regions inside responsive groups and reserve small fixed rows for
essential status/composer/actions.

Documents contain the existing bounded semantic blocks and runs. Optional
run `tone` values color a chronological dialogue without splitting it into one
control per line; text/actions remain plain semantic content. ANSI refuses
external document links explicitly. Collections contain bounded stable
`id/text/tone?` summaries and a selected item. Each text region scrolls
independently: Page keys target focus and the wheel targets the pointer region.
Resize retains an original-text anchor. `follow="tail"` follows appended text
only while already at the end; otherwise `+new` signals additional content.
Collection/deck selection uses `widget.selection.changed`; Enter activates a
selected collection item through `widget.item.activated`.

Textarea edits insert at a scalar caret, with Left/Right/Home/End/Up/Down,
Backspace/Delete and cursor-follow wrapping. Enter inserts LF; sending uses an
ordinary labelled button. Unrelated progress/resize does not replace a draft.
Semantic focus targets are stable strings; legacy `focus=true` names that
node. Disabled controls do not enter hit/focus geometry or shortcut activation.
Resize or changed view content invalidates an outstanding pointer press.

The shared `uiterminal_editor` owns multiline insertion, deletion and visual-row
navigation; resize changes its wrapping width without replacing its draft or
caret. The ANSI host admits at most sixteen adjacent native text records before
redraw and stops the burst on other input. Semantic projection compares cells
with the last successful complete frame, so an unchanged frame writes nothing
and ordinary editing changes only affected cells. Initial, resized and
post-modal frames clear once. Relative right-hand controls in column/root
layouts share compact row bands; a fixed control-only group does not absorb
spare vertical space.

After a complete successful native frame write, `ui.content.presented` may
report `node`, `content_id`, `revision`, `start` and `end`. The range is 1-based
and half-open in original scalar text: runs concatenate and blocks join with
one LF. It reports visible source coverage, never generated wrapped row IDs or
proof of reading. The feature owns exact-pin validation and proposal coverage.
Unchanged ranges do not create a redraw/event loop; hidden, refused and failed
frames contribute nothing. Revision is bounded to 999999999.
Very large viewports may require several native output batches, each within
the provider's 1 MiB UTF-8 bound; no observation is posted unless all succeed.

## Standard dialogs and RXPP

The confirmation dialog is used for **Clear results?** when the composition
root supplies `ui.dialog`. All three reference hosts supply it; a host without
that optional service may be composed with immediate Clear. The feature, not
the driver, chooses that application policy.

The first selector opens one existing regular file. It provides directory and
parent navigation, scrolling, editable filename/path, Open and Cancel. Use
arrows/PageUp/PageDown to select entries, type or paste a filename, and press
Enter to open it. Tab/Shift-Tab traverses visible controls; mouse clicks select
entries and operate buttons. Clicking a directory enters it; selecting a file
fills the filename field. Save accepts a new filename or an existing regular
file; the feature requests confirmation before replacement. Multi-select and
file management remain outside this increment. Browsing never changes the
process working directory.

Logical choices use Left/Right or a pointer press/release on the same visible
item. Tab reaches bounded integer editors; the first typed value replaces the
previous value, Backspace/Delete edit, Up/Down increment within bounds, and
Enter posts a committed value. Application shortcuts apply outside the integer
editor; typed/pasted text remains input while editing. GTK projects the same
view as radio buttons and a spin control.

`UI_NODE` now also accepts the logical `input` kind used by the selector.
`UI_LAUNCHER` generates the same session/host composition for every driver.
It uses the RXPP directory macro package. A future
builder can generate these declarations without generating native event code or
overwriting handwritten dialog/feature logic.

## Deliberate limits and qualification

- The display projection currently supports known single-cell ASCII/Latin-1.
  Controls and uncertain-width scalars display as `?`; original Unicode input,
  filenames and model values are preserved. Full grapheme/cell-width policy is
  separate follow-on work, not a claimed Unicode-terminal conformance result.
- Directory navigation uses the existing filesystem provider, whose Windows
  `A` APIs still limit path encoding. More than 4096 entries are not listed;
  the dialog gives an explicit message and still accepts a typed filename.
  Enumeration allocates before that check. Long edit lines are clipped; horizontal
  cursor-follow scrolling and filename filters are later improvements.
- File reads are synchronous and bounded by the tracer's record/message
  contract; an individual long record can allocate before validation. Async
  directory enumeration, streaming and cancellation during physical I/O are
  later work.
- Local grants are session-checked, capped at 64 distinct paths of at most 4096
  scalars, and expire with the host; selecting the same path reuses its grant.
  These are in-process authorities, not cryptographic remote tokens or open-file
  snapshots. A filesystem object can change between selection and reading.
- POSIX tests use real foreground pseudo-terminals. Windows has a native
  console backend but requires native hosted qualification; local macOS tests
  do not establish that result. Native Windows input does not advertise paste
  boundaries. Keyboard operation never requires mouse support.
- Sanitizer qualification remains the agreed later tracer-scope gate.

For low-level signatures and event fields, read
[rxconsole](../plugins/console/README.md). For executable commands, see
[Text Inspector](../../examples/ui/text-inspector/README.md). Retained local
validation is in the [terminal qualification record](contracts/QUALIFICATION-2026-09-06-TERMINAL.md).
