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
        stage.write(self.parts / "toolchain-g0/langtools/stage1-levelb/rxc-b-linked.rxbin", "G0")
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
        self.assertEqual(json.loads((self.out / "langtools/stage1-levelb/rxc-b-linked.rxbin").read_text()), "G0")
        self.assertFalse((self.out / "host/bin/rxc-b-linked.rxbin").exists())
        self.assertFalse((self.out / "product").exists())

    def test_classic_compiler_requires_the_product_layer(self):
        self.foundation()
        for suffix in ("", ".exe"):
            for tool in ("rxc", "rxc-boot"):
                self.assertEqual(stage.host_kind("bin/" + tool + suffix), "bootstrap")
            self.assertEqual(stage.host_kind("bin/rxc-b" + suffix), "toolchain-g0")
            self.assertEqual(stage.installed_kind("bin/llbcompiler.rxbin"), "toolchain-g0")
            self.assertEqual(stage.host_kind("bin/rxc-c" + suffix), "product")
            self.assertEqual(stage.installed_kind("bin/llrexx" + suffix), "product")
        for name in ("llrexx", "llctarget", "llcbrowser", "llccompiler", "llcdynamic"):
            self.assertEqual(stage.installed_kind("bin/" + name + ".rxbin"), "libraries")
        self.layer("product", "bin/rxc-c")
        private = "langtools/compilers/levelc/backend/opt/rxc-c-command-linked.rxbin"
        stage.write(self.parts / "libraries" / private, "command")
        stage.write(self.parts / "libraries/bin/llccompiler.rxbin", "service")
        stage.compose(self.parts, self.out)
        self.assertTrue((self.out / "host/bootstrap.manifest").read_bytes().startswith(b"FORMAT=1\n"))
        self.assertEqual(json.loads((self.out / "host/bin/rxc-c").read_text()), "product")
        self.assertEqual(json.loads((self.out / private).read_text()), "command")
        self.assertEqual(json.loads((self.out / "libraries/bin/llccompiler.rxbin").read_text()), "service")
        self.assertFalse((self.out / "libraries/bin/rxc-c-command-linked.rxbin").exists())

    def test_level_l_replays_both_compiler_outputs_and_optional_link_inputs(self):
        self.foundation()
        build = self.root/"build"
        expected = {}
        for kind in ("rxas", "rexx"):
            expected[f"lib/rxfnsb/{kind}/library-{kind}.rxbin"] = kind
        for owner in ("lib", "stage0"):
            for suffix in ("rxbin", "rxas"):
                expected[f"{owner}/rxfnsl/rexx/llir.{suffix}"] = owner + suffix
        for directory in ("analysis", "rxas", "assemble", "execute"):
            expected[f"lib/rxfnsl/{directory}/llmember.rxbin"] = directory
        for path, value in expected.items():
            stage.write(build/path, value)
        stage.level_l_members(build, self.parts/"toolchain-g0")
        stage.compose(self.parts, self.out)
        for path, value in expected.items():
            self.assertEqual(json.loads((self.out/path).read_text()), value)
        (build/"lib/rxfnsl/rexx/llir.rxas").unlink(missing_ok=True)
        with self.assertRaises(FileNotFoundError):
            stage.level_l_members(build, self.root/"incomplete")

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

    @patch.object(forge.platform, "machine", return_value="x86_64")
    def test_baseline_requires_evidence_for_every_native_member(self, machine):
        out = self.root / "librxstdlib_forge.a"
        out.write_bytes(b"archive")
        source = self.root / "one.rxbin"
        source.write_bytes(b"one")
        args = ("--emit-lib", "-o", str(out), str(source), str(source))
        with patch.object(forge.subprocess, "run") as produce:
            produce.return_value.stderr = b"CREXX_QA_FORGE_CPU=x86-64\n"
            with self.assertRaisesRegex(ValueError, "1/2"):
                forge.main(self.root, self.parts, "rxforge", *args)
            produce.return_value.stderr *= 2
            forge.main(self.root, self.parts, "rxforge", *args)
            self.assertEqual(produce.call_args.kwargs["env"]["CREXX_QA_FORGE_CPU"], "x86-64")
            self.assertEqual(len(list((self.root / "qa-forge").glob("*.o.json"))), 1)

    @patch.dict(os.environ, CREXX_QA_PROFILE="linux-x86_64")
    @patch.object(stage, "EXE", "")
    def test_bind_baseline_to_installed_files_including_partial_rebuild(self):
        expected = {}
        receipts = {}
        launchers = ("llperf", "rxc-c", "llrexx")
        for tool in ("rxas", "rxdas", "rxlink", "crexx-contract", "rxlang", "rxc-b", *launchers, "rxvme"):
            name = "rxlang-forge.obj" if tool == "rxlang" else "ll" + tool + "-launcher-forge.o"
            if tool in launchers or tool == "rxc-b":
                name = tool + "-launcher-forge.o"
            kind = "product" if tool in launchers or tool == "rxvme" else "toolchain-g0"
            installed = "bin/" + tool
            stage.write(self.parts / kind / installed, tool)
            expected.setdefault(kind, {})[installed] = stage.digest(self.parts / kind / installed)
            if tool == "rxvme":
                name = "librxstdlib_forge.a"
                stage.write(self.parts / "forge/bin" / name, tool)
            obj = "objects/" + tool + ".o"
            stage.write(self.parts / "forge" / obj, tool)
            sha = stage.digest(self.parts / "forge" / obj)
            expected.setdefault("forge", {})[obj] = sha
            if tool == "rxvme":
                expected["forge"]["bin/" + name] = sha
            receipts[tool] = dict(output=name, sha256=sha)
            stage.write(self.root / "qa-forge" / (tool + ".o.json"), receipts[tool])
        for path in ("bin/librxstdlib_forge_wasm.a", "objects/wasm.o"):
            stage.write(self.parts / "forge" / path, "wasm")
        stage.prove_isa(self.root, self.parts)
        for kind, hashes in expected.items():
            record = json.loads((self.parts / kind / "isa.json").read_text())
            self.assertEqual(record, dict(schema=1, target="x86-64", files=hashes))
        for tool in receipts:
            if tool not in launchers:
                (self.root / "qa-forge" / (tool + ".o.json")).unlink()
        with self.assertRaisesRegex(ValueError, "missing baseline"):
            stage.prove_isa(self.root, self.parts)
        stage.write(self.out / "forge/isa.json",
                    dict(schema=1, target="x86-64", files=expected["forge"]))
        (self.out / "toolchain-g0").mkdir()
        stage.prove_isa(self.root, self.parts, self.out)
        stage.write(self.parts / "forge/bin/librxstdlib_forge.a", "different archive")
        with self.assertRaisesRegex(ValueError, "missing baseline"):
            stage.prove_isa(self.root, self.parts, self.out)
        stage.write(self.parts / "forge/objects/llperf.o", "changed")
        with self.assertRaisesRegex(ValueError, "changed Forge object"):
            stage.prove_isa(self.root, self.parts, self.out)

    @patch.object(forge.platform, "machine", return_value="AMD64")
    def test_verify_restored_baseline_before_reusing(self, machine):
        out = self.root / "test.obj"
        args = ("--emit-obj", "-o", str(out))
        name = "objects/" + forge.fingerprint(args, self.root, "x86-64") + ".o"
        cached = self.parts / "forge" / name
        stage.write(cached, "object")
        stage.write(self.parts / "forge/isa.json",
                    dict(schema=1, target="x86-64", files={name: stage.digest(cached)}))
        forge.main(self.root, self.parts, "must-not-run", *args)
        self.assertEqual(out.read_bytes(), cached.read_bytes())
        stage.write(cached, "other")
        with self.assertRaisesRegex(ValueError, "target mismatch"):
            forge.main(self.root, self.parts, "must-not-run", *args)

    @patch.object(forge.platform, "machine", return_value="arm64")
    def test_reuse_forge_only_on_matching_input_and_flags(self, machine):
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
