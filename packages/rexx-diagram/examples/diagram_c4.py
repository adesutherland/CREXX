"""Expose the scope, ownership and interaction order visible in a C4 drawing."""

from diagram_edits import text
from diagram_inspector import collection
from uml_views import C4_VIEWS


# The first two kinds preserve the original reading-profile field for a system.
FOCUS = {
    "c4-context": ("system", "system"),
    "c4-container": ("system", "system"),
    "c4-component": ("focus-container", "container"),
    "c4-code": ("focus-component", "component"),
}
SYSTEMS = {"system", "external-system"}
ACTORS = SYSTEMS | {"person"}
CONTAINERS = {"container", "data-store"}
ELEMENTS = CONTAINERS | {"component"}
SYMBOLS = {"code-" + role for role in ("module", "class", "interface", "function", "method", "type")}
INSTANCES = {"container-instance", "system-instance"}
# Separate ownership (inside the focus boundary) from permitted neighbouring elements.
ROLES = {
    "c4-context": (set(), ACTORS),
    "c4-container": (CONTAINERS, {"person", "external-system"}),
    "c4-component": ({"component"}, ACTORS | CONTAINERS),
    "c4-code": (SYMBOLS, {"component", "container", "external-system"}),
    "c4-landscape": (set(), ACTORS),
    "c4-dynamic": (set(), ACTORS | ELEMENTS),
    "c4-deployment": (INSTANCES, set()),
}


def question_pair(questions, defaults):
    primary, competing, *_ = dict.fromkeys([*questions, *defaults])
    return {"primary_question": primary, "competing_question": competing}


def profile_fields(kind):
    keys = ["primary_question", "competing_question"]
    if kind in FOCUS:
        keys.append(FOCUS[kind][1])
    return keys


def validate_scope(scope, kind):
    if not isinstance(scope, dict) or set(scope) != set(profile_fields(kind)) or any(
        not isinstance(value, str) or not value.strip() for value in scope.values()
    ):
        raise ValueError(f"Invalid scope or reading questions for {kind}")
    if scope["primary_question"] == scope["competing_question"]:
        raise ValueError("A C4 reading profile needs distinct primary and competing questions")


def rendered_scope(model, kind, scope, *, infer_system=False):
    """Recover and check semantic identities using the native drawing's marks."""
    nodes = collection(model, "nodes", required=True)
    frames = collection(model, "containers")
    deploy = kind == "c4-deployment"
    focus = None
    focus_id = None
    if kind in FOCUS:
        field = FOCUS[kind][1]
        context = kind == "c4-context"
        candidates = ([id_ for id_, node in nodes.items() if node.get("shape") == "c4-system"]
                      if context else list(frames))
        if len(candidates) != 1 or context and frames:
            raise ValueError(f"Expected one focus for {C4_VIEWS[kind].title}")
        focus_id, = candidates
        if infer_system:
            scope = {**scope, field: focus_id}
        if scope.get(field) != focus_id:
            raise ValueError(f"The {kind} focus differs from the reading profile")
        owner = (nodes if context else frames)[focus_id]
        focus = {"id": focus_id, "name": text(owner.get("label"), "focus name"), "mark": "card" if context else "boundary"}
    elif bool(frames) != deploy:
        raise ValueError(f"Unexpected deployment boundaries for {kind}")
    if set(nodes) & set(frames):
        raise ValueError("C4 card and boundary IDs must be distinct")
    validate_scope(scope, kind)

    members, outside = [], []
    internal, external = ROLES[kind]
    for id_, node in nodes.items():
        shape = node.get("shape", "")
        role = shape.removeprefix("c4-") if shape.startswith("c4-") else ""
        parent = node.get("parent")
        if role in internal:
            if not parent or parent not in frames:
                raise ValueError(f"{id_}: missing {kind} owner")
        elif role not in external or parent is not None:
            raise ValueError(f"{id_}: card does not belong at this C4 scope")
        if id_ == focus_id:
            continue
        entry = {"id": id_, "name": text(node.get("label"), "C4 name"), "role": role}
        if deploy:
            runs = collection(node, "texts", required=True)
            entry.update(host=parent, logical_id=text(runs.get("logical-id", {}).get("text"), "logical ID"),
                         logical_name=text(runs.get("logical-name", {}).get("text"), "logical name"))
        (members if role in internal else outside).append(entry)
    if internal and not members:
        raise ValueError(f"Empty {kind} boundary")

    if collection(model, "edges", required=True):
        raise ValueError("C4 relationships must be native spans")
    relationships = []
    for id_, span in collection(model, "spans").items():
        source, target, label = (span.get(key) for key in ("source", "target", "label"))
        if (source not in nodes or target not in nodes or source == target or span.get("head") != "filled"
                or span.get("line") != "solid" or not isinstance(label, str) or not label.strip()):
            raise ValueError(f"{id_}: expected a labelled, directed C4 relationship between distinct cards")
        record = {"id": id_, "from": source, "to": target, "label": label,
                  "crosses_boundary": nodes[source].get("parent") != nodes[target].get("parent")}
        if kind == "c4-dynamic":
            number, dot, action = label.partition(". ")
            if not (dot and action and number.isascii() and number.isdigit()):
                raise ValueError(f"{id_}: missing interaction number or action")
            record["order"] = int(number)
        relationships.append(record)
    if kind == "c4-dynamic":
        relationships.sort(key=lambda r: r["order"])
        if not relationships or [r["order"] for r in relationships] != list(range(1, len(relationships) + 1)):
            raise ValueError("C4 interaction numbers must be consecutive and unique")
    result = {**scope, "focus": focus, "members": members, "outside": outside, "relationships": relationships}
    if deploy:
        result["hosts"] = [{"id": key, "name": frame["label"]} for key, frame in frames.items()]
    if kind in {"c4-landscape", "c4-dynamic"}:
        result["participants"] = result.pop("outside")
    return result
