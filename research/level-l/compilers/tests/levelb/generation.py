#!/usr/bin/env python3
"""Build and compare two pure-Rexx Level B toolchain generations."""

import argparse
from collections import defaultdict
from contextlib import contextmanager
import filecmp
from hashlib import sha256
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
from time import perf_counter

from generation_sources import COMPILERS, LEVEL_L, UNICODE_DATA, source_inventory


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[4]
G0_IMAGES = {
    'rxlang': 'langtools/bootstrap/L2/rxlang-linked.rxbin',
    'llrxc-b': 'research/level-l/compilers/backend/opt/llrxc-b-linked.rxbin',
    'rrxas': 'research/level-l/toolchain/langtools/rxas/rrxas-command-linked.rxbin',
    'llrxlink': 'langtools/rxlink/llrxlink-linked.rxbin',
}
COMMANDS = {
    'rxlang': 'rxlang/rxlang',
    'llrxc-b': 'llrxc-b/llrxc-b',
    'rrxas': 'rrxas/rrxas-cli',
    'llrxlink': 'llrxlink/llrxlink-cli',
}
CATALOGUE = Path('generated/llrxascatalog.crexx')
UNICODE_SOURCE = Path('generated/lludata.crexx')
RXBIN_MAGIC = b'cReXx008'
DIAGNOSTIC = re.compile(rb'(?im)^\s*(?:warning:|error:|panic:|LL_RESOURCE_WARNING\|)')
ASSEMBLY_PROFILE = (
    '--opt-level', '0', '--work', '300000000', '--bytes', '536870912',
    '--limit', 'source.bytes=16777216', '--limit', 'scan.work=200000000',
    '--limit', 'parse.work=300000000', '--limit', 'tree.entries=8000000',
)


class BuildError(Exception):
    """The input, an operation, or an independent check failed."""


def require(condition, message):
    if not condition:
        raise BuildError(message)


def regular_file(path):
    require(path.is_file() and path.stat().st_size > 0, f'missing or empty input {path}')
    return path


def rxbin(path):
    with regular_file(path).open('rb') as stream:
        require(stream.read(len(RXBIN_MAGIC)) == RXBIN_MAGIC, f'{path}: expected RXBIN 008')
    return path


def snapshot(root, build, work, units):
    """Freeze authored source and the single generated native ISA input."""
    source_dir = work / 'source'
    paths = {unit.source for unit in units.values()} - {CATALOGUE, UNICODE_SOURCE}
    paths.update(COMPILERS / 'tests/levelb' / name for name in ('nested.crexx', 'sdk.crexx'))
    unicode_dir = root / UNICODE_DATA
    checksums = (unicode_dir / 'SHA256SUMS').read_text(encoding='ascii').splitlines()
    require(checksums, f'no pinned checksums in {unicode_dir}')
    unicode_hashes = {}
    for record in checksums:
        match = re.fullmatch(r'([0-9a-f]{64})  ([-\w.]+(?:/[-\w.]+)*)', record)
        require(match, f'malformed Unicode checksum {record!r}')
        relative = Path(match[2])
        require('..' not in relative.parts, f'invalid Unicode data path {relative}')
        unicode_hashes[UNICODE_DATA / relative] = match[1]
    paths.update(unicode_hashes)
    for relative in sorted(paths | {CATALOGUE}):
        destination = source_dir / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        original = root / relative
        if relative == CATALOGUE:
            original = build / LEVEL_L / 'rxas/llrxascatalog.crexx'
        shutil.copyfile(regular_file(original), destination)
        if relative in unicode_hashes:
            require(sha256(destination.read_bytes()).hexdigest() == unicode_hashes[relative],
                    f'Unicode checksum changed for {original}')
    return source_dir


