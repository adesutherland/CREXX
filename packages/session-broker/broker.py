#!/usr/bin/env python3
"""A bounded, in-memory HTTP mailbox for pairs of clients.

Run with ``--ready-file PATH --port 0``. The private, atomically published
ready file contains ``url`` and the ``creator`` bearer credential. All routes
use POST and JSON: /sessions, /close, /pair, /send, /receive and /ack. Session
creation reports UTC expiry instants; monotonic deadlines enforce expiry.
Restarting discards every session.
An optional --public-origin/--app-dir pair adds a restricted /api and /app
surface behind a trusted HTTPS tunnel. The socket remains IPv4 loopback.
"""

import argparse
from collections import deque
from dataclasses import dataclass, field
from datetime import datetime, timezone
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import math
import os
from pathlib import Path
import secrets
import signal
import socket
import stat
import tempfile
import threading
import time

from broker_urls import https_origin


DEFAULT_MAX_PAYLOAD = 64 * 1024
MAX_PENDING_BYTES = 1024 * 1024
MAX_CONNECTIONS = 16
SOCKET_TIMEOUT = 5
MAX_ASSET_BYTES = 512 * 1024
PUBLIC_OPERATIONS = frozenset(("/pair", "/send", "/receive", "/ack"))
PUBLIC_ASSETS = {"index.html": "text/html; charset=utf-8",
                 "panel.html": "text/html; charset=utf-8",
                 "board.mjs": "text/javascript; charset=utf-8",
                 "session.mjs": "text/javascript; charset=utf-8"}
HEADER_NAME_CHARS = frozenset(
    "!#$%&'*+-.^_`|~0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz")


class RequestError(Exception):
    def __init__(self, status, code, message):
        super().__init__(message)
        self.status = status
        self.code = code


def json_bytes(value):
    return json.dumps(value, ensure_ascii=False, allow_nan=False,
                      sort_keys=True, separators=(",", ":")).encode("utf-8")


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("duplicate object key")
        result[key] = value
    return result


def invalid_constant(value):
    raise ValueError("non-finite JSON number")


def fields(body, expected):
    if set(body) != set(expected):
        raise RequestError(400, "invalid_request", "Unexpected request fields.")


def text_field(body, name, limit=128):
    value = body.get(name)
    if (not isinstance(value, str) or not 1 <= len(value) <= limit
            or any(ord(char) < 32 or ord(char) == 127 for char in value)):
        raise RequestError(400, "invalid_request", "Invalid " + name + ".")
    return value


def matches(actual, expected):
    return (isinstance(actual, str) and isinstance(expected, str)
            and secrets.compare_digest(actual.encode("utf-8"),
                                       expected.encode("utf-8")))


def utc_expiry(timestamp):
    return datetime.fromtimestamp(timestamp, timezone.utc).isoformat().replace("+00:00", "Z")


@dataclass
class Message:
    id: str
    kind: str
    digest: bytes
    payload: object
    size: int
    acknowledged: bool = False


@dataclass
class Session:
    tokens: list
    code: str
    pair_deadline: float
    deadline: float
    messages: dict = field(default_factory=dict)
    queues: tuple = field(default_factory=lambda: (deque(), deque()))
    pending_bytes: int = 0


