"""Check the user-facing Checkout launcher with its real two-client round trip.

Run with a built crexx-diagram. All sources, credentials and previews stay in a
temporary private workspace; no hosted broker or real clipboard is used.
"""

import argparse
from datetime import datetime
import json
import os
from pathlib import Path
import stat
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
import time

from check_checkout_broker import check_redraw, editor_move
from check_miro import read_json, snapshot


PACKAGE = Path(__file__).resolve().parents[1]
LAUNCHER = PACKAGE / "checkout-demo"
BROKER = PACKAGE.parent / "session-broker"
CANONICAL = PACKAGE / "examples" / "astronomy-shop" / "shared"
SOURCE = "checkout-paths-revised.diagram"
INPUTS = (SOURCE, "checkout-paths.model", "shop.model")
sys.path.insert(0, str(BROKER))
from broker_client import BrokerClient, BrokerError
from test_broker import running_broker


def invoke(command, *options, env=None, reject=False, as_json=True):
    arguments = [str(LAUNCHER), command, *(str(option) for option in options)]
    if as_json and command != "code":
        arguments.append("--json")
    result = subprocess.run(arguments, capture_output=True, text=True, env=env, timeout=180)
    assert (result.returncode != 0) == reject, (arguments, result.stdout, result.stderr)
    if reject:
        return result
    if command == "code" or not as_json:
        return result.stdout
    return json.loads(result.stdout)


def assert_private(path, mode):
    details = path.lstat()
    assert not path.is_symlink() and stat.S_IMODE(details.st_mode) == mode, path
    assert details.st_uid == os.geteuid(), path


def assert_png_640(path):
    content = Path(path).read_bytes()
    assert content[:8] == b"\x89PNG\r\n\x1a\n", path
    width, height = struct.unpack(">II", content[16:24])
    assert width == 640 and height > 0, (path, width, height)


def wait_for_expiry(value):
    remaining = datetime.fromisoformat(value.replace("Z", "+00:00")).timestamp() - time.time()
    assert remaining < 10, "The test must use a short invitation TTL"
    time.sleep(max(0, remaining) + 0.1)


def forbidden_pair(public, code):
    try:
        public.pair(code)
    except BrokerError as error:
        assert error.code == "invalid_pairing", error
    else:
        raise AssertionError("A consumed or expired invitation was admitted")


def workspace_inputs(info, directory="inputs"):
    return Path(info["workspace"]) / directory


