"""Scan and crop matching cREXX SVG and geometry artifacts in world points."""

from collections import defaultdict
from itertools import combinations
import json
from math import isclose, isfinite
from pathlib import Path
import xml.etree.ElementTree as ET

from diagram_curve_geometry import CHORD_MAX_ERROR, Primitive, contact_tolerances, path_contacts
from diagram_inspector import (
    SVG, PORT_TOLERANCE, InspectionError, Segment, check_span_width, collection, compare_pair, enclosing_frame_boxes,
    enclosing_frames, geometry_values, indexed, matches_point, measure_frame_clearances, orthogonal_route,
    owner_box, reject_svg_overrides, rendered_path, span_path, svg_collection, svg_frame_ports, svg_values,
)
from diagram_scorecard import check_outline


RECT_KEYS = ("x", "y", "width", "height")
NEAR_PT = 12
PADDING_PT = 16
CHART_MARK_KINDS = {"chart-pie": "slice", "chart-bar": "bar", "chart-line": "point"}


def box_attributes(box):
    return {key: f"{value:.17g}" for key, value in zip(RECT_KEYS, box)}


def bounds_for(points):
    x, y = zip(*points)
    return min(x), min(y), max(x) - min(x), max(y) - min(y)


def union(boxes):
    return bounds_for(point for x, y, width, height in boxes
                      for point in ((x, y), (x + width, y + height)))


def intersect(first, second):
    x, y, w, h = first
    xx, yy, ww, hh = second
    left, top = max(x, xx), max(y, yy)
    right, bottom = min(x + w, xx + ww), min(y + h, yy + hh)
    return (left, top, right - left, bottom - top) if left <= right and top <= bottom else None


def pad(box, margin):
    x, y, width, height = box
    return x - margin, y - margin, width + 2 * margin, height + 2 * margin


def validate_tree(svg):
    # Original renderer output uses local paint references and simple SVG
    # marks. Restrict the input to those marks before writing a standalone crop.
    tags = {SVG + tag for tag in ("svg", "defs", "g", "rect", "path", "text", "title", "circle",
                                  "clipPath", "marker")}
    ids = set()
    for item in svg.iter():
        if item.tag not in tags:
            raise InspectionError(f"Unsupported SVG element {item.tag!r}")
        id_ = item.get("id")
        if id_ is not None:
            if not id_ or id_ in ids:
                raise InspectionError(f"Missing or duplicate SVG element ID {id_!r}")
            ids.add(id_)
        if any(name.split("}")[-1].lower().startswith("on") or name.split("}")[-1] == "href"
               for name in item.attrib):
            raise InspectionError("Unsupported SVG event or link attribute")
        reject_svg_overrides(item, item.tag.removeprefix(SVG),
                             allowed={"clip-path", "stroke-dasharray", "opacity"})
    for item in svg.iter():
        for name in ("marker-start", "marker-mid", "marker-end", "clip-path", "fill", "stroke"):
            value = item.get(name, "").strip()
            if "url(" in value.lower() and (not value.startswith("url(#") or not value.endswith(")")
                                            or value[5:-1] not in ids):
                raise InspectionError(f"Unsupported SVG paint reference {value!r}")


def native_points(item, context):
    raw = item.get("points")
    if not isinstance(raw, list) or len(raw) < 2:
        raise InspectionError(f"{context} requires at least two points")
    return [geometry_values(point, 2, context) for point in raw]


def travel(start, end):
    return sum(abs(a - b) for a, b in zip(start, end))


def route_reading(edge, points, ends):
    legs = [(abs(x - xx), abs(y - yy)) for (x, y), (xx, yy) in zip(points, points[1:])]
    distance = travel(ends["source"]["point"], ends["target"]["point"])
    length = sum(dx + dy for dx, dy in legs)
    if not isfinite(length) or not isfinite(distance):
        raise InspectionError(f"Edge {edge['id']!r}: routing spine length exceeds the supported range")
    if any(min(dx, dy) > PORT_TOLERANCE for dx, dy in legs):
        reason = "Routing spine has a non-orthogonal leg"
    elif not length:
        reason = "Routing spine has no positive-length leg"
    else:
        reason = None
    axes = [dx > dy for dx, dy in legs if dx or dy]
    return {"id": edge["id"], **ends, "endpoint_distance_pt": distance,
            "length_pt": None if reason else length,
            "detour_pt": None if reason else max(0, length - distance),
            "bends": None if reason else sum(a != b for a, b in zip(axes, axes[1:])),
            "spine_unsupported": reason}


def check_arrow(path, head, context):
    markers = {"none": None, "filled": "url(#arrow)", "open": "url(#arrow-open)"}
    if (not isinstance(head, str) or head not in markers or path.get("marker-end") != markers[head]
            or "marker-start" in path.attrib or "marker-mid" in path.attrib):
        raise InspectionError(f"{context}: SVG arrowhead differs from geometry")


