'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const {dirname, join, resolve} = require('node:path');
const {execFileSync} = require('node:child_process');
const F = require('../../tools/sanitizer-fixtures.cjs');
const P = require('../../tools/sanitizer-policy.cjs');

function scratch(t) {
    const root = fs.mkdtempSync(join(os.tmpdir(), 'crexx-sanitizer-check-'));
    t.after(() => fs.rmSync(root, {recursive: true}));
    return fs.realpathSync(root);
}
function put(path, content) {
    fs.mkdirSync(dirname(path), {recursive: true});
    fs.writeFileSync(path, content);
}

test('QA inventory visits both Level B configurations exactly once', t => {
    const work = scratch(t);
    const fixture = resolve(__dirname, '../../cmake/CrexxQaFixtures.cmake').replaceAll('\\', '/');
    put(join(work, 'CMakeLists.txt'), `cmake_minimum_required(VERSION 3.24)
project(qa_registry NONE)
include("${fixture}")
crexx_add_staged_subdirectory(compilers/levelb "\${CMAKE_BINARY_DIR}/stage1-levelb")
add_subdirectory(compilers)
_crexx_qa_native_outputs("\${CMAKE_SOURCE_DIR}")
get_property(rows GLOBAL PROPERTY CREXX_QA_BUILD_TARGETS)
string(JOIN "\\n" entries \${rows})
file(WRITE "\${CMAKE_BINARY_DIR}/inventory" "\${entries}\\n")
`);
    // Exercise the production product edge with two minimal target owners.
    put(join(work, 'compilers/CMakeLists.txt'), fs.readFileSync(resolve(__dirname, '../../langtools/compilers/CMakeLists.txt')));
    for (const name of ['common', 'levelc']) put(join(work, 'compilers', name, 'CMakeLists.txt'), '');
    put(join(work, 'compilers/levelb/CMakeLists.txt'), `if(CMAKE_CURRENT_BINARY_DIR MATCHES "stage1-levelb$")
  add_custom_target(seed)
else()
  add_custom_target(product)
endif()
`);
    const build = join(work, 'build');
    execFileSync('cmake', ['-G', 'Ninja', '-S', work, '-B', build]);
    const names = fs.readFileSync(join(build, 'inventory'), 'utf8').trim().split(/\r?\n/).map(row => row.split('\t')[0]);
    assert.deepEqual(names.sort(), ['product', 'seed']);
});

test('real CTest, JUnit and runner lifecycle preserves focused scope', {skip: process.platform === 'win32'}, t => {
    const build = scratch(t);
    F.jsonWrite(join(build, F.CONFIG), {CMAKE_HOME_DIRECTORY: resolve(__dirname, '../../assembler'),
        CMAKE_BINARY_DIR: build, CMAKE_BUILD_TYPE: 'Debug', CMAKE_SYSTEM_NAME: os.type()});
    put(join(build, 'CTestTestfile.cmake'), 'add_test("san_policy_smoke" "cmake" "-E" "echo" "fixture ran")\n');
    const command = [resolve(__dirname, '../../tools/asan-run.sh'), '--build-dir', build,
        '--phase', 'ctest', '--regex', '^san_policy_smoke$', '--test-jobs', '1', '--no-live-tail'];
    execFileSync(command[0], command.slice(1), {env: {...process.env, CREXX_NATIVE_QA: 'ON'}});
    const result = F.jsonRead(join(build, 'asan-logs/latest/result.json'));
    assert.equal(result.scope, 'focused');
    assert.deepEqual(result.selected, ['san_policy_smoke']);
    assert.equal(result.executed, 1);
    fs.appendFileSync(join(build, 'CTestTestfile.cmake'),
        'set_tests_properties("san_policy_smoke" PROPERTIES TIMEOUT 30)\n');
    assert.throws(() => execFileSync(command[0], command.slice(1), {
        env: {...process.env, CREXX_NATIVE_QA: 'ON'}, stdio: 'pipe'}), error =>
        (error.stdout + error.stderr).includes('positive CTest deadlines'));
});

