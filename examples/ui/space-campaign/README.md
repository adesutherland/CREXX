# Space Campaign

This directory is the home for a two-sided space campaign UI example. It has
a runnable Level G ANSI game with cREXX staff and officer model effects. The
bounded [`first-prospect.json`](first-prospect.json) fixture gives the first playable
increment a concrete starting position. The [UI plan](../../../lib/ui/PLAN.md)
owns the shared UI contracts and their qualification; this example owns its
game rules and scenario. The [player briefing](PLAYER_GUIDE.md) introduces the
expanded Three Claims campaign without development machinery.

## Game direction

One person commands one side through a general staff; an AI commander controls
the other side through the same order rules. Each side has an AI staff assistant
that advises its commander and summarizes that side's known situation. Ships on
both sides have AI captains: they receive mission orders, act on local
observations, and send reports whose observation and arrival times can differ.
The underlying game state, order delivery, and report delivery must be
authoritative and replayable. AI agents propose orders and local actions;
the game rules resolve their effects.

The intended campaign is not limited to 100 ticks. The legacy Three Claims regression fixture
uses a 100-tick cutoff and score to compare strategies reproducibly. The
scenario-backed default is an open campaign with no automatic victor; its
100-tick witness is a separate test stop. Final campaign-ending objectives
remain open design work.

The playable Three Claims path is a Level G cREXX application from terminal
entry through UI, model effects and referee. The existing Python witness and
history scripts are development tools, not its player interface or model host.
The ANSI view uses the shared coloured terminal renderer, focus, keyboard and
mouse controls. A player writes an instruction to the staff in free text. The
staff sees only that side's briefing and returns advice plus a bounded proposed
order set; the player reviews the exact set before the referee admits and
dispatches it atomically.
The original wording and the staff's interpretation remain in the side's
decision record. Durable headquarters intent reaches the travelling commodore
through physical messages. The commodore gives individual captains typed local
directives and explicitly approved context, preserving the commander's purpose
without disclosing unrelated headquarters or squadron deliberations.

The current reporting increment makes communication a continuing command duty.
Headquarters specifies the reporting purpose and resources through ordinary
orders; commodores arrange local dispatches and known rendezvous, and assigned
couriers collect, deliver, replenish and return under delivered instructions.
Important intelligence leaves promptly; routine traffic is consolidated to a
stated cadence. A written report, a dispatch awaiting transport and a delivered
report remain distinct. The next witnessed campaign starts afresh under this
doctrine and runs to at least one hundred completed ticks or an existing genuine
terminal outcome, with commentary drawn from the player's received information.

## Information boundaries

The game engine alone holds complete state. It constructs a bounded input for
each AI role from information that role has actually received:

| Role | Available information |
| --- | --- |
| Human commander and their staff assistant | The same side briefing: received reports, known friendly status, and sent orders. The assistant has no extra map or enemy-state access. |
| Opposing AI commander and their staff assistant | The opposing side's own briefing, under the same visibility and message rules. |
| AI ship captain | That ship's status, delivered orders and messages, and its own local observations. It does not inherit headquarters knowledge until a message arrives. |

The engine validates every proposed action against the role and current game
rules. It records the input, model response, and accepted action so a session
can replay without asking a model to repeat a decision. A hidden enemy change
must leave a role's input unchanged until that role could observe it or receive
a report. Error messages, UI views, and model prompts must obey the same
boundary. Role memory and recorded model traces stay game-owned and
role-restricted; a staff view never receives the complete trace. The
authoritative scenario fixture is never sent to an AI agent.

Officer inference runs through a server-owned asynchronous effect. Requests
and results carry correlation identities, and the server handles late,
cancelled, failed, or duplicated results before accepting an action. Each
side's client owns its staff assistant, chat and staff prompt, using only that
side's server projection. Staff inference never holds an authoritative tick.
Only the Level G game rules may admit an officer action or headquarters order.

The larger campaign starts with uncertain mining leads. Players survey systems,
establish jump-catalyst extraction, move output, and protect or harry the routes.
Powerful system-defence monitors can manoeuvre within a system but cannot jump.
A heavy carrier moves a monitor in sections; fitting it together takes time and
exposes the new site. Established home systems are costly to attack, while
frontier construction, refuelling, and transport remain contested. Scouts can
carry messages, while the expanded Three Claims campaign gives each field
squadron a faster packet boat and a supply auxiliary.

## Delivery architecture

The intended player interface is a website. A separate game server owns truth,
clock, officer decisions, transport, replay and persistence. An ANSI client,
future browser client and headless AI opponent use the same versioned,
side-bound protocol. Each client owns its staff AI and private dialogue. The
server advertises clock capabilities by mode: a single-player turn-based game
may pause and step; a paced or multiplayer game need not permit unilateral
pause. The server hosts hidden enemy state and its private observer stream;
neither is shipped in browser assets. The same semantic player view and commands
are projected by ANSI and browser hosts. GTK remains a possible later host.

## First playable boundary

**The First Prospect** starts after the first useful deposit has been surveyed.
There are three systems and one contested frontier site. The person commands
the Union, which tries to deliver and assemble a monitor there before the end
of day eight. The AI-controlled League tries to delay that installation by
scouting, intercepting, or raiding the carrier and its escort. Each side has a
scout able to carry orders and reports.
Home-system defences are background constraints; the first play does not need
an assault on a home system, a mining economy, ship construction, or a separate
packet-boat class. The POC uses model-backed decisions for the League commander,
both staff assistants, and ship captains on both sides. Calls occur when a new
order, observation, or staff review presents a decision, rather than on every
time increment.
In the larger campaign, headquarters should choose how many scouts and couriers
to commission or assign. More courier capacity can shorten information delays,
but consumes ships and resources that could otherwise defend or contest a site.

### Physical rules for the first implementation

These are game rules for this bounded scenario, not a claim about real space
travel. Values may change after playtesting. The referee implements the
following transition order and information limits.

1. One simulation tick is six hours; day eight ends after tick 32. At each tick,
   due messages are delivered, every captain receives a snapshot of its own
   local view, all chosen actions are admitted, then movement and jump arrivals,
   simultaneous encounters, construction, and outgoing reports resolve. The
   UI can advance one tick or one day.
2. Every system has an outer jump zone, a patrol zone, and an inner installation
   zone. A ready ship moves one adjacent zone per tick; a damaged ship takes two
   ticks. Ships cannot jump or exchange messages during a jump.
3. A jump begins only in an outer zone, follows a listed route, consumes one
   catalyst charge, and ends in the destination's outer zone. The fixture's
   listed routes take eight ticks. Ships initially carry two charges; a
   disabled ship cannot jump. Refuelling at a home installation takes one tick.
4. In-system radio delivers a message at the next tick. Interstellar messages
   travel aboard a scout-courier; they become available by radio on the tick
   after its arrival. Home-system status radio also arrives on the next tick.
   An accepted order can remain pending or unconfirmed;
   acceptance alone is not delivery. Reports retain observation, dispatch,
   and receipt ticks. Taking a scout home with reports removes it from frontier
   observation. Headquarters may send either an order or a plain message over
   the same routes. Loading a remote packet gives its scout a carry assignment
   in its own inbox; a plain message does not change the destination captain's
   mission order.
5. An active scan detects a ship in the same or adjacent zone, but identifies it
   only in the same zone. Quiet running detects only ships in the same zone and
   does not transmit. Encounters occur only when hostile ships share a zone.
6. Captains may hold, move, jump, scan, run quiet, screen, engage, or evade,
   subject to their delivered orders and ship state. The carrier and scouts
   are unarmed, the escort starts with two ammunition charges, and the raider
   with three. An engaging ship fires one shot per tick at a hostile ship in
   its zone, spending one charge. Target priority is carrier, then ship ID;
   a screening escort in the same zone takes the carrier's hit. Hits from the
   same encounter resolve simultaneously, each adding one damage step:
   ready, damaged, disabled, destroyed. A disabled ship cannot move or screen.
   Evade is a non-firing posture; a captain can retreat by moving outward.
   Model prose never assigns damage directly.
7. The carrier must reach Kestrel's inner zone and remain there for eight ticks
   to activate the monitor. An unopposed raider attack interrupts assembly and
   removes four ticks of progress. Activation ends this bounded scenario with
   a Union win; the jump approach and cargo remain exposed until then.

Hand-played referee timelines anchor the first balance pass:

| Path | Important ticks | Outcome |
| --- | --- | --- |
| Unopposed carrier | Outer at 2, jump starts 3, Kestrel arrival 11, inner at 13, assembly complete at 21. | Union |
| No Union departure | The monitor is still inactive at tick 32. | League |
| Screened arrival | The raider reaches Kestrel first; the escort and carrier arrive together at tick 11. One raider shot damages the screening escort and leaves the carrier intact. | Campaign continues |

The first playable should establish these observable behaviours:

1. Orders reach a ship only after their stated transit time. A captain can
   continue an earlier mission while a replacement order is in flight.
2. Reports retain both observation and arrival times. Each staff view can
   distinguish a current fact from an old report and never reveals an unseen
   enemy position.
3. AI captains on both sides choose bounded local actions from only their ship's
   delivered orders, status, and observations. The opposing AI commander issues
   orders from only the League's known situation, through the same order path
   used by the person.
4. Both sides' AI staff assistants summarize and advise from exactly the side
   information available to their respective commanders. Changing an unseen
   enemy position cannot change any AI input until that information arrives.
   A stale, cancelled, or duplicated model result cannot alter game state.
5. The same starting state and recorded AI decisions produce the same
   authoritative result and per-side journals.
6. The monitor's carrier, delivery, assembly, and activation have distinct
   states. Opposing action can delay activation without requiring a full
   shipbuilding or ground-combat model.
7. The initial ANSI game can be played through the shared UI session with a
   semantic system list, order entry, dated reports, and a staff summary.
   Later GTK and browser views can add a system-and-route graph without changing
   the game model. Every host receives only the active side's projected view.
8. On each captain decision, the ship receives its current position, fuel,
   ammunition, damage, delivered order and local contacts, with access to every
   message delivered to that ship and its own officer and hull histories.
   A bounded initial window and authorised page retrieval may limit a prompt,
   but cannot discard earlier records or replace them with a summary alone.
   Each accepted action adds a dated diary entry with the captain's reason.
   Another ship's private inbox or another officer's private diary must not
   appear in this input; criterion 39 governs assignment changes and retrieval.
9. A scout may carry a packet to another ship and bring observed reports to
   fleet headquarters. Headquarters and the player see a report only when its
   courier arrives and delivers it, with separate observation, dispatch, and
   receipt ticks. A pending or lost packet must not appear in the recipient's
   inbox or the player's received-report list.
10. A captain can store a bounded message addressed to a friendly ship or its
    headquarters, relay it through a friendly ship in the same system, and
    explicitly deliver it when the holder reaches the addressee's system.
    A relay and a delivery are attempted at the next tick. Admission does not
    test a hidden recipient's current position or damage; an unacknowledged
    attempt leaves the packet with its holder. A sealed packet exposes
    sender, destination and timing to its holder, but only its author and
    addressee can read its text. The referee, rather than cryptography, enforces
    this boundary. Refused, pending and lost packets do not appear as received.
11. The game publishes a small, versioned action contract for captain and staff
    agents, including movement, posture and packet actions. Invalid proposals
    leave state unchanged. A captain's own messages and packet handling enter
    its dated diary; no role gets another role's private text or diary. Public
    record IDs are scoped to their side, inbox, or packet author, so gaps
    cannot reveal traffic from other roles.
12. A headless playtest harness can let a separate LLM act as the Union player
    and adviser using only the Union briefing. The player can assign a question
    to its staff for the next review. The harness records prompts, advice,
    proposed orders, admission and visible results in a readable short-session
    transcript. Standard output includes a separately labelled referee witness
    for each resolved tick, showing true ship state and accepted decisions;
    that witness never enters player or adviser prompts. Machine-readable JSON
    lines remain available for inspection. A run demonstrates one delayed order
    and one delivered report;
    failures of the model or its local provider are reported, not replaced with
    invented model decisions. This harness is a test path, not the asynchronous
    model effect required for the first playable.
13. A completed playtest can produce a retrospective military history from its
    complete referee witness and recorded orders, reports and decisions. A
    historian draft and a source-critical revision distinguish events from
    what headquarters could know at the time, carry a numbered evidence index,
    and state uncertainty instead of inventing details. The repeatable review command
    can also stop at a specified tick for an offline observer's interim study;
    full-state interim history is never supplied to active player or ship
    agents. Invalid or incomplete evidence and model failures are explicit.
14. The historian first builds source-linked notes for each tick from changes,
    decisions and delivered information, omitting repeated ship rosters. It
    synthesizes those notes in a separate pass and uses bounded chapter
    summaries when the notes exceed a model context budget. Every compression
    retains its source period; the complete transcript remains the reviewable
    authority. No observer summary enters an active role prompt.
15. A historian observer can receive an immutable record only after a tick
    closes. It runs on its own queue and may lag without delaying or changing
    simulation resolution. Replayed tick IDs are idempotent; gaps remain
    explicit. At campaign end, final synthesis waits for the observer to catch
    up to the terminal tick. Historian drafts and hidden referee facts never
    enter the player, staff or captain information projections.
16. Each vessel has a stable game ID and a separate hull name and named captain.
    Each side has a stable formation ID, displayed under its current commodore,
    and a named staff adviser with an officer rank. Friendly names appear in
    that side's briefing; an enemy name appears only after identity is known.
    The trusted observer log retains both IDs and names without changing the
    information available to active roles.
17. A delivered standing order states mission, engagement discretion,
    ammunition reserve, ship-preservation threshold and reporting triggers in
    a bounded versioned form. A captain or commodore model proposes actions
    only from its own projection when a material decision is due. The game
    records the input identity, order version, proposed action and reason,
    admission or refusal, resolved effect and report timing. Physical legality
    remains referee-owned; a doctrine preference never creates ammunition or
    reveals an unseen enemy. Observer records include both sides, while each
    role's journal remains restricted to its information. Officer orders,
    captain reports and staff advice use the shared operational language guide:
    unit, action, place, observation time, purpose and material constraint.
    They state useful uncertainty next to a decision and omit ritual caveats.
18. Officers have stable IDs independent of name, rank and assignment. A ship's
    history stays with that hull; an officer's experience and service history
    follows the officer. Stable, dated officer-to-hull and command assignments
    and full history across those assignments are required now. A captain
    receives its own officer record and the authorised record of its assigned
    hull, including dated decisions and relevant events; a commander or adviser
    receives only authorised history. Assignment changes do not disclose a
    predecessor's private deliberations. Promotion, transfer-selection gameplay
    and scarce high-capability officer budgets remain later game decisions.
    Their capability differences must be explicit and balanced, rather than a
    hidden advantage or access to referee truth. Criterion 39 supplies the
    complete-history and assignment-isolation checks.
19. The trusted witness exposes monotonically numbered service events with
    explicit links for issued and received orders, accepted captain decisions,
    shots and damage when causality is unambiguous. It records a shot's actual
    target and report observation, dispatch and receipt times. These global
    event IDs stay out of role projections; absent or ambiguous links remain
    explicit instead of being inferred as certain.
20. A structured historian input validates contiguous ticks, service-event
    IDs and parent links, order and report timing, and the terminal result.
    It makes deterministic source-linked tick digests and combines uneventful
    transit or repeated holds into bounded quiet periods without losing any
    tick or material event. The source witness remains available for audit.
