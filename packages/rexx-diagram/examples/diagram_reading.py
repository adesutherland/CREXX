"""Measure an original cREXX drawing at a profile's fitted display size."""

import argparse
from dataclasses import dataclass
from html import unescape
from itertools import combinations
import json
import math
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
from urllib.parse import quote
import xml.etree.ElementTree as ET

from diagram_curve_geometry import Primitive, contact_tolerances, path_contacts
from diagram_arrival_aesthetics import arrival_review
from diagram_alignment_warnings import relationship_alignment_warnings
from diagram_caption_association import caption_association_review
from diagram_c4 import rendered_scope, validate_scope
from diagram_edits import read_json as read_strict_json
from diagram_layout_aesthetics import (GEOMETRY_TOLERANCE_PT, GUIDE_ANCHORS, layout_aesthetics,
                                       polish_guide_review, resolve_polish_guides)
from diagram_margin_alignment import margin_alignment_warnings
from diagram_style_aesthetics import style_aesthetics
from diagram_timing import timing_stroke_attachments
from diagram_reporting import reporting_review
from diagram_graph_connectors import graph_connector_review
from diagram_scan import line_hits_box, pad, read_chart_marks
from diagram_symbols import audit_symbols, audit_uml_triangles, validate_relationships
from diagram_scorecard import check_outline
from diagram_review import catalogue, review_for
from uml_views import C4_VIEWS, SOURCE_KINDS
from diagram_inspector import (
    SVG, check_span_width, collection, geometry_values, indexed, owner_box, rendered_path, span_path,
    svg_collection, svg_values,
)


THRESHOLDS = {
    "min_glyph_height_px": (0, 4096),
    "min_arrow_extent_px": (0, 4096),
    "min_text_contrast": (1, 21),
    "min_graphic_contrast": (1, 21),
    "max_crossings": (0, 100000),
    "max_shared_stroke_px": (0, 100000),
}
SVG_TAGS = {"svg", "g", "title", "defs", "marker", "clipPath", "path", "rect", "text", "circle", "line"}
REFERENCE = re.compile(r"url\(#([A-Za-z][A-Za-z0-9_-]*)\)")
MARKERS = {"filled": "url(#arrow)", "open": "url(#arrow-open)", "none": None}
FLOW_NOTATIONS = {"activity", "state-machine", "interaction-overview"}
SPAN_STYLES = ("straight", "elbow", "curved")


def read_json(path):
    try:
        return json.loads(Path(path).read_text(encoding="utf-8"))
    except (UnicodeError, json.JSONDecodeError) as error:
        raise ValueError(f"{path}: {error}") from error


def validate_profile(profile):
    fields = {"version", "id", "notation", "task", "viewport", "path", "thresholds"}
    optional = {"connector_preferences", "archimate_relationships", "preferred_canvas_ratio",
                "review_selector", "source_layout", "c4"}
    if not isinstance(profile, dict) or profile.keys() - optional != fields:
        raise ValueError(f"Reading profile requires fields {', '.join(sorted(fields))}")
    if type(profile["version"]) is not int or profile["version"] != 1:
        raise ValueError("Expected reading profile version 1")
    if not isinstance(profile["notation"], str) or profile["notation"] not in SOURCE_KINDS:
        raise ValueError("Reading notation must be a supported diagram kind")
    if profile["notation"] in C4_VIEWS:
        validate_scope(profile.get("c4"), profile["notation"])
    elif "c4" in profile:
        raise ValueError("C4 scope requires a C4 reading profile")
    if "review_selector" in profile:
        selector = profile["review_selector"]
        if not isinstance(selector, str) or catalogue().get(selector, {}).get("source_kind") != profile["notation"]:
            raise ValueError("The review selector must belong to the reading notation")
    elif profile["notation"] == "chart":
        raise ValueError("A chart reading profile requires a chart review selector")
    if "source_layout" in profile and (profile["source_layout"] != "auto" or profile["notation"] not in {"class", "activity"}):
        raise ValueError("Automatic source layout requires a class or activity reading profile")
    if "preferred_canvas_ratio" in profile:
        ratio = profile["preferred_canvas_ratio"]
        if (not isinstance(ratio, list) or len(ratio) != 2
                or any(type(n) is not int or not 1 <= n <= 4096 for n in ratio)):
            raise ValueError("preferred_canvas_ratio needs [width, height], integers from 1 to 4096")
    if "archimate_relationships" in profile:
        if profile["notation"] != "archimate":
            raise ValueError("ArchiMate relationships require an ArchiMate reading profile")
        validate_relationships(profile["archimate_relationships"])
    if "connector_preferences" in profile:
        choices = profile["connector_preferences"]
        if (profile["notation"] not in FLOW_NOTATIONS or not isinstance(choices, dict)
                or any(not isinstance(k, str) or not k or v not in SPAN_STYLES for k, v in choices.items())):
            raise ValueError("Connector preferences map flow or transition IDs to straight, elbow or curved")
    for name in ("id", "task"):
        if not isinstance(profile[name], str) or not profile[name].strip():
            raise ValueError(f"Reading profile needs a nonempty {name}")
    viewport = profile["viewport"]
    if not isinstance(viewport, dict) or viewport.keys() != {"width_px", "height_px"}:
        raise ValueError("Viewport requires width_px and height_px")
    if any(type(n) is not int or not 1 <= n <= 4096 for n in viewport.values()):
        raise ValueError("Viewport dimensions must be integer CSS pixels from 1 to 4096")
    path = profile["path"]
    if (not isinstance(path, list) or any(not isinstance(id_, str) or not id_ for id_ in path)
            or len(set(path)) != len(path)):
        raise ValueError("Reading path must contain unique nonempty IDs")
    limits = profile["thresholds"]
    if not isinstance(limits, dict) or limits.keys() != THRESHOLDS.keys():
        raise ValueError(f"Thresholds require {', '.join(THRESHOLDS)}")
    for name, (minimum, maximum) in THRESHOLDS.items():
        value = limits[name]
        if type(value) not in (float, int) or not minimum <= value <= maximum:
            raise ValueError(f"{name} must be between {minimum} and {maximum}")
    if int(limits["max_crossings"]) != limits["max_crossings"]:
        raise ValueError("max_crossings must be a whole number")


