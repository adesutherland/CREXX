"""Check full native sweeps on canonical Bounce and observe its actual ball objects."""

import csv
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from hot_signals import execute, require, same_execution

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "bridge"))
from reference import expected_result


RUN = "§awfy_bounce.bouncebenchmark.run"
BOUNCE = "§awfy_bounce.bounceball.bounce"
FIELDS = (1, 3, 2, 4)  # Object layout is x, dx, y, dy. Output is x, y, dx, dy.
WALLS = ("x_high", "x_low", "y_high", "y_low")


def settings(env, profile, direct="both"):
    options = dict(env, CREXX_RXVM_JIT="sweep", CREXX_RXVM_JIT_POLL="strict",
                   CREXX_RXVM_JIT_HOT_THRESHOLD="1", CREXX_RXVM_JIT_PROFILE=str(profile))
    if direct:
        options["CREXX_RXVM_JIT_SWEEP_DIRECT"] = direct
    return options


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


def procedure_listing(listing, procedure):
    match = re.search(rf"^{re.escape(procedure)}\(\)[ \t]+\.locals=[^\n]+\n",
                      listing, re.MULTILINE)
    require(match is not None, f"Missing procedure {procedure}")
    body = listing[match.end():]
    return re.split(r"^(?:[^\s]+\(\)[ \t]+\.locals=|\*{3})", body, maxsplit=1,
                    flags=re.MULTILINE)[0]


def opcode_pattern(instruction, labeled=False):
    label = r"(?P<label>lb_[0-9a-f]+:)" + ("" if labeled else "?")
    return rf"^{label}[ \t]+(?P<instruction>{instruction})[ \t]+\* 0x(?P<pc>[0-9a-f]+):[^\n]+$"


def insert_before(source, instruction, extra, labeled=False):
    """Insert outside the hot method and caller interval, keeping a target label."""
    def replace(match):
        label = match["label"]
        return (label + "\n" if label else "") + extra + "\n    " + match["instruction"]

    pattern = opcode_pattern(instruction, labeled)
    changed, count = re.subn(pattern, replace, source, flags=re.MULTILINE)
    require(count == 1, f"Expected exactly one Bounce caller instruction matching {instruction}")
    return changed


def show_fields(receiver, cell, scratch):
    lines = []
    for index in FIELDS:
        lines += [f"    linkattr1 {cell},{receiver},{index}",
                  f"    icopy {scratch},{cell}", f"    itos {scratch}",
                  f'    sayx " "', f"    sayx {scratch}", f"    unlink {cell}"]
    return "\n".join(lines)


def show_parent_integer(reg):
    return f"""    load r5,{reg}
    metalinkpreg r3,r5
    icopy r4,r3
    itos r4
    sayx " "
    sayx r4"""


def add_lifetime_probe(source):
    # Sweep 2 rebinds a buffer-free destination through a live alias. Start
    # with ball 1's payload so the first bind keeps the same outgoing cell.
    # Sweep 3 exercises sticky return storage and its surviving alias. Sweep
    # 4 replaces the only retain on an expired target.
    source = insert_before(source, "getattrs r12,r0,0", """    bne setup_owned,r11,2
    load r20,1
    minlinkattr1 r18,r0,r20,0
    mkref r6,r18
    unlink r18
    copy r23,r6
    mkref r21,r6
setup_owned:
    bne setup_expired,r11,3
    mkref r21,r6
    load r20,"owned reference buffer"
    scopy r6,r20
    mkref r22,r16
    load r20,"owned return buffer"
    scopy r16,r20
    setattrs r16,1
    linkattr1 r18,r16,1
    mkref r25,r18
    unlink r18
setup_expired:
    bne setup_done,r11,4
    mkref r6,r20
    endlife r20
setup_done:""")
    source = insert_before(source, "endlife r7", """    blt alias_observed,r11,2
    bgt alias_observed,r11,3
    refvalid r20,r21
    brf alias_failed,r20
    load r20,100
    minlinkattr1 r18,r0,r20,0
    mkref r24,r18
    unlink r18
    linkref r18,r21
    refsame r20,r18,r24
    unlink r18
    brf alias_failed,r20
    bne alias_observed,r11,3
    refvalid r20,r22
    brf alias_failed,r20
    mkref r24,r16
    refsame r20,r22,r24
    brf alias_failed,r20
    refvalid r20,r25
    brt alias_failed,r20
alias_observed:""")
    return insert_before(source, "bctp lb_[0-9a-f]+,r11", """    blt alias_done,r11,2
    bgt alias_done,r11,3
    refvalid r20,r21
    brt alias_failed,r20
    load r20,1
    minlinkattr1 r18,r0,r20,0
    mkref r24,r18
    unlink r18
    refsame r20,r23,r24
    brf alias_failed,r20
    bne alias_checked,r11,3
    move r19,r16
alias_checked:
    say "aliases checked"
    br alias_done
alias_failed:
    signal "FAILURE","Bounce reference lifetime changed"
    ret -1
alias_done:""")


