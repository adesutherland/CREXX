"""Focused prose-gate regression for cited but incorrect military history."""

import json
from types import SimpleNamespace
import unittest

import frontier_history_prose as history


def source():
    return SimpleNamespace(
        checksum="test-source", outcome="unfinished",
        ticks={0: {"tick": 0, "truth": {"ships": [
            {"id": 1, "name": "UCS Vigilant", "captain": {"id": "captain-1", "name": "Edrin Pike"}},
            {"id": 3, "name": "UCS Farwatch", "captain": {"id": "captain-3", "name": "Anika Sol"}}]}},
               50: {"tick": 50, "truth": {"ships": [
            {"id": 1, "name": "UCS Vigilant", "system": 1, "zone": 2},
            {"id": 3, "name": "UCS Farwatch", "system": 1, "zone": 3}]}}},
        events={}, reports={}, views={}, sources={}, end={"tick": 50, "outcome": "unfinished"},
        diaries={"D1": {"tick": 34, "side": 1, "role": "union_player"},
                 "D2": {"tick": 41, "side": 2, "role": "league_player"}})


def pass_review(prompt):
    packet = json.loads(prompt.split("\n")[-1])
    return json.dumps({"verdict": "pass",
                       "checked_units": [unit["id"] for unit in packet["claim_units"]],
                       "issues": []})


