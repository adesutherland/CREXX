#!/usr/bin/env python3
"""One root-generation policy comparison using the existing selected host.

The repeat screen is optional, incidental and profiling-off. Optional census
counts describe calls/frames; they are never interpreted as CPU timing.
"""

import argparse
import csv
import os
from pathlib import Path
import re
import runpy
import subprocess
from tempfile import TemporaryDirectory
from time import perf_counter


support = runpy.run_path(str(Path(__file__).with_name("run-inliner2-block2.py")))
body = support["body"]
calls = support["calls"]
opcodes = support["opcodes"]
procedures = support["procedures"]
HOT = "CREXX_L_INLINER_HOT"


def main():
    parser = argparse.ArgumentParser()
    for name in ("vm", "service", "assembler", "linker", "disassembler", "fixtures"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--repeat", type=int, default=0,
                        help="One optional runtime comparison, 1..10000 iterations")
    parser.add_argument("--profile-vm", type=Path,
                        help="Existing profiling VM for one optional counts census")
    args = parser.parse_args()
    if not 0 <= args.repeat <= 10000:
        parser.error("repeat must be 0..10000")
    for name in ("vm", "service", "assembler", "linker", "disassembler", "fixtures"):
        setattr(args, name, getattr(args, name).resolve())
    baseline_env = os.environ.copy()
    baseline_env.pop(HOT, None)

    def checked(command, *, hot=False, cwd=None, timeout=240):
        env = baseline_env.copy()
        if hot:
            env[HOT] = "0/main/1"
        start = perf_counter()
        result = subprocess.run([str(x) for x in command], cwd=cwd, env=env,
                                capture_output=True, text=True, timeout=timeout,
                                check=False)
        elapsed = perf_counter() - start
        assert result.returncode == 0, (command[0], result.returncode,
                                        result.stdout[-2000:], result.stderr[-3000:])
        return result, elapsed

    with TemporaryDirectory(prefix="inliner2-hotlinker-") as scratch:
        work = Path(scratch)

        def assemble(name):
            source = args.fixtures / name
            stem = work / source.stem
            checked([args.assembler, "-n", "-o", stem, source.name], cwd=source.parent)
            return stem.with_suffix(".rxbin")

        root = assemble("inliner2-hot-root.rxas")
        hand = assemble("inliner2-hot-root.expected.rxas")
        provider = assemble("inliner2-hot-provider.rxas")
        images = {}
        for name, inputs in (("original", (root, provider)), ("hand", (hand, provider))):
            stem = work / name
            checked([args.linker, "-o", stem, *inputs])
            images[name] = stem.with_suffix(".rxbin")
        selections = {}
        for name in ("general", "prototype"):
            stem = work / name
            result, elapsed = checked(
                [args.linker, "--inline-service", args.service,
                 "--inline-policy", "all-legal", "-l", args.vm.parent,
                 "-o", stem, root, provider], hot=name == "prototype")
            images[name] = stem.with_suffix(".rxbin")
            selections[name] = result
            print(f"INLINER2_HOT|transform={name}|elapsed={elapsed:.6f}", flush=True)

        texts = {}
        for name, image in images.items():
            result, _ = checked([args.vm, image])
            assert result.stdout == "1\n77\n", (name, result.stdout)
            assert not result.stderr, (name, result.stderr)
            result, _ = checked([args.disassembler, image])
            texts[name] = result.stdout
        inventory = procedures(texts["original"])
        for name in ("hand", "general", "prototype"):
            assert procedures(texts[name]) == inventory, (name, "procedure inventory")
        prototype = texts["prototype"]
        main_body = body(prototype, "main")
        assert sum(op.startswith("call") for op in opcodes(body(texts["original"], "main"))) == 1, texts["original"]
        assert not calls(main_body, "foreign_bump"), main_body
        assert calls(body(prototype, "coldsite"), "cold_leaf"), prototype
        assert calls(body(prototype, "bump"), "child"), "provider source body changed"
        assert sum(op.startswith("call") for op in opcodes(main_body)) == 1, main_body
        assert len(re.findall(r"(?m)^\s*\.inlineframe\b", main_body)) == 1, main_body
        assert "reason=inliner2.hot.introduced.call" in selections["prototype"].stderr, selections["prototype"].stderr
        assert "reason=inliner2.hot.not.selected" in selections["prototype"].stderr, selections["prototype"].stderr
        assert not calls(body(texts["general"], "main"), "foreign_bump"), texts["general"]
        assert re.search(r"(?m)^\s*\.inlineframe\b", body(texts["general"], "main")), "general path did not inline the matched hot body"
        assert not any(re.fullmatch(r"inlenter\d*|linkargv|qglobbind", op)
                       for op in opcodes(prototype)), "retired fake-call scaffolding"

        if args.repeat:
            oracle = f"{args.repeat}\n77\n"
            for name, image in images.items():
                result, elapsed = checked([args.vm, image, "-a", args.repeat])
                assert result.stdout == oracle and not result.stderr, (name, result.stdout, result.stderr)
                print(f"INLINER2_HOT|runtime={name}|iterations={args.repeat}|elapsed={elapsed:.6f}|qualification=incidental", flush=True)
        if args.profile_vm:
            repeats = args.repeat or 1
            observed = {}
            for name, image in images.items():
                path = work / (name + "-counts.csv")
                result, _ = checked([args.profile_vm.resolve(), "--profile=counts",
                                     "--profile-output", path, image, "-a", repeats], timeout=90)
                assert result.stdout == f"{repeats}\n77\n" and not result.stderr, (name, result.stdout, result.stderr)
                with path.open(newline="") as stream:
                    rows = list(csv.DictReader(stream))
                statuses = [row for row in rows if row["section"] == "status"]
                assert len(statuses) == 7 and all(row["status"] == "complete" for row in statuses), (name, statuses)
                direct = next(int(row["count"]) for row in rows
                              if row["section"] == "census" and row["name"] == "call_path"
                              and row["value"] == "direct_bytecode")
                frames = next(int(row["count"]) for row in rows
                              if row["section"] == "allocation" and row["name"] == "frame_activations")
                observed[name] = (direct, frames)
                print(f"INLINER2_HOT|census={name}|direct_calls={direct}|frame_activations={frames}", flush=True)
            assert observed["original"][0] - observed["prototype"][0] == repeats, observed
            assert observed["original"][1] - observed["prototype"][1] == repeats, observed
        print("INLINER2_HOT|failures=0", flush=True)


if __name__ == "__main__":
    main()
