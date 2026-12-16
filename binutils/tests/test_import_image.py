"""Exercise compiler-only RXBINs through the assembler, linker and compiler."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

project, rxas, rxlink, rxdas, rxc = sys.argv[1:]

# Folded locals, register slots, source events and absolute procedure addresses
# all change in the private variant. The two exported payload kinds instead
# need to survive byte-for-byte even with embedded zero/non-UTF-8 bytes.
PROVIDER = """
.meta "demo.box"="b" ".unknown" .class
.meta "demo.box.value"="b" ".int" .attr 1
.meta "demo.shape"="b" ".unknown" .interface
.meta "demo.box"="demo.shape" .implements
.meta "demo.shape"="method final" "read" ".int" "" .member
.globals=2
g1 .expose=demo.total
boot() .locals=0
    .meta "demo.boot"="b" ".void" boot() ""
    .meta "demo.boot"=".initializer" ".void" boot() ""
    ret
PRIVATE() .locals=LOCALS
    .meta "demo.PRIVATE"="b" ".void" PRIVATE() ""
    .meta "demo.PRIVATE.x"="b" ".int" r0
    .meta "demo.PRIVATE.folded"="b" ".string" "PRIVATE"
    .meta "demo.total"="b" ".int" g1
    .meta "demo.total"="b" ".int" "42"
    .srcstep 1 1 17 "location" 1 1 2 "PRIVATE source"
    .traceevent "V" 6 "R" "I" "r" 0 1 1 0 "PRIVATE" ""
    say "PRIVATE implementation"
    EXTRA
    ret
read() .locals=0
    .meta "demo.box.read"="b" ".int" read() ""
    ret 3
answer() .locals=0 .expose=demo.answer
    .meta "demo.answer"="b" ".int" answer() ""
    .task "demo.answer" procedure
    .meta "demo.answer"=".inline" "I4;a;b"
    .meta "demo.answer"=".inline" "I5;body"
    .meta "demo.answer"=".inline" "I6;body"
    .meta "demo.answer"=".inline" "I7;dependency"
    .meta "demo.answer"=".inline" 0x5258493100FF0180
    ret 7
ordinary() .locals=0 .expose=demo.ordinary
    .meta "demo.ordinary"="b" ".int" ordinary() ""
    ret 6
native() .expose=ext.native
    .meta "ext.native"="b" ".int" native() "value=.int"
    .meta "ext.native"=".provider.optional" "native-kit"
    .meta "ext.native"=".autoload" "native-image"
