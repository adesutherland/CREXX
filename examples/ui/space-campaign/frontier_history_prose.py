"""Observer-only prose gate for a cited Three Claims military history.

The chronicle checks exact structured claims. This additional gate checks the
words that will actually be read. It repairs directly checkable zone mistakes,
then requires a separate model review of every cited paragraph. A revision is
reviewed again; exhaustion produces no approved account.
"""

import argparse
import json
from pathlib import Path
import re
import sys

from frontier_chronicle import load_chronicle, source_record, ChronicleError
from frontier_style import HISTORY_STYLE


REF = re.compile(r"\[([A-Z][A-Za-z0-9_.:@-]*)\]")
TICK = re.compile(r"\b(?:tick\s*|t)(\d+)\b", re.IGNORECASE)
ZONES = {1: "inner", 2: "patrol", 3: "outer"}
SYSTEMS = {1: "Aster", 2: "Kestrel", 3: "Nadir", 4: "Hallow", 5: "Vey"}
MAX_PASS = 3
MAX_PACKET = 32000
MAX_PARAGRAPH = 3500
MAX_REVISED_PARAGRAPH = 950
APPENDIX_HEADINGS = {"Reviewed chapters", "Source-critical uncertainties", "Source audit",
                     "Evidentiary limits"}
STYLE_CAVEAT = re.compile(
    r"headquarters orders expressed intent|not proof that|does not prove|"
    r"the order is evidence of|issuance itself proved neither|"
    r"observer record|referee|these are retrospective findings|"
    r"these are later observer facts", re.IGNORECASE)
STYLE_INTERNAL = re.compile(r"\b(?:system|zone|ship)\s+\d+\b|\bhq-\d+\b|"
                            r"\b(?:system|target|mission)\s+fields?\b", re.IGNORECASE)
PREMATURE_VICTORY = re.compile(r"\b(?:Union|League)\s+(?:won|wins|victory|victorious)\b", re.IGNORECASE)


class ProseError(ValueError):
    """The candidate cannot be released as a checked history."""


def blocks(markdown):
    """Preserve all Markdown spacing while selecting cited prose paragraphs."""
    parts = re.split(r"(\n[ \t]*\n)", markdown)
    selected = []
    appendix = False
    for index, part in enumerate(parts):
        if index % 2 or not part.strip():
            continue
        if part.lstrip().startswith("## ") and part.lstrip()[3:].strip() in APPENDIX_HEADINGS:
            appendix = True
        if appendix or part.lstrip().startswith("#"):
            continue
        refs = list(dict.fromkeys(REF.findall(part)))
        if refs:
            if len(part) > MAX_PARAGRAPH:
                raise ProseError(f"paragraph {index // 2 + 1} exceeds the review bound")
            selected.append((index, part, refs))
        elif len(part.strip()) > 80:
            raise ProseError(f"uncited narrative paragraph {index // 2 + 1}")
    if not selected:
        raise ProseError("history has no cited narrative paragraphs")
    return parts, selected


def require_decision_coverage(markdown, chronicle):
    _, narrative = blocks(markdown)
    cited_sides = {chronicle.diaries[ref]["side"] for _, _, refs in narrative for ref in refs
                   if ref in chronicle.diaries}
    present_sides = {diary["side"] for diary in chronicle.diaries.values()}
    if not present_sides.issubset(cited_sides):
        raise ProseError("history omits a side's contemporary command decisions")
    if chronicle.outcome == "unfinished" and PREMATURE_VICTORY.search(markdown):
        raise ProseError("unfinished history declares a winner")


def evidence(chronicle, refs):
    records = []
    for ref in refs:
        source = source_record(chronicle, ref)
        # A T record duplicates its same-tick events, each of which has its
        # own E reference. Keep the full exact truth without the duplicated
        # event list so a busy tick remains reviewable in one bounded packet.
        if ref.startswith("T") and ref[1:].isdigit():
            source = {"tick": source["tick"], "truth": source["truth"]}
        records.append({"ref": ref, "source": source})
    if len(json.dumps(records, ensure_ascii=False)) > MAX_PACKET:
        raise ProseError("one paragraph cites more exact source than the reviewer can inspect")
    return records


def _location_pattern(ship):
    name = ship["name"]
    short = name.split()[-1]
    names = sorted({name, short}, key=len, reverse=True)
    return re.compile(
        r"\b(?:" + "|".join(re.escape(item) for item in names) +
        r")\b\s+(?:was|stood|lay|remained|operated|held|arrived|entered)\s+(?:at|in|within)\s+"
        r"(?P<system>Aster|Kestrel|Nadir|Hallow|Vey)(?:['’]s)?\s+"
        r"(?P<zone>inner|patrol|outer)\s+zone\b", re.IGNORECASE)


