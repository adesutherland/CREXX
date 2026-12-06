"""Witnessed Union player and staff playtest over the referee's filtered line protocol."""
import argparse
from contextlib import redirect_stdout
from io import StringIO
import json
import os
import pathlib
import pty
import select
import subprocess
import sys
import urllib.error
import urllib.request


class GameDriver:
    def __init__(self, build):
        example = build / "examples/ui/space-campaign"
        binary = build / "bin"
        self.master, slave = pty.openpty()
        self.process = subprocess.Popen(
            [str(binary / "rxvm"), str(example / "space_campaign_playtest"),
             str(example / "space_campaign_simulation"), str(example / "space_campaign"),
             str(binary / "library")],
            stdin=subprocess.PIPE, stdout=slave, stderr=slave, cwd=build,
        )
        os.close(slave)
        self.buffer = b""
        self.witness = []
        self._pending_witness = []
        self.state = self._read_state()

    def _read_state(self):
        while True:
            while b"\n" in self.buffer:
                line, self.buffer = self.buffer.split(b"\n", 1)
                line = line.decode("utf-8", "replace").strip("\r")
                if line.startswith("WITNESS "):
                    self._pending_witness.append(json.loads(line[8:]))
                    continue
                if line.startswith("STATE "):
                    self.witness = self._pending_witness
                    self._pending_witness = []
                    return json.loads(line[6:])
                if line:
                    raise RuntimeError(f"unexpected referee output: {line}")
            ready, _, _ = select.select([self.master], [], [], 20)
            if not ready:
                raise TimeoutError("referee did not answer within 20 seconds")
            try:
                chunk = os.read(self.master, 65536)
            except OSError as exc:
                raise RuntimeError(f"referee closed before STATE: {exc}") from exc
            if not chunk:
                raise RuntimeError("referee closed before STATE")
            self.buffer += chunk

    def command(self, **command):
        self.process.stdin.write((json.dumps(command) + "\n").encode())
        self.process.stdin.flush()
        self.state = self._read_state()
        return self.state

    def close(self):
        if self.process.poll() is None:
            try:
                self.process.stdin.write(b'{"type":"quit"}\n')
                self.process.stdin.flush()
                self.process.wait(timeout=5)
            except (BrokenPipeError, subprocess.TimeoutExpired):
                self.process.kill()
                self.process.wait()
        self.process.stdin.close()
        os.close(self.master)


def generate(model, prompt, url):
    if MODEL_PROVIDER == "openai":
        from model_session import openai_response
        raw = openai_response({"model": model, "reasoning": MODEL_REASONING,
                               "max_output_tokens": 1500, "timeout_seconds": 180}, prompt)
        return raw, json.loads(raw)
    payload = json.dumps({"model": model, "prompt": prompt, "format": "json",
                          "stream": False, "options": {"temperature": 0.3, "num_predict": 400}}).encode()
    request = urllib.request.Request(url.rstrip("/") + "/api/generate", payload,
                                     {"Content-Type": "application/json"})
    with urllib.request.urlopen(request, timeout=180) as response:
        result = json.load(response)
    raw = result["response"]
    return raw, json.loads(raw)


JSONL_OUTPUT = False
EVENT_SINK = None
ORDER_STATUS_OUTPUT = {}
PLAYER_VIEW_OUTPUT = False
MODEL_PROVIDER = "ollama"
MODEL_REASONING = "medium"


