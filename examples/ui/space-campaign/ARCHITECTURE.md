# Space Campaign Architecture

## 1. Purpose and Core Principles

`examples/ui/space-campaign` is a **lightweight, showcase-quality Level G cREXX
example** demonstrating how a deterministic command game under imperfect
information hosts both human commanders and asynchronous LLM officers.

Every design and implementation choice is governed by five non-negotiable
principles:

1. **Simple, Maintainable, Pure-cREXX Showcase Code:** The complete game,
   platform, headless runners, and tests are **100% pure Level G cREXX and
   RexxScript (`.rxs`)** — **no Python** scripts, harnesses, or test wrappers.
   The entire implementation targets **~3,000–3,800 lines of readable Level G
   cREXX** across seven focused modules, with zero compiler warnings.
2. **Zero Backward Compatibility:** There is **one** current design and **one**
   current save schema. There are no `policy_v*` switches, compatibility flags,
   or migration ladders. Incompatible save files are refused cleanly before any
   state mutation.
3. **Native Typed Data — No Internal JSON Model:** In memory, all entities,
   orders, packets, projections, and results are **typed Level G cREXX classes**.
   Declarative configurations (military protocols and scenarios) are pure
   **RexxScript (`.rxs`)** files emitting simple Rexx record lines. Domain
   commands and replay logs use a concise line-oriented `verb key=value` grammar.
   JSON is used **only** inside the external HTTP LLM provider adapter where an
   external provider API requires it.
4. **Strict Four-Layer Separation:** The **Command & Agent Platform**, the
   **Universe (Physics, Information Law, and Domain Language)**, **Per-Player
   Military Protocols & Standing Orders**, and the **Specific Scenario** are
   separate layers with one owner per rule family.
5. **Deterministic External-Input Replay:** The simulation is a pure function of
   initial scenario + player protocol bindings + external inputs (human/AI HQ
   submissions, controller handovers, and committed officer action submissions).
   Internal micro-steps are never journaled, and replay never invokes an LLM.

---

## 2. The Four-Layer Architecture

```text
+-----------------------------------------------------------------------+
| Layer 4: Specific Scenario (scenarios/*.rxs -> sc_scenario.crexx)     |
|   Map, jump routes, sides, starting forces, hidden site yields/       |
|   hazards, initial appointments & standing orders, victory rules.     |
+-----------------------------------------------------------------------+
                                   |
                                   v
+-----------------------------------------------------------------------+
| Layer 3: Player Military Protocols & Standing Orders                  |
|          (protocols/*.rxs -> sc_protocol.crexx)                       |
|   Per-player / per-side military doctrine, delegation latitude,       |
|   reporting triggers & consolidation cadence, courier circuit rules,  |
|   engagement/preservation thresholds, role charters, standing orders. |
|   (Each human or LLM player can run a different protocol!)            |
+-----------------------------------------------------------------------+
                                   |
                                   v
+-----------------------------------------------------------------------+
| Layer 2: Universe Physics, Information Law & Domain Language          |
|          (sc_universe.crexx, sc_language.crexx)                       |
|   Single source of truth for star/zone topology, jump & endurance     |
|   math, simultaneous combat & screening, mining/monitors/logistics,   |
|   1-tick radio vs. physical courier custody, strict fog-of-war        |
|   projection (RoleView), and the universe's command/query language.   |
+-----------------------------------------------------------------------+
                                   |
                                   v
+-----------------------------------------------------------------------+
| Layer 1: Command & Agent Platform                                     |
|          (sc_platform.crexx, sc_llm_adapter.crexx,                    |
|           sc_store.crexx, sc_ui_ansi.crexx)                           |
|   Game-agnostic seat/controller management (human or LLM, fenced      |
|   handover), turn/clock modes, wake-first taskpool agent runner,      |
|   SQLite checkpoint + external-input log, and UI/client transport.    |
+-----------------------------------------------------------------------+
```

### Why These Four Layers Must Remain Distinct

