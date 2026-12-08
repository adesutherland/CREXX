"""Recognize narrowly supported box alignment candidates from native relationships."""

from collections import defaultdict
from dataclasses import dataclass
from itertools import combinations, permutations

from diagram_inspector import collection
from diagram_layout_aesthetics import GEOMETRY_TOLERANCE_PT, clear_box_move, excluded_shape, geometry_box
from diagram_scan import line_hits_box


MIN_DISPLAY_DEVIATION_PX = 4
MAX_LOCAL_CONTEXT = 32
MAX_BRANCHES_AT_ANCHOR = 12
TOLERANCE = GEOMETRY_TOLERANCE_PT
ANCHORS = {0: ("left", "top"), 0.5: ("centre", "middle"), 1: ("right", "bottom")}


def centre(box, axis):
    return box.position(axis, 0.5)


def gap(a, b, axis):
    return max(a.position(axis) - b.position(axis, 1), b.position(axis) - a.position(axis, 1))


def noticeable(delta, extent, scale):
    return abs(delta) >= max(2, 0.04 * extent) and abs(delta) * scale >= MIN_DISPLAY_DEVIATION_PX


@dataclass(frozen=True)
class Relationship:
    id: str
    source: str
    kind: tuple


@dataclass(frozen=True)
class Branch:
    first: str
    last: str
    walk: int
    roles: tuple


