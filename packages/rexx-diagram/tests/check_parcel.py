"""Check the three parcel drawings as successive edits to the same business graph."""

import sys
import xml.etree.ElementTree as ET
from pathlib import Path

from check_connectors import parse_json_path, parse_svg_path, read_geometry, segment_enters, segments
from check_geometry import SVG_NS, equal_point, require


DEPENDENCIES = {
    "checkout": ("intake",),
    "intake": ("stock", "pay", "fraud"),
    "stock": ("release",),
    "pay": ("release",),
    "fraud": ("release",),
    "release": ("pick", "carrier", "ledger"),
    "pick": ("pack",),
    "pack": ("dispatch",),
    "carrier": ("dispatch",),
    "dispatch": ("notify", "ledger"),
}
EDGES = {f"{source}-{target}": (source, target)
         for source, targets in DEPENDENCIES.items() for target in targets}


def load(directory, stage):
    model = read_geometry(directory, stage)
    svg = ET.parse(directory / f"{stage}.svg").getroot()
    nodes = {node["id"]: node for node in model["nodes"]}
    edges = {edge["id"]: edge for edge in model["edges"]}
    paths = {p.get("data-id"): p for p in svg.findall(f"{SVG_NS}path[@data-id]")}
    require(len(nodes) == len(model["nodes"]) == 12 and set(nodes) == set(DEPENDENCIES) | {"notify", "ledger"},
            f"{stage}: all twelve business steps")
    require(len(model["edges"]) == len(edges) and edges.keys() == paths.keys() == EDGES.keys(),
            f"{stage}: fifteen directed transfers survive the edit")
    rectangles = {key: tuple(node[field] for field in ("x", "y", "width", "height"))
                  for key, node in nodes.items()}
    for key, (source, target) in EDGES.items():
        edge, path = edges[key], paths[key]
        require((edge["source"], edge["target"]) == (source, target) and path.get("marker-end"),
                f"{stage}: owner and arrow direction of {key}")
        commands = parse_svg_path(path, key)
        require(commands == parse_json_path(edge["path"], key), f"{stage}: measured the visible path for {key}")
        equal_point(list(commands[0][-2:]), nodes[source]["ports"][edge["source_port"]], f"{key} departure")
        equal_point(list(commands[-1][-2:]), nodes[target]["ports"][edge["target_port"]], f"{key} arrival")
        for span in segments(commands):
            for owner, box in rectangles.items():
                if owner not in (source, target):
                    require(not segment_enters(span, box, 0), f"{stage}: {key} enters unrelated {owner}")
    return model, nodes, edges


def check(directory):
    stages = [load(directory, stage) for stage in ("automatic", "lanes", "ports")]
    first, middle, last = stages
    require(first[0]["layout"]["algorithm"] == "dot", "the first drawing uses automatic dot placement")
    for model, nodes, edges in stages[1:]:
        for field in ("theme", "connector_style", "connector_spacing"):
            require(model[field] == first[0][field], f"{field} held fixed throughout the example")
        for key, node in nodes.items():
            for field in ("label", "width", "height", "shape", "drawing"):
                require(node.get(field) == first[1][key].get(field), f"{key}: fixed {field}")
    require(any((node["x"], node["y"]) != (middle[1][key]["x"], middle[1][key]["y"])
                for key, node in first[1].items()), "the lane edit actually moves nodes")
    require(middle[0]["bounds"][2] < first[0]["bounds"][2], "folding produces a narrower drawing")
    for key, edge in first[2].items():
        require(all(edge[flag] == middle[2][key][flag] for flag in ("source_port", "target_port")),
                f"{key}: the placement edit preserves port selections")
    require(middle[1] == last[1], "the port edit holds every node and declared port fixed")
    for field in ("bend_count", "route_length"):
        require(last[0]["layout"]["metrics"][field] < middle[0]["layout"]["metrics"][field],
                f"choosing ports reduces {field} on the folded layout")
    for field, owner in (("source", "intake"), ("target", "release")):
        for (_, _, edges), expected in zip(stages, (1, 1, 3)):
            ends = {tuple(edge["path"][0 if field == "source" else -1][-2:])
                    for edge in edges.values() if edge[field] == owner}
            require(len(ends) == expected, f"{owner}: expected {expected} distinct drawn {field} points")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
    print("RXDIAGRAM_PARCEL_GEOMETRY_OK")
