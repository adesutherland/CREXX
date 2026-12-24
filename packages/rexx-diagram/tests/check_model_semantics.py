"""Check shared facts, indexed queries and recovery through the diagram command."""

import argparse
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory


def write(directory, name, content):
    path = directory / name
    path.write_text(content, encoding="utf-8")
    return path


def run(tool, *args, error=False):
    process = subprocess.run([tool, *args], capture_output=True, encoding="utf-8", timeout=45)
    assert (process.returncode != 0) == error, (args, process.stdout, process.stderr)
    return json.loads(process.stderr if error else process.stdout)


def groups(result):
    return {
        (group["from"], group["to"], group["type"], group["direction"]):
        (group["count"], group["member_ids"])
        for group in result["groups"]
    }


def scoped_queries(tool, directory):
    model = write(directory, "parts.model", """model 2 parts
calls deep-call from=a21 to=b1 from-role=client to-role=server criticality=high
contains a-to-1 from=a to=a1
contains a-to-2 from=a to=a2
contains detail from=a2 to=a21
contains b-to-1 from=b to=b1
calls call-one from=a1 to=b1
calls call-two from=a1 to=b1
calls call-back from=b1 to=a1
calls model-direct from=a to=b
peers peer-link from=b1 to=a1
calls same-branch from=a1 to=a21
calls beyond from=a2 to=outside
type calls meta=relationship desc="Requests service"
type peers meta=relationship symmetric=true
type service meta=node desc="Offers a capability"
container a
container b
service a1 label="Source service"
component a2
component a21
component b1
component outside
""" + "".join(f"component other{i}\ncomponent leaf{i}\nedge unrelated{i} from=other{i} to=leaf{i}\n"
                for i in range(48)))
    overview = write(directory, "overview.diagram", """diagram 2 graph
view overview purpose="Trace the calls" audience="Maintainers" focus=a1
use "parts.model"
use "./parts.model"
show a1 label="Local label"
show a
show b
summary crossing from=a to=b type=calls
""")
    detail = write(directory, "detail.diagram", """diagram 2 graph
view detail question="Where does the client send requests?"
use "parts.model"
omit a2
expand a
show b1
links type=calls
""")
    facts = run(tool, "model", model)
    assert len(facts["nodes"]) == 103
    assert {t["id"]: t["desc"] for t in facts["types"]}["service"] == "Offers a capability"
    projection = run(tool, "model", overview, "--projection")
    assert projection["sources"] == [str(overview), str(model)]
    assert {n["id"]: n["label"] for n in projection["nodes"]}["a1"] == "Local label"
    summary, = projection["relationships"]
    assert summary["members"] == ["deep-call", "model-direct"], summary
    comparison = run(tool, "view-evidence", overview, "deep-call", "model-direct", "call-one", "call-back")
    items = comparison["views"][0]["items"]
    assert [(item["id"], item["status"], [mark["id"] for mark in item["marks"]]) for item in items] == [
        ("deep-call", "summarized", ["crossing"]), ("model-direct", "summarized", ["crossing"]),
        ("call-one", "absent", []), ("call-back", "absent", [])]
    assert [m["origin"] for m in summary["evidence"]] == ["detail", "direct"]
    deep, direct = summary["evidence"]
    assert (deep["from_role"], deep["to_role"], deep["criticality"]) == ("client", "server", "high")
    assert deep["source"]["path"] == str(model) and deep["source"]["line"] == 2
    assert direct["from"] == "a" and direct["to"] == "b"
    analysis = run(tool, "query", overview, "analysis")
    assert analysis["collapsed"] == ["b"] and analysis["mixed"] == ["a"], analysis
    assert analysis["metadata"]["focus"] == "a1"
    children = run(tool, "query", model, "between", "a", "b", "--depth", "children")
    assert groups(children) == {
        ("a", "b", "calls", "forward"): (3, ["call-one", "call-two", "model-direct"]),
        ("b", "a", "calls", "reverse"): (1, ["call-back"]),
        ("a", "b", "peers", "symmetric"): (1, ["peer-link"]),
    }, children
    descendants = run(tool, "query", overview, "between", "a", "b")
    assert groups(descendants)[("a", "b", "calls", "forward")] == (
        4, ["call-one", "call-two", "deep-call", "model-direct"])
    assert descendants["visited"] == {"nodes": 6, "relationships": 8}
    assert [m["id"] for m in descendants["direct"]] == ["model-direct"]
    assert [m["id"] for m in descendants["internal"]] == ["same-branch"]
    assert [m["id"] for m in descendants["outside"]] == ["beyond"]
    assert run(tool, "query", model, "parent", "a21")["parent"] == "a2"
    assert run(tool, "query", model, "ancestors", "a21")["ids"] == ["a2", "a"]
    assert run(tool, "query", model, "children", "a")["ids"] == ["a1", "a2"]
    assert "b1" in run(tool, "query", model, "outgoing", "a1")["neighbors"]
    assert "peer-link" in {r["id"] for r in run(tool, "query", model, "incoming", "b1")["relationships"]}
    memberships = run(tool, "query", model, "views", "a1", "--view-file", detail,
                      "--view-file", overview, "--view-file", overview)
    assert {view["id"] for view in memberships["views"]} == {"detail", "overview"}
    details = run(tool, "model", detail, "--projection")
    assert {n["id"] for n in details["nodes"]} == {"a", "a1", "a21", "b1"}
    assert {r["id"] for r in details["relationships"]} == {
        "call-one", "call-two", "call-back", "deep-call", "same-branch"
    }


