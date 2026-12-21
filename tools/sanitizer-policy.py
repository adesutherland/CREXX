#!/usr/bin/env python3
"""Exact sanitizer membership, fixed VM daily cadence and qualified result scope."""
import argparse
import hashlib
import importlib.util
import json
import os
import platform
from pathlib import Path
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

def memory_policy():
    # Registration alone is not evidence of a new memory boundary. Each exact
    # selected name has an owning component and an explicit coverage purpose.
    value = json.loads(Path(__file__).with_name('sanitizer-memory-tests.json').read_text())
    if value.get('schema') != 1:
        raise ValueError('unsupported sanitizer membership policy')
    raw = value['panels']
    if not isinstance(raw, dict) or any(not panel.get('boundary') or not isinstance(panel.get('tests'), list)
                                        for panel in raw.values()):
        raise ValueError('invalid memory sanitizer panels')
    flat = [test for panel in raw.values() for test in panel['tests']]
    if any(not isinstance(test, str) or not test for test in flat) or len(flat) != len(set(flat)):
        raise ValueError('duplicate/invalid memory sanitizer name')
    regressions = value['regressions']
    if not regressions or any(not names or not set(names) <= set(flat) for names in regressions.values()):
        raise ValueError('unmapped memory regression')
    required = value['required']
    if not required or not set(required) <= set(flat):
        raise ValueError('unmapped required memory component')
    return frozenset(flat), regressions, frozenset(required)


MEMORY_TESTS, MEMORY_REGRESSIONS, MEMORY_REQUIRED = memory_policy()


def parse_affected(value):
    value = json.loads(value or '[]')
    if not isinstance(value, list) or any(not isinstance(name, str) for name in value):
        raise ValueError('affected sanitizer selection must be a list of exact names')
    if value:
        raise ValueError('the fixed memory panel cannot be expanded by affected selection')
    return frozenset(value)


def affected_tests():
    return parse_affected(os.environ.get('CREXX_QA_AFFECTED_TESTS', '[]'))


BROAD_PROFILES = {'full', 'weekly', 'native', 'affected'}
COMPONENT_PROFILES = {'daily', 'components'}
PROFILES = sorted(BROAD_PROFILES | COMPONENT_PROFILES | {'rxvm'})


def fixture_tools():
    spec = importlib.util.spec_from_file_location('qa_fixtures', Path(__file__).with_name('sanitizer-fixtures.py'))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def included(profile, build=None, pattern=''):
    if profile in BROAD_PROFILES:
        return pattern
    names = profile_names(build, profile)
    if pattern:
        _, matched = ctest_inventory(['--test-dir', str(build), '-R', pattern])
        names.intersection_update(matched)
    if not names:
        raise ValueError('empty memory sanitizer selection')
    return '^(' + '|'.join(map(re.escape, sorted(names))) + ')$'


def decide(event, activated, weekday, requested='full'):
    if event == 'tag':
        return {'profile': 'full', 'reason': 'version tags retain original broad qualification'}
    if event == 'manual':
        return {'profile': requested, 'reason': 'explicit manual scope'}
    if not activated:
        raise ValueError('scheduled sanitizer cadence is disabled')
    # Scope is a cadence decision. Changed inputs invalidate exact reuse but
    # never expand the approved VM/provider panel into a producer campaign.
    return {'profile': 'daily',
            'reason': 'fixed component memory suite every scheduled day; broad coverage is explicit/release scope'}


def ctest_inventory(args):
    result = subprocess.run(['ctest', '--show-only=json-v1', *args], text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True)
    value = json.loads(result.stdout)
    names = [test['name'] for test in value['tests']]
    if len(names) != len(set(names)):
        raise ValueError('duplicate CTest names cannot qualify a profile')
    return value, set(names)


