#!/usr/bin/env python3
"""Focused transport contracts: python3 packages/session-broker/test_broker.py."""

import concurrent.futures
from contextlib import ExitStack, contextmanager
from datetime import datetime, timezone
import http.client
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import os
from pathlib import Path
import stat
import shutil
import ssl
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from unittest.mock import Mock, patch
from urllib.parse import urlsplit

sys.dont_write_bytecode = True

from broker_client import BrokerClient, BrokerError
from broker import Broker, RequestError, Server, MAX_ASSET_BYTES, PUBLIC_ASSETS
from broker_urls import https_origin
import issue_session


HERE = Path(__file__).resolve().parent


@contextmanager
def running_broker(work, *options):
    ready = work / "ready.json"
    with tempfile.TemporaryFile() as output:
        process = subprocess.Popen([sys.executable, HERE / "broker.py", "--ready-file", ready,
                                    "--port", "0", *options], stdout=output, stderr=subprocess.STDOUT)
        try:
            deadline = time.monotonic() + 10
            while not ready.exists():
                if process.poll() is not None or time.monotonic() > deadline:
                    output.seek(0)
                    raise RuntimeError("Broker failed to start: " + output.read().decode(errors="replace"))
                time.sleep(0.02)
            if os.name == "posix":
                assert stat.S_IMODE(ready.stat().st_mode) == 0o600
            yield json.loads(ready.read_text(encoding="utf-8"))
        finally:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=5)


class BrokerContractTests(unittest.TestCase):
    def setUp(self):
        stack = ExitStack()
        self.addCleanup(stack.close)
        directory = stack.enter_context(tempfile.TemporaryDirectory(prefix="session-broker-test-"))
        ready = stack.enter_context(running_broker(Path(directory)))
        self.url = ready["url"]
        self.creator = BrokerClient(self.url, ready["creator"])

    def _paired_session(self):
        created = self.creator.create()
        paired = BrokerClient(self.url).pair(created["code"])
        self.assertEqual(paired["session"], created["session"])
        self.assertNotEqual(paired["token"], created["token"])
        return (created["session"],
                BrokerClient(self.url, created["token"]),
                BrokerClient(self.url, paired["token"]))

    def _assert_error(self, status, code, operation, *args):
        with self.assertRaises(BrokerError) as caught:
            operation(*args)
        self.assertEqual(caught.exception.status, status)
        self.assertEqual(caught.exception.code, code)

    def test_unicode_annotation_retries_and_conflicting_ids(self):
        session, sender, receiver = self._paired_session()
        payload = {"text": "Review café — Ελληνικά 日本語 📝\nSecond line",
                   "anchor": {"line": 3}, "resolved": False}
        expected = {"id": "annotation-1", "kind": "text.annotation",
                    "payload": payload}
        self.assertIsNone(receiver.receive(session)["message"])

        sender.send(session, "annotation-1", "text.annotation", payload)
        sender.send(session, "annotation-1", "text.annotation", payload)
        sender.send(session, "annotation-2", "text.annotation", "Next paragraph")
        self.assertEqual(receiver.receive(session)["message"], expected)
        self.assertEqual(receiver.receive(session)["message"], expected)
        self.assertIsNone(sender.receive(session)["message"])
        self._assert_error(409, "id_conflict", sender.send, session,
                           "annotation-1", "text.annotation", {"text": "changed"})
        self._assert_error(409, "id_conflict", sender.send, session,
                           "annotation-1", "other.kind", payload)

        receiver.ack(session, "annotation-1")
        receiver.ack(session, "annotation-1")
        self.assertEqual(receiver.receive(session)["message"],
                         {"id": "annotation-2", "kind": "text.annotation", "payload": "Next paragraph"})
        receiver.ack(session, "annotation-2")
        self.assertIsNone(receiver.receive(session)["message"])
        sender.send(session, "annotation-1", "text.annotation", payload)
        self.assertIsNone(receiver.receive(session)["message"])
        self._assert_error(409, "id_conflict", sender.send, session,
                           "annotation-1", "text.annotation", {"text": "changed"})

    def test_ack_ownership_and_session_credentials(self):
        session, sender, receiver = self._paired_session()
        other_session, other_sender, other_receiver = self._paired_session()
        payload = {"text": "Keep this annotation until its recipient acknowledges it"}
        sender.send(session, "owned-1", "text.annotation", payload)

        self._assert_error(403, "not_recipient", sender.ack, session, "owned-1")
        self._assert_error(403, "forbidden", other_receiver.receive, session)
        self._assert_error(403, "forbidden", other_receiver.send, session,
                           "intruder-1", "text.annotation", payload)
        self._assert_error(403, "forbidden", other_receiver.ack, session, "owned-1")
        self.assertEqual(receiver.receive(session)["message"],
                         {"id": "owned-1", "kind": "text.annotation",
                          "payload": payload})
        self.assertIsNone(other_sender.receive(other_session)["message"])
        self.assertIsNone(other_receiver.receive(other_session)["message"])
        receiver.ack(session, "owned-1")
        self.assertIsNone(receiver.receive(session)["message"])

    def test_simultaneous_pairing_has_one_winner(self):
        created = self.creator.create()
        barrier = threading.Barrier(2)

        def pair():
            barrier.wait(timeout=5)
            try:
                return BrokerClient(self.url).pair(created["code"])
            except BrokerError as error:
                return error

        with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
            futures = [pool.submit(pair) for _ in range(2)]
            results = [future.result(timeout=10) for future in futures]
        winners = [result for result in results if isinstance(result, dict)]
        losers = [result for result in results if isinstance(result, BrokerError)]
        self.assertEqual(len(winners), 1)
        self.assertEqual(len(losers), 1)
        self.assertEqual((losers[0].status, losers[0].code),
                         (400, "invalid_pairing"))
        self.assertEqual(winners[0]["session"], created["session"])
        self.assertNotEqual(winners[0]["token"], created["token"])
        winner = BrokerClient(self.url, winners[0]["token"])
        self.assertIsNone(winner.receive(created["session"])["message"])

    def test_private_owner_close(self):
        created = self.creator.create()
        paired = BrokerClient(self.url).pair(created["code"])
        self._assert_error(403, "forbidden", self.creator.close, created["session"])
        self._assert_error(403, "forbidden", BrokerClient(self.url, paired["token"]).close,
                           created["session"])
        owner = BrokerClient(self.url, created["token"])
        self.assertEqual(owner.close(created["session"]), {"closed": True})
        self._assert_error(404, "unknown_session", owner.receive, created["session"])


