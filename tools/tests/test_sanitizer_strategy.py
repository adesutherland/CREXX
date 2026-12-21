"""Behavioral policy, CMake argument, owner-copy and shared-cache contracts."""
import argparse
from collections import Counter
import importlib.util
import json
import os
from pathlib import Path, PurePosixPath, PureWindowsPath
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from unittest.mock import patch

ROOT = Path(os.environ.get('CREXX_TEST_ROOT', Path(__file__).resolve().parents[2]))
def module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    value = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(value)
    return value
F = module('fixtures', ROOT / 'tools/sanitizer-fixtures.py')
P = module('policy', ROOT / 'tools/sanitizer-policy.py')
C = module('contracts', ROOT / 'compiler/tests/contract_fixture.py')


def command(*argv, success=True):
    result = subprocess.run(list(map(str, argv)), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if (result.returncode == 0) != success:
        raise AssertionError(result.stdout[-12000:])
    return result


class Strategy(unittest.TestCase):
    def test_native_inventory_keeps_configured_path_spelling(self):
        with tempfile.TemporaryDirectory() as tmp:
            build = Path(tmp).resolve()
            (build / 'bin').mkdir()
            configured = build / 'bin' / '..'
            binary = configured / 'bin' / 'rxvm'
            binary.write_bytes(b'vm')
            (build / 'qa-native-files.txt').write_text(str(binary) + '\n')
            config = dict(CMAKE_BINARY_DIR=str(configured), CMAKE_HOME_DIRECTORY=str(ROOT))
            (build / F.CONFIG).write_text(json.dumps(config))
            with patch.object(P, 'fixture_tools', return_value=F), \
                    patch.object(F, 'source_identity', return_value={}), \
                    patch.object(F, 'dependency_identity', return_value={}):
                self.assertEqual(P.result_identity(build)['native_products'],
                                 {str(Path('bin/rxvm')): F.digest(binary)})
                config['CMAKE_BINARY_DIR'] = str(build / 'bin')
                (build / F.CONFIG).write_text(json.dumps(config))
                with self.assertRaisesRegex(ValueError, 'another build'):
                    P.result_identity(build)

    def setUp(self):
        # Default-policy assertions are independent of the enclosing affected
        # workflow; individual cases explicitly exercise nonempty restoration.
        environment = patch.dict(os.environ, {'CREXX_QA_AFFECTED_TESTS':'[]'})
        environment.start()
        self.addCleanup(environment.stop)
        self.temporary = tempfile.TemporaryDirectory(prefix='crexx-strategy-')
        # Keep the native temporary spelling: Windows may supply DOS short
        # names, which fixture containment must handle without a test workaround.
        self.root = Path(self.temporary.name)
        self.addCleanup(self.temporary.cleanup)

    def test_qa_uses_outcomes_instead_of_elapsed_time(self):
        source = self.root / 'deadline-contract'
        source.mkdir()
        (source / 'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(QaDeadlineContract NONE)
enable_testing()
include("@ROOT@/cmake/CrexxQaTiers.cmake")
add_test(NAME slow_success COMMAND "${CMAKE_COMMAND}" -E sleep 2)
add_test(NAME real_failure COMMAND "${CMAKE_COMMAND}" -E false)
set_tests_properties(slow_success real_failure PROPERTIES
    TIMEOUT 1 LABELS smoke CREXX_PREP_NONE TRUE)
crexx_finalize_directory_qa_tiers()
'''.replace('@ROOT@', ROOT.as_posix()))
        build = source / 'build'
        command('cmake', '-S', source, '-B', build, '-G', 'Ninja')
        # Neither a component's old limit nor a dashboard default may
        # turn a successful command into a failed test.
        ctest = ('ctest', '--test-dir', build, '--no-tests=error', '--timeout', '1')
        command(*ctest, '-R', '^slow_success$')
        failed = command(*ctest, '-R', '^real_failure$', success=False)
        self.assertIn('real_failure', failed.stdout)
        self.assertNotIn('***Timeout', failed.stdout)

    def test_configured_qa_has_no_test_deadlines(self):
        if not Path('CTestTestfile.cmake').is_file():
            self.skipTest('Full inventory requires a configured CTest tree')
        tests = json.loads(command('ctest', '--show-only=json-v1').stdout)['tests']
        self.assertTrue(tests)
        for test in tests:
            props = {p['name']: p['value'] for p in test['properties']}
            self.assertFalse(props.get('TIMEOUT'), test['name'])
            self.assertNotIn('TIMEOUT_AFTER_MATCH', props, test['name'])

    def test_rxvm_dispatch_and_required_runtime_cases(self):
        dispatch = module('dispatch', ROOT / 'interpreter/tests/test_rxvm_dispatch_coverage.py')
        ops = dispatch.catalogue_ops((ROOT / 'binutils/include/rxops.h').read_text())
        missing = next(i for i, name in ops.items() if name.startswith('CHANRELEASE'))
        for engine in ('rxbvm', 'rxtvm'):
            dispatch.check_coverage(engine, ops, set(ops))
            with self.assertRaisesRegex(ValueError, engine + ' dispatch: CHANRELEASE'):
                dispatch.check_coverage(engine, ops, set(ops) - {missing})
        for rows in ('X(A, 0, x)\nX(B, 0, y)', 'X(A, 1, x)', 'X(A, ?, x)'):
            with self.assertRaises(ValueError):
                dispatch.catalogue_ops(rows)
        with patch.object(P, 'rxvm_tests', return_value={'kept', 'omitted'}):
            with self.assertRaisesRegex(ValueError, 'missing RXVM feature checks: omitted'):
                P.profile_names(self.root, 'rxvm', {'tests': [{'name': 'kept', 'properties': []}]})

    @unittest.skipIf(os.name == 'nt', 'The RXVM pair runs on Linux and Apple')
    def test_rxvm_run_directory_is_outside_the_ordinary_build(self):
        # Stop at donor validation, before any compiler invocation.
        donor = self.root / 'ordinary'
        donor.mkdir()
        alias = self.root / 'alias'
        alias.symlink_to(donor, target_is_directory=True)
        runner = ROOT / 'tools/asan-run.sh'
        args = (runner, '--phase', 'rxvm', '--build-dir', alias, '--no-live-tail')
        for extra, expected in [((), self.root / 'ordinary-asan-logs'),
                                (('--log-root', self.root / 'custom'), self.root / 'custom')]:
            result = command(*args, *extra, success=False)
            run = (expected / 'latest').resolve()
            self.assertTrue(run.is_dir(), result.stdout)
            self.assertNotIn(donor.resolve(), run.parents)
            self.assertEqual((run / 'current.name').read_text().strip(), 'ordinary-check')
        result = command(*args, '--log-root', alias / 'nested', success=False)
        self.assertIn('outside the ordinary build', result.stdout)

    def test_rxvm_donor_prepares_initializer_lineage(self):
        # Inspect the actual CTest build graph, independent of leftover bytecode.
        if os.name == 'nt' or not Path('build.ninja').is_file() or not Path(F.CONFIG).is_file():
            self.skipTest('requires a configured Ninja build')
        ninja = F.json_read(F.CONFIG)['CMAKE_MAKE_PROGRAM']
        if 'qa-rxvm-inputs:' not in command(ninja, '-t', 'targets').stdout:
            self.skipTest('requires the two-engine RXVM donor target')
        graph = command(ninja, '-t', 'graph', 'qa-rxvm-inputs').stdout
        self.assertTrue('interpreter/test_initializer_lineage.rxbin' in graph,
                        'qa-rxvm-inputs must assemble the initializer lineage fixture')

    def test_component_memory_cadence_and_regressions(self):
        self.assertIn('sustained_vm_values_rxtvm', P.MEMORY_TESTS)
        for name in ('future_functional_contract', 'classic_expression_contract_opt',
                     'sustained_vm_levell_rxbvm', 'levell_services_opt_rxtvm'):
            self.assertNotIn(name, P.MEMORY_TESTS)
        for names in P.MEMORY_REGRESSIONS.values():
            self.assertTrue(set(names) <= P.MEMORY_TESTS)
        known=set(re.findall(r'^#{2,3} (SAN-[0-9]+)\b',
                            (ROOT/'docs/SANITIZER-WORKLIST.md').read_text(encoding='utf-8'),re.MULTILINE))-{'SAN-009'}
        self.assertEqual(known - P.MEMORY_REGRESSIONS.keys(), set(),
                         'sanitizer findings without a mapped regression')
        invalid={'schema':1,'panels':{'one':{'boundary':'owned','tests':['duplicate','duplicate']}},'regressions':{}}
        with patch.object(Path, 'read_text', return_value=json.dumps(invalid)):
            with self.assertRaisesRegex(ValueError, 'duplicate'):
                P.memory_policy()
        for profile in P.BROAD_PROFILES:
            self.assertEqual(P.included(profile), '')
        for day in range(1, 8):
            self.assertEqual(P.decide('schedule', True, day)['profile'], 'daily')
            # An explicit manual choice remains independent of the weekday.
            for profile in ('full', 'daily'):
                self.assertEqual(P.decide('manual', False, day, profile)['profile'], profile)
            self.assertEqual(P.decide('tag', False, day, 'daily')['profile'], 'full')
        with self.assertRaisesRegex(ValueError, 'disabled'):
            P.decide('schedule', False, 2)

    def test_instrumented_components_keep_their_native_producers(self):
        source = self.root / 'producer-project'
        source.mkdir()
        (source / 'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(ProducerSelection NONE)
include("@ROOT@/cmake/CrexxToolDependencies.cmake")
foreach(tool IN ITEMS rxc rxas rxas-boot rxtvm rxforge)
  add_executable(${tool} IMPORTED)
  add_executable(crexx-host-${tool} IMPORTED)
endforeach()
function(expect_tool input expected)
  crexx_resolve_producer(selected "${input}")
  if(NOT selected STREQUAL expected)
    message(FATAL_ERROR "${input} resolved to ${selected}, expected ${expected}")
  endif()
endfunction()
expect_tool(rxc crexx-host-rxc)
expect_tool(rxforge crexx-host-rxforge)
set(CREXX_QA_AUDIT_NATIVE_SOURCES TRUE)
expect_tool(rxc rxc)
expect_tool(rxforge rxforge)
expect_tool(rxtvm rxtvm)
expect_tool(llrxas rxas)
set(CREXX_BOOTSTRAP_PRODUCERS ON)
expect_tool(rxas rxas-boot)
set(CREXX_BOOTSTRAP_PRODUCERS OFF)
set(CREXX_QA_RXVM_ONLY ON)
expect_tool(rxas crexx-host-rxas)
expect_tool(rxc crexx-host-rxc)
'''.replace('@ROOT@', ROOT.as_posix()))
        subprocess.run(['cmake', '-S', source, '-B', self.root / 'producer-build'],
                       check=True, stdout=subprocess.PIPE)

    def test_hosted_daily_requires_disjoint_complete_matching_panels(self):
        panels = P.daily_panels()
        combined = set.union(*panels.values())
        executed = sum(map(len, panels.values()))
        self.assertEqual(len(combined) + 2, executed)
        self.assertEqual(set.intersection(*panels.values()), {'sanitizer_fixture_integrity'})
        self.assertTrue(P.MEMORY_TESTS <= combined)
        for regression in P.MEMORY_REGRESSIONS.values():
            self.assertTrue(set(regression) <= combined)
        for name in ('rxvm_dispatch_coverage', 'rxvm_churn_rxtvm_w8', 'rxvm_churn_rxbvm_w1',
                     'rxvm_copy_cow_and_bytecopy_rxbvm', 'rxvm_copy_cow_and_bytecopy_rxtvm',
                     'rxvm_parse_core_rxlean', 'memory_compiler_lifecycle', 'rxpa_session_factory_failure_rollback'):
            self.assertIn(name, combined)
        for name in ('project_dependencies', 'levelc_tree_boundary', 'import_resolution_report', 'source_provenance'):
            self.assertNotIn(name, combined)
        tests = [{'name': name, 'properties': []} for name in combined]
        self.assertEqual(P.profile_names(self.root, 'components', {'tests': tests}), panels['components'])
        missing = 'memory_compiler_lifecycle'
        with self.assertRaisesRegex(ValueError, 'missing native component checks: ' + missing):
            P.profile_names(self.root, 'components', {'tests': [test for test in tests if test['name'] != missing]})

        def report(panel):
            counts = panel == 'rxvm-counts'
            config = {'CREXX_VM_PROFILING': 'ON' if counts else 'OFF',
                      'CREXX_QA_HOST_SHA256': 'producer', 'CREXX_QA_LLVM_VERSION': '' if counts else '18'}
            identity = {'source': 'frozen', 'dependencies': {}, 'host': {}, 'execution': {}, 'routing': {},
                        'preparation': 'external-bootstrap' if counts else 'external-ordinary-fixtures',
                        'configuration': config}
            return {'complete': True, 'scope': panel, 'selected': sorted(panels[panel]), 'identity': identity,
                    'vm_native_audit': {'objects': 10, 'products': 3, 'producers': [],
                                        'llvm': config['CREXX_QA_LLVM_VERSION']},
                    'executed': len(panels[panel]), 'reusable_input_key': 'input', 'native_configuration_key': 'native'}

        for host in ('', 'producer'):
            components, counts, runtime = map(report, ('components', 'rxvm-counts', 'rxvm-runtime'))
            components['identity']['configuration']['CREXX_QA_HOST_SHA256'] = host
            result = P.combined_daily(components, counts, runtime)
            self.assertEqual((result['scope'], result['executed']), ('daily', executed))
            vm = P.combined_vm(counts, runtime)
            self.assertEqual((vm['scope'], vm['executed']), ('vm-only', executed - len(panels['components'])))
            self.assertNotIn('reusable_input_key', vm)
            for bad in ({}, {'producers':['rxc']}, {'objects':0}, {'llvm':''}):
                invalid = {**runtime, 'vm_native_audit': {**runtime['vm_native_audit'], **bad} if bad else {}}
                with self.assertRaisesRegex(ValueError, 'native audit'):
                    P.combined_vm(counts, invalid)
            for invalid in ({'complete': False}, {'scope': 'focused'}, {'selected': []}, {'executed': 0},
                            {'identity': {**runtime['identity'], 'source': 'changed'}}):
                with self.assertRaises(ValueError):
                    P.combined_daily(components, counts, {**runtime, **invalid})
            for key, value in (('CREXX_QA_HOST_SHA256', 'mixed'), ('CREXX_QA_LLVM_VERSION', ''),
                               ('CREXX_VM_PROFILING', 'ON'), ('CREXX_QA_PROVIDER_SHA256', 'changed')):
                invalid = report('rxvm-runtime')
                invalid['identity']['configuration'][key] = value
                with self.assertRaises(ValueError):
                    P.combined_daily(components, counts, invalid)

        if Path('/bin/bash').is_file():
            workspace = self.root/'workspace'
            (workspace/'tools').mkdir(parents=True)
            for script in ('sanitizer-policy.py', 'sanitizer-memory-tests.json'):
                shutil.copyfile(ROOT/'tools'/script, workspace/'tools'/script)
            F.json_write(self.root/'debugasan/asan-logs/latest/result.json', components)
            F.json_write(self.root/'ordinary-asan-logs/latest/counts-logs/result.json', counts)
            F.json_write(self.root/'ordinary-asan-logs/latest/runtime-logs/result.json', runtime)
            def proof(reused, scope='daily'):
                env = {**os.environ, 'QA_PROFILE':scope, 'QA_PLATFORM':'linux', 'RUNNER_TEMP':str(self.root),
                       'QA_TARGET':'a'*40, 'QA_INPUT_KEY':'input', 'QA_REUSED':reused, 'QA_QUALIFICATION':scope,
                       'CREXX_QA_PACKAGE_DIGESTS':json.dumps({name:'sha256:'+'b'*64 for name in
                           ('bootstrap','toolchain-g0','libraries','fixtures')}),
                       'GITHUB_STEP_SUMMARY':str(self.root/'summary')}
                return subprocess.run(['/bin/bash', '-c', self.workflow_block('Verify complete assurance or exact qualified reuse')],
                                      env=env, cwd=workspace, text=True, capture_output=True)
            receipt = workspace/'.ci-assurance/linux-daily.json'
            for reused in ('false', 'true'):
                completed = proof(reused)
                self.assertEqual(completed.returncode, 0, completed.stderr)
                self.assertEqual(F.json_read(receipt)['executed'], executed)
            old = F.json_read(receipt)
            del old['panels']['rxvm-counts']
            F.json_write(receipt, old)
            self.assertNotEqual(proof('true').returncode, 0)
            self.assertNotEqual(proof('false','vm-only').returncode, 0)
            for report_data, subdir in ((counts,'counts'),(runtime,'runtime')):
                report_data['identity']['configuration']['CREXX_QA_PROVIDER_SHA256']='provider'
                report_data['identity']['fixture_package']='fixtures' if subdir=='runtime' else ''
                F.json_write(self.root/f'ordinary-asan-logs/latest/{subdir}-logs/result.json', report_data)
            proof_vm = proof('false','vm-only')
            self.assertEqual(proof_vm.returncode, 0, proof_vm.stderr)
            vm_proof = F.json_read(workspace/'.ci-assurance/linux-vm-only.json')
            self.assertEqual(vm_proof['executed'], vm['executed'])
            self.assertNotIn('reusable_input_key', vm_proof)
            self.assertNotEqual(proof('true','vm-only').returncode, 0)
            (self.root/'ordinary-asan-logs/latest/ordinary-inputs.log').touch()
            self.assertNotEqual(proof('false','vm-only').returncode, 0)

    def test_vm_native_audit_forbids_transitive_producer_builds(self):
        F.check_vm_producers(self.root, [self.root/'CMakeFiles/rxbvm.dir/rxvm.c.o'])
        for name in ('rxc', 'rxas', 'rxas-boot', 'rxlink', 'rxclib'):
            with self.assertRaisesRegex(ValueError, 'producer object'):
                F.check_vm_producers(self.root, [self.root/f'CMakeFiles/{name}.dir/frontend.c.o'])
        (self.root/'bin').mkdir()
        (self.root/'bin/rxas').touch()
        with self.assertRaisesRegex(ValueError, 'producer executable'):
            F.check_vm_producers(self.root, [])

    def test_vm_fixture_collection_and_partial_fallback(self):
        package = module('vm_images', ROOT/'scripts/qa-fixtures.py')
        release, donor, prefix, output = [self.root/name for name in ('release','donor','package','private')]
        config = {'CMAKE_BUILD_TYPE':'Release'}
        F.json_write(release/F.CONFIG,config)
        for name in set(package.FILES) | set(package.LIBRARIES):
            (release/name).parent.mkdir(exist_ok=True,parents=True)
            (release/name).write_text(name)
        (release/'bin/rxvm').write_text('ordinary native product')
        with patch.object(package.subprocess,'check_output',return_value='a'*64), \
             patch.object(F,'check_vm_donor',return_value={'CREXX_QA_PROVIDER_BYTECODE':str(release)}), \
             patch.object(F,'bootstrap_prefix',return_value=release), patch.object(F,'seal') as seal:
            package.collect(release,prefix)
            self.assertEqual(len(F.json_read(prefix/'fixtures.json')['files']),12)
            self.assertFalse((prefix/'bin/rxvm').exists())
            changed = prefix/'interpreter/test_initializer_lineage.rxbin'
            data = changed.read_bytes()
            changed.unlink()
            F.stage_vm(donor,prefix,output)
            self.assertFalse(output.exists())
            changed.write_bytes(b'untrusted change')
            F.stage_vm(donor,prefix,output)
            self.assertFalse(output.exists())
            changed.write_bytes(data)
            provider = release/'bin/classlib.rxbin'
            original = provider.read_bytes()
            provider.write_bytes(b'different library')
            F.stage_vm(donor,prefix,output)
            seal.assert_not_called()
            provider.write_bytes(original)
            F.stage_vm(donor,prefix,output)
            seal.assert_called_once()
            self.assertEqual(set(F.fixture_files(output)),set(package.FILES))
            self.assertFalse(donor.exists())
            self.assertFalse((output/'bin/rxvm').exists())
            for change in ({'CMAKE_BUILD_TYPE':'Debug'}, {'CMAKE_C_FLAGS':'-fsanitize=address'},
                           {'CREXX_QA_FIXTURE_TREE':str(output)}):
                F.json_write(release/F.CONFIG,{**config,**change})
                with self.assertRaisesRegex(ValueError, 'ordinary Release'):
                    package.collect(release,self.root/'rejected')

    def test_imported_host_rechecked_before_reuse(self):
        host = self.root/'host'
        (host/'bin').mkdir(parents=True)
        tool = host/'bin/rxas'
        tool.write_bytes(b'original')
        manifest = host/'bootstrap.manifest'
        manifest.write_text('FORMAT=1\nSHA256=' + F.digest(tool) + '  bin/rxas\n')
        config = {'CREXX_BOOTSTRAP_DIR': str(host), 'CREXX_QA_HOST_SHA256': F.digest(manifest)}
        self.assertEqual(P.preparation_mode(config), 'external-bootstrap')
        self.assertEqual(F.bootstrap_prefix(config), host)
        self.assertIsNone(F.bootstrap_prefix({}))
        tool.write_bytes(b'replaced')
        with self.assertRaisesRegex(ValueError, 'products changed'):
            F.bootstrap_prefix(config)
        manifest.write_text('FORMAT=1\nSHA256=' + F.digest(tool) + '  bin/rxas\n')
        with self.assertRaisesRegex(ValueError, 'manifest changed'):
            F.bootstrap_prefix(config)

    def test_vm_pair_pins_the_fetched_parser_source_and_generators(self):
        parser = str(self.root/'ordinary/_deps/dsl_syntax_highlighter-src')
        config = {'CMAKE_HOME_DIRECTORY': str(ROOT), 'DSLSH_SOURCE_DIR': parser,
                  'LLVM_DIR': str(self.root/'llvm'), 'ENABLE_PARSER_MODE': 'ON'}
        imported = str(self.root/'verified packages')
        (self.root/'CMakeCache.txt').write_text(f'CREXX_QA_IMPORT:PATH={imported}\n')
        for counts in (True, False):
            with patch.object(F, 'check_vm_donor', return_value=config), patch.object(F.subprocess, 'run') as run:
                F.configure_vm(self.root, self.root/'native', self.root/'host', counts)
                args = run.call_args.args[0]
                self.assertIn('-DDSLSH_LOCAL_DIR=' + parser, args)
                self.assertIn('-DCREXX_QA_IMPORT=' + imported, args)
                self.assertNotIn('-DDSLSH_SOURCE_DIR=' + parser, args)
                self.assertEqual('-DCREXX_ENABLE_JIT=ON' in args, not counts)
                self.assertEqual('-DCREXX_VM_PROFILING=ON' in args, counts)
                self.assertEqual('-DLLVM_DIR=' + config['LLVM_DIR'] in args, not counts)

    @unittest.skipUnless(shutil.which('ninja'), 'QA package configuration needs Ninja')
    def test_only_a_complete_matching_product_supplies_provider_bytecode(self):
        source = self.root/'source'
        source.mkdir()
        (source/'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(ProviderImages NONE)
include("@HELPER@")
crexx_finalize_qa_fixtures()
'''.replace('@HELPER@', (ROOT/'cmake/CrexxQaFixtures.cmake').as_posix()))
        build, host, product = self.root/'consumer', self.root/'bootstrap', self.root/'product'
        (host/'bin').mkdir(parents=True)
        (product/'bin').mkdir(parents=True)
        shared = ('library.rxbin', 'rxcexits.rxbin')
        for name in shared:
            (host/'bin'/name).write_bytes(name.encode())
            (product/'bin'/name).write_bytes(name.encode())
        (host/'bootstrap.manifest').write_text(''.join(
            'SHA256=' + F.digest(host/'bin'/name) + '  bin/' + name + '\n' for name in shared))
        def configure():
            command('cmake', '-S', source, '-B', build, '-G', 'Ninja',
                    '-DCREXX_BOOTSTRAP_DIR=' + str(host), '-DCREXX_QA_PROVIDER_BYTECODE=' + str(product))
            return F.json_read(build/F.CONFIG)
        self.assertFalse(configure()['CREXX_QA_PROVIDER_BYTECODE'])
        for name in ('classlib.rxbin', 'rxfnsg.rxbin'):
            (product/'bin'/name).write_bytes(name.encode())
        config = configure()
        self.assertEqual(Path(config['CREXX_QA_PROVIDER_BYTECODE']), product)
        self.assertEqual(F.bootstrap_prefix(config), host)
        (product/'bin/library.rxbin').write_bytes(b'changed')
        with self.assertRaisesRegex(ValueError, 'provider bytecode changed'):
            F.bootstrap_prefix(config)
        self.assertFalse(configure()['CREXX_QA_PROVIDER_BYTECODE'])

    def test_explicit_affected_scope_and_platform_absence(self):
        definitions={'tests':[{'name':'memory_compiler_lifecycle','properties':[]},
                              {'name':'future_functional_contract','properties':[]}]}
        self.assertEqual(P.profile_names(self.root,'daily',definitions), {'memory_compiler_lifecycle'})
        with patch.dict(os.environ, {'CREXX_QA_AFFECTED_TESTS':'["unknown"]'}):
            with self.assertRaisesRegex(ValueError, 'cannot be expanded'):
                P.affected_tests()

    def test_missing_known_memory_regression_cannot_qualify(self):
        definitions={'tests':[{'name':'one','properties':[]}]}
        with patch.object(P,'ctest_inventory',return_value=(definitions,{'one'})):
            with self.assertRaisesRegex(ValueError,'required memory contracts are missing'):
                P.inventory(self.root,'daily',[],self.root/'result.json')
        self.assertFalse((self.root/'result.json').exists())

    @unittest.skipUnless(os.name != 'nt', 'Stage boundary fixture uses executable scripts')
    def test_tool_memory_boundaries_and_expected_error_diagnostics(self):
        bindir=self.root/'stage-tools'; bindir.mkdir()
        log=self.root/'stage-calls'
        stub='''#!@PYTHON@
import os,sys
from pathlib import Path
args=sys.argv[1:]
with open(os.environ['STAGE_LOG'],'a') as stream: stream.write(Path(sys.argv[0]).name+'\\n')
if 'invalid.rexx' in ' '.join(args) or 'invalid.rxas' in ' '.join(args):
 print('SYNTAX ERROR',file=sys.stderr)
 if os.environ.get('STAGE_DIAGNOSTIC'): print('==123==ERROR: LeakSanitizer: detected memory leaks',file=sys.stderr)
 if os.environ.get('STAGE_ABNORMAL'): os.kill(os.getpid(),15)
 raise SystemExit(8)
output=args[args.index('-o')+1]
name=Path(sys.argv[0]).name
if name=='rxlink' and output in ('duplicate','invalid'):
 print('Duplicate providers' if output=='duplicate' else 'signature mismatch',file=sys.stderr); raise SystemExit(8)
if 'missing.rxpp' in ' '.join(args):
 print('RXPP_SOURCE_MISSING: Source file is missing',file=sys.stderr); raise SystemExit(8)
suffix='.rxas' if name in ('rxc','rxc-c') else '.rxbin' if name in ('rxas','rxlink') else ''
Path(output+suffix).write_text('owned output')
'''.replace('@PYTHON@',sys.executable)
        for name in ('rxc','rxc-c','rxas','rxlink','rxdas','rxpp'):
            tool=bindir/name; tool.write_text(stub); tool.chmod(0o755)
        trap=bindir/'rxvm'
        trap.write_text('#!/bin/sh\nprintf "rxvm\\n" >> "$STAGE_LOG"\nexit 37\n'); trap.chmod(0o755)
        for stage,name in (('compiler','rxc'),('classic','rxc-c'),('assembler','rxas'),
                           ('linker','rxlink'),('disassembler','rxdas'),('precomp','rxpp')):
            log.unlink(missing_ok=True)
            args=['cmake','-DSTAGE='+stage,'-DTOOL='+str(bindir/name),'-DSOURCE='+str(ROOT),
                  '-DBIN='+str(bindir),'-DINPUT='+str(bindir),'-DWORK='+str(self.root/stage),'-P',str(ROOT/'tests/memory/tool_lifecycle.cmake')]
            environment={**os.environ,'STAGE_LOG':str(log),'PATH':str(bindir)+os.pathsep+os.environ['PATH']}
            result=subprocess.run(args,env=environment,text=True,capture_output=True)
            self.assertEqual(result.returncode,0,result.stderr)
            self.assertEqual(set(log.read_text().splitlines()),{name})
            if stage in ('compiler','classic','assembler','disassembler'):
                result=subprocess.run(args,env={**environment,'STAGE_DIAGNOSTIC':'1'},text=True,capture_output=True)
                self.assertNotEqual(result.returncode,0)
                self.assertIn('reported a memory failure',result.stderr)
                result=subprocess.run(args,env={**environment,'STAGE_ABNORMAL':'1'},text=True,capture_output=True)
                self.assertNotEqual(result.returncode,0)
                self.assertIn('terminated abnormally',result.stderr)

    def test_tool_exit_statuses_preserve_error_and_crash_oracles(self):
        # Exercise the real CMake harness with Windows process results on every
        # host. The native Windows smoke tests additionally use the real tools.
        wrapper=self.root/'process-results.cmake'
        wrapper.write_text(r'''
set(WIN32 "${SIMULATE_WINDOWS}")
function(execute_process)
 cmake_parse_arguments(PARSE_ARGV 0 call ""
   "WORKING_DIRECTORY;RESULT_VARIABLE;OUTPUT_VARIABLE;ERROR_VARIABLE" "COMMAND")
 string(JOIN " " invocation ${call_COMMAND})
 if(invocation MATCHES "invalid\\.(rxas|rxbin)")
  set(result "${INJECT_STATUS}")
  set(error "${INJECT_DIAGNOSTIC}")
 else()
  set(result "${SUCCESS_STATUS}")
  list(FIND call_COMMAND -o index)
  math(EXPR index "${index}+1")
  list(GET call_COMMAND ${index} output)
  if(STAGE STREQUAL assembler)
   set(output "${WORK}/${output}.rxbin")
  endif()
  file(WRITE "${output}" "fresh component output")
 endif()
 set(${call_RESULT_VARIABLE} "${result}" PARENT_SCOPE)
 set(${call_OUTPUT_VARIABLE} "" PARENT_SCOPE)
 set(${call_ERROR_VARIABLE} "${error}" PARENT_SCOPE)
endfunction()
include("@HARNESS@")
'''.replace('@HARNESS@',(ROOT/'tests/memory/tool_lifecycle.cmake').as_posix()),encoding='utf-8')
        cases=[('TRUE','-1','SYNTAX ERROR',True),
               ('TRUE','255','SYNTAX ERROR',True),
               ('FALSE','255','SYNTAX ERROR',True),
               ('FALSE','-1','SYNTAX ERROR',False),
               ('TRUE','-1073741819','SYNTAX ERROR',False),
               ('TRUE','3221225477','SYNTAX ERROR',False),
               ('TRUE','1073741845','SYNTAX ERROR',False),
               ('TRUE','Subprocess aborted','SYNTAX ERROR',False),
               ('TRUE','-1','unrelated output',False),
               ('TRUE','-1','ERROR: LeakSanitizer: detected memory leaks',False),
               ('TRUE','0','SYNTAX ERROR',False)]
        for stage in ('assembler','disassembler'):
            args=['cmake','-DSTAGE='+stage,'-DTOOL=controlled-process-result',
                  '-DSOURCE='+str(ROOT),'-DINPUT='+str(self.root),
                  '-DWORK='+str(self.root/'process-work')]
            for windows,status,diagnostic,accepted in cases:
                with self.subTest(stage=stage,windows=windows,status=status,diagnostic=diagnostic):
                    command(*args,'-DSIMULATE_WINDOWS='+windows,'-DSUCCESS_STATUS=0',
                            '-DINJECT_STATUS='+status,'-DINJECT_DIAGNOSTIC='+diagnostic,
                            '-P',wrapper,success=accepted)
            # A valid output cannot turn a nonzero success-path exit into success.
            command(*args,'-DSIMULATE_WINDOWS=TRUE','-DSUCCESS_STATUS=-1',
                    '-DINJECT_STATUS=-1','-DINJECT_DIAGNOSTIC=SYNTAX ERROR',
                    '-P',wrapper,success=False)

    @unittest.skipUnless(shutil.which('ninja'), 'Independent CTest fixture requires Ninja')
    def test_real_ctest_daily_fixture_closure(self):
        source=self.root/'fixture-source'; source.mkdir()
        (source/'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(DailyFixture NONE)
enable_testing()
add_test(NAME levelc_bif_reference_audit_prepare COMMAND "${CMAKE_COMMAND}" -E true)
set_tests_properties(levelc_bif_reference_audit_prepare PROPERTIES FIXTURES_SETUP required-owner)
add_test(NAME future_native_contract COMMAND "${CMAKE_COMMAND}" -E true)
set_tests_properties(future_native_contract PROPERTIES FIXTURES_REQUIRED required-owner)
add_test(NAME arg_semantics_scalar_opt COMMAND "${CMAKE_COMMAND}" -E true)
add_test(NAME arg_semantics_scalar_opt_future COMMAND "${CMAKE_COMMAND}" -E true)
''')
        build=self.root/'fixture-build'
        command('cmake','-S',source,'-B',build,'-G','Ninja')
        with patch.object(P,'MEMORY_TESTS',frozenset({'future_native_contract'})):
            pattern=P.included('daily',build)
            self.assertEqual(P.profile_names(build,'daily'),
                             {'future_native_contract','levelc_bif_reference_audit_prepare'})
        # Keep the full expression out of CreateProcess's Windows argument
        # limit. CTest's in-process script handler still compiles/applies it.
        pattern_file=self.root/'exclude.txt'; pattern_file.write_text(pattern)
        script=self.root/'select.cmake'; junit=self.root/'selected.xml'
        script.write_text('''set(CTEST_SOURCE_DIRECTORY "@SOURCE@")
set(CTEST_BINARY_DIRECTORY "@BUILD@")
set(CTEST_CMAKE_GENERATOR "Ninja")
ctest_start(Experimental)
file(READ "@PATTERN@" pattern)
ctest_test(INCLUDE "${pattern}" OUTPUT_JUNIT "@JUNIT@" RETURN_VALUE status)
if(NOT status EQUAL 0)
 message(FATAL_ERROR "Miniature selected tests failed")
endif()
'''.replace('@SOURCE@',source.as_posix()).replace('@BUILD@',build.as_posix()).replace('@PATTERN@',pattern_file.as_posix()).replace('@JUNIT@',junit.as_posix()))
        command('ctest','-S',script,'--output-on-failure')
        actual={case.attrib['name'] for case in ET.parse(junit).getroot().findall('.//testcase')}
        expected={'future_native_contract','levelc_bif_reference_audit_prepare'}
        self.assertEqual(actual,expected)
        self.assertNotRegex('arg_semantics_scalar_opt_future',pattern)

    @unittest.skipUnless(shutil.which('ninja'), 'Target preparation graph requires Ninja')
    def test_level_l_target_tests_join_comprehensive_preparation(self):
        if os.environ.get('CREXX_QA_TARGET_IO', 'OFF').upper() not in ('1', 'ON', 'TRUE', 'YES'):
            self.skipTest('Research target ownership requires CREXX_BUILD_TARGET_IO=ON')
        # Configure the owning declarations without running any native producer.
        # The optional IO child uses a source-root-relative add_subdirectory.
        source=self.root/'target-source'; source.mkdir()
        child=source/'research/level-l/toolchain/tests'; child.mkdir(parents=True)
        shutil.copyfile(ROOT/'research/level-l/toolchain/tests/CMakeLists.txt',
                        child/'CMakeLists.txt')
        (source/'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(TargetPreparationContract NONE)
enable_testing()
set(BUILD_TESTING ON)
include("@ROOT@/cmake/CrexxQaTiers.cmake")
include("@ROOT@/cmake/CrexxQaFixtures.cmake")
include("@ROOT@/cmake/CrexxImportRoots.cmake")
set(CREXX_QA_AUDIT_NATIVE_SOURCES TRUE)
foreach(tier IN ITEMS essential smoke comprehensive qualification stress measurement optimizer-parity)
  add_custom_target(qa-prep-${tier})
endforeach()
foreach(tool IN ITEMS rxc rxas rxlink rxbvm rxlang)
  add_executable(${tool} IMPORTED)
  set_target_properties(${tool} PROPERTIES IMPORTED_LOCATION "${CMAKE_COMMAND}")
endforeach()
foreach(owner IN ITEMS library rxfnsl rxfnsl_analysis rxfnsl_rxas rxlanglib llrxastext)
  add_custom_target(${owner})
endforeach()
function(crexx_install_bytecode)
endfunction()
add_test(NAME sanitizer_fixture_integrity COMMAND "${CMAKE_COMMAND}" -E true)
set_tests_properties(sanitizer_fixture_integrity PROPERTIES FIXTURES_SETUP qa-fixture-integrity)
add_subdirectory("@ROOT@/research/level-l/toolchain/lib/rxfnsl/target" target EXCLUDE_FROM_ALL)
crexx_finalize_qa_prep_targets()
get_target_property(dependencies qa-prep-comprehensive MANUALLY_ADDED_DEPENDENCIES)
file(WRITE "${CMAKE_BINARY_DIR}/prep-dependencies.txt" "${dependencies}")
'''.replace('@ROOT@',ROOT.as_posix()))
        tiers={'essential','smoke','comprehensive','qualification','stress','performance-measurement'}
        for io in ('OFF','ON'):
            with self.subTest(target_io=io):
                build=self.root/('target-build-'+io)
                command('cmake','-S',source,'-B',build,'-G','Ninja',
                        '-DCREXX_BUILD_TARGET_IO='+io)
                inventory=json.loads(command('ctest','--test-dir',build,'--show-only=json-v1').stdout)
                tests={test['name']:{prop['name']:prop['value'] for prop in test['properties']}
                       for test in inventory['tests'] if test['name']!='sanitizer_fixture_integrity'}
                self.assertEqual(len(tests),23 if io=='OFF' else 27)
                for name,properties in tests.items():
                    labels=set(properties['LABELS'])
                    self.assertTrue({'level-l','research','target-foundation'} <= labels,name)
                    self.assertEqual(labels & tiers,{'comprehensive'},name)
                    self.assertIn('qa-fixture-integrity',properties['FIXTURES_REQUIRED'],name)
                    self.assertIn('ERROR: (AddressSanitizer|LeakSanitizer):',
                                  properties['FAIL_REGULAR_EXPRESSION'],name)
                cfg=tests['levell_target_cfg_rxbvm']
                self.assertEqual(cfg['PASS_REGULAR_EXPRESSION'],['TARGET_CFG[|]failures=0'])
                self.assertIn('FAIL:|PANIC:',cfg['FAIL_REGULAR_EXPRESSION'])
                expected={name.removesuffix('_rxbvm') for name in tests if name.endswith('_rxbvm')}
                expected.add('rxbvm')
                if io=='ON':
                    self.assertIn('levell_foundation_normalize_native',tests)
                    self.assertIn('levell_rxas_io_service',tests)
                    expected.update({'rxas','rxlink','levell_rxas_io_test_prep'})
                actual=set((build/'prep-dependencies.txt').read_text().split(';'))
                self.assertEqual(actual,expected)

    @unittest.skipUnless(os.name != 'nt' and shutil.which('ninja'), 'Cold producer fixture requires executable scripts and Ninja')
    def test_split_runtime_cold_build_prepares_certified_exits(self):
        source = self.root / 'split source'
        source.mkdir()
        build = self.root / 'split build'
        producer = '''#!@PYTHON@
from pathlib import Path
import sys
tool = Path(sys.argv[0]).name
if tool == 'rxc' and not (Path(sys.argv[sys.argv.index('-i') + 1]) / 'rxcexits.rxbin').is_file():
    sys.exit("INTERNAL EXIT ERROR: Failed to load certified exit module 'rxcexits'")
output = sys.argv[sys.argv.index('-o') + 1]
Path(output + ('.rxas' if tool == 'rxc' else '')).write_text('owned fixture')
'''.replace('@PYTHON@', sys.executable)
        for tool in ('rxc', 'rxas', 'rxlink'):
            executable = source / tool
            executable.write_text(producer)
            executable.chmod(0o755)
        (source/'sample.crexx').write_text('fixture source')
        (source/'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(SplitRuntimeContract NONE)
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
foreach(tool IN ITEMS rxc rxas rxlink)
 add_executable(${tool} IMPORTED)
 if(USE_HOST)
  # No local tool has been built when the imported prerequisite is ready.
  set_target_properties(${tool} PROPERTIES IMPORTED_LOCATION "${CMAKE_BINARY_DIR}/bin/${tool}")
  add_executable(crexx-host-${tool} IMPORTED)
  set_target_properties(crexx-host-${tool} PROPERTIES IMPORTED_LOCATION "${CMAKE_SOURCE_DIR}/${tool}")
 else()
  set_target_properties(${tool} PROPERTIES IMPORTED_LOCATION "${CMAKE_SOURCE_DIR}/${tool}")
 endif()
endforeach()
add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
 COMMAND "${CMAKE_COMMAND}" -E touch "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin")
add_custom_target(compiler_exit_bin DEPENDS "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin")
file(WRITE "${CMAKE_BINARY_DIR}/bin/library.rxbin" "fixture library")
add_custom_target(library)
include("@ROOT@/cmake/CrexxQaFixtures.cmake")
include("@ROOT@/cmake/CrexxQaRuntimeCase.cmake")
foreach(mode IN ITEMS noopt opt)
 crexx_add_qa_runtime_case(sample "${CMAKE_SOURCE_DIR}/sample.crexx" ${mode} script target)
endforeach()
'''.replace('@ROOT@', ROOT.as_posix()))
        command('cmake', '-S', source, '-B', build, '-G', 'Ninja')
        command('cmake', '--build', build, '--target', 'qa-runtime-sample-noopt', 'qa-runtime-sample-opt', '--parallel', '4')
        self.assertTrue((build/'bin/rxcexits.rxbin').is_file())
        for mode, suffix in (('noopt', ''), ('opt', '-linked')):
            self.assertTrue((build/f'qa-runtime/sample_{mode}/sample_run_{mode}{suffix}.rxbin').is_file())
        # Losing the generated module must rebuild its owner before producers.
        (build/'bin/rxcexits.rxbin').unlink()
        command('cmake', '--build', build, '--target', 'qa-runtime-sample-noopt', 'qa-runtime-sample-opt')
        self.assertTrue((build/'bin/rxcexits.rxbin').is_file())
        # Use an independent empty tree so a leftover local tool cannot mask
        # a generated script that disagrees with the Ninja dependency graph.
        host_build = self.root / 'imported build'
        command('cmake', '-S', source, '-B', host_build, '-G', 'Ninja', '-DUSE_HOST=ON')
        command('cmake', '--build', host_build, '--target', 'qa-runtime-sample-noopt', 'qa-runtime-sample-opt')
        for mode, suffix in (('noopt', ''), ('opt', '-linked')):
            image = host_build/f'qa-runtime/sample_{mode}/sample_run_{mode}{suffix}.rxbin'
            self.assertEqual(image.read_text(), 'owned fixture')
        # A failed launch has no child stderr. Keep CMake's execution reason.
        (source/'rxc').unlink(missing_ok=True)
        error = command('cmake', '-P', host_build/'qa_runtime_sample_opt_produce.cmake', success=False)
        self.assertRegex(error.stdout, r'rxc failed \([^)]+\)')

    @unittest.skipUnless(os.name != 'nt' and shutil.which('ninja'), 'Producer freshness fixture requires executable scripts and Ninja')
    def test_runtime_producers_track_published_certified_exits(self):
        source = self.root / 'exits source'; source.mkdir()
        build = self.root / 'exits build'
        # Use the maintained matrix helper and exact worker producer rule.
        # The fake tools expose which published module each recipe observed.
        (source / 'cmake').symlink_to(ROOT / 'cmake', target_is_directory=True)
        definitions = (ROOT / 'interpreter/CMakeLists.txt').read_text()
        worker = re.search(r'crexx_add_fixture_command\(\s*OUTPUT test_persistent_worker_executor\.rxbin\s*'
                           r'COMMAND \$<TARGET_FILE:rxc>.*?COMMENT "[^"]*"\)',
                           definitions, re.S)
        self.assertIsNotNone(worker)
        producer = '''#!@PYTHON@
from pathlib import Path
import sys
tool = Path(sys.argv[0]).name
output = sys.argv[sys.argv.index('-o') + 1] if '-o' in sys.argv else sys.argv[-1]
suffix = '.rxas' if tool == 'rxc' else '.rxbin'
if not output.endswith(suffix):
    output += suffix
Path(output).write_bytes(Path('@BUILD@/bin/rxcexits.rxbin').read_bytes())
with Path('@BUILD@/calls.txt').open('a') as calls:
    calls.write(tool + '\\n')
'''.replace('@PYTHON@', sys.executable).replace('@BUILD@', build.as_posix())
        for tool in ('rxc', 'rxas', 'rxlink', 'rxvm', '_e5native'):
            executable = source / tool
            executable.write_text(producer); executable.chmod(0o755)
        (source / 'sample.crexx').write_text('fixture source')
        worker_source = source / 'tests/rexx/test_persistent_worker_executor.crexx'
        worker_source.parent.mkdir(parents=True); worker_source.write_text('worker fixture source')
        exits = source / 'exits.txt'; exits.write_text('first')
        (source / 'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(ProducerExitsFreshness NONE)
enable_testing()
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
foreach(tool IN ITEMS rxc rxas rxlink rxvm _e5native)
 add_executable(${tool} IMPORTED)
 set_target_properties(${tool} PROPERTIES IMPORTED_LOCATION "${CMAKE_SOURCE_DIR}/${tool}")
endforeach()
add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
 COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_SOURCE_DIR}/exits.txt" "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
 DEPENDS "${CMAKE_SOURCE_DIR}/exits.txt")
