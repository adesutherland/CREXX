"""Place projected graph views through Rexx and preserve measured drawing revisions."""

from copy import deepcopy
from contextlib import contextmanager
from dataclasses import dataclass
from decimal import Decimal
from difflib import unified_diff
from hashlib import sha256
from io import StringIO
import json
import math
import os
from pathlib import Path
import re
import stat
import subprocess
from tempfile import NamedTemporaryFile, TemporaryDirectory

from diagram_edits import (
    SOURCE_FORMAT, model_from_geometry, parse_json, read_json, record, runtime_path,
    source_records, stage_output, write_json,
)


AXES = ("x", "y")
WORLD_LIMIT = 100_000_000
PLACED_HEADER = "placed 1"
PROTECTED_AXES = {"sequence": "participant order and time", "timing": "time", "gantt": "dates and task rows"}
PAINT = {"accent": ("#dbeafe", "#1d4ed8"), "muted": ("#f1f5f9", "#64748b"),
         "warning": ("#fef3c7", "#92400e")}
MEASURED_RECORDS = {"nodes": "node", "containers": "frame", "edges": "connector", "spans": "span",
                    "anchored_boxes": "box"}
RECORD_IDS = {name: "id" for name in MEASURED_RECORDS.values()} | {"preference": "node"}
RECORD_FIELDS = {"node": ("x", "y", "width", "height", "pin_x", "pin_y", "label", "ports"),
                 "frame": ("x", "y", "width", "height", "label", "ports"),
                 "connector": ("source", "source_port", "target", "target_port", "label", "members", "path"),
                 "span": ("source", "target", "label", "path", "label_position"),
                 "box": ("owner", "x", "y", "width", "height"),
                 "preference": ("axis", "target", "weight", "achieved")}
ASSIGNMENT = re.compile(r"([a-zA-Z_][a-zA-Z_0-9-]*)=")


class PlacementError(ValueError):
    def __init__(self, code, source, identifier, message, expected, repair, related=()):
        self.diagnostics = [{**source, "code": code, "token": identifier, "message": message,
                             "expected": expected, "repair": repair, "related": list(related)}]
        super().__init__(message)


def origin(projection):
    return {"path": str(projection["source"]), "line": 1, "column": 1, "end_column": 1}


def location(item, projection, field=None):
    return (item.get("field_sources", {}).get(field) or item.get("selection_source")
            or item.get("source") or origin(projection))


def layout_error(projection, item, message, repair, *, field=None, related=(), code="D10_LAYOUT"):
    return PlacementError(code, location(item, projection, field), item.get("id", ""), message,
                          "a feasible placement for the selected view", repair, related)


def canonical(value):
    return json.dumps(value, ensure_ascii=False, sort_keys=True, separators=(",", ":"), allow_nan=False)


def digest(value):
    return sha256(canonical(value).encode("utf-8")).hexdigest()


def source_hashes(projection, view, updated_source=None):
    paths = {view, *(Path(path).resolve() for path in projection.get("sources", projection.get("dependencies", [])))}
    return {path: sha256(updated_source if path == view and updated_source is not None
                         else path.read_bytes()).hexdigest() for path in paths}


def input_revision(view, hashes):
    return digest(sorted((os.path.relpath(path, view.parent), checksum) for path, checksum in hashes.items()))


def source_revision(projection, updated_source=None):
    """Bind a revision to exact source and import bytes, including comments."""
    view = Path(projection["source"]).resolve()
    return input_revision(view, source_hashes(projection, view, updated_source))


def verified_source_revision(projection):
    current = source_revision(projection)
    if projection.get("source_revision", current) != current:
        raise PlacementError("D10_STALE_REVISION", origin(projection), projection.get("view", ""),
                             f"The view or model changed. Current source revision is {current}.",
                             current, "Read the current view and draw it again.")
    return current


def numeric(value, name, projection, item, low=-WORLD_LIMIT, high=WORLD_LIMIT):
    try:
        result = float(value) if type(value) in (int, float, str) else math.nan
    except (ValueError, OverflowError):
        result = math.nan
    if not math.isfinite(result) or not low <= result <= high:
        expected = f"a finite number in {low}..{high}"
        raise layout_error(projection, item, f"{name} for {item.get('id', 'the view')!r} needs {expected}.",
                           f"Set {name} to {expected}.", field=name)
    return result