def safe_svg(root):
    """Limit browser inputs to the static markup emitted by the native renderer."""
    for element in root.iter():
        if not element.tag.startswith(SVG) or element.tag[len(SVG):] not in SVG_TAGS:
            raise ValueError(f"Unsupported element {element.tag!r} in reading SVG")
        for name, value in element.attrib.items():
            if (name.startswith(("on", "{", "data-reading-")) or name in {
                    "style", "class", "href", "filter", "mask", "transform", "vector-effect",
                    "marker-start", "marker-mid", "preserveAspectRatio",
            }):
                raise ValueError(f"Unsupported attribute {name!r} in reading SVG")
            if "url(" in value.lower() and (name not in ("marker-end", "clip-path")
                                            or not REFERENCE.fullmatch(value)):
                raise ValueError("Reading SVG supports only local marker and clip references")
    indexed(((e.get("id"), e) for e in root.iter() if "id" in e.attrib), "SVG XML IDs")


def add_label(labels, id_, element, caption):
    if not isinstance(caption, str):
        raise ValueError(f"{id_}: expected a geometry label")
    if element is None or element.text != caption:
        # ElementTree represents an empty text node by None.
        if element is None or caption != "" or element.text is not None:
            raise ValueError(f"{id_}: SVG label differs from geometry")
    if len(element):
        raise ValueError(f"{id_}: only native plain text labels are supported")
    if caption.strip():
        element.set("data-reading-target", id_)
        labels.append({"id": id_, "text": caption})


def route_parts(path):
    parts = []
    start = tuple(path[0][1:])
    for command in path[1:]:
        points = (start, *zip(command[1::2], command[2::2]))
        parts.append(points)
        start = points[-1]
    return parts


@dataclass
class Route:
    id: str
    source: str
    target: str
    parts: list
    dashed: bool
    head: str


