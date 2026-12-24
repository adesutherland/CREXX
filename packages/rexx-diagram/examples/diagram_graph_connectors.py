"""Measured connector corridors and declared directed trunks in dependency graphs.

Length and clearance use matched rendered paths. The routing skeleton identifies
two-turn steps even when the visible connector rounds or joins the turns.
"""

from collections import defaultdict
from dataclasses import dataclass
from itertools import combinations

from diagram_curve_geometry import (DISTANCE_MAX_ERROR, LINE_MATCH, Primitive, arc_length,
                                    distance_between, nearest_approach)
from diagram_inspector import collection, geometry_values, matches_point
from diagram_scan import bounds_for, line_hits_box, pad


MIN_CLEAR_GAP_PX = 6.0
NEAR_CLEAR_GAP_PX = 10.0
MIN_SUSTAINED_LENGTH_PX = 18.0
MIN_ENDPOINT_LENGTH_PX = 10.0
MAX_GAP_SPREAD_PX = 1.5
MIN_DETOUR_SAVING_PX = 4.0
MIN_DOGLEG_PX = 2.0
OBSTACLE_CLEARANCE_PX = 2.0
SIDES = {"west": (0, -1), "east": (0, 1), "north": (1, -1), "south": (1, 1)}


def near(a, b):
    return abs(a - b) <= LINE_MATCH


def point(value, context):
    return geometry_values(value, 2, context)


def box(owner):
    return geometry_values([owner.get(k) for k in ("x", "y", "width", "height")], 4,
                           f"Graph owner {owner['id']!r}")


def sides_at(p, bounds):
    result = []
    for name, (axis, direction) in SIDES.items():
        border = bounds[axis] + (bounds[axis + 2] if direction > 0 else 0)
        other = 1 - axis
        if near(p[axis], border) and bounds[other] - LINE_MATCH <= p[other] <= (
                bounds[other] + bounds[other + 2] + LINE_MATCH):
            result.append(name)
    return result


def port_point(owner, name):
    ports = owner.get("ports", {})
    value = ports.get(name) if isinstance(ports, dict) else None
    if isinstance(value, dict):
        value = value.get("point")
    return point(value, f"Graph port {owner['id']}.{name}") if value is not None else None


def port_sides(owner, name, actual):
    definitions = owner.get("port_definitions", {})
    definition = definitions.get(name) if isinstance(definitions, dict) else None
    if isinstance(definition, dict) and definition.get("side") in SIDES:
        side = definition["side"]
        fraction = definition.get("fraction")
        axis, direction = SIDES[side]
        bounds = box(owner)
        if type(fraction) not in (int, float) or not 0 <= fraction <= 1:
            return []
        expected = [0.0, 0.0]
        expected[axis] = bounds[axis] + (bounds[axis + 2] if direction > 0 else 0)
        expected[1 - axis] = bounds[1 - axis] + fraction * bounds[3 - axis]
        return [side] if matches_point(actual, expected) else []
    return sides_at(actual, box(owner))


def polyline(points):
    """Remove only zero and forward collinear subdivisions, retaining reversals."""
    result = []
    for p in points:
        p = tuple(p)
        if result and matches_point(result[-1], p):
            continue
        while len(result) >= 2:
            a, b = result[-2:]
            u, v = tuple(y - x for x, y in zip(a, b)), tuple(y - x for x, y in zip(b, p))
            if abs(u[0] * v[1] - u[1] * v[0]) > LINE_MATCH or sum(x * y for x, y in zip(u, v)) < 0:
                break
            result.pop()
        result.append(p)
    return result


def same_polyline(a, b):
    a, b = polyline(a), polyline(b)
    return len(a) == len(b) and all(matches_point(x, y) for x, y in zip(a, b))


def on_segment(p, a, b):
    axis = 1 if near(a[0], b[0]) else 0
    return near(p[1 - axis], a[1 - axis]) and (
        min(a[axis], b[axis]) - LINE_MATCH <= p[axis] <= max(a[axis], b[axis]) + LINE_MATCH)


@dataclass
class Trunk:
    id: str
    edge_ids: tuple
    stem: tuple
    bus: tuple

    def intended_shared(self, a_id, b_id, run):
        if a_id not in self.edge_ids or b_id not in self.edge_ids or "length_error_pt" in run:
            return False
        return any(all(on_segment(p, *segment) for p in (run["from_pt"], run["to_pt"]))
                   for segment in (self.stem, self.bus))