test('fixture groups must have a current seal and exact bytes before any copy is visible', t => {
    const work = scratch(t), donor = join(work, 'ordinary'), runtime = join(work, 'runtime');
    const files = ['sample.rxbin', 'paired/sample.rxas'];
    for (const dir of [donor, runtime]) {
        F.jsonWrite(join(dir, F.CONFIG), {CMAKE_HOME_DIRECTORY: resolve(__dirname, '../../assembler'),
            CMAKE_BINARY_DIR: dir, CMAKE_BUILD_TYPE: 'Debug', CMAKE_C_FLAGS: dir === runtime ?
                '-fsanitize=address -fno-omit-frame-pointer' : '', CREXX_QA_FIXTURE_TREE: dir === runtime ? donor : ''});
        put(join(dir, 'qa-fixture-files.txt'), files.join('\n') + '\n');
    }
    for (const tool of ['rxc', 'rxas', 'rxlink']) put(join(donor, 'bin', tool + (process.platform === 'win32' ? '.exe' : '')), tool);
    for (const name of files) put(join(donor, name), name);
    F.seal(donor);
    assert.throws(() => F.copyFiles(runtime, files), /validated-donor/);
    F.validate(runtime);
    F.copyFiles(runtime, files);
    F.validate(runtime, true);
    assert.throws(() => F.runtimePaths(runtime, join(donor, files[0]), []), /ordinary donor/);
    assert.throws(() => F.copyFiles(runtime, ['../other.rxbin']), /unaudited/);
    assert.throws(() => F.copyFiles(runtime, ['bin/rxc']), /unaudited/);
    put(join(donor, files[1]), 'corrupted');
    assert.throws(() => F.validate(runtime, true), /changed copied/);
    assert.throws(() => F.copyFiles(runtime, files), /changed ordinary fixture/);
    for (const name of files) assert(!fs.existsSync(join(runtime, name)));
});

test('positive dispatch and LLVM panels must be complete, independent and bound to matching inputs', t => {
    const panels = P.dailyPanels();
    const make = (scope, llvm) => ({scope, complete: true, selected: [...panels[scope]].sort(), executed: panels[scope].size,
        identity: {configuration: {CREXX_VM_PROFILING: llvm ? 'OFF' : 'ON', CREXX_QA_LLVM_VERSION: llvm,
            CREXX_QA_HOST_SHA256: 'host'}, preparation: llvm ? 'external-ordinary-fixtures' : 'external-bootstrap',
            source: 'one', dependencies: {}, host: {}, execution: {}, routing: {}},
        vm_native_audit: {objects: 2, products: 3, producers: [], llvm}});
    const counts = make('rxvm-counts', ''), runtime = make('rxvm-runtime', 'LLVM');
    assert.equal(P.combinedVm(counts, runtime).scope, 'vm-only');
    assert.throws(() => P.combinedVm({...counts, selected: ['sanitizer_fixture_integrity']}, runtime), /incomplete/);
    assert.throws(() => P.combinedVm(counts, {...runtime, vm_native_audit: {}}), /native audit/);
    const work = scratch(t), logs = join(work, 'ordinary-asan-logs/latest');
    counts.identity.configuration.CREXX_QA_PROVIDER_SHA256 = runtime.identity.configuration.CREXX_QA_PROVIDER_SHA256 = 'images';
    runtime.identity.fixture_package = 'fixtures';
    F.jsonWrite(join(logs, 'counts-logs/result.json'), counts);
    F.jsonWrite(join(logs, 'runtime-logs/result.json'), runtime);
    const digests = Object.fromEntries(require('../qa-plan.cjs').kinds('macos-arm64')
        .map(name => [name, 'sha256:' + F.hash(name)]));
    const proof = () => execFileSync(process.execPath, [resolve(__dirname, '../../tools/sanitizer-ci.cjs'), 'proof'], {
        cwd: work, stdio: 'pipe', env: {...process.env, QA_PROFILE: 'vm-only', CREXX_QA_PROFILE: 'macos-arm64',
            QA_PLATFORM: 'macos', RUNNER_TEMP: work, QA_REUSED: 'false', CREXX_QA_PACKAGE_DIGESTS: JSON.stringify(digests),
            GITHUB_STEP_SUMMARY: join(work, 'summary')}});
    proof();
    assert.equal(F.jsonRead(join(work, '.ci-assurance/macos-vm-only.json')).executed, counts.executed + runtime.executed);
    for (const path of [join(work, 'ordinary/.ninja_log'), join(logs, 'ordinary-inputs.log')]) {
        put(path, 'rebuilt');
        assert.throws(proof, /without ordinary producer builds/);
        fs.unlinkSync(path);
    }
    delete digests.libraries;
    assert.throws(proof, /Missing verified VM package digests/);
    runtime.identity.source = 'mixed';
    assert.throws(() => P.combinedVm(counts, runtime), /mixed daily/);
});

