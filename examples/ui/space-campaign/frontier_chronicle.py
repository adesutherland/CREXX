"""Observer-only source preparation and claim audit for The Three Claims.

SC-FRONTIER-1 is a game-owned JSONL journal, not an active-role input.  Its six
record types are session, role_view, diary, report, closed_tick and end.  A
closed_tick contains the authoritative `truth` and optional new `events`.
Reports are receipt records; views name the reports actually available to one
role, and a diary cites its immutable view.  A view may retain an explicitly
bounded status summary and original projection hash; absent details must be
reviewed in the private replay rather than reconstructed from that summary.
A checksum detects changed input;
it does not authenticate a separately edited journal.

`prepare` makes bounded source episodes.  A historian first reviews these,
then writes bounded chapter summaries, then synthesizes the final history.
`synthesize` audits those reviews and makes a small final-stage packet.  `audit`
checks the resulting exact claims and renders the account.  Free prose always
needs human source review: exact-value checks cannot establish every inference.
"""

import argparse
from collections import defaultdict
from dataclasses import dataclass
import hashlib
import json
from pathlib import Path
import re


SCHEMA = "SC-FRONTIER-1"
HORIZON = 100
EPISODE_CHARS = 12000
NOTE_CHARS = 5000
FINAL_PACKET_CHARS = 20000
SIDES = (1, 2)
REF = re.compile(r"\[([A-Z][A-Za-z0-9_.:@-]*)\]")
IDENTIFIER = re.compile(r"[A-Za-z0-9_.:@-]+\Z")
FORBIDDEN_VIEW_KEYS = {"truth", "referee_truth", "observer_truth", "witness"}


class ChronicleError(ValueError):
    """An observer source, chronology or cited claim violates its contract."""


@dataclass(frozen=True)
class Chronicle:
    checksum: str
    session: dict
    ticks: dict
    reports: dict
    views: dict
    diaries: dict
    events: dict
    sources: dict
    end: dict | None

    @property
    def last_tick(self):
        return max(self.ticks)

    @property
    def outcome(self):
        return self.end["outcome"] if self.end else "unfinished"


def _json(value):
    return json.dumps(value, ensure_ascii=False, sort_keys=True, separators=(",", ":"))


def _integer(value, label, minimum=0):
    if type(value) is not int or value < minimum:
        raise ChronicleError(f"{label} must be an integer >= {minimum}")
    return value


def _text(value, label, limit=12000, empty=False):
    if not isinstance(value, str) or len(value) > limit or (not empty and not value.strip()):
        raise ChronicleError(f"{label} must be {'a bounded' if empty else 'a nonempty bounded'} string")
    return value


def _side(value):
    side = {"union": 1, "league": 2}.get(value, value) if isinstance(value, (str, int)) else None
    if type(side) is not int or side not in SIDES:
        raise ChronicleError("role/report side must be Union/1 or League/2")
    return side


def _ref(value, prefix):
    if type(value) is int:
        _integer(value, f"{prefix} ID", 1)
        return f"{prefix}{value}"
    if not isinstance(value, str) or not IDENTIFIER.fullmatch(value):
        raise ChronicleError(f"invalid {prefix} source ID")
    return value if value.startswith(prefix) else prefix + value


def _refs(value, prefix, label):
    if not isinstance(value, list):
        raise ChronicleError(f"{label} must be a list")
    result = [_ref(item, prefix) for item in value]
    if len(result) != len(set(result)):
        raise ChronicleError(f"{label} repeats a source")
    return result


def _strings(value, label):
    if not isinstance(value, list) or any(not isinstance(item, str) or len(item) > 3000 for item in value):
        raise ChronicleError(f"{label} must be a bounded string list")
    return value


def _identity(value, label):
    if type(value) is int:
        return _integer(value, label, 1)
    return _text(value, label, 300)


def _action(value):
    if not isinstance(value, (dict, str)) or not value or len(_json(value)) > 12000:
        raise ChronicleError("diary action must be bounded structured JSON or nonempty text")
    return value


def _excerpt(value, limit):
    return (value if isinstance(value, str) else _json(value))[:limit]


def _scores(value, label):
    if not isinstance(value, list) or len(value) != 2:
        raise ChronicleError(f"{label} must contain two integers")
    return [_integer(item, label) for item in value]


def _display_score(record, expected):
    if "scores" in record and _scores(record["scores"], "display scores") != expected:
        raise ChronicleError("display scores disagree with authoritative scores")
    if "score" not in record:
        return
    score = record["score"]
    if isinstance(score, list):
        actual = _scores(score, "display score")
    elif isinstance(score, dict) and set(score) == {"union", "league"}:
        actual = [score[name].get("total") if isinstance(score[name], dict) else score[name]
                  for name in ("union", "league")]
        actual = _scores(actual, "display score totals")
    else:
        raise ChronicleError("display score must be [Union,League] or union/league totals")
    if actual != expected:
        raise ChronicleError("display score disagrees with authoritative scores")