class BrokerLifecycleTests(unittest.TestCase):
    def setUp(self):
        self.monotonic = 100.0
        self.wall = datetime(2026, 12, 10, 19, tzinfo=timezone.utc).timestamp()
        self.addCleanup(patch.stopall)
        patch("broker.time.monotonic", side_effect=lambda: self.monotonic).start()
        patch("broker.time.time", side_effect=lambda: self.wall).start()

    def create(self, broker):
        return broker.dispatch("/sessions", {}, broker.creator)

    def assert_request_error(self, status, code, broker, path, body, token=None):
        with self.assertRaises(RequestError) as caught:
            broker.dispatch(path, body, token)
        self.assertEqual((caught.exception.status, caught.exception.code), (status, code))

    def test_creation_reports_exact_utc_and_shorter_session_bounds_pairing(self):
        broker = Broker(pair_ttl=12.25, session_ttl=30.5)
        created = self.create(broker)
        self.assertEqual(set(created), {"session", "token", "code", "pairExpiresAt",
                                        "sessionExpiresAt"})
        self.assertEqual(created["pairExpiresAt"], "2026-12-10T19:00:12.250000Z")
        self.assertEqual(created["sessionExpiresAt"], "2026-12-10T19:00:30.500000Z")
        shorter = self.create(Broker(pair_ttl=30, session_ttl=5))
        self.assertEqual(shorter["pairExpiresAt"], "2026-12-10T19:00:05Z")
        self.assertEqual(shorter["pairExpiresAt"], shorter["sessionExpiresAt"])
        self.assert_request_error(400, "invalid_request", broker, "/sessions",
                                  {"op": "start"}, broker.creator)

    def test_clock_jumps_do_not_change_pair_or_paired_session_deadlines(self):
        broker = Broker(pair_ttl=5, session_ttl=20)
        created = self.create(broker)
        self.monotonic = 104.999
        self.wall += 86400
        paired = broker.dispatch("/pair", {"code": created["code"]}, None)
        self.assert_request_error(400, "invalid_pairing", broker, "/pair",
                                  {"code": created["code"]})
        self.monotonic = 105
        self.wall -= 172800
        self.assertEqual(broker.dispatch("/receive", {"session": created["session"]},
                                         paired["token"]), {"message": None})
        self.monotonic = 119.999
        self.assertEqual(broker.dispatch("/receive", {"session": created["session"]},
                                         paired["token"]), {"message": None})
        self.monotonic = 120
        self.assert_request_error(404, "unknown_session", broker, "/receive",
                                  {"session": created["session"]}, paired["token"])

    def test_unpaired_expiry_at_boundary_releases_capacity_and_code(self):
        for pair_ttl, session_ttl, lifetime in ((5, 20, 5), (20, 5, 5)):
            with self.subTest(pair_ttl=pair_ttl, session_ttl=session_ttl):
                self.monotonic = 100
                broker = Broker(pair_ttl=pair_ttl, session_ttl=session_ttl, max_sessions=1)
                created = self.create(broker)
                self.monotonic = 100 + lifetime - 0.001
                self.assert_request_error(429, "session_limit", broker, "/sessions", {},
                                          broker.creator)
                self.monotonic = 100 + lifetime
                replacement = self.create(broker)
                self.assertNotEqual(replacement["session"], created["session"])
                self.assert_request_error(400, "invalid_pairing", broker, "/pair",
                                          {"code": created["code"]})

    def test_close_is_user_isolated_and_releases_pending_state_and_quota(self):
        broker = Broker(max_sessions=2)
        first, other = self.create(broker), self.create(broker)
        peer = broker.dispatch("/pair", {"code": first["code"]}, None)
        broker.dispatch("/send", {"session": first["session"], "id": "text-1",
                                 "kind": "example.text.v1", "payload": {"text": "Hello"}},
                        first["token"])
        for token in (None, broker.creator, other["token"], peer["token"]):
            self.assert_request_error(403, "forbidden", broker, "/close",
                                      {"session": first["session"]}, token)
        self.assert_request_error(429, "session_limit", broker, "/sessions", {}, broker.creator)
        self.assertEqual(broker.dispatch("/close", {"session": first["session"]},
                                         first["token"]), {"closed": True})
        self.assert_request_error(404, "unknown_session", broker, "/receive",
                                  {"session": first["session"]}, peer["token"])
        self.assertEqual(broker.dispatch("/receive", {"session": other["session"]},
                                         other["token"]), {"message": None})
        replacement = self.create(broker)
        self.assertIn(replacement["session"], broker.sessions)
        broker.dispatch("/close", {"session": other["session"]}, other["token"])
        self.assert_request_error(400, "invalid_pairing", broker, "/pair", {"code": other["code"]})