21. A historian agent receives bounded episode packets at material changes and
    a terminal packet. It may inspect cited source events to challenge a tick
    digest, marks unsupported claims uncertain, and returns claim-to-source
    references. A machine audit rejects missing, future or mismatched citations
    and known delivery or outcome contradictions. Its narrative uses the voice
    of a later military historian and distinguishes reconstructed events from
    what each headquarters knew through received reports. It does not refer to
    the game referee in the narrative. This offline path uses Sol medium; the
    asynchronous live observer in criterion 15 remains separate. Before an
    account is released, a separate prose review must compare every narrative
    paragraph's concrete locations, zones, times, quantities, actors and report
    chronology with its cited exact sources. The review revises contradictions
    and checks the changed text again. A missing, inconclusive or still failing
    review blocks display. A mechanically valid citation alone does not establish that
    the sentence describes its source correctly. The final history gives a
    gentler human account of difficult decisions: what headquarters or a named commander knew,
    the recorded alternative, the course chosen and its consequence, without
    inventing private feelings or dialogue.
22. A headless model session configures provider, model, reasoning level and
    routine call budget separately for the opposing commander and captains.
    The game opens a tick after delivery, gives each effect only its role
    projection and a correlation ID, admits at most one timely proposal per
    effect, and records prompt identity, response, admission and resolved tick.
    Delivered orders, arrival in a system, new contacts, damage, ammunition
    exhaustion and each tick of an identified same-zone battle require an
    active captain's model decision even when its routine budget is exhausted. A required
    decision names an observed target if it orders fire; a target that moves
    away before combat resolution cannot be silently replaced. A missing,
    failed or refused required decision stops the model tick without a
    deterministic combat choice. Routine ship action stays deterministic
    between these events. Failed, stale, duplicate and cancelled effects
    cannot change an already resolved tick. A complete
    recorded session replays to the same observer outcome without a model call.
    Standard output is a readable transcript of role inputs and admissions,
    Union headquarters knowledge and a separately labelled referee witness.
    The same replay can emit the structured historian sidecar, including every
    closed tick and each report when it becomes visible to Union HQ.
    Orders that request reports must respect the same-system radio and
    interstellar courier rule; an off-system captain cannot radio HQ directly.
23. The expanded campaign offers three frontier opportunities with different,
    initially incomplete value or risk information and only two deployable
    squadrons per side. Each squadron has a named commander aboard a specified
    flagship; that officer's position and communication availability follow
    the ship through movement, jump transit, damage and loss. Headquarters and
    squadron commanders have separate role projections, histories and orders.
    A detached ship does not inherit its commander's private information.
24. Captains send dated contact, damage and mission reports to their travelling
    squadron commander. The commander records how each received report was
    handled, may issue differentiated local orders, and may dispatch a
    source-linked summary or request to headquarters. A report can be grouped,
    acted on, forwarded or deliberately deferred with a reason; delivery alone
    is not consideration or forwarding. Same-system radio and interstellar
    couriers carry reports and confirmations through the delayed route.
    Headquarters sees only received reports, with observation, dispatch and
    receipt times and the reporting squadron. Missing, stale and conflicting
    news remain distinct from known loss; a sender learns remote delivery or
    loss only through received evidence. No role receives referee truth.
    Criteria 38 and 41-42 govern handling, expectations and delivery knowledge.
25. A bounded multi-opportunity scenario gives each side a finite initial
    allocation of fighting ships and courier capacity. The player can assign
    squadrons, reinforce one opportunity, redirect ships or withdraw from an
    overmatched one after receiving reports. Travel, fuel, ammunition and
    commissioning or repair limits make those choices consequential. The
    campaign lasts long enough for at least two report–order cycles; its score
    values sustained site work and delivered material so preserving a force or
    abandoning a site can be rational. The winning calculation and every
    resource change are deterministic and visible in the trusted witness.
26. A witnessed playable session presents the player with new reports from at
    least two squadrons after opening orders, shows when a response can arrive,
    and accepts at least two consequential post-opening allocation, reinforcement
    or withdrawal choices before the test cutoff. An optional live player-view
    witness shows the exact filtered board at each decision, the AI player's
    questions, the staff replies in the same decision window, proposed orders
    and visible acknowledgements in chronological order; it can pause for the
    human observer. The complete referee witness remains in a separate audit
    record and never appears in that view. The opposing AI and both staff
    roles receive only their own side's delivered information. Compare a
    different legal choice from the same recorded state and demonstrate a
    materially different deployment or result. Replay reproduces the session;
    a source-audited military history distinguishes events from what either
    headquarters knew. Human playtesting, rather than an automated assertion,
    determines whether those choices are enjoyable.
27. The player has a side-filtered disposition dashboard with a small system
    and jump-route map. It shows each known opportunity, the player's
    squadrons, the attached commander and flagship, last reported position and
    observation time, pending or acknowledged orders, courier availability and
    feasible order route. Enemy symbols appear only where a received report
    supports them, labelled with source and age; they never move using hidden
    truth. A report selection opens its observation, dispatch and receipt
    times and uncertainty. ANSI provides a navigable semantic equivalent;
    GTK/browser may draw the graph from the same filtered projection. Compare
    the dashboard with each side's briefing and test hidden-state invariance,
    stale contacts, pending orders and a courier lost in transit.
28. Both sides begin with a bounded intelligence estimate of the other's known
    hull classes, broad force strength, established bases, routes and rough
    reinforcement capacity. It does not supply current assignments, exact
    ammunition, fuel, damage or hidden positions. The HQ staff keeps reported
    observations separate from assessed positions derived from those reports,
    known travel limits, friendly orders and stated assumptions. Each assessment
    has an as-of tick, source references, plausible locations or arrival range,
    confidence and competing explanations where warranted. New or conflicting
    evidence revises the assessment without rewriting old reports. The map and
    advice label this as staff inference; changing unseen referee state cannot
    change either side's assessment before information arrives.
29. At each material player, staff, captain or commodore decision, append an
    immutable, role-visible war-diary entry: stable officer and dated assignment,
    decision tick and frozen input identity, current orders, cited reports with
    their observation and receipt times, the staff assessment available then,
    assumptions and alternatives,
    chosen action and reason. Later information creates a new entry that may
    correct an earlier belief; it never silently rewrites one. Routine transit
    ticks need no prose entry. The later historian can compare both sides'
    contemporary diaries with delivered messages and the complete event record,
    identifying reasonable judgments, stale intelligence and hindsight without
    exposing that record to active roles. The complete authorised diary remains
    retrievable across assignment changes; routine prompt windows do not erase
    it. Replay and role-isolation checks cover the entries, frozen inputs and
    their cited sources under criteria 39-40.
30. The expanded test fixture has a deterministic 100-tick window (25 six-hour
    days), not a permanent limit for the intended game. A test or live witness
    may stop earlier and label its result unfinished, retaining the exact
    decisions and evidence for replay. At tick 100 the test score decides Union,
    League or draw for that run;
    both sides see only their own received information until the terminal
    review. A recorded run reproduces the same score, messages and decisions.
31. Information isolation is a campaign acceptance gate. Review every role
    projection and diary field, packet admission/transfer/receipt/loss path,
    model prompt, board, error path, replay record and historian sidecar.
    Active roles and the player receive only a side-and-role tagged projection
    through an allowlisted interface; they cannot address the referee,
    request its truth or observer events, choose a different role, or access
    its process channel. The trusted host alone owns referee lifecycle and
    action admission. Observer history uses a separate host-only channel and
    is never part of a role response, model input or player session. The local
    test bridge is a private host diagnostic, not a client endpoint. Paired hidden
    scenario variants and changed unseen ship states must leave all unaffected
    role inputs, assessments, prompts, decisions and visible errors identical
    until information is observed or delivered. Negative tests cover forged
    report IDs, cross-side orders, sealed couriers, lost packets, stale or
    duplicated model effects and accidental witness text in a role prompt.
    The website delivery must keep the authoritative referee and observer
    stream on a hosted service; local browser assets cannot be claimed to
    conceal enemy state from an inspecting human player. A source review and
    these executable checks are both required before claiming the boundary.
32. The Three Claims terminal game runs entirely through Level G cREXX: the
    shared ANSI UI session presents a coloured, mouse-usable side-filtered
    board; the player types unrestricted staff instructions; an asynchronous
    cREXX model effect interprets them into advice and a proposed order; and
    the player can approve, revise or discard the proposal before admission.
    The UI remains responsive while the model works. A failed, stale or
    duplicated interpretation cannot dispatch an order. The same role-limited
    effect route supplies opposing headquarters, commodores and captains at
    their material decisions; no Python or shell process is in the playable
    path. Exercise a live terminal journey, terminal close during inference,
    invalid order clarification and delayed delivery of the approved intent.
33. In the terminal game, a player can consult Major Ward at any point without
    advancing a tick, including while an officer decision is pending. Advice
    and clarification need not create an order. A revised or invalid draft
    cannot dispatch an earlier proposal. Malformed captain output receives a
    clear syntax response. A rejected captain action receives a bounded,
    captain-only reason or action help from the referee and is retried
    within that tactical turn; after bounded correction the server records a
    lawful standing-plan or safety fallback under the configured clock policy.
    The private exchange is never exposed to headquarters. The player
    can inspect more than one sent order and received report, including full
    intent, source and timing, through width-bounded pages with visible controls.
    When a commodore receives a captain report, the commodore model considers
    it and records an explicit handling decision under criterion 38. A summary
    sent to headquarters is source-linked and takes the physical route;
    headquarters sees the summary only on delivery. Routine captain reports
    follow material own-state or identified hostile-contact changes, plus the
    scheduled status interval, without treating ordinary friendly movement as
    new news. Repeated captain decisions are reserved for active same-zone
    hostile contacts; an unidentified adjacent contact first wakes the captain
    when it appears. Verify the invalid-draft and officer-retry cases in the
    session harness and walk a live campaign through the first delivered Union
    order.
34. Union and League headquarters receive a dated local traffic account of
    their own ships in their home system, including outward movement and jump
    departure, after the normal one-tick local delay. It contains no remote
    position, hidden ship state or enemy assignment. The board and staff
    briefing distinguish this local evidence from the last delivered ship
    report and a dispatched order. Headquarters gets an explicitly labelled
    per-ship movement assessment derived only from those three sources and
    public route times. A movement query must not turn a stale
    opening report into a claim that a squadron remains at home; it states
    what home traffic confirms, what was ordered, and what remains unconfirmed.
    Check a two-squadron departure through tick 9 and the same-side/hidden-state
    boundary in the referee and session harnesses.
35. A headquarters order preserves its original instruction, approved intent,
    objectives, constraints and disclosure decisions as a versioned record.
    Receipt by the commodore wakes a command decision instead of automatically
    copying the headquarters order to every captain. The commodore can issue
    different typed directives and standing plans to individual ships, with
    only approved context fragments. Captains continue their delivered plan
    during silence and record any justified local deviation. Verify an escort,
    transport and courier receiving distinct duties from one intent, a detached
    captain remaining unaware of private command discussion, and changed hidden
    headquarters context leaving that captain's input unchanged until disclosure.
36. A staff proposal has a stable ID and revision and contains the complete
    exact order set, intent, context disclosures and material constraints the
    player will approve. It can address both squadrons in one decision. Whole-set
    approval, revision or discard is the default: no subset is silently dispatched
    and no approval reruns interpretation. Validate the entire set and available
    capacity before committing any member. Invalid, stale or duplicated approval
    changes no orders, routing state or resources. Check a valid two-squadron set,
    a set with an invalid final member, revision during inference, duplicate
    approval and recovery across the approval/commit boundary.
37. The headquarters staff desk is a persistent chronological teletype
    conversation containing player instructions, questions, staff replies,
    clarification, proposal revisions, approval/refusal and delivered-news
    notices. Entries have stable identities, role-visible source links and
    timing. A follow-up can refer to an earlier exchange without retyping it;
    advice does not itself dispatch an order or advance time. Older full entries
    remain navigable through bounded ANSI pages with visible controls. Check
    conversation continuity after new reports, pending officer inference,
    revision, restart and narrow-terminal navigation without hidden trace text.
38. Each received report retains its source, observation/dispatch/receipt times,
    handling state, responsible officer and handling decision or deferral reason.
    Related routine reports can be aggregated without losing their originals.
    Critical or action-required delivered news raises a persistent alert and
    requests attention at the next safe simulation boundary; an automatic
    pause occurs only when the game's clock mode permits it. Reporting
    expectations name their triggering condition, expected
    route or arrival range, assumptions and source evidence. Overdue news is an
    assessment of silence, not proof of loss, disobedience or enemy action.
    Check delayed, absent, conflicting and out-of-order reports, explicit
    deferral, alert acknowledgement and an expectation revised by later evidence.
39. The game retains complete authorised message, decision, service and hull
    histories with stable officer, hull and dated assignment identities.
    Officers retain their own service and decision history after reassignment;
    hull records remain with the hull. Current-state summaries and bounded
    recent windows link to indexed exact pages, including older assignment
    periods, without exposing another role's private thought or sealed text.
    Replay preserves these records. Check long histories beyond prompt windows,
    reassignment in both directions, former/current assignment access and forged
    cross-role or cross-side page requests. Promotion gameplay is not required.
40. A UI-free coordinator delivers due information, freezes every due role's
    authorised decision input, stages validated proposals and commits one
    deterministic tick only when required decisions are resolved. Prompt retries
    and history requests use that same frozen snapshot. Earlier respondents
    cannot change later respondents' same-turn input. A versioned append-only
    journal records decisions, admissions, commits and recovery boundaries.
    Replay reconstructs truth and every authorised projection without model
    calls. Check reordered completions, partial/failed proposals, stale/duplicate
    effects and interruption before/after commit; no partial tick, order or
    duplicate dispatch may survive recovery. A technical provider failure may
    hold an explicitly turn-based game; paced modes record a deadline and a
    lawful standing-plan or safety fallback, fence late responses and advance.
    Every due captain/officer decision and legal admission of its issued orders
    completes inside that one logical tick. Clarification, schema correction
    and legal-order retry do not consume another simulation tick. Admission is
    separate from delayed delivery and execution: a recipient may later report
    inability through the normal dated command/message route.
41. Authorship, approval/issue, physical dispatch/loading, delivery, confirmation,
    interpretation and execution are separate facts in each role's knowledge,
    with separate event times; order acceptance is not proof of movement or
    execution. A sender knows its own authored text and witnessed
    handovers; a recipient learns the message on delivery; an intermediary sees
    only the routing header and custody legs it witnesses. Recipient delivery
    automatically creates a local receipt record and queues a physical return
    confirmation. Only a returned confirmation or received reply can inform the
    sender of remote delivery. Confirmations use normal radio/courier delay,
    including local one-tick delay, with no acknowledgement-of-acknowledgement
    loop. Check delivery with a delayed or lost return confirmation and hidden
    delivery changes leaving the sender's view and errors unchanged.
42. Headquarters and vessels can originate orders, reports, inquiries and replies
    within their command authority over the same delayed message path.
    A logical message, its immutable content/version, physical copies or
    transmission attempts, and individual custody legs have separate linked
    identities. Any legal multi-messenger chain retains each handover, holder,
    route, loading/dispatch and handover times and terminal fate in referee truth,
    while role views reveal only authorised witnessed legs. Retransmission makes
    a new copy of the same
    logical message; revised orders make a new version. Duplicate copies cannot
    repeat order execution or create false new reports. Sealed content remains
    unreadable to intermediaries. Check two successive couriers, duplicated and
    out-of-order delivery, retransmission after uncertainty, failed handover,
    loss in transit and recovery, including the return-confirmation chain.
