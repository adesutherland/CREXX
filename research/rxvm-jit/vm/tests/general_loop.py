"""Check CFG-based native execution, using unchanged programs on the stock VM."""

import csv
import os
from pathlib import Path
import re
import sys
import tempfile

from hot_signals import execute, require, same_execution


HEADER, CONVERT, INTEGER_HEADER = 39, 77, 132
PASS = "PASS: mixed loop retired six decimal updates and integer sum is 28\n"
EXPECTED = f"conversion origin={CONVERT}\n{PASS}"


def settings(env, profile, cache="1"):
    return dict(env, CREXX_RXVM_JIT="general", CREXX_RXVM_JIT_HOT_THRESHOLD="1",
                CREXX_RXVM_JIT_REJECT_CACHE=cache, CREXX_RXVM_JIT_PROFILE=str(profile))


def rows(path):
    with path.open(newline="", encoding="utf-8") as stream:
        return list(csv.DictReader(stream))


def site(profile, header, procedure):
    matches = [r for r in rows(profile) if r["region_kind"] == "general-loop"
               and r["header_pc"] == str(header) and r["procedure"] == procedure]
    require(len(matches) == 1, matches)
    return matches[0]


def assemble(assembler, source, image, env):
    result = execute([assembler, "-n", "-o", image, source], env)
    require(result.returncode == 0, result)


def check_fixture(root, env, args, asynchronous):
    assembler, stock, jit = args
    source = Path(__file__).with_suffix(".rxas")
    image = root / "original.rxbin"
    assemble(assembler, source, image, env)
    if asynchronous:
        from async_signal import with_signal
        # The first interpreted trip supplies the hot backedge. SIGUSR1 is
        # delivered before the second STOD, after the second DADD and IADD.
        path = root / "signal.csv"
        expected = (0, f"external origin={CONVERT} iteration=2\n" + EXPECTED, "")
        reference = with_signal(jit, image, env, native=False, pc=CONVERT, visits=2)
        require(reference == expected, reference)
        result = with_signal(jit, image, settings(env, path), native=True, pc=CONVERT, visits=1)
        require(result == expected, result)
        row = site(path, HEADER, "main")
        require(row["interrupts"] == row["signals"] == "1", row)

        # Deliver SIGUSR1 in the interpreter poll after the first taken
        # backedge. A handled event discards that request, so native work
        # starts on trip three. An already-pending, ignored event retains
        # it for trip two even though SIGIGNORE now also sets host SIG_IGN.
        path = root / "request-interrupted.csv"
        expected = (0, f"external origin={HEADER} iteration=1\n" + EXPECTED, "")
        reference = with_signal(jit, image, env, native=False, pc=HEADER, visits=2)
        require(reference == expected, reference)
        result = with_signal(jit, image, settings(env, path), native=False,
                             pc=HEADER, visits=2)
        require(result == expected, result)
        row = site(path, HEADER, "main")
        require(row["signals"] == "1" and row["interrupts"] == "0" and
                row["native_iterations"] == "2", row)

        altered = root / "ignored-signal.rxas"
        altered.write_text(source.read_text().replace(
            '    sigcall on_interrupt(),"POSIX_USR1"', '    sigignore "POSIX_USR1"'))
        image = root / "ignored-signal.rxbin"
        assemble(assembler, altered, image, env)
        header, convert = HEADER - 1, CONVERT - 1
        path = root / "request-ignored.csv"
        expected = (0, f"conversion origin={convert}\n{PASS}", "")
        reference = with_signal(jit, image, env, native=False, pc=header, visits=2,
                                pending_only=True)
        require(reference == expected, reference)
        result = with_signal(jit, image, settings(env, path), native=False,
                             pc=header, visits=2, pending_only=True)
        require(result == expected, result)
        row = site(path, header, "main")
        require(row["signals"] == "1" and row["interrupts"] == "0" and
                row["native_iterations"] == "3", row)

        # SIGBR selects the loop header. The ordinary VM executes that IADD
        # before attending the other pending signal at its successor.
        altered = root / "queued-signals.rxas"
        altered.write_text(source.read_text().replace(
            '    sigcall on_interrupt(),"POSIX_USR1"',
            '    sigbr head,"POSIX_USR1"\n    sigcall on_interrupt(),"POSIX_USR2"'))
        image = root / "queued-signals.rxbin"
        assemble(assembler, altered, image, env)
        header, convert = HEADER + 3, CONVERT + 3
        expected = (0, f"external origin={header + 4} iteration=3\n"
                       f"conversion origin={convert}\n{PASS}", "")
        reference = with_signal(jit, image, env, native=False, pc=convert, visits=2, both=True)
        require(reference == expected, reference)
        path = root / "queued-signals.csv"
        result = with_signal(jit, image, settings(env, path), native=True, pc=convert,
                             visits=1, both=True)
        require(result == expected, result)
        row = site(path, header, "main")
        require(row["interrupts"] == "1" and int(row["general_installations"]) > 1, row)
        return

    reference = execute([stock, image], env)
    require((reference.returncode, reference.stdout, reference.stderr) == (0, EXPECTED, ""), reference)
    path = root / "native.csv"
    same_execution(reference, execute([jit, image], settings(env, path)))
    row = site(path, HEADER, "main")
    require(row["compiled"] == row["signals"] == "1" and row["entries"] == row["exits"], row)
    require(int(row["general_helper_operations"]) > 0 and int(row["general_direct_operations"]) > 0
            and int(row["general_multi_iteration_entries"]) >= 1, row)
    row = site(path, INTEGER_HEADER, "triangular")
    require(row["compiled"] == "1" and int(row["general_max_iterations"]) >= 5
            and row["general_helper_operations"] == "0", row)

    # An untaken edge into the middle must still invalidate the single-entry proof.
    altered = root / "external.rxas"
    altered.write_text(source.read_text().replace("\nhead:\n", "\n    brt convert,r1\nhead:\n"))
    image = root / "external.rxbin"
    assemble(assembler, altered, image, env)
    reference = execute([stock, image], env)
    require(reference.returncode == 0 and reference.stdout.endswith(PASS), reference)
    for cache in ("0", "1"):
        path = root / f"rejected-{cache}.csv"
        same_execution(reference, execute([jit, image], settings(env, path, cache)))
        row = site(path, HEADER + 3, "main")
        require(row["decision"] == "refused" and row["entries"] == "0"
                and int(row["taken_backedges"]) == 5, row)
        # Also exercise the actual fast unprofiled rejection path.
        options = settings(env, path, cache)
        del options["CREXX_RXVM_JIT_PROFILE"]
        same_execution(reference, execute([jit, image], options))