class Drawing:
    def __init__(self, svg, geometry, profile, *, guides=None):
        try:
            self.svg = ET.parse(svg).getroot()
        except ET.ParseError as error:
            raise ValueError(f"{svg}: {error}") from error
        model = self.model = read_json(geometry)
        if (not isinstance(model, dict) or type(model.get("version")) is not int
                or model["version"] != 1 or model.get("units") != "pt"
                or model.get("orientation") != "x-right-y-down"):
            raise ValueError("Expected native version 1 geometry in points with x-right-y-down orientation")
        if self.svg.tag != SVG + "svg":
            raise ValueError("Expected a native cREXX SVG")
        safe_svg(self.svg)
        self.bounds = geometry_values(model.get("bounds"), 4, "Geometry bounds")
        view_box = svg_values(self.svg.get("viewBox", "").split(), 4, "SVG viewBox")
        if self.bounds != view_box or min(view_box[2:]) <= 0:
            raise ValueError("SVG viewBox and geometry bounds must match and have positive size")

        nodes = collection(model, "nodes", required=True)
        frames = collection(model, "containers")
        edges = collection(model, "edges", required=True)
        spans = self.spans = collection(model, "spans")
        for id_ in profile.get("connector_preferences", {}):
            if id_ not in spans or spans[id_].get("source") == spans[id_].get("target"):
                raise ValueError(f"Connector preference requires a flow or transition between distinct owners: {id_!r}")
        boxes = collection(model, "anchored_boxes")
        sequence = profile["notation"] == "sequence"
        self.c4 = rendered_scope(model, profile["notation"], profile["c4"]) if "c4" in profile else None
        if (sequence and (edges or frames or not spans)) or (profile["notation"] == "graph" and (spans or boxes)):
            raise ValueError("Reading supports native dependency graphs and synchronous sequences")
        if edges.keys() & spans.keys():
            raise ValueError("Reading path IDs must distinguish spans and routed edges")
        if nodes.keys() & frames.keys():
            raise ValueError("Node and frame IDs must be distinct")
        self.polish_guides = resolve_polish_guides(model, read_strict_json(guides)) if guides is not None else []
        guide_nodes = {box.id for guide in self.polish_guides for box in (guide.reference, *guide.members)}
        groups = svg_collection(self.svg, "g", "data-id", nodes.keys() | frames.keys())
        paths = svg_collection(self.svg, "path", "data-id", edges.keys())
        span_groups = svg_collection(self.svg, "g", "data-span-id", spans.keys())
        self.boxes = boxes if sequence else {}
        self.labels = []
        self.chart_marks = {}
        self.routes = {}
        for kind, owners in (("node", nodes), ("frame", frames)):
            for id_, owner in owners.items():
                group = groups[id_]
                box = owner_box(id_, owner, group)
                if kind == "node":
                    marks = read_chart_marks(owner, group, box)
                    self.chart_marks.update({mark_id: mark for mark_id, (mark, _, _) in marks.items()})
                if kind == "node" and (self.c4 or profile["notation"] == "archimate"
                                       or (id_ in guide_nodes and "shape" in owner)):
                    body = group.find(SVG + "path[@data-part='outline']")
                    if body is None:
                        outline = "ArchiMate element" if profile["notation"] == "archimate" else "native SVG"
                        raise ValueError(f"{id_}: missing {outline} outline")
                    check_outline(id_, body, owner.get("drawing"), box)
                text_runs = owner.get("texts", [])
                texts = group.findall(".//" + SVG + "text")
                label_id = f"{kind}:{quote(id_, safe='')}"
                if text_runs:
                    runs = collection(owner, "texts")
                    view = indexed(((e.get("data-text-id"), e) for e in texts), "SVG text runs")
                    if runs.keys() != view.keys():
                        raise ValueError(f"{label_id}: SVG and geometry text IDs differ")
                    for run_id, run in runs.items():
                        add_label(self.labels, f"{label_id}:{quote(run_id, safe='')}", view[run_id], run.get("text"))
                elif len(texts) == 1:
                    add_label(self.labels, label_id, texts[0], owner.get("label"))
                else:
                    raise ValueError(f"{label_id}: expected a single native label")
        if len(self.svg.findall(f".//{SVG}path[@data-mark]")) != len(self.chart_marks):
            raise ValueError("SVG chart marks must belong to their geometry chart node")
        if profile["notation"] == "chart" and (len(nodes) != 1 or edges or frames or spans or boxes
                                                or next(iter(nodes.values())).get("shape") != profile["review_selector"]):
            raise ValueError("The chart reading profile must match one standalone chart")

        edge_labels = svg_collection(self.svg, "g", "data-edge-label",
                                     {key for key, item in edges.items() if item.get("label")})
        for id_, edge in edges.items():
            if id_ in edge_labels:
                caption = edge_labels[id_].find(SVG + "text")
                add_label(self.labels, f"edge-label:{id_}", caption, edge["label"])
                if geometry_values(edge.get("label_position"), 2, id_) != svg_values(
                        [caption.get(key, "") for key in ("x", "y")], 2, id_):
                    raise ValueError(f"{id_}: SVG and geometry edge label positions differ")
            if paths[id_].get("data-reporting-group") != edge.get("reporting_group"):
                raise ValueError(f"{id_}: SVG and geometry reporting groups differ")
            if "reporting_group" in edge and edge["reporting_group"] != edge["target"]:
                raise ValueError(f"{id_}: reporting group must identify the manager endpoint")
            self.add_route(id_, edge, paths[id_], edge.get("path"), nodes | frames, "filled")
        for id_, span in spans.items():
            group = span_groups[id_]
            path = group.find(SVG + "path")
            if path is None:
                raise ValueError(f"{id_}: missing SVG span path")
            check_span_width(path, span, id_)
            commands = span_path(span)
            if span.get("line") not in ("solid", "dashed", "guide"):
                raise ValueError(f"{id_}: unsupported sequence line")
            if span["line"] == "guide":
                rendered_path(path, commands, id_)
                if span.get("head") != "none" or path.get("marker-end"):
                    raise ValueError(f"{id_}: expected an unmarked sequence guide")
                continue
            self.add_route(id_, span, path, commands, nodes, "none")
            caption = span.get("label")
            text = group.find(SVG + "text")
            if caption != "" or text is not None:
                label_kind = "message" if sequence else "span"
                add_label(self.labels, f"{label_kind}:{id_}", text, caption)
                if caption and geometry_values(span.get("label_position"), 2, id_) != svg_values(
                        [text.get(key, "") for key in ("x", "y")], 2, id_):
                    raise ValueError(f"{id_}: SVG and geometry caption positions differ")

        rectangles = svg_collection(self.svg, "rect", "data-box-id", boxes.keys())
        for id_, box in boxes.items():
            context = f"Anchored rectangle {id_!r}"
            keys = ("x", "y", "width", "height")
            actual = svg_values([rectangles[id_].get(key, "") for key in keys], 4, context)
            expected = geometry_values([box.get(key) for key in keys], 4, context)
            owner = box.get("owner")
            if (actual != expected or min(expected[2:]) <= 0
                    or not isinstance(owner, str) or owner not in nodes):
                raise ValueError(f"{context}: expected a matched rectangle and participant")
            if not sequence:
                continue
            call = self.routes.get(id_.removeprefix("activation-"))
            if not id_.startswith("activation-") or call is None or call.head != "filled" or call.target != owner:
                raise ValueError(f"{context}: expected a native synchronous call activation")

        self.symbols = None
        self.uml_triangles = {}
        self.reporting = {}
        self.graph_connectors = None
        self.graph_trunks = {}
        self.group_checks = []
        self.ink_groups = {}
        self.symbol_members = {}
        self.stroke_attachments = {}
        if profile["notation"] == "graph":
            widths = {}
            for id_, path in paths.items():
                width, = svg_values([path.get("stroke-width", "")], 1, f"Graph edge {id_} stroke width")
                if not 0 < width <= 1000:
                    raise ValueError(f"{id_}: unsupported graph stroke width")
                widths[id_] = width
            scale = min(profile["viewport"]["width_px"] / self.bounds[2],
                        profile["viewport"]["height_px"] / self.bounds[3])
            self.graph_connectors, self.graph_trunks = graph_connector_review(
                model, self.routes, paths, widths, scale, self.bounds)
            for group in self.graph_connectors["shared_trunks"]:
                if group["verified"]:
                    key = "trunk:" + group["id"]
                    self.ink_groups[key] = {"id": key, "kind": "graph-trunk", "routing_group": group["id"],
                                            "members": group["edge_ids"], "attachments": []}
        if profile["notation"] == "timing":
            self.stroke_attachments = timing_stroke_attachments(nodes, self.routes)
        if profile["notation"] == "archimate":
            self.symbols = audit_symbols(nodes, spans, self.routes, profile.get("archimate_relationships"))
            for id_, symbol in self.symbols.groups.items():
                parent = symbol["relationship"]
                members = [k for k in symbol["member_ids"] if k in self.routes]
                self.symbol_members.setdefault(parent, []).extend(members)
                joins = [k for k in members if self.symbols.intended_contact(k, parent)]
                self.stroke_attachments.setdefault(parent, []).extend(joins)
                self.ink_groups[id_] = {"id": id_, "kind": symbol["kind"], "relationship": parent,
                                        "members": members, "attachments": [parent] if joins else []}
        if profile["notation"] in {"class", "component"}:
            self.uml_triangles = audit_uml_triangles(nodes, spans, self.routes, profile["notation"])
            for shaft, triangle in self.uml_triangles.items():
                if not triangle["issues"]:
                    left, base, right = triangle["member_ids"]
                    self.stroke_attachments.update({
                        shaft: [base], left: [base, right], base: [left, right, shaft], right: [left, base],
                    })
        if profile["notation"] == "org-chart":
            scale = min(profile["viewport"]["width_px"] / self.bounds[2],
                        profile["viewport"]["height_px"] / self.bounds[3])
            self.group_checks, groups = reporting_review(nodes, edges, self.routes, scale)
            for manager, family in groups.items():
                self.reporting.update(dict.fromkeys(family.route_ids, family))
                key = "reporting:" + manager
                self.ink_groups[key] = {"id": key, "kind": "reporting-bus", "manager": manager,
                                        "members": family.route_ids, "attachments": []}
        self.path = profile["path"] or [k for k in self.routes
                                        if not self.symbols or k not in self.symbols.member_ids]
        if missing := set(self.path) - self.routes.keys():
            raise ValueError(f"Unknown reading path IDs: {', '.join(sorted(missing))}")
        selected = set(self.path)
        self.uml_triangles = {
            id_: triangle for id_, triangle in self.uml_triangles.items()
            if id_ in selected or selected.intersection(triangle["member_ids"])
        }
        if profile["path"]:
            if sequence:
                if self.path != [id_ for id_ in self.routes if id_ in set(self.path)]:
                    raise ValueError("A sequence reading path must follow message order")
            elif any(self.routes[a].target != self.routes[b].source for a, b in zip(self.path, self.path[1:])):
                raise ValueError("A graph reading path must follow a contiguous directed walk")

    def add_route(self, id_, record, path, commands, owners, default_head):
        if any(not isinstance(record.get(end), str) or record[end] not in owners
               for end in ("source", "target")):
            raise ValueError(f"{id_}: route endpoints must name diagram owners")
        parts = route_parts(rendered_path(path, commands, id_))
        head = record.get("head", default_head)
        if not isinstance(head, str) or head not in MARKERS or path.get("marker-end") != MARKERS[head]:
            raise ValueError(f"{id_}: SVG and geometry markers differ or are unsupported")
        dashed = path.get("stroke-dasharray") not in (None, "none")
        if dashed != (record.get("line") == "dashed"):
            raise ValueError(f"{id_}: SVG and geometry line styles differ")
        path.set("data-reading-target", f"route:{id_}")
        self.routes[id_] = Route(id_, record["source"], record["target"], parts, dashed, head)

    def nested_activations(self):
        result = []
        for (a, first), (b, second) in combinations(self.boxes.items(), 2):
            if (first["owner"] == second["owner"] and first["y"] <= second["y"]
                    and second["y"] + second["height"] <= first["y"] + first["height"]
                    and first["x"] < second["x"] < first["x"] + first["width"]):
                result.append({"outer": a, "inner": b, "participant": first["owner"]})
        return result