def declared_trunks(model, routes, paths, widths, scale):
    """Verify the complete native stem/bus construction before treating joins as ink.

    A declaration does not establish connectivity. Invalid groups retain their
    ordinary per-route ink and all contact checks.
    """
    edges = collection(model, "edges", required=True)
    owners = collection(model, "nodes", required=True) | collection(model, "containers")
    records = model.get("routing_groups", [])
    if not isinstance(records, list):
        records = [{"id": "invalid-routing-groups", "kind": "invalid"}]
    declarations, duplicate_ids = {}, set()
    for index, record in enumerate(records):
        if not isinstance(record, dict):
            record = {"id": f"invalid-routing-group-{index + 1}", "kind": "invalid"}
        id_ = record.get("id")
        if not isinstance(id_, str) or not id_:
            id_ = f"invalid-routing-group-{index + 1}"
        if id_ in declarations:
            duplicate_ids.add(id_)
        declarations[id_] = record
    for id_, edge in edges.items():
        group = edge.get("routing_group")
        svg_group = paths[id_].get("data-routing-group")
        if group is None and svg_group:
            group = svg_group
        if group is not None and (not isinstance(group, str) or not group):
            group = f"invalid-edge-group:{id_}"
        if group and group not in declarations:
            declarations[group] = {"id": group, "kind": "trunk", "edges": []}
        elif (edge.get("routing_kind") is not None or paths[id_].get("data-routing-kind") is not None) and not group:
            declarations[f"missing-edge-group:{id_}"] = {"id": f"missing-edge-group:{id_}", "edges": [id_]}

    memberships = defaultdict(set)
    for id_, record in declarations.items():
        ids = record.get("edges")
        if isinstance(ids, list):
            for member in ids:
                if isinstance(member, str):
                    memberships[member].add(id_)

    reviews, verified = [], {}
    for id_, record in sorted(declarations.items()):
        issues = []
        ids = record.get("edges")
        if not isinstance(ids, list) or any(not isinstance(k, str) or not k for k in ids):
            ids = []
            issues.append("Member IDs must be a list of nonempty edge IDs.")
        if id_ in duplicate_ids:
            issues.append("Routing group ID is declared more than once.")
        if len(ids) < 2 or len(set(ids)) != len(ids):
            issues.append("A directed trunk needs at least two distinct member edges.")
        ids = tuple(sorted(set(ids)))
        if any(len(memberships[k]) > 1 for k in ids):
            issues.append("A member is declared in more than one routing group.")
        members = {k for k, e in edges.items() if e.get("routing_group") == id_}
        if set(ids) != members:
            issues.append("Declared members and edge routing_group metadata differ.")
        if record.get("kind") != "trunk":
            issues.append("Only the native directed trunk construction is supported.")
        if any(k not in edges for k in ids):
            issues.append("A declared member does not name a routed edge.")
        valid_ids = [k for k in ids if k in edges]
        for k in valid_ids:
            if (edges[k].get("routing_group") != id_ or edges[k].get("routing_kind") != "trunk"
                    or paths[k].get("data-routing-group") != id_
                    or paths[k].get("data-routing-kind") != "trunk"):
                issues.append(f"{k}: SVG and geometry trunk membership must agree.")
        sources = {(edges[k]["source"], edges[k].get("source_port")) for k in valid_ids}
        targets = [edges[k]["target"] for k in valid_ids]
        if len(sources) != 1 or any(not isinstance(p, str) or not p for _, p in sources):
            issues.append("Members must have one common directed source and named source port.")
        if len(set(targets)) != len(targets) or any(edges[k]["source"] == edges[k]["target"] for k in valid_ids):
            issues.append("Members must lead to distinct target owners other than the source.")
        stem, bus = None, None
        try:
            stem = tuple(point(p, f"Routing group {id_} stem") for p in record.get("stem", []))
            bus = tuple(point(p, f"Routing group {id_} bus") for p in record.get("bus", []))
            if len(stem) != 2 or len(bus) != 2:
                raise ValueError("Expected two endpoints")
        except (ValueError, TypeError):
            issues.append("The declared stem and bus each need two finite points.")
            stem = bus = None
        if stem and bus and valid_ids:
            source = routes[valid_ids[0]].parts[0][0]
            ends = [routes[k].parts[-1][-1] for k in valid_ids]
            target_x = ends[0][0]
            bus_x = stem[1][0]
            if (not matches_point(stem[0], source) or not near(stem[0][1], stem[1][1])
                    or near(stem[0][0], bus_x) or not all(near(p[0], bus_x) for p in bus)
                    or not near(bus[0][1], min(source[1], *(p[1] for p in ends)))
                    or not near(bus[1][1], max(source[1], *(p[1] for p in ends)))
                    or not all(near(p[0], target_x) for p in ends)
                    or not min(source[0], target_x) + LINE_MATCH < bus_x < max(source[0], target_x) - LINE_MATCH):
                issues.append("Stem and bus must form the actual contiguous source-to-target trunk.")
            if len(set(ends)) != len(ends):
                issues.append("Distinct target branches must have distinct rendered endpoints.")
            styles = {(paths[k].get("stroke"), widths[k], paths[k].get("stroke-opacity", "1"),
                       paths[k].get("opacity", "1")) for k in valid_ids}
            if len(styles) != 1:
                issues.append("Shared trunk members must use the same stroke paint, width and opacity.")
            for k in valid_ids:
                route, edge = routes[k], edges[k]
                a, z = route.parts[0][0], route.parts[-1][-1]
                if route.dashed or any(len(part) != 2 for part in route.parts):
                    issues.append(f"{k}: the native trunk must have solid square line geometry.")
                    continue
                expected = [source, stem[1], (bus_x, z[1]), z]
                if not same_polyline([a, *(p[-1] for p in route.parts)], expected):
                    issues.append(f"{k}: route must follow its directed stem, bus and one target branch without rejoining.")
                for end, actual in (("source", a), ("target", z)):
                    declared = port_point(owners[edge[end]], edge.get(end + "_port"))
                    if declared is None or not matches_point(declared, actual):
                        issues.append(f"{k}: rendered {end} must meet its named port.")
                source_sides = port_sides(owners[edge["source"]], edge.get("source_port"), a)
                target_sides = port_sides(owners[edge["target"]], edge.get("target_port"), z)
                desired_source, desired_target = ("east", "west") if target_x > source[0] else ("west", "east")
                if source_sides != [desired_source] or target_sides != [desired_target]:
                    issues.append(f"{k}: trunk ports must face one another horizontally.")
        issues = list(dict.fromkeys(issues))
        detail = {"id": id_, "kind": "trunk", "edge_ids": list(ids), "verified": not issues,
                  "issues": issues, "shared_segments_pt": [stem, bus] if stem and bus else [],
                  "shared_prefix_length_px": distance_between(*stem) * scale if stem else None,
                  "applicability": "A declared directed fan-out with one source port and distinct target owners.",
                  "limits": "Only verified exact stem/bus intervals are intended shared ink; outside contacts remain measured."}
        reviews.append(detail)
        if not issues:
            trunk = Trunk(id_, ids, stem, bus)
            verified.update(dict.fromkeys(ids, trunk))
    return reviews, verified


