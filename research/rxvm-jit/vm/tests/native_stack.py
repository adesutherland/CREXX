"""Exercise the typed native stack and exact VM frame reconstruction."""
import csv
import os
from pathlib import Path
from shutil import copyfile
import subprocess
import sys
import tempfile

from async_signal import with_signal
from hot_signals import execute, require, same_execution


SIGNAL_PC = 194
INLINE_LEAF_RET_PC = 229
EFFECTFUL_RESULT = "PASS: returning signal between two borrowed updates\n"
FIXTURES = (
    ("effectful_virtual", EFFECTFUL_RESULT, (2, 1, 1), "unsupported@1:167:194=1", False),
    ("borrowed_status", "PASS: debit alias, live status and whole getter return\n",
     (3, 0, 3), "return-guard@1:312:316=1", False),
    ("borrowed_private_leaf", "PASS: eligible caller declines borrowed-prefix leaf\n",
     (1, 0, 1), "call-guard@1:74:91=1", True),
)


def assemble(assembler, linker, root, fixture, sealed, env):
    source = Path(__file__).with_name(f"{fixture}.rxas")
    image = root / f"{fixture}.rxbin"
    target = root / "unsealed.rxbin" if sealed else image
    copyfile(source, root / source.name)
    result = subprocess.run([assembler, "-n", "-o", target, source.name],
                            cwd=root, env=env, capture_output=True, text=True, timeout=30)
    require(result.returncode == 0 and not result.stderr, result)
    if sealed:
        result = execute([linker, "-o", image, target], env)
        require(result.returncode == 0 and not result.stderr, result)
    return image


def one_row(path):
    with path.open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    require(len(rows) == 1, rows)
    return rows[0]


def check_witness(report, site_profile, counts, exit_kind):
    row = one_row(report)
    require(tuple(int(row[key]) for key in ("activations", "returns", "materializations"))
            == counts and row["overflow"] == "0", row)
    site = one_row(site_profile)
    require(site["compiled"] == "1" and exit_kind in site["general_exits_by_pc"].split("|"), site)
    return site


def check_stack_code_map(path, site):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
    from sample_report import read_code_map

    contents = path.read_text(encoding="utf-8")
    pid = int(contents.splitlines()[0].rsplit("_pid_", 1)[1])
    group = site["procedure_pc"]
    ranges = read_code_map(contents, pid)
    labels = {label for _, _, label in ranges}
    require(f"rxvm_procedure_167_group_{group}_pid_{pid}" in labels
            and f"rxvm_stack_167_group_{group}_pid_{pid}" in labels, ranges)


def main():
    mode, assembler, linker, stock, vm = sys.argv[1:]
    env = {key: value for key, value in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    compiled = dict(env, CREXX_RXVM_JIT="recursive", CREXX_RXVM_JIT_HOT_THRESHOLD="2",
                    CREXX_RXVM_JIT_RECURSIVE_PROCEDURE="project",
                    CREXX_RXVM_JIT_RECURSIVE_ENTRIES="cycle")
    with tempfile.TemporaryDirectory(prefix="rxvm native stack ") as directory:
        root = Path(directory)
        report = root / "stack.csv"
        site_profile = root / "sites.csv"
        stack = dict(compiled, CREXX_RXVM_JIT_RECURSIVE_STACK="1",
                     CREXX_RXVM_JIT_RECURSIVE_VIRTUAL_REPORT=str(report),
                     CREXX_RXVM_JIT_PROFILE=str(site_profile))
        if mode == "async":
            image = assemble(assembler, linker, root, "effectful_virtual", False, env)
            rendezvous = (
                (SIGNAL_PC, 1, 1, (2, 1, 1), "poll@1:167:194=1"),
                (INLINE_LEAF_RET_PC, 3, 2, (3, 1, 2), "poll@1:225:229=1"),
            )
            for pc, ordinary_visits, native_visits, counts, exit_kind in rendezvous:
                expected = (0, f"OS origin={pc}\n{EFFECTFUL_RESULT}", "")
                reference = with_signal(vm, image, env, native=False, pc=pc, visits=ordinary_visits)
                require(reference == expected, reference)
                actual = with_signal(vm, image, stack, native=True, pc=pc, visits=native_visits)
                require(actual == expected, actual)
                site = check_witness(report, site_profile, counts, exit_kind)
                require(site["interrupts"] == "1", site)
            return
        for fixture, expected, counts, exit_kind, sealed in FIXTURES:
            image = assemble(assembler, linker, root, fixture, sealed, env)
            reference = execute([stock, image], env)
            require((reference.returncode, reference.stdout, reference.stderr) == (0, expected, ""),
                    reference)
            same_execution(reference, execute([vm, image], env))
            same_execution(reference, execute([vm, image], compiled))
            options = stack.copy()
            if fixture == "effectful_virtual" and sys.platform in ("darwin", "linux"):
                code_map = root / "stack.map"
                options["CREXX_RXVM_JIT_CODE_MAP"] = str(code_map)
            same_execution(reference, execute([vm, image], options))
            site = check_witness(report, site_profile, counts, exit_kind)
            if "CREXX_RXVM_JIT_CODE_MAP" in options:
                check_stack_code_map(code_map, site)


if __name__ == "__main__":
    main()
