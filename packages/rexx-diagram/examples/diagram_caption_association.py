"""Find potentially ambiguous component captions at the fitted display size."""

from math import dist, hypot

from diagram_arrival_aesthetics import box_bounds
from diagram_curve_geometry import Chord, interpolate, project
from diagram_inspector import collection, span_path
from diagram_scan import line_hits_box


NEAR_NODE_GLYPH_HEIGHTS = 1 / 3
FAR_CONNECTOR_GLYPH_HEIGHTS = 2


def rectangle_gap(first, second):
    x, y, width, height = first
    xx, yy, other_width, other_height = second
    return hypot(max(0, xx - x - width, x - xx - other_width),
                 max(0, yy - y - height, y - yy - other_height))


def segment_gap(box, start, end):
    """Find exact clearance to the rectangle that bounds the sampled ink."""
    if line_hits_box(start, end, box):
        return 0.0
    x, y, width, height = box
    line = Chord(start, end, 0, 1)
    corners = [(xx, yy) for xx in (x, x + width) for yy in (y, y + height)]
    endpoint_gap = min(rectangle_gap(box, (*p, 0, 0)) for p in (start, end))
    corner_gap = min(dist(p, interpolate(start, end, project(p, line))) for p in corners)
    return min(endpoint_gap, corner_gap)


def caption_association_review(geometry, labels, scale):
    left, top, _, _ = geometry["bounds"]
    boxes = {}
    for id_, node in collection(geometry, "nodes", required=True).items():
        if node.get("shape") in {"uml-component", "uml-interface"}:
            x, y, width, height = box_bounds(node)
            boxes[id_] = ((x - left) * scale, (y - top) * scale, width * scale, height * scale)

    advice = []
    for id_, span in sorted(collection(geometry, "spans").items()):
        source, target = span["source"], span["target"]
        label = f"span:{id_}"
        ink = labels.get(label, {})
        bounds = ink.get("visible_bounds_px")
        if (source == target or source not in boxes or target not in boxes or not span["label"].strip()
                or not bounds or not ink.get("visible") or ink.get("painted_fraction") != 1
                or ink.get("clipped") or ink.get("route_contacts")):
            continue
        commands = span_path(span)
        if [row[0] for row in commands] != ["M", "L"] or commands[0][1:] == commands[1][1:]:
            continue

        start, end = (((x - left) * scale, (y - top) * scale) for _, x, y in commands)
        own_gap = segment_gap(bounds, start, end)
        other = min(((rectangle_gap(bounds, box), peer) for peer, box in boxes.items()
                     if peer not in (source, target)), default=None)
        near_limit = NEAR_NODE_GLYPH_HEIGHTS * bounds[3]
        far_limit = FAR_CONNECTOR_GLYPH_HEIGHTS * bounds[3]
        reasons = []
        if other and other[0] <= near_limit and other[0] < own_gap:
            reasons.append("near-unrelated-box")
        if own_gap > far_limit:
            reasons.append("far-from-own-segment")
        if not reasons:
            continue
        advice.append({
            "kind": "caption-association", "label": label, "relationship": id_, "reasons": reasons,
            "visible_glyph_bounds_css_px": bounds, "own_segment_css_px": [start, end],
            "own_segment_clearance_lower_bound_css_px": own_gap,
            "nearest_unrelated_node": {"id": other[1], "bounds_css_px": boxes[other[1]],
                                       "clearance_css_px": other[0]} if other else None,
            "near_node_threshold_css_px": near_limit, "far_segment_threshold_css_px": far_limit,
            "suggestion": "Check whether the caption reads with its connector at this display size.",
        })
    return advice