43. `SC-CLIENT-1` is a versioned, transport-neutral, authenticated side-bound
    protocol between an independent game server and ANSI, browser or headless
    clients. It offers an atomic side snapshot and event cursor, bounded
    side-scoped history, exact proposal registration/revision/approval, report
    handling and advertised clock commands. Mutations carry persistent command
    IDs and relevant expected revisions. A repeated ID and payload returns its
    original receipt; reuse with changed content fails. No client operation
    exposes truth, observer events, raw journal, role selection or officer
    inference. Check two sides, forged references, hidden-state invariance of
    responses and errors, lost replies, duplicate commands, reconnect and
    replay after restart. Client disconnect never terminates the server.
    The nonblocking listener must confirm successful accept status before
    using a positive return value as a socket handle; the positive
    would-block status is not a connection. Check an idle listener followed by
    real peer exchanges, including that rejected accepts leave it usable.
    Each JSON-line request and response occupies exactly one physical line.
    Validate embedded JSON before removing structural CR/LF whitespace at the
    transport boundary; retain escaped string newlines, quoted content,
    command identities, schemas and byte limits. Valid pretty-printed arrays
    and objects must not become partial frames or model syntax refusals.
    Check both real-wire directions and reject malformed literal string
    newlines without silently repairing their content.
44. `SC-MODE-1` persists clock policy and capabilities. Turn-based single-player
    may step and hold for technical retry. Paced single-player and multiplayer
    advance at server deadlines; one client or provider cannot freeze both
    sides. At decision expiry the server records one lawful local standing or
    safety fallback and rejects a late model result. Staff chat failure remains
    client-local. Check pause permissions, alerts, expiry and restart in each
    supported mode. A side snapshot also reports whether officer resolution is
    still active; an incremented tick number alone is not a closed-turn
    acknowledgement. The clock controller can see its queued step count,
    without exposing another side's private control inputs. A clock-only test
    drains saved work, clears queued future steps through ordinary pause,
    acknowledges received alerts only at closed boundaries and waits for
    resolution to finish before marking a turn complete or requesting another.
45. Strategic headquarters orders validate syntax, authority, disclosure and
    capacity at admission, without consulting hidden remote feasibility. A
    valid order travels normally. On delivery its commodore or captain records
    adopted, provisional, inquiry, unable, suspended or completed handling,
    with a reason and current lawful action. A local inability, missing target,
    depleted ammunition or ambiguity can start delayed correspondence through
    the ordinary custody chain while the ship continues, withdraws or evades.
    Malformed syntax is corrected immediately without a tick; an illegal
    current-turn tactical action receives private same-snapshot help and a
    bounded correction or fallback. Neither kind of in-world exchange freezes
    the campaign. A refused complete commodore directive batch returns its
    first concrete field or inherited-constraint error to that commodore; the
    officer revises the whole batch against the same frozen state and tick.
    Check the state, clock and knowledge boundary for each case.
46. A scenario is a bounded, validated RexxScript manifest (`SC-SCENARIO-1`),
    not a new hardcoded game. It defines stable systems/routes, sides, HQs,
    formations, officers, hulls, resources, hidden leads, standing plans,
    victory/cutoff and ruleset. A fresh restricted deterministic script context
    produces the manifest once; validation is atomic before a game starts.
    Save the script identity, seed/profile and resolved manifest. Recovery uses
    the saved manifest without rerunning the script. Check at least two
    differently shaped scenarios and invalid scripts through one engine.
    The first supported profile has exactly two sides, one to four formations
    overall, at most twelve mobile hulls for ruleset 1 or twenty for ruleset 2,
    and three to eight systems. Membership,
    flagships, headquarters/home systems, sites and monitor IDs are explicit;
    roster ordering and groups of three do not define those relationships.
    Report ledgers bind stable institutional post names and physical role sides
    from that roster before the first receipt; snapshots and replay retain the
    same mapping, and inactive legacy posts grant no access.
    The profile names modern `rexxscript1` explicitly and permits deterministic
    bootstrap computation only, without file, clock, queue, random or external
    host services. The script returns one bounded JSON manifest; it does not
    receive a referee object or run during campaign resolution. Unsupported
    versions, shapes, capabilities and resource exhaustion fail before game
    construction or save mutation. Bootstrap/validation and dynamic-engine
    support are separate development checkpoints; a bootstrap check alone
    does not establish differently shaped campaign execution.
47. Each side runs the same staff client, with side-only briefing and persistent
    private chat. The human uses an ANSI/browser adapter; the AI opponent is a
    headless client with the same proposal and receipt protocol. Both staffs
    can discuss reports and order status, propose a complete multi-formation
    set, revise it, and report delivery uncertainty without gaining referee
    access. Check conversational follow-up, asymmetric hidden variants, failed
    staff calls and matching official command outcomes from both adapters.
48. The shared UI library supports responsive nested groups, decks, bounded
    independently scrollable documents/collections, a multiline composer,
    semantic tones and stable focus/selection across live resize. The Three
    Claims workspace shows a chronological colored player/staff chat, friendly
    and known enemy dispositions, sent orders, received reports, exact proposal
    review and clock status. Layout derives from available width and height,
    with wide, intermediate, narrow and short arrangements; 80 columns has no
    special role. The staff may suggest bounded side-visible display targets
    but cannot issue UI commands or approve orders. Check resize, scroll,
    draft preservation, keyboard/mouse parity, unread notices, full proposal
    coverage and refusal of an unsupported whole view. Witness the public UI
    with an LLM player and a human before acceptance.
49. An opt-in server debug console emits bounded correlated diagnostics for
    admission, dispatch, delivery, role decisions, clarification, inability,
    provider fallback and tick commit. It is host-only, independent of replay
    and player event streams, and excludes credentials and raw prompts by
    default. Authoritative decisions remain in the game journal. Check that
    enabling diagnostics does not change game outcomes or either side's view.
50. A commodore who receives an actionable or hostile-contact report must prepare
    one source-preserving forward dispatch within that decision or explicitly
    defer it for no more than one local tick with an operational reason. Several
    sightings may share one aggregate to conserve courier capacity. The synopsis
    assesses reinforcement need and requests a monitor or mobile support when
    hostile forces threaten the claim or command; HQ decides the allocation.
    Local note, act or group alone cannot discharge the duty; a later report may be grouped
    with the first before forwarding. Physical delivery to HQ retains its normal
    route and custody delay. An actionable or critical report may claim an
    available scout courier before the local site survey is complete; ordinary
    traffic retains the survey priority. Once aboard, the courier assignment
    supersedes an older survey or hold plan when movement is legal. A captain
    choosing to remain still receives private same-tick correction and then a
    bounded standing-action fallback, without holding the campaign clock.
    At the model boundary, omitted empty text, zero
    revisit tick and attention classification may be filled from the report
    sources; a missing forward synopsis or chosen deferral time remains an
    error. Check a single contact, bundled contacts, one-tick
    deferral, a second deferral refusal, routine-report discretion and replay
    of saves written before and after the rule takes effect.
51. Every model-backed command role has an explicit, short charter in its
    actual decision prompt: headquarters sets priorities, allocates resources
    and disposes of material reports; staff dates evidence, offers feasible
    choices and drafts the complete instructed set without issuing it;
    commodores translate intent into ship duties and act locally; captains
    execute delivered duties, preserve their ships and report material changes.
    Each role distinguishes observed facts from inference, states the reason
    for a consequential choice, and acts within its own authority and
    information. Both client-side staffs use the same charter, and the Union
    test player and League commander receive equivalent HQ duties. A prompt
    change to journalled officer decisions is versioned so older saves replay
    their original policy. Check role-specific prompt presence and separation,
    one valid decision under the new policy, and old-journal replay.
52. An optional paced delegation mode may let a player's staff act when the
    player misses a headquarters decision deadline. The player first grants a
    bounded standing mandate: campaign priorities, protected reserves,
    permitted order types and escalation limits. At the deadline, a side-bound
    headless staff client uses only that side's received briefing, private
    conversation, prior approved orders and mandate to propose and issue a
    reasonable decision through the normal proposal and receipt path. The
    server arbitrates a single winner between a timely player command and the
    delegated command, records authority, evidence cutoff, reason and timing,
    and rejects stale or duplicate issue. Undelivered orders remain uncertain;
    the staff cannot consult referee truth. If no mandate or staff response
    exists, existing delivered standing orders continue and the paced game
    follows its configured hold/fallback policy without freezing. Check missed
    and near-deadline turns, reconnect, replay, revocation and both sides.
53. The expanded Three Claims scenario fields two express packet boats and two
    supply auxiliaries per side, one of each assigned to each existing field
    squadron. The twenty mobile hulls and their captains have stable distinct
    IDs, standing plans, role-filtered histories and dated last-known positions;
    old twelve-hull saves and the smaller alternate scenario still replay.
    The scenario validator admits the new roles only with their bounded
    physical fields and rejects duplicate monitor/hull IDs and excess hulls.
    A packet boat carries at most two sealed packets, has no combat or mining
    capability, takes half the normal route time rounded up and spends two
    fuel charges per jump. Automatic dispatch prefers an available packet boat
    before a scout; urgent traffic and old-survey precedence still apply.
    Delay, handover, loss, acknowledgement and courier knowledge use the same
    physical protocol. Check both sides, legal and impossible jumps, full and
    empty holds, a courier loss and old-journal replay.
54. Each auxiliary can load at home from finite side reserves and transfer
    fuel and ammunition to one friendly ship in its own system and zone per
    tick, consuming stores on board. Loading and transfer are recorded as
    physical events with exact before/after stores; undelivered cargo remains
    unknown to remote HQ. The routine can follow a commodore's standing
    mission without a model call every tick, while contact, damage or inability
    still wakes its captain. The player sets deployment and supply priorities
    through the ordinary HQ-to-commodore order path. Check empty reserves,
    range, opposing ship, duplicate transfer, destroyed auxiliary and replay.
    A separate port commodore post remains a possible later command extension;
    the present auxiliaries answer to their travelling field commodores.
55. Every captain understands that inward and outward movement consumes no jump
    fuel, that zero fuel prevents a jump rather than all movement, and that an
    own-side home port services a ship only while it holds in zone 1 using
    finite stocks. A courier carrying physical traffic advances toward its
    delivery system and passes the traffic on; a captain unable to complete a
    duty reports the reason through the normal chain. Standing action brings a
    fuel-starved ship at its own home system inward to port before following a
    remote mission. Officer prompt and action changes are versioned so older
    journals replay exactly. Check a zero-fuel home arrival, refit, courier
    feedback, physical delivery and recovery across the policy change.
56. A long durable campaign resumes from a complete versioned private
    checkpoint plus later command deltas, without loading or replaying its
    entire historical prefix. The checkpoint reproduces referee truth,
    in-flight messages, officer knowledge, pending decisions and both side
    views exactly. Interrupted checkpoint writes retain the previous complete
    checkpoint and journal tail; older saves still recover through the journal.
    The full dated log remains available for paged historical review. Check
    corruption/interruption, old-save fallback, exact resumed state and a
    bounded twenty-tick recovery memory/time screen.
57. The versioned communication doctrine is present in actual headquarters,
    staff, commodore and captain prompts, delivered standing orders, agent
    guidance and the player briefing. Material reports require prompt
    source-preserving forwarding or the existing single operational deferral;
    routine reports may be consolidated only until a bounded stated dispatch
    deadline. This increment keeps the existing HQ and directive schemas:
    orders/objectives and delivered courier duties state allocation, a known
    collection rendezvous and the existing twelve-tick routine reporting cadence.
    HQ may request earlier reports through its ordinary objectives and triggers.
    A communications intention cannot create a physical handover. Validate and
    stage the complete existing officer decision atomically. Courier assignments
    still travel as ordinary typed directives and take effect only after
    delivery. The service remembers
    its locally communicated rendezvous, collects compatible authorised traffic,
    delivers it through existing custody, replenishes from finite stocks and
    returns with available replies/confirmations unless a delivered retask
    changes the duty. It neither follows a hidden moving flagship nor waits
    indefinitely at home for fresh employment. Missing transport or fuel leaves
    a truthful local waiting reason and a next opportunity, while lawful ship
    action continues; it never fabricates dispatch or remote knowledge.
    Reporting classification is separate from alert severity, and no new
    reporting-trigger vocabulary is introduced. New policy state, prompt
    semantics and activation are versioned, preserving old-policy replay and
    checkpoint recovery across outbound, refitting and return legs. Verify one
    complete round trip and a second dispatch, urgent and routine handling,
    readiness/retask/absence, atomic invalid-directive refusal and hidden-state
    invariance. Repair the maintained witness's existing prepared-tick shortcut:
    startup clears queued steps through ordinary pause, and only closed,
    unqueued views may acknowledge alerts, request another step or satisfy the
    stop target. Check prepared, closed, queued and terminal views. Keep the
    normal pause revision-race retry reachable when the wire reports
    `status:error`: refresh the side snapshot for at most three attempts on
    that specific refusal, and fail other errors without requesting a step.
    Keep the
    witness able to inspect older received alerts through a bounded read-only
    `alerts.page` operation (`before`, `limit`) scoped to its authenticated side;
    a snapshot's latest eight entries cannot stand for the full unread docket.
    The witness reviews the returned dated items before acknowledging them.
    Paging cannot select another role/side, dispatch a command or advance time.
    Check older pending entries behind an acknowledged latest page, bounds and
    forged selectors. Keep the
    append/recovery file capacity at a bounded 512 MiB for this hundred-tick run,
    retaining the existing 8 MiB frame and frame-count limits and normal
    checkpoint-tail recovery without loading the full prefix. This changes no
    journal format, game authority, VM or UI-library interface. Then run
    the real model-backed player/staff/opponent/officer path for at least one
    hundred completed ticks or an existing win, retaining its playable save and
    side-filtered conversation witness. Report material decisions and received
    news during the run. A hundred-tick stop in the open default scenario is a
    test cutoff, not a newly invented victory or full human-play acceptance.
    The client staff's initial evidence window must contain complete current
    role-visible status and the newest received report summaries, with exact
    source and observation/dispatch/receipt dates. Older originals and private
    conversation remain indexed and retrievable; a raw oldest-first JSON
    prefix is not a valid evidence window. Preserve the current instruction
    and exact proposal. Bound the client staff prompt at 131072 characters,
    reserving 10240 for a bounded history result and its label, so the initial
    window is at most 120832 characters. Do not discard
    accepted tool results or invent evidence when a limit is reached. If the
    mandatory initial context cannot fit, return a clear context-limit error.
    Check a long briefing containing older and newer reports, current home
    traffic, and a complete consult/history/accept exchange. A client-only
    repair may resume this same campaign at a closed, unqueued boundary,
    preserving private chat, proposals and all game history; label the resumed
    review as a review of existing receipts, not a fresh delivery.
    A long campaign must also retain complete current officer facts and private
    correction feedback within an explicit bounded request budget. If those
    facts exceed the older allowance, repair the versioned capacity and recovery
    boundary rather than clipping evidence or restarting the campaign. Retain
    completed responses and the same frozen unfinished turn when activating the
    repair; old journals keep their original prompt policy. Check a request that
    exceeds the old allowance, correction and authorised history retrieval,
    held-turn recovery, and a clear refusal at the new finite limit before
    resuming the same hundred-tick witness.

### The Three Claims: expanded campaign contract

The independent expanded fixture uses five systems: Union home Aster (1),
frontier Kestrel (2), Nadir (3) and Hallow (4), and League home Vey (5).
Direct home-to-frontier jump times from Aster are 4, 6 and 8 ticks in that
order; from Vey they are 8, 6 and 4. Frontier-to-frontier jumps take four
ticks. There is no direct home-to-home route. A jump starts at the outer
zone, consumes one fuel charge (two for a packet boat) and blocks communication
until arrival. Each
system also has patrol and inner zones; movement, detection and simultaneous
combat follow the First Prospect rules unless a rule below replaces them.