@dataclass(frozen=True)
class Run:
    edge: str
    part: int
    axis: int
    track: float
    low: float
    high: float
    width: float


def visible_runs(routes, widths):
    runs = []
    for id_, route in sorted(routes.items()):
        for index, part in enumerate(route.parts):
            if len(part) != 2 or matches_point(*part):
                continue
            a, b = part
            if not near(a[0], b[0]) and not near(a[1], b[1]):
                continue
            axis = int(near(a[0], b[0]))
            lo, hi = sorted((a[axis], b[axis]))
            runs.append(Run(id_, index, axis, (a[1 - axis] + b[1 - axis]) / 2, lo, hi, widths[id_]))
    return runs


def endpoints(axis, track, lo, hi):
    return [(track, lo), (track, hi)] if axis else [(lo, track), (hi, track)]


def intended_pair(a, b, lo, hi, trunks):
    family = trunks.get(a.edge)
    if not family or trunks.get(b.edge) is not family or not near(a.track, b.track):
        return False
    p, q = endpoints(a.axis, a.track, lo, hi)
    return family.intended_shared(a.edge, b.edge, {"from_pt": p, "to_pt": q})


def corridor_kind(ids, runs, routes):
    if len({routes[k].source for k in ids}) == 1 and all(any(
            r.edge == k and r.part == 0 for r in runs) for k in ids):
        return "crowded-departures"
    if len({routes[k].target for k in ids}) == 1 and all(any(
            r.edge == k and r.part == len(routes[k].parts) - 1 for r in runs) for k in ids):
        return "crowded-arrivals"
    return "parallel-tracks"


