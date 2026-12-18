"""Cold, compatible, stale and corrupt QA package boundaries."""
import importlib.util
import os
from pathlib import Path
import tarfile
import tempfile
import unittest
from unittest.mock import patch

SPEC = importlib.util.spec_from_file_location("qa_package", Path(__file__).parents[1] / "qa-package.py")
qa = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(qa)


class Packages(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        revision = patch.dict(os.environ, CREXX_QA_DSL_REVISION="a" * 40)
        revision.start()
        self.addCleanup(revision.stop)
        self.root = Path(temp.name)
        self.source = self.root / "source"
        self.dest = self.root / "dest"
        self.archive = self.root / "input.tar.gz"
        (self.source / "bin").mkdir(parents=True)
        for name in "rxc rxas rxlink library.rxbin rxcexits.rxbin rxas-boot rxtvm rxbvm".split():
            program = self.source / "bin" / name
            program.write_bytes(name.encode())
            program.chmod(0o755)
        (self.source / "bootstrap.manifest").write_text("example")
        features = patch.object(qa, "host_features", return_value={"sse", "sse2"})
        self.features = features.start()
        self.addCleanup(features.stop)

    def test_reuse_and_reject_overlay(self):
        qa.pack(self.source, "bootstrap", self.archive)
        qa.unpack(self.archive, "bootstrap", self.dest)
        self.assertEqual((self.dest / "bin/rxc").read_bytes(), b"rxc")
        with self.assertRaisesRegex(ValueError, "already exists"):
            qa.unpack(self.archive, "bootstrap", self.dest)

    def test_invalid_input_never_exposes_partial_prefix(self):
        with self.assertRaises(FileNotFoundError):
            qa.unpack(self.archive, "bootstrap", self.dest)
        qa.pack(self.source, "bootstrap", self.archive)
        with self.assertRaisesRegex(ValueError, "incompatible package"):
            qa.unpack(self.archive, "product", self.dest)
        with patch.object(qa, "source_key", return_value="changed"):
            with self.assertRaisesRegex(ValueError, "stale"):
                qa.unpack(self.archive, "bootstrap", self.dest)
        self.features.return_value = {"sse"}
        with self.assertRaisesRegex(ValueError, "CPU"):
            qa.unpack(self.archive, "bootstrap", self.dest)
        self.assertFalse(self.dest.exists())

    def test_product_requires_usable_tools_and_libraries(self):
        for name in "crexx rxvm rxvme rxdas rxdb rxcpack".split():
            program = self.source / "bin" / name
            program.write_bytes(name.encode())
            program.chmod(0o755)
        qa.inventory(self.source, "product")
        compiler = self.source / "bin/rxc"
        compiler.chmod(0o644)
        with self.assertRaisesRegex(ValueError, "non-executable"):
            qa.inventory(self.source, "product")
        compiler.chmod(0o755)
        exits = self.source / "bin/rxcexits.rxbin"
        exits.write_bytes(b"")
        with self.assertRaisesRegex(ValueError, "empty"):
            qa.inventory(self.source, "product")
        exits.unlink(missing_ok=True)
        with self.assertRaisesRegex(ValueError, "incomplete"):
            qa.inventory(self.source, "product")

    def test_corrupt_member(self):
        qa.pack(self.source, "bootstrap", self.archive)
        with tarfile.open(self.archive) as tar:
            tar.extractall(self.root, filter="data")
        (self.root / "payload/bin/rxc").write_text("changed")
        with tarfile.open(self.archive, "w:gz") as tar:
            for name in ("manifest.json", "payload"):
                tar.add(self.root / name, name)
        with self.assertRaisesRegex(ValueError, "inventory"):
            qa.unpack(self.archive, "bootstrap", self.dest)
        self.assertFalse(self.dest.exists())

    def test_change_scope(self):
        def key(compiler, docs, examples="grammar"):
            tree = f"040000 tree {compiler}\tcompiler\0" + f"040000 tree {docs}\tdocs\0"
            tree += f"040000 tree {examples}\texamples\0"
            with patch.object(qa.subprocess, "check_output", return_value=tree.encode()):
                return qa.source_key("bootstrap")
        self.assertEqual(key("one", "old"), key("one", "new"))
        self.assertNotEqual(key("one", "old"), key("two", "old"))
        self.assertNotEqual(key("one", "old"), key("one", "old", "new-grammar"))
        before = key("one", "old")
        with patch.dict(os.environ, CREXX_QA_DSL_REVISION="b" * 40):
            self.assertNotEqual(before, key("one", "old"))
