#!/usr/bin/env python3
"""Publish a Checkout scene or accept one edit delivered by its session broker.

Run with --tool PATH --state DIR --source PATH --drawing DIR. The private
DIR/connection.json contains {"url": ..., "session": ..., "token": ...}.
The caller supplies an approved or disposable source and its placed drawing;
this example is its single source-side writer. Use --publish to send the
checked drawing to the paired editor before accepting edits.

Before view-edit, an atomic receipt records the complete candidate and its
intended source/import revision. A restarted process can recognise installation
before the completed receipt was written. Completed results have stable message
IDs and are published before acknowledgement, so a lost acknowledgement only
replays the original result. This is a local process-restart guarantee, assuming
the source/imports and private state have no other writers. It is not a
transaction spanning source and state, or a power-loss durability guarantee.
Retain the state until the session ends, then remove the disposable trial state.
"""

import argparse
import base64
from contextlib import contextmanager
import fcntl
from hashlib import sha256
import json
import os
from pathlib import Path
import stat
import subprocess
import sys
from tempfile import NamedTemporaryFile, TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "session-broker"))
from broker_client import BrokerClient


def canonical(value):
    return json.dumps(value, ensure_ascii=False, sort_keys=True, separators=(",", ":"), allow_nan=False)


def digest(value):
    return sha256(canonical(value).encode("utf-8")).hexdigest()


def source_revision(projection, updated_source=None):
    """Check the broker receipt independently against the exact local files."""
    view = Path(projection["source"]).resolve()
    paths = {view, *(Path(path).resolve() for path in projection["sources"])}
    hashes = {path: sha256(updated_source if path == view and updated_source is not None
                           else path.read_bytes()).hexdigest() for path in paths}
    return digest(sorted((os.path.relpath(path, view.parent), checksum) for path, checksum in hashes.items()))


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def write_receipt(path, value):
    """Publish a whole private receipt before advancing to the next effect."""
    with NamedTemporaryFile(mode="w", encoding="utf-8", dir=path.parent,
                            prefix=".receipt-", delete=False) as staged:
        temporary = Path(staged.name)
        try:
            staged.write(canonical(value) + "\n")
            staged.flush()
            os.fsync(staged.fileno())
        except BaseException:
            temporary.unlink(missing_ok=True)
            raise
    try:
        os.replace(temporary, path)
        descriptor = os.open(path.parent, os.O_RDONLY)
        try:
            os.fsync(descriptor)
        finally:
            os.close(descriptor)
    finally:
        temporary.unlink(missing_ok=True)


@contextmanager
def state_lock(directory):
    directory.mkdir(parents=True, exist_ok=True, mode=0o700)
    if stat.S_IMODE(directory.stat().st_mode) & 0o077:
        raise ValueError("Existing --state directory must be private (mode 0700); choose a dedicated directory")
    descriptor = os.open(directory, os.O_RDONLY)
    try:
        fcntl.flock(descriptor, fcntl.LOCK_EX)
        yield
    finally:
        os.close(descriptor)


def command(tool, *arguments):
    run = subprocess.run([str(tool), *(str(argument) for argument in arguments)],
                         capture_output=True, encoding="utf-8", timeout=120)
    if run.returncode:
        try:
            failure = json.loads(run.stderr)
            reason = failure.get("error", run.stderr.strip())
        except (json.JSONDecodeError, AttributeError):
            reason = run.stderr.strip() or run.stdout.strip()
        raise ValueError(reason or f"{arguments[0]} exited with status {run.returncode}")
    if arguments[0] == "view-edit":
        return  # The command prints a diff. Reconcile against the durable receipt below.
    result = json.loads(run.stdout)
    if not isinstance(result, dict):
        raise ValueError(f"{arguments[0]} did not return a JSON object")
    return result


def current_state(tool, source):
    projection = command(tool, "model", source, "--projection")
    return projection, source_revision(projection)


def completed(receipt, *, revision=None, reason=None):
    result = {"request": receipt["request"], "status": "rejected" if reason is not None else "applied"}
    if reason is not None:
        result["reason"] = reason
    else:
        result["sourceRevision"] = revision
    retained = {key: value for key, value in receipt.items() if key != "candidate"}
    return {**retained, "stage": "completed", "result": result}


def rejected(receipt, error):
    # Full tool diagnostics stay local. Broker peers receive a fixed description,
    # never subprocess output, local paths, source text or command arguments.
    print(canonical({"error": str(error)}), file=sys.stderr)
    text = str(error).lower()
    if "revision" in text or "stale" in text:
        reason = "The edit does not match the current source or drawing revision"
    elif isinstance(error, subprocess.TimeoutExpired):
        reason = "The local diagram check timed out"
    else:
        reason = "The local diagram check rejected the edit"
    return completed(receipt, reason=reason)


def prepare(tool, source, placed, state, receipt, message):
    if message["kind"] != "diagram.edit.v1":
        return completed(receipt, reason="Expected diagram.edit.v1")
    with TemporaryDirectory(prefix=".proposal-", dir=state) as directory:
        directory = Path(directory)
        report, candidate = directory / "review.json", directory / "candidate.diagram"
        report.write_text(canonical(message["payload"]), encoding="utf-8")
        proposal = command(tool, "miro-propose", source, placed, report, candidate)
        content = candidate.read_bytes()
        projection, before = current_state(tool, source)
        if before != proposal["source_revision"]:
            raise ValueError("Source or import revision changed while preparing the edit")
        return {**receipt, "stage": "prepared", "before": before,
                "candidate": base64.b64encode(content).decode("ascii"),
                "after": source_revision(projection, content)}


