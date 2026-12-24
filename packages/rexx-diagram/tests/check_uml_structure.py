"""Check semantic relationships and drawn notation through the Rexx consumer."""
import json
import math
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path


EXAMPLES = {
    "class": {"member", "loan", "copy", "student"},
    "component": {"kiosk", "lending", "service", "lookup", "catalogue"},
    "composite-structure": {"ui", "scanner", "control", "printer"},
    "deployment": {"kiosk", "runtime", "database"},
    "package": {"self-check", "circulation", "catalogue", "staff"},
    "profile": {"circulation", "policy", "time", "operation", "record", "class"},
}

SVG = {"svg": "http://www.w3.org/2000/svg"}


def execute(vm, program, source, output, error=None):
    output.mkdir(parents=True, exist_ok=True)
    result = subprocess.run(
        [vm, program, "-a", source, output],
        check=False,
        capture_output=True,
        text=True,
        timeout=30,
    )
    if error is None:
        assert result.returncode == 0 and "RXDIAGRAM_UML_OK" in result.stdout, result
    else:
        assert result.returncode == 1 and f"{source}:{error}" in result.stdout, result
        assert "RXDIAGRAM_UML_OK" not in result.stdout
        assert not list(output.iterdir()), output


def read_render(output):
    return (
        json.loads((output / "diagram.json").read_text(encoding="utf-8")),
        ET.parse(output / "diagram.svg").getroot(),
    )


def node_text(node):
    return {text["id"]: text["text"] for text in node["texts"]}


def relation(spans, svg, name, source, target, line="solid", head="none", label=""):
    span = spans[name]
    assert (span["source"], span["target"], span["line"], span["head"], span["label"]) == (
        source, target, line, head, label
    ), span
    group = svg.find(f".//svg:g[@data-span-id='{name}']", SVG)
    path = group.find("svg:path", SVG)
    assert (path.get("stroke-dasharray") is not None) == (line == "dashed"), name
    markers = {"open": "url(#arrow-open)", "filled": "url(#arrow)", "none": None}
    assert path.get("marker-end") == markers[head], name
    if label:
        assert group.findtext("svg:text", namespaces=SVG) == label, name


def triangle(spans, relation_id, tip):
    left, base, right = (spans[f"{relation_id}/tip-{part}"] for part in ("left", "base", "right"))
    assert all(part["line"] == "solid" and part["head"] == "none" for part in (left, base, right))
    assert left["points"][0] == right["points"][1] == tip
    assert left["points"][1] == base["points"][0]
    assert right["points"][0] == base["points"][1]
    midpoint = [sum(axis) / 2 for axis in zip(*base["points"])]
    assert all(
        math.isclose(x, y, abs_tol=1e-6)
        for x, y in zip(spans[relation_id]["points"][-1], midpoint)
    ), relation_id


