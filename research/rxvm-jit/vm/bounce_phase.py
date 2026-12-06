"""Add process CPU clocks outside the sweeps in the canonical compiler's Bounce RXAS."""

import argparse
from pathlib import Path
import re


def replace_once(text, pattern, edit):
    if len(re.findall(pattern, text, re.MULTILINE)) != 1:
        raise ValueError(f"expected one Bounce RXAS marker matching {pattern!r}")
    return re.sub(pattern, edit, text, flags=re.MULTILINE)


def instrument(text):
    procedure = r"^([^\n ]*\.bouncebenchmark\.run\(\) \.locals=)(\d+)$"
    match = re.search(procedure, text, re.MULTILINE)
    if not match:
        raise ValueError("missing BounceBenchmark.run")
    slots = int(match[2])
    start, sweep, end = (f"r{slots + i}" for i in range(3))
    text = replace_once(text, procedure, lambda m: f"{m[1]}{slots + 3}")

    def before_clause(text, clause, code):
        marker = r'^ +\.srcstep [^\n]*" +' + re.escape(clause) + r'"$'
        return replace_once(text, marker, lambda m: code + "\n" + m[0])

    text = before_clause(text, "run: method = .int", f'   xtime {start},"T"')
    text = before_clause(text, "bounces = 0", f'   xtime {sweep},"T"')
    # The first three locals added to run are private to this one invocation.
    # Keep output, conversion and accounting outside both timed intervals.
    code = [
        f'   xtime {end},"T"', f'   isub {end},{end},{sweep}',
        f'   isub {sweep},{sweep},{start}', f'   itos {sweep}', f'   itos {end}',
        '   sayx "BOUNCE_PHASE "', f'   sayx {sweep}', '   sayx " "', f'   say {end}',
    ]
    text = before_clause(text, "return bounces", "\n".join(code))
    # main returns a literal zero after its success report. r0 is dead here.
    return replace_once(text, r'^ +say "PASS: AWFY Bounce"$', lambda m:
        '   xtime r0,"C"\n   itos r0\n   sayx "BOUNCE_CLOCK "\n   say r0\n' + m[0])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compiler_rxas", type=Path)
    parser.add_argument("output_rxas", type=Path)
    args = parser.parse_args()
    if args.compiler_rxas.resolve() == args.output_rxas.resolve():
        parser.error("supply a separate diagnostic output path")
    args.output_rxas.write_text(instrument(args.compiler_rxas.read_text(encoding="utf-8")),
                                encoding="utf-8")
