"""Source integrity and claim audit for the structured campaign historian."""

import json
from contextlib import redirect_stdout
from io import StringIO
import unittest

from campaign_chronicle import ChronicleError, audit_response, load_chronicle, prepare_packet, source_record
import playtest_llm


def service(event_id, tick, kind, ship=None, parent_id=0, target="", observed_tick=None,
            sent_tick=-1, received_tick=-1, reported_system=0, reported_zone=0,
            officer_id="officer-001"):
    return {"id": event_id, "tick": tick, "ship": ship, "officer_id": officer_id,
            "kind": kind, "text": kind, "parent_id": parent_id, "target": target,
            "observed_tick": tick if observed_tick is None else observed_tick,
            "sent_tick": sent_tick, "received_tick": received_tick,
            "reported_system": reported_system, "reported_zone": reported_zone}


def truth(tick, assembly, active):
    return {"tick": tick, "assembly": assembly, "active": active,
            "headquarters": [{"side": 1, "id": "headquarters-union"},
                             {"side": 2, "id": "headquarters-league"}],
            "formations": [{"id": "union-squadron", "commander": {"id": "officer-001"}}], "ships": [
        {"id": ship_id, "name": ship_id, "system": 2 if tick else 1, "zone": 1,
         "formation_id": "union-squadron" if ship_id.startswith("union-") else "league-squadron",
         "jump_left": 0, "fuel": 1, "ammo": 0, "damage": 1 if tick and ship_id == "union-carrier" else 0}
        for ship_id in ("union-carrier", "union-escort", "union-scout", "league-raider", "league-scout")
    ]}


def sample_records():
    initial = [service(1, 0, "mission", "union-carrier"),
               service(2, 0, "mission", "league-raider")]
    later = [service(3, 0, "order_issued", target="union-carrier", observed_tick=0, sent_tick=0),
             service(4, 1, "received_order", "union-carrier", 3, "union-carrier", sent_tick=0, received_tick=1),
             service(5, 1, "decision", "league-raider", 2),
             service(6, 1, "fire", "league-raider", 5, "union-carrier"),
             service(7, 1, "damage", "union-carrier", 6),
             service(8, 1, "report_received", target="union-carrier", observed_tick=0,
                     sent_tick=0, received_tick=1, reported_system=1, reported_zone=1,
                     officer_id="headquarters-union")]
    order = {"side": 1, "id": 1, "target": "union-carrier", "target_name": "UCS Resolute",
             "text": "Hold", "sent_tick": 0, "issue_event_id": 3, "delivery_event_id": 4,
             "actual_delivery_tick": 1, "status": "delivered", "delivered_tick": 1}
    return [{"event": "session", "model": "fixture"},
            {"event": "referee_tick", "witness": {"truth": truth(0, 0, 0),
                                                  "service": initial, "service_cursor": 2,
                                                  "orders": [], "decisions": []}},
            {"event": "referee_tick", "witness": {"truth": truth(1, 8, 1),
                                                  "service": later, "service_cursor": 8,
                                                  "orders": [order], "decisions": []}},
            {"event": "visible_report", "tick": 1,
             "report": {"id": 1, "from": "union-carrier", "subject": "union-carrier",
                        "text": "report_received", "system": 1, "zone": 1,
                        "observed_tick": 0, "dispatched_tick": 0, "received_tick": 1}},
            {"event": "end", "tick": 1, "outcome": "union"}]


def encoded(records):
    return "\n".join(json.dumps(record) for record in records) + "\n"


