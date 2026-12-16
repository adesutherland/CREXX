"""Measure actual Ninja commands and execute the linked program after each edit."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
PRODUCT = ("compile arith", "assemble arith", "assemble api", "stage imports",
           "compile caller", "assemble caller", "link program")


def run(args, cwd, success=True):
    env = dict(os.environ, NINJA_STATUS="[edge %f/%t] ")
    result = subprocess.run(args, cwd=cwd, capture_output=True, text=True, env=env)
    output = result.stdout + result.stderr
    if (result.returncode == 0) != success:
        raise AssertionError(f"{args} exited {result.returncode}\n{output}")
    return output


def edit(path, old, new):
    text = path.read_text(encoding="utf-8")
    assert text.count(old) == 1, (path, old)
    path.write_text(text.replace(old, new), encoding="utf-8")


def check_preprocessor_edges(args):
    # RXPP sits one step before the bytecode rules. A direct dependency on
    # its executable regenerated the Text Inspector sources on every relink.
    build = args.runtime.parent
    if not (build / "build.ninja").is_file():
        return
    outputs = run([args.ninja, "-t", "query", "bin/rxpp"], build).partition("  outputs:")[2]
    sources = [line.strip() for line in outputs.splitlines()
               if line.endswith(".crexx") and not Path(line.strip()).is_absolute()]
    if sources:
        rules = run([args.ninja, "-t", "query", *sources], build)
        # Ninja prefixes order-only inputs with || and implicit inputs with |.
        for line in rules.splitlines():
            if line.endswith(":") and not line.startswith(" "):
                source = line[:-1]
            if line.strip() in ("bin/rxpp", "| bin/rxpp"):
                raise AssertionError(f"{source} depends on the RXPP executable timestamp")


def exercise(args, root):
    source = root / "source"
    shutil.copytree(HERE, source)
    build = root / "build"
    sha, flags = "before", 1

    def configure(directory):
        run([args.cmake, "-G", "Ninja", "-S", source, "-B", directory,
             "-DCMAKE_BUILD_TYPE=Debug", f"-DCMAKE_MAKE_PROGRAM={args.ninja}",
             f"-DFIXTURE_SHA={sha}", f"-DFIXTURE_FLAG={flags}", f"-DREAL_RXC={args.rxc}",
             f"-DRXAS={args.rxas}", f"-DRXLINK={args.rxlink}", f"-DPROJECTOR={args.projector}",
             f"-DRUNTIME={args.runtime or ''}", f"-DHELPERS={HERE.parents[1]}", f"-DBASELINE={'ON' if args.baseline else 'OFF'}"], root)

    def measure(label, needed=(), excluded=(), success=True):
        output = run([args.ninja, "-j2", "product"], build, success)
        edges = re.findall(r"^\[edge \d+/\d+\] (.*)$", output, re.MULTILINE)
        products = [edge for edge in edges if edge in PRODUCT]
        if not set(needed) <= set(products) or set(excluded) & set(products):
            raise AssertionError(f"{label}: expected {needed}, excluded {excluded}\n{output}")
        print(f"{label:24s} {len(edges):2d} commands; {', '.join(products) or 'no product commands'}")
        return edges

    def execute(n, directory=build):
        actual = run([args.rxbvm, "program.rxbin"], directory).strip()
        assert actual == str(n), (n, actual)

    def check_expansion(n):
        # Omit the provider entirely. Only a recompiled, expanded caller can
        # still link and produce the independently expected arithmetic result.
        run([args.rxlink, "-o", "expanded", "caller.rxbin", "api.rxbin"], build)
        assert run([args.rxbvm, "expanded.rxbin"], build).strip() == str(n)

    def fixture_version():
        executable = build / ("rxc.exe" if os.name == "nt" else "rxc")
        return run([executable, "--fixture-version"], build).strip()

    dependent = ("compile caller", "assemble caller", "link program")
    configure(build)
    measure("initial", PRODUCT)
    execute(14)
    assert not measure("no-op")
    sha = "after"
    configure(build)
    measure("SHA only", PRODUCT[:2] + ("compile caller", "assemble caller") if args.baseline else (),
            () if args.baseline else PRODUCT)
    assert fixture_version() == "after/1/1"
    execute(14)
    api = source / "api.rxas"
    edit(api, "ret 7", "ret 8")
    measure("private body", ("assemble api", "stage imports", "link program") +
            (dependent[:2] if args.baseline else ()), () if args.baseline else dependent[:2])
    execute(16)
    check_expansion(16)

    edit(source / "arith.crexx", "x * 2", "x * 3")
    measure("public inline body", ("compile arith", "assemble arith", "stage imports") + dependent)
    execute(24)
    check_expansion(24)
    edit(api, "input=.int", "argument=.int")
    measure("exported signature", ("assemble api", "stage imports") + dependent)
    execute(24)

    edit(source / "compiler.c", "fixture_sha, FIXTURE_FLAG, 1", "fixture_sha, FIXTURE_FLAG, 2")
    measure("compiler implementation", ("compile arith", "compile caller"))
    assert fixture_version() == "after/1/2"
    execute(24)
    flags = 2
    configure(build)
    measure("compiler flag", ("compile arith", "compile caller"))
    assert fixture_version() == "after/2/2"
    execute(24)

    (build / "imports" / "api.rxbin").unlink()
    measure("deleted import", ("stage imports", "compile caller"))
    execute(24)
    # Failure must retain the previous accepted full and projected images.
    artifacts = ("api.rxbin", "imports/api.rxbin", "program.rxbin")
    previous = [(build / artifact).read_bytes() for artifact in artifacts]
    edit(api, "ret 8", "invalid_op_for_fixture")
    measure("failed producer", ("assemble api",), dependent, success=False)
    assert [(build / artifact).read_bytes() for artifact in artifacts] == previous
    edit(api, "invalid_op_for_fixture", "ret 8")
    measure("recovery", ("assemble api",))
    execute(24)
    assert not measure("recovered no-op")

    if args.runtime:
        check_preprocessor_edges(args)
        run([args.ninja, "exit-imports"], build)
        imports = build / "exit-imports"
        for name in ("rxcexits.rxbin", "library.rxbin"):
            assert (imports / name).read_bytes() == (args.runtime / name).read_bytes()
        out = run([args.rxc, "--no-exe-import", "-i", imports, "-o", "address",
                   source / "address.crexx"], build)
        assert "warning" not in out.lower(), out
        run([args.rxas, "address"], build)
        assert run([args.rxbvm, "address", imports / "library.rxbin"], build).strip() == "0"

    if args.version_file:
        version = args.version_file.read_text().strip()
        for cli in (args.rxc, args.rxas, args.rxbvm):
            assert version in run([cli, "--version"], build), cli
        run([args.rxas, "-o", "version", source / "version.rxas"], build)
        assert version in run([args.rxbvm, "version.rxbin"], build)

    clean = root / "clean"
    configure(clean)
    run([args.ninja, "-j2", "product"], clean)
    execute(24, clean)
    for artifact in (*artifacts, "arith.rxbin", "caller.rxas", "caller.rxbin", "imports/arith.rxbin"):
        assert (clean / artifact).read_bytes() == (build / artifact).read_bytes(), artifact


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for tool in ("cmake", "ninja", "rxc", "rxas", "rxlink", "rxbvm", "projector"):
        parser.add_argument("--" + tool, required=True)
    parser.add_argument("--runtime", type=Path)
    parser.add_argument("--version-file", type=Path)
    parser.add_argument("--baseline", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(dir=Path.cwd(), prefix="minimal-build-") as directory:
        exercise(args, Path(directory))


if __name__ == "__main__":
    main()
