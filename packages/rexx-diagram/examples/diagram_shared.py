"""Public CLI bridge to the versioned Rexx model reader and placed drawings."""

from contextlib import contextmanager
from hashlib import sha256
from pathlib import Path
import json
import os
import shutil
import subprocess
from tempfile import TemporaryDirectory

from diagram_edits import read_json, runtime_path, stage_output, write_json


DESIGN_VIEWS = {"screen-flow", "wireframe", "requirement-trace", "coverage-matrix",
                "entity-relationship", "data-lineage"}
PROOF_COMMANDS = {
    "proof": "Ask a graph question about a complete model. Run proof --help for options.",
    "proof-compare": "Compare complete-model answers across two revisions.",
}


class ModelError(ValueError):
    def __init__(self, diagnostics):
        self.diagnostics = diagnostics
        super().__init__("; ".join(item.get("message", str(item)) for item in diagnostics))


def version_two(path):
    """Select a versioned reader. The chosen Level L reader validates its header."""
    with Path(path).open(encoding="utf-8") as lines:
        for line in lines:
            words = line.split()
            if words and not words[0].startswith("//"):
                return words[:2] in (["diagram", "2"], ["model", "2"])
    return False


def model_response(source, *arguments):
    vm = runtime_path(None, "DIAGRAM_RXVM")
    image = runtime_path(None, "DIAGRAM_UML_IMAGE_DIR") / "diagram_model_cli-linked.rxbin"
    try:
        run = subprocess.run([vm, image, "-a", Path(source).resolve(), *arguments],
                             capture_output=True, encoding="utf-8", timeout=45)
    except subprocess.TimeoutExpired as exc:
        raise ValueError("Shared-model reader timed out") from exc
    try:
        response = json.loads(run.stdout)
    except json.JSONDecodeError as exc:
        raise ValueError((run.stderr or run.stdout).strip() or "Shared-model reader returned no result") from exc
    if response.get("diagnostics"):
        raise ModelError(response["diagnostics"])
    if run.returncode:
        raise ValueError(run.stderr.strip() or f"Shared-model reader exited with status {run.returncode}")
    return response


def portable_command(*arguments):
    vm = runtime_path(None, "DIAGRAM_RXVM")
    image = runtime_path(None, "DIAGRAM_UML_IMAGE_DIR") / "diagram_alpha-linked.rxbin"
    if not image.is_file():
        raise ValueError(f"Missing {image.name}; build rexx_diagram_tools in the configured component")
    return [vm, image, "-a", *arguments]


def run_portable(action, source, *arguments):
    try:
        result = subprocess.run(portable_command(action, source, *arguments),
                                capture_output=True, encoding="utf-8", timeout=45)
    except subprocess.TimeoutExpired as error:
        raise ValueError(f"{action} timed out while reading {source}") from error
    if result.returncode:
        raise ValueError((result.stdout + result.stderr).strip() or f"{action} failed with status {result.returncode}")


def projection(source):
    """Bind a validated projection to the bytes of every input, including imports."""
    import diagram_placement

    result = model_response(source, "projection")
    revision = diagram_placement.source_revision(result)
    # The first read discovers the import closure. Confirm that the facts used
    # for placement were read while those inputs had the recorded contents.
    confirmed = model_response(source, "projection")
    if result != confirmed or diagram_placement.source_revision(confirmed) != revision:
        raise ValueError("The model or view changed during loading. Retry with the current files.")
    confirmed["source_revision"] = revision
    return confirmed


def graph_projection(source):
    import diagram_language
    from diagram_placement import PlacementError, origin

    if diagram_language.route(source) == "model":
        model = projection(source)
        if model["kind"] == "graph":
            return model
    raise PlacementError("D10_VIEW_EDIT_KIND", origin({"source": Path(source).resolve()}), "",
                         "View edits require a shared version 2 graph view.", "diagram 2 graph",
                         "Use a graph view with shared-model syntax.")


