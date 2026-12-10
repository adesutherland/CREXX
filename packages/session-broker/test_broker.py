#!/usr/bin/env python3
"""Focused transport contracts: python3 packages/session-broker/test_broker.py."""

import concurrent.futures
from contextlib import ExitStack, contextmanager
import json
import os
from pathlib import Path
import stat
import subprocess
import sys
import tempfile
import threading
import time
import unittest

sys.dont_write_bytecode = True

from broker_client import BrokerClient, BrokerError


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


if __name__ == "__main__":
    unittest.main()
