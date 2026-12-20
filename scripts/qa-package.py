"""Content keys and verified transport for the cREXX CI package stages.

The caller verifies GitHub provenance. CMake retains ownership of the ABI and
validates the assembled bootstrap before importing any of its executables.
"""
import argparse
import gzip
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unicodedata
import zlib
from typing import NamedTuple


class PackageError(ValueError):
    """The exchange may report the category, never arbitrary archive contents."""
    def __init__(self, code, message):
        super().__init__(message)
        self.code = code


class Profile(NamedTuple):
    runner: str
    system: str
    machine: str
    compiler: str
    llvm: str

    @property
    def windows(self):
        return self.system == "Windows"


# Production builds use JIT, Release, no llama and 64-bit hosts. Windows
# disables the optional DSL parser. GEN-01 builds disable both JIT and DSL.
PROFILES = {
    "linux-x86_64": Profile("ubuntu-24.04", "Linux", "x86_64", "gcc", "18"),
    "macos-arm64": Profile("macos-15", "Darwin", "arm64", "appleclang", "brew-llvm"),
    "macos-x86_64": Profile("macos-15-intel", "Darwin", "x86_64", "appleclang", "18"),
    "windows-msvc": Profile("windows-2025", "Windows", "x86_64", "msvc-14.44", "18.1.8"),
    "windows-mingw": Profile("windows-2025", "Windows", "x86_64", "msys2-mingw64-gcc", "msys2"),
}

# Bump the affected revision for an ABI or producer option change that is
# external to the source owners below. Exclude the network exchange and CI.
SCHEMA = 2
LAYOUT = {"bootstrap": 3, "toolchain-g0": 3, "compiler-g0": 2, "toolchain-g1": 1, "toolchain-g2": 1,
          "libraries": 2, "native": 1, "forge": 1, "fixtures": 1,
          "dependencies": 1, "product": 2}
KINDS = tuple(LAYOUT)


def profile():
    name = os.environ.get("CREXX_QA_PROFILE", "linux-x86_64")
    if name not in PROFILES:
        raise PackageError("profile", f"unknown package profile {name}")
    return PROFILES[name]


def check_host():
    """Only execution and production need the actual target, unlike inspection."""
    target = profile()
    system = platform.system()
    machine = platform.machine().lower()
    if machine == "amd64":
        machine = "x86_64"
    if (system, machine) != (target.system, target.machine):
        raise PackageError("profile", "package profile does not match host OS and architecture")
    if system == "Linux":
        release = platform.freedesktop_os_release()
        if (release["ID"], release["VERSION_ID"]) != ("ubuntu", "24.04"):
            raise PackageError("profile", "expected Ubuntu 24.04")
    if system == "Darwin" and platform.mac_ver()[0].split(".")[0] != "15":
        raise PackageError("profile", "expected macOS 15")
    if system == "Windows" and platform.version().split(".")[:3] != ["10", "0", "26100"]:
        raise PackageError("profile", "expected Windows Server 2025")


def host_features():
    # Only Apple Silicon still uses a host-tuned LLVM target in QA archives.
    if platform.system() == "Darwin" and platform.machine() == "arm64":
        try:
            options = subprocess.check_output(["/usr/sbin/sysctl", "hw.optional"], text=True,
                                              stderr=subprocess.PIPE)
        except (OSError, subprocess.CalledProcessError) as exc:
            raise PackageError("cpu", "unavailable host CPU features") from exc
        return {line.split(":")[0] for line in options.splitlines() if line.endswith(": 1")}
    raise PackageError("cpu", "missing host CPU features")


