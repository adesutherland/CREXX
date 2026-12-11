"""Observe the three deferred frames, aliased call window and both signal origins."""
import csv
import os
from pathlib import Path
import sys
import tempfile

from hot_signals import execute, require, same_execution
from recursive_group import callsites


OWNER = "llirssa.persistent.ownerlive"
SUPPORT = "llirgraph.index.matchesstamp,llirgraph.index.valid,llir.module.identity,sibling"
# Canonical CALL addresses in the handwritten fixture, plus the poll after the
# leaf's first write to the borrowed cell.
CHAIN_CALLS = {111, 119, 135}
LEAF_POLL = 160
EXPECTED = "PASS: deferred frames preserve borrowed aliases and returning signals\n"


def row(path):
    with path.open(newline="") as stream:
        result = list(csv.DictReader(stream))
    require(len(result) == 1, result)
    return result[0]


def check_frames(profile, report, interrupts):
    site = row(profile)
    require(site["compiled"] == "1" and site["procedure"] == OWNER and
            int(site["interrupts"]) == interrupts and site["signals"] == "2", site)
    callees = {f"{callee[0]}:{callee[1]}" for caller, callee, pushes, returns in callsites(site)
               if caller[2] in CHAIN_CALLS and pushes > 0}
    require(len(callees) == 3, site["recursive_callsite_counts"])
    census = row(report)
    deferred = {}
    for part in filter(None, census["by_target"].split("|")):
        target, counters = part.split("=")
        started, returned, materialized = map(int, counters.split(":")[:3])
        if started:
            deferred[target] = (started, returned, materialized)
    require(set(deferred) == callees and census["overflow"] == "0", census)
    for started, returned, materialized in deferred.values():
        require(returned >= 2 and materialized >= 1 and
                started == returned + materialized, census)


def main():
    mode, assembler, stock, vm = sys.argv[1:]
    env = {k: v for k, v in os.environ.items() if not k.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory(prefix="rxvm owner frames ") as folder:
        root = Path(folder)
        image = root / "frames.rxbin"
        assembled = execute([assembler, "-n", "-o", image, Path(__file__).with_suffix(".rxas")], env)
        require(assembled.returncode == 0 and not assembled.stderr, assembled)
        profile, report = root / "sites.csv", root / "frames.csv"
        boxed = dict(env, CREXX_RXVM_JIT="recursive", CREXX_RXVM_JIT_HOT_THRESHOLD="2",
                     CREXX_RXVM_JIT_RECURSIVE_DIRECT_ROOT="1", CREXX_RXVM_JIT_RECURSIVE_ENTRIES="cycle",
                     CREXX_RXVM_JIT_RECURSIVE_PROCEDURE=OWNER, CREXX_RXVM_JIT_RECURSIVE_SUPPORT=SUPPORT,
                     CREXX_RXVM_JIT_RECURSIVE_OWNER_CHECKS="1", CREXX_RXVM_JIT_PROFILE=str(profile))
        frames = dict(boxed, CREXX_RXVM_JIT_RECURSIVE_OWNER_FRAMES="1",
                      CREXX_RXVM_JIT_RECURSIVE_VIRTUAL_REPORT=str(report))
        if mode == "async":
            from async_signal import with_signal
            expected = (0, f"OS origin={LEAF_POLL}\n{EXPECTED}", "")
            require(with_signal(vm, image, env, native=False, pc=LEAF_POLL, visits=2) == expected,
                    "ordinary signal origin or borrowed state")
            require(with_signal(vm, image, frames, native=True, pc=LEAF_POLL) == expected,
                    "deferred signal origin or borrowed state")
            check_frames(profile, report, 1)
            return
        reference = execute([stock, image], env)
        require((reference.returncode, reference.stdout, reference.stderr) == (0, EXPECTED, ""), reference)
        same_execution(reference, execute([vm, image], boxed))
        same_execution(reference, execute([vm, image], frames))
        check_frames(profile, report, 0)


if __name__ == "__main__":
    main()
