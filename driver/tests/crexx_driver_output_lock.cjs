'use strict';

// Process-level output ownership checks for the ordinary crexx driver.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {spawn} = require('node:child_process');
const {setTimeout: delay} = require('node:timers/promises');
const {parseArgs} = require('node:util');

const SOURCE = `options levelb
import rxfnsb
import rxfs
import rxplatform
main: procedure = .int
  arg argv = .string[]
  marker = argv[1]
  gate = argv[2]
  label = argv[3]
  if charout(marker, "ready") <> 0 then return 3
  ignored = charout(marker)
  if gate <> "-" then do
    do tick = 1 to 800
      if rxfs..isfile(gate) then leave
      ignored = rxplatform..sleep(25)
    end
    if rxfs..isfile(gate) = 0 then return 4
  end
  say "LOCK PASS" label
  return 0
`;

function launch(exe, args, cwd) {
    const child = spawn(exe, args, {cwd, stdio: ['ignore', 'pipe', 'pipe']});
    let stdout = '', stderr = '';
    child.stdout.setEncoding('utf8').on('data', data => { stdout += data; });
    child.stderr.setEncoding('utf8').on('data', data => { stderr += data; });
    child.on('error', error => { stderr += error.message; });
    const done = new Promise(resolve => child.once('close', code => resolve({code, stdout, stderr})));
    return {done, live: () => child.exitCode === null && child.signalCode === null};
}
function success({code, stdout, stderr}, expected) {
    assert.equal(code, 0, stdout + stderr);
    if (expected) assert(stdout.includes(expected), stdout);
}
const stamp = file => fs.statSync(file, {bigint: true}).mtimeNs;
const isFile = file => !!fs.statSync(file, {throwIfNoEntry: false})?.isFile();

async function scenario(crexx, root, keep, source = 'same.crexx') {
    fs.mkdirSync(root);
    const file = name => path.join(root, name);
    fs.writeFileSync(file(source), SOURCE);
    const flags = keep ? [] : ['--nokeep'];
    function start(label, options = flags, gate = '-') {
        return launch(crexx, [...options, source, '--args', label + '.marker', gate, label], root);
    }
    const image = file('same.rxbin');
    const assembly = file('same.rxas');
    const first = start('first', flags, 'release.flag');
    let second;
    try {
        while (!isFile(file('first.marker'))) {
            if (!first.live()) assert.fail('first driver exited early ' + JSON.stringify(await first.done));
            await delay(25);
        }
        assert(first.live(), 'first driver finished before gate release');
        const bytes = fs.readFileSync(image);
        const imageTime = stamp(image), asmTime = stamp(assembly);
        for (const label of keep ? ['refused', 'reader'] : ['refused']) {
            const options = label === 'reader' ? ['--nocompile'] : flags;
            const result = await start(label, [...options, '--lock-timeout', '0']).done;
            assert.notEqual(result.code, 0);
            assert.match(result.stderr, /timed out waiting for output lock/);
            assert(!fs.existsSync(file(label + '.marker')));
            assert.deepEqual(fs.readFileSync(image), bytes);
        }
        second = start('second');
        await delay(500);
        assert(first.live() && second.live(), 'both drivers must be alive until gate release');
        assert(!fs.existsSync(file('second.marker')), 'second program ran during first');
        assert.equal(stamp(image), imageTime);
        assert.equal(stamp(assembly), asmTime);
        fs.writeFileSync(file('release.flag'), '');
        success(await first.done, 'LOCK PASS first');
        success(await second.done, 'LOCK PASS second');
    } finally {
        // Release the program and drain both children before removing files.
        fs.writeFileSync(file('release.flag'), '');
        await Promise.all([first.done, second?.done]);
    }
    assert(isFile(file('same.crexx-driver.lock')), 'lock file must persist');
    assert.equal(isFile(image), keep);
    assert.equal(isFile(assembly), keep);
    if (keep) success(await start('reused', ['--nocompile']).done, 'LOCK PASS reused');
}

async function controls(crexx, rxvme, work) {
    const root = path.join(work, 'compile_only');
    fs.mkdirSync(root);
    for (const name of ['left', 'right'])
        fs.writeFileSync(path.join(root, name + '.crexx'), 'options levelb\nmain: procedure = .int\n  return 0\n');
    const commands = [['left.crexx', 'right.crexx'], ['right.crexx', 'left.crexx']];
    const results = await Promise.all(commands.map(args => launch(crexx, [...args, '--noexec'], root).done));
    for (const result of results) success(result);
    for (const name of ['left', 'right']) for (const ext of ['.rxbin', '.crexx-driver.lock'])
        assert(isFile(path.join(root, name + ext)));

    const error = path.join(work, 'lock_error');
    fs.mkdirSync(path.join(error, 'unavailable.crexx-driver.lock'), {recursive: true});
    fs.writeFileSync(path.join(error, 'unavailable.crexx'), SOURCE);
    const result = await launch(crexx, ['--lock-timeout', '0', 'unavailable.crexx', '--args', 'marker', '-', 'error'], error).done;
    assert.notEqual(result.code, 0);
    assert.match(result.stderr, /cannot acquire output lock/);
    assert.doesNotMatch(result.stderr, /timed out waiting for output lock/);
    assert(!fs.existsSync(path.join(error, 'marker')));

    const prebuilt = path.join(work, 'prebuilt');
    fs.mkdirSync(prebuilt);
    fs.writeFileSync(path.join(prebuilt, 'prebuilt.crexx'),
        'options levelb\nmain: procedure = .int\n  say "PREBUILT PASS"\n  return 0\n');
    success(await launch(crexx, ['prebuilt.crexx', '--noexec'], prebuilt).done);
    for (let batch = 0; batch < 3; batch++) {
        const runs = await Promise.all(Array.from({length: 8}, () => launch(rxvme, ['prebuilt'], prebuilt).done));
        for (const run of runs) success(run, 'PREBUILT PASS');
    }
}

async function main() {
    const {values} = parseArgs({options: {crexx: {type: 'string'}, rxvme: {type: 'string'}, work: {type: 'string'}}});
    const crexx = path.resolve(values.crexx);
    fs.mkdirSync(values.work, {recursive: true});
    const work = fs.mkdtempSync(path.join(values.work, 'driver output lock '));
    try {
        await scenario(crexx, path.join(work, 'keep'), true);
        await scenario(crexx, path.join(work, 'nokeep'), false);
        await scenario(crexx, path.join(work, 'rxpp'), true, 'same.rxpp');
        await controls(crexx, path.resolve(values.rxvme), work);
    } finally { fs.rmSync(work, {recursive: true}); }
    console.log('PASS: crexx ordinary output lock, cleanup, and prebuilt control');
}
main().catch(error => { console.error(error); process.exitCode = 1; });
