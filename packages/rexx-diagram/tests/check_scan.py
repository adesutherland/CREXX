"""Check whole-diagram findings and SVG crops against native renders."""

import argparse
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET

from check_geometry import CheckError, SVG_NS, require

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))
from diagram_scan import bind, inspect, scan


def pair(directory, stem):
    file = directory / stem
    return file.with_suffix(".svg"), file.with_suffix(".json")


def reject(call, text):
    try:
        call()
    except ValueError as error:
        require(text in str(error), f"Expected {text!r} in {error}")
    else:
        raise CheckError(f"Expected rejection containing {text!r}")


def distance(actual, expected):
    require(abs(actual - expected) < 1e-5, f"Expected {expected!r}, measured {actual!r}")


def check_parcel(parcel, scratch):
    automatic, lanes, ports = (scan(*pair(parcel, stem)) for stem in ("automatic", "lanes", "ports"))
    require(automatic["units"] == lanes["units"] == "pt" and lanes["orientation"] == "x-right-y-down",
            "Measurements retain the renderer's world coordinate system")
    require(automatic["counts"]["edges"] == lanes["counts"]["edges"] == ports["counts"]["edges"] == 15,
            "All fifteen routes were discovered without a requested edge ID")
    longest = automatic["routes"][0]
    require(longest["id"] == "release-ledger", "Automatic scan finds the long ledger route")
    for field, wanted in (("length_pt", 664), ("endpoint_distance_pt", 664), ("detour_pt", 0)):
        distance(longest[field], wanted)
    hardest = lanes["routes"][0]
    require(hardest["id"] == "dispatch-notify", "Folded scan ranks the largest detour first")
    for field, wanted in (("length_pt", 394), ("endpoint_distance_pt", 280), ("detour_pt", 114)):
        distance(hardest[field], wanted)
    require({(p["owner_id"], p["port_id"], p["distinct_edge_count"]) for p in lanes["crowded_ports"]}
            >= {("intake", "east", 3), ("release", "west", 3)} and not ports["crowded_ports"],
            "Selecting named slots separates the crowded port attachments")
    require(any(set(item["edge_ids"]) == {"intake-stock", "intake-fraud"}
                and item["kind"] == "shared_source_departure" and item["ink_gap"] < 0
                for item in lanes["overlaps"]), "The shared drawn departure has a signed overlap")
    require(any(tuple(item["edge_ids"]) == ("carrier-dispatch", "dispatch-notify")
                and item["point"] == (288, 316) for item in lanes["crossings"]),
            "Discover the interior crossing and expose a world point suitable for inspection")
    curved = next(item for item in lanes["crossings"]
                  if tuple(item["edge_ids"]) == ("carrier-dispatch", "dispatch-ledger"))
    require(curved["command_indices"] == [6, 3] and 315 < curved["point"][1] < 316,
            "Report the native crossing of the carrier's cubic bend and the Ledger line")
    distance(curved["point"][0], 295.2)
    require(not ports["crossings"] and ports["coverage"]["curved_edges"]
            and not ports["coverage"]["uncertain_curve_pairs"],
            "Check the curved named-port routes without inventing crossings")
    drawing, geometry = pair(parcel, "lanes")
    output = scratch / "detail.svg"
    parser = argparse.ArgumentParser()
    bind(parser.add_subparsers(required=True))
    args = parser.parse_args(["inspect", str(drawing), "--edge", "dispatch-notify", "--output", str(output)])
    edge = args.handler(args)
    require(edge["selection"]["edge_ids"] == ["dispatch-notify"], "The CLI selects one stable edge ID")
    require(edge["routes"][0]["drawn_commands"][-1][-2:] == edge["routes"][0]["target"]["point"],
            "The selected route retains its drawn endpoint and exact commands")
    crop = ET.parse(output).getroot()
    source = ET.parse(drawing).getroot()
    selected = f"{SVG_NS}path[@data-id='dispatch-notify']"
    context = f"{SVG_NS}path[@data-id='carrier-dispatch']"
    require(crop.find(selected).attrib == source.find(selected).attrib,
            "The original drawn route and its arrow are preserved in the crop")
    require(crop.find(context).get("opacity") == "0.22" and crop.find(f"{SVG_NS}defs") is not None,
            "Context remains visible and original marker definitions are available")
    require(crop.find(f"{SVG_NS}path[@stroke='#d77e20']").get("d") == source.find(selected).get("d"),
            "The highlight follows the exact drawn path")
    require(tuple(map(float, crop.get("viewBox").split())) == edge["crop_bounds"],
            "The SVG uses the reported world coordinates")
    require(tuple(map(float, source.get("viewBox").split())) != edge["crop_bounds"],
            "A selected edge gets a crop rather than a full-diagram export")

    def select(**selection):
        return inspect(drawing, geometry, output=output, **selection)

    require(select(node="release")["owners"][0]["label"] == "Release order", "Node uses its emitted label")
    port = select(port=("intake", "east"))
    require(port["selection"]["port_point"] == (280, 103) and len(port["routes"]) == 3,
            "Port point and routes are discoverable from the two stable IDs")
    require(ET.parse(output).getroot().find(f"{SVG_NS}circle[@r='4']").get("cx") == "280.0",
            "A node port without a native marker is marked in the local crop")
    path = select(path=("release", "notify"))["selection"]
    require(path["shortest_edge_ids"] == ["release-carrier", "carrier-dispatch", "dispatch-notify"]
            and "pick-pack" in path["edge_ids"] and "release-ledger" not in path["edge_ids"],
            "Directed path inspection retains valid alternatives and omits other destinations")
    region = select(rect=(287, 315, 2, 2))
    require(region["selection"]["edge_ids"] == ["carrier-dispatch", "dispatch-notify"]
            and not region["selection"]["owners"] and not region["selection"]["possible_edge_ids"],
            "A tight region selects the drawn crossing routes without spurious bounding-box hits")
    reject(lambda: select(path=("notify", "release")), "No directed path")
    reject(lambda: select(node="Release order"), "Unknown node ID")
    reject(lambda: select(rect=(287, 315, 0, 2)), "positive")
    reject(lambda: select(rect=(9000, 9000, 10, 10)), "inside the viewBox")
    reject(lambda: inspect(drawing, geometry, node="release", output=drawing), "separate")
    reject(lambda: scan(drawing, geometry, near_pt=float("nan")), "finite nonnegative")
    before = output.read_bytes()
    changed = scratch / "off-route.svg"
    source.find(context).set("d", source.find(selected).get("d"))
    ET.ElementTree(source).write(changed)
    reject(lambda: inspect(changed, geometry, node="release", output=output), "carrier-dispatch")
    require(output.read_bytes() == before, "Unselected path mismatch is detected before touching the output")

    shifted = scratch / "spine.json"
    model = json.loads(geometry.read_text(encoding="utf-8"))
    target = next(item for item in model["edges"] if item["id"] == "checkout-intake")
    target["points"].insert(1, [target["points"][0][0], target["points"][0][1] + 1])
    shifted.write_text(json.dumps(model), encoding="utf-8")
    reject(lambda: scan(drawing, shifted), "line path differs from routing spine")


