"""Reuse a verified host-specific forge object only for the same invocation."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def fingerprint(arguments, build):
    # The enclosing forge package key covers compiler, LLVM, provider sources
    # and host CPU. Bind each object to actual input bytes and option order.
    items = []
    offset = arguments.index("-o")
    for index, arg in enumerate(arguments):
        if index == offset + 1:
            continue
        if arg.endswith(".rxbin"):
            path = Path(arg)
            items.append((path.name, hashlib.sha256(path.read_bytes()).hexdigest()))
        else:
            items.append(arg.replace("\\", "/").replace(build.as_posix() + "/", "<build>/"))
    return hashlib.sha256(json.dumps(items).encode()).hexdigest()


def main(build, imported, tool, *arguments):
    work = Path(build) / "qa-forge"
    work.mkdir(exist_ok=True)
    output = Path(arguments[arguments.index("-o") + 1])
    name = fingerprint(arguments, Path(build)) + ".o"
    cached = Path(imported) / "forge/objects" / name
    if cached.is_file():
        shutil.copyfile(cached, output)
        print(f"Reused forge output {output.name}")
    else:
        subprocess.run([tool, *arguments], check=True)
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        staged = Path(tmp) / name
        shutil.copyfile(output, staged)
        staged.replace(work / name)


if __name__ == "__main__":
    main(*sys.argv[1:])
