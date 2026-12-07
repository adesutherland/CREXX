#!/usr/bin/env python3
"""Focused native RXIR source-to-execution checks over prepared tools.

No builds, compiler services or optimisations are implemented by this runner.
The tiny LLIR reader observes stable identities and the independently expected
fold only; the existing Level L loader/selector remains the semantic validator.
All generated products live in one automatically removed temporary directory.
"""

import argparse
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
from time import perf_counter


FIXTURES = Path(__file__).resolve().parent
REPOSITORY = FIXTURES.parents[3]
SHARED_SIGNAL_TARGET = REPOSITORY / 'tests/rxas_optimizer/signal_contract_runtime.rxas'
CORE = ('', 'core.constant', 'core.argument', 'core.load', 'core.store',
        'core.jump', 'core.branch', 'core.return', 'core.hasarg',
        'core.optionalargument', 'core.protect')
WIDTHS = (6, 4, 12, 4, 4, 1, 1, 2, 6, 2, 4, 3, 1)


class Image:
    """Read-only observations of the owning LLIR v2 envelope, not admission."""

    def __init__(self, path):
        self.bytes = path.read_bytes()
        self.at = 0
        assert self.u32() == 1380535372 and self.u32() == 2, 'lossless LLIR v2'
        self.manifest = self.blob()
        self.operations = [line.split()[1] for line in self.manifest.decode().splitlines()
                           if line.startswith('operation ')]
        self.tables = {}
        for table, expected in enumerate(WIDTHS, 1):
            count, width = self.u32(), self.u32()
            assert width == expected and count <= (len(self.bytes) - self.at) // (4 * width)
            self.tables[table] = [tuple(self.u32() for _ in range(width)) for _ in range(count)]
        count = self.u32()
        self.pool = [self.blob() for _ in range(count)]
        assert self.at == len(self.bytes), 'complete image consumed'

    def u32(self):
        assert self.at + 4 <= len(self.bytes), 'framed image integer'
        value, = struct.unpack_from('<I', self.bytes, self.at)
        self.at += 4
        return value

    def blob(self):
        size = self.u32()
        assert size <= len(self.bytes) - self.at, 'framed byte pool'
        value = self.bytes[self.at:self.at + size]
        self.at += size
        return value

    def name(self, row):
        code = row[0]
        return CORE[code] if 0 < code < len(CORE) else self.operations[code - 17]

    def named(self, name):
        return [(index, row) for index, row in enumerate(self.tables[3], 1) if self.name(row) == name]

    def successors(self, row):
        return [self.tables[7][row[7] - 1 + index][0] for index in range(row[8])]

    def operands(self, row):
        return [self.tables[6][row[3] - 1 + index][0] for index in range(row[4])]

    def int_constant(self, operation):
        row = self.tables[3][operation - 1]
        assert self.name(row) == 'core.constant', 'folded operation is a constant'
        constant = self.tables[8][row[11] - 1]
        payload = self.pool[constant[1] - 1]
        assert len(payload) == 8, 'exact int64 constant bytes'
        return struct.unpack('<q', payload)[0]


def preserved(before, after):
    assert before.manifest == after.manifest, 'semantic schema unchanged'
    # Folding appends constants/payloads and compacts the operand vector. Its
    # layout may change, while surviving operand value-ID sequences may not.
    for table in (1, 2, 4, 5, 7, 9, 10, 11, 12, 13):
        assert before.tables[table] == after.tables[table], ('stable graph table', table)
    assert after.tables[8][:len(before.tables[8])] == before.tables[8], 'existing constant identities'
    assert after.pool[:len(before.pool)] == before.pool, 'exact existing source and binary payloads'
    assert len(before.tables[3]) == len(after.tables[3]), 'stable operation IDs'
    for original, changed in zip(before.tables[3], after.tables[3]):
        for column in (1, 2, 5, 6, 7, 8, 10):
            assert original[column] == changed[column], ('block/next/result/edge/origin identity', column)
        if before.name(original) == after.name(changed):
            assert original[:3] + original[4:] == changed[:3] + changed[4:], 'retained operation apart from operand-vector offset'
            assert before.operands(original) == after.operands(changed), 'retained operand identities and order'
        else:
            assert before.name(original) in ('crexx.g.iadd', 'crexx.g.int64.add',
                                              'crexx.g.int64.sub', 'crexx.g.int64.mul')
            assert after.name(changed) == 'core.constant', 'only admitted scalar folds'
            assert after.operands(changed) == [], 'folded constant has no operands'


