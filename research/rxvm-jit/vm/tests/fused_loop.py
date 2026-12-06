"""Exercise fused loops in the switch VM with independent state and PC oracles."""

import csv
import os
from pathlib import Path
import sys
import tempfile

from hot_signals import execute, require, same_execution


# Canonical word addresses in the unoptimized fused_loop.rxas fixture.
HEADER, AFTER_HEADER, ADD_Y, COLLISION = 160, 164, 388, 412
PASS = "PASS: fused ball updates, result and retained reference\n"
THRESHOLD = "1"


def fused_settings(env, profile, poll):
    return dict(env, CREXX_RXVM_JIT="fused", CREXX_RXVM_JIT_POLL=poll,
                CREXX_RXVM_JIT_HOT_THRESHOLD=THRESHOLD,
                CREXX_RXVM_JIT_PROFILE=str(profile))


def fused_candidate(path, procedure, header):
    with path.open(newline="") as stream:
        candidates = [row for row in csv.DictReader(stream)
                      if row["procedure"] == procedure and row["region_kind"] == "fused-loop"
                      and (row["header_pc"] == str(header) if header is not None
                           else row["compiled"] == "1")]
    require(len(candidates) == 1, candidates)
    return candidates[0]


def fused_row(path, procedure, header, poll, header_bound):
    row = fused_candidate(path, procedure, header)
    require(row["compiled"] == row["fused_installations"] == "1", row)
    require(row["entries"] == row["exits"] == row["fused_frame_reservations"], row)
    check_profile(row, fused_max_unpolled=1 if poll == "strict" else header_bound)
    return row


def check_profile(row, **expected):
    require(all(row[key] == str(value) for key, value in expected.items()), row)


def with_fast_paths(settings, mkref, ret):
    return dict(settings, CREXX_RXVM_JIT_FAST_MKREF=str(mkref),
                CREXX_RXVM_JIT_FAST_RET=str(ret))


def assemble(assembler, env, source, image):
    assembled = execute([assembler, "-n", "-o", image, source], env)
    require(assembled.returncode == 0, assembled.stdout + assembled.stderr)


def check_fixture(root, env, args, asynchronous):
    assembler, stock, jit = args
    image = root / "fused_loop.rxbin"
    source = Path(__file__).with_suffix(".rxas")
    assemble(assembler, env, source, image)
    if asynchronous:
        check_signal(root, env, jit, image)
        return

    for mode in range(3):
        command = [image, "-a", str(mode)]
        reference = execute([stock, *command], env)
        message = f"overflow at {ADD_Y}\n" + PASS if mode == 2 else PASS
        require((reference.returncode, reference.stdout, reference.stderr) ==
                (0, message, ""), reference)
        for poll in ("strict", "header"):
            path = root / f"fixture-{mode}-{poll}.csv"
            # The ordinary ball case has bufferless source and destination
            # cells, so both native returns can exercise the fast COPY.
            settings = with_fast_paths(fused_settings(env, path, poll), 0, int(mode == 0))
            same_execution(reference, execute([jit, *command], settings))
            # 12 caller nodes including the optional IADD, two child
            # prologue instructions, 18 child body instructions and RET.
            row = fused_row(path, "main", HEADER, poll, header_bound=33)
            check_profile(row, native_iterations=2 if mode == 0 else 1, normal_exits=1,
                          entries=1 if mode == 0 else 2,
                          fused_frame_materializations=int(mode != 0),
                          fused_side_exits=int(mode == 1), guards=int(mode == 2),
                          runtime_guards=0, interrupts=0, fused_fast_mkref=0,
                          fused_fast_ret=2 if mode == 0 else 0)
    check_fast_paths(root, env, args, source)
    check_external_entry(root, env, args, source)
    check_relink(root, env, args, image)


