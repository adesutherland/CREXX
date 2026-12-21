"""Real foreground-PTY tests. No fixed startup sleeps; output is the rendezvous."""
import argparse
import errno
import fcntl
import os
import pathlib
import select
import signal
import struct
import subprocess
import termios


class Terminal:
    def __init__(self, command, cwd, hold=True):
        self.master, self.slave = os.openpty()
        self.before = termios.tcgetattr(self.slave)
        self.resize(80, 24)
        self.output = b""
        self.cursor = 0

        def foreground():
            os.setsid()
            fcntl.ioctl(0, termios.TIOCSCTTY, 0)
            if not hold:
                signal.signal(signal.SIGHUP, signal.SIG_IGN)

        env = dict(os.environ, TERM="xterm-256color")
        if hold:
            # Keep the controlling session alive after the VM exits. On macOS
            # a dead session leader makes tcgetattr(slave) fail with ENOTTY.
            # This also models returning to a real interactive shell.
            command = ["/bin/sh", "-c",
                       '"$@"; status=$?; printf "\\nPTY_EXIT:%s\\n" "$status"; '
                       'read -r ready; printf "\\nPTY_READ_READY\\n"; '
                       'read -r release; exit "$status"', "rxconsole-pty"] + command
        self.process = subprocess.Popen(command, cwd=cwd, env=env,
                                        stdin=self.slave, stdout=self.slave,
                                        stderr=self.slave, preexec_fn=foreground)

    def resize(self, columns, rows):
        fcntl.ioctl(self.slave, termios.TIOCSWINSZ,
                    struct.pack("HHHH", rows, columns, 0, 0))

    def send(self, data):
        os.write(self.master, data)

    def read(self, timeout=0.1):
        if select.select([self.master], [], [], timeout)[0]:
            try:
                data = os.read(self.master, 65536)
            except OSError as error:
                if error.errno == errno.EIO:
                    return
                raise
            self.output += data
            if len(self.output) > 4 * 1024 * 1024:
                raise AssertionError("unbounded terminal output")

    def expect(self, text):
        while True:
            index = self.output.find(text, self.cursor)
            if index >= 0:
                self.cursor = index + len(text)
                return
            # The shell stays alive for the mode-restoration handshake.
            # A VM exit before the expected event is already a failure.
            ended = self.output.find(b"PTY_EXIT:", self.cursor)
            if ended >= 0 and b"\n" in self.output[ended:]:
                break
            self.read()
            if self.process.poll() is not None:
                self.read(0)
                if text not in self.output[self.cursor:]:
                    break
        raise AssertionError(f"missing {text!r}; exit={self.process.poll()}; tail={self.output[-3000:]!r}")

    def finish(self):
        self.expect(b"PTY_EXIT:0")
        # Darwin sets the transient PENDIN state when ICANON is restored.
        # Complete a real shell read before inspecting the restored settings;
        # the exit marker alone races the shell's first read. Keep every
        # termios field in the equality check rather than masking state bits.
        self.send(b"\n")
        self.expect(b"PTY_READ_READY")
        assert termios.tcgetattr(self.slave) == self.before, "terminal modes not restored"
        assert b"\x1b[?1049l" in self.output, "alternate screen not restored"
        assert b"\x1b[?25h" in self.output, "cursor not restored"
        self.send(b"\n")
        while self.process.poll() is None:
            self.read()
        assert self.process.poll() == 0, self.output[-3000:]
        self.read(0)

    def close(self):
        if self.process.poll() is None:
            os.killpg(self.process.pid, signal.SIGKILL)
            self.process.wait()
        if self.master >= 0:
            os.close(self.master)
        os.close(self.slave)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", required=True, type=pathlib.Path)
    parser.add_argument("--source", required=True, type=pathlib.Path)
    parser.add_argument("--mode", choices=["console", "app", "app-gui", "host-edges", "scene", "scene-editors", "process-designer", "application-packages"], required=True)
    parser.add_argument("--variant", choices=["noopt", "opt"], default="opt")
    args = parser.parse_args()
    build, source = args.build.resolve(), args.source.resolve()
    binary = build / "bin"
    vm = str(binary / "rxvm")
    if args.mode == "console":
        program = build / "lib/plugins/console/console_pty.rxbin"
        for mode in ("normal", "abandon"):
            terminal = Terminal([vm, str(program), str(binary / "library"), "-a", mode], source)
            try:
                terminal.expect(b"CONSOLE_READY")
                terminal.resize(91, 27)
                terminal.expect(b"EVENT 4 0 0 91 27")
                terminal.send(b"\x1b[<4;12;7M")
                terminal.expect(b"EVENT 5 11 6 0 0 1 1")
                terminal.send(b"\x1b[<4;12;7m")
                terminal.expect(b"EVENT 5 11 6 0 0 1 2")
                terminal.send(b"\x1b[200~q is paste\x1b[201~")
                terminal.expect(b"EVENT 3 0 0 0 0 0 0 q is paste")
                terminal.send(b"\xc3\xa9")
                terminal.expect(b"EVENT 2 0 0 0 0 0 0 \xc3\xa9")
                terminal.send(b"q")
                terminal.finish()
            finally:
                terminal.close()
        # Exercise an actual vanished terminal, with SIGHUP ignored only in
        # this test so the public poll disconnect result can be observed.
        terminal = Terminal([vm, str(program), str(binary / "library"), "-a", "normal"], source, hold=False)
        try:
            terminal.expect(b"CONSOLE_READY")
            os.close(terminal.master)
            terminal.master = -1
            assert terminal.process.wait(timeout=10) == 0, "disconnect did not end the input loop"
        finally:
            terminal.close()
    elif args.mode == "host-edges":
        program = build / "lib/ui/tests_functional" / f"ui_ansi_edges_{args.variant}.rxbin"
        terminal = Terminal([vm, str(program)], source)
        try:
            terminal.expect(b"PASS: ANSI shared host edges")
            terminal.finish()
        finally:
            terminal.close()
    elif args.mode == "scene":
        modules = [build / "examples/ui/scene/graph_ansi", build / "examples/ui/scene/scene_examples"]
        modules += [binary / name for name in ("ui_ansi", "ui_dialogs", "ui_terminal_view",
                    "ui_local_resources", "ui_scene", "ui_contract", "ui_catalog", "ui", "library")]
        terminal = Terminal([vm] + [str(path) for path in modules], source)
        try:
            terminal.expect(b"Graph objects")
            terminal.expect(b"node-a")
            terminal.send(b"m")
            terminal.expect(b"A x: 10240")
            terminal.send(b"a")
            terminal.expect(b"node-c")
            terminal.send(b"q")
            terminal.finish()
        finally:
            terminal.close()
    elif args.mode == "process-designer":
        modules = [build / "examples/ui/process-designer/process_ansi",
                   build / "examples/ui/process-designer/process_designer"]
        modules += [binary / name for name in ("ui_ansi", "ui_dialogs", "ui_terminal_view",
                    "ui_local_resources", "ui_scene", "ui_contract", "ui_catalog", "ui", "library")]
        terminal = Terminal([vm] + [str(path) for path in modules], source)
        try:
            terminal.expect(b"Process steps (select 1-4)")
            terminal.send(b"2")
            terminal.expect(b"Step 2 of 3 (step-2)")
            terminal.send(b"\t\t\t\t")
            terminal.send(b"Verified")
            terminal.expect(b"> Verified")
            terminal.send(b"\r")
            terminal.send(b"\t\t\t")
            terminal.send(b"q")
            terminal.finish()
        finally:
            terminal.close()
    elif args.mode == "application-packages":
        for app in ("graph", "map"):
            terminal = Terminal(["node", str(source / "web/ui/run-package.mjs"),
                                 str(source / f"examples/ui/app-effects/{app}.package.json"),
                                 str(build), "ansi"], source)
            try:
                if app == "graph":
                    terminal.expect(b"Graph objects")
                    terminal.send(b"c")
                    terminal.expect(b"C: 1")
                    terminal.send(b"v")
                    terminal.expect(b"unsupported_capability")
                else:
                    terminal.expect(b"Map cell viewport 4x4")
                    terminal.send(b"t")
                    terminal.expect(b"Turn: 2 Unit x: 20480")
                    terminal.expect(b"unsupported_capability")
                terminal.send(b"q")
                terminal.finish()
            finally:
                terminal.close()
    elif args.mode == "scene-editors":
        shared = [binary / name for name in ("ui_ansi", "ui_dialogs", "ui_terminal_view",
                  "ui_local_resources", "ui_scene", "ui_contract", "ui_catalog", "ui", "library")]
        for app in ("graph", "map"):
            launcher = build / f"examples/ui/scene/{app}_editor_ansi"
            feature = build / "examples/ui/scene/scene_editors"
            terminal = Terminal([vm] + [str(path) for path in [launcher, feature] + shared], source)
            try:
                if app == "graph":
                    terminal.expect(b"Graph objects")
                    terminal.expect(b"node-a")
                    terminal.send(b"c")
                    terminal.expect(b"C: 1")
                    terminal.send(b"m")
                    terminal.expect(b"A: 10240")
                    terminal.send(b"u")
                    terminal.expect(b"A: 7680")
                else:
                    terminal.expect(b"Map cell viewport 4x4")
                    terminal.expect(b"+--+--+--+--+")
                    terminal.expect(b"|B |  |  |  |")
                    terminal.expect(b"|^^|__|__|^^|")
                    terminal.send(b"t")
                    terminal.expect(b"|  |B |  |  |")
                    terminal.expect(b"Turn: 2 Unit x: 20480")
                    terminal.send(b"z")
                    terminal.expect(b"Scale: 128")
                    terminal.send(b"p")
                    terminal.expect(b"Pan: 4096")
                terminal.send(b"q")
                terminal.finish()
            finally:
                terminal.close()
    else:
        if args.mode == "app-gui":
            modules = [build / "examples/ui/text-inspector/text_inspector_gui_macro_ansi",
                       build / "examples/ui/text-inspector/text_inspector_gui_macro",
                       build / "examples/ui/text-inspector/text_inspector"]
        else:
            modules = [build / "examples/ui/text-inspector/text_inspector_ansi",
                       build / "examples/ui/text-inspector/text_inspector"]
        modules += [binary / name for name in ("ui_ansi", "ui_dialogs", "ui_terminal_view",
                    "ui_local_resources", "ui_contract", "ui_catalog", "ui", "library")]
        terminal = Terminal([vm] + [str(path) for path in modules], source)
        try:
            terminal.expect(b"Status: Ready")
            terminal.send(b"o")
            terminal.expect(b"Open a text file")
            terminal.resize(20, 5)
            terminal.expect(b"Resize terminal")
            terminal.resize(80, 24)
            terminal.expect(b"Open a text file")
            terminal.send(b"\x1b")
            terminal.expect(b"Open cancelled")
            terminal.send(b"o")
            terminal.expect(b"Open a text file")
            path = source / "examples/ui/text-inspector/fixtures/sample.txt"
            terminal.send(b"\x1b[200~" + str(path).encode() + b"\x1b[201~\r")
            terminal.expect(b"Count complete")
            terminal.send(b"c")
            terminal.expect(b"Clear results?")
            terminal.send(b"\x1b")
            terminal.expect(b"Clear cancelled")
            terminal.send(b"c")
            terminal.expect(b"Clear results?")
            # Ignored ordinary text must not move confirmation focus to the
            # file editor. Enter still operates the default OK button.
            terminal.send(b"ignored\r")
            terminal.expect(b"Status: Ready")
            terminal.send(b"c")
            terminal.expect(b"Clear results?")
            terminal.resize(40, 12)
            terminal.expect(b"Clear results?")
            # Click the rendered OK button (zero-based 2,4 => SGR 3,5).
            terminal.send(b"\x1b[<0;3;5M\x1b[<0;3;5m")
            terminal.expect(b"Status: Ready")
            # At 40 columns the Quit button is clipped and its shortcut is inactive.
            terminal.resize(80, 24)
            terminal.expect(b"[ Quit ]")
            terminal.send(b"q")
            terminal.finish()
        finally:
            terminal.close()
    print("PASS: real PTY", args.mode, "input, resize, dialogs and restoration")


if __name__ == "__main__":
    main()
