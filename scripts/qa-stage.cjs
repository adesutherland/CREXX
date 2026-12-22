'use strict';

// Split the exercised installation into independently restorable inputs.
// The seed overlays are never used as current distribution executables.
const fs = require('node:fs');
const os = require('node:os');
const {basename, dirname, join, parse, resolve} = require('node:path');
const {execFileSync} = require('node:child_process');
const {isDeepStrictEqual: equal, parseArgs} = require('node:util');
const {kinds, profile} = require('./qa-plan.cjs');
const pkg = require('./qa-package.cjs');
const {digest} = pkg;
const {files} = require('./release-archive.cjs');
const fixtures = require('./qa-fixtures.cjs');
const seed = require('./qa-seed.cjs');

const BASE = ['boot-runtime', 'public-rxc', 'vm', 'bootstrap'];
const HOST = [...BASE, 'toolchain-g0', 'libraries', 'product'];
const {G_MEMBERS} = fixtures;
const B_COMMAND = 'langtools/stage1-levelb/rxc-b-linked.rxbin';
const C_COMMAND = 'langtools/compilers/levelc/backend/opt/rxc-c-command-linked.rxbin';
const EXE = process.platform === 'win32' ? '.exe' : '';
const read = path => JSON.parse(fs.readFileSync(path));
const list = path => fs.existsSync(path) ? fs.readdirSync(path).sort() : [];
const dir = path => fs.lstatSync(path, {throwIfNoEntry: false})?.isDirectory();

function write(path, obj) {
    fs.mkdirSync(dirname(path), {recursive: true});
    fs.writeFileSync(path, JSON.stringify(obj) + '\n');
}
function copy(src, dest) {
    fs.mkdirSync(dirname(dest), {recursive: true});
    fs.copyFileSync(src, dest, fs.constants.COPYFILE_EXCL);
}
function tree(src, dest) {
    fs.cpSync(src, dest, {recursive: true, force: false, errorOnExist: true});
}
function fresh(path) {
    fs.mkdirSync(dirname(path), {recursive: true});
    fs.mkdirSync(path);
}

function hostKind(relative) {
    const name = basename(relative).replace(/\.exe$/, '');
    if (name === 'rxc') return 'public-rxc';
    if (['rxc-boot', 'rxas-boot'].includes(name)) return 'boot-runtime';
    if (['rxbvm', 'rxtvm'].includes(name) || /^(lib)?rxvm_jit_orc\./.test(name)) return 'vm';
    if (['rxc-b', 'rxas', 'rxlink', 'rxdas', 'rxlang', 'crexx-contract'].includes(name)) return 'toolchain-g0';
    if (['library.rxbin', 'rxcexits.rxbin'].includes(name)) return 'libraries';
    if (['rxc-c', 'rxpp', 'rxvme', 'rxbvme'].includes(name) || name.endsWith('.rexx')) return 'product';
    return 'bootstrap';
}

function installedKind(relative) {
    const name = basename(relative).replace(/\.exe$/, '');
    if (/^librxstdlib_forge.*\.a$/.test(name)) return 'forge';
    if (name.endsWith('.rxbin')) return 'libraries';
    // The provider directory can also contain a private copy of librxbin.
    if (dirname(relative) === 'bin') {
        const lib = /^(?:lib)?(.+)\.(?:a|lib)$/.exec(name)?.[1];
        if (['rxbin', 'platform'].includes(lib)) return 'foundation';
        if (['rxclib', 'rxcc_lib'].includes(lib)) return 'public-rxc';
        if (['rxaslib', 'rxc_boot_lib'].includes(lib)) return 'boot-runtime';
        if (['rxdaslib'].includes(lib)) return 'bootstrap';
        if (['rxvm', 'rxbvm_audit'].includes(name) || name.endsWith('.rxvmplugin') ||
            /^(?:lib)?(?:rxb?vml|rxvmmemory|rxvmref|rxvmplugin|rxvm_.*)\.(?:a|lib|dll|so)$/.test(name))
            return 'vm';
    }
    if (/\.(rxplugin|rxvmplugin|lib|a|so|dylib|dll)$/.test(name) || ['crexxsaa', 'rxlean'].includes(name))
        return 'native';
    return 'product';
}

