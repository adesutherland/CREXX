"""CI package keys, staged ownership, relocation and malformed archive tests."""
import contextlib
import hashlib
import importlib.util
import io
import json
import os
from pathlib import Path
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch

SPEC = importlib.util.spec_from_file_location("qa_package", Path(__file__).parents[1] / "qa-package.py")
qa = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(qa)


class Keys(unittest.TestCase):
    def setUp(self):
        env = patch.dict(os.environ, CREXX_QA_PROFILE="linux-x86_64", CREXX_QA_DSL_REVISION="a" * 40,
                         CREXX_QA_GENERATION_OPT_LEVEL="1")
        env.start()
        self.addCleanup(env.stop)
        git = patch.object(qa.subprocess, "check_output")
        self.git = git.start()
        self.addCleanup(git.stop)
        self.git.return_value = b"100644 blob base\tVERSION\0"

    def keys(self):
        return {kind: qa.source_key(kind) for kind in qa.KINDS}

    def affected(self, path):
        before = self.keys()
        with patch.object(qa.subprocess, "check_output",
                          return_value=self.git.return_value + b"100644 blob edit\t" + path.encode() + b"\0"):
            return {name for name, value in self.keys().items() if before[name] != value}

    def test_irrelevant_edits_reuse_all(self):
        for name in ("docs/QA.md", ".github/workflows/build.yml", "scripts/qa-package.py",
                     "scripts/qa-package-exchange.py", ".github/actions/qa-prepare/action.yml",
                     "scripts/qa-installed.py", "cmake/CrexxFocusedQa.cmake", "examples/hello.crexx",
                     "compiler/tests/rexx/one.crexx", "lib/rxfnsb/tests_functional/one.crexx",
                     "compiler/docs/api.md", "research/level-l/toolchain/PLAN.md",
                     "platform/tests/Mainframe.cmake", "platform/tests/funopen_compat.c",
                     "lib/plugins/llama/bridge.cpp", "langtools/tests/workload.crexx"):
            with self.subTest(name=name):
                self.assertFalse(self.affected(name))

    def test_stage_boundaries(self):
        for name in ("assembler/rxas_boot_scan.c", "compiler/rxc.c", "binutils/include/rxops.h",
                     "interpreter/rxforgemain.c", "rxpa/contract_main.c", "platform/encoding.re",
                     "tools/generate-rxas-catalog.c", "cmake/crexx_version.h.in"):
            with self.subTest(name=name):
                changed = self.affected(name)
                self.assertTrue({"bootstrap", "toolchain-g0", "product"} <= changed)
                self.assertNotIn("dependencies", changed)
        for name in ("langtools/rxas/llrxas-cli.crexx", "lib/rxfnsb/rexx/abs.crexx",
                     "lib/rxfnsl/rexx/llir.crexx", "compiler/exits/dump/Dump.crexx"):
            changed = self.affected(name)
            self.assertNotIn("bootstrap", changed)
            self.assertTrue({"toolchain-g0", "toolchain-g1", "libraries", "forge", "product"} <= changed)
        for name in ("lib/rxfnsg/rexx/one.crexx", "lib/classlib/Object.crexx"):
            changed = self.affected(name)
            self.assertTrue({"libraries", "forge", "product", "fixtures"} <= changed)
            self.assertFalse(changed & {"bootstrap", "toolchain-g0", "compiler-g0"})
        for name in ("tools/rxbuild/graph/graph_reader.crexx", "driver/crexx.crexx",
                     "examples/fortran_iv/grammar/fortran4.levell"):
            self.assertEqual(self.affected(name), {"product"})
        self.assertEqual(self.affected("lib/ui/ui.crexx"), {"libraries", "product"})
        self.assertEqual(self.affected("interpreter/tests/test_initializer_lineage.rxas"), {"fixtures"})
        for name in ("scripts/qa-generation-inputs.py",
                     "research/level-l/compilers/tests/levelb/generation_sources.crexx"):
            self.assertEqual(self.affected(name), set(qa.GENERATIONS))
        self.assertIn("dependencies", self.affected("third_party/lemon/lemon.c"))
        self.assertNotIn("dependencies", self.affected("assembler/rxas_dsl.c"))
        self.assertNotIn("bootstrap", self.affected("lib/rxfnsb/unicode/data/legacy/SHA256SUMS"))
        self.assertEqual(self.affected("scripts/qa-forge.py"), {"toolchain-g0", "product", "forge"})
        self.assertIn("native", self.affected("lib/plugins/sqlite/vendor/sqlite3.c"))

    def test_package_producers_and_forge_launchers(self):
        self.assertEqual(self.affected("scripts/qa-stage.py"), set(qa.KINDS) - set(qa.GENERATIONS))
        self.assertEqual(self.affected("cmake/CrexxQaFixtures.cmake"), {"fixtures"})
        for path in ("cmake/CrexxBootstrap.cmake", "cmake/CrexxBootstrapManifest.cmake"):
            self.assertEqual(self.affected(path), set(qa.KINDS) - {"dependencies"})
        for path in ("langtools/rxlang.crexx", "langtools/rxlink/llrxlink-cli.crexx",
                     "langtools/rxas/llrxas-cli.crexx", "langtools/rxdas/llrxdas-cli.crexx",
                     "langtools/contract/llcrexx-contract.crexx", "langtools/perf/llperf.crexx",
                     "cmake/CrexxPackExecutable.cmake", "rexxscript/RexxScriptRuntime.crexx"):
            with self.subTest(path=path):
                self.assertIn("forge", self.affected(path))
        self.assertNotIn("toolchain-g0", self.affected("langtools/perf/llperf.crexx"))

    def test_published_compilers_and_generation_seed(self):
        for target in qa.PROFILES:
            with self.subTest(target=target), patch.dict(os.environ, CREXX_QA_PROFILE=target):
                suffix = ".exe" if target.startswith("windows-") else ""
                seed = qa.required_files("bootstrap")
                tools = qa.required_files("toolchain-g0")
                self.assertTrue({"bin/rxc" + suffix, "bin/rxc-boot" + suffix} <= seed)
                self.assertNotIn("bin/rxc-b" + suffix, seed)
                self.assertTrue({"bin/rxc-b" + suffix, "bin/llbcompiler.rxbin",
                                 "stage0/bin/rxfnsl-analysis.rxbin"} <= tools)
                self.assertIn("langtools/stage1-levelb/rxc-b-linked.rxbin",
                              qa.required_files("compiler-g0"))
                self.assertEqual(self.affected("langtools/compilers/levelb/llbcompiler.crexx"),
                                 {"toolchain-g0", "libraries", "fixtures", "forge", "product"}
                                 | set(qa.GENERATIONS))
                self.assertFalse(self.affected("research/level-l/compilers/levelb/frontend.crexx"))

    def test_promoted_classic_compiler_is_downstream_of_bootstrap(self):
        classic = {"libraries", "forge", "product"}
        for target in qa.PROFILES:
            with self.subTest(target=target), patch.dict(os.environ, CREXX_QA_PROFILE=target):
                suffix = ".exe" if target.startswith("windows-") else ""
                for tool in ("rxc-c", "llrexx"):
                    path = "bin/" + tool + suffix
                    self.assertNotIn(path, qa.required_files("bootstrap"))
                    self.assertIn(path, qa.required_files("product"))
                for name in ("llrexx", "llctarget", "llcbrowser", "llccompiler", "llcdynamic"):
                    self.assertIn("bin/" + name + ".rxbin", qa.required_files("libraries"))
                self.assertIn("langtools/compilers/levelc/backend/opt/rxc-c-command-linked.rxbin",
                              qa.required_files("libraries"))
                self.assertEqual(self.affected("langtools/compilers/levelc/levelc.rxl"), classic)
                self.assertEqual(self.affected("langtools/compilers/common/llscalar.crexx"),
                                 self.affected("langtools/compilers/levelb/llbcompiler.crexx"))

    def test_jit_changes_preserve_generation_inputs(self):
        for path in ("rxvm_jit_orc.cc", "rxvm_jit_auto_orc.inc"):
            self.assertEqual(self.affected("interpreter/jit/" + path),
                             set(qa.KINDS) - set(qa.GENERATIONS) - {"dependencies"})
        for path in ("rxvm_jit_auto.c", "rxvm_jit_loader.c", "rxvm_forge_pool.inc"):
            self.assertEqual(self.affected("interpreter/jit/" + path), set(qa.KINDS) - {"dependencies"})

    def test_target_changes_only_rekey_x86_forge_consumers(self):
        for target in qa.PROFILES:
            with self.subTest(target=target), patch.dict(os.environ, CREXX_QA_PROFILE=target):
                before = self.keys()
                with patch.object(qa, "PORTABLE_TARGET", "different-target"):
                    changed = {kind for kind, key in self.keys().items() if key != before[kind]}
                self.assertEqual(changed, set() if target == "macos-arm64"
                                 else {"toolchain-g0", "forge", "product"})

    def test_abi_and_profile_inputs(self):
        self.assertEqual(len(set(self.keys().values())), len(qa.KINDS))
        before = self.keys()
        self.git.return_value = b"100755 blob base\tVERSION\0"
        self.assertNotEqual(before["bootstrap"], qa.source_key("bootstrap"))
        self.git.return_value = b"100644 blob base\tVERSION\0"
        with patch.dict(os.environ, CREXX_QA_GENERATION_OPT_LEVEL="2"):
            self.assertEqual({name for name, key in self.keys().items() if key != before[name]},
                             set(qa.GENERATIONS))
        with patch.dict(os.environ, CREXX_QA_DSL_REVISION="disabled"):
            for kind in qa.GENERATIONS:
                self.assertEqual(qa.source_key(kind), before[kind])
        distinct = set()
        for target in qa.PROFILES:
            with patch.dict(os.environ, CREXX_QA_PROFILE=target):
                key = qa.source_key("bootstrap")
                distinct.add(key)
                with patch.dict(os.environ, CREXX_QA_DSL_REVISION="b" * 40):
                    self.assertEqual(qa.source_key("bootstrap") == key, target.startswith("windows-"))
                with patch.dict(os.environ, CREXX_QA_DSL_REVISION="develop"):
                    if target.startswith("windows-"):
                        self.assertEqual(qa.source_key("bootstrap"), key)
                    else:
                        with self.assertRaisesRegex(ValueError, "parser revision"):
                            qa.source_key("bootstrap")
        self.assertEqual(len(distinct), 5)
        with patch.dict(os.environ, CREXX_QA_PROFILE="unrecognized"):
            with self.assertRaisesRegex(ValueError, "unknown package profile"):
                qa.source_key("bootstrap")


