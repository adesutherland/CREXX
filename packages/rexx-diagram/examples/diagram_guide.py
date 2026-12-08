"""Expose the diagram review skill, view catalogue and source references."""

from argparse import SUPPRESS
from pathlib import Path

from uml_views import BUSINESS_VIEWS, SELECTION, VIEWS, View


EXAMPLES = Path(__file__).resolve().parent
SKILL = Path(".agents/skills/crexx-diagram-review/SKILL.md")
COMMON = "authoring.md"
BUSINESS = "business.md"

GRAPH = View("Routed graph", "Graph", "Trace directed dependencies or transfers between named ports.",
             "Do the routes and arrival points carry the answer?",
             ("Where does the transfer begin?", "Which route must the reader follow?",
              "Which port receives the transfer?"))
SWIMLANE = View("Swimlane activity", "Behavior", "Follow the work and see who owns each step or handoff.",
                "Does the reader need to know when responsibility changes?",
                ("Who owns the action?", "Where does work change hands?", "What outcome follows each guard?"))
TEMPLATES = {
    "swot": ("SWOT", "Distinguish internal strengths and weaknesses from external opportunities and threats."),
    "five-forces": ("Five Forces", "Examine industry rivalry and pressure from entrants, suppliers, buyers and substitutes."),
    "pestle": ("PESTLE", "Survey political, economic, social, technological, legal and environmental factors."),
    "ansoff": ("Ansoff", "Compare growth options across existing or new products and markets."),
    "bcg": ("BCG growth-share", "Compare portfolio positions by relative market share and growth."),
}
SOURCES = {
    "graph": ("service.diagram", COMMON, "Routed graphs and object snapshots"),
    "object": ("uml/object.objects", COMMON, "Routed graphs and object snapshots"),
    "sequence": ("uml/sequence.sequence", COMMON, "Sequences"),
    "swimlane": ("business/checkout-lanes.diagram", BUSINESS, "Swimlane activity"),
    "org-chart": ("business/org-chart.diagram", BUSINESS, "Organisation"),
    "gantt": ("business/gantt.diagram", BUSINESS, "Schedule"),
    "archimate": ("business/archimate-library.diagram", BUSINESS, "ArchiMate enterprise views"),
}

GUIDE_COMMANDS = (
    "crexx-diagram guide skill",
    "crexx-diagram guide kinds",
    "crexx-diagram guide syntax KIND",
)


def catalogue():
    entries = {"graph": {"source_kind": "graph", **GRAPH.describe()}}
    for kind, view in {**VIEWS, **BUSINESS_VIEWS}.items():
        entries[kind] = {"source_kind": kind, **view.describe()}
        if kind == "activity":
            entries["swimlane"] = {"source_kind": kind, **SWIMLANE.describe()}
        if kind == "strategy":
            for template, (title, purpose) in TEMPLATES.items():
                entries[f"strategy-{template}"] = {
                    "source_kind": kind, **view.describe(), "title": title,
                    "choose_when": purpose, "template": template,
                }
    return entries


def source_files(selector, view):
    if selector in SOURCES:
        return SOURCES[selector]
    if view["source_kind"] == "strategy":
        template = view.get("template", "swot")
        return f"business/strategy-{template}.diagram", BUSINESS, "Strategy templates"
    family = "structural" if view["family"] == "Structure" else "behavioral"
    return f"uml/{selector}.uml", f"uml/{family}.md", None


def reference(path, chapter=None):
    markdown = (EXAMPLES / path).read_text(encoding="utf-8")
    if chapter:
        marker = f"\n## {chapter}\n"
        _, found, section = markdown.partition(marker)
        if not found:
            raise ValueError(f"Missing section {chapter!r} in examples/{path}")
        markdown = found.lstrip() + section.partition("\n## ")[0].rstrip() + "\n"
    return {"path": f"examples/{path}", "markdown": markdown}


def skill():
    return {
        "path": SKILL.as_posix(),
        "markdown": (EXAMPLES.parents[2] / SKILL).read_text(encoding="utf-8"),
    }