def trace_pair(a, b, scale, reporting_group=None, graph_trunk=None):
    crossings, shared, uncertain = path_contacts(
        [Primitive(i, points) for i, points in enumerate(a.parts)],
        [Primitive(i, points) for i, points in enumerate(b.parts)],
    )
    runs, intended, intended_trunk = [], [], []
    for run in shared:
        detail = {"from_pt": run["from_pt"], "to_pt": run["to_pt"], "segments": run["command_indices"],
                  "length_px": run["length_pt"] * scale}
        if "length_error_pt" in run:
            detail["length_error_px"] = run["length_error_pt"] * scale
        if reporting_group and reporting_group.intended_shared(a.id, b.id, run):
            intended.append(detail)
        elif graph_trunk and graph_trunk.intended_shared(a.id, b.id, run):
            intended_trunk.append(detail)
        else:
            runs.append(detail)
    result = {
        "peer": b.id, "intended_reporting_runs": intended,
        "proper_crossings_pt": [contact["point"] for contact in crossings],
        "shared_runs": runs,
        "uncertain_curve_contacts": uncertain,
        "dash_phase_unmeasured": bool(runs) and (a.dashed or b.dashed),
    }
    if graph_trunk:
        result["intended_trunk_runs"] = intended_trunk
    return result


def browser_executable():
    if specified := os.getenv("CHROME"):
        if executable := shutil.which(specified):
            return executable
        raise OSError(f"CHROME is not executable: {specified}")
    for name in ("google-chrome", "chromium", "chromium-browser",
                 "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"):
        if executable := shutil.which(name):
            return executable
    raise OSError("Set CHROME to a local Chrome or Chromium executable")


def measure(drawing, profile):
    browser = browser_executable()
    helper = Path(__file__).with_name("diagram_reading_browser.js").read_text(encoding="utf-8")
    ET.register_namespace("", SVG.removeprefix("{").removesuffix("}"))
    selected = set(drawing.path)
    groups = [g for g in drawing.ink_groups.values()
              if selected.intersection(g["members"]) or g.get("relationship") in selected
              or not profile["path"]]
    grouped = {id_ for group in groups for id_ in group["members"]}
    routes = dict.fromkeys(drawing.path)
    for shaft, triangle in drawing.uml_triangles.items():
        routes.update(dict.fromkeys(id_ for id_ in (shaft, *triangle["member_ids"]) if id_ in drawing.routes))
    inspect_captions = drawing.c4 or drawing.symbols or profile["notation"] in FLOW_NOTATIONS | {"component"}
    payload = json.dumps({
        "svg": ET.tostring(drawing.svg, encoding="unicode"),
        "bounds": drawing.bounds, "viewport": profile["viewport"],
        "min_contrast": {"glyph": profile["thresholds"]["min_text_contrast"],
                         "graphic": profile["thresholds"]["min_graphic_contrast"]},
        "labels": drawing.labels, "groups": groups, "routes": [
            {"id": id_, "head": drawing.routes[id_].head,
             "attachments": drawing.stroke_attachments.get(id_, [])}
            for id_ in routes if id_ not in grouped or drawing.routes[id_].head != "none"
        ],
        "caption_routes": list(drawing.routes) if inspect_captions else None,
    }).replace("<", "\\u003c")
    page = (
        '<!doctype html><meta charset="utf-8">'
        '<meta http-equiv="Content-Security-Policy" content="default-src \'none\'; '
        "script-src 'nonce-read'; img-src data:; style-src 'unsafe-inline'\">"
        '<style>body{margin:0;background:#fff}</style>'
        f'<script id="input" type="application/json">{payload}</script>'
        '<pre id="reading-output"></pre>'
        f'<script nonce="read">{helper}</script>'
    )
    with TemporaryDirectory(prefix="rexx-diagram-reading-") as temp:
        directory = Path(temp)
        html = directory / "measure.html"
        html.write_text(page, encoding="utf-8")
        try:
            process = subprocess.run(
                [browser, "--headless", "--no-first-run", "--disable-background-networking",
                 "--disable-component-update", "--disable-sync", "--disable-dev-shm-usage",
                 f"--user-data-dir={directory / 'chrome'}", "--dump-dom",
                 "--virtual-time-budget=60000", html.as_uri()],
                capture_output=True, text=True, encoding="utf-8", timeout=60, check=False,
            )
        except subprocess.TimeoutExpired as error:
            raise OSError("Chrome timed out measuring the fitted artwork") from error
    if process.returncode:
        last_line = process.stderr.strip().splitlines()[-1:] or ["no browser diagnostic"]
        raise OSError(f"Chrome exited with {process.returncode} ({last_line[0]})")
    match = re.search(r'<pre id="reading-output">(.*?)</pre>', process.stdout, re.S)
    if not match or not match[1].strip():
        raise OSError("Chrome did not finish measuring the fitted artwork")
    result = json.loads(unescape(match[1]))
    if "error" in result:
        raise ValueError(f"Browser measurement failed: {result['error']}")
    return result