def preparation_mode(config):
    if config.get('CREXX_QA_FIXTURE_TREE'):
        return 'external-ordinary-fixtures'
    return 'external-bootstrap' if config.get('CREXX_BOOTSTRAP_DIR') else 'original-producers'


def result_identity(build):
    tools = fixture_tools()
    config = tools.json_read(Path(build) / tools.CONFIG)
    value = {
        'source': tools.source_identity(config['CMAKE_HOME_DIRECTORY']),
        'configuration': config,
        'dependencies': tools.dependency_identity(config),
        'preparation': preparation_mode(config),
        'execution': {key: os.environ.get(key, '') for key in (
            'ASAN_OPTIONS', 'LSAN_OPTIONS', 'CREXX_QA_BUILD_LEAKS', 'CREXX_QA_PHASE',
            'ImageVersion', 'ImageOS', 'RUNNER_ARCH', 'RUNNER_OS', 'CREXX_QA_AFFECTED_TESTS')},
        'host': {'system': platform.system(), 'machine': platform.machine(),
                 'release': platform.release(), 'mac_version': platform.mac_ver()[0]},
        'routing': {key: hashlib.sha256(os.environ.get(key, '').encode()).hexdigest()
                    for key in ('PATH', 'CREXX_HOME', 'CREXX_PROVIDER_PATH', 'CREXX_LIBRARY_PATH',
                                'LD_LIBRARY_PATH', 'DYLD_LIBRARY_PATH', 'CC', 'CXX', 'CFLAGS', 'CXXFLAGS', 'LDFLAGS')},
    }
    native_list = Path(build) / 'qa-native-files.txt'
    if native_list.exists():
        # CMake writes both paths with its original spelling (e.g. /var on
        # macOS). Check tree identity, then preserve names like bin/rxvm
        # even when the executable itself is a symlink.
        configured = Path(config['CMAKE_BINARY_DIR'])
        if configured.resolve() != Path(build).resolve():
            raise ValueError('native inventory belongs to another build directory')
        value['native_products'] = {
            str(Path(name).relative_to(configured)): tools.digest(name)
            for name in native_list.read_text().splitlines()
            if name and Path(name).is_file()
        }
    if config.get('CREXX_QA_FIXTURE_TREE'):
        seal = Path(config['CREXX_QA_FIXTURE_TREE']) / tools.MANIFEST
        value['donor_seal'] = tools.digest(seal)
        value['fixture_package'] = tools.json_read(seal).get('fixture_package', '')
    return value