def kinds_text(entries):
    lines = ["# Supported diagram kinds", ""]
    for selector, entry in entries.items():
        kind = entry["source_kind"]
        qualifier = f" (uses `diagram 1 {kind}`)" if selector != kind else ""
        lines.append(f"- `{selector}`{qualifier}. {entry['choose_when']}")
    return "\n".join(lines) + "\n"


def overview(args):
    review = skill()
    entries = catalogue()
    if args.json:
        return {"commands": GUIDE_COMMANDS, "selection_questions": SELECTION, "kinds": entries, "skill": review}
    commands = "\n".join(GUIDE_COMMANDS)
    return (f"# Author and review a cREXX diagram\n\n```sh\n{commands}\n```\n\n"
            f"{kinds_text(entries)}\n# Review skill\n\n{review['markdown']}")


def syntax(args):
    if args.json and args.example:
        raise ValueError("Choose either --json or --example")
    view = catalogue().get(args.selector)
    if view is None:
        raise ValueError(f"Unknown diagram kind {args.selector!r}. Run crexx-diagram guide kinds for supported kinds.")
    kind = view["source_kind"]
    sample, document, chapter = source_files(args.selector, view)
    source = (EXAMPLES / sample).read_text(encoding="utf-8")
    if args.example:
        return source
    filename = "example" + Path(sample).suffix
    commands = (
        f"crexx-diagram guide syntax {args.selector} --example > {filename}",
        f"crexx-diagram check {filename}",
        f"crexx-diagram draw {filename} example-output",
        "crexx-diagram assess example-output/reading-profile.json example-output/diagram.svg "
        "example-output/diagram.json --width 640 --hints",
    )
    common = reference(COMMON, "Source conventions")
    language = reference(document, chapter)
    header = f"diagram 1 {kind}"
    if args.json:
        return {"selector": args.selector, **view, "header": header, "conventions": common,
                "reference": language, "example": {"path": f"examples/{sample}", "source": source},
                "commands": commands}
    command_text = "\n".join(commands)
    return (f"# {view['title']} source syntax\n\n{view['choose_when']}\n\nStart with `{header}`.\n\n"
            f"{common['markdown']}\n{language['markdown']}\n"
            f"## Working example\n\n```text\n{source.rstrip()}\n```\n\n"
            f"Save, check, draw and inspect the example at 640 CSS pixels.\n\n```sh\n{command_text}\n```\n")


def bind(commands):
    parser = commands.add_parser("guide", help="Choose a diagram kind, read the review skill or get source syntax.")
    parser.add_argument("--json", action="store_true", help="Write structured JSON")
    parser.set_defaults(handler=overview)
    topics = parser.add_subparsers()

    review = topics.add_parser("skill", help="Print the cREXX diagram review skill.")
    review.add_argument("--json", action="store_true", default=SUPPRESS,
                        help="Write the skill and its repository path as JSON")

    def read_skill(args):
        data = skill()
        return data if args.json else data["markdown"]

    review.set_defaults(handler=read_skill)
    kinds = topics.add_parser("kinds", help="List supported kinds and when to use them.")
    kinds.add_argument("--json", action="store_true", default=SUPPRESS,
                       help="Write selection questions and catalogue entries as JSON")

    def read_kinds(args):
        entries = catalogue()
        return {"selection_questions": SELECTION, "kinds": entries} if args.json else kinds_text(entries)

    kinds.set_defaults(handler=read_kinds)
    selected = topics.add_parser("syntax", help="Show syntax and a working source example for one kind.")
    selected.add_argument("selector", metavar="KIND", help="A selector from guide kinds")
    output = selected.add_mutually_exclusive_group()
    output.add_argument("--json", action="store_true", default=SUPPRESS, help="Write syntax and the example as JSON")
    output.add_argument("--example", action="store_true", help="Print only the runnable example source")
    selected.set_defaults(handler=syntax)
