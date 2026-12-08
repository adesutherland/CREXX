"""Identify a journey's inspector findings across replays at the same display width."""


def journey_findings(hints):
    rows = []
    for hint in hints["review_prompts"]:
        kind = hint["kind"]
        marks = hint.get("nodes") or [hint.get("relationship") or hint.get("label") or hint.get("role", "canvas")]
        qualifiers = [hint[k] for k in ("evidence", "anchor", "dimension", "direction", "channel") if k in hint]
        reference = hint.get("reference_nodes") or []
        parts = ["design", kind, *qualifiers, ",".join(marks)]
        if reference:
            parts.append("ref=" + ",".join(reference))
        message = hint["suggestion"]
        if kind == "gap":
            gaps = ", ".join(f'{g["gap_px"]:.1f}' for g in hint["gaps"])
            message += f" Consecutive gaps measure {gaps} px."
        elif kind in ("alignment", "inferred-alignment"):
            offsets = ", ".join(f'{w["node"]} {w["deviation_px"]:+.1f} px' for w in hint["deviations"])
            message += f" Signed offsets on the {hint['axis']} axis are {offsets}."
        elif kind == "caption-on-connector":
            routes = ", ".join(hit["route"] for hit in hint["contacts"])
            message += f" The caption ink touches {routes}."
        elif kind == "obscured-type":
            message += f" Visible glyph ink is {hint['visible_ink_fraction']:.0%}."
        rows.append({"category": "Design advice", "key": "/".join(parts),
                     "title": f'{kind} · {", ".join(marks)}', "message": message})
    for item in hints["reading_findings"]:
        rows.append({"category": "Reading check", "key": f'reading/{item["metric"]}/{item["id"]}',
                     "title": f'{item["metric"]} · {item["id"]}',
                     "message": f'{item["status"]}, measured {item["value"]} {item["units"]}, threshold {item["threshold"]}.'})
    for hint in hints["appearance_advice"]:
        rows.append({"category": "Appearance advice", "key": f'appearance/{hint["kind"]}/{hint["id"]}',
                     "title": f'{hint["kind"]} · {hint["id"]}',
                     "message": hint.get("question", "Compare the appearance of this mark at reading size.")})
    if len({row["key"] for row in rows}) != len(rows):
        raise ValueError("Two journey findings share a key; identify their different marks or guides")
    return rows
