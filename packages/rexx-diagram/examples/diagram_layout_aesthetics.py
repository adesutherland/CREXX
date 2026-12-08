"""Describe spatial patterns in native diagram geometry at a fitted display size."""

from collections import defaultdict
from dataclasses import dataclass, replace
from math import isfinite
from statistics import median

from diagram_edits import array, fields, text
from diagram_inspector import collection, enclosing_frames, geometry_values, indexed


GEOMETRY_TOLERANCE_PT = 0.002
NEAR_GUIDE_LIMIT_PT = 24
NEAR_GUIDE_BOX_FRACTION = 0.15
SIZE_OUTLIER_FRACTION = 0.15
SIZE_OUTLIER_MAD_MULTIPLIER = 2.5
GAP_RANGE_FRACTION = 0.20
MIN_ADVISORY_DIFFERENCE_PT = 2
GUIDES = ((0, "centre", 0.5), (0, "left", 0), (0, "right", 1),
          (1, "middle", 0.5), (1, "top", 0), (1, "bottom", 1))
GUIDE_ANCHORS = {anchor: (axis, fraction) for axis, anchor, fraction in GUIDES}
MARKERS = {"initial", "final", "decision", "merge", "fork", "join"}


@dataclass(frozen=True)
class Box:
    id: str
    parent: str | None
    shape: str
    bounds: tuple

    def position(self, axis, fraction=0):
        return self.bounds[axis] + fraction * self.bounds[axis + 2]

    def size(self, axis):
        return self.bounds[axis + 2]


def clear_box_move(box, axis, offset, obstacles, frame):
    """Return the translated box if it stays in its frame and its whole move clears siblings."""
    bounds = list(box.bounds)
    bounds[axis] += offset
    moved = replace(box, bounds=tuple(bounds))
    if frame and any(moved.position(i) < frame.position(i) - GEOMETRY_TOLERANCE_PT or
                     moved.position(i, 1) > frame.position(i, 1) + GEOMETRY_TOLERANCE_PT for i in (0, 1)):
        return None
    bounds[axis] = min(bounds[axis], box.position(axis))
    bounds[axis + 2] += abs(offset)
    swept = replace(box, bounds=tuple(bounds))
    for other in obstacles:
        if other.id != box.id and all(min(swept.position(i, 1), other.position(i, 1)) -
                                      max(swept.position(i), other.position(i)) > GEOMETRY_TOLERANCE_PT for i in (0, 1)):
            return None
    return moved


def geometry_box(id_, owner, shape):
    bounds = geometry_values([owner.get(key) for key in ("x", "y", "width", "height")],
                             4, f"Owner {id_!r} bounds")
    parent = owner.get("parent")
    if min(bounds[2:]) <= 0 or not isinstance(shape, str) or not shape or (
            parent is not None and not isinstance(parent, str)):
        raise ValueError(f"Owner {id_!r} requires positive size, a shape and an optional parent ID")
    return Box(id_, parent, shape, bounds)


def excluded_shape(shape):
    if shape in MARKERS:
        return "Notation marker"
    if shape == "archimate-view" or shape.startswith(("timing-", "gantt-", "strategy-")):
        return "Notation scaffold or a shape positioned by data"
    return None


@dataclass(frozen=True)
class DeclaredGuide:
    id: str
    anchor: str
    reference: Box
    members: tuple[Box, ...]


def resolve_polish_guides(geometry, specification):
    """Resolve explicit guide participants before taking display measurements."""
    records = array(fields(specification, ("guides",), name="Polish guide file")["guides"], "Guides")
    if not records:
        raise ValueError("Polish guide file requires at least one guide")
    nodes = collection(geometry, "nodes", required=True)
    frames = collection(geometry, "containers")
    owners = {id_: ("node", node) for id_, node in nodes.items()}
    eligible = {}

    def find_box(id_, guide):
        if id_ not in eligible:
            if id_ not in nodes:
                raise ValueError(f"{guide}: {id_!r} must name a node box")
            node = nodes[id_]
            box = geometry_box(id_, node, node.get("shape", "rectangle"))
            if not box.shape.strip():
                raise ValueError(f"{guide}: {id_!r} requires a shape")
            if reason := excluded_shape(box.shape):
                raise ValueError(f"{guide}: {id_!r} is excluded from box alignment ({reason})")
            enclosing_frames(id_, owners, frames)
            if not all(isfinite(box.position(axis, 1)) for axis in (0, 1)):
                raise ValueError(f"{guide}: {id_!r} requires finite box edges")
            eligible[id_] = box
        return eligible[id_]

    records = [fields(record, ("id", "anchor", "reference", "members"), name="Polish guide")
               for record in records]
    resolved = []
    for id_, record in indexed(((text(r["id"], "Guide ID"), r) for r in records), "Polish guides").items():
        guide = f"Guide {id_!r}"
        anchor = text(record["anchor"], f"{guide} anchor")
        if anchor not in GUIDE_ANCHORS:
            raise ValueError(f"{guide} anchor must be one of {', '.join(GUIDE_ANCHORS)}")
        reference = text(record["reference"], f"{guide} reference")
        members = [text(item, f"{guide} member ID") for item in array(record["members"], f"{guide} members")]
        if not members or len(set(members)) != len(members) or reference in members:
            raise ValueError(f"{guide} requires distinct members and a separate reference")
        box = find_box(reference, guide)
        peers = tuple(find_box(member, guide) for member in members)
        if any(peer.parent != box.parent for peer in peers):
            raise ValueError(f"{guide} members must share the reference box's parent")
        resolved.append(DeclaredGuide(id_, anchor, box, peers))
    return resolved


