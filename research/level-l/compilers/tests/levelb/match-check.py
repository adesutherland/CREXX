#!/usr/bin/env python3
"""Class-side Level B match contracts and factory dispatch on both VMs."""
import argparse
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory


HERE = Path(__file__).resolve().parent
NATIVE_FIXTURES = HERE.parents[4] / 'compiler/tests/rexx_src'


def run(work, *command, status=0, diagnostic=''):
    process = subprocess.run(command, cwd=work, text=True, capture_output=True, encoding='utf-8', timeout=240)
    output = process.stdout + process.stderr
    correct_status = process.returncode == status if status is not None else process.returncode != 0
    if not correct_status or diagnostic not in output or (status == 0 and process.stderr):
        raise AssertionError(f'{command} returned {process.returncode}\n{output[-2500:]}')
    return output


def main():
    parser = argparse.ArgumentParser()
    for option in ('compiler', 'rrxas', 'link'):
        parser.add_argument('--' + option, type=Path, required=True)
    parser.add_argument('--vm', action='append', type=Path, required=True)
    args = parser.parse_args()
    with TemporaryDirectory(prefix='llb-match-') as temp:
        work = Path(temp)
        same = NATIVE_FIXTURES / 'interface_match_same_module.crexx'
        refused = NATIVE_FIXTURES / 'interface_match_reject_single.crexx'
        cases = [
            (same, 'car:car alpha\nbike:bike beta\ntruck:other\ncar:named:car gamma\n'
                   'bike:named:bike delta\ntruck:named:other\n'),
            (HERE / 'match-tie.crexx', 'alpha\nzebra\n'),
            (refused, None),
        ]
        for source, expected in cases:
            assembly = work / (source.stem + '.rxas')
            image = work / (source.stem + '.rxbin')
            linked = work / 'program.rxbin'
            run(work, args.compiler, '-o', assembly, source)
            text = assembly.read_text(encoding='utf-8').replace(r'\xC2\xA7', '§')
            if source == same:
                for owner in ('car', 'bike'):
                    for suffix in ('', '.from_name'):
                        symbol = f'interface_match_same_module.{owner}.§match{suffix}'
                        shape = (rf'\.meta\s+"{re.escape(symbol)}"="b"\s+"\.int"\s+'
                                 rf'{re.escape("§" + symbol)}\(\)\s+"name=\.string"')
                        if not re.search(shape, text):
                            raise AssertionError(f'missing class-side match signature for {symbol}')
            run(work, args.rrxas, '--work', '8000000', '-o', image, assembly)
            run(work, args.link, '-o', linked, image)
            for vm in args.vm:
                if expected is None:
                    run(work, vm, linked, status=None,
                        diagnostic='No matching interface factory provider for interface_match_reject_single.vehicle')
                else:
                    output = run(work, vm, linked)
                    if output != expected:
                        raise AssertionError(f'{source.name}, {vm}: {output!r} != {expected!r}')

        def reject(source, diagnostic):
            out = work / 'previous.rxas'
            out.write_text('previous\n', encoding='utf-8')
            run(work, args.compiler, '-o', out, source, status=1, diagnostic=diagnostic)
            if out.read_text(encoding='utf-8') != 'previous\n':
                raise AssertionError(f'{source.name} rejection changed the previous output')

        reject(NATIVE_FIXTURES / 'interface_match_without_factory.crexx', 'match requires a paired factory')
        reject(NATIVE_FIXTURES / 'interface_match_bad_args.crexx', 'match arguments differ from paired factory')
        source = work / 'invalid.crexx'
        for body, diagnostic in (
            ('*: match\n  return 1', 'missing class for match'),
            ('thing: interface\n  *: match\n  arg x = .int', 'match requires a concrete class'),
            ('thing: class\n  *: match = .string\n    return 1', 'invalid result declaration'),
            ('thing: class\n  *: match\n    arg expose x = .int\n    return x\n'
             '  *: factory\n    arg x = .int\n    return', 'match arguments differ from paired factory'),
        ):
            source.write_text('options levelb\n' + body + '\n', encoding='utf-8')
            reject(source, diagnostic)
    print('LLB|factory-match|PASS')


if __name__ == '__main__':
    main()
