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
    ("dirty-entry", 1),
)
CHILDREN = ("scattered-child", "valid-count", "root-tail", "root-tail-local-result")
RETAINED_REASONS = {
    "dynamic-tail": ("inliner2.call.window.outward.permutation.pending",),
    "outward-window": ("inliner2.call.window.outward.permutation.pending",),
    "retained-context": ("inliner2.numeric.restoration.pending",),
}
PANEL_NAMES = tuple(name for name, _ in SUCCESSES) + CHILDREN + ("defined-copy",) + tuple(RETAINED_REASONS)
CORE_NAMES = (
    "alias", "counted", "fused-swap", "returns", "scattered-child",
    "root-tail", "retained-context",
)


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
    parser.add_argument("--start", choices=PANEL_NAMES, help="Run this case and the remaining panel cases")
    args = parser.parse_args()
    panel = PANEL_NAMES if args.full else tuple(name for name in PANEL_NAMES if name in CORE_NAMES)
    if args.start and args.start not in panel:
        parser.error("--start case is outside the core panel; use --full for the complete fixture bank")
    first = panel.index(args.start) if args.start else 0
    selected_names = set(panel[first:])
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
                result = checked([args.vm, args.cli_image, "-a", source, output])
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
                image = assemble(output, name)
                assert execute(image).stdout == source.with_suffix(".stdout").read_text(), name

        # A real numeric child keeps its frame. The transport remains ordinary
        # linked windows/SWAPs, while the unknown original tail is not copied.
        for name in CHILDREN:
            if not selected(name):
                continue
            with case(name, failures):
                source, output, _, text, operations = rewrite(name, 1)
                assert any(CALL.fullmatch(op) for op in operations), (name, operations)
                assert ".inlineframe " in text and ".inlineregion " in text, name
                if name == "valid-count":
                    assert "signal" not in operations, operations
                    assert not {"blt", "bgt", "beq", "bge", "ble"}.intersection(operations), operations
                    assert "Unable to allocate stack frame" not in text, text
                image = assemble(output, name)
                oracle = source.with_suffix(".stdout").read_text()
                if name.startswith("root-tail"):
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

        # These contexts intentionally keep their real calls until Block2.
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

    suffix = "|start=" + args.start if args.start else ""
    print(f"INLINER2_BLOCK1|failures={len(failures)}|panel=" + ("full" if args.full else "core") + suffix)
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
