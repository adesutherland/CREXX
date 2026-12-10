#!/usr/bin/env python3
"""Private operator lifecycle: python3 packages/session-broker/test_session_cli.py."""

import concurrent.futures
from contextlib import redirect_stderr, redirect_stdout
import io
import json
import os
from pathlib import Path
import stat
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.dont_write_bytecode = True

import session


HANDOFF = {"url": "https://broker.example/api", "session": "test-session",
           "token": "PRIVATE-SOURCE-TOKEN", "code": "PRIVATE-ONE-USE-CODE",
           "pairExpiresAt": "2099-01-01T00:00:00Z",
           "sessionExpiresAt": "2099-01-02T00:00:00Z"}


class SessionCliTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix="session-operator-test-")
        self.addCleanup(self.directory.cleanup)
        self.work = Path(self.directory.name)
        self.state = self.work / "state"
        self.issuer = self.work / "fake-issuer"
        self.mode = self.work / "mode"
        self.requests = self.work / "requests.jsonl"
        self.issuer.write_text(
            "#!" + sys.executable + "\n"
            "import json, os, pathlib, sys\n"
            "work = pathlib.Path(__file__).parent\n"
            "request = json.load(sys.stdin)\n"
            "fd = os.open(work / 'requests.jsonl', os.O_WRONLY | os.O_APPEND | os.O_CREAT, 0o600)\n"
            "os.write(fd, (json.dumps(request) + '\\n').encode()); os.close(fd)\n"
            "mode = (work / 'mode').read_text() if (work / 'mode').exists() else 'normal'\n"
            "if mode in ('definite', 'ambiguous'):\n"
            "    error = {'code': 'unavailable', 'message': 'PRIVATE-SOURCE-TOKEN'}\n"
            "    if mode == 'definite': error['outcome'] = 'not_started'\n"
            "    print(json.dumps({'error': error})); print('PRIVATE-SOURCE-TOKEN', file=sys.stderr); sys.exit(1)\n"
            "if request['op'] == 'close':\n"
            "    print(json.dumps({'closed': True})); sys.exit(0)\n"
            "print(" + repr(json.dumps(HANDOFF)) + ")\n",
            encoding="utf-8")
        self.issuer.chmod(0o700)

    def start(self):
        return session.start_session(self.state, issuer=self.issuer)

    def calls(self):
        if not self.requests.exists():
            return []
        return [json.loads(line) for line in self.requests.read_text().splitlines()]

    def cli(self, *arguments):
        output, errors = io.StringIO(), io.StringIO()
        with redirect_stdout(output), redirect_stderr(errors):
            result = session.main([*arguments, "--state", str(self.state)])
        return result, output.getvalue(), errors.getvalue()

    def assert_public(self, value):
        encoded = json.dumps(value)
        for secret in (HANDOFF["token"], HANDOFF["code"], "creator"):
            self.assertNotIn(secret, encoded)

    def test_lifecycle_exports_and_private_permissions(self):
        result = self.start()
        self.assertEqual(result["status"], "active")
        self.assertEqual(result["app_url"], "https://broker.example/app/")
        self.assertEqual(result["pair_expires_at"], HANDOFF["pairExpiresAt"])
        self.assertTrue(result["code_available"])
        self.assert_public(result)
        connection = self.state / "connection.json"
        self.assertEqual(json.loads(connection.read_text()),
                         {key: HANDOFF[key] for key in ("url", "session", "token")})
        self.assertEqual((self.state / "pair-code.txt").read_text(), HANDOFF["code"] + "\n")
        for directory in (self.state, self.state / ".session-state"):
            self.assertEqual(stat.S_IMODE(directory.stat().st_mode), 0o700)
        for path in self.state.rglob("*"):
            if path.is_file():
                self.assertEqual(stat.S_IMODE(path.stat().st_mode), 0o600)
        self.assertEqual(self.calls(), [{"op": "start"}])

    def test_start_reuses_live_state_and_restores_missing_export(self):
        self.start()
        (self.state / "connection.json").unlink()
        result = self.start()
        self.assertEqual(result["status"], "active")
        self.assertTrue((self.state / "connection.json").exists())
        self.assertEqual(self.calls(), [{"op": "start"}])

    def test_concurrent_start_issues_exactly_once(self):
        self.state.mkdir(mode=0o700)
        with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
            results = list(pool.map(lambda unused: self.start(), range(2)))
        self.assertEqual([result["status"] for result in results], ["active", "active"])
        self.assertEqual(self.calls(), [{"op": "start"}])

    def test_cli_shows_no_secrets_except_explicit_code(self):
        status, output, errors = self.cli("start", "--issuer", str(self.issuer), "--json")
        self.assertEqual((status, errors), (0, ""))
        self.assert_public(json.loads(output))
        status, output, errors = self.cli("info", "--json")
        self.assertEqual((status, errors), (0, ""))
        self.assert_public(json.loads(output))
        status, output, errors = self.cli("code")
        self.assertEqual((status, output, errors), (0, HANDOFF["code"] + "\n", ""))

    def test_code_expiry_does_not_claim_paired_session_expired(self):
        self.start()
        after_code = session._instant(HANDOFF["pairExpiresAt"]) + 1
        with patch.object(session, "_now", return_value=after_code):
            result = session.info(self.state)
            self.assertEqual(result["status"], "active")
            self.assertFalse(result["code_available"])
            with self.assertRaisesRegex(session.SessionError, "invitation has expired"):
                session.pairing_code(self.state)
        with patch.object(session, "_now", return_value=session._instant(HANDOFF["sessionExpiresAt"])):
            self.assertEqual(session.info(self.state)["status"], "expired")
            with self.assertRaisesRegex(session.SessionError, "close it before"):
                self.start()
        self.assertEqual(self.calls(), [{"op": "start"}])

    def test_close_preserves_application_files_and_scrubs_own_credentials(self):
        self.start()
        source = self.state / "example.diagram"
        source.write_text("application-owned source\n")
        receipts = self.state / "receipts"
        receipts.mkdir()
        receipt = receipts / "accepted.json"
        receipt.write_text('{"accepted":true}\n')
        result = session.close_session(self.state)
        self.assertEqual(result["status"], "closed")
        self.assert_public(result)
        self.assertFalse((self.state / "connection.json").exists())
        self.assertFalse((self.state / "pair-code.txt").exists())
        self.assertEqual(source.read_text(), "application-owned source\n")
        self.assertEqual(receipt.read_text(), '{"accepted":true}\n')
        self.assertEqual(self.calls(), [{"op": "start"}, {"op": "close",
                         "session": HANDOFF["session"], "token": HANDOFF["token"]}])
        for path in (self.state / ".session-state").iterdir():
            if path.is_file():
                self.assertNotIn(HANDOFF["token"], path.read_text())
                self.assertNotIn(HANDOFF["code"], path.read_text())
        session.close_session(self.state)
        self.assertEqual(len(self.calls()), 2)
        self.start()
        self.assertEqual(len(self.calls()), 3)

    def test_existing_unrelated_export_is_never_overwritten(self):
        self.state.mkdir(mode=0o700)
        path = self.state / "connection.json"
        path.write_text("unrelated data\n")
        path.chmod(0o600)
        with self.assertRaisesRegex(session.SessionError, "already exists"):
            self.start()
        self.assertEqual(path.read_text(), "unrelated data\n")
        self.assertEqual(self.calls(), [])

    def test_modified_export_blocks_close_before_remote_effect(self):
        self.start()
        path = self.state / "connection.json"
        path.write_text("changed by application\n")
        with self.assertRaisesRegex(session.SessionError, "was changed"):
            session.close_session(self.state)
        self.assertEqual(self.calls(), [{"op": "start"}])
        self.assertEqual(path.read_text(), "changed by application\n")

    def test_nonprivate_or_symlink_state_is_rejected(self):
        self.state.mkdir(mode=0o755)
        self.state.chmod(0o755)
        with self.assertRaisesRegex(session.SessionError, "mode 0700"):
            self.start()
        self.state.rmdir()
        target = self.work / "real-state"
        target.mkdir(mode=0o700)
        self.state.symlink_to(target, target_is_directory=True)
        with self.assertRaisesRegex(session.SessionError, "without symlinks"):
            self.start()
        self.assertEqual(self.calls(), [])

    def test_symlink_export_is_preserved(self):
        self.state.mkdir(mode=0o700)
        target = self.work / "unrelated"
        target.write_text("unrelated bytes")
        (self.state / "connection.json").symlink_to(target)
        with self.assertRaises(session.SessionError):
            self.start()
        self.assertEqual(target.read_text(), "unrelated bytes")
        self.assertEqual(self.calls(), [])

    def test_definite_failure_is_retryable_and_diagnostics_are_secret_free(self):
        self.mode.write_text("definite")
        status, output, errors = self.cli("start", "--issuer", str(self.issuer))
        self.assertEqual((status, output), (1, ""))
        self.assertIn("confirmed no session was started", errors)
        self.assert_public(errors)
        self.assertEqual(session.info(self.state)["status"], "new")
        self.mode.write_text("normal")
        self.assertEqual(self.start()["status"], "active")
        self.assertEqual(self.calls(), [{"op": "start"}, {"op": "start"}])

    def test_ambiguous_failure_never_issues_again(self):
        self.mode.write_text("ambiguous")
        with self.assertRaisesRegex(session.SessionError, "uncertain outcome"):
            self.start()
        self.mode.write_text("normal")
        with self.assertRaisesRegex(session.SessionError, "No second session"):
            self.start()
        self.assertEqual(session.info(self.state)["status"], "starting")
        self.assertEqual(self.calls(), [{"op": "start"}])

    def test_interrupted_start_recovers_complete_private_handoff(self):
        def interrupted(command, request, response):
            self.assertEqual(request, {"op": "start"})
            session._write_new(response, session._json(HANDOFF))
            raise KeyboardInterrupt()

        with patch.object(session, "_invoke", side_effect=interrupted):
            with self.assertRaises(KeyboardInterrupt):
                self.start()
        self.assertEqual(session.info(self.state)["status"], "starting")
        self.assertEqual(self.start()["status"], "active")
        self.assertEqual(self.calls(), [])
        self.assertFalse((self.state / ".session-state" / "response.json").exists())

    def test_interrupted_export_publication_recovers_its_own_link(self):
        self.start()
        exported = self.state / "pair-code.txt"
        pending = self.state / ".session-state" / ".code.pending"
        os.link(exported, pending)
        self.assertEqual(exported.stat().st_nlink, 2)
        self.assertEqual(self.start()["status"], "active")
        self.assertFalse(pending.exists())
        self.assertEqual(exported.stat().st_nlink, 1)
        self.assertEqual(self.calls(), [{"op": "start"}])

    def test_environment_default_and_saved_issuer(self):
        with patch.dict(os.environ, {"CREXX_BROKER_ISSUER": str(self.issuer)}):
            self.assertEqual(session.start_session(self.state)["status"], "active")
        with patch.dict(os.environ, {"CREXX_BROKER_ISSUER": "not-the-original-issuer"}):
            self.assertEqual(session.close_session(self.state)["status"], "closed")
        self.assertEqual(len(self.calls()), 2)

    def test_machine_path_default(self):
        machine_issuer = self.work / "board-broker-issuer"
        machine_issuer.write_bytes(self.issuer.read_bytes())
        machine_issuer.chmod(0o700)
        with patch.dict(os.environ, {"PATH": str(self.work)}):
            os.environ.pop("CREXX_BROKER_ISSUER", None)
            self.assertEqual(session.start_session(self.state)["status"], "active")
        self.assertEqual(self.calls(), [{"op": "start"}])

    def test_missing_executable_does_not_pin_state(self):
        with self.assertRaisesRegex(session.SessionError, "unavailable"):
            session.start_session(self.state, issuer=self.work / "missing")
        self.assertEqual(session.info(self.state)["status"], "new")
        self.assertEqual(self.start()["status"], "active")

    def test_different_explicit_issuer_never_receives_credentials(self):
        self.start()
        other = self.work / "other-issuer"
        other.write_bytes(self.issuer.read_bytes())
        other.chmod(0o700)
        with self.assertRaisesRegex(session.SessionError, "different issuer"):
            session.close_session(self.state, issuer=other)
        self.assertEqual(self.calls(), [{"op": "start"}])

    def test_exec_failure_is_definite_but_later_io_failure_is_not(self):
        self.issuer.write_text("#!/definitely/missing/interpreter\n")
        with self.assertRaisesRegex(session.SessionError, "no session was started"):
            self.start()
        self.assertEqual(session.info(self.state)["status"], "new")
        with patch.object(session, "_invoke", side_effect=OSError("private output I/O failed")):
            with self.assertRaises(OSError):
                self.start()
        self.assertEqual(session.info(self.state)["status"], "starting")

    def test_failed_close_retains_credentials_for_retry(self):
        self.start()
        self.mode.write_text("ambiguous")
        status, output, errors = self.cli("close", "--json")
        self.assertEqual((status, output), (1, ""))
        self.assert_public(errors)
        self.assertEqual(session.info(self.state)["status"], "active")
        self.assertTrue((self.state / "connection.json").exists())
        self.mode.write_text("normal")
        self.assertEqual(session.close_session(self.state)["status"], "closed")

    def test_local_ready_file_selects_only_the_sibling_helper(self):
        ready = self.work / "private-ready.json"

        def local_issuer(command, request, response):
            self.assertEqual(command, [sys.executable, str(session.HERE / "issue_session.py"),
                                       "--ready-file", str(ready)])
            self.assertEqual(request, {"op": "start"})
            session._write_new(response, session._json(HANDOFF))
            return 0

        with patch.object(session, "_invoke", side_effect=local_issuer):
            self.assertEqual(session.start_session(self.state, ready_file=ready)["status"], "active")

    def test_new_info_is_read_only(self):
        result = session.info(self.state)
        self.assertEqual(result["status"], "new")
        self.assertFalse(self.state.exists())
        self.assert_public(result)


if __name__ == "__main__":
    unittest.main()
