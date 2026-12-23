'use strict';

const {test} = require('node:test');
const assert = require('node:assert/strict');
const {execFileSync, spawnSync} = require('node:child_process');
const fs = require('node:fs');
const {join} = require('node:path');
const {create, cleanup} = require('../../tools/qa_workspace.cjs');
const F = require('../../tools/sanitizer-fixtures.cjs');
const P = require('../../tools/sanitizer-policy.cjs');
const {planOwnerAsan, ALL_OWNER_IDS} = require('../qa-owner-asan.cjs');

const plan = owner => planOwnerAsan({explicitOwners: [owner], platform: 'linux'});
const controls = ['sanitizer_fixture_integrity', 'sanitizer_strategy_contract'];
const linker = ['memory_linker_lifecycle', ...controls];
const anchored = names => '^(' + [...names].sort().join('|') + ')$';
const configuration = {CREXX_QA_FIXTURE_TREE: '/ordinary', CMAKE_SYSTEM_NAME: 'Linux',
    CMAKE_BUILD_TYPE: 'Debug', CMAKE_C_FLAGS: '-fsanitize=address'};
const execution = {CREXX_QA_PHASE: 'full', ASAN_OPTIONS: 'detect_leaks=1', CREXX_QA_BUILD_LEAKS: 'on'};
const definition = (name, props) => ({name, properties: Object.entries(props).map(([name, value]) => ({name, value}))});

test('owner admission requires literal whole component panels and both assurance checks', () => {
    assert.equal(plan('linker').componentRegex, anchored(linker));
    const union = new Set();
    for (const owner of ALL_OWNER_IDS) {
        const {componentRegex, componentTests} = plan(owner);
        const names = P.ownerTests(componentRegex);
        assert.deepEqual([...names].sort(), componentTests);
        for (const name of names) union.add(name);
    }
    assert.deepEqual(union, P.dailyPanels().components);
    const compiler = plan('compiler').componentTests.filter(name => !controls.includes(name));
    for (const bad of ['', '.*', anchored([]), anchored(controls), anchored(linker.slice(0, 2)),
        anchored([...linker, 'unrelated']), anchored([...linker, linker[0]]),
        anchored([...controls, compiler[0]]), anchored(linker).slice(1)])
        assert.throws(() => P.ownerTests(bad));
});

test('linker selects its tool and fixtures, donor adds only missing seal producers', () => {
    const defs = {tests: [
        definition(linker[0], {CREXX_PREP_TARGETS: 'rxlink;memory_tool_fixtures', FIXTURES_REQUIRED: 'integrity'}),
        definition(controls[0], {CREXX_PREP_NONE: true, FIXTURES_SETUP: 'integrity'}),
        definition(controls[1], {CREXX_PREP_NONE: true}),
        definition('unrelated', {CREXX_PREP_TARGETS: 'rxvm;plugin'})
    ]};
    const registry = new Map(['rxlink', 'rxc', 'rxas', 'rxvm'].map(name => [name, 'EXECUTABLE']));
    registry.set('memory_tool_fixtures', 'UTILITY').set('plugin', 'MODULE_LIBRARY').set('llrxlink_bytecode', 'UTILITY');
    const select = () => P.profileNames('', 'owners', defs, anchored(linker));
    const prepare = (cfg, phase) => [...P.preparationTargets('owners', defs, select(), registry, cfg, phase)].sort();
    const build = {CREXX_QA_PHASE: 'build'};
    const expected = ['memory_tool_fixtures', 'rxlink'];
    assert.deepEqual([...select()].sort(), linker);
    assert.deepEqual(prepare(configuration, execution), expected);
    assert.deepEqual(prepare({CREXX_BOOTSTRAP_DIR: '/bootstrap'}, build), expected);
    const host = {CREXX_BOOTSTRAP_DIR: '/bootstrap', CREXX_QA_OWNERS: 'ON'};
    assert.deepEqual(prepare(host, build), ['llrxlink_bytecode', 'memory_tool_fixtures']);
    assert.deepEqual(prepare({...host, ...configuration}, execution), expected);
    assert.throws(() => P.preparationTargets('components', defs, select(), registry, host, build), /owner-only tree/);
    assert.deepEqual(prepare({}, build), ['memory_tool_fixtures', 'rxas', 'rxc', 'rxlink']);
    assert.throws(() => prepare({}, execution), /ordinary fixture donor/);
    assert.throws(() => prepare(configuration, {...execution, ASAN_OPTIONS: 'detect_leaks=0'}), /leak settings/);
    defs.tests.push(definition('cleanup', {FIXTURES_CLEANUP: 'integrity', FIXTURES_REQUIRED: 'input', CREXX_PREP_NONE: true}),
        definition('input', {FIXTURES_SETUP: 'input', CREXX_PREP_NONE: true}));
    assert.deepEqual(select(), new Set([...linker, 'cleanup', 'input']));
    registry.delete('rxlink');
    assert.throws(() => prepare(configuration, execution), /invalid selected prerequisite/);
    defs.tests[0] = definition(linker[0], {CREXX_PREP_NONE: true});
    assert.throws(() => prepare(configuration, execution), /empty native owner/);
    defs.tests.shift();
    assert.throws(select, /missing native component/);
});

