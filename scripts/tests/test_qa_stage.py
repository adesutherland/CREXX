"""Independent fixtures for composition, partial reuse and forge invocations."""
import importlib.util
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch


def script(name):
    spec = importlib.util.spec_from_file_location(name, Path(__file__).parents[1] / (name + ".py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


stage = script("qa-stage")
forge = script("qa-forge")


class Staging(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.out = self.root / "import"
        self.parts = self.root / "inputs"
        self.layer("bootstrap", "bin/rxc")

    def layer(self, kind, path):
        root = self.parts / kind
        stage.write(root / path, kind)
        stage.write(root / "host.json", {"header": ["FORMAT=1", "RXBIN=008"],
                                         "files": {path: stage.digest(root / path)}})

    def foundation(self):
        self.layer("toolchain-g0", "bin/library.rxbin")
        for item in ("L1", "L2"):
            stage.write(self.parts / "toolchain-g0" / item / "llsyntax.rxas", "fixed")
        stage.write(self.parts / "toolchain-g0/stage0/bin/library.rxbin", "private")

    def test_partial_host(self):
        stage.compose(self.parts, self.out)
        self.assertFalse((self.out / "host").exists())
        self.assertTrue((self.out / "seed/bootstrap.manifest").read_bytes().startswith(b"FORMAT=3\n"))
        with patch.dict(os.environ, CREXX_QA_PROFILE="macos-arm64"):
            with self.assertRaisesRegex(ValueError, "missing packages"):
                stage.compose(self.parts, self.root / "proof", require=True)

    def test_private_images_are_distinct(self):
        self.foundation()
        stage.compose(self.parts, self.out)
        self.assertTrue((self.out / "host/bootstrap.manifest").read_bytes().startswith(b"FORMAT=2\n"))
        self.assertEqual(json.loads((self.out / "stage0/bin/library.rxbin").read_text()), "private")
        self.assertEqual(json.loads((self.out / "host/bin/library.rxbin").read_text()), "toolchain-g0")
        self.assertFalse((self.out / "product").exists())

    def test_reject_cross_stage_mix(self):
        self.foundation()
        self.layer("product", "bin/rxpp")
        stage.write(self.parts / "product/bin/rxpp", "changed")
        with self.assertRaisesRegex(ValueError, "invalid bootstrap"):
            stage.compose(self.parts, self.out)

    def test_reject_nonconverged_generator(self):
        self.foundation()
        stage.write(self.parts / "toolchain-g0/L2/llsyntax.rxas", "changed")
        with self.assertRaisesRegex(ValueError, "converge"):
            stage.compose(self.parts, self.out)

    def test_reject_mixed_fixture(self):
        self.foundation()
        stage.write(self.parts / "fixtures/bin/library.rxbin", "other")
        with self.assertRaisesRegex(ValueError, "incompatible fixture"):
            stage.compose(self.parts, self.out)

    def test_reuse_forge_only_on_matching_input_and_flags(self):
        source = self.root / "test.rxbin"
        source.write_bytes(b"one")
        out = self.root / "test.o"
        args = ("--emit-obj", "-O2", "-o", str(out), str(source))
        name = forge.fingerprint(args, self.root) + ".o"
        cached = self.parts / "forge/objects" / name
        cached.parent.mkdir(parents=True)
        cached.write_bytes(b"cached")
        with patch.object(forge.subprocess, "run") as produce:
            forge.main(self.root, self.parts, "rxforge", *args)
            produce.assert_not_called()
            self.assertEqual(out.read_bytes(), b"cached")
            produce.side_effect = lambda *a, **k: out.write_bytes(b"fresh")
            forge.main(self.root, self.parts, "rxforge", *args, "-s")
            self.assertEqual(out.read_bytes(), b"fresh")
            source.write_bytes(b"two")
            forge.main(self.root, self.parts, "rxforge", *args)
            self.assertEqual(produce.call_count, 2)
