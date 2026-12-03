"""Check full native sweeps on canonical Bounce and observe its actual ball objects."""

import csv
import os
from pathlib import Path
import re
import sys
import tempfile

from hot_signals import execute, require, same_execution

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "bridge"))
from reference import expected_result


RUN = "§awfy_bounce.bouncebenchmark.run"
HEADER = 0x2C8
COLLISION = 0x1E9  # First instruction of the x-low arm, before its clamp.
ABS_SUBTRACT = 0xF  # The negative arm in the separate intabs module.
FIELDS = (1, 3, 2, 4)  # Object layout is x, dx, y, dy. Output is x, y, dx, dy.
WALLS = ("x_high", "x_low", "y_high", "y_low")


def settings(env, profile):
    return dict(env, CREXX_RXVM_JIT="sweep", CREXX_RXVM_JIT_POLL="strict",
                CREXX_RXVM_JIT_HOT_THRESHOLD="1", CREXX_RXVM_JIT_PROFILE=str(profile))


def sweep_site(profile, header=None):
    with profile.open(newline="") as stream:
        rows = [row for row in csv.DictReader(stream)
                if row["procedure"] == RUN and row["region_kind"] == "fused-sweep"
                and row["compiled"] == "1"]
    require(len(rows) == 1, rows)
    row = rows[0]
    if header is not None:
        require(int(row["header_pc"]) == header, row)
    require(row["entries"] == row["exits"] and int(row["entries"]) > 0, row)
    require(row["fused_max_unpolled"] == "1", row)
    return row


def insert_before(source, pc, instruction, extra):
    """Insert outside the hot method and caller interval, keeping a target label."""
    pattern = rf"^(?P<label>lb_[0-9a-f]+:)?[ \t]+{re.escape(instruction)}[ \t]+\* 0x{pc:06x}:[^\n]+$"

    def replace(match):
        label = match["label"]
        return (label + "\n" if label else "") + extra + "\n    " + instruction

    changed, count = re.subn(pattern, replace, source, flags=re.MULTILINE)
    require(count == 1, f"Expected canonical {instruction} at word {pc}")
    return changed


def show_fields(receiver, cell, scratch):
    lines = []
    for index in FIELDS:
        lines += [f"    linkattr1 {cell},{receiver},{index}",
                  f"    icopy {scratch},{cell}", f"    itos {scratch}",
                  f'    sayx " "', f"    sayx {scratch}", f"    unlink {cell}"]
    return "\n".join(lines)


def make_probe(assembler, canonical, root, env, variant="fields"):
    # rxdas puts global class declarations after the imported procedure.
    # Reorder these directives to match the compiler's accepted RXAS grammar.
    intro, body = canonical.split(".globals=0\n", 1)
    autoload = '.meta "rxfnsb.intabs"=".autoload" "library"\n'
    imported, body = body.split(autoload, 1)
    class_metadata, program = body.split("\nmain()", 1)
    source = intro + class_metadata + "\n.globals=0\n\nmain()" + program

    declaration = f"{RUN}() .locals=17"
    require(source.count(declaration) == 1, "Unexpected Bounce caller frame")
    source = source.replace(declaration, f"{RUN}() .locals=21")

    # Prime the actual library intabs before any hot entry. The fused path
    # borrows a recycled frame and leaves first allocation to the VM.
    setup = "    load r20,-1\n    call1 r19,rxfnsb.intabs(),r20"
    if variant == "signal":
        setup += '\n    sigcall observe_bounce_signal(),"POSIX_USR1"'
    elif variant == "overflow":
        # Ball 2 reaches INT64_MIN exactly at the x update. The clamp then
        # precedes the overflow in the unmodified library intabs. The VM
        # defaults to ignoring this condition, so install a halt for this probe.
        setup += """
    sighalt "OVERFLOW_UNDERFLOW"
    linkattr1 r18,r0,2
    load r20,0
    isetattr1 r18,1,r20
    load r20,-9223372036854775808
    isetattr1 r18,2,r20
    unlink r18"""
    source = insert_before(source, 0x2B1, "load r1,0", setup)
    source = insert_before(source, 0x2EF, "unlink r7", """    icopy r20,r1
    itos r20
    sayx "sweep "
    say r20""")
    source = insert_before(source, 0x2F8, "ret r1", f"""    load r17,1
bounce_probe_fields:
    linkattr1 r18,r0,r17
    sayx "ball"
{show_fields('r18', 'r19', 'r20')}
    say ""
    unlink r18
    inc r17
    ble bounce_probe_fields,r17,100""")
    if variant == "signal":
        source += f"""
observe_bounce_signal() .locals=7
    linkattr1 r0,a1,2
    linkattr1 r1,a1,3
    metaloadedmodules r2
    linkattr1 r3,r2,r0
    sayx "event "
    sayx r3
    sayx " "
    icopy r4,r1
    itos r4
    sayx r4
    bne watch_abs,r0,1
    load r5,10
    metalinkpreg r6,r5
{show_fields('r6', 'r3', 'r4')}
    say ""
    ret 0
watch_abs:
    load r5,4
    metalinkpreg r6,r5
    icopy r4,r6
    itos r4
    sayx " "
    say r4
    ret 0
"""

    source_path = root / f"bounce_{variant}.rxas"
    source_path.write_text(source + "\n" + imported + autoload, encoding="utf-8")
    image = source_path.with_suffix(".rxbin")
    result = execute([assembler, "-n", "-o", image, source_path], env)
    require(result.returncode == 0, result.stdout + result.stderr)
    return image


