'use strict';

// A trusted candidate can propose a digest. Only the separate local review
// operation can change the selection. The exchange must still authenticate
// the selected archive at its reviewed digest and source revision on import.
const fs = require('node:fs');
const path = require('node:path');
const {createHash} = require('node:crypto');
const {execFileSync} = require('node:child_process');
const {isDeepStrictEqual, parseArgs} = require('node:util');
const {tmpdir} = require('node:os');

const ROOT = path.resolve(__dirname, '..');
const POLICY = path.join(ROOT, '.github/qa/approved-seeds.json');
const REPO = 'adesutherland/CREXX';
const WORKFLOW = '.github/workflows/build.yml';
const LANES = {
    'bootstrap-tools': 'qa-bootstrap',
    'bootstrap-library': 'qa-bootstrap',
    'compiler-g0': 'qa-generations-fresh'
};
const PROFILES = ['linux-x86_64', 'macos-arm64', 'macos-x86_64', 'windows-msvc', 'windows-mingw'];
const BOOTSTRAP_LIBRARY_FILES = [
    'stage0/bin/library.rxbin',
    'stage0/rxfnsb/stage0/library.rxbin',
    'stage0/rxfnsb/rexx/library-rexx.rxbin',
    'stage0/rxfnsb/rxas/library-rxas.rxbin',
    'stage0/rxfnsb/rexx/reverse.rxas',
    'stage0/rxfnsb/rexx/length.rxas'
];
const hash = bytes => createHash('sha256').update(bytes).digest('hex');
const read = file => fs.readFileSync(file, 'utf8');
const stat = file => fs.lstatSync(file, {throwIfNoEntry: false});
const fields = (o, keys) => !!o && typeof o === 'object' && !Array.isArray(o)
    && isDeepStrictEqual(Object.keys(o).sort(), keys.sort());

function checkSlot(profile, kind) {
    if (!PROFILES.includes(profile) || !Object.hasOwn(LANES, kind))
        throw Error('unknown seed profile or kind');
}

function compatibility(profile, kind, root = ROOT) {
    checkSlot(profile, kind);
    // Use the catalogue owner's files. Compiler bodies, optimisation and SDK
    // examples are inputs to the next generation, not the frozen producer.
    const catalogue = 'cmake/CrexxRxasCatalog.cmake';
    const text = read(path.join(root, catalogue));
    const names = Array.from(text.matchAll(/"\$\{CMAKE_SOURCE_DIR\}\/([^"]+)"/g), m => m[1]);
    if (!names.includes('binutils/include/rxops.h')) throw Error('review catalogue inputs');
    // rxcore_bindings and its declaration units include these VM sources
    // directly. A binding change can leave the opcode list unchanged.
    names.push(catalogue, 'binutils/include/rxbin.h', 'binutils/include/rxcontract.h',
               'binutils/include/rxsignature.h', 'interpreter/rxvmparse_bindings.h',
               'interpreter/rxvminvoke.h', 'interpreter/rxvmparse_cursor.c', 'interpreter/rxvminvoke.c');
    if (kind === 'bootstrap-library') {
        // Low-level RXAS VM bindings of rxfnsb are part of the seed interface;
        // ordinary product BIF .crexx bodies in lib/rxfnsb/rexx/ are not.
        names.push('lib/rxfnsb/rxas/_rxvml_address_native.rxas', 'lib/rxfnsb/rxas/_elapsed.rxas');
    } else if (kind === 'compiler-g0') {
        // GEN-01 contains the compiled driver. Production needs no research checkout.
        names.push('rxpa/crexxpa.h', 'rxpa/contract.h', 'tools/generate-rxas-catalog.c',
                   'tools/rxas-catalog-liveness.h',
                   'research/level-l/compilers/tests/levelb/generation.crexx',
                   'research/level-l/compilers/tests/levelb/generation_sources.crexx');
    }
    // Publishers on Linux must see the same text as Windows producers.
    return hash(JSON.stringify(['seed-interface-v1', profile, kind, ...names.sort().map(name =>
        [name, hash(read(path.join(root, name)).replaceAll('\r\n', '\n'))])]));
}