# Ownership follows stage-c0-native, the stage-0 native tools, the public B/L
# bootstrap closure, then downstream libraries and binary producers. Include
# headers and generator inputs, not only translation units visible to Ninja.
SEED = {"native-core", "jit", "compiler", "parser", "vendor", "build", "bootstrap"}
# Stage 1 builds rxc-b from the shared compiler modules. The production
# library and the downstream compilers all consume that same producer.
FOUNDATION = SEED | {"level-l", "level-b", "compiler-common", "exits", "cstream"}
STDLIB = FOUNDATION | {"classes", "unicode", "stdlib", "stdlib-providers"}
CLASSIC = {"level-c"}
GENERATIONS = ("compiler-g0", "toolchain-g1", "toolchain-g2")
INPUTS = {
    "bootstrap": SEED,
    "toolchain-g0": FOUNDATION,
    **{kind: (FOUNDATION - {"parser", "jit"}) | {"self-host", "unicode"}
       for kind in GENERATIONS},
    "libraries": STDLIB | CLASSIC | {"libraries", "provider-images", "plugins"},
    "native": {"native-core", "jit", "vendor", "build", "native-extras", "cstream",
               "stdlib-providers", "plugins", "compiler", "parser", "bootstrap"},
    "forge": STDLIB | CLASSIC | {"forge"},
    "fixtures": STDLIB | {"fixtures"},
    "dependencies": {"vendor"},
    "product": STDLIB | CLASSIC | {"libraries", "provider-images", "forge", "driver", "plugins",
                                   "native-extras"},
}
# Only packages containing host-specialized machine code require the ISA
# comparison. Ordinary RXBIN images, source and generic host binaries do not.
HOST_CODE = {"toolchain-g0", "forge", "product"}
PORTABLE_TARGET = "x86-64"


def portable(kind):
    return kind in HOST_CODE and profile().machine == "x86_64"


def isa_members(kind, paths):
    """Names requiring positive baseline proof, given relative paths and SHA-256s."""
    if not portable(kind):
        return set()
    if kind == "toolchain-g0":
        return tools(kind)
    if kind == "product":
        suffix = ".exe" if profile().windows else ""
        return {"bin/" + tool + suffix for tool in ("llperf", "rxvme", "rxc-c", "llrexx")}
    # The wrapper caches both native and wasm archives as <hash>.o. Exempt
    # only copies identical to the explicitly staged WebAssembly archive.
    wasm = paths.get("bin/librxstdlib_forge_wasm.a")
    return {"bin/librxstdlib_forge.a"} | {name for name, digest in paths.items()
                                           if name.startswith("objects/") and digest != wasm}