def reconcile(tool, source, receipt):
    """Never reapply an installed candidate, or infer success from stale bytes."""
    projection, revision = current_state(tool, source)
    if revision == receipt["after"]:
        return "applied", revision, projection
    if revision == receipt["before"]:
        return "pending", revision, projection
    return "changed", revision, projection


def apply_prepared(tool, source, placed, state, receipt):
    disposition, revision, projection = reconcile(tool, source, receipt)
    if disposition == "applied":
        return completed(receipt, revision=revision)
    if disposition == "changed":
        return completed(receipt, reason="The source or import revision changed after preparation")
    with TemporaryDirectory(prefix=".accept-", dir=state) as directory:
        candidate = Path(directory) / "candidate.diagram"
        content = base64.b64decode(receipt["candidate"], validate=True)
        if source_revision(projection, content) != receipt["after"]:
            raise ValueError("The prepared receipt's candidate is corrupt")
        candidate.write_bytes(content)
        try:
            command(tool, "view-edit", source, placed, candidate)
        except (ValueError, subprocess.TimeoutExpired) as error:
            # Installation can precede lost command output. Check the durable
            # intention before reporting either failure or successful acceptance.
            disposition, revision, _projection = reconcile(tool, source, receipt)
            if disposition == "applied":
                return completed(receipt, revision=revision)
            return rejected(receipt, error)
    disposition, revision, _projection = reconcile(tool, source, receipt)
    if disposition != "applied":
        return completed(receipt, reason="Accepted source does not match the prepared revision")
    return completed(receipt, revision=revision)


def exchange_one(args):
    with state_lock(args.state):
        connection = read_json(args.state / "connection.json")
        if not isinstance(connection, dict) or not all(
                isinstance(connection.get(key), str) and connection[key] for key in ("url", "session", "token")):
            raise ValueError("connection.json requires url, session and token strings")
        session = connection["session"]
        client = BrokerClient(connection["url"], connection["token"])
        if args.publish:
            with TemporaryDirectory(prefix=".publish-", dir=args.state) as directory:
                app = Path(directory) / "app"
                command(args.tool, "miro-export", args.drawing, app)
                scene = read_json(app / "scene.json")
            projection, revision = current_state(args.tool, args.source)
            if scene["sourceRevision"] != revision or scene["view"] != projection["view"]:
                raise ValueError("Draw the current view before publishing its scene")
            # A lost HTTP response can be retried without queuing a second scene.
            client.send(session, "scene-" + scene["revision"], "diagram.scene.v1", scene)
            return {"status": "published", "view": scene["view"], "revision": scene["revision"],
                    "nodes": len(scene["nodes"]), "edges": len(scene["edges"])}
        message = client.receive(session)["message"]
        if message is None:
            return {"status": "idle", "replayed": False}
        if (not isinstance(message, dict) or not isinstance(message.get("id"), str)
                or not message["id"] or not isinstance(message.get("kind"), str) or "payload" not in message):
            raise ValueError("Broker returned an invalid message envelope")
        request = message["id"]
        fingerprint = digest({"kind": message["kind"], "payload": message["payload"]})
        key = digest([session, request])
        receipts = args.state / "receipts"
        receipts.mkdir(mode=0o700, exist_ok=True)
        path = receipts / f"{key}.json"
        replayed = path.exists()
        if replayed:
            receipt = read_json(path)
            expected = {"session": session, "request": request, "fingerprint": fingerprint,
                        "source": str(args.source), "drawing": str(args.drawing)}
            if any(receipt.get(name) != value for name, value in expected.items()):
                raise ValueError("A request ID was reused with different content or source inputs")
            if receipt.get("version") != 1 or receipt.get("stage") not in ("prepared", "completed"):
                raise ValueError("The request receipt has an invalid stage")
        else:
            receipt = {"version": 1, "session": session, "request": request, "fingerprint": fingerprint,
                       "source": str(args.source), "drawing": str(args.drawing),
                       "resultId": key}
            try:
                receipt = prepare(args.tool, args.source, args.drawing / "diagram.placed",
                                  args.state, receipt, message)
            except (ValueError, subprocess.TimeoutExpired) as error:
                receipt = rejected(receipt, error)
            write_receipt(path, receipt)
        if receipt["stage"] == "prepared":
            receipt = apply_prepared(args.tool, args.source, args.drawing / "diagram.placed", args.state, receipt)
            write_receipt(path, receipt)
        # The receipt survives send/ack failures. The broker's send identity and
        # content checks make repeated publication the same outgoing message.
        client.send(session, receipt["resultId"], "diagram.result.v1", receipt["result"])
        client.ack(session, request)
        return {**receipt["result"], "replayed": replayed, "resultId": receipt["resultId"]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tool", required=True, type=Path)
    parser.add_argument("--state", required=True, type=Path)
    parser.add_argument("--source", required=True, type=Path)
    parser.add_argument("--drawing", required=True, type=Path)
    parser.add_argument("--publish", action="store_true", help="send the drawing to the session")
    args = parser.parse_args()
    for name in ("tool", "state", "source", "drawing"):
        setattr(args, name, getattr(args, name).resolve())
    try:
        response = exchange_one(args)
    except Exception as error:
        # Transport errors, including a lost ACK, are process failures. Keep the
        # completed receipt and let a fresh invocation reconnect normally.
        print(canonical({"error": str(error)}), file=sys.stderr)
        return 1
    print(canonical(response))
    return 0


if __name__ == "__main__":
    sys.exit(main())
