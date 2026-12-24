#!/usr/bin/env python3
"""Read built, optimised SDK RXAS and check analyse's lattice storage shape.

Resolve storage from the size queries, product and row transfers. Cross-check
local types and names when emitted. Source/debug records and unrelated object
copies are deliberately outside the instruction checks.
"""
from pathlib import Path
import re
import sys


class ShapeError(ValueError):
    pass


def require(condition, message):
    if not condition:
        raise ShapeError(message)


def storage(instructions):
    """Follow the scalar call and copy windows shared by both B producers."""
    def result(i):
        register = instructions[i][1][0]
        if i + 1 < len(instructions):
            op, args = instructions[i + 1]
            if op == "icopy" and args[1:] == (register,):
                register = args[0]
        return register

    def operand(i, register):
        # The promoted compiler may snapshot a scalar just before use.
        for j in range(i - 1, -1, -1):
            op, args = instructions[j]
            if op not in ("icopy", "load", "setflags"):
                break
            if op != "setflags" and len(args) == 2 and args[0] == register:
                register = args[1]
        return register

    blocks = slots = cells = None
    checked = False
    for i, (op, args) in enumerate(instructions):
        if op == "call1" and len(args) == 3 and args[1].lstrip("§") == "llir.module.blocks()":
            blocks = result(i)
        elif (op == "call2" and len(args) == 4 and args[1].lstrip("§") == "llir.arena.count()"
              and operand(i, args[3]) == "5"):
            slots = result(i)
        elif op == "idiv" and len(args) == 3 and operand(i, args[2]) == slots:
            checked = True
        elif (op == "imult" and len(args) == 3
              and {operand(i, arg) for arg in args[1:]} == {blocks, slots}):
            require(checked, "missing division check before lattice-size multiplication")
            cells = result(i)
            break
    require(cells is not None, "cells must be formed from blocks * slots")
    lattices = {args[0] for op, args in instructions if op == "bresize" and args[1:] == (cells,)}
    require(len(lattices) == 2, "expected two cells-sized lattices")
    transfer = next((args for op, args in instructions
                     if op == "bcopy" and len(args) == 3 and args[1] in lattices), None)
    require(transfer, "missing lattice row transfer")
    temp, before, _ = transfer
    after, = lattices - {before}
    return dict(blocks=blocks, slots=slots, cells=cells, before=before, after=after, temp=temp)


