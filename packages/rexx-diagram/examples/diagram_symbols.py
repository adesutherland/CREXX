"""Recognize compound relationship symbols in native v1 drawings."""

from dataclasses import dataclass
from itertools import combinations
from math import cos, dist, hypot, radians, sin
import re

from diagram_inspector import PORT_TOLERANCE, geometry_values


# These are the ArchiMate renderer's disjoint supported triples. They also let
# profiles created before source relationship metadata recognize missing marks.
TARGETS = {
    "assignment": {
        "business-actor": {"role"}, "application-component": {"role"},
        "node": {"role"}, "role": {"process"},
    },
    "realization": {"process": {"service"}, "artifact": {"application-component"}},
    "serving": {"service": {"role", "process", "application-component"}},
    "triggering": {"process": {"process"}},
}
AUTHORED_ID = re.compile(r"[A-Za-z0-9_-]+")
LEGACY_DOT_STROKE = 1.5
DOT_STROKE = 3.08673711421261  # 9.5 * tan(18 degrees)
DOT_APOTHEM = 4.75


@dataclass(frozen=True)
class Decoration:
    relationship_kind: str
    name: str
    role: str
    suffixes: str
    shaft_member: str
    dashed: bool
    head: str


DECORATIONS = {
    "dot": Decoration("assignment", "assignment-dot", "source", "12345", "3", False, "filled"),
    "triangle": Decoration("realization", "realization-triangle", "target", "abc", "c", True, "none"),
}


def validate_relationships(value):
    if not isinstance(value, dict):
        raise ValueError("archimate_relationships must map relationship IDs to kind, source and target")
    for id_, entry in value.items():
        if (not isinstance(entry, dict) or entry.keys() != {"kind", "source", "target"}
                or not isinstance(entry["kind"], str) or entry["kind"] not in TARGETS
                or not all(isinstance(key, str) and AUTHORED_ID.fullmatch(key)
                           for key in (id_, entry["source"], entry["target"]))
                or entry["source"] == entry["target"]):
            raise ValueError(f"Invalid ArchiMate relationship {id_!r}")


@dataclass
class SymbolAudit:
    groups: dict
    member_ids: set
    intended_pairs: set

    def intended_contact(self, first, second):
        return frozenset((first, second)) in self.intended_pairs


def native_kind(nodes, source, target):
    origin = nodes.get(source, {}).get("shape")
    destination = nodes.get(target, {}).get("shape")
    return next((kind for kind, beginnings in TARGETS.items()
                 if destination in beginnings.get(origin, ())), None)


def fragment_parent(body, known, decoration):
    parent, _, suffix = body.rpartition("-")
    if parent in known and len(suffix) == 1 and suffix in decoration.suffixes:
        return parent
    # Prefer the longest known parent, including a member with no suffix.
    candidate = body
    while candidate:
        if candidate in known:
            return candidate
        candidate, _, _ = candidate.rpartition("-")
    return parent or body


def segment(route):
    if route is not None and len(route.parts) == 1 and len(route.parts[0]) == 2:
        return route.parts[0]
    return None


def close(first, second):
    return dist(first, second) <= PORT_TOLERANCE


def move(point, direction, length):
    return tuple(value + delta * length for value, delta in zip(point, direction))


def matches_offsets(span, points, nodes):
    for role, point in zip(("source", "target"), points):
        owner = nodes[span[role]]
        try:
            offset = geometry_values(span.get(f"{role}_offset"), 2, span["id"])
        except ValueError:
            return False
        if not close(point, (owner["x"] + offset[0], owner["y"] + offset[1])):
            return False
    return True


def approached_axis(point, direction, node):
    """Find the normal axis of the straight outline approached from outside."""
    x, y = point
    dx, dy = direction
    left, top = node["x"], node["y"]
    width, height = node["width"], node["height"]
    tolerance = PORT_TOLERANCE
    outline = node.get("drawing", {}).get("outline")
    if not isinstance(outline, list) or not outline:
        return None
    context = f"Node {node['id']!r} outline"
    first = geometry_values(outline[0][1:], 2, context)
    previous = first
    for op, *values in outline[1:]:
        end = first if op == "Z" else geometry_values(values[-2:], 2, context)
        if op in ("L", "Z"):
            if previous[0] == end[0] and end[0] in (0, 1):
                low, high = sorted((previous[1], end[1]))
                inward = dx if end[0] == 0 else -dx
                if (abs(x - (left + width * end[0])) <= tolerance and inward > tolerance
                        and top + height * low - tolerance <= y <= top + height * high + tolerance):
                    return 0
            if previous[1] == end[1] and end[1] in (0, 1):
                low, high = sorted((previous[0], end[0]))
                inward = dy if end[1] == 0 else -dy
                if (abs(y - (top + height * end[1])) <= tolerance and inward > tolerance
                        and left + width * low - tolerance <= x <= left + width * high + tolerance):
                    return 1
        previous = end
    return None


