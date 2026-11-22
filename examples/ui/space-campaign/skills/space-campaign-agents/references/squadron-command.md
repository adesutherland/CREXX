# Mobile squadron command packet contract, version 1

**Scope: the older First Prospect prototype.** The current Three Claims command
and report schemas are in the [campaign contract](../../../README.md); use
[dispatch-service.md](dispatch-service.md) for its current courier practices.

The commodore is aboard the named flagship. `commander_input(side)` contains
that flagship's current status, the officer's own service history, delivered
headquarters orders and captain reports in receipt order, and packets the
officer authored. It excludes a captain's private diary and all undelivered
reports. A headquarters briefing contains only its received information.

Headquarters may issue an order addressed to the commodore through
`issue_commander_order(side, text, courier)`. Same-home-system radio takes one
tick; a remote order needs a scout-courier. The flagship captain receives no
mission change from this order. The commander can then use:

| Operation | Meaning |
| --- | --- |
| `commander_order(side, target, body, reason)` | Author a sealed order to a friendly captain and attempt local radio. It changes that captain's mission only after delivery. |
| `commander_summary(side, received_report_id, body, reason)` | Store a sealed headquarters summary citing an actual received captain-report ID from the commodore's own inbox. |
| `commander_relay(side, packet, courier, reason)` | Hand an authored packet to a friendly courier in the same system on the next tick. |
| `commander_deliver(side, packet, reason)` | Attempt next-tick delivery to the addressee; an off-system headquarters cannot receive direct radio. |

Bodies have 1 to 160 characters and reasons 1 to 240. The commander cannot
issue or receive during jump blackout, radio quiet, or flagship disablement or
loss. A failed local transfer stays stored. A courier sees a sealed packet's
header, not its body. The author can know it was dispatched but cannot know
remote receipt until a later acknowledgement arrives. Packet and inbox IDs
are scoped to their respective officers; a summary's source ID refers to the
commodore's received inbox, not the captain's author ID.

This is the current referee/coordinator API. Model effect admission for the
mobile commodore and automatic reporting doctrine are later work; do not claim
the model has exercised an operation until an admitted action is recorded.