class IssuerContractTests(unittest.TestCase):
    def setUp(self):
        stack = ExitStack()
        self.addCleanup(stack.close)
        self.work = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix="session-issuer-test-")))
        self.ready = stack.enter_context(running_broker(self.work, "--max-sessions", "1"))

    def invoke(self, request, ready_file=None):
        encoded = request if isinstance(request, bytes) else json.dumps(request).encode("utf-8")
        result = subprocess.run([sys.executable, HERE / "issue_session.py", "--ready-file",
                                 ready_file or self.work / "ready.json"], input=encoded,
                                capture_output=True, timeout=10)
        self.assertEqual(result.stderr, b"")
        self.assertLess(len(result.stdout), 2048)
        self.assertNotIn(self.ready["creator"].encode(), result.stdout)
        return result.returncode, json.loads(result.stdout)

    def test_start_close_retry_isolation_and_released_capacity(self):
        status, created = self.invoke({"op": "start"})
        self.assertEqual(status, 0)
        self.assertEqual(set(created), {"url", "session", "token", "code",
                                        "pairExpiresAt", "sessionExpiresAt"})
        self.assertEqual(created["url"], self.ready["url"])
        self.assertTrue(issue_session.expiry(created["pairExpiresAt"]))
        self.assertTrue(issue_session.expiry(created["sessionExpiresAt"]))
        status, full = self.invoke({"op": "start"})
        self.assertEqual(status, 1)
        self.assertEqual(full["error"]["code"], "session_limit")
        self.assertEqual(full["error"]["outcome"], "not_started")
        close = {"op": "close", "session": created["session"], "token": created["token"]}
        status, forbidden = self.invoke({**close, "token": "wrong-owner"})
        self.assertEqual((status, forbidden["error"]["code"]), (1, "forbidden"))
        peer = BrokerClient(self.ready["url"]).pair(created["code"])
        status, forbidden = self.invoke({**close, "token": peer["token"]})
        self.assertEqual((status, forbidden["error"]["code"]), (1, "forbidden"))
        self.assertEqual(self.invoke(close), (0, {"closed": True}))
        self.assertEqual(self.invoke(close), (0, {"closed": True}))
        status, replacement = self.invoke({"op": "start"})
        self.assertEqual(status, 0)
        self.assertNotEqual(replacement["session"], created["session"])

    def test_request_is_strict_bounded_and_has_no_command_or_url(self):
        requests = ({"op": "start", "url": "https://not-accepted.example/api"},
                    {"op": "start", "command": ["other-command"]},
                    {"op": "close", "session": "s"}, {"op": "shell"},
                    {"op": "close", "session": "s", "token": "line\nbreak"},
                    b'{"op":"start","op":"start"}', b'{"op":"start"}\n{}',
                    b"null", b"x" * (issue_session.MAX_REQUEST_BYTES + 1))
        for request in requests:
            with self.subTest(request=request):
                status, failed = self.invoke(request)
                self.assertEqual((status, failed["error"]["code"]), (1, "invalid_request"))
                self.assertEqual(failed["error"]["outcome"], "not_started")
        self.assertEqual(self.invoke({"op": "start"})[0], 0)

    def test_ready_file_must_be_private_and_cannot_supply_remote_control_url(self):
        bad = self.work / "bad-ready.json"
        for ready in ({"url": "https://not-private.example/api", "creator": "hidden-secret"},
                      {"url": self.ready["url"], "creator": "hidden-secret",
                       "public_url": "http://127.0.0.1:1"}):
            bad.write_text(json.dumps(ready), encoding="utf-8")
            bad.chmod(0o600)
            status, failed = self.invoke({"op": "start"}, bad)
            self.assertEqual((status, failed["error"]["code"]), (1, "invalid_ready_file"))
            self.assertNotIn("hidden-secret", json.dumps(failed))
            self.assertNotIn(str(bad), json.dumps(failed))
        if os.name == "posix":
            bad.write_text(json.dumps(self.ready), encoding="utf-8")
            bad.chmod(0o644)
            self.assertEqual(self.invoke({"op": "start"}, bad)[1]["error"]["code"],
                             "invalid_ready_file")
        bad.unlink()
        bad.symlink_to(self.work / "ready.json")
        self.assertEqual(self.invoke({"op": "start"}, bad)[1]["error"]["code"],
                         "invalid_ready_file")

    def test_aborted_output_closes_created_session_without_exposing_credentials(self):
        created = {"session": "private-session", "token": "private-owner", "code": "private-code",
                   "pairExpiresAt": "2026-12-10T20:00:00Z",
                   "sessionExpiresAt": "2026-12-11T03:00:00Z"}
        private = Mock()
        private.create.return_value = created
        with patch.object(issue_session, "read_request", return_value={"op": "start"}), \
             patch.object(issue_session, "read_ready", return_value=(private, self.ready["url"])), \
             patch.object(issue_session, "write_result", side_effect=[BrokenPipeError(), None]) as write, \
             patch.object(issue_session, "close_session", return_value={"closed": True}) as close, \
             patch.object(issue_session.signal, "signal"):
            self.assertEqual(issue_session.main(["--ready-file", str(self.work / "ready.json")]), 1)
        close.assert_called_once_with(private, created["session"], created["token"])
        failed = write.call_args.args[0]
        self.assertEqual(failed["error"]["outcome"], "not_started")
        self.assertNotIn("private-", json.dumps(failed))

    def test_lost_create_response_has_no_safe_retry_claim(self):
        private = Mock()
        private.create.side_effect = BrokerError(0, "transport_error", "hidden-secret private path")
        with patch.object(issue_session, "read_request", return_value={"op": "start"}), \
             patch.object(issue_session, "read_ready", return_value=(private, self.ready["url"])), \
             patch.object(issue_session, "write_result") as write, \
             patch.object(issue_session.signal, "signal"):
            self.assertEqual(issue_session.main(["--ready-file", str(self.work / "ready.json")]), 1)
        failed = write.call_args.args[0]
        self.assertEqual(failed["error"]["code"], "transport_error")
        self.assertNotIn("outcome", failed["error"])
        self.assertNotIn("hidden-secret", json.dumps(failed))