add_custom_target(compiler_exit_bin DEPENDS "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin")
function(crexx_schedule_directory_qa_tier_finalization)
endfunction()
include("${CMAKE_SOURCE_DIR}/cmake/CrexxQaFixtures.cmake")
include("${CMAKE_SOURCE_DIR}/cmake/CrexxTestModes.cmake")
set(CREXX_RXVM_EXECUTABLE "$<TARGET_FILE:rxvm>")
add_custom_target(sample_group)
crexx_add_rexx_opt_matrix(NAME sample SOURCE "${CMAKE_SOURCE_DIR}/sample.crexx"
 TARGET_GROUP sample_group RUNNER rxvm)
@WORKER@
add_custom_target(worker_image DEPENDS "${CMAKE_BINARY_DIR}/test_persistent_worker_executor.rxbin")
'''.replace('@WORKER@', worker.group(0)))
        command('cmake', '-S', source, '-B', build, '-G', 'Ninja')

        def prepare():
            command('cmake', '--build', build, '--target', 'sample_group', 'worker_image', '--parallel', '4')

        images = [build / 'sample_noopt.rxbin', build / 'sample_opt.rxbin',
                  build / 'test_persistent_worker_executor.rxbin']
        prepare()
        self.assertEqual([image.read_text() for image in images], ['first'] * 3)
        calls = (build / 'calls.txt').read_text()
        prepare()
        self.assertEqual((build / 'calls.txt').read_text(), calls, 'Warm preparation must be a no-op')
        exits.write_text('second')
        prepare()
        self.assertEqual([image.read_text() for image in images], ['second'] * 3)
        self.assertEqual(len((build / 'calls.txt').read_text().splitlines()), 12)
        images[0].unlink(); images[2].unlink()
        prepare()
        self.assertEqual([image.read_text() for image in images], ['second'] * 3)
        self.assertEqual(len((build / 'calls.txt').read_text().splitlines()), 16)
        (build / 'bin/rxcexits.rxbin').unlink()
        prepare()
        self.assertEqual([image.read_text() for image in images], ['second'] * 3)
        self.assertEqual(len((build / 'calls.txt').read_text().splitlines()), 22)

    @unittest.skipUnless(os.name != 'nt' and shutil.which('make'), 'Parallel owner fixture requires Unix Makefiles and executable scripts')
    def test_level_l_sdk_make_producers_have_one_owner(self):
        read_text = Path.read_text
        def core_input(path, *args, **kwargs):
            self.assertFalse(path.is_relative_to(ROOT/'research'), 'Core SDK check read research input')
            return read_text(path, *args, **kwargs)
        with patch.object(Path, 'read_text', core_input):
            self._level_l_make_owner_contract(include_research=False)

    @unittest.skipUnless(os.name != 'nt' and shutil.which('make'), 'Parallel owner fixture requires Unix Makefiles and executable scripts')
    def test_level_l_make_producers_have_one_owner(self):
        if os.environ.get('CREXX_QA_RESEARCH_COMPILERS', 'OFF').upper() not in ('1', 'ON', 'TRUE', 'YES'):
            self.skipTest('Research compiler ownership requires CREXX_BUILD_RESEARCH_COMPILERS=ON')
        self._level_l_make_owner_contract(include_research=True)

    def _level_l_make_owner_contract(self, include_research):
        # Always use the maintained SDK graph. The optional research extension
        # adds the original grammar/client graph without changing its oracles.
        # Only tools, source contents and the Unicode generator are substituted.
        source=(self.root/'make-source').resolve(); source.mkdir()
        build=(self.root/'make-build').resolve()
        calls=(self.root/'make-calls').resolve()
        sdk=source/'sdk'; sdk.mkdir()
        sdk_declarations=(ROOT/'lib/rxfnsl/rexx/CMakeLists.txt').read_text()
        (sdk/'CMakeLists.txt').write_text(sdk_declarations)
        modules=re.search(r'set\(RXFNSL_REXX_MODULES\s+([^)]*)\)',sdk_declarations).group(1).split()
        assembly_modules={name for name in modules
                          if (ROOT/'lib/rxfnsl/rexx'/(name+'.rxas')).is_file()}
        for name in modules:
            suffix='.rxas' if name in assembly_modules else '.crexx'
            (sdk/(name+suffix)).write_text('complete\n' if name in assembly_modules else 'fixture source\n')
        (source/'unicode').mkdir()
        (source/'unicode/Properties.cmake').write_text(
            'set(_ll_data_source "${CMAKE_CURRENT_SOURCE_DIR}/lludata.crexx")\n')

        research = self._level_l_make_research_fixture(source) if include_research else None
        producer=r'''#!@PYTHON@