@dataclass
class RenderPlan:
    model: dict
    settings: dict
    preferences: list
    objects: dict
    authored: list
    summaries: dict


def render_plan(projection):
    kind = projection["kind"]
    if kind == "model":
        raise layout_error(projection, {}, "A shared model has no drawing.", "Select its facts in a diagram view.")
    if kind != "graph":
        protected_notation(projection["source"], kind)

    nodes = {}
    frames = {}
    preferences = []
    constraints = []
    objects = {}
    pin_sources = {}
    settings = {"engine": "dot", "seed": 17, "style": "square", "spacing": "compact"}
    authored = projection.get("intent", [])
    declared_layout = None
    for item in authored:
        if item["keyword"] not in ("frame", "layout"):
            continue
        fields = item.get("fields", {})
        identifier = item["id"]
        if item["keyword"] == "layout":
            if declared_layout:
                raise layout_error(projection, item, "A view has one layout declaration.",
                                   "Combine settings in one declaration.", related=[location(declared_layout, projection)])
            declared_layout = item
            settings.update(fields)
            seed = numeric(settings["seed"], "seed", projection, item, 1, 2147483647)
            settings["seed"] = int(seed)
        else:
            if identifier in frames:
                raise layout_error(projection, item, f"Frame {identifier!r} is declared twice.",
                                   "Give each frame its own ID.", related=[location(objects[identifier], projection)])
            frames[identifier] = {"id": identifier, "label": fields.get("label", identifier),
                                  "padding": numeric(fields.get("padding", 16), "padding", projection, item, 0, 100000)}
            objects[identifier] = item

    def preferences_for(item, identifier):
        fields = item.get("fields", {})
        for axis in AXES:
            if axis in fields:
                preferences.append({"node": identifier, "axis": axis,
                                    "target": numeric(fields[axis], axis, projection, item),
                                    "weight": numeric(fields.get("weight", 1), "weight", projection, item, 0, math.inf)})

    for item in projection["nodes"]:
        identifier = item["id"]
        if identifier in frames:
            raise layout_error(projection, item, f"Node {identifier!r} also names a frame.",
                               "Give the frame a separate ID.", related=[location(objects[identifier], projection)])
        fields = item.get("fields", {})
        label = item.get("label", identifier)
        width = numeric(fields.get("width", max(104, 24 + 8 * len(label))), "width", projection, item, 0, 100000)
        height = numeric(fields.get("height", 44), "height", projection, item, 0, 100000)
        node = {"id": identifier, "label": label, "width": width, "height": height}
        if "frame" in fields:
            if fields["frame"] not in frames:
                raise layout_error(projection, item, f"Unknown frame {fields['frame']!r} for {identifier!r}.",
                                   "Declare that frame or correct the frame ID.", field="frame")
            node["parent"] = fields["frame"]
        style = fields.get("style", "default")
        if style in PAINT:
            fill, stroke = PAINT[style]
            node.update(shape=style, drawing={"outline": [
                ["M", 0, 0], ["L", 1, 0], ["L", 1, 1], ["L", 0, 1], ["Z"]],
                "fill": fill, "stroke": stroke})
        elif style != "default":
            raise layout_error(projection, item, f"Unknown graph node style {style!r}.",
                               "Use default, accent, muted or warning.", field="style")
        nodes[identifier] = node
        objects[identifier] = item
        preferences_for(item, identifier)

    for item in authored:
        keyword, identifier = item["keyword"], item["id"]
        fields = item.get("fields", {})
        if keyword in ("prefer", "pin"):
            if identifier not in nodes:
                raise layout_error(projection, item, f"{keyword} needs a visible node, got {identifier!r}.",
                                   "Show the node or remove this request.")
            if not fields.keys() & set(AXES):
                raise layout_error(projection, item, f"{keyword} needs x or y for {identifier!r}.",
                                   "Supply at least one coordinate.")
            if keyword == "prefer":
                preferences_for(item, identifier)
            else:
                pins = nodes[identifier].setdefault("pin", {})
                for axis in AXES:
                    if axis not in fields:
                        continue
                    value = numeric(fields[axis], axis, projection, item)
                    if axis in pins and pins[axis] != value:
                        raise layout_error(projection, item, f"Conflicting {axis} pins for {identifier!r}.",
                                           "Keep one coordinate for this axis.", field=axis,
                                           related=[location(pin_sources[identifier, axis], projection, axis)])
                    pins[axis] = value
                    pin_sources[identifier, axis] = item
        elif keyword in ("gap", "align"):
            rule = {"kind": "separation" if keyword == "gap" else "alignment", "id": identifier,
                    "axis": fields["axis"], "first": fields["from"], "second": fields["to"]}
            if keyword == "gap":
                rule["gap"] = numeric(fields["gap"], "gap", projection, item, 0)
            constraints.append(rule)
            objects[identifier] = item
        elif keyword == "port":
            owner = fields.get("node", identifier)
            name = fields.get("name", identifier)
            port_owner = nodes.get(owner) or frames.get(owner)
            if port_owner is None:
                raise layout_error(projection, item, f"Unknown port owner {owner!r}.",
                                   "Show the node or declare the frame.", field="node")
            if "percent" in fields and "fraction" in fields:
                raise layout_error(projection, item, "A port position has one unit.",
                                   "Specify fraction or percent.")
            fraction = (numeric(fields["fraction"], "fraction", projection, item, 0, 1) if "fraction" in fields
                        else numeric(fields.get("percent", 50), "percent", projection, item, 0, 100) / 100)
            ports = port_owner.setdefault("ports", {})
            if name in ports or (owner in nodes and name in ("east", "west")):
                raise layout_error(projection, item, f"Duplicate port {name!r} on {owner!r}.",
                                   "Choose a distinct port name.")
            ports[name] = {"side": fields["side"], "fraction": fraction}

    edges = []
    summaries = {}
    for item in projection["relationships"]:
        identifier = item["id"]
        fields = item.get("fields", {})
        edge = {"id": identifier, "source": item["from"], "target": item["to"],
                "source_port": fields.get("from-port", "east"), "target_port": fields.get("to-port", "west")}
        if item.get("label"):
            edge["label"] = item["label"]
        if fields.get("style", "default") != "default":
            edge["style"] = fields["style"]
        if "clearance" in fields:
            edge["clearance"] = numeric(fields["clearance"], "clearance", projection, item, 8, 512)
        if item.get("members"):
            summaries[identifier] = item["members"]
        if item.get("direction") in ("undirected", "symmetric") or item.get("symmetric") is True:
            edge["head"] = "none"
        edges.append(edge)
        objects[identifier] = item

    model = {"format": SOURCE_FORMAT, "nodes": list(nodes.values()), "edges": edges,
             "containers": list(frames.values()), "constraints": constraints, "seed": settings["seed"],
             "connector_style": settings["style"], "connector_spacing": settings["spacing"]}
    return RenderPlan(model, settings, preferences, objects, authored, summaries)