def player_board(briefing):
    """Render only the side's received disposition; never consult the witness."""
    systems = {1: "Aster", 2: "Kestrel", 3: "Vey"}
    zones = {1: "inner", 2: "patrol", 3: "outer"}
    tick = briefing["tick"]
    rows = [f"UNION DISPOSITION — t{tick} (each tick is six hours)",
            "  Route: Aster ⇄ Kestrel ⇄ Vey",
            "  Positions below are last reports, not current tracking."]
    friendly = {"union-carrier", "union-escort", "union-scout"}
    for ship in briefing["ships"]:
        seen = ship["observed_tick"]
        received = ship.get("received_tick", seen)
        position = f"{systems.get(ship['system'], 'system ' + str(ship['system']))}/{zones.get(ship['zone'], 'zone ' + str(ship['zone']))}"
        label = "Friendly" if ship["id"] in friendly else "Contact"
        row = (f"  {label} {ship.get('name', ship['id'])}: last reported {position} "
               f"at t{seen}; received t{received}; age {tick - seen} ticks")
        if ship["id"] in friendly:
            row += f"; last fuel {ship['fuel']}, ammo {ship['ammo']}, damage {ship['damage']}"
        rows.append(row)
    for order in briefing["sent_orders"]:
        rows.append(f"  Order #{order['id']} to {order['target']}: {order['status']} "
                    f"(sent t{order['sent_tick']})")
    if not briefing["received_reports"]:
        rows.append("  No reports have reached headquarters.")
    return "\n".join(rows)


class Tee:
    def __init__(self, visible, record):
        self.visible = visible
        self.record = record

    def write(self, text):
        self.record.write(text)
        return self.visible.write(text)

    def flush(self):
        self.record.flush()
        self.visible.flush()