def diagnostic(tool, source, code):
    result = run(tool, "check", source, error=True)
    choices = [record for record in result["diagnostics"] if record["code"] == code]
    assert len(choices) == 1, (code, result)
    record, = choices
    assert record["expected"] and record["repair"] and record["end_column"] > record["column"], record
    return record


def imports_and_errors(tool, directory):
    west = write(directory, "west.model", "model 2 west\ncomponent service label=West\n")
    east = write(directory, "east.model", "model 2 east\ncomponent service label=East\n")
    source = write(directory, "imports.diagram", """diagram 2 graph
use "west.model"
use "east.model"
show service
""")
    ambiguous = diagnostic(tool, source, "D10_AMBIGUOUS_ID")
    assert {Path(ambiguous["path"]), Path(ambiguous["related"][0]["path"])} == {west, east}
    write(directory, source.name, """diagram 2 graph
use "west.model" as=west
use "./west.model" as=west
use "./west.model" as=mirror
use "east.model" as=east
show mirror.service
show east.service
pin mirror.service x=17
""")
    projection = run(tool, "model", source, "--projection")
    assert [n["id"] for n in projection["nodes"]] == ["east.service", "west.service"]
    assert len(projection["sources"]) == 3
    assert [(item["keyword"], item["id"], item["fields"]) for item in projection["intent"]] == [
        ("pin", "west.service", {"x": "17"})
    ]

    write(directory, "bad.model", """model 2 bad
component a
component b
contains first from=a to=b
contains second from=b to=a
edge missing from=a to=unknown
""")
    fails = write(directory, "fails.diagram", """diagram 2 graph
use "bad.model"
expand a
show b
summary impossible from=a to=b type=edge
""")
    cycle = diagnostic(tool, fails, "D10_CONTAINMENT_CYCLE")
    assert cycle["line"] in (4, 5)
    missing = diagnostic(tool, fails, "D10_UNKNOWN_ENDPOINT")
    assert (missing["line"], missing["column"], missing["token"]) == (6, 24, "unknown")

    write(directory, "cycle-a.model", 'model 2 a\nuse "cycle-b.model"\n')
    write(directory, "cycle-b.model", 'model 2 b\nuse "./cycle-a.model"\n')
    write(directory, fails.name, 'diagram 2 graph\nuse "cycle-a.model"\n')
    issue = diagnostic(tool, fails, "D10_INCLUDE_CYCLE")
    assert all(path in issue["message"] for path in ("fails.diagram", "cycle-a.model", "cycle-b.model"))
    write(directory, fails.name, 'diagram 2 graph\nuse "absent.model"\n')
    issue = diagnostic(tool, fails, "D10_INCLUDE_UNAVAILABLE")
    assert issue["token"] == "absent.model" and "fails.diagram" in issue["message"]

    write(directory, fails.name, """diagram 2 graph
component a
component b
edge works from=a to=b
show a
omit a
""")
    conflict = diagnostic(tool, fails, "D10_CONFLICTING_SELECTION")
    assert conflict["line"] == 5 and conflict["related"][0]["line"] == 6
    diagnostic(tool, fails, "D10_HIDDEN_ENDPOINT")
    write(directory, fails.name, fails.read_text(encoding="utf-8").replace("omit a\n", ""))
    assert run(tool, "check", fails)["syntax"] == "valid"


def strict_mappings(tool, directory):
    write(directory, "domain.model", """model 2 domain
type service meta=node
type requests meta=relationship
service caller
service worker
requests dispatch from=caller to=worker
""")
    source = write(directory, "strict.diagram", """diagram 2 class
use "domain.model" as=app
show app.caller
show app.worker
show app.dispatch
map app.requests as=association
""")
    missing = diagnostic(tool, source, "D10_NOTATION_MAPPING")
    assert missing["token"] == "app.caller" and missing["line"] == 3
    content = source.read_text(encoding="utf-8")
    write(directory, source.name, content + "map app.service as=association\n")
    mismatch = diagnostic(tool, source, "D10_INVALID_MAPPING")
    assert mismatch["token"] == "association" and mismatch["line"] == 7
    write(directory, source.name, content + "map app.service as=class\n")
    result = run(tool, "model", source, "--projection")
    assert {item["shape"] for item in result["nodes"]} == {"class"}
    relation, = result["relationships"]
    assert (relation["type"], relation["shape"], relation["from"], relation["to"]) == (
        "app.requests", "association", "app.caller", "app.worker"
    )
    baseline = run(tool, "model", source)
    assert {item["shape"] for item in baseline["nodes"]} == {"app.service"}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("tool", type=Path)
    args = parser.parse_args()
    with TemporaryDirectory() as temporary:
        directory = Path(temporary).resolve()
        scoped_queries(args.tool.resolve(), directory)
        imports_and_errors(args.tool.resolve(), directory)
        strict_mappings(args.tool.resolve(), directory)
    print("RXDIAGRAM_MODEL_SEMANTICS_OK")


if __name__ == "__main__":
    main()