def _truth(record, previous):
    tick = _integer(record.get("tick"), "closed tick")
    truth = record.get("truth")
    if not isinstance(truth, dict) or truth.get("tick") != tick or truth.get("horizon") != HORIZON:
        raise ChronicleError(f"T{tick} lacks matching truth tick/horizon")
    scores = _scores(truth.get("scores"), "truth scores")
    delivered = _scores(truth.get("delivered"), "delivered material")
    work = _scores(truth.get("work"), "site work")
    ships = truth.get("ships")
    if not isinstance(ships, list) or len(ships) != 12 or any(not isinstance(ship, dict) for ship in ships):
        raise ChronicleError(f"T{tick} must retain all twelve mobile hulls")
    ids = [ship.get("id") for ship in ships]
    if any(not isinstance(ship_id, (str, int)) or isinstance(ship_id, bool) for ship_id in ids) or len(set(ids)) != 12:
        raise ChronicleError(f"T{tick} has invalid or repeated hull IDs")
    survivors = [0, 0]
    for ship in ships:
        side = _side(ship.get("side"))
        damage = _integer(ship.get("damage"), "hull damage")
        if damage < 3:
            survivors[side - 1] += 1
    if any(sum(_side(ship["side"]) == side for ship in ships) != 6 for side in SIDES):
        raise ChronicleError(f"T{tick} lacks six mobile hulls per side")
    expected = [5 * delivered[index] + work[index] + 2 * survivors[index] for index in range(2)]
    if scores != expected:
        raise ChronicleError(f"T{tick} score disagrees with delivered material, work and surviving hulls")
    expected_outcome = "unfinished" if tick < HORIZON else (
        "union" if scores[0] > scores[1] else "league" if scores[1] > scores[0] else "draw")
    if truth.get("outcome") not in (("", "unfinished") if tick < HORIZON else (expected_outcome,)):
        raise ChronicleError(f"T{tick} outcome disagrees with the season deadline and score")
    if previous:
        earlier = previous["truth"]
        if {ship["id"]: _side(ship["side"]) for ship in earlier["ships"]} != {
                ship["id"]: _side(ship["side"]) for ship in ships}:
            raise ChronicleError(f"T{tick} changes the mobile hull identities/sides")
        if any(delivered[index] < earlier["delivered"][index] or work[index] < earlier["work"][index]
               for index in range(2)):
            raise ChronicleError(f"T{tick} rewrites cumulative material or site work")
    _display_score(record, scores)


def _no_truth(value):
    if isinstance(value, dict):
        if any(str(key).lower() in FORBIDDEN_VIEW_KEYS for key in value):
            raise ChronicleError("role view contains an observer truth/witness field")
        for item in value.values():
            _no_truth(item)
    elif isinstance(value, list):
        for item in value:
            _no_truth(item)


def _known_report(report, view, tick):
    if report["side"] != view["side"] or report["received_tick"] > tick:
        raise ChronicleError("role view cites foreign-side or future report evidence")
    if report["recipient"] != view.get("recipient", view["role"]):
        raise ChronicleError("role view cites a report delivered to another recipient")


def _projection_reports(projection, view, reports):
    """Check retained exact copies; a bounded view need not repeat every receipt."""
    if isinstance(projection, dict) and isinstance(projection.get("input"), dict):
        projection = projection["input"]
    copies = projection.get("reports", projection.get("received_reports", [])) if isinstance(projection, dict) else []
    if not isinstance(copies, list):
        raise ChronicleError("projection reports must be a list")
    aliases = {"from": "sender", "sent_tick": "dispatched_tick", "report_id": "id",
               "squadron": "subject", "observation": "facts"}
    for copy in copies:
        if not isinstance(copy, dict):
            raise ChronicleError("projection has a malformed report")
        ref = _ref(copy.get("id", copy.get("report_id")), "R")
        if ref not in view["report_refs"]:
            # The core inbox uses side-local IDs; the journal namespaces them.
            ref = f"R{view['side']}-{copy.get('id', copy.get('report_id'))}"
        if ref not in view["report_refs"]:
            raise ChronicleError("projection report is absent from role-view evidence")
        source = reports[ref]
        for key, value in copy.items():
            field = aliases.get(key, key)
            if field == "id":
                continue
            if field in source and value != source[field]:
                raise ChronicleError(f"{ref} projection copy disagrees with its receipt {field}")


def _record_tick(record):
    if record.get("event") == "report":
        return record.get("tick", record.get("received_tick"))
    return record.get("tick")


