"""Structured, source-audited historian packets for a completed playtest."""

import argparse
from collections import defaultdict
from dataclasses import dataclass
import hashlib
import json
from pathlib import Path
import re


SHIP_IDS = {"union-carrier", "union-escort", "union-scout", "league-raider", "league-scout"}
MATERIAL_KINDS = {
    "mission", "order_issued", "message_issued", "received_order", "received_message",
    "received_command_order", "received_command_message", "captain_report_received",
    "commander_summary_issued", "commander_summary_received", "squadron_order_issued",
    "received_ship_message", "received_courier_assignment", "jump_departure", "arrival",
    "movement", "fire", "damage", "assembly_setback", "monitor_activation",
    "report_received",
}
PEAK_KINDS = {"fire", "damage", "assembly_setback", "monitor_activation", "report_received"}
TICK_CITATION = re.compile(r"\[t([^\]]+)\]")


class ChronicleError(ValueError):
    """A witness or historian claim cannot be supported by its source."""


@dataclass(frozen=True)
class Chronicle:
    checksum: str
    lines: tuple[str, ...]
    ticks: dict[int, dict]
    services: dict[int, dict]
    orders: dict[tuple[int, int, int], dict]
    outcome: str
    end_line: int

    @property
    def last_tick(self):
        return max(self.ticks)


def _integer(value, label):
    if type(value) is not int:
        raise ChronicleError(f"{label} must be an integer")
    return value