def copy_inputs(source, inputs, directory):
    paths = {Path(path).absolute() for path in [source, *inputs]}
    base = Path(os.path.commonpath([path.parent for path in paths]))
    for path in paths:
        target = directory / path.relative_to(base)
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(path, target)
    return directory / Path(source).resolve().relative_to(base)


@contextmanager
def notation_source(source):
    """Lower a named notation in private storage and retain relative chart references."""
    from diagram_language import lower_with_spans, remap_notation_error

    with TemporaryDirectory() as scratch:
        path = Path(scratch) / "source.diagram"
        digests = {source: sha256(Path(source).read_bytes()).digest()}
        mapping = lower_with_spans(source)
        lines = mapping["source"].splitlines(keepends=True)
        origins = {path: (source, mapping)}
        references = []
        # Relative v1 chart files are resolved by the Rexx graph renderer.
        if any(line.split() == ["diagram", "1", "graph"] for line in lines):
            for i, line in enumerate(lines):
                words = line.split()
                if len(words) == 3 and words[0] == "chart":
                    definition = (Path(source).parent / words[2]).absolute()
                    digests[definition] = sha256(definition.read_bytes()).digest()
                    name = f"chart-{i}.diagram"
                    if version_two(definition):
                        chart = lower_with_spans(definition)
                        (path.parent / name).write_text(chart["source"], encoding="utf-8")
                        origins[path.parent / name] = (definition, chart)
                    else:
                        shutil.copyfile(definition, path.parent / name)
                    lines[i] = f"chart {words[1]} {name}\n"
                    references.append(str(definition))
        path.write_text("".join(lines), encoding="utf-8")
        try:
            yield path, references
            if any(sha256(Path(original).read_bytes()).digest() != before for original, before in digests.items()):
                raise ValueError("A notation source changed while rendering. Read the current files and retry.")
        except ValueError as exc:
            for temporary, (original, positions) in origins.items():
                error = remap_notation_error(exc, temporary, original, positions)
                if error is not exc:
                    raise error from exc
            raise


def check(source):
    import diagram_language
    import diagram_uml

    if diagram_language.route(source) == "notation":
        with notation_source(source) as (v1, _references):
            diagram_uml.render(v1, v1.parent / "validated")
    else:
        from diagram_placement import validate
        model = projection(source)
        if model["kind"] == "graph":
            validate(model)
        elif model["kind"] in DESIGN_VIEWS:
            run_portable("check", source)
        elif model["kind"] != "model":
            return {"source": str(source), "syntax": "valid", "version": 2, "scope": "model-projection"}
    return {"source": str(source), "syntax": "valid", "version": 2}


def shared_brief(source, model, *, purpose=None, audience=None, kind=None, geometry=None, view=None):
    import diagram_uml

    info = diagram_uml.source_info(source)
    info["kind"] = model["kind"]
    metadata = model.get("metadata", {})
    for key in ("purpose", "audience"):
        if metadata.get(key):
            info[key] = metadata[key]
    questions = info.get("reading_questions", [])
    if metadata.get("question"):
        info["reading_questions"] = list(dict.fromkeys([metadata["question"], *questions]))
    context = diagram_uml.brief(purpose or info.get("purpose"), audience or info.get("audience"),
                                kind or info["kind"], geometry, info, view)
    if model["kind"] == "graph":
        context["evidence_command"] = "crexx-diagram view-evidence --help"
        context["view_edit_command"] = "crexx-diagram view-edit --help"
        context["selection_questions"].append("Which candidate view directly shows the model IDs needed to answer the reader?")
    return context


def source_brief(source, *, purpose=None, audience=None, kind=None, geometry=None, view=None):
    import diagram_language
    import diagram_uml

    if diagram_language.route(source) != "notation":
        return shared_brief(source, model_response(source, "projection"), purpose=purpose,
                            audience=audience, kind=kind, geometry=geometry, view=view)
    with notation_source(source) as (lowered, _references):
        info = diagram_uml.source_info(lowered)
    return diagram_uml.brief(purpose or info.get("purpose"), audience or info.get("audience"),
                             kind or info["kind"], geometry, info, view)


