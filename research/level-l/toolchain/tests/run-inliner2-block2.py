#!/usr/bin/env python3
"""Four independent exit/storage risk families for inliner2 Block 2.

Existing standalone VM inputs receive only the public program-default root
declaration in disposable copies. Their instructions and independent output
oracles are unchanged. Native frame-injection harnesses remain owner tests.
The full VM reference suite is available through --case references for the
named whole-outcome gate or owner diagnosis, outside the selected increment.
"""

import argparse
from contextlib import contextmanager
from pathlib import Path
import re
import runpy
from subprocess import run, TimeoutExpired
import sys
from tempfile import TemporaryDirectory


support = runpy.run_path(str(Path(__file__).with_name("run-inliner2-scalar.py")))
checked = support["checked"]
opcodes = support["opcodes"]
procedures = support["procedures"]
HEADER = re.compile(r"(?m)^([^\s()]+)\(\)[^\n]*$")
CASE_FAMILIES = {
    "normal-policy": "normal-policy-numeric",
    "normal-numeric": "normal-policy-numeric",
    "crossed": "nested-crossed-exit",
    "returned-identity": "returned-borrowed-references",
    "references": "returned-borrowed-references",
    "authored-endlife": "returned-borrowed-references",
    "private-storage": "exact-storage-readiness",
    "cycle": "exact-storage-readiness",
}


def body(source, name):
    headers = list(HEADER.finditer(source))
    for index, header in enumerate(headers):
        if header.group(1) == name:
            end = headers[index + 1].start() if index + 1 < len(headers) else len(source)
            return source[header.end():end]
    raise AssertionError(f"missing procedure {name}")


def calls(source, target):
    return re.search(
        r"(?m)^[ \t]*(?:[^\s:]+:[ \t]*)*(?:d?call\d*|[a-z]+call)\s+[^\n]*\b"
        + re.escape(target) + r"\(\)", source,
    ) is not None


@contextmanager
def case(family, name, failures):
    try:
        yield
    except (AssertionError, TimeoutExpired, OSError) as failure:
        failures.append((family, name))
        print(f"INLINER2_BLOCK2|family={family}|case={name}|failure={failure}",
              file=sys.stderr, flush=True)
    else:
        print(f"INLINER2_BLOCK2|family={family}|case={name}|pass", flush=True)


