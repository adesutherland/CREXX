"""Focused witness contracts, independent of a compiler build or paid provider."""

import copy
from io import StringIO
import json
import os
from pathlib import Path
import unittest

import frontier_session as game


ROUTES = [{"from": 1, "to": 2, "ticks": 4}, {"from": 1, "to": 3, "ticks": 6},
          {"from": 1, "to": 4, "ticks": 8}, {"from": 5, "to": 2, "ticks": 8},
          {"from": 5, "to": 3, "ticks": 6}, {"from": 5, "to": 4, "ticks": 4},
          {"from": 2, "to": 3, "ticks": 4}, {"from": 2, "to": 4, "ticks": 4},
          {"from": 3, "to": 4, "ticks": 4}]


def briefing(side=1, tick=0):
    squadrons = (1, 2) if side == 1 else (3, 4)
    home = 1 if side == 1 else 5
    return {"scenario": "three-claims", "tick": tick, "side": side, "horizon": 100,
            "outcome": "", "score": 0, "routes": copy.deepcopy(ROUTES),
            "resources": {"fuel": 20, "ammo": 10, "repair": 4, "refit": 0},
            "sites": [{"system": 2, "name": "Kestrel", "estimate": "promising", "observed_tick": 0}],
            "ships": [{"id": side, "name": "Courier", "role": "scout", "side": side,
                       "squadron": squadrons[0], "system": home, "zone": 1,
                       "fuel": 2, "ammo": 0, "damage": 0, "observed_tick": 0, "received_tick": 0}],
            "squadrons": [{"id": sq, "name": f"Squadron {sq}", "side": side,
                           "flagship": sq * 3 - 2, "commander": {"id": f"commodore-{sq}", "name": f"Officer {sq}"},
                           "mission": "hold", "destination": home, "system": home, "zone": 1,
                           "observed_tick": 0, "received_tick": 0} for sq in squadrons],
            "received_reports": [], "sent_orders": [], "diary": []}


class Driver:
    """Tiny protocol oracle: prepare opens tick n, resolve closes that same tick."""

    def __init__(self, secret="hidden-yield-A"):
        self.tick, self.open, self.secret, self.orders, self.calls = 0, False, secret, [], []
        self.state = {"tick": 0, "outcome": "", "accepted": 0, "input": briefing()}
        self.witness = [self.observer()]

    def observer(self):
        return {"truth": {"scenario": "three-claims", "tick": self.tick, "horizon": 100,
                          "secret": self.secret, "outcome": "union" if self.tick == 100 else "",
                          "scores": [12 + self.tick, 12], "delivered": [0, 0], "work": [self.tick, 0],
                          "ships": [{"id": hull, "side": 1 if hull <= 6 else 2, "damage": 0}
                                    for hull in range(1, 13)], "sites": [], "squadrons": []}, "events": []}

    def command(self, **command):
        self.calls.append(copy.deepcopy(command))
        kind = command["type"]
        self.witness = []
        accepted = 1
        projection = briefing(1, self.tick)
        if kind == "view":
            identity = command["id"]
            if command["role"] == "staff":
                projection = briefing(identity, self.tick)
                projection["sent_orders"] = [copy.deepcopy(order) for order in self.orders if order["side"] == identity]
            elif command["role"] == "commander":
                projection = {"tick": self.tick, "side": 1 if identity < 3 else 2,
                              "squadron": identity, "available": False, "messages": [], "diary": []}
            else:
                projection = {"tick": self.tick, "side": 1 if identity <= 6 else 2, "ship": identity,
                              "role": "scout", "jump_left": 1, "damage": 0, "messages": [], "contacts": [], "diary": []}
        elif kind == "order":
            accepted = len(self.orders) + 1
            self.orders.append({"id": accepted, "side": command["side"], "squadron": command["squadron"],
                                "mission": command["mission"], "destination": command["site"],
                                "text": "", "reason": command["reason"], "sent_tick": self.tick, "status": "pending"})
        elif kind == "prepare":
            if self.open or self.tick >= 100:
                accepted = -1
            else:
                self.tick += 1
                self.open = True
        elif kind == "resolve":
            if not self.open:
                accepted = -1
            else:
                self.open = False
                self.witness = [self.observer()]
        elif kind == "snapshot":
            self.witness = [self.observer()]
        else:
            raise AssertionError("unexpected command " + kind)
        self.state = {"tick": self.tick, "outcome": "union" if self.tick == 100 and not self.open else "",
                      "accepted": accepted, "input": projection}
        return self.state


class LocalDriver(Driver):
    def __init__(self):
        super().__init__()
        self.tick = self.state["tick"] = 14

    def command(self, **command):
        if command["type"] in ("commander_order", "commander_summary", "captain_action", "captain_report"):
            self.calls.append(copy.deepcopy(command))
            self.state["accepted"] = 1 if command["type"] == "captain_action" else len(self.calls)
            return self.state
        return super().command(**command)


