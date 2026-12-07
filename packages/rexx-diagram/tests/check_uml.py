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


def check_span_appearance(directory):
    for stage, end_x, end_y in (("original", 150, 90), ("moved", 180, 20)):
        model, svg = outputs(directory, "span-appearance-" + stage)
        spans = {span["id"]: span for span in model["spans"]}
        left, top, width, height = map(float, svg.get("viewBox").split())
        require([left, top, width, height] == model["bounds"], "shared span viewBox")
        for id_, style, axis in (("elbow", "elbow", "horizontal"), ("curve", "curved", "vertical"),
                                 ("straight", "straight", "vertical")):
            span = spans[id_]
            group = svg.find(f".//{S}g[@data-span-id='{id_}']")
            drawn = group.find(S + "path")
            path = parse_svg_path(drawn, id_)
            require(span["style"] == style and span["axis"] == axis, "retained span appearance")
            require([list(cmd) for cmd in path] == span["path"], "span path agrees with SVG")
            require([list(cmd[-2:]) for cmd in path] == span["points"], "span points are path endpoints")
            for command in span["path"]:
                for x, y in zip(command[1::2], command[2::2]):
                    require(left < x < left + width and top < y < top + height, "viewBox contains span path")
            if span["label"]:
                text = group.find(S + "text")
                require(text.text == span["label"], "authored span caption")
                equal_point(xy(text), span["label_position"], "span caption is drawn at its reported position")
            if id_ == "elbow":
                require(drawn.get("marker-end") == "url(#arrow-open)" and drawn.get("stroke-dasharray") == "5 4",
                        "styled span keeps its head and line pattern")
        elbow = spans["elbow"]
        end = [end_x + 40, end_y]
        turn = [["L", end[0], 20]] if stage == "original" else []
        require(elbow["path"] == [["M", 80, 20], *turn, ["L", *end]], "horizontal-first elbow and collinear fold")
        require(elbow["caption_offset"] == [225, -70], "explicit offset persists across reroute")
        label = [(80 + end[0]) / 2 + 225, -56]
        equal_point(elbow["label_position"], label, "offset from the horizontal leg's caption baseline")
        require(left + width > label[0] + 60 and top < label[1] - 12, "viewBox contains the shifted caption")
        require(spans["straight"]["path"] == [["M", 80, 30], ["L", end_x, end_y + 5]], "explicit straight span")

        curve = spans["curve"]
        start, cubic = curve["path"]
        require(start == ["M", 60, 40] and cubic[0] == "C" and cubic[-2:] == [end_x, end_y + 25],
                "curve keeps its anchors through movement")
        _, x1, y1, x2, y2, x, y = cubic
        require(x1 == 60 and 40 < y1 < y and y2 == y and 60 < x2 < x, "vertical departure and horizontal arrival tangents")
        midpoint = [(60 + 3 * x1 + 3 * x2 + x) / 8, (40 + 3 * y1 + 3 * y2 + y) / 8 - 6]
        equal_point(curve["label_position"], midpoint, "curve caption follows the visible cubic")
        require("path" not in spans["loop"] and "style" not in spans["loop"], "fixed loop keeps its legacy geometry")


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
    activated = "activations on" in source.splitlines()
    boxes = {box["id"]: box for box in model.get("anchored_boxes", [])}
    expected = {"activation-" + row[1] for row in records if row[0] == "call"} if activated else set()
    require(set(boxes) == expected, "one execution per call in activation mode")
    if boxes:
        paint_order = list(svg.iter())
        box_rects = []
        for box in boxes.values():
            rect = svg.find(f".//{S}rect[@data-box-id='{box['id']}']")
            require(rect is not None, "owned execution rectangle in SVG")
            box_rects.append(paint_order.index(rect))
            for key in ("x", "y", "width", "height"):
                equal_number(float(rect.get(key)), box[key], f"drawn box {key}")
            require(rect.get("fill") == box["fill"] and rect.get("stroke") == box["stroke"], "drawn box palette")
            owner = nodes[box["owner"]]
            equal_point(box["offset"], (box["x"] - owner["x"], box["y"] - owner["y"]), "owner-relative box")
        for span in spans:
            element = svg.find(f".//{S}g[@data-span-id='{span['id']}']")
            layer = paint_order.index(element)
            require(layer < min(box_rects) if span["line"] == "guide" else layer > max(box_rects),
                    "lifelines sit behind executions and arrows in front")

    # Stack entries name the receiving participant and the execution box opened by the call.
    stack = []

    def active_box(participant):
        return next((box for owner, box in reversed(stack) if owner == participant), None)

    def side(participant, box, right):
        return centres[participant] if box is None else box["x"] + (box["width"] if right else 0)

    last_y = max(n["y"] + n["height"] for n in nodes.values())
    for i, span in enumerate(spans):
        group = svg.find(f"{S}g[@data-span-id='{span['id']}']")
        drawn = group.find(S + "path")
        points = span["points"]
        (x1, y1), (x2, y2) = points[0], points[-1]
        require([list(c[-2:]) for c in parse_svg_path(drawn, span["id"])] == span["points"], "actual span endpoints")
        if i < len(ids):
            node = nodes[ids[i]]
            equal_point(span["points"][0], (centres[ids[i]], node["y"] + node["height"]), "lifeline from header")
            require(span["line"] == "guide" and float(drawn.get("opacity")) < 1 and
                    x1 == x2 and y2 > spans[-1]["points"][0][1] and drawn.get("stroke-dasharray") and
                    "marker-end" not in drawn.attrib, "continuous dashed lifeline")
            continue
        kind, event_id, sender, receiver, label = records[i - len(ids)]
        require((span["source"], span["target"], span["label"]) == (sender, receiver, label), "interaction identity")
        origin = active_box(sender)
        if activated and kind == "call":
            box = boxes["activation-" + event_id]
            require(box["owner"] == receiver and box["height"] > 0, "execution belongs to callee")
            equal_number(box["y"], y2, "execution begins on arrival")
            parent = active_box(receiver)
            if parent:
                require(parent["x"] < box["x"] < parent["x"] + parent["width"] < box["x"] + box["width"] and
                        parent["y"] < box["y"] and box["y"] + box["height"] < parent["y"] + parent["height"],
                        "nested execution overlaps its parent sideways and fits within its lifetime")
            else:
                equal_number(box["x"] + box["width"] / 2, centres[receiver], "outer execution centred on lifeline")
            stack.append((receiver, box))
        elif activated:
            owner, box = stack.pop()
            require(owner == sender, "closing execution belongs to replying participant")
            equal_number(box["y"] + box["height"], y1, "execution ends on departure")
        destination = active_box(receiver)
        equal_number(x1, side(sender, origin, centres[sender] <= centres[receiver]), "message leaves exposed side")
        equal_number(x2, side(receiver, destination, centres[receiver] <= centres[sender]), "arrow lands on exposed side")
        require(last_y < y1, "time advances beyond previous arrival")
        last_y = y2
        if sender == receiver:
            require(len(points) == 4 and points[1][1] == y1 and points[2][1] == y2 and
                    points[1][0] == points[2][0] > max(x1, x2) and y2 > y1, "self message turns right and down")
            following = ids.index(sender) + 1
            if following < len(ids):
                require(points[1][0] < centres[ids[following]], "loop stays clear of the next lifeline")
            vx, vy, vw, vh = map(float, svg.attrib["viewBox"].split())
            require(all(vx < x < vx + vw and vy < y < vy + vh for x, y in points),
                    "entire loop fits in the SVG viewBox")
        else:
            require(len(points) == 2 and y1 == y2, "message between participants stays horizontal")
        text = group.find(S + "text")
        require(text.text == label and float(text.get("y")) < y1, "caption above message")
        equal_point(xy(text), span["label_position"], "caption agrees with SVG")
        require(bool(drawn.get("stroke-dasharray")) == (kind == "reply") and
                drawn.get("marker-end") == ("url(#arrow-open)" if kind == "reply" else "url(#arrow)"),
                "call and reply notation")
    require(not stack, "all displayed executions have returned")
    return centres


