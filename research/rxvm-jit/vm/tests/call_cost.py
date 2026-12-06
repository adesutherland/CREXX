"""Assemble and verify the call-cost fixture without running a timing sample.

Usage: python3 -B call_cost.py /path/to/rxas /path/to/rxbvm
Measurement: assemble call_cost.rxas with -n, then run the same RXBIN with
-a MODE COUNT. CPU time is cpu_ticks / ticks_per_second. Time the full process
separately for wall time. Same-setup call minus inline is the joint estimate of
call/frame/return costs. call-copy minus call-basic changes the RET source,
and inline-copy minus inline-basic measures an explicit COPY of that value.
"""

import os
from pathlib import Path
import re
import sys
import tempfile

from hot_signals import execute, require


MODES = (
    "call-basic", "inline-basic", "call-checked", "inline-checked",
    "call-numsci", "inline-numsci", "call-copy", "inline-copy",
)
RECORD = re.compile(
    r"call_cost mode=([a-z-]+) iterations=(\d+) field=(\d+) checksum=(\d+) "
    r"cpu_ticks=(\d+) ticks_per_second=(\d+)\n"
)


def verify(root, assembler, vm):
    env = {key: value for key, value in os.environ.items()
           if not key.startswith("CREXX_RXVM_JIT")}
    source = Path(__file__).with_suffix(".rxas")
    image = root / "call_cost.rxbin"
    assembled = execute([assembler, "-n", "-o", image, source], env)
    require(assembled.returncode == 0, assembled)
    for count in (1, 17):
        expected_checksum = sum(range(4, count + 4))
        for mode in MODES:
            result = execute([vm, image, "-a", mode, str(count)], env)
            require(result.returncode == 0 and not result.stderr, result)
            record = RECORD.fullmatch(result.stdout)
            require(record and record[1] == mode, result)
            trips, field, checksum, _, frequency = map(int, record.groups()[1:])
            require((trips, field, checksum) == (count, count + 3, expected_checksum)
                    and frequency > 0, result)
    for mode, count in (("unknown", 17), ("call-basic", 0), ("call-basic", 20000001)):
        result = execute([vm, image, "-a", mode, str(count)], env)
        require(result.returncode == 2 and result.stdout.startswith("Usage:"), result)
    print("PASS: all call-cost modes preserve field and return checksum")


if __name__ == "__main__":
    assembler, vm = sys.argv[1:]
    with tempfile.TemporaryDirectory(prefix="rxvm call cost ") as directory:
        verify(Path(directory), assembler, vm)
