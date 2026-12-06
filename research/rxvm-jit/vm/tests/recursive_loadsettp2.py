"""Check the boxed recursive helper against the original fused instruction."""

import csv
import os
from pathlib import Path
import sys
import tempfile

from hot_signals import execute, require, same_execution


EXPECTED = "PASS: fused load and flag writes preserved components and aliases\n"
SETUP_PC = 187
NEXT_PC = SETUP_PC + 5


def compiled_setup(profile):
    with profile.open(newline="") as stream:
        sites = [row for row in csv.DictReader(stream) if row["compiled"] == "1"]
    require(len(sites) == 1 and sites[0]["procedure"] == "setup"
            and sites[0]["procedure_pc"] == str(SETUP_PC)
            and int(sites[0]["entries"]) > 0, sites)
    return sites[0]


def check_sync(stock, jit, image, env, options, enabled, profile):
    reference = execute([stock, image], env)
    require((reference.returncode, reference.stdout, reference.stderr) == (0, EXPECTED, ""),
            reference)
    same_execution(reference, execute([jit, image], options))
    disabled = compiled_setup(profile)
    require(f"unsupported@{SETUP_PC}=" in disabled["general_exits_by_pc"], disabled)

    same_execution(reference, execute([jit, image], enabled))
    lowered = compiled_setup(profile)
    require(int(lowered["general_helper_nodes"]) == int(disabled["general_helper_nodes"]) + 2
            and not lowered["general_exits_by_pc"]
            and int(lowered["normal_exits"]) > 0, lowered)


def check_async(jit, image, env, enabled, profile):
    from async_signal import with_signal

    for pc, expected_load, expected_flags in ((SETUP_PC, -7, 512), (NEXT_PC, 17, 256)):
        expected = (0, f"External load={expected_load} flags={expected_flags} origin={pc}\n"
                       f"{EXPECTED}", "")
        reference = with_signal(jit, image, env, native=False, pc=pc, visits=2,
                                pending_only=True)
        require(reference == expected, reference)
        native = with_signal(jit, image, enabled, native=True, pc=pc, pending_only=True)
        require(native == expected, native)
        row = compiled_setup(profile)
        require(row["interrupts"] == "1" and row["general_helper_nodes"] == "2"
                and f"poll@{pc}=1" in row["general_exits_by_pc"].split("|"), row)


def main():
    mode, assembler, stock, jit = sys.argv[1:]
    env = {key: value for key, value in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory(prefix="rxvm recursive loadsettp2 ") as directory:
        image = Path(directory) / "loadsettp2.rxbin"
        source = Path(__file__).with_suffix(".rxas")
        assembled = execute([assembler, "-n", "-o", image, source], env)
        require(assembled.returncode == 0, assembled)
        profile = image.with_suffix(".csv")
        options = dict(env, CREXX_RXVM_JIT="recursive", CREXX_RXVM_JIT_HOT_THRESHOLD="2",
                       CREXX_RXVM_JIT_RECURSIVE_PROCEDURE="setup",
                       CREXX_RXVM_JIT_RECURSIVE_DIRECT_ROOT="1",
                       CREXX_RXVM_JIT_PROFILE=str(profile))
        enabled = dict(options, CREXX_RXVM_JIT_RECURSIVE_LOADSETTP2="1")
        if mode == "async":
            check_async(jit, image, env, enabled, profile)
        else:
            check_sync(stock, jit, image, env, options, enabled, profile)


if __name__ == "__main__":
    main()