def load_chronicle(text, *, allow_open=False, as_of=None):
    """Validate the journal; an optional offline cutoff removes every later source.

    `allow_open` is for a separate observer catching up during play.  Preparation
    and audit require an end/cutoff marker.  Role validation checks recorded
    source support and explicit truth fields, not the semantics of arbitrary
    free text supplied by an untrusted editor.
    """
    session = None
    end = None
    ticks, reports, views, diaries, events, sources = {}, {}, {}, {}, {}, {}
    accepted = []
    for number, line in enumerate(text.splitlines(), 1):
        try:
            raw = json.loads(line)
        except json.JSONDecodeError as error:
            raise ChronicleError(f"J{number} is not JSON: {error.msg}") from error
        if not isinstance(raw, dict) or not isinstance(raw.get("event"), str):
            raise ChronicleError(f"J{number} lacks an event type")
        if end is not None:
            raise ChronicleError("records follow the end marker")
        kind = raw["event"]
        record = dict(raw, source_line=number)
        sources[f"J{number}"] = record
        accepted.append((line, record))
        if kind == "session":
            if session is not None or number != 1 or raw.get("schema") != SCHEMA:
                raise ChronicleError("first record must be one SC-FRONTIER-1 session")
            if not 1 <= _integer(raw.get("limit_tick", HORIZON), "requested cutoff", 1) <= HORIZON:
                raise ChronicleError("Three Claims requested cutoff must be within its 100-tick season")
            if raw.get("horizon", HORIZON) != HORIZON:
                raise ChronicleError("Three Claims season must have a 100-tick horizon")
            session = record
            continue
        if session is None:
            raise ChronicleError("record appears before the session header")
        tick = _integer(_record_tick(raw), f"J{number} tick")
        if tick > HORIZON:
            raise ChronicleError("source is beyond the 100-tick season")
        if kind == "closed_tick":
            if tick != len(ticks):
                raise ChronicleError(f"closed-tick gap or replay: expected T{len(ticks)}, received T{tick}")
            _truth(record, ticks.get(tick - 1))
            batch = record.get("events", [])
            if not isinstance(batch, list):
                raise ChronicleError("closed-tick events must be a list")
            for event in batch:
                if not isinstance(event, dict):
                    raise ChronicleError("malformed observer event")
                ref = _ref(event.get("id"), "E")
                event_tick = _integer(event.get("tick"), "event tick")
                if event_tick > tick:
                    raise ChronicleError(f"{ref} is later than its closed tick")
                if ref in events:
                    if {key: value for key, value in events[ref].items() if key != "source_line"} != event:
                        raise ChronicleError(f"{ref} changed after first observation")
                    continue  # Both cumulative and delta observer batches are permitted.
                _text(event.get("kind"), "observer event kind", 100)
                _text(event.get("text", ""), "observer event text", empty=True)
                parent = event.get("parent_id", 0)
                if parent not in (0, None, "") and _ref(parent, "E") not in events:
                    raise ChronicleError(f"{ref} lacks an earlier causal parent")
                observed, sent, received = (event.get(key, -1) for key in
                                            ("observed_tick", "sent_tick", "received_tick"))
                if any(type(value) is not int or value < -1 or value > tick for value in (observed, sent, received)):
                    raise ChronicleError(f"{ref} has an impossible event time")
                if ((observed >= 0 and sent >= 0 and observed > sent)
                        or (sent >= 0 and received >= 0 and sent > received)
                        or (observed >= 0 and received >= 0 and observed > received)
                        or received > event_tick):
                    raise ChronicleError(f"{ref} has impossible observation/dispatch/receipt chronology")
                events[ref] = dict(event, source_line=number)
            ticks[tick] = record
        elif kind in ("report", "role_view", "diary"):
            if tick != len(ticks):
                raise ChronicleError(f"J{number} rewrites a closed tick or skips an open tick")
            record["side"] = _side(record.get("side"))
            if kind == "report":
                ref = _ref(record.get("id"), "R")
                if ref in reports:
                    raise ChronicleError(f"{ref} receipt is repeated")
                observed = _integer(record.get("observed_tick"), "report observation")
                sent = _integer(record.get("dispatched_tick"), "report dispatch")
                received = _integer(record.get("received_tick"), "report receipt")
                if not 0 <= observed <= sent <= received == tick:
                    raise ChronicleError(f"{ref} has impossible report chronology")
                _text(record.get("recipient"), "report recipient", 200)
                _text(record.get("text"), "report text")
                if not isinstance(record.get("facts", {}), dict):
                    raise ChronicleError("report facts must be an object of reported assertions")
                reports[ref] = record
            elif kind == "role_view":
                ref = _ref(record.get("id", record.get("view_ref")), "V")
                if ref in views:
                    raise ChronicleError(f"{ref} role view is repeated")
                _text(record.get("role"), "role view role", 300)
                for key in ("officer", "assignment"):
                    _identity(record.get(key), f"role view {key}")
                projection = record.get("projection", record.get("status"))
                if not isinstance(projection, (dict, str)) or len(_json(projection)) > 60000:
                    raise ChronicleError("role view needs a bounded projection/status")
                _no_truth(projection)
                record["report_refs"] = _refs(record.get("report_refs", []), "R", "view report refs")
                for report_ref in record["report_refs"]:
                    if report_ref not in reports:
                        raise ChronicleError(f"{ref} cites an absent or not-yet-received report")
                    _known_report(reports[report_ref], record, tick)
                _projection_reports(projection, record, reports)
                views[ref] = record
            else:
                ref = _ref(record.get("id"), "D")
                if ref in diaries:
                    raise ChronicleError(f"{ref} diary entry is repeated")
                view_ref = _ref(record.get("view_ref"), "V")
                view = views.get(view_ref)
                if view is None or any(record.get(key) != view.get(key) for key in
                                       ("tick", "side", "role", "officer", "assignment")):
                    raise ChronicleError(f"{ref} does not match its contemporary role view")
                record["view_ref"] = view_ref
                record["report_refs"] = _refs(record.get("report_refs", []), "R", "diary report refs")
                if not set(record["report_refs"]).issubset(view["report_refs"]):
                    raise ChronicleError(f"{ref} cites evidence outside its role view")
                for key in ("assumptions", "alternatives"):
                    _strings(record.get(key, []), f"diary {key}")
                _action(record.get("action"))
                _text(record.get("reason"), "diary reason", 6000)
                for key in ("orders", "assessment"):
                    if key in record and record[key] != view.get(key):
                        raise ChronicleError(f"{ref} rewrites its available {key}")
                for corrected in _refs(record.get("corrects", []), "D", "diary correction refs"):
                    earlier = diaries.get(corrected)
                    if earlier is None or earlier["officer"] != record["officer"] or earlier["side"] != record["side"]:
                        raise ChronicleError(f"{ref} corrects an absent or another officer's diary")
                diaries[ref] = record
        elif kind == "end":
            if not ticks or tick != max(ticks):
                raise ChronicleError("end marker does not match the last closed tick")
            complete = record.get("complete")
            if type(complete) is not bool or complete != (tick == HORIZON):
                raise ChronicleError("terminal completion requires all ticks through 100; earlier cutoff is unfinished")
            if record.get("outcome") != (ticks[tick]["truth"]["outcome"] or "unfinished"):
                raise ChronicleError("end outcome disagrees with the final authoritative score/cutoff")
            _display_score(record, ticks[tick]["truth"]["scores"])
            end = record
        else:
            raise ChronicleError(f"unsupported journal record: {kind}")
    if session is None or not ticks or (end is None and not allow_open):
        raise ChronicleError("session, contiguous closed ticks and an end/cutoff marker are required")
    if any(_record_tick(record) > max(ticks) for group in (reports, views, diaries) for record in group.values()):
        if not allow_open:
            raise ChronicleError("end marker leaves unclosed contemporary records")
    if as_of is not None:
        _integer(as_of, "offline cutoff")
        if as_of > max(ticks):
            raise ChronicleError("offline cutoff is beyond the last closed tick")
        if as_of < max(ticks):
            ticks = {tick: record for tick, record in ticks.items() if tick <= as_of}
            reports = {ref: record for ref, record in reports.items() if record["received_tick"] <= as_of}
            views = {ref: record for ref, record in views.items() if record["tick"] <= as_of}
            diaries = {ref: record for ref, record in diaries.items() if record["tick"] <= as_of}
            events = {ref: record for ref, record in events.items() if record["tick"] <= as_of
                      and record["source_line"] <= ticks[as_of]["source_line"]}
            sources = {ref: record for ref, record in sources.items() if record["event"] != "end"
                       and (record["event"] == "session" or _record_tick(record) <= as_of)}
            end = {"event": "end", "tick": as_of, "complete": False, "outcome": "unfinished",
                   "scores": ticks[as_of]["truth"]["scores"], "derived_cutoff": True}
            accepted = [(line, record) for line, record in accepted if f"J{record['source_line']}" in sources]
            text = "\n".join(line for line, _ in accepted) + "\n" + _json(end) + "\n"
    return Chronicle(hashlib.sha256(text.encode("utf-8")).hexdigest(), session, ticks,
                     reports, views, diaries, events, sources, end)