def load_chronicle(text):
    """Read the game-owned JSONL sidecar and check its trusted event contracts."""
    lines = tuple(text.splitlines())
    ticks = {}
    services = {}
    orders = {}
    order_identity = {}
    order_status = {}
    previous_order_keys = set()
    visible_reports = []
    outcome = None
    end_line = 0
    cursor = 0
    session_count = 0
    for line_number, line in enumerate(lines, 1):
        try:
            record = json.loads(line)
        except json.JSONDecodeError as error:
            raise ChronicleError(f"J{line_number} is not JSON: {error}") from error
        if not isinstance(record, dict) or not isinstance(record.get("event"), str):
            raise ChronicleError(f"J{line_number} lacks an event type")
        kind = record["event"]
        if kind == "session":
            session_count += 1
            if ticks or session_count != 1:
                raise ChronicleError("session header is missing or repeated")
        elif kind == "referee_tick":
            if session_count != 1 or outcome is not None:
                raise ChronicleError("referee tick is outside the session")
            witness = record.get("witness")
            if not isinstance(witness, dict) or not isinstance(witness.get("truth"), dict):
                raise ChronicleError(f"J{line_number} lacks referee truth")
            truth = witness["truth"]
            tick = _integer(truth.get("tick"), "referee tick")
            if tick != len(ticks):
                raise ChronicleError(f"referee tick gap or replay at t{tick}")
            ships = truth.get("ships")
            if not isinstance(ships, list) or {ship.get("id") for ship in ships if isinstance(ship, dict)} != SHIP_IDS or len(ships) != 5:
                raise ChronicleError(f"t{tick} lacks the five-ship referee roster")
            for event in witness.get("service", []):
                if not isinstance(event, dict) or _integer(event.get("id"), "service ID") != cursor + 1:
                    raise ChronicleError(f"service event gap or replay after S{cursor}")
                cursor += 1
                if not 0 <= _integer(event.get("tick"), "service tick") <= tick:
                    raise ChronicleError(f"S{cursor} has a future tick")
                service = dict(event, source_line=line_number)
                services[cursor] = service
            if _integer(witness.get("service_cursor"), "service cursor") != cursor:
                raise ChronicleError(f"J{line_number} service cursor disagrees with the ledger")
            snapshots = witness.get("orders")
            if not isinstance(snapshots, list):
                raise ChronicleError(f"J{line_number} lacks observer orders")
            current_order_keys = set()
            for order in snapshots:
                if not isinstance(order, dict):
                    raise ChronicleError(f"J{line_number} has a malformed order")
                side = _integer(order.get("side"), "order side")
                public_id = _integer(order.get("id"), "order ID")
                if side not in (1, 2) or public_id < 1 or order.get("target") not in SHIP_IDS:
                    raise ChronicleError(f"J{line_number} has an invalid order identity")
                key = side, public_id
                if key in current_order_keys:
                    raise ChronicleError(f"J{line_number} repeats order {key}")
                current_order_keys.add(key)
                recipient_role = order.get("recipient_role", "captain")
                if recipient_role not in ("captain", "commander"):
                    raise ChronicleError(f"order {key} has an invalid recipient role")
                identity = (order.get("target"), order.get("text"), order.get("sent_tick"),
                            order.get("issue_event_id"), recipient_role)
                if key in order_identity and order_identity[key] != identity:
                    raise ChronicleError(f"order {key} changed after issue")
                order_identity[key] = identity
                previous_status = order_status.get(key)
                allowed = {"pending radio": {"delivered", "unconfirmed"},
                           "pending courier dispatch": {"aboard courier"},
                           "aboard courier": {"delivered"},
                           "delivered": set(), "unconfirmed": set()}
                status = order.get("status")
                if status not in allowed or (previous_status is not None and status != previous_status
                                             and status not in allowed[previous_status]):
                    raise ChronicleError(f"order {key} has an impossible status transition")
                order_status[key] = status
                orders[side, public_id, tick] = dict(order, source_line=line_number)
            if not previous_order_keys.issubset(current_order_keys):
                raise ChronicleError(f"J{line_number} dropped an earlier observer order")
            previous_order_keys = current_order_keys
            ticks[tick] = {"source_line": line_number, "truth": truth, "orders": snapshots,
                           "decisions": witness.get("decisions", [])}
        elif kind == "visible_report":
            report = record.get("report")
            if not isinstance(report, dict):
                raise ChronicleError(f"J{line_number} has no report")
            visible_reports.append((line_number, record.get("tick"), report))
        elif kind == "end":
            if outcome is not None or not ticks:
                raise ChronicleError("terminal event is missing its referee sequence")
            if _integer(record.get("tick"), "end tick") != max(ticks):
                raise ChronicleError("terminal event disagrees with the last tick")
            outcome = record.get("outcome") or "unfinished"
            end_line = line_number
    if session_count != 1 or not ticks or outcome is None:
        raise ChronicleError("complete session, referee ticks and terminal event are required")
    last_truth = ticks[max(ticks)]["truth"]
    if outcome == "union" and (last_truth.get("active") != 1 or last_truth.get("assembly", 0) < 8):
        raise ChronicleError("Union outcome disagrees with monitor activation")
    if outcome == "league" and (max(ticks) != 32 or last_truth.get("active") != 0):
        raise ChronicleError("League outcome disagrees with the deadline")
    if outcome not in ("union", "league", "unfinished"):
        raise ChronicleError("unknown terminal outcome")
    for event_id, service in services.items():
        _check_service(event_id, service, services)
        if service["kind"] == "report_received":
            observed_truth = ticks.get(service["observed_tick"])
            subject = None if observed_truth is None else next(
                (ship for ship in observed_truth["truth"]["ships"] if ship["id"] == service["target"]), None)
            if subject is None or subject["system"] != service.get("reported_system") or subject["zone"] != service.get("reported_zone"):
                raise ChronicleError(f"S{event_id} report position disagrees with referee truth at observation")
    for key, order in orders.items():
        _check_order(key, order, services)
    union_headquarters = next((headquarters.get("id") for headquarters in last_truth.get("headquarters", [])
                               if headquarters.get("side") == 1), None)
    if not union_headquarters:
        raise ChronicleError("referee truth lacks Union headquarters")
    displayed_ids = set()
    matched_receipts = set()
    for line_number, display_tick, report in visible_reports:
        observed = _integer(report.get("observed_tick"), "report observation")
        sent = _integer(report.get("dispatched_tick"), "report dispatch")
        received = _integer(report.get("received_tick"), "report receipt")
        if not 0 <= observed <= sent <= received <= _integer(display_tick, "display tick"):
            raise ChronicleError(f"J{line_number} displays a report before receipt")
        public_id = _integer(report.get("id"), "visible report ID")
        if public_id < 1 or public_id in displayed_ids:
            raise ChronicleError(f"J{line_number} repeats or invalidates a visible report ID")
        displayed_ids.add(public_id)
        sender = report.get("from")
        sender_at_dispatch = ticks.get(sent)
        if sender not in SHIP_IDS or sender_at_dispatch is None or not any(
                ship["id"] == sender and ship.get("formation_id") == "union-squadron"
                for ship in sender_at_dispatch["truth"]["ships"]):
            raise ChronicleError(f"J{line_number} has no Union sender at dispatch")
        candidates = [event_id for event_id, service in services.items()
                      if event_id not in matched_receipts and service["kind"] == "report_received"
                      and service["officer_id"] == union_headquarters
                      and service["target"] == report.get("subject")
                      and service["text"] == report.get("text")
                      and service["observed_tick"] == observed
                      and service["sent_tick"] == sent
                      and service["received_tick"] == received
                      and service["reported_system"] == report.get("system")
                      and service["reported_zone"] == report.get("zone")]
        if not candidates:
            raise ChronicleError(f"J{line_number} visible report has no matching trusted receipt")
        matched_receipts.add(candidates[0])
    return Chronicle(hashlib.sha256(text.encode("utf-8")).hexdigest()[:16], lines,
                     ticks, services, orders, outcome, end_line)