def check_example(kind, output):
    geometry, svg = read_render(output)
    nodes = {node["id"]: node for node in geometry["nodes"]}
    spans = {span["id"]: span for span in geometry["spans"]}
    assert set(nodes) == EXAMPLES[kind]
    assert geometry["layout"]["algorithm"] == f"rexx-uml-{kind}"
    assert all(svg.find(f".//svg:g[@data-id='{id}'][@data-shape='{node['shape']}']", SVG) is not None
               for id, node in nodes.items())
    if kind == "class":
        assert nodes["member"]["shape"] == "uml-class"
        assert node_text(nodes["member"]) == {
            "heading": "Member",
            "attribute-1": "- cardNumber : String",
            "attribute-2": "- expiresOn : Date",
            "operation-1": "+ canBorrow() : Boolean",
        }
        assert [part[0] for part in nodes["member"]["drawing"]["detail"]] == ["M", "L", "M", "L"]
        relation(spans, svg, "takes-loan", "member", "loan", label="borrows through")
        relation(spans, svg, "identifies-copy", "loan", "copy", label="records")
        relation(spans, svg, "student-member", "student", "member")
        member = nodes["member"]
        triangle(spans, "student-member", [member["x"] + member["width"] / 2, member["y"] + member["height"]])
    elif kind == "component":
        assert nodes["kiosk"]["shape"] == "uml-component"
        assert node_text(nodes["lending"])["keyword"] == "«interface»"
        assert [part[0] for part in nodes["kiosk"]["drawing"]["detail"]].count("Z") == 2
        relation(spans, svg, "kiosk-lending", "kiosk", "lending", "dashed", "open", "«use»")
        relation(spans, svg, "service-lending", "service", "lending", "dashed")
        lending = nodes["lending"]
        triangle(spans, "service-lending", [lending["x"] + lending["width"], lending["y"] + lending["height"] / 2])
        relation(spans, svg, "service-lookup", "service", "lookup", "dashed", "open", "«use»")
        relation(spans, svg, "catalogue-lookup", "catalogue", "lookup", "dashed")
        lookup = nodes["lookup"]
        triangle(spans, "catalogue-lookup", [lookup["x"] + lookup["width"], lookup["y"] + lookup["height"] / 2])
    elif kind == "composite-structure":
        frame, = geometry["containers"]
        assert frame["id"] == "station" and frame["label"] == "Self-check station"
        for part in nodes.values():
            assert part["parent"] == frame["id"] and part["shape"] == "uml-part"
            assert frame["x"] < part["x"] < part["x"] + part["width"] < frame["x"] + frame["width"]
            assert frame["y"] < part["y"] < part["y"] + part["height"] < frame["y"] + frame["height"]
        relation(spans, svg, "checkout", "ui", "control", label="request")
        relation(spans, svg, "scan", "scanner", "ui", label="scanned code")
        relation(spans, svg, "receipt", "control", "printer", label="receipt")
    elif kind == "deployment":
        assert nodes["kiosk"]["shape"] == "uml-device"
        assert nodes["runtime"]["shape"] == "uml-environment"
        assert node_text(nodes["runtime"]) == {
            "keyword": "«executionEnvironment»",
            "heading": "Circulation runtime",
            "artifact-1": "lending-api.rxbin",
        }
        assert len(nodes["kiosk"]["drawing"]["outline"]) == 7
        relation(spans, svg, "kiosk-runtime", "kiosk", "runtime", label="HTTPS")
        relation(spans, svg, "runtime-database", "runtime", "database", label="TLS / PostgreSQL")
    elif kind == "package":
        assert all(node["shape"] == "uml-package" for node in nodes.values())
        assert len(nodes["circulation"]["drawing"]["outline"]) == 7
        relation(spans, svg, "self-check-circulation", "self-check", "circulation", "dashed", "open", "«import»")
        relation(spans, svg, "circulation-catalogue", "circulation", "catalogue", "dashed", "open", "«access»")
        relation(spans, svg, "staff-circulation", "staff", "circulation", "dashed", "open", "«import»")
    else:
        assert nodes["policy"]["shape"] == "uml-profile"
        assert node_text(nodes["policy"])["keyword"] == "«profile»"
        assert node_text(nodes["time"]) == {
            "keyword": "«stereotype»",
            "heading": "LendingPolicy::TimeBound",
            "tag-1": "maxDays : Integer",
        }
        assert node_text(nodes["operation"])["keyword"] == "«metaclass»"
        assert len(nodes["policy"]["drawing"]["outline"]) == 7
        relation(spans, svg, "apply-lending-policy", "circulation", "policy", "dashed", "open", "«apply»")
        relation(spans, svg, "bound-operation", "time", "operation", head="filled")
        relation(spans, svg, "retain-class", "record", "class", head="filled")
    return geometry


def check_interface_arrivals(vm, program, scratch):
    declarations = """diagram 1 component
interface api 400 400 Cluster API
component upper 0 0 Upper
component middle -150 100 Middle
component peer -500 100 Peer
component lower 650 800 Lower
component left 100 800 Left
"""
    relationships = [
        "usage top upper east api west",
        "realization a-peer peer east api west",
        "usage z-middle middle east api west",
        "realization right lower north api south",
        "usage leftward left north api south",
    ]
    for index, order in enumerate((relationships, reversed(relationships))):
        source = scratch / f"interface-{index}.diagram"
        source.write_text(declarations + "\n".join(order) + "\n", encoding="utf-8")
        output = scratch / f"interface-{index}"
        execute(vm, program, source, output)
        geometry, _ = read_render(output)
        spans = {span["id"]: span for span in geometry["spans"]}
        api = next(node for node in geometry["nodes"] if node["id"] == "api")
        x, y, w, h = (api[key] for key in ("x", "y", "width", "height"))
        # Upper source first, then the two sources at equal height sorted by relationship ID.
        assert spans["top"]["points"][-1] == [x, y + h / 4]
        triangle(spans, "a-peer", [x, y + h / 2])
        assert spans["z-middle"]["points"][-1] == [x, y + 3 * h / 4]
        assert spans["leftward"]["points"][-1] == [x + w / 3, y + h]
        triangle(spans, "right", [x + 2 * w / 3, y + h])