| Layer | Question It Answers | What It Must NEVER Contain |
| --- | --- | --- |
| **1. Platform** | *Who controls each seat, when does the clock advance, which woken seats need asynchronous consultation, and how are external decisions persisted and displayed?* | Starship physics, fuel/jump math, combat targeting, naval reporting cadences, or scenario names. |
| **2. Universe** | *What is physically possible in this universe, how fast do ships and messages move, what can an office or ship physically observe, and what verbs exist to inspect or act in the world?* | Assumptions about a single player's doctrine (e.g., hardcoded 12-tick routine cadence), UI layout, LLM HTTP transport, or hardcoded scenario maps. |
| **3. Military Protocol & Standing Orders** | *How does THIS player's military force operate within the universe — when do subordinates wake, report, retreat, reserve ammo, or shuttle couriers when out of contact with HQ?* | Overrides to physical law, access to hidden enemy state, or assumptions that the opponent uses the same military protocol. |
| **4. Scenario** | *What star systems, routes, ships, officers, hidden deposits, default protocols, and victory conditions define THIS match?* | Procedural rule branches inside the Universe engine or Platform coordinator. |

---

## 3. Layer 1: Command & Agent Platform

### 3.1 Offices, Seats, and Symmetric Human/LLM Control

The platform manages **Command Seats** bound to domain offices:

- **Headquarters Seats (`hq-1`, `hq-2`, ...):** One per side. Any HQ seat may be
  controlled by a **Human** (via the `lib/ui` ANSI terminal client or a future
  web client), an **LLM Commander**, or a **Deterministic Script/Test Driver**.
  Both sides use the exact same HQ workflow, staff consultation loop, and
  command admission boundary — there are no "Side 1 human privileges" or special
  AI backdoors.
- **Subordinate Officer Seats (Commodores and Captains):** Controlled by
  standing-order automation when asleep, and by bounded LLM officer consultations
  (or deterministic test controllers) when woken. The seat abstraction reserves
  clean room for a human player to assume a subordinate post in the future
  without changing Layer 2.

### 3.2 Fenced Controller Handover

A `ControllerGrant` binds `(seat_id, controller_kind, controller_id, generation)`:

1. Handing over a seat (e.g., human to LLM, LLM to human, or reconnecting a
   client) atomically increments `generation`.
2. The incoming controller inherits the office's lawful knowledge, official
   staff dialogue, sent orders, current unapproved draft proposal, and
   unresolved reports. It never receives another controller's private unsent
   scratch buffer or raw model diagnostics.
3. Every asynchronous staff or officer completion carries the `(seat_id, tick,
   generation)` tuple under which it was started. Completions arriving with a
   stale `generation` or stale `tick` are discarded before admission.

### 3.3 Headquarters Consultation and Proposal Workflow

Both human and LLM headquarters controllers interact through one workflow:

```text
Inspect dated HQ RoleView
  ├─ Pass / set next scheduled review tick
  └─ Consult Staff Adviser (optional, side-bound RoleView only)
       └─ Draft or revise OrderProposal (1..N orders/dispatches)
            ├─ Revise / Discard
            └─ Approve & Submit (atomic admission at current generation)
```

- A **Staff Adviser** sees the exact same `RoleView` and side-local military
  protocol as its HQ commander — zero extra map, site, or enemy truth.
- Staff advice and draft proposals **never** self-approve; only the active HQ
  controller grant can submit an approved proposal or advance/pass its window.

### 3.4 Wake-First Asynchronous Agent Execution

Most hulls on most ticks are mid-jump, mid-survey, holding station, or steaming
along an ordered route. Calling an LLM for every officer on every tick wastes
latency and tokens.

At the start of a tick's decision phase:

1. For each subordinate officer seat, the platform calls Layer 3's fast,
   pure-cREXX **Wake Gate** (`check_wake(role_view, protocol, standing_order)`)
   **before** constructing any prompt text.
2. **Sleeping seats (`wake = 0`):** Immediately receive their deterministic
   standing-order action from Layer 3 (`evaluate_standing_order`). Zero prompt
   construction, zero worker tasks, zero LLM calls.