def _flatten(value, prefix=""):
    if isinstance(value, dict):
        for key in sorted(value):
            if key != "tick":
                yield from _flatten(value[key], prefix + "/" + str(key).replace("~", "~0").replace("/", "~1"))
    elif isinstance(value, list):
        # Named entities remain readable when an otherwise unchanged roster is reordered.
        if value and all(isinstance(item, dict) and "id" in item for item in value):
            for item in sorted(value, key=lambda item: str(item["id"])):
                yield from _flatten(item, prefix + f"/@{item['id']}")
        else:
            yield prefix, value
    else:
        yield prefix, value


def _bounded(items, budget):
    kept = []
    for item in items:
        if len(_json(kept + [item])) > budget:
            break
        kept.append(item)
    return kept, len(items) - len(kept)


def tick_notes(chronicle):
    """Deterministic deltas and dated beliefs, with no generated interpretation."""
    by_tick = defaultdict(lambda: {"events": [], "reports": [], "diaries": []})
    for group, key in ((chronicle.events, "events"), (chronicle.reports, "reports"), (chronicle.diaries, "diaries")):
        for ref, record in group.items():
            tick = record.get("received_tick") if key == "reports" else record["tick"]
            by_tick[tick][key].append(ref)
    notes = []
    previous = {}
    for tick, record in chronicle.ticks.items():
        current = dict(_flatten(record["truth"]))
        changes = [{"path": path, "before": previous.get(path), "after": value}
                   for path, value in current.items() if path not in previous or previous[path] != value]
        changes += [{"path": path, "before": previous[path], "removed": True}
                    for path in previous if path not in current]
        kept, omitted = _bounded(changes, 2100)
        refs = by_tick[tick]
        entries = [{"basis": "actual", "ref": f"T{tick}", "changes": kept,
                    "additional_changes": omitted, "scores": record["truth"]["scores"]}]
        entries += [{"basis": "actual", "ref": ref, "kind": chronicle.events[ref]["kind"],
                     "text": chronicle.events[ref].get("text", "")[:350]} for ref in refs["events"]]
        entries += [{"basis": "received_report", "ref": ref, "side": chronicle.reports[ref]["side"],
                     "recipient": chronicle.reports[ref]["recipient"],
                     "observed_tick": chronicle.reports[ref]["observed_tick"],
                     "dispatched_tick": chronicle.reports[ref]["dispatched_tick"],
                     "received_tick": tick, "text": chronicle.reports[ref]["text"][:450]}
                    for ref in refs["reports"]]
        entries += [{"basis": "contemporary_diary", "ref": ref, "side": chronicle.diaries[ref]["side"],
                     "role": chronicle.diaries[ref]["role"], "view_ref": chronicle.diaries[ref]["view_ref"],
                     "report_refs": chronicle.diaries[ref]["report_refs"],
                     "action": _excerpt(chronicle.diaries[ref]["action"], 450),
                     "reason": chronicle.diaries[ref]["reason"][:650],
                     "gaps": [key for key in ("assumptions", "alternatives") if not chronicle.diaries[ref].get(key)]}
                    for ref in refs["diaries"]]
        parts, part = [], []
        for entry in entries:
            if len(_json(entry)) > NOTE_CHARS - 400:
                # Full evidence remains available through the cited source.
                entry = {"basis": entry["basis"], "ref": entry["ref"], "detail": "Inspect the full cited source."}
            if part and len(_json(part + [entry])) > NOTE_CHARS - 400:
                parts.append(part)
                part = []
            part.append(entry)
        if part:
            parts.append(part)
        for number, part in enumerate(parts, 1):
            notes.append({"tick": tick, "part": number, "parts": len(parts), "entries": part})
        previous = current
    return notes