function validate(record) {
    const patterns = {key: /^[a-f0-9]{64}$/, digest: /^sha256:[a-f0-9]{64}$/,
        commit: /^[a-f0-9]{40}$/, compatibility: /^[a-f0-9]{64}$/};
    if (!fields(record, Object.keys(patterns)) || Object.entries(patterns).some(([key, pattern]) =>
        typeof record[key] !== 'string' || !pattern.test(record[key]))) throw Error('invalid seed identity');
}

// The policy and proposal formats contain no escaped or whitespace-bearing
// strings. Reject ambiguous JSON (including duplicate fields) before use.
function recordFile(file) {
    if (!stat(file)?.isFile()) throw Error('expected regular seed record');
    const text = read(file);
    const data = JSON.parse(text);
    if (text.replace(/\s/g, '') !== JSON.stringify(data)) throw Error('ambiguous seed record');
    return data;
}

function validateCandidate(file) {
    const data = recordFile(file);
    if (!fields(data, ['schema', 'kind', 'profile', 'run', 'attempt', 'record']) || data.schema !== 1 ||
        !Number.isSafeInteger(data.run) || data.run <= 0 ||
        !Number.isSafeInteger(data.attempt) || data.attempt <= 0) {
        throw Error('invalid seed candidate envelope');
    }
    checkSlot(data.profile, data.kind);
    validate(data.record);
    return data;
}

function policy(file) {
    if (!stat(file)) return {schema: 1, profiles: {}};
    const data = recordFile(file);
    if (!fields(data, ['schema', 'profiles']) || data.schema !== 1 || !data.profiles ||
        typeof data.profiles !== 'object' || Array.isArray(data.profiles)) throw Error('invalid seed policy');
    for (const [profile, entries] of Object.entries(data.profiles)) {
        if (!entries || typeof entries !== 'object' || Array.isArray(entries) || !Object.keys(entries).length)
            throw Error('empty seed selection');
        for (const [kind, pin] of Object.entries(entries)) {
            checkSlot(profile, kind);
            validate(pin);
        }
    }
    return data;
}

function pinFor(profile, kind, {env = process.env, file = POLICY, root = ROOT} = {}) {
    const mode = env.CREXX_QA_SEED_MODE ?? 'approved';
    if (!['approved', 'candidate', 'source'].includes(mode)) throw Error('invalid seed mode');
    if (mode !== 'approved' || !Object.hasOwn(LANES, kind)) return null;
    checkSlot(profile, kind);
    const pin = policy(file).profiles[profile]?.[kind];
    if (!pin) return null;
    if (pin.compatibility !== compatibility(profile, kind, root))
        throw Error('incompatible approved ' + kind + ' for ' + profile + ', qualify a new candidate');
    const {key, digest, commit} = pin;
    return {key, digest, commit};
}

function temp(parent, callback) {
    const dir = fs.mkdtempSync(path.join(parent, 'qa-seed-'));
    try { return callback(dir); } finally { fs.rmSync(dir, {recursive: true}); }
}

function writePolicyEntry(file, profile, kind, previous, record) {
    validate(record);
    fs.mkdirSync(path.dirname(file), {recursive: true});
    const lock = file + '.lock';
    fs.writeFileSync(lock, '', {flag: 'wx'});
    try {
        const data = policy(file);
        const entries = data.profiles[profile] ??= {};
        if ((entries[kind]?.digest ?? 'none') !== previous) throw Error('selection changed since review');
        entries[kind] = record;
        temp(path.dirname(file), dir => {
            const next = path.join(dir, 'policy.json');
            fs.writeFileSync(next, JSON.stringify(data, null, 2) + '\n');
            fs.renameSync(next, file);
        });
    } finally {
        fs.unlinkSync(lock);
    }
}