def canonical_input(build, profile, execution=None, native_only=False):
    """Reusable assurance inputs, separate from exact observed binary receipts.

    Generated build timestamp/commit/dirty decorations are presentation metadata.
    Source contents, semantic version/channel, tool binaries, flags, dependencies
    and runtime policy remain part of the key. Tag/manual runs remain unconditional.
    """
    tools = fixture_tools()
    original_build = str(Path(build).absolute())
    build = Path(build).resolve()
    config = tools.json_read(build / tools.CONFIG)
    source = Path(config['CMAKE_HOME_DIRECTORY']).resolve()
    replacements = [(str(build), '<BUILD>'), (original_build, '<BUILD>'),
                    (config.get('CMAKE_BINARY_DIR', str(build)), '<BUILD>'),
                    (str(source), '<SOURCE>'), (config['CMAKE_HOME_DIRECTORY'], '<SOURCE>')]
    for name, label in (('CREXX_QA_FIXTURE_TREE', '<DONOR>'), ('DSLSH_SOURCE_DIR', '<DSLSH>'),
                        ('CREXX_BOOTSTRAP_DIR', '<BOOTSTRAP>'), ('CREXX_QA_PROVIDER_BYTECODE', '<PRODUCT>')):
        if config.get(name):
            replacements.extend([(str(Path(config[name]).resolve()), label), (config[name], label)])
    if os.environ.get('RUNNER_TEMP'):
        replacements.append((os.environ['RUNNER_TEMP'], '<RUNNER_TEMP>'))
    replacements.sort(key=lambda item: len(item[0]), reverse=True)
    def normalize(value):
        for path, label in replacements:
            value = value.replace(path, label)
        return value
    derived = {'CREXX_BUILD_TIMESTAMP', 'CREXX_BUILD_COMMIT', 'CREXX_BUILD_DIRTY',
               'CREXX_VERSION', 'CREXX_VERSION_SEMVER', 'CREXX_VERSION_DISPLAY',
               'CREXX_VERSION_BUILD_METADATA_EXTRA'}
    configuration = {key: normalize(value) for key, value in config.items()
                     if key not in derived and key not in {'CREXX_QA_FIXTURE_TREE', 'DSLSH_SOURCE_DIR'}}
    native_tools = {}
    for name in ('CMAKE_C_COMPILER', 'CMAKE_CXX_COMPILER'):
        path = config.get(name)
        if path:
            native_tools[name] = tools.digest(path)
    if config.get('CMAKE_MAKE_PROGRAM'):
        native_tools['build_executor'] = tools.digest(config['CMAKE_MAKE_PROGRAM'])
    for name, arguments in (('cmake', ['--version']),):
        result = subprocess.run([name, *arguments], stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True)
        native_tools[name] = result.stdout.decode().splitlines()[0]
    native_tools['python'] = platform.python_version()
    execution = dict(execution or {key: os.environ.get(key, '') for key in
                              ('ASAN_OPTIONS', 'LSAN_OPTIONS', 'CREXX_QA_BUILD_LEAKS', 'CREXX_QA_PHASE', 'CREXX_QA_AFFECTED_TESTS')})
    execution['CREXX_QA_AFFECTED_TESTS'] = json.dumps(sorted(parse_affected(execution.get('CREXX_QA_AFFECTED_TESTS', '[]'))))
    value = {'schema': 1, 'profile': 'broad' if profile in BROAD_PROFILES else profile,
             'preparation': preparation_mode(config),
             'source': tools.source_identity(source), 'configuration': configuration,
             'dependencies': tools.dependency_identity(config), 'tools': native_tools,
             'execution': execution,
             'host': {'system': platform.system(), 'machine': platform.machine(),
                      'release': platform.release(), 'mac_version': platform.mac_ver()[0],
                      'image_version': os.environ.get('ImageVersion', ''), 'image_os': os.environ.get('ImageOS', '')},
             'routing': {key: normalize(os.environ.get(key, '')) for key in
                         ('PATH', 'CREXX_HOME', 'CREXX_PROVIDER_PATH', 'CREXX_LIBRARY_PATH',
                          'LD_LIBRARY_PATH', 'DYLD_LIBRARY_PATH', 'CC', 'CXX', 'CFLAGS', 'CXXFLAGS', 'LDFLAGS')}}
    if native_only or profile in BROAD_PROFILES:
        value['execution'].pop('CREXX_QA_AFFECTED_TESTS', None)
    elif os.environ.get('CREXX_QA_PACKAGE_DIGESTS'):
        value['packages'] = json.loads(os.environ['CREXX_QA_PACKAGE_DIGESTS'])
    if native_only:
        for key in ('source', 'profile', 'preparation'):
            value.pop(key)
    return hashlib.sha256(json.dumps(value, sort_keys=True).encode()).hexdigest()


def rxvm_tests(build):
    """The counter and LLVM backends are mutually exclusive. Require both runs."""
    config = fixture_tools().json_read(Path(build) / 'qa-fixture-config.json')
    if config.get('CREXX_VM_PROFILING') == 'ON':
        return {'rxvm_dispatch_coverage'}
    return rxvm_runtime_tests()