def emit(event, **fields):
    record = {"event": event, **fields}
    if EVENT_SINK is not None:
        EVENT_SINK.write(json.dumps(record, ensure_ascii=False) + "\n")
        EVENT_SINK.flush()

    def single_line(value):
        separators = "\r\n\v\f\x1c\x1d\x1e\x85\u2028\u2029"
        return str(value).replace("\\", "\\\\").translate(
            {ord(separator): "\\n" for separator in separators})

    if JSONL_OUTPUT:
        print(json.dumps(record, ensure_ascii=False), flush=True)
        return
    if PLAYER_VIEW_OUTPUT and event == "referee_tick":
        return
    if event == "session":
        print(f"The First Prospect — witnessed playtest ({single_line(fields['model'])})")
    elif event == "referee_tick":
        witness = fields["witness"]
        truth = witness["truth"]
        names = {1: "Aster", 2: "Kestrel", 3: "Vey"}
        zones = {1: "inner", 2: "patrol", 3: "outer"}
        ships = []
        for ship in truth["ships"]:
            position = f"{names[ship['system']]}/{zones[ship['zone']]}"
            if ship["jump_left"]:
                position += f" jump:{ship['jump_left']}"
            ships.append(f"{ship['id']} {position} fuel:{ship['fuel']} ammo:{ship['ammo']} damage:{ship['damage']}")
        print(f"Referee t{truth['tick']}: assembly {truth['assembly']}/8; " + "; ".join(ships))
        if truth["tick"] == 0:
            for formation in truth["formations"]:
                commander = formation["commander"]
                adviser = formation["adviser"]
                print(f"  Formation {single_line(formation['id'])}: {single_line(formation['name'])} — "
                      f"{single_line(commander['rank'])} {single_line(commander['name'])} "
                      f"({single_line(commander['id'])}); staff {single_line(adviser['rank'])} "
                      f"{single_line(adviser['name'])} ({single_line(adviser['id'])})")
            for ship in truth["ships"]:
                captain = ship["captain"]
                print(f"  Vessel {single_line(ship['id'])}: {single_line(ship['name'])} — "
                      f"{single_line(captain['rank'])} {single_line(captain['name'])} "
                      f"({single_line(captain['id'])}) "
                      f"({single_line(ship['formation_id'])})")
        for decision in witness["decisions"]:
            print(f"  {single_line(decision['ship'])} ({single_line(decision['name'])}): "
                  f"{single_line(decision['course'])}/{single_line(decision['posture'])} — "
                  f"{single_line(decision['reason'])} [origin={single_line(decision['origin'])}]")
        for order in witness["orders"]:
            key = (order["side"], order["id"])
            if ORDER_STATUS_OUTPUT.get(key) == order["status"]:
                continue
            ORDER_STATUS_OUTPUT[key] = order["status"]
            side = "Union" if order["side"] == 1 else "League"
            order_text = single_line(json.dumps(order["text"], ensure_ascii=False)).replace(";", "\\u003b")
            print(f"  Observer order t{truth['tick']}: {side} #{order['id']} to "
                  f"{single_line(order['target'])} ({single_line(order['target_name'])}) — "
                  f"{single_line(order['status'])}; sent t{order['sent_tick']}; "
                  f"text={order_text}")
        for event_record in witness["service"]:
            print(f"  Service t{event_record['tick']}: {single_line(event_record['officer_id'])} "
                  f"aboard {single_line(event_record['ship'] or 'headquarters')} "
                  f"{single_line(event_record['kind'])} — {single_line(event_record['text'])}")
    elif event == "visible_briefing":
        briefing = fields["briefing"]
        if PLAYER_VIEW_OUTPUT:
            print(player_board(briefing))
        else:
            ships = ", ".join(f"{ship['id']} system {ship['system']}/zone {ship['zone']} (seen t{ship['observed_tick']})"
                              for ship in briefing["ships"])
            print(f"Union briefing t{fields['tick']}: {ships}; reports received: {len(briefing['received_reports'])}")
        formation = briefing["formation"]
        adviser = formation["adviser"]
        print(f"  Command: {single_line(formation['name'])}; "
              f"{single_line(formation['commander']['rank'])} "
              f"{single_line(formation['commander']['name'])}; staff "
              f"{single_line(adviser['rank'])} {single_line(adviser['name'])}")
        if not PLAYER_VIEW_OUTPUT:
            for order in briefing["sent_orders"]:
                print(f"  HQ order {order['id']} to {order['target']}: {order['status']} (sent t{order['sent_tick']})")
    elif event == "visible_report":
        report = fields["report"]
        print(f"  Received report: {single_line(report['text'])} (seen t{report['observed_tick']}, "
              f"sent t{report['dispatched_tick']}, received t{report['received_tick']})")
    elif event == "staff_response":
        reply = json.loads(fields["raw"])
        officer = fields["officer"]
        print(f"Staff t{fields['tick']} — {single_line(officer['rank'])} "
              f"{single_line(officer['name'])} ({single_line(officer['id'])}): "
              f"{single_line(reply.get('summary', ''))} "
              f"Advice: {single_line(reply.get('advice', ''))}")
        if reply.get("task_answer"):
            print(f"  Task answer: {single_line(reply['task_answer'])}")
    elif event == "player_response":
        reply = json.loads(fields["raw"])
        headquarters = fields["headquarters"]
        heading = f"Player t{fields['tick']} — Union HQ ({single_line(headquarters['id'])}): "
        print(heading + single_line(reply.get('reason', '')) if isinstance(reply, dict)
              else heading + single_line(reply))
        if isinstance(reply, dict):
            for kind in ("orders", "messages"):
                proposals = reply.get(kind)
                if isinstance(proposals, list):
                    for proposal in proposals:
                        print(f"  Proposed {kind[:-1]}: {single_line(proposal)}")
    elif event == "staff_task":
        print(f"  Player asks staff at t{fields['tick']}: {single_line(fields['task'])}")
    elif event == "admission":
        kind = fields["kind"]
        status = "refused"
        if fields["accepted"] == 1:
            records = fields["sent_orders"] if kind == "order" else fields["sent_messages"]
            status = records[-1]["status"] if records else "accepted"
        prefix = "  Order desk" if PLAYER_VIEW_OUTPUT else "  Referee admission"
        print(f"{prefix} t{fields['tick']}: {kind} to "
              f"{single_line(fields['proposal']['target'])} — {status}")
    elif event == "model_error":
        print(f"  Model response issue at t{fields['tick']}: {single_line(fields['reason'])}")
    elif event == "end":
        print(f"End t{fields['tick']}: {fields['outcome'] or 'unfinished'}; "
              f"{len(fields['received_reports'])} reports reached Union HQ")
    if PLAYER_VIEW_OUTPUT:
        sys.stdout.flush()


