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
        terminal.send(b"q")
        terminal.finish()
        print("PASS: space campaign ANSI terminal and cleanup")
    finally:
        terminal.close()


if __name__ == "__main__":
    main()