class Hosts(unittest.TestCase):
    @patch.object(qa.platform, "system", return_value="Darwin")
    @patch.object(qa.platform, "machine", return_value="arm64")
    def test_arm_feature_probe(self, machine, system):
        with patch.object(qa.subprocess, "check_output", return_value="hw.aes: 1\nhw.sha: 0\n"):
            self.assertEqual(qa.host_features(), {"hw.aes"})
        with patch.object(qa.subprocess, "check_output", side_effect=OSError):
            with self.assertRaises(qa.PackageError) as failure:
                qa.host_features()
            self.assertEqual(failure.exception.code, "cpu")

    def test_hosted_profiles_and_fail_closed(self):
        for target in qa.PROFILES:
            with self.subTest(target=target), patch.dict(os.environ, CREXX_QA_PROFILE=target):
                system = qa.profile().system
                arch = "AMD64" if system == "Windows" else qa.profile().machine
                with patch.object(qa.platform, "system", return_value=system), \
                        patch.object(qa.platform, "machine", return_value=arch), \
                        patch.object(qa.platform, "version", return_value="10.0.26100"), \
                        patch.object(qa.platform, "mac_ver", return_value=("15.8.3", (), arch)), \
                        patch.object(qa.platform, "freedesktop_os_release",
                                     return_value={"ID": "ubuntu", "VERSION_ID": "24.04"}):
                    qa.check_host()
                    with patch.object(qa.platform, "machine", return_value="x86"):
                        with self.assertRaisesRegex(ValueError, "architecture"):
                            qa.check_host()
                    with patch.object(qa.platform, "version", return_value="10.0.20348"), \
                            patch.object(qa.platform, "mac_ver", return_value=("14.0", (), arch)), \
                            patch.object(qa.platform, "freedesktop_os_release",
                                         return_value={"ID": "ubuntu", "VERSION_ID": "22.04"}):
                        with self.assertRaisesRegex(ValueError, "expected"):
                            qa.check_host()