def smoke(driver, build):
    initial = driver.state["briefing"]
    scenario = json.loads((pathlib.Path(__file__).parent / "first-prospect.json").read_text(encoding="utf-8"))
    scenario_ships = {ship["id"]: ship for ship in scenario["ships"]}
    scenario_formations = {side["formation"]["id"]: side["formation"] for side in scenario["sides"]}
    truth = driver.witness[0]["truth"]
    for ship in truth["ships"]:
        expected = scenario_ships[ship["id"]]
        assert ship["name"] == expected["name"]
        assert ship["captain"] == expected["captain"]
        assert ship["formation_id"] == expected["formation"]
    for formation in truth["formations"]:
        assert formation == scenario_formations[formation["id"]]
    assert initial["formation"]["name"] == "Vale Squadron"
    assert initial["formation"]["adviser"]["rank"] == "Commander"
    assert initial["formation"]["adviser"]["id"] == "officer-002"
    assert initial["ships"][0]["name"] == "UCS Resolute"
    assert initial["tick"] == 0 and initial["side"] == 1
    assert all(ship["id"] != "league-raider" for ship in initial["ships"])
    assert "truth" not in driver.state and "decisions" not in driver.state
    assert driver.witness[0]["truth"]["ships"][3]["id"] == "league-raider"
    assert driver.witness[0]["truth"]["ships"][3]["name"] == "LCS Talon"
    assert driver.command(type="order", target=4, text="betray League")["accepted"] == -1
    assert driver.command(type="order", target=1, text="hold for inspection")["accepted"] == 1
    state = driver.command(type="advance", ticks=1)
    assert len(driver.witness) == 1 and driver.witness[0]["truth"]["tick"] == 1
    assert any(order["side"] == 2 and order["target_name"] == "LCS Talon"
               for order in driver.witness[0]["orders"])
    assert all(decision["origin"] == "baseline" for decision in driver.witness[0]["decisions"])
    assert any(event["officer_id"] == "officer-003"
               for event in driver.witness[0]["service"])
    assert any(event["kind"] == "order_issued" and event["tick"] == 0
               and event["officer_id"] == "headquarters-union"
               for event in driver.witness[0]["service"])
    assert len({event["id"] for event in driver.witness[0]["service"]}) == len(driver.witness[0]["service"])
    issued = next(event for event in driver.witness[0]["service"]
                  if event["kind"] == "order_issued" and event["officer_id"] == "headquarters-union")
    received = next(event for event in driver.witness[0]["service"]
                    if event["kind"] == "received_order" and event["ship"] == "union-carrier")
    decision = next(event for event in driver.witness[0]["service"]
                    if event["kind"] == "decision" and event["ship"] == "union-carrier")
    assert received["parent_id"] == issued["id"] and decision["parent_id"] == received["id"]
    assert received["sent_tick"] == 0 and received["received_tick"] == 1
    assert "parent_id" not in json.dumps(state["briefing"])
    assert state["briefing"]["tick"] == 1
    assert state["briefing"]["sent_orders"][0]["status"] == "delivered"
    fresh = GameDriver(build)
    try:
        while fresh.state["briefing"]["tick"] < 24:
            ticks = min(8, 24 - fresh.state["briefing"]["tick"])
            fresh.command(type="advance", ticks=ticks)
        state = fresh.command(type="advance", ticks=8)
        assert state["outcome"] == "union" and state["briefing"]["tick"] == 25
        assert len(fresh.witness) == 1 and fresh.witness[0]["truth"]["tick"] == 25
        assert fresh.command(type="advance", ticks=8)["accepted"] == -1
        assert not fresh.witness
    finally:
        fresh.close()
    combat = GameDriver(build)
    try:
        assert combat.command(type="order", target=2, text="Hold at Aster")["accepted"] == 1
        service = []
        while combat.state["briefing"]["tick"] < 21:
            combat.command(type="advance", ticks=min(8, 21 - combat.state["briefing"]["tick"]))
            service.extend(event for witness in combat.witness for event in witness["service"])
        by_id = {event["id"]: event for event in service}
        shot = next(event for event in service if event["kind"] == "fire" and event["tick"] == 15)
        damage = next(event for event in service if event["kind"] == "damage" and event["tick"] == 15)
        setback = next(event for event in service if event["kind"] == "assembly_setback")
        assert shot["target"] == "union-carrier" and by_id[shot["parent_id"]]["kind"] == "decision"
        assert damage["parent_id"] == shot["id"] and setback["parent_id"] == damage["id"]
        report = next(event for event in service if event["kind"] == "report_received"
                      and event["target"] == "union-carrier" and event["observed_tick"] == 11)
        assert (report["reported_system"], report["reported_zone"]) == (2, 3)
        assert (report["sent_tick"], report["received_tick"]) == (12, 21)
    finally:
        combat.close()
    print("PASS: space campaign playtest protocol and filtered briefing")