class VM:
    def __init__(self, paths, build, work, timeout):
        self.paths = tuple(regular_file(path.resolve()) for path in paths)
        require(len(set(self.paths)) == len(self.paths), 'VM paths must identify distinct executables')
        self.timeout = timeout
        self.providers = work / 'providers'
        self.providers.mkdir()
        plugin = build / 'bin/providers/rxfs.rxplugin'
        if not plugin.is_file():
            plugin = build / 'bin/rxfs.rxplugin'
        shutil.copyfile(regular_file(plugin), self.providers / 'rxfs.rxplugin')
        self.env = os.environ.copy()
        self.env.pop('CREXX_PROVIDER_PATH', None)

    def run(self, cwd, image, *args, vm=None, libraries=(), application_args=True):
        command = [vm or self.paths[0], '--no-autoload', '--provider-path', self.providers, image, *libraries]
        if application_args:
            command.extend(('-a', *args))
        try:
            result = subprocess.run(command, cwd=cwd, env=self.env, timeout=self.timeout,
                                    stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False)
        except subprocess.TimeoutExpired as error:
            raise BuildError(f'{cwd.name}: timed out after {self.timeout}s running {command!r}') from error
        if result.returncode or result.stderr or DIAGNOSTIC.search(result.stdout):
            output = result.stdout[-3200:] + result.stderr[-3200:]
            raise BuildError(f'{cwd.name}: command exited {result.returncode}: {command!r}\n'
                             f'{output.decode("utf-8", errors="replace")}')
        return result.stdout