def straight_runs(commands):
    segments, primitives, reason = orthogonal_route(commands)
    if reason:
        # A flowing or diagonal command does not erase adjacent straight runs.
        primitives = [Primitive(i, (previous[-2:],) + tuple(command[j:j + 2] for j in range(1, len(command), 2)))
                      for i, (previous, command) in enumerate(zip(commands, commands[1:]), 1)]
        for primitive in primitives:
            if len(primitive.points) != 2:
                continue
            start, end = primitive.points
            if start == end or all(a != b for a, b in zip(start, end)):
                continue
            axis = int(start[0] == end[0])
            low, high = sorted((start[axis], end[axis]))
            segments.append(Segment(primitive.command_index, axis, start[1 - axis], low, high))
    return segments, primitives, reason


def read_chart_marks(owner, group, box):
    expected = collection(owner, "marks")
    paths = indexed(((path.get("data-mark"), path) for path in group.findall(f"{SVG}path[@data-mark]")),
                    "SVG chart marks")
    kind = CHART_MARK_KINDS.get(owner.get("shape"))
    if paths.keys() != expected.keys() or bool(expected) != bool(kind):
        raise InspectionError(f"Node {owner['id']!r}: SVG and geometry chart marks differ")
    result = {}
    for id_, mark in expected.items():
        context = f"Chart mark {id_!r}"
        element = paths[id_]
        datum = mark.get("datum")
        if (not isinstance(datum, str) or not datum or id_ != f"{owner['id']}:{datum}"
                or mark.get("kind") != kind or element.get("data-mark-kind") != kind
                or any(not isinstance(mark.get(key), str) or not mark[key] for key in ("label", "unit"))):
            raise InspectionError(f"{context}: inconsistent mark identity or metadata")
        value, = geometry_values([mark.get("value")], 1, context)
        if kind == "slice":
            share, = geometry_values([mark.get("share")], 1, context)
            if value < 0 or not 0 <= share <= 1:
                raise InspectionError(f"{context}: expected a nonnegative value and a share in 0..1")
        elif "share" in mark:
            raise InspectionError(f"{context}: only pie slices have shares")
        if (any(mark.get(key) != element.get(key) for key in ("fill", "stroke"))
                or element.findtext(SVG + "title") != mark["label"]):
            raise InspectionError(f"{context}: SVG and geometry mark label or paint differ")
        local = geometry_values(mark.get("local"), 2, context)
        anchor = geometry_values(mark.get("anchor"), 2, context)
        if any(not 0 <= value <= 1 for value in local) or not matches_point(
                anchor, [box[i] + value * box[i + 2] for i, value in enumerate(local)]):
            raise InspectionError(f"{context}: mark anchor differs from its chart coordinates")
        commands = rendered_path(element, mark.get("path"), context, allow_subpaths=True)
        check_outline(id_, element, mark, box)
        bounds = bounds_for(point for command in commands for point in zip(command[1::2], command[2::2]))
        result[id_] = (mark, element, bounds)
    if kind == "slice":
        total = sum(mark["value"] for mark in expected.values())
        if not isfinite(total) or total <= 0 or any(
                not isclose(mark["share"], mark["value"] / total, rel_tol=1e-10, abs_tol=1e-13)
                for mark in expected.values()):
            raise InspectionError(f"Node {owner['id']!r}: pie shares must match the positive total")
    return result


