# Space Campaign

This directory is the home for a two-sided space campaign UI example. It is a
development scaffold, not yet a runnable game. The bounded
[`first-prospect.json`](first-prospect.json) fixture gives the first playable
increment a concrete starting position. The [UI plan](../../../lib/ui/PLAN.md)
owns the shared UI contracts and their qualification; this example owns its
game rules and scenario.

## Game direction

Each player commands through a general staff. Ships receive mission orders,
act on local observations, and send reports whose observation and arrival times
can differ. A side sees only what its own ships and staff have learned. The
underlying game state, order delivery, and report delivery must be authoritative
and replayable; an LLM may help phrase orders, reports, staff advice, and
captains' decisions without becoming the source of physical game outcomes or
hidden information.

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

## First playable boundary

**The First Prospect** starts after the first useful deposit has been surveyed.
There are three systems and one contested frontier site. The Union tries to
deliver and assemble a monitor there before the end of day eight. The League
tries to delay that installation by scouting, intercepting, or raiding the
carrier and its escort. Each side has a scout able to carry orders and reports.
Home-system defences are background constraints; the first play does not need
an assault on a home system, a mining economy, ship construction, or a separate
packet-boat class.

The first playable should establish these observable behaviours:

1. Orders reach a ship only after their stated transit time. A captain can
   continue an earlier mission while a replacement order is in flight.
2. Reports retain both observation and arrival times. Each staff view can
   distinguish a current fact from an old report and never reveals an unseen
   enemy position.
3. Ships act independently within bounded orders. The same starting state and
   ordered actions produce the same authoritative result and per-side journals.
4. The monitor's carrier, delivery, assembly, and activation have distinct
   states. Opposing action can delay activation without requiring a full
   shipbuilding or ground-combat model.
5. The initial ANSI game can be played through the shared UI session with a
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
