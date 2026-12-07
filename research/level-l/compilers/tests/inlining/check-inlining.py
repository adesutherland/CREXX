#!/usr/bin/env python3
"""Finite compiler/LP1 consumer checks against independently handwritten RXAS."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


def procedures(text):
    found = {}
    current = None
    for line in text.splitlines():
        header = re.match(r'^([A-Za-z_][A-Za-z_0-9]*)\(\)\s', line)
        if header:
            current = header.group(1)
            found[current] = []
        elif current:
            instruction = line.split(' * ', 1)[0].strip()
            if instruction and not instruction.startswith(('.', '/*', '*')) and not instruction.endswith(':'):
                found[current].append(instruction)
    return found


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--work', type=Path, required=True)
    parser.add_argument('--mode', choices=('opt', 'noopt'), default='opt')
    parser.add_argument('--vm', default='rxbvm')
    parser.add_argument('--only', choices=('local', 'cross'))
    args = parser.parse_args()
    build = args.build.resolve()
    args.work.mkdir(parents=True, exist_ok=True)
    fixtures = Path(__file__).resolve().parent
    tools = build / 'bin'
    suffix = '.exe' if os.name == 'nt' else ''
    compiler = build / 'research/level-l/compilers/backend' / args.mode / 'llrxc-g-linked.rxbin'

    def tool(name):
        return tools / (name + suffix)

    with tempfile.TemporaryDirectory(prefix='prepared-g-', dir=args.work) as scratch:
        work = Path(scratch)
        runtime = work / 'runtime'
        runtime.mkdir()
        shutil.copy2(tools / 'library.rxbin', runtime / 'library.rxbin')
        environment = dict(os.environ, PATH=str(work / 'empty-path'))
        environment.pop('CREXX_L_INLINER_HOT', None)

        def run(command):
            result = subprocess.run([str(item) for item in command], cwd=work,
                                    env=environment, capture_output=True, timeout=300)
            assert result.returncode == 0, (command, result.returncode,
                                           result.stdout[-5000:], result.stderr[-5000:])
            return result

        def compile_source(source, name, inline=True):
            assembly = work / (name + '.rxas')
            run([tool(args.vm), compiler, '-a', *([] if inline else ['-n']),
                 '-i', runtime, '-o', assembly, source])
            # Only the language-owned fresh executable wrapper has VM entry
            # defaults; ordinary procedures and provider graphs stay callable.
            headers = re.findall(r'^(\w+)\(\)([^\n]*)', assembly.read_text(encoding='utf-8'), re.M)
            for procedure, attributes in headers:
                assert ('.entry=program-default' in attributes) == (procedure == 'main'), (procedure, attributes)
            run([tool('rxas'), '-n', assembly])
            return assembly

        def link(name, inputs, prepared=False):
            image = work / (name + '.rxbin')
            result = run([tool('rxlink'), *(['--inline-prepared', '--inline-policy', 'all-legal'] if prepared else []),
                          '-o', image, *inputs, runtime / 'library.rxbin'])
            return image, result

        def execute(image, expected):
            actual = run([tool(args.vm), image]).stdout.replace(b'\r\n', b'\n')
            assert actual == expected, (image.name, expected, actual)

        def handwritten(name, expected):
            assembly = work / (name + '-hand.rxas')
            shutil.copy2(fixtures / (name + '-hand.rxas'), assembly)
            run([tool('rxas'), '-n', assembly])
            image, _ = link(name + '-hand', [assembly.with_suffix('.rxbin')])
            execute(image, expected)

        if args.only in (None, 'local'):
            expected = b'14\n9\n11\n1\n2\n12\n10\n78\n7\n'
            handwritten('local', expected)
            for inline in (False, True):
                assembly = compile_source(fixtures / 'local-g.crexx', 'local-' + str(int(inline)), inline)
                image, _ = link(assembly.stem, [assembly.with_suffix('.rxbin')])
                execute(image, expected)
                if inline:
                    text = assembly.read_text(encoding='utf-8')
                    bodies = procedures(text)
                    assert not any(re.match(r'call[1-4]?\s', line) for line in bodies['llf1']), bodies['llf1']
                    assert not any(line.startswith('copy ') for line in bodies['llf1']), bodies['llf1']
                    assert all('llf' + str(n) in bodies and 'llp' + str(n) in bodies for n in range(2, 8))
                    normal_loop_copies = [line for line in bodies['llf6'] if line.startswith('copy ')]
                    prepared_loop_copies = [line for line in bodies['llp6'] if line.startswith('copy ')]
                    assert len(normal_loop_copies) == 1 and re.fullmatch(r'copy r\d+,a1', normal_loop_copies[0]), normal_loop_copies
                    assert len(prepared_loop_copies) == 2 and re.fullmatch(r'copy r\d+,a1', prepared_loop_copies[0]) and re.fullmatch(r'copy a0,r\d+', prepared_loop_copies[1]), prepared_loop_copies
                    leaf = bodies['llp2']
                    assert [line.split()[0] for line in leaf] == ['copy', 'iadd', 'copy', 'ret'], leaf
                    assert leaf[-1] == 'ret' and sum(line == 'ret' for line in leaf) == 1, leaf
                    assert any(line.startswith('copy a0,') for line in leaf), leaf
                    assert not any(re.match(r'(?:call[1-4]?|link|swap|numsci|numeng|getnum\w+|setnum\w+|refexpire|null)\b', line) for line in leaf), leaf
                    # The authored sumto hand target branches directly on its
                    # integer operands and increments by the immediate one.
                    # Check both construction routes before native assembly.
                    for label in ('llf6', 'llp6'):
                        loop = bodies[label]
                        assert not any(re.match(r'i(?:eq|ne|gt|gte|lt|lte)\s', line) for line in loop), loop
                        assert any(re.match(r'b(?:eq|ne|gt|ge|lt|le)\s', line) for line in loop), loop
                        assert any(re.fullmatch(r'iadd r\d+,r\d+,1', line) for line in loop), loop
                    assert '.inlineframe ' in text and '.inlinemap ' in text

        if args.only in (None, 'cross'):
            expected = b'8\n'
            handwritten('cross', expected)
            provider = compile_source(fixtures / 'provider-g.crexx', 'inlineprovider')
            shutil.copy2(provider.with_suffix('.rxbin'), runtime / 'inlineprovider.rxbin')
            caller = compile_source(fixtures / 'caller-g.crexx', 'caller')
            inputs = [caller.with_suffix('.rxbin'), provider.with_suffix('.rxbin')]
            normal, _ = link('cross-normal', inputs)
            expanded, report = link('cross-expanded', inputs, True)
            execute(normal, expected)
            execute(expanded, expected)
            assert b'RXLINK_PREPARED|selected=1|' in report.stderr, report.stderr
            dumps = []
            for image in (normal, expanded):
                output = image.with_suffix('.rxas')
                run([tool('rxdas'), '-o', output, image])
                dumps.append(output.read_text(encoding='utf-8'))
            calls = [len(re.findall(r'^\s*call[1-4]?\s', text, re.M | re.I)) for text in dumps]
            assert calls[0] - calls[1] == 1, calls
            assert 'inlineprovider.bump' in dumps[1], 'normal provider export must remain'

            # One ordinary native-assembly contrast tests LP1's supported
            # optimized call/return shapes, without a mode or VM matrix.
            optimized_inputs = []
            for source in (caller, provider):
                assembly = work / (source.stem + '-optimized.rxas')
                shutil.copy2(source, assembly)
                run([tool('rxas'), assembly])
                optimized_inputs.append(assembly.with_suffix('.rxbin'))
            optimized, optimized_report = link('cross-optimized', optimized_inputs, True)
            execute(optimized, expected)
            assert b'RXLINK_PREPARED|selected=1|' in optimized_report.stderr, optimized_report.stderr

            # Same cross cell: the compiler owns five-field numeric setup and
            # both normal and synchronous outward restoration. Neither handler
            # nor expected output repairs state after entry.
            numeric_expected = b'0.333333333333333333\nnormal-restored\ncold-restored\n'
            handwritten('numeric', numeric_expected)
            provider_text = provider.read_text(encoding='utf-8')
            descriptor = re.search(r'\.meta\s+"inlineprovider\.quotient"="\.inline"\s+"LP1;prepared=([A-Za-z_][A-Za-z_0-9]*);arity=1;result=1"', provider_text)
            assert descriptor, 'compiler must publish the numeric prepared form'
            numeric_body = procedures(provider_text)[descriptor[1]]
            numeric_ops = [line.split()[0] for line in numeric_body]
            getters = {'getnumdgts', 'getnumfuz', 'getnumfrm', 'getnumcas', 'getnumstd'}
            setters = {'setnumdgts', 'setnumfuz', 'setnumfrm', 'setnumcas', 'setnumstd'}
            assert getters <= set(numeric_ops) and setters <= set(numeric_ops), numeric_body
            assert max(n for n, op in enumerate(numeric_ops) if op in getters) < min(n for n, op in enumerate(numeric_ops) if op in setters), numeric_body
            assert 'ddiv' in numeric_ops and 'dtos' in numeric_ops, numeric_body
            for field in ('digits', 'fuzz', 'form', 'case', 'standard'):
                assert re.search(r'\.inlineexit\s+[^\n]*,"' + field + r'",r\d+', provider_text), field
            numeric_caller = work / 'numeric-caller.rxas'
            shutil.copy2(fixtures / numeric_caller.name, numeric_caller)
            run([tool('rxas'), '-n', numeric_caller])
            numeric_inputs = [numeric_caller.with_suffix('.rxbin'), provider.with_suffix('.rxbin')]
            numeric_normal, _ = link('numeric-normal', numeric_inputs)
            numeric_expanded, numeric_report = link('numeric-expanded', numeric_inputs, True)
            execute(numeric_normal, numeric_expected)
            execute(numeric_expanded, numeric_expected)
            assert b'RXLINK_PREPARED|selected=2|' in numeric_report.stderr, numeric_report.stderr
            numeric_dumps = []
            for image in (numeric_normal, numeric_expanded):
                output = image.with_suffix('.rxas')
                run([tool('rxdas'), '-o', output, image])
                numeric_dumps.append(output.read_text(encoding='utf-8'))
            numeric_calls = [len(re.findall(r'^\s*call[1-4]?\s', text, re.M | re.I)) for text in numeric_dumps]
            assert numeric_calls[0] - numeric_calls[1] == 2, numeric_calls
            assert 'inlineprovider.quotient' in numeric_dumps[1], 'normal numeric provider export must remain'
    print('COMPILER_PREPARED_INLINE|PASS')


if __name__ == '__main__':
    main()