def prepare_packet(chronicle):
    if chronicle.end is None:
        raise ChronicleError("history preparation waits for an explicit end/cutoff marker")
    notes = tick_notes(chronicle)
    episodes, chapters = [], []
    for start in range(0, chronicle.last_tick + 1, 20):
        stop = min(start + 19, chronicle.last_tick)
        chapter_notes = [note for note in notes if start <= note["tick"] <= stop]
        chapter_id = f"C{len(chapters) + 1}"
        chapter_episodes = []
        batch = []
        def close_batch():
            if not batch:
                return
            episode = {"id": f"P{len(episodes) + 1}", "chapter": chapter_id,
                       "first_tick": batch[0]["tick"], "last_tick": batch[-1]["tick"],
                       "notes": list(batch)}
            if len(_json(episode)) > EPISODE_CHARS:
                raise ChronicleError("source episode exceeds its bounded input budget")
            episodes.append(episode)
            chapter_episodes.append(episode["id"])
            batch.clear()
        for note in chapter_notes:
            if batch and (len(_json(batch + [note])) > EPISODE_CHARS - 300
                          or note["tick"] - batch[0]["tick"] >= 8):
                close_batch()
            batch.append(note)
        close_batch()
        chapters.append({"id": chapter_id, "first_tick": start, "last_tick": stop,
                         "episode_ids": chapter_episodes})
    return {"schema": "SC-FRONTIER-HISTORY-1", "visibility": "observer_only",
            "source_checksum": chronicle.checksum, "first_tick": 0, "last_tick": chronicle.last_tick,
            "complete": chronicle.end["complete"], "outcome": chronicle.outcome,
            "scores": chronicle.ticks[chronicle.last_tick]["truth"]["scores"],
            "covered_ticks": list(chronicle.ticks), "episodes": episodes, "chapters": chapters,
            "review_contract": (
                "Stage 1: read each bounded episode, inspect full cited sources where excerpts are shortened, "
                "and return every episode ID once with summary (<=1200 chars), exact [source] citations, "
                "nonempty claims and uncertainties. Stage 2: summarize each chapter from its reviewed "
                "episodes (<=1600 chars), retaining source citations and exact claims, then synthesize the "
                "later military history from those bounded chapters. Use synthesize to audit reviews and "
                "make the final input. State what happened separately from what a named HQ/officer believed; "
                "a received report is a contemporary assertion, not proof of its contents. Explain stale "
                "reports with all three times. Diaries without assumptions/alternatives are gaps, not a "
                "license to invent reasoning. Full state and role records share one campaign source, "
                "not independent corroboration. Describe ships/officers directly in narrative; reserve "
                "technical source discussion for uncertainties. Never give this observer packet to an active role."
            ),
            "response_contract": {
                "reviews": "{source_checksum, episodes:[{id,summary,claims,uncertainties}], chapters:[{id,summary,claims,uncertainties}]}",
                "final": "{source_checksum, final:{title,outcome,account,claims,uncertainties}}; audit also accepts reviews and final in one object",
                "citations": "[Tn] truth snapshot; [En] observer event; [Rn] report receipt; [Vn] role input; [Dn] contemporary diary; [END] outcome. Jn shows an original JSONL line.",
                "claims": {
                    "actual": "{type:'actual',ref:'Tn' or 'En',path:'/truth/...' or '/kind',value:exact JSON value}",
                    "report": "{type:'report',ref:'Rn',observed_tick,dispatched_tick,received_tick}; optional subject/text/facts must match",
                    "diary": "{type:'diary',ref:'Dn',tick,side,role,action,reason,report_refs}; exact contemporary belief/action only",
                    "outcome": "{type:'outcome',ref:'END',tick,value,scores:[Union,League]}"
                }}}


