#!/usr/bin/env python3
"""Independent scalar inliner2 RXAS, execution and publication control."""

import argparse
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory


def checked(command, *, expected_exit=0, timeout=240):
    result = subprocess.run(
        [str(part) for part in command],
        capture_output=True,
        text=True,
        timeout=timeout,
        check=False,
    )
    if (result.returncode == 0) != (expected_exit == 0):
        raise AssertionError(
            f"{Path(str(command[0])).name} exit {result.returncode}: "
            f"stdout={result.stdout[-1200:]!r} stderr={result.stderr[-1200:]!r}"
        )
    return result


def opcodes(source):
    for line in source.splitlines():
        line = line.strip()
        line = re.sub(r"^(?:[^\s:]+:[ \t]*)+", "", line)
        if not line or line.startswith(("*", ".")) or line.endswith(":"):
            continue
        if ".locals=" in line or ".expose=" in line:
            continue
        yield line.split()[0].lower()


def procedures(source):
    return re.findall(r"(?m)^(\S+)\(\)\s+\.locals=", source)


def assembled_output(vm, assembler, linker, source, stem):
    checked([assembler, "-n", "-o", stem, source])
    linked = stem.with_name(stem.name + "-linked")
    checked([linker, "-s", "-o", linked, stem.with_suffix(".rxbin")])
    return checked([vm, linked.with_suffix(".rxbin")]).stdout


def main():
    parser = argparse.ArgumentParser()
    for name in ("vm", "cli_image", "assembler", "linker", "source", "expected"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    oracle = args.expected.read_text()

    with TemporaryDirectory(prefix="inliner2-scalar-") as scratch:
        work = Path(scratch)
        assert assembled_output(args.vm, args.assembler, args.linker, args.source, work / "original") == oracle
        expanded = work / "expanded.rxas"
        result = checked([args.vm, args.cli_image, "-a", args.source, expanded])
        assert expanded.is_file(), "inliner did not publish RXAS"
        text = expanded.read_text()
        operations = list(opcodes(text))
        assert all(not re.fullmatch(r"(?:d?call\d*|call|link|unlink|swap|swapn|inlenter\d*)", op) for op in operations), operations
        assert {"ble", "iadd", "dec", "copy"}.issubset(operations), operations
        assert procedures(text) == procedures(args.source.read_text()), "original procedure inventory changed"
        assert len(re.findall(r"^\.inlineframe ", text, re.MULTILINE)) == 1
        assert len(re.findall(r"^\.inlinemap ", text, re.MULTILINE)) == 1
        assert "IN2|ok|expanded=1|" in result.stderr, result.stderr
        assert assembled_output(args.vm, args.assembler, args.linker, expanded, work / "expanded") == oracle

        retained = work / "retained.rxas"
        result = checked([args.vm, args.cli_image, "-a", args.source, retained, "--off"])
        assert "call1" in opcodes(retained.read_text())
        assert "category=policy|reason=inliner2.disabled" in result.stderr, result.stderr
        assert assembled_output(args.vm, args.assembler, args.linker, retained, work / "retained") == oracle

        other_source = args.source.with_name("inliner2-retained-call.rxas")
        other_oracle = other_source.with_suffix(".stdout").read_text()
        other_output = work / "other.rxas"
        result = checked([args.vm, args.cli_image, "-a", other_source, other_output])
        assert "call2" not in opcodes(other_output.read_text())
        assert "IN2|ok|expanded=1|" in result.stderr, result.stderr
        assert assembled_output(args.vm, args.assembler, args.linker, other_output, work / "other") == other_oracle

        for stem, reason in (
            ("inliner2-retained-fallthrough", "category=fact|reason=inliner2.callee.normal.control.incomplete"),
        ):
            source = args.source.with_name(stem + ".rxas")
            expected = source.with_suffix(".stdout").read_text()
            output = work / (stem + "-output.rxas")
            result = checked([args.vm, args.cli_image, "-a", source, output])
            assert "call1" in opcodes(output.read_text())
            assert reason in result.stderr, result.stderr
            assert "IN2|ok|expanded=0|" in result.stderr, result.stderr
            assert assembled_output(args.vm, args.assembler, args.linker, output, work / stem) == expected

        # The outward handler must see the cloned callee's owned target expire,
        # even though its separate normal path clears the escaping descriptor.
        source = args.source.with_name("inliner2-retained-reference-exit.rxas")
        expected = source.with_suffix(".stdout").read_text()
        assert assembled_output(args.vm, args.assembler, args.linker, source, work / "reference-exit-original") == expected
        output = work / "reference-exit.rxas"
        result = checked([args.vm, args.cli_image, "-a", source, output])
        text = output.read_text()
        assert "IN2|ok|expanded=1|" in result.stderr, result.stderr
        assert not any(re.fullmatch(r"d?call\d*|[a-z]+call", op) for op in opcodes(text)), text
        assert procedures(text) == procedures(source.read_text()), "reference-exit procedure inventory changed"
        main_body = text[:re.search(r"(?m)^reference_exit\(\)", text).start()]
        assert ".inlineregion " in main_body and ".inlinerange " in main_body, main_body
        assert re.search(r'(?m)^\s*\.inlineexit\b[^\n]*"endlife"\s*,', main_body), "missing cold owned-reference cleanup"
        assert assembled_output(args.vm, args.assembler, args.linker, output, work / "reference-exit-rewritten") == expected

        # Block 2 represents authored ENDLIFE on a borrowed actual directly.
        # The independent oracle observes the caller's descriptor becoming
        # invalid, so neither dropping ENDLIFE nor ending only clone backing
        # can satisfy this check.
        source = args.source.with_name("inliner2-retained-reference-duty.rxas")
        expected = source.with_suffix(".stdout").read_text()
        assert assembled_output(args.vm, args.assembler, args.linker, source, work / "reference-original") == expected
        output = work / "reference-duty.rxas"
        result = checked([args.vm, args.cli_image, "-a", source, output])
        text = output.read_text()
        assert "IN2|ok|expanded=1|" in result.stderr, result.stderr
        assert not any(re.fullmatch(r"d?call\d*|[a-z]+call", op) for op in opcodes(text)), text
        assert procedures(text) == procedures(source.read_text()), "reference procedure inventory changed"
        main_body = text[:re.search(r"(?m)^end_target\(\)", text).start()]
        assert "endlife" in opcodes(main_body), "authored borrowed ENDLIFE disappeared"
        assert ".inlineframe " in main_body and ".inlinemap " in main_body, main_body
        assert assembled_output(args.vm, args.assembler, args.linker, output, work / "reference-rewritten") == expected

        last_good = work / "last-good.rxas"
        last_good.write_text("last-good\n")
        malformed = work / "malformed.rxas"
        malformed.write_text("main() .locals=0\nmadeup\n")
        checked([args.vm, args.cli_image, "-a", malformed, last_good], expected_exit=1)
        assert last_good.read_text() == "last-good\n"
        checked([args.vm, args.cli_image, "-a", args.source, last_good, "--work", "1"], expected_exit=1)
        assert last_good.read_text() == "last-good\n"

        blocked_output = work / "blocked-output"
        blocked_output.mkdir()
        sentinel = blocked_output / "sentinel"
        sentinel.write_text("untouched\n")
        checked([args.vm, args.cli_image, "-a", args.source, blocked_output], expected_exit=1)
        assert sentinel.read_text() == "untouched\n"
        assert sorted(path.name for path in blocked_output.iterdir()) == ["sentinel"]

    print("INLINER2_SCALAR|failures=0")


if __name__ == "__main__":
    main()