def dot_segments(start, forward, source_axis, stroke_width):
    if stroke_width == LEGACY_DOT_STROKE:
        # The original renderer used the largest shaft component as unit length.
        center = move(start, forward, 3)
        normal = (-forward[1], forward[0])
        radii = (1.5, 2, 2.5, 2, 1.5)
        axes = [(move(center, normal, band), forward) for band in range(-2, 3)]
    else:
        length = hypot(*forward)
        forward = tuple(component / length for component in forward)
        center = move(start, forward, 6 / abs(forward[source_axis]))
        radii = (DOT_APOTHEM,) * 5
        axes = []
        for degrees in range(-72, 73, 36):
            angle = radians(degrees)
            c, s = cos(angle), sin(angle)
            vx, vy = forward
            axes.append((center, (vx * c - vy * s, vx * s + vy * c)))
    segments = [(move(position, direction, -radius), move(position, direction, radius))
                for (position, direction), radius in zip(axes, radii)]
    return center, segments


def triangle_segments(end, forward):
    normal = (-forward[1], forward[0])
    tip = move(end, forward, 10)
    first, last = move(end, normal, 4.5), move(end, normal, -4.5)
    return tip, [(first, tip), (tip, last), (last, first)]


def audit_uml_triangles(nodes, spans, routes, notation):
    """Verify hollow triangles from the UML structural renderer."""
    suffixes = ("tip-left", "tip-base", "tip-right")
    realization = notation == "component"
    source_shape, target_shape = ("uml-component", "uml-interface") if realization else ("uml-class", "uml-class")
    relationship = "realization" if realization else "generalization"
    line = "dashed" if realization else "solid"
    # Realizations have a distinct shaft style. A class shaft could also be
    # an association, so require at least one reserved triangle fragment.
    parents = dict.fromkeys(
        id_ for id_, route in routes.items() if id_ in spans and route.dashed and route.head == "none"
        and nodes[route.source].get("shape") == source_shape
        and nodes[route.target].get("shape") == target_shape
    ) if realization else {}
    for id_ in spans:
        parent, _, suffix = id_.partition("/")
        if suffix in suffixes:
            parents.setdefault(parent)

    groups = {}
    for parent in parents:
        shaft = routes.get(parent)
        expected = [f"{parent}/{suffix}" for suffix in suffixes]
        issues = []
        groups[parent] = {"relationship": parent, "member_ids": expected, "issues": issues}
        points = segment(shaft)
        if (parent not in spans or not points or close(*points) or spans[parent].get("line") != line
                or shaft.head != "none" or shaft.source == shaft.target
                or nodes[shaft.source].get("shape") != source_shape
                or nodes[shaft.target].get("shape") != target_shape
                or not matches_offsets(spans[parent], points, nodes)):
            issues.append("Expected one dashed unmarked shaft from a component to its interface" if realization
                          else "Expected one solid unmarked shaft from a subclass to its superclass")
            continue

        start, base = points
        length = dist(start, base)
        dx, dy = ((b - a) / length for a, b in zip(start, base))
        tip = move(base, (dx, dy), 13)
        left = move(base, (dy, -dx), 6)
        right = move(base, (-dy, dx), 6)
        if approached_axis(tip, (dx, dy), nodes[shaft.target]) is None:
            target_name = "interface" if realization else "superclass"
            issues.append(f"Triangle tip does not meet the {target_name} outline")

        for id_, points in zip(expected, ((tip, left), (left, right), (right, tip))):
            stroke = routes.get(id_) if id_ in spans else None
            if stroke is None:
                issues.append(f"Missing triangle stroke: {id_}")
                continue
            actual = segment(stroke)
            if ((stroke.source, stroke.target) != (shaft.target, shaft.target)
                    or not actual or spans[id_].get("line") != "solid" or stroke.head != "none"
                    or spans[id_]["label"] != ""
                    or not matches_offsets(spans[id_], actual, nodes)
                    or not all(close(a, b) for a, b in zip(actual, points))):
                issues.append(f"{id_}: expected a solid triangle stroke attached to its {relationship}")
    return groups


def audit_symbols(nodes, spans, routes, relationships=None):
    """Resolve each expected or extra symbol against its own relationship ink."""
    parents = {name: span for name, span in spans.items()
               if name in routes and span.get("source") != span.get("target")
               and not name.startswith(("@dot-", "@triangle-"))}
    inferred = {
        name: {"kind": native_kind(nodes, span["source"], span["target"]),
               "source": span["source"], "target": span["target"]}
        for name, span in parents.items()
    }
    relationships = inferred | (relationships or {})
    known = relationships.keys()
    candidates = {
        (prefix, name): []
        for name, relationship in relationships.items()
        for prefix, decoration in DECORATIONS.items()
        if relationship["kind"] == decoration.relationship_kind
    }
    members = set()
    for id_ in spans:
        prefix, separator, body = id_.removeprefix("@").partition("-")
        if id_.startswith("@") and separator and prefix in DECORATIONS:
            parent = fragment_parent(body, known, DECORATIONS[prefix])
            candidates.setdefault((prefix, parent), []).append(id_)
            members.add(id_)

    audit = SymbolAudit({}, members, set())
    for (prefix, parent), member_ids in candidates.items():
        symbol_id = f"@{prefix}-{parent}"
        spec = DECORATIONS[prefix]
        relationship = relationships.get(parent)
        group = audit_group(symbol_id, prefix, spec, parent, relationship, member_ids, nodes, spans, routes)
        audit.groups[symbol_id] = group
        if group["valid"]:
            audit.intended_pairs.update(map(frozenset, combinations(member_ids, 2)))
            audit.intended_pairs.update(frozenset((parent, member)) for member in group["shaft_member_ids"])
    return audit


