"""Reuse a verified host-specific forge object only for the same invocation."""
import hashlib
import json
import os
import platform
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def fingerprint(arguments, build, target="host"):
    # The enclosing forge package key covers compiler, LLVM, provider sources
    # and host CPU. Bind each object to actual input bytes and option order.
    items = [target]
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
    forge_target = "native"
    for index, argument in enumerate(arguments):
        if argument.startswith("--target="):
            forge_target = argument.split("=", 1)[1]
        elif argument == "--target" and index + 1 < len(arguments):
            forge_target = arguments[index + 1]
    portable = (platform.machine().lower() in {"x86_64", "amd64"}
                and forge_target not in {"wasm32", "wasi", "wasm"})
    target = "x86-64" if portable else "host"
    name = fingerprint(arguments, Path(build), target) + ".o"
    cached = Path(imported) / "forge/objects" / name
    if cached.is_file():
        if portable:
            proof = json.loads((cached.parent.parent / "isa.json").read_text())
            if (proof["target"] != target or
                    proof["files"]["objects/" + name] != hashlib.sha256(cached.read_bytes()).hexdigest()):
                raise ValueError("cached Forge target mismatch")
        shutil.copyfile(cached, output)
        print(f"Reused forge output {output.name}")
    elif portable:
        result = subprocess.run([tool, *arguments], env=dict(os.environ, CREXX_QA_FORGE_CPU=target),
                                stderr=subprocess.PIPE)
        count = 0
        for line in result.stderr.splitlines(keepends=True):
            if line.rstrip() == b"CREXX_QA_FORGE_CPU=x86-64":
                count += 1
            else:
                sys.stderr.buffer.write(line)
        result.check_returncode()
        expected = sum(arg.endswith(".rxbin") for arg in arguments) if "--emit-lib" in arguments else 1
        if not expected or count != expected:
            raise ValueError(f"missing baseline target evidence for {output.name}: {count}/{expected}")
        print(f"Verified {count} x86-64 baseline object(s) for {output.name}")
    else:
        subprocess.run([tool, *arguments], check=True)
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        staged = Path(tmp) / name
        shutil.copyfile(output, staged)
        staged.replace(work / name)
        if portable:
            proof = {"output": output.name, "sha256": hashlib.sha256(output.read_bytes()).hexdigest()}
            (work / (name + ".json")).write_text(json.dumps(proof), encoding="utf-8")


if __name__ == "__main__":
    main(*sys.argv[1:])