def _check_service(event_id, event, services):
    tick = _integer(event.get("tick"), "service tick")
    observed = _integer(event.get("observed_tick"), "observation tick")
    sent = _integer(event.get("sent_tick"), "send tick")
    received = _integer(event.get("received_tick"), "receipt tick")
    parent_id = _integer(event.get("parent_id"), "parent ID")
    if not 0 <= observed <= tick or not 0 <= parent_id < event_id:
        raise ChronicleError(f"S{event_id} has an invalid observation or parent")
    parent = services.get(parent_id) if parent_id else None
    kind = event.get("kind")
    if kind == "decision" and (parent is None or parent["kind"] not in ("mission", "received_order") or parent["ship"] != event["ship"]):
        raise ChronicleError(f"S{event_id} decision lacks its ship's delivered mission")
    if kind == "fire" and (parent is None or parent["kind"] != "decision" or parent["ship"] != event["ship"] or parent["tick"] != tick or event.get("target") not in SHIP_IDS):
        raise ChronicleError(f"S{event_id} shot lacks its captain decision or target")
    if kind == "damage" and parent is not None and (parent["kind"] != "fire" or parent["target"] != event["ship"] or parent["tick"] != tick):
        raise ChronicleError(f"S{event_id} damage link disagrees with the shot")
    if kind == "assembly_setback" and parent is not None and (parent["kind"] != "damage" or parent["ship"] != "union-carrier" or parent["tick"] != tick):
        raise ChronicleError(f"S{event_id} assembly link disagrees with carrier damage")
    if kind == "received_order" and (parent is None or parent["kind"] != "order_issued" or parent["target"] != event["ship"]):
        raise ChronicleError(f"S{event_id} order receipt lacks its issue event")
    if kind == "received_command_order" and (parent is None or parent["kind"] != "order_issued"
                                              or event["ship"] is not None or event["target"] != event["officer_id"]):
        raise ChronicleError(f"S{event_id} command receipt lacks its issue event")
    if kind.endswith("_issued") and sent != tick:
        raise ChronicleError(f"S{event_id} issue time disagrees with its tick")
    if kind.startswith("received_") and (sent < 0 or received != tick or sent > received):
        raise ChronicleError(f"S{event_id} message timing is impossible")
    if kind == "report_received" and not 0 <= observed <= sent <= received == tick:
        raise ChronicleError(f"S{event_id} report timing is impossible")
    if kind != "report_received" and kind.startswith("received_") and observed != tick:
        raise ChronicleError(f"S{event_id} receipt observation time is inconsistent")