def commander_view():
    return {"tick": 14, "side": 1, "squadron": 1, "commander": {"id": "commodore-1", "name": "Officer"},
            "flagship": 1, "system": 2, "zone": 1, "jump_left": 0, "damage": 0, "available": True,
            "mission": "mine", "destination": 2, "messages": [], "diary": []}


def provider_with_questions(prompts):
    def provider(_tier, prompt):
        prompts.append(prompt)
        view = json.loads(prompt.split("\nAUTHORIZED INPUT: ", 1)[1].split("\nOWN PRIOR DECISIONS: ", 1)[0])
        context = json.loads(prompt.split("\nSAME-DECISION CONTEXT: ", 1)[1])
        if "ROLE: union_staff;" in prompt or "ROLE: league_staff;" in prompt:
            reply = {"summary": "Only dated reports are available.", "advice": "Keep the scout's courier role visible.",
                     "answer": "A remote order needs a physical scout, then route time and local radio.",
                     "assumptions": ["No current enemy assignment is known."], "alternatives": ["Wait for receipt."]}
        elif not context.get("answered"):
            reply = {"question": "When can a response arrive?", "orders": [], "reason": "Check communications first."}
        else:
            reply = {"question": "", "orders": [{"squadron": view["squadrons"][0]["id"], "mission": "mine", "site": 2}],
                     "reason": "Use the quoted courier constraints."}
        return json.dumps(reply)
    return provider