def check_explicit_arrivals(vm, program, scratch):
    source = scratch / "ports.diagram"
    declarations = ("diagram 1 component\ninterface api 400 400 API\ncomponent a 20 0 A\n"
                    "component b 250 0 B\ncomponent c 500 0 C\n")
    rows = ["usage left a south api north", "usage middle b south api north", "usage right c south api north",
            "realization quarter a south api north@25", "usage half b south api north@50 north@70",
            "usage near c south api north@40"]
    for idx, order in enumerate((rows, reversed(rows))):
        source.write_text(declarations + "\n".join(order) + "\n", encoding="utf-8")
        dest = scratch / f"ports-render-{idx}"
        execute(vm, program, source, dest)
        model, _ = read_render(dest)
        api = next(n for n in model["nodes"] if n["id"] == "api")
        spans = {span["id"]: span for span in model["spans"]}
        for id_, f in (("left", .125), ("middle", .45), ("right", .75), ("half", .5), ("near", .4)):
            x, y = spans[id_]["points"][-1]
            assert math.isclose(x, api["x"] + api["width"] * f) and y == api["y"]
        triangle(spans, "quarter", [api["x"] + api["width"] * .25, api["y"]])
        assert spans["half"]["label"].endswith("north@70")
    source.write_text(declarations + "usage u a south api north@15\nrealization v c south api north@15\n")
    execute(vm, program, source, scratch / "duplicate-percent", "7: duplicate target arrival 'north@15' on 'api'")
    for token in ("south@0", "south@100", "south@-5", "south@x"):
        prefix = "usage u a south api "
        source.write_text(declarations + prefix + token + "\n")
        execute(vm, program, source, scratch / f"invalid-{token}", f"6:{len(prefix)+1}: ")


def check_caption_offsets(vm, program, scratch):
    header = "diagram 1 component\n"
    declarations = (
        "component a 0 0 Client\ninterface api 400 0 API\n"
        "usage caption-offset a east api west@25\n"
        "realization provided a east api west@75 caption-offset documentation\n"
        "realization unlabelled a east api north\n"
    )
    source = scratch / "captions.uml"
    source.write_text(header + declarations, encoding="utf-8")
    output = scratch / "captions-original"
    execute(vm, program, source, output)
    original, original_svg = read_render(output)
    source.write_text(
        header + "caption-offset caption-offset 24 -12\n" + declarations + "caption-offset provided -8 16\n",
        encoding="utf-8",
    )
    output = scratch / "captions-moved"
    execute(vm, program, source, output)
    moved, moved_svg = read_render(output)
    assert moved["nodes"] == original["nodes"]
    offsets = {"caption-offset": (24, -12), "provided": (-8, 16)}
    assert [span["id"] for span in moved["spans"]] == [span["id"] for span in original["spans"]]
    for before, after in zip(original["spans"], moved["spans"]):
        identifier = before["id"]
        if identifier not in offsets:
            assert after == before, identifier
            continue
        dx, dy = offsets[identifier]
        x, y = before["label_position"]
        assert after == {**before, "caption_offset": [dx, dy], "label_position": [x + dx, y + dy]}, identifier
        selector = f".//svg:g[@data-span-id='{identifier}']"
        before_group = original_svg.find(selector, SVG)
        after_group = moved_svg.find(selector, SVG)
        assert after_group.find("svg:path", SVG).attrib == before_group.find("svg:path", SVG).attrib
        caption = after_group.find("svg:text", SVG)
        assert [float(caption.get(axis)) for axis in ("x", "y")] == [x + dx, y + dy]
        assert caption.text == {"caption-offset": "«use»", "provided": "caption-offset documentation"}[identifier]

    cases = {
        "duplicate": ("caption-offset provided 1 0\ncaption-offset provided 2 0\n",
                      "8: duplicate caption-offset for 'provided'"),
        "unknown": ("caption-offset api 0 1\n", "7: unknown relationship 'api'"),
        "unlabelled": ("caption-offset unlabelled 1 0\n", "7: relationship 'unlabelled' has no caption"),
        "generated-mark": ("caption-offset provided/tip-left 1 0\n", "7:16: "),
        "too-wide": ("caption-offset provided -10000 0\n", "7:25: "),
        "decimal": ("caption-offset provided 0 2.5\n", "7:27: "),
    }
    for name, (tail, error) in cases.items():
        source.write_text(header + declarations + tail, encoding="utf-8")
        execute(vm, program, source, scratch / f"caption-{name}", error)


