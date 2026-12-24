"""Find conservative same-side attachment candidates for straight UML usage spans."""

from math import atan2, degrees, hypot

from diagram_curve_geometry import DISTANCE_MAX_ERROR, Primitive, distance_between, nearest_approach
from diagram_inspector import PORT_TOLERANCE, collection, geometry_values, matches_point, span_path
from diagram_scan import bounds_for, line_hits_box, pad, straight_runs


# Normal axis, position on that axis (low/high) and exterior direction.
SIDES = {"north": (1, 0, -1), "south": (1, 1, 1), "west": (0, 0, -1), "east": (0, 1, 1)}
INNER_RANGE_PERCENT = (30, 70)
MIN_DISPLACEMENT_PX = 6
MIN_LENGTH_SAVING_PX = 4
MIN_ANGLE_GAIN_DEG = 2
PEER_CLEARANCE_PT = 1.5 + DISTANCE_MAX_ERROR


def box_bounds(owner):
    return geometry_values([owner.get(key) for key in ("x", "y", "width", "height")], 4,
                           f"Owner {owner['id']!r} bounds")


def attached_sides(point, box):
    for side, (normal, high, _) in SIDES.items():
        tangent = 1 - normal
        border = box[normal] + high * box[normal + 2]
        if abs(point[normal] - border) <= PORT_TOLERANCE and (
                box[tangent] - PORT_TOLERANCE <= point[tangent]
                <= box[tangent] + box[tangent + 2] + PORT_TOLERANCE):
            yield side


def outward_distance(attachment, other, side):
    axis, _, direction = SIDES[side]
    return (other[axis] - attachment[axis]) * direction


def occupied_side(id_, target, side, box, routes):
    for peer_id, (peer_source, peer_target, commands) in routes.items():
        if peer_id == id_ or peer_target != target:
            continue
        # The realization shaft stops before the box. Its self-owned outline
        # segments retain the real tip, in either endpoint order.
        attachments = (commands[0][-2:], commands[-1][-2:]) if peer_source == target else (commands[-1][-2:],)
        if any(side in attached_sides(point, box) for point in attachments):
            return True
    return False


def common_source_only(start, end, peer):
    if len(peer.points) != 2:
        return False
    for attach, other in (peer.points, peer.points[::-1]):
        if not matches_point(attach, start):
            continue
        ux, uy = (b - a for a, b in zip(start, end))
        vx, vy = (b - a for a, b in zip(attach, other))
        # Two lines leaving the same attachment only share their start when
        # they run in different directions. Shallow same-direction joins stay excluded.
        return ux * vx + uy * vy <= 0 or abs(ux * vy - uy * vx) > 0.01 * hypot(ux, uy) * hypot(vx, vy)
    return False


def clear_of_peers(start, end, peers):
    candidate = Primitive(1, (start, end))
    for peer in peers:
        if not line_hits_box(start, end, pad(bounds_for(peer.points), PEER_CLEARANCE_PT)):
            continue
        if common_source_only(start, end, peer):
            continue
        try:
            _, _, nearest = nearest_approach(candidate, [peer])
        except ValueError:
            return False
        if distance_between(*nearest) <= PEER_CLEARANCE_PT:
            return False
    return True


