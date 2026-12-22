'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {dirname, join} = require('node:path');
const {tmpdir} = require('node:os');
const stage = require('../qa-stage.cjs');
const fixtures = require('../qa-fixtures.cjs');
const pkg = require('../qa-package.cjs');
const seed = require('../qa-seed.cjs');
const {digest} = pkg;

function put(path, value) {
    fs.mkdirSync(dirname(path), {recursive: true});
    fs.writeFileSync(path, typeof value === 'string' ? value : JSON.stringify(value), {mode: 0o755});
}
function scratch(t) {
    const root = fs.mkdtempSync(join(tmpdir(), 'qa-stage-test-'));
    const env = {...process.env};
    process.env.CREXX_QA_PROFILE = 'linux-x86_64';
    process.env.CREXX_QA_DSL_REVISION = 'd'.repeat(40);
    process.env.CREXX_QA_SEED_MODE = 'source';
    delete process.env.QA_DIGESTS;
    t.after(() => { fs.rmSync(root, {recursive: true}); process.env = env; });
    return root;
}
function layer(root, kind, names) {
    const files = {};
    for (const name of names) {
        put(join(root, kind, name), kind + name);
        files[name] = digest(join(root, kind, name));
    }
    put(join(root, kind, 'host.json'), {header: ['FORMAT=1', 'RXBIN=008'], files});
}
function base(root) {
    layer(root, 'boot-runtime', ['bin/rxc-boot', 'bin/rxas-boot']);
    layer(root, 'public-rxc', ['bin/rxc']);
    layer(root, 'vm', ['bin/rxbvm', 'bin/rxtvm']);
    layer(root, 'bootstrap', ['bin/rxforge']);
}
function host(root) {
    base(root);
    const bootFiles = {};
    for (const rel of seed.BOOTSTRAP_LIBRARY_FILES) {
        put(join(root, 'bootstrap-library', rel), rel === 'stage0/bin/library.rxbin' ? 'private B' : 'boot-' + rel);
        bootFiles[rel] = digest(join(root, 'bootstrap-library', rel));
    }
    put(join(root, 'bootstrap-library/bootstrap-library.json'), {
        schema: 1,
        compatibility: seed.compatibility('linux-x86_64', 'bootstrap-library'),
        files: bootFiles
    });
    layer(root, 'toolchain-g0', ['bin/rxas']);
    for (const name of ['L1', 'L2']) put(join(root, 'toolchain-g0', name, 'llsyntax.rxas'), 'converged');
    put(join(root, 'toolchain-g0', stage.B_COMMAND), 'linked B');
}
function layers(root) {
    host(root);
    layer(root, 'libraries', ['bin/library.rxbin', 'bin/rxcexits.rxbin']);
    layer(root, 'product', ['bin/rxc-c']);
    put(join(root, 'product/examples/gcd.crexx'), 'gcd fixture');
    put(join(root, 'libraries', stage.C_COMMAND), 'linked C');
    put(join(root, 'native/bin/rxconsole.rxplugin'), 'console');
    put(join(root, 'foundation/bin/librxbin.a'), 'foundation');
    put(join(root, 'forge/bin/librxstdlib_forge.a'), 'archive');
    put(join(root, 'dependencies/bin/lemon'), 'generator');
    layer(root, 'bootstrap-tools', ['bin/rxc-boot', 'bin/rxas-boot']);
    const libraries = {};
    for (const name of fixtures.libraries) {
        if (!fs.existsSync(join(root, 'libraries', name))) put(join(root, 'libraries', name), 'libraries' + name);
        libraries[name] = digest(join(root, 'libraries', name));
    }
    for (const name of fixtures.files) {
        const content = ['bin/library.rxbin', 'bin/rxcexits.rxbin'].includes(name)
            ? fs.readFileSync(join(root, 'libraries', name), 'utf8')
            : 'libraries' + name;
        put(join(root, 'fixtures', name), content);
    }
    const data = {schema: 1, configuration: 'Release', key: pkg.sourceKey('fixtures'), libraries,
        files: fixtures.hashes(join(root, 'fixtures'), fixtures.files)};
    put(join(root, 'fixtures/fixtures.json'), data);
    return data;
}

