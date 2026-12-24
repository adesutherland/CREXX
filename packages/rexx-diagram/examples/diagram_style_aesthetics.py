"""Describe typography and authored paint in a native cREXX drawing."""

from collections import Counter, defaultdict
from dataclasses import dataclass
from math import dist, isfinite
import re
from statistics import median
from urllib.parse import quote

from diagram_inspector import SVG
from diagram_scorecard import RGB_HEX, linear_srgb, luminance, presentation


SVG_NUMBER = re.compile(r"[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:e[+-]?\d+)?", re.I | re.ASCII)
MARKER = re.compile(r"url\(#([A-Za-z][A-Za-z0-9_-]*)\)")
# CSS Color 4 §19, with the linear sRGB to D65 XYZ and XYZ to LMS matrices composed.
# https://www.w3.org/TR/css-color-4/#color-conversion-code
LINEAR_SRGB_TO_LMS = (
    (0.4122214694707631, 0.5363325372617348, 0.0514459932675022),
    (0.2119034958178252, 0.6806995506452344, 0.1073969535369406),
    (0.0883024591900564, 0.2817188391361215, 0.6299787016738222),
)
LMS_ROOT_TO_OKLAB = (
    (0.2104542683093140, 0.7936177747023054, -0.0040720430116193),
    (1.9779985324311684, -2.4285922420485799, 0.4505937096174110),
    (0.0259040424655478, 0.7827717124575296, -0.8086757549230774),
)


def number(value, suffix=""):
    if suffix and value.endswith(suffix):
        value = value[:-len(suffix)]
    if SVG_NUMBER.fullmatch(value):
        parsed = float(value)
        if isfinite(parsed):
            return parsed
    return None


def font(family, scale):
    names = tuple(name.strip().casefold() for name in presentation(family, "font-family", "").split(","))
    size = number(presentation(family, "font-size", ""), "px")
    weight = presentation(family, "font-weight", "normal")
    weight = number({"normal": "400", "bold": "700"}.get(weight, weight))
    if (all(names) and names[0] not in ("inherit", "initial", "revert", "revert-layer", "unset")
            and size is not None and size > 0 and weight is not None and 1 <= weight <= 1000):
        return names, size * scale, weight
    return None


def distribution(ids, values):
    measured = [(values[id_], id_) for id_ in ids if values.get(id_) is not None]
    readings = [value for value, _ in measured]
    result = {"count": len(ids), "measured": len(measured),
              "unmeasured_ids": [id_ for id_ in ids if values.get(id_) is None],
              "minimum": None, "median": None, "maximum": None}
    if measured:
        for name, value in (("minimum", min(readings)), ("maximum", max(readings))):
            result[name] = {"value": value, "ids": [id_ for reading, id_ in measured if reading == value]}
        result["median"] = median(readings)
    return result


def majority(groups, count):
    return next((value for value, ids in groups.items() if len(ids) * 2 > count), None)


def typography_report(roles, styles, hierarchy, measured_labels):
    extents = {id_: detail.get("extent_px") for id_, detail in measured_labels.items()}
    contrast = {id_: detail.get("contrast") for id_, detail in measured_labels.items()}
    sizes = {id_: style[1] for id_, style in styles.items() if style is not None}
    reports = []
    for role, members in sorted(roles.items()):
        ids = sorted(members)
        variants = defaultdict(list)
        for id_ in ids:
            if styles[id_] is not None:
                variants[styles[id_]].append(id_)
        common = majority(variants, len(ids))
        reports.append({
            "role": role, "count": len(ids),
            "style_variants": [{"font_family": list(names), "font_size_px": size, "font_weight": weight,
                                "count": len(peers), "ids": peers}
                               for (names, size, weight), peers in sorted(variants.items())],
            "style_unmeasured_ids": [id_ for id_ in ids if styles[id_] is None],
            "style_deviation_ids": sorted(id_ for variant, peers in variants.items()
                                          if common is not None and variant != common for id_ in peers),
            "glyph_height_px": distribution(ids, extents),
            "text_contrast": distribution(ids, contrast),
        })

    pairs = []
    for id_, runs in sorted(hierarchy.items()):
        headings, bodies = sorted(runs["heading"]), sorted(runs["normal"])
        if not headings or not bodies:
            continue
        pair = {"id": id_, "heading_ids": headings, "body_ids": bodies}
        for name, values in (("font_size", sizes), ("glyph_height", extents)):
            heading = distribution(headings, values)
            body = distribution(bodies, values)
            complete = not (heading["unmeasured_ids"] or body["unmeasured_ids"])
            pair[f"heading_to_body_{name}_ratio"] = heading["median"] / body["median"] if complete and body["median"] else None
            pair[f"{name}_unmeasured_ids"] = heading["unmeasured_ids"] + body["unmeasured_ids"]
        pairs.append(pair)

    return {
        "glyph_height_px": distribution(sorted(styles), extents),
        "roles": reports, "heading_body": pairs,
        "basis": "Role peers share a shape and text style or a caption kind. Font size is nominal in fitted CSS pixels. "
                 "Glyph height and contrast use visible raster ink at that size. Heading/body ratios compare medians "
                 "within one node. Style deviations use a strict peer majority.",
    }