FIXTURE_SOURCES = {
    "cmake/CrexxQaFixtures.cmake",
    "interpreter/tests/rexx/test_rxvml_spans.crexx",
    "interpreter/tests/rexx/test_context_output.crexx",
    "interpreter/tests/rexx/test_persistent_worker_executor.crexx",
    "interpreter/tests/test_initializer_lineage.rxas",
    "interpreter/tests/rexx/sustained_vm_values.crexx",
    "interpreter/tests/rexx/sustained_vm_providers.crexx",
    "interpreter/tests/sustained_vm.cmake",
    "interpreter/tests/sustained_vm_provider.c",
    "tests/rxpa/rxpa_objects.c",
    "langtools/tests/CMakeLists.txt",
    "scripts/qa-fixtures.py",
}
# More specific owners precede their parents. The bootstrap seed has no Rexx
# leaf sources. Compiler exits, rxpp and its Fortran grammar enter later.
OWNERS = (
    ("forge-wrapper", ("scripts/qa-forge.py",)),
    ("forge", ("langtools/perf/llperf.crexx", "langtools/perf/CMakeLists.txt")),
    ("parser", ("assembler/rxas_dsl.c",)),
    ("exits", ("compiler/exits/",)),
    ("compiler", ("compiler/", "assembler/", "cpacker/", "tools/generate-rxas-catalog.c",
                  "tools/rxas-catalog-liveness.h", "cmake/CrexxRxasCatalog.cmake")),
    ("bootstrap", ("lib/plugins/llama/provider_package.cpp", "lib/plugins/llama/package.hpp",
                   "lib/plugins/llama/CMakeLists.txt", "lib/plugins/hash/", "lib/plugins/fs/",
                   "cmake/CrexxBootstrap")),
    ("native-extras", ("interpreter/crexxsaa", "interpreter/rxseq", "interpreter/resource_single.",
                       "interpreter/interrupt_single.", "interpreter/rxvmplugin/rxvmplugins/db_decimal/",
                       "interpreter/rxvmplugin/rxvmplugins/bcd370_decimal/",
                       "interpreter/rxvmplugin/rxvmplugins/dfp128_decimal/", "langtools/perf/")),
    # Only the optional ORC backend includes the C++ emitter. The C loader
    # and rxvm_jit_auto.c remain in the ordinary VM even with JIT disabled.
    ("jit", ("interpreter/jit/rxvm_jit_orc.cc", "interpreter/jit/rxvm_jit_auto_orc.inc")),
    ("native-core", ("platform/", "binutils/", "interpreter/", "rxpa/", "messages/")),
    ("build", ("VERSION", "CMakeLists.txt", "cmake/crexx_version.h.in", "cmake/CrexxVersion.cmake",
               "cmake/CrexxWindowsUtf8.cmake", "cmake/CrexxMSVCRuntime.cmake",
               "cmake/CrexxInstall.cmake", "cmake/CrexxToolDependencies.cmake")),
    ("vendor", ("third_party/",)),
    ("cstream", ("lib/plugins/cstream/",)),
    ("unicode", ("lib/rxfnsb/unicode/", "tools/unicode/")),
    ("level-b", ("lib/CMakeLists.txt", "lib/rxfnsb/rexx/", "lib/rxfnsb/rxas/",
                 "lib/rxfnsb/CMakeLists.txt")),
    # The GEN-01 seed consumes shared compiler sources such as llscalar.
    # The Classic frontend is a downstream user of the Level L tools.
    ("level-c", ("langtools/compilers/levelc/",)),
    ("compiler-common", ("langtools/compilers/common/", "langtools/compilers/CMakeLists.txt")),
    ("level-l", ("langtools/", "lib/rxfnsl/", "cmake/CrexxPackExecutable.cmake",
                 "cmake/CrexxImportRoots.cmake", "cmake/CrexxPublish.cmake")),
    ("classes", ("lib/classlib/", "lib/rxfnsg/", "tools/build-system/levelg/")),
    ("stdlib", ("lib/rxfnsc/", "rexxscript/CMakeLists.txt", "rexxscript/RexxScriptEvaluateCompat.",
                "rexxscript/RexxScriptEvaluator.", "rexxscript/RexxScriptRuntime.")),
    ("provider-images", ("lib/plugins/globalv/rexx/", "lib/plugins/sqlite/rexx/")),
    ("stdlib-providers", tuple("lib/plugins/" + name + "/" for name in (
        "console", "float", "globalv", "id", "keyaccess", "platform", "stats", "vector"))),
    ("plugins", ("lib/plugins/", "lib/veclib/", "preprocessor/precomp.")),
    ("libraries", ("lib/ui/", "rexxscript/")),
    ("driver", ("driver/", "debugger/", "preprocessor/", "tools/rxbuild/")),
    ("self-host", ("research/level-l/compilers/CMakeLists.txt", "scripts/qa-generations.py",
                   "scripts/qa-generation-inputs.py")),
)
EXCLUDE = re.compile(r"(^|/)(?:tests?(?:[._-][^/]*)?|[^/]+_test[.][^/]+|parsingtests|doc[s]?|"
                     r"examples?|pocs|benchmarks?|performance|experiments|fuzz|[.][^/]+)(?:/|$)", re.I)


