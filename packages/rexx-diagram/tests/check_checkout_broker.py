"""Run the four-box Checkout through two clients and a disposable loopback broker."""

import argparse
from contextlib import contextmanager
from difflib import unified_diff
from http.client import HTTPConnection
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import math
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
from threading import Thread
import time
from urllib.parse import urlsplit

PACKAGE = Path(__file__).resolve().parents[1]
BROKER = PACKAGE.parent / "session-broker"
sys.path.insert(0, str(BROKER))
from broker_client import BrokerClient, BrokerError
from test_broker import running_broker


SHOP = Path(__file__).resolve().parents[1] / "examples" / "astronomy-shop"
NODES = {"handler": "Order handler", "money": "Money arithmetic",
         "publisher": "Order publisher", "kafka": "Kafka"}
EDGES = {
    "dispatch": ("handler", "publisher", "Passes completed order", (1, 0.5), (0, 0.5)),
    "emit": ("publisher", "kafka", "Publishes event", (1, 0.5), (0, 0.5)),
    "price": ("handler", "money", "Totals prices", (0.5, 1), (0.5, 0)),
}
POINTS_TO_DP = 4 / 3


def command(tool, *args, reject=False):
    result = subprocess.run([tool, *args], capture_output=True, encoding="utf-8", timeout=60)
    assert (result.returncode != 0) == reject, (args, result.stdout, result.stderr)
    return json.loads(result.stderr if reject else result.stdout)


def snapshot(directory):
    return {path: path.read_bytes() for path in directory.rglob("*") if path.is_file()}


def read_json(path):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def check_geometry(drawing, scene):
    assert scene["version"] == 1 and scene["view"] == "checkout-paths", scene
    assert scene["revision"] == drawing["revision"], scene
    assert scene["sourceRevision"] == drawing["source_revision"], scene
    assert scene["pointsToDp"] == POINTS_TO_DP, scene
    geometry = read_json(drawing["geometry"])
    measured_nodes = {node["id"]: node for node in geometry["nodes"]}
    measured_edges = {edge["id"]: edge for edge in geometry["edges"]}
    assert len(scene["nodes"]) == len(NODES) and {node["id"] for node in scene["nodes"]} == NODES.keys(), scene
    assert len(scene["edges"]) == len(EDGES) and {edge["id"] for edge in scene["edges"]} == EDGES.keys(), scene
    for node in scene["nodes"]:
        mark = measured_nodes[node["id"]]
        assert node["label"] == NODES[node["id"]], node
        size = (mark["width"], mark["height"])
        center = (mark["x"] + size[0] / 2, mark["y"] + size[1] / 2)
        actual = (node["x"], node["y"], node["width"], node["height"])
        assert all(math.isclose(dp, points * POINTS_TO_DP) for dp, points in zip(actual, (*center, *size))), node
    for edge in scene["edges"]:
        source, target, label, start, end = EDGES[edge["id"]]
        assert (edge["source"], edge["target"], edge["label"], edge["shape"]) == (source, target, label, "straight"), edge
        measured = measured_edges[edge["id"]]["points"]
        for anchor, fraction, node_id, point in (("start", start, source, measured[0]),
                                                ("end", end, target, measured[-1])):
            assert edge[anchor] == dict(zip(("x", "y"), fraction)), edge
            node = measured_nodes[node_id]
            expected = (node["x"] + node["width"] * fraction[0], node["y"] + node["height"] * fraction[1])
            assert all(math.isclose(x, y, abs_tol=1e-5) for x, y in zip(point, expected)), (edge, point)


