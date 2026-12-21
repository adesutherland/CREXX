'use strict';

const {test} = require('node:test');
const assert = require('node:assert/strict');
const crypto = require('node:crypto');
const os = require('node:os');
const fs = require('node:fs');
const path = require('node:path');
const gen = require('../qa-generations.cjs');
const inputs = require('../qa-generation-inputs.cjs');

function scratch(t) {
    const root = fs.mkdtempSync(path.join(os.tmpdir(), 'qa generations '));
    t.after(() => fs.rmSync(root, {recursive: true}));
    return root;
}
function write(file, data) {
    fs.mkdirSync(path.dirname(file), {recursive: true});
    fs.writeFileSync(file, data);
}
function populate(root, stage) {
    const files = stage === 'G0' ? [...gen.SEED, gen.THREADED] : [...gen.PRODUCTS, gen.UNICODE];
    if (stage !== 'G0') for (let i = 0; i < 200; i++)
        files.push('modules/unit-' + i + '.rxas', 'modules/unit-' + i + '.rxbin');
    for (const name of files) {
        const file = path.join(root, name);
        write(file, 'cReXx008' + name);
        if ([gen.VM, gen.THREADED].includes(name)) fs.chmodSync(file, 0o755);
    }
    return files.length;
}

async function setup(t) {
    const root = scratch(t);
    const dir = name => path.join(root, name);
    populate(dir('build'), 'G0');
    write(dir('build/CMakeCache.txt'), 'CMAKE_BUILD_TYPE:STRING=Release\nCREXX_ENABLE_JIT:BOOL=OFF\n' +
        'ENABLE_LLAMA:BOOL=OFF\nENABLE_PARSER_MODE:BOOL=OFF\n');
    const calls = [];
    const driver = async (build, work, stage, level, prior) => {
        calls.push([stage, prior?.stage]);
        if (stage === 'G0') return;
        if (prior?.stage === stage) return Object.keys(gen.inventory(prior.dir, stage)).length;
        if (stage === 'G2' && !prior) populate(path.join(work, 'G1'), 'G1');
        return populate(path.join(work, stage), stage);
    };
    // Keep the synthetic package transition tests usable in production
    // source distributions where the research driver is absent.
    const seedId = () => ({schema: 2, host: ['Linux','x86_64','linux-x86_64'], compatibility: 'interface'});
    const produce = (stage, dest, args = {}, hooks = {}) => gen.produce({generation: stage, output: dir(dest),
        build: dir(stage === 'G0' ? 'build' : 'G0'), level: 1, ...args}, {driver, sourceId: () => 'frontend', seedId, ...hooks});
    await produce('G0', 'G0');
    return {dir, produce, driver, calls, manifest: name => JSON.parse(fs.readFileSync(dir(name + '/generation.json')))};
}

test('fresh, staged and replayed outputs bind the same exact predecessor', async t => {
    const {dir, produce, calls, manifest} = await setup(t);
    await produce('G2', 'G2', {fresh: true, g1Output: dir('G1')});
    await produce('G0', 'seed', {reuse: dir('G0')});
    await produce('G1', 'first');
    await produce('G2', 'second', {g1: dir('first')});
    await produce('G1', 'replayed', {reuse: dir('G1')});
    await produce('G2', 'last', {reuse: dir('G2'), g1: dir('G1')});
    assert.deepEqual(manifest('last'), manifest('G2'));
    assert.deepEqual(manifest('second'), manifest('G2'));
    assert.deepEqual(calls, [['G0', undefined], ['G2', undefined], ['G0', undefined], ['G1', undefined],
        ['G2', 'G1'], ['G1', 'G1'], ['G2', 'G2']]);
});