def play(driver, model, url, final_tick, pause_at_decisions=False):
    ORDER_STATUS_OUTPUT.clear()
    skill_path = pathlib.Path(__file__).parent / "skills/space-campaign-agents/SKILL.md"
    skill = skill_path.read_text(encoding="utf-8")
    checkpoints = [tick for tick in (0, 8, 16, 21) if tick <= final_tick]
    if final_tick not in checkpoints:
        checkpoints.append(final_tick)
    seen_reports = set()
    emit("session", model=model, objective="Union activates Kestrel monitor", final_tick=final_tick)
    for witness in driver.witness:
        emit("referee_tick", witness=witness)

    def advance(ticks):
        driver.command(type="advance", ticks=ticks)
        for witness in driver.witness:
            emit("referee_tick", witness=witness)

    for index, checkpoint in enumerate(checkpoints):
        current = driver.state["briefing"]["tick"]
        while current < checkpoint and not driver.state["outcome"]:
            advance(min(8, checkpoint - current))
            current = driver.state["briefing"]["tick"]
        briefing = driver.state["briefing"]
        emit("visible_briefing", tick=briefing["tick"], briefing=briefing)
        for report in briefing["received_reports"]:
            if report["id"] not in seen_reports:
                emit("visible_report", tick=briefing["tick"], report=report)
                seen_reports.add(report["id"])
        if driver.state["outcome"] or briefing["tick"] >= final_tick:
            break
        if pause_at_decisions:
            input("Press Enter to watch this decision... ")
        officer = briefing["formation"]["adviser"]
        headquarters = briefing.get("headquarters", {"id": "headquarters-union"})
        board = player_board(briefing)

        def ask_staff(task):
            prompt = (skill + "\nRole: Union staff adviser " + officer["rank"] + " " + officer["name"] +
                      ". You see only this briefing. Return exactly the adviser JSON shape. "
                      "If there is a staff task, answer it specifically in task_answer using only "
                      "the briefing and public rules. Read the disposition board before writing: "
                      "copy its last-reported ship locations exactly and do not substitute a "
                      "plausible route or current position. An old report is not current tracking.\n"
                      "Disposition board:\n" + board + "\nStaff task: " + json.dumps(task)
                      + "\nBriefing JSON: " + json.dumps(briefing))
            emit("staff_prompt", tick=briefing["tick"], prompt=prompt)
            raw, reply = generate(model, prompt, url)
            if not isinstance(reply, dict):
                raise ValueError(f"staff response is not an object: {raw}")
            if task and not reply.get("task_answer"):
                emit("model_error", tick=briefing["tick"], reason="staff omitted task answer; requesting correction")
                correction = (prompt + "\nYour previous JSON omitted task_answer. "
                              "Return the full adviser JSON with a specific task_answer. Previous: " + raw)
                emit("staff_prompt", tick=briefing["tick"], prompt=correction)
                raw, reply = generate(model, correction, url)
            if not isinstance(reply, dict) or not isinstance(reply.get("summary"), str) or not isinstance(reply.get("advice"), str):
                raise ValueError(f"staff JSON lacks summary/advice: {raw}")
            if task and not isinstance(reply.get("task_answer"), str):
                raise ValueError(f"staff left question unanswered: {raw}")
            if task and not reply["task_answer"].strip():
                raise ValueError(f"staff left question unanswered: {raw}")
            emit("staff_response", tick=briefing["tick"], raw=raw, officer=officer)
            return reply

        advice = ask_staff("")
        player_prompt = (skill + "\nRole: Union player at headquarters " + headquarters["id"] +
                         ". You see only this briefing and your adviser's recommendation. "
                         "Return JSON with reason, orders, messages, and staff_task. "
                         "You may ask one staff question now. If asking, put the question in "
                         "staff_task and leave orders/messages empty; you will receive the answer "
                         "before making this decision. On the first review, ask about courier timing. "
                         "Otherwise leave staff_task empty and decide now. "
                         "Use the board as the location authority; check staff claims against it. "
                         "Aster is System 1 and Kestrel is System 2.\nDisposition board:\n" + board
                         + "\nBriefing JSON: " + json.dumps(briefing) + "\nAdviser: " + json.dumps(advice))
        emit("player_prompt", tick=briefing["tick"], prompt=player_prompt)
        player_raw, choice = generate(model, player_prompt, url)
        staff_task = choice.get("staff_task", "") if isinstance(choice, dict) else ""
        if staff_task:
            if not isinstance(staff_task, str) or len(staff_task) > 160:
                raise ValueError("invalid player staff question")
            emit("staff_task", tick=briefing["tick"], task=staff_task)
            answer = ask_staff(staff_task)
            player_prompt = (player_prompt + "\nYou asked: " + json.dumps(staff_task) +
                             "\nStaff follow-up: " + json.dumps(answer) +
                             "\nDecide now. Return reason, orders and messages; leave staff_task empty.")
            emit("player_prompt", tick=briefing["tick"], prompt=player_prompt)
            player_raw, choice = generate(model, player_prompt, url)
            if not isinstance(choice, dict) or choice.get("staff_task"):
                raise ValueError("player did not make a final decision after staff reply")
        emit("player_response", tick=briefing["tick"], raw=player_raw, headquarters=headquarters)
        if not isinstance(choice, dict) or not isinstance(choice.get("orders"), list) or not isinstance(choice.get("messages", []), list):
            emit("model_error", tick=briefing["tick"], reason="invalid player action arrays; no action submitted")
            continue
        messages = choice.get("messages", [])
        if len(choice["orders"]) > 3 or len(messages) > 1:
            emit("model_error", tick=briefing["tick"], reason="player exceeded review action limit; no action submitted")
            continue
        target_ids = {"union-carrier": 1, "union-escort": 2, "union-scout": 3}
        for kind, entries in (("order", choice["orders"]), ("message", messages)):
            for entry in entries:
                if not isinstance(entry, dict) or not isinstance(entry.get("text"), str):
                    emit("model_error", tick=briefing["tick"], reason=f"invalid {kind} proposal; entry refused", proposal=entry)
                    continue
                target = entry.get("target")
                if isinstance(target, str):
                    target = target_ids.get(target, 0)
                if type(target) is not int or target < 1 or target > 3:
                    emit("model_error", tick=briefing["tick"], reason=f"unknown friendly target; {kind} refused", proposal=entry)
                    continue
                state = driver.command(type=kind, target=target, text=entry["text"])
                emit("admission", tick=briefing["tick"], kind=kind, proposal=entry,
                     resolved_target=target,
                     accepted=state["accepted"], sent_orders=state["briefing"]["sent_orders"],
                     sent_messages=state["briefing"]["sent_messages"])
        if index + 1 < len(checkpoints):
            target_tick = checkpoints[index + 1]
            while driver.state["briefing"]["tick"] < target_tick and not driver.state["outcome"]:
                step = min(8, target_tick - driver.state["briefing"]["tick"])
                advance(step)
    briefing = driver.state["briefing"]
    emit("end", tick=briefing["tick"], outcome=driver.state["outcome"],
         received_reports=briefing["received_reports"], received_messages=briefing["received_messages"])