def rxvm_runtime_tests():
    panels = json.loads(Path(__file__).with_name('sanitizer-memory-tests.json').read_text())['panels']
    # Integer literal rejection stops at the assembler, before RXVM executes.
    names = set(panels['vm']['tests']) - {'rxasintoverflowpositive', 'rxasintoverflownegative'}
    names.update("""program_defaults rxvm_metadata_address_index rxasnumericcontextrestoretests
        rxassignalpushpopmarkertests signal_delivery_ownership-rxbvml rxassignaloriginrelaytests
        signal_instruction_errors-rxbvml signal_instruction_errors-rxvml signal_instruction_errors-faults
        rxasinlineentryresumecall counted_call_snapshot retired_native_payload return_retirement
        rxasbctpsignalcontinuation rxparse_cursor_native_boundary rxparse_cursor_byte_units
        rxvml_utf_boundaries rxvm_rxlean_graceful_caps rxvm_parse_core_rxlean
        rxvml_span_callbacks rxvml_context_output""".split())
    for vm in ('rxbvm', 'rxtvm'):
        names.update({f'sustained_vm_values_{vm}', f'sustained_vm_providers_{vm}',
                      f'rxvm_copy_cow_and_bytecopy_{vm}', f'rxvm_parse_core_{vm}',
                      f'rxvm_churn_{vm}_w1',
                      f'rxvm_churn_{vm}_w8'})
    return names


def daily_panels():
    runtime = rxvm_runtime_tests()
    # The CTest setup guard must validate each independent build tree.
    setup = {'sanitizer_fixture_integrity'}
    return {'rxvm-counts': setup | {'rxvm_dispatch_coverage'}, 'rxvm-runtime': setup | runtime,
            'components': set(MEMORY_TESTS) - runtime}


def combined_daily(components, counts, runtime):
    """Only a matching, complete pair and the remaining native owners certify a day."""
    return _combined(counts, runtime, components)


def combined_vm(counts, runtime):
    """Fresh two-engine dispatch and LLVM proof, never a reusable daily result."""
    return _combined(counts, runtime, None)


def _combined(counts, runtime, components):
    baseline = (runtime if components is None else components)['identity']
    llvm = baseline['configuration'].get('CREXX_QA_LLVM_VERSION')
    host = runtime['identity']['configuration'].get('CREXX_QA_HOST_SHA256')
    if not llvm or not host or baseline['configuration'].get('CREXX_QA_HOST_SHA256') not in ('', host):
        raise ValueError('daily assurance needs production LLVM and a matching ordinary bootstrap')
    panels = daily_panels()
    results = {'rxvm-counts': counts, 'rxvm-runtime': runtime}
    if components is not None:
        results['components'] = components
    for name, result in results.items():
        expected = panels[name]
        identity = result['identity']
        config = identity['configuration']
        if (not expected or result['complete'] is not True or result['scope'] != name or
                result['executed'] != len(expected) or result['selected'] != sorted(expected)):
            raise ValueError('incomplete daily sanitizer panel: ' + name)
        if any(identity[field] != baseline[field] for field in ('source', 'dependencies', 'host', 'execution', 'routing')):
            raise ValueError('mixed daily sanitizer inputs: ' + name)
        for field in ('CREXX_QA_PROVIDER_SHA256', 'CREXX_BUILD_COMMIT', 'CREXX_BUILD_TIMESTAMP',
                      'CMAKE_C_COMPILER', 'CMAKE_CXX_COMPILER', 'CMAKE_SYSTEM_PROCESSOR', 'CMAKE_BUILD_TYPE'):
            if config.get(field) != baseline['configuration'].get(field):
                raise ValueError('mixed daily sanitizer configuration: ' + field)
        if (config.get('CREXX_VM_PROFILING') != ('ON' if name == 'rxvm-counts' else 'OFF') or
                config.get('CREXX_QA_LLVM_VERSION') != ('' if name == 'rxvm-counts' else llvm) or
                (name != 'components' and config.get('CREXX_QA_HOST_SHA256') != host) or
                identity['preparation'] != ('external-bootstrap' if name == 'rxvm-counts' else 'external-ordinary-fixtures')):
            raise ValueError('unexpected daily sanitizer configuration: ' + name)
    sizes = {name: len(panels[name]) for name in results}
    receipt = {'complete': True, 'scope': 'vm-only' if components is None else 'daily',
               'panels': sizes, 'executed': sum(sizes.values()),
               'fixture_package': runtime['identity'].get('fixture_package', ''),
               'host_manifest': host, 'provider_images': baseline['configuration'].get('CREXX_QA_PROVIDER_SHA256', ''),
               'native_audit': {}}
    for name in ('rxvm-counts', 'rxvm-runtime'):
        audit = results[name].get('vm_native_audit', {})
        if (audit.get('objects', 0) <= 0 or audit.get('products', 0) <= 0 or audit.get('producers') != []
                or audit.get('llvm') != results[name]['identity']['configuration']['CREXX_QA_LLVM_VERSION']):
            raise ValueError('missing or inconsistent VM-only native audit: ' + name)
        receipt['native_audit'][name] = audit
    if components is not None:
        receipt.update(reusable_input_key=components['reusable_input_key'],
                       native_configuration_key=components['native_configuration_key'])
    return receipt