def polish_guide_review(guides, scale, *, position_constraint=None):
    """Measure explicit box guides against a fixed reference at the fitted scale."""
    if not isfinite(scale) or scale <= 0:
        raise ValueError("Polish guides require a finite positive display scale")
    results = []
    tolerance = GEOMETRY_TOLERANCE_PT
    for guide in guides:
        axis, fraction = GUIDE_ANCHORS[guide.anchor]
        coordinate = guide.reference.position(axis, fraction)
        members, moves = [], []
        for peer in guide.members:
            value = peer.position(axis, fraction)
            deviation = value - coordinate
            display_deviation = deviation * scale
            if not isfinite(display_deviation):
                raise ValueError(f"Guide {guide.id!r}: {peer.id!r} requires a finite anchor deviation")
            members.append({"id": peer.id, "coordinate_pt": value,
                            "deviation_pt": deviation, "deviation_px": display_deviation})
            if abs(deviation) > tolerance and not position_constraint:
                moves.append({"id": peer.id, "dx": -deviation if axis == 0 else 0,
                              "dy": -deviation if axis == 1 else 0})
        maximum = max(abs(member["deviation_pt"]) for member in members)
        results.append({
            "id": guide.id, "anchor": guide.anchor, "reference": guide.reference.id,
            "parent": guide.reference.parent, "axis": "xy"[axis], "coordinate_pt": coordinate,
            "members": members, "maximum_deviation_pt": maximum, "maximum_deviation_px": maximum * scale,
            "status": "misaligned" if maximum > tolerance else "aligned", "candidate_moves_pt": moves,
        })
    return {
        "scope": "Advisory native sibling box bounds in world points (x right, y down) and fitted CSS pixels. "
                 "Deviation is the member anchor minus the reference anchor. " +
                 (f"Measurement only. {position_constraint}" if position_constraint else "Candidate moves use world points."),
        "tolerance_pt": tolerance, "tolerance_px": tolerance * scale, "guides": results,
    }


def bounded_clusters(positions, span):
    """Group ordered positions by their full spread, with no chaining."""
    cluster = []
    for item in positions:
        if cluster and item[0] - cluster[0][0] > span:
            yield cluster
            cluster = []
        cluster.append(item)
    if cluster:
        yield cluster


def guide_strip(boxes, axis):
    return max(box.position(axis) for box in boxes), min(box.position(axis, 1) for box in boxes)


def guide_observation(cluster, axis, anchor, status, scale):
    boxes = [box for _, box in cluster]
    start, end = guide_strip(boxes, axis)
    walk = 1 - axis
    ordered = sorted(boxes, key=lambda box: (box.position(walk), box.id))
    if end - start < min(box.size(axis) for box in boxes) / 2 or any(
            previous.position(walk, 1) > current.position(walk) + GEOMETRY_TOLERANCE_PT
            for previous, current in zip(ordered, ordered[1:])):
        return None

    exact = sorted(bounded_clusters(cluster, GEOMETRY_TOLERANCE_PT), key=len, reverse=True)
    supported = len(exact[0]) >= 2 and (len(exact) == 1 or len(exact[0]) > len(exact[1]))
    coordinate = median(value for value, _ in (exact[0] if supported else cluster))
    spread = cluster[-1][0] - cluster[0][0]
    witnesses = [{"node": box.id, "coordinate_pt": value, "deviation_pt": value - coordinate,
                  "deviation_px": (value - coordinate) * scale}
                 for value, box in sorted(cluster, key=lambda item: item[1].id)]
    return {"parent": boxes[0].parent, "axis": "xy"[axis], "anchor": anchor, "status": status,
            "coordinate_pt": coordinate, "spread_pt": spread, "spread_px": spread * scale,
            "nodes": [box.id for box in ordered], "witnesses": witnesses,
            "reference_nodes": sorted(box.id for _, box in exact[0]) if supported else []}


