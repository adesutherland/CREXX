"""Exercise the standalone and packed Rexx linker, native controls and public consumers."""
import argparse
from itertools import zip_longest
import hashlib
from pathlib import Path
import re
import runpy
import subprocess
from tempfile import TemporaryDirectory


def run(*args, cwd, rejects=None):
    result = subprocess.run(args, cwd=cwd, capture_output=True, timeout=600)
    out = result.stdout.decode('utf-8', errors='replace').replace('\r\n', '\n')
    errors = result.stderr.decode('utf-8', errors='replace')
    if rejects is not None:
        if result.returncode == 0 or rejects.lower() not in (out + errors).lower():
            raise AssertionError(f'{args} expected rejection {rejects!r}: {result.returncode}\n{out}{errors}')
    elif result.returncode or errors:
        raise AssertionError(f'{args} failed ({result.returncode}):\n{out[-2000:]}{errors[-2000:]}')
    return out


def assembly(tools, image, cwd):
    """Keep module identity, executable RXAS, metadata and relocations.
    The disassembler's comments about physical allocation are diagnostic.
    """
    result = []
    aliases = {}
    tables = {}
    table_label = re.compile(r'\b(jtable_|jt_)([0-9a-f]+)(?=_case_\d+|\b)')
    literal_alias = re.compile(r'§rxdas[.]const[.][a-f0-9]+')
    for line in run(tools.rxdas, image, cwd=cwd).splitlines():
        if line.startswith('* MODULE - '):
            result.append(line)
            aliases = {}
            tables = {}
        elif line.startswith('.const §rxdas.const.'):
            _, name, literal = line.split(maxsplit=2)
            aliases[name] = 'literal.' + hashlib.sha256(literal.encode('utf-8')).hexdigest()
        elif line.strip() and not line.startswith('*'):
            code = re.split(r'\s+\* 0x[0-9a-f]+:', line.strip(), maxsplit=1)[0]
            code = literal_alias.sub(lambda key: aliases[key[0]], code)
            if code.startswith('.jtable '):
                table = table_label.search(code)
                if table:
                    tables[table[2]] = str(len(tables) + 1)
            # RXDAS derives table names and case labels from the pool offset.
            # Preserve their identity links, kinds, keys and target positions.
            if 'jtable_' in code or 'jt_' in code:
                parts = re.split(r'("(?:[^"\\]|\\.)*")', code)
                for i in range(0, len(parts), 2):
                    parts[i] = table_label.sub(lambda m: m[1] + tables.get(m[2], m[2]), parts[i])
                code = ''.join(parts)
            result.append(code)
    return result


def equal_assembly(tools, left, right, cwd):
    expected, actual = (assembly(tools, path, cwd) for path in (left, right))
    for line, (want, got) in enumerate(zip_longest(expected, actual, fillvalue='<end>'), 1):
        if want != got:
            raise AssertionError(f'RXAS line {line}\n{left}: {want[:320]}\n{right}: {got[:320]}')
    return '\n'.join(actual)


def execute(tools, image, expected, cwd):
    for vm in tools.vm:
        out = run(vm, '--no-autoload', image, cwd=cwd)
        if out != expected:
            raise AssertionError(f'{vm.name} {image}: expected {expected!r}, got {out!r}')