def solve(plan, projection, mode, destination, scratch, rxvm, replay_image, positions=None):
    model = deepcopy(plan.model)
    if positions is not None:
        for node in model["nodes"]:
            node.update({axis: positions[node["id"]][axis] for axis in AXES})
    try:
        records = list(source_records(model))
    except ValueError as error:
        raise layout_error(projection, {}, str(error), "Check the selected nodes and layout settings.") from error
    records[0] = f"RXDIAGRAM2 {mode} {plan.settings['seed']} {plan.settings['engine']}"
    if mode == "reflow":
        records.extend(record("prefer-axis", *(goal[key] for key in ("node", "axis", "target", "weight")))
                       for goal in plan.preferences)
    path = scratch / "placement.records"
    path.write_text("\n".join(records) + "\n", encoding="ascii")
    vm = runtime_path(rxvm, "DIAGRAM_RXVM")
    image = runtime_path(replay_image, "DIAGRAM_REPLAY_IMAGE")
    try:
        result = subprocess.run([vm, image, "-a", path, destination / "diagram"], capture_output=True,
                                encoding="utf-8", errors="replace", timeout=30)
    except (OSError, subprocess.TimeoutExpired) as error:
        raise ValueError(f"Rexx placement could not run: {error}") from error
    lines = result.stdout.splitlines()
    for index, line in enumerate(lines):
        if line.startswith("RXDIAGRAM_LAYOUT_ERROR ") and index + 2 < len(lines):
            _, _record, status, operation = line.split(maxsplit=3)
            identifier, message = lines[index + 1:index + 3]
            item = plan.objects.get(identifier, {"id": identifier})
            if ("clearance" in item.get("fields", {})
                    and (operation == "set_edge_clearance" or message.startswith("cannot meet requested clearance "))):
                raise layout_error(projection, item, f"{message} ({operation})",
                                   "Lower clearance or move the blocking box.", field="clearance")
            related = [item for item in plan.authored if item["id"] == identifier
                       or f"'{item['id']}'" in message or message.endswith("node " + item["id"])]
            item = related[0] if related else item
            raise layout_error(projection, item, f"{message} ({operation})",
                               "Review the named placement requests and connector ports.",
                               related=[location(other, projection) for other in related[1:]],
                               code="D10_LAYOUT_UNSUPPORTED" if status == "-6" else "D10_LAYOUT")
    if result.returncode or "RXDIAGRAM_REPLAY_OK" not in lines:
        raise ValueError(f"Rexx placement failed ({result.returncode}): {(result.stdout + result.stderr).strip()}")
    return read_json(destination / "diagram.json")