def alignment_guides(boxes, scale):
    for axis, anchor, fraction in GUIDES:
        positions = sorted(((box.position(axis, fraction), box) for box in boxes),
                           key=lambda item: (item[0], item[1].id))
        near_span = min(NEAR_GUIDE_LIMIT_PT,
                        NEAR_GUIDE_BOX_FRACTION * median(box.size(axis) for box in boxes))
        for span, status in ((GEOMETRY_TOLERANCE_PT, "aligned"), (near_span, "near")):
            for cluster in bounded_clusters(positions, span):
                spread = cluster[-1][0] - cluster[0][0]
                if len(cluster) < 2 or (status == "near" and (
                        len(cluster) < 3 or spread <= GEOMETRY_TOLERANCE_PT)):
                    continue
                guide = guide_observation(cluster, axis, anchor, status, scale)
                if guide is not None:
                    yield guide


def spread_stats(values):
    low, high = min(values), max(values)
    middle = median(values)
    return {"min_pt": low, "max_pt": high, "median_pt": middle,
            "range_fraction_of_median": (high - low) / middle if middle else None}


def size_group(boxes):
    group = {"parent": boxes[0].parent, "shape": boxes[0].shape, "nodes": [box.id for box in boxes],
             "aspect_ratios": {box.id: box.size(0) / box.size(1) for box in boxes}}
    if len(boxes) < 2:
        return {**group, "status": "unmeasured", "reason": "A size comparison needs two peers of the same shape"}
    for axis, dimension in enumerate(("width", "height")):
        values = [box.size(axis) for box in boxes]
        stats = spread_stats(values)
        middle = stats["median_pt"]
        stats["values_pt"] = dict(zip(group["nodes"], values))
        if len(boxes) < 3:
            stats["outlier_reason"] = "Outlier inference needs at least three peers"
            stats["outliers"] = []
        else:
            deviations = [value - middle for value in values]
            limit = max(MIN_ADVISORY_DIFFERENCE_PT, SIZE_OUTLIER_FRACTION * middle,
                        SIZE_OUTLIER_MAD_MULTIPLIER * median(map(abs, deviations)))
            stats["outlier_threshold_pt"] = limit
            stats["outliers"] = [{"node": box.id, "deviation_pt": delta, "deviation_fraction": delta / middle}
                                 for box, delta in zip(boxes, deviations) if abs(delta) > limit]
        group[dimension] = stats
    return {**group, "status": "observed"}


def interrupted(before, after, blockers, axis, strip):
    walk = 1 - axis
    return any(box.position(walk) < after.position(walk) and box.position(walk, 1) > before.position(walk, 1)
               and box.position(axis) < strip[1] and box.position(axis, 1) > strip[0] for box in blockers)


def gap_runs(guides, boxes, siblings, scale):
    seen = set()
    for guide in guides:
        if len(guide["nodes"]) < 3 or (guide["status"] == "near" and not guide["reference_nodes"]):
            continue
        axis = "xy".index(guide["axis"])
        walk = 1 - axis
        ordered = [boxes[id_] for id_ in guide["nodes"]]
        strip = guide_strip(ordered, axis)
        blockers = [box for box in siblings[guide["parent"]] if box.id not in guide["nodes"]]
        runs = [[ordered[0]]]
        for before, after in zip(ordered, ordered[1:]):
            if interrupted(before, after, blockers, axis, strip):
                runs.append([])
            runs[-1].append(after)
        for run in runs:
            ids = tuple(box.id for box in run)
            key = (axis, ids)
            if len(run) < 3 or key in seen:
                continue
            seen.add(key)
            gaps = []
            for before, after in zip(run, run[1:]):
                value = max(0, after.position(walk) - before.position(walk, 1))
                gaps.append({"from": before.id, "to": after.id, "gap_pt": value, "gap_px": value * scale})
            stats = spread_stats([gap["gap_pt"] for gap in gaps])
            variation = stats["max_pt"] - stats["min_pt"] > max(
                MIN_ADVISORY_DIFFERENCE_PT, GAP_RANGE_FRACTION * stats["median_pt"])
            yield {"parent": guide["parent"], "direction": "column" if axis == 0 else "row",
                   "anchor": guide["anchor"], "guide_status": guide["status"],
                   "coordinate_pt": guide["coordinate_pt"], "nodes": list(ids),
                   "gaps": gaps, **stats, "noticeable_variation": variation}