@dataclass(frozen=True)
class Paint:
    color: str | None
    opacity: float | None = None
    reason: str = ""


def authored_paint(family, attribute):
    if (any(element.get("display", "").strip().lower() == "none" for element in family)
            or presentation(family, "visibility", "visible") in ("hidden", "collapse")):
        return Paint("none")
    color = presentation(family, attribute, "#000000" if attribute == "fill" else "none")
    if color == "none" or (attribute == "stroke" and number(presentation(family, "stroke-width", "1"), "px") == 0):
        return Paint("none")

    opacity = 1.0
    attributes = [element.get("opacity", "1").strip() for element in family]
    attributes.append(presentation(family, f"{attribute}-opacity", "1"))
    for value in attributes:
        amount = number(value, "%")
        if amount is None:
            return Paint(None, reason=f"Unsupported {attribute} opacity {value!r}")
        opacity *= max(0, min(1, amount / 100 if value.endswith("%") else amount))
    if not opacity:
        return Paint("none")
    if not RGB_HEX.fullmatch(color):
        return Paint(None, reason=f"Unsupported {attribute} swatch {color!r}")
    return Paint(color, opacity)


def swatch_ratio(a, b):
    low, high = sorted((luminance(a), luminance(b)))
    return (high + 0.05) / (low + 0.05)


def oklab(color):
    rgb = linear_srgb(color)
    lms_roots = [sum(weight * value for weight, value in zip(row, rgb)) ** (1 / 3)
                 for row in LINEAR_SRGB_TO_LMS]
    return tuple(sum(weight * value for weight, value in zip(row, lms_roots)) for row in LMS_ROOT_TO_OKLAB)


def delta_e_ok(a, b):
    """CSS Color 4 ΔEOK on the native 0–1 lightness scale."""
    return dist(oklab(a), oklab(b))


def perceptual_role_fills(role_fills):
    by_swatch = defaultdict(list)
    for _, role, color, ids in role_fills:
        by_swatch[color].append({"role": role, "ids": ids})
    coordinates = {color: oklab(color) for color in sorted(by_swatch)}
    nearest = []
    for color, point in coordinates.items():
        if len(by_swatch[color]) > 1:
            closest = (0.0, color)
        else:
            closest = min(((dist(point, other), swatch) for swatch, other in coordinates.items()
                           if swatch != color), default=None)
        if closest is not None:
            distance, swatch = closest
            nearest.append({"color": color, "nearest_color": swatch, "delta_e_ok": distance})
    return {
        "swatches": [{"color": color, "roles": by_swatch[color]} for color in coordinates],
        "nearest": nearest,
    }