3. **Woken seats (`wake = 1`):** Receive an immutable `RoleView` snapshot and a
   bounded tool/command session on the `taskpool` worker pool (up to `N`
   concurrent inference lanes). Within one tick budget (e.g., max 3 model turns
   for `show`/`calc` queries or validation error repair), the officer submits an
   action via `submit`.
4. **Bounded Failure & Fallback:** If an LLM provider errors, times out, or
   exhausts its 3-turn repair budget without a valid `submit`, the platform logs
   a technical fallback outcome, leaves any unhandled alert/report duty pending
   for the next tick (never silently clearing the obligation!), and applies
   Layer 3's safe `evaluate_standing_order` action so the campaign clock never
   deadlocks.

### 3.5 Persistence and Deterministic Replay (`sc_store.crexx`)

One local SQLite database (`rxsqlite`) stores a campaign:

| Table | Purpose |
| --- | --- |
| `campaign_meta` | Schema version (`SC-GREENFIELD-1`), scenario ID & `.rxs` source, per-side protocol IDs & `.rxs` sources, random seed, current closed tick. |
| `controller_grants` | Current `(seat_id, controller_kind, controller_id, generation)` and clock mode. |
| `external_inputs` | Append-only ordered log of `(seq, tick, seat_id, generation, input_kind, command_block, reason)` for every admitted HQ submission, handover, and committed officer decision. |
| `world_checkpoints` | Periodic serialized snapshot of the authoritative in-memory `UniverseState` at closed ticks for fast resume without replaying from tick 0. |

- **No internal micro-step journaling:** Intermediate worker retries, prompt
  strings, and internal phase transitions are not part of durable state.
- **Exact offline replay:** Starting from `campaign_meta` (or a closed
  `world_checkpoints` row) and feeding `external_inputs` in `(tick, seq)` order
  reproduces the exact authoritative `UniverseState` and per-role views with
  zero LLM calls.

---

## 4. Layer 2: Universe — Physics, Information Law & Domain Language

`sc_universe.crexx` and `sc_language.crexx` hold **all** rules of the game
universe in one place.

### 4.1 Four Distinct Domain Identities

| Identity | What Travels With It |
| --- | --- |
| **Office** (`hq-1`, `commodore-post-1`, `ship-post-1`) | Command authority, chain of command, official inbox/outbox, delivered orders, and unresolved reports awaiting disposition. |
| **Officer** (`commodore-1`, `captain-1`, ...) | Personal service history across dated appointments, personal working notes, and learned side military protocol. |
| **Hull** (`1: UCS Vigilant`, ...) | Physical location, zone, damage, fuel, ammo, cargo, endurance, rig/kit equipment, physical packet custody, and ship's deck log. |
| **Side** (`1: Union`, `2: League`) | Home system, finite port reserves (`fuel`, `ammo`, `repair`, `refit`), victory score components, and active `MilitaryProtocol` binding. |

A commodore embarked aboard a flagship occupies the formation command office
while the flagship's captain continues to command the hull itself.

### 4.2 Space, Time, Movement, Combat, and Logistics

1. **Time & Topology:** 1 tick = 6 hours (4 ticks = 1 day). Each star system has
   three concentric zones: `1` (Inner / Port / Deposit Site), `2` (Patrol), and
   `3` (Outer Jump Limit). Systems connect via undirected `Route(sys_a, sys_b,
   base_ticks)`.
2. **In-System Motion:** A `ready` (`damage=0`) mobile hull moves 1 adjacent zone
   per tick. A `damaged` (`damage=1`) hull requires 2 ticks per zone step.
   `disabled` (`damage=2`) and `destroyed` (`damage=3`) hulls, as well as
   activated system-defence monitors, cannot move between zones or jump.
3. **Interstellar Jump:** Starts only in Zone `3` along a valid route. Standard
   mobile hulls spend `1` fuel charge and transit for `base_ticks`. Express
   `packet` hulls spend `2` fuel charges and transit for `ceil(base_ticks / 2)`
   ticks. Jumping hulls are completely isolated (no sensors, combat, or radio)
   and emerge in the destination's Zone `3`.
