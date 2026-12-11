#!/usr/bin/env python3
"""Reject research inputs in the configured production build, test and install graph."""
import argparse
from pathlib import Path
import re
import tempfile


FORBIDDEN_TARGETS = {
    'rxfnsl_target', 'rxfnsl_target_io', 'rxfnsl_rxas_assemble',
    'rrxas', 'rrxasopt', 'rrxaspost', 'rrxaspost-image',
    'rrxas_self_assemble', 'rrxas_aggregate_observe',
    'performance_prepared_inlining_runner', 'performance_rrxas_selfbuild_runner',
    'llrxas', 'llrxasopt', 'llrxaspost', 'llrxaspost-image',
    'llrxas_self_assemble', 'llrxas_aggregate_observe',
    'performance_llrxas_selfbuild_runner',
    'stage-research-compilers', 'stage-research-target-tools',
}


def research_reference(text, source, build):
    text = text.replace('\\', '/').replace('$ ', ' ').replace('$:', ':')
    roots = ((str(source).replace('\\', '/'), '<SOURCE>'),
             (str(build).replace('\\', '/'), '<BUILD>'))
    for root, replacement in sorted(roots, key=lambda item: len(item[0]), reverse=True):
        text = text.replace(root.rstrip('/') + '/', replacement + '/')
    # Only repository/build children and relative paths are research inputs.
    # A user's checkout or build parent may itself be called "research".
    return re.search(r'(?:<SOURCE>|<BUILD>)/research/|(?<![A-Za-z0-9_./-])research/', text) is not None


def inspect(build):
    errors = []
    directories = build / 'production-directories.tsv'
    rows = [row.split('\t') for row in directories.read_text().splitlines() if row]
    assert rows and all(len(row) == 2 for row in rows), 'invalid configured-directory inventory'
    source_root = Path(rows[0][0])
    manifests = {directories}
    for source, binary in rows:
        if research_reference(source + '/', source_root, build) or research_reference(binary + '/', source_root, build):
            errors.append('configured research directory: ' + source)
        directory = Path(binary)
        manifests.update(directory / name for name in ('CTestTestfile.cmake', 'cmake_install.cmake'))
        manifests.update((directory / 'CMakeFiles').glob('*.dir/build.make'))
        manifests.update(directory.glob('*.vcxproj'))
    manifests.update(build / name for name in (
        'build.ninja', 'compile_commands.json', 'CMakeFiles/Makefile.cmake',
        'CMakeFiles/Makefile2', 'qa-fixture-files.txt', 'qa-native-files.txt',
        'qa-build-targets.tsv'))
    manifests.update((build / 'CMakeFiles').glob('impl-*.ninja'))
    manifests.update(build.glob('build-*.ninja'))
    manifests.update(build.glob('*.xcodeproj/project.pbxproj'))
    manifests.update(build.glob('qa-build-targets-*.tsv'))
    manifests.update(build.glob('qa-native-files-*.txt'))
    for manifest in sorted(manifests):
        if manifest.is_file() and research_reference(manifest.read_text(errors='replace'), source_root, build):
            errors.append('research dependency in ' + str(manifest))
    registries = [build / 'qa-build-targets.tsv', *build.glob('qa-build-targets-*.tsv')]
    for registry in registries:
        if registry.is_file():
            targets = {line.split('\t')[0] for line in registry.read_text().splitlines()}
            for target in sorted(targets & FORBIDDEN_TARGETS):
                errors.append('registered research target: ' + target)
    return errors


def check_oracle():
    # Independent negative controls cover a CTest REQUIRED_FILES input, an
    # installed research artifact and an accidentally registered target.
    with tempfile.TemporaryDirectory(prefix='crexx-isolation-contract-') as temporary:
        source = Path(temporary) / 'research' / 'production source'
        build = Path(temporary) / 'research' / 'production build'
        source.mkdir(parents=True)
        build.mkdir()
        (build / 'production-directories.tsv').write_text(str(source) + '\t' + str(build) + '\n')
        (build / 'build.ninja').write_text('input ' + str(source / 'source.c').replace(' ', '$ '))
        assert inspect(build) == []
        fixture = build / 'CTestTestfile.cmake'
        fixture.write_text('set_tests_properties(example PROPERTIES REQUIRED_FILES "' + str(source / 'research/input.rxbin') + '")')
        assert any('CTestTestfile.cmake' in error for error in inspect(build))
        fixture.unlink()
        fixture = build / 'cmake_install.cmake'
        fixture.write_text('file(INSTALL FILES "' + str(build / 'research/level-l/tool.rxbin') + '")')
        assert any('cmake_install.cmake' in error for error in inspect(build))
        fixture.unlink()
        (build / 'qa-build-targets.tsv').write_text('rxfnsl_target\tUTILITY\t\n')
        assert 'registered research target: rxfnsl_target' in inspect(build)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', required=True, type=Path)
    args = parser.parse_args()
    check_oracle()
    errors = inspect(args.build.resolve())
    assert not errors, '\n'.join(errors)
    print('PRODUCTION_RESEARCH_ISOLATION|PASS')


if __name__ == '__main__':
    main()