Each side fields two named, independently commanded squadrons. Each has a
combat flagship carrying its commodore, one transport carrying a mining rig,
one scout that can survey or carry sealed packets, one express packet boat and
one supply auxiliary: twenty mobile hulls in all. A side has only two rigs and
one deployable defence monitor, so it cannot
establish every opportunity at once or defend both active sites equally. The
packet boats are unarmed, carry two sealed copies each, take half a route's
jump time rounded up, expend two fuel per jump and have 32 ticks of endurance.
They return to home stocks after delivery unless a later command changes their
mission. Each auxiliary starts with two fuel and four ammunition charges for
transfer, serves one co-located friendly ship per tick, and returns home when
both stores are empty. A transfer gives at most one fuel and two ammunition
charges; home loading draws from the side's finite reserves. The receiving
captain sees the transfer locally, while headquarters needs a delivered report.
The
monitor is a damageable, finite-ammunition stationary unit after assembly;
its sections travel aboard a transport and it cannot jump under its own power.
Home-system defences are established background obstacles. Fuel, ammunition,
cargo space, damage and refit time constrain repeated operations. Routine
piloting and loading may follow standing orders; the player chooses the force
allocation, courier use and reaction to new information.

A scout must spend two uninterrupted ticks surveying a frontier inner zone
before its side learns that site's actual yield and hazard. All sides start
with the same broad lead estimates and an approximate enemy order of battle,
but no current enemy assignments or hidden site values. A transport takes
three uninterrupted inner-zone ticks to deploy its rig. A working, uncontested
mine adds the site's yield to local stock each tick. The transport can load up
to six units, return physically to its own home system and deliver them there.
Deploying the monitor takes four uninterrupted inner-zone ticks and commits
the one available kit. Hostile naval presence can interrupt work or threaten
the stock and infrastructure; a defence monitor can protect only its own site.
The referee records actual yield, hazard, stock, damage and all cargo movement.

Headquarters issues bounded squadron missions: hold, survey, mine, defend,
raid, haul, reinforce or withdraw, naming a destination. `deploy` is an
accepted alias for `mine`: a transport establishes and then operates its rig
under that mission. A later order to a
different site redirects the squadron. A mobile
commodore can retask friendly captains locally. Same-system radio takes one
tick; remote orders and reports need a physically available scout or packet courier.
Captains report observations to their own commodore; the commodore sends a
source-linked summary to headquarters. Failed, lost or still-carried packets
remain out of the addressee's knowledge. The player and opposing AI receive
the same type of side-filtered board, broad baseline intelligence and staff
assessment. Staff estimates are labelled inferences with source and as-of
time, separate from last reported positions; material decisions enter each
role's contemporary diary before the historian reviews the full record.

At the legacy regression fixture's tick-100 cutoff, each side scores five points per unit of
material delivered to its home, one point per tick of active site work, and
two points per surviving mobile hull. Higher score wins that test run, with a
draw on equal scores. There is no earlier terminal win in this fixture. An
earlier playtest cutoff is explicitly unfinished. The intended game has no
fixed 100-tick limit; its longer campaign end conditions remain open.
The score and initial hidden site values are deterministic for a scenario
variant, making an alternate-deployment comparison repeatable. A witnessed
100-tick run must show at least two received squadron reports and at least two
consequential post-opening mission choices before calling the campaign
playable. Balancing and player enjoyment remain empirical playtest questions.

The persistent staff conversation is required by criterion 37. Concise or
expanded staff presentation remains a playtest variable; either presentation
retains the same exact exchange, evidence, proposal and approval history.

The Level G referee owns game state, side-specific knowledge, orders, time
advancement, and outcomes. No player, staff officer, commodore or captain has
a referee handle. The host owns it privately and admits commands through
role-bound capabilities. Each role sees only a validated projection created
for its identity; actor-facing errors cannot include hidden state. A historian
may read closed-tick observer records through a separate host-only channel,
never through a role capability. The website must run this authority on the
server, with browser clients receiving only their authorized projections.
A UI-free simulation coordinator owns the tick
sequence: deliver due messages, snapshot each role's input, admit decisions,
and resolve the tick. It offers the human side's briefing and order commands to
the UI adapter. The shared UI routes commands and projects controls; it does
not decide or advance ship state itself. For model-backed roles, the simulation
will own pending decision IDs, accepted responses, and timeout behavior; a host
worker will perform asynchronous inference and return proposals without access
to referee truth. Labelled scene rectangles
can represent systems and scene edges can represent jump routes; ship and
status details belong in application-owned controls or lists until mixed
graph/unit rendering has been checked. The existing
[`scene`](../scene/README.md) and
[`process-designer`](../process-designer/README.md) examples are the starting
patterns; application-owned effects and packaging can follow the
[`app-effects`](../app-effects/) examples when needed. No UI core change is
required for this scaffold.

### Approved command, communications and recovery architecture

Criteria 35-42 extend the current prototype; they remain open until the six
phases in SC-STEP23-28 are implemented and qualified. Earlier local development
results do not establish these contracts. The physical rules, scenario score,
First Prospect regression and hosted website authority gate remain in force.

| Owner | Responsibility |
| --- | --- |
| Physical referee | Ship/site truth, legality, physical message copies and custody, delayed transport and resolution. It does not choose command policy. |
| UI-free campaign coordinator | Tick phases, frozen role decisions, prompt construction, proposal validation/staging, atomic admission and recovery. It alone holds the referee handle. |
| Campaign journal | Versioned append-only decision and event records, transaction identities and closed-tick boundaries used for recovery and replay. |
| Role projections and history | Authorised received knowledge, disclosure and witnessed custody; stable officer/hull assignments, exact historical pages and frozen decision views. Global observer IDs remain private. |
| UI adapter | Semantic staff conversation, proposal review, alerts, dockets and clock controls from the human side's projection. It owns neither referee policy nor tick admission. |
| Effect executor | Asynchronous inference and cancellation for coordinator-issued, correlated role inputs. It has no truth handle or independent admission authority. |

The coordinator opens a turn after due delivery, freezes all required role
snapshots, and keeps each snapshot stable through retries and history queries.
It stages complete decision envelopes before applying effects. A validation or
capacity failure applies none of the envelope; resolution waits for every
required decision. A versioned commit record links the frozen inputs, accepted
proposals and deterministic effects. Recovery reuses committed decisions rather
than asking models again, rejects stale completions and never repeats a dispatch.
Phase 1 preflights deterministic ticket-ordered envelopes on an explicit deep
copy of the delivered referee. Captain actions are checked against the same
frozen contacts before applying any posture changes. Its serializable in-memory
journal supports recovery at coordinator command boundaries; durable file
persistence and interrupted file-write recovery remain in phase 6.
Staff consultation during a pending turn has its own frozen HQ snapshot and
cannot rewrite an officer's input or inject orders into that open turn.

Headquarters intent, a proposal revision, a logical message version, its copies
and each custody leg are distinct linked records. Orders carry typed objectives,
constraints and subordinate directives plus explicitly approved context
fragments; a free-text reason alone is not the disclosure contract. The
commodore owns local delegation and standing plans. Receipt itself never
broadcasts the headquarters plan or automatically forwards every report.
Player approval binds the exact whole proposal revision; revision invalidates
the earlier approval target. Retransmission retains message identity/content;
changed intent creates a new order version rather than editing a sent packet.
An instruction to a remote commodore or squadron requires a proposed order or
outbound packet for every named recipient. Staff advice about watching the HQ
inbox does not communicate that instruction; the player reviews the complete
proposal before its messages enter the transport system.
Vessel-originated orders, reports, inquiries and replies use this same record
family and authority checks. Authored/approved/issued times precede the actual
copy loading or dispatch event; receipt, interpretation and execution have their
own records and cannot be inferred from approval or physical delivery alone.

Receipt confirmation is automatic recordkeeping and queued physical traffic,
not an inference shortcut. It consumes the same legal transport/custody path as
other packets; no immediate local delivery flag bypasses the one-tick radio
rule. A confirmation never generates another confirmation. Sender, recipient
and intermediary knowledge are derived from their own events, not the global
copy status. Known loss requires received or locally witnessed evidence.

Report handling and alert acknowledgement are separate from packet delivery
and receipt confirmation. Critical/action-required alerts pause before the next
safe turn; an already staged atomic commit finishes without partial effects.
Routine reports are aggregated with source links. Absence-of-news expectations
are conditional staff assessments from delivered orders, reports and public
travel rules, never probes of hidden state. Full histories are retained now;
summary windows and paging bound presentation and inference, not retention.
Stable dated assignments support this contract without introducing promotion
or officer-allocation gameplay in this increment.

SC-STEP24 is implemented as transport, then history subincrements. The referee
owns immutable logical message versions, independent physical copies and
append-only custody legs. A role-local handle addresses a held copy; its carrier
vessel is distinct from the addressed officer. Vessel messages bind the issuing
officer to the current assignment: peer inquiries/replies are allowed within a
side, reports follow the command chain and only an authorised commodore issues
subordinate orders. Explicit handover and delivery attempts resolve next tick;
an unacknowledged attempt leaves custody unchanged without identifying a hidden
cause. First-hand relinquishment is a witnessed dispatch; later interstellar
departure is a separate physical event. Automatic receipts queue confirmations
without a finite sender-record cap; unavailable carrier capacity leaves them
pending. Confirmation traffic is idempotent and never confirms another
confirmation. Trusted history ingress binds each learned event to its captured
officer, hull and learned-at tick; role projections contain no global transport
IDs or live remote status.
Same-root order versions apply only when newer than the effective version.
Independent orders use a monotonic issuing-command sequence for the addressed
post. A late older order remains an actual receipt and gets confirmation, but
cannot revert the mission or trigger another subordinate order set. A revised
order must supersede the latest version; retransmission retains that version.

The coordinator owns history for headquarters commanders, separate `staff-1/2`
advisers (Major Selene Ward and Commander Sera Hald), commodores and captains.
Captains inherit authorised operational hull archives; commodores hold formation
office archives with flagship metadata. Peer correspondence and private decision
reasons stay personal. Offices retain their own approved operational issues and
receive remote operational records only on physical receipt. Ingestion merges
captured service and transport streams by learned tick, with service before
transport at equal ticks and stream ID as the final tie order. A whole ingest
batch and its cursors publish from one isolated archive snapshot.

Each role decision and staff consultation holds a private frozen history view.
Model requests select authorised filters and role-local entry IDs; they cannot
select an officer or view handle. Initial prompts carry an index, with exact
record/text paging for older or large results. A consultation allows twelve
history queries before it holds; another consultation can continue retrieval.
Human browsing has its own view and explicit refresh, independent of the staff
model's frozen cutoff. Original records remain retained across these windows.

SC-STEP25 uses the exact seven-field HQ order held by `SC-PROPOSAL-1`:
`squadron`, `mission`, `destination`, `intent`, `objectives`, `constraints` and
`disclosures`. Intent is at most 1024 characters; one to eight objectives each
use at most 240. Constraints contain `ammunition_reserve` (0-12),
`preservation_threshold` (1-3 damage steps) and `reporting_triggers` (a unique
subset of `arrival damage contact mission scheduled`, with at least one).
Each of at most eight disclosure fragments has a unique `id` (1-32 characters),
`text` (1-512), up to eight positive role-local `source_refs`, and one to three
distinct `allowed_ship_ids` from that squadron. Public proposal disclosure
references use the same frozen HQ-post receipt namespace as staff citations;
that mapping stays with the exact proposal revision through approval. Personal
staff history IDs cannot become public sources. The exact original instruction stays in
the proposal and private journal; only the approved per-squadron order enters
its physical message. Delivery wakes the commodore and never copies it to
captains automatically.

A commodore returns zero to three distinct own-ship `directives` in one
envelope. Each names `ship`, the delivered post-local `parent_order_id` and
`parent_version`, `duty`, `mission`, `destination`, `ammunition_reserve`,
`preservation_threshold`, `reporting_triggers`, `context_refs` and `reason`.
For newly delivered headquarters intent, silence is not a disposition: the
commodore delegates to at least one ship, explicitly adopts an existing hold
disposition, or records an inquiry, inability or suspension with a physical
message up the command chain. An
unexplained empty answer receives private correction within the same tick.
Delegation records local adoption; an unresolved provisional order wakes its
commodore on the next tick after a deadline fallback. Earlier journaled
decisions retain their recorded effects during recovery.
Duties are `hold escort survey transport courier defend raid haul withdraw
reinforce`; the mission vocabulary and destination legality remain referee
owned. A child cannot lower the parent's ammunition reserve, raise its
preservation threshold or omit a parent reporting trigger. The submitted reason
is private commodore justification; the sealed reason is generated solely from
typed duty, mission and destination. Context references select only approved
parent fragments authorised for that ship; their resolved text is the only HQ
prose path into the subordinate message. No raw HQ instruction, private reason,
unselected context or sibling directive enters a captain projection.
A delivered directive becomes the ship's standing plan
until a newer effective order arrives; a local deviation records its reason.
Invalid final directives leave every earlier directive and custody record
unchanged. Legacy single-order calls inherit the delivered parent's limits;
the initial known hold plan uses reserve 0, threshold 2 and all five triggers.

The coordinator owns a side-local proposal book and command generation.
`staff_request(text,reply_to,revise_id,revise_rev)` freezes input and creates a
pending exact target; `accept_staff` stages the whole one- or two-squadron set.
Advice-only replies close consultation without creating an approvable set.
`proposal(id,rev)`, `current_proposal()`, `approve_proposal(id,rev)` and
`discard_proposal(id,rev)` bind exact identities; approval never calls a model
or interprets text again. A snapshot preflights every member and source before
publishing referee/history state, then consumes that revision once. An open
officer turn refuses dispatch without consuming the proposal. A new committed
own-side command or assignment, or a committed tick, advances generation and makes earlier proposals
stale. Revision invalidates the previous target immediately, even if inference
fails. Journal replay reconstructs requests, exact sets and consumption at the
same command boundaries. The legacy UI bridge binds only its marked, exact
single-member conversion and its ID/revision; it cannot approve typed additions
unseen by that interface or dispatch a subset of a multi-set. Refused request
transitions publish neither a history input counter nor a proposal mutation.

SC-STEP26 makes the coordinator the sole writer of the headquarters conversation.
Submitted player instructions/questions, full public staff replies, clarification,
exact proposals, approval/refusal/discard and physically delivered operational
news append immutable side-local entries. Unsubmitted composer text and private
staff reasoning do not enter it. Action payloads distinguish discard and failed
inference under the ledger's refusal kind. Staff replies retain complete validated
public fields as exact JSON text; no presentation window truncates storage.
`conversation_page(before,limit)` and `conversation_entry(id)` fix the human side;
pages contain at most eight complete entries in chronological order, with an
exclusive older cursor. `conversation_source(entry,id)` resolves only a source
cited by that entry through its private historical HQ-office view. Public source
IDs are headquarters-post receipt IDs, independent of personal history counters;
the source projection omits private grant/assignment identities. These links
survive headquarters assignments without exposing a handle.