function candidate({profile, kind, digests, output}, {env = process.env, run = execFileSync, root = ROOT} = {}) {
    checkSlot(profile, kind);
    const repo = env.GITHUB_REPOSITORY;
    if (repo?.toLowerCase() !== REPO.toLowerCase() || env.GITHUB_EVENT_NAME !== 'workflow_dispatch'
        || env.GITHUB_REF !== 'refs/heads/develop' || env.GITHUB_WORKFLOW_REF !== repo + '/' + WORKFLOW + '@refs/heads/develop'
        || env.CREXX_QA_SEED_MODE !== 'candidate' || JSON.parse(read(env.GITHUB_EVENT_PATH)).inputs.lane !== LANES[kind])
        throw Error('candidate requires the dedicated develop build lane');
    const key = run(process.execPath, [path.join(__dirname, 'qa-package.cjs'), 'key', kind],
        {cwd: root, env: {...env, CREXX_QA_PROFILE: profile}, encoding: 'utf8'}).trim();
    const record = {key, digest: JSON.parse(digests)[kind], commit: env.GITHUB_SHA,
                    compatibility: compatibility(profile, kind, root)};
    validate(record);
    const info = {schema: 1, kind, profile, run: Number(env.GITHUB_RUN_ID),
                  attempt: Number(env.GITHUB_RUN_ATTEMPT), record};
    fs.writeFileSync(output, JSON.stringify(info), {flag: 'wx'});
    console.log('Candidate', kind, profile, 'ready for review at', record.digest);
}

function promote(args, {env = process.env, run = execFileSync, file = POLICY, root = ROOT} = {}) {
    if (env.GITHUB_ACTIONS === 'true') throw Error('a CI job cannot promote a candidate');
    const {profile, kind, digest, previous} = args;
    checkSlot(profile, kind);
    const id = Number(args.run);
    if (!Number.isSafeInteger(id) || id <= 0) throw Error('invalid run id');
    const job = JSON.parse(run('gh', ['api', 'repos/' + REPO + '/actions/runs/' + id], {encoding: 'utf8'}));
    if (job.id !== id || job.path !== WORKFLOW || job.head_branch !== 'develop'
        || job.event !== 'workflow_dispatch' || job.status !== 'completed' || job.conclusion !== 'success'
        || job.head_repository.full_name.toLowerCase() !== REPO.toLowerCase())
        throw Error('expected a successful develop candidate run');
    const data = temp(tmpdir(), dir => {
        run('gh', ['run', 'download', String(id), '--repo', REPO, '--name',
                   'seed-candidate-' + kind + '-' + profile, '--dir', dir]);
        return validateCandidate(path.join(dir, 'seed-candidate.json'));
    });
    const {record} = data;
    if (!isDeepStrictEqual(data, {schema: 1, kind, profile, run: id, attempt: job.run_attempt, record})
        || record.commit !== job.head_sha || record.digest !== digest
        || record.compatibility !== compatibility(profile, kind, root))
        throw Error('candidate differs from the reviewed run, digest or current interface');
    writePolicyEntry(file, profile, kind, previous, record);
    console.log('Updated', file, 'for review. No Git or publication action taken.');
}

function rollback(args, {env = process.env, file = POLICY, root = ROOT} = {}) {
    if (env.GITHUB_ACTIONS === 'true') throw Error('a CI job cannot rollback a seed selection');
    const {profile, kind, toFile, previous} = args;
    checkSlot(profile, kind);
    if (!toFile || !stat(toFile)?.isFile()) throw Error('expected regular backup seed policy file');
    const backup = policy(toFile);
    const record = backup.profiles[profile]?.[kind];
    if (!record) throw Error('backup policy lacks ' + kind + ' for ' + profile);
    validate(record);
    if (record.compatibility !== compatibility(profile, kind, root))
        throw Error('rollback record incompatible with current ' + kind + ' interface');
    writePolicyEntry(file, profile, kind, previous, record);
    console.log('Rolled back', kind, profile, 'in', file, 'for review. No Git or publication action taken.');
    return record;
}

