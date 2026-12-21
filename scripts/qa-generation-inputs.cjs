'use strict';

// Inventory the live frontend and SDK for G1/G2. On Windows CI allow only
// a reversible checkout line-ending change, proven against the Git object.
const fs = require('node:fs');
const path = require('node:path');
const {createHash} = require('node:crypto');
const {execFileSync} = require('node:child_process');
const TESTS = 'research/level-l/compilers/tests/levelb';
const DATA = 'lib/rxfnsb/unicode/data/unicode-17.0.0';
const DIRS = ['lib/rxfnsb/rexx', 'lib/rxfnsb/rxas', 'lib/rxfnsl', 'langtools'];
const FILES = ['scripts/qa-generations.cjs', 'scripts/qa-generation-inputs.cjs', DATA + '/SHA256SUMS',
    ...['nested', 'sdk', 'generation', 'generation_sources'].map(name => TESTS + '/' + name + '.crexx')];
const hash = data => createHash('sha256').update(data).digest('hex');

function selected(name) {
    return FILES.includes(name) || (!name.startsWith('langtools/compilers/levelc/') &&
        !name.split('/').some(p => ['examples', 'perf', 'tests'].includes(p)) &&
        /(?:\.(?:crexx|rxas|rxl|levell)|\/CMakeLists\.txt)$/.test(name));
}

function sources(root) {
    const names = new Set(FILES);
    for (const dir of [...DIRS, DATA]) {
        const base = path.join(root, dir);
        for (const item of fs.readdirSync(base, {recursive: true, withFileTypes: true})) {
            if (item.isDirectory()) continue;
            const name = path.relative(root, path.join(item.parentPath, item.name)).split(path.sep).join('/');
            if (dir === DATA ? !name.endsWith('.md') : selected(name)) names.add(name);
        }
    }
    return hash(JSON.stringify([...names].sort().map(name => [name, hash(fs.readFileSync(path.join(root, name)))])));
}

function stageInputs(root, index) {
    const changed = new Map();
    for (const record of index.split('\0').filter(Boolean)) {
        const [info, name] = record.split('\t');
        if (!selected(name)) continue;
        const [mode, oid, stage] = info.split(' ');
        const file = path.join(root, name);
        if (!['100644', '100755'].includes(mode) || stage !== '0' || !fs.lstatSync(file).isFile())
            throw Error('expected tracked regular input ' + name);
        const blob = data => createHash(oid.length === 64 ? 'sha256' : 'sha1')
            .update('blob ' + data.length + '\0').update(data).digest('hex');
        const bytes = fs.readFileSync(file);
        if (blob(bytes) === oid) continue;
        const canonical = Buffer.from(bytes.toString('latin1').replaceAll('\r\n', '\n'), 'latin1');
        if (blob(canonical) !== oid) throw Error('unexpected generation input change: ' + name);
        changed.set(file, canonical);
    }
    for (const [file, bytes] of changed) fs.writeFileSync(file, bytes);
    return changed.size;
}

module.exports = {sources, stageInputs, hash, DATA, FILES, DIRS};
if (require.main === module) {
    if (process.env.GITHUB_ACTIONS !== 'true' || process.env.RUNNER_OS !== 'Windows')
        throw Error('this preparation is only for the Windows Actions checkout');
    const index = execFileSync('git', ['ls-files', '--stage', '-z', '--', ...DIRS, ...FILES],
                               {encoding: 'utf8', maxBuffer: 32 * 1024 * 1024});
    console.log('Restored repository line endings in', stageInputs(process.cwd(), index), 'GEN-01 input files');
}