def source_record(chronicle, reference):
    if reference == "END" and chronicle.end is not None:
        return chronicle.end
    if reference.startswith("T") and reference[1:].isdigit() and int(reference[1:]) in chronicle.ticks:
        return chronicle.ticks[int(reference[1:])]
    for group in (chronicle.events, chronicle.reports, chronicle.views, chronicle.diaries, chronicle.sources):
        if reference in group:
            return group[reference]
    raise ChronicleError(f"unknown or beyond-cutoff source reference {reference}")


def _pointer(source, pointer):
    if not isinstance(pointer, str) or not pointer.startswith("/") or pointer == "/source_line":
        raise ChronicleError("actual claim needs a JSON pointer to a source fact")
    value = source
    try:
        for token in pointer[1:].split("/"):
            token = token.replace("~1", "/").replace("~0", "~")
            value = value[int(token)] if isinstance(value, list) else value[token]
    except (KeyError, ValueError, IndexError, TypeError) as error:
        raise ChronicleError(f"claim has an absent source path {pointer}") from error
    return value


def _check_claim(chronicle, claim, first, last):
    if not isinstance(claim, dict):
        raise ChronicleError("historian claim must be an object")
    reference = claim.get("ref")
    if not isinstance(reference, str):
        raise ChronicleError("historian claim has no source reference")
    source = source_record(chronicle, reference)
    tick = source.get("tick", source.get("received_tick"))
    if type(tick) is not int or not first <= tick <= last:
        raise ChronicleError(f"{reference} claim is outside its reviewed period")
    kind = claim.get("type")
    if kind == "actual":
        if reference not in chronicle.events and not (reference.startswith("T") and reference[1:].isdigit()):
            raise ChronicleError("actual-state claim cites a belief/report instead of state/event evidence")
        if "value" not in claim or _json(_pointer(source, claim.get("path"))) != _json(claim["value"]):
            raise ChronicleError(f"{reference} disagrees with the exact actual-state claim")
    elif kind == "report":
        if reference not in chronicle.reports:
            raise ChronicleError("report claim does not cite a report receipt")
        fields = ("observed_tick", "dispatched_tick", "received_tick")
        if any(field not in claim or _json(claim[field]) != _json(source[field]) for field in fields):
            raise ChronicleError(f"{reference} disagrees with claimed report chronology")
        if any(field in claim and _json(claim[field]) != _json(source.get(field)) for field in ("subject", "text", "facts")):
            raise ChronicleError(f"{reference} disagrees with claimed report contents")
    elif kind == "diary":
        if reference not in chronicle.diaries:
            raise ChronicleError("belief claim must cite a contemporary diary")
        for field in ("tick", "side", "role", "action", "reason", "report_refs"):
            if field not in claim or _json(claim[field]) != _json(source.get(field)):
                raise ChronicleError(f"{reference} disagrees with claimed contemporary {field}")
    elif kind == "outcome":
        if reference != "END" or claim.get("tick") != chronicle.last_tick or claim.get("value") != chronicle.outcome:
            raise ChronicleError("outcome claim disagrees with the final score/cutoff")
        if claim.get("scores") != chronicle.ticks[chronicle.last_tick]["truth"]["scores"]:
            raise ChronicleError("outcome claim disagrees with the exact terminal scores")
    else:
        raise ChronicleError(f"unsupported claim type {kind}")
    return reference


def _review_text(value, limit, label, permitted):
    _text(value, label, limit)
    citations = REF.findall(value)
    if not citations or set(citations) != set(permitted):
        raise ChronicleError(f"{label} needs exact citations supported by its checked claims")
    if re.search(r"\breferee\b", value, re.IGNORECASE):
        raise ChronicleError(f"{label} uses technical referee language in narrative prose")


def _reviews(chronicle, response):
    packet = prepare_packet(chronicle)
    if not isinstance(response, dict) or response.get("source_checksum") != chronicle.checksum:
        raise ChronicleError("historian response is for a different source checksum")
    checked = {}
    for key, limit in (("episodes", 1200), ("chapters", 1600)):
        wanted = {item["id"]: item for item in packet[key]}
        answers = response.get(key)
        if not isinstance(answers, list) or len(answers) != len(wanted) or {
                answer.get("id") for answer in answers if isinstance(answer, dict)} != set(wanted):
            raise ChronicleError(f"historian must review every {key} ID exactly once")
        ordered = []
        indexed = {answer["id"]: answer for answer in answers}
        for source in packet[key]:
            answer = indexed[source["id"]]
            claims = answer.get("claims")
            if not isinstance(claims, list) or not claims:
                raise ChronicleError(f"{source['id']} has no exact checked claims")
            refs = [_check_claim(chronicle, claim, source["first_tick"], source["last_tick"]) for claim in claims]
            _review_text(answer.get("summary"), limit, source["id"], refs)
            _strings(answer.get("uncertainties"), f"{source['id']} uncertainties")
            ordered.append(answer)
        checked[key] = ordered
    return packet, checked