class ProseGateTests(unittest.TestCase):
    def test_reviewer_can_translate_public_system_and_zone_names(self):
        prompt = history.review_prompt("At tick 50 Talon headed for Vey. [T50]",
                                       [{"ref": "T50", "source": {"tick": 50}}],
                                       [{"id": 7, "name": "LCS Talon", "captain": {"name": "Rusk Thane"}}])
        packet = json.loads(prompt.split("\n")[-1])
        self.assertEqual(packet["system_names"]["5"], "Vey")
        self.assertEqual(packet["zone_names"]["2"], "patrol")
        self.assertEqual(packet["ship_roster_at_t0"][0]["name"], "LCS Talon")
        self.assertIn("target is the recipient role ID", prompt)

    def test_internal_game_labels_require_narrative_revision(self):
        draft = ("# History\n\nAt tick 50 ship 1 was in system 1, zone 2. "
                 "Union and League command diaries recorded choices. [T50] [D1] [D2]\n")
        replacement = ("At tick 50 Vigilant was in Aster's patrol zone. "
                       "Union and League command diaries recorded choices. [T50] [D1] [D2]")
        def reviser(prompt):
            packet = json.loads(prompt.split("\n")[-1])
            self.assertEqual(packet["ship_roster_at_t0"][0]["name"], "UCS Vigilant")
            self.assertEqual(packet["system_names"]["1"], "Aster")
            self.assertIn("neighbors", packet)
            self.assertIn("target is the recipient role ID", prompt)
            return json.dumps({"paragraph": replacement})

        approved, receipt = history.review_history(draft, source(), pass_review, reviser)
        self.assertIn("Vigilant was in Aster's patrol zone", approved)
        self.assertEqual(receipt["passes"], 2)

    def test_cited_wrong_zone_is_corrected_before_model_review(self):
        draft = ("# Interim history\n\nAt tick 50 Vigilant was in Aster's outer zone; "
                 "Farwatch was in Aster's outer zone. Union and League command diaries "
                 "recorded their choices. [T50] [D1] [D2]\n")
        seen = []

        def reviewer(prompt):
            seen.append(prompt)
            return pass_review(prompt)

        approved, receipt = history.review_history(draft, source(), reviewer,
                                                   lambda _: self.fail("revision was unnecessary"))
        self.assertIn("Vigilant was in Aster's patrol zone", approved)
        self.assertIn("Farwatch was in Aster's outer zone", approved)
        self.assertEqual(receipt["deterministic_corrections"][0]["source"], "T50")
        self.assertIn("Vigilant was in Aster's patrol zone", seen[0])
        self.assertEqual(receipt["status"], "approved")

    def test_empty_proviso_is_revised_and_rechecked(self):
        draft = ("# Interim history\n\nThe headquarters orders expressed intent, not proof that "
                 "ships had carried them out. At tick 50 Vigilant was in Aster's patrol zone. "
                 "[T50] [D1] [D2]\n")
        replacement = ("At tick 50 Vigilant held Aster's patrol zone. The Union and League "
                       "command diaries recorded their choices. [T50] [D1] [D2]")
        prompts = []

        def reviewer(prompt):
            prompts.append(prompt)
            return pass_review(prompt)

        def reviser(prompt):
            self.assertIn("headquarters orders expressed intent", prompt)
            return json.dumps({"paragraph": replacement})

        approved, receipt = history.review_history(draft, source(), reviewer, reviser)
        self.assertEqual(receipt["passes"], 2)
        self.assertEqual(len(prompts), 2)
        self.assertNotIn("not proof", approved)
        self.assertIn("restrained, humane military history", prompts[0])

    def test_missing_side_decisions_and_incomplete_review_fail(self):
        draft = "# History\n\nAt tick 50 Vigilant was in Aster's patrol zone. [T50] [D1]\n"
        with self.assertRaisesRegex(history.ProseError, "omits a side"):
            history.review_history(draft, source(), pass_review, pass_review)
        draft = draft.replace("[D1]", "[D1] [D2]")
        with self.assertRaisesRegex(history.ProseError, "every claim unit"):
            history.review_history(draft, source(),
                                   lambda _: json.dumps({"verdict": "pass", "checked_units": [], "issues": []}),
                                   pass_review)

    def test_malformed_review_gets_a_clarification_on_the_same_sources(self):
        draft = ("# History\n\nAt tick 50 Vigilant was in Aster's patrol zone. "
                 "The command diaries recorded choices. [T50] [D1] [D2]\n")
        prompts = []

        def reviewer(prompt):
            prompts.append(prompt)
            return "not JSON" if len(prompts) == 1 else pass_review(prompt.split("Your preceding JSON", 1)[0].rstrip())

        approved, receipt = history.review_history(draft, source(), reviewer, pass_review)
        self.assertEqual(receipt["status"], "approved")
        self.assertEqual(len(prompts), 2)
        self.assertIn("preceding JSON failed validation", prompts[1])
        self.assertIn("Vigilant was in Aster's patrol zone", approved)

    def test_unresolved_fact_fails_after_bounded_revisions(self):
        draft = ("# History\n\nAt tick 50 Vigilant was in Aster's patrol zone. "
                 "The commanders chose their courses. [T50] [D1] [D2]\n")
        revisions = iter((
            "At tick 50 Vigilant was in Aster's patrol zone. The commanders chose a course. [T50] [D1] [D2]",
            "At tick 50 Vigilant was in Aster's patrol zone. Both commanders chose a course. [T50] [D1] [D2]"))

        def reviewer(prompt):
            packet = json.loads(prompt.split("\n")[-1])
            return json.dumps({"verdict": "revise", "checked_units": [unit["id"] for unit in packet["claim_units"]],
                               "issues": [{"kind": "fact", "quote": "commanders", "reason": "Unsupported plural.",
                                           "refs": ["D1", "D2"]}]})

        def reviser(_):
            return json.dumps({"paragraph": next(revisions)})

        with self.assertRaisesRegex(history.ProseError, "after three review passes"):
            history.review_history(draft, source(), reviewer, reviser)

    def test_source_audit_appendix_is_not_mistaken_for_narrative(self):
        draft = ("# History\n\nAt tick 50 Vigilant was in Aster's patrol zone. "
                 "The command diaries recorded choices. [T50] [D1] [D2]\n\n"
                 "## Source audit\n\nA long mechanical explanation without story citations "
                 "belongs to the audit appendix and is not a narrative paragraph for review.\n")
        approved, receipt = history.review_history(draft, source(), pass_review, pass_review)
        self.assertEqual(receipt["paragraphs"], 1)
        self.assertIn("## Source audit", approved)

    def test_style_editor_may_reduce_prose_but_cannot_add_sources(self):
        text = "# History\n\nAt tick 50 Vigilant held Aster's patrol zone. [T50] [D1] [D2]"
        self.assertEqual(history.parse_editor(json.dumps({"history": text}), ["T50", "D1", "D2"]), text)
        with self.assertRaisesRegex(history.ProseError, "uncited source ID"):
            history.parse_editor(json.dumps({"history": text + " [E999]"}), ["T50", "D1", "D2"])
        self.assertIn("Describe each survey, rig, delivery and withdrawal once",
                      history.editorial_prompt(text))

    def test_unfinished_cutoff_cannot_become_a_victory(self):
        draft = ("# History\n\nAt tick 50 the League won. Union and League commanders "
                 "recorded their decisions. [T50] [D1] [D2]\n")
        with self.assertRaisesRegex(history.ProseError, "declares a winner"):
            history.review_history(draft, source(), pass_review, pass_review)


if __name__ == "__main__":
    unittest.main()