class Broker:
    def __init__(self, pair_ttl=120, session_ttl=3600, max_sessions=32,
                 max_messages=256, max_payload=DEFAULT_MAX_PAYLOAD):
        self.creator = secrets.token_urlsafe(32)
        self.pair_ttl = pair_ttl
        self.session_ttl = session_ttl
        self.max_sessions = max_sessions
        self.max_messages = max_messages
        self.max_payload = max_payload
        self.sessions = {}
        self.codes = {}
        self.lock = threading.Lock()

    def _expire(self, now):
        expired = [key for key, session in self.sessions.items()
                   if now >= session.deadline
                   or (session.tokens[1] is None
                       and now >= session.pair_deadline)]
        for key in expired:
            session = self.sessions.pop(key)
            self.codes.pop(session.code, None)

    def _session(self, body, token):
        session = self.sessions.get(text_field(body, "session"))
        if session is None:
            raise RequestError(404, "unknown_session", "Unknown session.")
        for peer, credential in enumerate(session.tokens):
            if matches(token, credential):
                return session, peer
        raise RequestError(403, "forbidden", "Invalid session credential.")

    def dispatch(self, path, body, token):
        # This lock covers pairing consumption, deduplication, queues and ACKs.
        with self.lock:
            now = time.monotonic()
            self._expire(now)
            if path == "/sessions":
                fields(body, ())
                if not matches(token, self.creator):
                    raise RequestError(403, "forbidden", "Creator credential required.")
                if len(self.sessions) >= self.max_sessions:
                    raise RequestError(429, "session_limit", "Session limit reached.")
                session_id = secrets.token_urlsafe(24)
                while session_id in self.sessions:
                    session_id = secrets.token_urlsafe(24)
                code = secrets.token_urlsafe(9)
                while code in self.codes:
                    code = secrets.token_urlsafe(9)
                credential = secrets.token_urlsafe(32)
                pair_ttl = min(self.pair_ttl, self.session_ttl)
                wall_now = time.time()
                pair_expiry = utc_expiry(wall_now + pair_ttl)
                session_expiry = utc_expiry(wall_now + self.session_ttl)
                self.sessions[session_id] = Session(
                    [credential, None], code, now + pair_ttl,
                    now + self.session_ttl)
                self.codes[code] = session_id
                return {"session": session_id, "token": credential, "code": code,
                        "pairExpiresAt": pair_expiry, "sessionExpiresAt": session_expiry}

            if path == "/close":
                fields(body, ("session",))
                session, peer = self._session(body, token)
                if peer != 0:
                    raise RequestError(403, "forbidden", "Owner credential required.")
                del self.sessions[body["session"]]
                self.codes.pop(session.code, None)
                return {"closed": True}

            if path == "/pair":
                fields(body, ("code",))
                code = body["code"]
                if not isinstance(code, str) or not 1 <= len(code) <= 128:
                    raise RequestError(400, "invalid_pairing", "Invalid pairing code.")
                session_id = self.codes.pop(code, None)
                if session_id is None:
                    raise RequestError(400, "invalid_pairing", "Invalid pairing code.")
                session = self.sessions[session_id]
                credential = secrets.token_urlsafe(32)
                while credential == session.tokens[0]:
                    credential = secrets.token_urlsafe(32)
                session.tokens[1] = credential
                session.code = None
                return {"session": session_id, "token": credential}

            if path == "/send":
                fields(body, ("session", "id", "kind", "payload"))
                session, sender = self._session(body, token)
                message_id = text_field(body, "id")
                kind = text_field(body, "kind")
                encoded = json_bytes(body["payload"])
                if len(encoded) > self.max_payload:
                    raise RequestError(413, "payload_too_large", "Payload limit exceeded.")
                digest = hashlib.sha256(encoded).digest()
                key = (sender, message_id)
                previous = session.messages.get(key)
                if previous is not None:
                    if previous.kind != kind or previous.digest != digest:
                        raise RequestError(409, "id_conflict", "Message ID already used.")
                    return {"id": message_id, "acknowledged": previous.acknowledged}
                if len(session.messages) >= self.max_messages:
                    raise RequestError(429, "message_limit", "Message ID limit reached.")
                if session.pending_bytes + len(encoded) > MAX_PENDING_BYTES:
                    raise RequestError(429, "queue_limit", "Pending payload limit reached.")
                session.messages[key] = Message(message_id, kind, digest,
                                                body["payload"], len(encoded))
                session.queues[1 - sender].append(key)
                session.pending_bytes += len(encoded)
                return {"id": message_id, "acknowledged": False}

            if path == "/receive":
                fields(body, ("session",))
                session, recipient = self._session(body, token)
                queue = session.queues[recipient]
                if not queue:
                    return {"message": None}
                message = session.messages[queue[0]]
                return {"message": {"id": message.id, "kind": message.kind,
                                    "payload": message.payload}}

            if path == "/ack":
                fields(body, ("session", "id"))
                session, recipient = self._session(body, token)
                message_id = text_field(body, "id")
                key = (1 - recipient, message_id)
                message = session.messages.get(key)
                if message is None:
                    if (recipient, message_id) in session.messages:
                        raise RequestError(403, "not_recipient", "Only the recipient can ACK.")
                    raise RequestError(404, "unknown_message", "Unknown message.")
                if not message.acknowledged:
                    session.queues[recipient].remove(key)
                    session.pending_bytes -= message.size
                    message.payload = None
                    message.acknowledged = True
                # Retain the digest and ACK state until session expiry so an
                # ACKed send can be retried without delivering another copy.
                return {"id": message_id, "acknowledged": True}

            raise RequestError(404, "not_found", "Unknown endpoint.")