def local_curve_clearance(ids, routes, widths, axis, lo, hi, low_track, high_track, scale):
    """Bound closest approach of complete local rendered bends, without spine inference."""
    candidates = {}
    margin = NEAR_CLEAR_GAP_PX / scale
    for id_ in ids:
        candidates[id_] = [Primitive(index, tuple(part)) for index, part in enumerate(routes[id_].parts)
                           if all(lo - margin <= p[axis] <= hi + margin
                                  and low_track - margin <= p[1 - axis] <= high_track + margin for p in part)]
    best = None
    for a, b in combinations(ids, 2):
        for primitive in candidates[a]:
            peers = candidates[b]
            if not peers or (len(primitive.points) == 2 and all(len(p.points) == 2 for p in peers)):
                continue
            try:
                other, parameters, points = nearest_approach(primitive, peers)
            except ValueError:
                continue
            gap = (distance_between(*points) - (widths[a] + widths[b]) / 2) * scale
            if best is None or gap < best["clear_gap_px"]:
                best = {"edge_ids": [a, b], "clear_gap_px": gap,
                        "error_bound_px": DISTANCE_MAX_ERROR * scale,
                        "points_pt": points, "command_indices": [primitive.command_index, other.command_index],
                        "parameters": parameters}
    return best


def corridor_review(model, routes, widths, trunks, scale):
    edges = collection(model, "edges", required=True)
    runs = visible_runs(routes, widths)
    bands = defaultdict(list)
    for axis in (0, 1):
        aligned = [r for r in runs if r.axis == axis]
        cuts = sorted({value for r in aligned for value in (r.low, r.high)})
        for lo, hi in zip(cuts, cuts[1:]):
            if hi - lo <= LINE_MATCH:
                continue
            active = [r for r in aligned if r.low <= lo + LINE_MATCH and r.high >= hi - LINE_MATCH]
            neighbours = {i: set() for i in range(len(active))}
            for i, j in combinations(range(len(active)), 2):
                a, b = active[i], active[j]
                if a.edge == b.edge or intended_pair(a, b, lo, hi, trunks):
                    continue
                gap = (abs(a.track - b.track) - (a.width + b.width) / 2) * scale
                if gap < NEAR_CLEAR_GAP_PX - LINE_MATCH:
                    neighbours[i].add(j)
                    neighbours[j].add(i)
            visited = set()
            for start in neighbours:
                if start in visited or not neighbours[start]:
                    continue
                component, todo = set(), [start]
                while todo:
                    item = todo.pop()
                    if item in component:
                        continue
                    component.add(item)
                    todo.extend(neighbours[item] - component)
                visited.update(component)
                member_runs = [active[i] for i in component]
                ids = tuple(sorted({r.edge for r in member_runs}))
                signature = tuple(sorted((r.edge, r.part) for r in member_runs))
                bands[axis, ids, signature].append((lo, hi, member_runs))
    groups = []
    for (axis, ids, _), intervals in sorted(bands.items()):
        merged = []
        for lo, hi, member_runs in intervals:
            if merged and near(merged[-1][1], lo):
                merged[-1] = merged[-1][0], hi, member_runs
            else:
                merged.append((lo, hi, member_runs))
        for lo, hi, member_runs in merged:
            kind = corridor_kind(ids, member_runs, routes)
            minimum_length = MIN_ENDPOINT_LENGTH_PX if kind != "parallel-tracks" else MIN_SUSTAINED_LENGTH_PX
            length = (hi - lo) * scale
            if length + LINE_MATCH < minimum_length:
                continue
            tracks = []
            for run in sorted(member_runs, key=lambda r: (r.track, r.edge, r.part)):
                same = next((t for t in tracks if near(t["track_pt"], run.track) and all(
                    intended_pair(run, p, lo, hi, trunks) for p in t["runs"])), None)
                if same:
                    same["runs"].append(run)
                    same["edge_ids"].append(run.edge)
                    same["stroke_width_pt"] = max(same["stroke_width_pt"], run.width)
                else:
                    tracks.append({"edge_ids": [run.edge], "track_pt": run.track,
                                   "stroke_width_pt": run.width, "runs": [run]})
            gaps = [(b["track_pt"] - a["track_pt"] - (a["stroke_width_pt"] + b["stroke_width_pt"]) / 2) * scale
                    for a, b in zip(tracks, tracks[1:])]
            if not gaps:
                continue
            minimum, spread = min(gaps), max(gaps) - min(gaps)
            issues = []
            if minimum < MIN_CLEAR_GAP_PX - LINE_MATCH:
                issues.append("crowded-tracks")
            if len(tracks) >= 3 and spread > MAX_GAP_SPREAD_PX + LINE_MATCH:
                issues.append("uneven-gaps")
            if not issues:
                continue
            common = {(edges[k]["source"], edges[k].get("source_port")) for k in ids}
            trunk_applicable = len(common) == 1 and len({edges[k]["target"] for k in ids}) == len(ids)
            existing = {trunks[k].id for k in ids if k in trunks}
            outsider = bool(existing) and any(k not in trunks or trunks[k].id not in existing for k in ids)
            # Two verified trunks are also separate semantic strokes in this corridor.
            outsider = outsider or len(existing) > 1
            alternative = "compare-trunk-and-even-spacing" if trunk_applicable and not existing else "evenly-spaced-tracks"
            first, last = tracks[0], tracks[-1]
            points = endpoints(axis, first["track_pt"], lo, hi) + endpoints(axis, last["track_pt"], lo, hi)
            for track in tracks:
                del track["runs"]
            group = {"id": "corridor:" + ":".join(ids) + f":{'y' if axis else 'x'}:{lo:g}:{hi:g}",
                     "kind": kind, "edge_ids": list(ids), "status": "compare",
                     "location": {"axis": "vertical" if axis else "horizontal", "from_pt": points[0],
                                  "to_pt": points[-1], "bounds_pt": bounds_for(points)},
                     "tracks": tracks, "clear_gaps_px": gaps, "min_clear_gap_px": minimum,
                     "gap_spread_px": spread, "sustained_length_px": length, "issues": issues,
                     "suggested_alternative": alternative,
                     "trunk_applicable": trunk_applicable and not existing,
                     "declared_trunk_ids": sorted(existing), "nearby_outsider": outsider,
                     "applicability": "Measured visible stroke gaps at the fitted publication scale. " + (
                         "Common directed source port and distinct target owners permit a trunk trial; confirm the intended fan-out."
                         if trunk_applicable and not existing else
                         "Keep these relationships independently traceable; compare evenly spaced lanes and endpoint ports."),
                     "trials": (["explicit-shared-trunk", "evenly-spaced-tracks"] if trunk_applicable and not existing
                                else ["evenly-spaced-tracks"]),
                     "limits": "Sustained length covers the visible axis-aligned straight portions. "
                               "Arrow envelopes and captions retain their separate reading checks; rerender each trial."}
            if curve := local_curve_clearance(ids, routes, widths, axis, lo, hi, first["track_pt"], last["track_pt"], scale):
                group["local_bend_clearance"] = curve
            groups.append(group)
    return groups


