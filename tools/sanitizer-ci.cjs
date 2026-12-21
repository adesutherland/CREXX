'use strict';

// Hosted orchestration. Local and hosted runs use the same membership,
// selection and receipt checks in sanitizer-policy.cjs.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {execFileSync, spawnSync} = require('node:child_process');
const {join} = require('node:path');
const {isDeepStrictEqual: equal} = require('node:util');
const policy = require('./sanitizer-policy.cjs');
const F = require('./sanitizer-fixtures.cjs');
const {kinds} = require('../scripts/qa-plan.cjs');
const env = process.env;
const output = (name, value) => fs.appendFileSync(env.GITHUB_OUTPUT, name + '=' + value + '\n');
const summary = message => fs.appendFileSync(env.GITHUB_STEP_SUMMARY, message + '\n');
const digest = names => F.hash([...names].sort().join('\n') + '\n');

function matrix() {
    const head = execFileSync('git', ['rev-parse', 'HEAD'], {encoding: 'utf8'}).trim();
    const event = env.GITHUB_REF.startsWith('refs/tags/') ? 'tag' : env.GITHUB_EVENT_NAME === 'schedule' ? 'schedule' : 'manual';
    const scope = env.REQUESTED_SCOPE || '';
    const requested = ['', 'daily', 'vm-only'].includes(scope) ? 'daily' : 'full';
    const decision = policy.decide(event, env.SANITIZER_DAILY_ACTIVATED === 'true', new Date().getUTCDay() || 7, requested);
    let rows = [{name: 'Linux x64 ASan/LSan', os: 'ubuntu-24.04', platform: 'linux', profile: decision.profile},
        {name: 'macOS arm64 ASan', os: 'macos-15', platform: 'macos', profile: decision.profile}];
    if (scope === 'vm-only') {
        assert.equal(event, 'manual', 'VM-only execution requires a manual dispatch');
        decision.profile = 'vm-only';
        decision.reason = 'Fresh dispatch and LLVM execution with required package inputs.';
        rows = rows.map(row => ({...row, name: row.name + ' VM-only', profile: 'vm-only'}));
    } else if (scope === 'candidate') {
        rows = [{...rows[0], name: 'Linux original full qualification', profile: 'full'},
            {...rows[0], name: 'Linux separated daily qualification', profile: 'daily'},
            {...rows[1], name: 'Apple separated daily qualification', profile: 'daily'}];
    } else if (scope === 'continuation-linux') {
        rows = [{...rows[0], name: 'Linux bounded original-producer continuation', profile: 'full'}];
    }
    if (env.DAILY_PLATFORM !== 'both') {
        assert(['linux', 'macos'].includes(env.DAILY_PLATFORM) && event === 'manual' &&
            ['daily', 'vm-only'].includes(scope), 'Platform selection requires a manual daily or VM-only dispatch');
        rows = rows.filter(row => row.platform === env.DAILY_PLATFORM);
    }
    output('target_sha', head);
    output('profile', decision.profile);
    output('matrix', JSON.stringify({include: rows}));
    summary('Selected **' + (scope === 'continuation-linux' ? 'bounded focused proof' : decision.profile) + '**. ' + decision.reason);
}

function checkSelection(selected, universe, key) {
    assert(key && key === env.QA_EXPECTED_NATIVE_KEY, 'Prior platform/toolchain/dependency configuration differs');
    assert(selected.size > 0 && selected.size < universe.size && [...selected].every(n => universe.has(n)) &&
        selected.size === Number(env.QA_EXPECTED_TESTS) && universe.size === Number(env.QA_EXPECTED_UNIVERSE),
        'Continuation inventory differs from the reviewed scope');
    assert(digest(selected) === env.QA_EXPECTED_NAMES_SHA256 && digest(universe) === env.QA_EXPECTED_UNIVERSE_SHA256,
        'Continuation names differ from the reviewed exact inventory');
}

