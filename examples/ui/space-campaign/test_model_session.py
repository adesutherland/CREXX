"""Model effect isolation, correlation, failure and recorded replay."""

from io import StringIO
import json
import os
from pathlib import Path
from unittest import TestCase, main
from unittest.mock import patch

from model_session import SessionError, run, validate_config
from playtest_llm import GameDriver


BUILD = Path(os.environ.get("SPACE_CAMPAIGN_TEST_BUILD", Path(__file__).resolve().parents[3] / "cmake-build-ui"))


def config():
    return {"version": "SC-MODELS-1", "roles": {
        "league_commander": {"provider": "openai", "model": "fixture-commander", "reasoning": "low",
                             "max_output_tokens": 400, "max_calls": 1, "timeout_seconds": 5},
        "captain": {"provider": "openai", "model": "fixture-captain", "reasoning": "none",
                    "max_output_tokens": 400, "max_calls": 1, "timeout_seconds": 5,
                    "ships": ["union-escort", "league-raider"]}}}


def fixture_provider(tier, prompt):
    if tier["model"] == "fixture-commander":
        assert "Prepare for immediate jump toward Kestrel" not in prompt
        assert '"truth"' not in prompt
        return json.dumps({"target": "league-raider", "text": "Delay monitor assembly at Kestrel",
                           "reason": "Oppose construction"})
    assert '"truth"' not in prompt
    return json.dumps({"course": "hold", "posture": "screen" if '"ship":"union-escort"' in prompt else "scan",
                       "destination": 0, "reason": "Conserve the ship while reviewing the new order"})


class ModelSessionTests(TestCase):
    def test_config_and_recorded_replay(self):
        self.assertEqual(validate_config(config())["roles"]["captain"]["max_calls"], 1)
        live = StringIO()
        live_transcript = StringIO()
        with patch("model_session.call_provider", side_effect=fixture_provider):
            result = run(BUILD, config(), live, final_tick=3, transcript=live_transcript)
        self.assertGreaterEqual(result["requested"], 2)
        self.assertGreaterEqual(result["admitted"], 2)
        replay = StringIO()
        replay_transcript = StringIO()
        with patch("model_session.call_provider", side_effect=AssertionError("replay called a provider")):
            self.assertEqual(run(BUILD, config(), replay, final_tick=3,
                                 replay=live.getvalue(), transcript=replay_transcript), result)
        self.assertEqual(replay.getvalue(), live.getvalue())
        self.assertEqual(replay_transcript.getvalue(), live_transcript.getvalue())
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
        tiers["roles"]["captain"]["provider"] = "deterministic"
        record = StringIO()
        with patch("model_session.call_provider", return_value='{"target":"none","text":"","reason":"Wait for reports"}'):
            result = run(BUILD, tiers, record, final_tick=2)
        self.assertEqual((result["requested"], result["admitted"], result["failed"]), (1, 0, 0))
        rows = [json.loads(line) for line in record.getvalue().splitlines()]
        self.assertEqual(next(row for row in rows if row["event"] == "results")["items"][0]["accepted"], 0)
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
            self.assertEqual(driver.command(type="cancel_effect", ticket=12)["accepted"], 1)
            self.assertEqual(driver.command(type="captain_action", ticket=12, ship=2, course="hold",
                                            posture="screen", destination=0, reason="Late reply")["accepted"], -1)
            self.assertEqual(driver.command(type="league_order", ticket=12, target=4,
                                            text="Wrong role ticket")["accepted"], -1)
            self.assertEqual(driver.command(type="league_order", ticket=10, target=4,
                                            text="Delay the monitor")["accepted"], 1)
            self.assertEqual(driver.state["model_effects"]["effects"], [])
            self.assertEqual(driver.command(type="league_order", ticket=10, target=4,
                                            text="Duplicate")["accepted"], -1)
            self.assertEqual(driver.command(type="commit_model_tick")["accepted"], 1)
            witness = driver.witness[0]
            self.assertEqual(next(item["origin"] for item in witness["decisions"]
                                  if item["ship"] == "union-escort"), "fallback")
            self.assertEqual(driver.command(type="captain_action", ticket=12, ship=2, course="hold",
                                            posture="screen", destination=0, reason="Stale reply")["accepted"], -1)
            self.assertEqual(driver.command(type="commit_model_tick")["accepted"], -1)
        finally:
            driver.close()

        broken = StringIO()
        failed_transcript = StringIO()
        with patch("model_session.call_provider", side_effect=RuntimeError("fixture provider failed")):
            result = run(BUILD, config(), broken, final_tick=2, transcript=failed_transcript)
        self.assertGreater(result["failed"], 0)
        self.assertGreater(result["fallback"], 0)
        self.assertIn("Referee admission: cancelled after model failure", failed_transcript.getvalue())
        replay = StringIO()
        with patch("model_session.call_provider", side_effect=AssertionError("replay called a provider")):
            self.assertEqual(run(BUILD, config(), replay, final_tick=2, replay=broken.getvalue()), result)


if __name__ == "__main__":
    main()