def owner(path):
    if path == "scripts/qa-stage.py":
        return "partition"
    if path in {"research/level-l/compilers/tests/levelb/nested.crexx",
                "research/level-l/compilers/tests/levelb/sdk.crexx",
                "research/level-l/compilers/tests/levelb/generation.crexx",
                "research/level-l/compilers/tests/levelb/generation_sources.crexx"}:
        return "self-host"
    if path in FIXTURE_SOURCES:
        return "fixtures"
    if path == "examples/fortran_iv/grammar/fortran4.levell":
        return "driver"
    if EXCLUDE.search(path) or path.lower().endswith((".md", ".pdf", ".html", ".rst")):
        return None
    if path.startswith("lib/rxfnsb/unicode/data/unicode-") and path.rsplit("/", 1)[-1] in {
            "SHA256SUMS", "DerivedCoreProperties.txt", "UnicodeData.txt", "PropList.txt"}:
        return "level-l"
    for group, prefixes in OWNERS:
        if path.startswith(prefixes):
            if group == "plugins" and path.startswith("lib/plugins/llama/"):
                return None
            return group
    return None


def parser_revision(kind):
    if profile().windows or kind in GENERATIONS:
        return None
    revision = os.environ.get("CREXX_QA_DSL_REVISION", "")
    if not re.fullmatch("[0-9a-f]{40}", revision):
        raise PackageError("source", "unresolved parser revision")
    return revision


def generation_opt_level():
    level = os.environ.get("CREXX_QA_GENERATION_OPT_LEVEL", "1")
    if level not in ("0", "1", "2"):
        raise PackageError("source", "invalid generation optimization")
    return int(level)


def source_key(kind):
    target = profile()
    groups = INPUTS[kind]
    if kind not in GENERATIONS:
        # This producer owns the file boundaries of all production archives.
        # The independent GEN-01 exporter uses scripts/qa-generations.py.
        groups = groups | {"partition"}
    if kind in HOST_CODE:
        groups = groups | {"forge-wrapper"}
    if target.windows:
        groups = groups - {"parser"}
    # Each Git record covers mode, object ID and full path, including gitlinks.
    # The producer commit stays in provenance so unrelated commits can reuse it.
    tree = subprocess.check_output(["git", "ls-tree", "-rz", "--full-tree", "HEAD"],
                                   stderr=subprocess.PIPE)
    settings = [SCHEMA, kind, LAYOUT[kind], target, parser_revision(kind)]
    if kind in GENERATIONS:
        settings.extend(["Release-no-jit-no-parser-no-llama", generation_opt_level()])
    else:
        settings.append("Release-jit-no-llama")
        if portable(kind):
            settings.append("forge-isa=" + PORTABLE_TARGET)
    digest = hashlib.sha256(json.dumps(settings, separators=(",", ":")).encode())
    for row in tree.split(b"\0"):
        if row and owner(row.split(b"\t", 1)[1].decode("utf-8", "surrogateescape")) in groups:
            digest.update(b"\0" + row)
    return digest.hexdigest()


TOOLS = {
    "bootstrap": ("rxc", "rxc-boot", "rxas-boot", "rxbvm", "rxforge", "rxcpack",
                  "llrxascataloggen", "crexx-import-image", "rxpa-contract", "crexx-provider-package"),
    "toolchain-g0": ("rxc-b", "rxas", "rxlink", "rxdas", "rxlang", "crexx-contract"),
    "compiler-g0": ("rxbvm",),
    "product": ("crexx", "rxc-c", "llrexx", "rxdb", "rxbuild", "rxpp", "rxvme", "rxbvme"),
    "native": ("rxvm",),
    "dependencies": ("lemon", "re2c"),
}
GENERATION_FILES = {"products/" + tool + ".rxbin" for tool in (
    "rxlang", "llrxc-b", "llrxas", "llrxlink", "library", "rxfnsl", "rxfnsl-rxas",
    "rxfnsl-analysis", "rxfnsl-rxas-assemble")}
