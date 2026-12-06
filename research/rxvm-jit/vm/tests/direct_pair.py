"""Check both generated pair calls against their canonical child execution."""

import csv
import os
from pathlib import Path
import sys
import tempfile

from hot_signals import execute, require, same_execution
from recursive_group import callsites


EXPECTED = "PASS: pair calls preserve results, aliases and numeric context\n"
BUCKET_PC = 211
FIRST_CALL_PC = 226
ALIAS_CALL_PC = 239
PAIR_PC = 262
INTERIOR_PC = 288


def assemble(assembler, root, source, env):
    image = root / f"{source.stem}.rxbin"
    result = execute([assembler, "-n", "-o", image, source], env)
    require(result.returncode == 0 and not result.stderr, result)
    return image


def compiled_profile(profile):
    with profile.open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    require(len(rows) == 1 and rows[0]["compiled"] == "1"
            and rows[0]["procedure"] == "walk", rows)
    return rows[0]


def pair_counts(row):
    entries = {}
    for item in filter(None, row["recursive_direct_pair_counts"].split("|")):
        site, counts = item.split("=")
        entries[tuple(map(int, site.split(":")))] = tuple(map(int, counts.split(":")))
    require(set(entries) == {(1, BUCKET_PC, FIRST_CALL_PC), (1, BUCKET_PC, ALIAS_CALL_PC)},
            row)
    return entries[(1, BUCKET_PC, FIRST_CALL_PC)], entries[(1, BUCKET_PC, ALIAS_CALL_PC)]


def rejoin_counts(row):
    counts = {caller[2]: (pushed, returned)
              for caller, callee, pushed, returned in callsites(row)
              if caller[:2] == (1, BUCKET_PC) and callee == (1, PAIR_PC)}
    require(set(counts) == {FIRST_CALL_PC, ALIAS_CALL_PC}, row)
    return counts[FIRST_CALL_PC], counts[ALIAS_CALL_PC]


def check_ordinary_calls(row):
    require(not row["recursive_direct_pair_counts"], row)
    require(all(pushed == returned > 0 for pushed, returned in rejoin_counts(row)), row)


def check_sync(assembler, stock, jit, root, image, source, env, options, profile):
    reference = execute([stock, image], env)
    require((reference.returncode, reference.stdout, reference.stderr) == (0, EXPECTED, ""),
            reference)
    same_execution(reference, execute([jit, image], options))
    check_ordinary_calls(compiled_profile(profile))

    enabled = dict(options, CREXX_RXVM_JIT_RECURSIVE_DIRECT_PAIR="1")
    same_execution(reference, execute([jit, image], enabled))
    row = compiled_profile(profile)
    (first_admitted, first_returns, first_fallbacks, first_exits), (
        alias_admitted, alias_returns, alias_fallbacks, alias_exits) = pair_counts(row)
    require(first_admitted == first_returns > 0 and first_fallbacks == 1 and first_exits == 0
            and alias_admitted == alias_returns > 0 and alias_exits == 0, row)
    require(rejoin_counts(row) == ((first_admitted + first_fallbacks, first_returns + first_fallbacks),
                                   (alias_admitted + alias_fallbacks, alias_returns + alias_fallbacks)),
            row)

    # Same CFG and opcode sequence with one changed hash constant. A shape
    # witness must check the literal, even though the generic backend can
    # execute this callee in the same compiled group.
    different = root / "different_pair.rxas"
    different.write_text(source.read_text(encoding="utf-8")
                         .replace("2654435769", "2654435770")
                         .replace("load r6,98", "load r6,370")
                         .replace("load r6,366", "load r6,173"), encoding="utf-8")
    image = assemble(assembler, root, different, env)
    reference = execute([stock, image], env)
    require((reference.returncode, reference.stdout, reference.stderr) == (0, EXPECTED, ""),
            reference)
    same_execution(reference, execute([jit, image], enabled))
    check_ordinary_calls(compiled_profile(profile))


def check_async(jit, image, env, options, profile):
    from async_signal import with_signal

    # Both visits select the second pair at its interior addition. The
    # interpreted control's earlier calls do not count in the native arm.
    expected = (0, f"External pair origin={INTERIOR_PC}\n{EXPECTED}", "")
    reference = with_signal(jit, image, env, native=False, pc=INTERIOR_PC, visits=4)
    require(reference == expected, reference)
    enabled = dict(options, CREXX_RXVM_JIT_RECURSIVE_DIRECT_PAIR="1")
    observed = with_signal(jit, image, enabled, native=True, pc=INTERIOR_PC, visits=2)
    require(observed == expected, observed)
    row = compiled_profile(profile)
    (_, _, _, first_exits), (admitted, returned, _, exits) = pair_counts(row)
    require(first_exits == 0 and exits == 1 and admitted == returned + exits
            and returned > 0 and row["interrupts"] == "1"
            and f"poll@1:{PAIR_PC}:{INTERIOR_PC}=1" in row["general_exits_by_pc"].split("|"),
            row)


def main():
    mode, assembler, stock, jit = sys.argv[1:]
    env = {key: value for key, value in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    source = Path(__file__).with_suffix(".rxas")
    with tempfile.TemporaryDirectory(prefix="rxvm direct pair ") as directory:
        root = Path(directory)
        image = assemble(assembler, root, source, env)
        profile = root / "pairs.csv"
        options = dict(env, CREXX_RXVM_JIT="recursive", CREXX_RXVM_JIT_HOT_THRESHOLD="2",
                       CREXX_RXVM_JIT_RECURSIVE_PROCEDURE="walk",
                       CREXX_RXVM_JIT_RECURSIVE_DIRECT_ROOT="1",
                       CREXX_RXVM_JIT_RECURSIVE_SUPPORT="llirssa.persistent.bucket,llirssa.nativepair",
                       CREXX_RXVM_JIT_RECURSIVE_ENTRIES="cycle", CREXX_RXVM_JIT_PROFILE=str(profile))
        if mode == "async":
            check_async(jit, image, env, options, profile)
        else:
            check_sync(assembler, stock, jit, root, image, source, env, options, profile)


if __name__ == "__main__":
    main()
