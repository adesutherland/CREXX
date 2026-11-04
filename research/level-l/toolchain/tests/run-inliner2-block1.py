#!/usr/bin/env python3
"""Independent normal-call interaction panel for inliner2 Block 1."""

import argparse
from contextlib import contextmanager
from pathlib import Path
import re
import runpy
from subprocess import TimeoutExpired
import sys
from tempfile import TemporaryDirectory


support = runpy.run_path(str(Path(__file__).with_name("run-inliner2-scalar.py")))
checked = support["checked"]
opcodes = support["opcodes"]
procedures = support["procedures"]
CALL = re.compile(r"(?:d?call\d*|[a-z]+call)")
SUCCESSES = (
    ("alias", 1),
    ("counted", 1),
    ("empty", 1),
    ("fused-flags", 1),
    ("fused-swap", 1),
    ("returns", 1),
    ("global-link", 1),
    ("compound-unlink", 1),
    ("borrowed-entry", 1),
    ("cold-formal", 1),
    ("nested", 2),
    ("argument-selector", 2),
    ("affine-prefix", 1),
    ("dirty-entry", 1),
    ("scattered-child", 2),
)
CHILDREN = ("valid-count", "root-tail", "root-tail-local-result")
RETAINED_REASONS = {
    "dynamic-tail": ("inliner2.call.window.outward.permutation.pending",),
    "outward-window": ("inliner2.call.window.outward.permutation.pending",),
}
PANEL_NAMES = tuple(name for name, _ in SUCCESSES) + CHILDREN + ("defined-copy",) + tuple(RETAINED_REASONS) + ("retained-context",)
CORE_NAMES = (
    "alias", "counted", "fused-swap", "returns", "scattered-child",
    "root-tail", "retained-context",
)


def root_tail_structure(text, cleanup=False):
    """Review against independently handwritten root-tail.expected.rxas.

    Fresh register allocation is allowed before the shared cleanup pass. Plain
    argument aliases must not manufacture owned reference-lifetime duties.
    """
    forward = re.search(r"(?m)^root_tail_forward\(\)", text)
    assert forward, "original forwarding procedure was removed"
    main_body = text[:forward.start()]
    operations = list(opcodes(main_body))
    assert not any(CALL.fullmatch(op) for op in operations), main_body
    assert "swap" not in operations, main_body
    assert "endlife" not in operations, "argument aliases created blanket reference cleanup"
    assert operations.count("getnumdgts") <= 1, "already-restored child gained an outer numeric save"
    assert operations.count("setnumdgts") <= 2, "already-restored child gained an outer numeric restore"
    frames = re.findall(r"(?m)^\.inlineframe\s+(\d+)\s+(\d+)\b", main_body)
    assert any(int(parent) > 0 for _, parent in frames), frames
    assert "linkarg" in operations, "the original unknown argument tail is still addressed"
    assert "beq" not in operations, "positive affine tails retained private-zero selector dispatch"
    if cleanup:
        # Complete root-tail.expected.rxas remains the independent target.
        # Direct a1 forwarding may improve its separate LINKARG-1 sequence.
        assert len(operations) <= 28, main_body
        assert operations.count("icopy") <= 3, main_body
        assert operations.count("unlink") == 1, main_body
        assert "copy" not in operations and "getnumdgts" not in operations, main_body
        locals_ = re.search(r"(?m)^main\(\)\s+\.locals=(\d+)", main_body)
        assert locals_ and int(locals_.group(1)) <= 5, main_body
        assert not re.search(r'(?m)^\.inlineexit\b[^\n]*"digits"', text), text


@contextmanager
def case(name, failures):
    try:
        yield
    except (AssertionError, TimeoutExpired) as failure:
        reason = f"{type(failure).__name__}: {failure}"
        failures.append((name, reason))
        print(f"INLINER2_BLOCK1|case={name}|failure={reason}", file=sys.stderr, flush=True)