REQUIRED = {
    "bootstrap": {"bin/rxfs.rxplugin", "bin/providers/rx_hash.rxplugin",
                  "bin/messages/diagnostics.en_US.msg"},
    "toolchain-g0": {"langtools/stage1-levelb/rxc-b-linked.rxbin",
                     "bin/llbcompiler.rxbin", "bin/library.rxbin", "bin/rxfnsl.rxbin", "bin/rxcexits.rxbin",
                     "bin/rxlanglib.rxbin", "stage0/bin/library.rxbin", "stage0/bin/rxfnsl.rxbin",
                     "stage0/bin/rxfnsl-analysis.rxbin", "stage0/bin/rxfnsl-rxas.rxbin", "stage0/bin/rxfnsl-rxas-assemble.rxbin",
                     "lib/rxfnsb/rexx/library-rexx.rxbin", "lib/rxfnsb/rxas/library-rxas.rxbin",
                     "lib/rxfnsl/rexx/llirservices.rxas", "lib/rxfnsl/rexx/lllanguage.rxas",
                     "lib/rxfnsl/rxas/llrxlink.rxbin", "lib/rxfnsl/assemble/llrxasassemble.rxbin",
                     "lib/rxfnsl/analysis/llirinline.rxbin", "lib/rxfnsl/execute/llirexecute.rxbin",
                     "L1/llsyntax.rxas", "L2/llsyntax.rxas"},
    "compiler-g0": {"generation.json", "bin/library.rxbin", "bin/rxfs.rxplugin",
                    "bin/contracts/rxfs.rxbin", "lib/rxfnsl/rxas/llrxascatalog.crexx",
                    "langtools/bootstrap/L2/rxlang-linked.rxbin",
                    "langtools/stage1-levelb/rxc-b-linked.rxbin",
                    "langtools/rxas/llrxas-linked.rxbin", "langtools/rxlink/llrxlink-linked.rxbin",
                    "research/level-l/compilers/levelb-generation/generation.rxbin",
                    "research/level-l/compilers/levelb-generation/generation_sources.rxbin"},
    "toolchain-g1": {"generation.json", "generated/lludata.crexx"} | GENERATION_FILES,
    "toolchain-g2": {"generation.json", "generated/lludata.crexx"} | GENERATION_FILES,
    "libraries": {"bin/classlib.rxbin", "bin/rxfnsc.rxbin", "bin/rxfnsg.rxbin",
                  "bin/llctarget.rxbin", "bin/llccompiler.rxbin", "bin/llcdynamic.rxbin",
                  "bin/llrexx.rxbin", "bin/llcbrowser.rxbin",
                  "langtools/compilers/levelc/backend/opt/rxc-c-command-linked.rxbin"},
    "fixtures": {"fixtures.json", "bin/library.rxbin", "bin/rxcexits.rxbin",
                 "interpreter/test_rxvml_spans.rxbin", "interpreter/test_context_output.rxbin",
                 "interpreter/test_initializer_lineage.rxbin",
                 "interpreter/test_persistent_worker_executor.rxbin",
                 *(f"langtools/tests/sustained-vm/{name}{ext}" for name in ("values", "providers")
                   for ext in (".rxas", ".rxbin", "-linked.rxbin"))},
    "dependencies": {"dependencies.json", "bin/lempar.c"},
    "forge": {"forge.json"},
    "product": {"bin/maclib.rexx", "bin/macsys.rexx", "bin/mathlib.rexx", "bin/syslib.rexx"},
}


def tools(kind):
    target = profile()
    names = TOOLS.get(kind, ())
    if kind == "product" and portable(kind):
        names += ("llperf",)
    if kind in ("bootstrap", "compiler-g0") and not target.compiler.startswith("msvc"):
        names += ("rxtvm",)
    return {"bin/" + name + (".exe" if target.windows else "") for name in names}


