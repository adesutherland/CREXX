'use strict';

const assert = require('node:assert/strict');
const {test} = require('node:test');
const fs = require('node:fs');
const {tmpdir} = require('node:os');
const {join} = require('node:path');
const {createHash} = require('node:crypto');
const {loadHandwrittenOracle} = require('../qa-vm-suite.cjs');
const sha = data => createHash('sha256').update(data).digest('hex');

test('VM transfer binds the Linux producer, portable inputs, suite sources and every test image', async t => {
    const {key, inspect} = await import('../qa-vm-bundle.mjs');
    const root = fs.mkdtempSync(join(tmpdir(), 'crexx-suite-'));
    t.after(() => fs.rmSync(root, {recursive: true}));
    const dir = join(root, 'suite');
    fs.mkdirSync(dir);
    const {data, sha256} = loadHandwrittenOracle();
    const payload = Buffer.from('cReXx008synthetic-test-payload');
    const names = ['library.rxbin', ...data.cases.map(c => c.entry)];
    assert.equal(names.length, 8);
    for (const name of names) fs.writeFileSync(join(dir, name), payload);
    const base = sha('libraries');
    const selection = key(base, Buffer.from('suite A'));
    const seal = (producerProfile = 'linux-x86_64') => {
        const manifest = JSON.stringify({
            schema: 1, suite: data.suite, rxbin: '008', producerProfile,
            oracleSha256: sha256, catalogue: sha('catalogue'),
            contracts: {rxfs: sha('fs'), rxhash: sha('hash')},
            files: Object.fromEntries(names.map(name => [name, sha(payload)]))
        });
        fs.writeFileSync(join(dir, 'vm-qual-manifest.json'), manifest);
        const record = JSON.stringify({schema: 1, key: selection, digest: sha(manifest)});
        fs.writeFileSync(join(root, 'receipt.json'), record);
        return sha(record);
    };
    assert.throws(() => inspect(root, seal('macos-arm64'), selection), /unexpected VM producer/);
    const receipt = seal();
    assert.equal(inspect(root, receipt, selection), sha(fs.readFileSync(join(dir,'vm-qual-manifest.json'))));
    assert.throws(() => inspect(root, sha('wrong'), selection), /untrusted/);
    assert.throws(() => inspect(root, receipt, key(base, Buffer.from('suite B'))), /incompatible/);
    assert.throws(() => inspect(root, receipt, key(sha('other'), Buffer.from('suite A'))), /incompatible/);
    fs.appendFileSync(join(dir, names.at(-1)), 'tampered');
    assert.throws(() => inspect(root, receipt, selection), /Corrupt VM suite member/);
});