def profile_names(build, profile, definitions=None):
    if definitions is None:
        definitions, _ = ctest_inventory(['--test-dir', str(build), '-LE', '^performance-measurement$'])
    tests = {test['name']: test for test in definitions['tests']}
    kept = set(tests)
    if profile == 'daily':
        kept.intersection_update(MEMORY_TESTS)
    if profile == 'components':
        # Hosted jobs already ran the full RXVM pair. Require every remaining
        # native owner, including regressions and providers, on both hosts.
        kept = set(MEMORY_TESTS - rxvm_runtime_tests())
        if kept - tests.keys():
            raise ValueError('missing native component checks: ' + ', '.join(sorted(kept - tests.keys())))
    if profile == 'rxvm':
        kept = rxvm_tests(build)
        if kept - tests.keys():
            raise ValueError('missing RXVM feature checks: ' + ', '.join(sorted(kept - tests.keys())))
    # Setup/cleanup belong to the selected memory contracts even when their
    # names are not listed as independent memory tests.
    properties = {name: {item['name']: item['value'] for item in test['properties']}
                  for name, test in tests.items()}
    while True:
        required = {fixture for name in kept
                    for fixture in properties[name].get('FIXTURES_REQUIRED', [])}
        owners = {name for name, props in properties.items()
                  if required.intersection(props.get('FIXTURES_SETUP', []) + props.get('FIXTURES_CLEANUP', []))}
        if owners <= kept:
            return kept
        kept.update(owners)