function tools(profile) {
    const suffix = profile.startsWith('windows-') ? '.exe' : '';
    return ['bin/rxc-boot' + suffix, 'bin/rxas-boot' + suffix];
}

function restored(digests, kind) {
    return (typeof digests === 'string' ? JSON.parse(digests || '{}') : digests)?.[kind];
}

function copyVerifiedSet(source, output, expectedNames, files, label) {
    if (!fields(files, expectedNames)) throw Error('expected exact ' + label + ' file set');
    for (const name of expectedNames) {
        const src = path.join(source, name);
        const dst = path.join(output, name);
        if (!stat(src)?.isFile() || !stat(src).size) throw Error('invalid ' + label + ' member ' + name);
        fs.mkdirSync(path.dirname(dst), {recursive: true});
        fs.copyFileSync(src, dst, fs.constants.COPYFILE_EXCL);
        if (hash(fs.readFileSync(dst)) !== files[name]) throw Error('changed ' + label + ' member ' + name);
    }
}

function copyPair(source, output, profile, files) {
    copyVerifiedSet(source, output, tools(profile), files, 'seed tool');
}

// Local unpinned archives have member hashes but no registry digest. Both
// sources need the same checked overlay and CMake bootstrap manifest.
function stage({profile, kind, packages, output, digests}, options = {}) {
    if (!['bootstrap-tools', 'bootstrap-library'].includes(kind))
        throw Error('only production seeds use a CMake overlay');
    const pin = pinFor(profile, kind, options);
    const digest = restored(digests, kind);
    if (pin && pin.digest !== digest) throw Error('approved ' + kind + ' was not restored');
    if (options.local !== true) {
        if (!digest) return;
        if (!/^sha256:[a-f0-9]{64}$/.test(digest)) throw Error('invalid seed digest');
    } else if (digests != null || pin) {
        throw Error('local seed requires an unpinned package without registry evidence');
    }
    const source = path.join(packages, kind);
    if (!stat(source)?.isDirectory()) throw Error('missing ' + kind);
    const dest = path.join(output, kind);
    if (stat(dest)) throw Error('bootstrap overlay already exists');
    fs.mkdirSync(output, {recursive: true});

    if (kind === 'bootstrap-library') {
        const meta = recordFile(path.join(source, 'bootstrap-library.json'));
        if (!fields(meta, ['schema', 'compatibility', 'files']) || meta.schema !== 1 ||
            meta.compatibility !== compatibility(profile, kind, options.root ?? ROOT))
            throw Error('incompatible ' + kind + ' manifest');
        temp(output, work => {
            const folder = path.join(work, 'library');
            copyVerifiedSet(source, folder, BOOTSTRAP_LIBRARY_FILES, meta.files, 'bootstrap-library');
            fs.writeFileSync(path.join(folder, 'bootstrap-library.json'), JSON.stringify(meta) + '\n');
            fs.renameSync(folder, dest);
        });
        return;
    }

    if (!stat(path.join(source, 'bin'))?.isDirectory()) throw Error('missing bootstrap tools');
    const {header, files} = JSON.parse(read(path.join(source, 'host.json')));
    if (!Array.isArray(header) || header[0] !== 'FORMAT=1') throw Error('invalid seed host header');
    temp(output, work => {
        const folder = path.join(work, 'tools');
        copyPair(source, folder, profile, files);
        const lines = Object.keys(files).sort().map(name => 'SHA256=' + files[name] + '  ' + name);
        fs.writeFileSync(path.join(folder, 'bootstrap.manifest'), [...header, ...lines, ''].join('\n'));
        fs.renameSync(folder, dest);
    });
}