test('changed compiler sources and opt level retain G0 and invalidate G1', async t => {
    const {dir, produce, manifest} = await setup(t);
    await produce('G1', 'first');
    const original = manifest('G0');
    assert.equal('opt_level' in original || 'sources' in original, false);
    const newer = {sourceId: () => 'new-frontend'};
    await produce('G0', 'restored', {reuse: dir('G0'), level: 2}, newer);
    assert.deepEqual(manifest('restored'), original);
    await assert.rejects(produce('G1', 'bad', {reuse: dir('first')}, newer), gen.CacheMiss);
    await assert.rejects(produce('G1', 'bad', {reuse: dir('first'), level: 2}), gen.CacheMiss);
    await produce('G1', 'changed', {}, newer);
    assert.equal(manifest('changed').sources, 'new-frontend');
    assert.equal(manifest('changed').predecessor, gen.identity(original));
    await assert.rejects(produce('G0', 'stale', {reuse: dir('G0')}, {
        seedId: () => ({schema: 2, host: original.host, compatibility: 'new-interface'})
    }), gen.CacheMiss);
});

test('invalid predecessor, stale bytes, corrupt metadata and unknown members fail before execution', async t => {
    const {dir, produce, calls, manifest} = await setup(t);
    await produce('G1', 'first');
    write(dir('build/' + gen.VM), 'changed VM');
    await produce('G0', 'candidate');
    await assert.rejects(produce('G1', 'bad', {build: dir('candidate'), reuse: dir('first')}), gen.CacheMiss);
    const info = manifest('first');
    write(dir('first/generation.json'), JSON.stringify({...info, predecessor: 'wrong'}));
    await assert.rejects(produce('G1', 'bad', {reuse: dir('first')}), gen.CacheMiss);
    write(dir('first/generation.json'), JSON.stringify(info));
    write(dir('first/' + gen.UNICODE), 'bad');
    await assert.rejects(produce('G1', 'bad', {reuse: dir('first')}), gen.CacheMiss);
    fs.unlinkSync(dir('first/modules/unit-0.rxas'));
    await assert.rejects(produce('G1', 'bad', {reuse: dir('first')}), gen.CacheMiss);
    write(dir('G0/extra'), 'extra');
    await assert.rejects(produce('G0', 'bad', {reuse: dir('G0')}), gen.CacheMiss);
    assert.equal(calls.length, 3);
    assert.equal(fs.existsSync(dir('bad')), false);
});

test('fresh divergence cannot publish either new prefix or replace a working seed', async t => {
    const {dir, produce, driver} = await setup(t);
    await assert.rejects(produce('G2', 'bad', {fresh: true, g1Output: dir('first')}, {
        driver: async (...args) => {
            const count = await driver(...args);
            write(path.join(args[1], 'G2', gen.UNICODE), 'changed');
            return count;
        }}), /outputs differ/);
    assert(!fs.existsSync(dir('first')) && !fs.existsSync(dir('bad')));
    await produce('G1', 'working');
});

test('invalid requests and consumer failures cannot become cache misses', async t => {
    const {dir, produce} = await setup(t);
    await produce('G1', 'first');
    await assert.rejects(produce('G2', 'bad', {fresh: true, g1: dir('first')}), /fresh requires/);
    await assert.rejects(produce('G2', 'bad', {reuse: dir('first')}), /predecessor/);
    await assert.rejects(produce('G2', 'bad', {reuse: dir('first'), g1: dir('first')}), gen.CacheMiss);
    await assert.rejects(produce('G0', 'G0'), /new directories/);
    await assert.rejects(produce('G1', 'bad', {reuse: dir('first')}, {
        driver() { throw Error('consumer failed'); }}), /consumer failed/);
    assert(!fs.existsSync(dir('bad')));
});

test('require promoted stage-1 compiler, distinct VMs and the research QA configuration', async t => {
    const {dir} = await setup(t);
    const old = dir('build/research/level-l/compilers/backend/opt/llrxc-b-linked.rxbin');
    fs.mkdirSync(path.dirname(old), {recursive: true});
    fs.renameSync(dir('build/langtools/stage1-levelb/rxc-b-linked.rxbin'), old);
    assert.throws(() => gen.inventory(dir('build'), 'G0', true), /missing/);
    fs.unlinkSync(dir('G0/' + gen.THREADED));
    await assert.rejects(gen.runDriver(dir('G0'), dir('work'), 'G2', 1), /both rxbvm and rxtvm/);
    write(dir('build/CMakeCache.txt'), 'CMAKE_BUILD_TYPE:STRING=Release\nCREXX_ENABLE_JIT:BOOL=ON\n');
    assert.throws(() => gen.checkBuild(dir('build')), /CREXX_ENABLE_JIT=OFF/);
});