def _check_order(key, order, services):
    side, public_id, tick = key
    issue_id = _integer(order.get("issue_event_id"), "order issue event")
    delivery_id = _integer(order.get("delivery_event_id"), "order delivery event")
    sent_tick = _integer(order.get("sent_tick"), "order send tick")
    if not 0 <= sent_tick <= tick or issue_id not in services:
        raise ChronicleError(f"order {side}.{public_id} has no valid issue event")
    issue = services[issue_id]
    if issue["kind"] != "order_issued" or issue["target"] != order["target"] or issue["tick"] != sent_tick:
        raise ChronicleError(f"order {side}.{public_id} disagrees with its issue event")
    if delivery_id:
        delivered = services.get(delivery_id)
        recipient_role = order.get("recipient_role", "captain")
        expected_kind = "received_command_order" if recipient_role == "commander" else "received_order"
        valid_recipient = (delivered is not None and
                           (delivered["ship"] is None and delivered["target"] == delivered["officer_id"]
                            if recipient_role == "commander" else delivered["ship"] == order["target"]))
        if (delivered is None or delivered["kind"] != expected_kind or delivered["parent_id"] != issue_id
                or not valid_recipient or delivered["tick"] != order.get("actual_delivery_tick")):
            raise ChronicleError(f"order {side}.{public_id} has an invalid delivery link")
        if delivered["tick"] > tick:
            raise ChronicleError(f"order {side}.{public_id} claims future delivery")
    elif "actual_delivery_tick" in order or order.get("status") == "delivered":
        raise ChronicleError(f"order {side}.{public_id} claims delivery without receipt")


def tick_digests(chronicle):
    by_tick = defaultdict(list)
    for service in chronicle.services.values():
        by_tick[service["tick"]].append(service)
    previous_orders = {}
    previous_decisions = {}
    previous_assembly = None
    result = []
    for tick, snapshot in chronicle.ticks.items():
        truth = snapshot["truth"]
        facts = []
        if tick == 0:
            roster = ", ".join(f"{ship['name']} ({ship['id']})" for ship in truth["ships"])
            facts.append({"ref": "T0", "source_line": snapshot["source_line"], "text": "Initial roster: " + roster})
        assembly = truth["assembly"]
        if previous_assembly is not None and assembly != previous_assembly:
            facts.append({"ref": f"T{tick}", "source_line": snapshot["source_line"],
                          "text": f"Monitor assembly {previous_assembly} to {assembly}"})
        previous_assembly = assembly
        for event in by_tick[tick]:
            kind = event["kind"]
            if kind == "decision":
                action = event["text"].split(" — ", 1)[0]
                if previous_decisions.get(event["ship"]) == (action, event["parent_id"]):
                    continue
                previous_decisions[event["ship"]] = action, event["parent_id"]
                if event["parent_id"] in chronicle.services and chronicle.services[event["parent_id"]]["kind"] == "mission" and "engage" not in action:
                    continue
            elif kind not in MATERIAL_KINDS:
                continue
            detail = event["text"]
            if kind == "report_received":
                detail = (f"{event['target']} report observed t{event['observed_tick']}, "
                          f"sent t{event['sent_tick']}, received t{event['received_tick']}: {detail}")
            elif kind == "fire":
                detail = f"{event['ship']} fired at {event['target']} ({detail})"
            else:
                detail = f"{event['ship'] or 'HQ'} {kind}: {detail}"
            facts.append({"ref": f"S{event['id']}", "source_line": event["source_line"], "text": detail})
        for order in snapshot["orders"]:
            key = order["side"], order["id"]
            if previous_orders.get(key) != order["status"]:
                previous_orders[key] = order["status"]
                facts.append({"ref": f"O{key[0]}.{key[1]}@t{tick}", "source_line": snapshot["source_line"],
                              "text": f"order {key[0]}.{key[1]} to {order['target']} status {order['status']}"})
        if tick == chronicle.last_tick:
            facts.append({"ref": f"T{tick}", "source_line": snapshot["source_line"],
                          "text": f"Terminal result {chronicle.outcome}; assembly {assembly}/8"})
        result.append({"tick": tick, "source_line": snapshot["source_line"], "facts": facts,
                       "kinds": sorted({event["kind"] for event in by_tick[tick] if event["kind"] in MATERIAL_KINDS})})
    return result


