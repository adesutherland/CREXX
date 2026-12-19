"""Restore the repository spelling of GEN-01 text in a Windows CI checkout."""
import hashlib
import os
from pathlib import Path
import subprocess


COMPILERS = "research/level-l/compilers"
INPUTS = ("lib/rxfnsb/rexx", "lib/rxfnsb/rxas", "lib/rxfnsl", "langtools",
          COMPILERS + "/levelb", "scripts/qa-generations.py",
          "lib/rxfnsb/unicode/data/unicode-17.0.0/SHA256SUMS",
          *(COMPILERS + "/tests/levelb/" + name + ".crexx"
            for name in ("generation", "generation_sources", "nested", "sdk")))


def tracked_inputs():
    records = subprocess.check_output(["git", "ls-files", "--stage", "-z", "--", *INPUTS])
    for record in records.split(b"\0"):
        if not record:
            continue
        meta, name = record.split(b"\t", 1)
        mode, oid, stage = meta.decode().split()
        path = Path(name.decode())
        if path.is_relative_to("langtools/compilers/levelc"):
            continue
        if {"tests", "examples", "perf"}.intersection(path.parts) and path.as_posix() not in INPUTS:
            continue
        if (path.name not in {"CMakeLists.txt", "SHA256SUMS", "qa-generations.py"}
                and path.suffix not in {".crexx", ".rxas", ".rxl", ".levell"}):
            continue
        if mode not in ("100644", "100755") or stage != "0":
            raise ValueError(f"expected a tracked source file: {path}")
        yield path, oid


def blob_id(data, oid):
    algorithm = "sha256" if len(oid) == 64 else "sha1"
    return hashlib.new(algorithm, f"blob {len(data)}\0".encode() + data).hexdigest()


def stage_inputs(root, inputs):
    # Never change arbitrary CR bytes, intentional CRLF fixtures or pinned
    # Unicode files. Only accept an exact match to the indexed Git blob.
    changed = {}
    for rel, oid in inputs:
        path = root / rel
        if path.is_symlink() or not path.is_file():
            raise ValueError(f"missing or linked generation input: {rel}")
        raw = path.read_bytes()
        if blob_id(raw, oid) == oid:
            continue
        canonical = raw.replace(b"\r\n", b"\n")
        if blob_id(canonical, oid) != oid:
            raise ValueError(f"unexpected generation input change: {rel}")
        changed[path] = canonical
    for path, data in changed.items():
        path.write_bytes(data)
    return len(changed)


if __name__ == "__main__":
    if os.getenv("GITHUB_ACTIONS") != "true" or os.getenv("RUNNER_OS") != "Windows":
        raise SystemExit("This preparation is only for the Windows Actions checkout")
    count = stage_inputs(Path.cwd(), tracked_inputs())
    print(f"Restored repository line endings in {count} GEN-01 input files")