// Bind the target proof from the actual Forge invocation to the installed
// launcher, which may have been signed or relocated since linking.
function proveIsa(build, parts, hits, packages) {
    if (!pkg.portable('forge')) return;
    const launchers = {'llrxas-launcher-forge': 'rxas', 'llrxlink-launcher-forge': 'rxlink',
        'llrxdas-launcher-forge': 'rxdas', 'llcrexx-contract-launcher-forge': 'crexx-contract',
        'rxlang-forge': 'rxlang', 'llperf-launcher-forge': 'llperf',
        'rxc-b-launcher-forge': 'rxc-b', 'rxc-c-launcher-forge': 'rxc-c', 'llrexx-launcher-forge': 'llrexx'};
    const verified = new Set();
    const archive = 'bin/librxstdlib_forge.a';
    const target = 'x86-64';
    if (hits.has('forge')) {
        const saved = read(join(packages, 'forge/isa.json'));
        if (saved.target === target && saved.files[archive] === digest(join(parts, 'forge', archive)))
            verified.add('bin/rxvme' + EXE);
    }
    const cache = join(build, 'qa-forge');
    for (const file of list(cache).filter(name => name.endsWith('.o.json'))) {
        const obj = 'objects/' + file.slice(0, -5);
        const proof = read(join(cache, file));
        if (proof.sha256 !== digest(join(parts, 'forge', obj))) throw Error('changed Forge object');
        verified.add(obj);
        if (proof.output === basename(archive)) {
            if (proof.sha256 !== digest(join(parts, 'forge', archive)))
                throw Error('installed Forge archive differs from verified output');
            verified.add(archive);
            verified.add('bin/rxvme' + EXE);
        } else {
            const launcher = launchers[parse(proof.output).name];
            if (launcher) verified.add('bin/' + launcher + EXE);
        }
    }
    for (const kind of ['forge', 'toolchain-g0', 'product']) {
        if (hits.has(kind)) continue;
        const root = join(parts, kind);
        const hashes = Object.fromEntries(files(root).map(name => [name, digest(join(root, name))]));
        const expected = [...pkg.isaMembers(kind, hashes)];
        if (kind === 'forge' && !expected.includes(archive)) throw Error('missing native Forge archive');
        for (const name of expected) if (!verified.has(name) || !hashes[name])
            throw Error('missing baseline Forge evidence for ' + name);
        write(join(root, 'isa.json'), {schema: 1, target, files: Object.fromEntries(expected.map(n => [n, hashes[n]]))});
    }
}

function stage0LevelLMembers(build, dest) {
    const retain = name => copy(join(build, name), join(dest, name));
    for (const name of list(join(build, 'stage0/rxfnsl/rexx')).filter(n => /^ll.*\.rxbin$/.test(n))) {
        retain('stage0/rxfnsl/rexx/' + name);
        retain('stage0/rxfnsl/rexx/' + name.replace(/\.rxbin$/, '.rxas'));
    }
}

function productLevelLMembers(build, dest) {
    const retain = name => copy(join(build, name), join(dest, name));
    for (const kind of ['rexx', 'rxas']) retain('lib/rxfnsb/' + kind + '/library-' + kind + '.rxbin');
    for (const path of ['lib/rxfnsl/rexx', 'lib/rxfnsl/analysis',
                         'lib/rxfnsl/rxas', 'lib/rxfnsl/assemble', 'lib/rxfnsl/execute']) {
        for (const name of list(join(build, path)).filter(n => /^ll.*\.rxbin$/.test(n))) {
            retain(path + '/' + name);
            if (path.endsWith('/rexx')) retain(path + '/' + name.replace(/\.rxbin$/, '.rxas'));
        }
    }
}