def load_app(directory):
    """Read the explicit, bounded public assets once; never serve filesystem paths."""
    assets = {}
    for name, content_type in PUBLIC_ASSETS.items():
        path = directory / name
        flags = os.O_RDONLY | getattr(os, "O_NOFOLLOW", 0) | getattr(os, "O_NONBLOCK", 0)
        with os.fdopen(os.open(path, flags), "rb") as stream:
            if not stat.S_ISREG(os.fstat(stream.fileno()).st_mode) or path.is_symlink():
                raise ValueError("Public app assets must be regular files: " + name)
            encoded = stream.read(MAX_ASSET_BYTES + 1)
        if len(encoded) > MAX_ASSET_BYTES:
            raise ValueError("Public app asset exceeds 512 KiB: " + name)
        assets["/app/" + name] = (encoded, content_type)
    assets["/app/"] = assets["/app/index.html"]
    return assets


class Server(ThreadingHTTPServer):
    address_family = socket.AF_INET
    daemon_threads = True
    allow_reuse_address = False
    request_queue_size = MAX_CONNECTIONS

    def __init__(self, port, broker, public_origin=None, app_dir=None):
        if (public_origin is None) != (app_dir is None):
            raise ValueError("public-origin and app-dir must be supplied together")
        self.broker = broker
        self.public_origin = https_origin(public_origin) if public_origin is not None else None
        self.public_host = self.public_origin[8:] if self.public_origin else None
        self.assets = load_app(Path(app_dir)) if app_dir is not None else {}
        self.slots = threading.BoundedSemaphore(MAX_CONNECTIONS)
        super().__init__(("127.0.0.1", port), Handler)
        self.url = "http://127.0.0.1:" + str(self.server_port)

    def get_request(self):
        connection, address = super().get_request()
        connection.settimeout(SOCKET_TIMEOUT)
        return connection, address

    def service_actions(self):
        # Reclaim expired payloads even while the clients are disconnected.
        with self.broker.lock:
            self.broker._expire(time.monotonic())

    def process_request(self, request, client_address):
        if not self.slots.acquire(blocking=False):
            self.shutdown_request(request)
            return
        try:
            super().process_request(request, client_address)
        except BaseException:
            self.slots.release()
            raise

    def process_request_thread(self, request, client_address):
        try:
            super().process_request_thread(request, client_address)
        finally:
            self.slots.release()