def make_probe(assembler, canonical, root, env, variant="fields", event_sites=None):
    # rxdas puts global class declarations after the imported procedure.
    # Reorder these directives to match the compiler's accepted RXAS grammar.
    intro, body = canonical.split(".globals=0\n", 1)
    autoload = '.meta "rxfnsb.intabs"=".autoload" "library"\n'
    imported, body = body.split(autoload, 1)
    class_metadata, program = body.split("\nmain()", 1)
    source = intro + class_metadata + "\n.globals=0\n\nmain()" + program

    declaration = f"{RUN}() .locals=17"
    require(source.count(declaration) == 1, "Unexpected Bounce caller frame")
    prefix, _, caller = source.partition(declaration + "\n")
    locals_count = 26 if variant == "lifetimes" else 21

    # Prime the actual library intabs before any hot entry. The fused path
    # borrows a recycled frame and leaves first allocation to the VM.
    setup = "    load r20,-1\n    call1 r19,rxfnsb.intabs(),r20"
    if variant == "signal":
        # Give ball 2 its identity before the first native trip so there is
        # a direct reference bind to observe at the following poll.
        setup += '''
    load r20,2
    minlinkattr1 r18,r0,r20,0
    mkref r19,r18
    unlink r18
    endlife r19
    sigcall observe_bounce_signal(),"POSIX_USR1"'''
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
    caller = insert_before(caller, "load r1,0", setup)
    if variant == "lifetimes":
        caller = add_lifetime_probe(caller)
    caller = insert_before(caller, "unlink r7", """    icopy r20,r1
    itos r20
    sayx "sweep "
    say r20""", labeled=True)
    caller = insert_before(caller, "ret r1", f"""    load r17,1
bounce_probe_fields:
    linkattr1 r18,r0,r17
    sayx "ball"
{show_fields('r18', 'r19', 'r20')}
    say ""
    unlink r18
    inc r17
    ble bounce_probe_fields,r17,100""")
    source = prefix + f"{RUN}() .locals={locals_count}\n" + caller
    if variant == "signal":
        collision, bounce_ret, abs_argument = event_sites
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
    beq watch_child,r1,{collision}
    bne watch_caller,r1,{bounce_ret}
{show_parent_integer(0)}
watch_child:
    load r5,10
    metalinkpreg r6,r5
    br watch_fields
watch_caller:
{show_parent_integer(16)}
{show_parent_integer(1)}
    load r5,6
    metalinkpreg r3,r5
    linkref r6,r3
watch_fields:
{show_fields('r6', 'r3', 'r4')}
    say ""
    ret 0
watch_abs:
    load r5,{abs_argument}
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


def check_direct(row):
    iterations = int(row["native_iterations"])
    require(int(row["fused_direct_mkref"]) >= iterations - 100, row)
    require(int(row["fused_direct_ret"]) >= iterations - 1, row)