4. **Endurance & Servicing:** Mobile hulls consume `1` endurance point per active
   tick out of home port. Holding in the home system's Zone `1` replenishes fuel,
   ammo, endurance, and repairs damage from the side's finite port stocks. An
   `auxiliary` hull can transfer carried `supply_fuel` and `supply_ammo` to a
   co-located friendly hull during a co-located inner/patrol/outer hold.
5. **Sensors:**
   - `scan`: Detects hulls in the **same and adjacent** zones; identifies hull
     class, name, side, and damage state in the **same** zone (adjacent contacts
     appear as unconfirmed signatures). Reveals an active scan signature to same
     and adjacent zones.
   - `quiet`: Detects and identifies hulls in the **same** zone only; emits no
     active scan signature.
6. **Simultaneous Combat & Screening:** Occurs when hostile hulls share a zone.
   Each armed hull (`flagship`, `escort`, `raider`, or active `monitor`) in
   `engage` posture with `ammo > 0` and `damage < 2` fires 1 shot, spending 1
   ammo. Shots resolve **simultaneously** at the combat step:
   - Default target priority in zone: unscreened high-value work hull
     (`transport`/`carrier`, `auxiliary`, `packet`, `scout`), otherwise lowest-ID
     hostile combatant.
   - **Screening:** A friendly `flagship` or `escort` (`damage < 2`) in `screen`
     (or `engage` while assigned screen) in the same zone intercepts hits aimed
     at friendly non-combatant hulls in that zone.
   - Each hit advances damage by one step: `0 (ready) -> 1 (damaged) ->
     2 (disabled) -> 3 (destroyed)` and interrupts multi-tick site work.
7. **Frontier Sites, Mining & Monitors:**
   - Frontier Zone `1` sites begin with hidden `yield` and `hazard`.
   - **Survey:** Uninterrupted inner-zone `survey` by a `scout` (2 ticks) reveals
     true `yield` and `hazard` locally to that scout.
   - **Establish Mine:** Uninterrupted inner-zone `mine` by a `transport` carrying
     a `rig` (3 ticks) consumes the rig and activates extraction, adding
     `max(0, yield - hazard_penalty)` catalyst to local site stock each
     uncontested tick. Transports `load` (up to cargo capacity 6) and `unload` at
     home Zone `1`.
   - **Assemble Monitor:** Uninterrupted inner-zone `build_monitor` by a
     transport/carrier with `monitor_kit=1` (4 ticks in *Three Claims*;
     scenario-configurable, e.g. 8 ticks in *First Prospect*) activates a
     powerful non-jumping defence monitor at that site. Unopposed hostile fire
     on the assembling ship interrupts and sets back progress.

### 4.3 Deterministic Six-Stage Tick Order

Every tick `T -> T + 1` resolves in one fixed order:

1. **Communications & Custody Delivery:** Deliver due 1-tick in-system radio
   copies, complete co-located courier packet handovers/deliveries, and post
   1-tick home-station traffic observations to HQ.
2. **Wake Gate & Action Admission:** Freeze lawful `RoleView` projections at `T`;
   collect admitted HQ orders, woken officer submissions, and sleeping officer
   standing-order actions.
3. **Movement & Jump Transitions:** Advance zone steps, start jumps, and land
   arriving jumps in destination Zone `3`.
4. **Simultaneous Combat:** Resolve shots, screening interceptions, ammo expenditure,
   and simultaneous damage transitions in every contested zone.
5. **Site Work, Logistics & Port Servicing:** Advance survey, rig installation,
   mine output, monitor assembly, cargo transfer, auxiliary resupply, port
   refit, and endurance drain.
6. **Sensors, History & Victory Check:** Compute post-move `scan`/`quiet`
   observations, record immutable dated facts into lawful history grants, and
   evaluate the scenario's terminal/victory rule.

### 4.4 Information Physics & Sealed Custody

