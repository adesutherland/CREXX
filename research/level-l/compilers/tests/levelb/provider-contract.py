#!/usr/bin/env python3
"""Native declarations through the Level B compiler, assembler, linker and VM."""
import argparse
from collections import Counter
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory


HERE = Path(__file__).resolve().parent
OBJECT = 'rx_rxpa_objects'
SIGNATURES = {
    'rxfs': {
        'rxfs.isfile': ('.int', 'path=.string'),
        'rxfs.listdir': ('.int', 'path=.string,expose entries=.string[]'),
    },
    OBJECT: {
        'rxpa_objects.box.§factory': ('.rxpa_objects..box', 'initial=.int'),
        'rxpa_objects.box.§factory.from': ('.rxpa_objects..box', 'initial=.int'),
        'rxpa_objects.box.read': ('.int', ''),
        'rxpa_objects.box.exchange': ('.void', 'expose amount=.int'),
        'rxpa_objects.native_text': ('.string', ''),
    },
}
USED = {
    'rxfs.isfile': 'rxfs',
    'rxpa_objects.box.§factory': OBJECT,
    'rxpa_objects.box.exchange': OBJECT,
    'rxpa_objects.box.read': OBJECT,
}
OBJECT_ROWS = {
    '.meta "rxpa_objects.box"="b" ".unknown" .class',
    '.meta "rxpa_objects.counter"="b" ".unknown" .interface',
    '.meta "rxpa_objects.box"="rxpa_objects.counter" .implements',
    '.meta "rxpa_objects.box"="method" "exchange" ".void" "expose amount=.int" .member',
    '.meta "rxpa_objects.counter"="factory" "*" ".rxpa_objects..counter" "initial=.int" .member',
}
SIGNATURE = re.compile(r'^\.meta\s+"([^"]+)"\s*=\s*"b"\s+"([^"]+)"\s+\S+\(\)\s+"([^"]*)"$')
PROVENANCE = re.compile(r'^\.meta\s+"([^"]+)"\s*=\s*"(\.provider(?:\.optional|\.required)?)"\s+"([^"]+)"$')


def check(condition, message):
    if not condition:
        raise AssertionError(message)


def run(cwd, *command, code=0):
    result = subprocess.run(command, cwd=cwd, capture_output=True, text=True, encoding='utf-8',
                            timeout=300)
    check(result.returncode == code and not result.stderr,
          f'{command} exited {result.returncode}\n{result.stdout[-2000:]}\n{result.stderr[-2000:]}')
    return result.stdout


def write(path, text):
    path.write_text(text, encoding='utf-8')
    return path


def arguments(text):
    return re.sub(r'\s*([=,])\s*', r'\1', text.strip())


def identity(name):
    # RXAS accepts literal UTF-8 or hex escapes for the bytes of a factory symbol.
    return re.sub(r'(?:\\x[0-9a-fA-F]{2})+',
                  lambda m: bytes.fromhex(m[0].replace('\\x', '')).decode('utf-8'), name)


def metadata(text):
    lines = [line.strip() for line in text.splitlines()]
    signatures, claims = {}, {}
    for line in lines:
        match = SIGNATURE.fullmatch(line)
        if match:
            name, result, args = match.groups()
            name = identity(name)
            check(name not in signatures, f'duplicate signature for {name}')
            signatures[name] = (result, arguments(args))
        match = PROVENANCE.fullmatch(line)
        if match:
            name, kind, provider = match.groups()
            name = identity(name)
            check(name not in claims, f'duplicate provider requirement for {name}')
            claims[name] = (kind, provider)
    return signatures, claims


def check_contract(text, provider):
    signatures, claims = metadata(text)
    for name, expected in SIGNATURES[provider].items():
        check(signatures.get(name) == expected, f'{name} signature: {signatures.get(name)} != {expected}')
    check(claims.keys() == signatures.keys() and set(claims.values()) == {('.provider', provider)},
          f'unpaired native callable or wrong provider in {provider}: {claims}')
    lines = {line.strip() for line in text.splitlines()}
    if provider == OBJECT:
        check(OBJECT_ROWS <= lines, f'missing object metadata: {OBJECT_ROWS - lines}')
    exposed = re.findall(r'(?m)^\s*\S+\(\)\s+\.expose\s*=\s*(\S+)\s*$', text)
    check(Counter(exposed) == Counter(signatures.keys()), f'{provider} exposure/signature mismatch')
    check('.locals=' not in text, f'{provider} has a procedure definition')
    return signatures, claims, {line for line in lines if line.endswith(('.member', '.implements', '.interface', '.class'))}


def assemble(args, work, source, output):
    run(work, args.rrxas, '--work', '8000000', '-o', output, source)
    check(output.read_bytes()[:8] == b'cReXx008', f'{output} is not RXBIN 008')


def disassemble(args, work, image):
    return run(work, args.das, '-p', image)


def contracts(args, work):
    """Compare every published declaration in the two SDK products plus independent source expectations."""
    directories = [args.build / 'bin/providers', args.build / 'tests/rxpa/providers']
    sdk = args.build / 'bin/contracts'
    generated = work / 'contracts'
    generated.mkdir()
    assembled = work / 'assembled'
    assembled.mkdir()
    for provider, directory in zip(('rxfs', OBJECT), directories):
        plugin = directory / (provider + '.rxplugin')
        text = run(work, args.contract, '--rxas', plugin)
        expected = check_contract(text, provider)
        write(work / (provider + '.rxas'), text)
        from_text = assembled / (provider + '.rxbin')
        assemble(args, work, work / provider, from_text)
        direct = generated / (provider + '.rxbin')
        run(work, args.contract, '--rxbin', plugin, '-o', direct)
        check(direct.read_bytes()[:8] == b'cReXx008', f'{direct} is not RXBIN 008')
        for image in (from_text, direct):
            check(check_contract(disassemble(args, work, image), provider) == expected,
                  f'{image} lost native declarations')
        installed = sdk / (provider + '.rxbin')
        if provider == 'rxfs':
            check(installed.read_bytes() == direct.read_bytes(), 'staged rxfs contract differs from SDK output')
    # Use only the reassembled images here. Looking at their metadata alone
    # cannot establish that their module names match their provider claims.
    output = work / 'from-text.rxas'
    run(work, args.compiler, '-i', assembled, '-o', output, HERE / 'provider-consumer.crexx')
    _, claims = metadata(output.read_text(encoding='utf-8'))
    check(claims == {name: ('.provider', owner) for name, owner in USED.items()},
          f'reassembled declarations not resolved: {claims}')
    return directories, generated