test('installed donor prepares VM inputs and the bytecode used inside larger component panels', () => {
    const host = {CREXX_BOOTSTRAP_DIR: '/bootstrap', CREXX_QA_OWNERS: 'ON'};
    const required = {
        compiler: ['llrxas_bytecode', 'llrxlink_bytecode', 'rxc_b_bytecode', 'rxlanglib'],
        native_precomp: ['llrxas_bytecode', 'llrxlink_bytecode', 'rxc_b_bytecode'],
        providers: ['classlib_native', 'rexxscript', 'rxc_b_bytecode', 'rxlanglib'],
        vm: []
    };
    const targets = new Map(['inputs', 'rxbvm', 'rxtvm', ...Object.values(required).flat()].map(k => [k, 'UTILITY']));
    for (const [owner, additional] of Object.entries(required)) {
        const names = plan(owner).componentTests;
        const tests = names.map(name => definition(name, controls.includes(name) ? {CREXX_PREP_NONE: true} :
            {CREXX_PREP_TARGETS: owner === 'vm' ? 'inputs;rxbvm;rxtvm' : 'inputs'}));
        const donor = P.preparationTargets('owners', {tests}, new Set(names), targets, host, {CREXX_QA_PHASE: 'build'});
        assert.deepEqual(donor, new Set(['inputs', ...additional]));
        const receiver = P.preparationTargets('owners', {tests}, new Set(names), targets, {...host, ...configuration}, execution);
        assert.deepEqual(receiver, new Set(owner === 'vm' ? ['inputs', 'rxbvm', 'rxtvm'] : ['inputs']));
    }
});

test('SAN-002 seal requires the exact host library and exits in both restored and staged inputs', t => {
    const root = create();
    t.after(() => cleanup(root));
    const cfg = {CREXX_QA_OWNERS: 'ON', CREXX_BOOTSTRAP_DIR: join(root, 'host'), CREXX_QA_PROVIDER_BYTECODE: join(root, 'product')};
    const artifacts = {'tests/san002_probe.rxbin': F.hash('probe')};
    const pair = ['library.rxbin', 'rxcexits.rxbin'];
    for (const dir of [cfg.CREXX_BOOTSTRAP_DIR, cfg.CREXX_QA_PROVIDER_BYTECODE]) {
        fs.mkdirSync(join(dir, 'bin'), {recursive: true});
        for (const name of pair) fs.writeFileSync(join(dir, 'bin', name), name);
    }
    F.checkOwnerInputs({...cfg, CREXX_QA_PROVIDER_BYTECODE: ''}, artifacts);
    assert.throws(() => F.checkOwnerInputs(cfg, artifacts), /missing or mismatched/);
    for (const name of pair) artifacts['tests/imports/san002/' + name] = F.hash(name);
    F.checkOwnerInputs(cfg, artifacts);
    for (const name of pair) {
        const wrong = {...artifacts, ['tests/imports/san002/' + name]: F.hash('other')};
        assert.throws(() => F.checkOwnerInputs(cfg, wrong), /missing or mismatched/);
        const input = join(cfg.CREXX_QA_PROVIDER_BYTECODE, 'bin', name);
        fs.writeFileSync(input, 'other');
        assert.throws(() => F.checkOwnerInputs(cfg, wrong), /missing or mismatched/);
        fs.writeFileSync(input, name);
    }
});

