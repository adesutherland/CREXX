'use strict';

const {test} = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {execFileSync, spawnSync} = require('node:child_process');
const {create, cleanup} = require('../../tools/qa_workspace.cjs');
const plan = require('../qa-plan.cjs');
const seed = require('../qa-seed.cjs');
const pkg = require('../qa-package.cjs');
const stage = require('../qa-stage.cjs');
const actions = require('../qa-actions.cjs');

const REPO = path.resolve(__dirname, '../..');

test('bootstrap-library seed isolates toolchain-g0 from ordinary product B edits without masking product library rebuilds', t => {
    const root = create();
    t.after(() => cleanup(root));
    const host = 'linux-x86_64';
    const env = {CREXX_QA_DSL_REVISION: 'a'.repeat(40), CREXX_QA_PROFILE: host};

    // Export, pack, unpack and stage bootstrap-library with all 6 required stage0/unlinked artifacts
    const fakeBuild = path.join(root, 'build');
    for (const rel of seed.BOOTSTRAP_LIBRARY_FILES) {
        const full = path.join(fakeBuild, rel);
        fs.mkdirSync(path.dirname(full), {recursive: true});
        fs.writeFileSync(full, 'stage0-payload-' + rel);
    }
    const localProfile = process.platform === 'darwin'
        ? 'macos-' + (process.arch === 'arm64' ? 'arm64' : 'x86_64')
        : process.platform === 'win32' ? 'windows-msvc' : 'linux-x86_64';
    const savedEnv = {...process.env};
    t.after(() => { process.env = savedEnv; });
    process.env.CREXX_QA_PROFILE = localProfile;
    process.env.CREXX_QA_DSL_REVISION = 'a'.repeat(40);
    process.env.CREXX_QA_SEED_MODE = 'source';

    const outDir = path.join(root, 'exported');
    fs.mkdirSync(outDir, {recursive: true});
    fs.writeFileSync(path.join(outDir, 'parser-revision'), 'a'.repeat(40) + '\n');
    seed.exportPair({profile: localProfile, kind: 'bootstrap-library', build: fakeBuild, output: outDir});
    const tar = path.join(outDir, 'bootstrap-library.tar.gz');
    assert.ok(fs.existsSync(tar));

    const packages = path.join(root, 'packages');
    fs.mkdirSync(packages, {recursive: true});
    pkg.unpack('bootstrap-library', tar, path.join(packages, 'bootstrap-library'));

    // Verify seed.stage validates digest, compatibility and all 6 files, and rejects tampered files
    const importDir = path.join(root, 'import');
    const pinDigest = 'sha256:' + 'e'.repeat(64);
    const policyFile = path.join(root, 'approved-seeds.json');
    const record = {
        key: 'd'.repeat(64),
        digest: pinDigest,
        commit: 'f'.repeat(40),
        compatibility: seed.compatibility(localProfile, 'bootstrap-library', REPO)
    };
    fs.writeFileSync(policyFile, JSON.stringify({
        schema: 1,
        profiles: {[localProfile]: {'bootstrap-library': record}}
    }, null, 2) + '\n');

    process.env.CREXX_QA_SEED_MODE = 'approved';
    assert.throws(() => seed.stage({
        profile: localProfile, kind: 'bootstrap-library', packages, output: importDir, digests: {}
    }, {file: policyFile, root: REPO}), /not restored/);

    const targetMember = path.join(packages, 'bootstrap-library/stage0/rxfnsb/stage0/library.rxbin');
    const origBytes = fs.readFileSync(targetMember);
    fs.writeFileSync(targetMember, 'corrupted');
    assert.throws(() => seed.stage({
        profile: localProfile, kind: 'bootstrap-library', packages, output: importDir, digests: {'bootstrap-library': pinDigest}
    }, {file: policyFile, root: REPO}), /changed bootstrap-library member/);
    fs.writeFileSync(targetMember, origBytes);

    seed.stage({
        profile: localProfile, kind: 'bootstrap-library', packages, output: importDir, digests: {'bootstrap-library': pinDigest}
    }, {file: policyFile, root: REPO});
    for (const rel of seed.BOOTSTRAP_LIBRARY_FILES) {
        assert.equal(fs.readFileSync(path.join(importDir, 'bootstrap-library', rel), 'utf8'), 'stage0-payload-' + rel);
    }

    // Selective invalidation check:
    // With bootstrap-library pinned, an ordinary product B edit (`lib/rxfnsb/rexx/wordrep.crexx`)
    // MUST NOT invalidate `toolchain-g0`, `bootstrap-tools` or `bootstrap-library`,
    // and MUST genuinely invalidate `libraries`, `forge`, `product` and `fixtures`!
    const pinnedPin = (_h, k) => (k === 'bootstrap-tools' || k === 'bootstrap-library')
        ? {key: plan.hash('pin-' + k), digest: 'sha256:' + plan.hash('dig-' + k)}
        : null;
    const keyWith = (k, editedFile, pinFn = pinnedPin) => plan.sourceKey(
        k, host, editedFile ? ['100644 blob ' + plan.hash('edited') + '\t' + editedFile] : [], env, pinFn
    );

    for (const untouched of ['dependencies', 'foundation', 'boot-runtime', 'bootstrap-tools',
        'bootstrap-library', 'vm', 'public-rxc', 'bootstrap', 'toolchain-g0', 'native']) {
        assert.equal(
            keyWith(untouched, 'lib/rxfnsb/rexx/wordrep.crexx'),
            keyWith(untouched, null),
            `${untouched} must stay unchanged on ordinary product B edit when bootstrap-library is pinned`
        );
    }
    for (const rebuilt of ['libraries', 'forge', 'product', 'fixtures']) {
        assert.notEqual(
            keyWith(rebuilt, 'lib/rxfnsb/rexx/wordrep.crexx'),
            keyWith(rebuilt, null),
            `${rebuilt} must genuinely invalidate on ordinary product B edit`
        );
    }

    // When unpinned (`() => null`), `toolchain-g0` honestly invalidates on `lib/rxfnsb/rexx/wordrep.crexx`
    assert.notEqual(
        keyWith('toolchain-g0', 'lib/rxfnsb/rexx/wordrep.crexx', () => null),
        keyWith('toolchain-g0', null, () => null)
    );
});