def preparation_plan(build, profile):
    """Selected fixture/native target graph; an unknown wrapper fails closed."""
    if profile not in COMPONENT_PROFILES | {'rxvm'}:
        raise ValueError("selective preparation is reserved for runtime scopes")
    build = Path(build).resolve()
    definitions, _ = ctest_inventory(['--test-dir', str(build), '-LE', '^performance-measurement$'])
    selected = profile_names(build, profile, definitions)
    targets = {}
    for line in (build / 'qa-build-targets.tsv').read_text().splitlines():
        name, kind, path = line.split('\t')
        if name in targets:
            raise ValueError('duplicate configured build target: ' + name)
        targets[name] = kind
    required = set()
    missing = []
    for test in definitions['tests']:
        name = test['name']
        if name not in selected:
            continue
        properties = {item['name']: item['value'] for item in test['properties']}
        declared = properties.get('CREXX_DAILY_PREP_TARGETS', properties.get('CREXX_PREP_TARGETS', []))
        if profile == 'rxvm':
            declared = properties.get('CREXX_RXVM_PREP_TARGETS', properties.get('CREXX_PREP_TARGETS', []))
        if isinstance(declared, str):
            declared = declared.split(';') if declared else []
        # CTest can omit command[] until an executable exists. Ownership must
        # be declarative in both cold and warm trees; paths are not a fallback.
        if not declared and properties.get('CREXX_PREP_NONE') not in (True, 1, 'TRUE', 'ON', '1'):
            missing.append(name)
        required.update(declared)
    if missing:
        raise ValueError('selected tests have no declared prerequisite owner: ' + ', '.join(sorted(missing)))
    # All runtime autoload/native provider packages remain daily. Their native
    # objects and implicit provider paths are not inferable from command[0].
    if profile in COMPONENT_PROFILES:
        required.update(name for name, kind in targets.items()
                        if kind in ('MODULE_LIBRARY', 'SHARED_LIBRARY'))
        required.update(('rxc', 'rxas', 'rxlink', 'rxvm', 'rxbvm', 'rxtvm', 'crexx',
                         'library', 'classlib', 'rxfnsc', 'rxfnsg'))
    else:
        required.update(('rxvm', 'rxbvm', 'rxtvm'))
        if {'rxas', 'rxc', 'rxlink', 'crexx'} & required:
            raise ValueError('RXVM tests need the installed bootstrap host tools')
    unknown = required - targets.keys()
    if unknown or required.intersection(('all', 'ALL', 'qa-prep', 'qa-prep-all')):
        raise ValueError('invalid selected prerequisite targets: ' + ', '.join(sorted(unknown)))
    return {'profile': profile, 'selected': sorted(selected), 'targets': sorted(required),
            'configuration': fixture_tools().identity(build)}


def inventory(build, profile, args, output, preparation=None):
    tools = fixture_tools()
    universe_definitions, universe = ctest_inventory(['--test-dir', str(build), '-LE', '^performance-measurement$'])
    definitions, selected = ctest_inventory(args)
    if not selected:
        raise ValueError('empty sanitizer selection')
    if profile == 'daily':
        required = MEMORY_REQUIRED | {name for names in MEMORY_REGRESSIONS.values() for name in names}
        missing = required - universe
        if missing:
            raise ValueError('required memory contracts are missing from discovery: ' + ', '.join(sorted(missing)))
    prepared = None
    if preparation is not None:
        prepared = tools.json_read(preparation)
        if profile not in COMPONENT_PROFILES | {'rxvm'} or prepared != preparation_plan(build, profile):
            raise ValueError('selected prerequisite build does not match current inputs')
    # Platform-absent optional boundaries are legitimate, but known memory
    # regressions must exist. Counts come from this platform's actual discovery.
    tools.json_write(output, {'profile': profile, 'universe': sorted(universe),
                             'selected': sorted(selected), 'profile_selected': sorted(profile_names(build, profile, universe_definitions)), 'affected_tests': sorted(affected_tests()) if profile in COMPONENT_PROFILES else [], 'identity': result_identity(build),
                             'selected_definitions': definitions['tests'], 'daily_preparation': prepared,
                             'reusable_input_key': canonical_input(build, profile),
                             'native_configuration_key': canonical_input(build, 'full', native_only=True)})
    print(f'{profile}: selected {len(selected)} of {len(universe)} non-measurement CTests')


