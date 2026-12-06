#!/usr/bin/env python3
"""Independent scalar reference and exact RXVM packed-result check."""
import argparse
import hashlib
import struct
import sys
from pathlib import Path


def expected_result():
    seed = 74755

    def next_value():
        nonlocal seed
        seed = (seed * 1309 + 13849) % 65536
        return seed

    balls = [
        (next_value() % 500, next_value() % 500,
         next_value() % 300 - 150, next_value() % 300 - 150)
        for _ in range(100)
    ]

    def advance(position, velocity):
        destination = position + velocity
        bounded = min(500, max(0, destination))
        changed = destination != bounded
        return bounded, -velocity if changed else velocity, changed

    counts = []
    for _ in range(50):
        updated = []
        count = 0
        for x, y, dx, dy in balls:
            x, dx, hit_x = advance(x, dx)
            y, dy, hit_y = advance(y, dy)
            count += hit_x or hit_y
            updated.append((x, y, dx, dy))
        balls = updated
        counts.append(count)

    total = sum(counts)
    if total != 1331:
        raise ValueError(f"reference produced {total} bounces")
    return [total, 0, *(field for ball in balls for field in ball), *counts]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("outputs", nargs="*", type=Path)
    parser.add_argument("--byte-order", choices=("little", "big"), default=sys.byteorder)
    args = parser.parse_args()
    expected = expected_result()
    endian = "<" if args.byte_order == "little" else ">"
    for output in args.outputs:
        lines = [
            line.removeprefix("packed_result=")
            for line in output.read_text().splitlines()
            if line.startswith("packed_result=")
        ]
        if len(lines) != 1:
            raise ValueError(f"{output} must contain exactly one packed_result")
        observed = struct.unpack(f"{endian}{len(expected)}q", bytes.fromhex(lines[0]))
        for index, (actual, reference) in enumerate(zip(observed, expected)):
            if actual != reference:
                raise ValueError(f"{output}: packed[{index}] = {actual}, expected {reference}")
        print(f"{output}: exact match (400 state fields, 50 step counts)")

    digest = hashlib.sha256(struct.pack(f"<{len(expected)}q", *expected)).hexdigest()
    print(f"bounces={expected[0]} counts={','.join(map(str, expected[-50:]))}")
    print(f"little_endian_packed_sha256={digest}")


if __name__ == "__main__":
    main()
