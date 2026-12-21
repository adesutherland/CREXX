'use strict';

const fs = require('node:fs');
const path = require('node:path');
const {tmpdir} = require('node:os');
const assert = require('node:assert/strict');
const {spawnSync} = require('node:child_process');
const [assembler, vm, suite, source, base, sdk] = process.argv.slice(2).map(file => path.resolve(file));
const work = fs.mkdtempSync(path.join(tmpdir(), 'llrxgraph-'));
function run(exe, ...args) {
    const child = spawnSync(exe, args, {cwd: work, encoding: 'utf8'});
    if (child.error) throw child.error;
    assert(child.status === 0 && !child.stderr, child.stdout + child.stderr);
    return child.stdout.replaceAll('\r\n', '\n');
}
try {
    const stem = path.join(work, 'semantic'), emitted = path.join(work, 'encoded.rxbin');
    run(assembler, '-n', '-o', stem, source);
    const report = run(vm, '--no-autoload', suite, '-a', stem + '.rxbin', emitted, base, sdk);
    assert.equal(report.replace(/\n$/, '').split('\n').at(-1), 'failures=0', report);
    assert.equal(run(vm, '--no-autoload', emitted).replace(/\n$/, ''), 'GRAPH|OK');
    process.stdout.write(report);
} finally { fs.rmSync(work, {recursive: true}); }