def check_attribute_unlink(root, env, args):
    assembler, stock, jit = args
    source = Path(__file__).with_name("general_attribute_unlink.rxas")
    image = root / "attribute-unlink.rxbin"
    assemble(assembler, source, image, env)
    reference = execute([stock, image], env)
    expected = (0, "PASS: attribute count, aliased integer stores and branch unlink\n", "")
    require((reference.returncode, reference.stdout, reference.stderr) == expected, reference)
    profile = root / "attribute-unlink.csv"
    options = dict(settings(env, profile), CREXX_RXVM_JIT_GENERAL_CALLS="1")
    same_execution(reference, execute([jit, image], options))
    sites = [row for row in rows(profile) if row["procedure"] == "main"
             and row["region_kind"] == "general-loop"]
    require(len(sites) == 1, sites)
    row = sites[0]
    require(row["compiled"] == "1" and row["native_iterations"] == "3"
            and row["entries"] == row["exits"] == "1"
            and row["general_helper_operations"] == "0"
            and row["guards"] == row["signals"] == row["interrupts"] == "0", row)


def check_word(root, env, args):
    assembler, stock, jit = args
    source = Path(__file__).with_name("general_word.rxas")
    image = root / "word.rxbin"
    assemble(assembler, source, image, env)
    header, latch = 52, 93
    expected = (0, "PASS: word scan with borrowed arguments and a short activation\n", "")
    reference = execute([stock, image], env)
    require((reference.returncode, reference.stdout, reference.stderr) == expected, reference)
    profile = root / "word.csv"
    same_execution(reference, execute([jit, image], settings(env, profile)))
    row = site(profile, header, "measure")
    require(row["latch_pc"] == str(latch) and row["compiled"] == "1"
            and row["entries"] == row["exits"] == "2" and row["native_iterations"] == "5"
            and row["general_helper_operations"] == "14" and int(row["runtime_guards"]) > 0,
            row)

    # A cold edge to the interior defeats dominance even on this same scan.
    altered = root / "word-interior-entry.rxas"
    altered.write_text(source.read_text().replace("\nhead:\n", "\n    beq advance,a0,99\nhead:\n"))
    assemble(assembler, altered, image, env)
    same_execution(reference, execute([stock, image], env))
    profile = root / "word-refused.csv"
    same_execution(reference, execute([jit, image], settings(env, profile)))
    row = site(profile, header + 4, "measure")
    require(row["reason"] == "external-interior-entry" and row["entries"] == "0"
            and row["blocked_target_pc"] == str(latch + 4), row)