def validate(projection, *, rxvm=None, replay_image=None):
    """Check layout through the same renderer used by draw, without publishing output."""
    if projection["kind"] == "model":
        return
    plan = render_plan(projection)
    with TemporaryDirectory(prefix="crexx-diagram-check-") as directory:
        scratch = Path(directory)
        solve(plan, projection, "reflow", scratch, scratch, rxvm, replay_image)


def protected_notation(source, kind):
    meaning = PROTECTED_AXES.get(kind, "the notation's layout")
    raise layout_error({"source": source, "kind": kind}, {},
                       f"Placement edits cannot change {meaning} in {kind}.",
                       "Edit the notation's semantic fields.", code="D10_PROTECTED_AXIS")


def view_identity(projection):
    return {"view": projection["view"], "models": projection.get("models", []), "kind": projection["kind"]}


def drawing_revision(identity, settings, preferences, geometry):
    return digest([{name: value for name, value in identity.items() if name != "revision"},
                   settings, preferences, geometry])


def write_placed(path, identity, settings, preferences, geometry):
    records = [("identity", identity), ("settings", settings),
               ("drawing", {key: value for key, value in geometry.items() if key not in MEASURED_RECORDS})]
    records.extend(("preference", value) for value in preferences)
    for key, name in MEASURED_RECORDS.items():
        if key in geometry:
            records.extend((name, value) for value in geometry[key])
    path.write_text(PLACED_HEADER + "\n" + "".join(placed_line(name, value) + "\n" for name, value in records),
                    encoding="utf-8")


def placed_line(name, value):
    fields = dict(value)
    parts = [name]
    if name in RECORD_IDS:
        parts.append(canonical(fields.pop(RECORD_IDS[name])))
    if name == "node":
        pins = fields.pop("pin")
        mask = 3 if fields.pop("pinned") else fields.pop("pin_axes", 0)
        for index, axis in enumerate(AXES):
            if mask & (1 << index):
                fields["pin_" + axis] = pins[index]
    explicit_order = RECORD_FIELDS.get(name, ())
    keys = [field for field in explicit_order if field in fields]
    keys.extend(sorted(fields.keys() - set(explicit_order)))
    parts.extend(f"{key}={canonical(fields[key])}" for key in keys)
    return " ".join(parts)


def parse_placed_line(name, body):
    decoder = json.JSONDecoder()
    data = {}

    def consume_json():
        nonlocal body
        _value, end = decoder.raw_decode(body)
        value = parse_json(body[:end].encode("utf-8"))
        if end < len(body) and not body[end].isspace():
            raise ValueError("expected a space after the value")
        body = body[end:].lstrip()
        return value

    body = body.lstrip()
    if name in RECORD_IDS:
        identifier = consume_json()
        if not isinstance(identifier, str) or not identifier:
            raise ValueError("expected a quoted ID")
        data[RECORD_IDS[name]] = identifier
    while body:
        assignment = ASSIGNMENT.match(body)
        if assignment is None:
            raise ValueError("expected a named field")
        key = assignment[1]
        if key in data:
            raise ValueError(f"duplicate field {key!r}")
        body = body[assignment.end():]
        data[key] = consume_json()
    if name == "node":
        if data.keys() & {"pinned", "pin", "pin_axes"}:
            raise ValueError("use pin_x or pin_y for authored anchors")
        mask = sum(1 << index for index, axis in enumerate(AXES) if "pin_" + axis in data)
        data["pinned"] = mask == 3
        data["pin"] = [data.pop("pin_" + axis, 0) for axis in AXES]
        if mask in (1, 2):
            data["pin_axes"] = mask
    return data