from pathlib import Path
import os,sys,time
tool=Path(sys.argv[0]).name
args=sys.argv[1:]
if tool=='rxlang':
    output=Path(args[0]).resolve()
elif tool in ('rxc','rxc-b'):
    output=Path(args[args.index('-o')+1]+'.rxas').resolve()
    for directory in args[args.index('-i')+1].split(';'):
        for imported in Path(directory).glob('*.rxbin'):
            assert imported.read_text()=='complete\n', imported
elif tool=='rxas':
    stem=Path(args[-1])
    assert Path(str(stem)+'.rxas').read_text()=='complete\n', stem
    output=Path(str(stem)+'.rxbin').resolve()
else:
    if '-c' in args:
        control=Path(args[args.index('-c')+1]).read_text().splitlines()
        inputs=[Path(line[6:]) for line in control if line.startswith('INPUT ')]
        output=Path(next(line[7:] for line in control if line.startswith('OUTPUT '))+'.rxbin').resolve()
    else:
        output_index=args.index('-o')+1
        output=Path(args[output_index]+'.rxbin').resolve()
        inputs=[Path(value) if value.endswith('.rxbin') else Path(value+'.rxbin')
                for value in args[output_index+1:]]
    for imported in inputs:
        assert imported.read_text()=='complete\n', imported