test('partition preserves independent runtime, public compiler and private native archives', () => {
    for (const ext of ['', '.exe']) {
        for (const [name, expected] of Object.entries({'rxc-boot': 'boot-runtime', 'rxas-boot': 'boot-runtime',
            rxc: 'public-rxc', 'rxc-b': 'toolchain-g0', 'rxc-c': 'product', rxtvm: 'vm', rxbvm: 'vm', rxforge: 'bootstrap'}))
            assert.equal(stage.hostKind('bin/' + name + ext), expected);
    }
    assert.equal(stage.hostKind('bin/library.rxbin'), 'libraries');
    assert.equal(stage.hostKind('bin/rxcexits.rxbin'), 'libraries');
    for (const [name, expected] of Object.entries({'librxbin.a': 'foundation', 'platform.lib': 'foundation',
        'librxclib.a': 'public-rxc', 'rxaslib.lib': 'boot-runtime', 'librxbvml.a': 'vm', 'providers/librxbin.a': 'native',
        'llbcompiler.rxbin': 'libraries', 'llcdynamic.rxbin': 'libraries', 'librxstdlib_forge.a': 'forge'}))
        assert.equal(stage.installedKind('bin/' + name), expected, name);
});

test('boot-runtime and approved pair independently survive qa-package transport', t => {
    const root = scratch(t);
    const mac = process.platform === 'darwin';
    const win = process.platform === 'win32';
    const arm = process.arch === 'arm64';
    const arch = arm ? 'arm64' : 'x86_64';
    process.env.CREXX_QA_PROFILE = mac ? 'macos-' + arch : win ? 'windows-msvc' : 'linux-x86_64';
    const header = ['FORMAT=1', 'CREXX_VERSION_CORE=1.0.0', 'HOST_OS=' + (mac ? 'Darwin' : win ? 'Windows' : 'Linux'),
        'HOST_ARCH=' + arch, 'HOST_POINTER_BITS=64', 'RXBIN=008', 'JIT=ON',
        'CREXX_RXAS_CATALOG_FINGERPRINT=' + '1'.repeat(64), 'HOST_ABI=' +
        (mac ? 'MachO-LITTLE_ENDIAN-' + arch : win ? 'PE-MSVC-LITTLE_ENDIAN' : 'ELF-x86_64-LITTLE_ENDIAN')];
    for (const kind of ['boot-runtime', 'bootstrap-tools']) {
        const path = join(root, kind), files = {};
        for (const tool of ['rxc-boot', 'rxas-boot']) {
            const name = 'bin/' + tool + (win ? '.exe' : '');
            put(join(path, name), kind + tool);
            files[name] = digest(join(path, name));
        }
        put(join(path, 'host.json'), {header, files});
        const tar = join(root, kind + '.tar.gz'), restored = join(root, 'restored-' + kind);
        pkg.pack(kind, tar, path);
        pkg.unpack(kind, tar, restored);
        for (const [name, sha] of Object.entries(files)) assert.equal(digest(join(restored, name)), sha);
    }
});

test('host formats 4, 3, 2 and 1 require actual layers, preserving private images and pinned tools', t => {
    const root = scratch(t), parts = join(root, 'parts');
    base(parts);
    stage.compose(parts, join(root, 'seed'));
    assert.match(fs.readFileSync(join(root, 'seed/seed/bootstrap.manifest'), 'utf8'), /^FORMAT=3\n/);
    assert.throws(() => stage.compose(parts, join(root, 'bad'), true), /missing packages/);
    host(parts);
    stage.compose(parts, join(root, 'g0-only'));
    assert.match(fs.readFileSync(join(root, 'g0-only/host/bootstrap.manifest'), 'utf8'), /^FORMAT=4\n/);
    assert.equal(fs.readFileSync(join(root, 'g0-only/stage0/bin/library.rxbin'), 'utf8'), 'private B');
    assert.equal(fs.readFileSync(join(root, 'g0-only', stage.B_COMMAND), 'utf8'), 'linked B');
    assert(!fs.existsSync(join(root, 'g0-only/host/bin/library.rxbin')));
    assert(!fs.existsSync(join(root, 'g0-only/product')));
    layer(parts, 'libraries', ['bin/library.rxbin', 'bin/rxcexits.rxbin']);
    put(join(parts, 'libraries', stage.C_COMMAND), 'linked C');
    stage.compose(parts, join(root, 'partial'));
    assert.match(fs.readFileSync(join(root, 'partial/host/bootstrap.manifest'), 'utf8'), /^FORMAT=2\n/);
    assert(fs.existsSync(join(root, 'partial/host/bin/library.rxbin')));
    layers(parts);
    const full = join(root, 'complete');
    const hits = stage.compose(parts, full, false, JSON.stringify({
        'bootstrap-tools': 'sha256:' + 'a'.repeat(64),
        'bootstrap-library': 'sha256:' + 'b'.repeat(64)
    }));
    assert(hits.has('fixtures'));
    assert.match(fs.readFileSync(join(full, 'host/bootstrap.manifest'), 'utf8'), /^FORMAT=1\n/);
    assert.equal(fs.readFileSync(join(full, 'product/bin/rxc-boot'), 'utf8'), 'boot-runtimebin/rxc-boot');
    assert.equal(fs.readFileSync(join(full, 'bootstrap-tools/bin/rxc-boot'), 'utf8'), 'bootstrap-toolsbin/rxc-boot');
    assert.equal(fs.readFileSync(join(full, 'bootstrap-library/stage0/bin/library.rxbin'), 'utf8'), 'private B');
    assert.equal(fs.readFileSync(join(full, 'product/examples/gcd.crexx'), 'utf8'), 'gcd fixture');
    assert.equal(fs.readFileSync(join(full, stage.C_COMMAND), 'utf8'), 'linked C');
    assert(!fs.existsSync(join(full, 'product/bin/rxc-c-command-linked.rxbin')));
});

