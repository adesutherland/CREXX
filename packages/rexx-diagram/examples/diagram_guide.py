"""Expose the review skill, strategy suite guide, view catalogue and source references."""

from argparse import SUPPRESS
from pathlib import Path

import diagram_language
from diagram_review import catalogue, review_for
from uml_views import SELECTION


EXAMPLES = Path(__file__).resolve().parent
SKILL = Path(".agents/skills/crexx-diagram-review/SKILL.md")
COMMON = "authoring.md"
BUSINESS = "business.md"
SUITE = "kind-review/strategy-suite.md"

SOURCES = {
    "graph": ("service.diagram", COMMON, "Routed graphs and object snapshots"),
    "object": ("uml/object.objects", COMMON, "Routed graphs and object snapshots"),
    "sequence": ("uml/sequence.sequence", COMMON, "Sequences"),
    "swimlane": ("business/checkout-lanes.diagram", BUSINESS, "Swimlane activity"),
    "org-chart": ("business/org-chart.diagram", BUSINESS, "Organisation"),
    "gantt": ("business/gantt.diagram", BUSINESS, "Schedule"),
    "archimate": ("business/archimate-library.diagram", BUSINESS, "ArchiMate enterprise views"),
    "chart-pie": ("astronomy-shop/charts/pie.diagram", COMMON, "Reusable charts"),
    "chart-bar": ("astronomy-shop/charts/bar.diagram", COMMON, "Reusable charts"),
    "chart-line": ("astronomy-shop/charts/line.diagram", COMMON, "Reusable charts"),
    "c4-context": ("astronomy-shop/c4-context.diagram", COMMON, "C4 system context and container"),
    "c4-container": ("astronomy-shop/c4-container.diagram", COMMON, "C4 system context and container"),
}

GUIDE_COMMANDS = (
    "crexx-diagram guide skill",
    "crexx-diagram guide kinds",
    "crexx-diagram guide suite [CASE]",
    "crexx-diagram guide review KIND",
    "crexx-diagram guide syntax KIND --version 2",
)


def source_files(selector, view):
    if selector in SOURCES:
        return SOURCES[selector]
    if view["family"] == "C4":
        return f"astronomy-shop/{selector}.diagram", COMMON, "C4 components, code and supporting views"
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


def suite_guide(args):
    # The alpha launcher reads the same overview and level-two case headings.
    overview, *sections = (EXAMPLES / SUITE).read_text(encoding="utf-8").split("\n## ")
    cases = {section.partition("\n")[0]: section.rstrip() for section in sections}
    markdown = overview.rstrip() + "\n"
    if args.case is not None:
        if args.case not in cases:
            raise ValueError(f"Unknown strategy case {args.case!r}. Run crexx-diagram guide suite for cases.")
        markdown = f"## {cases[args.case]}\n"
    if args.json:
        return {"case": args.case, "cases": list(cases), "path": f"examples/{SUITE}", "markdown": markdown}
    return markdown


def syntax(args):
    if args.json and args.example:
        raise ValueError("Choose either --json or --example")
    if args.version == 2 and args.selector == "model":
        return named_syntax(args, "model", None, None)
    view = catalogue().get(args.selector)
    if view is None:
        raise ValueError(f"Unknown diagram kind {args.selector!r}. Run crexx-diagram guide kinds for supported kinds.")
    kind = view["source_kind"]
    sample, document, chapter = source_files(args.selector, view)
    if args.version == 2:
        return named_syntax(args, kind, view, sample)
    source = (EXAMPLES / sample).read_text(encoding="utf-8")
    if args.example:
        return source
    filename = "example" + Path(sample).suffix
    commands = (
        f"crexx-diagram guide review {args.selector}",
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
                "commands": commands, "named_syntax": f"crexx-diagram guide syntax {args.selector} --version 2"}
    command_text = "\n".join(commands)
    return (f"# {view['title']} source syntax\n\n{view['choose_when']}\n\nStart with `{header}`.\n\n"
            f"Use `crexx-diagram guide syntax {args.selector} --version 2` for named fields.\n\n"
            f"{common['markdown']}\n{language['markdown']}\n"
            f"## Working example\n\n```text\n{source.rstrip()}\n```\n\n"
            f"Save, check, draw and inspect the example at 640 CSS pixels.\n\n```sh\n{command_text}\n```\n")


NAMED_EXAMPLES = {
    "model": 'model 2 shop\ncomponent checkout label="Checkout"\n',
    "graph": 'diagram 2 graph\ncomponent checkout label="Checkout"\n',
    "gantt": 'diagram 2 gantt\ntask release start=2026-12-01 end=2026-12-02 label="Publish"\n',
    "sequence": (
        'diagram 2 sequence\nparticipant reader label="Reader"\nparticipant shop label="Shop"\n'
        'call request order=1 from=reader to=shop label="Check availability"\n'
    ),
}