class AlignmentReview:
    def __init__(self, geometry, scale):
        self.scale = scale
        self.nodes = collection(geometry, "nodes", required=True)
        self.boxes = {id_: geometry_box(id_, node, node.get("shape", "rectangle"))
                      for id_, node in self.nodes.items()}
        self.containers = {id_: geometry_box(id_, frame, "frame")
                           for id_, frame in collection(geometry, "containers").items()}
        self.eligible = {id_: box for id_, box in self.boxes.items()
                         if not excluded_shape(box.shape) and box.shape != "participant"
                         and (box.parent is None or box.parent in self.containers)}
        self.obstacles = defaultdict(list)
        for box in (*self.boxes.values(), *self.containers.values()):
            self.obstacles[box.parent].append(box)
        for id_, mark in collection(geometry, "anchored_boxes").items():
            if mark.get("owner") in self.boxes:
                box = geometry_box(id_, mark, "anchored mark")
                self.obstacles[self.boxes[mark["owner"]].parent].append(box)
        self.links = defaultdict(list)
        self.neighbours = defaultdict(set)
        self.owner_neighbours = defaultdict(set)
        for kind in ("edges", "spans"):
            for id_, record in collection(geometry, kind).items():
                source, target = record.get("source"), record.get("target")
                if source == target or record.get("line") == "guide":
                    continue
                self.owner_neighbours[source].add(target)
                self.owner_neighbours[target].add(source)
                if (source not in self.eligible or target not in self.eligible
                        or self.boxes[source].parent != self.boxes[target].parent):
                    continue
                relationship = Relationship(id_, source, (kind, record.get("line"), record.get("head")))
                self.links[self.key(source, target)].append(relationship)
                self.neighbours[source].add(target)
                self.neighbours[target].add(source)

    @staticmethod
    def key(first, second):
        return tuple(sorted((first, second)))

    def clear(self, a, b, positions=None):
        start = tuple(centre(a, axis) for axis in (0, 1))
        end = tuple(centre(b, axis) for axis in (0, 1))
        return not any(line_hits_box(start, end, (positions or {}).get(box.id, box).bounds)
                       for box in self.obstacles[a.parent] if box.id not in (a.id, b.id))

    def allowed_move_order(self, axis, displacements):
        for order in permutations(sorted(displacements)):
            positions = {}
            for id_ in order:
                node = self.nodes[id_]
                pins = node.get("pin_axes", 3 if node.get("pinned") else 0)
                if pins & (1 << axis):
                    break
                box = self.boxes[id_]
                obstacles = (positions.get(peer.id, peer) for peer in self.obstacles[box.parent])
                moved = clear_box_move(box, axis, displacements[id_], obstacles, self.containers.get(box.parent))
                if moved is None:
                    break
                positions[id_] = moved
            else:
                return order, positions
        return None

    def prompt(self, evidence, axis, reference_ids, node, coordinate, order, displacements, pairs, suggestion,
               *, fraction=0.5):
        deviation = self.boxes[node].position(axis, fraction) - coordinate
        return {
            "kind": "inferred-alignment", "evidence": evidence, "axis": "xy"[axis],
            "anchor": ANCHORS[fraction][axis], "coordinate_pt": coordinate,
            "nodes": [node],
            "reference_nodes": reference_ids,
            "deviations": [{"node": node, "deviation_pt": deviation, "deviation_px": deviation * self.scale}],
            "candidate_moves_pt": [{"id": id_, "dx": displacements[id_] if axis == 0 else 0,
                                    "dy": displacements[id_] if axis == 1 else 0} for id_ in order],
            "relationships": sorted({relationship.id for pair in pairs for relationship in self.links[pair]}),
            "suggestion": suggestion,
        }

    def continuations(self):
        for id_, middle in sorted(self.eligible.items()):
            for axis in (0, 1):
                walk = 1 - axis
                coordinate = centre(middle, axis)
                sides = ([], [])
                for other_id in sorted(self.neighbours[id_]):
                    other = self.boxes[other_id]
                    run = centre(other, walk) - centre(middle, walk)
                    drift = abs(centre(other, axis) - coordinate)
                    extent = min(other.size(axis), middle.size(axis))
                    if (gap(other, middle, walk) > TOLERANCE and drift <= min(0.55 * extent, 0.35 * abs(run))
                            and self.clear(middle, other)):
                        sides[run > 0].append((other, drift, extent))
                if any(len(side) != 1 for side in sides):
                    continue
                first, second = sorted((side[0] for side in sides), key=lambda candidate: candidate[1])
                aligned, aligned_drift, _ = first
                mover, drift, extent = second
                if aligned.shape != mover.shape or aligned_drift > TOLERANCE or not noticeable(drift, extent, self.scale):
                    continue
                anchor_link, mover_link = self.key(aligned.id, id_), self.key(mover.id, id_)
                if {r.kind for r in self.links[anchor_link]} != {r.kind for r in self.links[mover_link]}:
                    continue
                if all(r.source == id_ for pair in (anchor_link, mover_link) for r in self.links[pair]):
                    continue
                displacements = {mover.id: coordinate - centre(mover, axis)}
                result = self.allowed_move_order(axis, displacements)
                if result is None:
                    continue
                order, positions = result
                if self.clear(middle, positions[mover.id], positions):
                    yield self.prompt("connected-continuation", axis, [id_, aligned.id], mover.id, coordinate,
                                      order, displacements, (anchor_link, mover_link),
                                      f"Check whether {mover.id} should continue the alignment through {id_} and {aligned.id}.")

    def branches(self):
        for (a, b), relationships in sorted(self.links.items()):
            first, second = self.boxes[a], self.boxes[b]
            for walk in (0, 1):
                cross = 1 - walk
                start, end = sorted((first, second), key=lambda box: centre(box, walk))
                run = centre(end, walk) - centre(start, walk)
                drift = abs(centre(end, cross) - centre(start, cross))
                extent = min(start.size(cross), end.size(cross))
                if (gap(start, end, walk) <= TOLERANCE or drift > min(0.12 * extent, 0.10 * run)
                        or not self.clear(start, end)):
                    continue
                kinds = {(rel.source == start.id, *rel.kind) for rel in relationships}
                if len(kinds) == 1:
                    yield Branch(start.id, end.id, walk, (start.shape, end.shape, kinds.pop()))

    def local_context(self, branch, *, backward=False):
        """Find a shared neighbourhood within two links of the given branch end."""
        start, end = (branch.last, branch.first) if backward else (branch.first, branch.last)
        reached = {start, end}
        frontier = {start}
        for _ in range(2):
            following = set()
            for id_ in frontier:
                for peer in self.neighbours[id_] - reached:
                    following.add(peer)
                    if len(reached) + len(following) > MAX_LOCAL_CONTEXT:
                        return ()
            frontier = following
            reached.update(following)
        return reached - {end}

    def terminal_end(self, branch):
        """Identify a single terminal, including associations outside the eligible sibling graph."""
        first = len(self.owner_neighbours[branch.first]) == 1
        last = len(self.owner_neighbours[branch.last]) == 1
        if first != last:
            return int(last)
        return None

    def similar(self, left, right, terminal):
        a, b = self.boxes[left.first], self.boxes[left.last]
        c, d = self.boxes[right.first], self.boxes[right.last]
        walk, cross = left.walk, 1 - left.walk
        if len({a.id, b.id, c.id, d.id}) != 4:
            return False
        if any(gap(p, q, cross) <= TOLERANCE for p in (a, b) for q in (c, d)):
            return False
        if any(min(p.size(axis), q.size(axis)) < 0.70 * max(p.size(axis), q.size(axis))
               for p, q in ((a, c), (b, d)) for axis in (0, 1)):
            return False
        left_step, right_step = centre(b, walk) - centre(a, walk), centre(d, walk) - centre(c, walk)
        pitch = min(left_step, right_step)
        if abs(left_step - right_step) > (0.25 if terminal is None else 0.12) * pitch:
            return False
        levels = ((a, c), (b, d))
        near = all(abs(centre(p, walk) - centre(q, walk)) <=
                   min(0.86 * min(p.size(walk), q.size(walk)), 0.60 * pitch) for p, q in levels)
        if terminal is None:
            return near
        if near:
            return False

        offsets, extents = [], []
        for i, (p, q) in enumerate(levels):
            fraction = terminal if i == terminal else 0.5
            delta = p.position(walk, fraction) - q.position(walk, fraction)
            extent = min(p.size(walk), q.size(walk))
            if abs(delta) > min(1.20 * extent, 0.60 * pitch) or not noticeable(delta, extent, self.scale):
                return False
            offsets.append(delta)
            extents.append(extent)
        # Both ends must support one translation, distinct from another full rank.
        return (offsets[0] * offsets[1] > 0
                and abs(offsets[0] - offsets[1]) <= min(0.12 * pitch, 0.15 * min(extents)))

    def matching_branches(self):
        branches = list(self.branches())
        terminal_ends = [self.terminal_end(branch) for branch in branches]
        near_matches = {}
        for terminals_only in (False, True):
            nearby = defaultdict(list)
            for i, branch in enumerate(branches):
                terminal = terminal_ends[i] if terminals_only else None
                # The wider test cannot substitute a different peer for an ordinary near match.
                if terminals_only and (terminal is None or i in near_matches):
                    continue
                for node in self.local_context(branch, backward=terminal == 0):
                    nearby[node, branch.walk, branch.roles, terminal].append(i)
            candidates = {pair for group in nearby.values() if len(group) <= MAX_BRANCHES_AT_ANCHOR
                          for pair in combinations(group, 2)}
            matches = defaultdict(list)
            for i, j in sorted(candidates):
                if self.similar(branches[i], branches[j], terminal_ends[i] if terminals_only else None):
                    matches[i].append(j)
                    matches[j].append(i)
            if not terminals_only:
                near_matches = matches
            for i, peers in sorted(matches.items()):
                if len(peers) == 1 and i < peers[0] and len(matches[peers[0]]) == 1:
                    yield branches[i], branches[peers[0]], terminal_ends[i] if terminals_only else None

    def aligned_support(self, node, axis, excluding):
        reference = self.boxes[node]
        walk = 1 - axis
        return [id_ for id_ in sorted(self.neighbours[node] - excluding)
                if abs(centre(self.boxes[id_], axis) - centre(reference, axis)) <= TOLERANCE
                and gap(self.boxes[id_], reference, walk) > TOLERANCE
                and self.clear(reference, self.boxes[id_])]

    def parallel_branches(self):
        for first, second, terminal in self.matching_branches():
            axis = first.walk
            all_ids = {first.first, first.last, second.first, second.last}
            supports = {id_: self.aligned_support(id_, axis, all_ids) for id_ in all_ids}

            def preference(branch):
                # Prefer independent same-level witnesses, then the first stack on the page.
                return (-len(supports[branch.first]) - len(supports[branch.last]),
                        centre(self.boxes[branch.first], 1 - axis), branch.first)

            reference, mover = sorted((first, second), key=preference)
            rows = ((reference.first, mover.first), (reference.last, mover.last))
            displacements = {}
            for level, (a, b) in enumerate(rows):
                ref, box = self.boxes[a], self.boxes[b]
                fraction = terminal if level == terminal else 0.5
                delta = ref.position(axis, fraction) - box.position(axis, fraction)
                if noticeable(delta, min(ref.size(axis), box.size(axis)), self.scale):
                    displacements[b] = delta
            if not displacements:
                continue
            combined = self.allowed_move_order(axis, displacements)
            if combined is None:
                continue
            order, positions = combined
            moved_first, moved_last = (positions.get(id_, self.boxes[id_]) for id_ in (mover.first, mover.last))
            if not self.clear(moved_first, moved_last, positions):
                continue
            pairs = (self.key(reference.first, reference.last), self.key(mover.first, mover.last))
            if terminal is not None:
                fixed, moved = rows[terminal]
                edge = ANCHORS[terminal][axis]
                suggestion = (f"Check whether the {edge} edges of {moved} and {fixed} should align. "
                              f"The connected branches have a similar offset at both ends. "
                              f"Try the moves together in this order: {', then '.join(order)}.")
                yield self.prompt("parallel-terminal-branches", axis, [fixed], moved,
                                  self.boxes[fixed].position(axis, terminal), order, displacements, pairs,
                                  suggestion, fraction=terminal)
                continue
            for fixed, moved in rows:
                if moved not in displacements:
                    continue
                suggestion = f"Check whether {moved} should share a level with {fixed} in these parallel branches."
                if len(order) > 1:
                    suggestion += f" Try the moves together in this order: {', then '.join(order)}."
                yield self.prompt("parallel-branches", axis, [fixed, *supports[fixed]], moved,
                                  centre(self.boxes[fixed], axis), order, displacements, pairs, suggestion)


def relationship_alignment_warnings(geometry, scale):
    """Return advisory moves supported by repeatable layout and relationship evidence."""
    review = AlignmentReview(geometry, scale)
    return [*review.continuations(), *review.parallel_branches()]