test('the second run uses only attested build inputs and still verifies the complete distribution', t => {
    const root = scratch(t), parts = join(root, 'parts');
    layers(parts);
    const {buildInputs} = require('../qa-reuse.cjs');
    const {replayInputs} = require('../qa-component.cjs');
    const {kinds} = require('../qa-plan.cjs');
    const host = 'linux-x86_64', all = kinds(host);
    const portable = 'c'.repeat(64);
    const digests = Object.fromEntries(all.map(k => [k, 'sha256:' + '7'.repeat(64)]));
    const env = {CREXX_QA_PROFILE: host, QA_PACKAGES: parts, QA_DIGESTS: JSON.stringify(digests),
        PORTABLE_DIR: 'portable', PORTABLE_SHA256: portable};
    const replay = (name, selection, extra = {}) => replayInputs({...env, RUNNER_TEMP: join(root, name), ...extra}, selection);
    const selection = (reused, donor = '') => buildInputs(host, {reused, built: all.filter(k => !reused.includes(k)),
        digests: Object.fromEntries(reused.map(k => [k, digests[k]]))}, donor);
    const cold = replay('cold', selection([]));
    assert.deepEqual(fs.readdirSync(cold.QA_IMPORT), []);
    assert.equal(cold.PORTABLE_DIR, '');
    assert.equal(cold.BOOTSTRAP, '');
    const partial = replay('partial', selection(['bootstrap-tools'], portable));
    assert.equal(partial.PORTABLE_DIR, 'portable');
    assert.equal(partial.BOOTSTRAP, '');
    assert.deepEqual(fs.readdirSync(partial.QA_IMPORT), ['bootstrap-tools']);
    const full = replay('full', selection(all));
    assert.match(fs.readFileSync(join(full.BOOTSTRAP, 'bootstrap.manifest'), 'utf8'), /^FORMAT=1\n/);
    assert.throws(() => replay('full', selection(all)), /fresh replay/);
    assert.throws(() => replay('absent'), /invalid published/);
    assert.throws(() => replay('missing', selection(all), {QA_DIGESTS: '{}'}), /changed verified/);
    assert.throws(() => replay('changed', selection(['vm']), {
        QA_DIGESTS: JSON.stringify({...digests, vm: 'sha256:' + '1'.repeat(64)})}), /changed verified input vm/);
    assert.throws(() => replay('array', {...selection(['vm']), digests: {vm: [digests.vm]}}), /invalid published/);
    assert.throws(() => replay('wrong', selection([], portable), {PORTABLE_SHA256: 'd'.repeat(64)}), /portable build input/);
    for (const bad of [[], [...all, 'vm'], [...all.slice(1), '../extra'], [...all.slice(1), 'vm']])
        assert.throws(() => buildInputs(host, {reused: bad, built: [], digests}, ''), /invalid published/);
});

