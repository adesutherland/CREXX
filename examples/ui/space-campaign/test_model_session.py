"""Model effect isolation, correlation, failure and recorded replay."""

from io import StringIO
import json
import os
from pathlib import Path
from unittest import TestCase, main
from unittest.mock import patch

from campaign_chronicle import load_chronicle
from model_session import SessionError, prompt_for, proposal_command, run, validate_config
from playtest_llm import GameDriver


BUILD = Path(os.environ.get("SPACE_CAMPAIGN_TEST_BUILD", Path(__file__).resolve().parents[3] / "cmake-build-ui"))


def config():
    return {"version": "SC-MODELS-1", "roles": {
        "league_commander": {"provider": "openai", "model": "fixture-commander", "reasoning": "low",
                             "max_output_tokens": 400, "max_calls": 1, "timeout_seconds": 5},
        "captain": {"provider": "openai", "model": "fixture-captain", "reasoning": "none",
                    "max_output_tokens": 400, "max_calls": 0, "timeout_seconds": 5,
                    "ships": ["union-carrier", "union-escort", "union-scout",
                              "league-raider", "league-scout"]}}}


def fixture_provider(tier, prompt):
    if tier["model"] == "fixture-commander":
        assert "Prepare for immediate jump toward Kestrel" not in prompt
        assert '"truth"' not in prompt
        return json.dumps({"target": "league-raider", "text": "Delay monitor assembly at Kestrel",
                           "reason": "Oppose construction"})
    assert '"truth"' not in prompt
    return json.dumps({"course": "hold", "posture": "screen" if '"ship":"union-escort"' in prompt else "scan",
                       "destination": 0, "target": "none",
                       "reason": "Conserve the ship while reviewing the new order"})