def pair_witnesses(routes, widths, trunks, scale):
    """Keep the longest raw pair even where local corridor membership changes."""
    witnesses = {}
    for a, b in combinations(visible_runs(routes, widths), 2):
        if a.edge == b.edge or a.axis != b.axis:
            continue
        lo, hi = max(a.low, b.low), min(a.high, b.high)
        length = (hi - lo) * scale
        if length < MIN_SUSTAINED_LENGTH_PX or intended_pair(a, b, lo, hi, trunks):
            continue
        gap = (abs(a.track - b.track) - (a.width + b.width) / 2) * scale
        if gap >= NEAR_CLEAR_GAP_PX - LINE_MATCH:
            continue
        ids = tuple(sorted((a.edge, b.edge)))
        first, last = endpoints(a.axis, a.track, lo, hi), endpoints(b.axis, b.track, lo, hi)
        offset = abs(a.track - b.track) * scale
        item = {"edge_ids": list(ids), "axis": "vertical" if a.axis else "horizontal",
                "segments": [{"edge_id": r.edge, "command_index": r.part,
                              "from_pt": pts[0], "to_pt": pts[1]} for r, pts in ((a, first), (b, last))],
                "min_clear_gap_px": gap, "centerline_offset_px": offset, "sustained_length_px": length}
        key = ids, a.axis, offset <= LINE_MATCH
        old = witnesses.get(key)
        if old is None or (gap, -length) < (old["min_clear_gap_px"], -old["sustained_length_px"]):
            witnesses[key] = item
    return list(witnesses.values())


