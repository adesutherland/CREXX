"""Guard public compiler exit availability even when the local bin is warm."""
import importlib.util
from pathlib import Path
import tempfile
import unittest

SPEC = importlib.util.spec_from_file_location("inputs", Path(__file__).parents[1] / "qa-compiler-inputs.py")
inputs = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(inputs)


class CompilerInputs(unittest.TestCase):
    def test_windows_invocations_and_exit_free_sibling(self):
        command = (r'"D:\seed tools\bin\rxc.exe" -x -o first test.crexx && '
                   r'D:\stage\bin\rxc.exe -i "D:\imports;D:\other imports" -o second test.crexx')
        self.assertEqual(list(inputs.compiler_roots(command)), [["D:/imports", "D:/other imports"]])

    def test_rules_without_a_runtime_are_detected_before_execution(self):
        with tempfile.TemporaryDirectory(prefix="compiler inputs ") as work:
            root = Path(work)
            imports = root / "private"
            imports.mkdir()
            # Real files must not be mistaken for declared inputs.
            for name in ("library.rxbin", "rxcexits.rxbin"):
                (imports / name).write_text("warm")
            (root / "input.crexx").touch()
            arg = f'-i "{imports.as_posix()}"'
            compiler = '"/seed tools/bin/rxc"'

            def verify(flags, dependencies):
                (root / "build.ninja").write_text(
                    "rule CUSTOM_COMMAND\n"
                    f"  command = {compiler} {flags} -o result input.crexx\n"
                    "build exits: phony private/rxcexits.rxbin\n"
                    f"build result.rxas: CUSTOM_COMMAND input.crexx {dependencies}\n")
                inputs.check(root.resolve())

            both = "private/library.rxbin || exits"
            verify(arg, both)
            with self.assertRaisesRegex(ValueError, r"no dependency on rxcexits\.rxbin"):
                verify(arg, "private/library.rxbin")
            with self.assertRaisesRegex(ValueError, r"no dependency on library\.rxbin"):
                verify(arg, "|| exits")
            with self.assertRaisesRegex(ValueError, "2 missing inputs"):
                verify("", both)
            with self.assertRaisesRegex(ValueError, "2 missing inputs"):
                verify(f'{arg} -o another input.crexx && {compiler} -n', both)
            with self.assertRaisesRegex(ValueError, "No exit-enabled"):
                verify("-x", "")