def connector_review(drawing, profile):
    """Expose stylistic choices and communication spacing without grading taste."""
    notes = []
    if profile["notation"] in FLOW_NOTATIONS:
        preferences = profile.get("connector_preferences", {})
        for id_ in drawing.path:
            span = drawing.spans.get(id_)
            if not span or span["source"] == span["target"]:
                continue
            parts = drawing.routes[id_].parts
            start, end = parts[0][0], parts[-1][-1]
            oblique = len(parts) == 1 and len(parts[0]) == 2 and all(
                abs(a - b) > 1e-6 for a, b in zip(start, end))
            if id_ in preferences or "style" in span or oblique:
                style = span.get("style", "straight")
                preferred = preferences.get(id_)
                notes.append({"id": id_, "kind": "connector-style", "style": style,
                              "preferred": preferred, "axis": span.get("axis"),
                              "preference_match": style == preferred if preferred else None,
                              "straight_diagonal": oblique,
                              "question": "Which line makes the branch and its destination easier to trace?"})
    elif profile["notation"] == "communication":
        links = {frozenset((r.source, r.target)): r for r in drawing.routes.values() if r.head == "none"}
        for id_ in drawing.path:
            message = drawing.routes[id_]
            link = links.get(frozenset((message.source, message.target)))
            if (message.head == "none" or not drawing.spans.get(id_, {}).get("label")
                    or not link or len(link.parts) != 1 or len(link.parts[0]) != 2):
                continue
            a, b = link.parts[0]
            dx, dy = b[0] - a[0], b[1] - a[1]
            length = math.hypot(dx, dy)
            if length == 0:
                continue
            def normal_distance(point):
                return abs(dx * (point[1] - a[1]) - dy * (point[0] - a[0])) / length
            start, end = message.parts[0][0], message.parts[-1][-1]
            middle = [(x + y) / 2 for x, y in zip(start, end)]
            notes.append({"id": id_, "kind": "message-spacing", "link": link.id,
                          "arrow_midpoint_to_link_line_pt": normal_distance(middle),
                          "caption_baseline_to_link_line_pt": normal_distance(drawing.spans[id_]["label_position"])})
    return notes


def alignment_trials(warnings, other_prompts):
    """Group shared move sequences and flag other suggestions on the same box coordinate."""
    choices = {}
    for prompt in [*warnings, *other_prompts]:
        for move in prompt.get("candidate_moves_pt", []):
            for key in ("dx", "dy"):
                if move[key]:
                    choices.setdefault((move["id"], key), []).append((move[key], prompt))
    trials = {}
    for warning in warnings:
        moves = warning["candidate_moves_pt"]
        sequence = tuple((m["id"], m["dx"], m["dy"]) for m in moves)
        if sequence not in trials:
            alternatives = []
            for node, dx, dy in sequence:
                for key, delta in (("dx", dx), ("dy", dy)):
                    if not delta:
                        continue
                    for value, other in choices[node, key]:
                        if abs(value - delta) > GEOMETRY_TOLERANCE_PT:
                            item = {"kind": other["kind"], "nodes": other["nodes"], "id": node,
                                    "axis": key[-1], "alternative_delta_pt": value}
                            if item not in alternatives:
                                alternatives.append(item)
            trials[sequence] = {"guide_ids": [], "candidate_moves_pt": moves, "alternatives": alternatives}
        trials[sequence]["guide_ids"].append(warning["suggested_guide"]["id"])
    return list(trials.values())


# These source notations place their marks by declaration, time, category or projection.
# Keep descriptive geometry in --aesthetics; arbitrary point moves cannot be replayed in their source.
PLACEMENT_CONSTRAINTS = {
    "chart": "Data order, shares and the chart scale determine mark placement.",
    "sequence": "Lifeline order and call nesting determine placement.",
    "timing": "State levels and elapsed time determine placement.",
    "gantt": "Calendar dates and task rows determine placement.",
    "strategy": "Framework categories, axes and values determine placement.",
    "swimlane": "Lane membership and flow determine automatic placement.",
    "org-chart": "The reporting hierarchy determines the ranks and shared bars.",
    "archimate": "The selected projection and element ranks determine placement.",
}


def automatic_alignment_review(geometry, selector, scale, other_prompts, *, source_layout=None):
    kind = catalogue()[selector]["source_kind"]
    constraint = PLACEMENT_CONSTRAINTS.get(selector, PLACEMENT_CONSTRAINTS.get(kind))
    if not constraint and source_layout == "auto":
        constraint = "The editable source delegates placement to the layout engine."
    if constraint:
        return [], {"scope": constraint,
                    "status": "notation-constrained", "inferred_warnings": 0, "edit_trials": []}
    warnings = relationship_alignment_warnings(geometry, scale) + margin_alignment_warnings(geometry, scale)
    for w in warnings:
        reference = w["reference_nodes"][0]
        members = [item["node"] for item in w["deviations"]]
        w["suggested_guide"] = {"id": ":".join([w["evidence"], w["anchor"], reference, *members]),
                                "anchor": w["anchor"], "reference": reference, "members": members}
    return warnings, {"scope": "Connected continuations, comparable parallel branches and repeated outer edges. "
                               "Each trial lists moves in order. Rerender to check routes and text.",
                      "status": "assessed", "inferred_warnings": len(warnings),
                      "edit_trials": alignment_trials(warnings, other_prompts)}


