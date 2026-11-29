#!/usr/bin/env python3
"""Check guarded byte-copy widening on admitted ranges and its alias fallback."""
from pathlib import Path
import re
import subprocess
import sys


def kernel(name, linked=False):
    # The two loops have the same scalar roles and layout. Only mirror links
    # the destination to the borrowed source before its resize.
    link = "    link r14,r10\n" if linked else ""
    return f"""{name}() .locals=19
    swap r10,a1
    icopy r3,a2
    icopy r16,a3
    load r14,"destination"
    load r1,873
    icopy r14,r1
    load r1,9.5
    fcopy r14,r1
    load r4,-44
    load r17,-55
{link}    setattrs r14,7
    bresize r14,r3
    blen r9,r14
    load r6,0
    isub r15,r3,1
{name}_loop:
    igt r12,r6,r15
    brt {name}_end,r12
    iadd r4,r16,3
    iadd r4,r4,r6
    bgetu8 r17,r10,r4
    bsetu8 r14,r6,r17
    bctp {name}_loop,r6
{name}_end:
    igetattr1 r1,1,r10
    isetattr1 r14,1,r6
    isetattr1 r14,2,r12
    isetattr1 r14,3,r4
    isetattr1 r14,4,r17
    isetattr1 r14,5,r10
    fsetattr1 r14,6,r10
    ssetattr1 r14,6,r10
    isetattr1 r14,7,r1
    ret r14
"""


def fixture():
    # All 256 byte values, including the sign bit in every byte position.
    source = bytes((i * 73 + 131) % 256 for i in range(274))
    lines = [".globals=1", "", "main() .locals=16"]

    def emit(*instructions):
        lines.extend("    " + instruction for instruction in instructions)

    def equal(op, args, failure):
        emit(f"{op} r0,{args}", f"brf {failure},r0")

    emit('load r5,"source"', "load r6,-437", "load r7,-4.75",
         'sigcall bounds_response(),"OUT_OF_RANGE"')
    # Explicit caller admission rejects the old short-range request once.
    # No trusted read follows this failing check; loops contain no checks.
    emit("load g0,0", f"load r10,0x{source[:270].hex()}", "load r11,269",
         "load r12,5", "load r8,-55", "bcheckrange r10,r12,r11")
    equal("ieq", "g0,1", "signals_fail")
    equal("ieq", "r8,-55", "live_fail")
    cases = [
        ("copy_sparrow", n, source, False) for n in (0, 9, 256, 257, 258, 269)
    ] + [("copy_sparrow", 265, source[:270], False), ("copy_mirror", 9, source, True)]
    for proc, n, supplied, linked in cases:
        # Sparrow reads an admitted origin5 range, including the last byte.
        # Mirror resizes its aliased source, so origin0 keeps all n reads valid
        # while retaining the same-object scalar-fallback and facet duties.
        origin = 0 if linked else 5
        available = supplied[:n] if linked else supplied
        expected = available[origin:origin + n]
        assert len(expected) == n, "fixture must admit every raw byte read"
        emit("load g0,0", f"load r10,0x{supplied.hex()}", "scopy r10,r5",
             "icopy r10,r6", "fcopy r10,r7", "setattrs r10,1", "isetattr1 r10,1,618",
             f"load r11,{n}", f"load r12,{origin - 3}", f"call3 r13,{proc}(),r10,r11,r12")
        if n:
            equal("bineq", f"r13,0x{expected.hex()}", "bytes_fail")
        else:
            emit("blen r8,r13")
            equal("ieq", "r8,0", "bytes_fail")
        equal("ieq", "g0,0", "signals_fail")
        equal("ieq", f"r13,{-437 if linked else 873}", "facets_fail")
        name = "source" if linked else "destination"
        equal("seq", f'r13,"{name}"', "facets_fail")
        equal("feq", f"r13,{-4.75 if linked else 9.5}", "facets_fail")
        live = (n, 1, origin + n - 1 if n else -44, expected[-1] if n else -55, -437)
        for field, value in enumerate(live, 1):
            emit(f"igetattr1 r8,{field},r13")
            equal("ieq", f"r8,{value}", "live_fail")
        emit("fgetattr1 r8,6,r13")
        equal("feq", "r8,-4.75", "facets_fail")
        emit("sgetattr1 r8,6,r13")
        equal("seq", 'r8,"source"', "facets_fail")
        emit("igetattr1 r8,7,r13")
        equal("ieq", "r8,618", "facets_fail")

    emit('say "BYTECOPY_FACETS|PASS"', "ret 0")
    for failure in ("bytes", "signals", "facets", "live"):
        lines.append(f"{failure}_fail:")
        emit(f'say "BYTECOPY_FACETS|FAIL|{failure}"', "ret 1")
    lines.extend(("", "bounds_response() .locals=0", "    iadd g0,g0,1",
                  "    ret", "", kernel("copy_sparrow"), kernel("copy_mirror", linked=True)))
    return "\n".join(lines)