def check_fixtures(tools, work, stage0):
    fixtures = tools.source / 'linker/tests'
    for source in sorted(fixtures.glob('tests_link_*.rxas')):
        run(tools.rxas, '-n', '-o', source.stem, source, cwd=work)
    root, a, b = ('tests_link_' + name + '.rxbin' for name in ('root', 'provider_a', 'provider_b'))
    provider_a = 'PASS: Provider A\nPASS: Root Returned\n10\n'
    provider_b = 'PASS: Provider B\nPASS: Root Returned\n20\n'
    run(*stage0, '-o', 'stage0', root, a, cwd=work)
    execute(tools, 'stage0', provider_a, work)

    (work / 'bundle.rxbin').write_bytes((work / a).read_bytes() + (work / b).read_bytes())
    (work / 'bundle.ctl').write_text('ROOT tests_link_root\nOMIT bundle.rxbin::tests_link_provider_a\n',
                                     encoding='utf-8')
    cases = [
        ('plain', [], [root, a], provider_a),
        ('stripped', ['-s'], [root, a], provider_a),
        ('preserved', ['-i'], [root, a], provider_a),
        ('control', ['-c', fixtures / 'tests_link_omit.ctl'], [root, a, b], provider_a),
        ('bundle', ['-c', 'bundle.ctl'], [root, 'bundle.rxbin'], provider_b),
        ('interface', [], ['tests_link_interface_root', 'tests_link_interface_impl'], 'PASS: Interface Linked\n'),
        ('factory', [], ['tests_link_srcfproc_root', 'tests_link_srcfproc_contract'], 'PASS: SRCFPROC Linked\n'),
        ('method', [], ['tests_link_srcmethod_root', 'tests_link_srcmethod_provider'], 'PASS: SRCMETHOD Linked\n'),
    ]
    # Real channel submissions use the regenerated RXTB bytes as instruction
    # operands. The extra provider changes the graph even for a no-splice link.
    task = tools.source / 'interpreter/tests/test_gate_f_channel_local.rxas'
    run(tools.rxas, '-n', '-o', 'task', task, cwd=work)
    cases.append(('task', ['-r', task.stem, '-r', 'tests_link_provider_b'], ['task', b],
                  'PASS: Gate F F1c local channel\n'))
    for name, flags, inputs, output in cases:
        for linker, label in ((tools.rxlink, 'native'), (tools.candidate, 'rexx')):
            run(linker, *flags, '-m', label + '.map', '-o', label, *inputs, cwd=work)
            execute(tools, label, output, work)
        text = equal_assembly(tools, 'native', 'rexx', work)
        assert (work / 'native.map').read_text() == (work / 'rexx.map').read_text(), name
        if name in ('plain', 'stripped', 'preserved'):
            assert ('.meta "linktest.helper"=".inline" "I4;a;b"' in text) == (name == 'preserved')
            assert ('.traceevent' in text) == (name != 'stripped')
        if name == 'task':
            task_seals = r'load r34,0x(52585442[0-9a-f]{152})'
            before = set(re.findall(task_seals, '\n'.join(assembly(tools, 'task', work))))
            after = set(re.findall(task_seals, text))
            assert len(before) == len(after) == 3 and before.isdisjoint(after), 'three resealed bindings'

    failures = [
        ([], [root, a, b], 'Duplicate providers for import linktest.helper'),
        (['-c', fixtures / 'tests_link_duplicate_selected.ctl'], [a, b], 'Duplicate exported symbol linktest.helper'),
        (['-c', fixtures / 'tests_link_conflict.ctl'], [root, a], 'both included and omitted'),
        ([], ['tests_link_signature_bad_impl'], 'does not satisfy interface member link_sig.shape.describe signature'),
    ]
    for linker in (tools.rxlink, tools.candidate):
        for flags, inputs, diagnostic in failures:
            run(linker, *flags, '-o', 'rejected', *inputs, cwd=work, rejects=diagnostic)
            assert not (work / 'rejected.rxbin').exists()
    for flag in ('-h', '-?'):
        assert 'Usage: llrxlink' in run(tools.candidate, flag, cwd=work)
    run(tools.candidate, '-E', 'bogus', cwd=work, rejects='encoding')
    # Control path is relative to the caller, even when -l names other roots.
    controls = work / 'controls'
    controls.mkdir()
    (controls / 'mixed case.ctl').write_text(
        f'* comments\n# blanks and quoted paths\n\n\tInPuT "{root}"\nINPUT {a}\n'
        'NoInLiNe\nInClUdE tests_link_root\nstrip inline\nPrEsErVe InLiNe\n'
        'strip source\nOuTpUt "space image"\nMaP local.map\nPrOvIdErS local.prov\n', encoding='utf-8')
    run(tools.candidate, '-D', '-e', 'utf8', '-L', f'absent;{work}', '-O', 'overridden',
        '-C', 'mixed case.ctl', cwd=controls)
    assert not (work / 'overridden.rxbin').exists()
    execute(tools, 'space image', provider_a, work)
    assert 'tests_link_provider_a' in (work / 'local.map').read_text()
    assert (work / 'local.prov').read_text() == 'CREXX-RXPA-REQUIREMENTS 1\n'
    text = '\n'.join(assembly(tools, 'space image', work))
    assert '.inline' in text and '.traceevent' not in text