def check_fixture(root, env, args, canonical):
    assembler, _, stock, jit, image, library = args
    header = opcode_pc(procedure_listing(canonical, RUN), "igt r13,r8,r12")
    command = [image, library, "-a", "1"]
    reference = execute([stock, *command], env)
    require(reference.returncode == 0 and not reference.stderr and
            "repetitions=1 result=1331" in reference.stdout and
            "PASS: AWFY Bounce" in reference.stdout, reference)
    profile = root / "canonical.csv"
    same_execution(reference, execute([jit, *command], settings(env, profile, direct=None)))
    control = sweep_site(profile, header)
    check_native_motion(control)
    require(control["fused_direct_mkref"] == control["fused_direct_ret"] == "0", control)
    profile = root / "canonical-direct.csv"
    same_execution(reference, execute([jit, *command], settings(env, profile)))
    row = sweep_site(profile, header)
    check_native_motion(row)
    check_direct(row)

    probe = make_probe(assembler, canonical, root, env)
    command[0] = probe
    reference = execute([stock, *command], env)
    require(reference.returncode == 0 and not reference.stderr, reference)
    check_fields(reference.stdout)
    profile = root / "fields.csv"
    same_execution(reference, execute([jit, *command], settings(env, profile)))
    fields = sweep_site(profile)
    check_native_motion(fields)
    check_direct(fields)

    command[0] = make_probe(assembler, canonical, root, env, "lifetimes")
    reference = execute([stock, *command], env)
    require(reference.returncode == 0 and not reference.stderr, reference)
    check_fields(reference.stdout)
    require(reference.stdout.splitlines().count("aliases checked") == 2, reference.stdout)
    profile = root / "lifetimes.csv"
    same_execution(reference, execute([jit, *command], settings(env, profile)))
    lifetimes = sweep_site(profile)
    check_direct(lifetimes)
    # A logical RET clears active children but retains storage capacity and
    # the caller's reference identity. All 100 returns in sweep 3 leave the
    # native region until the observer moves the owned storage out of r16.
    owned_returns = 100
    third_sweep_collisions = expected_result()[-48]
    require(lifetimes["fused_sweep_completed"] == fields["fused_sweep_completed"] and
            lifetimes["interrupts"] == "0" and
            int(lifetimes["native_iterations"]) == int(fields["native_iterations"]) - owned_returns and
            int(lifetimes["fused_collided_balls"]) ==
            int(fields["fused_collided_balls"]) - third_sweep_collisions, (fields, lifetimes))
    for op, extra in (("mkref", 2), ("ret", owned_returns)):
        key = f"fused_direct_{op}_fallback"
        require(int(lifetimes[key]) == int(fields[key]) + extra, (fields, lifetimes))
    for key in ("guards", "fused_frame_materializations"):
        require(int(lifetimes[key]) == int(fields[key]) + owned_returns, (fields, lifetimes))

    command[0] = make_probe(assembler, canonical, root, env, "overflow")
    reference = execute([stock, *command], env)
    require(reference.returncode != 0 and
            "INTABS cannot represent abs(INT64_MIN)" in reference.stderr, reference)
    profile = root / "overflow.csv"
    same_execution(reference, execute([jit, *command], settings(env, profile)))
    row = sweep_site(profile)
    require(row["fused_sweep_abs_exits"] == "1" and
            int(row["fused_frame_materializations"]) >= 2, row)


def opcode(listing, instruction):
    matches = list(re.finditer(opcode_pattern(instruction), listing, re.MULTILINE))
    require(len(matches) == 1, (instruction, matches))
    return matches[0]


def opcode_pc(listing, instruction):
    return int(opcode(listing, instruction)["pc"], 16)


def general_options(env, profile):
    return dict(env, CREXX_RXVM_JIT="general", CREXX_RXVM_JIT_GENERAL_DIRECT="1",
                CREXX_RXVM_JIT_HOT_THRESHOLD="1", CREXX_RXVM_JIT_PROFILE=str(profile))


def general_call_site(profile, procedure, header=None):
    with profile.open(newline="") as stream:
        rows = [r for r in csv.DictReader(stream)
                if r["procedure"] == procedure and r["compiled"] == "1"
                and int(r["general_calls"]) and (header is None or int(r["header_pc"]) == header)]
    require(rows, f"No compiled call site for {procedure} in {profile.read_text()}")
    return max(rows, key=lambda r: int(r["general_calls"]))