def quiet_spans(digests):
    spans = []
    start = None
    for digest in digests:
        tick = digest["tick"]
        if not digest["facts"]:
            if start is None:
                start = tick
        elif start is not None:
            spans.append((start, tick - 1))
            start = None
    if start is not None:
        spans.append((start, digests[-1]["tick"]))
    return spans


def _episode_parts(chronicle, chapter, char_limit):
    """Split even a single busy tick by fact while retaining parent chains."""
    def build(items):
        compact = []
        quiet_start = None
        for item in items:
            if not item["facts"]:
                if quiet_start is None:
                    quiet_start = item["tick"]
                continue
            if quiet_start is not None:
                compact.append(f"t{quiet_start}-t{item['tick'] - 1}: no material event recorded")
                quiet_start = None
            compact.append(f"t{item['tick']} (J{item['source_line']}): " + "; ".join(
                f"{fact['ref']} {fact['text']}" for fact in item["facts"]))
        if quiet_start is not None:
            compact.append(f"t{quiet_start}-t{items[-1]['tick']}: no material event recorded")
        source_ids = {int(fact["ref"][1:]) for item in items for fact in item["facts"]
                      if re.fullmatch(r"S\d+", fact["ref"])}
        needed = set(source_ids)
        pending = list(source_ids)
        while pending:
            event_id = pending.pop()
            parent = chronicle.services[event_id]["parent_id"]
            if parent and parent not in needed:
                needed.add(parent)
                pending.append(parent)
        source_events = [chronicle.services[event_id] for event_id in sorted(needed)]
        return {"first_tick": items[0]["tick"], "last_tick": items[-1]["tick"],
                "digest": compact, "event_ids": sorted(needed), "source_events": source_events,
                "needs_review": bool(source_ids) or items[-1]["tick"] == chronicle.last_tick,
                "trigger_kinds": sorted({kind for item in items for kind in item["kinds"]})}

    part = build(chapter)
    if len(json.dumps(part, ensure_ascii=False)) <= char_limit:
        return [part]
    if len(chapter) > 1:
        middle = len(chapter) // 2
        return (_episode_parts(chronicle, chapter[:middle], char_limit) +
                _episode_parts(chronicle, chapter[middle:], char_limit))
    facts = chapter[0]["facts"]
    if len(facts) < 2:
        raise ChronicleError(f"one source fact exceeds the {char_limit}-character episode budget")
    middle = len(facts) // 2
    item = chapter[0]
    left = dict(item, facts=facts[:middle])
    right = dict(item, facts=facts[middle:])
    return (_episode_parts(chronicle, [left], char_limit) +
            _episode_parts(chronicle, [right], char_limit))


def episodes(chronicle, digests, char_limit=12000):
    result = []
    start = 0
    for tick, digest in enumerate(digests):
        length = tick - start + 1
        peak = bool(PEAK_KINDS.intersection(digest["kinds"]))
        if length < 8 and not (peak and length >= 3) and tick != chronicle.last_tick:
            continue
        for part in _episode_parts(chronicle, digests[start:tick + 1], char_limit - 100):
            part["id"] = f"P{len(result) + 1}"
            result.append(part)
        start = tick + 1
    return result