def check_fast_paths(root, env, args, source):
    assembler, stock, jit = args
    variant = root / "fused_owned_payloads.rxas"
    image = variant.with_suffix(".rxbin")
    original = source.read_text()
    replacements = (
        (".globals=5", ".globals=6"),
        ("initialized:\n", "initialized:\n    mkref g5,r5\n"),
        ("    bne set_x,r1,2", "    beq warm_x,r1,1\n    bne set_x,r1,2"),
        ("    load r3,499", "warm_x:\n    load r3,499"),
        ("    ieq r3,g0,1\n    bne fail,r6,r3", "    bne fail,r6,1"),
        ("    bne check_x,r1,2", "    beq warm_wall,r1,1\n    bne check_x,r1,2"),
        ("    load r3,500\ncheck_x:", "warm_wall:\n    load r3,500\ncheck_x:"),
        ("done:\n", """done:
    bne fail,r8,0
    seq r10,r8,"owned returned buffer"
    brf fail,r10
"""),
        ("    load r0,1\n    brf finished,g4", """    linkref r3,g5
    load r3,"owned reference destination"
    unlink r3
    load r0,"owned returned buffer"
    load r0,1
    brf finished,g4"""),
        ("    linkref r7,r5\n    load r3,99", """    linkref r9,g5
    linkref r7,r9
    unlink r9
    load r3,99"""),
    )
    for before, after in replacements:
        require(original.count(before) == 1, before)
        original = original.replace(before, after)
    variant.write_text(original)
    assemble(assembler, env, variant, image)

    reference = execute([stock, image], env)
    require((reference.returncode, reference.stdout, reference.stderr) == (0, PASS, ""),
            reference)
    for poll in ("strict", "header"):
        for mkref, ret in ((0, 0), (1, 0), (0, 1), (1, 1)):
            path = root / f"fast-paths-{poll}-{mkref}-{ret}.csv"
            settings = with_fast_paths(fused_settings(env, path, poll), mkref, ret)
            same_execution(reference, execute([jit, image], settings))
            # Ball 1 leaves a string in the MKREF destination and in the
            # recycled return register. Ball 2's full MKREF clears its value
            # without invalidating g5's reference to that storage. Ball 3 can
            # use fast MKREF. Both returns must COPY the live string along with
            # the integer, leaving the return source intact for reactivation.
            row = fused_row(path, "main", HEADER + 7, poll, header_bound=33)
            check_profile(row, entries=1, native_iterations=2, normal_exits=1,
                          fused_frame_materializations=0, fused_side_exits=0,
                          fused_operations=66, guards=0, runtime_guards=0, interrupts=0,
                          fused_fast_mkref=mkref, fused_fast_ret=0)


def check_external_entry(root, env, args, source):
    assembler, stock, jit = args
    variant = root / "fused_external.rxas"
    image = variant.with_suffix(".rxbin")
    # Neither run takes this edge. Its target would bypass the patched IGT,
    # so an eligible region still has to refuse the altered image.
    original = source.read_text()
    require(original.count("\nhead:\n") == 1, "fused fixture lost its header label")
    variant.write_text(original.replace("\nhead:\n", "\n    bne after_header,r6,0\nhead:\n"))
    assemble(assembler, env, variant, image)
    reference = execute([stock, image], env)
    require((reference.returncode, reference.stdout, reference.stderr) == (0, PASS, ""),
            reference)
    path = root / "external.csv"
    same_execution(reference, execute([jit, image], fused_settings(env, path, "strict")))
    row = fused_candidate(path, "main", HEADER + 4)
    check_profile(row, decision="refused", reason="external-interior-entry",
                  blocked_target_pc=AFTER_HEADER + 4, compiled=0, entries=0, fused_installations=0)