@contextmanager
def lose_first_ack(url):
    """Drop the actual ACK request before delivery. Forward other source traffic."""
    target = urlsplit(url)

    class Forwarder(BaseHTTPRequestHandler):
        def do_POST(self):
            body = self.rfile.read(int(self.headers["Content-Length"]))
            if self.path == "/ack" and not self.server.dropped:
                self.server.dropped.append(json.loads(body))
                self.close_connection = True
                return
            upstream = HTTPConnection(target.hostname, target.port, timeout=5)
            try:
                upstream.request("POST", self.path, body, {
                    "Content-Type": "application/json", "Authorization": self.headers["Authorization"]})
                response = upstream.getresponse()
                data = response.read()
                self.send_response(response.status)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)
            finally:
                upstream.close()

        def log_message(self, *args):
            pass

    with HTTPServer(("127.0.0.1", 0), Forwarder) as server:
        server.dropped = []
        thread = Thread(target=server.serve_forever, kwargs={"poll_interval": 0.05}, daemon=True)
        thread.start()
        try:
            yield f"http://127.0.0.1:{server.server_port}", server.dropped
        finally:
            server.shutdown()
            thread.join()


def receive_kind(client, session, kind):
    message = client.receive(session)["message"]
    assert message and message["kind"] == kind, message
    client.ack(session, message["id"])
    return message["payload"]


def editor_move(scene):
    script = Path(__file__).with_name("checkout_broker_edit.mjs")
    result = subprocess.run(["node", script], input=json.dumps(scene), text=True,
                            capture_output=True, timeout=15)
    assert result.returncode == 0, result.stderr
    return json.loads(result.stdout)


def check_redraw(before, after):
    first, last = (read_json(drawing["geometry"]) for drawing in (before, after))
    old_nodes, new_nodes = ({n["id"]: n for n in d["nodes"]} for d in (first, last))
    original, moved = old_nodes.pop("publisher"), new_nodes.pop("publisher")
    assert old_nodes == new_nodes and set(new_nodes) == {"handler", "money", "kafka"}
    assert (original["pin"], moved["pin"]) == ([288, 0], [288, 101])
    assert moved["x"] == original["x"] and moved["y"] - original["y"] == 101
    old_edges, new_edges = ({e["id"]: e for e in d["edges"]} for d in (first, last))
    assert set(old_edges) == set(new_edges) == {"dispatch", "emit", "price"}
    assert old_edges["price"] == new_edges["price"]
    for edge_id, ends, at_publisher in (("dispatch", ("handler", "publisher"), -1),
                                         ("emit", ("publisher", "kafka"), 0)):
        old, new = old_edges[edge_id], new_edges[edge_id]
        assert (new["source"], new["target"]) == ends and new["label"] == old["label"]
        fixed = 0 if at_publisher == -1 else -1
        assert old["points"][fixed] == new["points"][fixed]
        x, y = old["points"][at_publisher]
        assert new["points"][at_publisher] == [x, y + 101]