function levelLMembers(build, dest) {
    stage0LevelLMembers(build, dest);
    productLevelLMembers(build, dest);
}

function partition(build, core, installed, parts, hits, packages) {
    const header = [];
    const members = Object.fromEntries(HOST.map(k => [k, {}]));
    const lines = fs.readFileSync(join(installed, 'bootstrap.manifest'), 'utf8').trimEnd().split(/\r?\n/);
    for (const line of lines) {
        if (!line.startsWith('SHA256=')) { header.push(line); continue; }
        const [, sha, name] = /^SHA256=([0-9a-f]{64})  (bin\/.+)$/.exec(line);
        pkg.safe(name, new Set());
        const kind = hostKind(name);
        if (digest(join(installed, name)) !== sha) throw Error('bootstrap changed during collection ' + name);
        members[kind][name] = sha;
        copy(join(installed, name), join(parts, kind, name));
    }
    for (const kind of HOST) write(join(parts, kind, 'host.json'), {header, files: members[kind]});
    // Exercise the same installed module, including its published import
    // directory, after composing packages on a different runner.
    if (!hits.has('product')) {
        for (const rel of ['gcd.crexx', 'functions/array-formatting/array_formatting_example.crexx',
                           'functions/array-formatting/arrayformatdemo.rxbin'])
            copy(join(core, 'examples', rel), join(parts, 'product', 'examples', rel));
    }
    for (const rel of files(join(core, 'bin'))) {
        const name = 'bin/' + rel;
        if (!Object.hasOwn(members[hostKind(name)], name)) copy(join(core, name), join(parts, installedKind(name), name));
    }
    if (!hits.has('bootstrap-library')) {
        const root = join(parts, 'bootstrap-library');
        const libFiles = {};
        for (const rel of seed.BOOTSTRAP_LIBRARY_FILES) {
            copy(join(build, rel), join(root, rel));
            libFiles[rel] = digest(join(root, rel));
        }
        write(join(root, 'bootstrap-library.json'), {
            schema: 1,
            compatibility: seed.compatibility(profile(), 'bootstrap-library'),
            files: libFiles
        });
    }
    if (!hits.has('libraries')) {
        // Preserve product Level B/L intermediate members and Level G/C outputs.
        const libRoot = join(parts, 'libraries');
        productLevelLMembers(build, libRoot);
        for (const name of [...fixtures.gMembers(), C_COMMAND])
            copy(join(build, name), join(libRoot, name));
    }
    if (!hits.has('toolchain-g0')) {
        const root = join(parts, 'toolchain-g0');
        for (const name of ['rxfnsl', 'rxfnsl-rxas', 'rxfnsl-rxas-assemble', 'rxfnsl-analysis']) {
            const rel = 'stage0/bin/' + name + '.rxbin';
            copy(join(build, rel), join(root, rel));
        }
        copy(join(build, B_COMMAND), join(root, B_COMMAND));
        stage0LevelLMembers(build, root);
        for (const step of ['L1', 'L2']) copy(join(build, 'langtools/bootstrap', step, 'llsyntax.rxas'),
            join(root, step, 'llsyntax.rxas'));
    }
    if (!hits.has('dependencies')) {
        const root = join(parts, 'dependencies');
        const dependencies = {};
        for (const file of ['lemon' + EXE, 'lempar.c', 're2c' + EXE]) {
            const name = 'bin/' + file;
            copy(join(build, 'third_party', file.startsWith('re2c') ? 're2c' : 'lemon', file), join(root, name));
            dependencies[name] = digest(join(root, name));
        }
        write(join(root, 'dependencies.json'), dependencies);
    }
    const forge = join(parts, 'forge');
    for (const name of list(join(build, 'qa-forge')).filter(n => n.endsWith('.o')))
        copy(join(build, 'qa-forge', name), join(forge, 'objects', name));
    write(join(forge, 'forge.json'), Object.fromEntries(files(forge).map(name => [name, digest(join(forge, name))])));
    proveIsa(build, parts, hits, packages);
}