def prepare_packet(chronicle):
    if chronicle.outcome == "unfinished":
        raise ChronicleError("terminal historian packet requires a completed campaign")
    digests = tick_digests(chronicle)
    return {"version": "SC-HIST-1", "source_checksum": chronicle.checksum,
            "outcome": chronicle.outcome, "last_tick": chronicle.last_tick,
            "quiet_spans": quiet_spans(digests), "episodes": episodes(chronicle, digests),
            "uncertain_links": [event["id"] for event in chronicle.services.values()
                                if event["kind"] in ("damage", "assembly_setback") and event["parent_id"] == 0],
            "review_contract": (
                "Review each episode against its cited service events and the JSONL witness when unclear. "
                "Return one episode response per needs_review packet with a bounded summary, exact [tN] "
                "citations and structured claims. Trace consequential order deliveries, shots, damage, "
                "report timing and outcome. Put unsupported interpretations in uncertainties. "
                "Write episode summaries and the final account in the voice of a later military "
                "historian. Describe events directly; use received orders and reports to establish "
                "what each headquarters knew and when. Do not mention the referee in narrative prose. "
                "The full event record and side-visible logs are two views of the same campaign, "
                "not independent corroboration. Keep technical source discussion in uncertainties."
            ),
            "response_contract": (
                "JSON object: source_checksum; episodes array containing each needs_review ID once, "
                "each with summary (<=1200 characters, exact [tN] citations) and nonempty claims; "
                "final object with title, outcome, 300-3500 character account citing at least two exact "
                "[tN] values, >=3 claims and uncertainties array. Claim types: event requires event_id, "
                "kind and tick (optionally ship, target, parent_id); state requires tick and a ship or "
                "assembly/active plus at least one exact state value; order_status requires side, "
                "order_id, tick and status; report_timing requires event_id, target, observed_tick, "
                "sent_tick, received_tick, reported_system and reported_zone; outcome requires tick "
                "and value. Final claims must include outcome, fire if combat occurred, and report_timing "
                "if reports arrived. Use source_event IDs from the packet and inspect the JSONL for "
                "facts outside an episode excerpt."
            )}


def _check_tick_citations(value, first, last, label):
    if not isinstance(value, str) or not value.strip():
        raise ChronicleError(f"{label} is empty")
    references = TICK_CITATION.findall(value)
    if not references or any(not reference.isdigit() or not first <= int(reference) <= last for reference in references):
        raise ChronicleError(f"{label} needs exact in-period [tN] citations")


def _check_historical_voice(value, label):
    if re.search(r"\breferee\b", value, re.IGNORECASE):
        raise ChronicleError(f"{label} refers to the referee in narrative prose")


def _check_claim(claim, chronicle, first, last):
    if not isinstance(claim, dict):
        raise ChronicleError("historian claim is not an object")
    kind = claim.get("type")
    if kind in ("event", "report_timing"):
        event_id = _integer(claim.get("event_id"), "claim event ID")
        event = chronicle.services.get(event_id)
        if event is None or not first <= event["tick"] <= last:
            raise ChronicleError(f"claim cites absent or out-of-period S{event_id}")
        if kind == "report_timing" and event["kind"] != "report_received":
            raise ChronicleError("report claim does not cite a received report")
        if kind == "event" and ("kind" not in claim or "tick" not in claim):
            raise ChronicleError("event claim must state its kind and tick")
        if kind == "report_timing" and any(field not in claim for field in
                                           ("target", "observed_tick", "sent_tick", "received_tick",
                                            "reported_system", "reported_zone")):
            raise ChronicleError("report claim must state its target, position and three times")
        fields = ("kind", "ship", "target", "tick", "parent_id") if kind == "event" else (
            "target", "observed_tick", "sent_tick", "received_tick", "reported_system", "reported_zone")
        for field in fields:
            if field in claim and claim[field] != event.get(field):
                raise ChronicleError(f"S{event_id} disagrees with claimed {field}")
        return f"S{event_id} (J{event['source_line']})"
    if kind == "state":
        tick = _integer(claim.get("tick"), "state tick")
        if not first <= tick <= last:
            raise ChronicleError("state claim cites a future or absent tick")
        truth = chronicle.ticks[tick]["truth"]
        ship_id = claim.get("ship")
        state = truth if ship_id is None else next((ship for ship in truth["ships"] if ship["id"] == ship_id), None)
        if state is None:
            raise ChronicleError("state claim cites an unknown ship")
        for field in ("assembly", "active", "system", "zone", "jump_left", "fuel", "ammo", "damage"):
            if field in claim and state.get(field) != claim[field]:
                raise ChronicleError(f"T{tick} disagrees with claimed {field}")
        if not any(field in claim for field in
                   ("assembly", "active", "system", "zone", "jump_left", "fuel", "ammo", "damage")):
            raise ChronicleError("state claim has no state value")
        return f"T{tick} (J{chronicle.ticks[tick]['source_line']})"
    if kind == "order_status":
        tick = _integer(claim.get("tick"), "order status tick")
        side = _integer(claim.get("side"), "order side")
        order_id = _integer(claim.get("order_id"), "order ID")
        if not first <= tick <= last or (side, order_id, tick) not in chronicle.orders:
            raise ChronicleError("order claim cites an absent snapshot")
        order = chronicle.orders[side, order_id, tick]
        if "status" not in claim:
            raise ChronicleError("order claim must state its status")
        for field in ("status", "actual_delivery_tick", "target"):
            if field in claim and order.get(field) != claim[field]:
                raise ChronicleError(f"order {side}.{order_id} disagrees with claimed {field}")
        return f"O{side}.{order_id}@t{tick} (J{order['source_line']})"
    if kind == "outcome":
        tick = _integer(claim.get("tick"), "outcome tick")
        if tick != chronicle.last_tick or not first <= tick <= last or claim.get("value") != chronicle.outcome:
            raise ChronicleError("outcome claim disagrees with the referee")
        return f"End t{tick} (J{chronicle.end_line})"
    raise ChronicleError(f"unsupported historian claim type: {kind}")