def check_providers(tools, work):
    # Reuse the native suite's complete mandatory-core and external-provider
    # cases, including malformed contracts and packaging report checks.
    for linker, name in ((tools.rxlink, 'native-provider'), (tools.candidate, 'rexx-provider')):
        run(tools.cmake, '-DRXC=' + str(tools.rxc), '-DRXAS=' + str(tools.rxas),
            '-DRXLINK=' + str(linker), '-DRXDAS=' + str(tools.rxdas),
            '-DSOURCE=' + str(tools.source / 'tests/rxpa/external_sdk/core_native_installed.crexx'),
            '-DWORK=' + str(work / name), '-P', tools.source / 'linker/tests/core_provider_requirements.cmake',
            cwd=work)


def check_splice(tools, work):
    # Reuse the module-level unknown import and concrete provider fixtures.
    # The public package consumer is the maintained binary seal producer.
    public = runpy.run_path(str(tools.source / 'langtools/tests/check-public-packages.py'))
    (work / 'seal.crexx').write_text(public['RXI1_DRIVER'], encoding='utf-8')
    fixtures = tools.source / 'langtools/rxlink/tests'
    imports = tools.build / 'langtools/rxlink/imports'
    run(tools.rxc, '-x', '--no-exe-import', '-i', imports, '-o', 'seal', 'seal.crexx', cwd=work)
    run(tools.rxas, '-n', 'seal', cwd=work)
    run(tools.rxas, '-n', '-o', 'caller', fixtures / 'link-consumer.rxas', cwd=work)
    run(tools.rxas, '-n', '-o', 'math', fixtures / 'link-math.rxas', cwd=work)
    # Unknown scalar types can be refined by the definition. The arity,
    # reference contract and each already-known type still have to agree.
    caller = (fixtures / 'link-consumer.rxas').read_text(encoding='utf-8')
    assert caller.count('x=.unknown,y=.int') == 1
    for mismatch in ('x=.unknown', 'expose x=.unknown,y=.int', 'x=.string,y=.int'):
        (work / 'mismatch.rxas').write_text(caller.replace('x=.unknown,y=.int', mismatch), encoding='utf-8')
        run(tools.rxas, '-n', 'mismatch', cwd=work)
        for linker in (tools.rxlink, tools.candidate):
            run(linker, '-o', 'bad-contract', 'mismatch', 'math', cwd=work, rejects='conflicting callable')
            assert not (work / 'bad-contract.rxbin').exists()
    run(tools.vm[0], '--no-autoload', 'seal.rxbin', imports / 'rxfnsl-rxas.rxbin', imports / 'library.rxbin',
        '-a', 'seal', 'math.rxbin', 'sealed.rxbin', cwd=work)
    run(tools.candidate, '-I', '-o', 'package', 'sealed', cwd=work)
    package = '\n'.join(assembly(tools, 'package', work))
    assert re.search(r'\.meta "math.triple"="\.inline" 0x52584931[0-9a-f]{16}', package)
    assert '.expose=math.triple' in package
    for mode, flags in (('off', ['--no-inline']), ('on', [])):
        run(tools.candidate, *flags, '-o', mode, 'caller', 'package', cwd=work)
        execute(tools, mode, '42\n', work)
        image = '\n'.join(assembly(tools, mode, work))
        caller, provider = image.split('* MODULE - ', 2)[1:]
        assert re.search(r'triple\(\)\s+\.locals=1 \.expose=math\.triple', provider), provider
        assert '.meta "math.triple"="b" ".int" triple() "x=.int,y=.int"' in provider
        retained = re.sub(r' /\* aka r\d+ \*/', '', provider)
        assert 'numsci 18,1,1\nimult r0,a1,3\niadd r0,r0,a2\nret r0' in retained
        assert '".inline"' not in image
        # Independently authored call/expansion targets. Local numbers may
        # change under compaction. Check every operand's defining use.
        ops = [line for line in caller.splitlines()[1:]
               if line and not (line.startswith('.') or '()' in line.split()[0])]
        if mode == 'off':
            assert ops == ['numsci 18,1,1', 'load r1,12', 'load r2,6',
                           'call2 r3,triple(),r1,r2', 'itos r3', 'say r3', 'ret 0'], ops
        else:
            expected = (r'numsci 18,1,1\nload (r\d+),12\nload (r\d+),6\n'
                        r'imult (r\d+),\1,3\niadd (r\d+),\3,\2\n')
            for ending in (r'itos \4\nsay \4\nret 0', r'copy (r\d+),\4\nitos \5\nsay \5\nret 0'):
                if re.fullmatch(expected + ending, '\n'.join(ops)):
                    break
            else:
                raise AssertionError(f'expected inline arithmetic and output: {ops}')


