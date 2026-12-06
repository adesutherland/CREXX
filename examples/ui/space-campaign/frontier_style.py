"""The Three Claims language guide for orders, reports, staff work and history.

Style sources (language and structure, not setting or game facts):
* Helmuth von Moltke, The Franco-German War of 1870-71 (1893 translation),
  https://www.gutenberg.org/cache/epub/36209/pg36209-images.html
  Short examples: "advanced towards the German Nied on August 12th";
  "reported that the enemy was retreating". The narrative names the formation,
  movement, place, date, intelligence and operational effect.
* Moltke's 1870-71 correspondence, 1911 English extracts held by the Library
  of Congress, https://www.loc.gov/item/war11000042/ . The dispatch format
  gives addressee, immediate task, direction, timing and contingency.

Adaptation for the fictional space campaign: use clear modern English and
precise six-hour ticks. Do not imitate nineteenth-century weapons, ranks,
syntax or ornament. These examples illustrate form, not campaign evidence:

  ORDER — Vale Squadron: Survey Kestrel. Retain escort and courier. Report
  yield, hazard and fuel state on completion.
  SHIP REPORT — Farwatch; Kestrel inner; observed t12. Yield 2, hazard 0.
  No hostile contact. Dispatch via courier.
  STAFF — Situation: Vale last observed t3, report received t22. Estimate:
  current position unconfirmed. Recommendation: maintain survey order and
  establish courier availability.
  HISTORY — With no survey report in hand at t34, Union HQ ordered Vale to
  mine Kestrel. The rig had worked there since t17; its confirming report
  reached Aster only at t46. With sixty-six ticks left, headquarters had
  chosen production over further waiting.
"""


COMMON = (
    "Use compact operational English: named unit or officer, action, place, tick, "
    "purpose or consequence. Date intelligence with observed, dispatched and "
    "received ticks where they differ. State a specific uncertainty only when "
    "it changes a decision. Avoid ceremonial language, melodrama, generic "
    "epistemic provisos and claims of certainty from stale reports. "
)

ORDER_STYLE = (COMMON +
    "Write the reason as command intent and constraint, not a discussion of the "
    "game protocol. Example form: 'Survey [site]; retain escort and courier; "
    "report yield and fuel state.' Do not copy the example as a game order. ")

STAFF_STYLE = (COMMON +
    "Use Situation, Estimate and Recommendation in advice; answer direct "
    "questions directly. Put the most consequential report age or uncertainty "
    "next to the recommendation. Avoid repeated warnings that an order is not "
    "proof of execution; state the last observed position and its date. ")

CAPTAIN_STYLE = (COMMON +
    "Write a terse ship report: position and observation tick, condition, "
    "contact, action and request when relevant, within the packet limit. "
    "The action reason should state the tactical purpose or risk. ")

HISTORY_STYLE = (
    "Write a restrained, humane military history, gentler than an order or "
    "staff estimate. Follow a consequential choice: what the named commander "
    "knew, what was at stake, which course was chosen, and what followed. "
    "Use recorded alternatives and reasons where the diary supplies them; "
    "do not invent fear, confidence, private dialogue or motives. Allow varied "
    "sentences and a human touch through responsibility and consequence. "
    "Keep movements, dates, numbers and report ages exact. Put source citations "
    "after the factual sentence. Do not narrate the evidence-checking process. "
    "Avoid empty provisos such as 'orders expressed intent, not proof'; give "
    "the order date, movement and report receipt date. Do not call the campaign "
    "record a referee or observer in the narrative. ")
