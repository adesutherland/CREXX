"""Witnessed Union player and staff playtest over the referee's filtered line protocol."""
import argparse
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
        self.state = self._read_state()

    def _read_state(self):
        while True:
            while b"\n" in self.buffer:
                line, self.buffer = self.buffer.split(b"\n", 1)
                line = line.decode("utf-8", "replace").strip("\r")
                if line.startswith("STATE "):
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
    payload = json.dumps({"model": model, "prompt": prompt, "format": "json",
                          "stream": False, "options": {"temperature": 0.3, "num_predict": 400}}).encode()
    request = urllib.request.Request(url.rstrip("/") + "/api/generate", payload,
                                     {"Content-Type": "application/json"})
    with urllib.request.urlopen(request, timeout=180) as response:
        result = json.load(response)
    raw = result["response"]
    return raw, json.loads(raw)


def emit(event, **fields):
    print(json.dumps({"event": event, **fields}, ensure_ascii=False), flush=True)


def smoke(driver):
    initial = driver.state["briefing"]
    assert initial["tick"] == 0 and initial["side"] == 1
    assert all(ship["id"] != "league-raider" for ship in initial["ships"])
    assert driver.command(type="order", target=4, text="betray League")["accepted"] == -1
    assert driver.command(type="order", target=1, text="hold for inspection")["accepted"] == 1
    state = driver.command(type="advance", ticks=1)
    assert state["briefing"]["tick"] == 1
    assert state["briefing"]["sent_orders"][0]["status"] == "delivered"
    print("PASS: space campaign playtest protocol and filtered briefing")


def play(driver, model, url, final_tick):
    skill_path = pathlib.Path(__file__).parent / "skills/space-campaign-agents/SKILL.md"
    skill = skill_path.read_text(encoding="utf-8")
    checkpoints = [tick for tick in (0, 8, 16, 21) if tick <= final_tick]
    if final_tick not in checkpoints:
        checkpoints.append(final_tick)
    pending_staff_task = ""
    emit("session", model=model, objective="Union activates Kestrel monitor", final_tick=final_tick)
    for index, checkpoint in enumerate(checkpoints):
        current = driver.state["briefing"]["tick"]
        while current < checkpoint and not driver.state["outcome"]:
            driver.command(type="advance", ticks=min(8, checkpoint - current))
            current = driver.state["briefing"]["tick"]
        briefing = driver.state["briefing"]
        emit("visible_briefing", tick=briefing["tick"], briefing=briefing)
        if driver.state["outcome"] or briefing["tick"] >= final_tick:
            break
        staff_prompt = (skill + "\nRole: Union staff adviser. You see only this briefing. "
                        "Return exactly the adviser JSON shape. When a staff task is present, answer it "
                        "specifically in task_answer using only the briefing and public rules. "
                        "An old report is not a current position.\nStaff task: " + json.dumps(pending_staff_task)
                        + "\nBriefing: " + json.dumps(briefing))
        emit("staff_prompt", tick=briefing["tick"], prompt=staff_prompt)
        staff_raw, advice = generate(model, staff_prompt, url)
        if not isinstance(advice, dict):
            raise ValueError(f"staff response is not an object: {staff_raw}")
        if pending_staff_task and not advice.get("task_answer"):
            emit("model_error", tick=briefing["tick"], reason="staff omitted task answer; requesting correction")
            correction = (staff_prompt + "\nYour previous JSON omitted task_answer. "
                          "Return the full adviser JSON with a specific task_answer. Previous: " + staff_raw)
            emit("staff_prompt", tick=briefing["tick"], prompt=correction)
            staff_raw, advice = generate(model, correction, url)
        if pending_staff_task and not advice.get("task_answer"):
            emit("model_error", tick=briefing["tick"], reason="staff task remained unanswered")
        pending_staff_task = ""
        if not isinstance(advice.get("summary"), str) or not isinstance(advice.get("advice"), str):
            raise ValueError(f"staff JSON lacks summary/advice: {staff_raw}")
        emit("staff_response", tick=briefing["tick"], raw=staff_raw)
        player_prompt = (skill + "\nRole: Union player. You see only this briefing and your adviser's "
                         "recommendation. Return JSON with reason, orders, and messages keys. "
                         "Use empty arrays for no actions. You may ask your staff one question with "
                         "staff_task; on the first review, ask about courier timing. "
                         + ("This is the final staff review; leave staff_task empty. " if index + 1 == len(checkpoints) - 1 else "") +
                         "Aster is System 1 and Kestrel is System 2.\nBriefing: "
                         + json.dumps(briefing) + "\nAdviser: " + json.dumps(advice))
        emit("player_prompt", tick=briefing["tick"], prompt=player_prompt)
        player_raw, choice = generate(model, player_prompt, url)
        emit("player_response", tick=briefing["tick"], raw=player_raw)
        if not isinstance(choice, dict) or not isinstance(choice.get("orders"), list) or not isinstance(choice.get("messages", []), list):
            emit("model_error", tick=briefing["tick"], reason="invalid player action arrays; no action submitted")
            continue
        messages = choice.get("messages", [])
        if len(choice["orders"]) > 3 or len(messages) > 1:
            emit("model_error", tick=briefing["tick"], reason="player exceeded review action limit; no action submitted")
            continue
        staff_task = choice.get("staff_task", "")
        if isinstance(staff_task, str) and len(staff_task) <= 160:
            if staff_task and index + 1 < len(checkpoints) - 1:
                pending_staff_task = staff_task
                emit("staff_task", tick=briefing["tick"], task=staff_task)
            elif staff_task:
                emit("model_error", tick=briefing["tick"], reason="no later staff review; task refused")
        elif staff_task:
            emit("model_error", tick=briefing["tick"], reason="invalid staff task; task refused")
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
                driver.command(type="advance", ticks=step)
    briefing = driver.state["briefing"]
    emit("end", tick=briefing["tick"], outcome=driver.state["outcome"],
         received_reports=briefing["received_reports"], received_messages=briefing["received_messages"])


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", type=pathlib.Path, required=True)
    parser.add_argument("--model", default="gemma4:latest")
    parser.add_argument("--ollama-url", default="http://127.0.0.1:11434")
    parser.add_argument("--final-tick", type=int, default=22)
    parser.add_argument("--smoke", action="store_true")
    args = parser.parse_args()
    if args.final_tick < 1 or args.final_tick > 32:
        parser.error("--final-tick must be between 1 and 32")
    driver = GameDriver(args.build.resolve())
    try:
        if args.smoke:
            smoke(driver)
        else:
            play(driver, args.model, args.ollama_url, args.final_tick)
    finally:
        driver.close()


if __name__ == "__main__":
    try:
        main()
    except (AssertionError, ValueError, RuntimeError, TimeoutError, urllib.error.URLError) as exc:
        print(f"PLAYTEST FAILED: {exc}", file=sys.stderr)
        raise SystemExit(1) from exc