def read_placed(path):
    """Parse a placed drawing and verify the identity of the measured data."""
    path = Path(path)
    lines = path.read_text(encoding="utf-8").split("\n")
    one = {}
    many = {name: [] for name in RECORD_IDS}
    if not lines or lines[0] != PLACED_HEADER:
        raise ValueError(f"{path}:1: expected {PLACED_HEADER!r}")
    for index, line in enumerate(lines[1:], 2):
        if not line.strip() or line.lstrip().startswith("//"):
            continue
        name, *rest = line.split(maxsplit=1)
        body = rest[0] if rest else ""
        try:
            data = parse_placed_line(name, body)
            if name in many:
                many[name].append(data)
            elif name in ("identity", "settings", "drawing") and name not in one:
                one[name] = data
            else:
                raise ValueError(f"unknown or duplicate record {name!r}")
        except (UnicodeError, ValueError) as error:
            raise ValueError(f"{path}:{index}: {error}") from error
    if one.keys() != {"identity", "settings", "drawing"}:
        raise ValueError(f"{path}: expected one identity, settings and drawing record")
    identity, settings, geometry = (one[name] for name in ("identity", "settings", "drawing"))
    for key, name in MEASURED_RECORDS.items():
        if key in geometry:
            raise ValueError(f"{path}: use {name} records for {key}")
        if key in ("nodes", "edges") or many[name]:
            geometry[key] = many[name]
    if (geometry.get("version"), geometry.get("units"), geometry.get("orientation")) != (1, "pt", "x-right-y-down"):
        raise ValueError(f"{path}: expected world-point drawing geometry")
    preferences = many["preference"]
    if identity.get("revision") != drawing_revision(identity, settings, preferences, geometry):
        raise ValueError(f"{path}: measured drawing does not match its recorded revision")
    return identity, settings, preferences, geometry


def indexed_nodes(geometry):
    return {node["id"]: node for node in geometry["nodes"]}


def artifacts(output, identity):
    return {"svg": str(Path(output) / "diagram.svg"), "geometry": str(Path(output) / "diagram.json"),
            "placed": str(Path(output) / "diagram.placed"), "revision": identity["revision"],
            "source_revision": identity["source_revision"]}


def publish_metadata(destination, identity, settings, preferences, geometry):
    # Use identical key order for fresh rendering and placed replay.
    write_json(destination / "diagram.json", json.loads(canonical(geometry)))
    write_placed(destination / "diagram.placed", identity, settings, preferences, geometry)


def export_notation(source, kind, dependencies, geometry, output):
    """Export a resolved notation scene without assigning editable graph hints."""
    source, output = Path(source), Path(output)
    if not isinstance(geometry, dict):
        geometry = read_json(geometry)
    projection = {"source": source, "view": source.stem, "kind": kind, "sources": dependencies}
    identity = {**view_identity(projection), "source_revision": source_revision(projection)}
    settings = {"engine": geometry["layout"]["algorithm"], "seed": geometry["layout"]["seed"], "mode": "notation",
                "style": geometry["connector_style"], "spacing": geometry["connector_spacing"],
                "units": geometry["units"], "frame": geometry["orientation"], "precision": "binary64"}
    identity["revision"] = drawing_revision(identity, settings, [], geometry)
    publish_metadata(output, identity, settings, [], geometry)
    return artifacts(output, identity)