test('sealed owner images drop their donor producers while other fixture copies retain them',
    {skip: process.platform === 'win32'}, t => {
        const root = create();
        t.after(() => cleanup(root));
        const cmake = join(__dirname, '../../cmake');
        fs.writeFileSync(join(root, 'CMakeLists.txt'), `
cmake_minimum_required(VERSION 3.24)
project(owner_graph NONE)
function(crexx_developer_test_runtime)
endfunction()
set(CREXX_NODE "${process.execPath}")
set(CREXX_QA_FIXTURE_TREE "${root}/ordinary")
set(CMAKE_C_FLAGS "-fsanitize=address")
include("${cmake}/CrexxQaFixtures.cmake")
foreach(tool rxc rxas rxlink crexx-host-rxlink)
    add_executable(\${tool} IMPORTED)
    set_target_properties(\${tool} PROPERTIES IMPORTED_LOCATION "${root}/tools/\${tool}")
endforeach()
add_custom_target(library)
foreach(input tests/memory/shared langtools/rxlink/llrxlink-linked tests/san002_probe unrelated)
    crexx_add_fixture_command(OUTPUT "\${CMAKE_BINARY_DIR}/\${input}.rxbin"
        COMMAND $<TARGET_FILE:rxc> COMMAND $<TARGET_FILE:rxas>
        DEPENDS rxlink VERBATIM)
    string(REPLACE "/" "_" label "\${input}")
    add_custom_target("\${label}" DEPENDS "\${CMAKE_BINARY_DIR}/\${input}.rxbin")
endforeach()
`);
        for (const mode of ['ON', 'OFF']) {
            const build = join(root, mode);
            execFileSync('cmake', ['-S', root, '-B', build, '-G', 'Ninja', '-DCREXX_QA_OWNERS=' + mode]);
            const graph = fs.readFileSync(join(build, 'build.ninja'), 'utf8').split('\n');
            for (const name of ['tests/memory/shared', 'langtools/rxlink/llrxlink-linked', 'tests/san002_probe', 'unrelated']) {
                const edge = graph.find(line => line.startsWith('build ' + name + '.rxbin '));
                assert.ok(edge?.includes('qa-fixture-identity') && edge.includes('ordinary/' + name + '.rxbin'));
                const sealed = mode === 'ON' && name !== 'unrelated';
                for (const tool of ['rxc', 'rxas', 'rxlink']) assert.equal(edge.includes('/tools/' + tool), !sealed);
                if (sealed && name.startsWith('tests/san002')) assert.match(edge, /\blibrary\b/);
            }
        }
    });