class Drawing:
    """Validate the native pair once and retain its world-space marks."""

    def __init__(self, svg, geometry, *, svg_root=None, geometry_model=None):
        self.inputs = (Path(svg), Path(geometry))
        try:
            model = (json.loads(self.inputs[1].read_text(encoding="utf-8"))
                     if geometry_model is None else geometry_model)
            self.svg = ET.parse(self.inputs[0]).getroot() if svg_root is None else svg_root
        except (UnicodeError, json.JSONDecodeError, ET.ParseError) as error:
            raise InspectionError(f"Could not read diagram artifacts: {error}") from error
        if (not isinstance(model, dict) or type(model.get("version")) is not int or model["version"] != 1
                or model.get("units") != "pt" or model.get("orientation") != "x-right-y-down"):
            raise InspectionError("Expected version 1 cREXX geometry in points with x-right-y-down orientation")
        if self.svg.tag != SVG + "svg":
            raise InspectionError("Expected an original cREXX SVG")
        validate_tree(self.svg)
        reject_svg_overrides(self.svg, "SVG root")
        self.bounds = geometry_values(model.get("bounds"), 4, "Geometry bounds")
        view = svg_values(self.svg.get("viewBox", "").split(), 4, "SVG viewBox")
        if (min(self.bounds[2:]) <= 0 or view != self.bounds
                or any(not isfinite(self.bounds[i] + self.bounds[i + 2]) for i in (0, 1))):
            raise InspectionError("SVG viewBox and geometry bounds differ or are empty")
        self.nodes = collection(model, "nodes", required=True)
        self.frames = collection(model, "containers")
        self.edges = collection(model, "edges", required=True)
        self.spans = collection(model, "spans")
        self.boxes = collection(model, "anchored_boxes")
        if self.nodes.keys() & self.frames.keys():
            raise InspectionError("Geometry nodes and frames use some of the same IDs")
        self.owners = {id_: (kind, item) for kind, items in (("node", self.nodes), ("container", self.frames))
                       for id_, item in items.items()}
        self.groups = svg_collection(self.svg, "g", "data-id", self.owners.keys())
        self.paths = svg_collection(self.svg, "path", "data-id", self.edges.keys())
        self.span_groups = svg_collection(self.svg, "g", "data-span-id", self.spans.keys())
        self.box_elements = svg_collection(self.svg, "rect", "data-box-id", self.boxes.keys())
        self.markers = svg_frame_ports(self.svg)
        self.owner_bounds = {}
        self.ports = {}
        self.chart_marks = {}
        for id_ in self.owners:
            self.read_owner(id_)
        if len(self.svg.findall(f".//{SVG}path[@data-mark]")) != len(self.chart_marks):
            raise InspectionError("SVG chart marks must belong to their geometry chart node")
        if self.markers.keys() != {key for key in self.ports if key[0] in self.frames}:
            raise InspectionError("SVG frame marker IDs differ from geometry frame ports")
        self.span_commands = {}
        self.read_overlays()
        self.routes, self.segments, self.primitives = {}, {}, {}
        self.attachments, self.commands = {}, {}
        self.unsupported = {}
        for id_, edge in self.edges.items():
            self.read_route(id_, edge)

    def read_owner(self, id_):
        kind, owner = self.owners[id_]
        group = self.groups[id_]
        context = f"{'Frame' if kind == 'container' else 'Node'} {id_!r}"
        reject_svg_overrides(group, context)
        box = owner_box(id_, owner, group)
        self.owner_bounds[id_] = box
        enclosing_frames(id_, self.owners, self.frames)
        bodies = group.findall(SVG + ("path[@data-part='outline']" if "shape" in owner else "rect"))
        if len(bodies) != 1:
            raise InspectionError(f"{context}: expected one SVG body outline")
        if "shape" in owner:
            check_outline(id_, bodies[0], owner.get("drawing"), box)
        else:
            drawn = svg_values([bodies[0].get(key, "") for key in RECT_KEYS], 4, context)
            if drawn != box:
                raise InspectionError(f"{context}: SVG rectangle differs from geometry bounds")
        reject_svg_overrides(bodies[0], context)
        ports = owner.get("ports", {} if kind == "container" else None)
        if not isinstance(ports, dict):
            raise InspectionError(f"{context}: expected named geometry ports")
        if not isinstance(owner.get("label"), str):
            raise InspectionError(f"{context}: expected a geometry label")
        if kind == "container":
            labels = [group.find(SVG + "title"), group.find(f"{SVG}svg/{SVG}text")]
        else:
            labels = [] if owner.get("texts") else [group.find(SVG + "text")]
            self.check_node_texts(owner, group, context)
            self.chart_marks.update({mark_id: (id_, *mark) for mark_id, mark in read_chart_marks(owner, group, box).items()})
        if any(label is None or (label.text or "") != owner["label"] for label in labels):
            raise InspectionError(f"{context}: SVG label differs from geometry label")
        for port_id, port in ports.items():
            if not port_id or (kind == "container" and not isinstance(port, dict)):
                raise InspectionError(f"{context}: invalid port {port_id!r}")
            point = geometry_values(port.get("point") if kind == "container" else port, 2,
                                    f"{context} port {port_id!r}")
            if kind == "container":
                marker = self.markers.get((id_, port_id))
                if marker is None:
                    raise InspectionError(f"{context}: missing SVG marker for port {port_id!r}")
                location = svg_values([marker.get(key, "") for key in ("cx", "cy")], 2, context)
                if point != location:
                    raise InspectionError(f"{context}: SVG marker differs from geometry for {port_id!r}")
                reject_svg_overrides(marker, context)
            x, y, w, h = box
            px, py = point
            if (intersect(pad(box, PORT_TOLERANCE), (*point, 0, 0)) is None
                    or min(abs(px - x), abs(px - x - w), abs(py - y), abs(py - y - h)) > PORT_TOLERANCE):
                raise InspectionError(f"{context}: port {port_id!r} is outside its owner's boundary")
            self.ports[id_, port_id] = point

    @staticmethod
    def check_node_texts(owner, group, context):
        expected = collection(owner, "texts")
        texts = group.findall(f"{SVG}g/{SVG}text")
        if len(texts) != len(expected) or {text.get("data-text-id") for text in texts} != expected.keys():
            raise InspectionError(f"{context}: SVG text IDs differ from geometry text IDs")
        for text in texts:
            run = expected[text.attrib["data-text-id"]]
            point = geometry_values(run.get("point"), 2, f"{context} text anchor")
            drawn = svg_values([text.get(key, "") for key in ("x", "y")], 2, f"{context} SVG text anchor")
            if point != drawn or (text.text or "") != run.get("text") or text.get("text-anchor") != run.get("align"):
                raise InspectionError(f"{context}: SVG text differs from geometry text")

    def read_overlays(self):
        for id_, span in self.spans.items():
            context = f"Span {id_!r}"
            points = native_points(span, context)
            paths = self.span_groups[id_].findall(SVG + "path")
            if len(paths) != 1:
                raise InspectionError(f"{context}: expected one SVG path")
            check_span_width(paths[0], span, context)
            self.span_commands[id_] = rendered_path(paths[0], span_path(span), context)
            check_arrow(paths[0], span.get("head"), context)
            for role, point in (("source", points[0]), ("target", points[-1])):
                owner = span.get(role)
                if not isinstance(owner, str) or owner not in self.owner_bounds:
                    raise InspectionError(f"{context}: unknown {role} owner")
                offset = geometry_values(span.get(role + "_offset"), 2, context)
                origin = self.owner_bounds[owner][:2]
                if not matches_point(point, [a + b for a, b in zip(origin, offset)]):
                    raise InspectionError(f"{context}: {role} offset differs from drawn endpoint")
            texts = self.span_groups[id_].findall(SVG + "text")
            label = span.get("label")
            if not isinstance(label, str) or len(texts) != int(bool(label)):
                raise InspectionError(f"{context}: SVG caption differs from geometry")
            if label:
                pos = geometry_values(span.get("label_position"), 2, context)
                if (texts[0].text != label
                        or svg_values([texts[0].get(k, "") for k in ("x", "y")], 2, context) != pos):
                    raise InspectionError(f"{context}: SVG caption differs from geometry")
        for id_, box in self.boxes.items():
            expected = geometry_values([box.get(key) for key in RECT_KEYS], 4, f"Anchored box {id_!r}")
            drawn = svg_values([self.box_elements[id_].get(key, "") for key in RECT_KEYS], 4, f"Anchored box {id_!r}")
            if min(expected[2:]) <= 0 or drawn != expected:
                raise InspectionError(f"Anchored box {id_!r}: SVG rectangle differs from geometry bounds")

    def read_route(self, id_, edge):
        drawn = self.paths[id_]
        context = f"Edge {id_!r}"
        reject_svg_overrides(drawn, context)
        check_arrow(drawn, edge.get("head", "filled"), context)
        width, = svg_values([drawn.get("stroke-width", "")], 1, f"{context} SVG stroke width")
        if (width <= 0 or drawn.get("stroke", "").strip().lower() in ("", "none", "transparent")
                or drawn.get("fill") != "none"):
            raise InspectionError(f"{context}: expected a visible SVG stroke with positive width")
        points = native_points(edge, f"{context} routing spine")
        commands = rendered_path(drawn, edge.get("path"), context)
        ends = {}
        for role, point, command in (("source", points[0], commands[0]), ("target", points[-1], commands[-1])):
            owner, port = edge.get(role), edge.get(role + "_port")
            if not isinstance(owner, str) or not isinstance(port, str) or (owner, port) not in self.ports:
                raise InspectionError(f"{context}: unknown {role} port {owner!r}.{port!r}")
            if not matches_point(point, self.ports[owner, port]) or not matches_point(point, command[-2:]):
                raise InspectionError(f"{context}: drawn endpoint and routing spine must meet {owner!r}.{port!r}")
            ends[role] = {"owner_id": owner, "owner_kind": self.owners[owner][0],
                          "port_id": port, "point": command[-2:]}
        if not any(command[0] == "C" for command in commands):
            deduped = [point for i, point in enumerate(points) if i == 0 or point != points[i - 1]]
            if [command[-2:] for command in commands] != deduped:
                raise InspectionError(f"{context}: SVG line path differs from routing spine")
        self.routes[id_] = route_reading(edge, points, ends)
        if "clearance" in edge:
            self.routes[id_]["clearance"] = edge["clearance"]
        self.commands[id_] = commands
        self.attachments[id_] = {**ends, "stroke_width": width}
        self.segments[id_], self.primitives[id_], reason = straight_runs(commands)
        if reason:
            self.unsupported[id_] = reason

    def crop(self, selection, crop, output):
        if output.resolve() in {input_.resolve() for input_ in self.inputs}:
            raise InspectionError("Choose an SVG output path separate from the input artifacts")
        _, _, w, h = crop
        scale = max(1, 240 / max(w, h))
        ET.register_namespace("", SVG[1:-1])
        self.svg.set("viewBox", " ".join(f"{value:.17g}" for value in crop))
        self.svg.set("width", f"{w * scale:.8g}pt")
        self.svg.set("height", f"{h * scale:.8g}pt")
        pieces = set(selection["elements"])
        original = list(self.svg)
        self.svg.insert(0, ET.Element(SVG + "title"))
        self.svg[0].text = selection["title"]
        self.svg.insert(1, ET.Element(SVG + "rect", {**box_attributes(crop), "fill": "#ffffff"}))
        for element in original:
            if element.tag == SVG + "defs" or element.get("data-part") == "canvas":
                continue
            if element not in pieces:
                element.set("opacity", "0.22")
            elif element.tag == SVG + "path":
                highlight_path(self.svg, element)
        if selection["kind"] == "mark":
            owner, _, element, _ = self.chart_marks[selection["id"]]
            group = self.groups[owner]
            for child in group:
                if child is not element:
                    child.set("opacity", "0.22")
            highlight_path(group, element)
        if selection.get("port_point") is not None:
            px, py = selection["port_point"]
            ET.SubElement(self.svg, SVG + "circle", {"cx": str(px), "cy": str(py), "r": "4",
                          "fill": "none", "stroke": "#b65f11", "stroke-width": "1.5"})
        if "region" in selection:
            ET.SubElement(self.svg, SVG + "rect", {**box_attributes(selection["region"]), "fill": "none",
                          "stroke": "#b65f11", "stroke-width": "1", "stroke-dasharray": "4 3"})
        ET.ElementTree(self.svg).write(output, encoding="utf-8", xml_declaration=True)