class ChronicleTests(unittest.TestCase):
    def test_readable_playtest_writes_a_matching_structured_sidecar(self):
        sidecar = StringIO()
        visible = StringIO()
        previous_sink = playtest_llm.EVENT_SINK
        previous_jsonl = playtest_llm.JSONL_OUTPUT
        try:
            playtest_llm.EVENT_SINK = sidecar
            playtest_llm.JSONL_OUTPUT = False
            with redirect_stdout(visible):
                playtest_llm.emit("session", model="fixture", objective="test", final_tick=1)
        finally:
            playtest_llm.EVENT_SINK = previous_sink
            playtest_llm.JSONL_OUTPUT = previous_jsonl
        self.assertIn("witnessed playtest", visible.getvalue())
        self.assertEqual(json.loads(sidecar.getvalue())["model"], "fixture")

    def test_causal_chain_and_audited_claims(self):
        chronicle = load_chronicle(encoded(sample_records()))
        packet = prepare_packet(chronicle)
        self.assertEqual((packet["outcome"], packet["last_tick"]), ("union", 1))
        self.assertEqual([episode["id"] for episode in packet["episodes"]], ["P1"])
        self.assertEqual(chronicle.services[7]["parent_id"], 6)
        self.assertEqual(chronicle.orders[1, 1, 1]["delivery_event_id"], 4)
        self.assertEqual(source_record(chronicle, "S6")["event"]["target"], "union-carrier")
        self.assertEqual(source_record(chronicle, "T1")["truth"]["assembly"], 8)
        self.assertEqual(source_record(chronicle, "O1.1@t1")["order"]["status"], "delivered")
        account = ("The Union carrier reached Kestrel, and the monitor was active at the close "
                   "of the campaign [t1]. The League raider's recorded shot identified the carrier as its target; "
                   "the ensuing damage record links to that shot [t1]. The headquarters report had been observed "
                   "and sent at the initial tick, with receipt recorded one tick later [t0] [t1]. The source "
                   "therefore supports an account of delivery and damage without making the report simultaneous "
                   "with its observation.")
        response = {"source_checksum": chronicle.checksum,
                    "episodes": [{"id": "P1", "summary": "The order arrived and a shot followed [t1].",
                                  "claims": [{"type": "event", "event_id": 6, "kind": "fire", "tick": 1,
                                              "ship": "league-raider", "target": "union-carrier"}]}],
                    "final": {"title": "A bounded study", "outcome": "union", "account": account,
                              "claims": [{"type": "event", "event_id": 6, "kind": "fire", "tick": 1,
                                          "target": "union-carrier"},
                                         {"type": "report_timing", "event_id": 8, "target": "union-carrier",
                                          "observed_tick": 0, "sent_tick": 0, "received_tick": 1,
                                          "reported_system": 1, "reported_zone": 1},
                                         {"type": "order_status", "side": 1, "order_id": 1,
                                          "tick": 1, "status": "delivered"},
                                         {"type": "outcome", "tick": 1, "value": "union"}],
                              "uncertainties": []}}
        audited = audit_response(chronicle, response)
        self.assertEqual(len(audited["final_refs"]), 4)
        response["episodes"][0]["summary"] = "The referee recorded an order and a shot [t1]."
        with self.assertRaisesRegex(ChronicleError, "referee in narrative prose"):
            audit_response(chronicle, response)
        response["episodes"][0]["summary"] = "The order arrived and a shot followed [t1]."
        response["final"]["account"] = account.replace("the monitor was active", "the referee found the monitor active")
        with self.assertRaisesRegex(ChronicleError, "referee in narrative prose"):
            audit_response(chronicle, response)
        response["final"]["account"] = account
        response["final"]["claims"][2]["status"] = "aboard courier"
        with self.assertRaisesRegex(ChronicleError, "disagrees with claimed status"):
            audit_response(chronicle, response)

    def test_rejects_gaps_false_links_and_impossible_report_time(self):
        changes = [
            (lambda rows: rows[2]["witness"]["service"][2].update(parent_id=1), "decision lacks"),
            (lambda rows: rows[2]["witness"]["service"][4].update(parent_id=2), "damage link"),
            (lambda rows: rows[2]["witness"]["service"][5].update(received_tick=0), "report timing"),
            (lambda rows: rows[2]["witness"]["service"][5].update(reported_zone=3), "report position"),
            (lambda rows: rows[2]["witness"]["orders"][0].update(delivery_event_id=0), "claims delivery"),
            (lambda rows: rows[2]["witness"]["service"].pop(1), "service event gap"),
            (lambda rows: rows[3]["report"].update(text="invented report"), "matching trusted receipt"),
            (lambda rows: rows[3]["report"].update(system=3), "matching trusted receipt"),
            (lambda rows: rows[3]["report"].update(**{"from": "league-raider"}), "Union sender"),
        ]
        for change, message in changes:
            with self.subTest(message=message):
                rows = sample_records()
                change(rows)
                with self.assertRaisesRegex(ChronicleError, message):
                    load_chronicle(encoded(rows))

    def test_mobile_command_delivery_is_not_a_captain_receipt(self):
        rows = sample_records()
        receipt = rows[2]["witness"]["service"][1]
        receipt.update(kind="received_command_order", ship=None, target="officer-001")
        rows[2]["witness"]["orders"][0]["recipient_role"] = "commander"
        self.assertEqual(load_chronicle(encoded(rows)).orders[1, 1, 1]["recipient_role"], "commander")
        receipt["ship"] = "union-carrier"
        with self.assertRaisesRegex(ChronicleError, "command receipt"):
            load_chronicle(encoded(rows))

    def test_busy_tick_packets_stay_bounded_and_cover_every_report(self):
        rows = sample_records()
        extra = [service(event_id, 1, "report_received", target="union-carrier",
                         observed_tick=0, sent_tick=0, received_tick=1,
                         reported_system=1, reported_zone=1)
                 for event_id in range(9, 109)]
        rows[2]["witness"]["service"].extend(extra)
        rows[2]["witness"]["service_cursor"] = 108
        packet = prepare_packet(load_chronicle(encoded(rows)))
        self.assertGreater(len(packet["episodes"]), 1)
        self.assertTrue(all(len(json.dumps(episode, ensure_ascii=False)) <= 12000
                            for episode in packet["episodes"]))
        covered = {event_id for episode in packet["episodes"] for event_id in episode["event_ids"]}
        self.assertTrue(set(range(9, 109)).issubset(covered))


if __name__ == "__main__":
    unittest.main()
