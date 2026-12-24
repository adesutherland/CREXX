"""Recognize native timing strokes that meet at an intended joint."""

from collections import defaultdict
from math import isclose


def timing_stroke_attachments(nodes, routes):
    strokes = {
        id_: route.parts[0] for id_, route in routes.items()
        if route.source == route.target and not route.dashed
        and len(route.parts) == 1 and len(route.parts[0]) == 2
    }
    plateaux = {}
    ends = defaultdict(list)
    for id_, (start, end) in strokes.items():
        owner = routes[id_].source
        if (owner in nodes and nodes[owner].get("shape") == "timing-lifeline" and routes[id_].head == "none"
                and not id_.startswith("uml-") and start[1] == end[1] and start[0] < end[0]):
            plateaux[id_] = (owner, start)
            ends[owner, end].append(id_)

    tick_labels = {
        owner: {run["id"]: run["point"][0] for run in node.get("texts", [])}
        for owner, node in nodes.items() if node.get("shape") == "timing-axis"
    }
    attachments = defaultdict(list)
    for id_, (start, end) in strokes.items():
        if start[0] != end[0] or start == end or routes[id_].head != "none":
            continue
        owner = routes[id_].source
        if id_.startswith("uml-step-"):
            after = id_.removeprefix("uml-step-")
            before = ends.get((owner, start), [])
            if len(before) == 1 and plateaux.get(after) == (owner, end):
                attachments[id_].extend((before[0], after))
                attachments[before[0]].append(id_)
                attachments[after].append(id_)
        elif id_.startswith("uml-tick-") and id_ in tick_labels.get(owner, {}):
            axis = f"uml-axis-{owner}"
            if axis not in strokes or routes[axis].source != owner or routes[axis].head != "open":
                continue
            left, right = strokes[axis]
            label_x = tick_labels[owner][id_]
            if (left[1] == right[1] == start[1] < end[1] and left[0] <= start[0] <= right[0]
                    and isclose(label_x, start[0], abs_tol=1e-6, rel_tol=0)):
                attachments[id_].append(axis)
                attachments[axis].append(id_)
    return dict(attachments)
