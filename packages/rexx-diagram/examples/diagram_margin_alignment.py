"""Suggest small alignment repairs supported by a diagram's outer box edges."""

from collections import defaultdict
from itertools import combinations
from math import isfinite

from diagram_inspector import collection
from diagram_layout_aesthetics import (GEOMETRY_TOLERANCE_PT, clear_box_move, excluded_shape,
                                       geometry_box, guide_strip, interrupted)


MIN_DRIFT_PX = 2
MAX_DRIFT_PT = 16
MAX_DRIFT_FRACTION = 0.10
MAX_GAP_BOX_EXTENTS = 5


def shared_strip(first, second, axis):
    """Return the common strip for separate row or column boxes."""
    walk = 1 - axis
    before, after = sorted((first, second), key=lambda box: (box.position(walk), box.id))
    if walk_gap(before, after, axis) < -GEOMETRY_TOLERANCE_PT:
        return None
    strip = guide_strip((first, second), axis)
    if strip[1] - strip[0] < min(first.size(axis), second.size(axis)) / 2:
        return None
    return before, after, strip


def walk_gap(before, after, axis):
    walk = 1 - axis
    return after.position(walk) - before.position(walk, 1)


def local(band, axis):
    before, after, _ = band
    return walk_gap(before, after, axis) <= MAX_GAP_BOX_EXTENTS * min(before.size(1 - axis), after.size(1 - axis))


def overlaps(first, second, axis):
    start, end = guide_strip((first, second), axis)
    return end - start > GEOMETRY_TOLERANCE_PT


def exposed_edge(box, blockers, axis, edge):
    direction = 1 if edge else -1
    return not any(other.id != box.id and overlaps(box, other, 1 - axis)
                   and direction * (other.position(axis, edge) - box.position(axis, edge))
                   > GEOMETRY_TOLERANCE_PT for other in blockers)


def clear_strip(band, blockers, axis, participants):
    before, after, strip = band
    intervening = [other for other in blockers if other.id not in participants]
    return not interrupted(before, after, intervening, axis, strip)


def exact_neighbours(peers, axis):
    neighbours = defaultdict(list)
    for box, other in combinations(peers, 2):
        anchors = {anchor for anchor in (0, 0.5, 1)
                   if abs(box.position(axis, anchor) - other.position(axis, anchor)) <= GEOMETRY_TOLERANCE_PT}
        if anchors and (band := shared_strip(box, other, axis)) is not None:
            neighbours[box.id].append((other, anchors, band))
            neighbours[other.id].append((box, anchors, band))
    return neighbours


def margin_witness(reference, neighbours, exposed_ids, blockers, axis, edge):
    nearby = [(walk_gap(band[0], band[1], axis), other.id, band) for other, anchors, band in neighbours
              if other.id in exposed_ids and (edge in anchors or 0.5 in anchors) and local(band, axis)]
    if nearby:
        _, witness, band = min(nearby)
        if clear_strip(band, blockers, axis, {reference.id, witness}):
            return witness
    return None


def edge_warnings(peers, blockers, frame, pin_axes, axis, scale):
    neighbours = exact_neighbours(peers, axis)
    for edge, anchor in enumerate((("left", "right"), ("top", "bottom"))[axis]):
        exposed = [box for box in peers if exposed_edge(box, blockers, axis, edge)]
        exposed_ids = {box.id for box in exposed}
        # An exact guide on the same axis has stronger evidence than a stepped margin.
        movable = [box for box in exposed if not pin_axes[box.id] & (1 << axis) and not neighbours[box.id]]
        if not movable:
            continue
        references = [(box, witness) for box in exposed if (witness := margin_witness(
            box, neighbours[box.id], exposed_ids, blockers, axis, edge)) is not None]
        for box in movable:
            for reference, witness in references:
                coordinate = reference.position(axis, edge)
                delta = box.position(axis, edge) - coordinate
                if abs(delta) * scale < MIN_DRIFT_PX or abs(delta) > min(
                        MAX_DRIFT_PT, MAX_DRIFT_FRACTION * min(box.size(axis), reference.size(axis))):
                    continue
                band = shared_strip(box, reference, axis)
                if band is None or not local(band, axis):
                    continue
                expected = {box.id, reference.id, witness}
                if not clear_strip(band, blockers, axis, expected) or clear_box_move(box, axis, -delta, blockers, frame) is None:
                    continue
                yield {
                    "kind": "inferred-alignment", "evidence": "outer-edge", "axis": "xy"[axis],
                    "anchor": anchor, "nodes": [box.id], "reference_nodes": [reference.id],
                    "coordinate_pt": coordinate, "supporting_nodes": [witness],
                    "deviations": [{"node": box.id, "deviation_pt": delta, "deviation_px": delta * scale}],
                    "candidate_moves_pt": [{"id": box.id, "dx": -delta if axis == 0 else 0,
                                            "dy": -delta if axis == 1 else 0}],
                    "suggestion": f"Check the stepped {anchor} edge of {box.id} against {reference.id}. "
                                  f"The same row or column continues through {witness}.",
                }


def margin_alignment_warnings(geometry, scale):
    """Find single-box outer-edge moves with independent sibling evidence."""
    if not isfinite(scale) or scale <= 0:
        raise ValueError("Outer-edge alignment requires a finite positive display scale")
    peers, blockers, proposals = defaultdict(list), defaultdict(list), defaultdict(list)
    pin_axes, parents = {}, {}
    for id_, node in sorted(collection(geometry, "nodes", required=True).items()):
        box = geometry_box(id_, node, node.get("shape", "rectangle"))
        blockers[box.parent].append(box)
        if not excluded_shape(box.shape) and box.shape != "participant":
            peers[box.parent].append(box)
        pin_axes[id_] = node.get("pin_axes", 3 if node.get("pinned") else 0)
        parents[id_] = box.parent
    frames = {id_: geometry_box(id_, frame, "frame")
              for id_, frame in sorted(collection(geometry, "containers").items())}
    for frame in frames.values():
        blockers[frame.parent].append(frame)
    for id_, mark in sorted(collection(geometry, "anchored_boxes").items()):
        box = geometry_box(id_, mark, "anchored-box")
        blockers[parents.get(mark.get("owner"), box.parent)].append(box)

    for parent, boxes in peers.items():
        if len(boxes) >= 3:
            for axis in (0, 1):
                for warning in edge_warnings(boxes, blockers[parent], frames.get(parent), pin_axes, axis, scale):
                    proposals[warning["axis"], warning["nodes"][0]].append(warning)
    # A single move can align both edges. Distinct moves are competing guesses.
    return [warnings[0] for _, warnings in sorted(proposals.items()) if
            max(warning["deviations"][0]["deviation_pt"] for warning in warnings)
            - min(warning["deviations"][0]["deviation_pt"] for warning in warnings) <= GEOMETRY_TOLERANCE_PT]