- **In-System Radio:** Reaches friendly offices/hulls in the **same star system**
  on `T + 1` (1-tick delay). Does not cross jump routes.
- **Interstellar Courier Custody:** Across systems, orders, reports, and receipts
  exist as physical `Packet` objects loaded onto a carrying hull (`packet` boat:
  capacity 2; `scout`: capacity 2; other hulls: self-addressed or local relay).
  - A carrying captain sees routing metadata (`packet_id`, `from`, `to`,
    `authored_tick`, `priority`) so it can route and hand over the packet.
  - The message body and structured order payload are **sealed**: the Universe
    refuses content access to everyone except the author and the intended
    recipient office upon lawful delivery.
  - Every report/order retains four distinct timestamps: `observed_tick` (for
    observations cited), `authored_tick`, `dispatched_tick`, and `received_tick`.
  - Acceptance of an order at HQ is **never** receipt by the squadron, and
    authoring a report in Kestrel is **never** visibility at Aster.

### 4.5 The Universe Domain Language (`sc_language.crexx`)

One tiny, human-readable line grammar serves human CLI entry, staff proposals,
woken officer tool calls, and deterministic unit tests. Tokens are whitespace-
separated `key=value` pairs with double-quoted strings (`"..."`) for prose:

```text
# Read-only queries against the caller's frozen RoleView (0 world mutation):
show view=status
show view=contacts
show view=orders
show view=inbox [since=24]
show view=history [scope=hull|officer|office] [limit=10]
calc kind=route from=1 to=3 role=packet
calc kind=endurance hull=19

# Staged decisions for the current seat (validated immediately against RoleView):
act do=jump to=2
act do=move zone=1
act do=engage
act do=screen target=2
act do=survey
standing hull=19 duty=courier home=1 rendezvous=2
order to=formation:1 mission=survey dest=2 rendezvous=2 reserve_ammo=1 preserve_at=1 text="Survey Kestrel; hold rig until clear."
send to=hq-1 kind=report priority=urgent cites=obs-14 text="Kestrel yield 2, hazard 0; no League contact."
transfer packet=pkt-7 via=hull:19
note text="Expect Dispatch back at tick 18."

# Commit the seat's turn:
submit reason="Jumping to Kestrel per HQ order ord-2."
pass review_in=4 reason="Awaiting Kestrel survey packet before committing Arden."
```

**Hard Law vs. Tactical Judgment:**
`sc_language.crexx` + `sc_universe.crexx` reject **illegal syntax, unauthorized
principals, nonexistent IDs, sealed-content snooping, and physically impossible
immediate actions** (e.g., jumping from Zone 1 or firing with 0 ammo). They
**never** reject a physically legal choice merely because it departs from
advisory military doctrine (for example, retreating early, holding in port, or
deferring a report); instead, the decision and reason are recorded in the
officer's log and the physical consequences unfold naturally.

---

## 5. Layer 3: Per-Player Military Protocols & Standing Orders

Different militaries — and different human or LLM players — fight differently
under identical physical laws. Layer 3 (`sc_protocol.crexx` + `protocols/*.rxs`)
makes military protocol and standing orders a **first-class, per-player
configuration** rather than hardcoded referee rules.

### 5.1 What a Player's Military Protocol Configures

Each side binds a `MilitaryProtocol` profile at campaign start (defaulted by the
scenario, overridable per player — so Union and League can run completely
different protocols, and an LLM vs. LLM experiment can pit two doctrines against
each other under identical seeds):

1. **Delegation & Initiative (`delegation_mode`):**
   - `mission_command`: Commodores retask hulls locally, shift rendezvous when
     threatened, and withdraw from unfavourable odds without awaiting HQ.
   - `centralized`: Commodores hold assigned system objectives strictly until
     relieved by delivered HQ orders unless hull survival is immediately at risk.
