"""Exchange verified Linux CI inputs. CMake still owns the bootstrap ABI."""
import argparse
import hashlib
import json
import os
import re
from pathlib import Path
import platform
import shutil
import subprocess
import tarfile
import tempfile

KINDS = ("bootstrap", "product")
PROFILE = "ubuntu-24.04-x64-gcc-release-llvm18-jit-no-llama-v1"


def source_key(kind):
    # Tree IDs cover file modes and pinned submodule revisions. Exclude only
    # non-producers. In particular, never filter by .rexx or .crexx extension.
    tree = subprocess.check_output(["git", "ls-tree", "-z", "HEAD"])
    # examples/fortran_iv/grammar is an rxpp input in both distributions.
    ignored = {b"agents", b"docs", b"performance", b"research",
               b"AGENTS.md", b"README.md", b"GEMINI.md", b".agents"}
    inputs = [row for row in tree.split(b"\0") if row.split(b"\t")[-1] not in ignored]
    external = os.environ["CREXX_QA_DSL_REVISION"]
    if not re.fullmatch("[0-9a-f]{40}", external):
        raise ValueError("unresolved parser revision")
    return hashlib.sha256(b"\0".join([PROFILE.encode(), kind.encode(), external.encode(), *inputs])).hexdigest()


def host_features():
    # Release rxforge uses LLVM detectHost. Do not run a wrapper on a CPU
    # missing ISA extensions available to the producer.
    for line in Path("/proc/cpuinfo").read_text().splitlines():
        if line.startswith("flags"):
            return set(line.split(":", 1)[1].split())
    raise ValueError("missing host CPU features")


def inventory(prefix, kind):
    required = {"bin/rxc", "bin/rxas", "bin/rxlink", "bin/library.rxbin", "bin/rxcexits.rxbin"}
    if kind == "bootstrap":
        required.update({"bootstrap.manifest", "bin/rxas-boot", "bin/rxtvm", "bin/rxbvm"})
    else:
        required.update({"bin/crexx", "bin/rxvm", "bin/rxvme", "bin/rxdas", "bin/rxdb", "bin/rxcpack"})
    entries = {}
    for path in sorted(prefix.rglob("*")):
        if path.is_symlink() or not path.is_file():
            if path.is_dir() and not path.is_symlink():
                continue
            raise ValueError(f"unexpected package member {path.name}")
        name = path.relative_to(prefix).as_posix()
        if name in required:
            if not path.stat().st_size:
                raise ValueError(f"empty input {name}")
            if not path.suffix and not os.access(path, os.X_OK):
                raise ValueError(f"non-executable tool {name}")
        with path.open("rb") as f:
            digest = hashlib.file_digest(f, "sha256").hexdigest()
        entries[name] = [digest, path.stat().st_mode & 0o777]
    if not required.issubset(entries):
        raise ValueError(f"incomplete {kind} package: {sorted(required - entries.keys())}")
    return entries


def pack(prefix, kind, archive):
    with tempfile.TemporaryDirectory(dir=archive.parent) as tmp:
        root = Path(tmp)
        # A distribution can use rxvm -> rxtvm. Only materialize in-tree links.
        for path in prefix.rglob("*"):
            if path.is_symlink() and not path.resolve(strict=True).is_relative_to(prefix.resolve()):
                raise ValueError("link outside package")
        payload = root / "payload"
        shutil.copytree(prefix, payload)
        manifest = dict(kind=kind, profile=PROFILE, key=source_key(kind),
                        parser=os.environ["CREXX_QA_DSL_REVISION"],
                        commit=subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip(),
                        features=sorted(host_features()), files=inventory(payload, kind))
        (root / "manifest.json").write_text(json.dumps(manifest, sort_keys=True))
        with tarfile.open(archive, "x:gz", compresslevel=2) as tar:
            tar.add(root / "manifest.json", "manifest.json")
            tar.add(payload, "payload")


def unpack(archive, kind, destination, *, inspect_only=False):
    # The caller authenticates the entire archive before unpacking. Never
    # overlay a previous prefix, even after an interrupted restore.
    if destination.exists() or destination.is_symlink():
        raise ValueError("destination already exists")
    with tempfile.TemporaryDirectory(dir=destination.parent) as tmp:
        root = Path(tmp)
        with tarfile.open(archive, "r:gz") as tar:
            names = set()
            for member in tar:
                if (not (member.isdir() or member.isfile()) or member.name in names
                        or ".." in Path(member.name).parts
                        or (member.name != "manifest.json" and Path(member.name).parts[:1] != ("payload",))):
                    raise ValueError("unexpected archive entry")
                names.add(member.name)
                tar.extract(member, root, filter="data")
        info = json.loads((root / "manifest.json").read_text())
        if (info["kind"], info["profile"], info["key"]) != (kind, PROFILE, source_key(kind)):
            raise ValueError("stale or incompatible package")
        if info["parser"] != os.environ["CREXX_QA_DSL_REVISION"]:
            raise ValueError("parser dependency mismatch")
        if info["files"] != inventory(root / "payload", kind):
            raise ValueError("invalid file inventory")
        if inspect_only:
            return
        if not info["features"] or not set(info["features"]) <= host_features():
            raise ValueError("incompatible CPU")
        (root / "payload").rename(destination)
        print(f"Verified {kind} from {info['commit']}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=("key", "pack", "unpack", "inspect"))
    parser.add_argument("kind", choices=KINDS)
    parser.add_argument("archive", type=Path, nargs="?")
    parser.add_argument("prefix", type=Path, nargs="?")
    args = parser.parse_args()
    if platform.system() != "Linux" or platform.machine() != "x86_64" or (
            platform.freedesktop_os_release().get("VERSION_ID") != "24.04"
            or platform.freedesktop_os_release()["ID"] != "ubuntu"):
        parser.error("no package profile for this host")
    if args.command == "key":
        print(source_key(args.kind))
    elif args.command == "pack":
        pack(args.prefix, args.kind, args.archive)
    else:
        unpack(args.archive, args.kind, args.prefix, inspect_only=args.command == "inspect")


if __name__ == "__main__":
    main()