def arrival_candidate(id_, source, target, commands, boxes, obstacles, routes, peers, scale):
    start, current = (tuple(command[-2:]) for command in commands)
    target_box = boxes[target]
    source_sides = list(attached_sides(start, boxes[source]))
    target_sides = list(attached_sides(current, target_box))
    if len(source_sides) != 1 or len(target_sides) != 1:
        return None
    side = target_sides[0]
    normal, high, _ = SIDES[side]
    tangent = 1 - normal
    size = target_box[tangent + 2]
    origin = target_box[tangent]
    fraction = (current[tangent] - origin) / size
    if abs(current[tangent] - (origin + size / 2)) > PORT_TOLERANCE or occupied_side(
            id_, target, side, target_box, routes):
        return None

    low, upper = INNER_RANGE_PERCENT
    projected = round(100 * (start[tangent] - origin) / size)
    percent = min(upper, max(low, projected))
    candidate = [0.0, 0.0]
    candidate[normal] = target_box[normal] + high * target_box[normal + 2]
    candidate[tangent] = origin + size * percent / 100
    candidate = tuple(candidate)
    normal_distance = outward_distance(candidate, start, side)
    if normal_distance <= PORT_TOLERANCE or outward_distance(start, candidate, source_sides[0]) <= PORT_TOLERANCE:
        return None
    current_length = distance_between(start, current)
    candidate_length = distance_between(start, candidate)
    savings = (current_length - candidate_length) * scale
    current_angle, candidate_angle = (degrees(atan2(abs(start[tangent] - endpoint[tangent]), normal_distance))
                                      for endpoint in (current, candidate))
    displacement = distance_between(current, candidate) * scale
    angle_gain = current_angle - candidate_angle
    if (displacement < MIN_DISPLACEMENT_PX or savings <= 0 or angle_gain <= 0
            or (savings < MIN_LENGTH_SAVING_PX and angle_gain < MIN_ANGLE_GAIN_DEG)):
        return None
    if any(line_hits_box(start, candidate, box) for owner, box in obstacles if owner not in (source, target)):
        return None
    if not clear_of_peers(start, candidate, (primitive for peer_id, parts in peers.items() if peer_id != id_
                                             for primitive in parts)):
        return None

    candidate_side = f"{side}@{percent}"
    return {"kind": "interface-arrival", "relationship": id_, "source": source, "target": target, "side": side,
            "current_fraction": fraction, "candidate_fraction": percent / 100, "candidate_side": candidate_side,
            "source_point_pt": list(start), "current_point_pt": list(current), "candidate_point_pt": list(candidate),
            "current_length_pt": current_length, "candidate_length_pt": candidate_length,
            "current_approach_angle_deg": current_angle, "candidate_approach_angle_deg": candidate_angle,
            "savings_css_px": savings, "displacement_css_px": displacement,
            "suggestion": f"Try {candidate_side} on {target} for a shorter, more direct approach.",
            "limits": "Fixed source, same target side, and a centreline check against existing boxes and paths."
                      " Rerender to inspect the caption and arrowhead."}


def arrival_review(geometry, scale):
    """Suggest independent arrival adjustments for eligible native relationships."""
    nodes = collection(geometry, "nodes", required=True)
    spans = collection(geometry, "spans")
    eligible = [id_ for id_, span in sorted(spans.items())
                if span.get("head") == "open" and span.get("line") == "dashed"
                and span.get("label", "").partition(" ")[0] == "«use»"
                and nodes.get(span.get("source"), {}).get("shape") == "uml-component"
                and nodes.get(span.get("target"), {}).get("shape") == "uml-interface"]
    if not eligible:
        return []
    boxes = {id_: box_bounds(node) for id_, node in nodes.items()}
    obstacles = list(boxes.items())
    obstacles.extend((None, box_bounds(owner)) for name in ("containers", "anchored_boxes")
                     for owner in collection(geometry, name).values())
    routes = {id_: (span["source"], span["target"], span_path(span)) for id_, span in spans.items()}
    routes.update({id_: (edge["source"], edge["target"], edge["path"])
                   for id_, edge in collection(geometry, "edges").items()})
    peers = {id_: straight_runs(commands)[1] for id_, (_, _, commands) in routes.items()}
    suggestions = []
    for id_ in eligible:
        source, target, commands = routes[id_]
        if [command[0] for command in commands] != ["M", "L"]:
            continue
        candidate = arrival_candidate(id_, source, target, commands, boxes, obstacles, routes, peers, scale)
        if candidate is not None:
            suggestions.append(candidate)
    return suggestions
