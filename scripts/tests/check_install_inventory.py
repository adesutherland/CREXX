#!/usr/bin/env python3
"""Install twice from a populated build tree; reject accidental output harvesting."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile
import uuid

def bytecode_module(value):
    if not re.fullmatch(r'[A-Za-z][A-Za-z0-9_-]*', value):
        raise argparse.ArgumentTypeError('expected a bytecode module name without a path or extension')
    return value

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--build', required=True, type=Path)
parser.add_argument('--cmake', default='cmake')
parser.add_argument('--expect-bytecode', action='append', type=bytecode_module, default=[])
parser.add_argument('--target-client', type=Path)
parser.add_argument('--target-expected', type=Path)
args = parser.parse_args()
if bool(args.target_client) != bool(args.target_expected):
    parser.error('--target-client and --target-expected must be supplied together')


def run_checked(command, work):
    result = subprocess.run([str(part) for part in command], cwd=work,
                            capture_output=True, text=True)
    if result.returncode or result.stderr:
        raise RuntimeError(f'installed command failed ({result.returncode}): {command}\n'
                           + result.stdout[-5000:] + result.stderr[-5000:])
    return result.stdout.replace('\r\n', '\n')


def target_lines(text):
    # Ordinary labels occupy no instruction; keep every header/instruction and
    # all other metadata strict against the independently authored hand target.
    lines = (line.strip() for line in text.splitlines())
    return [line for line in lines if line and not line.startswith('*')
            and not re.fullmatch(r'[A-Za-z_§][A-Za-z0-9_.#§-]*:', line)]


def check_target_client(prefix, work):
    """Use installed tools/imports only; neither build nor consult build images."""
    bindir = prefix/'bin'

    def command(name):
        path = bindir/name
        return path if path.is_file() else bindir/(name+'.exe')

    runtime = [bindir/(name+'.rxbin') for name in (
        'library', 'rxfnsl', 'rxfnsl-analysis', 'rxfnsl-rxas',
        'rxfnsl-target', 'rxfnsl-target-io', 'llrxastext')]
    for image in runtime:
        assert image.is_file(), 'incomplete installed target closure: '+str(image)
    work.mkdir()
    run_checked([command('rxc'), '-x', '--no-exe-import', '-i', bindir,
                 '-o', 'target-client', args.target_client.resolve()], work)
    run_checked([command('rxas'), 'target-client'], work)
    run_checked([command('rxlink'), '-s', '-o', 'target-client-linked',
                 'target-client.rxbin', *runtime], work)
    expected = target_lines(args.target_expected.read_text())
    for engine in ('current', 'ssa'):
        output = run_checked([command('rxbvm'), 'target-client-linked.rxbin',
                              '-a', engine], work)
        assert target_lines(output) == expected, f'{engine}: installed cleanup differs from independent hand target:\n{output}'
        stem = 'target-'+engine
        (work/(stem+'.rxas')).write_text(output)
        run_checked([command('rxas'), '-n', stem], work)
        run_checked([command('rxlink'), '-s', '-o', stem+'-linked', stem+'.rxbin'], work)
        actual = run_checked([command('rxbvm'), stem+'-linked.rxbin'], work)
        assert actual == '42\n', f'{engine}: installed emitted program returned {actual!r}'


build = args.build.resolve()
name = 'test_obsolete_' + uuid.uuid4().hex
sentinels = [build/'bin'/f'{name}.rxbin', build/'bin/providers'/f'{name}.rxplugin']
try:
    for p in sentinels:
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text('not a product\n')
    with tempfile.TemporaryDirectory(prefix='crexx install inventory ') as temp:
        prefix = Path(temp)/'prefix with spaces'
        previous = None
        for attempt in (1, 2):
            result = subprocess.run([args.cmake, '--install', str(build), '--prefix', str(prefix)],
                                    capture_output=True, text=True)
            if result.returncode:
                raise RuntimeError('install failed:\n'+(result.stdout+result.stderr)[-5000:])
            inventory = {str(p.relative_to(prefix)) for p in prefix.rglob('*') if p.is_file()}
            assert not any(name in p for p in inventory), 'stale artifact installed'
            assert not any(Path(p).name.startswith(('test_', 'rxbvm_instrumented', 'rxtvm_instrumented'))
                           for p in inventory if p.startswith('bin/')), 'test harness installed'
            for command in ('crexx', 'rxc', 'rxc-c', 'rxas', 'rxlink', 'rxdas', 'rxvm', 'rxlang', 'rxbuild'):
                assert (prefix/'bin'/command).exists() or (prefix/'bin'/f'{command}.exe').exists(), command
            for module in ('library', 'classlib', 'classlib_native', 'rxfnsc', 'rxfnsg', 'rxfnsl', 'rxlanglib'):
                assert (prefix/'bin'/f'{module}.rxbin').is_file(), module
            for module in args.expect_bytecode:
                original = build/'bin'/f'{module}.rxbin'
                installed = prefix/'bin'/f'{module}.rxbin'
                assert original.is_file(), 'selected bytecode was not built: ' + module
                assert installed.is_file(), 'selected bytecode was not installed: ' + module
                assert installed.read_bytes() == original.read_bytes(), 'installed bytecode differs: ' + module
            for provider in ('rxcstream', 'rxconsole', 'rxfloat'):
                assert any((prefix/'bin/providers'/f'{provider}{ext}').is_file() for ext in ('.a','.lib')), provider
            assert (prefix/'bin/rxprecomp.rxplugin').is_file(), 'preprocessor provider'
            assert any((prefix/'bin'/f'rxprecomp_static{ext}').is_file() for ext in ('.a','.lib'))
            for alias, canonical in [('rx_rxmath.rxplugin', 'rxfloat.rxplugin')]:
                assert (prefix/'bin'/alias).read_bytes() == (prefix/'bin'/canonical).read_bytes()
            for ext in ('.a', '.lib'):
                canonical = prefix/'bin'/f'rxfloat_static{ext}'
                if canonical.exists():
                    # CMake may run ranlib on installed TARGET archives. The
                    # compatibility FILE copy must preserve the original input.
                    assert (prefix/'bin'/f'rx_rxmath_static{ext}').read_bytes() == (build/'bin'/f'rxfloat_static{ext}').read_bytes()
            for manifest in (prefix/'bin/providers').glob('*.native.json'):
                data = json.loads(manifest.read_text())
                for entry in data['link_libraries'] + data['runtime_files']:
                    assert hashlib.sha256((manifest.parent/entry['path']).read_bytes()).hexdigest() == entry['sha256']
            if previous is not None:
                assert inventory == previous, 'repeated install inventory changed'
            previous = inventory
        if args.target_client:
            check_target_client(prefix, Path(temp)/'installed target client')
        print(f'PASS: fresh/repeated install, spaces, {len(previous)} files, provider closure and stale-artifact exclusion')
finally:
    for p in sentinels:
        p.unlink(missing_ok=True)