def draw(projection, output, *, mode="reflow", placed=None, rxvm=None, replay_image=None):
    """Reflow fresh coordinates or reroute a prior drawing's world positions."""
    revision = verified_source_revision(projection)
    plan = render_plan(projection)
    identity = {**view_identity(projection), "source_revision": revision}
    positions = None
    if mode == "reroute":
        if placed is None:
            raise ValueError("Reroute needs a placed drawing to supply measured positions.")
        previous, _settings, _preferences, geometry = read_placed(placed)
        if any(previous.get(key) != value for key, value in view_identity(projection).items()):
            raise ValueError("Reroute needs a placed drawing of the same view and model identities.")
        positions = indexed_nodes(geometry)
        if positions.keys() != {node["id"] for node in plan.model["nodes"]}:
            raise ValueError("Visible node IDs changed. Reflow the current view.")
    elif mode != "reflow":
        raise ValueError("Use reflow or reroute placement.")
    settings = {**plan.settings, "mode": mode, "units": "pt", "frame": "x-right-y-down", "precision": "binary64"}
    with stage_output(output) as (destination, scratch):
        geometry = solve(plan, projection, mode, destination, scratch, rxvm, replay_image, positions)
        for edge in geometry["edges"]:
            if edge["id"] in plan.summaries:
                edge["members"] = plan.summaries[edge["id"]]
        measured = indexed_nodes(geometry)
        preferences = [{**goal, "achieved": measured[goal["node"]][goal["axis"]]} for goal in plan.preferences]
        identity["revision"] = drawing_revision(identity, settings, preferences, geometry)
        publish_metadata(destination, identity, settings, preferences, geometry)
        if source_revision(projection) != revision:
            raise ValueError("The view or model changed during placement. Draw the current revision.")
    return artifacts(output, identity)


def replay(placed, output, *, rxvm=None, replay_image=None):
    """Replay fixed measured geometry, validating the regenerated connector paths and ports."""
    identity, settings, preferences, geometry = read_placed(placed)
    try:
        model = model_from_geometry(geometry)
        positions = indexed_nodes(geometry)
    except (AttributeError, IndexError, KeyError, TypeError, ZeroDivisionError) as error:
        raise ValueError(f"{placed}: invalid node, port or connector geometry") from error
    plan = RenderPlan(model, settings, [], {}, [], {})
    with stage_output(output) as (destination, scratch):
        regenerated = solve(plan, {"source": placed}, "replay", destination, scratch, rxvm, replay_image, positions)
        # Older placed drawings carry only the default SVG paint.
        if "edge_palette" not in geometry:
            regenerated.pop("edge_palette", None)
            for edge in regenerated["edges"]:
                edge.pop("style", None)
                edge.pop("stroke", None)
        if "edge_label_size" not in geometry:
            regenerated.pop("edge_label_size", None)
            for edge in regenerated["edges"]:
                edge.pop("stroke_width", None)
        for key in (*MEASURED_RECORDS, "bounds", "constraints", "routing_groups", "theme", "edge_palette", "connector_style",
                    "connector_spacing", "edge_label_size"):
            expected = geometry.get(key)
            if key == "edges":
                expected = [{name: value for name, value in edge.items() if name != "members"} for edge in expected]
            if expected != regenerated.get(key):
                raise ValueError(f"{placed}: replay produced different {key} at the recorded precision")
        publish_metadata(destination, identity, settings, preferences, geometry)
    return artifacts(output, identity)


def source_with_positions(data, source, declaration, coordinates, keyword, identifier):
    # Source decimal fields do not accept scientific notation.
    values = {axis: format(Decimal(str(value)).normalize(), "f") for axis, value in coordinates.items()}
    return source_with_fields(data, source, declaration, values, keyword, identifier)


def source_with_fields(data, source, declaration, values, keyword, identifier):
    """Replace serialized field values at Level L source spans, preserving surrounding text."""
    content = data.decode("utf-8")
    lines = content.split("\n")
    ending = "\r\n" if "\r\n" in content else "\n"
    span = None if declaration is None else (declaration.get("selection_source") or declaration.get("source"))
    if span is None or Path(span["path"]).resolve() != source:
        assignments = " ".join(f"{axis}={value}" for axis, value in values.items())
        joiner = ending if content and not content.endswith("\n") else ""
        return (content + joiner + f"{keyword} {identifier} {assignments}" + ending).encode("utf-8")

    row = span["line"] - 1
    spans = {name: field for name, field in declaration.get("field_sources", {}).items()
             if field["line"] == span["line"] and Path(field["path"]).resolve() == source}
    changes = []
    additions = []
    for axis, value in values.items():
        if axis in spans:
            field = spans[axis]
            changes.append((field["column"] - 1, field["end_column"] - 1, value))
        else:
            additions.append(f" {axis}={value}")
    if additions:
        point = max(item["end_column"] - 1 for item in [span, *spans.values()])
        changes.append((point, point, "".join(additions)))
    for start, end, value in sorted(changes, reverse=True):
        if not 0 <= start <= end <= len(lines[row]):
            raise ValueError(f"{source}: invalid edit span on line {row + 1}")
        lines[row] = lines[row][:start] + value + lines[row][end:]
    return "\n".join(lines).encode("utf-8")