def highlight_path(parent, element):
    halo = ET.Element(SVG + "path", {"d": element.attrib["d"], "fill": "none", "stroke": "#d77e20",
                                    "stroke-opacity": "0.65", "stroke-linejoin": "round",
                                    "stroke-width": str(float(element.get("stroke-width", "0")) + 3)})
    parent.insert(list(parent).index(element), halo)


def endpoint_crowding(drawing, near_pt):
    by_owner = defaultdict(dict)
    for edge_id, route in drawing.routes.items():
        for role in ("source", "target"):
            end = route[role]
            owner, port = end["owner_id"], end["port_id"]
            crowd = by_owner[owner].setdefault(port, {"point": end["point"], "sources": [], "targets": []})
            crowd[role + "s"].append(edge_id)
    crowded, neighbours = [], []
    for owner, entries in sorted(by_owner.items()):
        for port, usage in sorted(entries.items()):
            size = len(set(usage["sources"] + usage["targets"]))
            if size > 1:
                crowded.append({"owner_id": owner, "port_id": port, "point": usage["point"],
                                "sources": sorted(usage["sources"]), "targets": sorted(usage["targets"]),
                                "distinct_edge_count": size})
        for (first, a), (second, b) in combinations(sorted(entries.items()), 2):
            distance = travel(a["point"], b["point"])
            if distance <= near_pt:
                neighbours.append({"owner_id": owner, "port_ids": [first, second],
                                   "points": [a["point"], b["point"]], "distance_pt": distance,
                                   "edge_ids": [sorted(set(item["sources"] + item["targets"])) for item in (a, b)]})
    return crowded, neighbours