test('owner receipt binds the complete execution to the exact instrumented preparation', () => {
    const prepared = {profile: 'owners', selected: linker, targets: ['memory_tool_fixtures', 'rxlink']};
    const before = {identity: {configuration, execution, preparation: 'external-ordinary-fixtures'},
        daily_preparation: prepared, profile_selected: linker};
    const audit = {objects: 2, products: 1, required: ['bin/rxlink'], preparation: 'seal'};
    const qualify = (selected = linker, current = prepared, native = audit, inventory = before) =>
        P.checkOwnerReceipt(inventory, new Set(selected), current, native, 'seal');
    qualify();
    assert.throws(() => qualify(controls));
    assert.throws(() => qualify([...linker, 'unrelated']));
    assert.throws(() => qualify(linker, {...prepared, targets: ['rxas']}));
    for (const change of [{objects: 0}, {products: 0}, {required: []}, {preparation: 'stale'}])
        assert.throws(() => qualify(linker, prepared, {...audit, ...change}));
    for (const change of [{preparation: 'original-producers'}, {execution: {...execution, CREXX_QA_BUILD_LEAKS: 'off'}}])
        assert.throws(() => qualify(linker, prepared, audit, {...before, identity: {...before.identity, ...change}}));
});

test('runner rejects missing or conflicting owner and VM selectors before any build',
    {skip: process.platform === 'win32'}, () => {
        const runner = join(__dirname, '../../tools/asan-run.sh');
        for (const [args, reason] of [
            [['--profile', 'owners'], /exact --regex/],
            [['--profile', 'owners', '--regex', anchored(linker), '--exclude-regex', 'x'], /cannot override/],
            [['--phase', 'rxvm', '--vm-suite', '.'], /required together/],
            [['--phase', 'rxvm', '--vm-suite-digest', '0'.repeat(64)], /required together/],
            [['--phase', 'rxvm', '--vm-suite', '.', '--vm-suite-digest', 'bad'], /required together/]
        ]) {
            const result = spawnSync('bash', [runner, '--build-dir', join(__filename, 'absent'), ...args], {encoding: 'utf8'});
            assert.notEqual(result.status, 0);
            assert.match(result.stderr, reason);
        }
    });

