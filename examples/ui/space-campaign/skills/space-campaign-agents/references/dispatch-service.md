# Three Claims dispatch-service standing practices

These practices describe the current campaign's policy-twelve doctrine. The
[campaign contract](../../../README.md) owns the action schemas, transport and
replay rules. The older First Prospect references describe another prototype.

The historical model combines rendezvous, repeated dispatch voyages and the
use of suitable passing vessels. Nelson's correspondence records both sending
important dispatches before a complete fleet return was available and asking
for three brigs or sloops to sustain one communication link that would still
bring news only about monthly. See his letters of
[2 October 1805](https://www.wtj.com/archives/nelson/1805_10a.htm) and
[10 October 1805](https://www.wtj.com/archives/nelson/1805_10d.htm), and the
[rendezvous system described in *Nelson—The New Letters*](https://www.cambridge.org/core/books/abs/nelson-the-new-letters/orders-to-captains/2217AEE51D4E132CFF53565B991D6E66).

## Command responsibility

Headquarters sets the purpose, allocates communication capacity and fuel, and
names reporting needs in ordinary mission objectives. The commodore turns
that intent into distinct captain duties and a known collection rendezvous.
Captains receive those duties through normal delayed orders. Local commanders
continue lawful action while requests and replies travel.

Use existing mission objectives, reporting triggers and typed courier duties.
This doctrine adds no new HQ order fields or reporting-trigger vocabulary.
For example, an inability-report requirement belongs in the objectives; do not
invent an `inability` reporting-trigger enum.

## Reporting priority

- **Material:** enemy contact, significant damage, inability, arrival and
  important mission developments. Prepare a source-linked forward dispatch in
  the current decision, or use the permitted single operational deferral.
  Assess the need for ships, a monitor, fuel or another messenger.
- **Routine:** ordinary progress, cargo and readiness quantities. Consolidate
  these returns on the twelve-tick cadence, preserving the original sources.
  Honour earlier reporting requirements in delivered orders.
- **Transport unavailable:** keep the prepared traffic, record the reason and
  arrange the next legal conveyance. Preparation does not consume a fictitious
  messenger or deliver information to headquarters.

Report classification and alert severity are separate. A useful arrival or
mission report can warrant prompt transmission without a critical alert.

## Staff evidence and dispatch review

Read the exact sources and dates of the reports under discussion. Retrieve an
original if the initial evidence window does not contain it. Use newer home
traffic and movement assessments alongside older squadron returns; do not
describe an old position or fuel return as the present situation. A report
about one hull does not establish the position or readiness of its entire
squadron. A resumed review may concern previously received traffic.

Check a packet's recipient and collection route against the latest authorised
information and the commander's intended rendezvous. Explain the chosen route
when the recipient's location is uncertain. Preserve a pending inquiry and its
reply expectation in the conversation until received evidence disposes of it.

A proposal has a recorded identity and revision. A conditional intention in
the conversation is not a prepared or queued dispatch; describe it as an
intention and present an exact proposal when dispatch is required.

## Continuing messenger duty

1. Collect compatible traffic at the authorised rendezvous. Bundle related
   routine reports to conserve scarce packet capacity and voyages.
2. Deliver through the existing radio, handover and custody operations. Keep
   the observation, authorship, dispatch, handover and receipt times.
3. At home, enter port and replenish from available finite stocks as required.
   Collect ready orders, replies and return confirmations through their normal
   delayed handover. Do not wait indefinitely for new employment.
4. Return to the locally communicated field rendezvous unless a delivered
   retask changes the duty. Use only received knowledge if the command has moved.
5. Repeat the service. A delivery should not leave a serviceable packet boat
   permanently idle at home while its squadron awaits news or orders.

Urgent traffic can preempt an older survey or hold plan under the existing
rules. Routine traffic does not gain that privilege merely by joining a bundle.
A ship still needs a legal route, jump fuel, endurance and a usable hull.
Zero jump fuel permits in-system movement; port replenishment requires an
inner-zone hold. Remote supply requires an actual co-located auxiliary.

A packet boat or scout carries sealed traffic it is authorised to transport.
Its captain uses routing headers and witnessed handovers. The body is available
only to its authorised author and addressee. Remote delivery becomes known to
the sender through a physically returned confirmation or reply.

## Suggested order wording

> Maintain dispatch service between Aster and the Kestrel collection rendezvous.
> Carry material intelligence at the first practicable opportunity. Consolidate
> routine returns on the twelve-tick cadence. On completing delivery, replenish
> as needed, collect available orders and confirmations, and return to the
> rendezvous. Report inability and request the support needed to restore service.

This is game order wording inspired by naval dispatch practice, not a historical
quotation. The examples use the Union's public place names; the League applies
the same duties through its own headquarters and authorised routes.