def consumer(args, work, directories, generated, source, used, expected_output):
    assembly = work / (source.stem + '.rxas')
    run(work, args.compiler, '-i', args.build / 'bin', '-i', args.build / 'bin/contracts',
        '-i', generated, '-o', assembly, source)
    text = assembly.read_text(encoding='utf-8')
    signatures, claims = metadata(text)
    expected = {name: ('.provider', provider) for name, provider in used.items()}
    check(claims == expected, f'first-use provider declarations: {claims}')
    for name, provider in used.items():
        check(signatures.get(name) == SIGNATURES[provider][name], f'consumer signature for {name}')
    lines = text.splitlines()
    for index, line in enumerate(lines):
        match = PROVENANCE.fullmatch(line.strip())
        if match:
            signature = SIGNATURE.fullmatch(lines[index-1].strip())
            check(signature and signature[1] == match[1], f'provider is not adjacent to {match[1]} signature')
    assembled = work / (source.stem + '.rxbin')
    assemble(args, work, assembly, assembled)
    linked = work / 'linked.rxbin'
    requirements = work / 'requirements'
    run(work, args.link, '-p', requirements, '-o', linked, assembled)
    for image in (assembled, linked):
        image_signatures, image_claims = metadata(disassemble(args, work, image))
        check(image_claims == expected and all(image_signatures.get(n) == signatures[n] for n in used),
              f'{image} lost a native provider or its signature')
    fields = requirements.read_text(encoding='utf-8').splitlines()
    check(fields[0] == 'CREXX-RXPA-REQUIREMENTS 1', 'missing provider requirements header')
    projected = []
    for row in fields[1:]:
        kind, provider, name, result, params, module = row.split('\t')
        projected.append((kind, provider, name, result, arguments(params), module))
    check(Counter(projected) == Counter(('required', owner, n, *signatures[n], source.stem)
                                         for n, owner in used.items()), f'linker requirements: {projected}')
    for vm in args.vm:
        actual = run(work, vm, '--provider-path', ';'.join(map(str, directories)), linked)
        check(actual == expected_output, f'{vm}: {actual!r}')


def ownership(args, work):
    """Only this module's own provider claim can promote its zero-code import to a declaration."""
    source = write(work / 'probe.crexx', 'options levelb\nimport probe\nsay probe..value()\n')
    output = work / 'probe.rxas'
    signature = '.meta "probe.value"="b" ".int" ext() ""\n'
    stub = '.globals=0\n.meta "probe.marker"="b" ".unknown" .class\next() .expose=probe.value\n'
    claim = '.meta "probe.value"=".provider.optional" "probe_plugin"\n'
    for case, module, declarations, accepted in (
        ('native', 'probe_plugin', claim + signature, True),
        ('wrong-owner', 'consumer', signature + claim, False),
        ('ordinary', 'probe_plugin', signature, False),
        ('wrong-procedure', 'probe_plugin',
         'other() .expose=probe.other\n' + signature.replace('ext()', 'other()') + claim, False),
        ('with-code', 'probe_plugin', signature + claim + 'caller() .locals=0\nret 0\n', False),
    ):
        root = work / case
        root.mkdir()
        # rrxas uses the source basename verbatim as its module identity.
        write(root / (module + '.rxas'), stub + declarations)
        image = root / 'probe.rxbin'
        assemble(args, work, root / module, image)
        write(output, 'previous output\n')
        diagnostic = run(work, args.compiler, '-i', root, '-o', output, source, code=0 if accepted else 1)
        if accepted:
            _, claims = metadata(output.read_text(encoding='utf-8'))
            check(claims == {'probe.value': ('.provider.optional', 'probe_plugin')}, f'{case}: {claims}')
        else:
            check('unknown routine' in diagnostic and 'probe..value' in diagnostic, f'{case}: {diagnostic}')
            check(output.read_text() == 'previous output\n', f'{case}: rejection changed prior output')


def main():
    parser = argparse.ArgumentParser()
    for option in ('build', 'compiler', 'contract', 'rrxas', 'link', 'das'):
        parser.add_argument('--' + option, type=Path, required=True)
    parser.add_argument('--vm', action='append', type=Path, required=True)
    args = parser.parse_args()
    with TemporaryDirectory(prefix='llb-provider-') as scratch:
        work = Path(scratch)
        ownership(args, work)
        directories, generated = contracts(args, work)
        write(work / 'present', '')
        consumer(args, work, directories, generated, HERE / 'provider-consumer.crexx', USED, '1 0\n40 42\n')
        source = HERE.parents[4] / 'tests/rxpa/rxpa_objects_class_only.crexx'
        factories = {'rxpa_objects.box.§factory': OBJECT, 'rxpa_objects.box.§factory.from': OBJECT}
        consumer(args, work, directories, generated, source, factories, 'PASS: C native class-only provider loading\n')
    print('LLB|provider-contract|PASS')


if __name__ == '__main__':
    main()