def trial(tool, work):
    broker_work = work / "broker"
    broker_work.mkdir()
    home = work / "demo-home"
    canonical = {name: (CANONICAL / name).read_bytes() for name in INPUTS}
    # Leave time for the native scene validation before pairing. Both expiry
    # checks wait on the actual deadline returned by the disposable broker.
    with running_broker(broker_work, "--pair-ttl", "9", "--session-ttl", "180") as ready:
        ready_file = broker_work / "ready.json"
        options = ("--work", home, "--tool", tool, "--ready-file", ready_file)
        first = invoke("start", *options)
        generation = Path(first["workspace"])
        initial_drawing = Path(first["drawing"])
        source = Path(first["source"])
        authored = workspace_inputs(first, "authored")
        state = generation / "session"
        connection = read_json(state / "connection.json")
        code = invoke("code", "--work", home).strip()
        assert first["status"] == "active" and first["stage"] == "published", first
        assert first["work"] == str(home) and generation.parent == home
        assert first["app_url"] is None and first["code_available"] is True
        assert_png_640(first["preview"])
        for directory in (home, generation, authored, source.parent, state):
            assert_private(directory, 0o700)
        for path in (home / "checkout-demo.json", generation / "demo.json",
                     state / "connection.json", state / "pair-code.txt"):
            assert_private(path, 0o600)
        assert {path.name: data for path, data in snapshot(authored).items()} == canonical
        assert {path.name: data for path, data in snapshot(source.parent).items()} == canonical
        assert first["pair_expires_at"].endswith("Z") and first["session_expires_at"].endswith("Z")
        assert datetime.fromisoformat(first["pair_expires_at"].replace("Z", "+00:00")) < datetime.fromisoformat(
            first["session_expires_at"].replace("Z", "+00:00"))
        public = BrokerClient(ready["url"])
        joined = public.pair(code)
        assert joined["session"] == connection["session"] and joined["token"] != connection["token"]
        forbidden_pair(public, code)
        editor = BrokerClient(ready["url"], joined["token"])
        source_client = BrokerClient(connection["url"], connection["token"])
        message = editor.receive(joined["session"])["message"]
        assert message["kind"] == "diagram.scene.v1"
        scene = message["payload"]
        assert len(scene["nodes"]) == 4 and len(scene["edges"]) == 3
        saved_drawing = snapshot(initial_drawing)
        repeated = invoke("start", *options)
        assert repeated == first, (first, repeated)
        assert read_json(state / "connection.json") == connection
        assert snapshot(initial_drawing) == saved_drawing
        assert editor.receive(joined["session"])["message"] == message
        editor.ack(joined["session"], message["id"])
        assert editor.receive(joined["session"])["message"] is None

        human = invoke("info", "--work", home, as_json=False)
        assert "UTC" in human and str(generation) in human
        if sys.platform == "darwin":
            assert " | pbcopy" in human
        for secret in (code, connection["token"], connection["session"], ready["creator"]):
            assert secret not in human and secret not in json.dumps(first), "Status disclosed a credential"

        report = editor_move(scene)
        request = "publisher-move-from-board"
        editor.send(joined["session"], request, "diagram.edit.v1", report)
        original = source.read_bytes()
        # Merely asking for information or restarting must not accept a change.
        invoke("info", "--work", home)
        wait_for_expiry(first["pair_expires_at"])
        paired_after_deadline = invoke("start", *options)
        assert paired_after_deadline["workspace"] == first["workspace"]
        assert source.read_bytes() == original
        assert source_client.receive(joined["session"])["message"]["id"] == request
        assert editor.receive(joined["session"])["message"] is None

        applied = invoke("apply", "--work", home)
        assert applied["edit"]["status"] == "applied", applied
        expected = original.replace(b"pin publisher x=288 y=0", b"pin publisher x=288 y=101")
        assert expected != original and source.read_bytes() == expected
        assert source_client.receive(joined["session"])["message"] is None
        result = editor.receive(joined["session"])["message"]
        assert result["kind"] == "diagram.result.v1" and result["payload"]["status"] == "applied"
        editor.ack(joined["session"], result["id"])
        assert_png_640(applied["preview"])
        check_redraw({"geometry": initial_drawing / "diagram.json"},
                     {"geometry": Path(applied["drawing"]) / "diagram.json"})
        assert snapshot(initial_drawing) == saved_drawing
        assert {path.name: data for path, data in snapshot(authored).items()} == canonical
        assert (source.parent / "checkout-paths.model").read_bytes() == canonical["checkout-paths.model"]
        assert (source.parent / "shop.model").read_bytes() == canonical["shop.model"]
        written = source.stat()
        idle = invoke("apply", "--work", home)
        assert idle["edit"]["status"] == "idle" and idle["drawing"] == applied["drawing"]
        assert (source.stat().st_ino, source.stat().st_mtime_ns) == (written.st_ino, written.st_mtime_ns)
        assert editor.receive(joined["session"])["message"] is None

        editor.send(joined["session"], "stale-board-edit", "diagram.edit.v1", report)
        stale = invoke("apply", "--work", home)
        assert stale["edit"]["status"] == "rejected" and source.read_bytes() == expected
        stale_result = editor.receive(joined["session"])["message"]
        assert stale_result["payload"]["status"] == "rejected"
        editor.ack(joined["session"], stale_result["id"])
        closed = invoke("close", "--work", home)
        assert closed["status"] == "closed" and Path(closed["preview"]).is_file()
        assert not (state / "connection.json").exists() and not (state / "pair-code.txt").exists()
        assert invoke("close", "--work", home)["status"] == "closed"
        try:
            editor.receive(joined["session"])
        except BrokerError as error:
            assert error.code == "unknown_session", error
        else:
            raise AssertionError("The closed session still admits a participant")
        retained = snapshot(generation)

        fresh = invoke("start", *options)
        assert fresh["workspace"] != first["workspace"]
        assert Path(fresh["source"]).read_bytes() == canonical[SOURCE]
        assert snapshot(generation) == retained and source.read_bytes() == expected
        # Model a restarted broker's empty session table while the invitation
        # is still valid. Local state must not be reported as ready again.
        absent = fresh
        absent_directory = Path(absent["workspace"])
        absent_inputs = snapshot(absent_directory / "inputs")
        absent_connection = read_json(absent_directory / "session/connection.json")
        assert time.time() < datetime.fromisoformat(absent["pair_expires_at"].replace("Z", "+00:00")).timestamp()
        assert BrokerClient(ready["url"], absent_connection["token"]).close(
            absent_connection["session"]) == {"closed": True}
        fresh = invoke("start", *options)
        assert fresh["workspace"] != absent["workspace"] and fresh["status"] == "active"
        assert snapshot(absent_directory / "inputs") == absent_inputs
        assert not (absent_directory / "session/connection.json").exists()
        assert Path(fresh["source"]).read_bytes() == canonical[SOURCE]
        fresh_code = invoke("code", "--work", home).strip()
        wait_for_expiry(fresh["pair_expires_at"])
        forbidden_pair(public, fresh_code)
        expired_inputs = snapshot(Path(fresh["workspace"]) / "inputs")
        replacement = invoke("start", *options)
        assert replacement["workspace"] != fresh["workspace"]
        assert snapshot(Path(fresh["workspace"]) / "inputs") == expired_inputs
        assert snapshot(generation) == retained
        invoke("close", "--work", home)

        insecure = work / "not-private"
        insecure.mkdir(mode=0o755)
        insecure.chmod(0o755)
        invoke("start", "--work", insecure, "--tool", tool, "--ready-file", ready_file, reject=True)
        assert not (insecure / "checkout-demo.json").exists()
        check_default_and_clipboard(tool, work, ready_file)
    assert {name: (CANONICAL / name).read_bytes() for name in INPUTS} == canonical