@contextmanager
def source_edit_lock(source):
    # Lock the directory inode, which survives replacement of the source file.
    # Sibling edits serialize only while their revisions are checked and installed.
    import fcntl

    descriptor = os.open(source.parent, os.O_RDONLY)
    try:
        fcntl.flock(descriptor, fcntl.LOCK_EX)
        yield
    finally:
        os.close(descriptor)


def edit_basis(projection, placed, identifier, revision=None):
    source = Path(projection["source"]).resolve()
    original = source.read_bytes()
    current = verified_source_revision(projection)
    ident, _settings, _preferences, geometry = read_placed(placed)
    if ident.get("source_revision") != current or any(ident.get(key) != value for key, value in view_identity(projection).items()):
        raise PlacementError("D10_STALE_REVISION", origin(projection), identifier,
                             f"The edit needs a drawing of current source revision {current}.",
                             current, "Draw the current view and retry with its placed file.")
    if revision is not None and revision != ident["revision"]:
        expected = ident["revision"]
        raise PlacementError("D10_STALE_REVISION", origin(projection), identifier,
                             f"The edit needs drawing revision {expected}.", expected,
                             "Use the revision of the supplied placed drawing.")
    return source, original, current, geometry


def install_edit(projection, source, original, current, contents, validate_candidate, *,
                 identifier, candidate=None, rxvm=None, replay_image=None):
    """Validate a sibling staging file and publish it only while its inputs are current."""
    temporary = NamedTemporaryFile(dir=source.parent, prefix=".diagram-edit-", suffix=source.suffix, delete=False)
    path = Path(temporary.name)
    display = candidate or source
    try:
        with temporary:
            temporary.write(contents)
        try:
            updated = validate_candidate(path)
            if candidate is not None:
                # An explicit view ID cannot start with a dot. A view named
                # after the staging file therefore uses the filename default.
                view = updated["view"]
                if view == path.stem:
                    view = source.name.rpartition(".")[0] or source.name
                if view != projection["view"]:
                    raise PlacementError("D10_VIEW_EDIT_IDENTITY", origin(updated), view,
                                         f"The candidate must keep view ID {projection['view']!r}.",
                                         projection["view"], "Keep the target view's existing ID.")
            candidate_revision = verified_source_revision(updated)
            revised_plan = render_plan(updated)
            with TemporaryDirectory(prefix="crexx-diagram-edit-") as directory:
                scratch = Path(directory)
                after = solve(revised_plan, updated, "reflow", scratch, scratch, rxvm, replay_image)
        except ValueError as error:
            for entry in getattr(error, "diagnostics", []):
                for span in (entry, *entry.get("related", ())):
                    if isinstance(span, dict) and span.get("path") == str(path):
                        span["path"] = str(display)
                for key in ("message", "repair"):
                    if key in entry:
                        entry[key] = entry[key].replace(str(path), str(display))
            if str(path) in str(error):
                error.args = (str(error).replace(str(path), str(display)),)
            raise
        with source_edit_lock(source):
            staged = Path(updated["source"]).resolve()
            hashes = source_hashes(updated, staged)
            if (source.read_bytes() != original or source_revision(projection) != current
                    or path.read_bytes() != contents or input_revision(staged, hashes) != candidate_revision):
                raise PlacementError("D10_STALE_REVISION", origin(projection), identifier,
                                     "A source file changed while validating the edit.", current,
                                     "Draw the current view before applying another edit.")
            hashes.pop(staged)
            hashes[source] = sha256(contents).hexdigest()
            next_revision = input_revision(source, hashes)
            if contents != original:
                path.chmod(stat.S_IMODE(source.stat().st_mode))
                os.replace(path, source)
    finally:
        path.unlink(missing_ok=True)
    return after, next_revision