2. **Reporting & Courier Practice:**
   - `urgent_triggers`: Events that immediately wake an officer and request
     prompt courier dispatch (e.g., `contact damage inability survey_done
     arrival`).
   - `routine_cadence_ticks`: Interval for consolidating routine readiness,
     mining stock, and progress returns (e.g., `12` ticks = 3 days vs. `8` ticks
     = 2 days).
   - `courier_circuit`: Default packet-boat/courier cycle (`continuous_shuttle`
     automatically cycles `rendezvous -> home_port (deliver + refuel + collect)
     -> rendezvous`; `on_demand` holds at rendezvous or port until dispatched).
3. **Default Combat & Preservation Thresholds:**
   - `default_reserve_ammo`: Minimum ammo conserved for self-defence during
     withdrawal (`0..6`).
   - `combat_preserve_at` / `support_preserve_at`: Damage threshold (`1=damaged`,
     `2=disabled`) at which combat vs. non-combat hulls default to evading/
     withdrawing.
4. **Role Charters & Signal Brevity (`hq_charter`, `staff_charter`,
   `commodore_charter`, `captain_charter`, `signal_format`):**
   - Concise, bounded operational instructions composed into prompts **only for
     officers of that side**. A side's protocol ID and text are private to that
     side: changing Side 2's protocol never alters Side 1's prompts, views, or
     errors.

### 5.2 Standing Orders and the Wake Gate

Every hull and formation holds an active `StandingOrder` object:

- `duty`: `hold | transit | patrol | escort | survey | mine | build_monitor |
  haul | courier | resupply | refit | withdraw`
- `destination_system`, `target_zone`, `rendezvous_system`, `protect_hull_id`
- `reserve_ammo`, `preserve_at`, `reporting_triggers`, `routine_cadence_ticks`
- `source_order_id`, `effective_tick`

`sc_protocol.crexx` exposes two pure, deterministic procedures over
`(RoleView, MilitaryProtocol, StandingOrder)`:

1. **`check_wake(...) -> WakeDecision`:**
   Returns `wake = 1` (with concise `reasons[]`) **only** when a material event
   requires officer judgment:
   - A new order, inquiry, or material report was delivered this tick;
   - Hostile contact is detected or combat/damage occurred;
   - A multi-tick transit, jump, survey, rig installation, monitor build, or
     port refit just completed;
   - A current standing duty became physically blocked (e.g., 0 jump fuel,
     depleted port stock, lost protected hull);
   - An unresolved urgent report/action obligation remains open from an earlier
     tick, or a scheduled review / routine reporting cadence tick arrived.
2. **`evaluate_standing_order(...) -> CommandSubmission`:**
   Computes the deterministic default Universe action for a sleeping officer (or
   timeout fallback): e.g., advance one zone toward outer jump point, execute the
   next leg of a courier shuttle, screen the assigned transport in-zone, load/
   haul mined catalyst, or hold in inner port for refit.

---

## 6. Layer 4: Specific Scenario (`scenarios/*.rxs`)

Scenarios are pure data scripts evaluated once at campaign creation by
`rexxscript1` inside a zero-I/O, fuel-bounded sandbox. Instead of concatenating
JSON strings, `.rxs` files emit clean record lines via `say`:

- `scenarios/first-prospect.rxs`: 3 systems (`Aster`, `Kestrel`, `Vey`), 6 hulls,
  32-tick horizon — Union carrier & escort try to deliver and assemble the
  Kestrel monitor while a League raider & scout try to delay or disrupt it.
- `scenarios/three-claims.rxs`: 5 systems (`Aster`, `Kestrel`, `Nadir`, `Hallow`,
  `Vey`), 9 routes, 2 sides, 4 squadrons, 20 mobile hulls + 6 inactive site
  monitor slots, unknown frontier yields/hazards, finite home port reserves, and
  configurable open or scored horizon.

`sc_scenario.crexx` validates all cross-references (unique IDs, valid routes,
home systems, formation flagships, officer sides, hull roles, and protocol
names) before constructing the initial `UniverseState`. No scenario ID or name is
hardcoded anywhere in `sc_universe.crexx` or `sc_platform.crexx`.

---

## 7. Module Map and Size Budget

The entire greenfield implementation fits in **seven production Level G modules**
(~3,400 LoC total) plus focused tests:

