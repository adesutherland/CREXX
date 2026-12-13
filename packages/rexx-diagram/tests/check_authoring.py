"""Check the Rexx Service drawing against the public SVG and geometry contracts."""

import json
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

from check_connectors import EDGES, parse_svg_path, segments, segment_enters
from check_geometry import CLEARANCE, SVG_NS, equal_number, equal_point, require


def check_drawing(group, node):
    drawing = node["drawing"]
    require(group.get("data-shape") == node["shape"], f"{node['id']}: SVG shape identity")
    for part in ("outline", "detail"):
        path = group.find(f"{SVG_NS}path[@data-part='{part}']")
        commands = drawing[part]
        if not commands:
            require(path is None, "empty detail is omitted")
            continue
        require(path.get("fill") == (drawing["fill"] if part == "outline" else "none") and
                path.get("stroke") == drawing["stroke"], f"{node['id']}: shape paint")
        # Independently transform each local coordinate to the measured world box.
        expected = []
        for op, *values in commands:
            expected.append(op)
            for i, value in enumerate(values):
                require(0 <= value <= 1, "normalized drawing control")
                extent, origin = ("width", "x") if i % 2 == 0 else ("height", "y")
                expected.append(node[origin] + value * node[extent])
        tokens = re.findall(r"[MLCZ]|[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?", path.get("d"))
        require(len(tokens) == len(expected), "SVG drawing has the declared commands")
        for token, wanted in zip(tokens, expected):
            if isinstance(wanted, str):
                require(token == wanted, "shape path command")
            else:
                equal_number(float(token), wanted, "rendered shape coordinate")


def check_case(directory, stem, split):
    data = json.loads((directory / f"{stem}.json").read_text())
    svg = ET.parse(directory / f"{stem}.svg").getroot()
    nodes = {node["id"]: node for node in data["nodes"]}
    edges = {edge["id"]: edge for edge in data["edges"]}
    require(set(edges) == set(EDGES) and len(nodes) == 6, "Service graph")
    require(data["connector_style"] == "rounded" and data["connector_spacing"] == "adaptive", "routing from text")
    require(nodes["api"]["pinned"] and nodes["api"]["pin"] == [166, -90], "original API pin")
    require(nodes["worker"]["parent"] == nodes["cache"]["parent"] == "service", "Service children")
    equal_number(nodes["worker"]["y"] - nodes["cache"]["y"] - nodes["cache"]["height"], 36, "Cache gap")
    theme = data["theme"]
    require(svg.find(f"{SVG_NS}rect[@data-part='canvas']").get("fill") == theme["canvas"], "canvas colour")
    frame = svg.find(f"{SVG_NS}g[@data-id='service']/{SVG_NS}rect")
    require((frame.get("fill"), frame.get("stroke")) == (theme["frame_fill"], theme["frame_stroke"]), "frame paint")
    marker = svg.find(f".//{SVG_NS}marker[@id='arrow']")
    require(marker.get("refX") == "8" and marker.find(SVG_NS + "path").get("fill") == theme["connector"],
            "arrow tip aligned with endpoint and painted like the route")
    for node in nodes.values():
        group = svg.find(f"{SVG_NS}g[@data-id='{node['id']}']")
        check_drawing(group, node)
        label = group.find(SVG_NS + "text")
        require(label.text == node["label"] and label.get("fill") == theme["text"], "label and paint")
    db = nodes["db"]
    require(db["shape"] == "cylinder" and all(nodes[key]["shape"] == "rectangle" for key in nodes if key != "db"),
            "registered Rexx shapes")
    draw = db["drawing"]
    require(any(c[0] == "C" for c in draw["detail"]) and draw["outline"][-1] == ["Z"], "visible rim and closed body")
    # Locate a straight segment of the cylinder outline at its west edge, including implicit closure.
    west = []
    start = previous = None
    for op, *v in draw["outline"]:
        end = start if op == "Z" else v[-2:]
        if op in ("L", "Z") and previous[0] == end[0] == 0:
            west.append(sorted((previous[1], end[1])))
        if op == "M":
            start = end
        previous = end
    for name, edge in edges.items():
        source, source_port, target, target_port = EDGES[name]
        if target == "db" and split:
            target_port = "from-" + source
        require((edge["source"], edge["source_port"], edge["target"], edge["target_port"]) ==
                (source, source_port, target, target_port), f"{name}: declared endpoints")
        path = svg.find(f"{SVG_NS}path[@data-id='{name}']")
        require(path.get("marker-end") == "url(#arrow)" and path.get("stroke") == theme["connector"], "visible arrow")
        require(edge["style"] == "default" and edge["stroke"] == theme["connector"], "resolved arrow paint")
        commands = parse_svg_path(path, name)
        require([list(c) for c in commands] == edge["path"], f"{name}: drawn and reported paths agree")
        equal_point(list(commands[0][1:]), nodes[source]["ports"][source_port], "source attachment")
        equal_point(list(commands[-1][-2:]), nodes[target]["ports"][target_port], "arrow tip")
        for key, obstacle in nodes.items():
            if key not in (source, target):
                box = tuple(obstacle[k] for k in ("x", "y", "width", "height"))
                require(all(not segment_enters(s, box, CLEARANCE) for s in segments(commands)), f"{name}: clear of {key}")
        if target == "db":
            fraction = {"west": 0.5, "from-cache": 0.25, "from-worker": 0.75}[target_port]
            require(any(lo < fraction < hi for lo, hi in west), "port lies on straight cylinder wall")
            tip = edge["points"][-1]
            equal_point(tip, (db["x"], db["y"] + fraction * db["height"]), f"{name}: actual wall contact")
            previous_point = edge["points"][-2]
            require(previous_point[0] < tip[0] and previous_point[1] == tip[1], "west approach")
    return data


def main(directory):
    shared = check_case(directory, "service-shared", False)
    day = check_case(directory, "service-daylight", True)
    night = check_case(directory, "service-midnight", True)
    require(shared["nodes"] == day["nodes"] and shared["containers"] == day["containers"], "fixed port comparison")
    for edge, other in zip(day["edges"], night["edges"]):
        require({key: value for key, value in edge.items() if key != "stroke"} ==
                {key: value for key, value in other.items() if key != "stroke"}, "palette preserves routes")
    require(day["containers"] == night["containers"], "palette preserves frames")
    require(day["theme"] != night["theme"], "distinct canvas, frame and connector palettes")
    for node, other in zip(day["nodes"], night["nodes"]):
        require({k: v for k, v in node.items() if k != "drawing"} ==
                {k: v for k, v in other.items() if k != "drawing"}, "palette preserves measured nodes and ports")
        for part in ("outline", "detail"):
            require(node["drawing"][part] == other["drawing"][part], "palette preserves drawn shape")
    print("RXDIAGRAM_AUTHORING_GEOMETRY_OK")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
