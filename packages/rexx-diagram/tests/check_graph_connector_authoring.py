"""Check graph ports and directed trunks through the normal source consumer."""

import argparse
import json
from math import isclose
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET


SVG = "{http://www.w3.org/2000/svg}"
FIXTURE = Path(__file__).with_name("graph-connectors.diagram")
MEMBERS = ("hub-upper", "hub-middle", "hub-lower")


def invoke(tool, *args, fails=False):
    result = subprocess.run([str(tool), *map(str, args)], text=True, capture_output=True, timeout=45)
    if fails:
        assert result.returncode, (args, result.stdout)
        error = json.loads(result.stderr)["error"]
        assert error, (args, result.stderr)
        return error
    assert result.returncode == 0, (args, result.stdout, result.stderr)
    return json.loads(result.stdout)


def point(port):
    return port["point"] if isinstance(port, dict) else port


def same_point(actual, expected):
    assert len(actual) == len(expected) == 2
    assert all(isclose(a, b, abs_tol=1e-6) for a, b in zip(actual, expected)), (actual, expected)


def inspect_trunk(folder):
    model = json.loads((folder / "diagram.json").read_text(encoding="utf-8"))
    root = ET.parse(folder / "diagram.svg").getroot()
    nodes = {node["id"]: node for node in model["nodes"]}
    edges = {edge["id"]: edge for edge in model["edges"]}
    assert set(nodes) == {"hub", "upper", "middle", "lower"} and set(edges) == set(MEMBERS)
    group, = model["routing_groups"]
    assert (group["id"], group["kind"], group["edges"]) == ("broadcast", "trunk", list(MEMBERS))
    source = point(nodes["hub"]["ports"]["broadcast"])
    same_point(source, [nodes["hub"]["x"] + nodes["hub"]["width"],
                        nodes["hub"]["y"] + nodes["hub"]["height"] / 2])
    same_point(group["stem"][0], source)
    bus_x = group["stem"][1][0]
    assert group["stem"][1][1] == source[1] and bus_x > source[0]
    arrivals = []
    for name, target in zip(MEMBERS, ("upper", "middle", "lower")):
        edge = edges[name]
        assert (edge["source"], edge["source_port"], edge["target"], edge["target_port"]) == (
            "hub", "broadcast", target, "intake")
        assert (edge["routing_group"], edge["routing_kind"]) == ("broadcast", "trunk")
        arrival = point(nodes[target]["ports"]["intake"])
        same_point(arrival, [nodes[target]["x"], nodes[target]["y"] + nodes[target]["height"] / 2])
        assert source[0] < bus_x < arrival[0]
        same_point(edge["points"][0], source)
        same_point(edge["points"][-1], arrival)
        assert edge["path"][0] == ["M", *source]
        assert edge["path"][-1] == ["L", *arrival]
        assert all(command[0] in {"M", "L"} for command in edge["path"]), "Trunks retain exact square tees"
        for first, last in zip(edge["points"], edge["points"][1:]):
            assert (first[0] == last[0]) != (first[1] == last[1]), "Nonzero orthogonal trunk pieces"
        path = root.find(f"{SVG}path[@data-id='{name}']")
        assert path is not None
        assert (path.get("data-routing-group"), path.get("data-routing-kind")) == ("broadcast", "trunk")
        assert path.get("marker-end") == "url(#arrow)", "Each receiver retains its directional arrow"
        arrivals.append(arrival)
    assert [p[1] for p in arrivals] == sorted({p[1] for p in arrivals})
    assert all(p[0] == arrivals[0][0] for p in arrivals)
    same_point(group["bus"][0], [bus_x, min(source[1], *(p[1] for p in arrivals))])
    same_point(group["bus"][1], [bus_x, max(source[1], *(p[1] for p in arrivals))])
    return model


