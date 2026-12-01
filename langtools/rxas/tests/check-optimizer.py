#!/usr/bin/env python3
"""One current-engine target route, actual G output and independent hand targets."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time


def require_resource_warning(stderr):
    lines = stderr.splitlines()
    pattern = (rb'LL_RESOURCE_WARNING\|phase_metric=[A-Za-z0-9._-]+'
               rb'\|threshold=-?[0-9]+\|used=[0-9]+\|count=[0-9]+'
               rb'\|width=[1-9][0-9]*\|observed=[0-9]+'
               rb'\|basis=owner_allowance\|action=continue')
    assert lines and all(re.fullmatch(pattern, line) for line in lines), stderr


def bodies(text):
    result = {}
    current = None
    for line in text.splitlines():
        header = re.match(r'^([A-Za-z_][A-Za-z_0-9.]*)\(\)\s+\.locals=(\d+)', line)
        if header:
            current = header[1]
            result[current] = (int(header[2]), [])
        elif current:
            instruction = line.strip()
            if instruction and not instruction.startswith(('.', '/*', '*')) and not instruction.endswith(':'):
                result[current][1].append(instruction)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--work', type=Path, required=True)
    parser.add_argument('--installed', type=Path)
    parser.add_argument('--engine', choices=('none', 'current', 'ssa'), default='current')
    parser.add_argument('--job-work', type=int)
    parser.add_argument('--job-bytes', type=int)
    args = parser.parse_args()
    build = args.build.resolve()
    tools = build / 'bin'
    optimizer = (args.installed.resolve() / 'bin' if args.installed else tools) / ('llrxasopt.exe' if os.name == 'nt' else 'llrxasopt')
    root = Path(__file__).resolve().parents[3]
    fixtures = root / 'research/level-l/compilers/tests/inlining'
    compiler = build / 'research/level-l/compilers/backend/opt/llrxc-g-linked.rxbin'
    suffix = '.exe' if os.name == 'nt' else ''
    args.work.mkdir(parents=True, exist_ok=True)
    # Higher-engine assessment is an explicit job, separate from the basic
    # none route and ordinary 1M owner regressions. No retry changes these caps.
    jobwork = args.job_work if args.job_work is not None else (1000000 if args.engine == 'none' else 200000000)
    jobbytes = args.job_bytes if args.job_bytes is not None else (67108864 if args.engine == 'none' else 268435456)
    if jobwork < 1 or jobbytes < 1:
        parser.error('job caps must be positive')
    with tempfile.TemporaryDirectory(prefix='rxas-opt-', dir=args.work) as temporary:
        work = Path(temporary)
        runtime = work / 'runtime'
        runtime.mkdir()
        shutil.copy2(tools / 'library.rxbin', runtime / 'library.rxbin')
        environment = dict(os.environ, PATH=str(work / 'empty-path'))
        environment.pop('CREXX_L_INLINER_HOT', None)

        def tool(name):
            return tools / (name + suffix)

        def run(command, success=True, timeout=180):
            completed = subprocess.run([str(part) for part in command], cwd=work, env=environment,
                                       capture_output=True, timeout=timeout)
            assert (completed.returncode == 0) == success, (command, completed.returncode,
                    completed.stdout[-5000:], completed.stderr[-5000:])
            return completed

        def compile_source(source, name):
            target = work / (name + '.rxas')
            run([tool('rxbvm'), compiler, '-a', '-i', runtime, '-o', target, source])
            return target

        def optimize(source, name, workcap=jobwork, bytecap=jobbytes, *, capabilities="all"):
            target = work / (name + '.rxas')
            started = time.monotonic()
            report = run([optimizer, '--engine', args.engine, '--work', workcap,
                          '--bytes', bytecap, '--capabilities', capabilities, '-o', target, source],
                         timeout=1200 if workcap > 1000000 else 180)
            assert re.search(rb'LL_RXAS_OPT: .*: (changed|keep):', report.stdout), report.stdout
            ledger = re.search(rb'\|engine=' + args.engine.encode() + rb'\|work=(\d+)\|bytes=(\d+)', report.stdout)
            # These generous normal-job expectations belong to this fixture;
            # advisory commands do not universally refuse above the thresholds.
            assert ledger and 0 < int(ledger[1]) <= 5000000 + 2 * workcap and 0 < int(ledger[2]) <= 3 * bytecap, report.stdout
            print(f'RXAS_OPT_JOB|engine={args.engine}|source={source.name}|seconds={time.monotonic() - started:.3f}'
                  f'|work={int(ledger[1])}|bytes={int(ledger[2])}', flush=True)
            if args.engine == 'none':
                assert b': keep: cleanup.disabled|' in report.stdout, report.stdout
                original = source.read_text()
                rendered = target.read_text()
                before = bodies(original)
                after = bodies(rendered)
                assert before == after, ('none preserves every procedure frame and executable instruction', before, after)
                def metadata(text):
                    return [line.strip() for line in text.splitlines()
                            if line.strip().startswith('.') or line.strip().endswith(':')
                            or re.match(r'^[A-Za-z_][A-Za-z_0-9.]*\(\)', line)]
                assert metadata(original) == metadata(rendered), 'none preserves exact G metadata records, headers, labels and identities'
            return target

        def assemble(source, legacy=False):
            if legacy:
                directory = work / 'native-legacy'
                directory.mkdir(exist_ok=True)
                copied = directory / source.name
                shutil.copy2(source, copied)
                source = copied
            run([tool('rxas'), *([] if legacy else ['-n']), source])
            return source.with_suffix('.rxbin')

        def execute(name, inputs, expected, prepared=False, selected=None):
            image = work / (name + '.rxbin')
            report = run([tool('rxlink'), *(['--inline-prepared', '--inline-policy', 'all-legal'] if prepared else []),
                         '-o', image, *inputs, runtime / 'library.rxbin'])
            if prepared:
                assert selected is not None, 'prepared case requires an expansion witness'
                marker = ('RXLINK_PREPARED|selected=' + str(selected) + '|').encode()
                assert marker in report.stderr, report.stderr
            actual = run([tool('rxbvm'), image]).stdout.replace(b'\r\n', b'\n')
            assert actual == expected, (name, expected, actual)

        # Preparation thresholds are advisory at the ordinary command entry.
        # The independent hand value also covers the installed wrapper route.
        policy_source = work / 'advisory-hand.rxas'
        policy_source.write_text('main() .locals=1\nload r0,42\nitos r0\nsay r0\nret 0\n')
        policy_output = work / 'advisory-optimized.rxas'
        policy_report = run([optimizer, '--engine', args.engine, '--prepare-work', '1',
                             '-o', policy_output, policy_source])
        require_resource_warning(policy_report.stderr)
        assert re.search(rb'LL_RXAS_OPT: .*: (changed|keep):', policy_report.stdout), policy_report.stdout
        execute('advisory-consumer', [assemble(policy_output)], b'42\n')

        if args.engine == 'current':
            # Each walk has an independent trip counter. An incorrect copy
            # rewrite yields a wrong value even if every walk still returns.
            loop = work / 'loop-copy.rxas'
            loop_hand = work / 'loop-copy.expected.rxas'
            shutil.copy2(Path(__file__).with_name(loop.name), loop)
            shutil.copy2(Path(__file__).with_name(loop_hand.name), loop_hand)
            expected = b'8\n8\n9\n'
            all_groups = optimize(loop, 'loop-copy-all', 1000000, 67108864)
            values = optimize(loop, 'loop-copy-values', 1000000, 67108864, capabilities='values')
            for label, code in (('original', loop), ('hand', loop_hand), ('values', values), ('all', all_groups)):
                execute('loop-copy-' + label, [assemble(code)], expected)
            emitted = bodies(values.read_text())
            handwritten = bodies(loop_hand.read_text())
            for procedure in ('advance', 'observe', 'refresh'):
                actual_adds = [op for op in emitted[procedure][1] if op.startswith('iadd ')]
                hand_adds = [op for op in handwritten[procedure][1] if op.startswith('iadd ')]
                assert actual_adds == hand_adds, (procedure, actual_adds, hand_adds)

        if args.installed:
            hand = work / 'installed-hand.rxas'
            hand.write_text('main() .locals=1 .entry=program-default\n'
                            'load r0,42\nbeq good,r0,42\nsay "BAD"\nret 1\n'
                            'good:\nsay "42"\nret 0\n')
            optimized = optimize(hand, 'installed-optimized', 1000000, 67108864)
            text = optimized.read_text()
            if args.engine != 'none':
                assert 'beq ' not in text and '"BAD"' not in text and 'say "42"' in text, text
            execute('installed-consumer', [assemble(optimized)], b'42\n')
            print('RXAS_OPT_INSTALLED|PASS')
            return

        local_expected = b'14\n9\n11\n1\n2\n12\n10\n'
        quality_findings = []
        local = compile_source(fixtures / 'local-g.crexx', 'local')
        local_optimized = optimize(local, 'local-optimized')
        execute('local-normal', [assemble(local)], local_expected)
        execute('local-optimized', [assemble(local_optimized)], local_expected)
        hand = work / 'local-hand.rxas'
        shutil.copy2(fixtures / hand.name, hand)
        execute('local-hand', [assemble(hand)], local_expected)
        before = bodies(local.read_text())['llf1']
        after = bodies(local_optimized.read_text())['llf1']
        if args.engine != 'none':
            if after[0] >= before[0]:
                quality_findings.append(f'actual local frame must improve: {before[0]} -> {after[0]}')
            if len(after[1]) >= len(before[1]):
                quality_findings.append(f'actual local code must improve: {len(before[1])} -> {len(after[1])}')
        quality_report = (f'RXAS_OPT_QUALITY|engine={args.engine}|locals.before={before[0]}|locals.after={after[0]}'
                          f'|instructions.before={len(before[1])}|instructions.after={len(after[1])}')
        assert '.inlineframe ' in local_optimized.read_text() and '.inlinemap ' in local_optimized.read_text()
        if args.engine == 'none':
            execute('local-native-legacy', [assemble(local_optimized, True)], local_expected)

        provider = compile_source(fixtures / 'provider-g.crexx', 'inlineprovider')
        raw_provider = assemble(provider)
        shutil.copy2(raw_provider, runtime / raw_provider.name)
        caller = compile_source(fixtures / 'caller-g.crexx', 'caller')
        provider_optimized = optimize(provider, 'provider-optimized')
        caller_optimized = optimize(caller, 'caller-optimized')
        provider_text = provider_optimized.read_text()
        assert 'inlineprovider.bump' in provider_text and 'inlineprovider.quotient' in provider_text
        assert len(re.findall(r'LP1;prepared=', provider_text)) == 2
        for field in ('digits', 'fuzz', 'form', 'case', 'standard'):
            assert re.search(r'\.inlineexit\s+[^\n]*,"' + field + r'",r\d+', provider_text), field
        optimized_provider_image = assemble(provider_optimized)
        optimized_caller_image = assemble(caller_optimized)
        execute('cross-normal', [assemble(caller), raw_provider], b'8\n')
        execute('cross-optimized', [optimized_caller_image, optimized_provider_image], b'8\n')
        execute('cross-prepared', [optimized_caller_image, optimized_provider_image], b'8\n', True, 1)
        if args.engine == 'none':
            legacy_provider_image = assemble(provider_optimized, True)
            legacy_caller_image = assemble(caller_optimized, True)
            execute('cross-native-legacy', [legacy_caller_image, legacy_provider_image], b'8\n')
            execute('cross-native-legacy-prepared', [legacy_caller_image, legacy_provider_image], b'8\n', True, 1)
        cross_hand = work / 'cross-hand.rxas'
        shutil.copy2(fixtures / cross_hand.name, cross_hand)
        execute('cross-hand', [assemble(cross_hand)], b'8\n')

        numeric_expected = b'0.333333333333333333\nnormal-restored\ncold-restored\n'
        numeric = work / 'numeric-caller.rxas'
        shutil.copy2(fixtures / numeric.name, numeric)
        execute('numeric-optimized', [assemble(numeric), optimized_provider_image], numeric_expected)
        execute('numeric-prepared', [numeric.with_suffix('.rxbin'), optimized_provider_image], numeric_expected, True, 2)
        if args.engine == 'none':
            legacy_numeric_image = assemble(numeric, True)
            execute('numeric-native-legacy', [legacy_numeric_image, legacy_provider_image], numeric_expected)
            execute('numeric-native-legacy-prepared', [legacy_numeric_image, legacy_provider_image], numeric_expected, True, 2)
        numeric_hand = work / 'numeric-hand.rxas'
        shutil.copy2(fixtures / numeric_hand.name, numeric_hand)
        execute('numeric-hand', [assemble(numeric_hand)], numeric_expected)

        previous = work / 'previous.rxas'
        previous.write_bytes(b'previous output must survive\n')
        malformed = work / 'malformed.rxas'
        malformed.write_text('main() .locals=0\nmadeup\n')
        for options, source in (([], malformed), (['--procedure', 'absent'], local),
                                (['--engine', 'automatic'], local),
                                (['--work', '0'], local),
                                (['--bytes', '0'], local),
                                (['--prepare-work', '0'], local),
                                (['--prepare-work', '9223372036854775808'], local)):
            run([optimizer, *options, '-o', previous, source], False)
            assert previous.read_bytes() == b'previous output must survive\n'
            assert not previous.with_name(previous.name + '.llrxc-stage').exists()
        # Exercise the existing publisher's exclusive staging boundary through
        # this command; it must leave another owner's stage and prior output.
        declaration_only = work / 'declarations.rxas'
        declaration_only.write_text('.globals=0\n')
        stage = previous.with_name(previous.name + '.llrxc-stage')
        stage.mkdir()
        (stage / 'other-owner').write_bytes(b'owned elsewhere')
        run([optimizer, '-o', previous, declaration_only], False)
        assert previous.read_bytes() == b'previous output must survive\n'
        assert (stage / 'other-owner').read_bytes() == b'owned elsewhere'
        (stage / 'other-owner').unlink()
        stage.rmdir()
        repeated = optimize(caller, 'caller-repeat')
        assert repeated.read_bytes() == caller_optimized.read_bytes()
        print('RXAS_OPT_FUNCTIONAL|PASS')
        print(quality_report)
        for finding in quality_findings:
            print('RXAS_OPT_QUALITY|FAIL|' + finding)
        assert not quality_findings, '; '.join(quality_findings)
    print('RXAS_OPT_BASELINE|PASS' if args.engine == 'none' else 'RXAS_OPT_PIPELINE|PASS')


if __name__ == '__main__':
    main()