PUBLIC_ORIGIN = "https://pilot.example"
PUBLIC_HOST = "pilot.example"


class HostedBoundaryTests(unittest.TestCase):
    def setUp(self):
        stack = ExitStack()
        self.addCleanup(stack.close)
        self.work = Path(stack.enter_context(tempfile.TemporaryDirectory(
            prefix="session-hosted-test-")))
        self.app = self.work / "app"
        self.app.mkdir()
        for name in PUBLIC_ASSETS:
            (self.app / name).write_text("public " + name, encoding="utf-8")
        (self.app / "scene.json").write_text("private scene", encoding="utf-8")
        ready = stack.enter_context(running_broker(
            self.work, "--public-origin", PUBLIC_ORIGIN, "--app-dir", str(self.app)))
        self.url = ready["url"]
        self.assertEqual(ready["public_url"], PUBLIC_ORIGIN + "/api")
        self.assertEqual(ready["app_url"], PUBLIC_ORIGIN + "/app/")
        self.creator = BrokerClient(self.url, ready["creator"])
        self.creator_token = ready["creator"]

    def request(self, path, body=None, token=None, host=PUBLIC_HOST,
                origin=PUBLIC_ORIGIN, method="POST", extra=()):
        connection = http.client.HTTPConnection("127.0.0.1", urlsplit(self.url).port,
                                                 timeout=5)
        self.addCleanup(connection.close)
        connection.putrequest(method, path, skip_host=True, skip_accept_encoding=True)
        if host is not None:
            connection.putheader("Host", host)
        if origin is not None:
            connection.putheader("Origin", origin)
        if token is not None:
            connection.putheader("Authorization", "Bearer " + token)
        encoded = b"" if body is None else json.dumps(body).encode("utf-8")
        if method == "POST":
            connection.putheader("Content-Type", "application/json; charset=utf-8")
            connection.putheader("Content-Length", str(len(encoded)))
        for name, value in extra:
            connection.putheader(name, value)
        connection.endheaders(encoded)
        response = connection.getresponse()
        return response.status, dict(response.getheaders()), response.read()

    def json_request(self, path, body, **options):
        status, headers, encoded = self.request(path, body, **options)
        self.assertNotIn("Access-Control-Allow-Origin", headers)
        return status, json.loads(encoded)

    def test_static_allowlist_has_no_scene_or_filesystem_route(self):
        # Miro's cross-site iframe navigation must be able to load the app.
        for name in PUBLIC_ASSETS:
            status, headers, encoded = self.request(
                "/app/" + name, method="GET", origin=None,
                extra=(("Sec-Fetch-Site", "cross-site"),))
            self.assertEqual(status, 200)
            self.assertEqual(encoded, ("public " + name).encode())
            self.assertEqual(headers["Cache-Control"], "no-store")
            self.assertEqual(headers["X-Content-Type-Options"], "nosniff")
            self.assertNotIn("Access-Control-Allow-Origin", headers)
        (self.app / "index.html").write_text("changed after startup", encoding="utf-8")
        self.assertEqual(self.request("/app/", method="GET", origin=None)[2],
                         b"public index.html")
        for entry in ("/app/", "/app/panel.html"):
            status, _, body = self.request(entry + "?_miro=launch&_sdk=2",
                                           method="GET", origin=None)
            self.assertEqual((status, body), (200, self.request(entry, method="GET", origin=None)[2]))
        status, headers, encoded = self.request("/app/", method="HEAD", origin=None)
        self.assertEqual((status, encoded), (200, b""))
        self.assertEqual(int(headers["Content-Length"]), len(b"public index.html"))
        for path in ("/app", "/app/scene.json", "/app/../ready.json",
                     "/app/%2e%2e/ready.json", "/app/scene.json?_sdk=2",
                     "/app/board.mjs/extra", "/ready.json", "/sessions"):
            self.assertEqual(self.request(path, method="GET", origin=None)[0], 404, path)
        self.assertEqual(self.request("/app/", method="OPTIONS", origin=None)[0], 405)
        private_host = urlsplit(self.url).netloc
        self.assertEqual(self.request("/app/", method="GET", host=private_host,
                                      origin=None)[0], 405)

    def test_pair_exchange_and_origin_boundary(self):
        created = self.creator.create()
        code = {"code": created["code"]}
        for origin in (None, "https://other.example", "null"):
            self.assertEqual(self.json_request("/api/pair", code, origin=origin)[0], 403)
        self.assertEqual(self.json_request("/api/pair", code,
                         extra=(("Origin", PUBLIC_ORIGIN),))[0], 403)
        self.assertEqual(self.json_request("/api/pair", code,
                         extra=(("Sec-Fetch-Site", "cross-site"),))[0], 403)
        status, paired = self.json_request("/api/pair", code)
        self.assertEqual(status, 200)
        self.assertEqual(set(paired), {"session", "token"})
        self.assertEqual(paired["session"], created["session"])
        source = BrokerClient(self.url, created["token"])
        session = created["session"]
        source.send(session, "scene-1", "scene.v1", {"text": "café"})
        options = {"token": paired["token"]}
        status, received = self.json_request("/api/receive", {"session": session}, **options)
        self.assertEqual((status, received["message"]["payload"]), (200, {"text": "café"}))
        self.assertEqual(self.json_request("/api/receive", {"session": session}, **options)[1],
                         received)
        self.assertEqual(self.json_request("/api/ack", {"session": session, "id": "scene-1"},
                                          **options)[0], 200)
        self.assertIsNone(self.json_request("/api/receive", {"session": session},
                                           **options)[1]["message"])
        self.assertEqual(self.json_request("/api/send", {"session": session, "id": "edit-1",
                         "kind": "edit.v1", "payload": {"pin": 240}}, **options)[0], 200)
        self.assertEqual(source.receive(session)["message"]["payload"], {"pin": 240})
        source.ack(session, "edit-1")
        self.assertEqual(self.json_request("/api/receive", {"session": session},
                         origin="https://other.example", **options)[0], 403)

    def test_public_host_never_dispatches_private_control_routes(self):
        for path in ("/sessions", "/api/sessions", "/close", "/api/close",
                     "/pair", "/send", "/receive", "/ack",
                     "/api/../sessions", "/api/pair?extra"):
            self.assertEqual(self.json_request(path, {}, token=self.creator_token)[0], 404, path)
        for host in (None, "other.example", "localhost"):
            self.assertEqual(self.json_request("/api/pair", {"code": "unused"}, host=host,
                extra=(("Forwarded", "host=" + PUBLIC_HOST + ";proto=https"),
                       ("X-Forwarded-Host", PUBLIC_HOST),
                       ("X-Forwarded-Proto", "https")))[0], 403)
        self.assertEqual(self.json_request("/sessions", {}, token=self.creator_token,
            extra=(("X-Forwarded-Host", urlsplit(self.url).netloc),))[0], 404)
        self.assertEqual(self.json_request("/sessions", {}, token=self.creator_token,
                         host=urlsplit(self.url).netloc)[0], 403)
        # Creator operations still work privately, with no public prefix.
        self.assertIn("code", self.creator.create())

    def test_private_issuer_returns_public_participant_url_only(self):
        result = subprocess.run([sys.executable, HERE / "issue_session.py", "--ready-file",
                                 self.work / "ready.json"], input=b'{"op":"start"}',
                                capture_output=True, timeout=10)
        self.assertEqual((result.returncode, result.stderr), (0, b""))
        issued = json.loads(result.stdout)
        self.assertEqual(issued["url"], PUBLIC_ORIGIN + "/api")
        self.assertNotIn("creator", issued)
        self.assertNotIn(self.creator_token.encode(), result.stdout)
        self.assertNotIn(self.url.encode(), result.stdout)
        owner = BrokerClient(self.url, issued["token"])
        for path in ("/close", "/api/close"):
            self.assertEqual(self.json_request(path, {"session": issued["session"]},
                                               token=issued["token"])[0], 404)
        self.assertEqual(owner.close(issued["session"]), {"closed": True})

    def test_configuration_and_asset_bounds(self):
        for options in (("--public-origin", PUBLIC_ORIGIN), ("--app-dir", str(self.app)),
                        ("--public-origin", "http://pilot.example", "--app-dir", str(self.app))):
            result = subprocess.run([sys.executable, str(HERE / "broker.py"), "--ready-file",
                                     str(self.work / "invalid-ready.json"), *options],
                                    capture_output=True, timeout=5)
            self.assertEqual(result.returncode, 2)
            self.assertFalse((self.work / "invalid-ready.json").exists())
        with self.assertRaises(ValueError):
            Server(0, Broker(), PUBLIC_ORIGIN)
        (self.app / "board.mjs").write_bytes(b"x" * (MAX_ASSET_BYTES + 1))
        with self.assertRaisesRegex(ValueError, "exceeds"):
            Server(0, Broker(), PUBLIC_ORIGIN, self.app)
        (self.app / "board.mjs").unlink()
        (self.app / "board.mjs").symlink_to(self.app / "scene.json")
        with self.assertRaises((OSError, ValueError)):
            Server(0, Broker(), PUBLIC_ORIGIN, self.app)