class ModelSessionTests(TestCase):
    def test_config_and_recorded_replay(self):
        self.assertEqual(validate_config(config())["roles"]["captain"]["max_calls"], 0)
        live = StringIO()
        live_transcript = StringIO()
        live_events = StringIO()
        with patch("model_session.call_provider", side_effect=fixture_provider):
            result = run(BUILD, config(), live, final_tick=3,
                         transcript=live_transcript, events_sink=live_events)
        self.assertGreaterEqual(result["requested"], 2)
        self.assertGreaterEqual(result["admitted"], 2)
        replay = StringIO()
        replay_transcript = StringIO()
        replay_events = StringIO()
        with patch("model_session.call_provider", side_effect=AssertionError("replay called a provider")):
            self.assertEqual(run(BUILD, config(), replay, final_tick=3,
                                 replay=live.getvalue(), transcript=replay_transcript,
                                 events_sink=replay_events), result)
        self.assertEqual(replay.getvalue(), live.getvalue())
        self.assertEqual(replay_transcript.getvalue(), live_transcript.getvalue())
        self.assertEqual(replay_events.getvalue(), live_events.getvalue())
        self.assertEqual(load_chronicle(live_events.getvalue()).last_tick, 3)
        self.assertIn("Union HQ (received information only):", live_transcript.getvalue())
        self.assertIn("Referee (full state after t1; observer only):", live_transcript.getvalue())
        self.assertIn("league_commander", live_transcript.getvalue())
        self.assertIn("Referee admission: accepted", live_transcript.getvalue())
        altered = [json.loads(line) for line in live.getvalue().splitlines()]
        next(row for row in altered if row["event"] == "requests" and row["items"])["items"][0]["prompt_hash"] = "wrong"
        with self.assertRaisesRegex(SessionError, "requests at t1 diverged"):
            run(BUILD, config(), StringIO(), final_tick=3,
                replay="\n".join(json.dumps(row) for row in altered))
        altered = [json.loads(line) for line in live.getvalue().splitlines()]
        next(row for row in altered if row["event"] == "tick")["effect_admissions"] = []
        with self.assertRaisesRegex(SessionError, "witness at t1 diverged"):
            run(BUILD, config(), StringIO(), final_tick=3,
                replay="\n".join(json.dumps(row) for row in altered))
        altered = [json.loads(line) for line in live.getvalue().splitlines()]
        altered[0]["opening_orders"] = []
        with self.assertRaisesRegex(SessionError, "session diverged"):
            run(BUILD, config(), StringIO(), final_tick=3,
                replay="\n".join(json.dumps(row) for row in altered))

    def test_no_order_is_a_decision_not_an_admission(self):
        tiers = config()
        record = StringIO()
        def no_order_provider(tier, prompt):
            if tier["model"] == "fixture-commander":
                return '{"target":"none","text":"","reason":"Wait for reports"}'
            return fixture_provider(tier, prompt)
        with patch("model_session.call_provider", side_effect=no_order_provider):
            result = run(BUILD, tiers, record, final_tick=2)
        self.assertEqual(result["failed"], 0)
        rows = [json.loads(line) for line in record.getvalue().splitlines()]
        self.assertEqual(next(item for row in rows if row["event"] == "results"
                              for item in row["items"] if item["ticket"] == 10)["accepted"], 0)
        self.assertFalse([item for row in rows if row["event"] == "requests" and row["tick"] == 2
                          for item in row["items"] if item["role"] == "league_commander"])

    def test_stale_duplicate_cancelled_and_failed_effects(self):
        driver = GameDriver(BUILD)
        try:
            self.assertEqual(driver.command(type="order", target=2, text="Hold screen")["accepted"], 1)
            opened = driver.command(type="open_model_tick")
            self.assertEqual(opened["accepted"], 1)
            self.assertEqual(driver.command(type="advance", ticks=1)["accepted"], -1)
            effects = {effect["ticket"]: effect for effect in opened["model_effects"]["effects"]}
            self.assertIn(10, effects)
            self.assertIn(12, effects)
            self.assertEqual(driver.command(type="captain_action", ticket=12, ship=2, course="hold",
                                            posture="screen", destination=0,
                                            reason="Missing target field")["accepted"], -1)
            self.assertEqual(driver.command(type="cancel_effect", ticket=12)["accepted"], 1)
            self.assertEqual(driver.command(type="captain_action", ticket=12, ship=2, course="hold",
                                            posture="screen", destination=0, target=0,
                                            reason="Late reply")["accepted"], -1)
            self.assertEqual(driver.command(type="league_order", ticket=12, target=4,
                                            text="Wrong role ticket")["accepted"], -1)
            self.assertEqual(driver.command(type="league_order", ticket=10, target=4,
                                            text="Delay the monitor")["accepted"], 1)
            self.assertEqual(driver.state["model_effects"]["effects"], [])
            self.assertEqual(driver.command(type="league_order", ticket=10, target=4,
                                            text="Duplicate")["accepted"], -1)
            self.assertEqual(driver.command(type="commit_model_tick")["accepted"], -1)
            self.assertEqual(driver.state["briefing"]["tick"], 1)
        finally:
            driver.close()

        broken = StringIO()
        with patch("model_session.call_provider", side_effect=RuntimeError("fixture provider failed")):
            with self.assertRaisesRegex(SessionError, "required captain decision failed at t1"):
                run(BUILD, config(), broken, final_tick=2)
        self.assertFalse([row for row in map(json.loads, broken.getvalue().splitlines())
                          if row["event"] == "tick"])

    def test_required_target_and_provider_rules(self):
        effect = {"role": "captain", "ship": "league-raider", "ticket": 124,
                  "trigger": "battle",
                  "input": {"side": 2, "contacts": [{"id": "union-escort", "side": 1, "zone": 3}]}}
        raw = {"course": "hold", "posture": "engage", "destination": 0,
               "target": "union-escort", "reason": "Defend the outer approach"}
        self.assertEqual(proposal_command(effect, json.dumps(raw))["target"], 2)
        missing_target = dict(raw)
        del missing_target["target"]
        with self.assertRaisesRegex(SessionError, "lacks a typed action"):
            proposal_command(effect, json.dumps(missing_target))
        raw["target"] = "union-carrier"
        with self.assertRaisesRegex(SessionError, "not an identified hostile contact"):
            proposal_command(effect, json.dumps(raw))
        raw["target"] = "union-escort"
        raw["posture"] = "scan"
        with self.assertRaisesRegex(SessionError, "non-firing"):
            proposal_command(effect, json.dumps(raw))
        commander = {"role": "league_commander", "trigger": "opening_order", "input": {"tick": 1}}
        self.assertIn("scout-courier", prompt_for(commander))
        self.assertIn("radio alone cannot reach Vey HQ", prompt_for(commander))
        self.assertIn("jump is legal only when the input says zone=3", prompt_for(effect))
        tiers = config()
        tiers["roles"]["captain"]["ships"] = ["league-raider"]
        with patch("model_session.call_provider", side_effect=fixture_provider):
            with self.assertRaisesRegex(SessionError, "required captain decision has no model"):
                run(BUILD, tiers, StringIO(), final_tick=2)

    def test_battle_requires_captain_and_keeps_named_target(self):
        driver = GameDriver(BUILD)
        try:
            self.assertEqual(driver.command(type="order", target=1,
                                            text="Prepare for immediate jump toward Kestrel")["accepted"], 1)
            self.assertEqual(driver.command(type="order", target=2,
                                            text="Protect the carrier on the Kestrel route")["accepted"], 1)
            for _ in range(11):
                self.assertEqual(driver.command(type="advance", ticks=1)["accepted"], 1)
            effects = driver.command(type="open_model_tick")["model_effects"]["effects"]
            talon = next(item for item in effects if item.get("ship") == "league-raider")
            self.assertTrue(talon["required"])
            self.assertIn("battle", talon["trigger"].split(","))
            self.assertIn("union-carrier", [contact["id"] for contact in talon["input"]["contacts"]])
            for effect in effects:
                if effect["role"] == "league_commander":
                    self.assertEqual(driver.command(type="league_order", ticket=effect["ticket"],
                                                    target=0, text="")["accepted"], 0)
                    continue
                ship = effect["ship"]
                number = {"union-carrier": 1, "union-escort": 2, "union-scout": 3,
                          "league-raider": 4, "league-scout": 5}[ship]
                self.assertEqual(driver.command(type="captain_action", ticket=effect["ticket"],
                                                ship=number, course="inward" if number == 1 else "hold",
                                                posture="engage" if number == 4 else
                                                ("screen" if number == 2 else "scan"),
                                                destination=0, target=1 if number == 4 else 0,
                                                reason="Encounter decision")["accepted"], 1)
            self.assertEqual(driver.command(type="commit_model_tick")["accepted"], 1)
            service = driver.witness[0]["service"]
            self.assertFalse([event for event in service if event["kind"] == "fire"
                              and event["ship"] == "league-raider"])
            talon_state = next(ship for ship in driver.witness[0]["truth"]["ships"]
                               if ship["id"] == "league-raider")
            self.assertEqual(talon_state["ammo"], 3)
        finally:
            driver.close()


if __name__ == "__main__":
    main()
