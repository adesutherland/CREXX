"""Expose a C4 view's author-intended task and rendered scope."""

from diagram_edits import text
from diagram_inspector import collection
from uml_views import C4_VIEWS


CARD_ROLES = ("person", "system", "external-system", "container", "data-store")
INTERNAL_ROLES = {"container", "data-store"}


def question_pair(questions, defaults):
    primary, competing, *_ = dict.fromkeys([*questions, *defaults])
    return {"primary_question": primary, "competing_question": competing}


def validate_scope(scope):
    fields = {"system", "primary_question", "competing_question"}
    if not isinstance(scope, dict) or scope.keys() != fields or any(
        not isinstance(value, str) or not value.strip() for value in scope.values()
    ):
        raise ValueError("A C4 reading profile needs the system ID and two nonempty reading questions")
    if scope["primary_question"] == scope["competing_question"]:
        raise ValueError("A C4 reading profile needs distinct primary and competing questions")


def rendered_scope(model, kind, scope, *, infer_system=False):
    """Check stable IDs and ownership against the rendered drawing's native geometry."""
    nodes = collection(model, "nodes", required=True)
    frames = collection(model, "containers")
    boundary = kind == "c4-container"
    if infer_system:
        systems = list(frames) if boundary else [id_ for id_, node in nodes.items() if node.get("shape") == "c4-system"]
        if len(systems) != 1:
            raise ValueError(f"Expected one system for {C4_VIEWS[kind].title}")
        scope = {**scope, "system": systems[0]}
    validate_scope(scope)
    system_id = scope["system"]
    if boundary:
        if frames.keys() != {system_id} or frames[system_id].get("parent") is not None or system_id in nodes:
            raise ValueError(f"Expected C4 system boundary {system_id!r}")
        focus = frames[system_id]
    else:
        focus = nodes.get(system_id, {})
        if frames or focus.get("shape") != "c4-system":
            raise ValueError(f"Expected C4 context system {system_id!r}")

    members, outside = [], []
    for id_, node in nodes.items():
        shape = node.get("shape")
        role = shape.removeprefix("c4-") if isinstance(shape, str) and shape.startswith("c4-") else None
        if role not in CARD_ROLES or (role == "system" and (boundary or id_ != system_id)):
            raise ValueError(f"{id_}: unexpected card in {C4_VIEWS[kind].title}")
        internal = role in INTERNAL_ROLES
        if (internal and not boundary) or node.get("parent") != (system_id if internal else None):
            raise ValueError(f"{id_}: card does not belong at this C4 scope")
        if id_ != system_id:
            (members if internal else outside).append({"id": id_, "name": text(node.get("label"), "C4 name"), "role": role})
    if boundary and not members:
        raise ValueError(f"C4 system boundary {system_id!r} needs an application or data store")

    if collection(model, "edges", required=True):
        raise ValueError("C4 relationships must be native spans")
    member_ids = {member["id"] for member in members}
    relationships = []
    for id_, span in collection(model, "spans").items():
        source, target, label = (span.get(key) for key in ("source", "target", "label"))
        if (not isinstance(source, str) or source not in nodes or not isinstance(target, str) or target not in nodes
                or source == target or span.get("head") != "filled" or span.get("line") != "solid"
                or not isinstance(label, str) or not label.strip()):
            raise ValueError(f"{id_}: expected a labelled C4 relationship between distinct cards")
        relationships.append({"id": id_, "from": source, "to": target, "label": label,
                              "crosses_boundary": (source in member_ids) != (target in member_ids)})
    return {**scope, "focus": {"id": system_id, "name": text(focus.get("label"), "C4 system name"),
                              "mark": "boundary" if boundary else "card"},
            "members": members, "outside": outside, "relationships": relationships}