test('GEN-01 requires the requested levels, byte equality, both VM consumers and the fresh marker', () => {
    const status = name => 'LEVEL_B_GENERATION_' + name + '|PASS';
    const smoke = status('G1_SMOKE|' + path.basename(gen.VM));
    const consumers = [gen.VM, gen.THREADED].map(name => status('CONSUMER|' + path.basename(name)));
    const counts = 'files=410|rxas=200|rxbin=209';
    const equal = 'LEVEL_B_GENERATION_EQUAL|' + counts;
    const final = 'LEVEL_B_GENERATION|PASS|' + counts + '|opt_level=1|forged=0';
    const lines = [smoke, equal, ...consumers, final];
    assert.equal(gen.evidenceCount(lines, 'G2', 1), 410);
    for (let i = 0; i < lines.length; i++)
        assert.throws(() => gen.evidenceCount(lines.filter((_, j) => i !== j), 'G2', 1));
    assert.throws(() => gen.evidenceCount(lines, 'G2', 2));
    assert.throws(() => gen.evidenceCount([...lines, final], 'G2', 1));
    const replay = [...consumers, 'LEVEL_B_GENERATION_REUSE|G2|PASS|files=410'];
    assert.equal(gen.evidenceCount(replay, 'G2', 1, {stage: 'G2'}), 410);
    assert.throws(() => gen.evidenceCount(replay, 'G2', 1));
    assert.equal(gen.evidenceCount([smoke, 'LEVEL_B_GENERATION_PACKAGE|G1|PASS|files=410'], 'G1', 1), 410);
    assert.equal(gen.evidenceCount([...lines.slice(0, -1), 'LEVEL_B_GENERATION_PACKAGE|G2|PASS|files=410'],
        'G2', 1, {stage: 'G1'}), 410);
});

test('Windows restoration accepts only indexed text, ignores Classic and preserves authored CRLF', t => {
    const root = scratch(t);
    const file = name => path.join(root, name);
    const members = [...inputs.FILES, 'lib/rxfnsb/rexx/trace.crexx', 'lib/rxfnsb/rxas/fixture.rxas',
        'langtools/grammar/levell.levell', 'langtools/compilers/common/llscalar.crexx',
        'langtools/compilers/levelc/levelc.rxl', 'lib/rxfnsl/rexx/llir.crexx'];
    let index = '';
    for (const name of members) {
        const text = name.endsWith('.rxas') ? 'literal\r\n' : 'source\n';
        write(file(name), text);
        const oid = crypto.createHash('sha1').update('blob ' + text.length + '\0' + text).digest('hex');
        index += '100644 ' + oid + ' 0\t' + name + '\0';
    }
    const before = inputs.sources(root);
    for (const name of members.filter(name => !name.endsWith('.rxas'))) write(file(name), 'source\r\n');
    assert.notEqual(inputs.sources(root), before);
    assert.equal(inputs.stageInputs(root, index), members.length - 2);
    assert.equal(inputs.stageInputs(root, index), 0);
    assert.equal(inputs.sources(root), before);
    assert.equal(fs.readFileSync(file('lib/rxfnsb/rxas/fixture.rxas'), 'utf8'), 'literal\r\n');
    write(file('langtools/compilers/levelc/levelc.rxl'), 'changed');
    assert.equal(inputs.sources(root), before);
    write(file('langtools/compilers/common/llscalar.crexx'), 'edited\r\n');
    assert.notEqual(inputs.sources(root), before);
    assert.throws(() => inputs.stageInputs(root, index), /unexpected generation input change/);
});
