"""Freeze an opt-in GEN-01 seed, run the Rexx driver and retain checked outputs.

The package exchange authenticates remote inputs *before* this command. Local
manifests bind each generation to the actual predecessor bytes and live inputs.
Only the original two-build driver invocation can establish fresh convergence.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
COMPILERS = "research/level-l/compilers"
DRIVER = COMPILERS + "/levelb-generation"
MANIFEST = "generation.json"
EXE = ".exe" if os.name == "nt" else ""
VM = "bin/rxbvm" + EXE
THREADED = "bin/rxtvm" + EXE
SEED = {
    VM, "bin/library.rxbin", "bin/rxfs.rxplugin", "bin/contracts/rxfs.rxbin",
    "lib/rxfnsl/rxas/llrxascatalog.crexx", "langtools/bootstrap/L2/rxlang-linked.rxbin",
    "langtools/rxas/llrxas-linked.rxbin", "langtools/rxlink/llrxlink-linked.rxbin",
    COMPILERS + "/backend/opt/llrxc-b-linked.rxbin",
    DRIVER + "/generation.rxbin", DRIVER + "/generation_sources.rxbin",
}
PRODUCTS = {"products/" + name + ".rxbin" for name in (
    "library", "rxfnsl", "rxfnsl-rxas", "rxfnsl-analysis", "rxfnsl-rxas-assemble",
    "rxlang", "llrxc-b", "llrxas", "llrxlink")}
UNICODE = "generated/lludata.crexx"


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def identity(obj):
    return hashlib.sha256(json.dumps(obj, sort_keys=True).encode()).hexdigest()


def sources(root):
    # Include uncommitted edits and newly added members of the directories
    # enumerated by generation_sources. The Rexx driver owns actual selection.
    paths = [root / "scripts/qa-generations.py"]
    for folder in ("lib/rxfnsb/rexx", "lib/rxfnsb/rxas", "lib/rxfnsl",
                   "langtools", COMPILERS + "/levelb"):
        paths.extend(p for p in (root / folder).rglob("*")
                     if not {"tests", "examples", "perf"}.intersection(p.relative_to(root).parts)
                     and not p.is_relative_to(root / "langtools/compilers/levelc")
                     and (p.suffix in {".crexx", ".rxas", ".rxl", ".levell"}
                          or p.name == "CMakeLists.txt"))
    for name in ("nested", "sdk", "generation", "generation_sources"):
        paths.append(root / COMPILERS / "tests/levelb" / (name + ".crexx"))
    data = root / "lib/rxfnsb/unicode/data/unicode-17.0.0"
    paths.extend(p for p in data.rglob("*") if p.is_file() and p.suffix != ".md")
    return identity({p.relative_to(root).as_posix(): digest(p) for p in paths})


def inventory(prefix, stage, *, produced=False):
    if prefix.is_symlink() or not prefix.is_dir():
        raise ValueError("missing or linked generation prefix")
    paths = {}
    for p in prefix.rglob("*"):
        rel = p.relative_to(prefix).as_posix()
        # The raw build and generation scratch contain unrelated targets,
        # temporary imports and linker controls. Never retain these.
        if produced:
            if stage == "G0":
                if rel not in SEED and rel != THREADED:
                    continue
            elif not (rel == UNICODE or rel.startswith("modules/") or
                      rel.startswith("products/") and p.suffix == ".rxbin"):
                continue
        if p.is_symlink():
            raise ValueError(f"linked generation member {rel}")
        if p.is_dir() or rel == MANIFEST:
            continue
        if not p.is_file() or not p.stat().st_size:
            raise ValueError(f"invalid generation member {rel}")
        if p.suffix == ".rxbin":
            with p.open("rb") as stream:
                if stream.read(8) != b"cReXx008":
                    raise ValueError(f"wrong RXBIN version in {rel}")
        paths[rel] = digest(p)
    if stage == "G0":
        if not SEED <= paths.keys() <= SEED | {THREADED}:
            raise ValueError(f"wrong G0 inventory, missing {sorted(SEED - paths.keys())}")
        for name in {VM, THREADED} & paths.keys():
            if not os.access(prefix / name, os.X_OK):
                raise ValueError(f"non-executable {name}")
        if THREADED in paths and paths[VM] == paths[THREADED]:
            raise ValueError("G0 must supply distinct VM implementations")
    else:
        units = {p[:-5] for p in paths if p.startswith("modules/") and p.endswith(".rxas")}
        expected = PRODUCTS | {UNICODE} | {u + ext for u in units for ext in (".rxas", ".rxbin")}
        if len(units) < 200 or paths.keys() != expected:
            raise ValueError(f"wrong {stage} product or module inventory")
    return paths


def checked(prefix, stage, inputs, predecessor):
    manifest = prefix / MANIFEST
    if manifest.is_symlink() or not manifest.is_file():
        raise ValueError(f"missing {stage} manifest")
    info = json.loads(manifest.read_text(encoding="utf-8"))
    if info != {**inputs, "generation": stage, "predecessor": predecessor,
                "files": inventory(prefix, stage)}:
        raise ValueError(f"changed {stage} files, source inputs, profile or predecessor")
    return info


class CacheMiss(Exception):
    """An incompatible prior package may be rebuilt before any tool runs."""


def prior_package(prefix, stage, inputs, predecessor):
    try:
        return checked(prefix, stage, inputs, predecessor)
    except (OSError, ValueError) as error:
        raise CacheMiss(str(error)) from error


def check_qa_build(build):
    """The signed research profile deliberately excludes Forge and the editor parser."""
    expected = dict(CMAKE_BUILD_TYPE="Release", CREXX_ENABLE_JIT="OFF",
                    ENABLE_PARSER_MODE="OFF", ENABLE_LLAMA="OFF")
    text = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    actual = dict(re.findall(r"^([A-Z_]+):(?:BOOL|STRING)=(.*)$", text, re.M))
    for key, value in expected.items():
        if actual.get(key) != value:
            raise ValueError(f"generation QA profile requires {key}={value}")


def retain(source, output, stage, inputs, predecessor, count=None):
    files = inventory(source, stage, produced=True)
    if count is not None and count != len(files):
        raise ValueError(f"{stage} file count differs from GEN-01 inventory")
    info = {**inputs, "generation": stage, "predecessor": predecessor, "files": files}
    output.mkdir()
    for name in files:
        target = output / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source / name, target)
    (output / MANIFEST).write_text(json.dumps(info, sort_keys=True) + "\n", encoding="utf-8")
    return checked(output, stage, inputs, predecessor)


def run_driver(build, work, stage, level, prior=None):
    cmd = [build / VM, build / DRIVER / "generation.rxbin",
           build / DRIVER / "generation_sources.rxbin", build / "bin/library.rxbin",
           build / "bin/rxfs.rxplugin", "-a", "--root", ROOT, "--build", build,
           "--work", work, "--opt-level", str(level), "--vm", build / VM]
    if (build / THREADED).is_file():
        cmd.extend(["--vm", build / THREADED])
    elif stage == "G2":
        raise ValueError("G2 qualification requires both rxbvm and rxtvm")
    if stage == "G0":
        cmd.extend(["--probe", "library/time"])
        marker = "LEVEL_B_GENERATION_PROBE|PASS"
    elif prior or stage == "G1":
        cmd.append("--package=" + stage)
        if prior:
            cmd.append(f"--reuse-{prior[0].lower()}={prior[1]}")
        mode = "REUSE" if prior and prior[0] == stage else "PACKAGE"
        marker = f"LEVEL_B_GENERATION_{mode}|{stage}|PASS|files="
    else:
        marker = "LEVEL_B_GENERATION|PASS|files="
    # Stream progress and require the exact selected driver's result. A probe
    # or replay, even with a zero exit status, cannot satisfy the fresh gate.
    result = None
    with subprocess.Popen(cmd, stdout=subprocess.PIPE, text=True, errors="replace") as proc:
        for line in proc.stdout:
            print(line, end="", flush=True)
            if line.startswith(marker):
                result = line.rstrip()
        if proc.wait() or not result:
            raise ValueError(f"failed to establish {marker}")
    if stage == "G0":
        if result != marker:
            raise ValueError("unexpected G0 probe result")
        return None
    count = result[len(marker):].split("|")[0]
    if not re.fullmatch("[1-9][0-9]*", count):
        raise ValueError("invalid generation output count")
    return int(count)


def produce(args):
    stage = args.generation
    if args.fresh and (stage != "G2" or args.reuse or args.g1):
        raise ValueError("--fresh requires G2 without prior generations")
    if (args.g1 and stage != "G2") or (args.reuse and stage == "G2" and not args.g1):
        raise ValueError("supply --g1 for G2 continuation or replay only")
    if args.g1_output and (stage != "G2" or args.g1 or args.reuse):
        raise ValueError("--g1-output requires a full G1/G2 build")
    outputs = [args.output] + ([args.g1_output] if args.g1_output else [])
    if any(p.exists() or p.is_symlink() for p in outputs) or len(set(outputs)) != len(outputs):
        raise ValueError("each output must be a separate new directory")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    if args.g1_output and args.g1_output.parent != args.output.parent:
        raise ValueError("G1 and G2 outputs must have a common parent")
    inputs = dict(schema=1, opt_level=args.opt_level, sources=sources(ROOT),
                  host=[platform.system(), platform.machine(), os.getenv("CREXX_QA_PROFILE", "")])
    with tempfile.TemporaryDirectory(dir=args.output.parent, prefix="gen-") as tmp:
        root = Path(tmp)
        result = root / "result"
        if stage == "G0":
            if args.reuse:
                current = prior_package(args.reuse, stage, inputs, None)
            elif os.getenv("CREXX_QA_PROFILE"):
                check_qa_build(args.build)
            frozen = retain(args.reuse or args.build, result, stage, inputs, None)
            if args.reuse and frozen != current:
                raise ValueError("prior seed changed during replay")
            run_driver(result, root / "work", stage, args.opt_level)
            if checked(result, stage, inputs, None) != frozen:
                raise ValueError("frozen seed changed during probe")
        else:
            seed = checked(args.build, "G0", inputs, None)
            parent = identity(seed)
            prior = None
            if args.g1:
                first = checked(args.g1, "G1", inputs, parent)
                parent = identity(first)
                prior = ("G1", args.g1)
            if args.reuse:
                current = prior_package(args.reuse, stage, inputs, parent)
                if stage == "G2" and current["files"] != first["files"]:
                    raise CacheMiss("cached G1 and G2 outputs differ")
                prior = (stage, args.reuse)
            count = run_driver(args.build, root / "work", stage, args.opt_level, prior)
            if stage == "G2" and not args.g1:
                first = retain(root / "work/G1", root / "first", "G1", inputs, parent, count)
                parent = identity(first)
            produced = args.reuse or root / "work" / stage
            info = retain(produced, result, stage, inputs, parent, count)
            if args.reuse and info != current:
                raise ValueError("prior package changed during replay")
            if args.g1 and checked(args.g1, "G1", inputs, identity(seed)) != first:
                raise ValueError("G1 changed during generation")
            if stage == "G2" and info["files"] != first["files"]:
                raise ValueError("retained G1 and G2 outputs differ")
            if checked(args.build, "G0", inputs, None) != seed:
                raise ValueError("seed changed during generation")
        if inputs["sources"] != sources(ROOT):
            raise ValueError("source inputs changed during generation")
        if args.g1_output:
            (root / "first").rename(args.g1_output)
        result.rename(args.output)
    print(f"GENERATION_READY|{stage}|{'reused' if args.reuse else 'built'}")


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--generation", required=True, choices=("G0", "G1", "G2"))
    cli.add_argument("--build", type=Path, required=True, help="prepared build for G0, frozen G0 otherwise")
    cli.add_argument("--output", type=Path, required=True)
    cli.add_argument("--opt-level", type=int, choices=(0, 1, 2),
                     default=os.getenv("CREXX_QA_GENERATION_OPT_LEVEL", "1"))
    cli.add_argument("--reuse", type=Path, help="recheck a trusted package of the selected generation")
    cli.add_argument("--g1", type=Path, help="validated prior G1 for G2")
    cli.add_argument("--g1-output", type=Path, help="also retain G1 from the full build")
    cli.add_argument("--fresh", action="store_true", help="insist on the complete GEN-01 run")
    args = cli.parse_args()
    try:
        produce(args)
    except CacheMiss as error:
        print(f"generation cache miss: {error}", file=sys.stderr)
        sys.exit(3)
    except (ValueError, OSError) as error:
        sys.exit(f"generation failed: {error}")


if __name__ == "__main__":
    main()