def condition_shape(graph, assembly):
    protections = graph.named('core.protect')
    assert len(protections) == 1, 'one source invocation protection'
    _, protection = protections[0]
    successors = graph.successors(protection)
    assert len(successors) == 2 and successors[0] != successors[1], 'ordered normal/exceptional entries'
    captures = graph.named('crexx.c.signal.capture')
    assert len(captures) == 1 and captures[0][1][1] == successors[1], 'capture belongs to exceptional successor'
    for name in ('policy', 'select', 'deliver'):
        assert graph.named('crexx.c.signal.' + name), ('explicit condition operation', name)

    # The C source uses the same handwritten VM failure/continuation witness
    # shared below, plus these source-protocol obligations and its independent
    # output. No captured C emission becomes a hand target or golden.
    header = re.search(r'^llf1\(\) \.locals=\d+[^\n]*$', assembly, re.M)
    assert header, 'one Classic source unit'
    following = re.search(r'^\S+\([^\n]*\) \.locals=\d+', assembly[header.end():], re.M)
    end = header.end() + following.start() if following else len(assembly)
    body = assembly[header.start():end]
    pushes = list(re.finditer(r'^\s*sigpush\s+"([^"\n]+)"\s*$', body, re.M))
    installs = list(re.finditer(r'^\s*sigcatch\s+[^,\n]+,[^,\n]+,"([^"\n]+)"\s*$', body, re.M))
    saved = [item for item in pushes if item[1] != 'BREAKPOINT']
    assert saved and installs and {item[1] for item in saved} == {item[1] for item in installs}
    assert max(item.start() for item in pushes) < min(item.start() for item in installs), 'push all policies before installing any branch handler'
    for symbol in ('rexxactivation.rexxactivationarguments.setsignalpolicy',
                   'rexxactivation.rexxactivationarguments.signalpolicy',
                   'rexxclassicbifs.rexxclassic_signal_event_id',
                   'rexxclassicbifs.rexxclassic_signal_record_at_line'):
        assert re.search(r'^\s*(?:setflags)?(?:swap)?call[1-4]?\s+[^,\n]+,§?' +
                         re.escape(symbol) + r'\(\)(?:,|\s*$)', body, re.M | re.I), ('shared runtime owner', symbol)
    assert re.search(r'^\s*sigraiseat\s+"CLASSIC_CONDITION",', assembly, re.M), 'original event outward relay'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ('vm', 'driver', 'rxir-opt', 'rxas', 'rxlink', 'imports', 'runtime-dir'):
        parser.add_argument('--' + option, type=Path, required=True)
    parser.add_argument('--work-parent', type=Path)
    parser.add_argument('--timeout', type=float, default=300)
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error('--timeout must be positive')
    for name in ('vm', 'driver', 'rxir_opt', 'rxas', 'rxlink', 'imports', 'runtime_dir'):
        setattr(args, name, getattr(args, name).resolve())
    if args.work_parent:
        args.work_parent.mkdir(parents=True, exist_ok=True)

    commands = 0

    def run(case, stage, command, status=0):
        nonlocal commands
        started = perf_counter()
        result = subprocess.run([str(part) for part in command], cwd=args.runtime_dir,
                                capture_output=True, timeout=args.timeout)
        commands += 1
        print(f'RXIR_PHASE|case={case}|stage={stage}|seconds={perf_counter() - started:.6f}', flush=True)
        diagnostics = result.stdout + result.stderr
        assert not re.search(rb'ERROR: (?:AddressSanitizer|LeakSanitizer)|SUMMARY: .*Sanitizer|runtime error:', diagnostics), (case, stage, diagnostics[-6000:])
        assert (result.returncode == status if status is not None else result.returncode != 0), (case, stage, result.returncode, result.stdout[-3000:], result.stderr[-3000:])
        if status == 0:
            assert not result.stderr, (case, stage, result.stderr[-3000:])
            if Path(command[0]) == args.rxir_opt:
                metrics = re.fullmatch(rb'rxir-opt: folded=(\d+) read_us=(\d+) import_us=(\d+) optimise_us=(\d+) export_us=(\d+) input_bytes=(\d+) output_bytes=(\d+)\r?\n', result.stdout)
                assert metrics, (case, stage, 'native metrics only', result.stdout[-3000:])
                print('RXIR_NATIVE|case=' + case + '|' + result.stdout.decode().strip().removeprefix('rxir-opt: ').replace(' ', '|'), flush=True)
        return result

    def driver(case, stage, *arguments, status=0):
        return run(case, stage, [args.vm, args.driver, '-a', *arguments], status)

    with tempfile.TemporaryDirectory(prefix='rxir-poc-', dir=args.work_parent) as temporary:
        work = Path(temporary)
        # Resolve the consumer's explicit native dependencies beside its image,
        # independently of the selected VM executable's installed providers.
        shutil.copytree(args.runtime_dir / 'providers', work / 'providers')

        def execute(case, assembly, expected, *, classic=False, failure=False, library=False):
            run(case, 'assemble', [args.rxas, '-n', assembly])
            destination = work / (case + '-linked')
            images = [assembly.with_suffix('.rxbin')]
            if library:
                # Install HALT in an ordinary root, then call the exported
                # unmarked source routine. Canonical root OVERFLOW is IGNORE;
                # tests must establish their observable failure policy.
                harness = work / (case + '-driver.rxas')
                shutil.copyfile(FIXTURES / 'overflow-driver.hand.rxas', harness)
                run(case, 'assemble-policy-driver', [args.rxas, '-n', harness])
                images.insert(0, harness.with_suffix('.rxbin'))
            libraries = ['library']
            if classic:
                libraries += ['llctarget', 'rxfnsc', 'classlib', 'rxunicode-core']
            run(case, 'link', [args.rxlink, '-o', destination, *images,
                               *(args.runtime_dir / (name + '.rxbin') for name in libraries)])
            result = run(case, 'execute', [args.vm, destination.with_suffix('.rxbin')], 4 if failure else 0)
            assert result.stdout.replace(b'\r\n', b'\n') == expected, (case, result.stdout, expected)
            if failure:
                assert b'OVERFLOW_UNDERFLOW' in result.stderr, (case, result.stderr)

        images = {}
        for case in ('fold-g', 'overflow-g', 'condition-c'):
            level = case[-1]
            source = FIXTURES / (case + '.crexx')
            original = work / (case + '.llir')
            optimized = work / (case + '-native.llir')
            driver(case, 'frontend-export', 'export-' + level, source, args.imports, original)
            before = Image(original)
            native_arguments = [args.rxir_opt, original, optimized]
            if case == 'fold-g':
                native_arguments += ['--emit-mlir', work / 'fold-g.mlir']
            run(case, 'native-import-optimize-export', native_arguments)
            after = Image(optimized)
            preserved(before, after)
            images[case] = (original, optimized)
            if case == 'condition-c':
                assert optimized.read_bytes() == original.read_bytes(), 'C transport control is byte-identical; no C optimisation claimed'
            else:
                multiplies = before.named('crexx.g.int64.mul')
                assert len(multiplies) == 1, 'source frontend supplies the intended independent arithmetic candidate'
                operation, _ = multiplies[0]
                assert after.int_constant(operation) == 42, 'native useful exact 6*7 fold'
                if case == 'overflow-g':
                    additions = before.named('crexx.g.int64.add')
                    assert len(additions) == 1, 'one overflowing checked addition'
                    operation, original_addition = additions[0]
                    retained = after.tables[3][operation - 1]
                    assert original_addition[:3] + original_addition[4:] == retained[:3] + retained[4:], 'overflowing operation retained apart from operand-vector offset'
                    assert before.operands(original_addition) == after.operands(retained), 'overflow operands retained exactly'

            # The unoptimised input is a control only for G. C is an exact-image
            # transport control and needs one ordinary selector/runtime pass.
            variants = (('native', optimized),) if level == 'c' else (('original', original), ('native', optimized))
            for variant, image in variants:
                selected = work / (case + '-' + variant + '.rxas')
                driver(case + '-' + variant, 'schema-frontend-and-select', 'select-' + level,
                       source, args.imports, image, selected)
                text = selected.read_text(encoding='utf-8')
                assert str(FIXTURES) not in text and str(work) not in text, 'logical source names only'
                if level == 'g':
                    assert bool(re.search(r'^\s*imult\s', text, re.M)) == (variant == 'original'), 'native folding removes the multiplication instruction'
                    if case == 'overflow-g':
                        assert re.search(r'^\s*iadd\s', text, re.M), 'checked overflowing add stays in selected code'
                    execute(case + '-' + variant, selected, b'42\n', failure=case == 'overflow-g', library=case == 'overflow-g')
                else:
                    condition_shape(after, text)
                    execute(case + '-' + variant, selected, b'NOVALUE\nOFF\n7\nSECOND_UNSET\n', classic=True)

        assert 'module' in (work / 'fold-g.mlir').read_text(encoding='utf-8'), 'native MLIR inspection output'
        original, _ = images['fold-g']
        noopt = work / 'no-opt.llir'
        run('fold-g', 'native-no-opt', [args.rxir_opt, original, noopt, '--no-opt'])
        assert noopt.read_bytes() == original.read_bytes(), '--no-opt lossless binary identity'

        publication = work / 'publication-directory'
        publication.mkdir()
        sentinel = publication / 'existing'
        sentinel.write_bytes(b'previous content')
        run('publication', 'native-refusal', [args.rxir_opt, original, publication], None)
        assert sentinel.read_bytes() == b'previous content', 'failed publication preserves destination'
        assert not list(work.glob('publication-directory.tmp-*')), 'failed publication removes staging file'

        for case, contents in (('malformed', b'not an LLIR image'), ('truncated', original.read_bytes()[:-1])):
            damaged = work / (case + '.llir')
            damaged.write_bytes(contents)
            output = work / (case + '-out.llir')
            output.write_bytes(b'previous output')
            result = run(case, 'native-refusal', [args.rxir_opt, damaged, output], None)
            assert result.stdout or result.stderr, 'explicit boundary diagnostic'
            assert output.read_bytes() == b'previous output', 'native refusal preserves destination'
        refused = work / 'refused.rxas'
        refused.write_bytes(b'previous assembly')
        result = driver('malformed', 'selector-refusal', 'select-g', FIXTURES / 'fold-g.crexx',
                        args.imports, work / 'malformed.llir', refused, status=None)
        assert b'LL_IR_' in result.stdout + result.stderr, 'existing loader owns malformed-image diagnostic'
        assert refused.read_bytes() == b'previous assembly', 'selector refusal preserves destination'
        unsupported = work / 'unsupported-g.crexx'
        unsupported.write_text('options levelg\nsignal on novalue\n', encoding='utf-8')
        result = driver('unsupported-g', 'frontend-refusal', 'export-g', unsupported, args.imports,
                        work / 'unsupported.llir', status=None)
        assert b'LL_COMPILER_PROFILE' in result.stdout + result.stderr, 'unsupported frontend input fails explicitly'
        assert not (work / 'unsupported.llir').exists(), 'no image published after admission refusal'

        # Independent hand targets are authored source, never generated goldens.
        for case in ('fold-g', 'overflow-g'):
            assembly = work / (case + '-hand.rxas')
            shutil.copyfile(FIXTURES / (case + '.hand.rxas'), assembly)
            execute(case + '-hand', assembly, b'42\n', failure=case == 'overflow-g')
        shared = work / 'signal-contract-hand.rxas'
        shutil.copyfile(SHARED_SIGNAL_TARGET, shared)
        execute('signal-contract-hand', shared, b'PASS: PERF3-11 signal contract runtime\n')

    print(f'RXIR_POC|commands={commands}|PASS')


if __name__ == '__main__':
    main()