def audit_response(chronicle, response):
    packet = prepare_packet(chronicle)
    if not isinstance(response, dict) or response.get("source_checksum") != chronicle.checksum:
        raise ChronicleError("historian response is for a different source")
    wanted = {episode["id"]: episode for episode in packet["episodes"] if episode["needs_review"]}
    answers = response.get("episodes")
    if not isinstance(answers, list) or {answer.get("id") for answer in answers if isinstance(answer, dict)} != set(wanted) or len(answers) != len(wanted):
        raise ChronicleError("historian did not review every material episode exactly once")
    checked = {}
    for answer in answers:
        episode = wanted[answer["id"]]
        summary = answer.get("summary")
        if not isinstance(summary, str) or len(summary) > 1200:
            raise ChronicleError(f"{answer['id']} summary exceeds its budget")
        _check_tick_citations(summary, episode["first_tick"], episode["last_tick"], answer["id"])
        _check_historical_voice(summary, answer["id"])
        claims = answer.get("claims")
        if not isinstance(claims, list) or not claims:
            raise ChronicleError(f"{answer['id']} has no checked claims")
        checked[answer["id"]] = [_check_claim(claim, chronicle, episode["first_tick"], episode["last_tick"])
                                     for claim in claims]
    final = response.get("final")
    if not isinstance(final, dict) or final.get("outcome") != chronicle.outcome or not isinstance(final.get("title"), str) or not final["title"].strip():
        raise ChronicleError("final historian result disagrees with the campaign")
    _check_historical_voice(final["title"], "final title")
    account = final.get("account")
    if not isinstance(account, str) or len(account.strip()) < 300 or len(account) > 3500:
        raise ChronicleError("final account is missing or exceeds its budget")
    _check_tick_citations(account, 0, chronicle.last_tick, "final account")
    _check_historical_voice(account, "final account")
    if len(set(map(int, TICK_CITATION.findall(account)))) < 2:
        raise ChronicleError("final account cites fewer than two ticks")
    final_claims = final.get("claims")
    if not isinstance(final_claims, list) or len(final_claims) < 3:
        raise ChronicleError("final account needs at least three checked claims")
    final_refs = [_check_claim(claim, chronicle, 0, chronicle.last_tick) for claim in final_claims]
    if not any(claim.get("type") == "outcome" for claim in final_claims):
        raise ChronicleError("final account lacks a checked outcome claim")
    if any(event["kind"] == "fire" for event in chronicle.services.values()) and not any(
            claim.get("type") == "event" and claim.get("kind") == "fire" for claim in final_claims):
        raise ChronicleError("final account omits a checked combat claim")
    if any(event["kind"] == "report_received" for event in chronicle.services.values()) and not any(
            claim.get("type") == "report_timing" for claim in final_claims):
        raise ChronicleError("final account omits checked report timing")
    uncertainties = final.get("uncertainties")
    if not isinstance(uncertainties, list) or any(not isinstance(item, str) for item in uncertainties):
        raise ChronicleError("source-critical uncertainties must be a list of strings")
    return {"packet": packet, "episodes": answers, "episode_refs": checked,
            "final": final, "final_refs": final_refs}