"""


def run(*args, cwd, success=True):
    result = subprocess.run(args, cwd=cwd, capture_output=True, text=True)
    if (result.returncode == 0) != success:
        raise AssertionError(f"{args}: {result.returncode}\n{result.stdout}\n{result.stderr}")
    return result


def require(content, *fragments):
    for fragment in fragments:
        assert fragment in content, fragment


def test(root):
    full, staged, consumer = (root / sub for sub in ("full", "staged", "consumer"))
    for directory in (full, staged, consumer):
        directory.mkdir()
    api = full / "api.rxas"
    image = staged / "api.rxbin"
    original = full / image.name
    def assemble(text):
        api.write_text(text, encoding="utf-8")
        run(rxas, api.name, cwd=full)
    def stage():
        run(project, original, image, cwd=full)
        return image.read_bytes()

    source = PROVIDER.replace("PRIVATE", "hidden").replace("LOCALS", "1").replace("EXTRA", "")
    assemble(source)
    first = stage()
    full_bytes = original.read_bytes()
    assert len(first) < len(full_bytes)
    run(rxdas, "-p", "-g", "-o", "dump.rxas", image, cwd=consumer)
    dump = (consumer / "dump.rxas").read_text(encoding="utf-8")
    require(dump.lower(), 'demo.answer', '.int', 'demo.box.read', 'demo.box.value',
            '.attr 1', '.implements', '"method final"', 'g0', '"42"',
            'meta-provider', 'flags=0', '"native-kit"', 'meta-autoload',
            '"native-image"', 'meta-initializer', '"demo.boot"', 'meta-task-target',
            'i4;a;b', 'i5;body', 'i6;body', 'i7;dependency', '5258493100ff0180')
    assert "hidden" not in dump and "location" not in dump
    os.utime(image, (1000000000, 1000000000))
    prior_time = image.stat().st_mtime_ns
    assemble(PROVIDER.replace("PRIVATE", "different").replace("LOCALS", "4")
             .replace("answer()", "different_assembly_label()")
             .replace("EXTRA", 'say "another private instruction"\n    .meta "demo.total"="b" ".int" g1'))
    assert original.read_bytes() != full_bytes
    assert stage() == first and image.stat().st_mtime_ns == prior_time
    for before, after in [('".int" answer()', '".float" answer()'),
                          ('"native-kit"', '"other-provider"'),
                          ('"I4;a;b"', '"I4;a;c"'),
                          ('"I5;body"', '"I5;edit"'),
                          ('"I6;body"', '"I6;edit"'),
                          ('"I7;dependency"', '"I7;different"'),
                          ('5258493100FF0180', '5258493100FF0181'),
                          ('"42"', '"43"')]:
        assemble(source.replace(before, after))
        assert stage() != first, before

    # Independent modules in an archive, and one jointly linked/shared pool.
    assemble(source)
    (full / "other.rxas").write_text(
        '.globals=0\nsecond() .locals=0 .expose=other.second\n'
        ' .meta "other.second"="b" ".int" second() ""\n ret 1\n', encoding="utf-8")
    run(rxas, "other.rxas", cwd=full)
    archive = full / "archive.rxbin"
    archive.write_bytes(original.read_bytes() + (full / "other.rxbin").read_bytes())
    run(rxlink, "-i", "-r", "api", "-r", "other", "-o", "linked.rxbin",
        "api.rxbin", "other.rxbin", cwd=full)
    bundle = root / "bundle"
    bundle.mkdir()
    (consumer / "both.crexx").write_text(
        "options levelb\nimport demo\nimport other\nmain: procedure = .int\n"
        "  return ordinary() + second()\n", encoding="utf-8")
    def compile_bundle(binary):
        (bundle / "package.rxbin").write_bytes(binary.read_bytes())
        run(rxc, "-n", "-x", "--no-exe-import", "-i", bundle, "both.crexx", cwd=consumer)
        return (consumer / "both.rxas").read_text(encoding="utf-8")

    for artifact in ("archive.rxbin", "linked.rxbin"):
        run(project, full / artifact, staged / artifact, cwd=full)
        run(rxdas, "-g", "-o", "dump.rxas", staged / artifact, cwd=consumer)
        text = (consumer / "dump.rxas").read_text(encoding="utf-8")
        require(text, "MODULE - api.rxas", "MODULE - other.rxas", "other.second", "demo.answer")
        ordinary = compile_bundle(full / artifact)
        require(ordinary, ".expose=demo.ordinary", ".expose=other.second")
        assert compile_bundle(staged / artifact) == ordinary
        run(project, staged / artifact, staged / "again.rxbin", cwd=full)
        assert (staged / "again.rxbin").read_bytes() == (staged / artifact).read_bytes()
    old = image.read_bytes()
    archive.write_bytes(original.read_bytes() + b"truncated")
    run(project, archive, image, cwd=full, success=False)
    assert image.read_bytes() == old

    # Compile a real cross-module inlining consumer against each image. Both
    # compiler runs see the same input paths and logical module identity.
    math = root / "math"
    math.mkdir()
    (math / "algebra.crexx").write_text(
        "options levelb\nnamespace algebra expose square\nsquare: procedure = .int\n"
        "  arg x = .int\n  return x * x\n", encoding="utf-8")
    run(rxc, "-x", "--no-exe-import", "algebra.crexx", cwd=math)
    run(rxas, "algebra.rxas", cwd=math)
    imports = root / "imports"
    imports.mkdir()
    contract = imports / "algebra.rxbin"
    contract.write_bytes((math / "algebra.rxbin").read_bytes())
    (consumer / "caller.crexx").write_text(
        "options levelb\nnamespace caller expose compute\nimport algebra\ncompute: procedure = .int\n"
        "  arg x = .int\n  return square(x)\n", encoding="utf-8")
    def compile_caller():
        run(rxc, "-x", "--no-exe-import", "-i", imports, "caller.crexx", cwd=consumer)
        return (consumer / "caller.rxas").read_text(encoding="utf-8")
    expected = compile_caller()
    require(expected.lower(), "mult")
    run(project, math / contract.name, contract, cwd=math)
    assert compile_caller() == expected


with tempfile.TemporaryDirectory(dir=Path.cwd()) as directory:
    test(Path(directory))