function locateLibraryImage(packages, name) {
    const inLibraries = join(packages, 'libraries', name);
    if (fs.existsSync(inLibraries)) return {file: inLibraries, owner: 'libraries'};
    const inLegacyToolchain = join(packages, 'toolchain-g0', name);
    if (fs.existsSync(inLegacyToolchain)) return {file: inLegacyToolchain, owner: 'toolchain-g0'};
    throw Error('missing library image ' + name);
}

function verifyFixtureLibraries(packages, present) {
    if (![...BASE, 'toolchain-g0', 'libraries'].every(kind => present.has(kind)))
        throw Error('incomplete VM provider inputs');
    const root = join(packages, 'fixtures');
    const record = read(join(root, 'fixtures.json'));
    if (record.schema !== 1 || record.configuration !== 'Release' || record.key !== pkg.sourceKey('fixtures') ||
        !equal(record.files, fixtures.hashes(root, fixtures.files))) throw Error('incompatible fixture files');
    const expected = {};
    for (const name of fixtures.libraries) {
        const located = locateLibraryImage(packages, name);
        expected[name] = digest(located.file);
        if (['bin/library.rxbin', 'bin/rxcexits.rxbin'].includes(name) && expected[name] !== record.files[name])
            throw Error('incompatible fixture ' + name);
    }
    if (!equal(record.libraries, expected)) throw Error('incompatible fixture library inventory');
}

function usablePackages(packages, required = false) {
    const present = new Set(kinds().filter(kind => packages && dir(join(packages, kind))));
    const missing = kinds().filter(kind => !present.has(kind));
    if (required && missing.length) throw Error('missing packages ' + missing.join(', '));
    if (present.has('fixtures')) {
        try { verifyFixtureLibraries(packages, present); }
        catch (error) {
            if (required) throw error;
            console.log('Skipping VM fixtures:', error.message);
            present.delete('fixtures');
        }
    }
    return present;
}

function mergeTree(src, dest) {
    for (const rel of files(src)) {
        const target = join(dest, rel);
        if (!fs.existsSync(target)) copy(join(src, rel), target);
    }
}