def port_review(model, routes, trunks, groups, witnesses, scale):
    edges = collection(model, "edges", required=True)
    fans = defaultdict(list)
    for id_, edge in sorted(edges.items()):
        for end in ("source", "target"):
            fans[end, edge[end], edge.get(end + "_port")].append(id_)
    result = []
    for (end, owner, port), ids in sorted(fans.items()):
        if len(ids) < 2:
            continue
        local = [w for w in witnesses if set(w["edge_ids"]).issubset(ids)]
        separated = [w for w in local if w["centerline_offset_px"] > LINE_MATCH]
        overlaps = [w for w in local if w["centerline_offset_px"] <= LINE_MATCH]
        closest = min(separated, key=lambda w: (w["min_clear_gap_px"], -w["sustained_length_px"], w["edge_ids"]), default=None)
        overlap = min(overlaps, key=lambda w: (-w["sustained_length_px"], w["edge_ids"]), default=None)
        corridor_ids = [g["id"] for g in groups if len(set(g["edge_ids"]).intersection(ids)) >= 2]
        family = trunks.get(ids[0])
        verified = family is not None and all(trunks.get(k) is family for k in ids)
        attachment = routes[ids[0]].parts[0][0] if end == "source" else routes[ids[0]].parts[-1][-1]
        item = {"id": f"port:{end}:{owner}:{port}", "kind": "departure-fan" if end == "source" else "arrival-fan",
                "owner": owner, "port": port, "edge_ids": ids, "attachment_pt": attachment,
                "status": "verified-shared-trunk" if verified else "compare" if local or corridor_ids else "attachment-only",
                "corridor_ids": corridor_ids,
                "applicability": "Port membership is directed endpoint metadata, not evidence of shared meaning.",
                "limits": "A short common joint alone is not a sustained corridor finding."}
        if closest:
            item["longest_pair_witness"] = closest
        if overlap:
            item["overlap_witness"] = overlap
        if not verified and (local or corridor_ids):
            can_trunk = end == "source" and len({edges[k]["target"] for k in ids}) == len(ids)
            item["trials"] = ["explicit-shared-trunk", "evenly-spaced-tracks"] if can_trunk else ["evenly-spaced-tracks"]
            item["suggested_alternative"] = "Confirm common fan-out meaning before a trunk trial; compare evenly spaced lanes." if can_trunk else "Compare distinct, evenly spaced attachment lanes."
        result.append(item)
    return result


def path_length(parts):
    return sum(arc_length(tuple(part))[0] for part in parts)


def candidate_clear(points, id_, edge, owners, routes, widths, bounds, scale, common_frames):
    clearance = OBSTACLE_CLEARANCE_PX / scale
    for p in points:
        if any(p[i] < bounds[i] - LINE_MATCH or p[i] > bounds[i] + bounds[i + 2] + LINE_MATCH for i in (0, 1)):
            return False
    for index, (a, b) in enumerate(zip(points, points[1:])):
        for owner_id, owner in owners.items():
            bounds_ = box(owner)
            if owner_id in common_frames:
                # A frame contains its descendants; its interior is not a filled
                # obstacle. Keep the complete candidate inside its safe boundary.
                margin = clearance + widths[id_] / 2 + 1.0
                for p in (a, b):
                    if any(p[i] < bounds_[i] + margin or p[i] > bounds_[i] + bounds_[i + 2] - margin for i in (0, 1)):
                        return False
            elif owner_id in (edge["source"], edge["target"]):
                # Permit the endpoint itself, but no segment through either box interior.
                inner = pad(bounds_, -LINE_MATCH)
                if inner[2] > 0 and inner[3] > 0 and line_hits_box(a, b, inner):
                    return False
            elif line_hits_box(a, b, pad(bounds_, clearance + widths[id_] / 2)):
                return False
        candidate = Primitive(index, (a, b))
        for peer, route in routes.items():
            if peer == id_:
                continue
            # No peer is omitted by owner, endpoint, group or port identity.
            primitives = [Primitive(i, tuple(p)) for i, p in enumerate(route.parts)]
            try:
                _, _, nearest = nearest_approach(candidate, primitives)
            except ValueError:
                return False
            if distance_between(*nearest) - (widths[id_] + widths[peer]) / 2 < clearance + DISTANCE_MAX_ERROR:
                return False
    return True


def ancestors(owner_id, owners, containers):
    result = set()
    parent = owners[owner_id].get("parent")
    while parent is not None:
        if not isinstance(parent, str) or parent not in containers or parent in result:
            raise ValueError(f"Graph owner {owner_id!r} has invalid container ancestry")
        result.add(parent)
        parent = containers[parent].get("parent")
    return result


