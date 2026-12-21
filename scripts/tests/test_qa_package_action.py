"""Exercise the registry protocol offline, including failed and mixed restores."""
from contextlib import redirect_stdout
import importlib.util
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import textwrap
import unittest
from unittest.mock import patch

SCRIPT = Path(__file__).parents[1] / "qa-package-exchange.py"
SPEC = importlib.util.spec_from_file_location("exchange", SCRIPT)
exchange = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(exchange)
PROFILES = ("linux-x86_64", "macos-arm64", "macos-x86_64", "windows-msvc", "windows-mingw")
KINDS = "bootstrap toolchain-g0 libraries native forge fixtures dependencies product compiler-g0 toolchain-g1 toolchain-g2"


class Exchange(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix="QA package ")
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.environment = dict(RUNNER_TEMP=temp.name, GITHUB_REPOSITORY="Org/CREXX",
                                GITHUB_SERVER_URL="https://github.com", GITHUB_SHA="a"*40,
                                GITHUB_ACTOR="test", GH_TOKEN="test-value", GITHUB_REF="refs/heads/develop",
                                GITHUB_WORKFLOW_REF="Org/CREXX/.github/workflows/build.yml@refs/heads/develop",
                                GITHUB_EVENT_PATH=str(self.root/"event"),
                                GITHUB_EVENT_NAME="push", GITHUB_ENV=str(self.root/"env"),
                                GITHUB_STEP_SUMMARY=str(self.root/"summary"), GITHUB_OUTPUT=str(self.root/"output"))
        self.calls = []
        self.missing = set()
        self.bad = set()
        self.incompatible = set()
        self.rejections = {}
        self.mismatch = False
        self.log = io.StringIO()

    def registry(self, args, **kwargs):
        argv = list(map(str, args))
        self.calls.append(argv)
        self.assertNotIn("test-value", argv)
        self.assertEqual("GH_TOKEN" in kwargs["env"], args[0] == "gh")
        self.assertEqual(kwargs["input"], "test-value" if args[:2] == ("oras", "login") else None)
        output, error = "", ""
        self.assertEqual(kwargs.get("timeout"), None if args[0] == sys.executable else 300)
        if args[0] == sys.executable:
            op, kind = args[2:4]
            if op == "key":
                output = "b"*64
            elif kind in self.incompatible:
                error = "stale profile"
            elif kind in self.rejections:
                error = self.rejections[kind]
            elif op == "unpack":
                args[-1].mkdir()
            else:
                self.assertEqual(op, "inspect")
        elif args[0] == "git":
            output = "e"*40 + "\trefs/heads/develop"
        elif args[0] == "gh":
            self.assertIn("Org/CREXX/.github/workflows/build.yml", args)
            self.assertIn("refs/heads/develop", args)
            self.assertTrue(args[3].is_file())
            if args[3].name.split(".")[0] in self.bad:
                error = "untrusted test-value"
        else:
            self.assertEqual(args[0], "oras")
            if args[1] != "login":
                kind = args[2].split("/qa-")[1].split(":")[0].split("@")[0]
                if args[1] == "resolve":
                    if kind in self.missing:
                        error = "manifest unknown"
                    else:
                        output = "sha256:" + "c"*64
                elif args[1] == "push":
                    self.missing.remove(kind)
                    self.assertEqual(args[-1], f"{kind}.tar.gz:application/gzip")
                else:
                    self.assertEqual(args[1], "pull")
                    self.assertIn("@sha256:", args[2])
                    args[-1].mkdir()
                    (args[-1]/(kind+".tar.gz")).write_bytes(b"bad" if self.mismatch else b"archive")
        return subprocess.CompletedProcess(args, int(bool(error)), output, error)

    def invoke(self, operation="restore", kinds="bootstrap", profile=PROFILES[0], **extra):
        dest = self.root/profile
        self.calls.clear()
        env = dict(self.environment, OPERATION=operation, KIND=kinds, CREXX_QA_PROFILE=profile,
                   DESTINATION=str(dest), **extra)
        with patch.dict(os.environ, env, clear=True), patch.object(exchange.subprocess, "run", self.registry), redirect_stdout(self.log):
            exchange.main()
        self.assertNotIn("test-value", self.log.getvalue() + (self.root/"summary").read_text())
        return dict(row.split("=", 1) for row in (self.root/"output").read_text().splitlines())

    def test_profiles_and_disjoint_kinds(self):
        for profile in PROFILES:
            result = self.invoke(kinds=KINDS, profile=profile)
            self.assertEqual(result["status"], "hit")
            self.assertEqual(result["hits"], KINDS)
            self.assertEqual(set(json.loads(result["digests"])), set(KINDS.split()))
            for kind in KINDS.split():
                self.assertTrue((Path(result["path"])/kind).is_dir())
                self.assertIn(f"ghcr.io/org/crexx/qa-{kind}:{profile}-", self.log.getvalue())
            parser = not profile.startswith("windows-")
            self.assertEqual(any(cmd[0] == "git" for cmd in self.calls), parser)
            self.assertEqual(result["parser"], "e"*40 if parser else "disabled")

    def test_one_miss_or_bad_signature_never_loses_other_inputs(self):
        self.missing.add("libraries")
        self.bad.add("native")
        self.incompatible.add("product")
        result = self.invoke(kinds="bootstrap libraries native product fixtures", REQUESTED_PARSER="d"*40)
        self.assertEqual((result["status"], result["hits"]), ("partial", "bootstrap fixtures"))
        self.assertEqual(sorted(p.name for p in Path(result["path"]).iterdir()), ["bootstrap", "fixtures"])
        self.assertFalse(any("unpack" in cmd and "native" in cmd for cmd in self.calls))
        self.assertEqual((self.root/"env").read_text().strip(), "CREXX_QA_DSL_REVISION=" + "d"*40)

    def test_cold_restore_and_failed_authentication(self):
        self.missing.add("bootstrap")
        for profile in PROFILES[:2]:
            result = self.invoke(profile=profile)
            self.assertEqual((result["status"], result["hits"], result["path"]), ("miss", "", ""))
            self.assertFalse((self.root/"env").exists())
            self.missing.clear()
            self.bad.add("bootstrap")

    def test_unpack_miss_explains_only_fixed_diagnostic_codes(self):
        reasons = {
            "toolchain-g0": ("cpu", "host CPU"),
            "forge": ("isa", "instruction set"),
            "product": ("profile", "OS, architecture or ABI"),
            "native": ("inventory", "inventory"),
            "libraries": ("archive", "archive or manifest"),
            "dependencies": ("stale", "metadata"),
            "fixtures": ("io", "I/O"),
            "compiler-g0": ("source", "source inputs"),
        }
        self.rejections = {kind: f"QA_PACKAGE_ERROR:{code}\r\n" for kind, (code, _) in reasons.items()}
        result = self.invoke(kinds="bootstrap " + " ".join(reasons))
        self.assertEqual((result["status"], result["hits"]), ("partial", "bootstrap"))
        self.assertEqual(set(json.loads(result["digests"])), {"bootstrap"})
        for log in (self.log.getvalue(), (self.root/"summary").read_text()):
            for kind, (code, explanation) in reasons.items():
                message = next(line for line in log.splitlines() if f"{kind} miss" in line)
                self.assertIn(f"[{code}]", message)
                self.assertIn(explanation, message)
                self.assertIn("sha256:" + "c"*64, message)

    def test_non_package_or_malformed_diagnostics_remain_private(self):
        for error in ("QA_PACKAGE_ERROR:testvalue", "QA_PACKAGE_ERROR:cpu\n::notice::test-value",
                      "untrusted test-value\nQA_PACKAGE_ERROR:profile", "QA_PACKAGE_ERROR:cpu\nextra"):
            with self.subTest(error=error), patch.object(exchange.subprocess, "run",
                    return_value=subprocess.CompletedProcess([], 1, "", error)):
                with self.assertRaises(exchange.ExchangeError) as raised:
                    exchange.package("unpack", "product")
                self.assertEqual(str(raised.exception), f"{Path(sys.executable).name} unpack failed (exit 1)")
        with patch.object(exchange.subprocess, "run",
                          return_value=subprocess.CompletedProcess([], 1, "", "QA_PACKAGE_ERROR:cpu")):
            with self.assertRaises(exchange.ExchangeError) as raised:
                exchange.command("oras", "pull")
            self.assertEqual(str(raised.exception), "oras pull failed (exit 1)")

    def test_real_package_cli_distinguishes_host_from_archive_rejection(self):
        archive = self.root / "test-value.tar.gz"
        archive.write_bytes(b"invalid archive")
        incompatible = "linux-x86_64" if sys.platform == "win32" else "windows-msvc"
        with patch.dict(os.environ, CREXX_QA_PROFILE=incompatible):
            for command, code in (("unpack", "profile"), ("inspect", "archive")):
                destination = self.root / "absent"
                with self.assertRaises(exchange.ExchangeError) as raised:
                    exchange.command(sys.executable, "scripts/qa-package.py", command, "bootstrap",
                                     archive, destination, cwd=SCRIPT.parents[1])
                self.assertIn(f"[{code}]", str(raised.exception))
                self.assertNotIn("test-value", str(raised.exception))
                self.assertFalse(destination.exists())

    def test_publication_reuses_verified_tags_and_verifies_fresh_bytes(self):
        for profile in PROFILES:
            dest = self.root/profile
            dest.mkdir()
            if not profile.startswith("windows-"):
                (dest/"parser-revision").write_text("a"*40)
            (dest/"native.tar.gz").write_bytes(b"archive")
            self.missing.add("native")
            result = self.invoke("publish", "bootstrap native", profile)
            self.assertEqual((result["published"], result["unchanged"]), ("native", "bootstrap"))
            self.assertEqual(sum("push" in cmd for cmd in self.calls), 1)
            self.assertEqual(sum("--source-digest" in cmd for cmd in self.calls), 2)
            self.assertEqual(self.invoke("publish", "bootstrap", profile)["status"], "unchanged")
            self.assertFalse(any("push" in cmd for cmd in self.calls))

    def test_publication_timeout_preserves_digest_and_readback(self):
        dest = self.root/PROFILES[0]
        dest.mkdir()
        (dest/"parser-revision").write_text("a"*40)
        (dest/"native.tar.gz").write_bytes(b"archive")
        registry = self.registry
        for operation, after, repeated, mismatch in (
                ("push", False, False, False), ("push", True, False, False),
                ("pull", True, False, False), ("pull", True, True, False),
                ("push", True, False, True)):
            with self.subTest(operation=operation, after=after, repeated=repeated, mismatch=mismatch):
                self.missing.add("native")
                self.mismatch = mismatch
                attempts = []

                def interrupted(args, **kwargs):
                    if args[:2] == ("oras", operation):
                        attempts.append(args)
                        if len(attempts) == 1 or repeated:
                            if after:
                                registry(args, **kwargs)
                            raise subprocess.TimeoutExpired(args, 300)
                    return registry(args, **kwargs)

                with patch.object(self, "registry", interrupted):
                    if repeated or mismatch:
                        reason = "TimeoutExpired" if repeated else "readback mismatch"
                        with self.assertRaisesRegex(exchange.ExchangeError, reason):
                            self.invoke("publish", "native")
                    else:
                        self.assertEqual(self.invoke("publish", "native")["published"], "native")
                        self.assertGreaterEqual(sum("--source-digest" in cmd for cmd in self.calls), 2)
                self.assertEqual(sum("push" in cmd for cmd in self.calls), 1)
                if operation == "pull":
                    self.assertEqual(len(attempts), 2)
                    self.assertEqual(attempts[0][2], attempts[1][2])
                    self.assertNotEqual(attempts[0][-1], attempts[1][-1])
                else:
                    self.assertEqual(len(attempts), 1 if after else 2)

    def test_only_approved_generation_dispatches_can_publish(self):
        (self.root/PROFILES[0]).mkdir()
        kinds = "compiler-g0 toolchain-g1 toolchain-g2"
        self.environment["GITHUB_EVENT_NAME"] = "workflow_dispatch"
        for lane in ("qa-generations", "qa-generations-fresh", "base"):
            (self.root/"event").write_text(json.dumps({"inputs": {"lane": lane}}))
            if lane == "base":
                with self.assertRaises(exchange.ExchangeError):
                    self.invoke("publish", kinds)
                continue
            self.assertEqual(self.invoke("publish", kinds)["unchanged"], kinds)
            for invalid in ({"kinds": kinds + " bootstrap"}, {"GITHUB_WORKFLOW_REF": "other"},
                            {"GITHUB_REF": "refs/heads/master"}):
                with self.assertRaises(exchange.ExchangeError):
                    self.invoke("publish", **{"kinds": kinds, **invalid})

    def test_parser_free_generations_on_unix(self):
        self.assertEqual(self.invoke(kinds="compiler-g0 toolchain-g1", REQUESTED_PARSER="disabled")["parser"], "disabled")
        self.assertFalse(any(row[0] == "git" for row in self.calls))
        self.assertEqual(self.invoke(kinds="bootstrap", profile="macos-arm64", REQUESTED_PARSER="disabled")["status"], "miss")

    @unittest.skipUnless(Path("/bin/bash").exists(), "The action shell contract needs Bash")
    def test_windows_shell_converts_paths_and_setup_miss_stays_green(self):
        action = SCRIPT.parents[1] / ".github/actions/qa-package/action.yml"
        script = textwrap.dedent(action.read_text().rsplit("      run: |\n", 1)[1])
        python = self.root/"Host Python"
        python.write_text('#!/bin/bash\nprintf "%s\\n" "$DESTINATION" "$@"\n')
        tool = self.root/"cygpath"
        tool.write_text('''#!/bin/bash
case "$1" in
  -am) echo "D:/temp dir/qa-packages" ;;
  -u) echo "$MOCK_HOST" ;;
  *) exit 1 ;;
esac
''')
        for file in (python, tool):
            file.chmod(0o755)
        environment = {**os.environ, **self.environment, "RUNNER_OS":"Windows",
                       "PATH":str(self.root) + ":" + os.environ["PATH"], "OPERATION":"restore",
                       "DESTINATION":r"D:\temp dir\qa-packages", "MOCK_HOST":str(python),
                       "HOST_PYTHON":r"C:\Python 3.12\python.exe", "ORAS_READY":"success"}
        def shell(**updates):
            return subprocess.run(["/bin/bash", "-c", script], env={**environment, **updates},
                                  text=True, capture_output=True)
        restored = shell()
        self.assertEqual(restored.returncode, 0, restored.stderr)
        self.assertEqual(restored.stdout.splitlines(), ["D:/temp dir/qa-packages", "-B", "scripts/qa-package-exchange.py"])
        self.assertEqual(shell(ORAS_READY="failure").returncode, 0)
        self.assertEqual((self.root/"output").read_text().strip(), "status=miss")
        self.assertNotEqual(shell(ORAS_READY="failure", OPERATION="publish").returncode, 0)

    def test_publish_requires_authority_complete_archive_and_readback(self):
        with self.assertRaisesRegex(exchange.ExchangeError, "develop push"):
            self.invoke("publish", GITHUB_REF="refs/heads/master")
        self.assertFalse(self.calls)
        dest = self.root/PROFILES[0]
        dest.mkdir()
        (dest/"parser-revision").write_text("a"*40)
        self.bad.add("bootstrap")
        with self.assertRaisesRegex(exchange.ExchangeError, "gh attestation"):
            self.invoke("publish")
        self.bad.clear()
        self.missing.add("bootstrap")
        with self.assertRaisesRegex(exchange.ExchangeError, "no archive"):
            self.invoke("publish")
        (dest/"bootstrap.tar.gz").write_bytes(b"archive")
        self.mismatch = True
        with self.assertRaisesRegex(exchange.ExchangeError, "readback mismatch"):
            self.invoke("publish")
        self.assertFalse((self.root/"output").exists())
