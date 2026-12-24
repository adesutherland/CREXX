#!/usr/bin/env python3
"""Private one-request issuer for a fixed, operator-owned broker ready file.

An operator wrapper supplies --ready-file; stdin can only start a session or
close the session identified by its owner credential. Stdout is one JSON
object. The creator credential and private broker URL never leave this helper
when the ready file names a public participant URL.
"""

import argparse
from datetime import datetime
import json
import os
from pathlib import Path
import signal
import stat
import sys

from broker_client import BrokerClient, BrokerError


MAX_REQUEST_BYTES = 2048
MAX_READY_BYTES = 8192
ERROR_MESSAGES = {
    "invalid_request": "Expected one start or owner close request.",
    "invalid_ready_file": "Private broker configuration is unavailable or invalid.",
    "invalid_broker_response": "The private broker returned an invalid response.",
    "forbidden": "The private broker rejected the credential.",
    "session_limit": "The broker session limit has been reached.",
    "transport_error": "The private broker could not be reached reliably.",
    "broker_error": "The private broker rejected the operation.",
    "interrupted": "The private operation was interrupted.",
    "issuer_error": "The private operation could not complete.",
}


class IssuerError(Exception):
    def __init__(self, code):
        self.code = code


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("duplicate key")
        result[key] = value
    return result


def invalid_constant(value):
    raise ValueError("non-finite JSON number")


def read_object(stream, maximum):
    encoded = stream.read(maximum + 1)
    if len(encoded) > maximum:
        raise ValueError("object exceeds limit")
    value = json.loads(encoded.decode("utf-8"), object_pairs_hook=unique_object,
                       parse_constant=invalid_constant)
    if not isinstance(value, dict):
        raise ValueError("expected object")
    return value


def credential(value):
    return (isinstance(value, str) and 1 <= len(value) <= 128
            and value.isascii() and all(32 < ord(char) < 127 for char in value))


def expiry(value):
    if not isinstance(value, str) or not 20 <= len(value) <= 32 or not value.endswith("Z"):
        return False
    try:
        parsed = datetime.fromisoformat(value[:-1] + "+00:00")
        return parsed.isoformat().replace("+00:00", "Z") == value
    except ValueError:
        return False


def read_ready(path):
    try:
        flags = os.O_RDONLY | getattr(os, "O_NOFOLLOW", 0) | getattr(os, "O_NONBLOCK", 0)
        with os.fdopen(os.open(path, flags), "rb") as stream:
            info = os.fstat(stream.fileno())
            if not stat.S_ISREG(info.st_mode) or path.is_symlink():
                raise ValueError("expected regular file")
            if os.name == "posix" and (stat.S_IMODE(info.st_mode) != 0o600
                                       or info.st_uid != os.geteuid()):
                raise ValueError("expected private owner file")
            ready = read_object(stream, MAX_READY_BYTES)
        if not credential(ready.get("creator")):
            raise ValueError("missing creator")
        private = BrokerClient(ready.get("url"), ready["creator"])
        if private.remote:
            raise ValueError("expected private loopback URL")
        participant = BrokerClient(ready.get("public_url", private.url))
        if "public_url" in ready and not participant.remote:
            raise ValueError("expected public HTTPS URL")
        return private, participant.url
    except (OSError, ValueError, TypeError, UnicodeError, RecursionError):
        raise IssuerError("invalid_ready_file") from None


def read_request(stream):
    try:
        request = read_object(stream, MAX_REQUEST_BYTES)
        if request == {"op": "start"}:
            return request
        if (set(request) == {"op", "session", "token"} and request["op"] == "close"
                and credential(request["session"]) and credential(request["token"])):
            return request
    except (OSError, ValueError, TypeError, UnicodeError, RecursionError):
        pass
    raise IssuerError("invalid_request")


def close_session(private, session, token):
    owner = BrokerClient(private.url, token)
    try:
        result = owner.close(session)
    except BrokerError as error:
        if error.status == 404 and error.code == "unknown_session":
            return {"closed": True}
        raise
    if result != {"closed": True}:
        raise IssuerError("invalid_broker_response")
    return result


def write_result(value):
    encoded = json.dumps(value, ensure_ascii=True, allow_nan=False,
                         separators=(",", ":")).encode("ascii") + b"\n"
    sys.stdout.buffer.write(encoded)
    sys.stdout.buffer.flush()


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ready-file", type=Path, required=True)
    options = parser.parse_args(argv)
    created = None
    private = None
    create_attempted = False
    not_started = True

    def interrupted(signum, frame):
        raise KeyboardInterrupt

    signal.signal(signal.SIGTERM, interrupted)
    try:
        request = read_request(sys.stdin.buffer)
        private, participant_url = read_ready(options.ready_file)
        if request["op"] == "start":
            create_attempted = True
            not_started = False
            created = private.create()
            expected = {"session", "token", "code", "pairExpiresAt", "sessionExpiresAt"}
            if (set(created) != expected
                    or any(not credential(created[key]) for key in ("session", "token", "code"))
                    or any(not expiry(created[key]) for key in ("pairExpiresAt", "sessionExpiresAt"))):
                raise IssuerError("invalid_broker_response")
            write_result({"url": participant_url, **created})
            created = None
        else:
            write_result(close_session(private, request["session"], request["token"]))
        return 0
    except IssuerError as error:
        code = error.code
    except BrokerError as error:
        # Neither transport exceptions nor server-provided text are diagnostics.
        codes = {"forbidden", "session_limit", "transport_error"}
        code = error.code if error.code in codes else "broker_error"
        if create_attempted and ((error.status, error.code) in
                                 ((403, "forbidden"), (429, "session_limit"))):
            not_started = True
    except KeyboardInterrupt:
        code = "interrupted"
    except (OSError, ValueError, TypeError, UnicodeError, RecursionError):
        code = "issuer_error"
    finally:
        # A broken stdout or ordinary interruption after create must not leave
        # a forgotten session holding capacity. A hard kill or a lost create
        # response remains bounded by the broker's invitation expiry.
        if created is not None and private is not None:
            try:
                close_session(private, created["session"], created["token"])
                not_started = True
            except (BrokerError, IssuerError, KeyError, TypeError, ValueError):
                pass
    error = {"code": code, "message": ERROR_MESSAGES[code]}
    if not_started:
        error["outcome"] = "not_started"
    try:
        write_result({"error": error})
    except OSError:
        pass
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
