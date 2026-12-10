"""Render editable diagram sources with the Rexx package and prepare a purpose brief."""

import json
from math import ceil
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

from diagram_edits import fields, read_json, runtime_path, stage_output, text, write_json
import diagram_shared
from diagram_c4 import FOCUS, profile_fields, question_pair, rendered_scope
from diagram_inspector import collection
from diagram_review import catalogue, source_selector
from diagram_symbols import validate_relationships
from uml_views import BUSINESS_VIEWS, C4_VIEWS, SELECTION, SOURCE_KINDS, VIEWS


def source_info(path):
    header = None
    info = {}
    declarations = []
    for number, line in enumerate(Path(path).read_text(encoding="utf-8").splitlines(), 1):
        line = line.strip()
        if line.startswith("//"):
            tag, _, value = line[2:].strip().partition(":")
            if tag.lower() in ("purpose", "audience") and value.strip():
                info[tag.lower()] = value.strip()
            elif value.strip() and (match := re.fullmatch(r"question(?:\[([a-zA-Z0-9_-]+)\])?", tag, re.I)):
                if match[1]:
                    info.setdefault("view_questions", {}).setdefault(match[1], []).append(value.strip())
                else:
                    info.setdefault("reading_questions", []).append(value.strip())
        elif line and header is None:
            header = line.split()
        elif line:
            declarations.append({"line": number, "declaration": line})
    if header == ["sequence", "1"]:
        kind = "sequence"
    elif header == ["diagram", "1"]:
        kind = "object" if Path(path).suffix == ".objects" else "graph"
    elif header and len(header) == 3 and header[:2] in (["diagram", "1"], ["diagram", "2"]) and header[2] in SOURCE_KINDS:
        kind = header[2]
    elif header and len(header) == 3 and header[:2] == ["uml", "1"] and header[2] in VIEWS:
        kind = header[2]
        if kind in ("object", "sequence"):
            raise ValueError(f"{kind} uses its existing native source format")
    else:
        raise ValueError("Expected diagram 1 KIND or a supported v1 header")
    return {"kind": kind, "declarations": declarations, **info}


def chart_references(info):
    if info["kind"] == "graph":
        for record in info["declarations"]:
            fields = record["declaration"].split()
            if len(fields) == 3 and fields[0] == "chart":
                yield record["line"], fields[1], fields[2]


def copy_source(source, target, info):
    references = list(chart_references(info))
    if not references:
        shutil.copyfile(source, target)
        return
    lines = source.read_text(encoding="utf-8").splitlines(keepends=True)
    dependencies = target.parent / "charts"
    dependencies.mkdir()
    bundled = {}
    for line, owner, path in references:
        definition = (source.parent / path).resolve()
        if definition not in bundled:
            filename = f"{line}-{Path(path).name}"
            shutil.copyfile(definition, dependencies / filename)
            bundled[definition] = filename
        lines[line - 1] = f"chart {owner} charts/{bundled[definition]}\n"
    target.write_text("".join(lines), encoding="utf-8")


def route_inventory(geometry):
    if not isinstance(geometry, dict) or geometry.get("units") != "pt" or geometry.get("version") != 1:
        raise ValueError("Expected native diagram geometry in world points")
    owners = {}
    for key in ("nodes", "containers"):
        for identity, obj in collection(geometry, key, required=key == "nodes").items():
            if identity in owners:
                raise ValueError(f"Duplicate owner ID {identity!r}")
            owners[identity] = text(obj.get("label"), "label", empty=True)
    relations = []
    for key in ("edges", "spans"):
        for edge in collection(geometry, key, required=key == "edges").values():
            if edge.get("line") == "guide":
                continue
            if any(not isinstance(edge.get(role), str) or edge[role] not in owners for role in ("source", "target")):
                raise ValueError(f"Missing owner of relation {edge['id']!r}")
            relations.append({"id": edge["id"], "representation": "routed-edge" if key == "edges" else "span",
                              "from": edge["source"], "to": edge["target"], "label": edge.get("label", "")})
    return {"owners": owners, "relations": relations}