class Generation:
    def __init__(self, folder, sources, tools, native_contract, vm, units, packages):
        self.folder = folder
        self.folder.mkdir()
        self.sources = sources
        self.tools = tools
        self.vm = vm
        self.units = units
        self.packages = packages
        self.done = {'@rxfs': native_contract}
        self.failed = {}
        self.active = []
        self.timings = defaultdict(float)
        self.outputs = set()

    def relative(self, path):
        return Path(os.path.relpath(path, self.folder))

    @contextmanager
    def phase(self, component, name, phase):
        started = perf_counter()
        print(f'LEVEL_B_GENERATION|{self.folder.name}|{component}|{name}|{phase}|start', flush=True)
        succeeded = False
        try:
            yield
            succeeded = True
        finally:
            elapsed = perf_counter() - started
            self.timings[(component, phase)] += elapsed
            status = 'ok' if succeeded else 'failed'
            print(f'LEVEL_B_GENERATION|{self.folder.name}|{component}|{name}|{phase}|'
                  f'{status}|seconds={elapsed:.3f}', flush=True)

    def tool(self, name, *args):
        return self.vm.run(self.folder, self.tools[name], *args)

    def output(self, relative):
        path = self.folder / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        require(not path.exists(), f'{path}: output already exists')
        self.outputs.add(relative)
        return path

    def build(self, key):
        if key in self.done:
            return self.done[key]
        if key in self.failed:
            raise BuildError(self.failed[key])
        require(key not in self.active, f'generation dependency cycle: {" -> ".join((*self.active, key))}')
        self.active.append(key)
        try:
            if key in self.units:
                image = self.assemble(self.units[key])
            elif key.startswith('@') and key[1:] in self.packages:
                image = self.link_package(key[1:])
            elif key.startswith('@') and key[1:] in COMMANDS:
                image = self.link_command(key[1:])
            else:
                raise BuildError(f'unknown generation target {key}')
            self.done[key] = image
            return image
        except BuildError as error:
            self.failed[key] = str(error)
            raise
        finally:
            self.active.pop()

    def dependencies(self, unit):
        result = {}
        pending = list(unit.dependencies)
        while pending:
            key = pending.pop(0)
            if key not in result:
                result[key] = self.build(key)
                if key in self.units:
                    pending.extend(self.units[key].dependencies)
        return result

    def imports(self, unit, dependencies):
        folder = self.folder / 'imports' / unit.key
        folder.mkdir(parents=True)
        for image in dependencies.values():
            destination = folder / image.name
            require(not destination.exists(), f'{unit.key}: conflicting import filename {image.name}')
            os.link(image, destination)
        return self.relative(folder)

    def generate_unicode(self, library):
        generator = self.build('tools/generate-properties')
        source = self.output(UNICODE_SOURCE)
        with self.phase('rxfnsl', 'lludata', 'generate'):
            self.vm.run(self.folder, generator,
                        self.relative(self.sources / UNICODE_DATA), self.relative(source),
                        libraries=(library,))
        return regular_file(source)

    def assemble(self, unit):
        dependencies = self.dependencies(unit)
        source = self.sources / unit.source
        if unit.source == UNICODE_SOURCE:
            source = self.generate_unicode(dependencies['@library'])
        stem = Path('modules') / unit.key
        assembly = self.output(stem.with_suffix('.rxas'))
        if unit.source.suffix in ('.rxl', '.levell'):
            with self.phase(unit.component, unit.name, 'generate'):
                generated = self.tool('rxlang', self.relative(source), '--rxas', *unit.grammar)
                require(generated.startswith(b'/* Unicode property data:'),
                        f'{unit.key}: unexpected rxlang output {generated[:300]!r}')
                assembly.write_bytes(generated)
        elif unit.source.suffix == '.rxas':
            shutil.copyfile(regular_file(source), assembly)
        else:
            arguments = []
            if dependencies:
                arguments = ['-i', self.imports(unit, dependencies)]
            with self.phase(unit.component, unit.name, 'compile'):
                self.tool('llrxc-b', *arguments, '-o', self.relative(assembly), self.relative(source))
        regular_file(assembly)
        image = self.output(stem.with_suffix('.rxbin'))
        with self.phase(unit.component, unit.name, 'assemble'):
            result = self.tool('rrxas', *ASSEMBLY_PROFILE, '-o', self.relative(image), self.relative(assembly))
            require(b': ok|work=' in result, f'{unit.key}: missing successful assembly status {result[:300]!r}')
        return rxbin(image)

    def link(self, name, images, selectors, *, root=False):
        output = self.output(Path('products') / (name + '.rxbin'))
        control = output.with_suffix('.ctl')
        directive = 'ROOT' if root else 'INCLUDE'
        controls = [f'INPUT {self.relative(image).as_posix()}' for image in images]
        controls.extend(f'{directive} {selector}' for selector in selectors)
        controls.extend(('NOINLINE', 'PRESERVE INLINE', f'OUTPUT {self.relative(output).as_posix()}'))
        control.write_text('\n'.join(controls) + '\n', encoding='utf-8')
        with self.phase(name, name, 'link'):
            self.tool('llrxlink', '-c', self.relative(control))
        return rxbin(output)

    def link_package(self, name):
        members = self.packages[name]
        return self.link(name, [self.build(key) for key in members], [self.units[key].name for key in members])

    def link_command(self, name):
        key = COMMANDS[name]
        module = self.build(key)
        dependencies = self.dependencies(self.units[key])
        dependencies.pop('@rxfs', None)
        return self.link(name, (module, *dependencies.values()), (self.units[key].name,), root=True)

    def all(self):
        for key in self.packages:
            self.build('@' + key)
        for key in self.units:
            self.build(key)
        return {name: self.build('@' + name) for name in COMMANDS}

    def report(self):
        for (component, phase), elapsed in sorted(self.timings.items()):
            print(f'LEVEL_B_GENERATION_SUMMARY|{self.folder.name}|{component}|{phase}|seconds={elapsed:.3f}',
                  flush=True)


def compare(first, second):
    require(first.outputs == second.outputs, 'generation output inventories differ')
    for relative in sorted(first.outputs):
        require(filecmp.cmp(first.folder / relative, second.folder / relative, shallow=False),
                f'G1 and G2 differ in {relative.as_posix()}')
    print(f'LEVEL_B_GENERATION_EQUAL|files={len(first.outputs)}', flush=True)