def main():
    parser = argparse.ArgumentParser()
    for name in ("vm", "cli_image", "assembler", "linker", "fixtures", "vm_fixtures"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--case", choices=tuple(CASE_FAMILIES),
                        help="Run one case; references is reserved for whole-outcome or VM owner QA")
    args = parser.parse_args()
    for name in ("vm", "cli_image", "assembler", "linker", "fixtures", "vm_fixtures"):
        setattr(args, name, getattr(args, name).resolve())
    selected_names = ((args.case,) if args.case else
                      tuple(name for name in CASE_FAMILIES if name != "references"))
    failures = []

    with TemporaryDirectory(prefix="inliner2-block2-") as scratch:
        work = Path(scratch)

        def stage(source, name, program=False):
            folder = work / name
            folder.mkdir()
            path = folder / source.name
            text = source.read_text()
            if program:
                text, count = re.subn(
                    r"(?m)^(main\(\)\s+\.locals=\d+)\s*$",
                    r"\1 .entry=program-default", text,
                )
                assert count == 1, (source, "standalone root declaration")
            path.write_text(text)
            return path

        def assemble_object(source, stem):
            # The nominal RXBIN module name is the assembler input spelling.
            # Preserve stable basenames for exact private-provider selectors.
            result = run([str(args.assembler), "-n", "-o", str(stem), source.name],
                         cwd=source.parent, capture_output=True, text=True,
                         timeout=120, check=False)
            assert result.returncode == 0, (source.name, result.stdout, result.stderr)
            return stem.with_suffix(".rxbin")

        def assemble(source, name, providers=()):
            object_file = assemble_object(source, work / (name + "-unlinked"))
            linked = work / (name + "-linked")
            checked([args.linker, "-s", "-o", linked,
                     object_file, *providers])
            return linked.with_suffix(".rxbin")

        def execute(image, oracle, expected_exit=0):
            result = checked([args.vm, image], expected_exit=expected_exit)
            assert result.stdout == oracle, (image.name, result.stdout, oracle)
            return result

        def rewrite(source, name, minimum=1, cleanup=False):
            folder = work / (name + "-rewritten")
            folder.mkdir()
            output = folder / source.name
            command = [args.vm, args.cli_image, "-a", source, output]
            if cleanup:
                command.append("--cleanup")
            result = checked(command)
            match = re.search(r"IN2[|]ok[|]expanded=(\d+)[|]", result.stderr)
            assert match and int(match.group(1)) >= minimum, (name, result.stderr)
            text = output.read_text()
            assert procedures(text) == procedures(source.read_text()), (name, "procedure inventory")
            operations = list(opcodes(text))
            assert not any(re.fullmatch(r"inlenter\d*|linkargv|qglobbind", op)
                           for op in operations), (name, operations)
            return output, text, result

        def run_pair(source, name, oracle, minimum=1, providers=()):
            execute(assemble(source, name + "-original", providers), oracle)
            output, text, result = rewrite(source, name, minimum)
            execute(assemble(output, name + "-rewritten", providers), oracle)
            return text, result

        if "normal-policy" in selected_names:
            with case("normal-policy-numeric", "normal-policy", failures):
                source = stage(args.vm_fixtures / "tests_signal_frame_scope.rxas",
                               "normal-policy", program=True)
                oracle = ("frame-child-signal\nframe-handler: from child\n"
                          "frame-child-ignore-after\nframe-handler: after child ignore\n"
                          "frame-main-after\n")
                text, _ = run_pair(source, "normal-policy", oracle)
                main_body = body(text, "main")
                assert not calls(main_body, "child_ignore"), "callee policy must be isolated after expansion"
                assert {"sigpush", "sigpop"}.issubset(opcodes(main_body)), main_body

        if "normal-numeric" in selected_names:
            with case("normal-policy-numeric", "normal-numeric", failures):
                source = args.fixtures / "inliner2-fused-child.rxas"
                text, _ = run_pair(source, "normal-numeric", source.with_suffix(".stdout").read_text())
                assert not calls(body(text, "main"), "relay"), "numeric child must not block its relay"

        if "crossed" in selected_names:
            with case("nested-crossed-exit", "crossed", failures):
                source = args.fixtures / "inliner2-crossed-relay.rxas"
                text, result = run_pair(source, "crossed", source.with_suffix(".stdout").read_text(), 2)
                # Resolve outer -> relay before cloning outer into main. The
                # former source-order fallback expanded a duplicate relay too.
                assert re.search(r"IN2[|]ok[|]expanded=2[|]", result.stderr), result.stderr
                main_body = body(text, "main")
                assert not calls(main_body, "crossed_outer"), main_body
                assert not calls(main_body, "crossed_relay"), main_body
                assert calls(main_body, "crossed_child"), "the exceptional child must remain a real call"
                outer_body = body(text, "crossed_outer")
                assert not calls(outer_body, "crossed_relay"), outer_body
                assert calls(outer_body, "crossed_child"), outer_body
                assert "reason=inliner2.callee.normal.control.incomplete" in result.stderr, result.stderr
                parents = re.findall(r"(?m)^\s*\.inlineregion\s+\d+\s*,\s*(\d+)\b", main_body)
                assert any(int(parent) > 0 for parent in parents), "missing nested executable region"
                for action in ("digits", "endlife"):
                    assert re.search(r'(?m)^\s*\.inlineexit\b[^\n]*"' + action + '"', main_body), action
                assert re.search(r'(?m)^\s*\.inlineexit\b[^\n]*"(?:link|unlink|swap)"', main_body), "missing cold window/binding restoration"
                # Keep the construction-only control above. The same public
                # default allowance must also finish cleanup without shifting
                # the real child's packed count/argument window.
                oracle = source.with_suffix(".stdout").read_text()
                hand = source.with_name("inliner2-crossed-relay.expected.rxas")
                execute(assemble(hand, "crossed-hand"), oracle)
                output, _, cleaned = rewrite(source, "crossed-cleanup", 2, cleanup=True)
                assert re.search(r"IN2[|]ok[|]expanded=2[|]", cleaned.stderr), cleaned.stderr
                status = re.search(r"IN2[|]cleanup[|]status=([^|]+)[|]", cleaned.stderr)
                assert status and status.group(1) in ("changed", "keep"), cleaned.stderr
                execute(assemble(output, "crossed-cleaned"), oracle)

        if "returned-identity" in selected_names:
            with case("returned-borrowed-references", "returned-identity", failures):
                source = args.fixtures / "inliner2-returned-identity.rxas"
                text, _ = run_pair(source, "returned-identity", source.with_suffix(".stdout").read_text())
                main_body = body(text, "main")
                assert not calls(main_body, "identity_relay"), "payload absence must not hide the relay's target identity"
                assert "endlife" in opcodes(main_body), "owned target identity must expire at the logical exit"

        if "references" in selected_names:
            with case("returned-borrowed-references", "references", failures):
                # Broad VM opcode coverage belongs to IN2-STEP06 or VM owner
                # diagnosis. The selected panel isolates target identity,
                # authored borrowed ENDLIFE and crossed-exit risks separately.
                source = stage(args.vm_fixtures / "tests_references.rxas",
                               "references", program=True)
                oracle = ("Test Suite: Reference RXAS Operations\n"
                          "caught-reference-invalid-deref\n"
                          "caught-reference-invalid-linkref\n"
                          "caught-reference-invalid-setref\n"
                          "caught-reference-invalid-nonref\n"
                          "PASS: Reference RXAS Ops\n")
                text, _ = run_pair(source, "references", oracle)
                main_body = body(text, "main")
                for target in ("arg_ref", "local_ref", "local_attr_ref"):
                    assert not calls(main_body, target), (target, "returned reference must cross a logical exit")
                assert "endlife" in opcodes(main_body), "owned lifetime cleanup disappeared"

        if "authored-endlife" in selected_names:
            with case("returned-borrowed-references", "authored-endlife", failures):
                source = args.fixtures / "inliner2-retained-reference-duty.rxas"
                text, _ = run_pair(source, "authored-endlife", source.with_suffix(".stdout").read_text())
                main_body = body(text, "main")
                assert not calls(main_body, "end_target"), "authored borrowed ENDLIFE must remain representable"
                assert "endlife" in opcodes(main_body), "authored borrowed ENDLIFE disappeared"

        if "private-storage" in selected_names:
            with case("exact-storage-readiness", "private-storage", failures):
                # One carrier isolates exact provider storage and READY startup.
                # The full inlined_private_root.rxas VM owner fixture retains its
                # swap/link/reference/signal coverage for wider milestone QA.
                fixture = args.fixtures / "inliner2-private-carrier.rxas"
                source = stage(fixture, "private-storage")
                provider = source.parent / "private-provider.rxas"
                provider.write_text((args.vm_fixtures / "inlined_private_provider.rxas").read_text())
                provider_stem = source.parent / "provider"
                assemble_object(provider, provider_stem)
                text, result = run_pair(source, "private-storage", fixture.with_suffix(".stdout").read_text(),
                                        providers=(provider_stem.with_suffix(".rxbin"),))
                assert "IN2|ok|expanded=1|" in result.stderr, result.stderr
                main_body = body(text, "main")
                assert not calls(main_body, "bump"), "private global carrier must survive expansion"
                bindings = re.findall(r'(?m)^\s*\.inlinedprivate\s+r\d+\s*,\s*"([^"]+)"\s*,\s*g(\d+)\s*$', main_body)
                assert bindings == [("private-provider.rxas", "0")], bindings

        if "cycle" in selected_names:
            with case("exact-storage-readiness", "cycle", failures):
                # Unenrolled initializer imports retain their CALL. The linked
                # original and rewritten A must both fail the existing A/B cycle.
                source = stage(args.vm_fixtures / "test_initializer_cycle_a.rxas", "cycle-a")
                provider = args.vm_fixtures / "test_initializer_cycle_b.rxas"
                provider_stem = work / "cycle-b"
                assemble_object(provider, provider_stem)
                providers = (provider_stem.with_suffix(".rxbin"),)
                original = execute(assemble(source, "cycle-original", providers), "", expected_exit=1)
                output, text, result = rewrite(source, "cycle", 0)
                assert "IN2|ok|expanded=0|" in result.stderr, result.stderr
                assert calls(body(text, "boot"), "initcycleb.ping"), text
                def metadata(value):
                    return [line.strip() for line in value.splitlines()
                            if line.lstrip().startswith(".meta ")]
                assert metadata(text) == metadata(source.read_text()), "cycle initializer/callable metadata changed"
                assert re.search(r"IN2[|]keep[|].*[|]category=(?:availability|fact|unimplemented)[|]reason=\S+", result.stderr), result.stderr
                transformed = execute(assemble(output, "cycle-rewritten", providers), "", expected_exit=1)
                for observed in (original, transformed):
                    assert "cycle" in observed.stderr.lower() and "initializ" in observed.stderr.lower(), observed.stderr

    families = len({CASE_FAMILIES[name] for name in selected_names})
    print(f"INLINER2_BLOCK2|failures={len(failures)}|families={families}"
          + f"|cases={len(selected_names)}|scope=" + (args.case or "selected"))
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
