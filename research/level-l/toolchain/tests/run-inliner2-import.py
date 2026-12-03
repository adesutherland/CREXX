#!/usr/bin/env python3
"""Selected provider and existing private-binding relocation owner controls."""

import argparse
from pathlib import Path
import re
import runpy
import shlex
from subprocess import run
from tempfile import TemporaryDirectory


support = runpy.run_path(str(Path(__file__).with_name("run-inliner2-block2.py")))
checked = support["checked"]
opcodes = support["opcodes"]
procedures = support["procedures"]
body = support["body"]
CALL = re.compile(r"(?:d?call\d*|[a-z]+call)")
PRIVATE = re.compile(r'(?m)^\s*\.inlinedprivate\s+r(\d+)\s*,\s*"([^"]+)"\s*,\s*g(\d+)\s*$')
CASES = {
    "imported-body": "inliner2-import-root",
    "retained-import": "inliner2-import-root",
    "private-relocation": "inliner2-private-relocation",
    "provider-cohort-reuse": "inliner2-import-root",
    "provider-cohort-invalidation": "inliner2-import-root",
}


def main():
    parser = argparse.ArgumentParser()
    for name in ("vm", "service", "assembler", "linker", "disassembler", "fixtures"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--case", choices=tuple(CASES), help="Run only this independent owner control")
    args = parser.parse_args()
    for name in ("vm", "service", "assembler", "linker", "disassembler", "fixtures"):
        setattr(args, name, getattr(args, name).resolve())
    selected = (args.case,) if args.case else tuple(CASES)

    with TemporaryDirectory(prefix="inliner2-import-") as scratch:
        work = Path(scratch)

        def assemble(fixture, program_default=True, *, text=None, stem=None):
            staged = work / ((stem or fixture.stem) + ".rxas")
            if text is None:
                text = fixture.read_text()
            if not program_default:
                # Ordinary ingress supplies no checked post-startup READY
                # premise. Its exact imported invocation must remain real.
                text, count = re.subn(r"(?m)^(main\(\)[ \t]+\.locals=\d+)[ \t]+\.entry=program-default[ \t]*$",
                                      r"\1", text)
                assert count == 1, (fixture.name, "ordinary main control")
            staged.write_text(text)
            stem = work / staged.stem
            result = run([str(args.assembler), "-n", "-o", str(stem), staged.name],
                         cwd=work, capture_output=True, text=True,
                         timeout=120, check=False)
            assert result.returncode == 0, (fixture.name, result.stdout, result.stderr)
            return stem.with_suffix(".rxbin")

        provider = assemble(args.fixtures / "inliner2-import-provider.rxas")
        for name in selected:
            source = args.fixtures / (CASES[name] + ".rxas")
            oracle = source.with_suffix(".stdout").read_text()
            if name.startswith("provider-cohort-"):
                # Two reached imports require several changed-root rounds.
                # A separate unused provider procedure supplies a selected
                # local-child row. The whole provider flow materializes that
                # row, while bump stays the existing simple leaf so this
                # control exercises authority reuse without another call shape.
                root_text = source.read_text().replace(
                    "call r0,foreign_bump()", "call r0,foreign_bump()\ncall r0,foreign_bump()", 1)
                provider_text = (args.fixtures / "inliner2-import-provider.rxas").read_text()
                provider_text += ("\ncohort_probe() .locals=1\ncall r0,increment()\nret r0\n"
                                  "\nincrement() .locals=0\nret 1\n")
                if name == "provider-cohort-invalidation":
                    # This independently selected outgoing edge makes the
                    # provider depend on the changing root profile. It is
                    # intentionally untaken: invalidation owns whole facts,
                    # while runtime output remains the same independent oracle.
                    root_text += ('\nbackedge() .locals=0 .expose=in2cohort.backedge\n'
                                  '  .meta "in2cohort.backedge"="b" ".int" backedge() ""\nret 10\n')
                    provider_text = provider_text.replace(
                        ".globals=2", '.globals=2\nforeign_backedge() .expose=in2cohort.backedge\n'
                        '  .meta "in2cohort.backedge"="b" ".int" foreign_backedge() ""', 1)
                    provider_text += "\ndependency() .locals=1\ncall r0,foreign_backedge()\nret r0\n"
                objects = (assemble(source, text=root_text, stem=name + "-root"),
                           assemble(args.fixtures / "inliner2-import-provider.rxas",
                                    text=provider_text, stem=name + "-provider"))
                oracle = "2\n77\n"
            else:
                objects = (assemble(source, name != "retained-import"), provider)
            baseline = work / (name + "-baseline")
            transformed = work / (name + "-transformed")
            # The relocation control retains its inert TRACE metadata in both
            # ordinary final images so their semantic register can be checked.
            strip = [] if name == "private-relocation" else ["-s"]
            checked([args.linker, *strip, "-o", baseline, *objects])
            baseline_image = baseline.with_suffix(".rxbin")
            result = checked([args.vm, baseline_image])
            assert result.stdout == oracle, (name, "baseline", result.stdout, oracle)
            selection = checked([args.linker, "--inline-service", args.service,
                     "--inline-policy", "all-legal", "-l", args.vm.parent,
                     *strip, "-o", transformed, *objects])
            transformed_image = transformed.with_suffix(".rxbin")
            result = checked([args.vm, transformed_image])
            assert result.stdout == oracle, (name, "transformed", result.stdout, oracle)

            before = checked([args.disassembler, baseline_image]).stdout
            after = checked([args.disassembler, transformed_image]).stdout
            assert any(CALL.fullmatch(op) for op in opcodes(body(before, "main"))), (name, "baseline lost CALL")
            main_body = body(after, "main")
            bindings = PRIVATE.findall(main_body)
            if name.startswith("provider-cohort-"):
                assert any(CALL.fullmatch(op) for op in opcodes(body(before, "cohort_probe"))), (
                    name, "provider lacks its selected local-child authority row")
                summaries = re.findall(
                    r"(?m)^IN2\|cohort\|profile_reuses=(\d+)\|fact_reuses=(\d+)\|invalidated_profiles=(\d+)$",
                    selection.stderr)
                assert len(summaries) == 1, (name, "missing bounded cohort diagnostic", selection.stderr)
                profiles, facts, invalidations = map(int, summaries[0])
                if name == "provider-cohort-reuse":
                    assert profiles >= facts > 0, (name, "materialized provider facts were not reused", summaries, selection.stderr)
                else:
                    assert invalidations > 0 and facts == 0, (name, "changing-root dependency did not invalidate the provider cohort", summaries, selection.stderr)
                assert bindings and all(selector == "@1" and global_index == "0"
                                        for _, selector, global_index in bindings), (name, bindings)
            if name == "retained-import":
                assert any(CALL.fullmatch(op) for op in opcodes(main_body)), (name, "unproved initializer ingress was removed")
                assert not bindings, (name, "retained call introduced private bindings", bindings)
                assert re.search(
                    r"(?m)^IN2\|keep\|[^\r\n]*\|procedure=main\|[^\r\n]*"
                    r"\|category=fact\|reason=target\.invocation\.initializer\.ingress\.unproved$",
                    selection.stderr,
                ), selection.stderr
            else:
                assert not any(CALL.fullmatch(op) for op in opcodes(main_body)), (name, "selected body was not expanded", selection.stderr)
            if name == "imported-body":
                assert [(selector, global_index) for _, selector, global_index in bindings] == [("@1", "0")], bindings
            elif name == "private-relocation":
                original = PRIVATE.findall(body(before, "main"))
                assert original == [("2", "inliner2-import-provider.rxas", "0")], original
                # The selected provider is image 1. The rewrite canonicalizes
                # its exact source name to that linked-image selector.
                assert len(bindings) == 1 and bindings[0][1:] == ("@1", "0"), bindings
                old_locals = int(re.search(r"(?m)^main\(\)\s+\.locals=(\d+)", before).group(1))
                new_locals = int(re.search(r"(?m)^main\(\)\s+\.locals=(\d+)", after).group(1))
                # This local helper introduces owned locals and no new global
                # suffix. The one original borrowed slot moves by that prefix.
                growth = new_locals - old_locals
                assert growth > 0 and int(bindings[0][0]) == 2 + growth, (growth, bindings)
                def events(value):
                    return [shlex.split(line) for line in value.splitlines()
                            if line.lstrip().startswith(".traceevent ")]
                original_events = events(body(before, "main"))
                assert original_events == [[".traceevent", "V", "6", "R", "I", "r", "0",
                                            "0", "0", "0", "relocation.value", ""]], original_events
                expected_event = original_events[0].copy()
                expected_event[6] = str(growth)
                assert events(main_body) == [expected_event], (growth, events(main_body))
            assert procedures(after) == procedures(before), (name, "original procedure inventory changed")
            assert not any(re.fullmatch(r"inlenter\d*|linkargv|qglobbind", op)
                           for op in opcodes(after)), (name, "retired call scaffolding reappeared")
            print(f"INLINER2_IMPORT|case={name}|pass", flush=True)

    print(f"INLINER2_IMPORT|failures=0|cases={len(selected)}")


if __name__ == "__main__":
    main()
