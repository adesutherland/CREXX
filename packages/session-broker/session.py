#!/usr/bin/env python3
"""Private local session lifecycle, independent of application message kinds.

The issuer is a trusted executable using one JSON request on stdin and one JSON
response on stdout. No shell is involved. ``start`` never prints credentials;
``code`` is the only command that prints the invitation. The connector-compatible
exports live beside a dedicated .session-state directory, so closing a session
does not remove application files or receipts.

A durable starting marker precedes issuance. Its private response file permits
recovery after a local interruption. Without a complete handoff, an uncertain
start is deliberately not repeated. A failed issuer may explicitly guarantee
``{"error": {"outcome": "not_started"}}`` to permit a later explicit retry.
"""

import argparse
from contextlib import contextmanager
from datetime import datetime, timezone
import fcntl
from hashlib import sha256
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile
from urllib.parse import urlsplit

from broker_client import BrokerClient


HERE = Path(__file__).resolve().parent
OWNER = {"application": "session-broker-operator", "version": 1}
MAX_STATE_BYTES = 64 * 1024
ISSUER_TIMEOUT = 60
EXPORTS = {"connection": "connection.json", "code": "pair-code.txt"}


class SessionError(ValueError):
    """An operator error whose message contains no issuer response or secrets."""


class _IssuerUnavailable(SessionError):
    """exec failed before an issuer process was started."""


def _json(value):
    return (json.dumps(value, ensure_ascii=False, allow_nan=False, sort_keys=True,
                       separators=(",", ":")) + "\n").encode("utf-8")


def _object(raw):
    def unique(pairs):
        result = {}
        for key, value in pairs:
            if key in result:
                raise ValueError("duplicate key")
            result[key] = value
        return result

    def invalid_constant(value):
        raise ValueError("non-finite number")

    value = json.loads(raw.decode("utf-8"), object_pairs_hook=unique,
                       parse_constant=invalid_constant)
    if not isinstance(value, dict):
        raise ValueError("object required")
    return value


def _instant(value):
    if not isinstance(value, str) or not value.endswith("Z"):
        raise SessionError("Issuer expiry must be an absolute UTC timestamp ending in Z.")
    try:
        result = datetime.fromisoformat(value[:-1] + "+00:00")
        if result.utcoffset().total_seconds() != 0:
            raise ValueError()
        return result.timestamp()
    except (ValueError, AttributeError, OverflowError):
        raise SessionError("Issuer supplied an invalid expiry timestamp.") from None


def _now():
    return datetime.now(timezone.utc).timestamp()


def _timestamp():
    return datetime.now(timezone.utc).isoformat().replace("+00:00", "Z")


def _root(state):
    return Path(os.path.abspath(os.path.expanduser(os.fspath(state))))


def _check_directory(path):
    info = path.lstat()
    if (not stat.S_ISDIR(info.st_mode) or info.st_uid != os.getuid()
            or stat.S_IMODE(info.st_mode) & 0o077):
        raise SessionError("State directories must be owned, private directories (mode 0700), without symlinks.")


