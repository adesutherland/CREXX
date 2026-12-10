#!/usr/bin/env python3
"""Focused transport contracts: python3 packages/session-broker/test_broker.py."""

import concurrent.futures
from contextlib import ExitStack, contextmanager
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
from unittest.mock import patch
from urllib.parse import urlsplit

sys.dont_write_bytecode = True

from broker_client import BrokerClient, BrokerError
from broker import Broker, Server, MAX_ASSET_BYTES, PUBLIC_ASSETS
from broker_urls import https_origin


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
        for path in ("/sessions", "/api/sessions", "/pair", "/send", "/receive", "/ack",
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
