# Space Campaign

`examples/ui/space-campaign` is a lightweight Level G cREXX command-and-control
game showcasing multi-agent LLM officers and human headquarters play under
delayed communications and strict fog of war.

Read these three documents together:

- **[ARCHITECTURE.md](ARCHITECTURE.md):** Authoritative four-layer design, module
  ownership, data contracts, persistence/replay model, and test architecture.
- **[PLAYER_GUIDE.md](PLAYER_GUIDE.md):** How to command a campaign, manage
  delayed intelligence and courier lines, and customize your side's military
  protocol and standing orders.
- **Declarative Specs:** Pure RexxScript military protocols in
  [`protocols/`](protocols/) and scenarios in [`scenarios/`](scenarios/).

---

## Design Principles

1. **Pure cREXX & RexxScript — No Python:** Clean, idiomatic Level G cREXX
   across 8 focused modules plus `.rxs` configurations, warning-free, with all
   universe rules in one maintainable place and zero Python scripts, harnesses,
   or test wrappers.
2. **No Backward Compatibility:** One current design and one save format. No
   version switches, legacy shims, or migration ladders.
3. **No Internal JSON Lock-In:** Typed Level G cREXX classes in memory, pure
   RexxScript (`.rxs`) for scenarios and military protocols, and a readable
   `verb key=value` domain command language.
4. **Strict Four-Layer Separation:**
   - **Layer 1 — Command & Agent Platform:** Game-agnostic seat control (human
     or LLM on either side, plus fenced mid-game handover), turn/clock modes,
     wake-first `taskpool` agent execution, `rxsqlite` persistence +
     external-input replay, and `lib/ui` ANSI client presentation.
   - **Layer 2 — Universe (Physics, Information Law & Domain Language):**
     Star/zone topology, jump & endurance mechanics, simultaneous combat &
     screening, site survey/mining/monitor assembly, 1-tick in-system radio vs.
     physical courier packet custody, strict `RoleView` fog-of-war projection,
     and the domain command/query vocabulary.
   - **Layer 3 — Per-Player Military Protocols & Standing Orders:** Each player
     (human or LLM) selects or customizes their own military protocol
     ([`mission-command.rxs`](protocols/mission-command.rxs),
     [`centralized-control.rxs`](protocols/centralized-control.rxs), or a custom
     profile) governing subordinate initiative, reporting triggers, routine
     consolidation cadence, courier circuit habits, combat preservation
     thresholds, comms style, and hull standing orders.
   - **Layer 4 — Specific Scenario:** Pure RexxScript starting setups
     ([`first-prospect.rxs`](scenarios/first-prospect.rxs) and
     [`three-claims.rxs`](scenarios/three-claims.rxs)) defining systems, routes,
     forces, hidden site yields/hazards, default side protocols, initial
     standing orders, and victory/horizon rules.

---

## Universe Rules Summary (Layer 2)

Every scenario in this universe obeys the same physical and information laws:

1. **Time and Space:** One tick is **6 hours** (4 ticks = 1 day). Every star
   system has three zones: **Zone 1 (Inner / Port / Site)**, **Zone 2 (Patrol)**,
   and **Zone 3 (Outer Jump Limit)**. Ready hulls move 1 zone/tick; damaged hulls
   take 2 ticks/zone.
2. **Interstellar Jumps:** Jumps start in Zone 3 along a charted route and land
   in the destination's Zone 3. Standard hulls spend **1 fuel** and take the
   listed route ticks; express **packet boats** spend **2 fuel** and take
   `ceil(route_ticks / 2)` ticks. Jumping ships cannot sense, fight, or
   communicate mid-jump.
3. **Communications and Fog of War:**
   - **In-system radio** delivers messages within the same star system on the
     **next tick** (`T + 1`).
   - **Interstellar traffic** travels aboard physical ships (`packet` boats or
     `scout` hulls) as sealed `Packet` objects. Carrying captains see routing
     headers (`from`, `to`, `priority`, `authored_tick`) but never sealed body
     text; only author and recipient can read content upon delivery.
   - Every report and order preserves `observed_tick`, `authored_tick`,
     `dispatched_tick`, and `received_tick`. HQ and its staff adviser see **only**
     delivered reports, home-system traffic (1-tick radio), and sent orders.
4. **Sensors:** `scan` detects ships in the same and adjacent zones (identifying
   same-zone contacts) and reveals an active emitter; `quiet` detects and
   identifies same-zone ships without emitting.
5. **Simultaneous Combat and Screening:** Armed hulls (`flagship`, `escort`,
   `raider`, active `monitor`) in `engage` posture with ammo fire 1 shot/tick at
   hostile hulls in the same zone. Hits resolve **simultaneously** (`ready ->
   damaged -> disabled -> destroyed`). A friendly `flagship` or `escort`
   screening in the same zone absorbs hits aimed at friendly transports,
   carriers, auxiliaries, packet boats, or scouts.