def render_report(chronicle, audited, source):
    lines = [f"# {audited['final']['title']}", "",
             f"Source: `{source}`. Evidence SHA-256 prefix: `{chronicle.checksum}`.",
             f"Terminal result: **{chronicle.outcome}** at tick {chronicle.last_tick}.", "",
             "## Source-linked campaign register", ""]
    answers = {answer["id"]: answer for answer in audited["episodes"]}
    for episode in audited["packet"]["episodes"]:
        lines.append(f"### {episode['id']}: ticks {episode['first_tick']}–{episode['last_tick']}")
        lines.append("")
        lines.extend(f"- {entry}" for entry in episode["digest"])
        if episode["id"] in answers:
            lines.extend(["", f"Historian: {answers[episode['id']]['summary']}"])
        lines.append("")
    lines.extend(["## Military history", "", audited["final"]["account"], "",
                  "## Source-critical uncertainties", ""])
    lines.extend(f"- {item}" for item in audited["final"]["uncertainties"])
    if not audited["final"]["uncertainties"]:
        lines.append("- No additional uncertainty was recorded by the historian.")
    lines.extend(["", "## Machine-checked claim references", ""])
    lines.extend(f"- {reference}" for reference in audited["final_refs"])
    lines.extend(["", "The checks verify source identity, event links, timing and structured claims. "
                  "The source transcript remains the authority for prose interpretation.", ""])
    return "\n".join(lines)


def source_record(chronicle, reference):
    """Return one cited source without exposing the rest of a long witness."""
    service = re.fullmatch(r"S(\d+)", reference)
    if service:
        event_id = int(service.group(1))
        if event_id in chronicle.services:
            return {"ref": reference, "event": chronicle.services[event_id]}
    tick = re.fullmatch(r"T(\d+)", reference)
    if tick:
        number = int(tick.group(1))
        if number in chronicle.ticks:
            snapshot = chronicle.ticks[number]
            return {"ref": reference, "source_line": snapshot["source_line"],
                    "truth": snapshot["truth"]}
    order = re.fullmatch(r"O([12])\.(\d+)@t(\d+)", reference)
    if order:
        key = tuple(map(int, order.groups()))
        if key in chronicle.orders:
            return {"ref": reference, "order": chronicle.orders[key]}
    raise ChronicleError(f"unknown source reference {reference}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    subparsers = parser.add_subparsers(dest="command", required=True)
    prepare = subparsers.add_parser("prepare", help="make bounded historian episode packets")
    prepare.add_argument("--events", required=True, type=Path)
    prepare.add_argument("--output", required=True, type=Path)
    audit = subparsers.add_parser("audit", help="validate a historian response and render its report")
    audit.add_argument("--events", required=True, type=Path)
    audit.add_argument("--response", required=True, type=Path)
    audit.add_argument("--output", required=True, type=Path)
    show = subparsers.add_parser("show", help="inspect exact service, tick or order sources")
    show.add_argument("--events", required=True, type=Path)
    show.add_argument("--ref", required=True, action="append")
    args = parser.parse_args()
    chronicle = load_chronicle(args.events.read_text(encoding="utf-8"))
    if args.command == "prepare":
        args.output.write_text(json.dumps(prepare_packet(chronicle), ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        print(args.output)
    elif args.command == "audit":
        response = json.loads(args.response.read_text(encoding="utf-8"))
        result = audit_response(chronicle, response)
        args.output.write_text(render_report(chronicle, result, args.events), encoding="utf-8")
        print(args.output)
    else:
        for reference in args.ref:
            print(json.dumps(source_record(chronicle, reference), ensure_ascii=False, indent=2))


if __name__ == "__main__":
    try:
        main()
    except (ChronicleError, OSError, json.JSONDecodeError) as error:
        raise SystemExit(f"historian audit failed: {error}") from error
