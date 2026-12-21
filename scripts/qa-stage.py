"""Partition the tested install, and compose independently verified QA inputs."""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
BASE = ("dependencies", "bootstrap", "toolchain-g0", "libraries", "native", "forge", "product")
VM_HOSTS = ("linux-x86_64", "macos-arm64")
HOST = ("bootstrap", "toolchain-g0", "product")
G_MEMBERS = "lib/rxfnsg/rexx/stage-g/work/members"
B_COMMAND = "langtools/stage1-levelb/rxc-b-linked.rxbin"
C_COMMAND = "langtools/compilers/levelc/backend/opt/rxc-c-command-linked.rxbin"
EXE = ".exe" if os.name == "nt" else ""


def kinds():
    return BASE + (("fixtures",) if os.environ["CREXX_QA_PROFILE"] in VM_HOSTS else ())


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def copy(src, dest):
    if dest.exists():
        raise ValueError(f"overlapping QA inputs at {dest}")
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dest)


def files(root):
    for entry in sorted(root.rglob("*")):
        if entry.is_file():
            if not entry.resolve().is_relative_to(root.resolve()):
                raise ValueError(f"file outside staged prefix {entry}")
            yield entry.relative_to(root).as_posix()


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, sort_keys=True) + "\n", encoding="utf-8")


def run(script, *args):
    subprocess.run([sys.executable, HERE / script, *args], check=True)