`staff_request(text,reply_to,revise_id,revise_rev)` validates the referenced
conversation entry and exact revision before publishing any request state.
Its result includes the submitted `entry_id` alongside ticket, attempt, proposal
and input identities. A follow-up freezes a recent conversation index, its cited
earlier exchange, active proposal and HQ briefing. Long text is indexed with
explicit omission markers and exact page/text retrieval; the prompt stays within
32768 characters. Each consultation retains its private sequence of lookup
requests and results across model calls, including earlier text chunks. It never
silently drops an earlier result to fit another one: exceeding the prompt budget
holds the consultation and asks for a narrower continuation. Model conversation/history requests share the consultation's
twelve-query cap and cannot select a side, principal or private view. Later news
does not rewrite this frozen consultation or any pending officer input.
Client-owned staff inference uses a parsed initial evidence window rather than
an oldest-first JSON prefix. Current institutional facts, dated home traffic,
movement assessments and newest report summaries precede indexed older material.
The initial prompt is limited to 120832 characters, leaving 10240 of the bounded
131072-character total for one bounded history result and its label. The current
instruction and exact proposal remain complete. Whole older conversation entries
and full report originals remain retrievable, and accepted lookup results remain
in the consultation. An initial context that cannot fit its mandatory evidence
fails explicitly; it does not present clipped JSON as complete evidence.
Public staff source citations must resolve in the frozen shared HQ-office view;
personal staff records cannot become player sources. News notices derive only
from actual operational receipt at the headquarters post, retain packet times
and exact source, and use stable receipt keys so replay never repeats a notice.
Journal replay reconstructs conversation writes from the same admitted commands;
reads do not advance time or dispatch orders. Full teletype presentation and
review of explicit proposal ID/revision remain the UI worker's responsibility.

SC-STEP27 separates receipt, consideration, dispatch and alert acknowledgement.
Receipt never automatically forwards a captain report. The coordinator ingests
only physically delivered post-scoped reports into a report ledger, preserving
the original packet, author, receiving officer and observation/dispatch/receipt
times. Headquarters and formation IDs match their existing office identities.
A commodore's frozen decision names explicit `report_handling` actions alongside
its directives: each action has `action`, `reports:[{id,revision}]`, `reason`,
`text`, `revisit_tick` and `attention`. Actions are act, forward, group, defer or
note; every report in the frozen pending workset requires consideration or
explicit deferral. An actionable or hostile contact requires forward dispatch or
a single operational deferral of at most one tick. The oldest 32 eligible reports
form one bounded workset; any remainder stays queued and triggers a later
decision. Up to 32 distinct sources form one atomic envelope;
stale revisions or an invalid final member publish neither handling nor orders.
Handling reasons remain officer decisions, not proof of execution.

SC-STEP41 activates policy twelve without changing the HQ order or subordinate
directive schema. Captain packets carry `report_class` separately from alert
severity. Material reports retain the immediate/one-tick forwarding rule;
routine captain returns must be forwarded or explicitly deferred within twelve
ticks of local receipt. Automatic ordinary quantity changes wait for the
scheduled return unless a known material transition occurs. Aggregates retain
the strongest validated source class without promoting routine alert severity.

An assigned messenger retains a locally witnessed or delivered collection
rendezvous and a captain-visible service phase. After delivery it collects
ready replies, takes finite own-home refit and round-trip fuel as needed, and
returns to that rendezvous. A delivered noncourier retask ends the continuing
service after existing carried traffic is dealt with. Remote flagship movement
does not change the remembered rendezvous. The new state and prompt semantics
are versioned in the journal and checkpoint; old-policy replay is retained.

Policy thirteen changes only the officer request capacity to 131072 characters.
The request still contains complete current role-visible facts, private correction
feedback and an indexed recent history window. The same finite limit applies
after an authorised history or help request. A genuine overflow holds explicitly;
it does not cut a packet list or discard pending report references. Activation
releases unresolved holds made under the older 32768-character allowance while
retaining the frozen turn, staged responses and normal attempt fencing. Repeated
activation leaves a hold under the new limit intact. Older journals and
checkpoints retain the old allowance until the recorded activation; the legacy
in-process staff consultation keeps its separate existing limit.

Useful command behaviour remains open under SC-STEP17/34/39. Captain inputs
provide fuel and route duration, but do not yet present the computed hull jump
charge as a separate current fact; tactical help supplies it only when asked.
A lawful hold can therefore pass admission despite a false fuel explanation.
The next role-input review must separate duration, fuel charge and locally
available actions, with an auxiliary case that distinguishes a six-tick route
from its one-unit jump charge. Complete commodore correction and fallback
behaviour also needs a live decision-quality check, beyond syntax acceptance.

Transport currently uses the common `available` gate before dispatch or relay;
that gate excludes a disabled hull as well as a destroyed one. Ready dispatches
can consequently remain aboard a disabled flagship. Separating communication
and handover capability from mobility requires an explicit rules decision and
versioned replay repair under SC-STEP39, with disabled-origin, messenger
collection and remote-knowledge checks. A useful live report cadence and the
consequential post-opening choices in criterion 26 remain acceptance work.

`alerts.page` is a read-only `SC-CLIENT-1` operation with optional `before:0`
and `limit:8` (limit 1–32). It returns the authenticated side's existing
`SC-ALERT-PAGE-1` and decreasing `next_before` cursor. The request cannot name
another side, role or post, and does not mutate the game or clock. This permits
review of older pending alerts beyond the snapshot's latest eight entries.

Group records a local assessment and sends nothing. A later explicit forward
selects one to 32 originals, including grouped members at their current handling
revisions, and creates a physical aggregate addressed to HQ with their exact
immutable envelopes and separate times. The synopsis
is at most 160 characters; the full aggregate is at most 32768 and is refused
whole if oversized. Originals remain retained. A generated transport reason
does not disclose private handling deliberation. Headquarters acquires every
forwarded observation only on physical aggregate receipt; out-of-order evidence
cannot replace a newer reported observation. Normal delayed confirmations remain
independent of handling. Routine news can be grouped without losing its sources.

Attention is routine, action_required or critical, from structured authored
priority and delivered observations only; no free-text keyword or hidden-world
probe classifies it. Conditional reporting expectations cite received evidence,
state assumptions and a public route/arrival range (or an explicitly unknown
range), and gain immutable revisions when later dated evidence arrives. A late
expectation is an assessment of silence, never known loss. A physically received
newer observation from the same formation satisfies that next-report condition
and starts a new expectation revision; equal or older observations do not.
Persistent alerts
retain their revision and acknowledgement separately from report handling.
Only Union HQ-post evidence can latch the human clock pause. An in-flight atomic
turn finishes; the latch then blocks the next begin. Acknowledging a revision
does not resume the clock: explicit resume is accepted only at a closed boundary
after all current critical/action-required HQ alerts are acknowledged.

Role-fixed report, expectation and alert pages expose only the corresponding
post. Initial model windows show an aggregate receipt and source count; exact
originals remain available through frozen report/history retrieval. Officer
queries use their frozen report-ledger snapshot, including exact handling,
expectation and alert revisions. Fixed-HQ `human_report_history(id,before,limit)`,
`human_expectation(id,revision)` and `human_alert(id,revision)` retain earlier
authorised decisions and acknowledgements across handover. Human report
handling, alert acknowledgement and resume are correlated journal commands;
replay reproduces the ledger, physical aggregates and pause state. The standalone
report ledger owns receipt/CAS/expectation/alert storage, while the coordinator
owns authority, evidence derivation, transport and atomic publication. Full
campaign acceptance and recovery remain in SC-STEP28.

SC-STEP28 makes normal terminal play persistent. The host selects one private
save path through `SPACE_CAMPAIGN_SAVE`; its default is
`$HOME/.crexx-three-claims.campaign`, outside repository and served assets. A
new path starts a campaign; an existing path restores its verified journal.
Invalid, inaccessible or concurrently owned storage stops startup with a clear
notice; it never silently substitutes a fresh or temporary campaign. Saves
contain referee truth and private officer records and never enter role inputs.

The file store appends one framed transaction containing every contiguous new
journal entry generated by a complete control call. A complete validated frame
is the recovery boundary; incomplete final bytes are a torn tail, while invalid
interior frames fail closed. The store owns framing, validation, writer
ownership and valid-prefix recovery. The control owns command boundaries and
writes all deltas before returning a result or dispatching an effect. It does
not serialize the full retained journal or clone the entire campaign before
each call. Any write/flush/close failure permanently blocks that control until
restart, so uncommitted in-memory projections and effects cannot escape.
Recovery uses a valid checkpoint and journal tail without invoking a model;
an older save without a valid checkpoint requires the full replay path. The
store bounds each command delta to 8 MiB and 4096 entries, and the file to
512 MiB and 65536 frames; reaching a bound
refuses further publication and preserves the committed save. Interrupted commands before a complete frame leave
the prior committed state; complete commands cannot dispatch twice.

Outbound routing projections separate a stable addressed role/post (`to_role`)
from the private physical officer address. Institutional orders and reports do
not disclose a remote post's current assignee in the outbox, issued-message
knowledge or sealed custody headers. Named inquiries use an explicitly known
opening address identity; replies bind the immutable author of the selected
received source, including after that officer changes post. Admission never
uses a hidden current assignment as a reply oracle. Existing physical delivery
and post-at-receipt publication remain referee-owned. Paired hidden remote
assignment tests compare complete sender inputs and knowledge before receipt.
A human history view retains its original principal and cutoff across unrelated
assignments; only a change of Union HQ principal or explicit refresh replaces it.
HQ formation rows retain the opening commander until physically received
institutional evidence supplies a dated author; late older evidence cannot
regress that identity. Own-role officer projections remain current.

Vessel decisions also admit a typed `packet_actions` array, at most eight
members and 4096 characters, atomically with the existing command/report or
captain-action envelope. Every member has `action` and a private `reason`
(1-240 characters). Exact additional fields are:

| Action | Additional fields |
| --- | --- |
| inquiry | `recipient` (known officer ID), `route` (public system ID), `topic` |
| reply | `reply_to` (received local ID), `reply_scope` (`post` or `officer`), `route`, `topic` |
| transfer | `handle` (held vessel-local copy handle), `to_ship` (friendly hull ID) |
| deliver | `handle` |
| retransmit | `message_id` (own authored local ID) |

Inquiry/reply topics are position, readiness or status. Their sealed text is
generated from the chosen topic and frozen own operational fields; private
justification, HQ deliberation and unselected disclosure fragments never become
peer prose. The opening friendly address directory identifies officers and
initial address roles without revealing later assignments or positions.
Replies bind the immutable author of the explicitly scoped received source.
All source, authored-message and copy-handle lookups use the frozen role input;
a newly created copy or message cannot be referred to within that same envelope.
No global observer, logical-message or copy-table index is a model operand.

The coordinator stages every member, then applies packet requests in logical
ticket order and member order on the isolated candidate after command/report
handling and before captain posture/action effects. Packet eligibility uses
the frozen communication state; transfer/delivery themselves resolve on the
normal next tick. Captain reports retain their existing same-envelope posture
contract. A conflicting or invalid final packet member publishes no custody,
packet, handling or tactical mutation. Held-copy changes and witnessed custody
results wake the relevant officer; quiet routine transit does not create a
packet decision. Only bounded sealed headers and recent own custody activity
enter the initial prompt; exact personal history retains older records.
Accepted responses and deterministic commits already journal these packet
requests, so replay and file recovery never call a model or repeat a handover.
The maintained two-courier/retransmission journey restarts both before and after
custody resolution, checks duplicate idempotence, failed handover and stale
completions, and preserves physically delayed confirmation knowledge.

HQ correspondence follows the existing staff proposal and full-review path.
`SC-PROPOSAL-1` retains unchanged `orders` plus optional `hq_packets` (at most
four). A proposal is ready when either array is nonempty; approval preflights
both arrays on one isolated referee and commits all or none. Each packet has
exactly `kind` (inquiry, reply or report), `recipient` (known stable officer ID),
`route` (public system ID), `text` (1-160 characters), `reply_to`, `reply_scope`
and `source_refs` (up to eight frozen shared HQ receipt IDs). Inquiry/report
use reply_to zero and empty reply_scope; a reply selects a frozen received ID
and scope and its recipient must equal that source's immutable author. Reports
require at least one authorised source. Exact text and refs are approved public
disclosure; generated physical reasons exclude private staff deliberation.
Only source timing metadata accompanies report provenance, never unreviewed
original plaintext or fresh referee observations. HQ office inbox/outbox and
opening addresses enter the frozen briefing; personal former-post mail does
not. League HQ uses the same typed members from its own frozen view. Legacy
single-order approval refuses any set containing correspondence. Hidden remote
Union assignments do not stale a ready proposal; an actual HQ principal change
and visible command-generation changes still invalidate it.
Malformed staff drafts receive a local syntax correction, explicitly stating
that no correspondence was issued or refused by a recipient. Correction prompts
state the packet field types and show exact packet-only and advice-only JSON;
semantic/source admission failures remain headquarters draft-validation errors.
Both retain the same frozen consultation and the existing three-correction
limit. A corrected draft still requires complete player approval before issue.
The ANSI host validates `SPACE_CAMPAIGN_TIMEOUT_MS` before opening the save:
unset means 120000 milliseconds; decimal values from 1000 through 600000 are
accepted, and invalid values stop startup. The selected timeout passes unchanged
to each staff/officer HTTP request. It is host execution policy; replay still
makes no model calls. Local task cancellation remains cooperative, so increasing
this limit can also increase the wait for a graceful terminal close.
The terminal compile imports current owning campaign modules through a private
curated root. An older linked game is a runtime artifact, never a competing
provider of build-time constructor or effect metadata.
The model executor has two bounded officer lanes and a separate staff lane
on three local task workers. The UI drains at most two coordinator requests;
each request is durably admitted before its effect is published. Host-only
ticket/attempt fields bind every officer completion to its frozen input and
never enter the model prompt or player view. Responses may arrive in either
order; the coordinator still stages and commits in logical ticket order.
A provider failure holds new dispatch for an explicit retry of that ticket,
while the other in-flight result remains admissible. An unidentifiable host
failure/cancellation invalidates outstanding calls and pauses safely. Restart
retains staged replies, rejects old session/attempt completions and reissues
only unresolved tickets. Progress text reveals no foreign role identities or
decision counts. Focused fake-executor checks cover reverse completion,
independent failure/retry, concurrent staff consultation and restart.

A restored terminal has a fresh session identity, starts paused and forgets
all UI approval/revision pins. A journalled `retry_after_restart` invalidates
orphaned model attempts while retaining the same logical tickets, frozen role
inputs and any accepted staged responses. Pending staff work retains its
frozen HQ/report/history/conversation snapshots and private retrieval transcript.
An idle restore appends no marker or empty frame; only orphaned active attempts
require a journalled invalidation. An explicit continuation issues a fresh
attempt; stale pre-restart completions
cannot satisfy it. Loading alone invokes no model, advances no tick and approves
no proposal. Existing ready proposals require complete review again. Alert
acknowledgement, safe clock pause and explicit resume retain their separate
meaning across restart.

Maintained restart fixtures cover pending staff and officer inference, partial
staging, exact approval before/after commit, physical custody/confirmation,
alert acknowledgement and storage failure/torn-tail recovery. Comparisons use
all authorised projections and trusted truth, not score alone. The normal
Level G terminal journey exercises the same store/control path, with no Python
or shell process in play. SC-STEP28 also diagnoses the existing bounded long
regression and inspects representative persistence/receiver RXAS before its
resource screen; required atomic snapshots and full history retention remain
part of the contract. Process-interruption recovery and any stronger filesystem
or power-loss guarantee must be distinguished by the verified store primitives.
Full human playtesting, historian-worker integration and GTK/hosted website
qualification retain their existing open gates.