function continuation() {
    const pattern = env.QA_CONTINUATION_REGEX;
    assert(pattern, 'Continuation requires an explicit selector');
    const args = ['--test-dir', join(env.RUNNER_TEMP, 'debugasan'), '-LE', '^performance-measurement$'];
    const [, universe] = policy.ctestInventory(args);
    const [, selected] = policy.ctestInventory([...args, '-R', pattern]);
    checkSelection(selected, universe, env.QA_NATIVE_KEY);
    console.log('Matched prior native configuration with bounded selection', selected.size, 'of', universe.size);
}

function checkPackages() {
    const digests = JSON.parse(env.CREXX_QA_PACKAGE_DIGESTS || env.QA_DIGESTS || '{}');
    assert.deepEqual(Object.keys(digests).sort(), [...kinds()].sort(), 'Missing verified VM package digests');
    assert(Object.values(digests).every(value => /^sha256:[0-9a-f]{64}$/.test(value)), 'Invalid VM package digest');
}

function proof() {
    const profile = env.QA_PROFILE, platform = env.QA_PLATFORM;
    const paired = ['daily', 'vm-only'].includes(profile), vmOnly = profile === 'vm-only';
    const scope = paired ? profile : 'broad';
    const path = join('.ci-assurance', platform + '-' + scope + '.json');
    const reused = env.QA_REUSED === 'true';
    assert(!vmOnly || !reused, 'VM-only proof must run fresh');
    let result;
    if (reused) result = F.jsonRead(path);
    else if (!vmOnly) result = F.jsonRead(join(env.RUNNER_TEMP, 'debugasan/asan-logs/latest/result.json'));
    if (paired) {
        if (!reused) {
            const logs = join(env.RUNNER_TEMP, 'ordinary-asan-logs/latest');
            const counts = F.jsonRead(join(logs, 'counts-logs/result.json'));
            const runtime = F.jsonRead(join(logs, 'runtime-logs/result.json'));
            if (vmOnly) {
                result = policy.combinedVm(counts, runtime);
                assert(result.fixture_package && result.provider_images &&
                    !fs.existsSync(join(env.RUNNER_TEMP, 'ordinary/.ninja_log')) && !fs.existsSync(join(logs, 'ordinary-inputs.log')),
                    'VM-only proof requires verified packages without ordinary producer builds');
                checkPackages();
            } else result = policy.combinedDaily(result, counts, runtime);
            result.packages = JSON.parse(env.CREXX_QA_PACKAGE_DIGESTS || '{}');
        }
        const panels = Object.fromEntries(Object.entries(policy.dailyPanels())
            .filter(([name]) => !vmOnly || name !== 'components').map(([name, tests]) => [name, tests.size]));
        assert.deepEqual(result.panels, panels, 'Incomplete RXVM or native component proof');
        assert.equal(result.executed, Object.values(panels).reduce((a, b) => a + b));
    }
    if (env.QA_QUALIFICATION === 'continuation-linux') {
        assert(result.complete && result.scope === 'focused' && result.identity.preparation === 'original-producers',
            'Continuation cannot certify complete broad assurance');
        assert.equal(result.executed, result.selected.length);
        checkSelection(new Set(result.selected), new Set(result.universe), result.native_configuration_key);
        summary('Original-producer continuation ran ' + result.executed + ' tests. Only focused scope was checked.');
        return;
    }
    assert(result.complete && result.scope === scope && result.executed > 0, 'Incomplete/focused result cannot certify selected scope');
    const compact = {complete: true, scope, executed: result.executed, platform, profile, requested_head: env.QA_TARGET};
    if (!vmOnly) {
        assert(result.reusable_input_key && result.reusable_input_key === env.QA_INPUT_KEY, 'Qualified input key changed');
        compact.reusable_input_key = result.reusable_input_key;
        compact.native_configuration_key = result.native_configuration_key;
    }
    if (paired) {
        for (const name of ['panels', 'native_audit', 'fixture_package', 'host_manifest', 'provider_images', 'packages'])
            compact[name] = result[name];
        console.log('VM native audit and input evidence', JSON.stringify(compact));
        summary('VM panels ' + JSON.stringify(compact.panels) + ' with ' +
            (compact.fixture_package ? 'packaged' : 'ordinary source') + ' fixtures. Native audit ' + JSON.stringify(compact.native_audit));
    }
    F.jsonWrite(path, compact);
    summary(platform + ' ' + profile + ' ' + (reused ? 'reused qualified inputs' : result.executed + ' tests executed') +
        ' (' + scope + ')');
}

