# Space Campaign: Commander's Guide

You command a fleet across several star systems from a distant headquarters.
Your opponent — whether an AI commander or another person — operates under the
exact same physical laws and communication delays.

What makes the game challenging is not memorizing complex tables, but **deciding
under delayed information**: orders take time to reach the frontier, reports take
time to come home, and your ships must act sensibly while out of contact.

---

## 1. Universe Laws vs. Your Military Protocol

Two different sets of rules shape how your fleet behaves:

1. **Universe Physics (Same for Everyone):**
   How fast ships move and jump, how sensors detect contacts, how combat and
   screening resolve, how mines and defence monitors are built, and how radio
   and physical courier boats carry messages. Neither player can bend physics or
   see through the fog of war.
2. **Your Military Protocol & Standing Orders (Chosen by Each Player):**
   How *your* fleet organizes command, initiative, reporting, and risk when out
   of radio range. You and your opponent do **not** have to use the same
   military protocol! For example:
   - Under **Mission Command** (`protocols/mission-command.rxs`), your
     commodores adapt locally to threats and opportunities, run a continuous
     packet-boat shuttle between the squadron rendezvous and home port, send
     immediate couriers on contact/survey/damage, and bundle routine status every
     12 ticks (3 days).
   - Under **Centralized Control** (`protocols/centralized-control.rxs`), your
     commodores hold their assigned system objectives strictly until new HQ
     orders arrive, conserve higher ammunition reserves, and report on a tighter
     8-tick (2-day) routine schedule.
   - During play, you can override standing orders for any squadron or ship by
     sending a new order — taking effect once that order physically arrives.

---

## 2. Space, Time, and Communications

- **Ticks and Zones:** Each tick is **6 hours** (4 ticks = 1 day). Every star
  system has three zones:
  - **Zone 1 (Inner):** Home port servicing or frontier deposit site.
  - **Zone 2 (Patrol):** Approach buffer between outer jump points and inner
    installations.
  - **Zone 3 (Outer):** Jump limit where interstellar jumps begin and arrive.
- **Movement and Jumps:** A ready ship moves 1 zone per tick (a damaged ship
  takes 2 ticks). Jumping requires reaching Zone 3 and spending jump fuel:
  - **Standard hulls** spend **1 fuel** and take the route's full jump time.
  - **Express packet boats** spend **2 fuel** and take **half** the route's jump
    time (rounded up), making them your fastest couriers — at a steady fuel cost.
- **Radio vs. Couriers:**
  - **Within a system**, radio delivers orders and reports on the **next tick**.
    At home, port traffic control reports friendly departures and arrivals to HQ
    one tick later.
  - **Between systems**, radio cannot cross jump space. A **packet boat** or
    **scout** must physically carry sealed dispatches across jump routes.
- **Dated Evidence:** Every report on your HQ board shows **when it was
  observed**, **when it was dispatched**, and **when it arrived**. Your staff
  adviser sees the exact same delivered evidence you do — never hidden enemy
  positions or reports still in transit.

---

## 3. Ships, Sites, and Combat

### Ship Roles

| Role | Armed? | Primary Purpose |
| --- | --- | --- |
| **Flagship** | Yes | Squadron command ship; fights and screens vulnerable ships in its zone. |
| **Escort / Raider** | Yes | Warship for screening convoys (`escort`) or harrying rival routes (`raider`). |
| **Transport / Carrier** | No | Carries mining rigs, defence-monitor kits, and up to 6 units of mined catalyst. |
| **Scout** | No | Surveys unknown frontier sites (2 ticks in Zone 1) and carries up to 2 packets. |
| **Packet Boat** | No | Fast unarmed courier (half jump time for 2 fuel); carries up to 2 sealed packets. |
| **Auxiliary** | No | Mobile tender carrying spare fuel and ammunition to resupply ships in the field. |
| **Defence Monitor** | Yes (Heavy) | Assembled from a kit at a site's Zone 1; formidable local defender that cannot jump. |

### Exploring and Developing Frontier Claims

In **The Three Claims**, you command the **Union** from **Aster** while the
**League** operates from **Vey**. Between you lie **Kestrel** (4 ticks from
Aster, 8 from Vey), **Nadir** (6 from each), and **Hallow** (8 from Aster, 4
from Vey), with 4-tick lateral routes connecting the frontier systems:

1. **Survey first (2 ticks, Zone 1):** Frontier leads start with unknown yield
   and hazard. A scout surveying uninterrupted in Zone 1 discovers both.
2. **Establish a mine (3 ticks, Zone 1):** A transport carrying a mining rig
   installs extraction at a productive site, generating catalyst into local
   stock each uncontested tick.
3. **Fortify or haul:** Assemble your **defence monitor kit** (4 uninterrupted
   ticks in *Three Claims*; 8 in *First Prospect*) to secure a vital claim, and
   use transports to haul mined catalyst back to your home port.
4. **Sustain the line:** Home port reserves of fuel, ammunition, repair, and
   refit capacity are finite. Every express courier trip costs fuel, and ships
   operating far from home need periodic port rotation or an auxiliary tender.

---

## 4. Commanding from Headquarters

1. **Review Dated Intelligence:** Check confirmed reports, last known friendly
   positions, staff movement estimates, and overdue courier returns.
2. **Consult Your Staff Adviser:** Write questions or intent in plain language
   (for example: *"Send Vale Squadron to survey Kestrel with Dispatch running a
   packet circuit to Aster; hold Arden at Aster until Kestrel's yield is known,
   or propose a two-pronged opening"*).
3. **Approve Exact Orders:** Your staff adviser recommends options and drafts an
   explicit set of orders and standing parameters (`destination`, `rendezvous`,
   `reserve_ammo`, `preserve_at`). Nothing leaves HQ until **you** approve the
   draft — you can revise it, discard it, or pass and set your next review time.
4. **Step or Run the Clock:** Advance one 6-hour tick at a time for deliberate
   turn-based play, or run until the next material receipt or scheduled review.
   You can also hand control of either side between a human player and an AI
   commander at a clean turn boundary without losing that headquarters' history
   or pending work.
