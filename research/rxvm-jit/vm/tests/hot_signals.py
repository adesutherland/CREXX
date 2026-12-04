"""Exercise ordinary RXBIN, the real switch VM, and its per-site JIT decisions."""

import csv
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def execute(args, env):
    return subprocess.run(args, env=env, capture_output=True, text=True, timeout=30)


def profile(path):
    with path.open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    indexed = {row["procedure"]: row for row in rows}
    require(len(indexed) == len(rows), f"Duplicate site in fixture profile: {rows}")
    return indexed


def same_execution(reference, result):
    expected = (reference.returncode, reference.stdout, reference.stderr)
    observed = (result.returncode, result.stdout, result.stderr)
    require(expected == observed, f"Interpreter {expected!r}\nResearch VM {observed!r}")


def compare_modes(name, args, root, env, hot_threshold=2):
    assembler, stock, jit = args
    source = Path(__file__).resolve().with_name(name)
    image = root / name
    assembled = execute([assembler, "-n", "-o", image, source], env)
    require(assembled.returncode == 0, assembled.stderr + assembled.stdout)
    reference = execute([stock, image], env)
    same_execution(reference, execute([jit, image], env))

    results = []
    for threshold in (hot_threshold, 1000):
        path = root / f"{name}-{threshold}.csv"
        settings = dict(env, CREXX_RXVM_JIT="1", CREXX_RXVM_JIT_PROFILE=str(path),
                        CREXX_RXVM_JIT_HOT_THRESHOLD=str(threshold))
        same_execution(reference, execute([jit, image], settings))
        results.append(profile(path))
    return reference, results[0], results[1]


def check_hot(sites, origins):
    compiled = {"accepted", "second"}
    refused = {"refused": "external-interior-entry",
               "handlerroot": "handler-interior-entry",
               "tableroot": "jump-table-interior-entry",
               "unsupported": "unsupported-loop-shape"}
    require(set(sites) == compiled | set(refused) | {"aliased"}, f"Unexpected sites: {sites}")
    for name, row in sites.items():
        require(int(row["taken_backedges"]) >= 2 and row["hot_threshold"] == "2", row)
        require(row["module_id"] == "1" and row["module"], row)
        require(int(row["procedure_pc"]) <= int(row["header_pc"]) <= int(row["latch_pc"]), row)
        if name in compiled:
            signals = 2 if name == "accepted" else 1  # skip and later caller unwind
            require((row["decision"], row["compiled"], row["reason"]) ==
                    ("compiled", "1", "eligible"), row)
            require(row["signal_name"] == "OTHER" and int(row["signals"]) == signals, row)
            require(int(row["entries"]) == int(row["exits"]) ==
                    signals + int(row["normal_exits"]), row)
            require(int(row["native_iterations"]) >= signals and int(row["normal_exits"]) >= 1, row)
        elif name == "aliased":
            require((row["decision"], row["compiled"], row["entries"]) ==
                    ("compiled", "1", "0"), row)
            require(int(row["runtime_guards"]) == int(row["taken_backedges"]) - 1, row)
        else:
            require((row["decision"], row["reason"]) == ("refused", refused[name]), row)
            require(all(row[key] == "0" for key in
                        ("compiled", "entries", "exits", "native_iterations", "signals")), row)
            if name != "unsupported":
                require(row["blocked_target_pc"] == row["latch_pc"], row)
    for name, origin in zip(("accepted", "refused", "second"), origins):
        row = sites[name]
        require(int(row["signal_pc"]) == origin == int(row["header_pc"]) + 8, row)


def check_cold(cold, expected_heat):
    require(set(cold) == set(expected_heat), cold)
    for name, row in cold.items():
        require((row["decision"], row["reason"]) == ("cold", "below-threshold"), row)
        require(int(row["taken_backedges"]) == expected_heat[name], row)
        require(row["compiled"] == row["entries"] == row["signals"] == "0", row)


def main():
    env = {k: v for k, v in os.environ.items() if not k.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory(prefix="rxvm jit ") as scratch:
        args = sys.argv[1:]
        reference, hot, cold = compare_modes("hot_signals", args, Path(scratch), env)
        require(reference.returncode == 0 and not reference.stderr, reference)
        event = r"module=1\norigin=(\d+)\npayload={}\n"
        expected = "".join(event.format(n) for n in (7, 7, 12))
        match = re.fullmatch(expected + r"PASS: caller caught signal from the loop\n",
                             reference.stdout)
        require(match is not None, reference.stdout)
        origins = [int(pc) for pc in match.groups()]
        require(len(set(origins)) == 3, origins)
        check_hot(hot, origins)
        check_cold(cold, {"accepted": 17, "second": 4, "refused": 11,
                          "handlerroot": 11, "tableroot": 11,
                          "unsupported": 9, "aliased": 11})

        reference, hot, cold = compare_modes("unhandled", args, Path(scratch), env)
        require(reference.returncode == 30 and "PANIC: (SIGNAL OTHER)" in reference.stderr and
                "unhandled.rexx:70:1: raise at seven" in reference.stderr, reference)
        row = hot["main"]
        require(row["compiled"] == row["entries"] == row["signals"] == "1", row)
        require(f'address {row["signal_pc"]} (' in reference.stderr, (row, reference.stderr))
        check_cold(cold, {"main": 6})


if __name__ == "__main__":
    main()