def palette_report(uses, outlines):
    inventory = Counter()
    roles = []
    role_fills = []
    unresolved_role_fills = []
    for (role, channel), paints in sorted(uses.items()):
        swatches = defaultdict(list)
        unmeasured, translucent = [], []
        for id_, paint in sorted(paints.items()):
            if paint.reason:
                unmeasured.append({"id": id_, "reason": paint.reason})
                continue
            swatches[paint.color].append(id_)
            if paint.color != "none":
                inventory[paint.color] += 1
                if paint.opacity != 1:
                    translucent.append(id_)
        common = majority(swatches, len(paints))
        deviations = [
            {"color": color, "ids": ids,
             "delta_e_ok_from_majority": delta_e_ok(color, common) if "none" not in (color, common) else None}
            for color, ids in sorted(swatches.items()) if common is not None and color != common
        ]
        roles.append({
            "role": role, "channel": channel, "count": len(paints),
            "swatches": [{"color": color, "count": len(ids), "ids": ids} for color, ids in sorted(swatches.items())],
            "majority_swatch": common, "unmeasured": unmeasured, "translucent_ids": translucent,
            "deviations": deviations,
            "deviation_ids": sorted(id_ for variant in deviations for id_ in variant["ids"]),
        })
        if channel == "fill" and role.startswith("node:") and role.endswith(":outline"):
            if (not unmeasured and len(swatches) == 1 and common != "none" and not translucent):
                role_fills.append((luminance(common), role, common, swatches[common]))
            else:
                unresolved_role_fills.append(role)

    outline_pairs = defaultdict(list)
    unresolved_outlines = []
    for id_, (fill, stroke) in sorted(outlines.items()):
        if fill.opacity != 1 or stroke.opacity != 1:
            unresolved_outlines.append(id_)
        else:
            outline_pairs[fill.color, stroke.color].append(id_)
    distinctions = []
    for (fill, stroke), ids in sorted(outline_pairs.items()):
        distinctions.append({"fill": fill, "stroke": stroke, "ids": ids, "count": len(ids),
                             "relative_luminance_ratio": swatch_ratio(fill, stroke)})
    distinctions.sort(key=lambda pair: pair["relative_luminance_ratio"])

    # A closest-luminance pair must be adjacent in this ordering. Keep the
    # evidence linear even when a document declares many distinct shapes.
    role_fills.sort()
    neighbours = []
    for a, b in zip(role_fills, role_fills[1:]):
        neighbours.append({"roles": [{"role": role, "color": color, "ids": ids} for _, role, color, ids in (a, b)],
                           "relative_luminance_ratio": swatch_ratio(a[2], b[2])})

    return {
        "swatches": [{"color": color, "applications": count} for color, count in sorted(inventory.items())],
        "roles": roles,
        "outline_to_fill": {"count": len(outlines), "measured": len(outlines) - len(unresolved_outlines),
                            "unmeasured_ids": unresolved_outlines, "pairs": distinctions},
        "between_node_role_fills": {
            "measured_roles": len(role_fills), "unmeasured_roles": unresolved_role_fills,
            "closest": min(neighbours, key=lambda pair: pair["relative_luminance_ratio"], default=None),
            "adjacent_by_luminance": neighbours,
            "perceptual": perceptual_role_fills(role_fills),
        },
        "basis": "Swatches count native SVG paint applications, including referenced arrowheads. Deviations use a "
                 "strict peer majority. Swatch ratios compare opaque sRGB colours by relative luminance. The "
                 "role comparison needs one opaque fill shared by the whole shape role. Delta E OK measures "
                 "Euclidean distance between authored sRGB swatches converted to Oklab.",
    }


