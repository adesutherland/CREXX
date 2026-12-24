"""Bundle a resolved shared graph for a local Miro Web SDK app."""

from math import isfinite
from pathlib import Path
import re
from shutil import copyfile

from diagram_edits import read_json, stage_output, write_json
from diagram_export import read_svg
from diagram_inspector import SVG, geometry_values, svg_collection, svg_values
from diagram_placement import canonical, read_placed
from diagram_scan import Drawing


POINTS_TO_DP = 4 / 3
APP_FILES = ("index.html", "panel.html", "board.mjs", "app-manifest.yaml")


def attachment(drawing, node_id, port_id):
    left, top, width, height = drawing.owner_bounds[node_id]
    x, y = drawing.ports[node_id, port_id]
    dx, dy = x - left, y - top
    distances = (abs(dx), abs(dx - width), abs(dy), abs(dy - height))
    side = min(range(4), key=distances.__getitem__)
    # Keep the along-side fraction and snap the boundary coordinate exactly.
    offset = [min(1, max(0, dx / width)), min(1, max(0, dy / height))]
    offset[side // 2] = side % 2
    return dict(zip(("x", "y"), offset))


def scene_nodes(drawing):
    nodes = []
    for identifier, node in drawing.nodes.items():
        group = drawing.groups[identifier]
        if (node.keys() & {"shape", "drawing", "texts", "marks", "parent"}
                or "data-shape" in group.attrib
                or [child.tag for child in group] != [SVG + "rect", SVG + "text"]
                or any(len(child) for child in group)):
            raise ValueError(f"Miro export requires a plain rectangle for node {identifier!r}")
        left, top, width, height = drawing.owner_bounds[identifier]
        center = (left + width / 2, top + height / 2)
        text = group[1]
        if svg_values([text.get(axis, "") for axis in ("x", "y")], 2, identifier) != center:
            raise ValueError(f"Node {identifier!r}: SVG label is not at the measured rectangle center")
        dimensions = tuple(value * POINTS_TO_DP for value in (*center, width, height))
        if not all(map(isfinite, dimensions)):
            raise ValueError(f"Node {identifier!r} is outside the supported Miro coordinate range")
        nodes.append({"id": identifier, "label": node["label"],
                      **dict(zip(("x", "y", "width", "height"), dimensions))})
    return nodes


def scene_edges(drawing):
    labels = {identifier: edge.get("label", "") for identifier, edge in drawing.edges.items()}
    if any(not isinstance(label, str) for label in labels.values()):
        raise ValueError("Miro export requires plain text connector captions")
    captions = svg_collection(drawing.svg, "g", "data-edge-label",
                              {identifier for identifier, label in labels.items() if label})
    drawing_marks = set(drawing.groups.values()) | set(drawing.paths.values()) | set(captions.values())
    if any(mark not in drawing_marks and mark.tag != SVG + "defs" for mark in drawing.svg):
        raise ValueError("Miro export does not support additional SVG marks")

    edges = []
    for identifier, edge in drawing.edges.items():
        path = drawing.paths[identifier]
        source, target = edge["source"], edge["target"]
        if (source == target or edge.get("head", "filled") != "filled"
                or edge.keys() & {"reporting_group", "routing_group", "routing_kind"}
                or path.attrib.keys() & {"data-reporting-group", "data-routing-group",
                                         "data-routing-kind", "stroke-dasharray"}
                or len(path)):
            raise ValueError(f"Miro export requires a plain directed connector between two nodes for {identifier!r}")
        if identifier in captions:
            group = captions[identifier]
            text = group.find(SVG + "text")
            if len(group) != 1 or text is None or len(text) or text.text != labels[identifier]:
                raise ValueError(f"Connector {identifier!r}: SVG caption differs from geometry")
            position = svg_values([text.get(axis, "") for axis in ("x", "y")], 2, identifier)
            if position != geometry_values(edge.get("label_position"), 2, identifier):
                raise ValueError(f"Connector {identifier!r}: SVG caption position differs from geometry")
        commands = drawing.commands[identifier]
        straight = len(commands) == 2 and commands[1][0] == "L" and commands[0][1:] != commands[1][1:]
        edges.append({"id": identifier, "label": labels[identifier], "source": source, "target": target,
                      "start": attachment(drawing, source, edge["source_port"]),
                      "end": attachment(drawing, target, edge["target_port"]),
                      "shape": "straight" if straight else "elbowed"})
    return edges


def scene_from_drawing(directory):
    placed_file = directory / "diagram.placed"
    if not placed_file.is_file():
        raise ValueError("Miro export requires a resolved shared-model graph view with diagram.placed")
    identity, settings, _, placed = read_placed(placed_file)
    view, models = identity.get("view"), identity.get("models")
    source_revision = identity.get("source_revision")
    if (identity.get("kind") != "graph" or settings.get("mode") not in ("reflow", "reroute")
            or not isinstance(view, str) or not view or not isinstance(models, list) or not models
            or not isinstance(source_revision, str) or not re.fullmatch(r"[0-9a-f]{64}", source_revision)):
        raise ValueError("Miro export requires a resolved shared-model graph view")

    geometry_path, svg_path = directory / "diagram.json", directory / "diagram.svg"
    geometry = read_json(geometry_path)
    if canonical(geometry) != canonical(placed):
        raise ValueError("diagram.json differs from diagram.placed")
    drawing = Drawing(svg_path, geometry_path, svg_root=read_svg(svg_path), geometry_model=geometry)
    if (not drawing.nodes or drawing.frames or drawing.spans or drawing.boxes
            or geometry.get("routing_groups") or geometry.get("theme")):
        raise ValueError("Miro export requires a plain graph without frames, overlays, route groups or a theme")

    return {"version": 1, "view": view, "revision": identity["revision"], "sourceRevision": source_revision,
            "pointsToDp": POINTS_TO_DP, "nodes": scene_nodes(drawing), "edges": scene_edges(drawing)}


def export(drawing, output):
    scene = scene_from_drawing(drawing)
    assets = Path(__file__).with_name("miro")
    with stage_output(output) as (destination, _scratch):
        for name in APP_FILES:
            copyfile(assets / name, destination / name)
        write_json(destination / "scene.json", scene)
    return {"view": scene["view"], "revision": scene["revision"], "scene": "scene.json",
            "entrypoint": "index.html", "nodes": len(scene["nodes"]), "edges": len(scene["edges"])}


def bind(commands):
    parser = commands.add_parser("miro-export", help="Bundle a resolved shared graph for an editable Miro board.")
    parser.add_argument("drawing", type=Path, help="Draw directory containing diagram.placed, diagram.svg and diagram.json")
    parser.add_argument("output", type=Path, help="Absent or empty directory for the Miro app and scene")
    parser.set_defaults(handler=lambda args: export(args.drawing, args.output))

    vsdx = commands.add_parser("miro-file", help="Export a resolved shared graph as an editable VSDX drawing.")
    vsdx.add_argument("drawing", type=Path, help="Draw directory containing diagram.placed, diagram.svg and diagram.json")
    vsdx.add_argument("output", type=Path, help="Destination .vsdx file")

    def export_file(args):
        from diagram_vsdx import export as export_vsdx
        return export_vsdx(args.drawing, args.output)
    vsdx.set_defaults(handler=export_file)

    proposal = commands.add_parser("miro-propose", help="Translate a Miro review into a new view candidate and diff.")
    proposal.add_argument("source", type=Path, help="Current shared graph view")
    proposal.add_argument("placed", type=Path, help="Placed file from the board export")
    proposal.add_argument("review", type=Path, help="JSON from Collect review in the Miro panel")
    proposal.add_argument("candidate", type=Path, help="New candidate file; apply separately with view-edit")

    def propose_review(args):
        from diagram_miro_review import propose
        return propose(args.source, args.placed, args.review, args.candidate)
    proposal.set_defaults(handler=propose_review)