def required_files(kind):
    required = tools(kind) | REQUIRED.get(kind, set())
    if kind in ("bootstrap", "toolchain-g0", "product"):
        required.add("host.json")
    if kind == "forge" and portable(kind):
        required.add("bin/librxstdlib_forge.a")
    if kind == "bootstrap":
        if profile().windows:
            prefix = "" if profile().compiler.startswith("msvc") else "lib"
            required.add("bin/" + prefix + "rxvm_jit_orc.dll")
        else:
            required.add("bin/librxvm_jit_orc.so")
    return required


def verify_host_manifest(prefix, entries, kind):
    # Only the files belonging to CMake's bootstrap component are listed
    # here. The full transport inventory also covers all other staged files.
    host = json.loads((prefix / "host.json").read_text(encoding="utf-8"))
    target = profile()
    header = dict(line.split("=", 1) for line in host["header"])
    arch = header["HOST_ARCH"].lower().replace("amd64", "x86_64")
    if (len(header) != len(host["header"]) or header["FORMAT"] != "1"
            or header["HOST_OS"] != target.system or arch != target.machine
            or header["HOST_POINTER_BITS"] != "64" or header["JIT"] != "ON"
            or not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", header["CREXX_VERSION_CORE"])
            or not re.fullmatch(r"[0-9]+", header["RXBIN"])
            or not re.fullmatch(r"[0-9a-f]{64}", header["CREXX_RXAS_CATALOG_FINGERPRINT"])):
        raise PackageError("profile", "incompatible bootstrap header")
    abi = header["HOST_ABI"]
    if target.system == "Darwin" and abi != f"MachO-LITTLE_ENDIAN-{target.machine}":
        raise PackageError("profile", "incompatible macOS ABI")
    if target.system == "Linux" and not re.fullmatch(r"ELF-.*-LITTLE_ENDIAN", abi):
        raise PackageError("profile", "incompatible Linux ABI")
    if target.windows:
        compiler = "MSVC" if target.compiler.startswith("msvc") else "GNU"
        if abi != f"PE-{compiler}-LITTLE_ENDIAN":
            raise PackageError("profile", "incompatible Windows compiler ABI")
    files = host["files"]
    if not files or any(not name.startswith("bin/") or name not in entries
                        or entries[name][0] != digest for name, digest in files.items()):
        raise ValueError(f"invalid {kind} host inventory")


def member_name(name, names):
    # Reject path aliases before touching the filesystem. A publisher on Linux
    # must reject entries that would collide or become devices on Windows/macOS.
    if not name or "\\" in name or ":" in name or "\0" in name:
        raise PackageError("archive", "unexpected archive entry")
    for part in name.split("/"):
        if part in ("", ".", "..") or part.endswith((" ", ".")) or re.fullmatch(
                r"(?:con|prn|aux|nul|com[1-9]|lpt[1-9])(?:\..*)?", part, re.I):
            raise PackageError("archive", "unexpected archive entry")
    normalized = unicodedata.normalize("NFC", name).casefold()
    if normalized in names:
        raise PackageError("archive", "duplicate archive entry")
    names.add(normalized)