def check_relink(root, env, args, image):
    assembler, stock, jit = args
    late_source = root / "fused_late.rxas"
    late_image = late_source.with_suffix(".rxbin")
    late_source.write_text(".globals=0\n\nfused_retirement_marker() .locals=0\n    ret 0\n")
    assemble(assembler, env, late_source, late_image)
    command = [image, "-a", "1", late_image]
    reference = execute([stock, *command], env)
    require((reference.returncode, reference.stdout, reference.stderr) == (0, PASS, ""),
            reference)
    for poll in ("strict", "header"):
        path = root / f"relink-{poll}.csv"
        same_execution(reference, execute([jit, *command], fused_settings(env, path, poll)))
        row = fused_row(path, "main", HEADER, poll, header_bound=33)
        # Ball 2 exits to the original collision code, which loads the
        # module. Both ball 3 and the post-loop IGT must run after retirement.
        check_profile(row, entries=1, fused_side_exits=1, fused_frame_materializations=1,
                      native_iterations=0, normal_exits=0, guards=0, interrupts=0)


def check_signal(root, env, vm, image):
    from async_signal import with_signal

    # The first trip supplies the taken backedge that installs the entry.
    # The native test gate makes SIGUSR1 pending after IGT for ball 2 in
    # both modes. In header mode the signal is checked after that ball.
    cases = (
        ("strict", "0", AFTER_HEADER, AFTER_HEADER, 2, " index=2 second-x=2", 0),
        ("header", "0", AFTER_HEADER, HEADER, 3, " index=3 second-x=4", 0),
        ("strict", "3", ADD_Y, ADD_Y, 2, " child-x=4", 1),
        ("header", "1", AFTER_HEADER, COLLISION, 1, " child-x=501", 1),
    )
    for poll, mode, native_pc, resume_pc, stock_visits, state, materialized in cases:
        arguments = ("-a", mode)
        reference = with_signal(vm, image, env, native=False, pc=resume_pc,
                                visits=stock_visits, args=arguments)
        expected = (0, f"interrupt at {resume_pc}{state}\n{PASS}", "")
        require(reference == expected, reference)
        path = root / f"signal-{mode}-{poll}.csv"
        settings = with_fast_paths(fused_settings(env, path, poll), 1, 1)
        observed = with_signal(vm, image, settings, native=True,
                               pc=native_pc, visits=1, args=arguments)
        require(observed == expected, observed)
        row = fused_row(path, "main", HEADER, poll, header_bound=33)
        # Header mode reaches the interpreted collision before a next native
        # poll. The stock dispatch takes the pending signal on that exit.
        collision = int(mode == "1")
        check_profile(row, interrupts=1 - collision, guards=0, runtime_guards=0,
                      fused_frame_materializations=materialized, fused_side_exits=collision)


def check_bounce(root, env, args):
    stock, jit, image, library = args
    repetitions = 3
    command = [image, library, "-a", str(repetitions)]
    reference = execute([stock, *command], env)
    require(reference.returncode == 0 and f"repetitions={repetitions} result=1331" in
            reference.stdout and "PASS: AWFY Bounce" in reference.stdout, reference)
    for poll in ("strict", "header"):
        path = root / f"bounce-{poll}.csv"
        same_execution(reference, execute([jit, *command], fused_settings(env, path, poll)))
        row = fused_row(path, "§awfy_bounce.bouncebenchmark.run", None, poll, header_bound=42)
        iterations, entries, collisions = (int(row[key]) for key in
                                           ("native_iterations", "entries", "fused_side_exits"))
        # Each repetition has 3669 no-collision trips. Require most to
        # cross CALL1/RET in LLVM, with multiple completed trips per entry.
        require(iterations >= repetitions * 3500 and iterations >= entries * 2, row)
        require(collisions > 0 and int(row["fused_operations"]) >= iterations * 41, row)
        check_profile(row, fused_frame_materializations=collisions, interrupts=0)


def main():
    kind, *args = sys.argv[1:]
    env = {key: value for key, value in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory(prefix="rxvm fused loop ") as directory:
        if kind == "bounce":
            check_bounce(Path(directory), env, args)
        else:
            require(kind in ("fixture", "signal"), kind)
            check_fixture(Path(directory), env, args, asynchronous=(kind == "signal"))
    print("PASS: fused loop and original interpreter agree")


if __name__ == "__main__":
    main()
