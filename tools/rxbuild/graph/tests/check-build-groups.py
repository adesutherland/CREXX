"""CTest smoke test for source-discovered graph build groups."""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path


def run(command: list[str], root: Path) -> tuple[int, str]:
    completed = subprocess.run(
        command,
        cwd=root,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        check=False,
    )
    return completed.returncode, completed.stdout


def fail(message: str, output: str) -> int:
    print("RXBUILD_GROUP_TEST|FAIL|" + message)
    print(output)
    return 1


def has_portable_path(output: str, expected: str) -> bool:
    return expected in output or expected in output.replace("/", "\\")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--rxbuild", required=True, type=Path)
    parser.add_argument("--source", required=True, type=Path)
    args = parser.parse_args()

    root = args.source.resolve()
    rxbuild = args.rxbuild.resolve()
    graph = root / "tools" / "rxbuild" / "graph" / "groups" / "groups.graph.build"
    toolchain = rxbuild.parent
    prefix = [str(rxbuild), str(graph), "--toolchain-dir", str(toolchain)]

    rc, output = run(prefix + ["--list-targets"], root)
    if rc != 0:
        return fail("group target listing failed", output)
    for expected in ("graph-groups\\one.rxbin", "graph-groups\\sub\\two.rxbin",
                     "graph-groups\\three.rxbin", "graph-groups\\sub\\four.rxbin",
                     "@group/::programs"):
        if not has_portable_path(output, expected):
            return fail("group target listing was incomplete: " + expected, output)
    rc, output = run(prefix + ["--list-targets", "others"], root)
    if (rc != 0 or "sub_one.rxbin" not in output
            or "sub_two.rxbin" in output or "not_in_scope.rxbin" in output):
        return fail("repeatable EXCLUDE_PATTERN entries were not applied", output)

    rc, output = run(prefix + ["--show-graph", "programs"], root)
    if rc != 0:
        return fail("group graph query failed", output)
    for expected in ("sources\\one.crexx", "sources\\sub\\two.crexx",
                     "sources\\three.crexx", "sources\\sub\\four.crexx"):
        if not has_portable_path(output, expected):
            return fail("group graph query was incomplete: " + expected, output)

    rc, output = run(prefix + ["--dry-run", "--no-clean", "--no-rebuild", "programs"], root)
    if rc != 0:
        return fail("group dry-run failed", output)

    rc, output = run(prefix + ["--verbose", "--dry-run", "--no-clean", "--no-rebuild", "programs"], root)
    if rc != 0 or "RXBUILD SCHEDULER: workers=6" not in output:
        return fail("root JOBS setting was not applied", output)

    rc, output = run(prefix + ["--verbose", "--jobs", "4", "programs"], root)
    if (rc != 0
            or "RXBUILD SCHEDULER: workers=4" not in output
            or "RXBUILD SCHEDULER: parallel wave" in output
            or output.count("RXBUILD: built ") < 4):
        return fail("compiler-project resource lock was not enforced", output)

    rc, output = run(prefix + ["--show-dependencies", "programs"], root)
    if rc != 0 or "graph-groups-rxpp" not in output:
        return fail("group dependency ordering was missing", output)

    rc, output = run(prefix + ["--list-targets"], root)
    if rc != 0:
        return fail("RXPP group target listing failed", output)
    for expected in ("graph-groups-rxpp\\one.rxbin", "graph-groups-rxpp\\sub\\two.rxbin"):
        if not has_portable_path(output, expected):
            return fail("RXPP group target listing was incomplete: " + expected, output)

    rc, output = run(prefix + ["--verbose", "preprocessed"], root)
    if rc != 0:
        return fail("RXPP group build failed", output)
    for target in (".crexx-build/graph-groups-rxpp/one.rxbin", ".crexx-build/graph-groups-rxpp/sub/two.rxbin"):
        if ("RXBUILD: built " + target not in output
                and "RXBUILD: up to date " + target not in output):
            return fail("RXPP group build output was incomplete: " + target, output)
    for generated in (".crexx-build/graph-groups-rxpp/one.crexx", ".crexx-build/graph-groups-rxpp/sub/two.crexx"):
        if not (root / generated).is_file():
            return fail("RXPP intermediate source was not retained: " + generated, output)

    print("RXBUILD_GROUP_TEST|PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