@contextmanager
def _locked(root, create=False):
    if create:
        root.mkdir(mode=0o700, parents=True, exist_ok=True)
    _check_directory(root)
    descriptor = os.open(root, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
    try:
        fcntl.flock(descriptor, fcntl.LOCK_EX)
        yield
    finally:
        os.close(descriptor)


def _read(path, missing=False, staging=False):
    try:
        descriptor = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    except FileNotFoundError:
        if missing:
            return None
        raise SessionError("A required private session file is missing.") from None
    except OSError:
        raise SessionError("Cannot open a private session file safely.") from None
    try:
        info = os.fstat(descriptor)
        if (not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid()
                or info.st_nlink not in ((1, 2) if staging else (1,))
                or stat.S_IMODE(info.st_mode) & 0o077):
            raise SessionError("Session files must be owned private regular files (mode 0600), without links.")
        with os.fdopen(descriptor, "rb") as stream:
            descriptor = None
            raw = stream.read(MAX_STATE_BYTES + 1)
        if len(raw) > MAX_STATE_BYTES:
            raise SessionError("A private session file exceeds the size limit.")
        return raw
    finally:
        if descriptor is not None:
            os.close(descriptor)


def _sync(directory):
    descriptor = os.open(directory, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(descriptor)
    finally:
        os.close(descriptor)


def _write_new(path, raw):
    descriptor = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600)
    try:
        with os.fdopen(descriptor, "wb") as stream:
            descriptor = None
            stream.write(raw)
            stream.flush()
            os.fsync(stream.fileno())
    finally:
        if descriptor is not None:
            os.close(descriptor)


def _private(root, create=False):
    directory = root / ".session-state"
    if not directory.exists() and not directory.is_symlink():
        if not create:
            return None
        directory.mkdir(mode=0o700)
    _check_directory(directory)
    owner = _read(directory / "owner.json", missing=True)
    if owner is None:
        # An interrupted mkdir is recoverable, but an unrelated directory is not.
        if any(directory.iterdir()) or not create:
            raise SessionError("The reserved .session-state directory is not operator-owned.")
        _write_new(directory / "owner.json", _json(OWNER))
        _sync(directory)
    elif owner != _json(OWNER):
        raise SessionError("The reserved .session-state directory belongs to another application.")
    return directory


def _load(private):
    if private is None:
        return None
    raw = _read(private / "session.json", missing=True)
    if raw is None:
        return None
    try:
        value = _object(raw)
        if (value.get("owner") != OWNER or value.get("status") not in
                ("new", "starting", "active", "closed")):
            raise ValueError()
        if value["status"] in ("starting", "active"):
            command = value["issuer"]
            if (not isinstance(command, list) or not command
                    or not all(isinstance(part, str) and part for part in command)):
                raise ValueError()
        if value["status"] == "active":
            _handoff(value["handoff"])
        return value
    except (KeyError, TypeError, ValueError, UnicodeError, RecursionError):
        raise SessionError("Private session metadata is invalid; it was preserved for reconciliation.") from None


def _save(private, value):
    # Fixed staging names are reserved inside the positively identified private
    # directory. A process interruption can leave them behind for the next call.
    pending = private / ".metadata.pending"
    if _read(pending, missing=True) is not None:
        pending.unlink()
    _write_new(pending, _json({"owner": OWNER, **value}))
    os.replace(pending, private / "session.json")
    _sync(private)


def _handoff(value):
    expected = {"url", "session", "token", "code", "pairExpiresAt", "sessionExpiresAt"}
    if not isinstance(value, dict) or set(value) != expected:
        raise SessionError("Issuer did not return the complete session handoff.")
    for name in ("session", "token", "code"):
        text = value[name]
        if (not isinstance(text, str) or not 1 <= len(text) <= 256
                or not text.isascii() or any(ord(char) <= 32 or ord(char) == 127 for char in text)):
            raise SessionError("Issuer supplied an invalid session handoff.")
    try:
        client = BrokerClient(value["url"], value["token"])
    except (TypeError, ValueError):
        raise SessionError("Issuer supplied an invalid broker URL or credential.") from None
    if client.url != value["url"].rstrip("/"):
        raise SessionError("Issuer supplied a noncanonical broker URL.")
    if _instant(value["pairExpiresAt"]) > _instant(value["sessionExpiresAt"]):
        raise SessionError("Invitation expiry cannot follow session expiry.")
    return value


def _export_bytes(handoff):
    return {"connection": _json({key: handoff[key] for key in ("url", "session", "token")}),
            "code": (handoff["code"] + "\n").encode("ascii")}


def _check_exports(root, expected):
    for key, name in EXPORTS.items():
        actual = _read(root / name, missing=True)
        if actual is not None and actual != expected[key]:
            raise SessionError("A session export was changed or belongs to another operation; it was preserved.")


def _clear_export_staging(root, private):
    for key, name in EXPORTS.items():
        pending = private / ("." + key + ".pending")
        if _read(pending, missing=True, staging=True) is None:
            continue
        pending_info = pending.lstat()
        if pending_info.st_nlink == 2:
            try:
                installed = (root / name).lstat()
            except FileNotFoundError:
                raise SessionError("A staged session export has an unexpected link; it was preserved.") from None
            if (installed.st_dev, installed.st_ino) != (pending_info.st_dev, pending_info.st_ino):
                raise SessionError("A staged session export has an unexpected link; it was preserved.")
        pending.unlink()


def _publish(root, private, handoff):
    expected = _export_bytes(handoff)
    _clear_export_staging(root, private)
    _check_exports(root, expected)
    for key, name in EXPORTS.items():
        pending = private / ("." + key + ".pending")
        if _read(pending, missing=True) is not None:
            pending.unlink()
        if _read(root / name, missing=True) is not None:
            continue
        _write_new(pending, expected[key])
        try:
            # A link publishes a complete export atomically without replacing an
            # existing file. The staging link is removed before reading it again.
            os.link(pending, root / name, follow_symlinks=False)
        except FileExistsError:
            pass
        finally:
            pending.unlink()
        if _read(root / name) != expected[key]:
            raise SessionError("A session export appeared concurrently; it was preserved.")
    _sync(root)


def _clear_exports(root, hashes):
    for key, name in EXPORTS.items():
        raw = _read(root / name, missing=True)
        if raw is None:
            continue
        if not isinstance(hashes, dict) or sha256(raw).hexdigest() != hashes.get(key):
            raise SessionError("A changed session export was preserved; remove or relocate it before starting again.")
        (root / name).unlink()
    _sync(root)


def _clear_private_handoffs(private):
    for name in ("response.json",):
        path = private / name
        if _read(path, missing=True) is not None:
            path.unlink()
    _sync(private)


def _issuer(issuer=None, ready_file=None):
    if issuer is not None and ready_file is not None:
        raise SessionError("Choose either --issuer or the local-only --ready-file.")
    if ready_file is not None:
        return [sys.executable, str(HERE / "issue_session.py"), "--ready-file", str(_root(ready_file))]
    executable = issuer if issuer is not None else os.environ.get("CREXX_BROKER_ISSUER", "board-broker-issuer")
    if not isinstance(executable, (str, os.PathLike)) or not os.fspath(executable):
        raise SessionError("Set --issuer or CREXX_BROKER_ISSUER to the private issuer executable.")
    executable = os.path.expanduser(os.fspath(executable))
    located = shutil.which(executable)
    if located is None:
        raise SessionError("Private issuer executable is unavailable; install it or pass --issuer (local tests may use --ready-file).")
    return [os.path.abspath(located)]


def _same_issuer(data, issuer, ready_file):
    if issuer is not None or ready_file is not None:
        if _issuer(issuer, ready_file) != data["issuer"]:
            raise SessionError("This state belongs to a different issuer; use its saved issuer configuration.")


def _invoke(command, request, response):
    if _read(response, missing=True) is not None:
        response.unlink()
    descriptor = os.open(response, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600)
    try:
        with os.fdopen(descriptor, "wb") as output, tempfile.TemporaryFile() as errors:
            descriptor = None
            try:
                process = subprocess.Popen(command, stdin=subprocess.PIPE,
                                           stdout=output, stderr=errors)
            except OSError:
                raise _IssuerUnavailable("Private issuer could not execute.") from None
            try:
                process.communicate(input=_json(request), timeout=ISSUER_TIMEOUT)
            except subprocess.TimeoutExpired:
                process.kill()
                process.communicate()
                output.flush()
                os.fsync(output.fileno())
                raise SessionError("Private issuer timed out; its outcome may be unknown. Retry only to recover its saved handoff.") from None
            except BaseException:
                if process.poll() is None:
                    process.kill()
                    process.wait()
                raise
            output.flush()
            os.fsync(output.fileno())
            return process.returncode
    finally:
        if descriptor is not None:
            os.close(descriptor)


def _response(private):
    raw = _read(private / "response.json", missing=True)
    if raw is None:
        return None
    try:
        return _object(raw)
    except (ValueError, UnicodeError, RecursionError):
        return None


def _not_started(result):
    return (isinstance(result, dict) and isinstance(result.get("error"), dict)
            and result["error"].get("outcome") == "not_started")


def _recover(root, private, data):
    result = _response(private)
    if _not_started(result):
        _save(private, {"status": "new"})
        _clear_private_handoffs(private)
        raise SessionError("Issuer confirmed no session was started. Correct the private-access problem, then retry start.")
    try:
        handoff = _handoff(result)
    except SessionError:
        raise SessionError("Session creation has an uncertain outcome. No second session was created; reconcile with the private issuer before using a fresh state.") from None
    active = {"status": "active", "issuer": data["issuer"], "handoff": handoff,
              "started_at": data["started_at"]}
    _save(private, active)
    _publish(root, private, handoff)
    _clear_private_handoffs(private)
    return active


def _public(root, data=None):
    status = "new" if data is None else data["status"]
    handoff = data.get("handoff") if data is not None else None
    result = {"state": str(root), "connection": str(root / EXPORTS["connection"]),
              "pair_code_file": str(root / EXPORTS["code"]),
              "metadata": str(root / ".session-state" / "session.json"),
              "status": status, "app_url": None, "pair_expires_at": None,
              "session_expires_at": None, "code_available": False}
    if handoff is not None:
        now = _now()
        expired = now >= _instant(handoff["sessionExpiresAt"])
        parsed = urlsplit(handoff["url"])
        result.update(status="expired" if expired else "active",
                      app_url=("https://" + parsed.netloc + "/app/") if parsed.scheme == "https" else None,
                      pair_expires_at=handoff["pairExpiresAt"],
                      session_expires_at=handoff["sessionExpiresAt"],
                      code_available=not expired and now < _instant(handoff["pairExpiresAt"]))
    elif data is not None:
        for key in ("pair_expires_at", "session_expires_at", "closed_at"):
            if key in data:
                result[key] = data[key]
    return result


def info(state):
    """Return local paths and expiry/status, never credentials or the code.

    Code availability is only the local expiry check; a peer may already have
    consumed the single-use invitation. This operation does not contact Hosting.
    """
    root = _root(state)
    if not root.exists() and not root.is_symlink():
        return _public(root)
    with _locked(root):
        return _public(root, _load(_private(root)))


def start_session(state, issuer=None, ready_file=None):
    """Start once, or recover/reuse the same live session; return public info."""
    root = _root(state)
    with _locked(root, create=True):
        private = _private(root, create=True)
        data = _load(private)
        if data is not None and data["status"] in ("starting", "active"):
            _same_issuer(data, issuer, ready_file)
            if data["status"] == "starting":
                data = _recover(root, private, data)
            if _public(root, data)["status"] == "expired":
                raise SessionError("The saved session has expired; close it before starting a replacement in this state.")
            _publish(root, private, data["handoff"])
            _clear_private_handoffs(private)
            return _public(root, data)
        command = _issuer(issuer, ready_file)
        if data is not None and data["status"] == "closed":
            _clear_export_staging(root, private)
            _clear_exports(root, data.get("export_hashes"))
        for name in EXPORTS.values():
            if (root / name).exists() or (root / name).is_symlink():
                raise SessionError("A connection or invitation file already exists without a live owned session; it was preserved.")
        data = {"status": "starting", "issuer": command, "started_at": _timestamp()}
        _save(private, data)
        try:
            status = _invoke(command, {"op": "start"}, private / "response.json")
        except _IssuerUnavailable:
            # exec failed: no issuer ran and therefore no remote effect occurred.
            _save(private, {"status": "new"})
            _clear_private_handoffs(private)
            raise SessionError("Private issuer could not execute; no session was started. Correct its executable and retry.") from None
        if status != 0 and not _not_started(_response(private)):
            raise SessionError("Private issuer failed with an uncertain outcome. No retry was issued; run start again only to recover a saved handoff.")
        data = _recover(root, private, data)
        return _public(root, data)


def pairing_code(state):
    """Return the invitation only for an explicit code request before expiry."""
    root = _root(state)
    if not root.exists() and not root.is_symlink():
        raise SessionError("There is no active invitation in this state.")
    with _locked(root):
        data = _load(_private(root))
        if data is None or data["status"] != "active":
            raise SessionError("There is no active invitation in this state.")
        if not _public(root, data)["code_available"]:
            raise SessionError("The invitation has expired. A paired session may still be active.")
        return data["handoff"]["code"]


def close_session(state, issuer=None, ready_file=None):
    """Close through the saved issuer and remove only owned credential exports."""
    root = _root(state)
    if not root.exists() and not root.is_symlink():
        return _public(root)
    with _locked(root):
        private = _private(root)
        data = _load(private)
        if data is None or data["status"] == "new":
            return _public(root, data)
        if data["status"] == "closed":
            _clear_export_staging(root, private)
            _clear_exports(root, data.get("export_hashes"))
            _clear_private_handoffs(private)
            return _public(root, data)
        _same_issuer(data, issuer, ready_file)
        if data["status"] == "starting":
            data = _recover(root, private, data)
        handoff = data["handoff"]
        exports = _export_bytes(handoff)
        _clear_export_staging(root, private)
        _check_exports(root, exports)
        try:
            status = _invoke(data["issuer"], {"op": "close", "session": handoff["session"],
                                              "token": handoff["token"]}, private / "response.json")
        except _IssuerUnavailable:
            raise SessionError("The saved private issuer cannot execute; credentials were retained so close can be retried.") from None
        if status != 0 or _response(private) != {"closed": True}:
            raise SessionError("Private issuer did not confirm closure; credentials were retained so close can be retried.")
        closed = {"status": "closed", "closed_at": _timestamp(),
                  "pair_expires_at": handoff["pairExpiresAt"],
                  "session_expires_at": handoff["sessionExpiresAt"],
                  "export_hashes": {key: sha256(raw).hexdigest() for key, raw in exports.items()}}
        _save(private, closed)
        _clear_exports(root, closed["export_hashes"])
        _clear_private_handoffs(private)
        return _public(root, closed)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="operation", required=True)
    for operation in ("start", "info", "code", "close"):
        command = commands.add_parser(operation)
        command.add_argument("--state", "--work", required=True, type=Path,
                             help="private local state directory")
        if operation in ("start", "close"):
            source = command.add_mutually_exclusive_group()
            source.add_argument("--issuer", help="private issuer executable (no shell arguments)")
            source.add_argument("--ready-file", type=Path, help="local broker test only")
        if operation != "code":
            command.add_argument("--json", action="store_true", help="emit machine-readable public information (the default)")
    args = parser.parse_args(argv)
    try:
        if args.operation == "code":
            print(pairing_code(args.state))
            return 0
        if args.operation == "start":
            result = start_session(args.state, args.issuer, args.ready_file)
        elif args.operation == "close":
            result = close_session(args.state, args.issuer, args.ready_file)
        else:
            result = info(args.state)
        print(_json(result).decode("utf-8"), end="")
        return 0
    except (SessionError, OSError):
        error = sys.exc_info()[1]
        message = str(error) if isinstance(error, SessionError) else "Cannot access private session state safely."
        print(_json({"error": message}).decode("utf-8"), end="", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