def brief(purpose=None, audience=None, kind=None, geometry=None, source=None, view=None):
    entries = catalogue()
    if kind == "chart":
        kind = source_selector(kind, source or {})
    if kind and kind not in entries:
        raise ValueError(f"Unknown diagram kind {kind!r}")
    selector = kind
    if kind:
        kind = entries[selector]["source_kind"]
        if source:
            source_kind = source.get("kind", kind)
            selected = source_selector(source_kind, source)
            if source_kind != kind or selector not in (kind, selected):
                raise ValueError("The requested kind disagrees with the diagram source")
            selector = selected
    data = {
        "purpose": purpose, "audience": audience, "kind": kind,
        "selection_questions": SELECTION,
        "route_questions": [
            "Which relationship or chain must the reader follow to answer the purpose?",
            "Which visible mark makes that chain difficult to follow at the intended size?",
            "Which other relationship would become misleading or harder to trace after this edit?",
        ],
    }
    if geometry is not None:
        data["model"] = route_inventory(geometry)
    if selector:
        data["view"] = entries[selector]
        data["review_selector"] = selector
        data["review_command"] = f"crexx-diagram guide review {selector}"
        data["selection_questions"] = [entries[selector]["distinguish"]]
        if kind in ("strategy", "timing", "chart"):
            data["route_questions"] = []
        data["reading_questions"] = (source or {}).get("reading_questions", entries[selector]["questions"])
    else:
        data["available_views"] = entries
    if view is not None and (kind != "archimate" or not source):
        raise ValueError("--view requires an ArchiMate source")
    if source and kind == "archimate":
        named = [d["declaration"].split()[1] for d in source["declarations"]
                 if d["declaration"].split()[0] == "view" and len(d["declaration"].split()) >= 2]
        selected = view if view is not None else next(iter(named), None)
        if selected not in named:
            raise ValueError(f"Unknown ArchiMate view {selected!r}")
        data["selected_view"] = selected
        questions = source.get("view_questions", {}).get(selected, [])
        if questions:
            data["reading_questions"] = [*source.get("reading_questions", []), *questions]
    if source:
        data["source_evidence"] = source["declarations"]
    if kind in C4_VIEWS:
        questions = data["reading_questions"]
        scope = question_pair(questions, entries[selector]["questions"])
        data["reading_questions"] = list(dict.fromkeys([scope["primary_question"], scope["competing_question"], *questions]))
        for record in data.get("source_evidence", []):
            fields = record["declaration"].split(maxsplit=2)
            if kind in FOCUS and len(fields) > 1 and fields[0] == FOCUS[kind][0]:
                scope[FOCUS[kind][1]] = fields[1]
                break
        data["c4"] = rendered_scope(geometry, kind, scope, infer_system=not source) if geometry is not None else scope
    return data


def renderer(kind):
    if kind == "graph":
        return "service_authoring", "diagram", None
    if kind == "object":
        return "object_example", "objects", "RXDIAGRAM_OBJECTS_OK"
    if kind == "sequence":
        return "sequence_example", "sequence", "RXDIAGRAM_SEQUENCE_OK"
    if kind == "chart":
        return "chart", "diagram", "RXDIAGRAM_CHART_OK"
    if kind in BUSINESS_VIEWS:
        return "business", "diagram", "RXDIAGRAM_BUSINESS_OK"
    if kind in C4_VIEWS:
        return "c4", "diagram", "RXDIAGRAM_C4_OK"
    family = "structure" if VIEWS[kind].family == "Structure" else "behavior"
    return f"uml_{family}", "diagram", "RXDIAGRAM_UML_OK"


def check_syntax(source, *, kind=None, rxvm=None, images=None):
    vm = runtime_path(rxvm, "DIAGRAM_RXVM")
    if kind == "chart" or kind in C4_VIEWS:
        program, _stem, marker = renderer(kind)
    else:
        program, marker = "diagram_check", "RXDIAGRAM_SYNTAX_OK"
    image = runtime_path(images, "DIAGRAM_UML_IMAGE_DIR") / f"{program}-linked.rxbin"
    if not image.is_file():
        raise ValueError(f"Missing {image.name}; build rexx_diagram_tools")
    try:
        result = subprocess.run([vm, image, "-a", source], capture_output=True, text=True, timeout=30)
    except subprocess.TimeoutExpired as exc:
        raise ValueError("Diagram syntax check timed out") from exc
    if result.returncode or marker not in result.stdout.splitlines():
        raise ValueError((result.stdout + result.stderr).strip() or "Diagram syntax check failed")
    return {"source": str(source), "syntax": "valid"}