6. **Frontier Sites and Logistics:**
   - **Survey:** 2 uninterrupted inner-zone ticks by a `scout` reveals true site
     `yield` and `hazard`.
   - **Mine & Haul:** 3 uninterrupted inner-zone ticks by a `transport` with a
     `rig` establishes extraction; transports haul up to 6 catalyst units home.
   - **Defence Monitor:** Uninterrupted inner-zone `build_monitor` by a kit
     carrier (4 ticks in *Three Claims*, 8 ticks in *First Prospect*) activates
     a powerful non-jumping site monitor; unopposed fire sets construction back.
   - **Supply & Refit:** Home Zone 1 holds replenish fuel, ammo, endurance, and
     repairs from finite port reserves; co-located `auxiliary` ships transfer
     carried fuel and ammo in the field.

---

## Player Protocols & Scenarios (Layers 3 & 4)

### Bundled Military Protocols (`protocols/`)

Any human or LLM player can bind either bundled protocol (or supply their own
`.rxs` protocol) for their side:

| Protocol | Command Latitude | Reporting & Couriers | Combat Posture |
| --- | --- | --- | --- |
| [`mission-command.rxs`](protocols/mission-command.rxs) | Wide commodore initiative; adapt locally and shift rendezvous when threatened. | Prompt couriers on contact/damage/survey/inability; 12-tick routine bundles; continuous packet shuttle. | Escorts screen aggressively (`preserve_at=2`); work hulls withdraw early (`preserve_at=1`). |
| [`centralized-control.rxs`](protocols/centralized-control.rxs) | Strict objective adherence; hold assigned system until HQ retasks unless survival is threatened. | Frequent 8-tick consolidated returns plus immediate contact/inability dispatches; controlled courier release. | Conservative ammo reserve (`reserve_ammo=2`); cautious combat preservation (`preserve_at=1`). |

### Bundled Scenarios (`scenarios/`)

| Scenario | Scale | Strategic Problem |
| --- | --- | --- |
| [`first-prospect.rxs`](scenarios/first-prospect.rxs) | 3 systems, 6 hulls, 32-tick cutoff | Introductory asymmetric clash: Union escorts a monitor carrier to Kestrel while a League raider & scout try to delay activation past Day 8. |
| [`three-claims.rxs`](scenarios/three-claims.rxs) | 5 systems, 4 squadrons, 20 mobile hulls + 6 monitor slots | Full frontier campaign: survey unknown leads at Kestrel, Nadir, and Hallow; sustain packet and supply lines; establish mines and monitors under delayed intelligence. |

---

## Module Layout & Running the Campaign

| Module | Layer | Responsibility |
| --- | --- | --- |
| `sc_universe.crexx` | Layer 2 | Entities, 6-stage deterministic referee, radio/courier packet custody, `O(1)` bounded `RoleView` projection |
| `sc_language.crexx` | Layer 2 | `verb key=value` command & query language (accepts names or IDs, plus rich English `text`/`detail` reports) |
| `sc_protocol.crexx` | Layer 3 | `.rxs` military protocol loader, `check_wake` gate, `evaluate_standing_order`, side-private prompt composer |
| `sc_scenario.crexx` | Layer 4 | `.rxs` scenario loader and cross-reference validator |
| `sc_store.crexx` | Layer 1 | Single-file `rxsqlite` `external_inputs` log and periodic closed-tick `world_checkpoints` |
| `sc_llm_adapter.crexx` | Layer 1 | Stateless `rxfnsg` LLM wrapper (`openai`, `ollama`, `anthropic`, `gemini`, offline `heuristic`) |
| `sc_platform.crexx` | Layer 1 | Seat ownership, fenced handover, staff proposals, 4-lane `taskpool` woken turns + 2-attempt order repair, zero-LLM replay |
| `sc_ui_ansi.crexx` | Layer 1 | Coloured `lib/ui` ANSI headquarters client plus `--headless` and `--replay` CLI entry |

### Headless LLM vs. LLM & Deterministic Replay

```sh
# Run a 100-tick OpenAI vs. OpenAI match on The Three Claims and save to SQLite:
./bin/rxtvm examples/ui/space-campaign/sc_ui_ansi.rxbin ... \
  -a --base-dir /path/to/examples/ui/space-campaign \
     --scenario /path/to/examples/ui/space-campaign/scenarios/three-claims.rxs \
     --provider openai --model gpt-4.1-mini --ticks 100 --headless --verbose \
     --db campaign.sqlite

# Deterministically replay and audit all closed-tick digests with zero LLM calls:
./bin/rxtvm examples/ui/space-campaign/sc_ui_ansi.rxbin ... \
  -a --replay campaign.sqlite
```