test('owner workflow preserves a verified suite on package misses and exports only on a suite miss',
    {skip: process.platform === 'win32'}, t => {
        const workflow = fs.readFileSync(join(__dirname, '../../.github/workflows/sanitizers.yml'), 'utf8');
        const [daily, owner] = workflow.split('\n  owner-asan:');
        assert.match(daily, /if .* = vm-only \]; then\s+test -n "\$digest".*\n\s+command\+=\(--require-vm-packages\)/);
        const step = name => owner.split('      - name: ' + name)[1].split('        run: |\n')[1]
            .split('\n      - ')[0].replace(/^          /gm, '').replaceAll('${{ matrix.platform }}', 'macos');
        const prepare = step('Prepare ordinary donor once');
        const execute = step('Instrument and verify only affected native owners');
        assert.match(prepare, /common=\([^)]*CREXX_BUILD_TIMESTAMP=/);
        assert.equal(prepare.match(/"\${common\[@\]}"/g).length, 2);
        function exercise({host = true, product = true, fixtures = true, digest = '1'.repeat(64), rejected = ''} = {}) {
            const root = create();
            t.after(() => cleanup(root));
            const dirs = ['tools', 'ordinary', 'packages', 'inputs'];
            if (host) dirs.push('inputs/host');
            if (product) dirs.push('inputs/product');
            if (fixtures) dirs.push('inputs/fixtures');
            if (rejected === 'fixtures') dirs.push('packages/fixtures');
            if (rejected === 'suite') dirs.push('qa-vm-bundle');
            for (const dir of dirs) fs.mkdirSync(join(root, dir));
            if (host) fs.writeFileSync(join(root, 'inputs/host/bootstrap.manifest'), product ? 'FORMAT=1\n' : 'FORMAT=4\n');
            fs.writeFileSync(join(root, 'ordinary/qa-fixture-config.json'), JSON.stringify({
                CREXX_QA_PROVIDER_BYTECODE: rejected === 'libraries' ? '' : 'inputs/product', DSLSH_SOURCE_DIR: root
            }));
            fs.writeFileSync(join(root, 'owner-asan-plan.json'), JSON.stringify(plan('vm')));
            fs.writeFileSync(join(root, 'tools/asan-run.sh'), '#!/bin/bash\necho "$*" >> builds\n', {mode: 0o755});
            // Exercise the workflow shell and real CLI planner. Isolate build and seal operations.
            const shell = `
cmake() { echo "$*" >> configures; }
git() { echo abc; }
bash() {
    if [ "$1" = "scripts/crexx-qa.sh" ]; then
      shift
      case "$1" in
        tools/sanitizer_fixture_integrity.crexx) echo "$*" >> builds ;;
        scripts/qa_owner_asan.crexx) shift; command node "$PLANNER" "$@" --dry-run ;;
        tools/sanitizer_policy.crexx)
          if [ "$2" = "json-get" ]; then
            command node -e 'const v = JSON.parse(require("node:fs").readFileSync(process.argv[1],"utf8"))[process.argv[2]] ?? ""; if (process.argv[3]==="--require" && !v) { console.error("Rejected " + process.argv[2]); process.exit(1); } console.log(v);' "$3" "$4" "\${5:-}"
          else
            command bash "$@"
          fi
          ;;
        *) command bash "$@" ;;
      esac
    else
      command bash "$@"
    fi
}
${prepare}
source "$GITHUB_ENV"
${execute}`;
            const result = spawnSync('bash', ['-c', shell], {cwd: root, encoding: 'utf8', env: {
                PATH: process.env.PATH, QA_IMPORT: 'inputs', QA_PACKAGES: rejected === 'compose' ? '' : 'packages',
                RUNNER_TEMP: root, COMPONENT_COUNT: '10', USE_VM: 'true', SUITE_DIGEST: digest,
                GITHUB_ENV: join(root, 'env'), CREXX_CI_LLVM_DIR: 'llvm', CHANGED_FILES: 'interpreter/rxvm_int.c',
                PLANNER: join(__dirname, '../qa-owner-asan.cjs')
            }});
            if (rejected) {
                assert.notEqual(result.status, 0);
                assert.match(result.stdout + result.stderr, /Rejected|Unverified/);
                return;
            }
            assert.equal(result.status, 0, result.stderr);
            const builds = fs.readFileSync(join(root, 'builds'), 'utf8');
            const configs = fs.readFileSync(join(root, 'configures'), 'utf8').trim().split('\n');
            assert.equal(configs.length, 2);
            for (const config of configs) assert.equal(config.includes('-DCREXX_BOOTSTRAP_DIR='), host && product);
            const args = JSON.parse(result.stdout).commands[0].args;
            assert.equal(args.includes('--require-vm-packages'), host && fixtures);
            assert.equal(args.includes('--vm-fixtures'), host && fixtures);
            assert.equal(builds.includes(' seal '), host && fixtures);
            assert.equal(args[args.indexOf('--vm-suite-digest') + 1], digest || '<digest-from-export>');
            return [...builds.matchAll(/--build-target (\S+)/g)].map(m => m[1]);
        }
        assert.deepEqual(exercise(), []);
        assert.deepEqual(exercise({host: false, product: false, fixtures: false}), []);
        assert.deepEqual(exercise({host: true, product: false, fixtures: false}), []);
        assert.deepEqual(exercise({fixtures: false}), []);
        assert.deepEqual(exercise({digest: ''}), []);
        assert.deepEqual(exercise({digest: '', fixtures: false}), ['test_context_output_bin', 'test_initializer_lineage_bin']);
        assert.deepEqual(exercise({digest: '', fixtures: false, host: false, product: false}),
            ['test_context_output_bin', 'test_initializer_lineage_bin', 'rxc', 'rxas', 'rxlink', 'library',
                'compiler_exit_bin', 'rxbvm', 'rxtvm', 'fs', '_hash', 'llrxascataloggen', 'rxpa-contract']);
        for (const rejected of ['compose', 'libraries', 'fixtures', 'suite'])
            exercise({rejected, digest: '', fixtures: rejected !== 'fixtures'});
    });