| Module | Layer | Responsibility | Target Budget |
| --- | --- | --- | --- |
| `sc_universe.crexx` | Layer 2 | Typed world classes (`UniverseState`, `SystemSite`, `Hull`, `Formation`, `Officer`, `Packet`, `Fact`), 6-stage deterministic tick physics, physical comms custody, and lawful `RoleView` fog-of-war projection. | ~900 LoC |
| `sc_language.crexx` | Layer 2 | Line-command tokenizer, schema registry, read-only `show`/`calc` execution against frozen `RoleView`, and staged `act`/`order`/`send`/`transfer`/`standing`/`submit` validation. | ~450 LoC |
| `sc_protocol.crexx` | Layer 3 | `MilitaryProtocol` & `StandingOrder` classes, `.rxs` protocol loader, `check_wake` gate, `evaluate_standing_order` automation, and side-scoped role prompt composer. | ~450 LoC |
| `sc_scenario.crexx` | Layer 4 | Sandboxed `rexxscript1` `.rxs` scenario loader, cross-reference validator, initial `UniverseState` + `StandingOrder` builder, and victory evaluator. | ~300 LoC |
| `sc_platform.crexx` | Layer 1 | Seat & fenced `ControllerGrant` manager, HQ proposal/staff workflow, clock controller, and `taskpool`-backed asynchronous woken-agent turn runner with fallback safety. | ~500 LoC |
| `sc_store.crexx` | Layer 1 | Single-file `rxsqlite` persistence (`campaign_meta`, `controller_grants`, `external_inputs`, `world_checkpoints`) and deterministic external-input replay runner. | ~350 LoC |
| `sc_llm_adapter.crexx` & `sc_ui_ansi.crexx` | Layer 1 | Thin external LLM provider adapter (the only place JSON touches HTTP if needed) + `lib/ui` coloured ANSI headquarters client and CLI/headless runner entry point. | ~650 LoC |

---

## 8. Focused Verification Strategy

Instead of 79 brittle text-snapshot tests locking in historical bugs, quality is
verified by **five focused, fast behavioral test suites** with independent
hand-calculated expectations:

1. **`test_sc_universe.crexx` (Layer 2 Physics & Fog-of-War):**
   Verifies zone movement, standard vs. express packet jump duration/fuel,
   simultaneous combat & flagship screening, survey/mining/monitor assembly,
   1-tick radio vs. multi-tick courier custody, sealed packet privacy, and
   strict **hidden-state invariance** (mutating unseen enemy ships, site yields,
   or enemy protocols leaves a role's `RoleView` identical).
2. **`test_sc_language.crexx` (Layer 2 Domain Language):**
   Verifies command parsing, `show`/`calc` queries against frozen views,
   authority checks (captains cannot issue HQ orders; nobody can read sealed
   bodies), and hard-law vs. tactical-deviation admission.
3. **`test_sc_protocol.crexx` (Layer 3 Protocols & Standing Orders):**
   Loads `mission-command.rxs` and `centralized-control.rxs` into identical
   worlds; verifies that physical law is identical while wake triggers, routine
   reporting cadences, courier shuttle automation, retreat thresholds, and
   side-private prompt charters differ per player.
4. **`test_sc_platform_replay.crexx` (Layer 1 Seats, Handover, Fallback & SQLite Replay):**
   Verifies symmetric Side 1 / Side 2 HQ workflows, mid-game human <-> AI
   controller handover generation fencing, worker timeout fallback to standing
   orders without losing pending report duties, and exact bit-for-bit SQLite
   replay from `external_inputs` with zero LLM calls.
5. **`test_sc_scenarios.crexx` (Layer 4 End-to-End Scenario Smoke):**
   Loads both `first-prospect.rxs` and `three-claims.rxs`, runs multi-tick
   campaigns (including the hand-computed 21-tick unopposed carrier timeline and
   screened tick-11 encounter in *First Prospect* plus courier round-trips in
   *Three Claims*), and checks zero warnings and clean resource accounting.