def pair_readings(drawing, near_pt):
    overlaps, crossings, shared, shared_runs, uncertain = [], [], [], [], []
    for edge_ids in combinations(sorted(drawing.edges), 2):
        runs, ends = compare_pair(edge_ids, drawing.attachments, drawing.segments, drawing.primitives)
        overlaps.extend(run for run in runs if run["centreline_distance"] <= near_pt or run["ink_gap"] <= 0)
        shared.extend(ends)
        contacts, coincidences, unresolved = path_contacts(*(drawing.primitives[id_] for id_ in edge_ids))
        crossings.extend({"edge_ids": edge_ids, **contact} for contact in contacts)
        shared_runs.extend({"edge_ids": edge_ids, **run} for run in coincidences)
        if unresolved:
            uncertain.append(list(edge_ids))
    return overlaps, crossings, shared, shared_runs, uncertain


def check_distance(value, name):
    if not isfinite(value) or value < 0:
        raise InspectionError(f"{name} must be a finite nonnegative distance in points")


def drawing_report(drawing, near_pt):
    check_distance(near_pt, "Near-run threshold")
    overlaps, crossings, shared, shared_runs, uncertain = pair_readings(drawing, near_pt)
    crowded, neighbours = endpoint_crowding(drawing, near_pt)
    frames = {id_: tuple(enclosing_frame_boxes(drawing.svg, edge, drawing.owners, drawing.frames, drawing.groups))
              for id_, edge in drawing.edges.items()}
    borders = measure_frame_clearances(drawing.attachments, drawing.segments, frames, set())
    by_detour = sorted(drawing.routes.values(), key=lambda r: (-(r["detour_pt"] or 0),
                      -(r["length_pt"] or 0), r["id"]))
    return {
        "units": "pt", "orientation": "x-right-y-down", "bounds": drawing.bounds,
        "counts": {"nodes": len(drawing.nodes), "frames": len(drawing.frames), "edges": len(drawing.edges),
                   "spans": len(drawing.spans), "anchored_boxes": len(drawing.boxes)},
        "route_length_basis": "Orthogonal routing spine; endpoint distance is Manhattan distance",
        "routes": by_detour,
        "near_pt": near_pt, "overlaps": overlaps, "crossings": crossings, "shared_endpoints": shared,
        "shared_runs": shared_runs,
        "crowded_ports": crowded, "nearby_ports": neighbours, "frame_clearances": borders,
        "coverage": {
            "crossings": "Transverse crossings in the interiors of rendered line and cubic routes, including joins",
            "shared_runs": "Coincident rendered centerline lengths, with dash phase excluded",
            "curve_contact_tolerances": contact_tolerances(),
            "uncertain_curve_pairs": uncertain,
            "overlaps": "Projected straight SVG runs within near_pt or with touching strokes; gaps exclude arrowheads and joins",
            "frame_clearances": "Visible enclosing-frame borders within 12 pt of straight SVG runs",
            "curved_edges": [id_ for id_, commands in sorted(drawing.commands.items())
                             if any(command[0] == "C" for command in commands)],
            "unsupported_routes": drawing.unsupported,
            "spans": "Spans and anchored boxes remain in crops; spacing counts graph routes only",
        },
    }