def check_prepared_fixtures(slice_root, scratch):
    output = scratch / "optional.svg"
    compact = pair(slice_root, "compare/spacing-db-compact")
    if all(p.is_file() for p in compact):
        report = scan(*compact)
        border = next(item for item in report["frame_clearances"]
                      if (item["edge_id"], item["frame_id"], item["side"]) == ("cache-db", "service", "east"))
        distance(border["ink_gap"], -0.25)
    flowing = pair(slice_root, "compare/connectors-flowing-after")
    if all(p.is_file() for p in flowing):
        report = scan(*flowing)
        unsupported = report["coverage"]["unsupported_routes"]
        require(unsupported and all(item["length_pt"] is not None for item in report["routes"]),
                "Flowing paths retain the measured spine and identify limits on straight-run clearance metrics")
        shared = next(item for item in report["shared_runs"]
                      if tuple(item["edge_ids"]) == ("api-cache", "api-worker"))
        require(shared["from_pt"] == (278, -66) and shared["to_pt"] == (288, -66)
                and not report["crossings"] and not report["coverage"]["uncertain_curve_pairs"],
                "The flowing departures share a straight run before the cubics diverge without crossing")
        distance(shared["length_pt"], 10)
    frame = pair(slice_root, "positioning/frame-ports-square")
    if all(p.is_file() for p in frame):
        selection = inspect(*frame, frame="outer", output=output)["selection"]
        require("frame-to-right" in selection["edge_ids"], "Frame inspection retains outgoing routes")
        port = inspect(*frame, port=("outer", "west<&"), output=output)["selection"]
        require(port["edge_ids"] == ["left-to-frame"] and port["port_point"],
                "Frame port selection supports escaped renderer identities")
    uml = pair(slice_root, "uml/sequence")
    if all(p.is_file() for p in uml):
        report = scan(*uml)
        require(report["counts"]["spans"] == 14 and report["counts"]["anchored_boxes"] == 5
                and not report["routes"] and "graph routes only" in report["coverage"]["spans"],
                "Sequence spans and boxes are available as SVG context with explicit graph metric coverage")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("slice_root", type=Path, help="prepared build's slice directory or its parcel directory")
    args = parser.parse_args()
    parcel = args.slice_root if args.slice_root.name == "parcel" else args.slice_root / "parcel"
    with TemporaryDirectory(prefix="diagram-scan-") as directory:
        check_parcel(parcel, Path(directory))
        check_prepared_fixtures(parcel.parent, Path(directory))
    print("RXDIAGRAM_SCAN_OK")


if __name__ == "__main__":
    main()