def replace_view(projection, placed, candidate, *, validate_candidate):
    """Accept a complete authored replacement for this drawing's view."""
    identifier = projection["view"]
    source, original, current, _geometry = edit_basis(projection, placed, identifier)
    candidate = Path(candidate).resolve()
    contents = candidate.read_bytes()
    # Split only at physical LF boundaries, keeping CRLF and UTF-8 characters.
    before_lines = StringIO(original.decode("utf-8")).readlines()
    try:
        after_lines = StringIO(contents.decode("utf-8")).readlines()
    except UnicodeDecodeError as error:
        prefix = contents[:error.start].decode("utf-8")
        column = len(prefix.rsplit("\n", 1)[-1]) + 1
        span = {"path": str(candidate), "line": prefix.count("\n") + 1, "column": column, "end_column": column}
        raise PlacementError("SOURCE_READ", span, "", f"Invalid UTF-8 at byte {error.start + 1}.",
                             "UTF-8 source", "Save the candidate as UTF-8 and retry.") from error
    diff = "".join(line if line.endswith("\n") else line + "\n\\ No newline at end of file\n"
                   for line in unified_diff(before_lines, after_lines,
                                            fromfile=f"a/{source.name}", tofile=f"b/{source.name}"))
    _geometry, next_revision = install_edit(projection, source, original, current, contents, validate_candidate,
                                            identifier=identifier, candidate=candidate)
    return {"source": str(source), "view": identifier, "source_revision": next_revision,
            "revision": next_revision, "changed": contents != original, "diff": diff}


def edit(projection, placed, *, op, id, revision=None, axes=AXES, dx=None, dy=None, pin=False,
         validate_candidate=None, rxvm=None, replay_image=None):
    """Apply a drawing-relative edit to one view, preserving other source text."""
    source, original, current, geometry = edit_basis(projection, placed, id, revision)
    plan = render_plan(projection)
    measured = indexed_nodes(geometry)
    item = plan.objects.get(id, {"id": id})
    if id not in measured or id not in {node["id"] for node in plan.model["nodes"]}:
        raise layout_error(projection, item, f"{id!r} is not a measured node in this view.",
                           "Choose a visible node ID from the placed file.")
    if op == "nudge":
        deltas = {axis: value for axis, value in zip(AXES, (dx, dy)) if value is not None}
        if not deltas:
            raise ValueError("Nudge requires dx or dy.")
        coordinates = {axis: numeric(measured[id][axis] + numeric(delta, "d" + axis, projection, item),
                                     axis, projection, item) for axis, delta in deltas.items()}
    elif op == "adopt":
        if not axes or not set(axes) <= set(AXES):
            raise ValueError("Choose x, y or both measured axes.")
        coordinates = {axis: measured[id][axis] for axis in axes}
    else:
        raise ValueError("Use nudge or adopt.")

    node = next(node for node in projection["nodes"] if node["id"] == id)
    authored_pin = next((intent for intent in projection.get("intent", [])
                         if intent["keyword"] == "pin" and intent["id"] == id), None)
    if pin:
        declaration, keyword = authored_pin, "pin"
    else:
        if authored_pin and coordinates.keys() & authored_pin.get("fields", {}).keys():
            raise layout_error(projection, authored_pin, f"The edit would change a pinned axis on {id!r}.",
                               "Select a free axis or use --pin to update the anchor.")
        declaration, keyword = node, "show"
    contents = source_with_positions(original, source, declaration, coordinates, keyword, id)
    changed = contents != original
    if validate_candidate is None:
        from diagram_shared import projection as validate_candidate
    after, next_revision = install_edit(projection, source, original, current, contents, validate_candidate,
                                        identifier=id, rxvm=rxvm, replay_image=replay_image)
    achieved = indexed_nodes(after)[id]
    return {"source": str(source), "source_revision": next_revision, "revision": next_revision,
            "edited": changed, "id": id, "position": coordinates,
            "achieved": {axis: achieved[axis] for axis in coordinates}, "pin": pin}