def rexxcps_loop_pcs(listing, source_start, header_opcode, latch_opcode):
    # Source metadata identifies the clause that owns the labeled header.
    # Read both word PCs from the exact image used in the comparison.
    source_line = ""
    headers = []
    for line in listing.splitlines():
        if line.lstrip().startswith(".srcstep "):
            source_line = line
        if source_start not in source_line:
            continue
        match = re.match(rf"^(lb_[0-9a-f]+):\s+{header_opcode}\s+.*\* 0x([0-9a-f]+):", line)
        if match:
            headers.append(match.groups())
    require(len(headers) == 1, (source_start, headers))
    label, header = headers[0]
    latches = re.findall(rf"^(?:lb_[0-9a-f]+:)?\s+{latch_opcode} {label}(?:,|\s).*\* 0x([0-9a-f]+):",
                         listing, re.MULTILINE)
    backward = [int(pc, 16) for pc in latches if int(pc, 16) > int(header, 16)]
    require(len(backward) == 1, (label, backward))
    return int(header, 16), backward[0]


def check_rexxcps(root, env, args):
    stock, jit, disassembler, image, library = args
    listing = execute([disassembler, image], env)
    require(listing.returncode == 0, listing)
    outer = rexxcps_loop_pcs(listing.stdout, "do lvar = 1 to 14", "igt", "bctp")
    decimal = rexxcps_loop_pcs(listing.stdout, "do j = classic_one_point_one to", "dgt", "br")
    require(outer[0] < decimal[0] < decimal[1] < outer[1], (outer, decimal))
    path = root / "cps.csv"
    for vm, options in [(stock, env), (jit, dict(env, CREXX_RXVM_JIT="general",
                                                 CREXX_RXVM_JIT_PROFILE=str(path)))]:
        result = execute([vm, image, library], options)
        require(result.returncode == 0 and "PASS: RexxCPS" in result.stdout
                and "contract=canonical-default" in result.stdout and "Failed" not in result.stdout,
                result)
    row = site(path, decimal[0], "main")
    require(row["latch_pc"] == str(decimal[1]) and row["compiled"] == "1"
            and int(row["entries"]) > 0 and row["entries"] == row["exits"]
            and int(row["general_direct_operations"]) > 0 and int(row["general_helper_operations"]) > 0,
            row)
    # Both body trips of each subsequent invocation use the prepared header.
    require(int(row["general_installations"]) == 1 and row["general_max_iterations"] == "2"
            and int(row["general_multi_iteration_entries"]) > 0, row)
    # The enclosing loop includes the decimal loop, a four-argument CALL
    # and its void return, and the caller's string parse through its own latch.
    row = site(path, outer[0], "main")
    trips = int(row["native_iterations"])
    require(row["latch_pc"] == str(outer[1]) and row["compiled"] == "1"
            and row["entries"] == row["exits"] and row["general_max_iterations"] == "14"
            and row["guards"] == row["signals"] == row["interrupts"] == "0"
            and int(row["general_multi_iteration_entries"]) > 0
            and int(row["general_calls"]) == int(row["general_returns"]) == 3 * trips,
            row)


