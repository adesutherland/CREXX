"""Exercise the advisory typography and palette evidence from native SVG roles."""

from math import isclose
from pathlib import Path
import sys
from xml.etree import ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))

from diagram_style_aesthetics import delta_e_ok, style_aesthetics


def by_role(reports, role, channel=None):
    return next(item for item in reports if item["role"] == role and item.get("channel") == channel)


def check():
    nodes = []
    groups = []
    labels = {}
    for id_, shape, fill, heading, body in (
        ("a:0", "service", "#F0F6FF", 'font-size="14" font-weight="600"', 5),
        ("a1", "service", "#f0f6ff", 'font-size="14px" font-weight="600"', 6),
        ("a2", "service", "#f0f6ff", 'font-size="14" font-weight="600"', 7),
        ("override", "service", "#E97451", 'font-size="11" font-weight="bold" font-family="monospace"', 0),
        ("unmeasured", "service", "currentColor", 'font-size="1em"', None),
        ("accent", "warning", "#000000", 'font-size="14" font-weight="600"', 5),
        ("plain", "neutral", "#ffffff", 'font-size="14" font-weight="600"', 5),
    ):
        nodes.append({"id": id_, "shape": shape, "texts": [
            {"id": "name", "style": "heading"}, {"id": "body:text", "style": "normal"},
        ]})
        groups.append(f'<g data-id="{id_}" data-shape="{shape}">'
                      f'<path data-part="outline" fill="{fill}" stroke="#000000"/>'
                      f'<clipPath id="clip-{len(nodes)}"><rect fill="#eeee00"/></clipPath>'
                      '<g font-family="system-ui, sans-serif" fill="#102030">'
                      f'<text data-text-id="name" {heading}>Head</text>'
                      '<text data-text-id="body:text" font-size="12">body</text></g></g>')
        key = id_.replace(":", "%3A")
        labels[f"node:{key}:name"] = {"extent_px": 8, "contrast": 8}
        labels[f"node:{key}:body%3Atext"] = (
            {"reason": "Glyph raster exceeds the supported crop size"} if body is None
            else {"extent_px": body, "contrast": 9 if body else None}
        )

    svg = ET.fromstring('''<svg xmlns="http://www.w3.org/2000/svg">
        <defs>
          <marker id="arrow"><path fill="#102030"/></marker>
          <marker id="unused"><path fill="#eeee00"/></marker>
        </defs>
        <rect data-part="canvas" fill="#ffffff"/>
        <path data-id="link" stroke="#102030" marker-end="url(#arrow)"/>
        <g data-span-id="guide"><path stroke="#102030" opacity="0.5"/></g>
        <g data-span-id="message"><path stroke="#102030"/>
          <text data-reading-target="message:message" font-family="sans-serif" font-size="12"
            fill="#102030" stroke="#ffffff">call</text>
        </g>
        ''' + "".join(groups) + "</svg>")
    geometry = {"nodes": nodes, "edges": [{"id": "link"}],
                "spans": [{"id": "guide", "line": "guide"}, {"id": "message", "line": "solid"}]}
    labels["message:message"] = {"extent_px": 5, "contrast": 8}
    evidence = style_aesthetics(svg, geometry, labels, 0.5)
    assert evidence == style_aesthetics(svg, {**geometry, "nodes": list(reversed(nodes))}, labels, 0.5)

    typography = evidence["typography"]
    heading = by_role(typography["roles"], "node:service:heading")
    variants = {variant["font_size_px"]: variant for variant in heading["style_variants"]}
    assert heading["style_deviation_ids"] == ["node:override:name"]
    assert heading["style_unmeasured_ids"] == ["node:unmeasured:name"]
    assert variants[7]["count"] == 3 and variants[7]["font_family"] == ["system-ui", "sans-serif"]
    assert variants[5.5]["font_weight"] == 700 and variants[5.5]["font_family"] == ["monospace"]
    body = by_role(typography["roles"], "node:service:normal")
    assert body["style_variants"][0]["font_weight"] == 400
    assert body["glyph_height_px"] == {
        "count": 5, "measured": 4, "unmeasured_ids": ["node:unmeasured:body%3Atext"],
        "minimum": {"value": 0, "ids": ["node:override:body%3Atext"]},
        "median": 5.5, "maximum": {"value": 7, "ids": ["node:a2:body%3Atext"]},
    }
    assert body["text_contrast"]["measured"] == 3
    hierarchy = {pair["id"]: pair for pair in typography["heading_body"]}
    assert hierarchy["node:a%3A0"]["heading_to_body_font_size_ratio"] == 14 / 12
    assert hierarchy["node:a%3A0"]["heading_to_body_glyph_height_ratio"] == 8 / 5
    assert hierarchy["node:override"]["heading_to_body_glyph_height_ratio"] is None
    assert hierarchy["node:unmeasured"]["font_size_unmeasured_ids"] == ["node:unmeasured:name"]
    assert by_role(typography["roles"], "message:caption")["count"] == 1

    palette = evidence["palette"]
    service = by_role(palette["roles"], "node:service:outline", "fill")
    assert service["majority_swatch"] == "#f0f6ff" and service["deviation_ids"] == ["node:override"]
    assert [item["id"] for item in service["unmeasured"]] == ["node:unmeasured"]
    assert by_role(palette["roles"], "node:warning:outline", "fill")["deviation_ids"] == []
    assert by_role(palette["roles"], "route:guide", "stroke")["translucent_ids"] == ["route:guide"]
    assert by_role(palette["roles"], "route:edge:arrow", "fill")["swatches"][0]["ids"] == ["route:link:arrow"]
    assert by_role(palette["roles"], "message:caption", "halo")["swatches"][0]["color"] == "#ffffff"
    assert "#eeee00" not in {swatch["color"] for swatch in palette["swatches"]}
    assert palette["outline_to_fill"]["measured"] == 6
    assert palette["outline_to_fill"]["pairs"][0]["relative_luminance_ratio"] == 1
    assert palette["outline_to_fill"]["pairs"][0]["ids"] == ["node:accent"]
    fills = palette["between_node_role_fills"]
    assert fills["unmeasured_roles"] == ["node:service:outline"]
    assert fills["closest"]["relative_luminance_ratio"] == 21
    assert [item["ids"] for item in fills["closest"]["roles"]] == [["node:accent"], ["node:plain"]]