def check_source(source):
    if diagram_shared.version_two(source):
        return diagram_shared.check(source)
    try:
        info = source_info(source)
    except (OSError, ValueError):
        return check_syntax(source)  # Get the syntax diagnostic from Level L.
    if any(chart_references(info)):
        with TemporaryDirectory() as scratch:
            render(source, Path(scratch) / "check")
        return {"source": str(source), "syntax": "valid"}
    return check_syntax(source, kind=info["kind"])


def render(source, output, *, purpose=None, audience=None, view=None, rxvm=None, images=None,
           mode="reflow", placed=None):
    source = Path(source).resolve()
    if diagram_shared.version_two(source):
        return diagram_shared.draw(source, output, purpose=purpose, audience=audience, view=view,
                                   mode=mode, placed=placed)
    if mode != "reflow" or placed:
        raise ValueError("--layout and --placed require a shared-model graph view")
    try:
        info = source_info(source)
    except ValueError:
        # Let the grammar report a malformed header or encoding at its source location.
        check_syntax(source, rxvm=rxvm, images=images)
        raise
    kind = info["kind"]
    if view is not None and (kind != "archimate" or not view):
        raise ValueError("--view selects a named ArchiMate view")
    program, stem, marker = renderer(kind)
    vm = runtime_path(rxvm, "DIAGRAM_RXVM")
    image = runtime_path(images, "DIAGRAM_UML_IMAGE_DIR") / f"{program}-linked.rxbin"
    if not image.is_file():
        raise ValueError(f"Missing {image.name}; build rexx_diagram_tools in the configured component")
    with stage_output(output) as (dest, _scratch):
        args = [dest, source] if kind in ("graph", "object", "sequence") else [source, dest]
        if view is not None:
            args.append(view)
        try:
            result = subprocess.run([vm, image, "-a", *args], capture_output=True, text=True, timeout=30)
        except subprocess.TimeoutExpired as exc:
            raise ValueError(f"{kind} rendering timed out") from exc
        if result.returncode or marker and marker not in result.stdout.splitlines():
            raise ValueError(f"{kind}: {(result.stdout + result.stderr).strip() or 'renderer failed'}")
        if stem != "diagram":
            for suffix in (".svg", ".json"):
                (dest / (stem + suffix)).rename(dest / ("diagram" + suffix))
        geometry = read_json(dest / "diagram.json")
        if kind in VIEWS:
            source_name = "source" + {"object": ".objects", "sequence": ".sequence"}.get(kind, ".uml")
        else:
            source_name = "source.diagram"
        copy_source(source, dest / source_name, info)
        context = brief(purpose or info.get("purpose"), audience or info.get("audience"), kind, geometry, info, view)
        write_json(dest / "brief.json", context)
        profile = read_json(image.parent / "profiles/reading-graph.json")
        task = " ".join(filter(None, (context["purpose"], *context["reading_questions"])))
        profile.update(id=f"uml-{kind}" if kind in VIEWS else f"reading-{kind}",
                       notation=kind, task=task, path=[])
        if kind == "chart" or any(chart_references(info)):
            _, _, width, height = geometry["bounds"]
            viewport = profile["viewport"]
            viewport["height_px"] = min(4096, max(viewport["height_px"], ceil(height * viewport["width_px"] / width)))
        if context["review_selector"] != kind:
            profile["review_selector"] = context["review_selector"]
        if kind in C4_VIEWS:
            profile["c4"] = {key: context["c4"][key] for key in profile_fields(kind)}
        if any(record["declaration"].split() == ["layout", "auto"] for record in info["declarations"]):
            profile["source_layout"] = "auto"
        if kind == "archimate":
            prefix = "RXDIAGRAM_ARCHIMATE_RELATIONSHIPS "
            records = [line[len(prefix):] for line in result.stdout.splitlines() if line.startswith(prefix)]
            if len(records) != 1:
                raise ValueError("Expected one relationship inventory from the ArchiMate renderer")
            relationships = json.loads(records[0])
            validate_relationships(relationships)
            profile["archimate_relationships"] = relationships
        write_json(dest / "reading-profile.json", profile)
    output = Path(output)
    return {"kind": kind, **{k: str(output / filename) for k, filename in (
        ("svg", "diagram.svg"), ("geometry", "diagram.json"), ("source", source_name),
        ("brief", "brief.json"), ("profile", "reading-profile.json"))}}


