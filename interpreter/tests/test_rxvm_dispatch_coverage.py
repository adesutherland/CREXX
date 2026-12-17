"""Exercise public RXVM instructions with both ASan dispatch engines."""
import csv
from pathlib import Path
import re
import subprocess
import sys
import tempfile


def profile(vm, image, output, status=0, expected_text=None):
    result = subprocess.run([vm, '--no-jit', '--no-autoload', '--profile=counts',
                             '--profile-output', output, image],
                            input=b'check-\n', stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            timeout=45)
    text = result.stdout.decode('utf-8', errors='replace')
    if (result.returncode != status or
            re.search(r'FAIL:|BAD:|PANIC:|AddressSanitizer|LeakSanitizer', text) or
            (expected_text and expected_text not in text)):
        raise ValueError(f'{vm.name} {image} exit {result.returncode}\n{text[-1600:]}')
    with output.open(newline='') as f:
        rows = list(csv.DictReader(f))
    summary = {r['name']: r['value'] for r in rows if r['section'] == 'summary'}
    expected = {'profile_mode': 'counts', 'result': str(status), 'invalid_events': '0',
                'counter_overflow': '0', 'vm_mode': 'rxbvm' if vm.name == 'rxbvm' else 'rxvm'}
    if not expected.items() <= summary.items():
        raise ValueError(f'{vm.name} {image}: {summary}')
    hits = {int(r['id']) for r in rows if r['section'] == 'instruction' and int(r['count']) > 0}
    if not hits:
        raise ValueError(f'no dispatch counts for {image}')
    return hits


def assemble(assembler, source, stem):
    subprocess.run([assembler, '-n', '-o', stem, source], check=True, timeout=30)
    return stem


def check_coverage(engine, ops, hits):
    # Two reserved entries and the internal interrupt dispatch have no public opcode.
    public = {i for i, name in ops.items() if name not in {'INULL', 'IUNKNOWN', 'INTERRUPT'}}
    if not public or hits - ops.keys():
        raise ValueError(f'unknown instruction inventory for {engine}: {hits - ops.keys()}')
    print(f'{engine}: {len(hits & public)}/{len(public)} public opcodes dispatched')
    if public - hits:
        raise ValueError('missing ' + engine + ' dispatch: ' +
                         ', '.join(ops[i] for i in sorted(public - hits)))


def catalogue_ops(text):
    entries = [line for line in text.splitlines() if re.match(r'^\s*X\s*\(', line)]
    ops = {}
    for line in entries:
        entry = re.match(r'^\s*X\s*\(\s*(\w+),\s*(\d+),', line)
        if not entry or int(entry[2]) in ops:
            raise ValueError(f'invalid or duplicate opcode row: {line}')
        ops[int(entry[2])] = entry[1]
    if not ops or set(ops) != set(range(len(ops))):
        raise ValueError('incomplete opcode catalogue')
    return ops


def main(build, assembler, cases):
    fixtures = Path(__file__).resolve().parent
    catalogue = fixtures.parents[1] / 'binutils/include/rxops.h'
    ops = catalogue_ops(catalogue.read_text())
    images = [('tests_' + c, 0, None) for c in cases]
    images.append(('test_gate_f_channel_local', 0, 'PASS: Gate F F1c local channel'))
    images.append((build / 'tests/rxpa/parse_cursor_core.rxbin', 0, 'PARSE_CURSOR_CORE_PASS'))
    with tempfile.TemporaryDirectory() as directory:
        tmp = Path(directory)
        # Optimisation replaces some operand forms. Share one assembly of the
        # corresponding handwritten input between the two concrete engines.
        for case in cases:
            source = fixtures / ('tests_' + case + '.rxas')
            if source.is_file():
                images.append((assemble(assembler, source, tmp / ('raw_' + case)), 0, None))
        forms = assemble(assembler, fixtures / 'tests_vm_operand_forms.rxas', tmp / 'forms')
        images.append((forms, 0, 'check-17\n2.5\nQ\nPASS: VM operand forms'))
        # EXIT terminates the image. Check distinctly observable result codes.
        for code, instruction in [(0, 'exit'), (7, 'exit 7'), (9, 'load r0,9\n    exit r0')]:
            source = tmp / f'exit{code}.rxas'
            source.write_text(f'.globals=0\nmain() .locals=1\n    {instruction}\n    ret 1\n')
            images.append((assemble(assembler, source, source.with_suffix('')), code, None))
        for engine in ('rxbvm', 'rxtvm'):
            hits = set()
            for i, (image, code, expected) in enumerate(images):
                hits |= profile(build / 'bin' / engine, image, tmp / f'{engine}-{i}.csv', code, expected)
            check_coverage(engine, ops, hits)


if __name__ == '__main__':
    main(Path(sys.argv[1]), sys.argv[2], sys.argv[3:])