def trial(tool, work, output):
    inputs = work / "inputs"
    shutil.copytree(SHOP / "shared", inputs)
    source = inputs / "checkout-paths-revised.diagram"
    authored = snapshot(inputs)
    before_dir, after_dir = work / "before", work / "after"
    subprocess.run([tool, "draw", source, before_dir, "--placed"], check=True, timeout=60)
    before = command(tool, "miro-export", before_dir, work / "app")
    scene = read_json(work / "app/scene.json")
    before.update(geometry=before_dir / "diagram.json", source_revision=scene["sourceRevision"])
    check_geometry(before, scene)
    expected = authored[source].replace(b"pin publisher x=288 y=0", b"pin publisher x=288 y=101")
    assert expected != authored[source]
    state = work / "owner"
    state.mkdir(mode=0o700)
    worker = [sys.executable, PACKAGE / "examples/checkout_broker_client.py", "--tool", tool,
              "--state", state, "--source", source, "--drawing", before_dir]

    with running_broker(work, "--pair-ttl", "2") as ready, lose_first_ack(ready["url"]) as (fault_url, dropped):
        creator = BrokerClient(ready["url"], ready["creator"])
        owner = creator.create()
        session = owner["session"]
        source_client = BrokerClient(ready["url"], owner["token"])
        public = BrokerClient(ready["url"])
        member = public.pair(owner["code"])
        assert member["session"] == session and member["token"] != owner["token"]
        editor = BrokerClient(ready["url"], member["token"])
        with os.fdopen(os.open(state / "connection.json", os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600), "w") as stream:
            json.dump({"url": fault_url, "session": session, "token": owner["token"]}, stream)

        expired = creator.create()["code"]
        expires_by = time.monotonic() + 2.1
        published = command(*worker, "--publish")
        assert (published["status"], published["nodes"], published["edges"]) == ("published", 4, 3)
        delivered = receive_kind(editor, session, "diagram.scene.v1")
        assert delivered == scene
        command(*worker, "--publish")
        assert editor.receive(session)["message"] is None
        report = editor_move(delivered)
        request = "move-publisher"
        editor.send(session, request, "diagram.edit.v1", report)
        first = subprocess.run(worker, capture_output=True, text=True, timeout=60)
        assert dropped and dropped[0]["id"] == request, (first.stderr, dropped)
        assert first.returncode != 0, "The client should report the lost ACK"
        applied = receive_kind(editor, session, "diagram.result.v1")
        assert applied["request"] == request and applied["status"] == "applied", (applied, first.stderr)
        assert snapshot(inputs) == {**authored, source: expected}
        stale_scene = command(*worker, "--publish", reject=True)
        assert "current view" in stale_scene["error"] and editor.receive(session)["message"] is None
        written = source.stat()
        assert source_client.receive(session)["message"]["id"] == request

        # A completely fresh process resumes the same session after the result
        # was already received. Neither a second write nor a second result is due.
        resumed = command(*worker)
        assert resumed["status"] == "applied" and resumed["replayed"] is True, resumed
        idle = command(*worker)
        assert idle["status"] == "idle", idle
        assert editor.receive(session)["message"] is None

        stale_id = "second-move-from-old-scene"
        stale = {**report, "changes": [{"op": "move", "id": "publisher", "dx": 12, "dy": 0}]}
        editor.send(session, stale_id, "diagram.edit.v1", stale)
        handled = command(*worker)
        rejected = receive_kind(editor, session, "diagram.result.v1")
        assert handled["status"] == rejected["status"] == "rejected", rejected
        assert rejected["request"] == stale_id and "revision" in rejected["reason"].lower(), rejected
        assert source_client.receive(session)["message"] is None

        time.sleep(max(0, expires_by - time.monotonic()))
        try:
            public.pair(expired)
        except BrokerError as error:
            assert error.code == "invalid_pairing", error
        else:
            raise AssertionError("Expired pairing code admitted a client")
        final = source.stat()
        assert (written.st_ino, written.st_mtime_ns) == (final.st_ino, final.st_mtime_ns)
        assert snapshot(inputs) == {**authored, source: expected}

    subprocess.run([tool, "draw", source, after_dir, "--placed"], check=True, timeout=60)
    after = command(tool, "miro-export", after_dir, work / "edited")
    after.update(geometry=after_dir / "diagram.json")
    assert read_json(work / "edited/scene.json")["sourceRevision"] == applied["sourceRevision"] != before["source_revision"]
    check_redraw(before, after)
    if output:
        output.mkdir(parents=True, exist_ok=True)
        for name, drawing in (("before", before_dir), ("after", after_dir)):
            subprocess.run([tool, "export", drawing, output / f"{name}-640.png", "--width", "640"], check=True, timeout=60)
        diff = unified_diff(authored[source].decode().splitlines(True), expected.decode().splitlines(True),
                            fromfile="a/" + source.name, tofile="b/" + source.name)
        (output / "publisher.diff").write_text("".join(diff), encoding="utf-8")
    print("Published one scene. Applied one 101 pt move. Dropped its ACK. "
          "Fresh client replayed the receipt without a second write or result.")
    print("Rejected a fresh request at the old revision and an unused expired code. "
          "Only the publisher pin and its two routes changed. Pricing stayed fixed.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tool", type=Path)
    parser.add_argument("--output", type=Path, help="write 640 px previews and the source diff to this directory")
    args = parser.parse_args()
    with TemporaryDirectory(prefix="crexx-checkout-broker-") as temp:
        trial(args.tool.resolve(), Path(temp), args.output)


if __name__ == "__main__":
    main()
