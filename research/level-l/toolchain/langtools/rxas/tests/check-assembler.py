#!/usr/bin/env python3
"""Finite RXAS OFF grammar/format, hand-target and installed-command panel."""
import argparse
from collections import Counter
import difflib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time


# These are maintained independent fixtures, selected by distinct format duties.
NATIVE_FIXTURES = (
    'tests/ascommon.rxas',
    'assembler/parsingtests/test_01_init.rxas',
    'langtools/tests/metadata-definition.rxas',
    'langtools/tests/metadata-import.rxas',
    'disassembler/tests/tests_disassembler_roundtrip.rxas',
    'disassembler/tests/tests_disassembler_imported.rxas',
    'interpreter/tests/tests_jump_table.rxas',
    'interpreter/tests/tests_jump_table_hash_edges.rxas',
    'interpreter/tests/tests_jump_table_rexx_strings.rxas',
)
HAND_OUTPUTS = {
    'local-hand': b'14\n9\n11\n1\n2\n12\n10\n78\n7\n',
    'cross-hand': b'8\n',
    'numeric-hand': b'0.333333333333333333\nnormal-restored\ncold-restored\n',
}


def require_resource_warning(stderr):
    lines = stderr.splitlines()
    pattern = (rb'LL_RESOURCE_WARNING\|phase_metric=[A-Za-z0-9._-]+'
               rb'\|threshold=-?[0-9]+\|used=[0-9]+\|count=[0-9]+'
               rb'\|width=[1-9][0-9]*\|observed=[0-9]+'
               rb'\|basis=owner_allowance\|action=continue')
    assert lines and all(re.fullmatch(pattern, line) for line in lines), stderr


def canonical(text):
    """Discard dump comments/spacing and normalize only generated pool names.

    Registers, instructions, addresses in real labels, metadata order and every
    quoted payload remain significant. Pool offsets are not portable identities.
    """
    aliases = {}
    tables = {}
    for line in text.splitlines():
        alias = re.match(r'\s*\.const\s+(§rxdas\.const\.[0-9a-f]+)\s', line)
        table = re.match(r'\s*\.jtable\s+jtable_([0-9a-f]+)\s', line)
        if alias:
            aliases[alias[1]] = f'§constant{len(aliases)}'
        if table:
            tables[table[1]] = str(len(tables))
    result = []
    for line in text.splitlines():
        quote = None
        escaped = False
        kept = []
        for char in line:
            if quote:
                kept.append(char)
                if escaped:
                    escaped = False
                elif char == '\\':
                    escaped = True
                elif char == quote:
                    quote = None
            elif char in ('"', "'"):
                quote = char
                kept.append(char)
            elif char == '*':
                break
            elif char.isspace():
                if kept and kept[-1] != ' ':
                    kept.append(' ')
            else:
                kept.append(char)
        line = ''.join(kept).strip()
        if not line:
            continue
        # Replace identifiers outside literal text, never payload substrings.
        pieces = re.split(r'("(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\')', line)
        for index in range(0, len(pieces), 2):
            part = pieces[index]
            part = re.sub(r'§rxdas\.const\.[0-9a-f]+',
                          lambda match: aliases[match[0]], part)
            part = re.sub(r'\bjtable_([0-9a-f]+)\b',
                          lambda match: 'table_' + tables[match[1]], part)
            # Synthetic case-label ordinals reflect packed-tree traversal,
            # not the case's semantic key or physical instruction target.
            part = re.sub(r'\bjt_[0-9a-f]+_case_\d+:\s*', '', part)
            pieces[index] = part
        result.append(''.join(pieces))
    ordered = []
    cases = []
    for line in result:
        if line.startswith('.jcase '):
            cases.append(line)
        else:
            ordered.extend(sorted(cases))
            cases.clear()
            ordered.append(line)
    ordered.extend(sorted(cases))
    return '\n'.join(ordered)


