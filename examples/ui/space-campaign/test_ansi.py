"""A real-terminal journey through the first prospect's semantic host."""
import argparse
import pathlib
import sys


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", required=True, type=pathlib.Path)
    parser.add_argument("--source", required=True, type=pathlib.Path)
    args = parser.parse_args()
    build, source = args.build.resolve(), args.source.resolve()
    sys.path.insert(0, str(source / "lib/plugins/console/tests"))
    from pty_checks import Terminal

    example = build / "examples/ui/space-campaign"
    binary = build / "bin"
    modules = [example / name for name in
               ("space_campaign_ansi", "space_campaign_ui", "space_campaign_simulation", "space_campaign")]
    modules += [binary / name for name in
                ("ui_ansi", "ui_dialogs", "ui_terminal_view",
                 "ui_local_resources", "ui_contract", "ui_catalog", "ui", "library")]
    terminal = Terminal([str(binary / "rxvm")] + [str(path) for path in modules], source)
    try:
        terminal.expect(b"The First Prospect")
        terminal.expect(b"union-carrier")
        terminal.send(b"n")
        terminal.expect(b"tick 1 of 32")
        terminal.send(b"\t\t\t\t")
        terminal.expect(b"> Proceed with caution near Kestrel")
        terminal.send(b"Route may be contested")
        terminal.expect(b"> Route may be contested")
        terminal.send(b"\r\t\r")
        terminal.expect(b"to union-carrier: pending radio")
        for tick in (5, 9, 13, 17, 21):
            terminal.send(b"d")
            terminal.expect(f"tick {tick} of 32".encode())
        terminal.expect(b"[ Quit ]")
        frame = terminal.output.rsplit(b"\x1b[2J", 1)[-1]
        assert b"Reports received at HQ: " in frame
        assert b"Reports received at HQ: 0" not in frame, "courier reports not shown"
        assert b"[ Next 6 hours ]" in frame and b"[ Quit ]" in frame, "controls clipped after reports"
        terminal.send(b"q")
        terminal.finish()
        print("PASS: space campaign ANSI terminal and cleanup")
    finally:
        terminal.close()


if __name__ == "__main__":
    main()
