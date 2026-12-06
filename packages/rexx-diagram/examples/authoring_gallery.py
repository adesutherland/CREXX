#!/usr/bin/env python3
"""Compose the Service comparison using the SVGs and geometry from service_authoring."""

import argparse
from copy import deepcopy
import json
from math import ceil
from pathlib import Path
import xml.etree.ElementTree as ET


NAMESPACE = "http://www.w3.org/2000/svg"
SVG = f"{{{NAMESPACE}}}"
CANVAS_WIDTH = 840
MARGIN = 32
GAP = 16
PLOT_WIDTH = CANVAS_WIDTH - 2 * MARGIN
DETAIL_WIDTH = (PLOT_WIDTH - GAP) / 2
INK = "#172B3B"
SECONDARY = "#466175"
BORDER = "#DCE5EA"
DETAIL_IDS = {"db", "cache-db", "worker-db"}


def element(parent, name, attrs, text=None):
    child = ET.SubElement(parent, SVG + name, {key: str(value) for key, value in attrs.items()})
    child.text = text
    return child


def label(canvas, x, y, text, size, color=INK, weight=600):
    element(canvas, "text", {"x": x, "y": y, "font-size": size, "fill": color,
                              "font-weight": weight}, text)


def read_export(directory, variant):
    stem = f"service-{variant}"
    snapshot = json.loads((directory / f"{stem}.json").read_text(encoding="utf-8"))
    return ET.parse(directory / f"{stem}.svg").getroot(), snapshot


def common_viewport(snapshots):
    bounds = [snapshot["bounds"] for snapshot in snapshots]
    left = min(x for x, _, _, _ in bounds)
    top = min(y for _, y, _, _ in bounds)
    return (left, top, max(x + w for x, _, w, _ in bounds) - left,
            max(y + h for _, y, _, h in bounds) - top)


def database_viewport(snapshots):
    boxes = [next(node for node in snapshot["nodes"] if node["id"] == "db") for snapshot in snapshots]
    left = min(box["x"] - box["width"] * 0.75 for box in boxes)
    right = max(box["x"] + box["width"] for box in boxes) + 16
    top = min(box["y"] for box in boxes) - 12
    bottom = max(box["y"] + box["height"] for box in boxes) + 16
    return left, top, right - left, bottom - top


def place(canvas, export, name, x, y, width, view, detail=False, *, overlay=None):
    height = width * view[3] / view[2]
    box = {"x": x, "y": y, "width": width, "height": height}
    rounded_box = {**box, "rx": 12}
    clip = element(canvas, "clipPath", {"id": f"{name}-clip"})
    element(clip, "rect", rounded_box)
    frame = element(canvas, "g", {"clip-path": f"url(#{name}-clip)"})
    diagram = deepcopy(export)
    if detail:
        for item in list(diagram):
            if (item.tag != SVG + "defs" and item.get("data-part") != "canvas"
                    and item.get("data-id") not in DETAIL_IDS):
                diagram.remove(item)
    # Embedded exports have their own marker definitions and IDs.
    for item in diagram.iter():
        if "id" in item.attrib:
            item.set("id", f"{name}-{item.get('id')}")
        for key, value in item.attrib.items():
            if value.startswith("url(#") and value.endswith(")"):
                item.set(key, f"url(#{name}-{value[5:-1]})")
    diagram.attrib.update({key: str(value) for key, value in box.items()})
    diagram.set("viewBox", " ".join(str(value) for value in view))
    diagram.set("overflow", "hidden")
    diagram.set("aria-hidden", "true")
    if overlay is not None:
        diagram.append(overlay)
    frame.append(diagram)
    element(canvas, "rect", {**rounded_box, "fill": "none", "stroke": BORDER})
    return y + height


def draw_gallery(directory):
    shared, shared_data = read_export(directory, "shared")
    daylight, daylight_data = read_export(directory, "daylight")
    midnight, midnight_data = read_export(directory, "midnight")
    overview = common_viewport((daylight_data, midnight_data))
    detail = database_viewport((shared_data, daylight_data))
    canvas = ET.Element(SVG + "svg", {"role": "img", "aria-labelledby": "gallery-title gallery-description",
                                       "font-family": "system-ui, sans-serif"})
    element(canvas, "title", {"id": "gallery-title"}, "Service diagram")
    element(canvas, "desc", {"id": "gallery-description"},
            "The Service diagram in Daylight and Midnight at the same scale. The Database closeups "
            "show Cache and Worker sharing the west port, then using from-cache and from-worker.")
    element(canvas, "rect", {"width": "100%", "height": "100%", "fill": "#FFFFFF"})
    label(canvas, MARGIN, 51, "Service diagram", 32, weight=700)
    label(canvas, MARGIN, 83, "Daylight", 14, SECONDARY)
    bottom = place(canvas, daylight, "daylight-overview", MARGIN, 94, PLOT_WIDTH, overview)

    label(canvas, MARGIN, bottom + 40, "Database inputs", 22, weight=700)
    detail_x = MARGIN + DETAIL_WIDTH + GAP
    label(canvas, MARGIN, bottom + 67, "Shared west port", 15, SECONDARY)
    label(canvas, detail_x, bottom + 67, "Named west ports", 15, SECONDARY)
    detail_y = bottom + 78
    place(canvas, shared, "shared-detail", MARGIN, detail_y, DETAIL_WIDTH, detail, detail=True)
    bottom = place(canvas, daylight, "named-detail", detail_x, detail_y, DETAIL_WIDTH, detail, detail=True)

    label(canvas, MARGIN, bottom + 35, "Midnight", 14, SECONDARY)
    bottom = place(canvas, midnight, "midnight-overview", MARGIN, bottom + 46, PLOT_WIDTH, overview)
    height = ceil(bottom + MARGIN)
    canvas.set("viewBox", f"0 0 {CANVAS_WIDTH} {height}")
    canvas.set("width", str(CANVAS_WIDTH))
    canvas.set("height", str(height))
    ET.ElementTree(canvas).write(directory / "service-authoring.svg", encoding="utf-8", xml_declaration=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="directory with Service SVG and JSON exports")
    args = parser.parse_args()
    ET.register_namespace("", NAMESPACE)
    draw_gallery(args.directory)
    print("RXDIAGRAM_AUTHORING_GALLERY_OK")