def composition_review(drawing, profile, browser):
    scale = browser["scale"]
    layout = layout_aesthetics(drawing.model, scale)
    style = style_aesthetics(drawing.svg, drawing.model, browser["labels"], scale)
    box_prompts = layout.pop("recommendations")
    selector = profile.get("review_selector", profile["notation"])
    if selector == "activity" and drawing.model.get("containers"):
        selector = "swimlane"
    inferred, alignment_review = automatic_alignment_review(drawing.model, selector, scale, box_prompts,
                                                           source_layout=profile.get("source_layout"))
    if alignment_review["status"] == "notation-constrained":
        box_prompts = []
    prompts = inferred + box_prompts
    if selector in ("strategy-comparison", "strategy-roadmap", "strategy-matrix", "strategy-outside-in"):
        template = selector.removeprefix("strategy-")
        headers = next(n for n in drawing.model["nodes"] if n["id"] == "@columns")
        parts = [text["id"].removesuffix("-1") for text in headers["texts"]
                 if template in ("roadmap", "comparison") or text["id"].endswith("-1")]
        if template in ("roadmap", "comparison"):
            parts = parts[1:]
        for row in drawing.model["nodes"]:
            if row.get("shape") != template + "-row":
                continue
            counts = dict.fromkeys(parts, 0)
            for text in row["texts"]:
                part = text["id"].rsplit("-", 1)[0]
                if part in counts:
                    counts[part] += 1
            if max(counts.values()) > 4:
                prompts.append({"kind": template + "-row-density", "id": row["id"], "lines": counts,
                                "suggestion": "Read across the row. Try shorter captions while preserving scope and exceptions."})
    if selector == "strategy-transformation":
        for node in drawing.model["nodes"]:
            if node.get("shape") != "transformation-milestone":
                continue
            # The first point lies at the left of the circular marker. This
            # gap measures anchor positions, not the visible glyph outline.
            gap = (node["drawing"]["outline"][0][2] - node["texts"][-1]["anchor"][1]) * node["height"]
            if gap < 13 or len(node["texts"]) > 4:
                prompts.append({"kind": "milestone-caption", "id": node["id"], "anchor_to_dot_pt": gap,
                                "lines": len(node["texts"]),
                                "suggestion": "Check the caption against the dot. Try a shorter milestone or the roadmap table."})
    if drawing.graph_connectors:
        for group in drawing.graph_connectors["groups"]:
            prompts.append({"kind": "connector-corridor", "id": group["id"], "edge_ids": group["edge_ids"],
                            "location": group["location"], "min_clear_gap_px": group["min_clear_gap_px"],
                            "gap_spread_px": group["gap_spread_px"], "sustained_length_px": group["sustained_length_px"],
                            "status": "compare", "suggested_alternative": group["suggested_alternative"],
                            "trials": group["trials"], "applicability": group["applicability"], "limits": group["limits"]})
        for detour in drawing.graph_connectors["detours"]:
            prompts.append({"kind": "connector-detour", **detour})
        prompts.extend(drawing.graph_connectors["doglegs"])
    layout["alignment"]["automatic_review"] = alignment_review
    if profile["notation"] == "component":
        prompts.extend(arrival_review(drawing.model, scale))
        prompts.extend(caption_association_review(drawing.model, browser["labels"], scale))
    for label, ink in sorted(browser["labels"].items()):
        contacts = ink.get("route_contacts", [])
        if profile["notation"] == "component" and contacts:
            prompts.append({"kind": "caption-on-connector", "label": label, "contacts": contacts,
                            "suggestion": "Check the caption against these routes. Its halo can conceal a contact."})
        elif profile["notation"] in FLOW_NOTATIONS and contacts:
            competing = [hit for hit in contacts if "span:" + hit["route"] != label]
            if competing:
                prompts.append({"kind": "caption-on-connector", "label": label, "contacts": competing,
                                "suggestion": "Letters of this transition or flow caption touch a different connector. "
                                              "Trace both endpoints and compare another route or grid cell."})
        elif drawing.c4 and label.startswith("span:"):
            competing = [hit for hit in contacts if "span:" + hit["route"] != label]
            if competing:
                prompts.append({"kind": "caption-on-connector", "label": label, "contacts": competing,
                                "suggestion": "Trace the named C4 relationship and the competing arrow from their senders. "
                                              "Compare another caption offset or attachment side."})
        fraction = ink.get("painted_fraction")
        if fraction is not None and fraction < 1 and ink.get("clipped_bounds_px"):
            prompts.append({"kind": "obscured-type", "label": label, "visible_ink_fraction": fraction,
                            "suggestion": "Inspect this label at reading size. Later marks cover some of its ink."})
    for role in style["typography"]["roles"]:
        if role["style_deviation_ids"]:
            common = max(role["style_variants"], key=lambda variant: variant["count"])
            prompts.append({"kind": "typography", "role": role["role"], "labels": role["style_deviation_ids"],
                            "peer_style": {k: v for k, v in common.items() if k != "ids"},
                            "deviations": [v for v in role["style_variants"] if v != common],
                            "suggestion": "Does this change in type communicate a different level or emphasis?"})
    for role in style["palette"]["roles"]:
        if role["deviation_ids"]:
            advice = "Does this colour identify an intentional exception within the role?"
            if selector == "sequence" and role["role"] == "anchored-box":
                advice = "Compare activation fills at the same nesting depth. A distinct inner fill can help trace a self-call."
            elif selector == "org-chart" and role["role"] == "node:org-role:outline":
                advice = "Check whether the different fill identifies reporting levels before changing the role colour."
            prompts.append({"kind": "palette", "role": role["role"], "channel": role["channel"],
                            "items": role["deviation_ids"], "majority_swatch": role["majority_swatch"],
                            "deviations": role["deviations"],
                            "suggestion": advice})
    if "preferred_canvas_ratio" in profile:
        width, height = profile["preferred_canvas_ratio"]
        canvas = layout["composition"]["canvas"]
        actual = canvas["aspect_ratio"]
        canvas["preferred_ratio"] = {
            "width": width, "height": height, "actual_minus_target": actual - width / height,
        }
        slot_height = canvas["width_px"] * height / width
        if abs(canvas["height_px"] - slot_height) >= 1:
            prompts.append({"kind": "canvas-ratio", "preferred_ratio": [width, height], "actual_ratio": actual,
                            "fitted_height_px": canvas["height_px"], "slot_height_px": slot_height,
                            "suggestion": "Check how the drawing fits the intended publication slot."})
    return {"scope": "Whole native drawing at the fitted width. Design observations are advisory.", "review_selector": selector,
            "review_prompts": prompts, "layout": layout, **style}