def named_syntax(args, kind, view, sample):
    vocabulary = diagram_language.schema(kind)
    if kind != "model":
        vocabulary["placed_export"] = {
            "artifact": "diagram.placed",
            "replay": "crexx-diagram placed-replay diagram.placed replay-output",
            "units": "world points",
        }
    example = NAMED_EXAMPLES.get(args.selector)
    if example is None:
        example = diagram_language.convert(EXAMPLES / sample)
    if args.example:
        return example
    if args.json:
        return {"selector": args.selector, **(view or {}), **vocabulary, "example": {"source": example}}
    lines = [
        f"# {args.selector} source syntax",
        "",
        f"Start with `{vocabulary['header']}`.",
        "Write one declaration per line and put named fields in any order.",
        r'Enclose text with spaces in double quotes. Escape a literal quote with `\"` and a backslash with `\\`.',
        "Start a comment with `//` outside a quoted value.",
        "",
    ]
    if kind == "graph":
        lines.extend([
            "Use a shared-model graph for `use`, `show`, summaries and soft placement. "
            "A named palette graph uses its own `theme`, `paint` and port declarations.",
            "",
        ])
    elif kind != "model":
        lines.extend([
            "The table describes standalone notation drawings. "
            "Shared-model projections can be queried and checked for mappings in strict notation.",
            "",
        ])
    if vocabulary["protected_axis"]:
        lines.extend([f"Use the typed {vocabulary['protected_axis']} fields for this view.", ""])
    lines.extend(["| Declaration | Required | Optional |", "| --- | --- | --- |"])
    for declaration in vocabulary["declarations"]:
        variants = [(declaration["keyword"], declaration["fields"])]
        if "automatic_fields" in declaration:
            variants.append((f"{declaration['keyword']} (automatic layout)", declaration["automatic_fields"]))
        for keyword, fields in variants:
            required = []
            optional = []
            for field in fields:
                kind_text = field["type"].replace("|", r"\|")
                if field["role"] == "id":
                    item = f"`<{field['name']}>` ({kind_text})"
                else:
                    item = f"`{field['name']}=` {kind_text}"
                if "default" in field:
                    item += f" (default `{field['default']}`)"
                (required if field["required"] else optional).append(item)
            lines.append(f"| {keyword} | {', '.join(required)} | {', '.join(optional)} |")
    lines.extend(["", "## Working example", "", "```text", example.rstrip(), "```", ""])
    if "placed_export" in vocabulary:
        replay = vocabulary["placed_export"]["replay"]
        lines.extend([
            "Drawing the example writes `diagram.placed` with measured geometry in world points.",
            f"Replay that drawing with `{replay}`.",
            "",
        ])
    return "\n".join(lines)


def bind(commands):
    parser = commands.add_parser("guide", help="Choose a strategy suite or diagram kind and get authoring guidance.")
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
    suite = topics.add_parser("suite", help="Choose views and proofs for a strategy decision.")
    suite.add_argument("case", nargs="?", metavar="CASE", help="A case from guide suite")
    suite.add_argument("--json", action="store_true", default=SUPPRESS,
                       help="Write the case list and selected guidance as JSON")
    suite.set_defaults(handler=suite_guide)

    review_kind = topics.add_parser("review", help="Get composition and polish instructions for one catalogue choice.")
    review_kind.add_argument("selector", metavar="KIND")
    review_kind.add_argument("--json", action="store_true", default=SUPPRESS)

    def read_kind(args):
        guidance = review_for(args.selector)
        entry = catalogue()[args.selector]
        if args.json:
            return {**entry, **guidance}
        questions = "\n".join(f"- {q}" for q in entry["questions"])
        return (f"# Reviewing a {entry['title']} diagram\n\n{entry['choose_when']} {entry['distinguish']}\n\n"
                f"{questions}\n\n## Composition\n\n{guidance['composition']}\n\n"
                f"## Polish\n\n{guidance['polish']}\n\n## Preserve\n\n{guidance['preserve']}\n")

    review_kind.set_defaults(handler=read_kind)
    selected = topics.add_parser("syntax", help="Show syntax and a working source example for one kind.")
    selected.add_argument("selector", metavar="KIND", help="A selector from guide kinds")
    selected.add_argument("--version", type=int, choices=(1, 2), default=1, help="Source language version")
    output = selected.add_mutually_exclusive_group()
    output.add_argument("--json", action="store_true", default=SUPPRESS, help="Write syntax and the example as JSON")
    output.add_argument("--example", action="store_true", help="Print only the runnable example source")
    selected.set_defaults(handler=syntax)