def check_default_and_clipboard(tool, work, ready_file):
    """The repo-root command finds the built tool and machine PATH issuer."""
    user_home = work / "user-home"
    user_home.mkdir()
    executable_dir = work / "bin"
    executable_dir.mkdir()
    issuer = executable_dir / "board-broker-issuer"
    issuer.write_text("#!" + sys.executable + "\nimport os, sys\n"
                      "os.execv(sys.executable, [sys.executable, " + repr(str(BROKER / "issue_session.py")) +
                      ", '--ready-file', " + repr(str(ready_file)) + "])\n", encoding="utf-8")
    issuer.chmod(0o700)
    environment = {**os.environ, "HOME": str(user_home), "XDG_STATE_HOME": str(user_home / "state"),
                   "CREXX_DIAGRAM": str(tool), "PATH": str(executable_dir) + os.pathsep + os.environ["PATH"]}
    environment.pop("CREXX_BROKER_ISSUER", None)
    started = invoke("start", env=environment)
    expected_home = (user_home / "Library/Application Support/cREXX/checkout-demo" if sys.platform == "darwin"
                     else user_home / "state/crexx/checkout-demo")
    assert started["work"] == str(expected_home), started
    assert invoke("info", env=environment)["workspace"] == started["workspace"]
    saved = read_json(Path(started["workspace"]) / "session/connection.json")
    if sys.platform == "darwin":
        clipboard_file = work / "fake-clipboard.txt"
        pbcopy = executable_dir / "pbcopy"
        pbcopy.write_text("#!" + sys.executable + "\nimport pathlib, sys\n"
                          "pathlib.Path(" + repr(str(clipboard_file)) + ").write_text(sys.stdin.read())\n",
                          encoding="utf-8")
        pbcopy.chmod(0o700)
        copied = invoke("start", "--copy-code", env=environment)
        assert copied["code_copied"] is True and copied["workspace"] == started["workspace"]
        assert clipboard_file.read_text().strip() == invoke("code", env=environment).strip()
        assert clipboard_file.read_text().strip() not in json.dumps(copied)
        pbcopy.write_text("#!" + sys.executable + "\nraise SystemExit(1)\n", encoding="utf-8")
        failed = invoke("start", "--copy-code", env=environment, reject=True)
        assert json.loads(failed.stdout)["workspace"] == started["workspace"]
        assert json.loads(failed.stdout)["code_copied"] is False
        assert read_json(Path(started["workspace"]) / "session/connection.json") == saved
    invoke("close", env=environment)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tool", type=Path, help="built crexx-diagram executable")
    options = parser.parse_args()
    with TemporaryDirectory(prefix="crexx-checkout-demo-") as directory:
        trial(options.tool.resolve(), Path(directory))
    print("Checkout launcher kept one scene/session across restarts, applied only on request, "
          "redrew at 640 px and retained original inputs and earlier generations.")
    print("Consumed and expired invitations failed; a paired session survived invitation expiry. "
          "A missing session was replaced inside its invitation window. Local close ended access. "
          "The default PATH issuer and private workspace passed.")


if __name__ == "__main__":
    main()