def assess(svg: Path, geometry: Path, profile: dict, *, guides: Path | None = None) -> dict:
    """Evaluate display checks against the original native SVG and its matching JSON."""
    validate_profile(profile)
    drawing = Drawing(Path(svg), Path(geometry), profile, guides=guides)
    browser = measure(drawing, profile)
    scale, checks = browser["scale"], list(drawing.group_checks)
    if profile["path"]:
        checks = [c for c in checks if set(c["evidence"]["routes"]).intersection(drawing.path)]
    limits = profile["thresholds"]

    def check(metric, id_, value, threshold, units, evidence, *, upper=False, reason=None):
        satisfied = value is not None and (value <= threshold if upper else value >= threshold)
        status = "unmeasured" if reason else "pass" if satisfied else "fail"
        entry = {"metric": metric, "id": id_, "status": status, "value": value,
                 "threshold": threshold, "units": units, "evidence": evidence}
        if reason:
            entry["reason"] = reason
        checks.append(entry)

    def contrast(metric, id_, detail, limit):
        value = detail.get("contrast")
        check(metric, id_, value, limits[limit], "ratio", detail, reason=(
            detail.get("reason") or "No fully covered foreground pixels at this scale"
        ) if value is None else None)

    def ink(kind, id_, detail, extent_threshold=None):
        reason = detail.get("reason")
        check(f"{kind}-visible", id_, detail.get("visible"), 1, "boolean", detail, reason=reason)
        check(f"{kind}-clipped", id_, detail.get("clipped"), 0, "boolean", detail, upper=True, reason=reason)
        if extent_threshold is not None:
            check(f"{kind}-extent", id_, detail.get("extent_px"), limits[extent_threshold], "css-px",
                  detail, reason=reason)
        contrast(f"{kind}-contrast", id_, detail, "min_text_contrast" if kind == "glyph"
                 else "min_graphic_contrast")

    if drawing.graph_connectors:
        selected = set(drawing.path)
        review = drawing.graph_connectors
        for group in review["shared_trunks"]:
            if profile["path"] and not selected.intersection(group["edge_ids"]):
                continue
            check("shared-trunk-structure", group["id"], len(group["issues"]), 0, "count", group, upper=True)
        for group in review["groups"]:
            if profile["path"] and not selected.intersection(group["edge_ids"]):
                continue
            check("connector-corridor", group["id"], group["min_clear_gap_px"],
                  review["thresholds"]["min_clear_gap_px"], "css-px", group)
            if len(group["tracks"]) >= 3:
                check("connector-spacing-unevenness", group["id"], group["gap_spread_px"],
                      review["thresholds"]["max_gap_spread_px"], "css-px", group, upper=True)
        for detour in review["detours"]:
            if profile["path"] and detour["id"] not in selected:
                continue
            check("connector-detour", detour["id"], detour["saving_px"],
                  review["thresholds"]["min_detour_saving_px"], "css-px", detour, upper=True)

    for id_, detail in browser["labels"].items():
        ink("glyph", id_, detail, "min_glyph_height_px")
        if id_.startswith("message:"):
            check("activation-obscures-label", id_, len(detail.get("obscuring_activations", [])), 0,
                  "count", detail, upper=True, reason=detail.get("reason"))

        if drawing.symbols and id_.startswith("span:"):
            contacts = detail.get("route_contacts")
            for metric, symbol in (("caption-on-shaft", False), ("caption-on-symbol", True)):
                hits = [hit for hit in contacts or [] if (hit["route"] in drawing.symbols.member_ids) == symbol]
                check(metric, id_, len(hits) if contacts is not None else None, 0, "count",
                      {"route_contacts": hits}, upper=True, reason=detail.get("reason"))

    for id_, detail in browser["groups"].items():
        group = drawing.ink_groups[id_]
        evidence = {**group, **detail}
        if group["kind"] == "reporting-bus":
            ink("reporting-ink", id_, evidence)
        elif group["kind"] == "graph-trunk":
            ink("graph-trunk-ink", id_, evidence)
        else:
            symbol = drawing.symbols.groups[id_]
            check("symbol-structure", id_, len(symbol["issues"]), 0, "count", symbol, upper=True)
            ink("symbol-ink", id_, evidence, "min_arrow_extent_px")
        invisible = detail.get("invisible_members")
        check("group-members-visible", id_, len(invisible) if invisible is not None else None, 0,
              "invisible members", evidence, upper=True, reason=detail.get("reason"))

    for id_, triangle in drawing.uml_triangles.items():
        check("symbol-structure", id_, len(triangle["issues"]), 0, "count", triangle, upper=True)

    if drawing.c4:
        # These notation cards have filled rectangular outlines. A host frame
        # is intentionally permeable. Ignore grazing the card border.
        boxes = {n["id"]: pad(tuple(n[k] for k in ("x", "y", "width", "height")), -0.5)
                 for n in drawing.model["nodes"]}
        for route in drawing.routes.values():
            pieces = [chord for i, part in enumerate(route.parts) for chord in Primitive(i, part).chords]
            blockers = [key for key, box in boxes.items() if key not in (route.source, route.target)
                        and any(line_hits_box(piece.start, piece.end, box) for piece in pieces)]
            check("c4-route-through-card", route.id, len(blockers), 0, "cards",
                  {"card_ids": blockers, "suggestion": "Move the competing card or change the route attachment."}, upper=True)

    for id_, detail in browser["routes"].items():
        if id_ not in drawing.graph_trunks:
            ink("stroke", id_, detail["stroke"])
        if "arrow" in detail:
            ink("arrow", id_, detail["arrow"], "min_arrow_extent_px")

    for id_ in drawing.path:
        # Inspect every piece of the chosen relationship against outside ink.
        # Within a symbol, omit only joins whose complete construction was verified.
        parts = [id_, *drawing.symbol_members.get(id_, [])]
        pairs = []
        seen = set()
        for part_id in parts:
            route = drawing.routes[part_id]
            family = drawing.reporting.get(part_id)
            trunk = drawing.graph_trunks.get(part_id)
            for peer, other in drawing.routes.items():
                pair_key = frozenset((part_id, peer))
                if part_id == peer or pair_key in seen:
                    continue
                seen.add(pair_key)
                if drawing.symbols and drawing.symbols.intended_contact(part_id, peer):
                    continue
                pair = trace_pair(route, other, scale, family if drawing.reporting.get(peer) is family else None,
                                  trunk if drawing.graph_trunks.get(peer) is trunk else None)
                if len(parts) > 1:
                    pair["component"] = part_id
                pairs.append(pair)
        curve_unknown = any(pair["uncertain_curve_contacts"] for pair in pairs)
        evidence = {"pairs": [pair for pair in pairs if pair["proper_crossings_pt"] or pair["shared_runs"]
                               or pair["intended_reporting_runs"] or pair.get("intended_trunk_runs")
                               or pair["uncertain_curve_contacts"]], "peer_count": len(pairs),
                    "contact_tolerances": contact_tolerances()}
        count = sum(len(pair["proper_crossings_pt"]) for pair in pairs)
        limit = limits["max_crossings"]
        check("path-crossings", id_, count, limit, "count", evidence, upper=True, reason=(
            "Some rendered path contacts could not be resolved at the reported tolerances"
        ) if curve_unknown and count <= limit else None)
        measured_runs = [run for pair in pairs if not pair["dash_phase_unmeasured"]
                         for run in pair["shared_runs"]]
        length = sum(run["length_px"] for run in measured_runs)
        length_error = sum(run.get("length_error_px", 0) for run in measured_runs)
        limit = limits["max_shared_stroke_px"]
        unknown = curve_unknown or any(pair["dash_phase_unmeasured"] for pair in pairs)
        reason = None
        if length - length_error <= limit < length + length_error:
            reason = "The shared-length error interval straddles the threshold"
        elif unknown and length - length_error <= limit:
            reason = "Some rendered path contacts or shared dashed runs are unmeasured"
        check("path-shared-stroke", id_, length, limit, "css-px",
              {**evidence, "length_error_px": length_error}, upper=True, reason=reason)

    aesthetics = composition_review(drawing, profile, browser)
    if drawing.polish_guides:
        alignment = aesthetics["layout"]["alignment"]["automatic_review"]
        constraint = alignment["scope"] if alignment["status"] == "notation-constrained" else None
        aesthetics["polish_guides"] = polish_guide_review(drawing.polish_guides, scale, position_constraint=constraint)
    result = {
        "version": 1, "profile": profile, "inputs": {"svg": str(svg), "geometry": str(geometry)},
        "review": review_for(aesthetics["review_selector"]),
        "display": {key: browser[key] for key in ("scale", "width_px", "height_px", "sampling_per_px", "browser")},
        "eligible": {"path": drawing.path, "labels": list(browser["labels"]), "arrows": [
            id_ for id_ in drawing.path if drawing.routes[id_].head != "none"
        ]},
        "ink_groups": [drawing.ink_groups[id_] for id_ in browser["groups"]],
        "nested_activations": drawing.nested_activations(),
        "appearance_advice": connector_review(drawing, profile),
        "aesthetics": aesthetics,
        "checks": checks,
        "counts": {status: sum(item["status"] == status for item in checks)
                   for status in ("pass", "fail", "unmeasured")},
    }
    if drawing.graph_connectors is not None:
        result["graph_connector_review"] = drawing.graph_connectors
    if drawing.c4 is not None:
        result["c4"] = drawing.c4
    if drawing.chart_marks:
        result["chart_marks"] = [{key: mark[key] for key in ("id", "kind", "label", "unit", "value", "share") if key in mark}
                                 for mark in drawing.chart_marks.values()]
    return result