def check(tool, work):
    original = work / "original"
    invoke(tool, "draw", FIXTURE, original)
    before = inspect_trunk(original)
    assert (original / "source.diagram").read_bytes() == FIXTURE.read_bytes()

    # Exercise native geometry reconstruction through the same public render command.
    replay = work / "replay"
    invoke(tool, "render", original / "diagram.json", replay)
    after = inspect_trunk(replay)
    assert after["routing_groups"] == before["routing_groups"]
    for key in ("nodes", "edges"):
        assert after[key] == before[key], f"Native replay preserves {key}, attachments and paths"

    preserved = {suffix: (original / f"diagram.{suffix}").read_bytes() for suffix in ("svg", "json")}
    for name, edit in (
        ("misaligned-reroute", {"op": "move", "id": "lower", "dx": 40, "dy": 0}),
        ("inconsistent-rebind", {"op": "rebind", "id": "hub-lower", "source_port": "west"}),
    ):
        request = work / f"{name}.json"
        request.write_text(json.dumps({"layout": "reroute", "edits": [edit]}), encoding="utf-8")
        failed_output = work / name
        invoke(tool, "branch", original / "diagram.json", request, failed_output, fails=True)
        assert not failed_output.exists(), "Rejected route edits do not publish a candidate"
        assert all((original / f"diagram.{suffix}").read_bytes() == data for suffix, data in preserved.items()), (
            "Failed branch leaves the published baseline intact")

    def reading(folder):
        return invoke(tool, "assess", folder / "reading-profile.json", folder / "diagram.svg",
                      folder / "diagram.json", "--width", "640")

    readable = reading(original)
    contrast, = [entry for entry in readable["checks"] if entry["metric"] == "graph-trunk-ink-contrast"]
    assert contrast["status"] == "pass" and contrast["value"] >= contrast["threshold"], contrast
    assert {entry["id"] for entry in readable["checks"] if entry["metric"] == "arrow-visible"} == set(MEMBERS)

    # Shared ink must be measured as one mark without masking genuinely pale paint.
    pale_source = work / "pale.diagram"
    content = FIXTURE.read_text(encoding="utf-8")
    pale_source.write_text(content.replace("#888888 #335577 #112233", "#888888 #EEEEEE #112233"), encoding="utf-8")
    pale = work / "pale"
    invoke(tool, "draw", pale_source, pale)
    faint = reading(pale)
    contrast, = [entry for entry in faint["checks"] if entry["metric"] == "graph-trunk-ink-contrast"]
    assert contrast["status"] == "fail" and contrast["value"] < contrast["threshold"], contrast

    # Two names may identify the same physical attachment while remaining different logical ports.
    independent = content.replace("trunk broadcast hub-upper hub-middle hub-lower\n", "")
    alias_source = work / "alias.diagram"
    alias_source.write_text(independent, encoding="utf-8")
    alias = work / "alias"
    invoke(tool, "draw", alias_source, alias)
    alias_model = json.loads((alias / "diagram.json").read_text(encoding="utf-8"))
    aliases = {node["id"]: node["ports"] for node in alias_model["nodes"]}
    for edge in alias_model["edges"]:
        assert edge["source_port"] == "broadcast" and edge["target_port"] == "intake"
        same_point(edge["points"][0], aliases["hub"]["east"])
        same_point(edge["points"][-1], aliases[edge["target"]]["west"])

    # At the top-right corner, coordinates alone cannot distinguish east from north.
    corner_source = work / "corner.diagram"
    corner_source.write_text(independent.replace("broadcast east 0.5", "broadcast east 0.0"), encoding="utf-8")
    corner = work / "corner"
    invoke(tool, "draw", corner_source, corner)
    corner_replay = work / "corner-replay"
    invoke(tool, "render", corner / "diagram.json", corner_replay)
    old = json.loads((corner / "diagram.json").read_text(encoding="utf-8"))
    current = json.loads((corner_replay / "diagram.json").read_text(encoding="utf-8"))
    assert current["nodes"] == old["nodes"] and current["edges"] == old["edges"]
    resolved = json.loads((corner_replay / "editable.json").read_text(encoding="utf-8"))
    hub = next(owner for owner in resolved["nodes"] if owner["id"] == "hub")
    assert hub["ports"]["broadcast"] == {"side": "east", "fraction": 0}

    invalid = {
        "fraction": content.replace("broadcast east 0.5", "broadcast east 1.25"),
        "unknown-port": content.replace("hub broadcast lower intake", "hub absent lower intake"),
        "unknown-member": content.replace("hub-middle hub-lower\n", "hub-middle absent\n"),
        "duplicate-member": content.replace("hub-middle hub-lower\n", "hub-middle hub-middle\n"),
        "duplicate-group": content + "trunk broadcast hub-upper hub-middle\n",
        "overlapping-groups": content + "trunk another hub-upper hub-middle\n",
        "different-source": content.replace("edge hub-lower hub broadcast lower intake",
                                             "edge hub-lower middle east lower intake"),
        "different-source-port": content.replace("port hub broadcast east 0.5", "port hub broadcast east 0.5\nport hub other east 0.25")
                                        .replace("hub broadcast lower intake", "hub other lower intake"),
        "repeated-target": content.replace("hub broadcast lower intake", "hub broadcast upper intake"),
        "unaligned-target": content.replace("place lower 320 160", "place lower 360 160"),
    }
    for name, text in invalid.items():
        source = work / f"{name}.diagram"
        output = work / name
        source.write_text(text, encoding="utf-8")
        error = invoke(tool, "draw", source, output, fails=True)
        assert name in error or "trunk" in error.lower() or "port" in error.lower(), (name, error)
        assert not output.exists(), f"Rejected {name} must not publish a partial drawing"

    # Declared trunk identity must also survive the editable form consumed by replay.
    editable = json.loads((replay / "editable.json").read_text(encoding="utf-8"))
    group, = editable["routing_groups"]
    assert group == {"id": "broadcast", "kind": "trunk", "edges": list(MEMBERS)}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tool", type=Path, help="prepared component's crexx-diagram command")
    args = parser.parse_args()
    with TemporaryDirectory(prefix="diagram-trunk-authoring-") as directory:
        check(args.tool.resolve(), Path(directory))
    print("RXDIAGRAM_GRAPH_CONNECTOR_AUTHORING_OK")