def file_digest(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def verify_isa(prefix, kind, entries):
    """Bind the producer's verified target to every installed native Forge output."""
    if not portable(kind):
        if "isa.json" in entries:
            raise PackageError("isa", "unexpected ISA evidence")
        return
    if "isa.json" not in entries:
        raise PackageError("isa", "missing ISA evidence")
    try:
        proof = json.loads((prefix / "isa.json").read_text(encoding="utf-8"))
    except ValueError as exc:
        raise PackageError("isa", "malformed ISA evidence") from exc
    hashes = {name: value[0] for name, value in entries.items()}
    required = isa_members(kind, hashes)
    if (not required <= hashes.keys() or not isinstance(proof, dict)
            or type(proof.get("schema")) is not int
            or proof != dict(schema=1, target=PORTABLE_TARGET,
                             files={name: hashes[name] for name in required})):
        raise PackageError("isa", "incompatible ISA evidence")


def inventory(prefix, kind):
    target = profile()
    entries = {}
    names = set()
    executables = tools(kind)
    required = required_files(kind)
    for path in sorted(prefix.rglob("*")):
        name = path.relative_to(prefix).as_posix()
        member_name(name, names)
        if path.is_symlink():
            raise ValueError("unexpected package link")
        if path.is_dir():
            continue
        if not path.is_file():
            raise ValueError("unexpected package member")
        stat = path.stat()
        if (name in required or kind == "forge") and not stat.st_size:
            raise ValueError(f"empty input {name}")
        executable = name.lower().endswith(".exe") if target.windows else bool(stat.st_mode & 0o100)
        if name in executables and not executable:
            raise ValueError(f"non-executable tool {name}")
        # Windows synthesizes POSIX modes. Canonical archive modes also make
        # cross-host inspection independent of umask and extracted ZIP bits.
        entries[name] = [file_digest(path), 0o755 if executable else 0o644]
    if missing := required - entries.keys():
        raise ValueError(f"incomplete {kind} package: {sorted(missing)}")
    if kind == "native" and not (any(name.endswith(".rxplugin") for name in entries)
                                 and any(name.endswith((".a", ".lib")) for name in entries)):
        raise ValueError("incomplete native plugins or archives")
    verify_isa(prefix, kind, entries)
    if "host.json" in required:
        verify_host_manifest(prefix, entries, kind)
    if kind == "forge" and any(not re.fullmatch(
            r"objects/[0-9a-f]{64}\.(?:o|obj)|bin/librxstdlib_forge(?:_wasm)?\.a", name)
            for name in entries if name not in ("forge.json", "isa.json")):
        raise ValueError("invalid Forge object")
    if kind in GENERATIONS or kind in ("dependencies", "forge", "fixtures"):
        name = "generation.json" if kind in GENERATIONS else kind + ".json"
        manifest = json.loads((prefix / name).read_text(encoding="utf-8"))
        if kind in GENERATIONS and (manifest["generation"] != kind[-2:].upper()
                                    or manifest["opt_level"] != generation_opt_level()):
            raise PackageError("stale", "wrong generation or optimization")
        recorded = manifest if kind in ("dependencies", "forge") else manifest["files"]
        # The ISA evidence is created after forge.json. The transport
        # inventory covers both manifests and all payload bytes.
        if recorded != {path: value[0] for path, value in entries.items()
                        if path not in (name, "isa.json")}:
            raise ValueError(f"invalid {kind} file manifest")
    return entries


def metadata(kind):
    return dict(schema=SCHEMA, kind=kind, profile=profile()._asdict(), key=source_key(kind),
                parser=parser_revision(kind))


def host_tuned(kind):
    return kind in HOST_CODE and not portable(kind)


def pack(prefix, kind, archive):
    check_host()
    with tempfile.TemporaryDirectory(dir=archive.parent) as tmp:
        root = Path(tmp)
        # Only materialize local file aliases such as rxvm -> rxtvm. Never
        # traverse directory links, which can include a recursive parent.
        base = prefix.resolve(strict=True)
        for path in prefix.rglob("*"):
            if path.is_symlink() and not (path.resolve(strict=True).is_relative_to(base)
                                          and path.is_file()):
                raise ValueError("link outside package or directory link")
            if not path.is_dir() and not path.is_file():
                raise ValueError("unexpected package member")
        payload = root / "payload"
        shutil.copytree(prefix, payload)
        files = inventory(payload, kind)
        features = sorted(host_features()) if host_tuned(kind) else []
        if host_tuned(kind) and not features:
            raise PackageError("cpu", "missing host CPU features")
        commit = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True, stderr=subprocess.PIPE)
        manifest = dict(metadata(kind), files=files, features=features, commit=commit.strip())
        (root / "manifest.json").write_text(json.dumps(manifest, sort_keys=True), encoding="utf-8")
        # Fix tar/gzip metadata, so repacking the same inputs and provenance is
        # independent of the temporary directory, UID, file mtimes and umask.
        with archive.open("xb") as raw, gzip.GzipFile(fileobj=raw, filename="", mode="wb",
                                                       compresslevel=2, mtime=0) as output, \
                tarfile.open(fileobj=output, mode="w|") as tar:
            for name in ["manifest.json", *("payload/" + key for key in files)]:
                path = root / name
                entry = tarfile.TarInfo(name)
                entry.size = path.stat().st_size
                entry.mode = 0o644 if name == "manifest.json" else files[name[8:]][1]
                with path.open("rb") as stream:
                    tar.addfile(entry, stream)