def check_nulln(root, env, args, asynchronous):
    assembler, stock, jit = args
    # Canonical word addresses in the unoptimized general_nulln.rxas fixture.
    header, two, after_two, four, three = 95, 110, 113, 122, 127
    passed = "PASS: NULLN cleared aliased values and preserved storage identity\n"
    image = root / "nulln.rxbin"
    assemble(assembler, Path(__file__).with_name("general_nulln.rxas"), image, env)

    def check_profile(path, helpers, interrupted=None):
        row = site(path, header, "measure")
        exits = set(row["general_exits_by_pc"].split("|"))
        require(row["compiled"] == row["general_installations"] == "1" and row["guards"] == "2"
                and row["entries"] == row["exits"] and row["signals"] == "0"
                and {f"helper-guard@{two}=1", f"helper-guard@{four}=1"} <= exits, row)
        require(row["general_helper_nodes"] == "3"
                and row["general_helper_operations"] == str(helpers), row)
        require(row["interrupts"] == str(int(interrupted is not None)), row)
        if interrupted is not None:
            require(f"poll@{interrupted}=1" in exits, row)

    # Four calls of four trips. The warm-up trip and two-register guard each
    # skip all three native helpers. The four-register guard skips the last two.
    native_helpers = 4 * 4 * 3 - 3 - 3 - 2

    if asynchronous:
        from async_signal import with_signal

        # Observe the live frame before and after each reset on the second
        # trip, and count the remaining helpers retired by the interpreter.
        for pc, first, second, skipped in ((two, 17, 67, 3), (after_two, 0, 0, 2),
                                           (four, 17, 0, 2), (three, 0, 0, 1)):
            path = root / f"nulln-signal-{pc}.csv"
            expected = (0, f"external origin={pc} first={first} second={second}\n" + passed, "")
            reference = with_signal(jit, image, env, native=False, pc=pc, visits=2)
            observed = with_signal(jit, image, settings(env, path), native=True, pc=pc, visits=1)
            require(reference == expected, reference)
            require(observed == expected, observed)
            check_profile(path, native_helpers - skipped, pc)

        # On the fourth call the second operand has an active attribute.
        # Observe both original values at interpreter dispatch after the guard.
        path = root / "nulln-guard-signal.csv"
        expected = (0, f"external origin={two} first=17 second=67\n" + passed, "")
        reference = with_signal(jit, image, env, native=False, pc=two, visits=13)
        observed = with_signal(jit, image, settings(env, path), native=False, pc=two, visits=2)
        require(reference == expected, reference)
        require(observed == expected, observed)
        check_profile(path, native_helpers)
        return

    reference = execute([stock, image], env)
    require((reference.returncode, reference.stdout, reference.stderr) == (0, passed, ""), reference)
    path = root / "nulln-native.csv"
    same_execution(reference, execute([jit, image], settings(env, path)))
    check_profile(path, native_helpers)

    path = root / "nulln-disabled.csv"
    control = dict(settings(env, path), CREXX_RXVM_JIT_GENERAL_NULLN="0")
    same_execution(reference, execute([jit, image], control))
    row = site(path, header, "measure")
    require(row["decision"] == "refused" and row["reason"] == "unsupported-cycle"
            and row["blocked_target_pc"] == str(two) and row["entries"] == "0", row)


def main():
    kind, *args = sys.argv[1:]
    env = {k: v for k, v in os.environ.items() if not k.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory(prefix="rxvm general ") as folder:
        if kind == "cps":
            check_rexxcps(Path(folder), env, args)
        elif kind == "attribute-unlink":
            check_attribute_unlink(Path(folder), env, args)
        elif kind in ("nulln", "nulln-signal"):
            check_nulln(Path(folder), env, args, kind == "nulln-signal")
        else:
            check_fixture(Path(folder), env, args, kind == "signal")
            if kind == "fixture":
                check_word(Path(folder), env, args)


if __name__ == "__main__":
    main()