def check_perceptual_palette():
    assert isclose(delta_e_ok("#000000", "#ffffff"), 1, abs_tol=1e-9)
    assert isclose(delta_e_ok("#ff0000", "#00ff00"), 0.519812902, abs_tol=1e-9)
    assert delta_e_ok("#429abc", "#429abc") == 0

    swatches = [
        ("soft", "pale", "#f0f6ff"), ("soft-neighbour", "near-pale", "#f0f6fe"),
        ("luminance-neighbour", "pale-green", "#e1fde0"),
        ("dark-a", "dark", "#000000"), ("dark-b", "night", "#000000"),
        ("one", "service", "#f0f6ff"), ("two", "service", "#f0f6ff"), ("three", "service", "#f0f6ff"),
        ("slight", "service", "#f0f6fe"), ("accent", "service", "#e97451"),
    ]
    geometry = {"nodes": [{"id": id_, "shape": shape} for id_, shape, _ in swatches]}
    svg = ET.fromstring('<svg xmlns="http://www.w3.org/2000/svg">' + "".join(
        f'<g data-id="{id_}" data-shape="{shape}"><path data-part="outline" fill="{color}" stroke="#000000"/></g>'
        for id_, shape, color in swatches
    ) + "</svg>")
    palette = style_aesthetics(svg, geometry, {}, 1)["palette"]
    service = by_role(palette["roles"], "node:service:outline", "fill")
    deviations = {variant["color"]: variant for variant in service["deviations"]}
    assert deviations["#f0f6fe"]["ids"] == ["node:slight"]
    assert deviations["#e97451"]["ids"] == ["node:accent"]
    assert isclose(deviations["#f0f6fe"]["delta_e_ok_from_majority"], 0.001364268, abs_tol=1e-9)
    assert isclose(deviations["#e97451"]["delta_e_ok_from_majority"], 0.326831896, abs_tol=1e-9)

    fills = palette["between_node_role_fills"]
    assert not any({role["color"] for role in pair["roles"]} == {"#f0f6ff", "#f0f6fe"}
                   for pair in fills["adjacent_by_luminance"])
    perceptual = fills["perceptual"]
    neighbours = {pair["color"]: pair for pair in perceptual["nearest"]}
    assert neighbours["#f0f6ff"]["nearest_color"] == "#f0f6fe"
    assert isclose(neighbours["#f0f6ff"]["delta_e_ok"], 0.001364268, abs_tol=1e-9)
    assert neighbours["#000000"]["nearest_color"] == "#000000"
    assert neighbours["#000000"]["delta_e_ok"] == 0
    evidence = {swatch["color"]: swatch["roles"] for swatch in perceptual["swatches"]}
    assert [role["ids"] for role in evidence["#000000"]] == [["node:dark-a"], ["node:dark-b"]]


if __name__ == "__main__":
    check()
    check_perceptual_palette()
    print("RXDIAGRAM_STYLE_AESTHETICS_OK")