function compose(packages, output, required = false, digests = process.env.QA_DIGESTS, {selected, built = []} = {}) {
    const present = usablePackages(packages, required);
    if (selected) {
        if (required || selected.some(kind => !present.has(kind)))
            throw Error('cannot reconstruct published build inputs');
        for (const kind of present) if (!selected.includes(kind)) present.delete(kind);
        if (present.has('fixtures')) verifyFixtureLibraries(packages, present);
    }
    const have = (...names) => names.every(k => present.has(k));
    fresh(output);
    const restored = typeof digests === 'string' ? JSON.parse(digests || '{}') : digests;
    for (const seedKind of ['bootstrap-tools', 'bootstrap-library']) {
        const local = have(seedKind) && (restored == null || built.includes(seedKind));
        if (have(seedKind) && !local && !restored[seedKind])
            throw Error('missing registry digest for ' + seedKind);
        if (have(seedKind) || restored?.[seedKind] || seed.pinFor(profile(), seedKind))
            seed.stage({profile: profile(), kind: seedKind, packages, output, digests: local ? null : restored}, {local});
    }
    if (dir(join(output, 'bootstrap-library/stage0'))) {
        mergeTree(join(output, 'bootstrap-library/stage0'), join(output, 'stage0'));
    }
    for (const kind of ['dependencies', 'forge', 'fixtures', 'foundation', 'native', ...BASE])
        if (present.has(kind)) tree(join(packages, kind), join(output, kind));
    if (!have(...BASE)) return present;

    const layers = [...BASE];
    let format = 3;
    if (present.has('toolchain-g0')) {
        layers.push('toolchain-g0');
        const root = join(packages, 'toolchain-g0');
        if (digest(join(root, 'L1/llsyntax.rxas')) !== digest(join(root, 'L2/llsyntax.rxas')))
            throw Error('Level L generator failed to converge');
        copy(join(root, B_COMMAND), join(output, B_COMMAND));
        for (const rel of ['stage0', 'lib/rxfnsb', 'lib/rxfnsl'])
            if (dir(join(root, rel))) mergeTree(join(root, rel), join(output, rel));

        const g0Host = read(join(root, 'host.json'));
        const legacyBundledRuntime = Object.hasOwn(g0Host.files || {}, 'bin/library.rxbin');
        const hasLibrariesHost = present.has('libraries') && fs.existsSync(join(packages, 'libraries/host.json'));
        if (hasLibrariesHost) {
            layers.push('libraries');
            format = 2;
        } else if (legacyBundledRuntime) {
            format = 2;
        } else {
            // FORMAT=4 exposes the Stage-1 compilers without stale library/exit
            // runtime images so edited product libraries rebuild cleanly.
            format = 4;
        }
        if ((format === 2) && present.has('product')) {
            format = 1;
            layers.push('product');
        }
    }
    const host = join(output, format === 3 ? 'seed' : 'host');
    const hashes = {};
    const seen = new Set();
    let header;
    for (const kind of layers) {
        const root = join(packages, kind);
        const manifest = read(join(root, 'host.json'));
        header ??= manifest.header;
        if (!equal(header, manifest.header) || header[0] !== 'FORMAT=1') throw Error('mixed bootstrap headers');
        for (const [name, sha] of Object.entries(manifest.files)) {
            pkg.safe(name, seen);
            const src = join(root, name);
            const expectedOwner = hostKind(name);
            const validOwner = expectedOwner === kind || (kind === 'toolchain-g0' && expectedOwner === 'libraries');
            if (!name.startsWith('bin/') || !fs.lstatSync(src).isFile() || !validOwner || digest(src) !== sha)
                throw Error('invalid bootstrap entry ' + name);
            copy(src, join(host, name));
            hashes[name] = sha;
        }
    }
    const lines = Object.keys(hashes).sort().map(name => 'SHA256=' + hashes[name] + '  ' + name);
    fs.writeFileSync(join(host, 'bootstrap.manifest'), ['FORMAT=' + format, ...header.slice(1), ...lines, ''].join('\n'));
    if (format === 3) return present;
    if (have('libraries')) {
        const libPkg = join(packages, 'libraries');
        for (const rel of ['lib/rxfnsb', 'lib/rxfnsl'])
            if (dir(join(libPkg, rel))) mergeTree(join(libPkg, rel), join(output, rel));
        copy(join(libPkg, C_COMMAND), join(output, C_COMMAND));
        if (dir(join(libPkg, G_MEMBERS)))
            tree(join(libPkg, G_MEMBERS), join(output, G_MEMBERS));
        const full = format === 1 && have('product', 'native', 'foundation', 'forge');
        const prefix = join(output, full ? 'product' : 'libraries');
        if (full) tree(join(packages, 'product', 'examples'), join(prefix, 'examples'));
        const binKinds = new Set([...layers, 'libraries', ...(full ? ['foundation', 'native', 'forge'] : [])]);
        for (const kind of binKinds) {
            const bin = join(packages, kind, 'bin');
            for (const name of files(bin)) {
                const dst = join(prefix, 'bin', name);
                if (!fs.existsSync(dst)) copy(join(bin, name), dst);
            }
        }
    }
    if (required) {
        for (const [name, option] of [['lemon', '-x'], ['re2c', '--version']])
            execFileSync(join(output, 'dependencies/bin', name + EXE), [option], {stdio: 'inherit'});
        for (const [dirPath, option] of [[host, '--bootstrap'], [join(output, 'product'), '--books-only']])
            execFileSync(process.execPath, [join(__dirname, 'qa-installed.cjs'), dirPath, option], {stdio: 'inherit'});
        console.log('Verified restored packages and consumers:', kinds().join(' '));
    }
    return present;
}