def style_aesthetics(svg_root, geometry, measured_labels, scale):
    """Return descriptive style evidence for an already validated native drawing."""
    parents = {child: parent for parent in svg_root.iter() for child in parent}
    owners = {element.get("data-id"): element for element in svg_root.findall(SVG + "g")}
    spans = {element.get("data-span-id"): element for element in svg_root.findall(SVG + "g")}
    edges = {element.get("data-id"): element for element in svg_root.findall(SVG + "path")}
    boxes = {element.get("data-box-id"): element for element in svg_root.findall(SVG + "rect")}
    markers = {element.get("id"): element.find(SVG + "path") for element in svg_root.iter(SVG + "marker")}
    roles, hierarchy, styles = defaultdict(list), defaultdict(lambda: defaultdict(list)), {}
    uses, outlines = defaultdict(dict), {}

    def ancestry(element):
        family = []
        while element is not None:
            family.append(element)
            element = parents.get(element)
        return family

    def paint(id_, role, element, channels):
        if element is None:
            return
        family = ancestry(element)
        samples = {}
        for channel, attribute in channels:
            sample = authored_paint(family, attribute)
            uses[role, channel][id_] = sample
            samples[channel] = sample
        if "fill" in samples and "stroke" in samples:
            outlines[id_] = samples["fill"], samples["stroke"]

    def label(id_, role, element):
        if element is None or not (element.text or "").strip():
            return
        id_ = element.get("data-reading-target", id_)
        roles[role].append(id_)
        family = ancestry(element)
        styles[id_] = font(family, scale)
        channels = [("text", "fill")]
        if presentation(family, "stroke", "none") != "none":
            channels.append(("halo", "stroke"))
        paint(id_, role, element, channels)
        return id_

    def route(id_, role, element):
        if element is None:
            return
        paint(id_, role, element, [("stroke", "stroke")])
        match = MARKER.fullmatch(element.get("marker-end", ""))
        if match and (marker := markers.get(match[1])) is not None:
            attribute = "fill" if match[1] == "arrow" else "stroke"
            paint(f"{id_}:arrow", f"{role}:arrow", marker, [(attribute, attribute)])

    body_channels = [("fill", "fill"), ("stroke", "stroke")]
    for node in geometry.get("nodes", []):
        id_ = f"node:{quote(node['id'], safe='')}"
        group = owners[node["id"]]
        role = f"node:{quote(group.get('data-shape', 'rectangle'), safe='')}"
        outline = group.find(SVG + "path[@data-part='outline']")
        if outline is None:
            outline = group.find(SVG + "rect")
        paint(id_, f"{role}:outline", outline, body_channels)
        paint(f"{id_}:detail", f"{role}:detail", group.find(SVG + "path[@data-part='detail']"), [("stroke", "stroke")])
        runs = {run["id"]: run.get("style") for run in (node.get("texts") or [])}
        for element in group.iter(SVG + "text"):
            run = element.get("data-text-id")
            value = runs.get(run)
            style = value if value in ("heading", "normal", "underline") else "label"
            key = f"{id_}:{quote(run, safe='')}" if run is not None else id_
            if label_id := label(key, f"{role}:{style}", element):
                if style in ("heading", "normal"):
                    hierarchy[id_][style].append(label_id)

    for frame in geometry.get("containers", []):
        id_ = f"frame:{quote(frame['id'], safe='')}"
        group = owners[frame["id"]]
        paint(id_, "frame:outline", group.find(SVG + "rect"), body_channels)
        paint(f"{id_}:divider", "frame:divider", group.find(SVG + "line"), [("stroke", "stroke")])
        label(id_, "frame:title", group.find(".//" + SVG + "text"))
    for element in svg_root.findall(SVG + "circle"):
        if element.get("data-frame") is not None and element.get("data-port") is not None:
            frame = quote(element.get("data-frame"), safe="")
            port = quote(element.get("data-port"), safe="")
            paint(f"frame:{frame}:port:{port}", "frame:port", element, [("fill", "fill")])
    for model in geometry.get("anchored_boxes", []):
        paint(f"box:{quote(model['id'], safe='')}", "anchored-box", boxes.get(model["id"]), body_channels)
    for model in geometry.get("edges", []):
        route(f"route:{model['id']}", "route:reporting" if "reporting_group" in model else "route:edge", edges[model["id"]])
    for model in geometry.get("spans", []):
        id_ = model["id"]
        group = spans[id_]
        route(f"route:{id_}", "route:guide" if model.get("line") == "guide" else "route:span", group.find(SVG + "path"))
        element = group.find(SVG + "text")
        if element is not None:
            key = f"message:{id_}" if f"message:{id_}" in measured_labels else f"span:{id_}"
            key = element.get("data-reading-target", key)
            label(key, key.split(":", 1)[0] + ":caption", element)
    paint("canvas", "canvas", svg_root.find(SVG + "rect[@data-part='canvas']"), [("fill", "fill")])

    return {"typography": typography_report(roles, styles, hierarchy, measured_labels),
            "palette": palette_report(uses, outlines)}