function identityProbe(prepare) {
    const build = join(env.RUNNER_TEMP, 'debug');
    const names = env.QA_IDENTITY_TESTS.trim().split(/\s+/);
    const pattern = '^(' + names.map(policy.escape).join('|') + ')$';
    const [inventory, selected] = policy.ctestInventory(['--test-dir', build, '-R', pattern]);
    assert.deepEqual(selected, new Set([...names, 'sanitizer_fixture_integrity']), 'Source probe selection changed');
    const runner = join(__dirname, 'asan-run.sh');
    if (prepare) {
        const targets = new Set(['test_import_discovery_snapshot', 'test_import_resolution_report',
            'rxc', 'rxas', 'rxvm', 'library']);
        for (const test of inventory.tests) for (const {name, value} of test.properties)
            if (name === 'CREXX_PREP_TARGETS')
                for (const target of typeof value === 'string' ? value.split(';') : value) targets.add(target);
        assert.deepEqual(targets, new Set(['classlib', 'library', 'rxc', 'rxfnsc', 'rxas', 'rxvm',
            'test_import_discovery_snapshot', 'test_project_dependencies', 'test_import_resolution_report']),
            'Review changed source-probe producer ownership before running');
        execFileSync(runner, ['--build-dir', build, '--phase', 'build',
            ...[...targets].sort().flatMap(name => ['--build-target', name]),
            '--build-jobs', '4', '--build-leaks', 'on', '--no-live-tail'], {stdio: 'inherit'});
        return;
    }
    const cfg = F.jsonRead(join(build, F.CONFIG));
    assert.deepEqual(F.dependencyIdentity(cfg), {DSLSH_SOURCE_DIR: {commit: '383e5daab0ffcf6ec83e02db7a01a27709dabb2c',
        contents: 'dfc44b44e4344b0c152fb8f278d694b96f2386ac1fe1f220af201cdbdab7d010'}},
        'External dependency differs from the failed candidate');
    const snapshot = () => ({identity: F.identity(build), source_files: F.sourceFiles(cfg.CMAKE_HOME_DIRECTORY),
        dependency_files: F.sourceFiles(cfg.DSLSH_SOURCE_DIR)});
    function changes(before, after) {
        const result = {};
        if (!equal(before.identity, after.identity))
            result.identity = F.identityMismatchDetails(build, before.identity, after.identity);
        for (const key of ['source_files', 'dependency_files']) {
            const left = before[key], right = after[key];
            const paths = [...new Set([...Object.keys(left), ...Object.keys(right)])].filter(k => left[k] !== right[k]).sort();
            if (paths.length) result[key] = {count: paths.length, paths: paths.slice(0, 20), truncated: paths.length > 20};
        }
        return result;
    }
    const baseline = snapshot();
    for (const name of names) {
        const before = snapshot();
        assert.deepEqual(changes(baseline, before), {}, 'Input drift between owning tests');
        const {status} = spawnSync(runner, ['--build-dir', build, '--phase', 'ctest', '--regex', '^' + policy.escape(name) + '$',
            '--test-jobs', '1', '--build-leaks', 'on', '--leaks', 'on', '--no-live-tail'], {stdio: 'inherit'});
        const drift = changes(before, snapshot());
        console.log('SOURCE_IDENTITY_PROBE', JSON.stringify({test: name, status, drift}));
        if (status !== 0 || Object.keys(drift).length) {
            output('failed_owner', name);
            throw Error('Owning test failed or changed inputs: ' + name);
        }
    }
    console.log('All', names.length, 'owning tests preserve exact inputs. No daily or broad assurance published.');
}

if (require.main === module) {
    const commands = {matrix, continuation, proof, packages: checkPackages,
        'prepare-identity': () => identityProbe(true), identity: () => identityProbe(false)};
    const name = process.argv[2];
    if (!Object.hasOwn(commands, name)) throw Error('unknown sanitizer CI command');
    commands[name]();
}
module.exports = {matrix, continuation, proof, checkPackages};
