"""Select one notation and its reading and polish guidance for an agent."""

from functools import cache
import json
from pathlib import Path

from uml_views import ALL_VIEWS, BUSINESS_VIEWS, C4_VIEWS, CHART_VIEWS, View


GRAPH = View("Routed graph", "Graph", "Trace directed dependencies or transfers between named ports.",
             "Do the routes and arrival points carry the answer?",
             ("Where does the transfer begin?", "Which route must the reader follow?",
              "Which port receives the transfer?"))
SWIMLANE = View("Swimlane activity", "Behavior", "Follow the work and see who owns each step or handoff.",
                "Does the reader need to know when responsibility changes?",
                ("Who owns the action?", "Where does work change hands?", "What outcome follows each guard?"))
TEMPLATES = {
    "matrix": View("Strategy matrix", "Strategy", "Compare options or summarise decisions under named columns.",
                   "Which facts should the reader compare under the same criteria?",
                   ("What is the decision?", "Which criteria distinguish the options?", "What information is missing?")),
    "transformation": View("Transformation map", "Strategy", "Follow workstreams towards one stated outcome.",
                           "Do readers need to see how several paths lead to a common destination?",
                           ("What would change for the reader?", "Which milestones lead there?", "Which phases have no milestone?")),
    "outside-in": View("Outside-in assessment", "Strategy", "Distinguish external observations from possible causes and tests.",
                       "What could explain the observed problem and what would discriminate between explanations?",
                       ("What was observed?", "Which evidence would challenge the explanation?", "What action could a team try?")),
    "roadmap": View("Strategic roadmap", "Strategy", "Show the order of proposed work across workstreams without dates.",
                   "Does the reader need to see what comes first without agreeing a schedule?",
                   ("What can start now?", "Which workstreams start later?", "Where is no activity listed?")),
    "comparison": View("Strategic comparison", "Strategy", "Compare current practice with a proposal, one topic at a time.",
                       "Do readers need to see what would change, for whom and under what conditions?",
                       ("How does the service work today?", "What would change for the same reader?",
                        "Which cases or exceptions does the proposal cover?")),
    "swot": View("SWOT", "Strategy", "Distinguish internal strengths and weaknesses from external opportunities and threats.",
                 "Does it matter whether the organisation controls a factor?",
                 ("Which internal strength supports the plan?", "What external threat puts it at risk?", "Which category owns each item?")),
    "five-forces": View("Five Forces", "Strategy", "Examine industry rivalry and pressure from entrants, suppliers, buyers and substitutes.",
                        "Is competitive pressure the decision?", ("Which pressure is external to existing rivals?",
                        "Who exerts it?", "Which evidence belongs to that force?")),
    "pestle": View("PESTLE", "Strategy", "Survey political, economic, social, technological, legal and environmental factors.",
                   "Is the reader scanning the wider operating environment?", ("Which external change matters?",
                   "Which category describes it?", "Where would the reader look for a competing factor?")),
    "ansoff": View("Ansoff", "Strategy", "Compare growth options across existing or new products and markets.",
                   "Do the product and market choices determine the growth option?", ("Which products are new?",
                   "Which markets are new?", "Which option combines the two?")),
    "bcg": View("BCG growth-share", "Strategy", "Compare portfolio positions by relative market share and growth.",
                "Does the investment decision depend on numerical share and growth?", ("Which offering has the highest growth?",
                "Which has the highest relative share?", "Which side of each threshold is it on?")),
}


def catalogue():
    entries = {"graph": {"source_kind": "graph", **GRAPH.describe()}}
    for kind, view in ALL_VIEWS.items():
        entries[kind] = {"source_kind": kind, **view.describe()}
        if kind == "activity":
            entries["swimlane"] = {"source_kind": kind, **SWIMLANE.describe()}
        if kind == "strategy":
            for template, framework in TEMPLATES.items():
                entries[f"strategy-{template}"] = {
                    "source_kind": kind, **framework.describe(), "template": template,
                }
    entries.update({selector: {"source_kind": "chart", **view.describe()} for selector, view in CHART_VIEWS.items()})
    return entries


RULES = Path(__file__).with_name("kind-review")
LABEL_REVIEW = (RULES / "labels.md").read_text(encoding="utf-8").strip()


@cache
def _family_rules(family):
    path = RULES / f"{family}.json"
    return json.loads(path.read_text(encoding="utf-8"))


def review_for(selector):
    entry = catalogue().get(selector)
    if entry is None:
        raise ValueError(f"Unknown diagram kind {selector!r}. Run crexx-diagram guide kinds for supported kinds.")
    kind = entry["source_kind"]
    if kind == "chart":
        family = "chart"
    elif kind in C4_VIEWS:
        family = "c4"
    elif kind in BUSINESS_VIEWS or selector == "swimlane":
        family = "business"
    elif selector == "graph" or entry["family"] == "Structure":
        family = "structure"
    else:
        family = "behavior"
    rules = _family_rules(family)[selector]
    return {"selector": selector, **rules, "polish": rules["polish"] + "\n\n" + LABEL_REVIEW}


def source_selector(kind, source):
    """Identify the authoring variant in the existing source declaration inventory."""
    if kind == "chart":
        for record in source.get("declarations", []):
            fields = record["declaration"].split(maxsplit=3)
            if len(fields) == 4 and fields[0] == "chart" and f"chart-{fields[2]}" in CHART_VIEWS:
                return f"chart-{fields[2]}"
        raise ValueError("Expected a chart declaration with kind pie, bar or line")
    if kind in ("activity", "strategy"):
        for record in source.get("declarations", []):
            fields = record["declaration"].split()
            if kind == "activity" and fields[0] == "lane":
                return "swimlane"
            if kind == "strategy" and len(fields) == 2 and fields[0] == "template":
                return "strategy-" + fields[1] if fields[1] in TEMPLATES else kind
    return kind
