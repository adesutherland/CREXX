#!/usr/bin/env python3
"""Link the caller-region objects emitted by the research VM for this host."""

import argparse
import os
from pathlib import Path
import platform
import re
import shlex
import subprocess
import tempfile


def link_objects(directory):
    flags = {
        "Darwin": ["-bundle"],
        "Linux": ["-shared", "-Wl,-z,defs"],
    }.get(platform.system())
    if flags is None:
        raise ValueError("prebuilt caller regions require macOS or Linux")

    objects = sorted(path for path in directory.iterdir()
                     if re.fullmatch(r"[0-9]+-[0-9]+\.o", path.name))
    if not objects:
        raise ValueError(f"no caller-region objects in {directory}")
    compiler = shlex.split(os.environ.get("CC") or "cc")
    for source in objects:
        target = source.with_suffix(".so")
        with tempfile.TemporaryDirectory(dir=directory) as scratch:
            output = Path(scratch) / target.name
            subprocess.run([*compiler, *flags, "-o", str(output), str(source)], check=True)
            os.replace(output, target)
        print(target)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    try:
        link_objects(args.directory.resolve(strict=True))
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