def draw(source, output, *, purpose=None, audience=None, view=None, mode="reflow", placed=None):
    import diagram_language
    import diagram_placement
    import diagram_uml

    source, output = Path(source).resolve(), Path(output)
    with stage_output(output) as (dest, _scratch):
        if diagram_language.route(source) == "notation":
            if mode != "reflow" or placed:
                raise ValueError("Placed-graph edits require a shared-model graph view")
            with notation_source(source) as (v1, references):
                result = diagram_uml.render(v1, dest, purpose=purpose, audience=audience, view=view)
                authored = {"source": source, "dependencies": references}
                result.update(diagram_placement.export_notation(
                    source, result["kind"], references, result["geometry"], dest))
            Path(result["source"]).unlink()
        else:
            if view:
                raise ValueError("Choose the shared view by its diagram file")
            model = projection(source)
            authored = model
            references = model["dependencies"]
            if model["kind"] in DESIGN_VIEWS:
                if mode != "reflow" or placed:
                    raise ValueError("Placed-graph edits require a shared-model graph view")
                result = draw_design_view(source, model, dest, purpose, audience)
            else:
                result = diagram_placement.draw(model, dest, mode=mode, placed=placed)
                geometry = read_json(dest / "diagram.json")
                context = shared_brief(source, model, purpose=purpose, audience=audience, geometry=geometry)
                write_json(dest / "brief.json", context)
                profile = read_json(runtime_path(None, "DIAGRAM_UML_IMAGE_DIR") / "profiles/reading-graph.json")
                profile.update(id="shared-graph", notation="graph",
                               task=" ".join(filter(None, [context["purpose"], *context["reading_questions"]])))
                write_json(dest / "reading-profile.json", profile)
                result.update(kind=model["kind"], brief=str(dest / "brief.json"),
                              profile=str(dest / "reading-profile.json"))
        bundled = copy_inputs(source, references, dest / "inputs")
        result["source"] = str(bundled)
        if diagram_placement.source_revision(authored) != result["source_revision"]:
            raise ValueError("The view or model changed during rendering. Render again.")
        for key in ("source", "svg", "geometry", "projection", "brief", "profile", "placed"):
            if key in result:
                result[key] = str(output / Path(result[key]).relative_to(dest))
    return result


def draw_design_view(source, model, dest, purpose, audience):
    run_portable("draw", source, dest / "diagram")
    projected = dest / "diagram.projection.json"
    revision = model["source_revision"]
    if read_json(projected) != {key: value for key, value in model.items() if key != "source_revision"}:
        raise ValueError("The view or model changed during rendering. Render again.")
    metadata = model["metadata"]
    brief = dest / "brief.json"
    write_json(brief, {"kind": model["kind"], "purpose": purpose or metadata.get("purpose"),
                       "audience": audience or metadata.get("audience"),
                       "reading_questions": [metadata["question"]] if metadata.get("question") else []})
    return {"kind": model["kind"], "svg": str(dest / "diagram.svg"), "geometry": str(dest / "diagram.json"),
            "projection": str(projected), "brief": str(brief), "source_revision": revision}