test('granular ownership spares unaffected packages across QA/staging scripts, RXPA helpers and compiler exits', () => {
    const env = {CREXX_QA_DSL_REVISION: 'a'.repeat(40)};
    const countChanged = editedFile => {
        let changed = 0;
        for (const p of plan.profiles) {
            for (const k of plan.kinds(p)) {
                const before = plan.sourceKey(k, p, [], env, () => null);
                const after = plan.sourceKey(k, p, ['100644 blob ' + plan.hash('new') + '\t' + editedFile], env, () => null);
                if (before !== after) changed++;
            }
        }
        return changed;
    };

    // QA, staging, retention, preflight, dev and test-mode scripts invalidate 0 of 67 packages
    for (const qaOnly of [
        'scripts/qa-stage.cjs', 'scripts/qa-package.cjs', 'scripts/qa-actions.cjs',
        'scripts/qa-preflight.cjs', 'scripts/qa-reuse.cjs', 'scripts/steward.cjs',
        'scripts/crexx-dev.cjs', 'cmake/CrexxQaPortable.cmake', 'cmake/CrexxTestModes.cmake',
        'CMakePresets.json', '.github/workflows/build.yml'
    ]) {
        assert.equal(countChanged(qaOnly), 0, `${qaOnly} should invalidate 0 packages`);
    }

    assert.equal(countChanged('cmake/CrexxQaFixtures.cmake'), 2);
    assert.equal(countChanged('driver/CMakeLists.txt'), 5);
    // compiler/exits only invalidates libraries + forge + product (5*3=15) + fixtures (2) = 17, sparing toolchain-g0!
    assert.equal(countChanged('compiler/exits/CMakeLists.txt'), 17);
    // rxpa/RXPluginFunction.cmake spares dependencies, foundation, boot-runtime, bootstrap-tools, vm, public-rxc (30 packages spared!)
    assert.equal(countChanged('rxpa/RXPluginFunction.cmake'), 37);
});