def repair_explicit_zones(paragraph, refs, chronicle):
    """Correct a named ship's explicit tick/system/zone from a cited snapshot.

    This is deliberately narrow. The independent reviewer checks other prose,
    including locations expressed in a form this grammar cannot parse.
    """
    corrections = []
    for ref in refs:
        if not ref.startswith("T") or not ref[1:].isdigit():
            continue
        tick = int(ref[1:])
        snapshot = chronicle.ticks.get(tick)
        if snapshot is None:
            continue
        for ship in snapshot["truth"]["ships"]:
            pattern = _location_pattern(ship)
            matches = list(pattern.finditer(paragraph))
            for match in reversed(matches):
                preceding = list(TICK.finditer(paragraph[:match.start()]))
                if not preceding or int(preceding[-1].group(1)) != tick:
                    continue
                if ship["zone"] not in ZONES:
                    raise ProseError(f"{ship['name']} is in transit at {ref}; a zone claim needs revision")
                expected_system = SYSTEMS[ship["system"]]
                expected_zone = ZONES[ship["zone"]]
                actual_system, actual_zone = match.group("system"), match.group("zone")
                if (actual_system.lower(), actual_zone.lower()) == (expected_system.lower(), expected_zone):
                    continue
                old = match.group(0)
                corrected = (old[:match.start("system") - match.start()] + expected_system +
                             old[match.end("system") - match.start():match.start("zone") - match.start()] +
                             expected_zone + old[match.end("zone") - match.start():])
                paragraph = paragraph[:match.start()] + corrected + paragraph[match.end():]
                corrections.append({"tick": tick, "ship": ship["name"], "from": old,
                                    "to": corrected, "source": ref})
    return paragraph, corrections


def claim_units(paragraph):
    units = [item.strip() for item in re.split(r"(?<=[.!?])\s+(?=[A-Z])|;\s+(?=[A-Z])", paragraph)
             if item.strip()]
    return units or [paragraph]


def style_issues(paragraph, refs):
    """Block recurring empty provisos even if a model reviewer overlooks them."""
    issues = [{"kind": "style", "quote": match.group(0),
             "reason": "Replace this process caveat with the dated order, movement, report or consequence.",
             "refs": refs} for match in STYLE_CAVEAT.finditer(paragraph)]
    issues.extend({"kind": "style", "quote": match.group(0),
                   "reason": "Use the ship or system name and describe the military action, not an internal game field or ID.",
                   "refs": refs} for match in STYLE_INTERNAL.finditer(paragraph))
    if len(paragraph) > MAX_REVISED_PARAGRAPH or len(paragraph.split()) > 130:
        issues.append({"kind": "style", "quote": paragraph[:80],
                       "reason": "This paragraph is too long. Keep one consequential choice or movement, "
                                 "its date and result, within 950 characters and 130 words.",
                       "refs": refs})
    return issues


def review_prompt(paragraph, records, roster=None):
    units = claim_units(paragraph)
    packet = {"paragraph": paragraph, "claim_units": [{"id": number, "text": unit}
                                                     for number, unit in enumerate(units, 1)],
              "exact_sources": records,
              "system_names": SYSTEMS, "zone_names": ZONES,
              "ship_roster_at_t0": roster or []}
    decisions = (" For a cited command diary, verify any described choice and "
                 "its reason. A paragraph may mention one material alternative; "
                 "do not recite every diary option or invent private feelings."
                 if any(item["ref"].startswith("D") for item in records)
                 else "")
    return (
        "You are the INDEPENDENT source editor of a later military history. This is observer-only "
        "material, never an active commander's input. Check EVERY claim unit, including names, "
        "roles, systems, zone names (1 inner, 2 patrol, 3 outer), ticks, report observation/dispatch/"
        "receipt times, quantities, ship condition, causality and which headquarters knew a fact. "
        "A citation's existence is insufficient: compare what the sentence SAYS with exact source values. "
        "The system_names and zone_names maps in the packet are fixed public game vocabulary: "
        "a source's numbered system or zone may be named accordingly. "
        "The t0 ship roster resolves an event's ship number and captain ID to their names. "
        "For an issued_order event, text states the mission and destination; system is the issuing "
        "role's location and target is the recipient role ID, not the mission destination. "
        "A report records a received assertion at its receipt time; a truth snapshot establishes the "
        "later reconstruction. Identify unsupported or contradicted assertions. Review factual "
        "accuracy first; require style revision only for a concrete failure of the guide. "
        + HISTORY_STYLE + decisions +
        "Return one JSON object: {\"verdict\":\"pass\"|\"revise\",\"checked_units\":[all integer IDs],"
        "\"issues\":[{\"kind\":\"fact\"|\"style\",\"quote\":exact substring,\"reason\":specific,"
        "\"refs\":[cited source IDs]}]}. Pass only if issues is empty. Do not silently correct a fact.\n"
        + json.dumps(packet, ensure_ascii=False, sort_keys=True))