def consumer(work, source, commands, generation, vm, stem, expected, runners, marker):
    work.mkdir()
    fixture = source / COMPILERS / 'tests/levelb' / (stem + '.crexx')
    imports = work / 'imports'
    imports.mkdir()
    libraries = tuple(generation.done['@' + name] for name in generation.packages)
    for image in libraries:
        os.link(image, imports / image.name)
    assembly = stem + '.rxas'
    module = stem + '.rxbin'
    linked = stem + '-linked.rxbin'
    vm.run(work, commands['llrxc-b'], '-i', imports, '-o', assembly, fixture)
    vm.run(work, commands['rrxas'], '--opt-level', '0', '-o', module, assembly)
    vm.run(work, commands['llrxlink'], '--no-inline', '-r', stem, '-o', linked, module, *libraries)
    image = rxbin(work / linked)
    for runner in runners:
        actual = vm.run(work, image, vm=runner, application_args=False)
        require(actual == expected, f'{runner.name}: {work.name} output {actual!r}, expected {expected!r}')
        print(f'LEVEL_B_GENERATION_{marker}|{runner.name}|PASS', flush=True)


def run(args, work):
    units, packages = source_inventory(ROOT)
    sources = snapshot(ROOT, args.build, work, units)
    vm = VM(args.vm, args.build, work, args.timeout)
    images = {}
    for name, relative in G0_IMAGES.items():
        source = rxbin(args.build / relative)
        target = work / 'seed' / (name + '.rxbin')
        target.parent.mkdir(exist_ok=True)
        shutil.copyfile(source, target)
        images[name] = target
    contract = work / 'native-contract' / 'rxfs.rxbin'
    contract.parent.mkdir()
    shutil.copyfile(rxbin(args.build / 'bin/contracts/rxfs.rxbin'), contract)
    g1 = Generation(work / 'G1', sources, images, contract, vm, units, packages)
    try:
        if args.probe:
            failures = []
            for key in args.probe:
                try:
                    g1.build(key)
                except BuildError as error:
                    failures.append(key)
                    print(f'LEVEL_B_GENERATION_PROBE|{key}|FAIL|{error}', flush=True)
            require(not failures, f'failed G1 probes: {", ".join(failures)}')
            print('LEVEL_B_GENERATION_PROBE|PASS', flush=True)
            return
        tools_g1 = g1.all()
    finally:
        g1.report()
    # Fail before rebuilding the corpus if the generated tools cannot run the
    # independent arithmetic witness. Smoke outputs are outside both inventories.
    consumer(work / 'g1-smoke', sources, tools_g1, g1, vm, 'nested', b'0\n0\n1\n', vm.paths[:1], 'G1_SMOKE')
    g2 = Generation(work / 'G2', sources, tools_g1, contract, vm, units, packages)
    try:
        tools_g2 = g2.all()
    finally:
        g2.report()
    compare(g1, g2)
    consumer(work / 'g2-consumer', sources, tools_g2, g2, vm, 'sdk', b'3\nFAILURE\n', vm.paths, 'CONSUMER')
    print('LEVEL_B_GENERATION|PASS', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=lambda path: Path(path).resolve(), required=True,
                        help='prepared native-seeded G0 build')
    parser.add_argument('--vm', type=Path, action='append', required=True,
                        help='rxbvm first, then rxtvm for the final consumer')
    parser.add_argument('--timeout', type=int, default=1800, help='individual process timeout in seconds')
    parser.add_argument('--probe', action='append', metavar='TARGET',
                        help='development-only G1 target and its prerequisites, e.g. library/length or @library')
    args = parser.parse_args()
    if args.timeout <= 0 or (not args.probe and len(args.vm) != 2):
        parser.error('qualification requires rxbvm and rxtvm plus a positive timeout')
    try:
        with TemporaryDirectory(prefix='crexx-level-b-generation-') as temporary:
            run(args, Path(temporary).resolve())
    except (BuildError, OSError, ValueError) as error:
        parser.exit(1, f'LEVEL_B_GENERATION|FAIL|{error}\n')


if __name__ == '__main__':
    main()