def complete(build, selection, junit, output):
    tools = fixture_tools()
    before = tools.json_read(selection)
    tools.validate(build, artifacts=True)
    after_identity = result_identity(build)
    before_products = before['identity'].get('native_products', {})
    after_products = after_identity.get('native_products', {})
    before_inputs = {key: value for key, value in before['identity'].items() if key != 'native_products'}
    after_inputs = {key: value for key, value in after_identity.items() if key != 'native_products'}
    if before_inputs != after_inputs or any(after_products.get(name) != value for name, value in before_products.items()):
        raise ValueError('source/configuration/dependency/preparation/native inputs changed during qualification; '
                         + tools.identity_mismatch_details(build, before['identity'], after_identity, include_docs=True))
    # CTest may legitimately build additional native targets. Full scope audits
    # them after tests; record their observed identities with the final result.

    root = ET.parse(junit).getroot()
    cases = root.findall('.//testcase')
    names = [case.attrib['name'] for case in cases]
    if len(names) != len(set(names)) or set(names) != set(before['selected']):
        raise ValueError('incomplete CTest execution does not match the selected names')
    if any(case.find('failure') is not None or case.find('error') is not None or
           case.find('skipped') is not None for case in cases):
        raise ValueError('failed or unexecuted tests cannot qualify sanitizer assurance')
    # CTest PASS_REGULAR_EXPRESSION can admit a nonzero child exit after its
    # semantic success text. A late process-exit LSan report must still block
    # assurance, including reports in otherwise passing test output.
    diagnostic = re.compile(r'(?:^|\n)\s*(?:==[0-9]+==)?(?:ERROR: (?:AddressSanitizer|LeakSanitizer):|SUMMARY: (?:AddressSanitizer|LeakSanitizer):|AddressSanitizer:DEADLYSIGNAL|AddressSanitizer: CHECK failed|LeakSanitizer has encountered a fatal error)', re.MULTILINE)
    for case in cases:
        if diagnostic.search('\n'.join(case.itertext())):
            raise ValueError('sanitizer diagnostic in CTest output: ' + case.attrib['name'])
    full = set(before['selected']) == set(before['universe'])
    restored = set(before.get('affected_tests', []))
    declared = parse_affected(before['identity']['execution'].get('CREXX_QA_AFFECTED_TESTS', '[]'))
    component = before['profile'] in COMPONENT_PROFILES
    if component and (restored or restored != declared):
        raise ValueError('affected daily names are not bound to the execution policy')
    expected_daily = profile_names(build, before['profile']) if component else set()
    if component and set(before.get('profile_selected', [])) != expected_daily:
        raise ValueError('canonical daily fixture scope changed during qualification')
    daily = set(before['selected']) == expected_daily
    own = before['identity']['preparation'] == 'original-producers'
    config = before['identity']['configuration']
    mode = config.get('CMAKE_BUILD_TYPE', '').upper()
    asan = '-fsanitize=address' in ' '.join(config.get(key, '') for key in (
        'CMAKE_C_FLAGS', 'CMAKE_CXX_FLAGS', 'CMAKE_C_FLAGS_' + mode, 'CMAKE_CXX_FLAGS_' + mode))
    execution = before['identity']['execution']
    options = execution['ASAN_OPTIONS'] + ':' + execution['LSAN_OPTIONS']
    supported = (asan and execution['CREXX_QA_PHASE'] == 'full' and
                 not any(value in options for value in ('halt_on_error=0', 'halt_on_error=false', 'exitcode=0', 'suppressions=', 'leak_check_at_exit=0', 'leak_check_at_exit=false')) and
                 (config.get('CMAKE_SYSTEM_NAME') == 'Darwin' or
                  (config.get('CMAKE_SYSTEM_NAME') == 'Linux' and 'detect_leaks=1' in execution['ASAN_OPTIONS'] and
                   not any(value in execution['LSAN_OPTIONS'] for value in ('detect_leaks=0', 'detect_leaks=false')) and
                   execution['CREXX_QA_BUILD_LEAKS'] == 'on')))
    if daily and supported and component:
        if before.get('daily_preparation') != preparation_plan(build, before['profile']):
            raise ValueError('daily assurance requires the exact completed selected prerequisite build')
    scope = ('broad' if full and own and supported and before['profile'] in BROAD_PROFILES else
             before['profile'] if daily and supported and component else 'focused')
    if before['profile'] == 'rxvm' and execution['CREXX_QA_PHASE'] == 'full':
        if (not supported or set(names) != profile_names(build, 'rxvm') or
                before.get('daily_preparation') != preparation_plan(build, 'rxvm')):
            raise ValueError('incomplete or unsupported RXVM feature execution')
        scope = 'rxvm-counts' if config.get('CREXX_VM_PROFILING') == 'ON' else 'rxvm-runtime'
        before['vm_native_audit'] = tools.json_read(Path(build) / '.qa-vm-native-audit.json')
        if scope == 'rxvm-counts':
            for case in cases:
                if case.attrib['name'] == 'rxvm_dispatch_coverage':
                    print(case.findtext('system-out', '').strip())
    key = hashlib.sha256(json.dumps({'profile': before['profile'], 'identity': after_identity,
                                    'definitions': before.get('selected_definitions', [])}, sort_keys=True).encode()).hexdigest()
    tools.json_write(output, {**before, 'identity': after_identity, 'scope': scope, 'complete': True,
                             'executed': len(names), 'qualified_input_identity': key})
    print(f'Qualified {scope} scope: {len(names)} executed; preparation={before["identity"]["preparation"]}')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('command', choices=('include', 'decide', 'inventory', 'complete', 'key', 'native-key', 'prep'))
    p.add_argument('--profile', choices=PROFILES, default='full')
    p.add_argument('--build-dir', type=Path)
    p.add_argument('--output', type=Path)
    p.add_argument('--selection', type=Path)
    p.add_argument('--verify-plan', type=Path)
    p.add_argument('--preparation-plan', type=Path)
    p.add_argument('--junit', type=Path)
    p.add_argument('--leaks', choices=('on', 'off'), default='on')
    p.add_argument('--build-leaks', choices=('on', 'off'), default='on')
    p.add_argument('--event', choices=('schedule', 'manual', 'tag'), default='manual')
    p.add_argument('--activated', choices=('on', 'off'), default='off')
    p.add_argument('--weekday', type=int, choices=range(1, 8), default=1)
    p.add_argument('--regex', default='')
    a, extra = p.parse_known_args()
    if extra and extra[0] == '--':
        extra.pop(0)
    if a.command in ('key', 'native-key'):
        options = ':'.join(part for part in os.environ.get('ASAN_OPTIONS', '').split(':')
                           if part and not part.startswith('detect_leaks='))
        execution = {'ASAN_OPTIONS': 'detect_leaks=' + ('1' if a.leaks == 'on' else '0') + (':' + options if options else ''),
                     'LSAN_OPTIONS': os.environ.get('LSAN_OPTIONS', ''),
                     'CREXX_QA_BUILD_LEAKS': a.build_leaks, 'CREXX_QA_PHASE': 'full',
                     'CREXX_QA_AFFECTED_TESTS': json.dumps(sorted(affected_tests()))}
        print(canonical_input(a.build_dir, a.profile, execution, native_only=a.command == 'native-key'))
    elif a.command == 'include':
        print(included(a.profile, a.build_dir, a.regex))
    elif a.command == 'decide':
        print(json.dumps(decide(a.event, a.activated == 'on', a.weekday, a.profile)))
    elif a.command == 'prep':
        value = preparation_plan(a.build_dir, a.profile)
        if a.verify_plan and value != fixture_tools().json_read(a.verify_plan):
            raise ValueError('selected preparation inputs changed during build')
        fixture_tools().json_write(a.output, value)
        print('Selected prerequisites: ' + str(len(value['targets'])) + ' targets for ' + str(len(value['selected'])) + ' tests')
    elif a.command == 'inventory':
        inventory(a.build_dir, a.profile, extra, a.output, a.preparation_plan)
    else:
        complete(a.build_dir, a.selection, a.junit, a.output)


if __name__ == '__main__':
    try:
        main()
    except (ValueError, OSError, subprocess.CalledProcessError, ET.ParseError) as error:
        print(f'sanitizer-policy: {error}', file=sys.stderr)
        raise SystemExit(1)