class ClientURLTests(unittest.TestCase):
    def test_close_refuses_public_access_before_opening_a_connection(self):
        client = BrokerClient(PUBLIC_ORIGIN + "/api", "credential")
        with patch.object(client, "_request") as request:
            with self.assertRaises(BrokerError) as caught:
                client.close("session")
            self.assertEqual((caught.exception.status, caught.exception.code),
                             (0, "private_operation"))
            request.assert_not_called()

    def test_https_url_contract_and_verified_context(self):
        self.assertEqual(https_origin("https://Pilot.Example:443/"), PUBLIC_ORIGIN)
        for url in ("http://pilot.example/api", "https://pilot.example", "https://user@host/api",
                    "https://host/api?", "https://host/api#", "https://host:0/api",
                    "https://host\\evil/api", "https://host:/api", "https://host:0443/api",
                    " https://host/api", "https://host/api\n"):
            with self.subTest(url=url), self.assertRaises(ValueError):
                BrokerClient(url)
        client = BrokerClient(PUBLIC_ORIGIN + "/api/", "credential")
        with patch("broker_client.http.client.HTTPSConnection") as connection_type:
            response = connection_type.return_value.getresponse.return_value
            response.status = 200
            response.read.return_value = b'{"message":null}'
            self.assertIsNone(client.receive("session")["message"])
            context = connection_type.call_args.kwargs["context"]
            self.assertTrue(context.check_hostname)
            self.assertEqual(context.verify_mode, ssl.CERT_REQUIRED)
            request = connection_type.return_value.request.call_args
            self.assertEqual(request.args[:2], ("POST", "/api/receive"))
            self.assertEqual(request.kwargs["headers"]["Host"], PUBLIC_HOST)
            self.assertEqual(request.kwargs["headers"]["Origin"], PUBLIC_ORIGIN)
            self.assertEqual(request.kwargs["headers"]["Authorization"], "Bearer credential")
            response.status = 302
            response.read.return_value = b""
            with self.assertRaises(BrokerError) as caught:
                client.receive("session")
            self.assertEqual(caught.exception.code, "redirect_rejected")

    def test_default_loopback_has_no_public_surface(self):
        with tempfile.TemporaryDirectory(prefix="session-private-test-") as directory:
            with running_broker(Path(directory)) as ready:
                connection = http.client.HTTPConnection("127.0.0.1", urlsplit(ready["url"]).port)
                self.addCleanup(connection.close)
                connection.request("GET", "/app/", headers={"Host": PUBLIC_HOST})
                response = connection.getresponse()
                self.assertEqual(response.status, 403)
                response.read()

    @unittest.skipUnless(shutil.which("openssl"), "openssl required to mint a temporary TLS fixture")
    def test_https_rejects_untrusted_or_wrong_host_and_never_follows_redirects(self):
        with tempfile.TemporaryDirectory(prefix="session-tls-test-") as directory:
            work = Path(directory)
            key, cert = work / "key.pem", work / "cert.pem"
            config = work / "openssl.cnf"
            config.write_text("[req]\ndistinguished_name=dn\nx509_extensions=ext\nprompt=no\n"
                              "[dn]\nCN=localhost\n[ext]\nsubjectAltName=DNS:localhost\n"
                              "basicConstraints=critical,CA:TRUE\n", encoding="utf-8")
            subprocess.run([shutil.which("openssl"), "req", "-x509", "-newkey", "rsa:2048",
                            "-nodes", "-days", "1", "-keyout", str(key), "-out", str(cert),
                            "-config", str(config)], check=True, capture_output=True, timeout=15)

            class TLSHandler(BaseHTTPRequestHandler):
                def log_message(self, *args):
                    pass

                def do_POST(self):
                    self.rfile.read(int(self.headers["Content-Length"]))
                    self.server.seen.append((self.path, self.headers["Host"], self.headers["Origin"]))
                    self.send_response(302 if self.server.redirect else 200)
                    self.send_header("Location", "http://127.0.0.1:1/api/receive")
                    self.send_header("Content-Length", "16")
                    self.end_headers()
                    self.wfile.write(b'{"message":null}')

            server = HTTPServer(("127.0.0.1", 0), TLSHandler)
            server.seen = []
            server.redirect = False
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            context.load_cert_chain(cert, key)
            server.socket = context.wrap_socket(server.socket, server_side=True)
            thread = threading.Thread(target=server.serve_forever,
                                      kwargs={"poll_interval": 0.05}, daemon=True)
            thread.start()
            try:
                url = "https://localhost:" + str(server.server_port) + "/api"
                with self.assertRaises(BrokerError) as caught:
                    BrokerClient(url).receive("session")
                self.assertEqual(caught.exception.code, "transport_error")
                self.assertEqual(server.seen, [])
                trust = ssl.create_default_context(cafile=str(cert))
                with patch("broker_client.ssl.create_default_context", return_value=trust):
                    with self.assertRaises(BrokerError):
                        BrokerClient(url.replace("localhost", "127.0.0.1")).receive("session")
                    self.assertIsNone(BrokerClient(url).receive("session")["message"])
                    self.assertEqual(server.seen[-1], ("/api/receive", "localhost:" +
                                     str(server.server_port), url[:-4]))
                    server.redirect = True
                    before = len(server.seen)
                    with self.assertRaises(BrokerError) as caught:
                        BrokerClient(url).receive("session")
                    self.assertEqual(caught.exception.code, "redirect_rejected")
                    self.assertEqual(len(server.seen), before + 1)
            finally:
                server.shutdown()
                thread.join(timeout=5)
                server.server_close()


if __name__ == "__main__":
    unittest.main()