def main(directory, vm, program):
    check_objects(directory)
    sequence = (directory / "service.sequence").read_text()
    centres = check_sequence(directory, sequence)
    require(centres["api"] < centres["cache"] < centres["database"], "database call crosses Cache's column")
    model, _ = outputs(directory, "sequence")
    ending = [(s["id"], s["source"], s["target"]) for s in model["spans"][-5:]]
    require(ending == [("assemble", "api", "api"), ("populate", "api", "cache"), ("stored", "cache", "api"),
                       ("assembled", "api", "api"), ("response", "api", "client")],
            "API caches the assembled summary during its nested execution and then replies to Client")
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
        # A reentrant call from the left and a third execution on the last lane.
        reentry = """sequence 1
activations on
participant a A
participant b B
call first a b Start
call callback b a Callback
call second a b Reenter
call third b b Assemble a much wider local summary
reply third_done b b Assembled
reply second_done b a Reentered
reply callback_done a b Called back
reply first_done b a Finished
"""
        path.write_text(reentry)
        subprocess.run(command, check=True, capture_output=True, text=True)
        check_sequence(out, reentry)
        legacy = "sequence 1\nparticipant a A\nparticipant b B\ncall one a b Unanswered\ncall local b b Local work\n"
        path.write_text(legacy)
        subprocess.run(command, check=True, capture_output=True, text=True)
        check_sequence(out, legacy)
        prefix = "sequence 1\nactivations on\nparticipant a A\nparticipant b B\n"
        for invalid, line, reason in (
            ("sequence 1\nparticipant a A\ncall invalid a missing Example\n", 3, "unknown participant"),
            (prefix + "reply lost b a Unexpected\n", 5, "no open call"),
            (prefix + "call one a b Start\ncall two a b Out of turn\n", 6, "current callee"),
            (prefix + "call one a b Start\nreply two b b Wrong recipient\n", 6, "does not match call 'one'"),
            (prefix + "call open a b Unanswered\n", 5, "unclosed call 'open'"),
        ):
            path.write_text(invalid)
            failure = subprocess.run(command, capture_output=True, text=True)
            diagnostic = failure.stdout + failure.stderr
            require(failure.returncode != 0 and f"{path}:{line}:" in diagnostic and reason in diagnostic,
                    f"failed interaction identifies source line {line}")
    for stem, shift in (("anchor-original", 0), ("anchor-moved", 20)):
        data, svg = outputs(directory, stem)
        span, loop = data["spans"]
        require(span["points"] == [[40, 80], [220, 80 + shift]], "span follows only the moved owner")
        require(loop["points"] == [[225, 122 + shift], [266, 122 + shift], [266, 140 + shift], [230, 140 + shift]],
                "all loop bends follow the owner")
        box, = data["anchored_boxes"]
        require((box["x"], box["y"], box["width"], box["height"]) == (215, 60 + shift, 10, 162),
                "box follows its owner without resizing")
        _, top, _, height = map(float, svg.attrib["viewBox"].split())
        require(box["y"] + box["height"] < top + height, "viewBox includes the bottom edge of the anchored box")
        run, = data["nodes"][1]["texts"]
        equal_point(run["point"], (220, 20 + shift), "text follows its owner")
        require(svg.find(f".//{S}text[@data-text-id='caption']").text == "B & <C>", "escaped text run")
    check_span_appearance(directory)
    print("RXDIAGRAM_UML_GEOMETRY_OK")


if __name__ == "__main__":
    main(Path(sys.argv[1]), sys.argv[2], sys.argv[3])