def scan(svg, geometry, *, near_pt=NEAR_PT):
    """Return ranked route lengths and measured whole-diagram findings."""
    return drawing_report(Drawing(svg, geometry), near_pt)


def incident_edges(drawing, owner, port=None):
    return sorted(edge_id for edge_id, route in drawing.routes.items()
                  if any(endpoint["owner_id"] == owner and (port is None or endpoint["port_id"] == port)
                         for endpoint in (route["source"], route["target"])))


def lookup(items, id_, kind):
    if id_ not in items:
        raise InspectionError(f"Unknown {kind} ID {id_!r}")
    return items[id_]


def edge_bounds(drawing, id_):
    return bounds_for(command[i:i + 2] for command in drawing.commands[id_]
                      for i in range(1, len(command), 2))


def find_path(drawing, source, target):
    lookup(drawing.owners, source, "path source owner")
    lookup(drawing.owners, target, "path target owner")
    if source == target:
        raise InspectionError("Choose distinct source and target owners for a directed path")
    outgoing, incoming = defaultdict(list), defaultdict(list)
    for edge_id, edge in sorted(drawing.edges.items()):
        outgoing[edge["source"]].append((edge["target"], edge_id))
        incoming[edge["target"]].append((edge["source"], edge_id))

    def visit(graph, start, stop):
        queue, previous = [start], {start: None}
        for owner in queue:
            if owner == stop:
                continue
            for other, edge in graph[owner]:
                if other not in previous:
                    previous[other] = (owner, edge)
                    queue.append(other)
        return previous

    from_source = visit(outgoing, source, target)
    if target not in from_source:
        raise InspectionError(f"No directed path from {source!r} to {target!r}")
    to_target = visit(incoming, target, source)
    ids = sorted(id_ for id_, edge in drawing.edges.items()
                 if edge["source"] in from_source and edge["target"] in to_target
                 and edge["source"] != target and edge["target"] != source)
    shortest, owner = [], target
    while owner != source:
        owner, edge = from_source[owner]
        shortest.append(edge)
    return ids, list(reversed(shortest))


def line_hits_box(start, end, box):
    x, y, w, h = box
    before, after = 0.0, 1.0
    for start_, end_, low, high in zip(start, end, (x, y), (x + w, y + h)):
        delta = end_ - start_
        if delta == 0:
            if not low <= start_ <= high:
                return False
            continue
        enter, leave = sorted(((low - start_) / delta, (high - start_) / delta))
        before, after = max(before, enter), min(after, leave)
        if before > after:
            return False
    return True


def region_hit(commands, box):
    """Return yes/no, or None for an unresolved cubic at the region boundary."""
    uncertain = False
    for i, (previous, command) in enumerate(zip(commands, commands[1:]), 1):
        start, end = previous[-2:], command[-2:]
        if command[0] == "L":
            if line_hits_box(start, end, box):
                return True
            continue
        if line_hits_box(start, start, box) or line_hits_box(end, end, box):
            return True
        points = (start, command[1:3], command[3:5], end)
        if intersect(bounds_for(points), box) is None:
            continue
        try:
            chords = Primitive(i, points).chords
        except ValueError:
            uncertain = True
            continue
        inner, outer = pad(box, -CHORD_MAX_ERROR), pad(box, CHORD_MAX_ERROR)
        if min(inner[2:]) >= 0 and any(line_hits_box(c.start, c.end, inner) for c in chords):
            return True
        uncertain |= any(line_hits_box(c.start, c.end, outer) for c in chords)
    return None if uncertain else False