def reading_findings(result):
    findings = []
    for check in result["checks"]:
        if check["status"] == "pass":
            continue
        finding = {key: check[key] for key in ("id", "metric", "status", "value", "threshold", "units", "reason") if key in check}
        evidence = check["evidence"]
        keys = ("route_contacts", "issues", "invalid_routes", "invisible_members", "obscuring_activations",
                "visible_bounds_px", "manager", "routes")
        if check["metric"] in {"connector-corridor", "connector-spacing-unevenness", "connector-detour", "shared-trunk-structure"}:
            keys += ("edge_ids", "location", "min_clear_gap_px", "clear_gaps_px", "gap_spread_px", "sustained_length_px",
                     "suggested_alternative", "trials", "applicability", "limits", "verified", "shared_segments_pt",
                     "candidate_points_pt", "rebind", "saving_px")
            keys += ("port_additions", "longest_pair_witness")
        if check["metric"].endswith("-contrast"):
            keys += ("weakest", "contrast_samples", "below_contrast_limit")
        witness = {key: evidence[key] for key in keys if key in evidence and evidence[key] is not None}
        if "pairs" in evidence:
            relevant = "proper_crossings_pt" if check["metric"] == "path-crossings" else "shared_runs"
            witness["peers"] = sorted({pair["peer"] for pair in evidence["pairs"]
                                       if pair[relevant] or pair["uncertain_curve_contacts"]})
        if check["metric"] == "c4-route-through-card":
            witness.update({key: evidence[key] for key in ("card_ids", "suggestion")})
        if witness:
            finding["evidence"] = witness
        findings.append(finding)
    return findings


def reading_hints(result):
    aesthetics = result["aesthetics"]
    hints = {"version": result["version"], "task": result["profile"]["task"],
             "notation": result["profile"]["notation"], "review": result["review"], "display": result["display"],
             "counts": result["counts"], "requested_path": result["profile"]["path"],
             "alignment_review": aesthetics["layout"]["alignment"]["automatic_review"],
             "appearance_advice": result["appearance_advice"],
             "review_prompt_count": len(aesthetics["review_prompts"]),
             "review_prompts": aesthetics["review_prompts"], "reading_findings": reading_findings(result)}
    if "polish_guides" in aesthetics:
        hints["polish_guides"] = aesthetics["polish_guides"]
    if "graph_connector_review" in result:
        hints["graph_connector_review"] = result["graph_connector_review"]
    if "c4" in result:
        hints["c4"] = result["c4"]
    if "chart_marks" in result:
        hints["chart_marks"] = result["chart_marks"]
    if hints["notation"] == "sequence":
        hints["nested_activations"] = result["nested_activations"]
    return hints


def run(args):
    profile = read_json(args.profile)
    if args.width is not None:
        validate_profile(profile)
        profile["viewport"]["width_px"] = args.width
    result = assess(args.svg, args.geometry, profile, guides=args.guides)
    if args.hints:
        return reading_hints(result)
    if args.aesthetics:
        report = {key: result[key] for key in ("version", "profile", "review", "inputs", "display", "counts", "appearance_advice", "aesthetics")}
        report["reading_findings"] = reading_findings(result)
        return report
    return result


def bind(subparsers):
    parser = subparsers.add_parser(
        "assess", help=__doc__, description=(
            "Evaluate a diagram reading profile in local Chrome or Chromium. "
            "An empty path selects all routes and notation spans. Pass CHROME in the environment "
            "if the executable is outside its usual location."
        ),
    )
    parser.add_argument("profile", type=Path, help="Rexx-authored reading profile JSON")
    parser.add_argument("svg", type=Path, help="original native SVG")
    parser.add_argument("geometry", type=Path, help="matching native geometry JSON")
    parser.add_argument("--width", type=int, metavar="CSS_PX",
                        help="fit to this width within the profile's height limit (1–4096 CSS pixels)")
    parser.add_argument("--guides", type=Path, metavar="FILE",
                        help="report advisory alignment for sibling boxes named in guide JSON "
                             f"(anchors are {', '.join(GUIDE_ANCHORS)})")
    detail = parser.add_mutually_exclusive_group()
    detail.add_argument("--hints", action="store_true",
                        help="return automatic alignment warnings, ordered edit trials and reading findings")
    detail.add_argument("--aesthetics", action="store_true",
                        help="return layout, spacing, proportion, typography and palette observations "
                             "with their witnesses and the reading-check counts")
    parser.set_defaults(handler=run)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    bind(parser.add_subparsers(required=True))
    arguments = parser.parse_args()
    try:
        print(json.dumps(arguments.handler(arguments), indent=2))
    except (OSError, ValueError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")