def opcode_inventory(root):
    """One witness per published mnemonic/signature, never an execution matrix."""
    definitions = (root / 'binutils/include/rxdefs.h').read_text()
    formats = dict(re.findall(r'^#define\s+(FMT_\w+)\s+"([A-Z]*)"', definitions, re.M))
    operations = re.findall(r'^X\((\w+),\s*(\d+),\s*(FMT_\w+|"[A-Z]*"),',
                            (root / 'binutils/include/rxops.h').read_text(), re.M)
    lines = ['.globals=0', 'main() .locals=0', 'ret 0', 'inventory() .locals=64']
    expected = [45]  # authored main RET_INT, not captured assembler output
    values = {'I': '1', 'F': '1.5', 'D': '1d', 'C': "'A'", 'B': '0x01',
              'S': '"x"', 'L': 'inventory_done', 'P': 'inventory_helper()'}
    for name, opcode, signature in operations:
        if name.startswith('RESERVED_') or name in ('INULL', 'INTERRUPT', 'IUNKNOWN'):
            continue
        signature = formats[signature] if signature.startswith('FMT_') else signature.strip('"')
        mnemonic = name.split('_', 1)[0].lower()
        operands = [f'r{index}' if kind == 'R' else values[kind]
                    for index, kind in enumerate(signature)]
        if mnemonic == 'resolvemethod':
            operands[2] = '"rxsig1|inventory_method|.void|"'
        elif mnemonic == 'resolvefactory':
            operands[1] = '"rxsig1|inventory.shape|.shape|"'
        elif mnemonic in ('objtype', 'objuninit', 'istype', 'checktype'):
            operands[-1] = '".int"'
        if mnemonic in ('jumps', 'jumpr', 'jumpn', 'jumpb', 'jumpbs', 'jumpi'):
            table = 'inventory_table_' + opcode
            literal = '1' if mnemonic == 'jumpi' else ('0x01' if mnemonic in ('jumpb', 'jumpbs') else '"1"')
            lines.extend(['.jtable ' + table + ' linear',
                          table + '_case: .jcase ' + table + ' ' + literal])
            operands[-1] = table
        lines.append(mnemonic + (' ' + ','.join(operands) if operands else ''))
        expected.append(int(opcode))
    lines.extend(['inventory_done:', 'ret 0', 'inventory_helper() .locals=0', 'ret 0'])
    expected.extend([45, 45])
    return '\n'.join(lines) + '\n', expected


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--work', type=Path, required=True)
    parser.add_argument('--installed', type=Path)
    parser.add_argument('--installed-library', type=Path)
    parser.add_argument('--native-tools', type=Path)
    parser.add_argument('--native-baseline', type=Path)
    parser.add_argument('--case', action='append', default=[])
    parser.add_argument('--without-source-consumers', action='store_true')
    parser.add_argument('--work-cap', type=int, default=1000000)
    parser.add_argument('--byte-cap', type=int, default=67108864)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[6]
    build = args.build.resolve()
    tools = build / 'bin'
    native_tools = args.native_tools.resolve() if args.native_tools else tools
    suffix = '.exe' if os.name == 'nt' else ''
    command = (args.installed.resolve() / 'bin' if args.installed else tools) / ('rrxas' + suffix)
    args.work.mkdir(parents=True, exist_ok=True)
    selected = set(args.case)
    seen = set()
    with tempfile.TemporaryDirectory(prefix='rxas-off-', dir=args.work) as temporary:
        work = Path(temporary)
        environment = dict(os.environ, PATH=str(work / 'empty-path'))
        environment.pop('CREXX_L_INLINER_HOT', None)
        environment.pop('CREXX_PROVIDER_PATH', None)

        def tool(name, native=False):
            return (native_tools if native else tools) / (name + suffix)

        def run(argv, success=True, timeout=180):
            result = subprocess.run([str(item) for item in argv], cwd=work,
                                    env=environment, capture_output=True, timeout=timeout)
            assert (result.returncode == 0) == success, (argv, result.returncode,
                    result.stdout[-5000:], result.stderr[-5000:])
            return result

        def wanted(name):
            seen.add(name)
            return not selected or name in selected

        def disassemble(image, name, current=False):
            target = work / (name + '.disassembly.rxas')
            run([tool('rxdas', not current), '-p', '-o', target, image])
            return target.read_text()

        def native_image(source, name, current=False):
            directory = work / ('native-' + name)
            directory.mkdir()
            copied = directory / source.name
            shutil.copy2(source, copied)
            target = directory / source.with_suffix('.rxbin').name
            run([tool('rxas', not current), '-n', '-o', target.with_suffix(''), copied])
            return target

        def assemble(source, name):
            target = work / (name + '.rxbin')
            started = time.monotonic()
            report = run([command, '-n', '--work', args.work_cap, '--bytes', args.byte_cap,
                          '-o', target, source])
            elapsed = time.monotonic() - started
            assert target.is_file(), report.stdout
            data = target.read_bytes()
            assert data[:8] == b'cReXx008', (name, 'compatible RXBIN 008 magic')
            print(f'RXAS_OFF_ASSEMBLY|case={name}|seconds={elapsed:.6f}', flush=True)
            return target

        def compare(source, name, baseline=None, current_native=False):
            original = baseline if baseline else native_image(source, name, current_native)
            image = assemble(source, name)
            before = disassemble(original, name + '-native', current_native)
            after = disassemble(image, name + '-research', current_native)
            left, right = canonical(before), canonical(after)
            assert left == right, name + ': canonical disassembly differs\n' + '\n'.join(
                list(difflib.unified_diff(left.splitlines(), right.splitlines(),
                                         fromfile='native OFF', tofile='research OFF'))[:70])
            assert original.read_bytes()[12:16] == b'\x00\x00\x00\x00' and image.read_bytes()[12:16] == b'\x00\x00\x00\x00', (name, 'reserved-zero flags')
            # PROC inventory includes same-start aliases hidden by the ordinary
            # code listing; pool offsets are deliberately absent from the oracle.
            procs = r'\* 0x[0-9a-f]+ PROC (.+)'
            assert sorted(re.findall(procs, before)) == sorted(re.findall(procs, after)), (name, 'physical PROC inventory')
            return image, after

        def execute(name, images, expected, rootmodule=None, library=None, direct=False):
            if direct:
                assert len(images) == 1, 'standalone fixture has one authored module'
                target = images[0]
            else:
                target = work / (name + '-linked.rxbin')
                rootoptions = ['-r', rootmodule] if rootmodule else []
                run([tool('rxlink'), *rootoptions, '-o', target, *images,
                     library if library else tools / 'library.rxbin'])
            started = time.monotonic()
            result = run([tool('rxbvm'), '--no-autoload', target])
            elapsed = time.monotonic() - started
            actual = result.stdout.replace(b'\r\n', b'\n')
            assert actual == expected, (name, expected, actual)
            print(f'RXAS_OFF_RUNTIME|case={name}|seconds={elapsed:.6f}', flush=True)

        if args.installed_library:
            prefix = args.installed_library.resolve()
            runtime = [prefix / 'bin' / name for name in (
                'library.rxbin', 'rxfnsl.rxbin', 'rxfnsl-research-analysis.rxbin',
                'rxfnsl-research-rxas.rxbin', 'rxfnsl-target.rxbin', 'rxfnsl-target-io.rxbin',
                'rxfnsl-rxas-assemble.rxbin', 'llrxastext.rxbin')]
            imports = work / 'installed-imports'
            imports.mkdir()
            for image in runtime:
                assert image.is_file(), ('missing installed dependency', image)
                shutil.copy2(image, imports / image.name)
            client = work / 'installed-client'
            run([tool('rxc'), '-x', '--no-exe-import', '-i', imports, '-o', client,
                 Path(__file__).with_name('assembler-installed.crexx')])
            run([tool('rxas'), client])
            linked = work / 'installed-client-linked.rxbin'
            run([tool('rxlink'), '-o', linked, client.with_suffix('.rxbin'), *runtime])
            generated = work / 'installed-service-output.rxbin'
            report = run([tool('rxbvm'), '--no-autoload', linked,
                          '-a', generated])
            assert report.stdout.replace(b'\r\n', b'\n') == (
                b'RXAS_OFF_SERVICE_INSTALLED|PASS\nRXAS_FAST_SERVICE_INSTALLED|PASS\n'), report.stdout
            assert generated.read_bytes()[:8] == b'cReXx008'
            execute('installed-service-output', [generated], b'42\n', library=runtime[0])
            print('RXAS_OFF_SERVICE_INSTALLED|PASS')
            print('RXAS_FAST_SERVICE_INSTALLED|PASS')
            return

        if args.installed:
            assert not (args.installed / 'bin' / ('rxas' + suffix)).exists(), 'command-only prefix must contain no native assembler'
            source = Path(__file__).with_name('assembler-physical.rxas')
            image = assemble(source, 'installed-physical')
            execute('installed-physical', [image], b'42\n')
            print('RXAS_OFF_INSTALLED|PASS')
            return

        fixtures = root / 'research/level-l/compilers/tests/inlining'
        images = {}
        for name, expected in HAND_OUTPUTS.items():
            if wanted(name):
                source = Path(__file__).with_name('numeric-hand.rxas') if name == 'numeric-hand' else fixtures / (name + '.rxas')
                baseline = args.native_baseline / (name + '.rxbin') if args.native_baseline else None
                if baseline:
                    assert source.read_bytes() == baseline.with_suffix('.rxas').read_bytes(), (name, 'frozen source changed')
                image, _ = compare(source, name, baseline)
                execute(name, [image], expected)

        for index, relative in enumerate(NATIVE_FIXTURES):
            name = Path(relative).stem
            if not wanted(name):
                continue
            source = root / relative
            baseline = None
            if args.native_baseline:
                baseline = args.native_baseline / ('fixture-' + str(index)) / source.with_suffix('.rxbin').name
                assert source.read_bytes() == baseline.with_suffix('.rxas').read_bytes(), (name, 'frozen source changed')
            image, _ = compare(source, name, baseline)
            images[name] = image
            expected = {
                'tests_disassembler_roundtrip': b'PASS: Disassembler Roundtrip',
                'tests_disassembler_imported': b'PASS: Imported Roundtrip',
                'tests_jump_table': b'PASS: Jump Table Linear Ops\n',
                'tests_jump_table_hash_edges': b'PASS: Jump Table Hash Edge Cases\n',
                'tests_jump_table_rexx_strings': b'PASS: Jump Table Rexx String Ops\n',
            }.get(name)
            if expected is not None:
                # These two owners deliberately supply partial metadata/import
                # catalogues, and their maintained roundtrip test executes the
                # standalone modules directly. They are not complete linked
                # interface programs. Link interoperability is covered below.
                direct = name in ('tests_disassembler_roundtrip', 'tests_disassembler_imported')
                execute(name, [image], expected, direct=direct)
        for name in ('assembler-physical', 'assembler-literals', 'assembler-constructors'):
            if not wanted(name):
                continue
            # Escaped CHAR has an independently identified native constructor
            # repair: compare its fixed current owner, never the old wrong byte.
            image, text = compare(Path(__file__).with_name(name + '.rxas'), name,
                                  current_native=name == 'assembler-literals')
            if name == 'assembler-physical':
                procedures = dict((member, (int(address, 16), int(locals_)))
                                  for address, member, locals_ in re.findall(
                                      r'PROC @ 0x([0-9a-f]+) (\w+)\(\) \(locals=(\d+)\)', text))
                assert set(procedures) == {'main', 'first', 'alias', 'tail'}, procedures
                assert procedures['first'] == procedures['alias'], procedures
                assert procedures['tail'][0] > procedures['first'][0], procedures
                execute(name, [image], b'42\n')
            elif name == 'assembler-literals':
                assert 'nan(7ff8000000000042)' in text.lower(), 'NaN payload bits'
                assert '-0.0' in text, 'signed floating zero'
                characters = re.findall(r"\bsay\s+'(.*?)'\s+\* 0x", text, re.S)
                assert characters == ['A', r'\n'], ('independent CHAR bytes65/10 and reassemblable spelling', characters)

        if wanted('opcode-inventory'):
            source = work / 'opcode-inventory.rxas'
            text, expected = opcode_inventory(root)
            source.write_text(text)
            _, disassembly = compare(source, 'opcode-inventory')
            actual = [int(value, 16) for value in re.findall(r'\* 0x[0-9a-f]+:([0-9a-f]{4})\s', disassembly)]
            assert actual == expected, ('one emitted opcode per published signature', Counter(expected) - Counter(actual), Counter(actual) - Counter(expected))
            print(f'RXAS_OFF_CATALOGUE|signatures={len(expected) - 3}|PASS', flush=True)

        if wanted('source-consumers') and not args.without_source_consumers:
            runtime = work / 'imports'
            runtime.mkdir()
            shutil.copy2(tools / 'library.rxbin', runtime / 'library.rxbin')
            compiler = build / 'research/level-l/compilers/backend/opt/llrxc-g-linked.rxbin'
            generated = {}
            for source_name, name in (('local-g', 'local'), ('provider-g', 'inlineprovider'), ('caller-g', 'caller')):
                source = work / (name + '.rxas')
                run([tool('rxbvm'), compiler, '-a', '-i', runtime, '-o', source,
                     fixtures / (source_name + '.crexx')])
                generated[name], _ = compare(source, 'source-' + name)
                if name == 'inlineprovider':
                    shutil.copy2(generated[name], runtime / 'inlineprovider.rxbin')
            numeric, _ = compare(fixtures / 'numeric-caller.rxas', 'source-numeric')
            execute('source-local', [generated['local']], HAND_OUTPUTS['local-hand'])
            execute('source-cross', [generated['caller'], generated['inlineprovider']], HAND_OUTPUTS['cross-hand'])
            execute('source-numeric', [numeric, generated['inlineprovider']], HAND_OUTPUTS['numeric-hand'])
            # Cross-boundary consumers use one research and one native image.
            native_provider = native_image(work / 'inlineprovider.rxas', 'provider-interop')
            native_caller = native_image(work / 'caller.rxas', 'caller-interop')
            execute('research-caller-native-provider', [generated['caller'], native_provider], b'8\n')
            execute('native-caller-research-provider', [native_caller, generated['inlineprovider']], b'8\n')

        if wanted('failures'):
            lastgood = work / 'last-good.rxbin'
            sentinel = b'last good destination\n'
            lastgood.write_bytes(sentinel)
            invalid_sources = (
                'main() .locals=0\nmadeup\n',
                'main() .locals=0\nbr missing\n',
                'main() .locals=0\nlabel:\nlabel:\nret\n',
                'main() .locals=1\nload r0\n',
                'main() .locals=1\nload r0,nan(3ff0000000000000)\nret\n',
                'main() .locals=0\nsigret "OTHER"\n',
                '.const same binary 0x00\n.const same binary 0x01\nmain() .locals=0\nret\n',
                '.const wrong binary "not-binary"\nmain() .locals=0\nret\n',
                '.const wrong unknown 0x00\nmain() .locals=0\nret\n',
                '@1::0() .locals=0\nret\n',
                'main() .locals=0\ncall @1::0()\nret 0\n',
                '.globals=0\ng0 .expose=outside\nmain() .locals=0\nret\n',
                'main() .locals=0\n.inlineframe 4294967297 0 "provider" "helper" 0\n.inlinemap begin,end,1\nbegin:\nret 0\nend:\n',
                'main() .locals=1\njumps r0,0x00\nret\n',
                '.const raw binary 0x00\nmain() .locals=1\njumps r0,raw\nret\n',
                'main() .locals=0\n.jcase table "x"\nret\n',
            )
            source = work / 'invalid.rxas'
            for text in invalid_sources:
                source.write_text(text)
                run([command, '-o', lastgood, source], False)
                assert lastgood.read_bytes() == sentinel, 'failed request replaced last good destination'
                assert not lastgood.with_name(lastgood.name + '.llrxc-stage').exists(), 'failed request leaked owned stage'
            # K's source retirement is an intentional current-contract change.
            # The frozen old assembler accepted it, so this one control uses
            # the current native executable and asserts the causal diagnostic.
            source.write_text('main() .locals=1\n.traceevent "A" 6 "K" "S" "s" 0 0 0 0 "" ""\nret 0\n')
            for invocation in ([tool('rxas'), '-n', '-o', work / 'retired-k-native-off', source],
                               [tool('rxas'), '-o', work / 'retired-k-native-current', source],
                               [command, '-o', lastgood, source]):
                report = run(invocation, False)
                assert b'K source retired; materialize register/use R' in report.stdout + report.stderr, report
            assert lastgood.read_bytes() == sentinel
            source.write_text('main() .locals=1\nload r0,42\nitos r0\nsay r0\nret 0\n')
            for metric in ('work', 'bytes'):
                advised = work / ('advisory-' + metric + '.rxbin')
                report = run([command, '--' + metric, '1', '-o', advised, source])
                require_resource_warning(report.stderr)
                execute('advisory-' + metric, [advised], b'42\n')
                assert lastgood.read_bytes() == sentinel
            extent = source.stat().st_size
            exact = work / 'input-bytes-exact.rxbin'
            low = work / 'input-bytes-low.rxbin'
            report = run([command, '--limit', 'parse.work=1000000', '--limit', 'source.bytes=1',
                          '--limit', f'source.bytes={extent}', '-o', exact, source])
            assert not report.stderr, report.stderr
            report = run([command, '--limit', f'source.bytes={extent - 1}', '-o', low, source])
            require_resource_warning(report.stderr)
            assert f'phase_metric=source.bytes|threshold={extent - 1}|'.encode() in report.stderr
            assert exact.read_bytes() == low.read_bytes()
            execute('input-bytes-exact', [exact], b'42\n')
            for setting in ('source.bytes', 'source.bytes=0', 'source.bytes=-1', 'parse.work=1x',
                            'source.bytes=2147483648', 'lr.states=8'):
                report = run([command, '--limit', setting, '-o', lastgood, source], False)
                assert report.returncode == 2 and b'LL_RXAS_OPTIONS:' in report.stdout, report
                assert lastgood.read_bytes() == sentinel
            for options in (['--work', '0'],
                            ['--bytes', '0'], ['--work', '9223372036854775808'], ['--engine', 'none']):
                run([command, *options, '-o', lastgood, source], False)
                assert lastgood.read_bytes() == sentinel
            stage = lastgood.with_name(lastgood.name + '.llrxc-stage')
            stage.mkdir()
            marker = stage / 'other-owner'
            marker.write_bytes(b'other owner')
            run([command, '-o', lastgood, source], False)
            assert marker.read_bytes() == b'other owner' and lastgood.read_bytes() == sentinel
            marker.unlink()
            stage.rmdir()
            first = assemble(source, 'valid-after-failures')
            second = assemble(source, 'valid-repeat')
            assert first.read_bytes() == second.read_bytes(), 'repeat changes binary or previous result'
            run([command, '-o', work / 'missing-parent/output.rxbin', source], False)
            print('RXAS_OFF_FAILURES|PASS', flush=True)

        assert not selected - seen, ('unknown selected cases', selected - seen)
    print('RXAS_OFF_PANEL|PASS')


if __name__ == '__main__':
    main()