test('repository Ninja graph deduplicates identical rxas.rxl grammar generation and retains imported provider edges', t => {
    const root = create();
    t.after(() => cleanup(root));

    // Configure real repo with a synthetic CREXX_QA_IMPORT supplying bootstrap-library + classlib_native + rxfnsc
    const fakeImport = path.join(root, 'qa-import');
    for (const rel of seed.BOOTSTRAP_LIBRARY_FILES) {
        const full = path.join(fakeImport, 'bootstrap-library', rel);
        fs.mkdirSync(path.dirname(full), {recursive: true});
        fs.writeFileSync(full, 'seed-' + rel);
    }
    for (const img of ['bin/classlib_native.rxbin', 'bin/rxfnsc.rxbin', 'bin/classlib.rxbin', 'bin/library.rxbin', 'bin/rxcexits.rxbin']) {
        const full = path.join(fakeImport, 'libraries', img);
        fs.mkdirSync(path.dirname(full), {recursive: true});
        fs.writeFileSync(full, 'imported-' + img);
    }

    const buildDir = path.join(root, 'repo-build');
    execFileSync('cmake', [
        '-S', REPO, '-B', buildDir, '-G', 'Ninja',
        '-DCMAKE_BUILD_TYPE=Release',
        '-DCREXX_BUILD_RESEARCH_COMPILERS=OFF',
        '-DENABLE_LLAMA=OFF',
        '-DENABLE_PARSER_MODE=OFF',
        '-DCREXX_ENABLE_JIT=OFF',
        '-DCREXX_ALLOW_NETWORK_DOWNLOADS=OFF',
        '-DCREXX_QA_IMPORT=' + fakeImport.replaceAll('\\', '/')
    ], {stdio: 'pipe'});

    const g = actions.graph(buildDir);

    // 1. Verify rxas.rxl runs generate.cmake ONCE across both stage0 and product rxfnsl/assemble
    const rxasGrammarGenerators = [...new Set(g.edges.values())].filter(e =>
        e.command.includes('langtools/cmake/generate.cmake') && e.command.includes('rxas.rxl'));
    assert.equal(rxasGrammarGenerators.length, 1, 'rxas.rxl must have exactly one shared source generator');
    assert.ok(g.edges.has('stage0/rxfnsl/assemble/llrxasgrammar.rxas'));
    assert.ok(g.edges.has('lib/rxfnsl/assemble/llrxasgrammar.rxas'));
    assert.match(g.edges.get('stage0/rxfnsl/assemble/llrxasgrammar.rxbin').command, /rxas-boot/);
    assert.doesNotMatch(g.edges.get('lib/rxfnsl/assemble/llrxasgrammar.rxbin').command, /rxas-boot/);

    // 2. Verify Stage-0 rxfnsb uses imported bootstrap-library (zero stage0/rxfnsb/rexx/*.crexx compile rules)
    const stage0BifCompiles = [...new Set(g.edges.values())].filter(e =>
        e.main.startsWith('stage0/rxfnsb/rexx/') && !e.main.endsWith('library-rexx.rxbin'));
    assert.equal(stage0BifCompiles.length, 0, 'imported bootstrap-library must skip 135 Stage-0 BIF compiles');

    // 3. Verify imported classlib_native and rxfnsc still depend on their native runtime .rxplugin providers
    const dot = execFileSync('ninja', ['-C', buildDir, '-t', 'graph', 'bin/classlib_native.rxbin', 'bin/rxfnsc.rxbin'], {
        encoding: 'utf8', maxBuffer: 64 << 20
    });
    for (const requiredPlugin of ['bin/rxid.rxplugin', 'bin/rx_keyaccess.rxplugin', 'bin/rxplatform.rxplugin', 'bin/rxcstream.rxplugin', 'bin/rxfs.rxplugin']) {
        assert.ok(dot.includes(`label="${requiredPlugin}"`), `imported library graph missing runtime provider ${requiredPlugin}`);
    }

    // 4. Verify CrexxBootstrap.cmake accepts FORMAT=4 host manifest (Stage-1 compilers without library.rxbin/rxcexits.rxbin)
    const fmt4Test = path.join(root, 'fmt4');
    fs.mkdirSync(fmt4Test, {recursive: true});
    const hostDir = path.join(fmt4Test, 'host');
    fs.mkdirSync(path.join(hostDir, 'bin/providers'), {recursive: true});
    fs.mkdirSync(path.join(hostDir, 'bin/messages'), {recursive: true});
    fs.writeFileSync(path.join(fmt4Test, 'CMakeLists.txt'), [
        'cmake_minimum_required(VERSION 3.24)',
        'project(fmt4_check C)',
        'set(CREXX_VERSION_CORE "1.0.0")',
        'set(CREXX_THREADED_VM_SUPPORTED OFF)',
        'set(CREXX_MESSAGE_CATALOGS)',
        'set(CMAKE_SOURCE_DIR "' + REPO.replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxToolDependencies.cmake').replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxBootstrap.cmake').replaceAll('\\', '/') + '")',
        'if(NOT TARGET crexx-host-rxc-b OR NOT TARGET crexx-host-rxas)',
        '  message(FATAL_ERROR "FORMAT=4 failed to import Stage-1 host compilers")',
        'endif()'
    ].join('\n') + '\n');
    // Populate minimal FORMAT=4 host files and inspect header generated by _crexx_bootstrap_inventory
    const probeDir = path.join(fmt4Test, 'probe');
    fs.writeFileSync(path.join(fmt4Test, 'probe.cmake'), [
        'cmake_minimum_required(VERSION 3.24)',
        'project(p C)',
        'set(CREXX_VERSION_CORE "1.0.0")',
        'set(CREXX_THREADED_VM_SUPPORTED OFF)',
        'set(CREXX_MESSAGE_CATALOGS)',
        'set(CMAKE_SOURCE_DIR "' + REPO.replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxRxasCatalog.cmake').replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxBootstrapManifest.cmake').replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxToolDependencies.cmake').replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxBootstrap.cmake').replaceAll('\\', '/') + '")',
        '_crexx_bootstrap_inventory(OFF)',
        'list(POP_FRONT _bootstrap_header)',
        'list(PREPEND _bootstrap_header "FORMAT=4")',
        'file(WRITE "${CMAKE_BINARY_DIR}/header.txt" "${_bootstrap_header}")'
    ].join('\n') + '\n');
    const probeSrc = path.join(fmt4Test, 'probe-src');
    fs.mkdirSync(probeSrc, {recursive: true});
    fs.copyFileSync(path.join(fmt4Test, 'probe.cmake'), path.join(probeSrc, 'CMakeLists.txt'));
    execFileSync('cmake', ['-S', probeSrc, '-B', probeDir, '-G', 'Ninja'], {stdio: 'pipe'});
    const headerLines = fs.readFileSync(path.join(probeDir, 'header.txt'), 'utf8').split(';');
    const exe = process.platform === 'win32' ? '.exe' : '';
    const fmt4Tools = [
        'rxc', 'rxc-boot', 'rxc-b', 'rxas', 'rxas-boot', 'rxlink', 'rxdas', 'rxcpack',
        'rxbvm', 'rxforge', 'rxlang', 'llrxascataloggen',
        'crexx-import-image', 'rxpa-contract', 'crexx-provider-package', 'crexx-contract'
    ].map(n => 'bin/' + n + exe).concat(['bin/providers/rx_hash.rxplugin', 'bin/rxfs.rxplugin']).sort();
    const shaLines = [];
    for (const rel of fmt4Tools) {
        const dst = path.join(hostDir, rel);
        fs.mkdirSync(path.dirname(dst), {recursive: true});
        fs.writeFileSync(dst, 'tool-' + rel, {mode: 0o755});
        shaLines.push('SHA256=' + plan.hash('tool-' + rel) + '  ' + rel);
    }
    fs.writeFileSync(path.join(hostDir, 'bootstrap.manifest'), [...headerLines, ...shaLines, ''].join('\n'));
    const res = spawnSync('cmake', ['-S', fmt4Test, '-B', path.join(fmt4Test, 'build'), '-G', 'Ninja', '-DCREXX_BOOTSTRAP_DIR=' + hostDir.replaceAll('\\', '/')], {encoding: 'utf8'});
    assert.equal(res.status, 0, res.stdout + res.stderr);
});