class Handler(BaseHTTPRequestHandler):
    server_version = "SessionBroker"
    sys_version = ""

    def log_message(self, format, *args):
        # Credentials and message contents never go into request logs.
        pass

    def _write_bytes(self, status, encoded, content_type):
        self.close_connection = True
        try:
            self.send_response(status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(encoded)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("Referrer-Policy", "no-referrer")
            self.send_header("Connection", "close")
            self.end_headers()
            if self.command != "HEAD":
                self.wfile.write(encoded)
        except (OSError, TimeoutError):
            pass

    def _write(self, status, value):
        self._write_bytes(status, json_bytes(value), "application/json; charset=utf-8")

    def _error(self, status, code, message):
        self._write(status, {"error": {"code": code, "message": message}})

    def send_error(self, code, message=None, explain=None):
        self._error(code, "invalid_request", "Invalid HTTP request.")

    def _request_headers(self):
        if self.headers.defects or any(
                not name.isascii()
                or any(char not in HEADER_NAME_CHARS for char in name)
                or any((ord(char) < 32 and char != "\t") or ord(char) == 127
                       for char in value)
                for name, value in self.headers.items()):
            raise RequestError(400, "invalid_request", "Malformed request headers.")
        if self.request_version not in ("HTTP/1.0", "HTTP/1.1"):
            raise RequestError(400, "invalid_request", "Unsupported HTTP version.")
        if sum(len(name) + len(value) + 4 for name, value in self.headers.items()) > 8192:
            raise RequestError(431, "invalid_request", "Request headers too large.")
        hosts = self.headers.get_all("Host")
        if hosts == ["127.0.0.1:" + str(self.server.server_port)]:
            return "private"
        if self.server.public_host is not None and hosts == [self.server.public_host]:
            return "public"
        # Forwarded/X-Forwarded-* are deliberately not consulted. The trusted
        # tunnel MUST preserve the public Host; rewriting it to loopback would
        # expose the private surface through that tunnel.
        raise RequestError(403, "forbidden_origin", "Invalid request host.")

    def _body(self, boundary):
        expected_origin = (self.server.public_origin if boundary == "public"
                           else self.server.url)
        origins = self.headers.get_all("Origin", [])
        if ((boundary == "public" or origins) and origins != [expected_origin]):
            raise RequestError(403, "forbidden_origin", "Cross-origin request rejected.")
        sites = self.headers.get_all("Sec-Fetch-Site", [])
        if sites and sites not in (["same-origin"], ["none"]):
            raise RequestError(403, "forbidden_origin", "Cross-origin request rejected.")
        if self.headers.get_all("Transfer-Encoding"):
            raise RequestError(400, "invalid_request", "Transfer encoding is not supported.")
        if self.headers.get_all("Content-Encoding"):
            raise RequestError(400, "invalid_request", "Content encoding is not supported.")
        if self.headers.get_all("Expect"):
            raise RequestError(417, "invalid_request", "Expect is not supported.")
        lengths = self.headers.get_all("Content-Length", [])
        if not lengths:
            raise RequestError(411, "length_required", "Content-Length required.")
        if (len(lengths) != 1 or not lengths[0].isascii()
                or not lengths[0].isdigit() or len(lengths[0]) > 10):
            raise RequestError(400, "invalid_request", "Invalid Content-Length.")
        length = int(lengths[0])
        if length > self.server.broker.max_payload + 8192:
            raise RequestError(413, "request_too_large", "Request body limit exceeded.")
        if (len(self.headers.get_all("Content-Type", [])) != 1
                or self.headers.get_content_type() != "application/json"
                or self.headers.get_content_charset("utf-8").lower() != "utf-8"):
            raise RequestError(415, "invalid_content_type", "UTF-8 JSON required.")
        authorization = self.headers.get_all("Authorization", [])
        if len(authorization) > 1:
            raise RequestError(400, "invalid_request", "Duplicate Authorization header.")
        token = None
        if authorization:
            if not authorization[0].startswith("Bearer "):
                raise RequestError(403, "forbidden", "Bearer credential required.")
            token = authorization[0][7:]
        try:
            raw = self.rfile.read(length)
        except (OSError, TimeoutError):
            raise RequestError(408, "request_timeout", "Request body timed out.") from None
        if len(raw) != length:
            raise RequestError(400, "invalid_request", "Incomplete request body.")
        try:
            body = json.loads(raw.decode("utf-8"), object_pairs_hook=unique_object,
                              parse_constant=invalid_constant)
            if not isinstance(body, dict):
                raise ValueError("request is not an object")
            # Reject escaped lone surrogates as well as malformed UTF-8.
            json_bytes(body)
        except (ValueError, UnicodeError, RecursionError):
            raise RequestError(400, "invalid_json", "Invalid JSON body.") from None
        return body, token

    def do_POST(self):
        try:
            boundary = self._request_headers()
            path = self.path
            if boundary == "public":
                if not path.startswith("/api/") or path[4:] not in PUBLIC_OPERATIONS:
                    raise RequestError(404, "not_found", "Unknown endpoint.")
                path = path[4:]
            body, token = self._body(boundary)
            result = self.server.broker.dispatch(path, body, token)
        except RequestError as error:
            self._error(error.status, error.code, str(error))
            return
        self._write(200, result)

    def do_GET(self):
        try:
            boundary = self._request_headers()
            if boundary == "private":
                raise RequestError(405, "method_not_allowed", "POST required.")
            # Miro adds launch parameters to its iframe URL. The public path
            # alone selects the immutable bytes; the query is never used.
            asset = self.server.assets.get(self.path.partition("?")[0])
            if asset is None:
                raise RequestError(404, "not_found", "Unknown asset.")
        except RequestError as error:
            self._error(error.status, error.code, str(error))
            return
        self._write_bytes(200, *asset)

    def _unsupported(self):
        self._error(405, "method_not_allowed", "Unsupported method.")

    do_HEAD = do_GET
    do_OPTIONS = _unsupported
    do_PUT = _unsupported
    do_PATCH = _unsupported
    do_DELETE = _unsupported


def publish_ready(path, value):
    """Publish complete mode-0600 JSON without replacing any existing path."""
    descriptor, temporary = tempfile.mkstemp(prefix=".session-ready-", dir=path.parent)
    try:
        with os.fdopen(descriptor, "wb") as stream:
            os.fchmod(stream.fileno(), 0o600)
            stream.write(json_bytes(value) + b"\n")
            stream.flush()
            os.fsync(stream.fileno())
            identity = os.fstat(stream.fileno())
        os.link(temporary, path)
        return identity.st_dev, identity.st_ino
    finally:
        os.unlink(temporary)


def remove_ready(path, identity):
    try:
        current = path.lstat()
        if (current.st_dev, current.st_ino) == identity:
            path.unlink()
    except FileNotFoundError:
        pass


def positive_seconds(value):
    try:
        result = float(value)
    except ValueError:
        raise argparse.ArgumentTypeError("expected positive seconds") from None
    if not math.isfinite(result) or result <= 0:
        raise argparse.ArgumentTypeError("expected positive finite seconds")
    try:
        utc_expiry(time.time() + result)
    except (OSError, OverflowError, ValueError):
        raise argparse.ArgumentTypeError("seconds exceed the UTC timestamp range") from None
    return result


def positive_integer(value):
    try:
        result = int(value)
    except ValueError:
        raise argparse.ArgumentTypeError("expected a positive integer") from None
    if result <= 0:
        raise argparse.ArgumentTypeError("expected a positive integer")
    return result


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ready-file", type=Path, required=True)
    parser.add_argument("--port", type=int, default=0)
    parser.add_argument("--pair-ttl", type=positive_seconds, default=120)
    parser.add_argument("--session-ttl", type=positive_seconds, default=3600)
    parser.add_argument("--max-sessions", type=positive_integer, default=32)
    parser.add_argument("--max-messages", type=positive_integer, default=256)
    parser.add_argument("--max-payload", type=positive_integer, default=DEFAULT_MAX_PAYLOAD)
    parser.add_argument("--public-origin", type=https_origin)
    parser.add_argument("--app-dir", type=Path)
    options = parser.parse_args(argv)
    if not 0 <= options.port <= 65535:
        parser.error("port must be between 0 and 65535")
    if options.max_payload > MAX_PENDING_BYTES:
        parser.error("max-payload cannot exceed 1048576 bytes")
    if (options.public_origin is None) != (options.app_dir is None):
        parser.error("public-origin and app-dir must be supplied together")
    broker = Broker(options.pair_ttl, options.session_ttl, options.max_sessions,
                    options.max_messages, options.max_payload)
    identity = None
    server = None

    def stop(signum, frame):
        raise KeyboardInterrupt

    signal.signal(signal.SIGTERM, stop)
    try:
        server = Server(options.port, broker, options.public_origin, options.app_dir)
        ready = {"url": server.url, "creator": broker.creator}
        if server.public_origin is not None:
            ready["public_url"] = server.public_origin + "/api"
            ready["app_url"] = server.public_origin + "/app/"
        identity = publish_ready(options.ready_file, ready)
        server.serve_forever(poll_interval=0.1)
    except KeyboardInterrupt:
        pass
    except (OSError, ValueError) as error:
        parser.exit(1, "broker: " + str(error) + "\n")
    finally:
        if server is not None:
            server.server_close()
        if identity is not None:
            remove_ready(options.ready_file, identity)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