# The global follows the caller's locals in the physical register file. One
# local is read solely by executable TRACE, and each table carries real PCs.
TABLE_CALLER = '''.globals=1
main() .locals=4
    .jtable Choices TABLE_KIND
    numsci 18,1,1
    load g0,99
    load r1,12
    load r2,6
    call2 r3,triple(),r1,r2
    load r0,73
    .traceevent "V" 4 "R" "I" "i" 0 1 1 0 "local" ""
    .srcstep 1 1 3 "sample.rexx" 8 1 5 "say x"
    .meta "main:global"="b" ".int" g0
    .traceevent "V" 4 "R" "I" "i" 4 1 1 0 "global" ""
    jumpi r3,Choices
    ret 1
wrong: .jcase Choices 17
    ret 2
hit: .jcase Choices 42
    itos r3
    say r3
    copy r0,g0
    itos r0
    say r0
    ret 0
triple() .expose=math.triple
'''


def check_counted_splice(tools, work):
    """The unsealed local callee consumes cells beyond its explicit count."""
    fixture = tools.source / 'langtools/rxlink/tests/link-counted.rxas'
    run(tools.rxas, '-n', '-o', 'counted', fixture, cwd=work)
    for mode, flags in (('off', ['--no-inline']), ('on', [])):
        result = 'counted-' + mode
        run(tools.candidate, *flags, '-o', result, 'counted', 'package', cwd=work)
        text = '\n'.join(assembly(tools, result, work)).split('* MODULE - ', 2)[1]
        assert ('call2 ' in text) == (mode == 'off'), text
        assert ('imult ' in text and 'iadd ' in text) == (mode == 'on'), text
        window = re.search(r'load r(\d+),2\ndcopy (r\d+),r\d+\nsetflags \2,256\n'
                           r'dcopy (r\d+),r\d+\nsetflags \3,768\ncall r\d+,total\(\),r\1\b', text)
        assert window, text
        base = int(window[1])
        assert window.group(2, 3) == (f'r{base+1}', f'r{base+2}'), text
        execute(tools, result, '50\n', work)