test('offline archives yield the same checked bootstrap overlay as registry hits', t => {
    const root = scratch(t), parts = join(root, 'parts');
    layers(parts);
    const local = join(root, 'offline'), remote = join(root, 'registry');
    stage.compose(parts, local, false, null);
    const digests = {'bootstrap-tools': 'sha256:' + 'a'.repeat(64), 'bootstrap-library': 'sha256:' + 'b'.repeat(64)};
    stage.compose(parts, remote, false, digests);
    const manifest = 'bootstrap-tools/bootstrap.manifest';
    const text = fs.readFileSync(join(local, manifest), 'utf8');
    assert.equal(text, fs.readFileSync(join(remote, manifest), 'utf8'));
    const mixed = join(root, 'mixed');
    stage.compose(parts, mixed, false, {'bootstrap-tools': digests['bootstrap-tools']}, {built: ['bootstrap-library']});
    assert.equal(text, fs.readFileSync(join(mixed, manifest), 'utf8'));
    assert.equal(fs.readFileSync(join(mixed, 'stage0/bin/library.rxbin'), 'utf8'), 'private B');
    for (const tool of ['rxas-boot', 'rxc-boot'])
        assert.ok(text.includes('SHA256=' + digest(join(local, 'bootstrap-tools/bin', tool)) + '  bin/' + tool + '\n'));
    assert.throws(() => stage.compose(parts, join(root, 'missing'), false, {}), /missing registry digest/);
    put(join(parts, 'bootstrap-tools/bin/rxc-boot'), 'changed locally');
    assert.throws(() => stage.compose(parts, join(root, 'bad'), false, null), /changed seed tool member/);
});

test('changed compiler, missing native layer and nonconverged generators cannot supply a complete product', t => {
    const root = scratch(t), parts = join(root, 'parts');
    layers(parts);
    fs.renameSync(join(parts, 'foundation'), join(root, 'saved'));
    stage.compose(parts, join(root, 'partial'));
    assert(!fs.existsSync(join(root, 'partial/product')));
    assert(fs.existsSync(join(root, 'partial/libraries/bin/classlib.rxbin')));
    put(join(parts, 'public-rxc/bin/rxc'), 'changed');
    assert.throws(() => stage.compose(parts, join(root, 'different')), /invalid bootstrap/);
    put(join(parts, 'toolchain-g0/L2/llsyntax.rxas'), 'changed');
    assert.throws(() => stage.compose(parts, join(root, 'bad')), /converge/);
});

test('mixed fixture sets fail qualification and ordinary reuse omits only the failed layer', t => {
    const root = scratch(t), parts = join(root, 'parts');
    const data = layers(parts);
    put(join(parts, 'fixtures/fixtures.json'), {...data, key: 'stale'});
    assert.throws(() => stage.verifyFixtureLibraries(parts, new Set(fs.readdirSync(parts))), /incompatible fixture/);
    for (const [i, name] of fixtures.libraries.entries()) {
        put(join(parts, 'fixtures/fixtures.json'), {...data, libraries: {...data.libraries, [name]: 'changed'}});
        assert.throws(() => stage.compose(parts, join(root, 'bad'), true), /incompatible fixture/);
        const dest = join(root, String(i));
        const hits = stage.compose(parts, dest);
        assert(!hits.has('fixtures') && fs.existsSync(join(dest, 'product/bin/rxc')));
        assert(!fs.existsSync(join(dest, 'fixtures')));
    }
});

test('ordinary fixture collection rejects linked files and instrumentation', t => {
    const root = scratch(t), build = join(root, 'build');
    const config = join(build, 'qa-fixture-config.json');
    put(config, {CMAKE_BUILD_TYPE: 'Release', CMAKE_C_FLAGS_RELEASE: '-fsanitize=address'});
    assert.throws(() => fixtures.collect(build, join(root, 'bad')), /ordinary Release/);
    put(config, {CMAKE_BUILD_TYPE: 'Release'});
    for (const name of new Set([...fixtures.files, ...fixtures.libraries])) put(join(build, name), 'fixture');
    fixtures.collect(build, join(root, 'good'));
    assert.equal(Object.keys(JSON.parse(fs.readFileSync(join(root, 'good/fixtures.json'))).files).length, 12);
    if (process.platform !== 'win32') {
        fs.unlinkSync(join(build, 'bin/library.rxbin'));
        fs.symlinkSync('rxcexits.rxbin', join(build, 'bin/library.rxbin'));
        assert.throws(() => fixtures.collect(build, join(root, 'bad')), /invalid ordinary fixture/);
    }
});