def check(text):
    lines = text.splitlines()
    starts = [i for i, line in enumerate(lines)
              if re.search(r"\s\.expose=llirservices\.analyse\s*$", line)]
    require(len(starts) == 1, "expected one exposed llirservices.analyse routine")
    start = starts[0]
    end = next((i for i in range(start + 1, len(lines))
                if re.match(r"^\S+\(.*\s\.expose=", lines[i])), len(lines))
    routine = lines[start + 1:end]
    registers = {}
    for line in routine:
        match = re.match(
            r'\s*\.meta "llirservices\.analyse\.(\w+)"="b" '
            r'"(\.[^"]+)" ([ra]\d+)\s*$', line)
        if match:
            name, kind, register = match.groups()
            registers[name] = (kind, register)
    instructions = []
    for line in routine:
        match = re.match(r"\s*([a-z][a-z0-9]*)\s+(.+)$", line)
        if match:
            instructions.append((match[1], tuple(x.strip() for x in match[2].split(","))))

    reg = storage(instructions)
    require(len(set(reg.values())) == len(reg), "storage/size locals share registers")
    if registers:
        for name, register in reg.items():
            kind = ".binary" if name in ("before", "after", "temp") else ".int"
            require(registers.get(name) == (kind, register), f"wrong typed local metadata for {name}")
    for name in ("before", "after"):
        sizes = [args[1:] for op, args in instructions
                 if op == "bresize" and args[0] == reg[name]]
        require(sizes == [(reg["cells"],)],
                f"{name} needs one cells-sized direct resize")
    scratch = [args[1:] for op, args in instructions
               if op == "bresize" and args[0] == reg["temp"]]
    require(scratch and all(size == (reg["slots"],) for size in scratch),
            "scratch resizes must remain one slots-sized row")
    for name in ("after", "temp"):
        require(any(op == "bgetu8" and len(args) == 3 and args[1] == reg[name]
                    for op, args in instructions), f"missing direct byte read of {name}")
    for name in ("before", "after", "temp"):
        require(any(op == "bsetu8" and len(args) == 3 and args[0] == reg[name]
                    for op, args in instructions), f"missing direct byte write of {name}")

    lattices = {reg["before"], reg["after"]}
    initialising = lattices.copy()
    rows = []
    for i, (op, args) in enumerate(instructions):
        # bincopy's ordinary source argument clones the full source binary
        # before bmove copies its requested span. A small length is insufficient.
        require(not any(arg.lstrip("§") == "rxfnsb.bincopy()" for arg in args),
                "bincopy hides a whole-lattice source-argument copy")
        if op == "bresize":
            initialising.discard(args[0])
        if op in {"copy", "bcopy"} and len(args) == 2:
            # rxc-b initialises a .binary with a fresh empty literal before
            # the first resize. This cannot read an allocated lattice.
            if (op == "bcopy" and args[0] in initialising and args[1] not in lattices
                    and i > 0 and instructions[i - 1] == ("load", (args[1], "0x"))):
                initialising.discard(args[0])
                continue
            require(not lattices.intersection(args),
                    "whole-value copy involving an analysis lattice")
        if op == "bcopy" and len(args) == 3 and lattices.intersection(args[:2]):
            require(args[:2] == (reg["temp"], reg["before"]),
                    "lattice span copies must target the slots-sized scratch row")
            rows.append(args)
    require(1 <= len(rows) <= 2, "expected only transfer/publication row-copy sites")


def storage_controls():
    # Handwritten instruction witness for the bounded row transfer. Exercise
    # the checker independently of the SDK's register numbers and debug names.
    witness = """analyse() .locals=14 .expose=llirservices.analyse
.meta "llirservices.analyse"="b" ".llirservices..analysis" analyse() "owner=reference .llir..module"
call1 r0,§llir.module.blocks(),r11
load r1,5
call2 r2,§llir.arena.count(),r12,r1
idiv r3,r13,r2
icopy r4,r0
imult r5,r4,r2
icopy r6,r5
load r7,0x
bcopy r8,r7
bresize r8,r6
bresize r9,r6
bresize r10,r2
bgetu8 r1,r9,r3
bsetu8 r8,r3,r1
bcopy r10,r8,r3
bgetu8 r1,r10,r3
bsetu8 r10,r3,r1
bsetu8 r9,r3,r1
"""
    check(witness)
    for old, new in (("load r1,5", "load r1,4"), ("idiv r3,r13,r2", "idiv r3,r13,r0"),
                     ("imult r5,r4,r2", "imult r5,r2,r2"), ("load r7,0x", "load r7,0x01"),
                     ("bresize r10,r2", "bresize r10,r6"), ("bcopy r10,r8,r3", "bcopy r10,r8"),
                     ("bgetu8 r1,r9,r3", "bgetu8 r1,r8,r3"),
                     ("", "copy r13,r8"), ("", "call4 r1,§rxfnsb.bincopy(),r10,r8,r3,r2")):
        try:
            check(witness.replace(old, new) if old else witness + new)
        except ShapeError:
            continue
        raise ShapeError(f"accepted invalid lattice operation {new}")


def main():
    if len(sys.argv) != 2:
        raise ShapeError("usage: check-ir-flow-rxas.py BUILT_LLIRSERVICES_RXAS")
    storage_controls()
    check(Path(sys.argv[1]).read_text(encoding="utf-8"))
    print("IR_FLOW_RXAS|PASS")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ShapeError) as error:
        print(f"IR_FLOW_RXAS|FAIL: {error}", file=sys.stderr)
        sys.exit(1)