The new server loads a validated RexxScript scenario for a fresh campaign and
stores the resolved manifest in the save. A restored campaign uses its saved
manifest. The earlier fixed-shape prototype described below remains a legacy
playtest path. Scenario source and trusted referee state must never be served
to a side client; each receives only its projected knowledge. Detailed flight
paths, repairs, and victory balance remain for later playtesting. Host
qualification remains open.

## Run the earlier prototype

Build `example_ui_space_campaign_ansi` from the existing UI CMake tree, then
run the same bytecode chain as the other ANSI examples:

```sh
cmake --build cmake-build-ui --target example_ui_space_campaign_ansi
cmake-build-ui/bin/rxvm \
  cmake-build-ui/examples/ui/space-campaign/space_campaign_ansi \
  cmake-build-ui/examples/ui/space-campaign/space_campaign_ui \
  cmake-build-ui/examples/ui/space-campaign/space_campaign_simulation \
  cmake-build-ui/examples/ui/space-campaign/space_campaign \
  cmake-build-ui/bin/ui_ansi cmake-build-ui/bin/ui_dialogs \
  cmake-build-ui/bin/ui_terminal_view cmake-build-ui/bin/ui_local_resources \
  cmake-build-ui/bin/ui_contract cmake-build-ui/bin/ui_catalog \
  cmake-build-ui/bin/ui cmake-build-ui/bin/library
```

The console shows only the Union briefing. Carrier and escort buttons send
broad orders, using the Union scout as courier when headquarters knows a ship
is remote. The order list distinguishes pending, unconfirmed, aboard courier,
and acknowledged delivery. The message field sends a plain message to a ship
over the same route. The report reader can page through every report delivered
to Union HQ, including local status radio and scout-carried reports, with the
observation and receipt times. Ship and League decisions currently use bounded,
deterministic policies fed only by their role inputs in the UI-free simulation;
the displayed summary is also deterministic. The separate headless playtest
can use a local LLM for the Union player and adviser. A separate headless
session now connects a model-backed League commander and all five captains
through correlated effects and replay. The ANSI host still uses deterministic
policies; its staff advisers and UI effect path are not yet model-backed.
The deterministic captain policy reacts to a delivered `hold` order but does
not yet interpret other free-text retasking, so a playtest player's accepted
order should not be mistaken for execution.

Each captain input now contains current ship status and local contacts, every
message received by that ship, and its own dated decision diary with reasons.
The generated ship message types are the initial mission, delivered headquarters
orders and plain messages, and a scout's packet assignment. Pending packets do
not appear in the destination captain's inbox. The current scout carries its
latest observed facts home as structured reports. Captains can explicitly
store, relay and deliver bounded messages to friendly ships or HQ. A sealed
packet's text remains with the referee; a courier sees its routing header and
the addressee sees the text only after delivery. The deterministic captain
policies do not yet choose these packet operations.

The [agent skill](skills/space-campaign-agents/SKILL.md) gives the current
headquarters, staff, commodore and captain charters and information boundaries.
Its First Prospect references record the earlier three-system prototype;
current action and packet admission are owned by the campaign implementation.
A ship order DSL can later compile standing orders into these proposals without
changing the referee's admission checks. The fixture names
each hull and captain, Vale and Voss Squadrons after their commodores, and a
ranked operations officer for each staff. Stable IDs continue to own orders
and replay. The trusted witness includes both sides' order status and baseline
captain-action provenance; active briefings remain side or ship filtered.
Every officer also has an opaque stable ID, independent of name or rank. The
referee keeps separate dated hull and officer service events: assignment,
delivered messages, accepted decisions, movement, jump, ammunition use, damage
and monitor events. A captain receives
only the current hull's record and that officer's own record. Headquarters
receives its own commodore and adviser records, with no remote ship event until
a report arrives. The observer witness uses a monotonic service-event cursor,
so orders issued between witnessed ticks remain in the historical record.
This is the foundation for promotions and transfers. Later
campaign balance may give each side a limited number of exceptional officers
whose model reasoning budget or decision opportunities differ; the capability
and scarcity rules remain to be designed and tested.

## Model-backed controlled session

