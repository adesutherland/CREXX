"""Exercise classic compiler output, RXI1 transport and a separately linked splice consumer."""
from pathlib import Path
import re
import runpy
import shutil
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[6]
PUBLIC = runpy.run_path(str(ROOT / 'langtools/tests/check-public-packages.py'))
PROGRAM = '''options levelb
import rxfnsb
box = .Counter(5)
say box.plus(intabs(-7))
exit 0

Counter: class
  value = .int
  *: factory
    arg initial = .int
    value = initial
    return
  plus: method = .int
    arg increment = .int
    return value + increment
'''
MATH = '''options levelb
namespace mathlib expose triple_plus
triple_plus: procedure = .int
  arg x = .int, y = .int
  return x * 3 + y
'''
TASK = '''options levelg
namespace taskunit expose worker
worker: task = .int
  return 42
'''
LINES = '''main() .locals=0
  .line 7, "sample.rexx"
  .line 8
  ret 0
'''


def main():
    rrxas, rxc, rxas, rxlink, rxdas, vm, build = map(Path, sys.argv[1:])
    with tempfile.TemporaryDirectory(prefix='rrxas-classic-') as tmp:
        work = Path(tmp)
        imports = work / 'imports'
        imports.mkdir()
        for image in ('library.rxbin', 'rxfnsl-rxas.rxbin'):
            shutil.copy2(build / 'bin' / image, imports)

        def run(*command):
            result = subprocess.run(command, cwd=work, capture_output=True, timeout=180)
            if result.returncode:
                raise RuntimeError(f'{command}: {result.returncode}\n'
                                   f'{(result.stdout + result.stderr).decode(errors="replace")}')
            return result.stdout.replace(b'\r\n', b'\n')

        def compile_source(stem, source):
            if isinstance(source, str):
                path = work / (stem + '.crexx')
                path.write_text(source, encoding='utf-8')
            else:
                path = source
            run(rxc, '-x', '--no-exe-import', '-i', imports, '-o', stem, path)
            return (work / (stem + '.rxas')).read_text(encoding='utf-8')

        compile_source('intabs', ROOT / 'lib/rxfnsb/rexx/intabs.crexx')
        compile_source('main', PROGRAM)
        compile_source('mathlib', MATH)
        assert '.task "taskunit.worker" procedure' in compile_source('taskunit', TASK)
        (work / 'lines.rxas').write_text(LINES, encoding='utf-8')
        for name in ('CALLEE', 'CALLER'):
            source = PUBLIC[f'RXI1_{name}_RXAS']
            (work / (name.lower() + '.rxas')).write_text(source, encoding='utf-8')

        for mode, flags in (('off', ['-n']), ('on', ['--opt-level', '1'])):
            for stem in ('main', 'intabs', 'mathlib', 'taskunit', 'lines', 'callee', 'caller'):
                output = f'{stem}-{mode}.rxbin'
                run(rrxas, *flags, '-o', output, stem)
                text = run(rxdas, '-p', output)
                symbols = re.findall(rb'\.meta\s+"([^"]+)"\s*=\s*"\.inline"\s+0x52584931[0-9a-f]+', text, re.I)
                if mode == 'off':
                    assert not symbols, (stem, symbols)
                elif stem in ('intabs', 'taskunit'):
                    exported = b'rxfnsb.intabs' if stem == 'intabs' else b'taskunit.worker'
                    assert exported in symbols, (stem, symbols)
                elif stem == 'main':
                    assert any(name.endswith(b'counter.plus') for name in symbols), symbols
                if stem == 'callee':
                    # The short authored constant remains opaque in both modes.
                    assert b'.meta "short"=".inline" 0x52584931' in text, text
                    assert len(symbols) == (2 if mode == 'on' else 0), (mode, symbols)
                if stem == 'lines':
                    for ordinal, line in ((1, 7), (2, 8)):
                        assert re.search(fr'\.srcstep\s+{ordinal}[ ,]+{ordinal}[ ,]+3[ ,]+"sample.rexx"[ ,]+{line}\b'.encode(), text), text
                if stem == 'taskunit':
                    assert b'".task1"' in text or b'.task "taskunit.worker"' in text, text
            linked = f'joined-{mode}.rxbin'
            run(rxlink, '-s', '-o', linked, f'main-{mode}.rxbin', f'intabs-{mode}.rxbin')
            assert run(vm, '--no-autoload', linked) == b'12\n'

        # Explicit sealing overrides the level default. A suffixless -o is an
        # exact destination, while input stems use the existing .rxas file.
        for flags, expected in ((['-n', '--seal-inline'], True),
                                (['--opt-level', '1', '--no-seal-inline'], False)):
            output = work / 'explicit-output'
            run(rrxas, *flags, '-o', output, 'intabs')
            assert output.is_file() and not output.with_suffix('.rxbin').exists()
            image = work / 'explicit-check.rxbin'
            shutil.copyfile(output, image)
            text = run(rxdas, '-p', image)
            assert (b'.meta "rxfnsb.intabs"=".inline" 0x52584931' in text) == expected

        compile_source('driver', PUBLIC['RXI1_DRIVER'])
        run(rxas, '-n', 'driver')
        run(rxlink, '-s', '-o', 'driver-linked', 'driver.rxbin',
            imports / 'library.rxbin', imports / 'rxfnsl-rxas.rxbin')
        # Both providers implement x * 3 + y. The classic compiler module has
        # one public body. The hand module also has a sealable main procedure.
        for provider, count in (('mathlib', '1'), ('callee', '2')):
            run(vm, '--no-autoload', 'driver-linked.rxbin', '-a', 'splice',
                provider + '-on.rxbin', 'caller-off.rxbin', 'spliced.rxas', count)
            target = (work / 'spliced.rxas').read_text(encoding='utf-8')
            ops = [line.split()[0] for line in target.splitlines() if line.startswith('   ')]
            # Load 12 and 6, compute 12 * 3 + 6, print it, return zero. When
            # the callee uses a private temp, one return-value copy is needed.
            hand = ['numsci', 'load', 'load', 'imult', 'iadd', 'itos', 'say', 'ret']
            assert ops in (hand, hand[:5] + ['copy'] + hand[5:]), (provider, target)
            run(rrxas, '-n', 'spliced.rxas')
            assert run(vm, '--no-autoload', 'spliced.rxbin') == b'42\n'



if __name__ == '__main__':
    main()
