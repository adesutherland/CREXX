"""Assemble the independent graph fixture, then load the Rexx-produced image."""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


def run(command, directory):
    result = subprocess.run(command, cwd=directory, capture_output=True, text=True)
    if result.returncode or result.stderr:
        raise RuntimeError(f'{command[0]} returned {result.returncode}\n'
                           f'{result.stdout}\n{result.stderr}')
    return result.stdout


def main():
    assembler, vm, suite, source, base, sdk = map(Path, sys.argv[1:])
    with TemporaryDirectory(prefix='llrxgraph-') as directory:
        fixture = Path(directory) / 'semantic'
        emitted = Path(directory) / 'encoded.rxbin'
        run([assembler, '-n', '-o', fixture, source], directory)
        report = run([vm, '--no-autoload', suite, '-a', fixture.with_suffix('.rxbin'),
                      emitted, base, sdk], directory)
        if report.splitlines()[-1:] != ['failures=0']:
            raise RuntimeError(f'graph checks failed\n{report}')
        observed = run([vm, '--no-autoload', emitted], directory)
        if observed.splitlines() != ['GRAPH|OK']:
            raise RuntimeError(f'unexpected encoded program output {observed!r}')
        print(report, end='')


if __name__ == '__main__':
    main()
