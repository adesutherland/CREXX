"""Permanent source, role-boundary and historian barrier checks for Three Claims."""

import copy
from dataclasses import replace
import json
import unittest

from frontier_chronicle import (
    ChronicleError, EPISODE_CHARS, FINAL_PACKET_CHARS, IncrementalHistorian,
    audit_response, load_chronicle, prepare_packet, render_report, source_record,
    synthesis_packet,
)


def encoded(records):
    return "\n".join(json.dumps(record, ensure_ascii=False) for record in records) + "\n"


def truth(tick):
    delivered = [2 if tick >= 50 else 0, 1 if tick >= 75 else 0]
    work = [tick, tick // 2]
    scores = [5 * delivered[index] + work[index] + 12 for index in range(2)]
    return {"scenario": "three-claims", "tick": tick, "horizon": 100,
            "outcome": "union" if tick == 100 else "unfinished", "scores": scores,
            "delivered": delivered, "work": work,
            "ships": [{"id": ship, "side": 1 if ship <= 6 else 2, "damage": 0,
                       "system": 2 if ship == 1 and tick >= 10 else 1 if ship <= 6 else 5,
                       "zone": 1, "fuel": 5, "ammo": 3} for ship in range(1, 13)],
            "sites": [{"id": 2, "yield": 3, "stock": tick}],
            "squadrons": [{"id": 1, "side": 1}, {"id": 2, "side": 2}]}


def role_records(tick, side, number):
    report = {"event": "report", "id": number, "side": side, "tick": tick,
              "recipient": "hq", "sender": f"commodore-{side}", "subject": 2,
              "observed_tick": 0, "dispatched_tick": tick - 1, "received_tick": tick,
              "text": "Kestrel may be unopposed; this is an old observation.",
              "facts": {"system": 2, "contact": "none observed"}}
    projected = {key: report[key] for key in
                 ("id", "sender", "subject", "observed_tick", "dispatched_tick", "received_tick", "text", "facts")}
    view = {"event": "role_view", "id": number, "tick": tick, "side": side,
            "role": "hq", "officer": f"admiral-{side}", "assignment": f"HQ-{side}",
            "orders": ["Survey Kestrel"], "report_refs": [number],
            "assessment": {"confidence": "low", "as_of": tick, "possibilities": [2, 3]},
            "projection": {"reports": [projected], "board": "Last observed, not current positions."}}
    diary = {"event": "diary", "id": number, "tick": tick, "side": side,
             "role": "hq", "officer": f"admiral-{side}", "assignment": f"HQ-{side}",
             "view_ref": number, "report_refs": [number], "orders": view["orders"],
             "assessment": view["assessment"], "assumptions": [], "alternatives": [],
             "action": "Keep the survey squadron at Kestrel.",
             "reason": "The dated report permits a cautious survey; fresh enemy positions are unknown."}
    return [report, view, diary]


def sample_records(last_tick=100):
    records = [{"event": "session", "schema": "SC-FRONTIER-1",
                "scenario": "three-claims", "limit_tick": 100}]
    for tick in range(last_tick + 1):
        if tick in (1, 2):
            records.extend(role_records(tick, tick, tick))
        events = []
        if tick == 10:
            events = [{"id": 1, "tick": 10, "kind": "arrival", "side": 1, "ship": 1,
                       "parent_id": 0, "text": "The flagship reached Kestrel.",
                       "observed_tick": -1, "sent_tick": -1, "received_tick": -1}]
        records.append({"event": "closed_tick", "tick": tick, "truth": truth(tick), "events": events})
    records.append({"event": "end", "tick": last_tick, "complete": last_tick == 100,
                    "outcome": "union" if last_tick == 100 else "unfinished", "scores": truth(last_tick)["scores"]})
    return records


def claim_for_tick(tick):
    return {"type": "actual", "ref": f"T{tick}", "path": "/truth/tick", "value": tick}


def review_response(chronicle):
    packet = prepare_packet(chronicle)
    result = {"source_checksum": chronicle.checksum}
    for key in ("episodes", "chapters"):
        result[key] = [{"id": item["id"], "summary": f"The source period closes at tick {item['last_tick']} [T{item['last_tick']}].",
                        "claims": [claim_for_tick(item["last_tick"])], "uncertainties": []}
                       for item in packet[key]]
    return result


def final_response(chronicle):
    last = chronicle.last_tick
    claims = [{"type": "actual", "ref": f"T{last}", "path": "/truth/scores", "value": truth(last)["scores"]},
              {"type": "outcome", "ref": "END", "tick": last, "value": chronicle.outcome,
               "scores": truth(last)["scores"]}]
    report_parts = []
    diary_parts = []
    for ref, report in chronicle.reports.items():
        claims.append({"type": "report", "ref": ref, **{key: report[key] for key in
                       ("observed_tick", "dispatched_tick", "received_tick")}})
        report_parts.append(f"The report dated at observation {report['observed_tick']} was dispatched at "
                            f"{report['dispatched_tick']} and received at {report['received_tick']} [{ref}].")
    for ref, diary in chronicle.diaries.items():
        claims.append({"type": "diary", "ref": ref, **{key: diary[key] for key in
                       ("tick", "side", "role", "action", "reason", "report_refs")}})
        diary_parts.append(f"Headquarters {diary['side']} retained its squadron for a cautious survey, "
                           f"expressly acknowledging that fresh enemy positions were unknown [{ref}].")
    account = (f"The {'season' if last == 100 else 'study'} closed at tick {last}, with scores "
               f"{truth(last)['scores'][0]} and {truth(last)['scores'][1]} [T{last}]. "
               f"Its result was {chronicle.outcome} [END]. " + " ".join(report_parts + diary_parts) +
               " These contemporary judgments were made from received information. They do not establish "
               "that the reported opportunity remained unopposed, and the later account preserves that uncertainty.")
    return {"source_checksum": chronicle.checksum,
            "final": {"title": "The two cautious headquarters", "outcome": chronicle.outcome,
                      "account": account, "claims": claims, "uncertainties": ["The reports do not prove absence of an enemy."]}}


class FrontierChronicleTests(unittest.TestCase):
    def test_full_season_has_bounded_complete_source_notes_and_two_stage_input(self):
        chronicle = load_chronicle(encoded(sample_records()))
        packet = prepare_packet(chronicle)
        self.assertEqual(packet["covered_ticks"], list(range(101)))
        self.assertEqual(packet["outcome"], "union")
        self.assertTrue(packet["complete"])
        self.assertEqual({note["tick"] for episode in packet["episodes"] for note in episode["notes"]}, set(range(101)))
        self.assertTrue(all(len(json.dumps(episode, ensure_ascii=False, sort_keys=True,
                                          separators=(",", ":"))) <= EPISODE_CHARS for episode in packet["episodes"]))
        stage_two = synthesis_packet(chronicle, review_response(chronicle))
        self.assertLessEqual(len(json.dumps(stage_two, ensure_ascii=False, sort_keys=True,
                                            separators=(",", ":"))), FINAL_PACKET_CHARS)
        self.assertNotIn("ships", stage_two)
        self.assertEqual(source_record(chronicle, "R1")["observed_tick"], 0)
        self.assertEqual(source_record(chronicle, "D1")["view_ref"], "V1")

    def test_history_keeps_actual_state_reports_and_contemporary_diary_separate(self):
        chronicle = load_chronicle(encoded(sample_records()))
        response = final_response(chronicle)
        audited = audit_response(chronicle, response, review_response(chronicle))
        rendered = render_report(chronicle, audited, "/tmp/frontier.jsonl")
        self.assertIn("Completed season at tick 100", rendered)
        self.assertIn("[R1]", rendered)
        self.assertIn("[D2]", rendered)
        self.assertIn("Union / hq: 1 diary entry omits assumptions and alternatives; examples [D1].", rendered)
        self.assertIn("League / hq: 1 diary entry omits assumptions and alternatives; examples [D2].", rendered)
        self.assertIn("No additional reasoning is inferred", rendered)
        self.assertIn("not independent corroboration", rendered)
        response["final"]["claims"][0].update(ref="R1", path="/facts/system", value=2)
        with self.assertRaisesRegex(ChronicleError, "belief/report"):
            audit_response(chronicle, response, review_response(chronicle))

    def test_many_diary_gaps_render_as_bounded_side_role_and_field_groups(self):
        chronicle = load_chronicle(encoded(sample_records(10)))
        audited = audit_response(chronicle, final_response(chronicle), review_response(chronicle))
        # Exercise presentation cost alone; source validation has separate fixtures.
        diaries = copy.deepcopy(chronicle.diaries)
        for index in range(1200):
            diary = copy.deepcopy(chronicle.diaries["D1" if index < 900 else "D2"])
            diary["role"] = "captain" if index % 3 == 0 else "hq"
            diary["assumptions"] = ["Limited contemporary evidence."] if index % 3 == 1 else []
            diary["alternatives"] = ["Await a fresh report."] if index % 3 == 2 else []
            diaries[f"D{1000 + index}"] = diary
        rendered = render_report(replace(chronicle, diaries=diaries), audited, "/tmp/frontier.jsonl")
        gaps = rendered.split("## Source-critical uncertainties", 1)[1].split("## Source audit", 1)[0]
        self.assertIn("Union / captain: 300 diary entries omit assumptions and alternatives", gaps)
        self.assertIn("League / captain: 100 diary entries omit assumptions and alternatives", gaps)
        self.assertIn("Union / hq: 300 diary entries omit assumptions; examples [D1002], [D1005], [D1008].", gaps)
        self.assertIn("Union / hq: 300 diary entries omit alternatives; examples [D1001], [D1004], [D1007].", gaps)
        self.assertIn("[D1000]", gaps)
        self.assertNotIn("[D2199]", gaps)
        self.assertIn("complete entries remain available through the observer journal", gaps)
        self.assertLess(len(gaps), 3000)
        self.assertLess(len(gaps.splitlines()), 18)

    def test_false_claims_and_hindsight_reasoning_fail(self):
        chronicle = load_chronicle(encoded(sample_records()))
        changes = [
            (lambda result: result["final"]["claims"][0].update(value=[999, 999]), "actual-state claim"),
            (lambda result: result["final"]["claims"][2].update(received_tick=0), "report chronology"),
            (lambda result: result["final"]["claims"][-1].update(reason="I knew the enemy's actual course."), "contemporary reason"),
            (lambda result: result["final"]["claims"][1].update(value="draw"), "outcome claim"),
            (lambda result: result["final"].update(account=result["final"]["account"] + " The referee knew more [T100]."), "referee language"),
            (lambda result: result["final"].update(account=result["final"]["account"] + " [T99]"), "exact citations"),
        ]
        for change, message in changes:
            with self.subTest(message=message):
                response = final_response(chronicle)
                change(response)
                with self.assertRaisesRegex(ChronicleError, message):
                    audit_response(chronicle, response, review_response(chronicle))

    def test_cutoff_excludes_future_state_outcome_events_and_diaries(self):
        records = sample_records()
        later = role_records(80, 1, 80)
        index = next(index for index, row in enumerate(records) if row.get("event") == "closed_tick" and row["tick"] == 80)
        records[index:index] = later
        complete = load_chronicle(encoded(records))
        cutoff = load_chronicle(encoded(records), as_of=20)
        self.assertEqual(cutoff.last_tick, 20)
        self.assertEqual(cutoff.outcome, "unfinished")
        self.assertFalse(cutoff.end["complete"])
        self.assertNotEqual(complete.checksum, cutoff.checksum)
        for ref in ("T21", "R80", "V80", "D80"):
            with self.subTest(ref=ref), self.assertRaisesRegex(ChronicleError, "beyond-cutoff"):
                source_record(cutoff, ref)
        packet = prepare_packet(cutoff)
        self.assertEqual(packet["covered_ticks"], list(range(21)))
        self.assertEqual(source_record(cutoff, "END")["outcome"], "unfinished")
        audit_response(cutoff, final_response(cutoff), review_response(cutoff))

    def test_source_rejects_gaps_bad_terminal_score_and_early_win(self):
        changes = [
            (lambda rows: rows.pop(next(i for i, row in enumerate(rows) if row.get("event") == "closed_tick" and row["tick"] == 5)), "closed-tick gap"),
            (lambda rows: rows[-2]["truth"]["scores"].__setitem__(0, 1), "score disagrees"),
            (lambda rows: rows[-1].update(outcome="league"), "end outcome"),
            (lambda rows: rows[-1].update(scores=[0, 0]), "display scores"),
            (lambda rows: rows[1]["truth"].update(outcome="union"), "season deadline"),
        ]
        for change, message in changes:
            with self.subTest(message=message):
                records = sample_records()
                change(records)
                with self.assertRaisesRegex(ChronicleError, message):
                    load_chronicle(encoded(records))
        cutoff = sample_records(15)
        cutoff[-1]["complete"] = True
        with self.assertRaisesRegex(ChronicleError, "earlier cutoff is unfinished"):
            load_chronicle(encoded(cutoff))

    def test_role_boundary_and_report_copies_are_validated(self):
        changes = [
            (lambda rows: rows[2].update(observed_tick=2), "report chronology"),
            (lambda rows: rows[3].update(side=2), "foreign-side"),
            (lambda rows: rows[3].update(recipient="another-hq"), "another recipient"),
            (lambda rows: rows[3]["projection"].update(truth={"ships": []}), "observer truth"),
            (lambda rows: rows[3]["projection"]["reports"][0].update(text="An invented message"), "projection copy"),
            (lambda rows: rows[3].update(report_refs=[2]), "not-yet-received"),
            (lambda rows: rows[4].update(report_refs=[2]), "outside its role view"),
            (lambda rows: rows[4].update(officer="another-admiral"), "contemporary role view"),
            (lambda rows: rows[4].update(assessment={"certainty": "enemy at Hallow"}), "available assessment"),
        ]
        for change, message in changes:
            with self.subTest(message=message):
                records = sample_records()
                change(records)
                with self.assertRaisesRegex(ChronicleError, message):
                    load_chronicle(encoded(records))

    def test_live_harness_shapes_keep_cutoff_role_ids_and_structured_action(self):
        records = sample_records(10)
        records[0]["limit_tick"] = 10
        for record in records:
            if record["event"] == "closed_tick":
                record["truth"]["outcome"] = ""
        for number, offset in ((1, 2), (2, 6)):
            report, view, diary = records[offset:offset + 3]
            report["id"] = f"R{number}-1"
            report["recipient"] = f"hq-{number}"
            projected = dict(view.pop("projection")["reports"][0])
            projected["id"] = 1
            projected["from"] = projected.pop("sender")
            projected["squadron"] = projected.pop("subject")
            projected["observation"] = projected.pop("facts")
            view["status"] = {"input": {"received_reports": [projected]}}
            view["recipient"] = f"hq-{number}"
            view["report_refs"] = [report["id"]]
            view["assignment"] = number
            diary["assignment"] = number
            diary["report_refs"] = [report["id"]]
            diary["action"] = {"mission": "survey", "destination": 2}
        chronicle = load_chronicle(encoded(records))
        self.assertEqual(chronicle.outcome, "unfinished")
        self.assertEqual(chronicle.diaries["D1"]["action"], {"mission": "survey", "destination": 2})
        self.assertEqual(chronicle.views["V1"]["assignment"], 1)
        self.assertEqual(source_record(chronicle, "R2-1")["received_tick"], 2)

    def test_bounded_status_retains_old_diary_evidence_and_exact_recent_receipts(self):
        records = sample_records(10)
        first_report = records[2]
        recent = []
        for number in range(11, 15):
            report = copy.deepcopy(first_report)
            report["id"] = number
            report["text"] = f"Recent report {number}; positions remain dated."
            recent.append(report)
        records[3:3] = recent
        view = next(row for row in records if row["event"] == "role_view" and row["id"] == 1)
        view.pop("projection")
        view["report_refs"] = [1, 11, 12, 13, 14]
        view["status"] = {
            "format": "bounded-role-summary-1", "projection_hash": "f" * 64,
            "input": {"tick": 1, "side": 1, "received_reports": [
                {field: report[field] for field in
                 ("id", "sender", "subject", "text", "observed_tick", "dispatched_tick", "received_tick")}
                for report in recent], "sent_orders": view["orders"]},
            "report_refs": ["R1", "R11", "R12", "R13", "R14"], "message_refs": [],
            "omitted_counts": {"diary": 30, "received_reports": 1, "messages": 0, "sent_orders": 0},
        }
        chronicle = load_chronicle(encoded(records))
        self.assertEqual(chronicle.diaries["D1"]["report_refs"], ["R1"])
        self.assertNotIn(1, [report["id"] for report in view["status"]["input"]["received_reports"]])
        self.assertEqual(source_record(chronicle, "R1")["text"], first_report["text"])
        self.assertEqual(chronicle.views["V1"]["status"]["omitted_counts"]["received_reports"], 1)
        view["status"]["input"]["received_reports"][-1]["text"] = "Altered recent receipt."
        with self.assertRaisesRegex(ChronicleError, "projection copy"):
            load_chronicle(encoded(records))
        view["status"]["input"]["received_reports"][-1]["text"] = recent[-1]["text"]
        view["report_refs"].remove(1)
        with self.assertRaisesRegex(ChronicleError, "outside its role view"):
            load_chronicle(encoded(records))

    def test_busy_tick_splits_without_dropping_source_references(self):
        records = sample_records(10)
        tick = records[-2]
        tick["events"] = [{"id": number, "tick": 10, "kind": "arrival", "text": "A" * 600,
                           "parent_id": 0} for number in range(1, 101)]
        packet = prepare_packet(load_chronicle(encoded(records)))
        refs = {entry["ref"] for episode in packet["episodes"] for note in episode["notes"] for entry in note["entries"]}
        self.assertTrue({f"E{number}" for number in range(1, 101)}.issubset(refs))
        self.assertTrue(all(len(json.dumps(episode, ensure_ascii=False, sort_keys=True,
                                          separators=(",", ":"))) <= EPISODE_CHARS for episode in packet["episodes"]))

    def test_every_episode_and_chapter_requires_review_with_period_citations(self):
        chronicle = load_chronicle(encoded(sample_records()))
        response = review_response(chronicle)
        response["episodes"].pop()
        with self.assertRaisesRegex(ChronicleError, "every episodes"):
            synthesis_packet(chronicle, response)
        response = review_response(chronicle)
        response["chapters"][0]["claims"] = [claim_for_tick(100)]
        response["chapters"][0]["summary"] = "News of the final outcome was already available [T100]."
        with self.assertRaisesRegex(ChronicleError, "outside its reviewed period"):
            synthesis_packet(chronicle, response)

    def test_incremental_queue_is_idempotent_detects_gaps_and_has_terminal_barrier(self):
        records = sample_records()
        worker = IncrementalHistorian()
        prefix = records[:next(index for index, row in enumerate(records)
                               if row.get("event") == "closed_tick" and row["tick"] == 20) + 1]
        self.assertEqual(worker.catch_up(encoded(prefix)), len(prefix))
        self.assertEqual(worker.catch_up(encoded(prefix)), 0)
        self.assertFalse(worker.terminal_ready)
        with self.assertRaisesRegex(ChronicleError, "terminal synthesis barrier"):
            worker.terminal_packet()
        changed = copy.deepcopy(prefix[-1])
        changed["truth"]["work"][0] += 1
        with self.assertRaisesRegex(ChronicleError, "changed immutable T20"):
            worker.ingest(changed)
        gap = next(row for row in records if row.get("event") == "closed_tick" and row["tick"] == 22)
        with self.assertRaisesRegex(ChronicleError, "closed-tick gap"):
            worker.ingest(gap)
        worker.catch_up(encoded(records))
        self.assertTrue(worker.terminal_ready)
        self.assertEqual(worker.terminal_packet()["last_tick"], 100)
        self.assertEqual(worker.catch_up(encoded(records)), 0)
        self.assertEqual(set(worker.notes), set(range(101)))

    def test_incremental_input_is_copied_and_cutoff_is_not_terminal_synthesis(self):
        records = sample_records(10)
        worker = IncrementalHistorian()
        worker.ingest(records[0])
        worker.ingest(records[1])
        records[1]["truth"]["scores"][0] = 999
        self.assertEqual(worker.records[1]["truth"]["scores"][0], 12)
        self.assertEqual(worker.chronicle.ticks[0]["truth"]["scores"][0], 12)
        worker.catch_up(encoded(sample_records(10)))
        self.assertFalse(worker.terminal_ready)
        with self.assertRaisesRegex(ChronicleError, "terminal synthesis barrier"):
            worker.terminal_packet()


if __name__ == "__main__":
    unittest.main()
