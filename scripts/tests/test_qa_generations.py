"""Package transition checks. GEN-01 itself owns compilation and VM results."""
import argparse
from contextlib import redirect_stdout
import hashlib
import importlib.util
from io import StringIO
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location(
    "generations", Path(__file__).resolve().parents[1] / "qa-generations.py")
gen = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gen)
spec = importlib.util.spec_from_file_location(
    "generation_inputs", Path(__file__).resolve().parents[1] / "qa-generation-inputs.py")
inputs = importlib.util.module_from_spec(spec)
spec.loader.exec_module(inputs)


class WindowsInputs(unittest.TestCase):
    def test_restore_repo_bytes_before_source_identity(self):
        fixture = Path(gen.COMPILERS) / "tests/levelb"
        members = {
            Path("lib/rxfnsb/rexx/trace.crexx"): b"options levelb\nsay 1 +,\n  2\n",
            Path("lib/rxfnsb/rxas/fixture.rxas"): b"literal\r\n",
            Path("langtools/grammar/levell.levell"): b"grammar\n",
            Path("langtools/compilers/common/llscalar.crexx"): b"options levelb\n",
            Path("langtools/compilers/levelc/levelc.rxl"): b"classic\r\n",
            Path("scripts/qa-generations.py"): b"# driver\n",
            Path("lib/rxfnsb/unicode/data/unicode-17.0.0/SHA256SUMS"): b"pinned\n",
            Path("lib/rxfnsb/unicode/data/unicode-17.0.0/data.txt"): b"unchanged\r\n",
            **{fixture / (name + ".crexx"): b"options levelb\n"
               for name in ("nested", "sdk", "generation", "generation_sources")},
        }
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            index = bytearray()
            for rel, data in members.items():
                path = root / rel
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
                oid = hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()
                index.extend(f"100644 {oid} 0\t{rel.as_posix()}\0".encode())
            identity = gen.sources(root)
            for rel, data in members.items():
                if b"\r" not in data:
                    (root / rel).write_bytes(data.replace(b"\n", b"\r\n"))
            self.assertNotEqual(gen.sources(root), identity)
            with patch.object(inputs.subprocess, "check_output", return_value=bytes(index)):
                files = list(inputs.tracked_inputs())
            self.assertNotIn(Path("lib/rxfnsb/unicode/data/unicode-17.0.0/data.txt"), dict(files))
            self.assertNotIn(Path("langtools/compilers/levelc/levelc.rxl"), dict(files))
            self.assertIn(Path("langtools/compilers/common/llscalar.crexx"), dict(files))
            self.assertEqual(inputs.stage_inputs(root, files), 9)
            self.assertEqual(gen.sources(root), identity)
            self.assertEqual(inputs.stage_inputs(root, files), 0)
            for rel, data in members.items():
                self.assertEqual((root / rel).read_bytes(), data)
            (root / "langtools/compilers/levelc/levelc.rxl").write_bytes(b"updated Classic grammar\n")
            self.assertEqual(gen.sources(root), identity)
            (root / "langtools/compilers/common/llscalar.crexx").write_bytes(b"updated shared code\n")
            self.assertNotEqual(gen.sources(root), identity)
            (root / fixture / "sdk.crexx").write_bytes(b"edited\r\n")
            with self.assertRaisesRegex(ValueError, "unexpected generation input change"):
                inputs.stage_inputs(root, files)
            self.assertEqual((root / fixture / "sdk.crexx").read_bytes(), b"edited\r\n")


def populate(root, stage):
    if stage == "G0":
        names = gen.SEED | {gen.THREADED}
    else:
        names = gen.PRODUCTS | {gen.UNICODE}
        names |= {f"modules/family/unit-{n}.{ext}" for n in range(200)
                  for ext in ("rxas", "rxbin")}
    for name in names:
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(b"cReXx008" + name.encode())
        if name in (gen.VM, gen.THREADED):
            path.chmod(0o755)
    return len(names)