function reportHits(present) {
    if (process.env.QA_DIGESTS === undefined) return;
    const restored = Object.entries(JSON.parse(process.env.QA_DIGESTS || '{}')).filter(([kind]) => present.has(kind));
    const digests = Object.fromEntries(restored);
    fs.appendFileSync(process.env.GITHUB_OUTPUT,
        'hits=' + Object.keys(digests).join(' ') + '\ndigests=' + JSON.stringify(digests) + '\n');
}

function collect(build, core, output, packages) {
    fresh(output);
    if (!EXE) {
        const source = read(join(build, 'qa-fixture-config.json')).DSLSH_SOURCE_DIR;
        const parser = execFileSync('git', ['-C', source, 'rev-parse', 'HEAD'], {encoding: 'utf8'}).trim();
        process.env.CREXX_QA_DSL_REVISION = parser;
        fs.writeFileSync(join(output, 'parser-revision'), parser + '\n');
    } else process.env.CREXX_QA_DSL_REVISION = 'disabled';
    const hits = usablePackages(packages);
    const built = kinds().filter(k => !hits.has(k));
    // Preserve the exact original registry inputs even on a partial hit.
    // The local members of a mixed readback still go through seed validation.
    const digests = JSON.parse(process.env.QA_RESTORED_DIGESTS || '{}');
    const selection = {reused: [...hits], built, digests};
    require('./qa-reuse.cjs').buildInputs(profile(), selection, '');
    write(join(output, 'selection.json'), selection);
    const work = fs.mkdtempSync(join(os.tmpdir(), 'qa-stage-'));
    try {
        if (!built.length) return compose(packages, join(work, 'test'), true, digests);
        const installed = join(work, 'installed');
        const parts = join(work, 'parts');
        const restored = join(work, 'restored');
        fs.mkdirSync(restored);
        execFileSync('cmake', ['--install', build, '--component', 'bootstrap', '--prefix', installed],
            {stdio: ['ignore', 'ignore', 'inherit']});
        partition(build, core, installed, parts, hits, packages);
        if (built.includes('fixtures')) fixtures.collect(build, join(parts, 'fixtures'));
        if (built.includes('bootstrap-tools'))
            seed.exportPair({profile: profile(), kind: 'bootstrap-tools', build, output, installed});
        if (built.includes('bootstrap-library'))
            seed.exportPair({profile: profile(), kind: 'bootstrap-library', build, output});
        for (const kind of kinds()) {
            const dest = join(restored, kind);
            if (hits.has(kind)) {
                tree(join(packages, kind), dest);
                continue;
            }
            const archive = join(output, kind + '.tar.gz');
            if (!['bootstrap-tools', 'bootstrap-library'].includes(kind)) pkg.pack(kind, archive, join(parts, kind));
            pkg.unpack(kind, archive, dest);
        }
        compose(restored, join(work, 'test'), true, digests, {built});
    } finally { fs.rmSync(work, {recursive: true}); }
}

module.exports = {hostKind, installedKind, compose, partition, collect, reportHits, levelLMembers,
    stage0LevelLMembers, productLevelLMembers, usablePackages, proveIsa, verifyFixtureLibraries,
    B_COMMAND, C_COMMAND, G_MEMBERS};
if (require.main === module) {
    const action = process.argv[2];
    const {values} = parseArgs({args: process.argv.slice(3), options: {output: {type: 'string'},
        build: {type: 'string'}, core: {type: 'string'}, packages: {type: 'string'}, require: {type: 'boolean'}}});
    const output = resolve(values.output);
    if (action === 'collect') collect(resolve(values.build), resolve(values.core), output, values.packages);
    else if (action === 'compose') reportHits(compose(resolve(values.packages), output, values.require));
    else throw Error('expected compose or collect');
}
