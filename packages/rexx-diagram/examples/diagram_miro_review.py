"""Translate edits to tracked Miro items into a separate, view-local DSL candidate."""

from difflib import unified_diff
import json
import os
from pathlib import Path
from tempfile import NamedTemporaryFile

from diagram_edits import read_json
from diagram_placement import (AXES, edit_basis, indexed_nodes, numeric, source_with_fields,
                               source_with_positions)
from diagram_shared import graph_projection


def local_show(item, source, lines):
    span = item.get("selection_source")
    if span and Path(span["path"]).resolve() == source:
        row = lines[span["line"] - 1]
        token = row[span["column"] - 1:span["end_column"] - 1]
        if (row[:span["column"] - 1].strip() == "show"
                and token in (item["id"], '"' + item["id"] + '"')):
            return item
    raise ValueError(f"Caption edits require an explicit 'show {item['id']}' in this view")


def candidate_source(projection, geometry, source, original, changes):
    nodes = indexed_nodes(geometry)
    marks = {item["id"]: item for item in (*projection["nodes"], *projection["relationships"])}
    pins = {}
    for item in projection["intent"]:
        if item["keyword"] == "pin":
            pins.setdefault(item["id"], []).append(item)
    lines = original.decode("utf-8").split("\n")
    seen = set()
    content = original
    for change in changes:
        if not isinstance(change, dict) or not isinstance(change.get("id"), str):
            raise ValueError("A board change requires a visible item ID")
        identifier, operation = change["id"], change.get("op")
        item = marks.get(identifier)
        if not item or item.get("derived"):
            raise ValueError(f"Unknown or derived board item {identifier!r}")
        if operation not in ("move", "caption"):
            raise ValueError(f"Unsupported board operation for {identifier!r}")
        if (operation, identifier) in seen:
            raise ValueError(f"Duplicate {operation} change for {identifier!r}")
        seen.add((operation, identifier))
        if operation == "move":
            if (set(change) != {"op", "id", "dx", "dy"} or identifier not in nodes
                    or any(type(change[key]) not in (int, float) for key in ("dx", "dy"))):
                raise ValueError(f"A move for {identifier!r} needs a visible node and numeric dx and dy in points")
            coordinates = {}
            for axis in AXES:
                delta = numeric(change["d" + axis], "d" + axis, projection, item)
                if delta:
                    coordinates[axis] = numeric(nodes[identifier][axis] + delta, axis, projection, item)
            if coordinates:
                declarations = pins.get(identifier, [])
                if len(declarations) > 1:
                    raise ValueError(f"Consolidate split pins for {identifier!r} before proposing a board move")
                pin = declarations[0] if declarations else None
                content = source_with_positions(content, source, pin, coordinates, "pin", identifier)
        else:
            label = change.get("label")
            if (set(change) != {"op", "id", "label"} or not isinstance(label, str)
                    or any(ord(char) < 32 or 0xD800 <= ord(char) <= 0xDFFF for char in label)):
                raise ValueError(f"The caption for {identifier!r} must be single-line plain text")
            declaration = local_show(item, source, lines)
            content = source_with_fields(content, source, declaration,
                                         {"label": json.dumps(label, ensure_ascii=False)}, "show", identifier)
    return content


def propose(source_file, placed, review_file, candidate):
    report = read_json(review_file)
    if (not isinstance(report, dict) or not isinstance(report.get("changes"), list)
            or not all(isinstance(report.get(key), str) and report[key]
                       for key in ("view", "revision", "sourceRevision"))):
        raise ValueError("Expected a Miro review with a view, both base revisions, changes and issues")
    if report.get("issues") != []:
        raise ValueError("Resolve all board review issues before proposing a view edit")
    projection = graph_projection(source_file)
    if report["view"] != projection["view"]:
        raise ValueError("The board review belongs to a different view")
    source, original, source_revision, geometry = edit_basis(projection, placed, report["view"], report["revision"])
    if source_revision != report["sourceRevision"]:
        raise ValueError("The board review belongs to a stale source revision")
    content = candidate_source(projection, geometry, source, original, report["changes"])
    diff = unified_diff(original.decode("utf-8").splitlines(keepends=True),
                        content.decode("utf-8").splitlines(keepends=True),
                        fromfile=f"a/{source.name}", tofile=f"b/{source.name}")
    # Publish a complete file without replacing a concurrent proposal or any input.
    with NamedTemporaryFile(dir=candidate.parent, prefix=".miro-proposal-") as staged:
        staged.write(content)
        staged.flush()
        os.link(staged.name, candidate)
    return {"view": report["view"], "revision": report["revision"], "source_revision": source_revision,
            "candidate": str(candidate), "diff": "".join(diff)}
