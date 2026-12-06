"""Measure an original cREXX drawing at a profile's fitted display size."""

import argparse
from dataclasses import dataclass
from html import unescape
from itertools import combinations
import json
from math import hypot
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
from urllib.parse import quote
import xml.etree.ElementTree as ET

from diagram_inspector import (
    SVG, collection, geometry_values, indexed, matches_point, owner_box, rendered_path,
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
SVG_TAGS = {"svg", "g", "title", "defs", "marker", "clipPath", "path", "rect", "text", "circle"}
REFERENCE = re.compile(r"url\(#([A-Za-z][A-Za-z0-9_-]*)\)")
MARKERS = {"filled": "url(#arrow)", "open": "url(#arrow-open)", "none": None}
EPSILON = 1e-6


def read_json(path):
    try:
        return json.loads(Path(path).read_text(encoding="utf-8"))
    except (UnicodeError, json.JSONDecodeError) as error:
        raise ValueError(f"{path}: {error}") from error


def validate_profile(profile):
    fields = {"version", "id", "notation", "task", "viewport", "path", "thresholds"}
    if not isinstance(profile, dict) or profile.keys() != fields:
        raise ValueError(f"Reading profile requires fields {', '.join(sorted(fields))}")
    if type(profile["version"]) is not int or profile["version"] != 1:
        raise ValueError("Expected reading profile version 1")
    if profile["notation"] not in ("graph", "sequence"):
        raise ValueError("Reading notation must be graph or sequence")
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
    def __init__(self, svg, geometry, profile):
        try:
            self.svg = ET.parse(svg).getroot()
        except ET.ParseError as error:
            raise ValueError(f"{svg}: {error}") from error
        model = read_json(geometry)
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
        spans = collection(model, "spans")
        boxes = collection(model, "anchored_boxes")
        sequence = profile["notation"] == "sequence"
        if (sequence and (edges or frames or not spans)) or (not sequence and (spans or boxes)):
            raise ValueError("Reading supports native dependency graphs and synchronous sequences")
        if nodes.keys() & frames.keys():
            raise ValueError("Node and frame IDs must be distinct")
        groups = svg_collection(self.svg, "g", "data-id", nodes.keys() | frames.keys())
        paths = svg_collection(self.svg, "path", "data-id", edges.keys())
        span_groups = svg_collection(self.svg, "g", "data-span-id", spans.keys())
        self.boxes = boxes
        self.labels = []
        self.routes = {}
        for kind, owners in (("node", nodes), ("frame", frames)):
            for id_, owner in owners.items():
                group = groups[id_]
                owner_box(id_, owner, group)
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

        for id_, edge in edges.items():
            self.add_route(id_, edge, paths[id_], edge.get("path"), nodes | frames, "filled")
        for id_, span in spans.items():
            group = span_groups[id_]
            path = group.find(SVG + "path")
            if path is None:
                raise ValueError(f"{id_}: missing SVG span path")
            points = span.get("points")
            if not isinstance(points, list):
                raise ValueError(f"{id_}: expected span points")
            commands = [["M" if i == 0 else "L", *geometry_values(point, 2, id_)]
                        for i, point in enumerate(points)]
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
                add_label(self.labels, f"message:{id_}", text, caption)

        rectangles = svg_collection(self.svg, "rect", "data-box-id", boxes.keys())
        for id_, box in boxes.items():
            context = f"Activation {id_!r}"
            keys = ("x", "y", "width", "height")
            actual = svg_values([rectangles[id_].get(key, "") for key in keys], 4, context)
            expected = geometry_values([box.get(key) for key in keys], 4, context)
            owner = box.get("owner")
            if (actual != expected or min(expected[2:]) <= 0
                    or not isinstance(owner, str) or owner not in nodes):
                raise ValueError(f"{context}: expected a matched rectangle and participant")
            call = self.routes.get(id_.removeprefix("activation-"))
            if not id_.startswith("activation-") or call is None or call.head != "filled" or call.target != owner:
                raise ValueError(f"{context}: expected a native synchronous call activation")

        self.path = profile["path"] or list(self.routes)
        if missing := set(self.path) - self.routes.keys():
            raise ValueError(f"Unknown reading path IDs: {', '.join(sorted(missing))}")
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


def cross(a, b):
    return a[0] * b[1] - a[1] * b[0]


def delta(a, b):
    return (a[0] - b[0], a[1] - b[1])


def within(a, b):
    return (max(a) >= min(b) - EPSILON and max(b) >= min(a) - EPSILON)


def line_contacts(a, b):
    """Return transverse contact candidates and collinear projected intervals."""
    av, bv = delta(a[1], a[0]), delta(b[1], b[0])
    alen, blen = hypot(*av), hypot(*bv)
    if min(alen, blen) <= EPSILON:
        return None, None
    denominator = cross(av, bv)
    offset = delta(b[0], a[0])
    if abs(denominator) > EPSILON * alen * blen:
        u = cross(offset, bv) / denominator
        v = cross(offset, av) / denominator
        if -EPSILON / alen <= u <= 1 + EPSILON / alen and -EPSILON / blen <= v <= 1 + EPSILON / blen:
            return tuple(p + u * d for p, d in zip(a[0], av)), None
    elif abs(cross(offset, av)) <= EPSILON * alen:
        axis = int(abs(av[1]) > abs(av[0]))
        left = max(min(p[axis] for p in a), min(p[axis] for p in b))
        right = min(max(p[axis] for p in a), max(p[axis] for p in b))
        if right - left > EPSILON:
            points = [tuple(p + (at - a[0][axis]) / av[axis] * d for p, d in zip(a[0], av))
                      for at in (left, right)]
            return None, points
    return None, None


def rays(point, parts):
    result = []
    for start, end in (part for part in parts if len(part) == 2):
        line = delta(end, start)
        length = hypot(*line)
        if length <= EPSILON or abs(cross(delta(point, start), line)) > EPSILON * length:
            continue
        if not all(within((p,), (a, b)) for p, a, b in zip(point, start, end)):
            continue
        for end_point in (start, end):
            vector = delta(end_point, point)
            if hypot(*vector) > EPSILON:
                result.append(vector)
    return result


def proper_crossing(point, a, b):
    # Require two incident rays from each route. Mere endpoint contacts and
    # turns through the same quadrant do not separate either route's rays.
    ar, br = rays(point, a), rays(point, b)
    if len(ar) != 2 or len(br) != 2:
        return False
    # Four rays alternate around the intersection exactly when the endpoints
    # of four unit-radius chords cross in the interior of the common circle.
    chord_a, chord_b = (tuple(tuple(value / hypot(*v) for value in v) for v in arms)
                        for arms in (ar, br))
    contact, _ = line_contacts(chord_a, chord_b)
    return contact is not None and all(
        not matches_point(contact, endpoint) for endpoint in (*chord_a, *chord_b)
    )


def trace_pair(a, b, scale):
    candidates, shared, uncertain = [], [], False
    for first_index, first in enumerate(a.parts):
        for second_index, second in enumerate(b.parts):
            if not all(within(p, q) for p, q in zip(zip(*first), zip(*second))):
                continue
            if len(first) != 2 or len(second) != 2:
                uncertain = True
                continue
            contact, run = line_contacts(first, second)
            if contact is not None and not any(matches_point(contact, p) for p in candidates):
                candidates.append(contact)
            if run is not None:
                shared.append({"from_pt": run[0], "to_pt": run[1], "segments": [first_index, second_index],
                               "length_px": hypot(*delta(run[1], run[0])) * scale})
    return {
        "peer": b.id,
        "proper_crossings_pt": [p for p in candidates if proper_crossing(p, a.parts, b.parts)],
        "shared_runs": shared,
        "uncertain_curve_contacts": uncertain,
        "dash_phase_unmeasured": bool(shared) and (a.dashed or b.dashed),
    }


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
    payload = json.dumps({
        "svg": ET.tostring(drawing.svg, encoding="unicode"),
        "bounds": drawing.bounds, "viewport": profile["viewport"],
        "labels": drawing.labels, "routes": [
            {"id": id_, "head": drawing.routes[id_].head} for id_ in drawing.path
        ],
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


def assess(svg: Path, geometry: Path, profile: dict) -> dict:
    """Evaluate display checks against the original native SVG and its matching JSON."""
    validate_profile(profile)
    drawing = Drawing(Path(svg), Path(geometry), profile)
    browser = measure(drawing, profile)
    scale, checks = browser["scale"], []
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

    for id_, detail in browser["labels"].items():
        ink("glyph", id_, detail, "min_glyph_height_px")
        if id_.startswith("message:"):
            check("activation-obscures-label", id_, len(detail.get("obscuring_activations", [])), 0,
                  "count", detail, upper=True, reason=detail.get("reason"))

    for id_, detail in browser["routes"].items():
        ink("stroke", id_, detail["stroke"])
        if "arrow" in detail:
            ink("arrow", id_, detail["arrow"], "min_arrow_extent_px")

    for id_ in drawing.path:
        route = drawing.routes[id_]
        pairs = [trace_pair(route, other, scale) for other in drawing.routes.values() if other.id != id_]
        curve_unknown = any(pair["uncertain_curve_contacts"] for pair in pairs)
        evidence = {"pairs": [pair for pair in pairs if pair["proper_crossings_pt"] or pair["shared_runs"]
                               or pair["uncertain_curve_contacts"]], "peer_count": len(pairs)}
        count = sum(len(pair["proper_crossings_pt"]) for pair in pairs)
        limit = limits["max_crossings"]
        check("path-crossings", id_, count, limit, "count", evidence, upper=True, reason=(
            "Some curved command envelopes intersect another route; exact contacts are unmeasured"
        ) if curve_unknown and count <= limit else None)
        length = sum(run["length_px"] for pair in pairs if not pair["dash_phase_unmeasured"]
                     for run in pair["shared_runs"])
        limit = limits["max_shared_stroke_px"]
        unknown = curve_unknown or any(pair["dash_phase_unmeasured"] for pair in pairs)
        check("path-shared-stroke", id_, length, limit, "css-px", evidence, upper=True, reason=(
            "Coincidence on potential curve contacts or shared dashed runs is unmeasured"
        ) if unknown and length <= limit else None)

    return {
        "version": 1, "profile": profile, "inputs": {"svg": str(svg), "geometry": str(geometry)},
        "display": {key: browser[key] for key in ("scale", "width_px", "height_px", "sampling_per_px", "browser")},
        "eligible": {"path": drawing.path, "labels": list(browser["labels"]), "arrows": [
            id_ for id_ in drawing.path if drawing.routes[id_].head != "none"
        ]},
        "nested_activations": drawing.nested_activations(),
        "checks": checks,
        "counts": {status: sum(item["status"] == status for item in checks)
                   for status in ("pass", "fail", "unmeasured")},
    }


def run(args):
    return assess(args.svg, args.geometry, read_json(args.profile))


def bind(subparsers):
    parser = subparsers.add_parser(
        "assess", help=__doc__, description=(
            "Evaluate a Rexx-authored graph or synchronous sequence profile in local Chrome or Chromium. "
            "An empty path selects all graph edges or sequence messages. Pass CHROME in the environment "
            "if the executable is outside its usual location."
        ),
    )
    parser.add_argument("profile", type=Path, help="Rexx-authored reading profile JSON")
    parser.add_argument("svg", type=Path, help="original native SVG")
    parser.add_argument("geometry", type=Path, help="matching native geometry JSON")
    parser.set_defaults(handler=run)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    bind(parser.add_subparsers(required=True))
    arguments = parser.parse_args()
    try:
        print(json.dumps(arguments.handler(arguments), indent=2))
    except (OSError, ValueError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")