def parse_review(raw, paragraph, refs):
    try:
        result = json.loads(raw)
    except (TypeError, ValueError) as error:
        raise ProseError("reviewer returned invalid JSON") from error
    if not isinstance(result, dict) or result.get("verdict") not in ("pass", "revise"):
        raise ProseError("reviewer omitted a valid verdict")
    expected = list(range(1, len(claim_units(paragraph)) + 1))
    if result.get("checked_units") != expected:
        raise ProseError("reviewer did not inspect every claim unit")
    issues = result.get("issues")
    if not isinstance(issues, list) or (result["verdict"] == "pass") != (not issues):
        raise ProseError("review verdict and issues disagree")
    for issue in issues:
        if (not isinstance(issue, dict) or issue.get("kind") not in ("fact", "style") or
                not isinstance(issue.get("quote"), str) or issue["quote"] not in paragraph or
                not isinstance(issue.get("reason"), str) or not issue["reason"].strip() or
                not isinstance(issue.get("refs"), list) or not set(issue["refs"]) <= set(refs)):
            raise ProseError("reviewer issue lacks an exact quotation or cited support")
    return issues


def revision_prompt(paragraph, records, issues, roster=None, neighbors=None):
    return (
        "Revise this single military-history paragraph to fix EVERY listed issue. "
        "Change only what the issues require. Keep this paragraph's subject and avoid repeating "
        "the neighboring paragraphs. "
        "Use only its exact sources. Keep the same citation IDs; do not invent a unit, movement, "
        "report, thought or outcome. Use the fixed system/zone names and t0 ship roster to "
        "replace internal number labels. In issued_order events, system is the issuing role's "
        "location and target is the recipient role ID; text states the ordered mission. " + HISTORY_STYLE +
        "Keep the replacement at most 950 characters and 130 words. Do not add a catalogue "
        "of every recorded alternative. Return one JSON object with only "
        "{\"paragraph\":\"revised cited paragraph\"}.\n" +
        json.dumps({"paragraph": paragraph, "issues": issues, "exact_sources": records,
                    "system_names": SYSTEMS, "zone_names": ZONES, "ship_roster_at_t0": roster or [],
                    "neighbors": neighbors or {}},
                   ensure_ascii=False, sort_keys=True))


def parse_revision(raw, prior_refs):
    try:
        result = json.loads(raw)
    except (TypeError, ValueError) as error:
        raise ProseError("reviser returned invalid JSON") from error
    paragraph = result.get("paragraph") if isinstance(result, dict) else None
    if (not isinstance(paragraph, str) or not paragraph.strip() or
            len(paragraph) > MAX_REVISED_PARAGRAPH or len(paragraph.split()) > 130):
        raise ProseError("reviser returned no bounded paragraph")
    if set(REF.findall(paragraph)) != set(prior_refs):
        raise ProseError("revision changed its exact cited sources")
    if STYLE_INTERNAL.search(paragraph) or re.search(r"\breferee\b", paragraph, re.IGNORECASE):
        raise ProseError("revision uses internal game language")
    return paragraph


def editorial_prompt(markdown):
    return (
        "You are the historical prose editor, separate from the subsequent source fact checker. "
        "Rewrite this cited interim account in at most 900 words of restrained, humane military "
        "history; use fewer words for an early cutoff. Keep a clean opening, short sections, "
        "and the unfinished cutoff. "
        "Follow only three or four hard command choices: Union's initial allocation, League's "
        "Hallow reissue or delivery response, Union's tick-34 mining commitment and tick-50 "
        "readiness recall. Give each choice its available news, practical alternative, action "
        "and later consequence, using its cited diary. Tell the wider movements briefly. "
        "Describe each survey, rig, delivery and withdrawal once; do not repeat a decision "
        "in the next section or at the cutoff. Do not list every alternative, roster field "
        "or score at every intermediate tick. "
        "Remove any Evidentiary limits or methods appendix; the separate review receipt owns "
        "that material. Preserve a source citation for every factual paragraph, using only "
        "IDs already in the candidate. Use ship and system names, never internal number labels "
        "or protocol fields. " + HISTORY_STYLE +
        "Return one JSON object: {\"history\":\"complete revised Markdown\"}.\n" + markdown)


def parse_editor(raw, prior_refs):
    try:
        result = json.loads(raw)
    except (TypeError, ValueError) as error:
        raise ProseError("style editor returned invalid JSON") from error
    history = result.get("history") if isinstance(result, dict) else None
    if not isinstance(history, str) or not 1 <= len(history) <= 16000:
        raise ProseError("style editor returned no bounded history")
    if len(history.split()) > 900:
        raise ProseError("style editor exceeded the history word budget")
    if not set(REF.findall(history)) <= set(prior_refs):
        raise ProseError("style editor introduced an uncited source ID")
    if STYLE_INTERNAL.search(history):
        raise ProseError("style editor left internal game labels in the history")
    blocks(history)
    return history