def main():
    parser = argparse.ArgumentParser()
    for name in ("vm", "cli_image", "assembler", "linker", "fixtures"):
        parser.add_argument(name, type=Path)
    scope = parser.add_mutually_exclusive_group()
    scope.add_argument("--core", action="store_true", help="Run the fixed seven-case Block1 gate (default)")
    scope.add_argument("--full", action="store_true", help="Run the complete 21-case fixture bank")
    selection = parser.add_mutually_exclusive_group()
    selection.add_argument("--start", choices=PANEL_NAMES, help="Run this case and the remaining panel cases")
    selection.add_argument("--case", choices=PANEL_NAMES, help="Run only this case from the selected panel")
    parser.add_argument("--cleanup", action="store_true", help="Opt into shared target cleanup for this selected panel")
    args = parser.parse_args()
    panel = PANEL_NAMES if args.full else tuple(name for name in PANEL_NAMES if name in CORE_NAMES)
    if args.start and args.start not in panel:
        parser.error("--start case is outside the core panel; use --full for the complete fixture bank")
    if args.case and args.case not in panel:
        parser.error("--case is outside the core panel; use --full for the complete fixture bank")
    first = panel.index(args.start) if args.start else 0
    selected_names = {args.case} if args.case else set(panel[first:])
    failures = []

    def selected(name):
        return name in selected_names

    with TemporaryDirectory(prefix="inliner2-block1-") as scratch:
        work = Path(scratch)

        def rewrite(name, expected_expansions):
            source = args.fixtures / ("inliner2-" + name + ".rxas")
            output = work / (name + ".rxas")
            try:
                original = assemble(source, name + "-original")
                oracle = source.with_suffix(".stdout").read_text()
                arguments = ([], ["first", "middle", "last"]) if name.startswith("root-tail") else (None,)
                for values in arguments:
                    assert execute(original, values).stdout == oracle, (name, "original", values)
                command = [args.vm, args.cli_image, "-a", source, output]
                if args.cleanup:
                    command.append("--cleanup")
                result = checked(command)
            except AssertionError as failure:
                raise AssertionError(f"{name}: {failure}") from failure
            count = re.search(r"IN2[|]ok[|]expanded=(\d+)[|]", result.stderr)
            assert count and int(count.group(1)) == expected_expansions, (name, result.stderr)
            text = output.read_text()
            assert procedures(text) == procedures(source.read_text()), (name, "original procedure inventory changed")
            operations = list(opcodes(text))
            assert all(op not in {"inlenter", "inlenter2", "linkargv", "qglobbind"}
                       for op in operations), (name, operations)
            warnings = [line for line in result.stderr.splitlines()
                        if "LL_RXAS_ENTRY_READ:" in line]
            if name == "dirty-entry":
                assert len(warnings) == 1, warnings
                assert warnings[0].startswith(source.name + ":"), warnings
                assert "r0 component component.bit.0" in warnings[0], warnings
                assert warnings[0].endswith(" in dirty_entry"), warnings
            else:
                assert not warnings, (name, warnings)
            return source, output, result, text, operations

        def assemble(source, name):
            stem = work / (name + "-image")
            checked([args.assembler, "-n", "-o", stem, source])
            linked = work / (name + "-linked")
            checked([args.linker, "-s", "-o", linked, stem.with_suffix(".rxbin")])
            return linked.with_suffix(".rxbin")

        def execute(image, arguments=None, expected_exit=0):
            command = [args.vm, image]
            if arguments is not None:
                command.extend(["-a", *arguments])
            return checked(command, expected_exit=expected_exit)

        # These helpers contribute no retained real child. The empty clone
        # deliberately has no zero-width diagnostic frame/map.
        for name, count in SUCCESSES:
            if not selected(name):
                continue
            with case(name, failures):
                source, output, _, text, operations = rewrite(name, count)
                assert not any(CALL.fullmatch(op) for op in operations), (name, operations)
                if name != "empty":
                    assert ".inlineframe " in text, name
                if name == "nested":
                    frames = re.findall(r"(?m)^\.inlineframe\s+(\d+)\s+(\d+)\b", text)
                    assert any(int(parent) > 0 for _, parent in frames), frames
                if name == "scattered-child":
                    main_body = text[:re.search(r"(?m)^scatter_relay\(\)", text).start()]
                    setters = re.findall(r"(?m)^\s*setnumdgts\s+([^\n]+)$", main_body)
                    assert "7" in setters and len(setters) >= 2, setters
                    assert ".inlineregion " in main_body and ".inlinerange " in main_body, main_body
                    assert re.search(r'(?m)^\s*\.inlineexit\b[^\n]*"digits"\s*,', main_body), main_body
                if name == "affine-prefix":
                    # Independent affine-prefix.expected.rxas keeps selector
                    # 1 mapped to original r3 before using the a-bank tail.
                    assert re.search(r'(?m)^\s*beq\s+[^,\n]+,[^,\n]+,\s*1\s*$', text), text
                    witness = source.with_name("inliner2-affine-prefix.expected.rxas")
                    witness_image = assemble(witness, name + "-handwritten")
                    assert execute(witness_image).stdout == source.with_suffix(".stdout").read_text(), (name, "handwritten")
                image = assemble(output, name)
                assert execute(image).stdout == source.with_suffix(".stdout").read_text(), name

        # Unknown-tail transport preserves the original arguments. The root
        # case now expands both levels in callee-first order; the other
        # controls retain their child calls and linked windows.
        for name in CHILDREN:
            if not selected(name):
                continue
            with case(name, failures):
                source, output, _, text, operations = rewrite(name, 2 if name == "root-tail" else 1)
                if name == "root-tail":
                    root_tail_structure(text, args.cleanup)
                    # Independent target, authored before blessing generated
                    # output. Keep it executable and review it on golden edits.
                    witness = source.with_name("inliner2-root-tail.expected.rxas")
                    witness_image = assemble(witness, name + "-handwritten")
                    for arguments in ([], ["first", "middle", "last"]):
                        assert execute(witness_image, arguments).stdout == source.with_suffix(".stdout").read_text(), (name, "handwritten", arguments)
                else:
                    assert any(CALL.fullmatch(op) for op in operations), (name, operations)
                assert ".inlineframe " in text, name
                if name != "root-tail":
                    assert ".inlineregion " in text, name
                if name == "valid-count":
                    assert "signal" not in operations, operations
                    assert not {"blt", "bgt", "beq", "bge", "ble"}.intersection(operations), operations
                    assert "Unable to allocate stack frame" not in text, text
                image = assemble(output, name)
                oracle = source.with_suffix(".stdout").read_text()
                if name.startswith("root-tail"):
                    if name != "root-tail":
                        assert operations.count("swap") == 2, operations
                    for arguments in ([], ["first", "middle", "last"]):
                        assert execute(image, arguments).stdout == oracle, (name, arguments)
                else:
                    assert execute(image).stdout == oracle, name

        # COPY defines the consumed value without any source CALL or dirty
        # entry diagnostic. This also guards the shared callback-edge fact.
        if selected("defined-copy"):
            with case("defined-copy", failures):
                source, output, _, _, operations = rewrite("defined-copy", 0)
                assert "copy" in operations, operations
                assert execute(assemble(output, "defined-copy")).stdout == source.with_suffix(".stdout").read_text()

        # Unimplemented outward windows keep their real calls causally.
        for name, reasons in RETAINED_REASONS.items():
            if not selected(name):
                continue
            with case(name, failures):
                source, output, result, _, operations = rewrite(name, 0)
                assert any(CALL.fullmatch(op) for op in operations), (name, operations)
                keep = [line for line in result.stderr.splitlines() if line.startswith("IN2|keep|")]
                assert any("|category=" in line and "|reason=" in line
                           and any(reason in line for reason in reasons) for line in keep), (name, keep)
                assert execute(assemble(output, name)).stdout == source.with_suffix(".stdout").read_text(), name

        # Check normal numeric restoration and its cold-exit metadata together.
        # Observe the caller's digits as well as the returned value, and keep
        # literal restoration visible rather than relying on a real frame.
        if selected("retained-context"):
            with case("retained-context", failures):
                source, output, _, text, operations = rewrite("retained-context", 1)
                assert not any(CALL.fullmatch(op) for op in operations), operations
                main_body = text[:re.search(r"(?m)^context\(\)", text).start()]
                setters = re.findall(r"(?m)^\s*setnumdgts\s+([^\n]+)$", main_body)
                assert setters == ["23", "7", "23"], setters
                assert ".inlineregion " in main_body and ".inlinerange " in main_body, main_body
                assert re.search(r'(?m)^\s*\.inlineexit\b[^\n]*"digits"\s*,\s*23\s*$', main_body), main_body
                assert execute(assemble(output, "retained-context")).stdout == source.with_suffix(".stdout").read_text()

    suffix = "|start=" + args.start if args.start else ""
    if args.case:
        suffix = "|case=" + args.case
    print(f"INLINER2_BLOCK1|failures={len(failures)}|panel=" + ("full" if args.full else "core")
          + f"|cases={len(selected_names)}" + suffix)
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