def load_script(name):
    spec = importlib.util.spec_from_file_location(name, HERE / (name + ".py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def host_kind(relative):
    name = Path(relative).name.removesuffix(".exe")
    if name in {"rxc-b", "rxas", "rxlink", "rxdas", "rxlang", "crexx-contract",
                "library.rxbin", "rxcexits.rxbin"}:
        return "toolchain-g0"
    if name in {"rxc-c", "rxpp", "rxvme", "rxbvme"} or name.endswith(".rexx"):
        return "product"
    return "bootstrap"


def installed_kind(relative):
    name = Path(relative).name.removesuffix(".exe")
    if name.startswith("librxstdlib_forge") and name.endswith(".a"):
        return "forge"
    if name.endswith(".rxbin"):
        if name.startswith("rxfnsl") or name in {"rxlanglib.rxbin", "llbcompiler.rxbin"}:
            return "toolchain-g0"
        return "libraries"
    if (name.endswith((".rxplugin", ".rxvmplugin", ".lib", ".a", ".so", ".dylib", ".dll"))
            or name in {"rxvm", "crexxsaa", "rxbvm_audit", "rxlean"}):
        return "native"
    return "product"


def prove_isa(build, parts, packages=None):
    # Check the actual wrapper outputs before binding the installed (possibly
    # signed or relocated) launchers. A cached wrapper input must have passed
    # the same target check as a locally generated object.
    package = load_script("qa-package")
    if not package.portable("forge"):
        return
    names = {"llrxas-launcher-forge": "rxas", "llrxlink-launcher-forge": "rxlink",
             "llrxdas-launcher-forge": "rxdas", "llcrexx-contract-launcher-forge": "crexx-contract",
             "rxlang-forge": "rxlang", "llperf-launcher-forge": "llperf",
             "rxc-b-launcher-forge": "rxc-b", "rxc-c-launcher-forge": "rxc-c", "llrexx-launcher-forge": "llrexx"}
    verified = set()
    # A partial build may link a previously verified archive without
    # producing it again. Bind the installed copy to the restored evidence.
    archive = "bin/librxstdlib_forge.a"
    if packages and (packages / "forge").is_dir():
        saved = json.loads((packages / "forge/isa.json").read_text(encoding="utf-8"))
        if (saved["target"] == package.PORTABLE_TARGET
                and saved["files"][archive] == digest(parts / "forge" / archive)):
            verified.add("bin/rxvme" + EXE)
    for record in (build / "qa-forge").glob("*.o.json"):
        obj = record.with_suffix("")
        proof = json.loads(record.read_text(encoding="utf-8"))
        if proof["sha256"] != digest(parts / "forge/objects" / obj.name):
            raise ValueError("changed Forge object after target verification")
        verified.add("objects/" + obj.name)
        if proof["output"] == "librxstdlib_forge.a":
            if proof["sha256"] != digest(parts / "forge/bin/librxstdlib_forge.a"):
                raise ValueError("installed Forge archive differs from verified output")
            verified.update({"bin/librxstdlib_forge.a", "bin/rxvme" + EXE})
        elif Path(proof["output"]).stem in names:
            verified.add("bin/" + names[Path(proof["output"]).stem] + EXE)
    for kind in sorted(package.HOST_CODE):
        if packages and (packages / kind).is_dir():
            continue  # collect uses this verified layer verbatim
        prefix = parts / kind
        hashes = {path: digest(prefix / path) for path in files(prefix)}
        expected = package.isa_members(kind, hashes)
        if not expected <= verified:
            raise ValueError(f"missing baseline Forge evidence for {sorted(expected - verified)}")
        write(prefix / "isa.json", dict(schema=1, target=package.PORTABLE_TARGET,
                                        files={path: hashes[path] for path in expected}))


def level_l_members(build, foundation):
    # The Level L linker parity test replays the original library recipe.
    for kind in ("rexx", "rxas"):
        rel = f"lib/rxfnsb/{kind}/library-{kind}.rxbin"
        copy(build / rel, foundation / rel)
    # The compiler-shape tests read the RXAS paired with each core image.
    # Original control files also name individual optional package members.
    for stage in ("stage0", "lib"):
        for image in (build / stage / "rxfnsl/rexx").glob("ll*.rxbin"):
            for source in (image, image.with_suffix(".rxas")):
                copy(source, foundation / source.relative_to(build))
    for package in ("analysis", "rxas", "assemble", "execute"):
        for image in (build / "lib/rxfnsl" / package).glob("ll*.rxbin"):
            copy(image, foundation / image.relative_to(build))


def partition(build, core, installed, parts, packages):
    header, members = [], {kind: {} for kind in HOST}
    for line in (installed / "bootstrap.manifest").read_text().splitlines():
        if not line.startswith("SHA256="):
            header.append(line)
            continue
        sha, rel = line[7:].split("  ", 1)
        kind = host_kind(rel)
        if digest(installed / rel) != sha:
            raise ValueError(f"bootstrap changed during collection {rel}")
        members[kind][rel] = sha
        copy(installed / rel, parts / kind / rel)
    for kind in HOST:
        write(parts / kind / "host.json", dict(header=header, files=members[kind]))
    for rel in files(core / "bin"):
        name = "bin/" + rel
        if name not in members[host_kind(name)]:
            copy(core / name, parts / installed_kind(name) / name)
    # The Level G controller publishes the image and these explicit members
    # together. Never suppress a producer while dropping its byproducts.
    for member in (build / G_MEMBERS).glob("*/*.rx*"):
        if member.suffix in (".rxbin", ".rxas") and member.stem == member.parent.name:
            copy(member, parts / "libraries" / member.relative_to(build))
    # This is the input to the Classic launcher, distinct from the installed
    # compiler service. Keep it outside the distribution's bin directory.
    if not (packages and (packages / "libraries").is_dir()):
        copy(build / C_COMMAND, parts / "libraries" / C_COMMAND)
    # A partial product build may never have requested the private members.
    # collect() reuses the complete verified layer when one is available.
    if not (packages and (packages / "toolchain-g0").is_dir()):
        foundation = parts / "toolchain-g0"
        for image in ("library", "rxfnsl", "rxfnsl-rxas", "rxfnsl-rxas-assemble", "rxfnsl-analysis"):
            rel = f"stage0/bin/{image}.rxbin"
            copy(build / rel, foundation / rel)
        copy(build / B_COMMAND, foundation / B_COMMAND)
        level_l_members(build, foundation)
        for step in ("L1", "L2"):
            rel = f"{step}/llsyntax.rxas"
            copy(build / "langtools/bootstrap" / rel, foundation / rel)
    dependencies = parts / "dependencies"
    for name in ("lemon" + EXE, "lempar.c", "re2c" + EXE):
        subdir = "re2c" if name.startswith("re2c") else "lemon"
        src = build / "third_party" / subdir / name
        if packages and (packages / "dependencies/bin" / name).is_file():
            src = packages / "dependencies/bin" / name
        copy(src, dependencies / "bin" / name)
    write(dependencies / "dependencies.json",
          {name: digest(dependencies / name) for name in files(dependencies)})
    forge = parts / "forge"
    for obj in (build / "qa-forge").glob("*.o"):
        copy(obj, forge / "objects" / obj.name)
    write(forge / "forge.json", {name: digest(forge / name) for name in files(forge)})
    prove_isa(build, parts, packages)


def verify_fixture_libraries(packages, present):
    # Transport authenticates each archive separately. Bind the images to the
    # exact providers that will be assembled into the runtime prefix.
    if not {"bootstrap", "toolchain-g0", "libraries"} <= present:
        raise ValueError("incomplete VM provider inputs")
    fixtures = packages / "fixtures"
    recorded = json.loads((fixtures / "fixtures.json").read_text(encoding="utf-8")).get("libraries")
    host = json.loads((packages / "toolchain-g0/host.json").read_text(encoding="utf-8"))["files"]
    expected = {}
    for name in load_script("qa-fixtures").LIBRARIES:
        if host_kind(name) == "toolchain-g0":
            # The fixture donor includes copies of the host library and exits.
            if host.get(name) != digest(fixtures / name):
                raise ValueError(f"incompatible fixture {name}")
            expected[name] = host[name]
        else:
            expected[name] = digest(packages / "libraries" / name)
    if recorded != expected:
        raise ValueError("incompatible fixture library inventory")


def usable_packages(packages, require=False):
    present = {kind for kind in BASE + ("fixtures",) if packages and (packages / kind).is_dir()}
    if require and not present.issuperset(kinds()):
        raise ValueError(f"missing packages {sorted(set(kinds()) - present)}")
    if "fixtures" in present:
        try:
            verify_fixture_libraries(packages, present)
        except (OSError, ValueError) as error:
            if require:
                raise
            print(f"Skipping VM fixtures: {error}", flush=True)
            present.remove("fixtures")
    return present


def compose(packages, output, require=False):
    present = usable_packages(packages, require)
    output.mkdir(parents=True, exist_ok=False)
    for kind in ("dependencies", "forge", "fixtures"):
        if kind in present:
            shutil.copytree(packages / kind, output / kind)
    if "bootstrap" not in present:
        return present
    layers = ["bootstrap"]
    if "toolchain-g0" in present:
        layers.append("toolchain-g0")
        foundation = packages / "toolchain-g0"
        if digest(foundation / "L1/llsyntax.rxas") != digest(foundation / "L2/llsyntax.rxas"):
            raise ValueError("Level L generator failed to converge")
        # The executable is a host producer. Keep its linked image separately
        # for target packaging and rebuilding a changed native launcher.
        copy(foundation / B_COMMAND, output / B_COMMAND)
        shutil.copytree(foundation / "stage0", output / "stage0")
        for library in ("rxfnsb", "rxfnsl"):
            source = foundation / "lib" / library
            if source.is_dir():
                shutil.copytree(source, output / "lib" / library)
        if "product" in present:
            layers.append("product")
    host = output / ("seed" if len(layers) == 1 else "host")
    header, hashes = None, {}
    for kind in layers:
        manifest = json.loads((packages / kind / "host.json").read_text())
        if header is None:
            header = manifest["header"]
        if manifest["header"] != header or header[0] != "FORMAT=1":
            raise ValueError("mixed bootstrap headers")
        for rel, sha in manifest["files"].items():
            src = packages / kind / rel
            if (not rel.startswith("bin/") or "\\" in rel or ".." in rel.split("/")
                    or not src.resolve().is_relative_to((packages / kind / "bin").resolve())
                    or host_kind(rel) != kind or digest(src) != sha):
                raise ValueError(f"invalid bootstrap entry {rel}")
            copy(src, host / rel)
            hashes[rel] = sha
    header[0] = f"FORMAT={4 - len(layers)}"
    records = [f"SHA256={hashes[rel]}  {rel}" for rel in sorted(hashes)]
    (host / "bootstrap.manifest").write_bytes(("\n".join(header + records) + "\n").encode())
    if len(layers) == 1:
        return present
    if "libraries" in present:
        copy(packages / "libraries" / C_COMMAND, output / C_COMMAND)
        if (packages / "libraries" / G_MEMBERS).is_dir():
            shutil.copytree(packages / "libraries" / G_MEMBERS, output / G_MEMBERS)
        full = {"product", "native", "forge"} <= present
        prefix = output / ("product" if full else "libraries")
        for kind in layers + ["libraries"] + (["native", "forge"] if full else []):
            for rel in files(packages / kind / "bin"):
                copy(packages / kind / "bin" / rel, prefix / "bin" / rel)
    if require:
        for tool, option in (("lemon", "-x"), ("re2c", "--version")):
            subprocess.run([output / "dependencies/bin" / (tool + EXE), option], check=True)
        run("qa-installed.py", host, "--bootstrap")
        run("qa-installed.py", output / "product", "--books-only")
        print("Verified restored packages and consumers:", " ".join(kinds()), flush=True)
    return present


def report_hits(present):
    if "QA_DIGESTS" not in os.environ:
        return
    restored = json.loads(os.environ["QA_DIGESTS"] or "{}")
    digests = {kind: sha for kind, sha in restored.items() if kind in present}
    with Path(os.environ["GITHUB_OUTPUT"]).open("a", encoding="utf-8") as stream:
        print("hits=" + " ".join(digests), file=stream)
        print("digests=" + json.dumps(digests, separators=(",", ":")), file=stream)


def collect(build, core, output, packages):
    output.mkdir(parents=True, exist_ok=False)
    if os.name != "nt":
        source = json.loads((build / "qa-fixture-config.json").read_text())["DSLSH_SOURCE_DIR"]
        parser = subprocess.check_output(["git", "-C", source, "rev-parse", "HEAD"], text=True).strip()
        os.environ["CREXX_QA_DSL_REVISION"] = parser
        (output / "parser-revision").write_text(parser + "\n")
    else:
        os.environ["CREXX_QA_DSL_REVISION"] = "disabled"
    # Collection receives the original read-only restore directory, including
    # any incompatible fixtures omitted from the composed prefix.
    present = usable_packages(packages)
    hits = [kind for kind in kinds() if kind in present]
    write(output / "selection.json", {"reused": hits, "built": sorted(set(kinds()) - set(hits))})
    if len(hits) == len(kinds()):
        with tempfile.TemporaryDirectory(prefix="qa-verify-") as tmp:
            compose(packages, Path(tmp) / "test", require=True)
        return
    with tempfile.TemporaryDirectory(prefix="qa-stage-") as tmp:
        work = Path(tmp)
        installed = work / "installed"
        subprocess.run(["cmake", "--install", build, "--component", "bootstrap",
                        "--prefix", installed], check=True, stdout=subprocess.DEVNULL)
        partition(build, core, installed, work / "parts", packages)
        if "fixtures" in kinds() and "fixtures" not in hits:
            run("qa-fixtures.py", "collect", "--build", build, "--output", work / "parts/fixtures")
        for kind in kinds():
            if kind in hits:
                shutil.copytree(packages / kind, work / "restored" / kind)
                continue
            archive = output / f"{kind}.tar.gz"
            run("qa-package.py", "pack", kind, archive, work / "parts" / kind)
            run("qa-package.py", "unpack", kind, archive, work / "restored" / kind)
        compose(work / "restored", work / "test", require=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="action", required=True)
    stage = commands.add_parser("collect")
    stage.add_argument("--build", type=Path, required=True)
    stage.add_argument("--core", type=Path, required=True)
    stage.add_argument("--packages", type=Path)
    restore = commands.add_parser("compose")
    restore.add_argument("--packages", type=Path, required=True)
    restore.add_argument("--require", action="store_true")
    for command in (stage, restore):
        command.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if args.action == "collect":
        collect(args.build, args.core, args.output, args.packages)
    else:
        report_hits(compose(args.packages, args.output, args.require))