def check_table_splices(tools, work):
    for kind in ('linear', 'openhash', 'acph'):
        (work / 'table.rxas').write_text(TABLE_CALLER.replace('TABLE_KIND', kind), encoding='utf-8')
        run(tools.rxas, '-n', 'table', cwd=work)
        for mode, flags in (('off', ['--no-inline']), ('on', [])):
            run(tools.candidate, *flags, '-o', 'table-' + mode, 'table', 'package', cwd=work)
            execute(tools, 'table-' + mode, '42\n99\n', work)
            text = '\n'.join(assembly(tools, 'table-' + mode, work)).split('* MODULE - ', 2)[1]
            table = re.search(r'\.jtable (\w+) ' + kind, text)
            assert table, (kind, mode, text)
            assert re.search(r'jumpi r\d+,' + table[1] + r'\nret 1', text), text
            assert re.search(r'\.jcase ' + table[1] + r' 17\nret 2', text), text
            assert re.search(r'\.jcase ' + table[1] + r' 42\nitos (r\d+)\nsay \1\ncopy r\d+,g0', text), text
            assert ('call2 ' in text) == (mode == 'off'), text
            assert ('imult ' in text and 'iadd ' in text) == (mode == 'on'), text
            frame = re.search(r'main\(\)\s+\.locals=(\d+)', text)[1]
            assert f'load g0 /* aka r{frame} */,99' in text, text
            assert f'.meta "main:global"="b" ".int" g0 /* aka r{frame} */' in text, text
            assert f'.traceevent "V" 4 "R" "I" "i" {frame} 1 1 0 "global" ""' in text, text
            assert re.search(r'load r(\d+),73\n\.traceevent "V" 4 "R" "I" "i" \1 1 1 0 "local" ""', text), text
            assert '.srcstep 1 1 3 "sample.rexx" 8 1 5 "say x"' in text, text


RETURN_PROVIDER = """.globals=0
nothing() .locals=1 .expose=returns.nothing
    .meta "returns.nothing"="b" ".void" nothing() ""
    load r0,99
    ret
bare() .locals=0 .expose=returns.bare
    .meta "returns.bare"="b" ".void" bare() ""
    ret
give() .locals=0 .expose=returns.give
    .meta "returns.give"="b" ".int" give() "x=.int"
    ret 7
"""

RETURN_CALLER = """.globals=0
nothing() .expose=returns.nothing
bare() .expose=returns.bare
give() .expose=returns.give
main() .locals=3
    load r1,19
    call r1,nothing()
    itos r1
    say r1
    load r1,"before"
    call1 r1,give(),r0
    say r1
    itos r1
    say r1
    load r0,73
    load r2,0
    call r0,bare(),r2
    itos r0
    say r0
    load r2,3
    call1 r0,give(),r2
    itos r0
    say r0
    ret 0
"""


def check_returns(tools, work):
    # A bare zero-argument CALL clears its destination on entry; counted
    # CALL with count=0 preserves it. RET 7 through CALL1 sets the integer
    # component while leaving the caller's existing string observable.
    for stem, source in (('returns', RETURN_PROVIDER), ('observe', RETURN_CALLER)):
        (work / (stem + '.rxas')).write_text(source, encoding='utf-8')
        run(tools.rxas, '-n', stem, cwd=work)
    imports = tools.build / 'langtools/rxlink/imports'
    run(tools.vm[0], '--no-autoload', 'seal.rxbin', imports / 'rxfnsl-rxas.rxbin', imports / 'library.rxbin',
        '-a', 'seal', 'returns.rxbin', 'returns-sealed.rxbin', cwd=work)
    sealed = '\n'.join(assembly(tools, 'returns-sealed', work))
    for name in ('returns.nothing', 'returns.give'):
        assert f'.meta "{name}"=".inline" 0x52584931' in sealed, name
    assert '.meta "returns.bare"=".inline"' not in sealed, 'empty normalized body has no seal'
    output = '0\nbefore\n7\n73\n7\n'
    run(tools.rxlink, '-o', 'returns-native', 'observe', 'returns-sealed', cwd=work)
    execute(tools, 'returns-native', output, work)
    for mode, flags in (('off', ['--no-inline']), ('on', [])):
        run(tools.candidate, *flags, '-o', 'returns-' + mode, 'observe', 'returns-sealed', cwd=work)
        execute(tools, 'returns-' + mode, output, work)
        text = '\n'.join(assembly(tools, 'returns-' + mode, work))
        caller, provider = text.split('* MODULE - ', 2)[1:]
        for name in ('returns.nothing', 'returns.give', 'returns.bare'):
            assert f'.expose={name}' in provider, provider
        if mode == 'off':
            assert 'call r1,nothing()\n' in caller and 'call r0,bare(),r2' in caller
            assert caller.count('call1 ') == 2, caller
        else:
            # Both direct calls expand. The counted convention retains its
            # call and the live value supplied to that call's destination.
            assert 'call1 ' not in caller and caller.count('call ') == 1, caller
            assert re.search(r'null (r\d+)\nitos \1\nsay \1', caller), caller
            assert re.search(r'load (r\d+),"before"\nload \1,7\nsay \1\nitos \1\nsay \1', caller), caller
            assert re.search(r'load (r\d+),73\n(?:load r\d+,0\n)?call \1,bare\(\),r\d+', caller), caller
            assert caller.count('say ') == 5, caller


