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
transport carrying a mining rig, a scout, an express packet boat and a supply
auxiliary: ten mobile ships on your side. The packet boats are **UCS Dispatch**
and **UCS Express**; the auxiliaries are **UCS Provision** and **UCS Reserve**.
You have two rigs and one kit for a fixed defence monitor.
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

An express packet boat takes half the listed jump time, rounded up, and spends
two fuel charges per jump. It is unarmed and carries at most two sealed
packets. An auxiliary carries finite fuel and ammunition for nearby friendly
ships. Home reserves are finite too: a communication service needs fuel as
well as a vessel. Moving inward to a port costs no jump fuel; home servicing
requires the ship to hold in the inner zone.

Radio works within a system, with a one-tick delay. Across systems, a packet
boat or scout must physically carry the message. Your board distinguishes a ship's **last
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

## Keeping in touch

Give each commodore a reporting purpose and a collection rendezvous as part of
the mission. A courier service is a continuing duty: collect traffic, deliver
it, replenish at home as needed, collect available replies and confirmations,
and return to the communicated rendezvous. A delivered retask can change that
duty. If the commodore moves, arrange a new rendezvous through the same message
network.

Enemy contact, serious damage, inability and important mission developments
call for prompt reports. Commodores assess and forward material news, including
support requests, while continuing to command locally. Routine progress and
readiness returns are consolidated on the twelve-tick reporting cadence
(three days). A shortage of transport or fuel can delay departure; the local
commander must retain the traffic and arrange the next opportunity.

More couriers can reduce the gap between dispatches, at the cost of scouting,
escort strength and fuel. Staff should use the route, last received news and
expected courier return to judge when a report is overdue. You can ask Major
Ward which formations need another messenger or supply ship.

For example:

> Send Vale to survey Kestrel and Arden to Nadir. Maintain packet service to
> Aster, using each survey system as the collection rendezvous. Report arrival,
> enemy contact and inability promptly; consolidate routine progress returns.
> Preserve the force and let each commodore withdraw or adjust locally as needed.

The [dispatch-service guide](skills/space-campaign-agents/references/dispatch-service.md)
describes the officers' standing practices.

## The current playtest

The default scenario is an **open campaign** with no automatic winner at tick
100. A witnessed test may stop after **100 completed ticks (25 days)**; the
campaign save can continue afterwards. Final campaign-ending objectives remain
to be designed. The older regression fixture has a separate tick-100 comparison
score; it does not impose a limit or award victory in the default campaign.

The current playable interface is a coloured terminal headquarters. The
planned interface is a website. [Launch instructions](README.md#play-the-three-claims-in-the-crexx-ansi-ui)
are in the development README.

The game opens paused. Type an instruction in ordinary language, such as
“Send Vale Squadron to survey Kestrel; preserve return fuel and report before
committing the mining rig.” Ask Major Ward at any time, including while an
officer turn is resolving. The multiline composer lets you edit an instruction
before sending it to staff. Questions, advice and follow-ups stay in the chat.
Review the complete proposed order set before approving it; ask staff to revise
it or discard it when needed. The disposition panes show dated friendly
assessments and received enemy observations. Sent-order and received-report
dockets let you inspect their full text and timing.

Use **Next tick** for one deliberate six-hour turn, or **Resume** to let time
pass. **Pause** stops the next tick so you can
consider your orders; an officer decision already underway finishes the
current tick. Captain questions and referee refusals are resolved within that
tick; they do not travel to headquarters. Buttons can be clicked with the mouse
or reached with Tab and Enter. Quitting the client leaves the server and save
available for continuation.
