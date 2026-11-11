# Space Campaign

This directory is the home for a two-sided space campaign UI example. It is a
development scaffold, not yet a runnable game. The bounded
[`first-prospect.json`](first-prospect.json) fixture gives the first playable
increment a concrete starting position. The [UI plan](../../../lib/ui/PLAN.md)
owns the shared UI contracts and their qualification; this example owns its
game rules and scenario.

## Game direction

One person commands one side through a general staff; an AI commander controls
the other side through the same order rules. Each side has an AI staff assistant
that advises its commander and summarizes that side's known situation. Ships on
both sides have AI captains: they receive mission orders, act on local
observations, and send reports whose observation and arrival times can differ.
The underlying game state, order delivery, and report delivery must be
authoritative and replayable. AI agents propose orders and local actions;
the game rules resolve their effects.

## Information boundaries

The game engine alone holds complete state. It constructs a bounded input for
each AI role from information that role has actually received:

| Role | Available information |
| --- | --- |
| Human commander and their staff assistant | The same side briefing: received reports, known friendly status, and sent orders. The assistant has no extra map or enemy-state access. |
| Opposing AI commander and their staff assistant | The opposing side's own briefing, under the same visibility and message rules. |
| AI ship captain | That ship's status, delivered orders and messages, and its own local observations. It does not inherit headquarters knowledge until a message arrives. |

The engine validates every proposed action against the role and current game
rules. It records the input, model response, and accepted action so a session
can replay without asking a model to repeat a decision. A hidden enemy change
must leave a role's input unchanged until that role could observe it or receive
a report. Error messages, UI views, and model prompts must obey the same
boundary. Role memory and recorded model traces stay game-owned and
role-restricted; a staff view never receives the complete trace. The
authoritative scenario fixture is never sent to an AI agent.

Inference runs through a game-owned asynchronous application effect. Requests
and results carry correlation identities, and the game handles late,
cancelled, failed, or duplicated results before accepting an action. A UI host
neither constructs role prompts nor waits for a model while holding a session
turn. Only the Level G game rules may admit a returned action.

The larger campaign starts with uncertain mining leads. Players survey systems,
establish jump-catalyst extraction, move output, and protect or harry the routes.
Powerful system-defence monitors can manoeuvre within a system but cannot jump.
A heavy carrier moves a monitor in sections; fitting it together takes time and
exposes the new site. Established home systems are costly to attack, while
frontier construction, refuelling, and transport remain contested. Scouts can
carry messages initially; a smaller packet boat is a later option if simultaneous
operations need a separate courier role.

## Delivery architecture

The intended player interface is a website. The first playable may use the
ANSI console host so that orders, delayed reports, side-specific knowledge,
and game outcomes can be tested before the game's graphical projection is
authored. GTK is a useful intermediate host when the game has a graphical
view. The shared UI already has GTK and browser scene support; this example
does not yet use it. The Level G game model and semantic commands stay the
same across hosts, while each host projects supported controls in its own way.
The choice between local browser Wasm and a hosted game session remains open.
A local Worker can limit ordinary UI and AI inputs to role-specific knowledge,
but downloaded assets and Worker memory remain inspectable by the human player.
If hidden enemy state must also be secret from the human, the authoritative
game state and AI orchestration require a hosted service.

## First playable boundary

**The First Prospect** starts after the first useful deposit has been surveyed.
There are three systems and one contested frontier site. The person commands
the Union, which tries to deliver and assemble a monitor there before the end
of day eight. The AI-controlled League tries to delay that installation by
scouting, intercepting, or raiding the carrier and its escort. Each side has a
scout able to carry orders and reports.
Home-system defences are background constraints; the first play does not need
an assault on a home system, a mining economy, ship construction, or a separate
packet-boat class. The POC uses model-backed decisions for the League commander,
both staff assistants, and ship captains on both sides. Calls occur when a new
order, observation, or staff review presents a decision, rather than on every
time increment.

The first playable should establish these observable behaviours:

1. Orders reach a ship only after their stated transit time. A captain can
   continue an earlier mission while a replacement order is in flight.
2. Reports retain both observation and arrival times. Each staff view can
   distinguish a current fact from an old report and never reveals an unseen
   enemy position.
3. AI captains on both sides choose bounded local actions from only their ship's
   delivered orders, status, and observations. The opposing AI commander issues
   orders from only the League's known situation, through the same order path
   used by the person.
4. Both sides' AI staff assistants summarize and advise from exactly the side
   information available to their respective commanders. Changing an unseen
   enemy position cannot change any AI input until that information arrives.
   A stale, cancelled, or duplicated model result cannot alter game state.
5. The same starting state and recorded AI decisions produce the same
   authoritative result and per-side journals.
6. The monitor's carrier, delivery, assembly, and activation have distinct
   states. Opposing action can delay activation without requiring a full
   shipbuilding or ground-combat model.
7. The initial ANSI game can be played through the shared UI session with a
   semantic system list, order entry, dated reports, and a staff summary.
   Later GTK and browser views can add a system-and-route graph without changing
   the game model. Every host receives only the active side's projected view.

The eventual Level G feature will own game state, side-specific knowledge,
orders, time advancement, outcomes, and view projection. The shared UI will
route commands and project its graph and controls. Labelled scene rectangles
can represent systems and scene edges can represent jump routes; ship and
status details belong in application-owned controls or lists until mixed
graph/unit rendering has been checked. The existing
[`scene`](../scene/README.md) and
[`process-designer`](../process-designer/README.md) examples are the starting
patterns; application-owned effects and packaging can follow the
[`app-effects`](../app-effects/) examples when needed. No UI core change is
required for this scaffold.

The fixture is authoritative engine/test input containing both sides' ship
positions. It must never be served raw as a browser or package view asset;
every host receives only the active side's projected knowledge. It is not a
public file format. Its two-day jump-route values are provisional ship transit
times, not an order or report delivery rule. Distances, message transit, ship
abilities, combat, repair, ammunition, refuelling, and victory balance remain
to be set by a playable rules increment. The broader multi-system campaign
and host qualification remain open after this first slice.
