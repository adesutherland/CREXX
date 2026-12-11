"""Correlated, replayable model effects for a headless First Prospect session."""

import argparse
from concurrent.futures import ThreadPoolExecutor, wait
import hashlib
import json
import os
from pathlib import Path
import sys
import urllib.request

from playtest_llm import GameDriver
from model_transcript import ModelTranscript


HERE = Path(__file__).resolve().parent
SHIP_NUMBERS = {"union-carrier": 1, "union-escort": 2, "union-scout": 3,
                "league-raider": 4, "league-scout": 5}
OPENING_ORDERS = ((1, "Prepare for immediate jump toward Kestrel"),
                  (2, "Protect the carrier on the Kestrel route"))
RULES = ("The First Prospect: Aster is system 1, Kestrel 2, Vey 3. A jump needs "
         "an outer-zone ship with fuel and takes eight six-hour ticks. Zone 1 is "
         "inner, zone 2 patrol, zone 3 outer. An outward course moves one zone "
         "per tick; a jump is legal only when the input says zone=3. Orders and "
         "reports arrive only through the recorded route. Radio reaches ships and "
         "headquarters in the same system on the next tick; a scout-courier must "
         "carry interstellar reports. Never order an off-system ship to radio HQ. "
         "A captain knows only its own status, delivered messages, diary and local "
         "contacts. Headquarters knows only its briefing. Do not infer a current "
         "position from an old report. Return one JSON object and no other text.")


class SessionError(ValueError):
    pass


def canonical(value):
    return json.dumps(value, sort_keys=True, ensure_ascii=False, separators=(",", ":"))


def digest(value):
    return hashlib.sha256(canonical(value).encode("utf-8")).hexdigest()[:16]


def validate_config(config):
    if config.get("version") != "SC-MODELS-1" or set(config.get("roles", {})) != {"league_commander", "captain"}:
        raise SessionError("model config needs version SC-MODELS-1 and both role tiers")
    for role, tier in config["roles"].items():
        if tier.get("provider") not in ("openai", "ollama", "deterministic"):
            raise SessionError(f"unsupported {role} provider")
        if tier["provider"] != "deterministic" and not isinstance(tier.get("model"), str):
            raise SessionError(f"{role} needs a model")
        if tier.get("reasoning") not in ("none", "low", "medium", "high", "xhigh", "max"):
            raise SessionError(f"{role} has an invalid reasoning level")
        for field, low, high in (("max_calls", 0, 32), ("max_output_tokens", 100, 2000),
                                 ("timeout_seconds", 1, 180)):
            if type(tier.get(field)) is not int or not low <= tier[field] <= high:
                raise SessionError(f"{role} has an invalid {field}")
    ships = config["roles"]["captain"].get("ships")
    if not isinstance(ships, list) or len(ships) != len(set(ships)) or not set(ships) <= set(SHIP_NUMBERS):
        raise SessionError("captain ships must be unique known ship IDs")
    return config


def prompt_for(effect):
    role = effect["role"]
    if role == "league_commander":
        instruction = ("You are Commodore Voss commanding the League. Your objective is to "
                       "prevent activation of the Kestrel monitor by tick 32. You may issue "
                       "one order to league-raider or league-scout, or none. Return JSON with "
                       "target (ship ID or 'none'), text (at most 160 characters), and reason. "
                       "A pending order is not delivered. If reporting is required at Kestrel, "
                       "direct the ship to use a scout-courier; radio alone cannot reach Vey HQ. "
                       "Think from the League briefing only.")
    elif role == "captain":
        instruction = ("You command the named ship. Follow delivered standing orders, protect "
                       "your ship when damage warrants, and conserve finite ammunition unless "
                       "the mission justifies expenditure. Return JSON with course (hold, "
                       "inward, outward, jump), posture (scan, quiet, screen, engage, evade), "
                       "destination (0 except jump), target (an identified hostile ship ID in "
                       "your same-zone contacts when engaging, otherwise 'none'), and reason "
                       "(1-240 characters). A named target that moves away will not be "
                       "silently replaced by a newly arriving enemy. "
                       "The game will reject physically invalid actions. Your diary and messages "
                       "are your own record; do not use other ships' private knowledge.")
    else:
        raise SessionError("unknown effect role")
    return RULES + "\n" + instruction + "\nTrigger: " + effect["trigger"] + "\nRole input: " + canonical(effect["input"])