lock=Path(str(output)+'.active')
descriptor=os.open(lock,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
os.close(descriptor)
try:
    descriptor=os.open(@CALLS@,os.O_WRONLY|os.O_CREAT|os.O_APPEND,0o600)
    os.write(descriptor,(tool+'\t'+str(output)+'\n').encode())
    os.close(descriptor)
    # Keep simultaneous missing-output recipes observable on fast machines.
    time.sleep(0.05)
    if tool=='rxlang':
        print('complete')
    else:
        output.write_text('complete\n')
finally:
    lock.unlink()
'''.replace('@PYTHON@',sys.executable).replace('@CALLS@',repr(str(calls)))
        for tool in ('rxc','rxc-b','rxas','rxlink','rxlang'):
            executable=source/tool
            executable.write_text(producer); executable.chmod(0o755)
        (source/'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(LevelLOwnerContract NONE)
include("@ROOT@/cmake/CrexxImportRoots.cmake")
function(crexx_add_fixture_command)
  add_custom_command(${ARGV})
endfunction()
foreach(tool IN ITEMS rxc rxc-b rxas rxlink rxlang)
  add_executable(${tool} IMPORTED)
  set_target_properties(${tool} PROPERTIES IMPORTED_LOCATION "${CMAKE_SOURCE_DIR}/${tool}")
endforeach()
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin" "${CMAKE_BINARY_DIR}/langtools/common")
file(WRITE "${CMAKE_BINARY_DIR}/bin/library.rxbin" "complete\\n")
add_custom_target(library)
file(WRITE "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin" "complete\\n")
add_custom_target(fs)
foreach(module IN ITEMS llrxastext llbinmeta)
  file(WRITE "${CMAKE_BINARY_DIR}/langtools/common/${module}.rxbin" "complete\\n")
  add_custom_target(${module})
endforeach()
# Reproduce the product stage of lib/CMakeLists.txt. The private seed
# graph has different producer names and its own publication directory.
set(_stage_bin "${CMAKE_BINARY_DIR}/bin")
set(_stage_prefix "")
add_subdirectory(sdk)
@RESEARCH@
'''.replace('@ROOT@',ROOT.as_posix()).replace('@RESEARCH@',
        '''function(crexx_add_tool_command)
  add_custom_command(${ARGV})
endfunction()
set(BUILD_TESTING ON)
add_subdirectory(langtools/compilers/common)
add_subdirectory(langtools/compilers/levelc)
add_subdirectory(research)''' if include_research else ''))
        command('cmake','-S',source,'-B',build,'-G','Unix Makefiles')
        def prepare():
            command('cmake','--build',build,'--parallel','8')
        def events():
            return Counter(tuple(line.split('\t')) for line in calls.read_text().splitlines())
        expected={('rxlink',str(build/'sdk/linked/rxfnsl.rxbin'))}
        if include_research:
            expected.update({('rxlang',str(source/'langtools/compilers/levelc/levelc.rxl')),
                             ('rxas',str(build/'langtools/compilers/levelc/frontends/llcgrammar.rxbin'))})
        for name in modules:
            expected.add(('rxas',str(build/'sdk'/(name+'.rxbin'))))
            if name not in assembly_modules:
                expected.add(('rxc-b',str(build/'sdk'/(name+'.rxas'))))
        if include_research:
            for mode in ('opt','noopt'):
                for name in ('llscalar','lltypedimports'):
                    shared=build/'langtools/compilers/common'/mode
                    expected.update({('rxc-b',str(shared/(name+'.rxas'))),
                                     ('rxas',str(shared/(name+'.rxbin')))})
                for directory,name in ((f'clients/{mode}/first','client'),
                                       (f'clients/{mode}/second','client'),
                                       (f'clients/{mode}/command','llrxc-c')):
                    expected.update({('rxc',str(build/'research'/directory/(name+'.rxas'))),
                                     ('rxas',str(build/'research'/directory/(name+'.rxbin')))})
                expected.add(('rxlink',str(build/'research/clients'/mode/'command/llrxc-c-linked.rxbin')))
        prepare()
        self.assertEqual(events(),Counter({event:1 for event in expected}))
        public_image=build/'bin/rxfnsl.rxbin'
        self.assertEqual(public_image.read_text(),'complete\n')
        self.assertEqual(public_image.read_bytes(),(build/'sdk/linked/rxfnsl.rxbin').read_bytes())
        self.assertFalse((build/'sdk/publish/rxfnsl.rxbin.tmp').exists())
        public_mtime=public_image.stat().st_mtime_ns
        prepare()
        self.assertEqual(events(),Counter({event:1 for event in expected}))
        self.assertEqual(public_image.stat().st_mtime_ns,public_mtime)
        calls.write_text('')
        (build/'sdk/llcheck.rxbin').unlink()
        if include_research:
            (build/'langtools/compilers/levelc/frontends/llcgrammar.rxbin').unlink()
            for mode in ('opt','noopt'):
                (build/'langtools/compilers/common'/mode/'llscalar.rxbin').unlink()
        prepare()
        recovered=events()
        self.assertTrue(recovered)
        self.assertEqual(set(recovered.values()),{1})
        required=[('rxc-b',str(build/'sdk/llcheck.rxas')),
                  ('rxas',str(build/'sdk/llcheck.rxbin'))]
        if include_research:
            required.extend([('rxlang',str(source/'langtools/compilers/levelc/levelc.rxl')),
                             ('rxas',str(build/'langtools/compilers/levelc/frontends/llcgrammar.rxbin'))])
            for mode in ('opt','noopt'):
                required.extend([('rxc-b',str(build/'langtools/compilers/common'/mode/'llscalar.rxas')),
                                 ('rxas',str(build/'langtools/compilers/common'/mode/'llscalar.rxbin'))])
        for event in required:
            self.assertEqual(recovered[event],1)
        self.assertNotIn(('rxc-b',str(build/'sdk/llir.rxas')),recovered)
        prepare()
        self.assertEqual(events(),recovered,'Recovered preparation must be a warm no-op')

    def _level_l_make_research_fixture(self, source):
        compiler=(ROOT/'research/level-l/compilers/CMakeLists.txt').read_text()
        def declarations(begin,end):
            self.assertEqual(compiler.count(begin),1)
            start=compiler.index(begin)
            self.assertEqual(compiler[start:].count(end),1)
            return compiler[start:compiler.index(end,start)]
        # The research clients now share the promoted SDK, common modules
        # and Level C grammar. Exercise those producers at their real paths.
        frontend=declarations('function(ll_compile NAME SOURCE DIRECTORY)',
                              '\nset(_ll_private_nested_tests)')
        common=declarations('\nforeach(_mode opt noopt)', '\n  set(_allhosts)')
        promoted=source/'langtools/compilers'
        support=promoted/'common'; support.mkdir(parents=True)
        shutil.copyfile(ROOT/'langtools/compilers/common/CMakeLists.txt',support/'CMakeLists.txt')
        for name in ('llscalar','lltypedimports','llsrcmap','lldynamicbudget','lldynamicobserve'):
            (support/(name+'.crexx')).write_text('fixture source\n')
        classic=promoted/'levelc'; classic.mkdir()
        grammar=(ROOT/'langtools/compilers/levelc/CMakeLists.txt').read_text()
        start=grammar.index('set(_llc_front ')
        end=grammar.index('\n',grammar.index('add_custom_target(llcompiler_c_grammar',start))
        (classic/'CMakeLists.txt').write_text(grammar[start:end]+'\n')
        (classic/'levelc.rxl').write_text('fixture grammar\n')
        research=source/'research'; research.mkdir()
        (research/'levelc').mkdir()
        (research/'levelc/llrxc-c.crexx').write_text('fixture command\n')
        (research/'client.crexx').write_text('fixture consumer\n')
        (research/'CMakeLists.txt').write_text('set(_languages c)\n'+frontend+'\n'+common+'''
  foreach(_branch first second)
    set(_dir "${CMAKE_CURRENT_BINARY_DIR}/clients/${_mode}/${_branch}")
    ll_compile(client "${CMAKE_CURRENT_SOURCE_DIR}/client.crexx" "${_dir}"
      ${_base} ${_shared} "${_c_front}/llcgrammar.rxbin")
    add_custom_target(client_${_mode}_${_branch} ALL DEPENDS "${_dir}/client.rxbin")
    # Reverting the owner repair must reach the production oracle rather than
    # fail only because an old ll_compile does not return a target name.
    if(_ll_compiled_target)
      add_dependencies(client_${_mode}_${_branch} ${_ll_compiled_target})
    endif()
  endforeach()
  ll_command(c ${_mode} "${CMAKE_CURRENT_BINARY_DIR}/clients/${_mode}/command"
    ${_base} ${_shared} "${_c_front}/llcgrammar.rxbin")
endforeach()
''')
        generator=source/'langtools/cmake'; generator.mkdir(parents=True)
        shutil.copyfile(ROOT/'langtools/cmake/generate.cmake',generator/'generate.cmake')
        return research

    def workflow_block(self, name):
        workflow = (ROOT/'.github/workflows/sanitizers.yml').read_text().splitlines()
        start = workflow.index('      - name: ' + name)
        start = workflow.index('        run: |', start) + 1
        body = []
        for line in workflow[start:]:
            if line.startswith('          '): body.append(line[10:])
            elif not line: body.append('')
            else: break
        return '\n'.join(body).replace('${{ needs.assurance-gate.outputs.target_sha }}', 'a' * 40)

    @unittest.skipUnless(Path('/bin/bash').is_file(), 'Workflow source contract requires Bash')
    def test_workflow_source_resolution_preserves_tags_and_explicit_refs(self):
        bindir = self.root/'source-bin'; bindir.mkdir()
        output = self.root/'source-output'
        calls = self.root/'source-calls'
        gh = bindir/'gh'
        gh.write_text('#!/bin/sh\nprintf "%s\\n" "$*" >> "$QA_SOURCE_CALLS"\nprintf "%s\\n" development-head\n')
        gh.chmod(0o755)
        cases = [('schedule', 'refs/heads/master', '', 'development-head'),
                 ('workflow_dispatch', 'refs/heads/master', '', 'development-head'),
                 ('workflow_dispatch', 'refs/heads/hotfix', '', 'selected-head'),
                 ('workflow_dispatch', 'refs/heads/master', 'explicit-head', 'explicit-head'),
                 ('push', 'refs/tags/v1.0.0', '', 'selected-head')]
        for event, ref, requested, expected in cases:
            with self.subTest(event=event, ref=ref, requested=requested):
                output.unlink(missing_ok=True); calls.unlink(missing_ok=True)
                env = {**os.environ, 'PATH': str(bindir)+os.pathsep+os.environ['PATH'],
                       'GITHUB_OUTPUT': str(output), 'GITHUB_SHA': 'selected-head',
                       'GITHUB_REPOSITORY': 'fixture/crexx', 'GITHUB_REF': ref,
                       'GITHUB_EVENT_NAME': event, 'REQUESTED_SOURCE': requested,
                       'QA_SOURCE_CALLS': str(calls)}
                result = subprocess.run(['/bin/bash', '-c', self.workflow_block('Resolve source')],
                                        env=env, text=True, capture_output=True)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(output.read_text().strip(), 'target_sha='+expected)
                self.assertEqual(calls.exists(), expected == 'development-head')

    @unittest.skipUnless(Path('/bin/bash').is_file(), 'Workflow shell contract requires Bash')
    def test_workflow_commands_preserve_optional_arguments(self):
        source = self.root/'workflow source'
        (source/'tools').mkdir(parents=True)
        bindir = source/'bin'; bindir.mkdir()
        log = self.root/'calls.jsonl'
        recorder = '''#!@PYTHON@
import json, os, sys
from pathlib import Path
name = Path(sys.argv[0]).name
with open(os.environ['CALL_LOG'], 'a') as stream:
    stream.write(json.dumps([name, sys.argv[1:]]) + '\\n')
if name == 'python3': print(os.environ['QA_PROFILE'])
if '-DCREXX_BOOTSTRAP_DIR=rejected' in sys.argv: sys.exit(1)
'''.replace('@PYTHON@', sys.executable)
        for executable in (bindir/'cmake', bindir/'python3', source/'tools/asan-run.sh'):
            executable.write_text(recorder); executable.chmod(0o755)
        environment = {**os.environ, 'PATH': str(bindir)+os.pathsep+os.environ['PATH'],
            'CALL_LOG': str(log), 'RUNNER_TEMP': str(self.root/'runner temp'),
            'CREXX_CI_LLVM_DIR': str(self.root/'LLVM package'),
            'GITHUB_OUTPUT': str(self.root/'output'), 'GITHUB_STEP_SUMMARY': str(self.root/'summary'),
            'GITHUB_EVENT_NAME': 'workflow_dispatch'}
        shells = sorted({str(Path(p).resolve()) for p in ('/bin/bash', shutil.which('bash') or '/bin/bash')})

        def execute(shell, name, **values):
            log.unlink(missing_ok=True)
            result = subprocess.run([shell, '-c', self.workflow_block(name)], cwd=source,
                env={**environment, **values}, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            self.assertEqual(result.returncode, 0, result.stdout)
            return [json.loads(line) for line in log.read_text().splitlines()]

        for shell in shells:
            for profile in ('full', 'daily'):
                for platform in ('linux', 'macos'):
                    for baseline in ('', '{"linux":"old","macos":"old"}'):
                        calls = execute(shell, 'Configure matching ordinary and instrumented inputs',
                            QA_PROFILE=profile, QA_PLATFORM=platform, QA_QUALIFICATION=profile,
                            GITHUB_EVENT_NAME='schedule', QA_BASELINES=baseline)
                        cmake = [args for name, args in calls if name == 'cmake']
                        self.assertEqual(len(cmake), 2 if profile == 'daily' else 1)
                        for args in cmake:
                            expects_forge = profile == 'daily'
                            self.assertEqual('-DCREXX_ENABLE_JIT=ON' in args, expects_forge)
                            self.assertEqual(('-DLLVM_DIR=' + environment['CREXX_CI_LLVM_DIR']) in args, expects_forge)
                        self.assertIn('-DCMAKE_C_FLAGS=-fsanitize=address -fno-omit-frame-pointer', cmake[-1])
                        donor = '-DCREXX_QA_FIXTURE_TREE=' + environment['RUNNER_TEMP'] + '/ordinary'
                        self.assertEqual(donor in cmake[-1], profile == 'daily')
                        self.assertEqual(Path(environment['GITHUB_OUTPUT']).read_text().splitlines()[-1],
                                         'profile='+profile)
            for prefix in ('accepted', 'rejected'):
                calls = execute(shell, 'Configure matching ordinary and instrumented inputs',
                    QA_PROFILE='daily', QA_PLATFORM='linux', QA_QUALIFICATION='daily', QA_BOOTSTRAP=prefix,
                    QA_PRODUCT='package', CREXX_QA_DSL_REVISION='a'*40)
                cmake = [args for name, args in calls if name == 'cmake']
                self.assertEqual(len(cmake), 2 if prefix == 'accepted' else 3)
                self.assertIn('-DCREXX_BOOTSTRAP_DIR=' + prefix, cmake[0])
                self.assertIn('-DDSLSH_GIT_TAG=' + 'a'*40, cmake[0])
                self.assertEqual('-DCREXX_BOOTSTRAP_DIR=' + prefix in cmake[-1], prefix == 'accepted')
                self.assertEqual('-DCREXX_QA_PROVIDER_BYTECODE=package' in cmake[-1], prefix == 'accepted')
                if prefix == 'rejected': self.assertIn('--fresh', cmake[1])
            pair = execute(shell, 'Exercise public dispatch and LLVM on both VM engines')
            self.assertEqual(pair[0][0], 'asan-run.sh')
            self.assertIn('rxvm', pair[0][1])
            package_root = self.root/'package'
            for subdir in ('host','libraries','fixtures'):
                (package_root/subdir).mkdir(parents=True, exist_ok=True)
            generators = package_root/'dependencies/bin'
            generators.mkdir(parents=True, exist_ok=True)
            (generators/'lempar.c').touch()
            imported = '-DCREXX_QA_IMPORT=' + str(package_root)
            calls = execute(shell, 'Configure matching ordinary and instrumented inputs',
                QA_PROFILE='daily', QA_PLATFORM='linux', QA_QUALIFICATION='daily', QA_IMPORT=str(package_root),
                GITHUB_ENV=str(self.root/'daily-env'))
            configs = [args for name, args in calls if name == 'cmake']
            self.assertEqual(len(configs), 2)
            for args in configs:
                self.assertIn(imported, args)
            calls = execute(shell, 'Configure matching ordinary and instrumented inputs',
                QA_PROFILE='vm-only', QA_PLATFORM='macos', QA_QUALIFICATION='vm-only', QA_IMPORT=str(package_root),
                QA_HITS='bootstrap toolchain-g0 libraries fixtures', GITHUB_ENV=str(self.root/'vm-env'))
            self.assertEqual(len(calls), 1)
            self.assertIn('-DCREXX_BOOTSTRAP_DIR=' + str(package_root/'host'), calls[0][1])
            self.assertNotIn(imported, calls[0][1])
            self.assertNotIn('debugasan', ' '.join(calls[0][1]))
            miss = subprocess.run([shell, '-c', self.workflow_block('Configure matching ordinary and instrumented inputs')],
                cwd=source, env={**environment, 'QA_PROFILE':'vm-only', 'QA_PLATFORM':'linux',
                                'QA_QUALIFICATION':'vm-only', 'QA_IMPORT':str(package_root),
                                'QA_HITS':'bootstrap toolchain-g0 libraries'}, text=True, capture_output=True)
            self.assertNotEqual(miss.returncode, 0)
            self.assertIn('requires matching bootstrap', miss.stdout)
            pair = execute(shell, 'Exercise public dispatch and LLVM on both VM engines',
                           QA_PROFILE='vm-only', QA_VM_FIXTURES=str(package_root/'fixtures'))
            self.assertIn('--require-vm-packages', pair[0][1])
            self.assertIn(str(package_root/'fixtures'), pair[0][1])
            for platform in ('linux', 'macos'):
                for qualification in ('daily', 'continuation-linux'):
                    regex = '^(one|two with spaces)$'
                    calls = execute(shell, 'Complete instrumented build and selected runtime scope',
                        QA_PROFILE='daily' if qualification=='daily' else 'full',
                        QA_PLATFORM=platform, QA_QUALIFICATION=qualification,
                        QA_CONTINUATION_REGEX=regex)
                    self.assertEqual(len(calls), 1)
                    self.assertEqual(calls[0][0], 'asan-run.sh')
                    args = calls[0][1]
                    self.assertIn('components' if qualification=='daily' else 'full', args)
                    self.assertIn(environment['RUNNER_TEMP'] + '/debugasan', args)
                    self.assertEqual(args[args.index('--leaks') + 1], 'off' if platform == 'macos' else 'on')
                    self.assertEqual(args[args.index('--build-leaks') + 1], 'off' if platform == 'macos' else 'on')
                    self.assertEqual(args[-2:] == ['--regex', regex], qualification == 'continuation-linux')
            for regex in ('', '^(one|two with spaces)$'):
                calls = execute(shell, 'Candidate ordinary correctness (Linux donor)',
                    QA_PROFILE='full', QA_ORDINARY_REGEX=regex)
                self.assertEqual(len(calls), 1)
                args = calls[0][1]
                self.assertEqual('--regex' in args, bool(regex))
                if regex: self.assertEqual(args[-2:], ['--regex', regex])

    @unittest.skipUnless(Path('/bin/bash').is_file(), 'Workflow matrix contract requires Bash')
    def test_manual_daily_platform_selection_cannot_narrow_full_scope(self):
        source = self.root/'matrix'; source.mkdir()
        (source/'tools').symlink_to(ROOT/'tools', target_is_directory=True)
        bindir=source/'bin'; bindir.mkdir()
        git=bindir/'git'; git.write_text('#!/bin/sh\nprintf "%s\\n" ' + 'a'*40 + '\n'); git.chmod(0o755)
        output=source/'output'
        environment={**os.environ, 'PATH': str(bindir)+os.pathsep+os.environ['PATH'],
            'GITHUB_OUTPUT': str(output), 'GITHUB_STEP_SUMMARY': str(source/'summary'),
            'GITHUB_REF': 'refs/heads/hotfix', 'GITHUB_EVENT_NAME': 'workflow_dispatch',
            'SANITIZER_DAILY_ACTIVATED': 'false'}

        def execute(scope, platform, success=True, event='workflow_dispatch'):
            output.unlink(missing_ok=True)
            result=subprocess.run(['/bin/bash','-c',self.workflow_block('Select profile and independent platform jobs')],
                cwd=source,env={**environment,'REQUESTED_SCOPE':scope,'DAILY_PLATFORM':platform,'GITHUB_EVENT_NAME':event},
                text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
            self.assertEqual(result.returncode==0,success,result.stdout)
            if not success:
                self.assertFalse(output.exists())
                return
            values=dict(line.split('=',1) for line in output.read_text().splitlines())
            return json.loads(values['matrix'])['include']

        self.assertTrue(all(row['profile']=='daily' for row in execute('','both')))
        for scope in ('full','daily','vm-only'):
            rows=execute(scope,'both')
            self.assertEqual({row['platform'] for row in rows},{'linux','macos'})
            self.assertTrue(all(row['profile']==scope for row in rows))
        for platform in ('linux','macos'):
            rows=execute('daily',platform)
            self.assertEqual([(row['platform'],row['profile']) for row in rows],[(platform,'daily')])
            rows=execute('vm-only',platform)
            self.assertEqual([(row['platform'],row['profile']) for row in rows],[(platform,'vm-only')])
            execute('full',platform,success=False)
            execute('candidate',platform,success=False)
        execute('daily','macos',success=False,event='schedule')

    @unittest.skipUnless(Path('/bin/bash').is_file(), 'Workflow matrix contract requires Bash')
    def test_scheduled_scope_ignores_history_and_changed_inputs(self):
        from datetime import datetime, timezone
        source = self.root/'scheduled'; source.mkdir()
        (source/'tools').symlink_to(ROOT/'tools', target_is_directory=True)
        bindir = source/'bin'; bindir.mkdir()
        git = bindir/'git'
        # Source resolution is allowed; any reintroduced history/diff query fails.
        git.write_text('#!/bin/sh\n[ "$*" = "rev-parse HEAD" ] || exit 37\nprintf "%s\\n" ' + 'a'*40 + '\n')
        git.chmod(0o755)
        for name in ('compiler/native.c', 'CMakeLists.txt', 'AGENTS.md', 'unclassified.input'):
            path = source/name; path.parent.mkdir(exist_ok=True); path.write_text('changed')
        history = source/'.ci-assurance/history.json'; history.parent.mkdir()
        output = source/'output'
        expected = 'daily'
        for previous in (None, 'invalid stale history', json.dumps({'head':'missing','native_configs':{'linux':'old'}})):
            with self.subTest(history=previous):
                if previous is not None: history.write_text(previous)
                result = subprocess.run(['/bin/bash', '-c', self.workflow_block('Select profile and independent platform jobs')],
                    cwd=source, env={**os.environ, 'PATH':str(bindir)+os.pathsep+os.environ['PATH'],
                        'GITHUB_OUTPUT':str(output), 'GITHUB_STEP_SUMMARY':str(source/'summary'),
                        'GITHUB_REF':'refs/heads/master', 'GITHUB_EVENT_NAME':'schedule',
                        'SANITIZER_DAILY_ACTIVATED':'true', 'REQUESTED_SCOPE':'', 'DAILY_PLATFORM':'both'},
                    text=True, capture_output=True)
                self.assertEqual(result.returncode, 0, result.stderr)
                values = dict(line.split('=',1) for line in output.read_text().splitlines())
                rows = json.loads(values['matrix'])['include']
                self.assertEqual(values['profile'], expected)
                self.assertEqual({row['platform'] for row in rows}, {'linux','macos'})
                self.assertTrue(all(row['profile'] == expected and not row.get('affected') for row in rows))

    def mini_project(self):
        source = self.root / 'source with spaces'
        source.mkdir()
        command('git', 'init', '-q', source)
        (source / 'emit.py').write_text('import json,sys\nfrom pathlib import Path\nPath(sys.argv[1]).write_text(json.dumps(sys.argv[2:]))\n')
        cmake = '''cmake_minimum_required(VERSION 3.24)
project(FixtureContract C)
file(WRITE "${CMAKE_BINARY_DIR}/native.c" "int main(void) { return 0; }\n")
add_executable(contract_native "${CMAKE_BINARY_DIR}/native.c")
include(CTest)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
include("@MODULE@")
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
if(WIN32)
 set(suffix ".exe")
endif()
foreach(tool IN ITEMS rxc rxas rxlink)
 file(WRITE "${CMAKE_BINARY_DIR}/bin/${tool}${suffix}" "ordinary producer ${tool}")
endforeach()
foreach(kind IN ITEMS original wrapped)
 set(out "${CMAKE_BINARY_DIR}/${kind}.rxbin")
 set(byproduct "${CMAKE_BINARY_DIR}/${kind}.rxas")
 set(args OUTPUT "${out}" BYPRODUCTS "${byproduct}"
   COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/emit.py" "${out}"
     "space argument" "one;two" "escaped\\;semi" "$<IF:$<BOOL:1>,yes,no>"
   COMMAND "${CMAKE_COMMAND}" -E touch "${byproduct}" VERBATIM)
 # The explicit calls intentionally exercise quoted argument boundaries.
 if(kind STREQUAL "wrapped")
  crexx_add_fixture_command(OUTPUT "${out}" BYPRODUCTS "${byproduct}"
   COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/emit.py" "${out}"
     "space argument" "one;two" "escaped\\;semi" "$<IF:$<BOOL:1>,yes,no>"
   COMMAND "${CMAKE_COMMAND}" -E touch "${byproduct}" VERBATIM)
 else()
  add_custom_command(OUTPUT "${out}" BYPRODUCTS "${byproduct}"
   COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/emit.py" "${out}"
     "space argument" "one;two" "escaped\\;semi" "$<IF:$<BOOL:1>,yes,no>"
   COMMAND "${CMAKE_COMMAND}" -E touch "${byproduct}" VERBATIM)
 endif()
 add_custom_target(${kind} ALL DEPENDS "${out}")
endforeach()
add_custom_target(consumer ALL COMMAND "${CMAKE_COMMAND}" -E touch "${CMAKE_BINARY_DIR}/consumer.txt" DEPENDS wrapped)
set_property(GLOBAL APPEND PROPERTY CREXX_QA_NATIVE_OUTPUTS "${CMAKE_BINARY_DIR}/$<CONFIG>/native")
crexx_finalize_qa_fixtures()
'''.replace('@MODULE@', (ROOT / 'cmake/CrexxQaFixtures.cmake').as_posix())
        (source / 'CMakeLists.txt').write_text(cmake)
        return source

    @unittest.skipUnless(shutil.which('ninja') and shutil.which('git'), 'External fixture mode requires Ninja; other contracts still run')
    def test_cmake_forwarding_and_external_owner_failure(self):
        source = self.mini_project()
        donor, native = self.root / 'ordinary', self.root / 'native'
        multi=self.root/'multi'
        command('cmake','-S',source,'-B',multi,'-G','Ninja Multi-Config')
        self.assertTrue((multi/'qa-native-files-Debug.txt').is_file())
        self.assertTrue((multi/'qa-native-files-Release.txt').is_file())
        self.assertIn('/Debug/contract_native', (multi/'qa-build-targets-Debug.tsv').read_text().replace('.exe',''))
        self.assertIn('/Release/contract_native', (multi/'qa-build-targets-Release.tsv').read_text().replace('.exe',''))
        command('cmake', '-S', source, '-B', donor, '-G', 'Ninja')
        command('cmake', '--build', donor)
        self.assertEqual(json.loads((donor/'original.rxbin').read_text()),
                         json.loads((donor/'wrapped.rxbin').read_text()))
        self.assertEqual(json.loads((donor/'wrapped.rxbin').read_text()),
                         ['space argument', 'one;two', 'escaped\\;semi', 'yes'])
        F.seal(donor)
        command('cmake', '-S', source, '-B', native, '-G', 'Ninja', f'-DCREXX_QA_FIXTURE_TREE={donor}')
        command('cmake', '--build', native)
        self.assertTrue((native/'consumer.txt').exists())
        F.validate(native, artifacts=True)
        self.assertEqual((donor/'wrapped.rxbin').read_bytes(), (native/'wrapped.rxbin').read_bytes())
        (native/'wrapped.rxas').unlink()
        with self.assertRaisesRegex(ValueError, 'owner member'):
            F.validate(native, artifacts=True)
        F.copy_files(native, ['wrapped.rxbin', 'wrapped.rxas'])
        (donor/'wrapped.rxas').write_text('partial donor')
        with self.assertRaisesRegex(ValueError, 'partial or changed'):
            F.copy_files(native, ['wrapped.rxbin', 'wrapped.rxas'])
        self.assertFalse((native/'wrapped.rxbin').exists())
        self.assertFalse((native/'wrapped.rxas').exists())
        (native/'consumer.txt').unlink()
        command('cmake', '--build', native, success=False)
        self.assertFalse((native/'consumer.txt').exists())
        (source/'emit.py').write_text('changed producer input')
        with self.assertRaisesRegex(ValueError, 'mismatch'):
            F.validate(native)

    def test_external_seed_fixtures_use_the_bootstrap_assembler(self):
        source = self.root / 'seed'
        source.mkdir()
        build = self.root / 'consumer'
        (source / 'tool.c').write_text('int main(void) { return 0; }\n')
        (source / 'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(SeedFixtures C)
include("@HELPER@")
add_executable(rxas-boot tool.c)
add_executable(rxas tool.c)
set(CREXX_BOOTSTRAP_PRODUCERS ON)
crexx_add_fixture_command(OUTPUT explicit.rxbin
  COMMAND rxas explicit DEPENDS rxas VERBATIM)
crexx_add_fixture_command(OUTPUT implicit.rxbin
  COMMAND $<TARGET_FILE:rxas> implicit VERBATIM)
add_custom_target(seed_images DEPENDS explicit.rxbin implicit.rxbin)
# A dependency from either seed back to the final assembler is a cycle.
add_dependencies(rxas seed_images)
'''.replace('@HELPER@', (ROOT / 'cmake/CrexxQaFixtures.cmake').as_posix()))
        command('cmake', '-S', source, '-B', build, '-G', 'Ninja',
                f'-DCREXX_QA_FIXTURE_TREE={self.root / "donor"}')
        for image in ('explicit.rxbin', 'implicit.rxbin'):
            graph = command('ninja', '-C', build, '-t', 'query', image).stdout
            self.assertIn('rxas-boot', graph)

    def test_fixture_outputs_reject_outside_build_tree(self):
        source = self.root / 'containment-source'; source.mkdir()
        build = self.root / 'containment-build'
        (source / 'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(Containment NONE)
include("@HELPER@")
crexx_add_fixture_command(OUTPUT "${TEST_OUTPUT}"
  COMMAND "${CMAKE_COMMAND}" -E touch "${TEST_OUTPUT}" VERBATIM)
'''.replace('@HELPER@', (ROOT / 'cmake/CrexxQaFixtures.cmake').as_posix()))
        command('cmake', '-S', source, '-B', build, '-G', 'Ninja',
                f'-DTEST_OUTPUT={build / "owned.rxbin"}')
        outside = [self.root / 'outside.rxbin',
                   self.root / 'containment-build-sibling' / 'outside.rxbin']
        if os.name == 'nt':
            other_drive = 'Y:' if self.root.drive.upper() == 'Z:' else 'Z:'
            outside.append(Path(other_drive + '/outside.rxbin'))
        for output in outside:
            with self.subTest(output=output):
                result = command('cmake', '-S', source, '-B', build,
                                 f'-DTEST_OUTPUT={output}', success=False)
                self.assertIn('QA fixture must belong to the build tree', result.stdout)

    def test_runtime_paths_reject_ordinary_vm_and_provider_routes(self):
        native=self.root/'native'; donor=self.root/'ordinary'
        for tree in (native,donor):
            (tree/'bin').mkdir(parents=True)
            (tree/'bin/rxvm').write_text('native entry')
            (tree/'image.rxbin').write_text('owned image')
        with patch.object(F,'donor',return_value=(donor,{})), patch.dict(os.environ,{'CREXX_HOME':'','CREXX_PROVIDER_PATH':''}):
            F.runtime_paths(native,native/'bin/rxvm',[native/'image.rxbin',native/'bin'])
            with self.assertRaisesRegex(ValueError,'ordinary donor'):
                F.runtime_paths(native,donor/'bin/rxvm',[native/'image.rxbin'])
            for variable in ('CREXX_HOME','CREXX_PROVIDER_PATH'):
                with patch.dict(os.environ,{variable:str(donor/'bin')}):
                    with self.assertRaisesRegex(ValueError,'ordinary donor'):
                        F.runtime_paths(native,native/'bin/rxvm',[native/'image.rxbin'])
            with self.assertRaisesRegex(ValueError,'outside its instrumented tree'):
                F.runtime_paths(native,Path(sys.executable),[native/'image.rxbin'])

    @unittest.skipUnless(shutil.which('ninja') and shutil.which('git'), 'Cold native planning fixture requires Ninja and Git')
    @patch.object(P,'MEMORY_TESTS',frozenset({'future_native_contract'}))
    def test_cold_and_warm_native_preparation_match(self):
        source=self.root/'cold-source'; source.mkdir(); command('git','init','-q',source)
        build=self.root/'cold-build'
        (source/'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(ColdNative C)
enable_testing()
include("@HELPER@")
foreach(name rxc rxas rxlink rxvm rxbvm rxtvm crexx library classlib rxfnsc rxfnsg)
 add_custom_target(${name})
endforeach()
file(WRITE "${CMAKE_BINARY_DIR}/host.c" "int main(void) { return 0; }\\n")
add_executable(owned_host "${CMAKE_BINARY_DIR}/host.c")
add_test(NAME future_native_contract COMMAND owned_host)
set_tests_properties(future_native_contract PROPERTIES CREXX_PREP_TARGETS owned_host)
crexx_finalize_qa_fixtures()
'''.replace('@HELPER@',(ROOT/'cmake/CrexxQaFixtures.cmake').as_posix()))
        command('cmake','-S',source,'-B',build,'-G','Ninja')
        definitions,_=P.ctest_inventory(['--test-dir',str(build)])
        cold_test=next(t for t in definitions['tests'] if t['name']=='future_native_contract')
        self.assertFalse(cold_test.get('command'))
        cold=P.preparation_plan(build,'daily')
        command('cmake','--build',build,'--target','owned_host')
        definitions,_=P.ctest_inventory(['--test-dir',str(build)])
        warm_test=next(t for t in definitions['tests'] if t['name']=='future_native_contract')
        self.assertTrue(warm_test.get('command'))
        self.assertEqual(cold,P.preparation_plan(build,'daily'))

    def test_selected_preparation_fails_unknown_owner_and_retains_native_children(self):
        build=self.root/'prepared'; build.mkdir()
        baseline=('rxc','rxas','rxlink','rxvm','rxbvm','rxtvm','crexx','library','classlib','rxfnsc','rxfnsg')
        registry=[name+'\tUTILITY\t' for name in baseline]
        registry.extend(['owned_host\tEXECUTABLE\t'+str(build/'host'),
                         'ordinary_image\tUTILITY\t', 'unused_weekly_image\tUTILITY\t',
                         'implicit_provider\tMODULE_LIBRARY\t'+str(build/'provider.rxplugin')])
        (build/'qa-build-targets.tsv').write_text('\n'.join(registry)+'\n')
        tests=[{'name':'host','command':[str(build/'host')], 'properties':[{'name':'CREXX_PREP_TARGETS','value':'owned_host'}]},
               {'name':'wrapper','command':['cmake','-P','runtime.cmake'], 'properties':[
                   {'name':'CREXX_PREP_TARGETS','value':'unused_weekly_image'},
                   {'name':'CREXX_DAILY_PREP_TARGETS','value':'ordinary_image;rxvm'}]},
               {'name':'qa_control','command':['python','contract.py'], 'properties':[
                   {'name':'CREXX_PREP_NONE','value':True}]}]
        with patch.object(P,'ctest_inventory',return_value=({'tests':tests},set(t['name'] for t in tests))), patch.object(F,'identity',return_value={'source':'same'}), patch.object(P,'fixture_tools',return_value=F), patch.object(P,'MEMORY_TESTS',frozenset({'host','wrapper','qa_control','future_wrapper'})):
            value=P.preparation_plan(build,'daily')
            self.assertIn('owned_host',value['targets'])
            self.assertIn('ordinary_image',value['targets'])
            self.assertIn('implicit_provider',value['targets'])
            self.assertNotIn('unused_weekly_image',value['targets'])
            self.assertFalse(set(value['targets']) & {'all','ALL','qa-prep'})
            tests[0].pop('command')
            self.assertEqual(value,P.preparation_plan(build,'daily'))
            tests[0]['command']=[str(build/'host')]
            tests[0]['properties']=[]
            with self.assertRaisesRegex(ValueError,'host'):P.preparation_plan(build,'daily')
            tests[0]['properties']=[{'name':'CREXX_PREP_TARGETS','value':'owned_host'}]
            tests.append({'name':'future_wrapper','command':['cmake','-P','new.cmake'],'properties':[]})
            with self.assertRaisesRegex(ValueError,'future_wrapper'):P.preparation_plan(build,'daily')
            tests.pop()
            tests[2]['properties'][0]['value']='FALSE'
            with self.assertRaisesRegex(ValueError,'qa_control'):P.preparation_plan(build,'daily')
            tests[2]['properties'][0]['value']=True
            tests[1]['properties'][1]['value']='missing_fixture_target'
            with self.assertRaisesRegex(ValueError,'missing_fixture_target'):P.preparation_plan(build,'daily')

    @unittest.skipUnless(shutil.which('git'), 'Source-identity contracts require Git')
    def test_test_consumed_docs_and_changed_input_identity(self):
        source = self.root/'src'; source.mkdir(); command('git', 'init', '-q', source)
        (source/'sample.c').write_text('a')
        (source/'docs').mkdir(); document=source/'docs'/'oracle.md'; document.write_text('one')
        ordinary, result = F.source_identity(source, False), F.source_identity(source)
        document.write_text('two')
        self.assertEqual(ordinary, F.source_identity(source, False))
        self.assertNotEqual(result, F.source_identity(source))
        (source/'__pycache__').mkdir(); (source/'__pycache__/ignored.pyc').write_bytes(b'cache')
        hints = F.changed_git_paths(source, include_docs=False, limit=1)
        self.assertEqual(hints, {'count': 1, 'paths': ['sample.c'], 'truncated': False})
        (source/'second.c').write_text('second')
        hints = F.changed_git_paths(source, include_docs=False, limit=1)
        self.assertEqual(hints['count'], 2)
        self.assertTrue(hints['truncated'])

    @unittest.skipUnless(shutil.which('git'), 'Source-identity contracts require Git')
    def test_donor_actual_dependency_and_configuration_drift(self):
        source=self.root/'src'; source.mkdir(); command('git','init','-q',source)
        (source/'source.crexx').write_text('source')
        dependency=self.root/'dependency'; dependency.mkdir(); command('git','init','-q',dependency)
        (dependency/'provider.c').write_text('dependency')
        command('git','-C',dependency,'add','provider.c')
        command('git','-C',dependency,'-c','user.name=Fixture','-c','user.email=fixture@example.invalid','commit','-qm','fixture')
        donor=self.root/'ordinary'; native=self.root/'native'
        common={'CMAKE_HOME_DIRECTORY':str(source),'DSLSH_SOURCE_DIR':str(dependency),'CMAKE_BUILD_TYPE':'Debug',
                'CREXX_BUILD_RESEARCH_COMPILERS':'OFF'}
        for build in (donor,native):
            (build/'bin').mkdir(parents=True)
            for name in ('rxc','rxas','rxlink'):
                (build/'bin'/(name+('.exe' if os.name=='nt' else ''))).write_text('owned test producer')
            (build/'qa-fixture-files.txt').write_text('case.rxbin\n')
            (build/'case.rxbin').write_text('owned fixture')
        F.json_write(donor/F.CONFIG,common)
        F.json_write(native/F.CONFIG,{**common,'CREXX_QA_FIXTURE_TREE':str(donor)})
        F.seal(donor); F.validate(native)
        F.json_write(native/F.CONFIG,{**common,'CREXX_QA_FIXTURE_TREE':str(donor),'CMAKE_C_FLAGS':'-DCHANGED=1'})
        with self.assertRaisesRegex(ValueError,'configuration keys=CMAKE_C_FLAGS'): F.validate(native)
        F.json_write(native/F.CONFIG,{**common,'CREXX_QA_FIXTURE_TREE':str(donor),
                                     'CREXX_BUILD_RESEARCH_COMPILERS':'ON'})
        with self.assertRaisesRegex(ValueError,'configuration keys=CREXX_BUILD_RESEARCH_COMPILERS'): F.validate(native)
        F.json_write(native/F.CONFIG,{**common,'CREXX_QA_FIXTURE_TREE':str(donor)})
        (dependency/'provider.c').write_text('moving dependency branch changed contents')
        with self.assertRaisesRegex(ValueError,'dependency DSLSH_SOURCE_DIR fields=contents paths=.*provider.c'): F.validate(native)
        (dependency/'provider.c').write_text('dependency')
        (source/'source.crexx').write_text('changed source')
        with self.assertRaisesRegex(ValueError,'components=source; source paths=.*source.crexx'): F.validate(native)

    @unittest.skipUnless(sys.platform in ('linux','darwin') and shutil.which('cc'), 'Maintained native closure hosts require a C compiler')
    def test_native_provider_own_flags_and_product_entrypoint(self):
        build=self.root/'native'; (build/'bin').mkdir(parents=True)
        source=build/'native.c'; source.write_text('int main(void){return 0;}\n')
        obj=build/'native.o'; executable=build/'bin'/'rxbvm'
        cc=shutil.which('cc')
        args=[cc,'-fsanitize=address','-c',str(source),'-o',str(obj)]
        for invocation in (args,[cc,'-fsanitize=address',str(obj),'-o',str(executable)]):
            probe=subprocess.run(invocation,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
            if probe.returncode:
                if os.environ.get('CREXX_QA_REQUIRE_ASAN')=='TRUE':
                    self.fail(probe.stdout[-12000:])
                self.skipTest('Host compiler lacks the ASan facility required for this control fixture')
        for name in ('crexx_native_cflags','crexx_native_ldflags'):
            (build/'bin'/name).write_text('-fsanitize=address')
        products=[]
        for name in ('rxc','rxas','rxlink','rxvm','rxbvm','rxtvm','crexx'):
            target=build/'bin'/name
            if target!=executable: shutil.copyfile(executable,target)
            products.append(str(target))
        F.json_write(build/F.CONFIG,{'CMAKE_BUILD_TYPE':'Debug','CMAKE_C_FLAGS':'-fsanitize=address',
                                    'CMAKE_SYSTEM_NAME':'Darwin' if sys.platform=='darwin' else 'Linux'})
        F.json_write(build/'compile_commands.json',[{'file':str(source),'directory':str(build),'arguments':args}])
        (build/'qa-native-files.txt').write_text('\n'.join(products))
        child=build/'child-program'; shutil.copyfile(executable,child)
        self.assertIn(child,F.owned_native_files(build))
        self.assertNotIn(obj,F.owned_native_files(build))
        F.native_closure(build)
        nested=build/'sdk'; nested.mkdir()
        F.json_write(nested/'compile_commands.json',[{'file':str(nested/'provider.c'),'directory':str(build),
                     'arguments':[cc,'-c',str(source),'-o',str(obj)]}])
        with self.assertRaisesRegex(ValueError,'source lacks effective ASan'):
            F.native_closure(build)
        (nested/'compile_commands.json').unlink()
        (build/'bin/rxvm').write_text('wrong ordinary product entrypoint')
        with self.assertRaisesRegex(ValueError,'product rxvm'):
            F.native_closure(build)

    def test_shared_cache_identity_unowned_link_and_failure(self):
        # Required names must use the same host spelling as manifest publication.
        manifest={'cases':{'sample':{'providers':[{'filename':'provider.crexx'}]}}}
        for path_type in (PurePosixPath, PureWindowsPath):
            root=path_type('prepared')
            products=[root / mode / 'sample' / (name + suffix)
                      for mode in ('noopt', 'opt') for name in ('program', 'provider')
                      for suffix in ('.rxas', '.rxbin')]
            published={str(path.relative_to(root)) for path in products}
            with patch.object(C, 'Path', path_type):
                self.assertEqual(C.ContractFixture.required_artifacts(manifest), published)
        bindir=self.root/'bin'; bindir.mkdir()
        for name in ('rxc', 'rxas', 'rxlink', 'rxvm', 'library.rxbin', 'classlib.rxbin', 'rxfnsc.rxbin'):
            suffix='.exe' if os.name=='nt' and '.' not in name else ''
            (bindir/(name+suffix)).write_text(name)
        contract=self.root/'contract.py'; contract.write_text('oracle')
        cache=self.root/'cache'; calls=[]
        def native(argv, cwd, **kwargs):
            name=Path(argv[0]).stem; calls.append(name)
            if name=='rxc':
                if kwargs.get('expected')==2: return b'RXC-LC-01.1'
                Path(str(argv[argv.index('-o')+1])+'.rxas').write_text('assembly')
            elif name in ('rxas', 'rxlink'):
                Path(argv[argv.index('-o')+1]).write_text('linked' if name=='rxlink' else 'bytecode')
            return b'okay\r\n' if name=='rxvm' else b''
        def exercise(prepare=False, linked=False):
            with C.ContractFixture(bindir, cache, [contract], prepare=prepare) as value:
                value.case('sample', 'source', expected='okay\n', linked=linked)
                value.invalid('bad', 'bad input', '01.1')
        with patch.object(C, 'run', side_effect=native):
            exercise(prepare=True)
            self.assertEqual(calls.count('rxc'), 3)
            self.assertEqual(calls.count('rxas'), 2)
            self.assertNotIn('rxlink', calls)
            image=cache/'prepared/opt/sample/program_image.rxbin'
            image.write_text('unowned interrupted image')
            exercise(linked=True)
            self.assertEqual(image.read_text(), 'linked')
            self.assertEqual(calls.count('rxlink'), 1)
            exercise(linked=True)
            self.assertEqual(calls.count('rxlink'), 1)
            image.unlink()
            exercise(prepare=True)
            with patch.object(C.ContractFixture, 'publish_manifest', side_effect=OSError('interrupted')):
                with self.assertRaises(OSError): exercise(linked=True)
            self.assertFalse(image.exists())
            exercise(prepare=True)
            exercise(linked=True)
            (bindir/('rxc.exe' if os.name=='nt' else 'rxc')).write_text('changed native producer')
            with self.assertRaisesRegex(AssertionError, 'Missing/stale'): exercise()

    def test_interprocess_preparation_lock(self):
        script=self.root/'lock.py'
        script.write_text("""import importlib.util, pathlib, sys, time
spec=importlib.util.spec_from_file_location('contract',sys.argv[1]); m=importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
with m.locked(pathlib.Path(sys.argv[2])):
 with open(sys.argv[3],'a') as f: f.write('enter\\n'); f.flush()
 time.sleep(.15)
 with open(sys.argv[3],'a') as f: f.write('exit\\n'); f.flush()
""")
        argv=[sys.executable, str(script), str(ROOT/'compiler/tests/contract_fixture.py'),
              str(self.root/'lock'), str(self.root/'events')]
        processes=[subprocess.Popen(argv, stdout=subprocess.PIPE, stderr=subprocess.PIPE) for _ in range(2)]
        for process in processes:
            out,err=process.communicate()
            self.assertEqual(process.returncode, 0, err.decode())
        self.assertEqual((self.root/'events').read_text().splitlines(), ['enter','exit','enter','exit'])

    @unittest.skipUnless(shutil.which('git'), 'Source-identity contracts require Git')
    def test_reuse_key_relocation_history_metadata_and_boundaries(self):
        roots=[]
        for index in (1, 2):
            source=self.root/f'source{index}'; source.mkdir(); command('git', 'init', '-q', source)
            (source/'contract.c').write_text('same source')
            build=self.root/f'build{index}'; build.mkdir()
            F.json_write(build/F.CONFIG, {'CMAKE_HOME_DIRECTORY':str(source), 'CMAKE_BUILD_TYPE':'Debug',
                'CMAKE_SYSTEM_NAME':'Linux', 'CMAKE_C_FLAGS':'-fsanitize=address',
                'CMAKE_C_COMPILER':sys.executable, 'CREXX_BUILD_TIMESTAMP':str(index),
                'CREXX_BUILD_COMMIT':str(index)*40, 'CREXX_BUILD_DIRTY':str(index),
                'CREXX_VERSION':'1.0+local.g'+str(index), 'CREXX_VERSION_CORE':'1.0',
                'CREXX_VERSION_OVERRIDE':'', 'CREXX_QA_FIXTURE_TREE':'',
                'CREXX_VERSION_FILE_PATH':str(build/'VERSION')})
            roots.append(build)
        environment={'ASAN_OPTIONS':'detect_leaks=1','LSAN_OPTIONS':'',
                     'CREXX_QA_BUILD_LEAKS':'on','CREXX_QA_PHASE':'full'}
        a,b=roots
        key=P.canonical_input(a, 'full', environment)
        self.assertEqual(key, P.canonical_input(b, 'full', environment))
        self.assertEqual(key, P.canonical_input(b, 'weekly', environment))
        self.assertNotEqual(key, P.canonical_input(b, 'daily', environment))
        with patch.dict(os.environ, CREXX_QA_PACKAGE_DIGESTS='{"fixtures":"a"}'):
            packaged = P.canonical_input(b, 'components', environment)
        with patch.dict(os.environ, CREXX_QA_PACKAGE_DIGESTS='{"fixtures":"b"}'):
            self.assertNotEqual(packaged, P.canonical_input(b, 'components', environment))
            self.assertEqual(key, P.canonical_input(b, 'full', environment))
        config=F.json_read(b/F.CONFIG)
        for field,value in [('CMAKE_C_FLAGS','-fsanitize=address -DCHANGED=1'),
                            ('CREXX_VERSION_OVERRIDE','2.0'), ('CREXX_QA_FIXTURE_TREE',str(self.root/'donor'))]:
            F.json_write(b/F.CONFIG, {**config,field:value})
            self.assertNotEqual(key, P.canonical_input(b, 'full', environment), field)
        F.json_write(b/F.CONFIG, config)
        with patch.object(P.platform, 'machine', return_value='other-architecture'):
            self.assertNotEqual(key, P.canonical_input(b, 'full', environment))
        self.assertNotEqual(key, P.canonical_input(b, 'full', {**environment,'ASAN_OPTIONS':'detect_leaks=0'}))
        restored=[]
        pretty={**environment,'CREXX_QA_AFFECTED_TESTS':json.dumps(list(reversed(restored)),indent=2)}
        with patch.dict(os.environ,pretty):
            direct=P.canonical_input(a,'daily')
            self.assertEqual(direct,P.canonical_input(a,'daily',{**environment,'CREXX_QA_AFFECTED_TESTS':json.dumps(restored)}))
            cli=command(sys.executable,ROOT/'tools/sanitizer-policy.py','key','--build-dir',a,'--profile','daily').stdout.strip()
            self.assertEqual(cli,direct)
            output=self.root/'inventory.json'
            with patch.object(P,'ctest_inventory',return_value=({'tests':[{'name':'future_test','properties':[]}]},{'future_test'})), patch.object(P,'MEMORY_TESTS',frozenset({'future_test'})), patch.object(P,'MEMORY_REGRESSIONS',{'synthetic':['future_test']}), patch.object(P,'MEMORY_REQUIRED',frozenset({'future_test'})):
                P.inventory(a,'daily',[],output)
            self.assertEqual(F.json_read(output)['reusable_input_key'],cli)
        with patch.dict(os.environ,{**environment,'CREXX_QA_AFFECTED_TESTS':''}):
            self.assertEqual(P.canonical_input(a,'daily'),P.canonical_input(a,'daily',{**environment,'CREXX_QA_AFFECTED_TESTS':'[]'}))

    @unittest.skipIf(os.name=='nt', 'The maintained shell runner is exercised on Linux and Apple')
    def test_runner_failed_post_audit_cannot_publish(self):
        bindir=self.root/'commands'; bindir.mkdir()
        shim="#!"+sys.executable+"\n"+r"""import json,os,pathlib,sys
root=pathlib.Path(os.environ['QA_MOCK_ROOT']); name=pathlib.Path(sys.argv[0]).name; args=sys.argv[1:]
if name=='cmake': raise SystemExit(0)
if name=='ctest':
 (root/'executed').touch(); pathlib.Path(args[args.index('--output-junit')+1]).write_text('<testsuite><testcase name="one"/></testsuite>'); raise SystemExit(0)
script=pathlib.Path(args[0]).name; operation=args[1]
if script=='sanitizer-fixtures.py':
 if operation=='native':
  count=root/'audits'; value=int(count.read_text())+1 if count.exists() else 1; count.write_text(str(value)); raise SystemExit(0 if value==1 else 23)
 raise SystemExit(0)
if operation=='include': raise SystemExit(0)
if operation=='inventory': pathlib.Path(args[args.index('--output')+1]).write_text('{}'); raise SystemExit(0)
if operation=='complete': (root/'unexpected-complete').touch(); raise SystemExit(0)
raise SystemExit('unexpected control command')
"""
        for name in ('python3','cmake','ctest'):
            path=bindir/name; path.write_text(shim); path.chmod(0o755)
        environment={**os.environ,'PATH':str(bindir)+os.pathsep+os.environ.get('PATH',''), 'QA_MOCK_ROOT':str(self.root)}
        result=subprocess.run([str(ROOT/'tools/asan-run.sh'),'--build-dir',str(self.root/'build'),
                               '--log-root',str(self.root/'logs'),'--phase','full','--profile','full',
                               '--leaks','on','--build-leaks','on','--no-live-tail'],
                              env=environment,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
        self.assertNotEqual(result.returncode,0,result.stdout)
        self.assertEqual((self.root/'audits').read_text(),'2',result.stdout)
        self.assertTrue((self.root/'executed').exists())
        self.assertFalse((self.root/'unexpected-complete').exists())
        self.assertEqual(list((self.root/'logs').glob('*/result.json')),[])

    def test_late_sanitizer_diagnostic_cannot_be_masked_by_success_text(self):
        source=self.root/'late-exit-source'; source.mkdir()
        build=self.root/'late-exit-build'
        (source/'late.py').write_text('import sys\nprint("SUSTAINED_VM|failures=0", flush=True)\nprint("==123==ERROR: LeakSanitizer: detected memory leaks", file=sys.stderr, flush=True)\nsys.exit(9)\n')
        (source/'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(LateExit NONE)
enable_testing()
add_test(NAME late COMMAND "@PYTHON@" "${CMAKE_CURRENT_SOURCE_DIR}/late.py")
if(SEMANTIC_REGEX)
 set_tests_properties(late PROPERTIES PASS_REGULAR_EXPRESSION "SUSTAINED_VM[|]failures=0")
endif()
set_tests_properties(late PROPERTIES FAIL_REGULAR_EXPRESSION "OWNING_FAILURE_ORACLE")
include("@HELPER@")
crexx_apply_sanitizer_failure_guards()
'''.replace('@PYTHON@',Path(sys.executable).as_posix()).replace('@HELPER@',(ROOT/'cmake/CrexxQaFixtures.cmake').as_posix()))
        command('cmake','-S',source,'-B',build,'-G','Ninja','-DSEMANTIC_REGEX=OFF')
        junit=build/'ctest.xml'
        command('ctest','--test-dir',build,'--output-junit',junit,success=False)
        # Existing semantic PASS expressions intentionally remain; the central
        # completion check must reject their otherwise green late diagnostic.
        command('cmake','-S',source,'-B',build,'-DSEMANTIC_REGEX=ON')
        command('ctest','--test-dir',build,'--output-junit',junit)
        identity={'preparation':'original-producers','native_products':{}}
        selection=build/'selection.json'; result=build/'result.json'
        F.json_write(selection,{'identity':identity,'selected':['late']})
        with patch.object(F,'validate'), patch.object(P,'fixture_tools',return_value=F), patch.object(P,'result_identity',return_value=identity):
            with self.assertRaisesRegex(ValueError,'sanitizer diagnostic in CTest output: late'):
                P.complete(build,selection,junit,result)
            for fatal in ('==123==LeakSanitizer has encountered a fatal error',
                          'AddressSanitizer: CHECK failed: internal condition'):
                junit.write_text('<testsuite><testcase name="late"><system-out>'+fatal+'</system-out></testcase></testsuite>')
                with self.assertRaisesRegex(ValueError,'sanitizer diagnostic in CTest output: late'):
                    P.complete(build,selection,junit,result)
        self.assertFalse(result.exists())
        command('cmake','-S',source,'-B',build,'-DCMAKE_C_FLAGS=-fsanitize=address')
        definitions,_=P.ctest_inventory(['--test-dir',str(build)])
        properties={item['name']:item['value'] for item in definitions['tests'][0]['properties']}
        self.assertIn('OWNING_FAILURE_ORACLE',properties['FAIL_REGULAR_EXPRESSION'])
        command('ctest','--test-dir',build,'--output-junit',junit,success=False)

    def test_complete_scope_rejects_false_broad(self):
        build=self.root/'build'; build.mkdir()
        names=['one', 'two']
        identity={'preparation':'original-producers',
                  'configuration':{'CMAKE_SYSTEM_NAME':'Linux', 'CMAKE_BUILD_TYPE':'Debug',
                                   'CMAKE_C_FLAGS':'-fsanitize=address'},
                  'execution':{'ASAN_OPTIONS':'detect_leaks=1', 'LSAN_OPTIONS':'',
                               'CREXX_QA_BUILD_LEAKS':'on', 'CREXX_QA_PHASE':'full'}}
        selection=build/'selection.json'; junit=build/'ctest.xml'; result=build/'result.json'
        def execute(value, selected=names, xml=None, after=None, profile='full', preparation='prepared'):
            F.json_write(selection, {'profile':profile, 'universe':names, 'selected':selected,
                                     'profile_selected':names, 'identity':value, 'selected_definitions':[], 'daily_preparation':preparation})
            junit.write_text(xml or '<testsuite><testcase name="one"/><testcase name="two"/></testsuite>')
            result.unlink(missing_ok=True)
            with patch.object(P, 'result_identity', return_value=after or value), patch.object(P, 'profile_names', return_value=set(names)), patch.object(F, 'validate'), patch.object(P, 'fixture_tools', return_value=F), patch.object(P, 'preparation_plan', return_value='prepared'):
                P.complete(build, selection, junit, result)
            return F.json_read(result)['scope']
        self.assertEqual(execute(identity), 'broad')
        self.assertEqual(execute(identity,profile='daily'),'daily')
        self.assertEqual(execute(identity,profile='components'),'components')
        with self.assertRaisesRegex(ValueError, 'exact completed selected prerequisite'):
            execute(identity, profile='daily', preparation=None)
        self.assertEqual(execute(identity,['one'],'<testsuite><testcase name="one"/></testsuite>',profile='daily'),'focused')
        original={**identity,'native_products':{'original':'same'}}
        self.assertEqual(execute(original,after={**identity,'native_products':{'original':'same','new':'owned'}}),'broad')
        with self.assertRaisesRegex(ValueError,'native inputs changed'):
            execute(original,after={**identity,'native_products':{'original':'changed'}})
        self.assertFalse(result.exists())
        with self.assertRaisesRegex(ValueError, 'configuration keys=CMAKE_C_FLAGS'):
            execute(identity, after={**identity, 'configuration':{**identity['configuration'], 'CMAKE_C_FLAGS':'changed'}})
        self.assertFalse(result.exists())
        for change in ('ordinary', 'leaks', 'build-leaks', 'phase', 'external', 'unsafe'):
            value=json.loads(json.dumps(identity))
            if change=='ordinary': value['configuration']['CMAKE_C_FLAGS']=''
            elif change=='leaks': value['execution']['ASAN_OPTIONS']='detect_leaks=0'
            elif change=='build-leaks': value['execution']['CREXX_QA_BUILD_LEAKS']='off'
            elif change=='phase': value['execution']['CREXX_QA_PHASE']='ctest'
            elif change=='external': value['preparation']='external-ordinary-fixtures'
            else: value['execution']['ASAN_OPTIONS']+=':halt_on_error=0'
            self.assertEqual(execute(value), 'focused', change)
        self.assertEqual(execute(identity, ['one'], '<testsuite><testcase name="one"/></testsuite>'), 'focused')
        for xml in ('<testsuite/>', '<testsuite><testcase name="one"/><testcase name="two"><skipped/></testcase></testsuite>'):
            with self.assertRaises(ValueError): execute(identity, xml=xml)


if __name__ == '__main__':
    unittest.main()