class GenerationPackages(unittest.TestCase):
    def test_stage_one_compiler_is_required(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            for member in gen.SEED:
                path = folder / member
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"cReXx008" + member.encode())
            (folder / gen.VM).chmod(0o755)
            promoted = "langtools/stage1-levelb/rxc-b-linked.rxbin"
            self.assertIn(promoted, gen.inventory(folder, "G0", produced=True))
            former = folder / "research/level-l/compilers/backend/opt/llrxc-b-linked.rxbin"
            former.parent.mkdir(parents=True, exist_ok=True)
            (folder / promoted).rename(former)
            with self.assertRaisesRegex(ValueError, "wrong G0 inventory"):
                gen.inventory(folder, "G0", produced=True)

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name)
        self.enterContext(redirect_stdout(StringIO()))
        populate(self.base / "build", "G0")
        (self.base / "build/CMakeCache.txt").write_text(
            "CMAKE_BUILD_TYPE:STRING=Release\nCREXX_ENABLE_JIT:STRING=OFF\n"
            "ENABLE_LLAMA:BOOL=OFF\nENABLE_PARSER_MODE:BOOL=OFF\n")
        self.calls = []
        self.enterContext(patch.object(gen, "sources", return_value="source-key"))
        self.enterContext(patch.object(gen, "run_driver", side_effect=self.driver))
        self.produce("G0", "G0")

    def driver(self, build, work, stage, level, prior=None):
        self.calls.append((stage, prior and prior[0]))
        if stage == "G0":
            return None
        if prior and prior[0] == stage:
            return len(gen.inventory(prior[1], stage))
        if stage == "G2" and not prior:
            populate(work / "G1", "G1")
        return populate(work / stage, stage)

    def produce(self, stage, dest, **options):
        args = argparse.Namespace(generation=stage, output=self.base / dest,
                                  build=self.base / ("build" if stage == "G0" else "G0"),
                                  opt_level=1, fresh=False, g1=None, g1_output=None, reuse=None)
        vars(args).update(options)
        gen.produce(args)

    def test_independent_and_staged_builds_have_same_lineage(self):
        self.produce("G2", "G2", fresh=True, g1_output=self.base / "G1")
        self.produce("G0", "replayed-seed", reuse=self.base / "G0")
        self.produce("G1", "second-first")
        self.produce("G2", "second-final", g1=self.base / "second-first")
        self.produce("G1", "replayed-first", reuse=self.base / "G1")
        self.produce("G2", "replayed-final", g1=self.base / "G1", reuse=self.base / "G2")
        for prefix in ("second-final", "replayed-final"):
            self.assertEqual((self.base / prefix / gen.MANIFEST).read_bytes(),
                             (self.base / "G2" / gen.MANIFEST).read_bytes())
        self.assertEqual(self.calls, [("G0", None), ("G2", None), ("G0", None),
                                      ("G1", None), ("G2", "G1"), ("G1", "G1"), ("G2", "G2")])

    def test_stale_or_incomplete_inputs_stop_before_execution(self):
        self.produce("G1", "G1")
        seed = self.base / "G0"
        with self.assertRaises(gen.CacheMiss):
            self.produce("G0", "out", reuse=seed, opt_level=2)
        with patch.object(gen, "sources", return_value="different"):
            with self.assertRaises(gen.CacheMiss):
                self.produce("G0", "out", reuse=seed)
        first = self.base / "G1"
        manifest = first / gen.MANIFEST
        original = json.loads(manifest.read_text())
        manifest.write_text(json.dumps(dict(original, predecessor="other")))
        with self.assertRaises(gen.CacheMiss):
            self.produce("G1", "out", reuse=first)
        manifest.write_text(json.dumps(original))
        (first / gen.UNICODE).write_bytes(b"changed")
        with self.assertRaises(gen.CacheMiss):
            self.produce("G1", "out", reuse=first)
        (first / "modules/family/unit-0.rxas").unlink(missing_ok=True)
        with self.assertRaises(gen.CacheMiss):
            self.produce("G1", "out", reuse=first)
        (seed / "extra").write_bytes(b"unexpected")
        with self.assertRaises(gen.CacheMiss):
            self.produce("G0", "out", reuse=seed)
        self.assertEqual(len(self.calls), 2)
        self.assertFalse((self.base / "out").exists())

    def test_wrong_generation_and_invalid_reuse_are_rejected(self):
        self.produce("G1", "G1")
        with self.assertRaises(ValueError):
            self.produce("G2", "out", fresh=True, g1=self.base / "G1")
        with self.assertRaises(ValueError):
            self.produce("G2", "out", reuse=self.base / "G1")
        with self.assertRaises(gen.CacheMiss):
            self.produce("G2", "out", g1=self.base / "G1", reuse=self.base / "G1")
        with self.assertRaises(ValueError):
            self.produce("G0", "G0")
        with patch.object(gen, "run_driver", side_effect=ValueError("consumer failed")):
            with self.assertRaisesRegex(ValueError, "consumer failed"):
                self.produce("G1", "out", reuse=self.base / "G1")
        self.assertFalse((self.base / "out").exists())


class DriverContract(unittest.TestCase):
    def test_wrong_generation_profile(self):
        with tempfile.TemporaryDirectory() as tmp:
            build = Path(tmp)
            (build / "CMakeCache.txt").write_text(
                "CMAKE_BUILD_TYPE:STRING=Release\nCREXX_ENABLE_JIT:STRING=ON\n")
            with self.assertRaisesRegex(ValueError, "CREXX_ENABLE_JIT=OFF"):
                gen.check_qa_build(build)

    def test_single_vm_cannot_establish_convergence(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(gen.subprocess, "Popen") as proc:
            with self.assertRaisesRegex(ValueError, "both rxbvm and rxtvm"):
                gen.run_driver(Path(tmp), Path(tmp) / "work", "G2", 1)
            proc.assert_not_called()

    def test_replay_marker_cannot_satisfy_gen01(self):
        self.enterContext(redirect_stdout(StringIO()))
        with tempfile.TemporaryDirectory() as tmp, patch.object(gen.subprocess, "Popen") as proc:
            build = Path(tmp)
            populate(build, "G0")
            child = proc.return_value.__enter__.return_value
            child.stdout = ["LEVEL_B_GENERATION_REUSE|G2|PASS|files=410\n"]
            child.wait.return_value = 0
            with self.assertRaisesRegex(ValueError, "failed to establish"):
                gen.run_driver(build, build / "work", "G2", 1)
            cmd = proc.call_args.args[0]
            self.assertEqual([cmd[i + 1] for i, token in enumerate(cmd) if token == "--vm"],
                             [build / gen.VM, build / gen.THREADED])
            self.assertFalse(any(str(token).startswith(("--probe", "--reuse", "--package"))
                                 for token in cmd))


if __name__ == "__main__":
    unittest.main()
