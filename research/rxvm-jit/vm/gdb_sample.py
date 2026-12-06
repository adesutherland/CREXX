"""Sample a Linux program launched by GDB, optionally resolving RXVM code."""

from collections import Counter
import math
import os
from pathlib import Path
import random
import signal
import sys
import threading
import time

import gdb

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from sample_report import read_code_map


def warmup(map_path, region_count, wait_seconds, cancelled):
    if map_path is None:
        cancelled.wait(0.5)
        return
    deadline = time.monotonic() + wait_seconds
    while not cancelled.is_set():
        try:
            contents = map_path.read_text(encoding="utf-8")
        except FileNotFoundError:
            contents = ""
        if contents.endswith("\n") and len(contents.splitlines()) >= region_count:
            # Let the program settle after compilation before the first stop.
            cancelled.wait(0.5)
            return
        if time.monotonic() >= deadline:
            raise ValueError(f"waiting for {region_count} mapped regions timed out")
        cancelled.wait(0.025)


def sample_program(map_path, region_count, wait_seconds, sample_count):
    if gdb.selected_inferior().pid:
        raise ValueError("start GDB with --args and a program it has yet to launch")
    for command in ("set pagination off", "set disable-randomization off",
                    "set print thread-events off", "handle SIGSTOP stop nopass", "starti"):
        gdb.execute(command, to_string=True)

    inferior = gdb.selected_inferior()
    pid = inferior.pid
    if not pid:
        raise ValueError("the program exited before GDB could start sampling")
    armed = threading.Event()
    cancelled = threading.Event()
    worker_errors = []
    exit_codes = []
    stopped_by = None

    def on_exit(event):
        if event.inferior.num == inferior.num:
            exit_codes.append(getattr(event, "exit_code", None))

    def on_stop(event):
        nonlocal stopped_by
        stopped_by = getattr(event, "stop_signal", None)

    def resume():
        nonlocal stopped_by
        stopped_by = None
        gdb.execute("continue", to_string=True)
        if inferior.pid and stopped_by != "SIGSTOP":
            raise ValueError(f"unexpected debugger stop: {stopped_by or 'no signal'}")
        return bool(inferior.pid)

    # The descriptor ties every SIGSTOP to the exact process GDB started.
    pid_fd = os.pidfd_open(pid)

    def send_stop():
        if not cancelled.is_set():
            signal.pidfd_send_signal(pid_fd, signal.SIGSTOP)

    def drive_stops():
        randomizer = random.Random(19537)
        try:
            try:
                warmup(map_path, region_count, wait_seconds, cancelled)
            except (OSError, ValueError) as error:
                worker_errors.append(error)
            send_stop()
            while not cancelled.is_set() and not worker_errors:
                if not armed.wait(0.1):
                    continue
                armed.clear()
                cancelled.wait(randomizer.uniform(0.0015, 0.0045))
                send_stop()
        except ProcessLookupError:
            # GDB observes the early process exit on its regular wait path.
            pass
        except OSError as error:
            worker_errors.append(error)

    samples = []
    driver = threading.Thread(target=drive_stops, daemon=True)
    gdb.events.exited.connect(on_exit)
    gdb.events.stop.connect(on_stop)
    try:
        with gdb.blocked_signals():
            driver.start()
        try:
            if resume() and not worker_errors:
                if map_path:
                    read_code_map(map_path.read_text(encoding="utf-8"), pid)
                for _ in range(sample_count):
                    armed.set()
                    if not resume():
                        break
                    frame = gdb.newest_frame()
                    samples.append((frame.pc(), frame.name() or "<unknown>"))
        finally:
            cancelled.set()
            armed.set()
            driver.join()
            while inferior.pid:
                resume()
    finally:
        gdb.events.stop.disconnect(on_stop)
        gdb.events.exited.disconnect(on_exit)
        os.close(pid_fd)

    if worker_errors:
        raise ValueError(str(worker_errors[0]))
    if exit_codes != [0] or len(samples) != sample_count:
        raise ValueError(f"exit codes {exit_codes}, collected {len(samples)}/{sample_count} samples")
    ranges = read_code_map(map_path.read_text(encoding="utf-8"), pid) if map_path else []
    native = Counter({name: 0 for _, _, name in ranges})
    remaining = Counter()
    for address, symbol in samples:
        label = next((name for start, end, name in ranges if start <= address < end), None)
        if label:
            native[label] += 1
        else:
            remaining[symbol] += 1
    print(f"PID {pid}: {sample_count:,} debugger PC samples, program exited normally")
    for title, symbols in (("Native regions", native.most_common()),
                           ("Top remaining leaf symbols", remaining.most_common(10))):
        print(title)
        for name, count in symbols:
            print(f"  {count:>6,} / {sample_count:,} ({count / sample_count:6.1%})  {name}")


def main():
    raw_path = os.environ.get("CREXX_RXVM_JIT_CODE_MAP", "")
    map_path = Path(raw_path) if raw_path else None
    if map_path and (not map_path.is_absolute() or os.path.lexists(map_path) or not map_path.parent.is_dir()):
        raise ValueError("CREXX_RXVM_JIT_CODE_MAP needs a fresh absolute path in an existing directory")
    sample_count = int(os.environ.get("CREXX_RXVM_GDB_SAMPLES", "1600"))
    region_count = int(os.environ.get("CREXX_RXVM_GDB_MAP_REGIONS", "2"))
    wait_seconds = float(os.environ.get("CREXX_RXVM_GDB_WARMUP_SECONDS", "10"))
    if (sample_count <= 0 or region_count <= 0 or not math.isfinite(wait_seconds)
            or wait_seconds <= 0):
        raise ValueError("GDB sampling counts and bounded warmup time must be positive")
    sample_program(map_path, region_count, wait_seconds, sample_count)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, gdb.error) as error:
        gdb.write(f"RXVM GDB sampler: {error}\n", gdb.STDERR)
        gdb.execute("quit 1")
