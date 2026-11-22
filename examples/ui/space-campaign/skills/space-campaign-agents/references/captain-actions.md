# Captain action contract, version 2

**Scope: the older First Prospect prototype.** The current Three Claims action
schemas are in the [campaign contract](../../../README.md); its continuing
courier doctrine is in [dispatch-service.md](dispatch-service.md).

The referee assigns the acting ship. A model never supplies a different ship
identity. Choose one `course` and one `posture` per decision tick, with a short
`reason` (1 to 240 characters):

```json
{"course":"outward","posture":"screen","destination":0,"target":"none","reason":"Stay with the carrier while moving toward the jump zone"}
```

| Field | Allowed values | Effect |
| --- | --- | --- |
| `course` | `hold`, `inward`, `outward`, `jump` | In-system movement is one zone per tick, two if damaged. `jump` needs the outer zone, fuel and a listed route. |
| `posture` | `scan`, `quiet`, `screen`, `engage`, `evade` | Scan detects adjacent ships; quiet limits detection and radio; screen requires an escort; engage needs ammunition. |
| `destination` | `0` except for `jump`; `1` Aster, `2` Kestrel, `3` Vey for jump | Route validation belongs to the referee. |
| `target` | An identified hostile ship ID in same-zone contacts for `engage`; `none` otherwise | A named target is checked when the decision is admitted. If it moves away before firing resolves, the ship does not switch to a newly arriving target. A screen may still intercept a shot aimed at a carrier. |

No course or posture can be changed during a jump or while disabled. Damage,
encounters, construction and message arrival are resolved by the referee.
Radio is same-system only. A report intended for headquarters in another system
must travel aboard a scout-courier; ordering a ship to radio remote HQ cannot
make the report arrive.

Packet operations are separate from the course decision. They are admitted
only for the acting ship. `target` is a friendly ship number or `0` for that
side's headquarters. `sealed` is `1` or `0`. Message body length is 1 to 160
characters. Each operation needs a short `reason`.

```json
{"type":"store_message","target":0,"body":"Raider sighted at Kestrel outer zone","sealed":1,"reason":"Carry a dated warning home"}
{"type":"relay_message","packet":401,"next_ship":5,"reason":"Scout can carry it to headquarters"}
{"type":"deliver_message","packet":401,"reason":"Reached the addressed system"}
{"type":"captain_report","body":"Contact at Kestrel outer","observed_tick":11,"reason":"Inform the travelling commodore"}
```

`store_message` creates a packet in the actor's hold and returns its ID. Each
ship may author at most 16 packets in this scenario; the ID is scoped to its
author and remains usable after relay. A captain may attempt to relay a stored
packet to a friendly ship; it appears in
the new holder's input on the next tick only if both ships are available in the
same system. A packet addressed to the receiving ship must be **delivered**,
not relayed. `deliver_message` attempts next-tick radio delivery to the
addressed ship, or to headquarters when the holder is in its own home system.
Acceptance means that the holder attempted transmission, not that a hidden
recipient is present or that delivery succeeded.
No exchange occurs during a jump, from a disabled ship, or while the holder is
running quiet. A failed transfer remains stored with its holder; a successful
delivery enters only the
addressee's inbox. A courier sees the sender, addressee, seal and dates. It
never sees a sealed body unless it is also the author or addressee. Reading
the packet header is not receiving the message. Do not repeat a pending
transfer or assume delivery without a received record. An unacknowledged
attempt leaves the packet stored with its holder without revealing why.

`captain_report` authors a sealed packet addressed to this side's commodore
aboard the formation flagship and attempts next-tick radio delivery. Its
`observed_tick` is when the captain made the observation, no later than the
current tick. Acceptance returns the author's packet ID even if delivery later
fails; the packet remains stored for another attempt. The captain does not
receive the commodore's private officer history or orders merely by serving
aboard the flagship. A scout carrying a sealed commodore summary may relay or
deliver it by its packet ID but may read only its routing header.
The current model effect adapter does not yet submit `captain_report`; the
coordinator API and focused command test exercise this operation.
