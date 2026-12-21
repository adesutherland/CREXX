"""Exercise shipped examples and book listings outside the build and source trees."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def tutorial():
    guide = ROOT / "docs/books/crexx_programming_guide/levelb_tutorial.md"
    listings = re.findall(r"^```rexx <!--levelbtut1\.crexx-->\n(.*?)^```$", guide.read_text(encoding="utf-8"), re.M | re.S)
    if len(listings) != 1:
        raise ValueError("expected the first runnable Level B tutorial listing exactly once")
    return listings[0]


def verify(prefix, work, books_only, bootstrap):
    tools = prefix / "bin"
    env = dict(os.environ, CREXX_HOME=str(prefix), PATH=str(tools) + os.pathsep + os.environ["PATH"])

    def run(tool, *args, expected=None, status=0):
        result = subprocess.run([tools / (tool + ".exe" if os.name == "nt" else tool), *args], cwd=work, env=env,
                                capture_output=True, text=True, timeout=120)
        if result.returncode != status or (expected is not None and
                                           (result.stdout != expected or result.stderr)):
            raise RuntimeError(f"{tool} {args} returned {result.returncode}, expected {status} "
                               f"and {expected!r}\n{result.stdout}{result.stderr}")
        return result.stdout + result.stderr

    def program(name, source, expected):
        (work / (name + ".crexx")).write_text(source)
        run("rxc", "--no-exe-import", "-i", tools, "-o", name, name + ".crexx")
        if not (work / (name + ".rxas")).is_file() or (work / (name + ".rxbin")).exists():
            raise RuntimeError(f"rxc must produce only the compiler stage for {name}")
        run("rxas", "-o", name, name)
        run("rxlink", "-o", name + "-linked", name + ".rxbin", tools / "library.rxbin")
        run("rxbvm" if bootstrap else "rxvm", name + "-linked.rxbin", expected=expected)

    book = ROOT / "docs/books/crexx_programming_guide/examples/hello.crexx"
    program("hello", book.read_text(), "hello cRexx world!\n")
    # A build-tree dispatcher can silently find an unshipped sibling.
    # Require the actual C command and exercise Level G after relocation.
    if not run("rxc", "-h").startswith("cREXX Compiler"):
        raise RuntimeError("installed rxc is not the public C compiler")
    program("public_level_g", "options levelg\nsay 6 * 7\n", "42\n")
    if bootstrap:
        return
    # The linked Classic interpreter also contains these library modules.
    # A consumer must remain runnable without loading the interpreter.
    program("library_import", "options levelb\nimport rxfnsb\n"
            "say upper(substr('abcde',2,3))\n", "BCD\n")
    imports = (work / "library_import.rxas").read_text()
    for symbol in ("upper", "substr"):
        if f'"rxfnsb.{symbol}"=".autoload" "library"' not in imports:
            raise RuntimeError(f"wrong packaged provider for rxfnsb.{symbol}")
    (work / "driver_level_g.crexx").write_text("options levelg\nsay 7 * 6\n")
    run("crexx", "driver_level_g.crexx", expected="42\n")
    (work / "levelbtut1.crexx").write_text(tutorial())
    run("crexx", "levelbtut1.crexx", expected="Hello Level B\nlength=4\n")
    (work / "broken.crexx").write_text("options levelb\nsay (\n")
    diagnostic = run("rxc", "-x", "--no-exe-import", "-o", "broken", "broken.crexx", status=2)
    if "#SYNTAX_ERROR" not in diagnostic or (work / "broken.rxas").exists():
        raise RuntimeError(f"expected syntax failure without output, got {diagnostic}")
    if books_only:
        return

    examples = prefix / "examples"
    program("gcd", (examples / "gcd.crexx").read_text(), "21\n8\n")
    directory = examples / "functions/array-formatting"
    run("rxc", "-x", "--no-exe-import", "-i", tools, "-i", directory,
        "-o", "format", directory / "array_formatting_example.crexx")
    run("rxas", "-o", "format", "format")
    expected = ROOT / "examples/functions/array-formatting/array_formatting_example.out"
    run("rxvm", "format.rxbin", directory / "arrayformatdemo.rxbin", tools / "library.rxbin",
        expected=expected.read_text())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    subset = parser.add_mutually_exclusive_group()
    subset.add_argument("--books-only", action="store_true")
    subset.add_argument("--bootstrap", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="crexx-installed-") as temp:
        verify(args.prefix.resolve(), Path(temp), args.books_only, args.bootstrap)
    print("Installed consumer checks passed")
