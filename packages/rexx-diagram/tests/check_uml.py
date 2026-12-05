"""Compare the UML source records with the rendered text, links and timeline."""

import json
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

from check_connectors import parse_svg_path
from check_geometry import SVG_NS as S, equal_number, equal_point, require


def outputs(directory, name):
    return json.loads((directory / f"{name}.json").read_text()), ET.parse(directory / f"{name}.svg").getroot()


def xy(element):
    return [float(element.get(key)) for key in ("x", "y")]


def check_objects(directory):
    model, svg = outputs(directory, "objects")
    require(model["layout"]["algorithm"] == "dot", "object diagram uses automatic placement")
    nodes = {n["id"]: n for n in model["nodes"]}
    edges = {e["id"]: e for e in model["edges"]}
    for line in (directory / "service.objects").read_text().splitlines():
        if line.startswith("node "):
            _, id_, _, _, spec = line.split(maxsplit=4)
            node = nodes[id_]
            group = svg.find(f"{S}g[@data-id='{id_}']")
            labels = [item.strip() for item in spec.split("|")]
            require(node["label"] == labels[0], "instance identity")
            require([r["text"] for r in node["texts"]] == labels, "instance heading and slot values")
            divider = node["drawing"]["detail"]
            require(len(divider) == 2 and divider[0][0] == "M" and divider[1][0] == "L" and
                    divider[0][1] == 0 and divider[1][1] == 1 and divider[0][2] == divider[1][2], "compartment divider")
            last_y = -1
            for i, run in enumerate(node["texts"]):
                drawn = group.find(f".//{S}text[@data-text-id='{run['id']}']")
                require(drawn.text == labels[i] and (drawn.get("text-decoration") == "underline") == (i == 0),
                        "only the instance heading is underlined")
                x, y = run["anchor"]
                require(y > last_y and ((y < divider[0][2]) if i == 0 else (y > divider[0][2])), "slot order")
                last_y = y
                equal_point(run["point"], (node["x"] + x * node["width"], node["y"] + y * node["height"]), "owned text")
                equal_point(xy(drawn), run["point"], "drawn text")
        elif line.startswith("edge "):
            _, id_, start, port, end, end_port = line.split()
            edge = edges[id_]
            drawn = svg.find(f"{S}path[@data-id='{id_}']")
            require(edge["head"] == "none" and "marker-end" not in drawn.attrib, "plain instance link")
            commands = parse_svg_path(drawn, id_)
            equal_point(list(commands[0][-2:]), nodes[start]["ports"][port], "link source")
            equal_point(list(commands[-1][-2:]), nodes[end]["ports"][end_port], "link target")
    require(len(nodes) == 4 and len(edges) == 4, "four Service objects and links")


def check_sequence(directory, source):
    model, svg = outputs(directory, "sequence")
    records = [s.split(maxsplit=4) for s in source.splitlines() if s.startswith(("call ", "reply "))]
    ids = [s.split()[1] for s in source.splitlines() if s.startswith("participant ")]
    nodes = {n["id"]: n for n in model["nodes"]}
    centres = {id_: nodes[id_]["x"] + nodes[id_]["width"] / 2 for id_ in ids}
    require(list(nodes) == ids and sorted(centres.values()) == list(centres.values()), "participant column order")
    spans = model["spans"]
    require([s["id"] for s in spans] == ["lifeline-" + i for i in ids] + [r[1] for r in records], "authored timeline order")
    last_y = max(n["y"] + n["height"] for n in nodes.values())
    for i, span in enumerate(spans):
        group = svg.find(f"{S}g[@data-span-id='{span['id']}']")
        drawn = group.find(S + "path")
        (x1, y1), (x2, y2) = span["points"]
        require([list(c[-2:]) for c in parse_svg_path(drawn, span["id"])] == span["points"], "actual span endpoints")
        if i < len(ids):
            node = nodes[ids[i]]
            equal_point(span["points"][0], (centres[ids[i]], node["y"] + node["height"]), "lifeline from header")
            require(span["line"] == "guide" and float(drawn.get("opacity")) < 1 and
                    x1 == x2 and y2 > spans[-1]["points"][0][1] and drawn.get("stroke-dasharray") and
                    "marker-end" not in drawn.attrib, "continuous dashed lifeline")
            continue
        kind, _, sender, receiver, label = records[i - len(ids)]
        require((span["source"], span["target"], span["label"]) == (sender, receiver, label), "interaction identity")
        equal_number(x1, centres[sender], "message from sender")
        equal_number(x2, centres[receiver], "message to receiver")
        require(y1 == y2 and y1 > last_y, "strictly increasing horizontal time rows")
        last_y = y1
        text = group.find(S + "text")
        require(text.text == label and float(text.get("y")) < y1, "caption above message")
        equal_point(xy(text), span["label_position"], "caption agrees with SVG")
        require(bool(drawn.get("stroke-dasharray")) == (kind == "reply") and
                drawn.get("marker-end") == ("url(#arrow-open)" if kind == "reply" else "url(#arrow)"),
                "call and reply notation")
    return centres


def main(directory, vm, program):
    check_objects(directory)
    sequence = (directory / "service.sequence").read_text()
    centres = check_sequence(directory, sequence)
    require(centres["api"] < centres["cache"] < centres["database"], "database call crosses Cache's column")
    with tempfile.TemporaryDirectory() as scratch:
        out = Path(scratch)
        path = out / "edited.sequence"
        changed = sequence.replace("Look up summary", "Look up the latest available summary for this account")
        # Swap the two complete call/reply pairs to change chronology while preserving individual IDs.
        lines = changed.splitlines()
        start = next(i for i, line in enumerate(lines) if line.startswith("call lookup "))
        lines[start:start + 4] = lines[start + 2:start + 4] + lines[start:start + 2]
        changed = "\n".join(lines)
        path.write_text(changed)
        command = [vm, program, "-a", str(out), str(path)]
        subprocess.run(command, check=True, capture_output=True, text=True)
        widened = check_sequence(out, changed)
        require(widened["cache"] - widened["api"] > centres["cache"] - centres["api"], "caption widens its lanes")
        path.write_text("sequence 1\nparticipant a A\ncall invalid a missing Example\n")
        failure = subprocess.run(command, capture_output=True, text=True)
        require(failure.returncode != 0 and ":3:" in failure.stdout + failure.stderr, "invalid participant identifies its line")
    for stem, shift in (("anchor-original", 0), ("anchor-moved", 20)):
        data, svg = outputs(directory, stem)
        span, = data["spans"]
        require(span["points"] == [[40, 80], [220, 80 + shift]], "span follows only the moved owner")
        run, = data["nodes"][1]["texts"]
        equal_point(run["point"], (220, 20 + shift), "text follows its owner")
        require(svg.find(f".//{S}text[@data-text-id='caption']").text == "B & <C>", "escaped text run")
    print("RXDIAGRAM_UML_GEOMETRY_OK")


if __name__ == "__main__":
    main(Path(sys.argv[1]), sys.argv[2], sys.argv[3])