def select_region(drawing, region):
    owners = sorted(id_ for id_, bounds in drawing.owner_bounds.items() if intersect(bounds, region) is not None)
    hits = {id_: region_hit(commands, region) for id_, commands in drawing.commands.items()}
    ids = sorted(id_ for id_, hit in hits.items() if hit)
    uncertain = sorted(id_ for id_, hit in hits.items() if hit is None)
    span_hits = {id_: region_hit(commands, region) for id_, commands in drawing.span_commands.items()}
    spans = sorted(id_ for id_, hit in span_hits.items() if hit)
    boxes = sorted(id_ for id_, box in drawing.boxes.items()
                   if intersect(tuple(box[key] for key in RECT_KEYS), region) is not None)
    ports = sorted(key for key, point in drawing.ports.items() if line_hits_box(point, point, region))
    return {"title": "Diagram region", "kind": "rect", "bounds": region, "region": region,
            "owners": owners, "edge_ids": ids,
            "possible_edge_ids": uncertain, "span_ids": spans, "anchored_box_ids": boxes,
            "possible_span_ids": sorted(id_ for id_, hit in span_hits.items() if hit is None),
            "port_ids": ports, "elements": [drawing.groups[id_] for id_ in owners]
            + [drawing.paths[id_] for id_ in ids] + [drawing.span_groups[id_] for id_ in spans]
            + [drawing.box_elements[id_] for id_ in boxes]
            + [drawing.markers[key] for key in ports if key in drawing.markers],
            "membership_basis": "Owner/box bounds, named port points, and drawn connector/span centrelines"}


def select(drawing, kind, value):
    if kind == "rect":
        return select_region(drawing, value)
    if kind == "mark":
        owner, mark, _element, bounds = lookup(drawing.chart_marks, value, "chart mark")
        return {"title": mark["label"], "kind": kind, "id": value, "owners": [owner],
                "bounds": bounds, "edge_ids": [], "mark": mark, "elements": [drawing.groups[owner]]}
    if kind in ("node", "frame"):
        item = lookup(drawing.nodes if kind == "node" else drawing.frames, value, kind)
        return {"title": item["label"], "kind": kind, "id": value, "owners": [value],
                "bounds": drawing.owner_bounds[value], "edge_ids": incident_edges(drawing, value),
                "elements": [drawing.groups[value]] + [marker for (owner, _), marker in drawing.markers.items()
                                                       if owner == value]}
    if kind == "port":
        owner, port = value
        lookup(drawing.owners, owner, "port owner")
        point = lookup(drawing.ports, (owner, port), "port")
        ids = incident_edges(drawing, owner, port)
        return {"title": f"{owner} · {port}", "kind": kind, "owners": [owner], "port_id": port,
                "port_point": point, "bounds": (*point, 0, 0), "edge_ids": ids,
                "elements": [drawing.paths[id_] for id_ in ids]
                + ([drawing.markers[owner, port]] if (owner, port) in drawing.markers else [])}
    if kind == "span":
        span = lookup(drawing.spans, value, "span")
        owners = sorted({span["source"], span["target"]})
        commands = drawing.span_commands[value]
        points = (p for command in commands for p in zip(command[1::2], command[2::2]))
        # Keep the owners as context. Allow room for a centered native caption.
        boxes = [pad(bounds_for(points), span.get("stroke_width", 0) / 2),
                 *(drawing.owner_bounds[owner] for owner in owners)]
        if span["label"]:
            x, y = span["label_position"]
            width = 12 * len(span["label"])
            boxes.append((x - width / 2, y - 12, width, 16))
        return {"title": span["label"] or value, "kind": kind, "id": value, "owners": owners,
                "span_ids": [value], "bounds": union(boxes), "edge_ids": [],
                "elements": [drawing.span_groups[value], *(drawing.groups[owner] for owner in owners)]}
    if kind == "edge":
        lookup(drawing.edges, value, "edge")
        ids, title, path_fields = [value], value, {}
    else:
        source, target = value
        ids, shortest = find_path(drawing, source, target)
        title = f"{source} → {target}"
        path_fields = {"shortest_edge_ids": shortest,
                       "path_basis": "Directed route corridor with one fewest-edge path in traversal order"}
    owners = sorted({drawing.edges[id_][role] for id_ in ids for role in ("source", "target")})
    bounds = union([edge_bounds(drawing, id_) for id_ in ids]
                   + [drawing.owner_bounds[id_] for id_ in owners])
    return {"title": title, "kind": kind, "id": value, "owners": owners, "bounds": bounds,
            "edge_ids": ids, **path_fields,
            "elements": [drawing.paths[id_] for id_ in ids] + [drawing.groups[id_] for id_ in owners]}