def detour_review(model, routes, widths, trunks, scale, bounds):
    edges = collection(model, "edges", required=True)
    containers = collection(model, "containers")
    owners = collection(model, "nodes", required=True) | containers
    detours = []
    for id_, route in sorted(routes.items()):
        edge = edges[id_]
        if route.source == route.target or id_ in trunks or route.dashed:
            continue
        start, end = route.parts[0][0], route.parts[-1][-1]
        current_sides = [port_sides(owners[edge[which]], edge.get(which + "_port"), p)
                         for which, p in (("source", start), ("target", end))]
        common_frames = ancestors(route.source, owners, containers) & ancestors(route.target, owners, containers)
        options = []
        for source_side, target_side in (("east", "west"), ("west", "east"), ("south", "north"), ("north", "south")):
            axis, direction = SIDES[source_side]
            points, names, additions, rebind = [], [], [], {}
            for which, side, actual in (("source", source_side, start), ("target", target_side, end)):
                owner = owners[edge[which]]
                rectangle = box(owner)
                target = [rectangle[0] + rectangle[2] / 2, rectangle[1] + rectangle[3] / 2]
                target[axis] = rectangle[axis] + (rectangle[axis + 2] if SIDES[side][1] > 0 else 0)
                choices = []
                for name in sorted(owner.get("ports", {})):
                    p = port_point(owner, name)
                    if p is not None and port_sides(owner, name, p) == [side]:
                        choices.append((distance_between(p, target), name, p))
                # Preserve an already facing endpoint before considering another port.
                if port_sides(owner, edge.get(which + "_port"), actual) == [side]:
                    name, p = edge.get(which + "_port"), actual
                elif choices and min(choices)[0] <= LINE_MATCH:
                    _, name, p = min(choices)
                else:
                    name = "review-" + side
                    suffix = 2
                    while name in owner.get("ports", {}):
                        name = f"review-{side}-{suffix}"
                        suffix += 1
                    p = tuple(target)
                    additions.append({"owner": owner["id"], "id": name, "side": side, "fraction": 0.5})
                points.append(p)
                names.append(name)
                if name != edge.get(which + "_port"):
                    rebind[which + "_port"] = name
            options.append((axis, direction, points, names, additions, rebind))
        best = None
        current_length = path_length(route.parts)
        for axis, direction, (source, target), names, additions, rebind in options:
            if (target[axis] - source[axis]) * direction <= 2 * OBSTACLE_CLEARANCE_PX / scale:
                continue
            middle = (source[axis] + target[axis]) / 2
            first, last = list(source), list(target)
            first[axis] = last[axis] = middle
            candidate = polyline([source, first, last, target])
            if len(candidate) < 2:
                continue
            candidate_length = sum(distance_between(a, b) for a, b in zip(candidate, candidate[1:]))
            saving = (current_length - candidate_length) * scale
            if saving <= MIN_DETOUR_SAVING_PX + LINE_MATCH or not candidate_clear(
                    candidate, id_, edge, owners, routes, widths, bounds, scale, common_frames):
                continue
            item = {"id": id_, "kind": "same-side-hook" if rebind and current_sides[0] == current_sides[1] else "facing-port-detour",
                    "edge_ids": [id_], "current_length_px": current_length * scale,
                    "candidate_length_px": candidate_length * scale, "saving_px": saving,
                    "candidate_points_pt": candidate, "source_port": names[0], "target_port": names[1],
                    "rebind": rebind, "port_additions": additions, "corridor_clearance_px": OBSTACLE_CLEARANCE_PX,
                    "suggested_alternative": "Add any listed ports, rebind the listed endpoints, and reroute through the facing corridor." if rebind else
                                             "Reroute through the clear corridor between the facing ports.",
                    "applicability": "A shorter facing-port route clears every owner box and every rendered peer stroke.",
                    "limits": "Candidate geometry is advisory; rerender to verify native routing, arrows and captions. "
                              "Common enclosing frames retain boundary clearance; candidates that change a frame boundary crossing are omitted."}
            if best is None or item["saving_px"] > best["saving_px"]:
                best = item
        if best:
            detours.append(best)
    return detours