def check_recipes(tools, work):
    sdk = work / 'bin'
    sdk.mkdir()
    package_recipes = [
        ('rxfnsl-rxas', tools.build / 'lib/rxfnsl/rxas/rxas.ctl'),
        ('rxfnsl-analysis', tools.build / 'lib/rxfnsl/analysis/analysis.ctl'),
        ('rxlanglib', tools.build / 'langtools/bootstrap/library.ctl'),
        ('library', tools.library_control),
    ]
    for name, control in package_recipes:
        # The exact build arguments, order and strip policy remain in force.
        # Redirect OUTPUT alone so the test never writes into a product tree.
        output = sdk / (name + '.rxbin')
        original = control.read_text(encoding='utf-8')
        native = work / ('native-' + output.name)
        recipe = work / (name + '.ctl')
        for linker, image in ((tools.rxlink, native), (tools.candidate, output)):
            text, count = re.subn(r'^OUTPUT .+$', lambda _: 'OUTPUT "' + str(image) + '"',
                                  original, flags=re.M)
            assert count == 1, control
            recipe.write_text(text, encoding='utf-8')
            run(linker, '-c', recipe, cwd=work)
        equal_assembly(tools, native, output, work)
        print(f'LLRXLINK_RECIPE|{name}', flush=True)

    suite_cwd = work / 'langtools/tests/library'
    suite_cwd.mkdir(parents=True)
    for name in ('ts_llrxbin_opt', 'ts_llrxi1_opt'):
        suite = tools.build / 'langtools/tests/library' / (name + '.rxbin')
        for vm in tools.vm:
            out = run(vm, '--no-autoload', suite, sdk / 'rxfnsl-rxas.rxbin',
                      sdk / 'library.rxbin', cwd=suite_cwd)
            assert out.splitlines()[-1:] == ['failures=0'], (name, vm.name, out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('source', 'build', 'candidate', 'rxc', 'rxas', 'rxlink', 'rxdas', 'cmake', 'library-control'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--vm', action='append', type=Path, required=True)
    tools = parser.parse_args()
    with TemporaryDirectory(prefix='llrxlink-parity-') as directory:
        work = Path(directory)
        rxas_control = (tools.build / 'lib/rxfnsl/rxas/rxas.ctl').read_text(encoding='utf-8')
        constituents = [line.removeprefix('INPUT ').strip('"') for line in rxas_control.splitlines()
                        if line.startswith('INPUT ')]
        assert any(Path(module).stem == 'llrxlink' for module in constituents)
        stage0 = [tools.vm[0], '--no-autoload', tools.build / 'langtools/rxlink/llrxlink-cli.rxbin',
                  *constituents, tools.build / 'bin/library.rxbin', '-a']
        check_fixtures(tools, work, stage0)
        check_providers(tools, work)
        check_splice(tools, work)
        check_counted_splice(tools, work)
        check_table_splices(tools, work)
        check_returns(tools, work)
        check_recipes(tools, work)
    print('LLRXLINK_PARITY|PASS')


if __name__ == '__main__':
    main()