def extract(archive, root):
    # The format needs only regular files. Do not honor tar ownership,
    # permission flags, symlinks, hard links, devices or directory metadata.
    names = set()
    with tarfile.open(archive, "r|gz") as tar:
        for member in tar:
            name = member.name
            member_name(name, names)
            if (member.type != tarfile.REGTYPE or member.mode not in (0o644, 0o755)
                    or not (name == "manifest.json" or name.startswith("payload/"))):
                raise PackageError("archive", "unexpected archive entry")
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            with tar.extractfile(member) as source, path.open("xb") as destination:
                shutil.copyfileobj(source, destination)
            path.chmod(member.mode)
    return json.loads((root / "manifest.json").read_text(encoding="utf-8"))


def unpack(archive, kind, destination, *, inspect_only=False):
    # Never overlay a previous prefix, even after an interrupted restore.
    if destination.exists() or destination.is_symlink():
        raise ValueError("destination already exists")
    if not inspect_only:
        check_host()
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=destination.parent) as tmp:
        root = Path(tmp)
        info = extract(archive, root)
        if info.get("profile") != profile()._asdict():
            raise PackageError("profile", "incompatible package profile")
        if any(info.get(name) != value for name, value in metadata(kind).items()):
            raise PackageError("stale", "stale or incompatible package")
        if not re.fullmatch("[0-9a-f]{40}", info["commit"]):
            raise PackageError("source", "invalid source revision")
        if info["files"] != inventory(root / "payload", kind):
            raise ValueError("invalid file inventory")
        features = info.get("features")
        if (not isinstance(features, list) or any(not isinstance(s, str) or not s for s in features)
                or bool(features) != host_tuned(kind)):
            raise PackageError("cpu", "invalid CPU manifest")
        if inspect_only:
            return
        if features and not set(features) <= host_features():
            raise PackageError("cpu", "incompatible CPU")
        (root / "payload").rename(destination)
        print(f"Verified {kind} from {info['commit']}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=("key", "pack", "unpack", "inspect"))
    parser.add_argument("kind", choices=KINDS)
    parser.add_argument("archive", type=Path, nargs="?")
    parser.add_argument("prefix", type=Path, nargs="?")
    args = parser.parse_args()
    if args.command == "key":
        print(source_key(args.kind))
    elif args.prefix is None:
        parser.error("archive and prefix are required")
    elif args.command == "pack":
        pack(args.prefix, args.kind, args.archive)
    else:
        unpack(args.archive, args.kind, args.prefix, inspect_only=args.command == "inspect")


def cli():
    # A package or its filenames can be supplied by another job. Keep
    # diagnostics bounded and independent of all paths and manifest text.
    try:
        main()
        return 0
    except PackageError as exc:
        code = exc.code
    except (tarfile.TarError, gzip.BadGzipFile, EOFError, zlib.error):
        code = "archive"
    except (ValueError, KeyError, TypeError, AttributeError):
        code = "inventory"
    except subprocess.CalledProcessError:
        code = "source"
    except OSError:
        code = "io"
    print("QA_PACKAGE_ERROR:" + code, file=sys.stderr)
    return 1


if __name__ == "__main__":
    raise SystemExit(cli())