def check_fields(stdout):
    reference = expected_result()
    counts, fields = [], []
    for line in stdout.splitlines():
        if line.startswith("sweep "):
            counts.append(int(line.split()[1]) - sum(counts))
        elif line.startswith("ball "):
            fields.extend(map(int, line.split()[1:]))
    require(counts == reference[-50:], f"Per-sweep collisions differ: {counts}")
    require(len(fields) == 400, f"Expected 400 fields, observed {len(fields)}")
    for offset, (actual, expected) in enumerate(zip(fields, reference[2:-50])):
        require(actual == expected, f"Ball {offset // 4 + 1}, {('x', 'y', 'dx', 'dy')[offset % 4]}: "
                                   f"{actual}, expected {expected}")
    require("repetitions=1 result=1331" in stdout and "PASS: AWFY Bounce" in stdout, stdout)


def check_native_motion(row):
    total = expected_result()[0]
    require(4900 <= int(row["native_iterations"]) <= 5000, row)
    require(int(row["fused_sweep_completed"]) >= 49, row)
    require(int(row["native_iterations"]) > 60 * int(row["entries"]), row)
    require(all(int(row[f"fused_collision_{wall}"]) > 0 for wall in WALLS), row)
    require(total - 10 <= int(row["fused_collided_balls"]) <= total, row)
    require(0 < int(row["fused_corner_balls"]) < int(row["fused_collided_balls"]), row)
    require(row["interrupts"] == "0", row)


def check_fixture(root, env, args, canonical):
    assembler, stock, jit, image, library = args
    command = [image, library, "-a", "1"]
    reference = execute([stock, *command], env)
    require(reference.returncode == 0 and not reference.stderr and
            "repetitions=1 result=1331" in reference.stdout and
            "PASS: AWFY Bounce" in reference.stdout, reference)
    profile = root / "canonical.csv"
    same_execution(reference, execute([jit, *command], settings(env, profile)))
    check_native_motion(sweep_site(profile, HEADER))

    probe = make_probe(assembler, canonical, root, env)
    command[0] = probe
    reference = execute([stock, *command], env)
    require(reference.returncode == 0 and not reference.stderr, reference)
    check_fields(reference.stdout)
    profile = root / "fields.csv"
    same_execution(reference, execute([jit, *command], settings(env, profile)))
    check_native_motion(sweep_site(profile))

    command[0] = make_probe(assembler, canonical, root, env, "overflow")
    reference = execute([stock, *command], env)
    require(reference.returncode != 0 and
            "INTABS cannot represent abs(INT64_MIN)" in reference.stderr, reference)
    profile = root / "overflow.csv"
    same_execution(reference, execute([jit, *command], settings(env, profile)))
    row = sweep_site(profile)
    require(row["fused_sweep_abs_exits"] == "1" and
            int(row["fused_frame_materializations"]) >= 2, row)


def check_signal(root, env, args, canonical):
    from async_signal import with_signal

    assembler, _, jit, _, library = args
    probe = make_probe(assembler, canonical, root, env, "signal")
    for name, pc, interpreted_visits, module, fields, depth in (
        ("collision", COLLISION, 1, "bounce_signal", (-64, 542, -104, 97), 1),
        ("nested", ABS_SUBTRACT, 2, "intabs", (-104,), 2),
    ):
        arguments = (library, "-a", "1")
        reference = with_signal(jit, probe, env, native=False, pc=pc,
                                visits=interpreted_visits, args=arguments)
        require(reference[0] == 0 and reference[2] == "", reference)
        check_fields(reference[1])
        events = []
        for line in reference[1].splitlines():
            if line.startswith("event "):
                loaded_name, *values = line.removeprefix("event ").rsplit(maxsplit=len(fields) + 1)
                events.append((Path(loaded_name).stem, *map(int, values)))
        require(events == [(module, pc, *fields)], events)
        profile = root / f"signal-{name}.csv"
        options = settings(env, profile)
        if name == "nested":
            # An inherited fused-mode polling option must not relax this tier.
            options["CREXX_RXVM_JIT_POLL"] = "header"
        observed = with_signal(jit, probe, options, native=True,
                               pc=pc, visits=1, args=arguments)
        require(observed == reference, (reference, observed))
        row = sweep_site(profile)
        require(row["interrupts"] == "1" and int(row["fused_frame_materializations"]) >= depth and
                int(row["fused_sweep_abs_exits"]) == int(name == "nested"), row)


def main():
    kind, assembler, disassembler, stock, jit, image, library = sys.argv[1:]
    env = {key: value for key, value in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    canonical = execute([disassembler, image], env)
    require(canonical.returncode == 0, canonical.stderr)
    args = assembler, stock, jit, image, library
    with tempfile.TemporaryDirectory(prefix="rxvm bounce sweep ") as directory:
        check = {"fixture": check_fixture, "signal": check_signal}[kind]
        check(Path(directory), env, args, canonical.stdout)


if __name__ == "__main__":
    main()
