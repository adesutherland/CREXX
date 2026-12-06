"""Check direct and fallback STRLEN retirement at the same canonical PC."""

import csv
import os
from pathlib import Path
import sys
import tempfile

from hot_signals import execute, require


# Canonical word addresses in the unoptimized general_strlen.rxas fixture.
BAD_READ, HEADER, LENGTH = 66, 107, 110
EXPECTED = (f"unicode origin={BAD_READ}\nunicode origin={LENGTH}\n"
            "PASS: aliased STRLEN preserved character counts and fault state\n")


def outcome(result):
    return result.returncode, result.stdout, result.stderr


def check_profile(profile, asynchronous):
    with profile.open(newline="", encoding="utf-8") as stream:
        matches = [row for row in csv.DictReader(stream)
                   if row["region_kind"] == "general-loop" and row["procedure"] == "measure"
                   and int(row["header_pc"]) == HEADER]
    require(len(matches) == 1, matches)
    row = matches[0]
    require(row["compiled"] == row["general_installations"] == row["signals"] == "1", row)
    require(row["interrupts"] == str(int(asynchronous)) and row["entries"] == row["exits"], row)
    # Native execution starts after the first warm trip. Interrupting the
    # second STRLEN sends that trip's remaining operations to the interpreter.
    require(row["general_strlen_direct"] == str(7 - int(asynchronous)), row)
    require(row["general_strlen_fallback"] == "2", row)


def main():
    kind, assembler, stock, jit = sys.argv[1:]
    asynchronous = kind == "signal"
    require(kind in ("fixture", "signal"), kind)
    env = {key: value for key, value in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory(prefix="rxvm general strlen ") as directory:
        root = Path(directory)
        image = root / "general_strlen.rxbin"
        data = root / "malformed.txt"
        profile = root / "sites.csv"
        source = Path(__file__).with_suffix(".rxas")
        data.write_bytes(b"\xff\n")
        arguments = ("-a", str(data))
        assembled = execute([assembler, "-n", "-o", image, source], env)
        require(assembled.returncode == 0, outcome(assembled))
        settings = dict(env, CREXX_RXVM_JIT="general", CREXX_RXVM_JIT_HOT_THRESHOLD="1",
                        CREXX_RXVM_JIT_GENERAL_HEADER="1", CREXX_RXVM_JIT_GENERAL_DIRECT="1",
                        CREXX_RXVM_JIT_PROFILE=str(profile))
        if asynchronous:
            from async_signal import with_signal

            expected = (0, f"external origin={LENGTH}\n" + EXPECTED, "")
            reference = with_signal(jit, image, env, native=False, pc=LENGTH,
                                    visits=2, args=arguments)
            observed = with_signal(jit, image, settings, native=True, pc=LENGTH,
                                   visits=1, args=arguments)
        else:
            expected = (0, EXPECTED, "")
            reference = outcome(execute([stock, image, *arguments], env))
            observed = outcome(execute([jit, image, *arguments], settings))
        require(reference == expected, reference)
        require(observed == expected, observed)
        check_profile(profile, asynchronous)


if __name__ == "__main__":
    main()