function exportPair({profile, kind, build, output, digests, installed},
                    {env = process.env, run = execFileSync, file = POLICY, root = ROOT} = {}) {
    if (!['bootstrap-tools', 'bootstrap-library'].includes(kind))
        throw Error('only production seeds use a CMake overlay');
    const pin = pinFor(profile, kind, {env, file, root});
    const hit = restored(digests, kind);
    if (pin || hit) {
        if (env.CREXX_QA_SEED_MODE === 'candidate') throw Error('candidate seed cannot be a restore');
        if (hit && pin && pin.digest !== hit) throw Error('wrong approved seed digest');
        return; // The publisher verifies immutable inputs without repackaging.
    }
    fs.mkdirSync(output, {recursive: true});
    temp(tmpdir(), work => {
        const prefix = path.join(work, 'export');
        if (kind === 'bootstrap-library') {
            const files = {};
            for (const rel of BOOTSTRAP_LIBRARY_FILES) {
                const src = path.join(build, rel);
                if (!stat(src)?.isFile() || !stat(src).size)
                    throw Error('missing stage-0 bootstrap-library output ' + rel);
                files[rel] = hash(fs.readFileSync(src));
            }
            copyVerifiedSet(build, prefix, BOOTSTRAP_LIBRARY_FILES, files, 'bootstrap-library');
            const meta = {schema: 1, compatibility: compatibility(profile, kind, root), files};
            fs.writeFileSync(path.join(prefix, 'bootstrap-library.json'), JSON.stringify(meta) + '\n');
        } else {
            const source = installed || path.join(work, 'installed');
            if (!installed) run('cmake', ['--install', build, '--component', 'qa-bootstrap-tools', '--prefix', source]);
            const lines = read(path.join(source, 'bootstrap.manifest')).trimEnd().split(/\r?\n/);
            const header = lines.filter(line => !line.startsWith('SHA256='));
            const files = {};
            for (const line of lines) {
                const match = /^SHA256=([a-f0-9]{64})  (.+)$/.exec(line);
                if (match && tools(profile).includes(match[2])) files[match[2]] = match[1];
            }
            copyPair(source, prefix, profile, files);
            fs.writeFileSync(path.join(prefix, 'host.json'), JSON.stringify({header, files}) + '\n');
        }
        const parser = profile.startsWith('windows-') || env.CREXX_QA_SEED_MODE === 'candidate'
            ? 'disabled'
            : (fs.existsSync(path.join(output, 'parser-revision')) ? read(path.join(output, 'parser-revision')).trim() : 'disabled');
        run(process.execPath, [path.join(__dirname, 'qa-package.cjs'), 'pack', kind,
            path.join(output, kind + '.tar.gz'), prefix], {stdio: 'inherit',
            env: {...env, CREXX_QA_PROFILE: profile, CREXX_QA_DSL_REVISION: parser}});
    });
}

function main() {
    const action = process.argv[2];
    const required = {
        select: [],
        promote: ['run', 'digest', 'previous'],
        rollback: ['toFile', 'previous'],
        candidate: ['output', 'digests'],
        stage: ['packages', 'output', 'digests'],
        export: ['build', 'output']
    };
    if (!Object.hasOwn(required, action)) throw Error('expected select, promote, rollback, candidate, stage or export');
    const keys = ['profile', 'kind', ...required[action]];
    const options = Object.fromEntries([...keys, 'digests'].map(key => [key, {type: 'string'}]));
    const {values} = parseArgs({args: process.argv.slice(3), options});
    for (const key of keys) if (!Object.hasOwn(values, key)) throw Error('missing --' + key);
    checkSlot(values.profile, values.kind);
    if (action === 'select') console.log(pinFor(values.profile, values.kind)?.digest ?? 'unselected');
    else ({promote, rollback, candidate, stage, export: exportPair})[action](values);
}

module.exports = {
    LANES,
    PROFILES,
    BOOTSTRAP_LIBRARY_FILES,
    checkSlot,
    validate,
    recordFile,
    validateCandidate,
    policy,
    pinFor,
    compatibility,
    stage,
    candidate,
    promote,
    rollback,
    exportPair,
    exportSeed: exportPair
};
if (require.main === module) {
    try { main(); }
    catch (error) { console.error('Seed verification failed:', error.message); process.exitCode = 1; }
}