def check_general(root, env, args, canonical):
    assembler, _, stock, jit, image, library = args
    header = opcode_pc(procedure_listing(canonical, RUN), "igt r13,r8,r12")
    # A countdown around a persistent receiver exercises two distinct RETs.
    # The independent oracle checks the returned sum and an alias write.
    fixture = Path(__file__).with_name("general_call.rxas")
    countdown = root / "countdown.rxbin"
    assembled = execute([assembler, "-n", "-o", countdown, fixture], env)
    require(assembled.returncode == 0, assembled.stderr)
    reference = execute([stock, countdown], env)
    require((reference.returncode, reference.stdout, reference.stderr) ==
            (0, "PASS: six calls, sum 33, original field 6, alias 77\n", ""), reference)
    for warm in ("0", "1"):
        profile = root / f"countdown-{warm}.csv"
        options = dict(general_options(env, profile), CREXX_RXVM_JIT_GENERAL_WARM_CALL1=warm)
        same_execution(reference, execute([jit, countdown], options))
        row = general_call_site(profile, "main")
        require(int(row["general_calls"]) == int(row["general_returns"]) == 5 and
                int(row["general_max_iterations"]) >= 4 and
                row["general_reactivation_clean_frames"] == "1" and
                row["general_warm_call1_hits"] == ("4" if warm == "1" else "0"), row)

    # The shared reserved child leaves an aliased slot and a modified a0
    # on return. The next activation must restore both before its first read.
    reset_fixture = fixture.with_name("general_frame_reset.rxas")
    program = root / "frame-reset.rxbin"
    assembled = execute([assembler, "-n", "-o", program, reset_fixture], env)
    require(assembled.returncode == 0, assembled.stderr)
    baseline = execute([stock, program], env)
    require((baseline.returncode, baseline.stdout, baseline.stderr) ==
            (0, "PASS: twelve argument counts, receiver field 40\n", ""), baseline)
    for reactivation in ("0", "1"):
        profile = root / f"frame-reset-{reactivation}.csv"
        options = dict(general_options(env, profile), CREXX_RXVM_JIT_GENERAL_REACTIVATE=reactivation)
        same_execution(baseline, execute([jit, program], options))
        row = general_call_site(profile, "main")
        require(int(row["general_calls"]) == int(row["general_returns"]) == 10, row)
        require(row["general_reactivation_clean_frames"] == "0" and
                row["general_reactivation_partial_frames"] == ("2" if reactivation == "1" else "0") and
                row["general_reactivation_full_frames"] == ("0" if reactivation == "1" else "2") and
                row["general_warm_call1_hits"] == "0", row)

    # Clean return mappings make both call sites eligible. Alternating them
    # still changes the return PC of their one shared reserved frame.
    alternating = root / "alternating.rxas"
    alternating.write_text(reset_fixture.read_text().replace("    ret r1\n", """    swap r0,r1
    unlink r1
    ret r0
"""))
    program = alternating.with_suffix(".rxbin")
    assembled = execute([assembler, "-n", "-o", program, alternating], env)
    require(assembled.returncode == 0, assembled.stderr)
    same_execution(baseline, execute([stock, program], env))
    profile = root / "alternating.csv"
    same_execution(baseline, execute([jit, program], general_options(env, profile)))
    row = general_call_site(profile, "main")
    require(int(row["general_calls"]) == int(row["general_returns"]) == 10 and
            row["general_reactivation_clean_frames"] == "2" and row["general_warm_call1_hits"] == "0", row)

    # CALL4 and CALL1 share a frame with changing a0 and aliased arguments.
    # Void RET leaves the result registers untouched. Value RET must retain
    # the scalar source for the following activation of the same frame.
    fixed_fixture = fixture.with_name("general_fixed_call.rxas")
    program = root / "fixed-call.rxbin"
    assembled = execute([assembler, "-n", "-o", program, fixed_fixture], env)
    require(assembled.returncode == 0, assembled.stderr)
    expected = execute([stock, program], env)
    require((expected.returncode, expected.stdout, expected.stderr) ==
            (0, "PASS: fixed call arguments, aliases, void returns and preserved result source\n", ""),
            expected)
    for reactivation in ("0", "1"):
        profile = root / f"fixed-call-{reactivation}.csv"
        options = dict(general_options(env, profile), CREXX_RXVM_JIT_GENERAL_REACTIVATE=reactivation)
        same_execution(expected, execute([jit, program], options))
        row = general_call_site(profile, "main")
        require(int(row["general_calls"]) == int(row["general_returns"]) == 15, row)

    # A competing predecessor sets a different count and swaps the window.
    # The guarded CALL exits before binding a frame and resumes those slots.
    counted_fixture = fixture.with_name("general_counted_call.rxas")
    program = root / "counted-call.rxbin"
    assembled = execute([assembler, "-n", "-o", program, counted_fixture], env)
    require(assembled.returncode == 0, assembled.stderr)
    expected = execute([stock, program], env)
    require((expected.returncode, expected.stdout, expected.stderr) ==
            (0, "PASS: changing counted call and swapped argument window\n", ""), expected)
    profile = root / "counted-call.csv"
    same_execution(expected, execute([jit, program], general_options(env, profile)))
    row = general_call_site(profile, "main")
    require(row["general_call_guards"] == "1" and
            row["general_calls"] == row["general_returns"] == "4", row)

    # On the third trip the child delegates the same update to itself once.
    # The compiler must leave at that CALL with the real receiver and frame.
    recursive = root / "recursive.rxas"
    source = fixture.read_text().replace(".globals=0", ".globals=1").replace(
        "    load r0,1", "    load g0,0\n    load r0,1", 1).replace(
        "    iadd r1,r0,1", """    bne advance,r0,2
    brt advance,g0
    load g0,1
    call1 r3,update(),a1
    ret r3
advance:
    iadd r1,r0,1""")
    recursive.write_text(source)
    program = recursive.with_suffix(".rxbin")
    assembled = execute([assembler, "-n", "-o", program, recursive], env)
    require(assembled.returncode == 0, assembled.stderr)
    same_execution(reference, execute([stock, program], env))
    profile = root / "recursive.csv"
    same_execution(reference, execute([jit, program], general_options(env, profile)))
    row = general_call_site(profile, "main")
    require("recursive-call-target" in row["general_call_refusals_by_pc"] and
            int(row["general_calls"]) > int(row["general_returns"]), row)

    # Either arm can reach the latch. Expanding the called arm exhausts
    # the node budget; the original same-frame path must still compile.
    wide = root / "budget.rxas"
    wide.write_text(".globals=0\nmain() .locals=5\n    load r0,3\n    load r1,1\n"
                    "    load r2,0\nhead:\n    brf common,r1\n"
                    "    call1 r3,wide(),r1\ncommon:\n" + "    inc r2\n" * 100 +
                    "    dec r0\n    bgt head,r0,0\n    bne failed,r2,300\n"
                    '    say "budget sum 300"\n    ret 0\nfailed:\n    ret 1\n'
                    "wide() .locals=1\n    icopy r0,a1\n" + "    inc r0\n" * 220 +
                    "    ret r0\n")
    program = wide.with_suffix(".rxbin")
    assembled = execute([assembler, "-n", "-o", program, wide], env)
    require(assembled.returncode == 0, assembled.stderr)
    baseline = execute([stock, program], env)
    require((baseline.returncode, baseline.stdout, baseline.stderr) == (0, "budget sum 300\n", ""), baseline)
    profile = root / "budget.csv"
    same_execution(baseline, execute([jit, program], general_options(env, profile)))
    with profile.open(newline="") as stream:
        require(any(r["compiled"] == "1" and r["general_budget_retry_pc"]
                    and r["general_calls"] == "0" for r in csv.DictReader(stream)),
                "expected a same-frame compilation after exceeding the cross-call node budget")

    for variant in ("canonical", "lifetimes", "overflow"):
        program = image if variant == "canonical" else make_probe(assembler, canonical, root, env, variant)
        command = [program, library, "-a", "1"]
        reference = execute([stock, *command], env)
        if variant == "overflow":
            require(reference.returncode != 0 and "abs(INT64_MIN)" in reference.stderr, reference)
        else:
            require(reference.returncode == 0 and not reference.stderr and
                    "repetitions=1 result=1331" in reference.stdout, reference)
            if variant == "lifetimes":
                check_fields(reference.stdout)
                require(reference.stdout.splitlines().count("aliases checked") == 2, reference.stdout)
        profile = root / f"{variant}.csv"
        same_execution(reference, execute([jit, *command], general_options(env, profile)))
        row = general_call_site(profile, RUN, header if variant == "canonical" else None)
        if variant != "overflow":
            # Surface calls that merely exit back to the interpreter on collision.
            require(int(row["general_nested_returns"]) > 1000 and
                    int(row["general_returns"]) - int(row["general_nested_returns"]) >= 4800 and
                    int(row["general_max_iterations"]) >= 90, row)