class FrontierSessionTest(unittest.TestCase):
    def test_filtered_assessments_and_enemy_contact_age_are_truth_invariant(self):
        original = briefing(tick=10)
        original["received_reports"] = [{"id": 7, "from": 3, "squadron": 1, "text": "Contact at Kestrel.",
                                         "observed_tick": 2, "dispatched_tick": 3, "received_tick": 10,
                                         "observation": {"contacts": [{"id": 7001, "kind": "mobile", "side": 2, "system": 2, "zone": 3}]}}]
        one = game.assessed_view(copy.deepcopy(original), 1)
        two = game.assessed_view(copy.deepcopy(original), 1)
        # The only difference between these two worlds is never an input to a view.
        hidden_worlds = [Driver("secret-A"), Driver("secret-B")]
        self.assertNotEqual(hidden_worlds[0].witness, hidden_worlds[1].witness)
        authorized = [world.command(type="view", role="staff", id=1)["input"] for world in hidden_worlds]
        self.assertEqual(game.assessed_view(authorized[0], 1), game.assessed_view(authorized[1], 1))
        self.assertEqual(one, two)
        self.assertNotIn("staff_assessment", original)
        enemy = one["staff_assessment"]["enemy_ranges"][0]
        self.assertEqual(enemy["source_refs"], ["R1-7"])
        self.assertEqual(enemy["as_of_tick"], 10)
        self.assertIn(5, enemy["possible_systems"])
        self.assertEqual(enemy["confidence"], "low")
        board = game.player_board(one, 1)
        self.assertIn("REPORTED CONTACT #7001: Kestrel/outer", board)
        self.assertIn("ENEMY STAFF RANGE #7001 as of t10", board)
        self.assertIn("observed t2; age 8", board)
        monitor_view = copy.deepcopy(original)
        monitor_view["received_reports"][0]["observation"]["contacts"][0]["id"] = 130013
        monitor_view["received_reports"][0]["observation"]["contacts"][0]["kind"] = "monitor"
        monitor = game.assessed_view(monitor_view, 1)["staff_assessment"]["enemy_ranges"][0]
        self.assertEqual(monitor["possible_systems"], [2])
        self.assertFalse(monitor["includes_jump_transit"])
        with self.assertRaises(game.SessionError):
            game.player_board(one, 2)
        for role in ("union_staff", "union_player"):
            prompt = game.prompt_for(role, one, 1, [])
            self.assertNotIn("secret-A", prompt)
            self.assertNotIn("secret-B", prompt)

    def test_schema_allowlist_rejects_observer_and_cross_role_inputs(self):
        for key in ("truth", "events", "scores", "observer_id", "contact_seed", "contact_mapping"):
            view = briefing()
            view[key] = {"hidden": "value"}
            with self.assertRaises(game.SessionError):
                game.assessed_view(view, 1)
        nested = briefing()
        nested["diary"] = [{"truth": "hidden observer text"}]
        with self.assertRaises(game.SessionError):
            game.prompt_for("union_player", nested, 1, [])
        for nested_value in ({"enemy_secret": "hidden"}, {"site": {"system": 2, "enemy_secret": "hidden"}}):
            nested_report = briefing()
            nested_report["received_reports"] = [{"id": 1, "observation": nested_value}]
            with self.assertRaises(game.SessionError):
                game.assessed_view(nested_report, 1)
        with self.assertRaises(game.SessionError):
            game.prompt_for("league_player", briefing(), 1, [])
        with self.assertRaises(game.SessionError):
            game.prompt_for("captain", briefing(), 1, [])
        private_enemy = briefing()
        private_enemy["ships"].append({"id": 7, "side": 2, "system": 2, "fuel": 99})
        with self.assertRaises(game.SessionError):
            game.assessed_view(private_enemy, 1)
        for key, value in (("name", "Secret hull"), ("role", "flagship"), ("squadron", 3)):
            private_enemy = briefing()
            private_enemy["ships"].append({"id": 9999, "side": 2, "system": 2, key: value})
            with self.assertRaises(game.SessionError):
                game.assessed_view(private_enemy, 1)
        for enemy in ({"id": 7001, "side": 2, "system": 2},
                      {"id": 7, "kind": "mobile", "side": 2, "system": 2},
                      {"id": 7001, "kind": "mobile", "side": 2, "system": 2, "ship": 7}):
            private_enemy = briefing()
            private_enemy["ships"].append(enemy)
            with self.assertRaises(game.SessionError):
                game.assessed_view(private_enemy, 1)
        for role, identity, projection in (("staff", 1, briefing(2)),
                                           ("commander", 1, {"tick": 0, "side": 2, "squadron": 3, "messages": []}),
                                           ("captain", 1, {"tick": 0, "side": 2, "ship": 7, "role": "scout", "contacts": [], "messages": []})):
            class ForgedDriver:
                def command(self, **_command):
                    return {"accepted": 1, "input": projection}
            session = game.Session(ForgedDriver(), game.default_config("scripted"), game.Record(None))
            with self.assertRaises(game.SessionError):
                session.view(role, identity)

    def test_console_controls_are_visible_text(self):
        text = "answer\x1b[2J\b\r\nWITNESS forged\u2028next"
        shown = game.line(text)
        self.assertIn("\\u001b[2J", shown)
        self.assertIn("\\u0008", shown)
        self.assertIn("\\u000d\\u000aWITNESS", shown)
        self.assertIn("\\u2028", shown)
        self.assertFalse(any(not char.isprintable() for char in shown))

    def test_player_gateway_is_bound_to_one_side_and_has_no_observer_route(self):
        driver = Driver()
        gateway = game.PlayerGateway(driver, 1)
        self.assertEqual(gateway.request()["side"], 1)
        self.assertIn("UNION DISPOSITION", gateway.request("board"))
        before = len(driver.calls)
        for kind, kwargs in (("projection", {"side": 2}), ("WITNESS", {}),
                             ("truth", {}), ("projection", {"role": "captain"})):
            with self.assertRaises(game.SessionError):
                gateway.request(kind, **kwargs)
        self.assertEqual(len(driver.calls), before)

    def test_every_actor_gateway_rejects_host_and_other_role_paths(self):
        driver = Driver()
        for role, identity, side in (("staff", 1, 1), ("staff", 2, 2),
                                      ("commander", 1, 1), ("commander", 3, 2),
                                      ("captain", 1, 1), ("captain", 7, 2)):
            gateway = game.RoleGateway(driver, role, identity, side)
            projection = gateway.request()
            self.assertEqual(projection["side"], side)
            self.assertNotIn("truth", game.canonical(projection))
            before = len(driver.calls)
            for kind in ("WITNESS", "truth", "observe", "configure_contacts", "observer_events", "snapshot", "state", "reset", "resolve", "diagnostics", "replay"):
                with self.assertRaises(game.SessionError):
                    gateway.request(kind)
            for kwargs in ({"side": 3 - side}, {"role": "observer"}, {"identity": identity + 1}):
                with self.assertRaises(game.SessionError):
                    gateway.request(**kwargs)
            self.assertEqual(len(driver.calls), before)

    def test_stdout_envelope_rejects_observer_frames_and_neutralizes_failures(self):
        secret = "unseen-yield-and-position"
        for frame in (f'WITNESS {{"truth":"{secret}"}}',
                      game.canonical({"truth": secret}),
                      "STATE " + game.canonical({"accepted": 1, "tick": 0, "outcome": "", "input": {"truth": secret}})):
            with self.assertRaises(game.SessionError) as caught:
                game.decode_role_envelope(frame)
            self.assertNotIn(secret, str(caught.exception))
        neutral = {"accepted": -1, "tick": 0, "outcome": "", "input": {}}
        self.assertEqual(game.decode_role_envelope("STATE " + game.canonical(neutral)), neutral)

    def test_private_contact_handles_are_side_and_session_specific(self):
        one = game.contact_mapping("private-fixture-seed")
        self.assertEqual(one, game.contact_mapping("private-fixture-seed"))
        self.assertNotEqual(one, game.contact_mapping("another-private-seed"))
        handles = [entry["handle"] for entries in one.values() for entry in entries]
        self.assertEqual(len(set(handles)), 36)
        self.assertTrue(all(1000 <= handle <= 2147483646 for handle in handles))
        for entries in one.values():
            self.assertEqual([entry["target"] for entry in entries], list(range(1, 19)))
        driver, record, audit, prompts, visible = Driver(), StringIO(), StringIO(), [], StringIO()
        driver._contact_seed, driver._contact_mapping = "private-fixture-seed", one
        game.Session(driver, game.default_config("openai", "fixture-model"), game.Record(record),
                     observer=audit, output=visible, provider=provider_with_questions(prompts)).run(1)
        rows = [json.loads(row) for row in record.getvalue().splitlines()]
        self.assertEqual(rows[0]["contact_mapping"], one)
        self.assertTrue(all("contact_mapping" not in row for row in rows[1:]))
        self.assertNotIn("private-fixture-seed", audit.getvalue())
        self.assertNotIn("private-fixture-seed", visible.getvalue())
        self.assertTrue(all("private-fixture-seed" not in prompt and "contact_mapping" not in prompt for prompt in prompts))

    @unittest.skipUnless(os.environ.get("SPACE_CAMPAIGN_FRONTIER_TEST_BUILD"), "prepared frontier bridge not selected")
    def test_pre_survey_core_variants_have_identical_role_inputs(self):
        drivers = []
        observer_paths = []
        try:
            for variant in (0, 1):
                drivers.append(game.GameDriver(Path(os.environ["SPACE_CAMPAIGN_FRONTIER_TEST_BUILD"]).resolve(), variant,
                                               contact_seed="variant-isolation-private-seed"))
            observer_paths = [driver._observer_file.name for driver in drivers]
            for driver in drivers:
                self.assertEqual(os.stat(driver._observer_file.name).st_mode & 0o777, 0o600)
                self.assertEqual(driver.state["input"], {})
                self.assertNotIn("truth", game.canonical(driver.state))
            self.assertNotEqual(drivers[0].witness[0]["truth"]["sites"], drivers[1].witness[0]["truth"]["sites"])
            for role, count in (("staff", 2), ("commander", 4), ("captain", 12)):
                for identity in range(1, count + 1):
                    projections = [driver.command(type="view", role=role, id=identity)["input"] for driver in drivers]
                    self.assertEqual(projections[0], projections[1], (role, identity))
                    side = identity if role == "staff" else 1 if identity <= (2 if role == "commander" else 6) else 2
                    for projection in projections:
                        game.validate_projection(projection, role, side, identity)
                    if role == "staff":
                        assessed = [game.assessed_view(projection, side) for projection in projections]
                        self.assertEqual(assessed[0], assessed[1])
                        self.assertEqual(game.player_board(assessed[0], side), game.player_board(assessed[1], side))
                        prefix = "union" if side == 1 else "league"
                        for audience in (prefix + "_staff", prefix + "_player"):
                            prompts = [game.prompt_for(audience, projection, side, []) for projection in assessed]
                            self.assertEqual(prompts[0], prompts[1], (audience, identity))
                    else:
                        prompts = [game.prompt_for(role, projection, side, []) for projection in projections]
                        self.assertEqual(prompts[0], prompts[1], (role, identity))
                    gateways = [game.RoleGateway(driver, role, identity, side) for driver in drivers]
                    before = [game.canonical(driver.state) for driver in drivers]
                    for request in ({"kind": "observe"}, {"kind": "WITNESS"}, {"kind": "truth"},
                                    {"kind": "snapshot"}, {"kind": "state"}, {"kind": "observer_events"},
                                    {"side": 3 - side}, {"role": "observer"}, {"identity": identity + 1}):
                        errors = []
                        for gateway in gateways:
                            with self.assertRaises(game.SessionError) as caught:
                                gateway.request(**request)
                            errors.append(str(caught.exception))
                        self.assertEqual(errors[0], errors[1], (role, identity, request))
                    self.assertEqual(before, [game.canonical(driver.state) for driver in drivers])
            for driver in drivers:
                for command in ({"type": "state"}, {"type": "view", "role": "observer", "id": 1},
                                {"type": "view", "role": "staff", "id": 99}, {"type": "reset", "variant": 0},
                                {"type": "observe", "path": "/not-an-actor-path"}, {}):
                    reply = driver.command(**command)
                    self.assertEqual(reply["accepted"], -1)
                    self.assertEqual(reply["input"], {})
                    self.assertNotIn("truth", game.canonical(reply))
                snapshot = driver.command(type="snapshot")
                self.assertEqual(snapshot["input"], {})
                self.assertNotIn("truth", game.canonical(snapshot))
                self.assertIn("truth", driver.witness[0])
        finally:
            for driver in drivers:
                driver.close()
        for path in observer_paths:
            self.assertFalse(Path(path).exists())

    def test_question_answer_precedes_order_and_truth_stays_private(self):
        driver, visible, audit, record, prompts = Driver(), StringIO(), StringIO(), StringIO(), []
        config = game.default_config("openai", "fixture-model")
        session = game.Session(driver, config, game.Record(record), observer=audit, output=visible,
                               provider=provider_with_questions(prompts))
        result = session.run(1)
        shown = visible.getvalue()
        self.assertLess(shown.index("Player asks staff"), shown.index("Staff answers"))
        self.assertLess(shown.index("Staff answers"), shown.index("Player decision"))
        self.assertLess(shown.index("Player decision"), shown.index("Order desk"))
        self.assertIn("accepted #1", shown)
        self.assertNotIn(driver.secret, shown)
        self.assertNotIn("secret", shown)
        self.assertNotIn("WITNESS", shown)
        self.assertNotIn("referee", shown.lower())
        self.assertTrue(all(driver.secret not in prompt for prompt in prompts))
        self.assertTrue(all("WITNESS" not in prompt and "referee" not in prompt.lower() for prompt in prompts))
        self.assertIn(driver.secret, audit.getvalue())
        self.assertNotIn(driver.secret, record.getvalue())
        self.assertEqual(result["outcome"], "unfinished")
        rows = [json.loads(row) for row in audit.getvalue().splitlines()]
        closure0 = next(index for index, row in enumerate(rows) if row["event"] == "closed_tick" and row["tick"] == 0)
        self.assertTrue(any(row["event"] == "diary" for row in rows[:closure0]))
        self.assertEqual([row["tick"] for row in rows if row["event"] == "closed_tick"], [0, 1])
        self.assertTrue(any("When can a response arrive?" in prompt and "ROLE: union_staff;" in prompt for prompt in prompts))

    def test_replay_is_provider_free_and_100_is_a_hard_cutoff(self):
        config = game.default_config("openai", "fixture-model")
        record, observer, prompts = StringIO(), StringIO(), []
        driver = Driver()
        first = game.Session(driver, config, game.Record(record), observer=observer, output=StringIO(),
                             provider=provider_with_questions(prompts)).run(100)
        replay_record, replay_observer = StringIO(), StringIO()

        def forbidden_provider(_tier, _prompt):
            self.fail("replay called a provider")

        replay_driver = Driver()
        second = game.Session(replay_driver, config, game.Record(replay_record, record.getvalue()),
                              observer=replay_observer, output=StringIO(), provider=forbidden_provider).run(100)
        self.assertEqual(first, second)
        self.assertTrue(first["complete"])
        self.assertEqual(first["outcome"], "union")
        self.assertEqual(record.getvalue(), replay_record.getvalue())
        self.assertEqual(observer.getvalue(), replay_observer.getvalue())
        self.assertEqual(sum(call["type"] == "prepare" for call in driver.calls), 100)
        self.assertEqual(sum(call["type"] == "resolve" for call in driver.calls), 100)
        closed = [json.loads(row)["tick"] for row in observer.getvalue().splitlines() if json.loads(row)["event"] == "closed_tick"]
        self.assertEqual(closed, list(range(101)))
        # Exercise the actual historian ingestion seam using the same complete
        # hundred-tick sidecar, without another simulation or provider run.
        from frontier_chronicle import load_chronicle, prepare_packet
        chronicle = load_chronicle(observer.getvalue())
        packet = prepare_packet(chronicle)
        self.assertEqual(packet["covered_ticks"], list(range(101)))
        self.assertTrue(packet["complete"])
        self.assertEqual(packet["outcome"], "union")
        with self.assertRaises(game.SessionError):
            game.Session(Driver(), config, game.Record(None)).run(101)

    def test_historian_status_is_bounded_and_full_input_stays_in_private_replay(self):
        view = briefing(tick=100)
        view["diary"] = [{"tick": index % 100, "kind": "old_decision", "text": "private-full-history-marker" * 8,
                          "reason": "A prior contemporary decision."} for index in range(1000)]
        view["received_reports"] = [{"id": index, "from": 3, "squadron": 1, "text": "A dated squadron report.",
                                     "observed_tick": 0, "dispatched_tick": 1, "received_tick": 2,
                                     "observation": {"ship": 1, "side": 1, "system": 2, "zone": 1}}
                                    for index in range(1, 129)]
        original = copy.deepcopy(view)
        status = game.role_status_summary("union_staff", 1, view)
        self.assertGreater(len(game.canonical(view)), 60000)
        self.assertLessEqual(len(game.canonical(status)), game.ROLE_STATUS_CHARS)
        self.assertEqual(status["projection_hash"], game.digest(view))
        self.assertEqual(len(status["report_refs"]), 128)
        self.assertEqual([report["id"] for report in status["input"]["received_reports"]], [125, 126, 127, 128])
        self.assertEqual(status["omitted_counts"]["diary"], 1000)
        self.assertEqual(status["omitted_counts"]["received_reports"], 124)
        self.assertNotIn("private-full-history-marker", game.canonical(status))
        self.assertEqual(view, original)
        record, observer = StringIO(), StringIO()
        session = game.Session(Driver(), game.default_config("scripted"), game.Record(record), observer=observer)
        session.model("union_staff", 1, view)
        recorded = json.loads(record.getvalue())
        audited = json.loads(observer.getvalue().splitlines()[0])
        self.assertEqual(recorded["input"], view)
        self.assertNotIn("private-full-history-marker", game.canonical(audited["status"]))
        self.assertEqual(audited["status"], status)

    def test_missing_required_model_stops_before_resolution_and_battle_ignores_budget(self):
        captain = {"tick": 4, "side": 1, "ship": 1, "system": 2, "zone": 1, "ammo": 0,
                   "role": "flagship", "damage": 0, "jump_left": 0, "mission": "defend", "destination": 2,
                   "contacts": [{"id": 7001, "kind": "mobile", "side": 2, "system": 2, "zone": 1}], "messages": []}
        self.assertTrue(game.material("captain", captain, copy.deepcopy(captain)))
        config = game.default_config("openai", "fixture-model")
        config["roles"]["captain"]["max_calls"] = 0
        driver = Driver()
        calls = []

        def failure(_tier, prompt):
            calls.append(prompt)
            raise OSError("provider unavailable")

        session = game.Session(driver, config, game.Record(StringIO()), output=StringIO(), provider=failure)
        with self.assertRaisesRegex(game.SessionError, "provider failed"):
            session.local_decision("captain", 1, captain)
        self.assertEqual(len(calls), 1)
        self.assertFalse(any(call["type"] == "resolve" for call in driver.calls))

    def test_unobserved_target_and_non_jump_destination_are_rejected(self):
        view = {"side": 1, "system": 2, "zone": 1, "contacts": []}
        reply = {"course": "hold", "posture": "engage", "destination": 0, "target": 7, "reason": "Attack."}
        with self.assertRaises(game.SessionError):
            game.captain_command(1, view, reply)
        reply.update(posture="scan", target=0, destination=2)
        with self.assertRaises(game.SessionError):
            game.captain_command(1, view, reply)

    def test_deploy_mission_alias_is_accepted_and_explained_to_command_roles(self):
        game.validate_order({"squadron": 1, "mission": "deploy", "site": 2})
        game.validate_order({"ship": 1, "mission": "deploy", "site": 2}, "ship")
        with self.assertRaises(game.SessionError):
            game.validate_order({"squadron": 1, "mission": "invented-deployment", "site": 2})
        commander = {"tick": 0, "side": 1, "squadron": 1, "messages": []}
        for role, view in (("union_player", briefing()), ("league_player", briefing(2)), ("commander", commander)):
            prompt = game.prompt_for(role, view, view["side"], [])
            self.assertIn("hold/survey/mine/deploy/defend/raid/haul/withdraw/reinforce", prompt)
            self.assertIn("deploy=mine", prompt)

    def test_operational_language_reaches_roles_without_changing_legacy_prompts(self):
        staff = game.prompt_for("union_staff", briefing(), 1, [])
        player = game.prompt_for("union_player", briefing(), 1, [])
        commander = game.prompt_for("commander", commander_view(), 1, [])
        captain = game.prompt_for("captain", {"tick": 0, "side": 1, "ship": 1,
                                               "role": "flagship",
                                               "system": 1, "zone": 1,
                                               "contacts": [], "messages": []}, 1, [])
        self.assertIn("Situation, Estimate and Recommendation", staff)
        self.assertIn("command intent and constraint", player)
        self.assertIn("command intent and constraint", commander)
        self.assertIn("terse ship report", captain)
        self.assertNotIn("\nLANGUAGE:", game.prompt_for("union_staff", briefing(), 1, [], style=False))

    def test_terminal_player_orders_use_validation_diary_and_replay(self):
        self.assertEqual(game.parse_human_choice("? Where is Vale? ")["question"], "Where is Vale?")
        self.assertEqual(game.parse_human_choice("pass")["orders"], [])
        with self.assertRaises(game.SessionError):
            game.parse_human_choice("1 survey Unknown", "Survey the lead.")
        config = game.default_config("scripted", "fixture-model")
        config["roles"]["union_player"].update(provider="human", model="terminal-player", reasoning="none")
        driver, record, observer = Driver(), StringIO(), StringIO()
        session = game.Session(driver, config, game.Record(record), observer=observer,
                               output=StringIO(), input_stream=StringIO(
                                   "1 survey Kestrel; 2 survey Nadir\nCompare the sites before mining.\n"))
        session.headquarters(game.assessed_view(session.view("staff", 1), 1))
        self.assertEqual([(order["squadron"], order["mission"], order["destination"])
                          for order in driver.orders], [(1, "survey", 2), (2, "survey", 3)])
        diaries = [json.loads(row) for row in observer.getvalue().splitlines()
                   if json.loads(row)["event"] == "diary"]
        self.assertTrue(any(row["role"] == "union_player" and
                            row["reason"] == "Compare the sites before mining." for row in diaries))
        replay_driver, replay_record, replay_observer = Driver(), StringIO(), StringIO()
        replay = game.Record(replay_record, record.getvalue())
        replay_session = game.Session(replay_driver, config, replay, observer=replay_observer,
                                      output=StringIO(), input_stream=StringIO())
        replay_session.headquarters(game.assessed_view(replay_session.view("staff", 1), 1))
        replay.finish()
        self.assertEqual(record.getvalue(), replay_record.getvalue())
        self.assertEqual(observer.getvalue(), replay_observer.getvalue())

    def test_invalid_batch_clarifies_same_view_before_any_admission_and_replays(self):
        view = commander_view()
        invalid = {"orders": [{"ship": 2, "mission": "mine", "site": 2},
                              {"ship": 3, "mission": "build-anything", "site": 2}],
                   "summary": None, "reason": "Retask the squadron."}
        valid = {"orders": [{"ship": 2, "mission": "deploy", "site": 2}],
                 "summary": None, "reason": "Deploy the rig under the legal mission alias."}
        driver, record, observer, prompts = LocalDriver(), StringIO(), StringIO(), []
        responses = [invalid, valid]

        def provider(_tier, prompt):
            self.assertEqual(driver.calls, [])
            self.assertEqual(driver.state["tick"], 14)
            prompts.append(prompt)
            return json.dumps(responses.pop(0))

        config = game.default_config("openai", "fixture-model")
        recording = game.Record(record)
        session = game.Session(driver, config, recording, observer=observer, output=StringIO(), provider=provider)
        session.local_decision("commander", 1, view)
        recording.finish()
        self.assertEqual(len(prompts), 2)
        self.assertNotIn('"clarification":', prompts[0])
        self.assertIn('"clarification":', prompts[1])
        self.assertIn("No command from the rejected response was admitted", prompts[1])
        self.assertEqual([command["type"] for command in driver.calls], ["commander_order"])
        self.assertEqual(driver.calls[0]["mission"], "deploy")
        rows = [json.loads(row) for row in record.getvalue().splitlines()]
        attempts = [row for row in rows if row["event"] == "model"]
        self.assertEqual([row["input"] for row in attempts], [view, view])
        self.assertEqual({row["tick"] for row in attempts}, {14})
        self.assertEqual(len({row["projection_hash"] for row in attempts}), 1)
        self.assertEqual(sum(row["event"] == "validation" for row in rows), 1)
        diaries = [json.loads(row) for row in observer.getvalue().splitlines() if json.loads(row)["event"] == "diary"]
        self.assertEqual(diaries[0]["action"]["status"], "rejected")
        self.assertTrue(diaries[0]["action"]["clarification_requested"])
        replay_record, replay_observer = StringIO(), StringIO()

        def forbidden(_tier, _prompt):
            self.fail("clarification replay called a provider")

        replaying = game.Record(replay_record, record.getvalue())
        game.Session(LocalDriver(), config, replaying, observer=replay_observer,
                     output=StringIO(), provider=forbidden).local_decision("commander", 1, view)
        replaying.finish()
        self.assertEqual(record.getvalue(), replay_record.getvalue())
        self.assertEqual(observer.getvalue(), replay_observer.getvalue())

    def test_exhausted_clarification_never_sends_a_command_or_resolves(self):
        driver, record, observer, prompts = LocalDriver(), StringIO(), StringIO(), []

        def invalid(_tier, prompt):
            prompts.append(prompt)
            return json.dumps({"orders": [{"ship": 2, "mission": "invented", "site": 2}],
                               "summary": None, "reason": "Invalid mission."})

        session = game.Session(driver, game.default_config("openai", "fixture-model"), game.Record(record),
                               observer=observer, output=StringIO(), provider=invalid)
        with self.assertRaisesRegex(game.SessionError, "after three attempts"):
            session.local_decision("commander", 1, commander_view())
        self.assertEqual(len(prompts), 3)
        self.assertEqual(driver.calls, [])
        self.assertEqual(driver.state["tick"], 14)
        validations = [json.loads(row) for row in record.getvalue().splitlines() if json.loads(row)["event"] == "validation"]
        self.assertEqual([row["will_retry"] for row in validations], [True, True, False])

    def test_hq_and_captain_prevalidate_later_items_before_first_command(self):
        driver, responses = LocalDriver(), [
            {"advice": "Use only the authorized squadrons.", "summary": "Two squadrons available."},
            {"question": "", "orders": [{"squadron": 1, "mission": "mine", "site": 2},
                                         {"squadron": 2, "mission": "unknown", "site": 3}], "reason": "Allocate forces."},
            {"question": "", "orders": [{"squadron": 1, "mission": "mine", "site": 2}], "reason": "Use a legal mission."}]

        def hq_provider(_tier, _prompt):
            self.assertEqual(driver.calls, [])
            return json.dumps(responses.pop(0))

        session = game.Session(driver, game.default_config("openai", "fixture-model"), game.Record(StringIO()),
                               output=StringIO(), provider=hq_provider)
        session.headquarters(game.assessed_view(briefing(tick=14), 1))
        self.assertEqual(len(driver.orders), 1)
        captain = {"tick": 14, "side": 1, "ship": 2, "role": "transport", "system": 2, "zone": 1,
                   "damage": 0, "jump_left": 0, "mission": "mine", "destination": 2, "contacts": [], "messages": []}
        driver = LocalDriver()
        action = {"course": "hold", "posture": "scan", "destination": 0, "target": 0,
                  "report": "x" * 161, "reason": "Report the rig status."}
        responses = [action, {**action, "report": "Rig status confirmed locally."}]

        def captain_provider(_tier, _prompt):
            self.assertEqual(driver.calls, [])
            return json.dumps(responses.pop(0))

        game.Session(driver, game.default_config("openai", "fixture-model"), game.Record(StringIO()),
                     output=StringIO(), provider=captain_provider).local_decision("captain", 2, captain)
        self.assertEqual([command["type"] for command in driver.calls], ["captain_action", "captain_report"])

    def test_provider_failure_after_rejection_does_not_trigger_fallback(self):
        driver, calls = LocalDriver(), []

        def failing(_tier, _prompt):
            calls.append(1)
            if len(calls) == 1:
                return json.dumps({"orders": [{"ship": 2, "mission": "invalid", "site": 2}], "reason": "Try an invalid mission."})
            raise OSError("provider unavailable")

        session = game.Session(driver, game.default_config("openai", "fixture-model"), game.Record(StringIO()),
                               output=StringIO(), provider=failing)
        with self.assertRaisesRegex(game.SessionError, "provider failed"):
            session.local_decision("commander", 1, commander_view())
        self.assertEqual(len(calls), 2)
        self.assertEqual(driver.calls, [])

    def test_quiet_report_clarifies_before_any_captain_command_and_replays(self):
        captain = {"tick": 14, "side": 1, "ship": 2, "role": "transport", "system": 2, "zone": 1,
                   "damage": 0, "jump_left": 0, "mission": "mine", "destination": 2, "contacts": [], "messages": []}
        quiet = {"course": "hold", "posture": "quiet", "destination": 0, "target": 0,
                 "report": "Rig ready for deployment.", "reason": "Send the local rig status."}
        replies = [quiet, {**quiet, "posture": "scan"}]
        driver, record, observer, prompts = LocalDriver(), StringIO(), StringIO(), []

        def provider(_tier, prompt):
            self.assertEqual(driver.calls, [])
            self.assertEqual(driver.state["tick"], 14)
            prompts.append(prompt)
            return json.dumps(replies.pop(0))

        config = game.default_config("openai", "fixture-model")
        recording = game.Record(record)
        game.Session(driver, config, recording, observer=observer, output=StringIO(),
                     provider=provider).local_decision("captain", 2, captain)
        recording.finish()
        self.assertEqual(len(prompts), 2)
        self.assertIn("Quiet posture blocks same-tick radio", prompts[1])
        self.assertEqual([command["type"] for command in driver.calls], ["captain_action", "captain_report"])
        self.assertEqual(driver.calls[0]["posture"], "scan")
        rows = [json.loads(row) for row in record.getvalue().splitlines()]
        attempts = [row for row in rows if row["event"] == "model"]
        self.assertEqual([row["input"] for row in attempts], [captain, captain])
        self.assertEqual(len({row["projection_hash"] for row in attempts}), 1)
        replay_record, replay_observer = StringIO(), StringIO()

        def forbidden(_tier, _prompt):
            self.fail("quiet-report clarification replay called a provider")

        replaying = game.Record(replay_record, record.getvalue())
        game.Session(LocalDriver(), config, replaying, observer=replay_observer, output=StringIO(),
                     provider=forbidden).local_decision("captain", 2, captain)
        replaying.finish()
        self.assertEqual(record.getvalue(), replay_record.getvalue())
        self.assertEqual(observer.getvalue(), replay_observer.getvalue())

    def test_public_and_own_state_preflight_rejects_predictable_core_refusals(self):
        with self.assertRaisesRegex(game.SessionError, "frontier site"):
            game.headquarters_commands(1, briefing(), {"orders": [{"squadron": 1, "mission": "mine", "site": 1}],
                                                       "reason": "Try to mine at home."})
        with self.assertRaisesRegex(game.SessionError, "opposing home"):
            game.local_commands("commander", 1, commander_view(),
                                {"orders": [{"ship": 2, "mission": "hold", "site": 5}], "reason": "Try enemy home."})
        view = {"side": 1, "system": 1, "zone": 3, "fuel": 1, "ammo": 0,
                "contacts": [{"id": 7001, "kind": "mobile", "side": 2, "system": 1, "zone": 3}]}
        jump = {"course": "jump", "posture": "scan", "destination": 2, "target": 0, "reason": "Jump along a public route."}
        for changed_view, destination in (({**view, "zone": 1}, 2), ({**view, "fuel": 0}, 2), (view, 1), (view, 5)):
            with self.assertRaises(game.SessionError):
                game.captain_command(1, changed_view, {**jump, "destination": destination})
        with self.assertRaisesRegex(game.SessionError, "positive ammunition"):
            game.captain_command(1, view, {"course": "hold", "posture": "engage", "destination": 0,
                                           "target": 7001, "reason": "Try to fire without ammunition."})
    def test_staff_display_detail_does_not_change_decisions(self):
        outputs, records = [], []
        for detail in ("concise", "expanded"):
            visible, record = StringIO(), StringIO()
            game.Session(Driver(), game.default_config("scripted"), game.Record(record), output=visible,
                         staff_detail=detail).run(1)
            outputs.append(visible.getvalue())
            records.append(record.getvalue())
        self.assertEqual(records[0], records[1])
        self.assertNotIn("Staff alternatives:", outputs[0])
        self.assertIn("Staff alternatives:", outputs[1])


if __name__ == "__main__":
    unittest.main()