def inspect(svg, geometry, *, node=None, frame=None, edge=None, span=None, mark=None, port=None, path=None, rect=None,
            output, padding_pt=PADDING_PT):
    """Write an SVG crop with the original marks highlighted by one selector."""
    check_distance(padding_pt, "Crop padding")
    selectors = [(kind, value) for kind, value in (("node", node), ("frame", frame), ("edge", edge),
                 ("span", span), ("mark", mark), ("port", port), ("path", path), ("rect", rect)) if value is not None]
    if len(selectors) != 1:
        raise InspectionError("Choose exactly one node, frame, edge, span, chart mark, port, directed path or rectangle")
    kind, value = selectors[0]
    if kind in ("port", "path") and (not isinstance(value, (tuple, list)) or len(value) != 2
                                    or any(not isinstance(id_, str) or not id_ for id_ in value)):
        raise InspectionError(f"A {kind} selector requires two IDs")
    if kind == "rect":
        value = geometry_values(list(value), 4, "World rectangle")
        if min(value[2:]) <= 0:
            raise InspectionError("World rectangle needs positive width and height")
    drawing = Drawing(svg, geometry)
    selected = select(drawing, kind, value)
    crop = intersect(drawing.bounds, pad(selected["bounds"], padding_pt))
    if crop is None or min(crop[2:]) <= 0:
        raise InspectionError("The padded selection needs a positive area inside the viewBox")
    output = Path(output)
    drawing.crop(selected, crop, output)
    return {
        "units": "pt", "orientation": "x-right-y-down", "crop_bounds": crop, "output": str(output),
        "selection": {key: val for key, val in selected.items() if key != "elements"},
        "owners": [{"id": id_, "kind": drawing.owners[id_][0], "label": drawing.owners[id_][1]["label"],
                    "bounds": drawing.owner_bounds[id_],
                    "ports": {port: point for (owner, port), point in sorted(drawing.ports.items()) if owner == id_}}
                   for id_ in selected["owners"]],
        "spans": [drawing.spans[id_] for id_ in selected.get("span_ids", [])],
        "routes": [{**drawing.routes[id_], "drawn_bounds": edge_bounds(drawing, id_),
                    "drawn_commands": drawing.commands[id_],
                    "straight_measurement_unsupported": drawing.unsupported.get(id_)}
                   for id_ in selected["edge_ids"]],
    }


def scan_command(args):
    return scan(args.svg, args.geometry or args.svg.with_suffix(".json"), near_pt=args.near_pt)


def inspect_command(args):
    return inspect(args.svg, args.geometry or args.svg.with_suffix(".json"),
                   node=args.node, frame=args.frame, edge=args.edge, span=args.span, mark=args.mark,
                   port=args.port, path=args.path, rect=args.rect, output=args.output, padding_pt=args.padding_pt)


def bind(subparsers):
    scan_parser = subparsers.add_parser("scan", help="find long routes, detours and difficult junctions")
    inspect_parser = subparsers.add_parser("inspect", help="measure and crop part of an original SVG")
    for parser in (scan_parser, inspect_parser):
        parser.add_argument("svg", type=Path, help="native SVG from the cREXX renderer")
        parser.add_argument("geometry", type=Path, nargs="?", help="matching geometry (defaults to the SVG's .json)")
    scan_parser.add_argument("--near-pt", type=float, default=NEAR_PT,
                             help="maximum centreline gap for nearby runs and ports (default: 12 pt)")
    scan_parser.set_defaults(handler=scan_command)
    selector = inspect_parser.add_mutually_exclusive_group(required=True)
    selector.add_argument("--node", metavar="ID", help="crop one node")
    selector.add_argument("--frame", metavar="ID", help="crop one frame")
    selector.add_argument("--edge", metavar="ID", help="show a connector and its endpoint owners")
    selector.add_argument("--span", metavar="ID", help="show a UML relationship, message or timed segment and its owners")
    selector.add_argument("--mark", metavar="CHART:DATUM", help="show one chart mark with its value and unit")
    selector.add_argument("--port", nargs=2, metavar=("OWNER", "PORT"), help="show a named port and its local routes")
    selector.add_argument("--path", nargs=2, metavar=("SOURCE", "TARGET"), help="show directed routes between owners")
    selector.add_argument("--rect", nargs=4, type=float, metavar=("X", "Y", "WIDTH", "HEIGHT"),
                          help="inspect a rectangle in world points")
    inspect_parser.add_argument("--output", type=Path, required=True, help="write the highlighted SVG crop here")
    inspect_parser.add_argument("--padding-pt", type=float, default=PADDING_PT, help="room around the selection in points")
    inspect_parser.set_defaults(handler=inspect_command)
