"""Review primary reporting branches using matched native SVG geometry."""

from collections import defaultdict
from dataclasses import dataclass
from typing import Optional

from diagram_curve_geometry import LINE_MATCH


ALIGNMENT_TOLERANCE_PX = 1.0


def near(a, b):
    return abs(a - b) <= LINE_MATCH


def within(value, low, high):
    return low - LINE_MATCH <= value <= high + LINE_MATCH


@dataclass(frozen=True)
class Branch:
    report_x: float
    report_top: float
    bar_y: Optional[float]
    bar_parts: tuple[int, ...]
    stem_parts: tuple[int, ...]


@dataclass(frozen=True)
class ReportingGroup:
    route_ids: tuple[str, ...]
    manager_x: float
    manager_bottom: float
    branches: dict[str, Branch]
    common_bar: bool

    def intended_shared(self, a_id, b_id, run):
        """Identify one coincident interval of the same reporting bar or stem."""
        first, second = self.branches.get(a_id), self.branches.get(b_id)
        if (first is None or second is None or near(first.report_x, second.report_x)
                or "length_error_pt" in run):
            return False

        a, b = run["command_indices"]
        endpoints = run["from_pt"], run["to_pt"]
        if a in first.stem_parts and b in second.stem_parts:
            stem_end = min(branch.bar_y if branch.bar_y is not None else branch.report_top
                           for branch in (first, second))
            return all(near(x, self.manager_x) and within(y, self.manager_bottom, stem_end)
                       for x, y in endpoints)
        if self.common_bar and a in first.bar_parts and b in second.bar_parts:
            low = max(min(branch.report_x, self.manager_x) for branch in (first, second))
            high = min(max(branch.report_x, self.manager_x) for branch in (first, second))
            return all(within(x, low, high) and near(y, first.bar_y) and near(y, second.bar_y)
                       for x, y in endpoints)
        return False


def centre_x(node):
    return node["x"] + node["width"] / 2


def reporting_ports(edge):
    return edge.get("source_port") == "manager" and edge.get("target_port") == "reports"


def reporting_branch(edge, route, report, manager_x, manager_bottom):
    """Recognise the centred child leg, optional bar and centred manager stem."""
    parts = route.parts
    if (route.dashed or route.head != "none" or not reporting_ports(edge)
            or not parts or any(len(part) != 2 for part in parts)):
        return None

    report_x, report_top = centre_x(report), report["y"]
    start, end = parts[0][0], parts[-1][1]
    if (not near(start[0], report_x) or not near(start[1], report_top)
            or not near(end[0], manager_x) or not near(end[1], manager_bottom)):
        return None

    child_parts, bar_parts, stem_parts = [], [], []
    bar_y = None
    for index, ((x1, y1), (x2, y2)) in enumerate(parts):
        if near(x1, x2):
            axis_x = manager_x if bar_parts else report_x
            if not near(x1, axis_x) or not near(x2, axis_x) or y2 > y1 + LINE_MATCH:
                return None
            if y2 < y1 - LINE_MATCH:
                (stem_parts if bar_parts else child_parts).append(index)
        else:
            if (not near(y1, y2) or not child_parts or stem_parts
                    or (x2 - x1) * (manager_x - report_x) <= 0):
                return None
            if bar_y is None:
                bar_y = y1
            if not near(y1, bar_y) or not near(y2, bar_y):
                return None
            bar_parts.append(index)

    if not child_parts or (bar_parts and not stem_parts):
        return None
    return Branch(report_x, report_top, bar_y, tuple(bar_parts), tuple(stem_parts or child_parts))


def reporting_review(nodes, edges, routes, scale):
    """Return scorecard checks and multi-report groups keyed by manager ID.

    Group membership is retained for split or malformed routes. Only proven
    coincident bar and stem intervals are removed from general path scoring.
    """
    members = defaultdict(list)
    for id_, edge in edges.items():
        source, target = edge["source"], edge["target"]
        if (source == target or nodes.get(source, {}).get("shape") != "org-role"
                or nodes.get(target, {}).get("shape") != "org-role"):
            continue
        route = routes[id_]
        if "reporting_group" in edge:
            primary = edge["reporting_group"] == target
        else:
            primary = reporting_ports(edge) and not route.dashed and route.head == "none"
        if primary:
            members[target].append(id_)

    checks, groups = [], {}

    def check(metric, id_, value, threshold, units, evidence, *, reason=None):
        status = "unmeasured" if reason else "fail" if value > threshold else "pass"
        entry = {"metric": metric, "id": id_, "value": value, "threshold": threshold,
                 "units": units, "status": status, "evidence": evidence}
        if reason:
            entry["reason"] = reason
        checks.append(entry)

    for manager_id, ids in members.items():
        if len(ids) < 2:
            continue
        manager = nodes[manager_id]
        manager_x, manager_bottom = centre_x(manager), manager["y"] + manager["height"]
        reports = {id_: nodes[edges[id_]["source"]] for id_ in ids}
        ids = tuple(sorted(ids, key=lambda id_: (centre_x(reports[id_]), id_)))
        branches = {}
        for id_ in ids:
            if branch := reporting_branch(edges[id_], routes[id_], reports[id_], manager_x, manager_bottom):
                branches[id_] = branch
        missing = [id_ for id_ in ids if id_ not in branches]
        bar_y = {id_: branch.bar_y for id_, branch in branches.items() if branch.bar_y is not None}
        separation = max(bar_y.values()) - min(bar_y.values()) if bar_y else None
        common_bar = not missing and separation is not None and separation <= LINE_MATCH
        groups[manager_id] = ReportingGroup(ids, manager_x, manager_bottom, branches, common_bar)

        evidence = {"manager": manager_id, "routes": ids, "manager_attachment_pt": [manager_x, manager_bottom]}
        check("reporting-branch-shape", manager_id, len(missing), 0, "count",
              {**evidence, "invalid_routes": missing})
        reason = None
        if separation is None or (missing and separation * scale <= ALIGNMENT_TOLERANCE_PX):
            reason = "A complete reporting bar could not be measured"
        check("reporting-bar-split", manager_id, separation * scale if separation is not None else None,
              ALIGNMENT_TOLERANCE_PX, "css-px", {**evidence, "bar_y_pt": bar_y, "separation_pt": separation},
              reason=reason)

        if len(ids) % 2:
            middle = len(ids) // 2
            id_ = ids[middle]
            x = centre_x(reports[id_])
            if any(near(x, centre_x(reports[peer])) for peer in (ids[middle - 1], ids[middle + 1])):
                continue
            branch = branches.get(id_)
            jog = None
            if branch:
                jog = abs(x - manager_x) if branch.bar_y is not None else 0
            check("reporting-central-jog", id_, jog * scale if jog is not None else None,
                  ALIGNMENT_TOLERANCE_PX, "css-px",
                  {**evidence, "report": edges[id_]["source"], "report_x_pt": x, "jog_width_pt": jog},
                  reason=None if branch else "The central reporting route has inconsistent branch geometry")

    return checks, groups
