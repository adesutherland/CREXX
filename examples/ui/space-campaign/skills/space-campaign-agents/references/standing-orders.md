# Standing orders for The First Prospect (proposed SO1)

A standing order is a durable mission from a commodore to one ship. It reaches
the captain through the ordinary order route and takes effect only when
delivered. A later delivered order replaces it. A pending order does not change
the captain's current mission. The stable ship ID remains the order target;
the hull name is for people reading the order and log.

The bounded first form fits the referee's 160-character order packet:

```text
SO1 mission=escort; protect=union-carrier; fire=defensive; reserve=1; withdraw=damage1; report=contact,damage,arrival
SO1 mission=delay-monitor; fire=aggressive; reserve=0; withdraw=damage1; report=contact,damage,ammo0
```

| Field | Meaning |
| --- | --- |
| `mission` | The continuing purpose, such as escort, survey, courier, or delay-monitor. |
| `protect` | A friendly ship ID whose survival takes priority when screening. Omit if there is no protected ship. |
| `fire` | `none`, `defensive`, or `aggressive`. Defensive fire answers a same-zone threat to the mission or protected ship; aggressive fire may seek a same-zone opportunity. |
| `reserve` | Preferred ammunition floor. A captain may spend the reserve only for a documented exceptional reason under the standing order. The referee still enforces actual ammunition. |
| `withdraw` | Damage threshold at which the captain should prefer survival and report the change; `damage1`, `damage2`, or `never`. |
| `report` | Triggers from `contact`, `damage`, `arrival`, `ammo0`, and `order`. Reporting still depends on the actual radio or courier route. |

These fields express intent and discretion, like sailing-era standing orders.
The captain's own input, not the commodore's private view, determines whether
a trigger has occurred. On a decision, the captain records its chosen course,
posture, reason, ammunition before the action, and any exception to the order.
The referee validates movement, target and ammunition and records admission and
resolved effects. The commodore and staff see the action only when a report
reaches them.

The present deterministic policy interprets only delivered `hold` text. SO1 is
the contract for the future model-backed path and is not yet parsed or enforced
by the referee. Model calls should be prompted on a delivered order, arrival,
new contact, damage, or ammunition threshold; otherwise the ship may continue
its existing plan under a recorded baseline policy. The full observer record
can show both sides' orders and decisions after the tick closes. Active roles
must receive only their own filtered journals.