def check_alternate_inputs(vm, program, scratch, original):
    operation = "+ recordReturnWithCondition(condition : String)"
    changed = scratch / "changed.uml"
    changed.write_text(
        f"uml 1 class\n"
        f"association records-renewal loan east renewal west records renewal\n"
        f"operation loan {operation}\n"
        f"class loan 0 0 Loan\n"
        f"class renewal 550 0 Renewal\n"
        f"attribute renewal - extraDays : Integer\n",
        encoding="utf-8",
    )
    output = scratch / "changed"
    execute(vm, program, changed, output)
    geometry, svg = read_render(output)
    nodes = {node["id"]: node for node in geometry["nodes"]}
    spans = {span["id"]: span for span in geometry["spans"]}
    original_loan = next(node for node in original["nodes"] if node["id"] == "loan")
    assert set(nodes) == {"loan", "renewal"}
    assert nodes["loan"]["width"] > original_loan["width"]
    assert node_text(nodes["loan"])["operation-1"] == operation
    assert nodes["renewal"]["x"] == 550
    relation(spans, svg, "records-renewal", "loan", "renewal", label="records renewal")
    assert spans["records-renewal"]["points"][1][0] == 550

    automatic = scratch / "automatic.uml"
    automatic.write_text(
        "uml 1 class\nlayout auto\n"
        "class extended StaffRenewal\nclass renewal Renewal\nclass loan Loan\n"
        "attribute renewal - extraDays : Integer\n"
        "generalization staff-renewal extended renewal\n"
        "association records-renewal loan renewal records renewal\n",
        encoding="utf-8",
    )
    output = scratch / "automatic"
    execute(vm, program, automatic, output)
    geometry, svg = read_render(output)
    nodes = {node["id"]: node for node in geometry["nodes"]}
    spans = {span["id"]: span for span in geometry["spans"]}
    assert geometry["layout"]["algorithm"] == "rexx-uml-class-dot"
    assert not geometry["edges"], "placement edges must not appear in the drawing"
    loan, renewal, extended = (nodes[name] for name in ("loan", "renewal", "extended"))
    assert loan["x"] + loan["width"] < renewal["x"]
    assert renewal["x"] + renewal["width"] < extended["x"]
    relation(spans, svg, "records-renewal", "loan", "renewal", label="records renewal")
    start, end = spans["records-renewal"]["points"]
    assert math.isclose(start[0], loan["x"] + loan["width"]) and loan["y"] < start[1] < loan["y"] + loan["height"]
    assert math.isclose(end[0], renewal["x"]) and renewal["y"] < end[1] < renewal["y"] + renewal["height"]
    relation(spans, svg, "staff-renewal", "extended", "renewal")
    tip = spans["staff-renewal/tip-left"]["points"][0]
    assert math.isclose(tip[0], renewal["x"] + renewal["width"]) and renewal["y"] < tip[1] < renewal["y"] + renewal["height"]
    triangle(spans, "staff-renewal", tip)

    cases = {
        "wrong-kind": (
            "uml 1 package\nclass copy 0 0 BookCopy\n",
            "2:1: unexpected 'class'",
        ),
        "wrong-endpoints": (
            "uml 1 component\ncomponent kiosk 0 0 Kiosk\ninterface api 300 0 ILending\n"
            "realization backwards api west kiosk east\n",
            "4: invalid realization endpoints",
        ),
        "wrong-owner": (
            "uml 1 composite-structure\nstructure branch Branch\nstructure town Town\n"
            "part a 0 0 branch a : Panel\npart b 300 0 town b : Scanner\n"
            "connector cross-owner a east b west\n",
            "6: connector endpoints must belong to the same structure",
        ),
        "late-layout": (
            "uml 1 class\nclass loan 0 0 Loan\nlayout auto\n",
            "3:1: unexpected 'layout'",
        ),
    }
    for name, (source, error) in cases.items():
        invalid = scratch / f"{name}.uml"
        invalid.write_text(source, encoding="utf-8")
        execute(vm, program, invalid, scratch / name, error)


def main(vm, program, examples, output):
    examples, output = Path(examples), Path(output)
    geometries = {}
    for kind in EXAMPLES:
        destination = output / kind
        if not all((destination / f"diagram.{suffix}").is_file() for suffix in ("svg", "json")):
            execute(vm, program, examples / f"{kind}.uml", destination)
        geometries[kind] = check_example(kind, destination)
    with tempfile.TemporaryDirectory(prefix="uml-structure-", dir=output) as directory:
        check_interface_arrivals(vm, program, Path(directory))
        check_explicit_arrivals(vm, program, Path(directory))
        check_caption_offsets(vm, program, Path(directory))
        check_alternate_inputs(vm, program, Path(directory), geometries["class"])
    print("RXDIAGRAM_UML_STRUCTURE_OK")


if __name__ == "__main__":
    main(*sys.argv[1:])
