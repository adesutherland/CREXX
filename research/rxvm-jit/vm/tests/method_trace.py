"""Exercise native field updates, branch exits and interruption after a store."""

import csv
import os
from pathlib import Path
import sys
import tempfile

from hot_signals import execute, require, same_execution


def method_row(path, procedure):
    with path.open(newline="") as stream:
        rows = [row for row in csv.DictReader(stream)
                if row["procedure"] == procedure and row["region_kind"] == "method-trace"]
    require(len(rows) == 1, rows)
    return rows[0]


def method_settings(env, path):
    return dict(env, CREXX_RXVM_JIT="methods", CREXX_RXVM_JIT_HOT_THRESHOLD="1",
                CREXX_RXVM_JIT_PROFILE=str(path))


def check_fixture(root, env, args, asynchronous):
    assembler, stock, jit = args
    image = root / "method.rxbin"
    result = execute([assembler, "-n", "-o", image, Path(__file__).with_suffix(".rxas")], env)
    require(result.returncode == 0, result)
    expected = "PASS: method returns, forward exit and shared field\n"
    profile = root / "fixture.csv"
    settings = method_settings(env, profile)
    if asynchronous:
        from async_signal import with_signal

        # First instruction after ISETATTR1 in the unoptimized fixture.
        after_store = 0x60
        for native, mode in ((False, env), (True, settings)):
            result = with_signal(jit, image, mode, native, pc=after_store, visits=1)
            require(result == (0, f"interrupt at {after_store} after write 5\n" + expected, ""),
                    result)
    else:
        reference = execute([stock, image], env)
        require((reference.returncode, reference.stdout, reference.stderr) ==
                (0, expected, ""), reference)
        same_execution(reference, execute([jit, image], settings))
    row = method_row(profile, "advance")
    require(row["compiled"] == "1" and row["entries"] == "3" and
            row["method_side_exits"] == "1" and row["interrupts"] == str(int(asynchronous))
            and row["guards"] == row["runtime_guards"] == "0", row)


def check_bounce(root, env, args):
    stock, jit, image, library = args
    workload = [image, library, "-a", "1"]
    reference = execute([stock, *workload], env)
    require(reference.returncode == 0 and "repetitions=1 result=1331" in reference.stdout
            and "PASS: AWFY Bounce" in reference.stdout, reference)
    path = root / "bounce.csv"
    same_execution(reference, execute([jit, *workload], method_settings(env, path)))
    row = method_row(path, "§awfy_bounce.bounceball.bounce")
    require(row["compiled"] == "1" and row["entries"] == row["method_visits"] == "5000"
            and row["normal_exits"] == "3669" and row["method_side_exits"] == "1331"
            and row["taken_backedges"] == "0"
            and row["guards"] == row["runtime_guards"] == "0", row)


def check_overflow(root, env, args):
    assembler, stock, jit = args
    image = root / "overflow.rxbin"
    source = Path(__file__).with_name("method_overflow.rxas")
    result = execute([assembler, "-n", "-o", image, source], env)
    require(result.returncode == 0, result)
    reference = execute([stock, image], env)
    # Word 78 is the second IADD. The handler skips that instruction.
    require((reference.returncode, reference.stdout, reference.stderr) ==
            (0, "overflow at 78\nPASS: checked add preserved destination and earlier write\n", ""),
            reference)
    path = root / "overflow.csv"
    same_execution(reference, execute([jit, image], method_settings(env, path)))
    row = method_row(path, "update")
    require(row["entries"] == row["guards"] == "1" and
            row["runtime_guards"] == row["normal_exits"] == row["signals"] == "0", row)


if __name__ == "__main__":
    mode, *args = sys.argv[1:]
    env = {k: v for k, v in os.environ.items() if not k.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory(prefix="rxvm method ") as directory:
        if mode == "bounce":
            check_bounce(Path(directory), env, args)
        else:
            check_fixture(Path(directory), env, args, mode == "signal")
            if mode == "fixture":
                check_overflow(Path(directory), env, args)
