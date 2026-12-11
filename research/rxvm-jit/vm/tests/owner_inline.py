"""Check three frameless call edges, their machine code, and canonical signal exits."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from async_signal import with_signal
from hot_signals import execute, require, same_execution
from owner_frames import OWNER, SUPPORT, CHAIN_CALLS, EXPECTED, LEAF_POLL, row
from recursive_group import callsites


def inspect(profile, interrupts):
    site = row(profile)
    require(site["procedure"] == OWNER and site["compiled"] == "1" and
            int(site["interrupts"]) == interrupts and site["signals"] == "2", site)
    # All three selected machine edges are branches within the outer body.
    # The ordinary sibling is still a physical call, including its signal exit.
    boxed = {caller[2]: (calls, returns) for caller, _, calls, returns in callsites(site)}
    require(all(boxed[pc] == (0, 0) for pc in CHAIN_CALLS) and boxed[131][0] > 0, boxed)
    counts = {}
    for entry in site["recursive_owner_inline_counts"].split("|"):
        address, values = entry.split("=")
        counts[int(address.split(":")[-1])] = tuple(map(int, values.split(":")))
    require(set(counts) == CHAIN_CALLS, counts)
    completed = 3 - interrupts
    require(counts[111] == (5, completed, 2 + interrupts, completed) and
            counts[119] == (5, completed, 2 + interrupts, 0) and
            counts[135] == (4, completed, 1 + interrupts, 0), counts)


def targets(image, llvm, start_pc):
    # Mach-O may print a section alias instead of its first procedure name.
    # Use the symbol address, then inspect relocations as well as instructions.
    names = subprocess.check_output([llvm / "llvm-nm", "-n", image], text=True)
    symbols = [(int(m[1], 16), m[2]) for line in names.splitlines()
               if (m := re.match(r"^([0-9a-fA-F]+)\s+[tT]\s+_?(rxvm_\S+)$", line))]
    start = next(a for a, name in symbols if name == f"rxvm_procedure_{start_pc}")
    end = min(a for a, _ in symbols if a > start)
    dump = subprocess.check_output([llvm / "llvm-objdump", "-dr", "--no-show-raw-insn",
                                    f"--start-address={start}", f"--stop-address={end}", image], text=True)
    # A label or an internal conditional branch into this function is not a call.
    return {int(m[1]) for line in dump.splitlines()
            if re.search(r"\b(bl|callq?|jmpq?)\b|RELOC_BRANCH|CALL26|JUMP26|PLT32", line)
            and (m := re.search(r"rxvm_procedure_(\d+)", line))}


def private_argument(assembler, stock, vm, root, env):
    image = root / "alias.rxbin"
    assembly = execute([assembler, "-n", "-o", image, Path(__file__).with_name("owner_inline_alias.rxas")], env)
    require(assembly.returncode == 0 and not assembly.stderr, assembly)
    reference = execute([stock, image], env)
    require(reference.returncode == 0 and "PASS: sibling reference followed" in reference.stdout
            and not reference.stderr, reference)
    native = dict(env, CREXX_RXVM_JIT_RECURSIVE_PROCEDURE="owner",
                  CREXX_RXVM_JIT_RECURSIVE_SUPPORT="stamp,valid,identity,sibling",
                  CREXX_RXVM_JIT_RECURSIVE_OWNER_FRAME_CHAIN="owner,stamp,valid,identity")
    same_execution(reference, execute([vm, image], native))
    site = row(Path(native["CREXX_RXVM_JIT_PROFILE"]))
    require(site["compiled"] == "1" and site["signals"] == "1" and
            len(site["recursive_owner_inline_counts"].split("|")) == 3, site)
    for part in site["recursive_owner_inline_counts"].split("|"):
        started, returned, materialized, _ = map(int, part.split("=")[1].split(":"))
        require(returned > 0 and materialized == 1 and started == returned + materialized, part)


def main():
    mode, assembler, stock, vm, *tool_dir = sys.argv[1:]
    env = {k: v for k, v in os.environ.items() if not k.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory(prefix="rxvm owner inline ") as path:
        root = Path(path)
        image = root / "owner.rxbin"
        assembled = execute([assembler, "-n", "-o", image, Path(__file__).with_name("owner_frames.rxas")], env)
        require(assembled.returncode == 0 and not assembled.stderr, assembled)
        profile = root / "sites.csv"
        boxed = dict(env, CREXX_RXVM_JIT="recursive", CREXX_RXVM_JIT_HOT_THRESHOLD="2",
                     CREXX_RXVM_JIT_RECURSIVE_DIRECT_ROOT="1", CREXX_RXVM_JIT_RECURSIVE_ENTRIES="cycle",
                     CREXX_RXVM_JIT_RECURSIVE_PROCEDURE=OWNER, CREXX_RXVM_JIT_RECURSIVE_SUPPORT=SUPPORT,
                     CREXX_RXVM_JIT_RECURSIVE_OWNER_CHECKS="1", CREXX_RXVM_JIT_PROFILE=str(profile))
        inline = dict(boxed, CREXX_RXVM_JIT_RECURSIVE_OWNER_INLINE="1")
        if mode == "async":
            expected = (0, f"OS origin={LEAF_POLL}\n{EXPECTED}", "")
            require(with_signal(vm, image, env, native=False, pc=LEAF_POLL, visits=2) == expected, "stock OS signal")
            require(with_signal(vm, image, inline, native=True, pc=LEAF_POLL) == expected, "inline OS signal")
            inspect(profile, 1)
            return
        reference = execute([stock, image], env)
        require((reference.returncode, reference.stdout, reference.stderr) == (0, EXPECTED, ""), reference)
        old_object, new_object = root / "boxed.o", root / "inline.o"
        same_execution(reference, execute([vm, image], dict(boxed, CREXX_RXVM_JIT_GENERAL_OBJECT=str(old_object))))
        same_execution(reference, execute([vm, image], dict(inline, CREXX_RXVM_JIT_GENERAL_OBJECT=str(new_object))))
        inspect(profile, 0)
        if tool_dir:
            llvm = Path(tool_dir[0])
            for caller, child in [(108, 119), (119, 125), (125, 149)]:
                require(child in targets(old_object, llvm, caller), (caller, child, "boxed call missing"))
            actual = targets(new_object, llvm, 108)
            require(173 in actual and actual.isdisjoint({119, 125, 149}), actual)
        private_argument(assembler, stock, vm, root, inline)


if __name__ == "__main__":
    main()