def openai_response(tier, prompt):
    key = os.environ.get("OPENAI_API_KEY")
    if not key:
        raise SessionError("OPENAI_API_KEY is unavailable")
    payload = {"model": tier["model"], "input": prompt, "store": False,
               "reasoning": {"effort": tier["reasoning"]},
               "max_output_tokens": tier["max_output_tokens"],
               "text": {"format": {"type": "json_object"}}}
    request = urllib.request.Request(
        "https://api.openai.com/v1/responses", data=canonical(payload).encode("utf-8"),
        headers={"Authorization": "Bearer " + key, "Content-Type": "application/json"})
    with urllib.request.urlopen(request, timeout=tier["timeout_seconds"]) as response:
        result = json.load(response)
    if result.get("status") != "completed":
        raise SessionError("provider response did not complete")
    blocks = [item["text"] for message in result.get("output", [])
              if message.get("type") == "message" for item in message.get("content", [])
              if item.get("type") == "output_text"]
    if len(blocks) != 1:
        raise SessionError("provider did not return one text block")
    return blocks[0]


def ollama_response(tier, prompt):
    url = os.environ.get("OLLAMA_URL", "http://127.0.0.1:11434").rstrip("/") + "/api/generate"
    payload = {"model": tier["model"], "prompt": prompt, "format": "json", "stream": False,
               "options": {"num_predict": tier["max_output_tokens"]}}
    request = urllib.request.Request(url, data=canonical(payload).encode("utf-8"),
                                     headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(request, timeout=tier["timeout_seconds"]) as response:
        return json.load(response)["response"]


def call_provider(tier, prompt):
    if tier["provider"] == "openai":
        return openai_response(tier, prompt)
    if tier["provider"] == "ollama":
        return ollama_response(tier, prompt)
    raise SessionError("deterministic tier has no provider call")


def proposal_command(effect, raw):
    value = json.loads(raw)
    if not isinstance(value, dict):
        raise SessionError("model response is not a JSON object")
    if effect["role"] == "league_commander":
        target = value.get("target")
        text = value.get("text")
        if target == "none" and text == "":
            target = 0
        elif target not in ("league-raider", "league-scout") or not isinstance(text, str) or not 1 <= len(text) <= 160:
            raise SessionError("League order has invalid target or text")
        else:
            target = SHIP_NUMBERS[target]
        return {"type": "league_order", "ticket": effect["ticket"], "target": target, "text": text}
    fields = ("course", "posture", "destination", "target", "reason")
    if any(field not in value for field in fields) or type(value["destination"]) is not int or not isinstance(value["reason"], str):
        raise SessionError("captain response lacks a typed action")
    if len(value["reason"]) < 1 or len(value["reason"]) > 240:
        raise SessionError("captain reason exceeds its bound")
    target = value["target"]
    if value["posture"] == "engage":
        if not isinstance(target, str) or target not in SHIP_NUMBERS or not any(
                contact.get("id") == target and contact.get("side") not in (None, effect["input"]["side"])
                for contact in effect["input"]["contacts"]):
            raise SessionError("captain firing target is not an identified hostile contact")
        target = SHIP_NUMBERS[target]
    elif target == "none":
        target = 0
    else:
        raise SessionError("non-firing captain action names a target")
    return {"type": "captain_action", "ticket": effect["ticket"],
            "ship": SHIP_NUMBERS[effect["ship"]], "target": target,
            **{field: value[field] for field in fields if field != "target"}}


def selected_tier(effect, config, counts):
    tier = config["roles"][effect["role"]]
    identity = effect.get("ship", effect["role"])
    required = effect.get("required", False)
    if tier["provider"] == "deterministic" or (effect["role"] == "captain" and identity not in tier["ships"]):
        if required:
            raise SessionError(f"required captain decision has no model for {identity} at t{effect['input']['tick']}")
        return None
    if not required and counts.get(identity, 0) >= tier["max_calls"]:
        return None
    if not required:
        counts[identity] = counts.get(identity, 0) + 1
    return tier


def write_event(sink, event, **fields):
    row = {"event": event, **fields}
    sink.write(canonical(row) + "\n")
    sink.flush()


def expect_replay(recorded, cursor, expected, label):
    if cursor >= len(recorded) or recorded[cursor] != expected:
        raise SessionError(f"replay {label} diverged")


def run(build, config, sink, final_tick=32, replay=None, transcript=None, events_sink=None):
    config = validate_config(config)
    recorded = None if replay is None else [json.loads(line) for line in replay.splitlines()]
    cursor = 0
    counts = {}
    summary = {"requested": 0, "admitted": 0, "failed": 0, "baseline": 0, "fallback": 0}
    driver = GameDriver(build)
    observer = None if transcript is None else ModelTranscript(transcript)
    seen_reports = set()
    try:
        opening_witness = driver.witness[0] if observer is not None or events_sink is not None else None
        session = {"event": "session", "config": config, "opening_orders": OPENING_ORDERS}
        if recorded is not None:
            expect_replay(recorded, 0, json.loads(canonical(session)), "session")
            cursor = 1
        write_event(sink, "session", config=config, opening_orders=OPENING_ORDERS)
        if events_sink is not None:
            write_event(events_sink, "session", model="configured model session",
                        objective="Union activates Kestrel monitor", final_tick=final_tick)
            write_event(events_sink, "referee_tick", witness=opening_witness)
        for target, order in OPENING_ORDERS:
            if driver.command(type="order", target=target, text=order)["accepted"] != 1:
                raise SessionError("opening Union order was rejected")
        if observer is not None:
            observer.start(config, driver.state["briefing"], opening_witness, OPENING_ORDERS)
        while not driver.state["outcome"] and driver.state["briefing"]["tick"] < final_tick:
            opened = driver.command(type="open_model_tick")
            if opened["accepted"] != 1:
                raise SessionError("model tick did not open")
            tick = opened["model_effects"]["tick"]
            effects = opened["model_effects"]["effects"]
            chosen = []
            for effect in effects:
                tier = selected_tier(effect, config, counts)
                if tier is not None:
                    chosen.append((effect, tier, prompt_for(effect)))
            requests = [{"ticket": effect["ticket"], "role": effect["role"],
                         "ship": effect.get("ship"), "trigger": effect["trigger"],
                         "projection_hash": digest(effect["input"]), "prompt_hash": digest(prompt),
                         "provider": tier["provider"], "model": tier["model"]}
                        for effect, tier, prompt in chosen]
            write_event(sink, "requests", tick=tick, items=requests)
            if recorded is not None:
                expect_replay(recorded, cursor,
                              {"event": "requests", "tick": tick, "items": requests},
                              f"requests at t{tick}")
                cursor += 1
                if cursor >= len(recorded):
                    raise SessionError(f"replay results missing at t{tick}")
                previous_results = recorded[cursor]
                if previous_results.get("event") != "results" or previous_results.get("tick") != tick:
                    raise SessionError(f"replay result is missing at t{tick}")
                cursor += 1
                raw_results = {item["ticket"]: item for item in previous_results["items"]}
            else:
                executor = ThreadPoolExecutor(max_workers=max(1, len(chosen)))
                futures = {executor.submit(call_provider, tier, prompt): effect["ticket"]
                           for effect, tier, prompt in chosen}
                timeout = max((tier["timeout_seconds"] for _, tier, _ in chosen), default=0)
                completed, pending = wait(futures, timeout=timeout)
                raw_results = {}
                for future, ticket in futures.items():
                    if future in pending:
                        future.cancel()
                        raw_results[ticket] = {"ticket": ticket, "status": "timeout", "raw": ""}
                    else:
                        try:
                            raw_results[ticket] = {"ticket": ticket, "status": "ok", "raw": future.result()}
                        except Exception as error:
                            raw_results[ticket] = {"ticket": ticket, "status": "error", "raw": "",
                                                   "error": str(error)[:240]}
                executor.shutdown(wait=False, cancel_futures=True)
            results = []
            for effect, tier, prompt in chosen:
                ticket = effect["ticket"]
                result = dict(raw_results[ticket])
                try:
                    if result["status"] != "ok":
                        raise SessionError(result["status"])
                    command = proposal_command(effect, result["raw"])
                    result["proposal"] = command
                    result["accepted"] = driver.command(**command)["accepted"]
                    if result["accepted"] < 0:
                        summary["failed"] += 1
                    elif result["accepted"] == 1:
                        summary["admitted"] += 1
                except (ValueError, KeyError, TypeError) as error:
                    result["status"] = "error" if result["status"] == "ok" else result["status"]
                    result["error"] = str(error)[:240]
                    result["accepted"] = driver.command(type="cancel_effect", ticket=ticket)["accepted"]
                    summary["failed"] += 1
                results.append(result)
                summary["requested"] += 1
            write_event(sink, "results", tick=tick, items=results)
            if recorded is not None:
                expect_replay(recorded, cursor - 1,
                              {"event": "results", "tick": tick, "items": results},
                              f"admissions at t{tick}")
            result_by_ticket = {item["ticket"]: item for item in results}
            required_failed = [effect["ship"] for effect, _, _ in chosen
                               if effect.get("required") and
                               (result_by_ticket[effect["ticket"]].get("proposal") is None or
                                result_by_ticket[effect["ticket"]]["accepted"] != 1)]
            if required_failed:
                raise SessionError(f"required captain decision failed at t{tick}: {', '.join(required_failed)}")
            committed = driver.command(type="commit_model_tick")
            if committed["accepted"] != 1 or len(driver.witness) != 1:
                raise SessionError(f"model tick t{tick} did not commit")
            witness = driver.witness[0]
            for decision in witness["decisions"]:
                if decision["origin"] in ("baseline", "fallback"):
                    summary[decision["origin"]] += 1
            stamp = digest(witness)
            write_event(sink, "tick", tick=tick, witness_hash=stamp,
                        outcome=committed["outcome"], effect_admissions=witness["effect_admissions"])
            if recorded is not None:
                expect_replay(recorded, cursor,
                              {"event": "tick", "tick": tick, "witness_hash": stamp,
                               "outcome": committed["outcome"],
                               "effect_admissions": witness["effect_admissions"]},
                              f"witness at t{tick}")
                cursor += 1
            if observer is not None:
                observer.tick(tick, chosen, results, driver.state["briefing"], witness)
            if events_sink is not None:
                write_event(events_sink, "referee_tick", witness=witness)
                briefing = driver.state["briefing"]
                for report in briefing["received_reports"]:
                    if report["id"] not in seen_reports:
                        write_event(events_sink, "visible_report", tick=tick, report=report)
                        seen_reports.add(report["id"])
        result = {"tick": driver.state["briefing"]["tick"], "outcome": driver.state["outcome"], **summary}
        write_event(sink, "end", **result)
        if events_sink is not None:
            briefing = driver.state["briefing"]
            write_event(events_sink, "end", tick=result["tick"], outcome=result["outcome"],
                        received_reports=briefing["received_reports"],
                        received_messages=briefing["received_messages"])
        if recorded is not None and (cursor >= len(recorded) or recorded[cursor] != {"event": "end", **result}
                                     or cursor + 1 != len(recorded)):
            raise SessionError("replay terminal summary diverged")
        if observer is not None:
            observer.end(result)
        return result
    finally:
        driver.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", required=True, type=Path)
    parser.add_argument("--config", default=HERE / "model_session.json", type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--replay", type=Path)
    parser.add_argument("--events-out", type=Path,
                        help="write the same-session structured historian witness")
    parser.add_argument("--final-tick", type=int, default=32)
    args = parser.parse_args()
    if not 1 <= args.final_tick <= 32:
        parser.error("final tick must be 1..32")
    config = json.loads(args.config.read_text(encoding="utf-8"))
    replay = None if args.replay is None else args.replay.read_text(encoding="utf-8")
    with args.output.open("w", encoding="utf-8") as sink:
        if args.events_out is None:
            run(args.build.resolve(), config, sink, args.final_tick, replay, transcript=sys.stdout)
        else:
            with args.events_out.open("w", encoding="utf-8") as events_sink:
                run(args.build.resolve(), config, sink, args.final_tick, replay,
                    transcript=sys.stdout, events_sink=events_sink)


if __name__ == "__main__":
    try:
        main()
    except (SessionError, OSError, json.JSONDecodeError) as error:
        sys.exit(f"model session failed: {error}")
