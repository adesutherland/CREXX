#!/usr/bin/env python3
"""Verify exact array signatures and runtime interchange across Level B producers."""
import argparse
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory


HERE = Path(__file__).resolve().parent
OPEN_ARRAY = r'\.int\[\*\]'


def run(directory, *command):
    p = subprocess.run(command, cwd=directory, capture_output=True, text=True, encoding='utf-8', timeout=150)
    if p.returncode or p.stderr:
        raise AssertionError(f'{command}: exit {p.returncode}\n{p.stdout[-1700:]}\n{p.stderr[-1700:]}')
    return p.stdout


def signature(text, symbol, result, args):
    pattern = rf'\.meta\s+"{re.escape(symbol)}"\s*=\s*"b"\s+"{result}"\s+\S+\(\)\s+"{args}"'
    if not re.search(pattern, text):
        raise AssertionError(f'missing {pattern}')


def main():
    parser = argparse.ArgumentParser()
    for name in ('compiler', 'native-compiler', 'rxas', 'rrxas', 'link'):
        parser.add_argument('--' + name, required=True, type=Path)
    parser.add_argument('--vm', action='append', required=True, type=Path)
    a = parser.parse_args()
    with TemporaryDirectory(prefix='llb-array-wire-') as tmp:
        work = Path(tmp)

        def build(pure, source, stem, imports=None):
            asm = stem.with_suffix('.rxas')
            image = stem.with_suffix('.rxbin')
            options = ['-i', imports] if imports else []
            if pure:
                run(work, a.compiler, *options, '-o', asm, source)
                run(work, a.rrxas, '-o', image, asm)
            else:
                run(work, a.native_compiler, '-x', '--no-exe-import', *options, '-o', stem, source)
                run(work, a.rxas, '-n', '-o', stem, asm)
            return image, asm.read_text(encoding='utf-8')

        def execute(client, provider, expected):
            linked = work / 'linked.rxbin'
            run(work, a.link, '-o', linked, client, provider)
            for vm in a.vm:
                output = run(work, vm, linked)
                if output != expected:
                    raise AssertionError(f'{vm.name}: {output!r} != {expected!r}')

        for pure in (False, True):
            root = work / ('pure' if pure else 'native')
            root.mkdir()
            provider, declarations = build(pure, HERE / 'array-wire-provider.crexx', root / 'wirecase')
            signature(declarations, 'wirecase.update', OPEN_ARRAY, 'expose data=' + OPEN_ARRAY)
            signature(declarations, 'wirecase.concrete.items', OPEN_ARRAY, '')
            if not re.search(r'\.meta\s+"wirecase.source"\s*=\s*"method"\s+"items"\s+"'
                             + OPEN_ARRAY + r'"\s+""\s+\.member', declarations):
                raise AssertionError('missing canonical interface return type')
            client, imports = build(not pure, HERE / 'array-wire-consumer.crexx', work / 'client', root)
            signature(imports, 'wirecase.update', OPEN_ARRAY, 'expose data=' + OPEN_ARRAY)
            if 'rxsig1|items|.int[*]|' not in imports:
                raise AssertionError('dynamic method descriptor lost its returned array type')
            execute(client, provider, '42 42 7\n')

        # This external producer uses source shorthand and spaces. The import
        # record must preserve its original wire fields.
        root = work / 'supplied'
        root.mkdir()
        source = root / 'foreign.rxas'
        source.write_text('.globals=0\nexternal() .locals=0 .expose=foreign.echo\n'
                          '.meta "foreign.echo"="b" ".int[]" external() "expose data = .int[]"\n'
                          'ret a1\n', encoding='utf-8')
        provider = root / 'foreign.rxbin'
        run(work, a.rrxas, '-o', provider, source)
        main = work / 'foreign-client.crexx'
        main.write_text('options levelb\nimport foreign\nmain: procedure = .int\n'
                        '  data = .int[]\n  data[1] = 8\n  result = foreign..echo(data)\n'
                        '  say result[1]\n  return 0\n', encoding='utf-8')
        client, imports = build(True, main, work / 'foreign-client', root)
        signature(imports, 'foreign.echo', r'\.int\[\]', r'expose data = \.int\[\]')
        execute(client, provider, '8\n')

        # File-level ARG declares the synthetic main's argv array.
        script = work / 'argv.crexx'
        script.write_text('options levelb\narg words = .string[]\nsay words[0]\n'
                          'if words[0] > 0 then say words[1]\nreturn 0\n', encoding='utf-8')
        image, text = build(True, script, work / 'argv')
        signature(text, 'argv.main', r'\.int', r'words=\.string\[\*\]')
        for vm in a.vm:
            if run(work, vm, image) != '0\n' or run(work, vm, image, '-a', 'first value', 'two') != '2\nfirst value\n':
                raise AssertionError(f'{vm.name}: incorrect script arguments')
    print('LLB|array-wire|PASS')


if __name__ == '__main__':
    main()