def run(*args):
    result = subprocess.run(args, capture_output=True, text=True, timeout=20)
    if result.returncode or result.stderr:
        raise RuntimeError(f"{args}: exit {result.returncode}\n{result.stdout}{result.stderr}")
    return result.stdout


def procedure(disassembly, name):
    match = re.search(rf"^{name}\(\)[ \t]+\.locals=(\d+)[^\n]*\n(.*?)(?=^\w+\(\)|\Z)",
                      disassembly, re.M | re.S)
    if match is None:
        raise RuntimeError(f"Missing procedure {name}")
    return int(match[1]), match[2]


def check_body(body, proc, widened):
    operations = set(re.findall(r"^[ \t]*(?:\w+:[ \t]*)?(\w+)[ \t]+", body, re.M))
    required = {"bgetu8", "bsetu8"}
    wide = {"bgeti64", "bseti64"}
    if not required <= operations or operations & wide != (wide if widened else set()):
        raise RuntimeError(f"Unexpected scalar or wide operations in {proc}\n{body}")


def main():
    rxas, rxdas, rxbvm, directory = sys.argv[1:]
    work = Path(directory)
    work.mkdir(parents=True, exist_ok=True)
    ordinary = fixture()
    # Physical RXAS permits this dormant branch into a different frame. The
    # wider loop must not be installed in a function with that incoming edge.
    foreign = ordinary + "\nforeign_entry() .locals=3\n    br copy_sparrow_loop\n"
    original_locals = None
    for level, cross_frame in ((0, False), (1, False), (2, False), (2, True)):
        stem = work / (f"level-{level}-foreign" if cross_frame else f"level-{level}")
        source = stem.with_suffix(".rxas")
        image = stem.with_suffix(".rxbin")
        listing = work / (stem.name + "-disassembly.rxas")
        source.write_text(foreign if cross_frame else ordinary, encoding="utf-8")
        run(rxas, "--opt-level", str(level), "--opt-work", "100000000",
            "--opt-bytes", "100000000", "-o", image, source)
        run(rxdas, "-o", listing, image)
        disassembly = listing.read_text(encoding="utf-8")
        sparrow_locals, sparrow = procedure(disassembly, "copy_sparrow")
        if level == 0:
            original_locals = sparrow_locals
        elif sparrow_locals != original_locals:
            raise RuntimeError(f"Changed {stem.name} copy_sparrow frame size")
        _, mirror = procedure(disassembly, "copy_mirror")
        check_body(sparrow, "copy_sparrow", widened=level == 2 and not cross_frame)
        check_body(mirror, "copy_mirror", widened=False)
        if cross_frame:
            back_edge = re.search(r"^[ \t]*bctp[ \t]+(\w+),", sparrow, re.M)
            _, other = procedure(disassembly, "foreign_entry")
            entry = re.search(r"^[ \t]*br[ \t]+(\w+)\b", other, re.M)
            if not back_edge or not entry or back_edge[1] != entry[1]:
                raise RuntimeError("The foreign branch must still target the scalar loop header")
        output = run(rxbvm, "--no-autoload", image)
        if output != "BYTECOPY_FACETS|PASS\n":
            raise RuntimeError(f"Unexpected fixture output for {stem.name}\n{output}")
    print("RXAS_BYTECOPY|PASS")


if __name__ == "__main__":
    main()