def check_signal(root, env, args, canonical, general=False):
    from async_signal import with_signal

    assembler, disassembler, _, jit, _, library = args
    method = procedure_listing(canonical, BOUNCE)
    # The two zero clamps occur in x, then y, order.
    clamps = list(re.finditer(opcode_pattern("load r5,0"), method, re.MULTILINE))
    require(len(clamps) == 2, clamps)
    collision = int(clamps[0]["pc"], 16)
    bounce_ret = opcode_pc(method, "ret r0")
    lib_listing = subprocess.run([disassembler, library], env=env, capture_output=True,
                                 encoding="utf-8", errors="surrogateescape", timeout=30)
    require(lib_listing.returncode == 0, lib_listing.stderr)
    intabs = procedure_listing(lib_listing.stdout, "intabs")
    subtract = opcode(intabs, r"isub r\d+,(?:r\d+|0),a1 /\* aka r(?P<argument>\d+) \*/")
    abs_subtract = int(subtract["pc"], 16)
    probe = make_probe(assembler, canonical, root, env, "signal",
                       (collision, bounce_ret, int(subtract["argument"])))
    listing = execute([disassembler, probe], env)
    require(listing.returncode == 0, listing.stderr)
    after_mkref = opcode_pc(listing.stdout, "unlink r14")
    after_ret = opcode_pc(listing.stdout, "brf lb_[0-9a-f]+,r16")
    cases = (
        ("reference", after_mkref, 2, "bounce_signal", (0, 0, 40, 445, -104, 97), 0),
        ("collision", collision, 1, "bounce_signal", (-64, 542, -104, 97), 1),
        ("nested", abs_subtract, 2, "intabs", (-104,), 2),
        ("before-return", bounce_ret, 2, "bounce_signal", (1, 0, 500, 104, -97), 1),
        ("after-return", after_ret, 2, "bounce_signal", (1, 0, 0, 500, 104, -97), 0),
    )
    if general:
        # Ball 1 runs in the interpreter, ball 2 binds the CALL1 frame and
        # ball 3 reactivates it. Its initial (224,193) advances by (-16,-11).
        cases += (("warm-return", bounce_ret, 3, "bounce_signal", (0, 208, 182, -16, -11), 1),)
    for name, pc, interpreted_visits, module, fields, depth in cases:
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
        options = general_options(env, profile) if general else settings(env, profile)
        if name == "nested":
            # An inherited fused-mode polling option must not relax this tier.
            options["CREXX_RXVM_JIT_POLL"] = "header"
        observed = with_signal(jit, probe, options, native=True,
                               pc=pc, visits=2 if name == "warm-return" else 1, args=arguments)
        require(observed == reference, (reference, observed))
        if general:
            row = general_call_site(profile, RUN)
            require(row["interrupts"] == "1", row)
            if name == "warm-return":
                require(int(row["general_warm_call1_hits"]) > 0, row)
            continue
        row = sweep_site(profile)
        materialized = int(row["fused_frame_materializations"])
        require(row["interrupts"] == "1" and (materialized >= depth if depth else materialized == 0) and
                int(row["fused_sweep_abs_exits"]) == int(name == "nested"), row)
        if name == "reference":
            require(int(row["fused_direct_mkref"]) > 0, row)
        elif name == "after-return":
            require(int(row["fused_direct_ret"]) > 0, row)


def main():
    kind, assembler, disassembler, stock, jit, image, library = sys.argv[1:]
    env = {key: value for key, value in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    canonical = execute([disassembler, image], env)
    require(canonical.returncode == 0, canonical.stderr)
    args = assembler, disassembler, stock, jit, image, library
    with tempfile.TemporaryDirectory(prefix="rxvm bounce sweep ") as directory:
        if kind == "general-signal":
            check_signal(Path(directory), env, args, canonical.stdout, general=True)
        else:
            check = {"fixture": check_fixture, "signal": check_signal, "general": check_general}[kind]
            check(Path(directory), env, args, canonical.stdout)


if __name__ == "__main__":
    main()