def audit_group(symbol_id, prefix, spec, parent, relationship, members, nodes, spans, routes):
    expected = [f"{symbol_id}-{suffix}" for suffix in spec.suffixes]
    missing = sorted(set(expected) - set(members))
    extra = sorted(set(members) - set(expected))
    issues = []
    if missing:
        issues.append(f"Missing symbol members: {', '.join(missing)}")
    if extra:
        issues.append(f"Unexpected symbol members: {', '.join(extra)}")
    owner = relationship[spec.role] if relationship else None
    report = {
        "kind": spec.name, "relationship": parent, "owner": owner,
        "member_ids": members, "expected_member_ids": expected, "issues": issues,
        "anchor_pt": None, "shaft_contact_pt": None, "shaft_member_ids": [], "valid": False,
    }
    if not relationship or relationship["kind"] != spec.relationship_kind:
        issues.append(f"Symbol has no matching {spec.relationship_kind} relationship")
        return report

    route = routes.get(parent)
    points = segment(route)
    if route is None or parent not in spans:
        issues.append("Relationship shaft is missing")
        return report
    source, target = relationship["source"], relationship["target"]
    if ((route.source, route.target) != (source, target)
            or native_kind(nodes, source, target) != spec.relationship_kind):
        issues.append("Relationship shaft has incompatible endpoint ownership or direction")
        return report
    if route.dashed != spec.dashed or route.head != spec.head:
        shaft = "dashed without an SVG marker" if spec.dashed else "solid with a filled target arrow"
        issues.append(f"Relationship shaft must be {shaft}")
    if not points or close(*points):
        issues.append("Relationship shaft needs one nonzero straight segment")
        return report
    if not matches_offsets(spans[parent], points, nodes):
        issues.append("Relationship shaft does not match its owner offsets")
    start, end = points
    advance = tuple(b - a for a, b in zip(start, end))
    maximum = max(map(abs, advance))
    forward = tuple(component / maximum for component in advance)
    source_axis = approached_axis(start, tuple(-value for value in forward), nodes[source])
    if source_axis is None:
        issues.append("Relationship shaft does not leave the source boundary")
    shaft_members = [f"{symbol_id}-{spec.shaft_member}"]
    if prefix == "dot":
        anchor, contact, segments = start, None, None
        widths = [spans[member].get("stroke_width", LEGACY_DOT_STROKE)
                  for member in expected if member in members]
        stroke_width = next((width for width in (LEGACY_DOT_STROKE, DOT_STROKE)
                             if widths and all(type(value) in (int, float) and value == width
                                               for value in widths)), None)
        if widths and stroke_width is None:
            issues.append("Assignment dot strokes must share the width of one supported construction")
        if stroke_width is not None and source_axis is not None:
            contact, segments = dot_segments(start, forward, source_axis, stroke_width)
            if stroke_width == DOT_STROKE:
                shaft_members = expected
            # The decagon's farthest corners project onto the forward endpoint
            # of its shaft-aligned stroke. The legacy center band is also longest.
            if dist(start, end) < dist(start, segments[2][1]) - PORT_TOLERANCE:
                issues.append("Assignment dot extends past the relationship shaft")
    else:
        anchor, segments = triangle_segments(end, forward)
        contact = end
    report.update(anchor_pt=anchor, shaft_contact_pt=contact)
    target_contact = anchor if spec.role == "target" else end
    if approached_axis(target_contact, forward, nodes[target]) is None:
        issues.append("Relationship does not meet the target boundary in its direction of travel")
    for index, member in enumerate(expected):
        if member not in members:
            continue
        record = spans[member]
        stroke = routes.get(member)
        if (record.get("source"), record.get("target")) != (owner, owner):
            issues.append(f"{member}: must be a stroke owned by {owner!r}")
            continue
        points = segment(stroke)
        if (not points or record.get("line") != "solid" or stroke.dashed
                or stroke.head != "none" or record.get("label") != ""):
            issues.append(f"{member}: must be one solid straight unmarked stroke with no caption")
        elif not matches_offsets(record, points, nodes):
            issues.append(f"{member}: stroke does not match its owner offsets")
        elif segments is not None and not all(close(actual, target)
                                              for actual, target in zip(points, segments[index])):
            issues.append(f"{member}: stroke is detached or distorted relative to the relationship shaft")
    if not issues:
        report.update(valid=True, shaft_member_ids=shaft_members)
    return report