def main():
    global JSONL_OUTPUT, EVENT_SINK, PLAYER_VIEW_OUTPUT, MODEL_PROVIDER, MODEL_REASONING
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", type=pathlib.Path, required=True)
    parser.add_argument("--model", default="gemma4:latest")
    parser.add_argument("--provider", choices=("ollama", "openai"), default="ollama")
    parser.add_argument("--reasoning", choices=("none", "low", "medium", "high", "xhigh", "max"),
                        default="medium", help="OpenAI model reasoning level")
    parser.add_argument("--ollama-url", default="http://127.0.0.1:11434")
    parser.add_argument("--final-tick", type=int, default=32)
    parser.add_argument("--smoke", action="store_true")
    parser.add_argument("--jsonl", action="store_true", help="emit full structured events and prompts")
    parser.add_argument("--player-view", action="store_true",
                        help="stream only the board, staff dialogue and actions visible to the Union player")
    parser.add_argument("--pause-at-decisions", action="store_true",
                        help="wait for Enter at each player decision in --player-view")
    parser.add_argument("--events-out", type=pathlib.Path,
                        help="write structured witness events alongside the readable playtest")
    parser.add_argument("--history", action="store_true", help="write a postgame historian review after the outcome")
    parser.add_argument("--history-out", type=pathlib.Path, help="Markdown destination for --history")
    args = parser.parse_args()
    JSONL_OUTPUT = args.jsonl
    PLAYER_VIEW_OUTPUT = args.player_view
    MODEL_PROVIDER = args.provider
    MODEL_REASONING = args.reasoning
    if args.player_view and (args.smoke or args.jsonl or args.history):
        parser.error("--player-view requires the live playtest without --smoke, --jsonl or --history")
    if args.player_view and not args.events_out:
        parser.error("--player-view requires --events-out for the separate complete audit record")
    if args.pause_at_decisions and (not args.player_view or not sys.stdin.isatty()):
        parser.error("--pause-at-decisions requires --player-view and an interactive terminal")
    if args.history and (args.smoke or args.jsonl):
        parser.error("--history requires the completed readable playtest path")
    if args.history_out and not args.history:
        parser.error("--history-out requires --history")
    if args.final_tick < 1 or args.final_tick > 32:
        parser.error("--final-tick must be between 1 and 32")
    if args.events_out:
        EVENT_SINK = args.events_out.open("w", encoding="utf-8")
    driver = GameDriver(args.build.resolve())
    try:
        if args.smoke:
            smoke(driver, args.build.resolve())
        elif args.history:
            from historical_review import local_model_call, render_review, review_campaign
            record = StringIO()
            with redirect_stdout(Tee(sys.stdout, record)):
                play(driver, args.model, args.ollama_url, args.final_tick)
            evidence, draft, revision = review_campaign(
                record.getvalue(), local_model_call(args.model, args.ollama_url))
            history = render_review(evidence, draft, revision, args.model)
            if args.history_out:
                args.history_out.write_text(history, encoding="utf-8")
                print(f"Historical review: {args.history_out}")
            else:
                print(history)
        else:
            play(driver, args.model, args.ollama_url, args.final_tick,
                 pause_at_decisions=args.pause_at_decisions)
    finally:
        driver.close()
        if EVENT_SINK is not None:
            EVENT_SINK.close()
            EVENT_SINK = None


if __name__ == "__main__":
    try:
        main()
    except (AssertionError, ValueError, RuntimeError, TimeoutError, OSError, urllib.error.URLError) as exc:
        print(f"PLAYTEST FAILED: {exc}", file=sys.stderr)
        raise SystemExit(1) from exc