test('ordered (kind, version) layout pairs detect mismatched packageVersion bumps while preserving v1-only legacy keys', t => {
    const saved = {...plan.packageVersion};
    t.after(() => {
        for (const k of Object.keys(plan.packageVersion)) delete plan.packageVersion[k];
        Object.assign(plan.packageVersion, saved);
    });
    const env = {CREXX_QA_DSL_REVISION: 'a'.repeat(40)};
    const host = 'macos-arm64';

    // 1. Mismatched version bump regression (`toolchain-g0`=3, raising `libraries` 2 -> 3 must change `libraries`' own key)
    plan.packageVersion['toolchain-g0'] = 3;
    plan.packageVersion.libraries = 2;
    const libV2 = plan.sourceKey('libraries', host, [], env, () => null);
    const prodV2 = plan.sourceKey('product', host, [], env, () => null);

    plan.packageVersion.libraries = 3;
    const libV3 = plan.sourceKey('libraries', host, [], env, () => null);
    const prodV3 = plan.sourceKey('product', host, [], env, () => null);
    assert.notEqual(libV2, libV3, 'raising libraries 2 -> 3 under toolchain-g0=3 must change libraries sourceKey');
    assert.notEqual(prodV2, prodV3, 'raising libraries 2 -> 3 under toolchain-g0=3 must change downstream product sourceKey');

    // 2. Swapped version assignments `(3, 2)` vs `(2, 3)` must never collide
    plan.packageVersion['toolchain-g0'] = 2;
    plan.packageVersion.libraries = 3;
    const libSwapped = plan.sourceKey('libraries', host, [], env, () => null);
    assert.notEqual(libV2, libSwapped, '(toolchain-g0=3, libraries=2) must differ from (toolchain-g0=2, libraries=3)');

    // 3. v1-only closures omit `layout-versions` completely (legacy key compatibility)
    for (const k of Object.keys(plan.packageVersion)) plan.packageVersion[k] = 1;
    const foundationKey = plan.sourceKey('foundation', host, [], env, () => null);
    const expectedLegacyFoundation = plan.hash(JSON.stringify([
        'crexx-qa-v4', 'foundation', host, {}, null, 'Release-jit', null, null
    ]));
    assert.equal(foundationKey, expectedLegacyFoundation, 'v1-only closure must preserve exact legacy key encoding');

    // 4. Invalid packageVersion values fail closed
    plan.packageVersion.libraries = 0;
    assert.throws(() => plan.sourceKey('libraries', host, [], env, () => null), /invalid package version/);
});
