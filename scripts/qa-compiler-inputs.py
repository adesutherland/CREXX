"""Check the generated Ninja graph for implicit C rxc runtime imports.

A relocated native seed has no adjacent Rexx libraries. Even sources without
an IMPORT use the exit VM unless -x is explicit. Check the commands and their
actual input closure before compiling anything, independent of files on disk.
"""
import argparse
from collections import defaultdict
import json
import os
from pathlib import Path
import re
import subprocess


def compiler_roots(command):
    """Yield the search roots of each direct exit-enabled compile in a rule."""
    for part in command.replace(r"\;", ";").replace("\\", "/").split(" && "):
        call = re.search(r'/bin/rxc(?:\.exe)?"?\s+(.+)', part, re.I)
        if not call or not re.search(r'(?:^|\s)-o\s', call[1]):
            continue
        if re.search(r'(?:^|\s)-x(?:\s|$)', call[1]):
            continue
        args = re.findall(r'(?:^|\s)-i\s+("[^"]+"|\S+)', call[1])
        yield [root for arg in args for root in arg.strip('"').split(";") if root]


def check_graph(graph, consumers):
    # Ninja emits file nodes and intermediate rule nodes. Both ordinary
    # and order-only edges guarantee that a provider exists before use.
    labels = {}
    parents = defaultdict(set)
    for line in graph.splitlines():
        if line.startswith('"'):
            fields = line.split('"')
            if fields[2] == ' -> ':
                parents[fields[3]].add(fields[1])
            elif fields[2] == ' [label=':
                labels[os.path.normcase(fields[3])] = fields[1]

    errors = []
    for target, calls in consumers.items():
        output = labels.get(os.path.normcase(target))
        if output is None:
            raise ValueError(f"Ninja graph lacks compiler output {target}")
        wanted = {labels.get(os.path.normcase(os.path.join(root, name)))
                  for roots in calls for root in roots for name in ("library.rxbin", "rxcexits.rxbin")}
        wanted.discard(None)
        pending = [output]
        seen = set()
        while pending and not wanted <= seen:
            node = pending.pop()
            if node not in seen:
                seen.add(node)
                pending.extend(parents[node] - seen)
        for roots in calls:
            for name in ("library.rxbin", "rxcexits.rxbin"):
                if not any(labels.get(os.path.normcase(os.path.join(root, name))) in seen for root in roots):
                    errors.append(f"{target}: no dependency on {name} in -i roots {roots}")
    return errors


def check(build):
    def ninja(*args):
        return subprocess.check_output(["ninja", "-C", build, "-t", *args], text=True, encoding="utf-8")

    consumers = defaultdict(list)
    for edge in json.loads(ninja("compdb", "CUSTOM_COMMAND")):
        for roots in compiler_roots(edge["command"]):
            consumers[edge["output"]].append(
                [os.path.relpath(Path(root).resolve(), build) for root in roots if os.path.isabs(root)])
    if not consumers:
        raise ValueError("No exit-enabled compiler rules found in the core build")

    # Limit command-line length on Windows. Query non-default targets too.
    errors = []
    batch = {}
    length = 0
    for target, calls in consumers.items():
        if length + len(target) > 24000 and batch:
            errors.extend(check_graph(ninja("graph", *batch), batch))
            batch = {}
            length = 0
        batch[target] = calls
        length += len(target) + 3
    errors.extend(check_graph(ninja("graph", *batch), batch))
    count = sum(map(len, consumers.values()))
    if errors:
        raise ValueError(f"{len(errors)} missing inputs in {count} compiler invocations\n" + "\n".join(errors))
    print(f"Verified library and exit dependencies for {count} compiler invocations in {len(consumers)} rules")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    try:
        check(parser.parse_args().build.resolve())
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        raise SystemExit(str(exc)) from exc
