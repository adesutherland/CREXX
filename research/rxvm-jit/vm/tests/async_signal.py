"""Compare a real POSIX SIGUSR1 at one interpreted or generated opcode."""

import csv
import os
from pathlib import Path
import select
import signal
import subprocess
import sys
import tempfile


# The source begins with five three-word instructions, then a four-word IADD.
HEADER_PC = 15
BRANCH_PC = HEADER_PC + 4
SIGNAL_PC = BRANCH_PC + 4


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def with_signal(vm, image, env, native, pc=BRANCH_PC, visits=None, args=(), both=False,
                pending_only=False):
    ready_read, ready_write = os.pipe()
    try:
        # Match the third interpreter BNE or the first native BNE. With
        # threshold two both gates are before the original BNE with IV=3.
        if visits is None:
            visits = 1 if native else 3
        gate = f"{ready_write}:{pc}:{visits}:{int(native)}"
        if pending_only:
            gate += ":pending"
        elif both:
            gate += ":both"
        settings = dict(env, CREXX_RXVM_JIT_ASYNC_GATE=gate)
        with subprocess.Popen([vm, image, *args], env=settings, pass_fds=(ready_write,),
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                              text=True) as child:
            try:
                os.close(ready_write)
                ready_write = None
                readable, _, _ = select.select([ready_read], [], [], 20)
                if not readable or os.read(ready_read, 1) != b"R":
                    raise AssertionError(f"VM did not rendezvous at bytecode word {pc}")
                if not pending_only:
                    os.kill(child.pid, signal.SIGUSR1)
                    if both:
                        os.kill(child.pid, signal.SIGUSR2)
                stdout, stderr = child.communicate(timeout=15)
                return child.returncode, stdout, stderr
            except (AssertionError, OSError, subprocess.TimeoutExpired) as error:
                child.kill()
                stdout, stderr = child.communicate()
                raise AssertionError(f"{error}\n{stdout}{stderr}") from None
            finally:
                if child.poll() is None:
                    child.kill()
                child.wait()
    finally:
        os.close(ready_read)
        if ready_write is not None:
            os.close(ready_write)


def main():
    assembler, vm = sys.argv[1:]
    source = Path(__file__).resolve().with_suffix(".rxas")
    env = {key: value for key, value in os.environ.items() if not key.startswith("CREXX_RXVM_JIT")}
    with tempfile.TemporaryDirectory(prefix="rxvm async signal ") as directory:
        img = Path(directory) / "async_signal.rxbin"
        profile = Path(directory) / "site.csv"
        assembled = subprocess.run([assembler, "-n", "-o", img, source], env=env,
                                   capture_output=True, text=True, timeout=15)
        require(assembled.returncode == 0, assembled.stdout + assembled.stderr)
        baseline = with_signal(vm, img, env, native=False)
        expected = (0, f"async module=1 origin={BRANCH_PC}\n"
                       f"resume module=1 origin={SIGNAL_PC} iv=3\n"
                       "PASS: asynchronous SIGUSR1 delivered once and loop resumed\n", "")
        require(baseline == expected, f"Interpreter asynchronous result {baseline!r}")
        enabled = dict(env, CREXX_RXVM_JIT="1", CREXX_RXVM_JIT_HOT_THRESHOLD="2",
                       CREXX_RXVM_JIT_PROFILE=str(profile))
        result = with_signal(vm, img, enabled, native=True)
        require(result == expected, f"Native asynchronous result {result!r}")
        with profile.open(newline="") as stream:
            sites = list(csv.DictReader(stream))
        require(len(sites) == 1, f"Unexpected asynchronous sites {sites!r}")
        recorded = {"procedure": "main", "header_pc": str(HEADER_PC), "signal_pc": str(SIGNAL_PC),
                    "compiled": "1", "entries": "2", "exits": "2", "interrupts": "1",
                    "signals": "0", "normal_exits": "1", "native_iterations": "7",
                    "guards": "0", "runtime_guards": "0"}
        require(all(sites[0].get(key) == value for key, value in recorded.items()), sites[0])
    print("PASS: real SIGUSR1 produced one native interrupt and exact interpreted resumption")


if __name__ == "__main__":
    main()