def footprint(boxes):
    """Integrate the area and first moments of the union of node rectangles."""
    x_edges = sorted({box.position(0, edge) for box in boxes for edge in (0, 1)})
    area = moment_x = moment_y = 0
    for left, right in zip(x_edges, x_edges[1:]):
        intervals = sorted((box.position(1), box.position(1, 1)) for box in boxes
                           if box.position(0) < right and box.position(0, 1) > left)
        merged = []
        for top, bottom in intervals:
            if merged and top <= merged[-1][1]:
                merged[-1][1] = max(bottom, merged[-1][1])
            else:
                merged.append([top, bottom])
        for top, bottom in merged:
            piece = (right - left) * (bottom - top)
            area += piece
            moment_x += piece * (left + right) / 2
            moment_y += piece * (top + bottom) / 2
    return area, (moment_x / area, moment_y / area)


def composition(boxes, bounds, scale):
    x, y, width, height = bounds
    canvas = {"bounds_pt": list(bounds), "width_px": width * scale, "height_px": height * scale,
              "aspect_ratio": width / height}
    if not boxes:
        return {"status": "unmeasured", "reason": "No eligible box footprints", "canvas": canvas}
    left, top = (min(box.position(axis) for box in boxes) for axis in (0, 1))
    right, bottom = (max(box.position(axis, 1) for box in boxes) for axis in (0, 1))
    box_width, box_height = right - left, bottom - top
    area, centre = footprint(boxes)
    balance = {"status": "observed", "centroid_pt": list(centre), "offset_fraction_of_canvas": [
        (centre[0] - x) / width - 0.5, (centre[1] - y) / height - 0.5]}
    if len(boxes) == 1:
        balance = {"status": "unmeasured", "reason": "A single box gives no distribution across peers"}
    return {"status": "observed", "canvas": canvas, "nodes": [box.id for box in boxes],
            "box_bounds": {"bounds_pt": [left, top, box_width, box_height],
                           "aspect_ratio": box_width / box_height},
            "box_coverage_fraction_of_canvas": area / (width * height),
            "box_coverage_fraction_of_box_bounds": area / (box_width * box_height),
            "box_margins_pt": {"left": left - x, "top": top - y,
                               "right": x + width - right, "bottom": y + height - bottom},
            "balance": balance}


def recommendations(guides, sizes, runs):
    seen = set()
    aligned = [(guide["axis"], set(guide["nodes"])) for guide in guides if guide["status"] == "aligned"]
    for guide in guides:
        if guide["status"] != "near" or any(axis == guide["axis"] and nodes.issuperset(guide["nodes"])
                                          for axis, nodes in aligned):
            continue
        reference = guide["reference_nodes"]
        nodes = sorted(set(guide["nodes"]) - set(reference))
        key = (guide["axis"], tuple(nodes), tuple(reference))
        if key in seen:
            continue
        seen.add(key)
        deviations = [{"node": witness["node"], "deviation_pt": witness["deviation_pt"],
                       "deviation_px": witness["deviation_px"]} for witness in guide["witnesses"]
                      if witness["node"] in nodes]
        moves = [{"id": w["node"], "dx": -w["deviation_pt"] if guide["axis"] == "x" else 0,
                  "dy": -w["deviation_pt"] if guide["axis"] == "y" else 0}
                 for w in deviations if abs(w["deviation_pt"]) > GEOMETRY_TOLERANCE_PT]
        moving = {move["id"] for move in moves}
        competing = {}
        for other in guides:
            if other["status"] != "aligned" or other["axis"] != guide["axis"] or other["anchor"] == guide["anchor"]:
                continue
            within = moving.intersection(other["nodes"])
            fixed = set(other["nodes"]) - moving
            if within and fixed:
                key = (tuple(sorted(within)), tuple(sorted(fixed)))
                competing.setdefault(key, {"anchor": other["anchor"], "moving": list(key[0]), "fixed": list(key[1])})
        suggestion = f"Review the {guide['anchor']} alignment if these boxes belong on one guide."
        if competing:
            suggestion += " Compare the existing alignments this move would break."
        yield {"kind": "alignment", "nodes": nodes, "reference_nodes": reference, "candidate_moves_pt": moves,
               "axis": guide["axis"], "anchor": guide["anchor"], "coordinate_pt": guide["coordinate_pt"],
               "deviations": deviations, "competing_alignments": list(competing.values()), "suggestion": suggestion}
    for group in sizes:
        if group["status"] != "observed":
            continue
        for dimension in ("width", "height"):
            stats = group[dimension]
            if stats["outliers"]:
                yield {"kind": "box-size", "nodes": [outlier["node"] for outlier in stats["outliers"]],
                       "parent": group["parent"], "shape": group["shape"], "dimension": dimension,
                       "median_pt": stats["median_pt"], "deviations": stats["outliers"],
                       "suggestion": f"Compare the {dimension} with its same-shape peers and check caption space."}
    for run in runs:
        if run["noticeable_variation"]:
            gaps = run["gaps"]
            target_gap = sum(gap["gap_pt"] for gap in gaps) / len(gaps)
            shift = 0
            moves = []
            for gap in gaps[:-1]:
                shift += target_gap - gap["gap_pt"]
                if abs(shift) > GEOMETRY_TOLERANCE_PT:
                    moves.append({"id": gap["to"], "dx": shift if run["direction"] == "row" else 0,
                                  "dy": shift if run["direction"] == "column" else 0})
            yield {"kind": "gap", "nodes": run["nodes"], "direction": run["direction"],
                   "equal_gap_pt": target_gap, "candidate_moves_pt": moves,
                   "median_pt": run["median_pt"], "gaps": run["gaps"],
                   "suggestion": "Compare edge gaps if these boxes form one continuous group."}


