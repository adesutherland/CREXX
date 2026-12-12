#!/usr/bin/env python3
"""Check prepared SDK/compiler package boundaries without a nested build.

Real link controls, exact staged imports and owning source imports establish
selection/freshness boundaries. Independent executable fixtures establish the
packages' semantics; this check does not claim installed or platform delivery.
"""
import argparse
import hashlib
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[2]
# Independent package contract: do not derive expected membership from the
# producer being checked, or an accidental selector change would bless itself.
ANALYSIS = {'llirgraph', 'llireffects', 'llirinline'}
OPTIONAL = ANALYSIS | {'llrxascatalog', 'llrxas', 'llrxbin', 'llrxgraph', 'llrxi1capsule', 'llrxi1splice', 'llrxlink', 'llirexecute'}


def digest(path):
    result = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            result.update(block)
    return result.hexdigest()


def control(path):
    rows = path.read_text().splitlines()
    inputs = [Path(row[6:]).resolve() for row in rows if row.startswith('INPUT ')]
    selectors = [row[8:] for row in rows if row.startswith('INCLUDE ')]
    outputs = [Path(row[7:]).resolve() for row in rows if row.startswith('OUTPUT ')]
    assert inputs and selectors and len(outputs) == 1, (path, 'incomplete control')
    assert len(inputs) == len(set(inputs)), (path, 'duplicate input producer')
    assert len(selectors) == len(set(selectors)), (path, 'duplicate selector')
    assert all(item.is_file() for item in inputs), (path, 'unprepared input')
    assert outputs[0].with_suffix('.rxbin').is_file(), (path, 'unprepared image')
    assert 'PRESERVE INLINE' in rows, (path, 'lost SDK metadata')
    return inputs, set(selectors), outputs[0]


def imports(directory, originals, directories=()):
    expected = {path.name: path for path in originals}
    entries = list(directory.iterdir())
    actual = {path.name: path for path in entries if path.is_file()}
    nested = {path.name for path in entries if path.is_dir()}
    assert nested == set(directories), (directory, 'foreign module roots', sorted(nested), sorted(directories))
    assert all(path.is_file() or path.is_dir() for path in entries), (directory, 'unsupported import entry')
    assert actual.keys() == expected.keys(), (directory, sorted(actual), sorted(expected))
    for name, original in expected.items():
        assert digest(actual[name]) == digest(original), (directory, name, 'stale staged import')


def source_imports(paths, allowed):
    for path in paths:
        names = set(re.findall(r'^\s*import\s+([A-Za-z0-9_]+)', path.read_text(), re.M | re.I))
        rejected = {name for name in names if name.lower() not in allowed}
        assert not rejected, (path, 'foreign source dependency', sorted(rejected))