def bind(commands):
    for command, description in PROOF_COMMANDS.items():
        commands.add_parser(command, description=description, help=description)
    facts = commands.add_parser("model", help="Read typed facts and source identities from a v2 view or model.")
    facts.add_argument("source", type=Path)
    facts.add_argument("--projection", action="store_true", help="Show the selected view and its local overrides")
    facts.set_defaults(handler=lambda a: model_response(a.source, "projection" if a.projection else "facts"))

    query = commands.add_parser("query", help="Inspect model hierarchy, typed links and projected summary evidence.")
    query.add_argument("source", type=Path)
    query.add_argument("operation", choices=("parent", "children", "ancestors", "descendants", "incoming",
                                             "outgoing", "views", "between", "analysis"))
    query.add_argument("id", nargs="?", default="-")
    query.add_argument("other", nargs="?", default="-")
    query.add_argument("--depth", choices=("children", "descendants"), default="descendants")
    query.add_argument("--view-file", action="append", type=Path, default=[],
                       help="Additional view to search for membership (repeatable)")
    query.set_defaults(handler=lambda a: model_response(a.source, "query", a.operation, a.id, a.other,
                                                        a.depth, *(p.resolve() for p in a.view_file)))

    evidence = commands.add_parser("view-evidence",
        help="See which shared graph views expose the facts needed for a reading question.",
        description="For each supplied view, identify direct marks, summary arrows and absent model facts.")
    evidence.add_argument("source", type=Path, help="Version 2 model or first shared graph view defining the IDs")
    evidence.add_argument("ids", nargs="+", metavar="ID", help="Model node or relationship that the reader needs")
    evidence.add_argument("--view-file", type=Path, action="append", default=[], metavar="FILE",
                          help="Candidate shared graph view (repeatable, required with a model source)")
    evidence.add_argument("--question", help="Reader's question to carry alongside the evidence")

    def view_evidence(args):
        report = model_response(args.source, "view-evidence", str(len(args.ids)), *args.ids,
                                *(path.resolve() for path in args.view_file))
        if args.question is not None:
            report["question"] = args.question
        return report

    evidence.set_defaults(handler=view_evidence)

    replay = commands.add_parser("placed-replay", help="Replay measured geometry from a placed DSL file.")
    replay.add_argument("placed", type=Path)
    replay.add_argument("output", type=Path)

    def replay_placed(a):
        from diagram_placement import replay
        return replay(a.placed, a.output)
    replay.set_defaults(handler=replay_placed)

    replace = commands.add_parser("view-edit", help="Validate and write a candidate version of a shared graph view.")
    replace.add_argument("source", type=Path, help="Existing shared version 2 graph view to update")
    replace.add_argument("placed", type=Path, help="Placed drawing of the current source and models")
    replace.add_argument("candidate", type=Path, help="Complete replacement source, with imports relative to SOURCE")

    def apply_replacement(a):
        from diagram_placement import replace_view
        return replace_view(graph_projection(a.source), a.placed, a.candidate, validate_candidate=graph_projection)
    replace.set_defaults(handler=apply_replacement)

    edit = commands.add_parser("place-edit", help="Nudge a measured item or adopt a coordinate into a v2 view.")
    edit.add_argument("source", type=Path)
    edit.add_argument("placed", type=Path)
    edit.add_argument("op", choices=("nudge", "adopt"))
    edit.add_argument("id")
    edit.add_argument("--revision", help="Expected drawing revision (defaults to the supplied placed file)")
    edit.add_argument("--axis", choices=("x", "y", "both"), help="Measured axis to adopt (default both)")
    for axis in ("dx", "dy"):
        edit.add_argument("--" + axis, type=float)
    edit.add_argument("--pin", action="store_true", help="Fix edited coordinates on subsequent reflow")

    def apply_edit(a):
        from diagram_placement import edit, protected_notation
        import diagram_language
        import diagram_uml
        if diagram_language.route(a.source) == "notation":
            kind = diagram_uml.source_info(a.source)["kind"]
            protected_notation(a.source, kind)
        if a.op == "adopt" and (a.dx is not None or a.dy is not None):
            raise ValueError("adopt takes --axis to select a measured coordinate")
        if a.op == "nudge" and a.axis is not None:
            raise ValueError("nudge takes --dx and/or --dy in world points")
        axes = ("x", "y") if a.axis in ("both", None) else (a.axis,)
        return edit(projection(a.source), a.placed, op=a.op, id=a.id, revision=a.revision,
                    axes=axes, dx=a.dx, dy=a.dy, pin=a.pin, validate_candidate=projection)
    edit.set_defaults(handler=apply_edit)