The [model configuration](model_session.json) selects provider, model,
reasoning level, output limit, routine call budget and timeout for the League
commander and captains. The example config enables all five captains for
required decisions. `openai` uses the [Responses API](https://developers.openai.com/api/reference/resources/responses/methods/create)
and `OPENAI_API_KEY`; its `reasoning` field sets model effort.
`ollama` uses `OLLAMA_URL` (default `http://127.0.0.1:11434`); `deterministic`
spends no model calls and therefore cannot run a required captain effect in
the model session. The Ollama adapter does not currently map the `reasoning`
field to a local model option. `max_calls` limits discretionary calls; it never
suppresses a required captain decision. The committed example uses Sol for the
League commander and Luna for all five captains. Provider
credentials stay in the process environment, outside the session record.

```sh
python3 examples/ui/space-campaign/model_session.py \
  --build cmake-build-ui --output /tmp/prospect-model-session.jsonl
python3 examples/ui/space-campaign/model_session.py \
  --build cmake-build-ui --replay /tmp/prospect-model-session.jsonl \
  --output /tmp/prospect-model-replay.jsonl \
  --events-out /tmp/prospect-model-events.jsonl
cmp /tmp/prospect-model-session.jsonl /tmp/prospect-model-replay.jsonl
python3 examples/ui/space-campaign/campaign_chronicle.py prepare \
  --events /tmp/prospect-model-events.jsonl --output /tmp/prospect-model-packet.json
```

The headless runner prints a readable, per-tick transcript on standard output:
each configured model's role input, response and admission, the Union HQ's
received information, and a separately labelled full referee witness. The
referee section is an observer output after resolution and is never used to
construct a role prompt. `--output` writes the machine-readable replay record;
it is not the readable transcript. A replay prints the same transcript without
provider calls, so the two standard outputs can be compared.

The runner sends the same two Union opening orders in each controlled
game. After each delivery phase, the UI-free simulation freezes a League
briefing and each captain's own projection under correlation tickets. The
runner calls configured providers concurrently for a new delivered
message, system arrival, contact, damage, ammunition exhaustion, or each tick
of an identified same-zone battle. The League commander is called for an
opening order or newly received HQ report, subject to its configured budget.
The game admits each timely proposal once; rejected, cancelled, duplicate or
late proposals cannot mutate a resolved tick. Other ship turns use the existing
deterministic policy. A missing, failed or refused required captain effect
stops the model session before tick resolution; a failed League order makes no
new order. Captains name an identified same-zone target when choosing to fire.
The commander prompt states the radio/courier boundary so an off-system report
is requested through a scout-courier, not direct HQ radio. The current model
response contains a course, posture and target; captain-authored packet actions
are not yet connected to this headless runner. The JSONL records prompt and projection hashes,
raw responses, admissions and each closed tick's observer-witness hash. Replay
checks those identities and hashes without provider calls. The file is a
trusted observer record and must not be supplied to an active role.

This is the first headless model-effect slice of SC-STEP04. The ANSI UI,
staff-adviser effects, general standing-order interpretation and full
asynchronous UI session lifecycle remain open for that step.

For a witnessed local-model session, first build
`example_ui_space_campaign_playtest`, then run:

```sh
python3 examples/ui/space-campaign/playtest_llm.py \
  --build cmake-build-ui --model gemma4:latest --final-tick 32
```

The harness uses the local Ollama HTTP service. Standard output is a readable
transcript of the Union briefing, staff and player responses, admitted orders,
and a separately labelled referee witness for every tick. `--jsonl` retains
exact role prompts and structured events for tools. The cREXX bridge keeps the
Union briefing and referee witness in separate records; only the briefing is
used to construct model prompts. The witness is for the human playtest observer,
never a role input. `--smoke` exercises the bridge without a model. A refused
proposal is visible in the transcript and does not become an order. The
harness is a test path, not the later asynchronous game effect.

For a live **player-view** witness of the current First Prospect fixture, use:

```sh
python3 -u examples/ui/space-campaign/playtest_llm.py \
  --build cmake-build-ui --provider openai --model gpt-6.1-sol \
  --reasoning medium --player-view \
  --events-out /tmp/prospect-events.jsonl
```

The OpenAI provider uses `OPENAI_API_KEY`; the default remains local Ollama.
The console prints each side-filtered disposition board, newly received
reports, staff advice, any player question and its same-decision staff answer,
the final order and its visible admission as they happen. The complete observer
record goes only to the separate JSONL file for later audit. Add
`--pause-at-decisions` in an interactive terminal to advance each decision
window by pressing Enter. This is a console preview of the witness sequence;
the multi-squadron board and material-event pacing in criteria 26-28 remain
open.

At a completed outcome, `--history --history-out /tmp/kestrel-history.md`
uses the complete readable referee witness for a later historian draft and a
source-critical revision. The [historical review command](historical_review.py)
can also reread an existing transcript:

```sh
python3 examples/ui/space-campaign/historical_review.py \
  --log /path/to/completed-playtest.txt --output /tmp/kestrel-history.md
```

`--as-of 16` makes an **offline observer** study through tick 16, excluding
later truth and the outcome. Full-state reviews cannot be shown to a live
player or staff assistant without breaking the information boundary. The
numbered evidence index is mechanically extracted from the complete log;
model prose is an interpretation and its factual claims still need review.
The command checks contiguous referee ticks and all five ships at each tick.
The harness escapes model-origin text onto one line so it cannot pose as a
report or referee event. A separately edited transcript is not authenticated.
For longer campaigns, the historian first makes source-linked notes by tick
from state changes, delivered information and active decisions. Repeated ship
rosters do not enter the model prompt. If those notes exceed the context budget,
bounded chapter summaries reduce them before the campaign draft and revision.
The complete transcript and the per-tick notes remain available for review;
chapter and final prose remain model interpretations. The model call is a
replaceable function, so a more capable historian agent can use the same
evidence interface later. The local command currently caps source notes at
10,000 characters and each complete model prompt at 20,000 characters;
provider token limits still depend on its tokenizer and model configuration.
For current witnessed reviews, use a GPT-6 Sol medium historian agent on the
complete source-linked tick record and check its account against the referee
transcript. The local historian remains an experimental comparison until its
factual quality is revisited. This agent handoff is manual; it is not the
asynchronous game worker described below.

The structured offline route writes a JSONL sidecar from the **same** playthrough
as the readable transcript, then prepares bounded episode packets:

```sh
python3 examples/ui/space-campaign/playtest_llm.py \
  --build cmake-build-ui --model gemma4:latest --final-tick 32 \
  --events-out /tmp/prospect-events.jsonl > /tmp/prospect-transcript.txt
python3 examples/ui/space-campaign/campaign_chronicle.py prepare \
  --events /tmp/prospect-events.jsonl --output /tmp/prospect-packet.json
# Inspect a cited event when an episode's digest needs source review.
python3 examples/ui/space-campaign/campaign_chronicle.py show \
  --events /tmp/prospect-events.jsonl --ref S97
# A Sol medium historian reviews the packet and cited JSONL source, then writes prospect-response.json.
python3 examples/ui/space-campaign/campaign_chronicle.py audit \
  --events /tmp/prospect-events.jsonl --response /tmp/prospect-response.json \
  --output /tmp/prospect-history.md
```

Only the historian receives the sidecar: it contains trusted referee truth and
role prompts. `S` references identify service events, `T` a tick's referee
state, `O` an order status, and `J` a JSONL source line. Service parents link
an order's issue and receipt, a captain's decision, a targeted shot, damage,
and a construction setback. Reports state the observed position and separate
observation, dispatch and receipt ticks; displayed reports must match a
referee receipt. A missing parent on a possible
multi-shot hit is flagged for review. The packet keeps every tick covered,
compresses quiet runs, and requests one historian summary per material episode
and one final account. The historian returns structured claims with source IDs
and exact values; the audit checks those IDs, times, positions, order statuses
and outcome before rendering the report. It cannot prove every nuance of free
prose, so the historian must inspect raw events where interpretation matters
and list unsupported or ambiguous points as uncertainties. A separately
edited sidecar is not authenticated by its checksum.

Write the account as a later military history: name ships and officers, state
the sequence directly, and use received reports and orders to describe what a
headquarters knew at the time. The complete service and state record supports
retrospective reconstruction; it is available for citations and source-critical
notes, but the narrative should not say that the *referee* saw, knew or recorded
an event. The service record and side-visible reports are two views generated
from the same campaign, not independent corroboration. When they differ because
news was delayed, give the observation, dispatch and receipt times rather than
implying that headquarters knew the later event.

The intended live route publishes a closed-tick observer record after the
referee resolves that tick. A separate historian worker can write the tick
note and periodically draft chapter histories while the next ticks run. Its
queue is durable and ordered; a slow or failed historian does not block orders,
captains or the referee. The final history waits for notes through the terminal
tick, then performs its source-critical synthesis. That worker is not yet wired
into the game runtime; the current command replays a completed transcript.

## Play The Three Claims in the cREXX ANSI UI

Build the three independent cREXX processes in the UI build tree:

```sh
cmake --build cmake-build-ui --target \
  example_ui_three_claims_server example_ui_three_claims_opponent example_ui_three_claims_game
```

A prepared linked RXBIN can also run on a matching profiling-off Release VM.
Build the dynamic `fs`, `id`, `cstream` and `_platform` providers in that native
build and select its provider directory explicitly with `rxbvm --provider-path`.
The server and headless side clients can reuse the ordinary linked images;
this route does not require rebuilding the compiler or bytecode libraries.

Run from the repository root. In three terminal windows, set the **same two
private side tokens** (at least 16 characters and different from each other)
and `SPACE_CAMPAIGN_PORT` in the environment. Start the server first, then the
League AI opponent, then the Union player:

```sh
# Server window
SPACE_CAMPAIGN_MODE=single-player-turnbased SPACE_CAMPAIGN_DEBUG=1 \
  cmake-build-ui/bin/rxvm cmake-build-ui/examples/ui/space-campaign/three_claims_server.rxbin

# League AI window
SPACE_CAMPAIGN_OPPONENT_PROVIDER=openai SPACE_CAMPAIGN_OPPONENT_MODEL=gpt-4.1 \
  cmake-build-ui/bin/rxvm cmake-build-ui/examples/ui/space-campaign/three_claims_opponent.rxbin

# Union player window
SPACE_CAMPAIGN_PROVIDER=openai SPACE_CAMPAIGN_MODEL=gpt-4.1 TERM=xterm-256color \
  cmake-build-ui/bin/rxvm cmake-build-ui/examples/ui/space-campaign/three_claims_game.rxbin
```

`SPACE_CAMPAIGN_UNION_TOKEN` and `SPACE_CAMPAIGN_LEAGUE_TOKEN` must be exported
in the relevant windows; only the server needs both. The Union client needs
the Union token; the League AI needs the League token. The player window needs
an interactive terminal. The defaults for cREXX `.llm` calls are Ollama and
`gemma4:latest`; each process may select its own provider/model. The server's
model runs commodores and captains. The Union UI's model runs its staff; the
League process runs its commander and staff. `SPACE_CAMPAIGN_TIMEOUT_MS` accepts
1000–600000 milliseconds and defaults to 120000. Set
`SPACE_CAMPAIGN_OPPONENT_DEBUG=1` in the League window to see which decision
stage deferred a retry without exposing its private prompt or briefing.

The server alone owns the private save, defaulting to
`$HOME/.crexx-three-claims-server.campaign`. `SPACE_CAMPAIGN_SAVE` selects a
different campaign. On a fresh save, `SPACE_CAMPAIGN_SCENARIO` selects the
RexxScript scenario; the default is
`examples/ui/space-campaign/scenarios/three-claims.rxs`. A restored save uses
its recorded resolved scenario and does not execute a script again. The
default campaign has no 100-tick game limit; a 100-tick witness is an optional
test stop. `SPACE_CAMPAIGN_DEBUG=1` prints bounded, host-only `SC-DEBUG-1`
events to the server console, including officer decisions and reasons for
correction or inability. Neither side's client receives that stream.

The terminal uses the shared ANSI host's colour, mouse, responsive panes and
multiline editor. Type a free-text instruction or question to Major Ward; Enter
adds a line, arrow keys move the caret, and **Send to staff** submits without
advancing the clock. Staff advice and the commander's messages remain in the
chronological chat. A proposed order set is shown in full for review before
approval; a follow-up instruction can revise the current proposal. The
disposition pane separates dated friendly assessments from known enemy
observations. Sent orders, received reports and alerts have selectable dockets.
The player can acknowledge an alert before continuing. **Next tick** advances
the turn-based game once; **Resume** runs paced turns and **Pause** stops later
turns. Multiplayer-paced games advertise that pause is unavailable. Closing
the client leaves the game server and save running.

For an autonomous Union playtest, build `example_ui_three_claims_test_player`
and run `cmake-build-ui/bin/rxvm
cmake-build-ui/examples/ui/space-campaign/three_claims_test_player.rxbin` in a
fourth terminal with the Union token, port and model settings above. The cREXX
test player uses the Union side client and staff, prints its dated disposition,
questions, staff replies, exact proposals, approvals and turn progress, and
stops at `SPACE_CAMPAIGN_TEST_STOP_TICK` (default 100). That is a witness cutoff,
not a campaign time limit. The ordinary ANSI UI can be opened alongside it to
watch the same Union side. Use a separate save for each independent playtest.
The witness player can choose `WAIT` without a staff exchange when no new
report needs review. It brings newly received reports to the front of its
briefing, rewrites an overlong instruction before sending it, asks bounded
follow-up questions, and reviews an outstanding proposal before starting a new
exchange. It retries admission against the same proposed order set while an
officer turn closes, without requiring the tick number to change.
The player-facing UI starts before a server reply and runs server polling,
clock and proposal commands, and staff consultations on background tasks. It
keeps editing and navigation available while a request is pending. Transport
requests have a 15-second deadline; an uncertain command receipt needs
reconciliation against the side snapshot before another command is sent.

The League AI uses the same side-bound snapshot, staff consultation, proposal
review and private chat protocol. To inspect that side in a separate terminal,
set `SPACE_CAMPAIGN_CLIENT_SIDE=league` and the League token when launching the
ANSI client. This is a host/testing option: keep side tokens private from the
opposing player.

For a witnessed test, capture the cREXX test player's standard output as the
Union conversation and board transcript. The server save is the authoritative
private decision journal. After closing the server, build
`example_ui_three_claims_export` and run:

```sh
cmake-build-ui/bin/rxvm \
  cmake-build-ui/examples/ui/space-campaign/three_claims_export.rxbin \
  -a /path/to/closed-game.campaign /path/to/private-witness.json \
     /path/to/private-conversations.json
```

The offline exporter takes the save's writer lock, restores a valid private
checkpoint plus its journal tail and writes the current referee truth and full
dated service events. It refuses an open or
incomplete save and an existing output file. The witness and save are host-only
historian evidence; neither belongs in a side client or public game view. The
optional third output contains both sides' ordered player/staff chat and proposal
records from the same journal, tagged by side. Keep the sides separate in a
player-facing view. The exporter reads the full journal for optional historical
conversation extraction but does not replay its prefix when a valid checkpoint
is present. A save made before checkpoints requires one complete replay; the
server then publishes a checkpoint at the first quiet completed turn. A damaged
checkpoint falls back to that same complete journal. The server writes
checkpoints after the first completed turn and then at two-tick intervals,
at a quiet turn boundary after
the corresponding command frame is durable. Live server checkpoint work runs
after the current response so client input remains available. The checkpoint
includes the private referee, delayed transport, officer knowledge, reports,
conversations and client authority; the dated journal remains the historian's
source. The resource limit for a long save remains an open acceptance check.
The journal retains command deltas, frozen officer decision inputs and responses
from the beginning so interrupted decisions replay exactly and later historians
can examine the choices. A checkpoint stores the current referee and authorised
officer and hull histories, but does not embed the journal prefix. At a closed
turn it drops the previous turn's temporary decision tickets and role inputs.
The live referee and archive still contain growing historical arrays, and their
transactional copies can make VM memory much larger than the save files. The
long-campaign memory bound therefore remains open. Its closure needs a bounded
mutable turn state with a shared or paged immutable history prefix, followed by
the same interrupted-turn correction and exact side-view recovery checks.

The current SC-STEP40 development increment moves closed, append-only history
into process-owned chunks of at most 256 values. Campaign and officer-history
snapshots keep only archive identities and their uncommitted tails. Sealing
occurs after the authoritative turn commits, so candidate correction cannot
publish speculative records. The archive covers officer facts, grants and
frozen inputs, as well as transport knowledge and event records. Checkpoints
still write the complete logical arrays; restore creates fresh private archive
identities before play resumes. Focused checks cover old-save recovery,
officer history, both side views and candidate correction. The VM retains large
register and object capacities in recycled frames for the lifetime of the
running root call. Returning from an embedding call destroys those frames, so
sampling only between embedding calls understates a continuous server's
retention. Resource checks must sample allocator live capacity, peak capacity
and oversized allocations inside the running loop alongside process RSS.
Closed history chunks alone do not bound these cached copies. The retained
capacity policy and the twenty-tick resource bound remain open.
Extended resource screens wait for `clock.resolving=false` and no queued step:
the displayed tick increments during preparation, before officer admission and
commit finish. Bounded ownership walks distinguish cached frames, owned globals
and unclassified capacity; OS reusable pages and VM slab slack are separate
measurements. This shows that large RSS is not all useful game state, while
this alone does not establish a long-campaign memory cap.

The board shows a squadron's last confirmed location beside a count of ships
seen at the home station or last seen departing it. Home traffic arrives one
tick after observation and says nothing about a remote arrival. The staff
briefing also carries per-ship movement assessments based on that traffic,
dated reports, headquarters orders and public route times; each assessment
labels local observation, received report or projection.
Current model briefings carry a bounded recent window and the total and first
index of each message, report and diary list. New policy briefs shrink this
recent window further when needed to fit the model input limit; a repeated
oversized request is held once per officer attempt rather than filling the
journal. Earlier policy versions replay their original briefing shape before
the new policy is recorded. A captain can request older message or
diary pages from the referee within the same tactical turn. This keeps long
campaign prompts bounded without discarding the ship's earlier record.
Complete officer/hull history, the persistent staff conversation and exact
multi-order approval share this saved control path. SC-STEP28 owns durable
recovery qualification and the remaining campaign acceptance checks; human
playtesting and graphical-host delivery remain open.

The earlier Python human command desk is superseded and is not the game
launcher. The independent headless witness remains a development exercise;
it is not the player interface. A deterministic protocol exercise is:

```sh
python3 frontier_session.py --build ../../../cmake-build-ui --smoke \
  --final-tick 100 --output /tmp/three-claims-record.jsonl \
  --events-out /tmp/three-claims-observer.jsonl
```

The witness target builds the referee's directive module, and the launcher
passes that bytecode alongside the playtest bridge, referee and library.

Standard output is the Union player's live, side-filtered board, staff dialogue
and order desk. In AI-player witness mode, `--pause-at-decisions` pauses at Union decision windows when
run in a terminal; `--staff-detail expanded` shows additional side-visible
assumptions and alternatives. A `SC-FRONTIER-1` JSON `--config` sets the six
player/staff/commodore/captain model tiers and may override `commander:ID` or
`captain:ID`. `--final-tick N` labels an earlier stop unfinished. `--replay`
reads the private record, reuses its private contact seed and decisions, and
requires no provider calls. The observer file and replay record contain
private information for the trusted host and historian; they are not player
artifacts. The bridge's raw process channel, observer file and contact mapping
must remain on the host. A browser client receives only its bound role
projection and admitted action result, never the bridge or its files.

A malformed model proposal gets a neutral validation message and bounded
correction against the same frozen role input. The complete order batch is
checked before its first command is sent. Rejected proposals remain marked in
the private replay and contemporary diary. The earlier headless bridge holds
after repeated invalid output or provider failure; SC-STEP29-31 replace that
behavior with the mode-specific deadline, lawful fallback and correction
contracts in criteria 43-45. A later core admission refusal in the earlier
bridge still stops because its multi-command core admission has no rollback;
the new server must make admission atomic before using that path.
The documented `deploy` mission is an alias for `mine`; an unknown mission
instead prompts clarification. Quiet posture blocks a same-tick radio report,
so that conflicting captain proposal is clarified before either command is
admitted.

The observer sidecar feeds `frontier_chronicle.py prepare`, `synthesize` and
`audit`. Its bounded per-role status summaries include a hash of the full
private projection and exact recent receipt fields; the full input remains in
the private replay record. The historian checks source chronology and exact
claims before rendering a retrospective candidate, while keeping contemporary
reports separate from later knowledge. `frontier_history_prose.py` reviews that
candidate before display: it checks named ship zones directly,
passes every cited paragraph with its exact sources to an independent reviewer,
revises disputed paragraphs and rechecks them. It withholds output after three
failed passes or an incomplete review. The paragraph reviewer remains a model
judgment; the direct zone check covers the previously observed patrol/outer error.

`frontier_style.py` is the shared language guide for historian, player orders,
commodores, captains and staff. It draws its operational sentence shape from
[Moltke's campaign history](https://www.gutenberg.org/cache/epub/36209/pg36209-images.html)
and his [1870–71 correspondence](https://www.loc.gov/item/war11000042/),
adapted to this fictional fleet. Staff estimates and ship reports stay concise:
formation, movement, report date, condition and recommendation. Orders give
mission, destination and constraint. The history is warmer, following the
officers' difficult choices and their consequences. Generic lines about what
an order does or does not prove are removed; uncertainty appears through the
actual report delay and its effect on command.

After `frontier_chronicle.py audit` has rendered a cited candidate, review it
from this directory:

```sh
python3 frontier_history_prose.py \
  --events /path/to/private-observer.jsonl \
  --history /path/to/candidate-history.md \
  --output /path/to/approved-history.md \
  --review-out /path/to/private-prose-review.json \
  --provider openai --model gpt-6.1-sol --reasoning medium
```

The candidate and review receipt are trusted observer artifacts. Only the
approved output is presented as a history. An interrupted or disputed review
produces no approved file; its source and candidate remain available to retry.

The private replay record currently retains complete prompts and role inputs.
Its size grows with long inboxes and diaries; campaigns longer than this bounded
test window need indexed or compacted private history before the replay format is
used as a general archive. Historian episode and chapter inputs remain bounded.

## Implementation sequence

This README is the owning game-example plan; the UI plan continues to own the
shared host and scene contracts. The numbered behaviours above are the first
playable's acceptance conditions. The development sequence is:

| Step | Deliverable | Status |
| --- | --- | --- |
| SC-STEP01 | Fix and hand-play the bounded rules, including the engagement table and at least two distinct campaign outcomes. | done |
| SC-STEP02 | Build the Level G referee, UI-free tick coordinator, per-ship inbox and reasoned diary, courier packets and received HQ reports, event queue, role-specific knowledge and replay; check valid and invalid actions and hidden-state isolation. | in progress: referee, HQ and captain packets, received-report display and reasoned diary implemented; full replay open |
| SC-STEP03 | Add one ANSI session for orders, dated reports and staff status; check a real terminal journey and cleanup. | done for fixed order choices |
| SC-STEP04 | Connect model-backed opposing commander, both ranked staff advisers and both sides' captains through game-owned correlated effects; require captains on delivered orders, system arrival, new contacts, damage, ammunition exhaustion and every same-zone battle tick, regardless of routine call budget. Validate an explicit observed firing target, stop on missing/failed required effects, and teach the commander the radio/courier boundary. Record proposals, admission and effects; check success, stale, failure, cancellation and the same-session historian sidecar. Serves criterion 22. | in progress: headless commander/captain provider and replay slice; full staff, UI effect and lifecycle qualification remain open |
| SC-STEP05 | Add game-specific GTK and browser projections and qualify their selected delivery routes after the first playable is stable. | todo |
| SC-STEP06 | Define the captain/staff action skill, add explicit store/relay/deliver packet operations and sealed projection, then run a witnessed headless LLM-player scenario. Serves criteria 10-12. | done for the local playtest path |
| SC-STEP07 | Add a standard readable playtest transcript with a separate referee witness, and verify that witness state never enters role prompts. Serves criterion 12. | done for the local playtest path |
| SC-STEP08 | Add an evidence-bounded retrospective historian function and local-LLM revision pass, exercise it on a complete campaign log, and check cutoff, outcome and role-isolation boundaries. Serves criterion 13. | in progress: local endgame and interim review paths work; model prose still needs factual review |
| SC-STEP09 | Add per-tick source notes and bounded chapter reduction before campaign synthesis; check coverage and cutoff on long records. Serves criterion 14. | in progress: local tick notes, bounded prompts and synthetic long-record checks done; real long-campaign chapter quality open |
| SC-STEP10 | Connect a separate historian worker to closed-tick records with ordered replay, idempotent catch-up and a terminal synthesis barrier. Serves criterion 15. | todo |
| SC-STEP11 | Add named vessels, captains, commodore-named formations and ranked advisers to the fixture and role projections; define the standing-order record and make both sides' baseline order and captain-action provenance visible to the trusted observer. Serves criteria 16-17. | in progress |
| SC-STEP12 | Give officers stable IDs and separate officer and hull histories in role-filtered projections; preserve full history across dated assignments now under SC-STEP24. Keep promotion, transfer-selection gameplay and scarce star-officer capability budgets open for later design. Serves criteria 18 and 39. | in progress |
| SC-STEP13 | Extend the trusted event record with causal links and report times, add a structured playtest sidecar, deterministic quiet-span digests and bounded episode packets, then audit Sol medium claims against a complete replay. Serves criteria 19-21. | done for the offline replay; broader milestone QA remains open |
| SC-STEP14 | Build mobile squadron command and the captain–commodore–HQ report/order chain over the existing referee packet route. Prove flagship movement, jump blackout, damage, delivery timing, role isolation and late/failed packets. Serves criteria 23-24. | done for the First Prospect development slice; model-driven command and multiple squadrons remain open |
| SC-STEP15 | Build The Three Claims as an independent Level G 100-tick test referee with three frontier opportunities, two squadrons per side, physical courier allocation, survey, mining, transport, fixed monitors, finite resources and terminal test score. Compare two legal deployments and preserve First Prospect as a regression. Serves criteria 23-25 and 30. | done for the local development slice; broader milestone QA remains open |
| SC-STEP16 | Add the human/LLM player decision loop, side-filtered staff summaries and disposition dashboard around material report arrivals; show the filtered route map, source age, staff-assessed position ranges and feasible order arrival, let commanders retask, reinforce or withdraw, and record every accepted choice with its contemporary evidence and reasoning. Include a terminal human headquarters input using the same validation, diary and replay path as the model player. Serves criteria 24-29. | in progress: expanded console board, dated assessments, model tiers, same-decision staff exchange and terminal input implemented; human gameplay review remains open |
| SC-STEP17 | Run a live player-view witnessed expanded scenario through tick 100 or a labelled earlier cutoff, with optional decision pauses, replay and source-audited history; compare contemporary war diaries with later reconstruction, then conduct a human playtest of the board, staff dialogue, intelligence assessments and decision quality and tune the bounded rules. Broader host and campaign QA stay open until the agreed milestone. Serves criteria 25-30. | in progress: full scripted test window and labelled 50-tick live-model cutoff, exact replay and bounded historian preparation exercised; human gameplay review and later tuning remain open |
| SC-STEP18 | Perform a complete information-boundary source review across referee, bridge, model inputs, board, diaries, replay and historian; repair leaks and prove hidden-state invariance, side separation, courier sealing, failed/late packet behavior and witness exclusion with focused negative checks. For website delivery, retain the hosted-authority gate. Serves criterion 31 and the isolation parts of criteria 23-29. | done for the local console slice; hosted website authority and broader qualification remain open |
| SC-STEP19 | Add a mandatory post-synthesis historian prose review, with exact-source packets and a bounded correction loop; reject the cited but wrong Vigilant patrol/outer-zone sentence and retain clear failure when a reviewer cannot verify every paragraph. Give historian, officer and staff prompts a shared operational style and exercise it on the interim history. Serves criteria 17 and 21. | in progress |
| SC-STEP20 | Replace the Python human launcher with a Three Claims Level G ANSI session. Add the shared ANSI application-effect seam, a game-owned asynchronous cREXX LLM executor, free-text staff interpretation with player approval, and model decisions for the opposing headquarters and mobile officers. Verify colour/mouse controls, role-filtered prompts, invalid and late results, terminal closure and delayed approved orders. Serves criterion 32 and closes the live path of criteria 22-29. | in progress: linked cREXX game, staff proposal, pause/live clock, role effects and focused session checks work; full replay, witnessed long play, failed-provider closure and broader human acceptance open |
| SC-STEP21 | Repair the observed officer retry stall and refine the ANSI command desk after independent UI review: consult staff during a pending turn, distinguish advice from an order proposal, invalidate stale drafts, provide readable order/report dockets and complete text pages, and carry material captain reports through the model commodore's source-linked summary to HQ without friendly-contact report churn. Serve criterion 33; qualify with focused session cases and a live first-order journey. | in progress: focused referee/session checks and live first-order/staff journey pass; longer live reports, narrow-terminal layout and human acceptance remain open |
| SC-STEP22 | Give headquarters one-tick-delayed home traffic for its own ships, derive a bounded movement assessment from visible orders, reports and route times, show local evidence on the board, and require staff and officers to treat old positions as dated. Serve criterion 34; reproduce the tick-9 deployment question and check role isolation. | in progress: local evidence and assessment implemented; human board review and full staff-assessment contract remain open |
| SC-STEP23 | Phase 1: extract the UI-free coordinator and campaign journal from the ANSI component; freeze all post-delivery role inputs, stage complete decision envelopes and define atomic commit/recovery boundaries. Review the contract before code, then check order-independent completions, failed final members, stale results and interrupted commits. Serves criteria 29, 31 and 40; foundation for all following phases. | done for the local development slice; full campaign acceptance remains open in SC-STEP28 |
| SC-STEP24 | Phase 2, after SC-STEP23: separate logical messages/versions, copies/attempts, custody legs and role knowledge; implement multi-messenger transport, physical return confirmations and complete authorised officer/hull history across dated assignments. Check sealing, unknown delivery/loss, duplicates, retransmission, chained custody and assignment/page isolation. Serves criteria 8-11, 18, 24 and 39-42. | done for the local development slice; full campaign acceptance remains open in SC-STEP28 |
| SC-STEP25 | Phase 3, after SC-STEP24: retain durable HQ intent and disclosure, replace automatic order fan-out with commodore decisions, add differentiated subordinate directives/standing plans and exact atomic multi-squadron proposal approval/revision. Check distinct ship duties, detached-role privacy, silence, invalid final members and duplicate approval. Serves criteria 17, 23-24, 35-36 and 40. | done for the local development slice; full campaign acceptance remains open in SC-STEP28 |
| SC-STEP26 | Phase 4, after SC-STEP25: implement the persistent headquarters teletype conversation, proposal revision review and bounded full-text navigation through semantic UI commands. Check follow-ups, advice-only exchanges, consultation during pending turns, stale drafts and narrow ANSI controls. Serves criteria 32-33, 36-37 and 39. | done for the local development slice; live human play and full campaign acceptance remain open in SC-STEP28 |
| SC-STEP27 | Phase 5, after SC-STEP26: add explicit report handling, source-preserving aggregation, critical/action-required alerts and conditional reporting expectations. Check deferral, delayed/conflicting news, alert acknowledgement/safe pause and uncertain absence of news. Serves criteria 24, 28-29, 33 and 38. | done for the local development slice; long-campaign resource behavior and full acceptance remain open in SC-STEP28 |
| SC-STEP28 | Phase 6, after SC-STEP27: integrate durable replay/recovery and the cREXX terminal path across all prior phases. Check restart during inference, staging, handover and commit; reproduce truth and every role projection without models, then walk a live command/report/confirmation journey. At the agreed campaign acceptance milestone, review the full information boundary and run the affected campaign/session regressions and witnessed choices/history checks. Serves criteria 5, 22, 26, 29, 31-33 and 35-42; human acceptance and GTK/hosted-browser qualification remain separately open until verified. | in progress: durable recovery, focused boundaries and linked cREXX inquiry/confirmation witness verified; a live received HQ report, tick-100/resource acceptance, human play review and GTK/browser qualification remain open |
| SC-STEP29 | Freeze `SC-CLIENT-1`, `SC-MODE-1`, `SC-SCENARIO-1`, role input/action/error and order-handling contracts; split syntax, authority, local tactical and strategic inability; add opt-in host-only debug console. Reproduce the existing retry loop and verify correction/fallback without a frozen campaign. Serves 33, 40, 43-46 and 49. | done for local correction and host-debug slice: live empty-delegation correction and movement witnessed; broader failure and host acceptance remain open |
| SC-STEP30 | Extract the independent game server and side-bound protocol; move clock, worker lifecycle, officer deadlines and durable idempotent receipts out of ANSI. Preserve snapshot/event publication, replay and reconnect. Serve 31, 40, 43-44 and 49. | done for loopback development slice; broader host and recovery qualification open |
| SC-STEP31 | Complete commander/captain order handling, delayed inquiry/unable reports and continuing lawful action; require an explicit local disposition when a commodore receives actionable HQ intent, correcting unexplained empty delegation within the same tick; unify both sides' staff as client-owned AI with private chat and proposal review. Serve 35-38, 41-45 and 47. | done for bounded development slice: both staff, live two-sided orders, same-tick commodore correction and ten moving hulls witnessed; longer received-report journey and human acceptance remain open |
| SC-STEP32 | Load validated deterministic RexxScript manifests and remove fixed-shape referee assumptions; run two differing scenario shapes and atomic invalid-script cases through the same engine. Serve 46. | done for bounded development slice: default and alternate bootstrap, movement, report ownership, handover and replay pass; broader campaign acceptance open |
| SC-STEP33 | Extend the shared UI contracts and ANSI/browser projections for responsive groups, decks, documents, collections, composer and presentation observations; replace the game menus with the side-bound chat workspace. Serve 32-33, 37 and 48. | done for shared ANSI and semantic projection development slice; hosted browser client and human acceptance open |
| SC-STEP34 | Run focused server/client/role/resize checks, a witnessed LLM player journey and a human game; put newly received dated reports before the witness player's long briefing, require fresh staff consultation, permit bounded follow-up dialogue and acknowledge reviewed alerts; bound live candidate validation and side-read projection so a campaign remains responsive. Make interrupted startup close safely; prove the current recovery boundaries, then hand the measured long-save replay cost to SC-STEP40's checkpoint design. Complete the previously open campaign and host acceptance gates at the agreed milestone. Serve 25-33, 39-49. | in progress: cREXX LLM witness reached tick 51 and reacted to eight received reports with two dispatched inquiries; side polling, asynchronous client requests, interrupted-startup closure and midturn recovery repaired locally; ordered routine arrival reports can still be retained locally instead of forwarded, and long-session resource cost, intermittent native VM crash diagnosis, human play and full campaign/host gates remain open |
| SC-STEP35 | Require prompt source-preserving commodore forwarding of actionable hostile-contact reports, permit one short reasoned deferral and bundling, and version this rule together with the queued-step repair so old journals still replay exactly. At the model boundary, fill omitted neutral report fields while keeping missing sources, invalid references, urgent disposition and dispatch text as real errors. Let urgent packets take a scout courier before survey completion; make its courier duty supersede an older survey or hold plan when movement is legal, with same-tick correction and bounded fallback. Ordinary traffic retains survey priority. Version these repairs for replay. Check valid and refused dispositions, physical dispatch, courier movement, and restart across the policy change. Serves 24, 38, 40 and 50. | done for local development slice: focused dispositions and replay passed; the live urgent packets left by scout, reached HQ at tick 45, and prompted Union inquiries at tick 50; campaign and human acceptance remain open |
| SC-STEP36 | Add concise role charters to the actual HQ, staff, commodore and captain model prompts, align the maintained agent skill, and version coordinator prompt changes for saved campaigns. Review the frozen role inputs and one representative prompt for each role, then run focused prompt, decision and replay checks without expanding to full campaign QA. Serves 17, 38, 47 and 51. | done for local development slice: version-eight officer prompts, shared client staff charter, both headless HQ charters, focused prompt/decision/replay checks; live model behaviour and human acceptance remain open |
| SC-STEP37 | Add an optional paced staff-delegation mode with explicit player mandate, a client-side headless staff worker, deadline arbitration and journalled authority/evidence. Keep the present turn-based mode unchanged; qualify missed, simultaneous, revoked, disconnected and replayed decisions before enabling delegation in multiplayer. Serves 47 and 52. | todo |
| SC-STEP38 | Expand the validated scenario to twenty hulls and two new classes per side; generalise role, contact, report and monitor indexing while preserving twelve-hull replay; implement express physical courier priority and finite auxiliary loading and transfer. Give commodores exact same-tick correction for a refused complete directive batch and preserve older journal replay through a policy version. Run focused scenario, referee, transport, role-boundary and replay checks, then a bounded headless report-cadence comparison before the next human playtest. Serves 24, 31, 38, 43-46 and 53-54. | in progress: roster and local checks done; live model witness and human campaign acceptance remain open |
| SC-STEP39 | Version the captain's physical courier and readiness charter; correct unsafe holding outside the home port within the same tick and make standing action dock a fuel-starved home ship for finite refit. Keep own-home port and remote auxiliary supply distinct, and preserve old-policy replay. Check local correction, home refit, delivered packet and recovered journal with focused game/coordinator tests before another live campaign. Serves 38, 40, 43, 53 and 55. | in progress: zero-fuel port movement and refit pass locally; versioned recovery and human play remain open |
| SC-STEP40 | Add a versioned private state checkpoint after complete committed turns, covering referee, delayed transport, officer and hull histories, report ledger, conversations and pending client authority. Recover from the latest complete checkpoint plus journal tail; keep the full append-only event log for historian access without replaying its prefix at startup. Release transient candidate copies and obsolete officer tickets at quiet turn boundaries, retain only the inputs of officers actually woken, pass read-only campaign state by reference and reduce repeated full candidate construction while preserving same-tick correction, deterministic slot order, restart and exact side views. Prove interrupted checkpoint recovery, old-save fallback, exact referee and both-side views, and bounded long-save memory/time. Serves 31, 39, 44-46 and 56. | in progress: checkpoint, validated tail restore, old-save fallback, exact referee and both-side views, closed-turn snapshot cleanup, bounded correction pass and immutable chunks for closed officer, transport and event history locally. Remaining mutable state cost, long-campaign memory bounds and full campaign acceptance remain open. |
| SC-STEP41 | Implement the approved reporting and continuing courier doctrine under policy twelve, using existing order/directive schemas, explicit routine dispatch deadlines, material forwarding, delivered courier service and finite readiness. Align actual model prompts, standing orders, the agent skill and current player guide. Repair the maintained witness's closed-turn boundary and raise only the journal file bound to 512 MiB for the requested run, preserving frame limits, authority, message physics, old replay and normal checkpoint-tail recovery. Select focused report/transport/order/coordinator/service/runner checks, then run a fresh real LLM campaign to at least one hundred completed ticks or an existing win, with side-filtered live commentary and retained game/conversation data. Repair long officer-request capacity under policy thirteen without changing frozen evidence or tactical rules. Serves 17, 24, 26, 38-47, 50-57. | done for this development increment: source, prompts, guidance, selected checks and the real model-backed witness through one hundred closed ticks. Useful report cadence and consequential post-opening choices still need gameplay work under SC-STEP17/34/39; broader human, platform and full campaign acceptance remain open. |

SC-STEP28 also owns the bounded linked-game resource screen at agreed acceptance.
Its coordinator audit work also retains a pre-existing fallback-label defect:
`fallback_decision` reuses its cause argument for per-report handling reasons,
so the fallback entry can lose the correction-exhaustion or deadline cause.
The preceding rejected decisions retain their exact feedback. Repair ownership
is the coordinator under SC-STEP28: separate these reasons under a replay-safe
policy change and verify both fallback causes and legacy journal recovery before
closing that audit criterion. This increment does not reinterpret old records.
The maintained long frontier regression exceeded the development check's
resource/time bound after the report-handling integration; its completion and
resource trend remain open there. Focused report, coordinator and session checks
do not establish the long-campaign result.
An admitted conservative emitted-code cost is the whole-referee receiver copy
in the simple coordinator `tick()` getter. The first inspected inline
`queue_confirmation()` shape also copied that receiver before its
`officer_role()` scan; an ordinary-call shape need not. Isolated archive ingestion
also copies its retained history deliberately to preserve atomic publication.
The campaign coordinator tracks these costs;
the native compiler receiver/ownership emission owner owns any later repair.
Closure checks inspect representative getter/caller RXAS and measure bounded
linked-game behavior with growing histories. Required isolated candidate
snapshots remain part of the transaction contract. No speed claim or compiler
change follows from the current structural observation alone.
The bounded internal `officer_role()` scan reads its owner's existing officer
array directly: a scalar roster lookup must not materialise a campaign copy
for each of its 18 candidates. `prepare_tick()` derives each live packet's
origin role and system from its existing holder and routing fields and reuses
that role for witnessed events, without copying the campaign through scalar
getters for every packet. Focused closure checks preserve assignment and
transport behavior and inspect both emitted loops. The bounded resource
screen remains separate from a production performance verdict; retained
histories and the current long-run probe's repeated full-projection parsing
still grow with campaign age.
Trusted service and transport feeds read from their event cursors and append
output linearly. The host debug feed requests only its next sixteen events.
Remaining whole-campaign and archive snapshots still copy growing retained
history during decision validation and replay. SC-STEP34 must measure and
remove that cost by sharing an immutable history prefix or maintaining
incremental indexes, while keeping mutable tactical state transactional.
Any cached officer or headquarters view is keyed to that recipient's learned
event cursor and must never include undelivered referee facts.

SC-STEP01–04 define the original First Prospect playable slice. The Three Claims
command-and-communications increment includes SC-STEP23–28 and all of criteria
35-42; completing a local increment does not close that acceptance scope.
Each phase receives the smallest meaningful normal development checks and an
early source/RXAS review where code shape changes. Build/test execution belongs
to the Sol 6 coordinator; implementation and source review belong to Sol 6.1.
Reuse unchanged prepared inputs and valid results. Full campaign acceptance,
witnessed consequential choices, human playtesting, historian-worker integration
and GTK/hosted-browser delivery remain open under their existing criteria and
steps; no phase completion silently defers or closes them.