def core_dependencies():
    owner = ROOT / 'lib/rxfnsl/rexx/CMakeLists.txt'
    rows = re.findall(r'^set\((RXFNSL_REXX_MODULES|RXFNSL_DEPS_\w+)\s+([^)]*)\)',
                      owner.read_text(), re.M)
    declarations = dict(rows)
    assert len(rows) == len(declarations), (owner, 'duplicate core declaration')
    modules = set(declarations.pop('RXFNSL_REXX_MODULES').split())
    direct = {name.removeprefix('RXFNSL_DEPS_'): set(values.split())
              for name, values in declarations.items()}
    assert (set(direct) <= modules and all(values <= modules for values in direct.values())), \
        (owner, 'foreign core dependency')
    closures = {}

    def visit(module, active):
        assert module not in active, (owner, 'cyclic core dependency', module)
        if module not in closures:
            dependencies = set(direct.get(module, ()))
            for dependency in direct.get(module, ()):
                dependencies.update(visit(dependency, active | {module}))
            closures[module] = dependencies
        return closures[module]

    for module in modules:
        visit(module, set())
    return modules, closures


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--config', required=True)
    parser.add_argument('--language', choices=('b', 'c', 'g'), action='append', default=[])
    parser.add_argument('--target-io', action='store_true')
    args = parser.parse_args()
    build = args.build.resolve()
    sdk = build / 'lib/rxfnsl'
    base = build / 'bin/library.rxbin'
    core_image = build / 'bin/rxfnsl.rxbin'
    analysis_image = build / 'bin/rxfnsl-analysis.rxbin'

    core_inputs, core, output = control(sdk / 'rexx' / f'rxfnsl_link_{args.config}.ctl')
    assert output == sdk / 'rexx/linked/rxfnsl'
    assert digest(output.with_suffix('.rxbin')) == digest(core_image), 'stale published core image'
    assert core == {path.stem for path in core_inputs} and not core & OPTIONAL
    assert 'llrecords' in core, 'missing shared reduction-record API'
    assert all(path.parent == sdk / 'rexx' for path in core_inputs)
    core_sources = list((ROOT / 'lib/rxfnsl/rexx').glob('*.crexx'))
    source_imports(core_sources, core | {'rxfnsb'})
    declared, dependencies = core_dependencies()
    assert core == declared, ('core image', 'declared module inventory', sorted(core), sorted(declared))
    # Source-compiled modules have private sibling import roots. Maintained
    # RXAS modules assemble directly and do not acquire a compiler import root.
    assembly_modules = {path.stem for path in (ROOT / 'lib/rxfnsl/rexx').glob('*.rxas')}
    assert assembly_modules <= core, ('unpackaged core RXAS module', assembly_modules - core)
    compiled_modules = core - assembly_modules
    imports(sdk / 'rexx/imports', [base], directories=compiled_modules)
    for module in sorted(compiled_modules):
        originals = [base] + [sdk / 'rexx' / (name + '.rxbin')
                              for name in sorted(dependencies[module])]
        imports(sdk / 'rexx/imports' / module, originals)

    packages = (
        ('analysis', 'analysis.ctl', 'rxfnsl-analysis', ANALYSIS,
         core | ANALYSIS | {'rxfnsb'}, [base, core_image]),
        ('rxas', 'rxas.ctl', 'rxfnsl-rxas',
         {'llrxascatalog', 'llrxas', 'llrxbin', 'llrxgraph', 'llrxi1capsule', 'llrxi1splice', 'llrxlink'},
         {'llrxascatalog', 'llrxas', 'llrxbin', 'llrxgraph', 'llrxi1capsule', 'llrxi1splice', 'llrxlink', 'lllimits', 'rxfnsb'},
         [base, sdk / 'rexx/lllimits.rxbin']),
        ('execute', 'execute.ctl', 'rxfnsl-execute', {'llirexecute'},
         core | {'llirgraph', 'llireffects', 'llirexecute', 'rxfnsb'},
         [base, core_image, analysis_image]),
    )
    for directory, filename, image, members, allowed, dependencies in packages:
        inputs, selectors, output = control(sdk / directory / filename)
        assert selectors == members == {path.stem for path in inputs}, (image, selectors)
        assert all(path.parent == sdk / directory for path in inputs), image
        public_image = build / 'bin' / (image + '.rxbin')
        assert output == sdk / directory / 'linked' / image
        assert digest(output.with_suffix('.rxbin')) == digest(public_image), \
            (image, 'stale published image')
        sources = list((ROOT / 'lib/rxfnsl' / directory).glob('*.crexx'))
        if directory == 'rxas':
            sources.append(sdk / 'rxas/llrxascatalog.crexx')
        source_imports(sources, allowed)
        imports(sdk / directory / 'imports', dependencies)

    # Hash the current source files in the canonical owner's declared order,
    # independently of the prepared view and its compiled-in fingerprint.
    catalog_owner = ROOT / 'cmake/CrexxRxasCatalog.cmake'
    catalog_inventory = re.search(r'^set\(_crexx_catalog_inputs\s+([^)]*)\)',
                                   catalog_owner.read_text(), re.M)
    assert catalog_inventory, (catalog_owner, 'missing fingerprint input inventory')
    catalog_inputs = re.findall(r'"\$\{CMAKE_SOURCE_DIR\}/([^"\s]+)"',
                                catalog_inventory.group(1))
    assert catalog_inputs and len(catalog_inputs) == len(set(catalog_inputs)), \
        (catalog_owner, 'invalid fingerprint input inventory')
    assert {'binutils/include/rxops.h', 'binutils/include/rxopeffects.h',
            'binutils/include/rxopsignals.h', 'binutils/rxopmeta.c'} <= set(catalog_inputs), \
        (catalog_owner, 'missing canonical opcode owner')
    fingerprint = hashlib.sha256(''.join(digest(ROOT / name) for name in catalog_inputs).encode()).hexdigest()
    assert fingerprint in (sdk / 'rxas/llrxascatalog.crexx').read_text(), 'stale canonical RXAS view'

    source_imports([ROOT / 'lib/rxfnsl/rxas/llrxgraph.crexx'], {'llrxbin', 'llrxascatalog'})
    # The Stage 0 link job must compile before a grammar, language compiler
    # or host plugin is available. Keep its source dependencies explicit.
    source_imports([ROOT / 'lib/rxfnsl/rxas/llrxlink.crexx'],
                   {'rxfnsb', 'lllimits', 'llrxascatalog', 'llrxbin', 'llrxgraph',
                    'llrxi1capsule', 'llrxi1splice'})
    source_imports([ROOT / 'langtools/rxlink/llrxlink-cli.crexx'], {'rxfnsb', 'llrxlink'})

    imports(build / 'langtools/bootstrap/imports', [base, core_image])
    tools = list((ROOT / 'langtools/rexx').glob('*.crexx'))
    tools += list((ROOT / 'langtools/common').glob('*.crexx'))
    source_imports(tools, core | {'rxfnsb', 'rxfs', 'llfront', 'llsyntax', 'llgenerate'})
    # The command reports file failures through _rxsysb.raise in library.rxbin.
    # Keep this dependency confined to the command's I/O boundary.
    source_imports([ROOT / 'langtools/rxlang.crexx'],
                   {'rxfnsb', '_rxsysb', 'lllimits', 'llir', 'llgenerate'})
    for helper in ('llrxastext', 'llbinmeta', 'llfileoutput'):
        dependencies = [base, core_image]
        if helper == 'llfileoutput':
            dependencies.append(build / 'bin/rxfs.rxplugin')
        imports(build / 'langtools/common' / (helper + '-imports'), dependencies)

    if args.target_io:
        # The optional assembler has a separate physical target closure.
        # These images must never displace the SDK imports in a compiler.
        toolchain = build / 'research/level-l/toolchain'
        target = toolchain / 'lib/rxfnsl/target'
        for directory, name, members in (
                (target, 'rxfnsl-target', {
                    'lltarget', 'lltargettransfer', 'lltargetcfg', 'lltargetremap', 'lltargetflow',
                    'rrxasssa', 'lltargetbodyview', 'lltargetsummary', 'lltargetnormalize', 'lltargetcleanup'}),
                (target / 'io', 'rxfnsl-target-io', {
                    'rrxasgrammar', 'rrxasrecords', 'rrxasprojection', 'rrxasinput',
                    'rrxasoutput', 'rrxasopt', 'rrxaspost'}),
                (target / 'io', 'rxfnsl-rxas-assemble', {
                    'rrxasmachine', 'rrxaslegacyproof', 'rrxaslegacy', 'rrxasassemble'})):
            inputs, selectors, output = control(directory / (name + '.ctl'))
            assert output == toolchain / 'packages' / name
            assert selectors == members == {p.stem for p in inputs}, (name, selectors)
            assert all(p.parent == directory for p in inputs)

    compilers = build / 'research/level-l/compilers'
    for language in args.language:
        owner = {'b': 'levelb', 'c': 'levelc', 'g': 'typed'}[language]
        inputs, selectors, output = control(compilers / owner / 'opt/service.ctl')
        assert output == compilers / 'products' / f'll{language}compiler'
        required = {'llirgraph', 'llireffects', 'llirinline',
                    'llrxascatalog', 'llrxas', 'llrxbin', 'llrxgraph', 'llrxi1capsule', 'llrxi1splice', 'llrxlink'}
        assert required <= selectors and 'llirexecute' not in selectors
        assert {analysis_image, build / 'bin/rxfnsl-rxas.rxbin'} <= set(inputs)
        assert build / 'bin/rxfnsl-execute.rxbin' not in inputs
        assert not any(path.is_relative_to(compilers.parent / 'toolchain') for path in inputs)
        assert not selectors & {'rxfnsl-analysis', 'rxfnsl-rxas', 'rxfnsl-execute'}
        foreign = {'typed', 'levelg', 'levelb', 'levelc'} - {owner, 'level' + language}
        assert all(not foreign.intersection(path.relative_to(compilers).parts)
                   for path in inputs if path.is_relative_to(compilers)), (language, 'foreign frontend')
        assert {f'll{x}grammar' for x in 'bcg'} & selectors == {f'll{language}grammar'}
        if language == 'b':
            assert {'llbcompiler', 'llbfront', 'llbsymbols', 'llbir', 'llbemit', 'llbbody'} <= selectors
            assert not {'rxcontract', 'llcontract', 'rxcexits', 'llcompilercontracts'} & selectors
            assert all(path.suffix == '.rxbin' for path in inputs)
    if 'c' in args.language:
        imports(compilers / 'backend/opt/imports-llctarget', [base, build / 'bin/rxfnsc.rxbin'])
        runtime_sources = list((ROOT / 'lib/rxfnsc').rglob('*.crexx'))
        runtime_sources += list((ROOT / 'research/level-l/compilers/levelc/runtime').glob('*.crexx'))
        for path in runtime_sources:
            names = re.findall(r'^\s*import\s+(\w+)', path.read_text(), re.M | re.I)
            assert not any(name.lower().startswith('ll') for name in names), (path, 'compiler/SDK runtime dependency')
    print('LEVEL_L_PACKAGE_CLOSURES|PASS')


if __name__ == '__main__':
    main()