def dogleg_review(model, routes, widths, scale, bounds):
    """Suggest a source comparison when a short step joins two centred ports.

    Moving a centre can change the layout even if the routing is already
    shortest for the given ports. Never emit an automatic move or rebind.
    """
    nodes = collection(model, "nodes", required=True)
    containers = collection(model, "containers")
    owners = nodes | containers
    findings = []
    for edge in model["edges"]:
        id_ = edge["id"]
        route = routes[id_]
        if (route.dashed or route.source == route.target or edge.get("routing_group")
                or edge.get("reporting_group") or route.source not in nodes or route.target not in nodes):
            continue
        source, target = nodes[route.source], nodes[route.target]
        if source.get("parent") != target.get("parent"):
            continue
        points = edge.get("points")
        if not isinstance(points, list) or len(points) != 4:
            continue
        a, b, c, d = (point(p, id_) for p in points)
        if not matches_point(a, route.parts[0][0]) or not matches_point(d, route.parts[-1][-1]):
            continue
        axis = int(near(a[0], b[0]))
        cross = 1 - axis
        if (not near(a[cross], b[cross]) or not near(b[axis], c[axis]) or not near(c[cross], d[cross])
                or (b[axis] - a[axis]) * (d[axis] - c[axis]) <= 0):
            continue
        first, last = box(source), box(target)
        direction = 1 if d[axis] > a[axis] else -1
        if (not any(SIDES[side] == (axis, direction) for side in port_sides(source, edge.get("source_port"), a))
                or not any(SIDES[side] == (axis, -direction) for side in port_sides(target, edge.get("target_port"), d))):
            continue
        offset = abs(a[cross] - d[cross])
        run = abs(a[axis] - d[axis])
        if offset * scale < MIN_DOGLEG_PX or offset * 4 > min(run, first[cross + 2], last[cross + 2]):
            continue
        if (not near(a[cross], first[cross] + first[cross + 2] / 2)
                or not near(d[cross], last[cross] + last[cross + 2] / 2)):
            continue
        common_frames = ancestors(route.source, owners, containers)
        trials = []
        for centre in (a[cross], d[cross]):
            line = [list(a), list(d)]
            line[0][cross] = line[1][cross] = centre
            if candidate_clear(line, id_, edge, owners, routes, widths, bounds, scale, common_frames):
                trials.append(centre)
        if trials:
            findings.append({
                "kind": "connector-dogleg", "id": id_, "status": "compare",
                "nodes": [route.source, route.target], "axis": "xy"[cross],
                "offset_pt": offset, "offset_px": offset * scale, "trial_centres_pt": trials,
                "style": model.get("connector_style", "square"),
                "curved_ink": any(len(part) > 2 for part in route.parts),
                "suggestion": "Compare aligned centres or matching box sizes. Preserve pins and meaningful ports. "
                              "Redraw with the same style and recheck captions and surrounding routes.",
            })
    return findings


def graph_connector_review(model, routes, paths, widths, scale, bounds):
    reviews, trunks = declared_trunks(model, routes, paths, widths, scale)
    groups = corridor_review(model, routes, widths, trunks, scale)
    witnesses = pair_witnesses(routes, widths, trunks, scale)
    for group in groups:
        local = [w for w in witnesses if set(w["edge_ids"]).issubset(group["edge_ids"])]
        if local:
            separated = [w for w in local if w["centerline_offset_px"] > LINE_MATCH]
            group["longest_pair_witness"] = min(separated or local, key=lambda w: (w["min_clear_gap_px"], -w["sustained_length_px"], w["edge_ids"]))
    return {"status": "assessed", "scope": "Dependency graph connectors at the fitted publication scale; measured geometry precedes edit advice.",
            "thresholds": {"min_clear_gap_px": MIN_CLEAR_GAP_PX, "near_clear_gap_px": NEAR_CLEAR_GAP_PX,
                           "min_sustained_length_px": MIN_SUSTAINED_LENGTH_PX,
                           "min_endpoint_length_px": MIN_ENDPOINT_LENGTH_PX,
                           "max_gap_spread_px": MAX_GAP_SPREAD_PX, "min_detour_saving_px": MIN_DETOUR_SAVING_PX,
                           "min_dogleg_px": MIN_DOGLEG_PX},
            "groups": groups,
            "ports": port_review(model, routes, trunks, groups, witnesses, scale),
            "detours": detour_review(model, routes, widths, trunks, scale, bounds),
            "doglegs": dogleg_review(model, routes, widths, scale, bounds),
            "shared_trunks": reviews,
            "limits": "Corridors cover visible orthogonal straight runs, with bounded local bend clearance when present. "
                      "Curve contacts, crossings, shared ink, contrast and arrow visibility keep their own checks. "
                      "A trunk suggestion requires author judgement about common fan-out meaning."}, trunks