def synthesis_packet(chronicle, reviews):
    """Audit source reviews before exposing bounded chapter inputs to synthesis."""
    packet, checked = _reviews(chronicle, reviews)
    result = {"schema": "SC-FRONTIER-SYNTHESIS-1", "visibility": "observer_only",
              "source_checksum": chronicle.checksum, "last_tick": chronicle.last_tick,
              "complete": packet["complete"], "outcome": chronicle.outcome, "scores": packet["scores"],
              "chapters": checked["chapters"],
              "contract": "Write a source-critical later military history using the reviewed chapter summaries. "
                          "Inspect cited raw sources when necessary. Keep actual events, reports and diary judgments distinct. "
                          "Return source_checksum and final:{title,outcome,account (300..18000 chars with exact [source] "
                          "citations),claims,uncertainties}. Cite exact outcome, actual events, received-report chronology "
                          "and each side's contemporary diary where present. A cutoff stays unfinished. "
                          "The audit checks structured claims; free prose and causal interpretations still need source review."}
    if len(_json(result)) > FINAL_PACKET_CHARS:
        raise ChronicleError("chapter reviews exceed the final input budget; shorten them without dropping coverage")
    return result


def audit_response(chronicle, response, reviews=None):
    packet, checked = _reviews(chronicle, response if reviews is None else reviews)
    if not isinstance(response, dict) or response.get("source_checksum") != chronicle.checksum:
        raise ChronicleError("final response is for a different source checksum")
    final = response.get("final")
    if not isinstance(final, dict) or final.get("outcome") != chronicle.outcome:
        raise ChronicleError("final account changes the campaign outcome/cutoff")
    _text(final.get("title"), "history title", 200)
    claims = final.get("claims")
    if not isinstance(claims, list) or not claims:
        raise ChronicleError("final history has no checked claims")
    refs = [_check_claim(chronicle, claim, 0, chronicle.last_tick) for claim in claims]
    account = final.get("account")
    _review_text(account, 18000, "final history", refs)
    if len(account.strip()) < 300:
        raise ChronicleError("final history is too short for a source-critical account")
    kinds = {claim["type"] for claim in claims}
    if not {"actual", "outcome"}.issubset(kinds):
        raise ChronicleError("final history needs checked actual events/state and outcome")
    if chronicle.reports and "report" not in kinds:
        raise ChronicleError("final history omits checked report chronology")
    diary_sides = {record["side"] for record in chronicle.diaries.values()}
    cited_sides = {chronicle.diaries[claim["ref"]]["side"] for claim in claims if claim["type"] == "diary"}
    if not diary_sides.issubset(cited_sides):
        raise ChronicleError("final history omits a side's contemporary diary evidence")
    _strings(final.get("uncertainties"), "final uncertainties")
    return {"packet": packet, **checked, "final": final, "final_refs": refs}


def render_report(chronicle, audited, source):
    final = audited["final"]
    state = "Completed season" if chronicle.end["complete"] else "Unfinished cutoff"
    lines = [f"# {final['title']}", "", f"{state} at tick {chronicle.last_tick}: **{chronicle.outcome}**.",
             f"Scores: Union {audited['packet']['scores'][0]}, League {audited['packet']['scores'][1]}.", "",
             final["account"], "", "## Reviewed chapters", ""]
    for chapter in audited["chapters"]:
        lines.extend([f"### {chapter['id']}", "", chapter["summary"], ""])
    lines.extend(["## Source-critical uncertainties", ""])
    uncertainties = list(final["uncertainties"])
    gap_groups = defaultdict(lambda: {"count": 0, "examples": []})
    for ref, diary in chronicle.diaries.items():
        missing = tuple(key for key in ("assumptions", "alternatives") if not diary.get(key))
        if missing:
            group = gap_groups[diary["side"], diary["role"], missing]
            group["count"] += 1
            if len(group["examples"]) < 3:
                group["examples"].append(ref)
    if gap_groups:
        lines.extend(["Some contemporary diary entries omit assumptions or alternatives. No additional reasoning "
                      "is inferred. The groups below count these evidence gaps; complete entries remain "
                      "available through the observer journal.", ""])
        for (side, role, missing), group in sorted(gap_groups.items()):
            side_name = {1: "Union", 2: "League"}[side]
            count = group["count"]
            examples = ", ".join(f"[{ref}]" for ref in group["examples"])
            uncertainties.append(f"{side_name} / {role}: {count} diary {'entry omits' if count == 1 else 'entries omit'} "
                                 f"{' and '.join(missing)}; examples {examples}.")
    lines.extend(f"- {item}" for item in uncertainties)
    if not uncertainties:
        lines.append("- No additional uncertainty was recorded by the historian.")
    lines.extend(["", "## Source audit", "", f"Observer journal: `{source}`.",
                  f"SHA-256: `{chronicle.checksum}`.",
                  "Checked final references: " + ", ".join(dict.fromkeys(refs for refs in audited["final_refs"])) + ".", "",
                  "Exact source values, periods, report timing, diary support and outcome were checked mechanically. "
                  "Free prose and causal judgments remain interpretations requiring source review. The state, reports "
                  "and diaries are views of one campaign, not independent corroboration. The checksum does not "
                  "authenticate an edited journal. This account and its source packet are observer-only.", ""])
    return "\n".join(lines)