class Packages(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.source = self.root / "source"
        self.dest = self.root / "relocated with spaces"
        self.archive = self.root / "input.tar.gz"
        patches = (patch.dict(os.environ, CREXX_QA_PROFILE="linux-x86_64",
                              CREXX_QA_DSL_REVISION="a" * 40, CREXX_QA_GENERATION_OPT_LEVEL="1"),
                   patch.object(qa, "check_host"), patch.object(qa, "host_features", return_value={"arm64", "aes"}),
                   patch.object(qa.subprocess, "check_output", side_effect=self.git))
        for mock in patches:
            mock.start()
            self.addCleanup(mock.stop)

    @staticmethod
    def git(command, **kwargs):
        if command[1] == "rev-parse":
            return "b" * 40
        return b"100644 blob base\tVERSION\0"

    def create(self, kind):
        profile = qa.profile()
        names = qa.required_files(kind)
        if kind == "native":
            names |= {"bin/static.lib" if profile.windows else "bin/libstatic.a", "bin/hash.rxplugin"}
        if kind == "forge":
            names |= {"objects/" + "4" * 64 + ".o", "objects/" + "5" * 64 + ".obj",
                      "objects/" + "6" * 64 + ".o", "bin/librxstdlib_forge_wasm.a"}
        for name in names:
            path = self.source / name
            path.parent.mkdir(parents=True, exist_ok=True)
            data = "bin/librxstdlib_forge_wasm.a" if name == "objects/" + "6" * 64 + ".o" else name
            path.write_bytes(data.encode())
            if name in qa.tools(kind) and not profile.windows:
                path.chmod(0o755)
        if kind in qa.GENERATIONS or kind in ("dependencies", "forge", "fixtures"):
            filename = "generation.json" if kind in qa.GENERATIONS else kind + ".json"
            files = {name: hashlib.sha256((self.source / name).read_bytes()).hexdigest()
                     for name in names if name != filename}
            manifest = files
            if kind in qa.GENERATIONS:
                manifest = dict(generation=kind[-2:].upper(), opt_level=1, files=files)
            elif kind == "fixtures":
                manifest = dict(files=files)
            (self.source / filename).write_text(json.dumps(manifest))
        if "host.json" in names:
            compiler = "MSVC" if profile.compiler.startswith("msvc") else "GNU"
            abi = f"PE-{compiler}-LITTLE_ENDIAN" if profile.windows else "ELF-x86_64-linux-gnu-LITTLE_ENDIAN"
            if profile.system == "Darwin":
                abi = "MachO-LITTLE_ENDIAN-" + profile.machine
            header = ["FORMAT=1", "CREXX_VERSION_CORE=1.0.0", "HOST_OS=" + profile.system,
                      "HOST_ARCH=" + profile.machine, "HOST_POINTER_BITS=64", "HOST_ABI=" + abi,
                      "RXBIN=008", "CREXX_RXAS_CATALOG_FINGERPRINT=" + "f" * 64, "JIT=ON"]
            files = {name: hashlib.sha256(name.encode()).hexdigest()
                     for name in names if name.startswith("bin/")}
            (self.source / "host.json").write_text(json.dumps(dict(header=header, files=files)))

        if profile.machine == "x86_64" and kind in {"toolchain-g0", "product", "forge"}:
            if kind == "forge":
                expected = {"objects/" + "4" * 64 + ".o", "objects/" + "5" * 64 + ".obj",
                            "bin/librxstdlib_forge.a"}
            else:
                tools = (("rxlang", "rxas", "rxlink", "rxdas", "crexx-contract", "rxc-b")
                         if kind == "toolchain-g0" else ("llperf", "rxvme", "rxc-c", "llrexx"))
                expected = {"bin/" + name + (".exe" if profile.windows else "") for name in tools}
            files = {name: hashlib.sha256((self.source / name).read_bytes()).hexdigest()
                     for name in expected}
            (self.source / "isa.json").write_text(json.dumps(dict(schema=1, target="x86-64", files=files)))

    def test_all_stages_roundtrip(self):
        for kind in qa.KINDS:
            with self.subTest(kind=kind):
                self.source = self.root / kind
                self.archive = self.root / (kind + ".tar.gz")
                self.dest = self.root / ("restored " + kind)
                self.create(kind)
                qa.pack(self.source, kind, self.archive)
                qa.unpack(self.archive, kind, self.dest)
                self.assertEqual(qa.inventory(self.source, kind), qa.inventory(self.dest, kind))
                with self.assertRaisesRegex(ValueError, "already exists"):
                    qa.unpack(self.archive, kind, self.dest)

    def test_cross_runner_forge_proof(self):
        qa.host_features.side_effect = AssertionError("unexpected CPU lookup")
        for target in ("linux-x86_64", "macos-x86_64", "windows-msvc", "windows-mingw"):
            for kind in ("toolchain-g0", "forge", "product"):
                with self.subTest(target=target, kind=kind), patch.dict(os.environ, CREXX_QA_PROFILE=target):
                    case = self.root / target / kind
                    self.source = case / "source"
                    self.create(kind)
                    archive = case / "input.tar.gz"
                    dest = case / "relocated"
                    qa.pack(self.source, kind, archive)
                    qa.check_host.reset_mock()
                    qa.unpack(archive, kind, dest, inspect_only=True)
                    qa.check_host.assert_not_called()
                    self.assertFalse(dest.exists())
                    qa.unpack(archive, kind, dest)
                    qa.check_host.assert_called_once()
                    self.assertEqual((self.source / "isa.json").read_bytes(), (dest / "isa.json").read_bytes())

    def test_reject_missing_partial_or_mismatched_evidence(self):
        self.create("forge")
        marker = self.source / "isa.json"
        valid = json.loads(marker.read_text())
        files = valid["files"]
        obj = "objects/" + "4" * 64 + ".o"
        marker.unlink()
        with self.assertRaisesRegex(ValueError, "missing ISA"):
            qa.pack(self.source, "forge", self.archive)
        for bad in (dict(valid, schema=True), dict(valid, target="host"),
                    dict(valid, files={key: value for key, value in files.items() if key != obj}),
                    dict(valid, files={**files, obj: "1" * 64}),
                    dict(valid, files={**files, "unrelated": "1" * 64})):
            marker.write_text(json.dumps(bad))
            with self.assertRaisesRegex(ValueError, "incompatible ISA"):
                qa.pack(self.source, "forge", self.archive)
        self.assertFalse(self.archive.exists())

    def test_wasm_exemption_requires_identical_nonempty_bytes(self):
        self.create("forge")
        wasm_copy = self.source / ("objects/" + "6" * 64 + ".o")
        wasm_copy.write_bytes(b"not the WebAssembly archive")
        with self.assertRaisesRegex(ValueError, "incompatible ISA"):
            qa.pack(self.source, "forge", self.archive)
        wasm_copy.write_bytes(b"")
        with self.assertRaisesRegex(ValueError, "empty input"):
            qa.pack(self.source, "forge", self.archive)

    def test_inspect_and_unpack_recheck_target_and_legacy_features(self):
        self.create("product")
        qa.pack(self.source, "product", self.archive)
        for mode in ("target", "features"):
            bad = self.root / (mode + ".tar.gz")
            with tarfile.open(self.archive) as original, tarfile.open(bad, "w:gz") as tar:
                for member in original:
                    content = original.extractfile(member).read()
                    if member.name == "payload/isa.json" and mode == "target":
                        content = json.dumps(dict(json.loads(content), target="host")).encode()
                    if member.name == "manifest.json" and mode == "features":
                        content = json.dumps(dict(json.loads(content), features=["avx2"])).encode()
                    member.size = len(content)
                    tar.addfile(member, io.BytesIO(content))
            for inspect in (True, False):
                with self.assertRaisesRegex(ValueError, "ISA" if mode == "target" else "CPU"):
                    qa.unpack(bad, "product", self.dest, inspect_only=inspect)
                self.assertFalse(self.dest.exists())

    @patch.dict(os.environ, CREXX_QA_PROFILE="macos-arm64")
    def test_cpu_and_publication_boundary(self):
        self.create("toolchain-g0")
        marker = self.source / "isa.json"
        marker.write_text("{}")
        with self.assertRaisesRegex(ValueError, "unexpected ISA"):
            qa.pack(self.source, "toolchain-g0", self.archive)
        marker.unlink()
        qa.pack(self.source, "toolchain-g0", self.archive)
        qa.host_features.return_value = {"arm64"}
        qa.check_host.reset_mock()
        qa.unpack(self.archive, "toolchain-g0", self.dest, inspect_only=True)
        qa.check_host.assert_not_called()
        with self.assertRaisesRegex(ValueError, "CPU"):
            qa.unpack(self.archive, "toolchain-g0", self.dest)
        with self.assertRaisesRegex(ValueError, "incompatible package"):
            qa.unpack(self.archive, "product", self.dest)
        with patch.dict(os.environ, CREXX_QA_DSL_REVISION="c" * 40):
            with self.assertRaisesRegex(ValueError, "stale"):
                qa.unpack(self.archive, "toolchain-g0", self.dest)
        self.assertFalse(self.dest.exists())

    def test_cli_reports_only_a_bounded_category(self):
        def fails(code, *args):
            err = io.StringIO()
            with patch.object(sys, "argv", ["qa-package.py", *args]), contextlib.redirect_stderr(err):
                self.assertEqual(qa.cli(), 1)
            self.assertEqual(err.getvalue(), "QA_PACKAGE_ERROR:" + code + "\n")

        with patch.dict(os.environ, CREXX_QA_PROFILE="private-unsupported-host"):
            fails("profile", "key", "product")
        with patch.dict(os.environ, CREXX_QA_DSL_REVISION="private-revision"):
            fails("source", "key", "product")
        fails("io", "unpack", "product", str(self.archive), str(self.dest))
        with tarfile.open(self.archive, "w:gz") as tar:
            tar.addfile(tarfile.TarInfo("../private-path"))
        fails("archive", "unpack", "product", str(self.archive), str(self.dest))
        self.archive.unlink()
        self.create("product")
        qa.pack(self.source, "product", self.archive)
        with patch.dict(os.environ, CREXX_QA_DSL_REVISION="f" * 40):
            fails("stale", "inspect", "product", str(self.archive), str(self.dest))
        (self.source / "isa.json").write_text("private-malformed-proof")
        fails("isa", "pack", "product", str(self.archive), str(self.source))
        (self.source / "bin/maclib.rexx").unlink()
        fails("inventory", "pack", "product", str(self.archive), str(self.source))
        with patch.dict(os.environ, CREXX_QA_PROFILE="macos-arm64"):
            self.source = self.root / "apple"
            self.create("product")
            qa.host_features.return_value = set()
            fails("cpu", "pack", "product", str(self.archive), str(self.source))

    def test_bytecode_has_no_cpu_dependency(self):
        self.create("libraries")
        qa.host_features.side_effect = AssertionError("unexpected CPU lookup")
        qa.pack(self.source, "libraries", self.archive)
        qa.unpack(self.archive, "libraries", self.dest)
        other = self.root / "other.tar.gz"
        qa.pack(self.dest, "libraries", other)
        self.assertEqual(self.archive.read_bytes(), other.read_bytes())

    def test_cross_platform_bootstrap(self):
        for target in qa.PROFILES:
            with self.subTest(target=target), patch.dict(os.environ, CREXX_QA_PROFILE=target):
                self.source = self.root / target
                self.archive = self.root / (target + ".tar.gz")
                self.dest = self.root / ("restored " + target)
                self.create("bootstrap")
                suffix = ".exe" if target.startswith("windows-") else ""
                self.assertTrue((self.source / ("bin/rxc" + suffix)).is_file())
                self.assertEqual((self.source / ("bin/rxtvm" + suffix)).exists(), target != "windows-msvc")
                qa.pack(self.source, "bootstrap", self.archive)
                qa.unpack(self.archive, "bootstrap", self.dest, inspect_only=True)
                with patch.dict(os.environ, CREXX_QA_PROFILE="macos-arm64" if target == "linux-x86_64"
                                else "linux-x86_64"):
                    with self.assertRaisesRegex(ValueError, "incompatible"):
                        qa.unpack(self.archive, "bootstrap", self.dest)
                qa.unpack(self.archive, "bootstrap", self.dest)
                if not suffix:
                    self.assertTrue(os.access(self.dest / "bin/rxc", os.X_OK))

    def test_unusable_tools_and_host_manifest(self):
        self.create("bootstrap")
        compiler = self.source / "bin/rxc"
        compiler.chmod(0o644)
        with self.assertRaisesRegex(ValueError, "non-executable"):
            qa.inventory(self.source, "bootstrap")
        compiler.chmod(0o755)
        compiler.write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "host inventory"):
            qa.inventory(self.source, "bootstrap")
        compiler.write_bytes(b"")
        with self.assertRaisesRegex(ValueError, "empty"):
            qa.inventory(self.source, "bootstrap")
        compiler.unlink()
        with self.assertRaisesRegex(ValueError, "incomplete"):
            qa.inventory(self.source, "bootstrap")

    def test_wrong_abi_is_not_an_acceptable_host(self):
        with patch.dict(os.environ, CREXX_QA_PROFILE="windows-msvc"):
            self.create("bootstrap")
            manifest = self.source / "host.json"
            manifest.write_text(manifest.read_text().replace("PE-MSVC", "PE-GNU"))
            with self.assertRaisesRegex(ValueError, "compiler ABI"):
                qa.pack(self.source, "bootstrap", self.archive)
            self.assertFalse(self.archive.exists())

    def test_reject_mixed_stages(self):
        self.create("toolchain-g1")
        with self.assertRaisesRegex(ValueError, "wrong generation"):
            qa.inventory(self.source, "toolchain-g2")
        with patch.dict(os.environ, CREXX_QA_GENERATION_OPT_LEVEL="0"):
            with self.assertRaisesRegex(ValueError, "wrong generation"):
                qa.inventory(self.source, "toolchain-g1")
        (self.source / "products/llrxc-b.rxbin").write_bytes(b"wrong")
        with self.assertRaisesRegex(ValueError, "file manifest"):
            qa.inventory(self.source, "toolchain-g1")

    @unittest.skipIf(os.name == "nt", "symlink creation requires Windows privileges")
    def test_materialize_only_local_aliases(self):
        self.create("native")
        vm = self.source / "bin/rxvm"
        vm.rename(vm.with_name("rxtvm"))
        vm.symlink_to("rxtvm")
        qa.pack(self.source, "native", self.archive)
        qa.unpack(self.archive, "native", self.dest)
        self.assertFalse((self.dest / "bin/rxvm").is_symlink())
        vm.unlink()
        vm.symlink_to(self.archive)
        with self.assertRaisesRegex(ValueError, "outside package"):
            qa.pack(self.source, "native", self.root / "new.tar.gz")

    def test_reject_unsafe_and_duplicate_paths(self):
        for name in ("../escape", "payload/../escape", "payload/C:/escape", "payload/a\\b",
                     "payload/A", "payload/CON", "payload/aux.txt", "payload//file", "payload/trailing."):
            with self.subTest(member=name), tarfile.open(self.archive, "w:gz") as tar:
                tar.addfile(tarfile.TarInfo("payload/a"))
                tar.addfile(tarfile.TarInfo(name))
            with self.assertRaisesRegex(ValueError, "archive entry"):
                qa.unpack(self.archive, "libraries", self.dest)
        self.assertFalse(self.dest.exists())
        self.assertFalse((self.root / "escape").exists())

    def test_bad_type_and_corrupt_member(self):
        with tarfile.open(self.archive, "w:gz") as tar:
            link = tarfile.TarInfo("payload/unsafe")
            link.type = tarfile.SYMTYPE
            link.linkname = "../escape"
            tar.addfile(link)
        with self.assertRaisesRegex(ValueError, "archive entry"):
            qa.unpack(self.archive, "libraries", self.dest)
        self.archive.unlink()
        self.create("libraries")
        qa.pack(self.source, "libraries", self.archive)
        bad = self.root / "corrupt.tar.gz"
        with tarfile.open(self.archive) as original, tarfile.open(bad, "w:gz") as tar:
            for member in original:
                content = original.extractfile(member).read()
                if member.name == "payload/bin/classlib.rxbin":
                    content = b"x" * len(content)
                tar.addfile(member, io.BytesIO(content))
        with self.assertRaisesRegex(ValueError, "inventory"):
            qa.unpack(bad, "libraries", self.dest)
        self.assertFalse(self.dest.exists())


if __name__ == "__main__":
    unittest.main()
