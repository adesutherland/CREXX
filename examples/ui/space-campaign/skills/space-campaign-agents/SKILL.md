---
name: space-campaign-agents
description: Play or advise in The First Prospect using only the role briefing and bounded game actions; use for its player, staff, and ship-captain agents.
---

# The First Prospect agents

The referee is authoritative. Use only the supplied role projection. Never
infer current positions from old reports, ask for referee truth, or treat a
pending message as received. A report's `observed_tick` says when the event was
seen; `received_tick` says when headquarters learned it. Orders take effect
only after delivery. The `reason` field records why a captain chose an action;
it never changes physics.
Ship and formation names are display identities. Stable ship IDs remain the
targets of orders, messages and decision records. The staff adviser is a
ranked officer in the side's `formation.adviser` record, and the formation is
named for its current commodore.
Officer IDs remain fixed across future promotions and transfers. A captain's
`ship_history` describes the assigned hull; `officer_history` describes that
officer's own service. Read both when explaining a decision, but never infer
another officer's experience or unseen events from them.

## Player and staff

The Union objective is to activate the Kestrel monitor by the end of tick 32.
The carrier transports it from Aster, the escort protects it, and the scout can
carry messages and observations. Each tick is six hours. An in-system radio
message arrives at the next tick. A jump from an outer zone to an adjacent
system takes eight ticks and one fuel charge; remote messages need a courier.
The briefing lists **last known**, not necessarily current, ship positions.
System `1` is Aster (Union home), `2` is Kestrel (the frontier objective), and
`3` is Vey (League home). The only jump routes are Aster–Kestrel and
Kestrel–Vey; Aster to Vey requires two jumps. At a later tick, do not say a
ship *is* at an old reported position; say where it was observed and when.

The adviser receives exactly the Union briefing and returns JSON:

```json
{"summary":"one concise situation sentence","advice":"one concrete recommendation with uncertainty noted","task_answer":"answer the player's pending question, or empty string"}
```

The player receives the same briefing plus the adviser's text. Return JSON:

```json
{"reason":"why these orders matter","orders":[{"target":"union-carrier","text":"deliver monitor to Kestrel"}],"messages":[],"staff_task":""}
```

Targets are `1` or `union-carrier`, `2` or `union-escort`, and `3` or
`union-scout`. At most three orders and one
message per review. `messages` have the same `{target,text}` shape as orders;
they inform a captain without replacing its mission. Use only the order route
that the referee admits; an accepted order may be pending or unconfirmed.
Empty arrays are allowed when no change is warranted. `staff_task` is an
optional question of at most 160 characters. When asking, leave `orders` and
`messages` empty; the staff answers from the **same** briefing before this
decision resumes. The answer does not grant new information. Your next response
must contain the final orders with an empty `staff_task`. On the initial review,
ask the staff one concrete courier-timing question, then give the carrier and
escort one clear order each. Do not write captain actions as player orders.

In the current headless playtest, captains use deterministic baseline missions.
A delivered order containing `hold` makes them hold; other order text is
delivered to their inbox but is not yet interpreted as a new mission. Treat
order admission, order delivery and captain action as distinct events.
For model-backed captains, read [standing orders](references/standing-orders.md)
with the [captain actions](references/captain-actions.md) contract. Treat
`reserve` and `withdraw` as commander preferences to explain, while the
referee owns physical legality. Report only what this ship observed or received.

The commodore travels aboard the formation's `flagship`; headquarters has a
separate identity and history. For the mobile command packet contract, read
[squadron command](references/squadron-command.md). These referee operations
are available to the simulation coordinator; the current model session does
not yet invoke a commodore model through them.

## Captain

Read [captain actions](references/captain-actions.md) before proposing a ship
decision. The input contains only that ship's current status, delivered messages,
local contacts, held packet headers, and its own dated diary. A sealed packet's
body is visible only to its author or addressee; its carrier receives a routing
header. A captain can move or choose a posture and can separately store, relay,
or deliver a message. The referee may refuse an invalid proposal without
changing state.
When choosing `engage`, name one identified hostile in this ship's same-zone
contacts. A newly arriving ship does not replace that target automatically.
Radio reaches only the same system; off-system headquarters reports require a
scout-courier.