class IncrementalHistorian:
    """Ordered, idempotent observer catch-up; never calls providers or the game.

    The append-only source journal is the durable queue.  A separate worker may
    replay it after failure with catch_up(); identical stable record IDs are
    ignored, changed replays and tick gaps fail explicitly.  The caller owns
    scheduling/failure isolation, so observer lag cannot become a game action.
    """

    def __init__(self):
        self.records = []
        self.identities = {}
        self.notes = {}
        self.chronicle = None

    def ingest(self, record):
        if not isinstance(record, dict):
            raise ChronicleError("observer queue item must be an object")
        kind = record.get("event")
        if kind in ("session", "end"):
            identity = kind
        elif kind == "closed_tick":
            identity = f"T{record.get('tick')}"
        elif kind in ("report", "role_view", "diary"):
            identity = kind + ":" + str(record.get("id", record.get("view_ref")))
        else:
            raise ChronicleError("unsupported incremental observer record")
        encoded = _json(record)
        if identity in self.identities:
            if self.identities[identity] != encoded:
                raise ChronicleError(f"observer replay changed immutable {identity}")
            return False
        candidate = self.records + [record]
        if kind in ("closed_tick", "end"):
            chronicle = load_chronicle("\n".join(_json(item) for item in candidate) + "\n", allow_open=True)
            notes = tick_notes(chronicle)
        else:
            if "end" in self.identities:
                raise ChronicleError("observer record follows the terminal barrier")
            chronicle = self.chronicle
            notes = None
        self.records.append(json.loads(encoded))
        self.identities[identity] = encoded
        self.chronicle = chronicle
        if notes is not None:
            self.notes = {tick: [note for note in notes if note["tick"] == tick] for tick in chronicle.ticks}
        return True

    def catch_up(self, text):
        accepted = 0
        for number, line in enumerate(text.splitlines(), 1):
            try:
                record = json.loads(line)
            except json.JSONDecodeError as error:
                raise ChronicleError(f"observer queue line {number} is not complete JSON") from error
            accepted += self.ingest(record)
        return accepted

    @property
    def terminal_ready(self):
        return bool(self.chronicle and self.chronicle.end and self.chronicle.end["complete"]
                    and set(self.notes) == set(range(HORIZON + 1)))

    def terminal_packet(self):
        if not self.terminal_ready:
            raise ChronicleError("terminal synthesis barrier awaits closed notes through tick 100 and its end marker")
        return prepare_packet(self.chronicle)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    for command, help_text in (("prepare", "prepare bounded observer-only source episodes"),
                               ("show", "inspect exact cited sources"),
                               ("synthesize", "audit source reviews and prepare bounded final input"),
                               ("audit", "audit exact claims and render a later history")):
        item = commands.add_parser(command, help=help_text)
        item.add_argument("--events", required=True, type=Path)
        item.add_argument("--as-of", type=int, help="offline observer cutoff, never an active-role view")
        if command == "show":
            item.add_argument("--ref", required=True, action="append")
        else:
            item.add_argument("--output", required=True, type=Path)
        if command == "synthesize":
            item.add_argument("--reviews", required=True, type=Path)
        if command == "audit":
            item.add_argument("--response", required=True, type=Path)
            item.add_argument("--reviews", type=Path, help="separate episode/chapter reviews, if absent use response")
    args = parser.parse_args()
    chronicle = load_chronicle(args.events.read_text(encoding="utf-8"), as_of=args.as_of)
    if args.command == "show":
        for ref in args.ref:
            print(json.dumps({"ref": ref, "source": source_record(chronicle, ref)}, ensure_ascii=False, indent=2))
        return
    if args.command == "prepare":
        result = prepare_packet(chronicle)
    elif args.command == "synthesize":
        result = synthesis_packet(chronicle, json.loads(args.reviews.read_text(encoding="utf-8")))
    else:
        response = json.loads(args.response.read_text(encoding="utf-8"))
        reviews = json.loads(args.reviews.read_text(encoding="utf-8")) if args.reviews else None
        audited = audit_response(chronicle, response, reviews)
        args.output.write_text(render_report(chronicle, audited, args.events), encoding="utf-8")
        print(args.output)
        return
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(args.output)


if __name__ == "__main__":
    try:
        main()
    except (ChronicleError, OSError, json.JSONDecodeError) as error:
        raise SystemExit(f"frontier history audit failed: {error}") from error