test('diagnostics, skips, bad XML and legacy interpreter commands are never passes', () => {
    const wrap = body => '<testsuite><testcase name="one">' + body + '</testcase></testsuite>';
    assert.equal(P.junitCases(wrap('<system-out>ok &amp; fast</system-out>'))[0].text.trim(), 'ok & fast');
    for (const text of ['<skipped/>', '<failure/>', '<error/>', '<system-out>', '<system-out><![CDATA[==123==ERROR: LeakSanitizer: test]]></system-out>',
        '<system-err>SUMMARY: AddressSanitizer: test</system-err>']) assert.throws(() => P.junitCases(wrap(text)));
    assert.throws(() => P.junitCases(wrap('').slice(0, -2)));
    assert.throws(() => P.checkExecution([{name: 'bad', command: ['/usr/bin/python3', 'legacy.py']}]), /unsupported/);
    P.checkExecution([{name: 'good', command: ['node', 'active.cjs']}]);
});

test('native audit rejects producer objects, lost instrumentation and missing Linux leaks', t => {
    const build = scratch(t);
    for (const target of ['rxas', 'rxc_backend_objects', 'rxc_classic_objects', 'rxc_typed_objects', 'rxcc_lib'])
        assert.throws(() => F.checkVmProducers(build, [join(build, 'CMakeFiles', target + '.dir/producer.o')]), /producer object/);
    assert.deepEqual(F.commandWords('cc -o "a b/c.o" -fsanitize=address'), ['cc', '-o', 'a b/c.o', '-fsanitize=address']);
    const cfg = {CMAKE_BUILD_TYPE: 'Debug', CMAKE_C_FLAGS: '-fsanitize=address', CMAKE_SYSTEM_NAME: 'Linux'};
    const execution = {ASAN_OPTIONS: 'detect_leaks=1', LSAN_OPTIONS: '', CREXX_QA_PHASE: 'full', CREXX_QA_BUILD_LEAKS: 'on'};
    assert(P.supported(cfg, execution));
    for (const change of [{ASAN_OPTIONS: 'detect_leaks=0'}, {LSAN_OPTIONS: 'exitcode=0'},
        {LSAN_OPTIONS: 'detect_leaks=false'}, {CREXX_QA_BUILD_LEAKS: 'off'}])
        assert(!P.supported(cfg, {...execution, ...change}));
    F.jsonWrite(join(build, F.CONFIG), cfg);
    put(join(build, 'qa-native-files.txt'), '');
    put(join(build, 'object.o'), 'existing');
    F.jsonWrite(join(build, 'compile_commands.json'), [{directory: build, file: 'owner.c',
        command: 'cc -o object.o -fsanitize=address -fno-sanitize=address'}]);
    assert.throws(() => F.nativeClosure(build, false, true), /effective ASan/);
});
