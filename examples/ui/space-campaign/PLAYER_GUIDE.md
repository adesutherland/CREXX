# The Three Claims: player briefing

You command the Union from Aster. The League, commanded by an AI opponent from
Vey, is seeking the same jump-catalyst deposits. Between the two home systems
lie Kestrel, Nadir and Hallow. Their true yields and hazards are unknown at the
start. You know the League's broad strength, but not where it has sent its
ships.

Your aim is to find productive sites, establish mines, carry catalyst home and
preserve enough ships to hold what you have gained. You can also guard a route,
raid a rival operation or withdraw a squadron whose task has become too risky.
The difficult choice is often where to commit your limited forces before the
latest reports arrive.

## Your command

You have two squadrons. Each has a combat flagship with a commodore, a
transport carrying a mining rig, and a scout that can survey or carry sealed
orders and reports. You have two rigs and one kit for a fixed defence monitor.
The monitor is powerful at its site but cannot jump on its own. Fuel,
ammunition, cargo space, damage and refit time limit repeated operations.

Headquarters may order a squadron to **hold, survey, mine, defend, raid, haul,
reinforce or withdraw**. A commodore can give local orders to captains. A scout
needs two uninterrupted ticks in a site's inner zone to learn its yield and
hazard; a transport needs three to establish a rig. An uncontested mine adds
material to local stock each tick. A transport carries at most six units per
trip. Assembling the defence monitor takes four uninterrupted ticks.

## Distance and information

Each tick is six hours. Direct jumps from Aster to Kestrel, Nadir and Hallow
take 4, 6 and 8 ticks; from Vey they take 8, 6 and 4. A jump between frontier
systems takes 4 ticks. Ships must reach a system's outer zone to jump, spend a
fuel charge, and cannot communicate during the jump.

Radio works within a system, with a one-tick delay. Across systems, a scout
must physically carry the message. Your board distinguishes a ship's **last
confirmed position** from local home-station traffic and the staff's
**assessment** of where it may now be. The station sees your own ships moving
within Aster and records jump departures; this reaches headquarters one tick
later. It cannot confirm arrival elsewhere. Your staff
adviser sees the same received information you do. Enemy movements, the effect
of orders not yet delivered, and reports still in transit are not available to
either of you.

An opening choice is whether to survey several sites quickly or concentrate
both squadrons for protection. Later reports may justify reinforcing a mine,
changing a transport's task, sending a courier or recalling a vulnerable
force. An order sent today may reach its squadron after the situation has
changed.

## The current playtest

The present prototype stops at **100 ticks (25 days)** so different strategies
can be compared in a repeatable test. This is a playtest cutoff, **not a fixed
limit for the intended game**. A test stopped earlier is unfinished.

At the 100-tick test cutoff, each side receives 5 points for every unit
delivered home, 1 point for each tick of active mining work and 2 points for
each surviving mobile ship. The higher test score wins that run; equal scores
draw. These are the prototype's comparison rules. Longer campaign play and its
final ending conditions remain to be designed.

The current playable interface is a coloured terminal headquarters. The
planned interface is a website. [Launch instructions](README.md#play-the-three-claims-in-the-crexx-ansi-ui)
are in the development README.

The game opens paused. Type an instruction in ordinary language, such as
“Send Vale Squadron to survey Kestrel; preserve return fuel and report before
committing the mining rig.” Ask Major Ward at any time, including while an
officer turn is resolving. A question can receive advice without creating an
order. For an instruction, review the proposed mission and reason before you
**Dispatch order** or **Discard proposal**. Editing the instruction cancels
the previous proposal. **Staff desk** gives the instruction field more width
and shows wrapped advice and proposal text beside those controls; its full
files show the complete instruction, advice and proposal. Orders
and reports take time to travel. **View orders** and **View reports** show
several entries and a full selected item, with earlier and later navigation.

Use **Next 6 hours** for one deliberate tick, **Next day** for four, or
**Resume live** to let time pass. **Pause** stops the next tick so you can
consider your orders; an officer decision already underway finishes the
current tick. Captain questions and referee refusals are resolved within that
tick; they do not travel to headquarters. Buttons can be clicked with the mouse
or reached with Tab and Enter. Quit leaves the current test unfinished.