def observations(key, values, reason):
    if values:
        return {"status": "observed", key: values}
    return {"status": "unmeasured", key: [], "reason": reason}


def layout_aesthetics(geometry, scale):
    """Return advisory observations of boxes, their distribution and nearby guides."""
    bounds = geometry_values(geometry.get("bounds"), 4, "Geometry bounds")
    if min(bounds[2:]) <= 0:
        raise ValueError("Geometry bounds require positive dimensions")
    peers, sizes, siblings = defaultdict(list), defaultdict(list), defaultdict(list)
    eligible, exclusions = {}, []
    for id_, node in sorted(collection(geometry, "nodes", required=True).items()):
        box = geometry_box(id_, node, node.get("shape", "rectangle"))
        siblings[box.parent].append(box)
        reason = excluded_shape(box.shape)
        if reason:
            exclusions.append({"id": id_, "reason": reason})
        else:
            eligible[id_] = box
            peers[box.parent].append(box)
            sizes[box.parent, box.shape].append(box)
    for id_, frame in sorted(collection(geometry, "containers").items()):
        box = geometry_box(id_, frame, "frame")
        siblings[box.parent].append(box)
        exclusions.append({"id": id_, "reason": "Container frame"})
    for id_ in sorted(collection(geometry, "anchored_boxes")):
        exclusions.append({"id": id_, "reason": "Anchored notation mark"})

    guides = [guide for boxes in peers.values() for guide in alignment_guides(boxes, scale)]
    size_groups = [size_group(boxes) for boxes in sizes.values()]
    runs = list(gap_runs(guides, eligible, siblings, scale))
    return {
        "scope": "Advisory box geometry. Shape, caption length, hierarchy and reading direction guide interpretation.",
        "method": {
            "guide_basis": "Separated siblings must share a strip spanning half the narrowest box extent.",
            "exact_guide_tolerance_pt": GEOMETRY_TOLERANCE_PT,
            "near_guide_max_spread_pt": NEAR_GUIDE_LIMIT_PT,
            "near_guide_max_spread_fraction_of_median_box_extent": NEAR_GUIDE_BOX_FRACTION,
            "near_guide_minimum_nodes": 3,
            "gap_basis": "Consecutive edge gaps along an aligned guide, interrupted by other sibling marks or frames.",
            "gap_minimum_nodes": 3,
            "gap_variation_fraction_of_median": GAP_RANGE_FRACTION,
            "minimum_absolute_advisory_difference_pt": MIN_ADVISORY_DIFFERENCE_PT,
            "size_outlier_fraction_of_median": SIZE_OUTLIER_FRACTION,
            "size_outlier_median_absolute_deviation_multiplier": SIZE_OUTLIER_MAD_MULTIPLIER,
            "composition_basis": "Union of eligible bounding rectangles. Aspect ratios are width divided by height.",
        },
        "eligible": list(eligible),
        "excluded": exclusions,
        "alignment": observations("guides", guides, "No repeated guides among nonoverlapping siblings"),
        "box_sizes": {"status": "observed", "groups": size_groups}
        if any(group["status"] == "observed" for group in size_groups) else {
            "status": "unmeasured", "groups": size_groups, "reason": "No comparable same-shape siblings"},
        "gaps": observations("runs", runs, "No uninterrupted row or column of at least three siblings on a shared or supported near guide"),
        "composition": composition(list(eligible.values()), bounds, scale),
        "recommendations": list(recommendations(guides, size_groups, runs)),
    }
