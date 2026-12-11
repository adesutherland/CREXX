"""Player-view stream and same-decision staff question boundary."""
from contextlib import redirect_stdout
from io import StringIO
import json
import unittest
from unittest.mock import patch

import playtest_llm as game


class Driver:
    def __init__(self):
        self.briefing = {
            "tick": 0, "side": 1,
            "formation": {"name": "Vale Squadron",
                          "commander": {"rank": "Commodore", "name": "Vale", "id": "officer-001"},
                          "adviser": {"rank": "Commander", "name": "Ivers", "id": "officer-002"}},
            "headquarters": {"id": "headquarters-union"},
            "ships": [{"id": "union-carrier", "name": "UCS Resolute", "system": 1,
                       "zone": 1, "observed_tick": 0, "received_tick": 0,
                       "fuel": 2, "ammo": 0, "damage": 0}],
            "sent_orders": [], "sent_messages": [], "received_reports": [], "received_messages": [],
        }
        self.state = {"briefing": self.briefing, "outcome": "", "accepted": 0}
        self.witness = [{"truth": {"tick": 0, "secret_enemy": "league-raider"}}]

    def command(self, **command):
        if command["type"] == "order":
            self.briefing["sent_orders"].append({"id": 1, "target": "union-carrier",
                                                   "status": "pending", "sent_tick": 0})
            self.state["accepted"] = 1
            self.witness = []
        elif command["type"] == "advance":
            self.briefing["tick"] = 1
            self.state["outcome"] = "union"
            self.witness = [{"truth": {"tick": 1, "secret_enemy": "league-raider"}}]
        return self.state


class PlayerViewTest(unittest.TestCase):
    def test_live_board_question_answer_order_and_private_audit(self):
        driver = Driver()
        output, audit = StringIO(), StringIO()
        prompts = []
        replies = [
            {"summary": "Carrier last reported at Aster.", "advice": "Ask about courier timing.", "task_answer": ""},
            {"reason": "Need timing before ordering.", "orders": [], "messages": [],
             "staff_task": "When can a courier reach Kestrel?"},
            {"summary": "Carrier last reported at Aster.", "advice": "Send now.",
             "task_answer": "A jump takes eight ticks, then the courier can deliver."},
            {"reason": "The courier delay is acceptable.",
             "orders": [{"target": "union-carrier", "text": "Proceed to Kestrel"}],
             "messages": [], "staff_task": ""},
        ]

        def model(_model, prompt, _url):
            prompts.append(prompt)
            reply = replies.pop(0)
            return json.dumps(reply), reply

        previous = game.PLAYER_VIEW_OUTPUT, game.EVENT_SINK, game.JSONL_OUTPUT
        try:
            game.PLAYER_VIEW_OUTPUT, game.EVENT_SINK, game.JSONL_OUTPUT = True, audit, False
            with patch.object(game, "generate", model), redirect_stdout(output):
                game.play(driver, "fixture", "local", 1)
        finally:
            game.PLAYER_VIEW_OUTPUT, game.EVENT_SINK, game.JSONL_OUTPUT = previous

        shown = output.getvalue()
        self.assertIn("UNION DISPOSITION — t0", shown)
        self.assertIn("Route: Aster ⇄ Kestrel ⇄ Vey", shown)
        self.assertIn("age 1 ticks", shown)
        self.assertIn("Player asks staff at t0: When can a courier reach Kestrel?", shown)
        self.assertIn("Task answer: A jump takes eight ticks", shown)
        self.assertIn("Order desk t0: order to union-carrier — pending", shown)
        self.assertNotIn("HQ order 1", shown)
        self.assertLess(shown.index("Player asks staff"), shown.index("Task answer:"))
        self.assertLess(shown.index("Task answer:"), shown.index("Order desk"))
        self.assertNotIn("Referee", shown)
        self.assertNotIn("league-raider", shown)
        self.assertIn("staff_task", prompts[1])
        self.assertIn("When can a courier reach Kestrel?", prompts[2])
        self.assertIn("A jump takes eight ticks", prompts[3])
        self.assertTrue(all("league-raider" not in prompt for prompt in prompts))
        events = [json.loads(line) for line in audit.getvalue().splitlines()]
        self.assertEqual([event["event"] for event in events if event["event"] == "staff_task"], ["staff_task"])
        self.assertEqual(len([event for event in events if event["event"] == "referee_tick"]), 2)
        self.assertEqual(len([event for event in events if event["event"] == "staff_response"]), 2)
        self.assertEqual(len([event for event in events if event["event"] == "player_response"]), 1)


if __name__ == "__main__":
    unittest.main()
