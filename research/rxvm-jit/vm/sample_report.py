#!/usr/bin/env python3
"""Report exclusive main-thread samples from macOS sample and an RXVM code map."""

import argparse
from collections import Counter
from dataclasses import dataclass
from pathlib import Path
import re


PROCESS = re.compile(r"^Process:.*\[([0-9]+)\]\s*$", re.MULTILINE)
THREAD = re.compile(r"Thread_\S+")
MAIN_QUEUE = re.compile(r"\bDispatchQueue_[0-9]+:\s+com\.apple\.main-thread(?:\s|$)")
NODE = re.compile(r"([ +!|:]+)([0-9]+)\s+(.+)")
RAW_PC = re.compile(r"\?\?\?\s+\(in <unknown binary>\)\s+\[(0x[0-9a-fA-F]+)\]")
SYMBOL = re.compile(r"(.+?)\s+\(in ([^)]+)\)")
MAP_ROW = re.compile(
    r"([0-9a-fA-F]+)\s+([0-9a-fA-F]+)\s+"
    r"(rxvm_(?:(?:method|caller|fused|general|attribute_prefix|signal_loop)_pc_[0-9]+|"
    r"(?:procedure|stack)_[0-9]+(?:\.[A-Za-z0-9_]+)*_group_[0-9]+)_pid_([0-9]+))"
)
END_SECTIONS = ("Total number in stack", "Sort by top of stack", "Binary Images:")


@dataclass
class Frame:
    indent: int
    samples: int
    description: str
    main: bool
    child_samples: int = 0


def read_code_map(contents, pid):
    ranges = []
    for number, line in enumerate(contents.splitlines(), 1):
        row = MAP_ROW.fullmatch(line.strip())
        if not row:
            raise ValueError(f"code map line {number}: invalid range record")
        start, size = int(row[1], 16), int(row[2], 16)
        if not start or not size or start + size > 1 << 64:
            raise ValueError(f"code map line {number}: invalid code range")
        if int(row[4]) != pid:
            raise ValueError(f"code map line {number}: PID {row[4]} differs from sample PID {pid}")
        ranges.append((start, start + size, row[3]))
    if not ranges:
        raise ValueError("code map is empty")
    ranges.sort()
    for previous, current in zip(ranges, ranges[1:]):
        if previous[1] > current[0]:
            raise ValueError(f"overlapping code ranges: {previous[2]} and {current[2]}")
    return ranges


def read_call_graph(contents):
    lines = contents.splitlines()
    if "Call graph:" not in lines:
        raise ValueError("missing Call graph section")
    graph_start = lines.index("Call graph:") + 1
    stack = []
    main_frames = []
    main_samples = None
    root_indent = None
    for number, line in enumerate(lines[graph_start:], graph_start + 1):
        if line.startswith(END_SECTIONS):
            break
        if not line.strip():
            continue
        node = NODE.fullmatch(line)
        if not node or int(node[2]) <= 0:
            raise ValueError(f"sample line {number}: invalid call graph node")
        indent, samples, description = len(node[1]), int(node[2]), node[3]
        while stack and stack[-1].indent >= indent:
            stack.pop()
        if stack:
            parent = stack[-1]
            if indent != parent.indent + 2 or THREAD.match(description):
                raise ValueError(f"sample line {number}: invalid call graph nesting")
            parent.child_samples += samples
            if parent.child_samples > parent.samples:
                raise ValueError(f"sample line {number}: child counts exceed parent count")
            main = parent.main
        else:
            if root_indent is None:
                root_indent = indent
            if indent != root_indent or not THREAD.match(description):
                raise ValueError(f"sample line {number}: expected a thread root")
            main = bool(MAIN_QUEUE.search(description))
            if main:
                if main_samples is not None:
                    raise ValueError("multiple main-thread roots in the call graph")
                main_samples = samples
                description = "main-thread root (no stack frame)"

        frame = Frame(indent, samples, description, main)
        stack.append(frame)
        if main:
            main_frames.append(frame)
    if main_samples is None:
        raise ValueError("missing main-thread root in the call graph")
    return main_samples, main_frames


def summarize(contents, code_map, call_sites=None):
    process_ids = PROCESS.findall(contents)
    if len(process_ids) != 1 or int(process_ids[0]) <= 0:
        raise ValueError("expected a single positive PID in the sample Process header")
    pid = int(process_ids[0])
    ranges = read_code_map(code_map, pid)
    total, frames = read_call_graph(contents)
    native = Counter({label: 0 for _, _, label in ranges})
    remaining = Counter()
    for frame in frames:
        count = frame.samples - frame.child_samples
        raw_pc = RAW_PC.fullmatch(frame.description.rstrip())
        label = None
        if raw_pc:
            address = int(raw_pc[1], 16)
            for start, end, name in ranges:
                if start <= address < end:
                    label = name
                    if call_sites is not None and frame.child_samples:
                        call_sites[name, address - start] += frame.child_samples
                    break
        if not count:
            continue
        if label:
            native[label] += count
        else:
            symbol = SYMBOL.match(frame.description)
            name = f"{symbol[1]} (in {symbol[2]})" if symbol else frame.description
            remaining[name] += count
    if sum(native.values()) + sum(remaining.values()) != total:
        raise ValueError("exclusive sample counts do not sum to the main-thread total")
    return pid, total, native, remaining


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sample", type=Path)
    parser.add_argument("code_map", type=Path)
    parser.add_argument("--calls", action="store_true",
                        help="count samples below each mapped native return address")
    args = parser.parse_args()
    call_sites = Counter() if args.calls else None
    try:
        pid, total, native, remaining = summarize(
            args.sample.read_text(encoding="utf-8"), args.code_map.read_text(encoding="utf-8"),
            call_sites
        )
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")

    print(f"PID {pid}: {total:,} main-thread samples")
    print("Exclusive native region samples")
    for label, count in native.most_common():
        print(f"  {count:>6,} / {total:,} ({count / total:6.1%})  {label}")
    print("Top remaining symbols by exclusive samples")
    for label, count in remaining.most_common(10):
        print(f"  {count:>6,} / {total:,} ({count / total:6.1%})  {label}")
    if call_sites is not None:
        print("Samples in callees by generated return address (inclusive)")
        for (label, offset), count in call_sites.most_common():
            print(f"  {count:>6,} / {total:,} ({count / total:6.1%})  {label}+{offset:#x}")


if __name__ == "__main__":
    main()