def ask_checked(call, prompt, validate, label):
    """Clarify a malformed reviewer or reviser JSON without human repair."""
    error = None
    for attempt in range(3):
        request = prompt if attempt == 0 else (
            prompt + "\nYour preceding JSON failed validation: " + str(error) +
            ". Correct the response against the same exact sources. Return only valid JSON.")
        try:
            return validate(call(request))
        except ProseError as invalid:
            error = invalid
    raise ProseError(f"{label} failed validation after three attempts: {error}")


def review_history(markdown, chronicle, reviewer, reviser):
    """Return approved prose and audit metadata, or fail closed after three passes."""
    corrections, attempts = [], []
    roster = [{"id": ship["id"], "name": ship["name"], "captain": ship["captain"]}
              for ship in chronicle.ticks[0]["truth"]["ships"]]
    require_decision_coverage(markdown, chronicle)
    for pass_number in range(1, MAX_PASS + 1):
        parts, selected = blocks(markdown)
        unresolved = False
        for index, paragraph, refs in selected:
            records = evidence(chronicle, refs)
            corrected, fixes = repair_explicit_zones(paragraph, refs, chronicle)
            if fixes:
                parts[index] = corrected
                paragraph = corrected
                corrections.extend(fixes)
            issues = style_issues(paragraph, refs)
            issues.extend(ask_checked(reviewer, review_prompt(paragraph, records, roster),
                                      lambda raw: parse_review(raw, paragraph, refs), "reviewer"))
            attempts.append({"pass": pass_number, "paragraph": index // 2 + 1,
                             "checked_units": len(claim_units(paragraph)),
                             "issues": issues})
            if issues:
                if pass_number == MAX_PASS:
                    raise ProseError("prose remains unverified after three review passes")
                neighbors = {"previous": parts[index - 2][-600:] if index >= 2 else "",
                             "next": parts[index + 2][:600] if index + 2 < len(parts) else ""}
                replacement = ask_checked(reviser, revision_prompt(paragraph, records, issues,
                                                                    roster, neighbors),
                                          lambda raw: parse_revision(raw, refs), "reviser")
                if replacement == paragraph:
                    raise ProseError("reviser made no correction to a disputed paragraph")
                parts[index] = replacement
                unresolved = True
        markdown = "".join(parts)
        if not unresolved:
            require_decision_coverage(markdown, chronicle)
            return markdown, {"passes": pass_number, "paragraphs": len(selected),
                              "deterministic_corrections": corrections, "review_attempts": attempts,
                              "status": "approved"}
    raise ProseError("prose review did not converge")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--events", required=True, type=Path, help="trusted observer-only JSONL")
    parser.add_argument("--history", required=True, type=Path, help="cited candidate Markdown")
    parser.add_argument("--output", required=True, type=Path, help="approved Markdown; written only after review")
    parser.add_argument("--review-out", required=True, type=Path, help="private review receipt")
    parser.add_argument("--provider", choices=("openai", "ollama"), default="openai")
    parser.add_argument("--model", default="gpt-6.1-sol")
    parser.add_argument("--reasoning", choices=("none", "low", "medium", "high", "xhigh", "max"),
                        default="medium")
    args = parser.parse_args()
    if len({path.resolve() for path in (args.events, args.history, args.output, args.review_out)}) != 4:
        parser.error("source, candidate, approved history and review receipt need distinct paths")
    if args.output.exists() or args.review_out.exists():
        parser.error("approved output and review receipt paths must be new; choose fresh names")
    chronicle = load_chronicle(args.events.read_text(encoding="utf-8"))
    tier = {"provider": args.provider, "model": args.model, "reasoning": args.reasoning,
            "max_output_tokens": 3000, "timeout_seconds": 180}
    from model_session import call_provider
    call = lambda prompt: call_provider(tier, prompt)
    candidate = args.history.read_text(encoding="utf-8")
    def validate_editor(raw):
        text = parse_editor(raw, REF.findall(candidate))
        require_decision_coverage(text, chronicle)
        return text
    edited = ask_checked(call, editorial_prompt(candidate), validate_editor, "style editor")
    approved, receipt = review_history(edited, chronicle, call, call)
    receipt["reviewer"] = {key: tier[key] for key in ("provider", "model", "reasoning")}
    args.review_out.write_text(json.dumps(receipt, ensure_ascii=False, indent=2) + "\n",
                               encoding="utf-8")
    args.output.write_text(approved, encoding="utf-8")
    print(args.output)


if __name__ == "__main__":
    try:
        main()
    except (ChronicleError, ProseError, OSError, ValueError) as error:
        print("History withheld: " + str(error), file=sys.stderr)
        sys.exit(1)