def validate_intent(intent, objective, geometry=None):
    """Check an externally reasoned purpose decision without guessing intent from labels."""
    fields(intent, ("purpose", "rationale", "priority_path"), ("kind", "audience"), "intent")
    for key in ("purpose", "rationale", "kind", "audience"):
        if key in intent and not text(intent[key], key).strip():
            raise ValueError(f"Blank intent {key}")
    if "kind" in intent and intent["kind"] not in SOURCE_KINDS:
        raise ValueError("Unknown view in intent")
    path = intent["priority_path"]
    if not isinstance(path, list) or not path or any(not isinstance(k, str) or not k for k in path):
        raise ValueError("intent.priority_path requires an ordered list of routed edge IDs")
    if geometry is None:
        return
    edges = {e["id"]: e for e in geometry["edges"]}
    if any(k not in edges for k in path):
        raise ValueError("Unknown routed edge on intent.priority_path")
    if any(edges[a]["target"] != edges[b]["source"] for a, b in zip(path, path[1:])):
        raise ValueError("intent.priority_path must be a continuous directed walk")
    if objective["metric"] == "arrival_separation":
        aligned = any(edges[k]["target"] == objective["id"] for k in path)
    else:
        aligned = objective["id"] in path
    if not aligned:
        raise ValueError("The objective must measure a route or arrival on the chosen priority path")


def bind(commands):
    p = commands.add_parser("check", help="Check Level L source syntax and C4 model scope.")
    p.add_argument("source", type=Path)
    p.set_defaults(handler=lambda a: check_source(a.source))

    p = commands.add_parser("draw", aliases=["uml"], help="Render a diagram source and return a purpose brief.")
    p.add_argument("source", type=Path)
    p.add_argument("output", type=Path)
    p.add_argument("--purpose", help="Reader's purpose, overriding the source comment")
    p.add_argument("--audience", help="Intended audience, overriding the source comment")
    p.add_argument("--view", help="Named ArchiMate projection, defaulting to the first declared view")
    p.add_argument("--layout", choices=("reroute", "reflow"), default="reflow",
                   help="Keep measured graph positions or recompute eligible axes")
    p.add_argument("--placed", type=Path, help="Placed DSL supplying the measured layout")
    p.set_defaults(handler=lambda a: render(a.source, a.output, purpose=a.purpose, audience=a.audience,
                                            view=a.view, mode=a.layout, placed=a.placed))

    p = commands.add_parser("brief", help="Give an LLM view-selection questions, reading tasks and model evidence.")
    p.add_argument("--source", type=Path, help="Diagram source with optional // Purpose: or // Audience: comments")
    p.add_argument("--geometry", type=Path, help="Native geometry JSON containing stable relationship IDs")
    p.add_argument("--view", help="Use reading questions for a named ArchiMate projection")
    p.add_argument("--purpose", help="Purpose inferred from the request or known documentation context")
    p.add_argument("--audience")
    p.add_argument("--kind", choices=list(catalogue()), help="Limit questions to one guide kinds selector")

    def from_args(a):
        if a.source and diagram_shared.version_two(a.source):
            return diagram_shared.source_brief(a.source, purpose=a.purpose, audience=a.audience,
                                               kind=a.kind, view=a.view,
                                               geometry=read_json(a.geometry) if a.geometry else None)
        info = source_info(a.source) if a.source else {}
        return brief(a.purpose or info.get("purpose"), a.audience or info.get("audience"),
                     a.kind or info.get("kind"), read_json(a.geometry) if a.geometry else None, info, a.view)
    p.set_defaults(handler=from_args)
