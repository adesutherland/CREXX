'use strict';

// Zero-Python developer fast-path orchestrator for cREXX laptop workflows.
// Standard `cmake -S . -B build` remains the untouched source-build default.
// Opt-in presets (`docs`, `app-fast`, `lib-dev`, `compiler-debug`) consume
// cryptographically verified host tools staged under `cmake-build-host-cache/`.
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {createHash} = require('node:crypto');
const {execFileSync, spawnSync} = require('node:child_process');
const {parseArgs} = require('node:util');
const actions = require('./qa-actions.cjs');
const installed = require('./qa-installed.cjs');
const stage = require('./qa-stage.cjs');
const preflight = require('./qa-preflight.cjs');

const ROOT = path.resolve(__dirname, '..');
const REPO = 'adesutherland/CREXX';
const CACHE_DIR_NAME = 'cmake-build-host-cache';

const WORKFLOWS = {
    docs: {
        preset: 'docs',
        buildDirName: 'cmake-build-docs',
        hostVariant: 'current',
        needsHostTools: true,
        defaultTargets: [],
        defaultTestLabel: 'docs',
        defaultTestRegex: '^(rxunicode_contract_surface|gate_f_levelb_bridge_inspection)$',
        alwaysRunTests: true,
        untouched: ['rxc', 'rxc-boot', 'rxc-b', 'rxc-c', 'rxas', 'rxlink', 'rxlang', 'rxbvm', 'rxtvm', 'Level L bootstrap']
    },
    'app-fast': {
        preset: 'app-fast',
        buildDirName: 'cmake-build-app',
        hostVariant: 'current',
        needsHostTools: true,
        defaultTargets: ['crexx-examples'],
        defaultTestLabel: '^qa-applications$',
        untouched: ['rxc', 'rxc-boot', 'rxc-b', 'rxc-c', 'rxas', 'rxlink', 'rxlang', 'Level L bootstrap', 'imported standard libraries']
    },
    'lib-dev': {
        preset: 'lib-dev',
        buildDirName: 'cmake-build-lib',
        hostVariant: 'current-stage1',
        needsHostTools: true,
        defaultTargets: ['library', 'classlib', 'rxfnsg', 'rxfnsc'],
        defaultTestLabel: 'essential',
        untouched: ['rxc', 'rxc-boot', 'rxc-b', 'rxas', 'rxas-boot', 'rxlink', 'rxlang', 'Stage-0/1 compiler bootstrap']
    },
    'compiler-debug': {
        preset: 'compiler-debug',
        buildDirName: 'cmake-build-compiler',
        hostVariant: null,
        needsHostTools: false,
        defaultTargets: ['rxc', 'rxas', 'rxlink', 'rxbvm'],
        defaultTestLabel: 'essential',
        untouched: ['existing cmake-build-debug / cmake-build-release trees']
    }
};

const CLEAN_TARGETS = {
    cache: [CACHE_DIR_NAME],
    docs: ['cmake-build-docs'],
    'app-fast': ['cmake-build-app'],
    'lib-dev': ['cmake-build-lib'],
    'compiler-debug': ['cmake-build-compiler'],
    all: [CACHE_DIR_NAME, 'cmake-build-docs', 'cmake-build-app', 'cmake-build-lib', 'cmake-build-compiler']
};

const STAGE1_OMITTED_TOOLS = new Set(['rxc-c', 'rxpp', 'rxvme', 'rxbvme']);
const STAGE1_OMITTED_RUNTIME = new Set([
    'bin/library.rxbin', 'bin/rxcexits.rxbin',
    'bin/maclib.rexx', 'bin/macsys.rexx', 'bin/mathlib.rexx', 'bin/syslib.rexx'
]);

const sha256 = bytes => createHash('sha256').update(bytes).digest('hex');
const sha256File = file => sha256(fs.readFileSync(file));

function detectLocalProfile(env = process.env) {
    if (env.CREXX_QA_PROFILE) return env.CREXX_QA_PROFILE;
    if (process.platform === 'darwin') return process.arch === 'arm64' ? 'macos-arm64' : 'macos-x86_64';
    if (process.platform === 'win32') return env.MSYSTEM ? 'windows-mingw' : 'windows-msvc';
    return 'linux-x86_64';
}

function defaultJobs() {
    if (process.platform === 'darwin' && process.arch === 'arm64') return 30;
    if (process.platform === 'win32') return 4;
    return Math.max(4, Math.min(16, os.cpus()?.length || 8));
}

function defaultBuildJobs() {
    if (process.platform === 'win32') return 4;
    return Math.max(4, Math.min(12, os.cpus()?.length || 8));
}

function probeHostContract(root = ROOT, {jit = false, runTool = execFileSync} = {}) {
    const versionFile = path.join(root, 'VERSION');
    const versionRaw = fs.existsSync(versionFile) ? fs.readFileSync(versionFile, 'utf8').trim() : '1.0.0';
    const versionCore = (/^([0-9]+\.[0-9]+\.[0-9]+)/.exec(versionRaw)?.[1]) || '1.0.0';
    const messagesDir = path.join(root, 'messages');
    const catalogs = fs.existsSync(messagesDir)
        ? fs.readdirSync(messagesDir).filter(f => f.endsWith('.msg')).sort().map(f => path.join(messagesDir, f).replaceAll('\\', '/')).join(';')
        : '';
    const threadedSupported = process.platform === 'win32' && !process.env.MSYSTEM ? 'OFF' : 'ON';

    const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'crexx-dev-probe-'));
    try {
        const srcDir = path.join(tmp, 'src');
        const binDir = path.join(tmp, 'bin');
        fs.mkdirSync(srcDir, {recursive: true});
        const rootSlash = root.replaceAll('\\', '/');
        fs.writeFileSync(path.join(srcDir, 'CMakeLists.txt'), [
            'cmake_minimum_required(VERSION 3.24)',
            'project(crexx_host_probe C)',
            `set(CREXX_VERSION_CORE "${versionCore}")`,
            `set(CREXX_THREADED_VM_SUPPORTED ${threadedSupported})`,
            `set(CREXX_MESSAGE_CATALOGS "${catalogs}")`,
            `set(CMAKE_SOURCE_DIR "${rootSlash}")`,
            `include("${rootSlash}/cmake/CrexxRxasCatalog.cmake")`,
            `include("${rootSlash}/cmake/CrexxBootstrapManifest.cmake")`,
            `include("${rootSlash}/cmake/CrexxToolDependencies.cmake")`,
            `include("${rootSlash}/cmake/CrexxBootstrap.cmake")`,
            `_crexx_bootstrap_inventory(${jit ? 'ON' : 'OFF'})`,
            'file(WRITE "${CMAKE_BINARY_DIR}/header.txt" "${_bootstrap_header}")',
            'file(WRITE "${CMAKE_BINARY_DIR}/files.txt" "${_bootstrap_files}")',
            'file(WRITE "${CMAKE_BINARY_DIR}/mingw.txt" "${MINGW}")',
            'file(WRITE "${CMAKE_BINARY_DIR}/jit_rel.txt" "${_crexx_jit_file}")'
        ].join('\n') + '\n');
        runTool('cmake', ['-S', srcDir, '-B', binDir, '-G', 'Ninja'], {stdio: ['ignore', 'pipe', 'pipe']});
        const header = fs.readFileSync(path.join(binDir, 'header.txt'), 'utf8').split(';').filter(Boolean);
        const files = fs.readFileSync(path.join(binDir, 'files.txt'), 'utf8').split(';').filter(Boolean).sort();
        const jitFile = fs.readFileSync(path.join(binDir, 'jit_rel.txt'), 'utf8').trim();
        const headerMap = Object.fromEntries(header.map(line => {
            const eq = line.indexOf('=');
            return [line.slice(0, eq), line.slice(eq + 1)];
        }));
        const mingw = /^(1|TRUE|ON)$/i.test(fs.readFileSync(path.join(binDir, 'mingw.txt'), 'utf8').trim());
        return {header, headerMap, files, jitFile, versionCore, mingw};
    } finally {
        fs.rmSync(tmp, {recursive: true});
    }
}

function listTreeEntries(rootDir) {
    const files = [];
    const symlinks = [];
    function walk(cur) {
        for (const ent of fs.readdirSync(cur, {withFileTypes: true})) {
            const full = path.join(cur, ent.name);
            const rel = path.relative(rootDir, full).replaceAll('\\', '/');
            const lst = fs.lstatSync(full);
            if (lst.isSymbolicLink()) {
                symlinks.push(rel);
                continue;
            }
            if (lst.isDirectory()) walk(full);
            else if (lst.isFile()) files.push(rel);
        }
    }
    if (fs.existsSync(rootDir)) walk(rootDir);
    return {files: files.sort(), symlinks: symlinks.sort()};
}

function stage4FilesFromFull(fullFiles) {
    return fullFiles.filter(rel => {
        if (STAGE1_OMITTED_RUNTIME.has(rel)) return false;
        const base = path.posix.basename(rel).replace(/\.exe$/i, '');
        if (path.posix.dirname(rel) === 'bin' && STAGE1_OMITTED_TOOLS.has(base)) return false;
        return true;
    }).sort();
}

function parseBootstrapManifest(manifestPath) {
    const lst = fs.lstatSync(manifestPath, {throwIfNoEntry: false});
    if (!lst) throw Error(`Missing bootstrap.manifest at ${manifestPath}`);
    if (lst.isSymbolicLink() || !lst.isFile()) throw Error(`bootstrap.manifest must be a regular non-symlink file: ${manifestPath}`);
    const raw = fs.readFileSync(manifestPath, 'utf8');
    const lines = raw.trimEnd().split(/\r?\n/);
    const header = [];
    const files = {};
    let seenSha = false;
    for (const line of lines) {
        if (line.startsWith('SHA256=')) {
            seenSha = true;
            const m = /^SHA256=([0-9a-f]{64})  (.+)$/.exec(line);
            if (!m) throw Error(`Malformed SHA256 record in bootstrap.manifest: ${line}`);
            if (Object.hasOwn(files, m[2])) throw Error(`Duplicate file entry in bootstrap.manifest: ${m[2]}`);
            files[m[2]] = m[1];
        } else {
            if (seenSha) throw Error('Malformed bootstrap.manifest: header line after SHA256 records');
            header.push(line);
        }
    }
    if (!header.length || !/^FORMAT=[1234]$/.test(header[0])) {
        throw Error(`Unsupported or missing FORMAT header in ${manifestPath}`);
    }
    const headerMap = Object.fromEntries(header.map(line => {
        const eq = line.indexOf('=');
        if (eq <= 0) throw Error(`Malformed header field in bootstrap.manifest: ${line}`);
        return [line.slice(0, eq), line.slice(eq + 1)];
    }));
    return {raw, header, headerMap, files};
}

function verifyBootstrapPrefix(prefixDir, {root = ROOT, expectedFormat = null, contract = null, smokeExec = false, runTool = execFileSync} = {}) {
    const resolvedPrefix = path.resolve(prefixDir);
    const lst = fs.lstatSync(resolvedPrefix, {throwIfNoEntry: false});
    if (!lst || lst.isSymbolicLink() || !lst.isDirectory()) {
        throw Error(`Host bootstrap directory is missing or a symlink: ${resolvedPrefix}`);
    }
    const manifestPath = path.join(resolvedPrefix, 'bootstrap.manifest');
    const parsed = parseBootstrapManifest(manifestPath);
    const format = parsed.header[0];
    if (expectedFormat && format !== expectedFormat) {
        throw Error(`Expected ${expectedFormat} in ${manifestPath}, got ${format}`);
    }
    const hasJit = parsed.headerMap.JIT === 'ON';
    const hostContract = contract || probeHostContract(root, {jit: hasJit, runTool});
    const expectedHeader = [format, ...hostContract.header.slice(1)];
    for (let i = 0; i < expectedHeader.length; i++) {
        if (parsed.header[i] !== expectedHeader[i]) {
            const field = expectedHeader[i].split('=')[0];
            throw Error(`Incompatible host bootstrap ${field}: expected ${expectedHeader[i]}, got ${parsed.header[i] || 'missing'}`);
        }
    }

    let expectedFiles = hostContract.files.slice();
    if (format === 'FORMAT=4') {
        expectedFiles = stage4FilesFromFull(expectedFiles);
    } else if (format === 'FORMAT=2') {
        expectedFiles = expectedFiles.filter(rel => {
            if (['bin/maclib.rexx', 'bin/macsys.rexx', 'bin/mathlib.rexx', 'bin/syslib.rexx'].includes(rel)) return false;
            const base = path.posix.basename(rel).replace(/\.exe$/i, '');
            return !(path.posix.dirname(rel) === 'bin' && STAGE1_OMITTED_TOOLS.has(base));
        });
    }
    if (hostContract.mingw) {
        const binDir = path.join(resolvedPrefix, 'bin');
        if (fs.existsSync(binDir)) {
            for (const f of fs.readdirSync(binDir)) {
                if (f.toLowerCase().endsWith('.dll') && !expectedFiles.includes('bin/' + f)) expectedFiles.push('bin/' + f);
            }
            expectedFiles.sort();
        }
    }

    const {files: diskFiles, symlinks} = listTreeEntries(resolvedPrefix);
    if (symlinks.length) {
        throw Error(`Rejected symlink(s) inside host bootstrap prefix: ${symlinks.join(', ')}`);
    }
    const nonManifestDisk = diskFiles.filter(f => f !== 'bootstrap.manifest');
    for (const req of expectedFiles) {
        if (!Object.hasOwn(parsed.files, req)) throw Error(`bootstrap.manifest omits required host file ${req}`);
        if (!nonManifestDisk.includes(req)) throw Error(`Host bootstrap prefix is partial/missing ${req}`);
    }
    for (const extra of nonManifestDisk) {
        if (!expectedFiles.includes(extra)) throw Error(`Unexpected unlisted file in host bootstrap prefix: ${extra}`);
    }
    for (const [rel, expectedSha] of Object.entries(parsed.files)) {
        const full = path.join(resolvedPrefix, rel);
        const st = fs.statSync(full, {throwIfNoEntry: false});
        if (!st?.isFile() || st.size === 0) throw Error(`Missing or empty host tool ${rel}`);
        const actualSha = sha256File(full);
        if (actualSha !== expectedSha) {
            throw Error(`Corrupt host bootstrap file ${rel}: SHA-256 mismatch (expected ${expectedSha}, got ${actualSha})`);
        }
    }
    const canonicalLines = [...expectedHeader, ...expectedFiles.map(f => `SHA256=${parsed.files[f]}  ${f}`), ''].join('\n');
    if (parsed.raw.replaceAll('\r\n', '\n') !== canonicalLines) {
        throw Error('Malformed or non-canonical bootstrap.manifest ordering');
    }

    if (smokeExec) {
        const exe = process.platform === 'win32' ? '.exe' : '';
        const rxc = path.join(resolvedPrefix, 'bin/rxc' + exe);
        const res = spawnSync(rxc, ['-h'], {encoding: 'utf8'});
        if (res.error || res.status !== 0) {
            throw Error(`Verified host rxc failed smoke execution (${res.status}): ${res.stderr || res.error?.message || ''}`);
        }
    }

    return {
        ok: true,
        prefix: resolvedPrefix,
        format,
        files: expectedFiles,
        fileCount: expectedFiles.length,
        header: parsed.headerMap,
        manifestSha256: sha256(Buffer.from(canonicalLines, 'utf8'))
    };
}

function copyRegularFile(src, dst) {
    const lst = fs.lstatSync(src, {throwIfNoEntry: false});
    if (!lst || lst.isSymbolicLink() || !lst.isFile() || lst.size === 0) {
        throw Error(`Expected non-empty regular file at ${src}`);
    }
    fs.mkdirSync(path.dirname(dst), {recursive: true});
    fs.copyFileSync(src, dst, fs.constants.COPYFILE_EXCL);
    fs.chmodSync(dst, lst.mode & 0o777);
}

function populateHostCacheFromBootstrap(sourceBootstrapDir, {
    root = ROOT,
    cacheRoot = path.join(root, CACHE_DIR_NAME),
    sourceLabel = 'local-bootstrap',
    commit = null,
    extraProductDir = null,
    smokeExec = true,
    runTool = execFileSync
} = {}) {
    const jitProbePath = probeHostContract(root, {jit: true, runTool}).jitFile;
    const hasJit = fs.lstatSync(path.join(sourceBootstrapDir, jitProbePath), {throwIfNoEntry: false})?.isFile() === true;
    const contract = probeHostContract(root, {jit: hasJit, runTool});
    const verifiedSource = verifyBootstrapPrefix(sourceBootstrapDir, {
        root, expectedFormat: 'FORMAT=1', contract, smokeExec, runTool
    });

    fs.mkdirSync(cacheRoot, {recursive: true});
    const staging = fs.mkdtempSync(path.join(cacheRoot, '.stage-'));
    try {
        const nextCurrent = path.join(staging, 'current');
        const nextStage1 = path.join(staging, 'current-stage1');
        const nextImport = path.join(staging, 'qa-import');

        // MinGW discovers adjacent dependency DLLs at install time. Both
        // prefixes must use the verified inventory, including those DLLs.
        const fullFiles = verifiedSource.files;
        const fullHashes = {};
        for (const rel of fullFiles) {
            const src = path.join(sourceBootstrapDir, rel);
            const dst = path.join(nextCurrent, rel);
            copyRegularFile(src, dst);
            fullHashes[rel] = sha256File(dst);
        }
        const fmt1Text = [
            ...contract.header,
            ...fullFiles.map(f => `SHA256=${fullHashes[f]}  ${f}`),
            ''
        ].join('\n');
        if (sha256(Buffer.from(fmt1Text, 'utf8')) !== verifiedSource.manifestSha256)
            throw Error('Host files changed during staging');
        fs.writeFileSync(path.join(nextCurrent, 'bootstrap.manifest'), fmt1Text);

        // 2. Stage FORMAT=4 Stage-1 compilers-only prefix (no stale library.rxbin/rxcexits.rxbin for lib-dev!)
        const stage1Files = stage4FilesFromFull(fullFiles);
        const fmt4Header = ['FORMAT=4', ...contract.header.slice(1)];
        for (const rel of stage1Files) {
            copyRegularFile(path.join(nextCurrent, rel), path.join(nextStage1, rel));
        }
        const fmt4Text = [
            ...fmt4Header,
            ...stage1Files.map(f => `SHA256=${fullHashes[f]}  ${f}`),
            ''
        ].join('\n');
        fs.writeFileSync(path.join(nextStage1, 'bootstrap.manifest'), fmt4Text);

        // 3. Stage `qa-import/product/bin/*.rxbin` for `app-fast`
        for (const rt of ['bin/library.rxbin', 'bin/rxcexits.rxbin']) {
            if (fs.existsSync(path.join(nextCurrent, rt))) {
                copyRegularFile(path.join(nextCurrent, rt), path.join(nextImport, 'product', rt));
            }
        }
        if (extraProductDir && fs.existsSync(path.join(extraProductDir, 'bin'))) {
            for (const entry of fs.readdirSync(path.join(extraProductDir, 'bin')).sort()) {
                if (!entry.endsWith('.rxbin')) continue;
                const dst = path.join(nextImport, 'product/bin', entry);
                if (!fs.existsSync(dst)) {
                    copyRegularFile(path.join(extraProductDir, 'bin', entry), dst);
                }
            }
        }

        // Re-verify both staged directories before atomic swap
        verifyBootstrapPrefix(nextCurrent, {root, expectedFormat: 'FORMAT=1', contract, smokeExec: false, runTool});
        verifyBootstrapPrefix(nextStage1, {root, expectedFormat: 'FORMAT=4', contract, smokeExec: false, runTool});

        for (const [sub, stagedDir] of [['current', nextCurrent], ['current-stage1', nextStage1], ['qa-import', nextImport]]) {
            if (!fs.existsSync(stagedDir)) continue;
            const live = path.join(cacheRoot, sub);
            const old = path.join(staging, 'old-' + sub);
            if (fs.existsSync(live)) fs.renameSync(live, old);
            fs.renameSync(stagedDir, live);
        }

        const provenance = {
            schema: 1,
            profile: detectLocalProfile(),
            source: sourceLabel,
            commit: commit || null,
            updatedAt: new Date().toISOString(),
            hostAbi: verifiedSource.header.HOST_ABI,
            hostOs: verifiedSource.header.HOST_OS,
            hostArch: verifiedSource.header.HOST_ARCH,
            rxbin: verifiedSource.header.RXBIN,
            catalogFingerprint: verifiedSource.header.CREXX_RXAS_CATALOG_FINGERPRINT,
            format1ManifestSha256: sha256(Buffer.from(fmt1Text, 'utf8')),
            format4ManifestSha256: sha256(Buffer.from(fmt4Text, 'utf8'))
        };
        fs.writeFileSync(path.join(cacheRoot, 'provenance.json'), JSON.stringify(provenance, null, 2) + '\n');
        return {ok: true, cacheRoot, provenance};
    } finally {
        fs.rmSync(staging, {recursive: true});
    }
}

function parseGithubOutput(text) {
    const out = {};
    for (const line of (text || '').split(/\r?\n/)) {
        const eq = line.indexOf('=');
        if (eq > 0) out[line.slice(0, eq)] = line.slice(eq + 1);
    }
    return out;
}

function fetchTools({
    root = ROOT,
    cacheRoot = path.join(root, CACHE_DIR_NAME),
    fromBootstrap = '',
    fromPackages = '',
    fromBuild = '',
    commit = '',
    requestedParser = '',
    restoredDigests = null,
    offline = false,
    planOnly = false,
    smokeExec = true,
    env = process.env,
    runTool = execFileSync
} = {}) {
    const profile = detectLocalProfile(env);
    const provPath = path.join(cacheRoot, 'provenance.json');
    const hasExisting = fs.existsSync(path.join(cacheRoot, 'current/bootstrap.manifest')) &&
        fs.existsSync(path.join(cacheRoot, 'current-stage1/bootstrap.manifest'));

    if (planOnly) {
        let cacheState = 'MISS';
        let detail = 'No verified host cache staged yet';
        if (hasExisting) {
            try {
                const v = verifyBootstrapPrefix(path.join(cacheRoot, 'current'), {root, expectedFormat: 'FORMAT=1', runTool});
                cacheState = 'VERIFIED_HIT';
                detail = `ABI=${v.header.HOST_ABI}, RXBIN=${v.header.RXBIN}, manifest=${v.manifestSha256.slice(0, 16)}`;
            } catch (err) {
                cacheState = 'INVALID';
                detail = err.message;
            }
        }
        return {
            ok: true,
            plan: true,
            action: 'fetch-tools',
            offline,
            profile,
            cacheRoot,
            downloadsAndHostTools: fromBootstrap
                ? `Local bootstrap prefix: ${path.resolve(fromBootstrap)}`
                : fromPackages
                    ? `Local unpacked QA packages: ${path.resolve(fromPackages)}`
                    : fromBuild
                        ? `Local CMake build install (--component bootstrap): ${path.resolve(fromBuild)}`
                        : offline
                            ? `OFFLINE (${cacheState}: ${detail})`
                            : `Authenticated GHCR qa-* host composition for ${profile} (${REPO})`,
            cacheState,
            detail,
            provenance: fs.existsSync(provPath) ? JSON.parse(fs.readFileSync(provPath, 'utf8')) : null
        };
    }

    if (fromBootstrap) {
        return populateHostCacheFromBootstrap(path.resolve(fromBootstrap), {
            root, cacheRoot, sourceLabel: 'local-bootstrap', commit: commit || null, smokeExec, runTool
        });
    }

    if (fromBuild) {
        const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'crexx-dev-install-'));
        try {
            const prefix = path.join(tmp, 'bootstrap');
            runTool('cmake', ['--install', path.resolve(fromBuild), '--component', 'bootstrap', '--prefix', prefix], {
                stdio: ['ignore', 'pipe', 'pipe']
            });
            return populateHostCacheFromBootstrap(prefix, {
                root, cacheRoot, sourceLabel: 'local-build', commit: commit || null,
                extraProductDir: path.resolve(fromBuild), smokeExec, runTool
            });
        } finally {
            fs.rmSync(tmp, {recursive: true});
        }
    }

    if (fromPackages) {
        const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'crexx-dev-compose-'));
        try {
            const composed = path.join(tmp, 'composed');
            const effectiveDigests = restoredDigests ?? (env.QA_DIGESTS ? JSON.parse(env.QA_DIGESTS) : null);
            const savedProfile = process.env.CREXX_QA_PROFILE;
            process.env.CREXX_QA_PROFILE = profile;
            try {
                stage.compose(path.resolve(fromPackages), composed, false, effectiveDigests);
            } finally {
                if (savedProfile === undefined) delete process.env.CREXX_QA_PROFILE;
                else process.env.CREXX_QA_PROFILE = savedProfile;
            }
            const hostDir = path.join(composed, 'host');
            if (!fs.existsSync(path.join(hostDir, 'bootstrap.manifest'))) {
                throw Error(`Package directory ${fromPackages} lacks a complete FORMAT=1 host layer (need boot-runtime, public-rxc, vm, bootstrap, toolchain-g0, libraries, product)`);
            }
            return populateHostCacheFromBootstrap(hostDir, {
                root, cacheRoot, sourceLabel: 'local-qa-packages', commit: commit || null,
                extraProductDir: fs.existsSync(path.join(composed, 'product')) ? path.join(composed, 'product') : null,
                smokeExec, runTool
            });
        } finally {
            fs.rmSync(tmp, {recursive: true});
        }
    }

    if (offline) {
        if (!hasExisting) {
            throw Error('Offline mode requested (`--offline`), and no verified host cache exists in ' + cacheRoot + '. Pass --from-bootstrap/--from-build or use `compiler-debug` for an offline source build.');
        }
        const v1 = verifyBootstrapPrefix(path.join(cacheRoot, 'current'), {root, expectedFormat: 'FORMAT=1', smokeExec, runTool});
        verifyBootstrapPrefix(path.join(cacheRoot, 'current-stage1'), {root, expectedFormat: 'FORMAT=4', smokeExec: false, runTool});
        return {
            ok: true,
            offline: true,
            reusedExistingCache: true,
            cacheRoot,
            manifestSha256: v1.manifestSha256,
            provenance: fs.existsSync(provPath) ? JSON.parse(fs.readFileSync(provPath, 'utf8')) : null
        };
    }

    // Authenticated network pull via repository `qa-package-exchange.cjs` (`OPERATION=restore`).
    const targetSha = (commit || runTool('git', ['-C', root, 'rev-parse', 'HEAD'], {encoding: 'utf8', env}).trim());
    if (!/^[0-9a-f]{40}$/i.test(targetSha)) {
        throw Error('Unable to resolve a 40-character source commit SHA for QA package restore');
    }

    const toolProbeEnv = {...env};
    delete toolProbeEnv.GH_TOKEN;
    delete toolProbeEnv.GITHUB_TOKEN;
    try {
        runTool('gh', ['--version'], {stdio: ['ignore', 'pipe', 'pipe'], env: toolProbeEnv});
        runTool('oras', ['version'], {stdio: ['ignore', 'pipe', 'pipe'], env: toolProbeEnv});
    } catch {
        throw Error('Network host-tool restore requires installed `gh` and `oras` CLIs (or use `--offline`, `--from-build`, or `--from-bootstrap`).');
    }

    let token = (env.GH_TOKEN || env.GITHUB_TOKEN || '').trim();
    if (!token) {
        try {
            token = runTool('gh', ['auth', 'token'], {
                encoding: 'utf8',
                stdio: ['ignore', 'pipe', 'pipe'],
                env
            }).trim();
        } catch {
            token = '';
        }
    }
    if (!token) {
        throw Error('Authenticated GitHub token unavailable; sign in via `gh auth login` or use `--offline` / `--from-build`.');
    }

    let actor = (env.GITHUB_ACTOR || '').trim();
    if (!actor) {
        try {
            const actorEnv = {...toolProbeEnv, GH_TOKEN: token};
            actor = runTool('gh', ['api', 'user', '--jq', '.login'], {
                encoding: 'utf8',
                stdio: ['ignore', 'pipe', 'pipe'],
                env: actorEnv
            }).trim();
        } catch {
            actor = '';
        }
    }
    if (!actor) actor = 'x-access-token';

    const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'crexx-dev-net-'));
    fs.chmodSync(tmp, 0o700);
    try {
        const runnerTemp = path.join(tmp, 'runner-temp');
        fs.mkdirSync(runnerTemp, {mode: 0o700});
        // `qa-package-exchange.cjs` calls `fs.mkdirSync(DESTINATION)` on restore, so pkgDest must be fresh.
        const pkgDest = path.join(tmp, 'packages');
        const outFile = path.join(tmp, 'gh-out.txt');
        const envFile = path.join(tmp, 'gh-env.txt');
        const summaryFile = path.join(tmp, 'gh-summary.md');
        for (const f of [outFile, envFile, summaryFile]) {
            fs.writeFileSync(f, '', {mode: 0o600});
        }

        const exchangeEnv = {...env};
        delete exchangeEnv.GITHUB_TOKEN;
        delete exchangeEnv.GITHUB_WORKFLOW_REF;
        delete exchangeEnv.GITHUB_REF;
        delete exchangeEnv.GITHUB_EVENT_PATH;
        delete exchangeEnv.CREXX_QA_SEED_MODE;

        const explicitParser = (requestedParser || env.REQUESTED_PARSER || '').trim();
        if (explicitParser) {
            if (!/^[0-9a-f]{40}$/.test(explicitParser)) {
                throw Error(`Invalid 40-character parser revision: ${explicitParser}`);
            }
            exchangeEnv.REQUESTED_PARSER = explicitParser;
            delete exchangeEnv.CREXX_QA_DSL_REVISION;
        } else {
            delete exchangeEnv.REQUESTED_PARSER;
            // Unix parser is dynamic in qa-package-exchange.cjs; never send 'disabled' when unpinned.
            if (!/^[0-9a-f]{40}$/.test(exchangeEnv.CREXX_QA_DSL_REVISION || '')) {
                delete exchangeEnv.CREXX_QA_DSL_REVISION;
            }
        }

        Object.assign(exchangeEnv, {
            OPERATION: 'restore',
            KIND: 'auto',
            DESTINATION: pkgDest,
            CREXX_QA_PROFILE: profile,
            GITHUB_REPOSITORY: REPO,
            GITHUB_SHA: targetSha,
            GITHUB_ACTOR: actor,
            GITHUB_EVENT_NAME: 'local_restore',
            RUNNER_TEMP: runnerTemp,
            GITHUB_OUTPUT: outFile,
            GITHUB_ENV: envFile,
            GITHUB_STEP_SUMMARY: summaryFile,
            GH_TOKEN: token
        });

        runTool(process.execPath, [path.join(__dirname, 'qa-package-exchange.cjs')], {
            cwd: root,
            stdio: 'inherit',
            env: exchangeEnv
        });

        const exchangeOut = parseGithubOutput(fs.readFileSync(outFile, 'utf8'));
        if (!exchangeOut.path || exchangeOut.status === 'miss') {
            throw Error(`No verified QA packages restored for ${profile} (status=${exchangeOut.status || 'miss'})`);
        }
        const verifiedDigests = JSON.parse(exchangeOut.digests || '{}');
        return fetchTools({
            root,
            cacheRoot,
            fromPackages: pkgDest,
            restoredDigests: verifiedDigests,
            commit: targetSha,
            offline: true,
            planOnly: false,
            smokeExec,
            env,
            runTool
        });
    } finally {
        fs.rmSync(tmp, {recursive: true});
    }
}

function inspectTargetCommands(buildDir, targets, runTool = execFileSync) {
    if (!fs.existsSync(path.join(buildDir, 'build.ninja')) || !targets.length) {
        return {
            totalCommands: 0,
            nativeCompiles: 0,
            nativeCompileFiles: [],
            stage0Commands: 0,
            compilerProducerCommands: 0,
            compilerViolations: []
        };
    }
    const raw = runTool('ninja', ['-C', buildDir, '-t', 'commands', ...targets], {
        encoding: 'utf8',
        maxBuffer: 64 << 20
    }).trim();
    const cmds = raw ? raw.split(/\r?\n/).filter(Boolean) : [];
    const nativeCompileFiles = [];
    let stage0Commands = 0;
    const compilerViolations = [];
    const forbiddenDirs = /(?:^|[\\/])(?:compiler[\\/]CMakeFiles|assembler[\\/]CMakeFiles|linker[\\/]CMakeFiles|interpreter[\\/]CMakeFiles|cpacker[\\/]CMakeFiles|third_party[\\/](?:lemon|re2c)[\\/]CMakeFiles|langtools[\\/](?:bootstrap|stage1-levelb)|stage0[\\/])/;
    for (const c of cmds) {
        const norm = c.replaceAll('\\', '/');
        if (/(?:^|\/)(?:stage0|langtools\/bootstrap)\//.test(norm)) {
            stage0Commands++;
        }
        if (forbiddenDirs.test(norm)) {
            compilerViolations.push(norm.slice(0, 200));
        }
        if ((/(?:^|\s|\/)(?:cc|c\+\+|clang(?:\+\+)?|gcc|g\+\+|cl)(?:\.exe)?(?:\s|$)/i.test(norm)) &&
            /(?:\s|^)(?:-c|\/c)(?:\s|$)/.test(norm)) {
            const m = /(?:-c|\/c)\s+("[^"]+"|\S+)/.exec(norm);
            nativeCompileFiles.push(m ? m[1].replace(/^"|"$/g, '') : norm.slice(-80));
        }
    }
    return {
        totalCommands: cmds.length,
        nativeCompiles: nativeCompileFiles.length,
        nativeCompileFiles,
        stage0Commands,
        compilerProducerCommands: compilerViolations.length,
        compilerViolations: compilerViolations.slice(0, 8)
    };
}

function auditFastPathNoCompilerBuilds(workflowName, buildDir, targets, runTool = execFileSync) {
    if (workflowName === 'compiler-debug' || !targets.length) return null;
    const detail = inspectTargetCommands(buildDir, targets, runTool);
    if (detail.stage0Commands > 0 || detail.compilerProducerCommands > 0) {
        throw Error(
            `Fast-path ${workflowName} unexpectedly scheduled ${detail.compilerProducerCommands} compiler/bootstrap command(s) ` +
            `(stage0=${detail.stage0Commands}) for [${targets.join(', ')}]: ${detail.compilerViolations[0] || ''}`
        );
    }
    return detail;
}

function verifyHostDocsSnippets(hostPrefix, work, {root = ROOT, execute = spawnSync} = {}) {
    const tools = path.join(hostPrefix, 'bin');
    const exe = process.platform === 'win32' ? '.exe' : '';
    const vms = ['rxbvm', 'rxtvm'].filter(name => fs.statSync(path.join(tools, name + exe), {throwIfNoEntry: false})?.isFile());
    if (!vms.length) {
        throw Error(`Host bootstrap prefix at ${tools} has neither rxbvm nor rxtvm`);
    }
    const libImage = path.join(tools, 'library.rxbin');
    if (!fs.statSync(libImage, {throwIfNoEntry: false})?.isFile()) {
        throw Error(`FORMAT=1 host bootstrap prefix at ${tools} is missing library.rxbin`);
    }
    const env = {...process.env, CREXX_HOME: hostPrefix, PATH: tools + path.delimiter + (process.env.PATH || '')};
    const normalize = text => (text || '').replaceAll('\r\n', '\n');
    const file = name => path.join(work, name);
    const write = (name, data) => fs.writeFileSync(file(name + '.crexx'), data);

    function run(tool, args, expected, status = 0) {
        const executable = path.join(tools, tool + exe);
        const result = execute(executable, args, {cwd: work, env, encoding: 'utf8'});
        if (result.error) throw result.error;
        const stdout = normalize(result.stdout);
        const stderr = normalize(result.stderr);
        if (result.status !== status || (expected !== undefined && (stdout !== expected || stderr))) {
            throw Error(`${tool} ${args.join(' ')} returned ${result.status}, expected ${status} and ${JSON.stringify(expected)}\n${stdout}${stderr}`);
        }
        return stdout + stderr;
    }

    function compileAndVerify(name, source, expected, {flags = [], alsoRunUnlinked = false} = {}) {
        write(name, source);
        run('rxc', [...flags, '--no-exe-import', '-i', tools, '-o', name, name + '.crexx']);
        if (!fs.statSync(file(name + '.rxas'), {throwIfNoEntry: false})?.isFile() || fs.existsSync(file(name + '.rxbin'))) {
            throw Error(`rxc must produce only the .rxas compiler stage for ${name}`);
        }
        run('rxas', ['-o', name, name]);
        if (alsoRunUnlinked) {
            for (const vm of vms) {
                run(vm, [file(name + '.rxbin'), libImage], expected);
            }
        }
        run('rxlink', ['-o', name + '-linked', name + '.rxbin', libImage]);
        for (const vm of vms) {
            run(vm, [name + '-linked.rxbin'], expected);
        }
    }

    const helloPath = path.join(root, 'docs/books/crexx_programming_guide/examples/hello.crexx');
    const helloSource = fs.readFileSync(helloPath, 'utf8').replaceAll('\r\n', '\n');
    compileAndVerify('hello', helloSource, 'hello cRexx world!\n');
    if (!run('rxc', ['-h']).startsWith('cREXX Compiler')) {
        throw Error('Verified host rxc is not the public C compiler');
    }
    compileAndVerify('public_level_g', 'options levelg\nsay 6 * 7\n', '42\n');
    compileAndVerify('library_import', "options levelb\nimport rxfnsb\nsay upper(substr('abcde',2,3))\n", 'BCD\n', {flags: ['-n']});
    const imports = fs.readFileSync(file('library_import.rxas'), 'utf8').replaceAll('\r\n', '\n');
    for (const symbol of ['upper', 'substr']) {
        if (!imports.includes(`"rxfnsb.${symbol}"=".autoload" "library"`)) {
            throw Error(`Wrong packaged provider for rxfnsb.${symbol}`);
        }
    }
    compileAndVerify('driver_level_g', 'options levelg\nsay 7 * 6\n', '42\n', {alsoRunUnlinked: true});
    compileAndVerify('levelbtut1', installed.tutorial(), 'Hello Level B\nlength=4\n', {alsoRunUnlinked: true});

    write('broken', 'options levelb\nsay (\n');
    const diagnostic = run('rxc', ['-x', '--no-exe-import', '-o', 'broken', 'broken.crexx'], undefined, 2);
    if (!diagnostic.includes('#SYNTAX_ERROR') || fs.existsSync(file('broken.rxas'))) {
        throw Error('Expected syntax failure without output, got ' + diagnostic);
    }

    return {
        vmsTested: vms,
        verifiedSnippets: ['hello.crexx', 'public_level_g', 'library_import', 'driver_level_g', 'levelbtut1', 'syntax_error_guard']
    };
}

function summarizeDryRunBuild(buildDir, targets, runTool = execFileSync) {
    if (!fs.existsSync(path.join(buildDir, 'CMakeCache.txt')) || !fs.existsSync(path.join(buildDir, 'build.ninja'))) {
        const partial = fs.existsSync(path.join(buildDir, 'CMakeCache.txt'));
        return {
            configured: false,
            summary: partial
                ? 'incomplete/stale configure (CMakeCache.txt present without build.ninja; will re-run CMake)'
                : 'not yet configured (will configure with CMake Ninja preset)',
            counts: null
        };
    }
    const g = actions.graph(buildDir);
    const cmdDetail = inspectTargetCommands(buildDir, targets, runTool);
    const out = runTool('ninja', ['-C', buildDir, '-n', ...targets], {encoding: 'utf8', maxBuffer: 64 << 20});
    if (/ninja: no work to do\./.test(out)) {
        return {
            configured: true,
            upToDate: true,
            summary: `0 pending actions (build is up to date; target closure has ${cmdDetail.totalCommands} total rule command(s), ${cmdDetail.nativeCompiles} C compile(s), ${cmdDetail.stage0Commands} Stage-0 command(s))`,
            counts: {compiled: 0, archives: 0, links: 0, bytecode: 0, copies: 0},
            commandClosure: cmdDetail
        };
    }
    const stepLines = out.split(/\r?\n/).filter(l => /^\[\d+\/\d+\]\s/.test(l));
    const reconfiguringOnly = stepLines.length === 1 && /Re-running CMake/i.test(stepLines[0]);
    const reachable = {compiled: 0, archives: 0, links: 0, bytecode: 0, copies: 0};
    for (const e of new Set(g.edges.values())) reachable[actions.classifyEdge(e, buildDir, g)]++;
    return {
        configured: true,
        upToDate: stepLines.length === 0 && !reconfiguringOnly,
        reconfigurePending: reconfiguringOnly,
        plannedStepCount: reconfiguringOnly ? cmdDetail.totalCommands : stepLines.length,
        summary: reconfiguringOnly
            ? `CMake CONFIGURE_DEPENDS recheck pending; target closure via ninja -t commands has ${cmdDetail.totalCommands} command(s) (${cmdDetail.nativeCompiles} C compile(s), ${cmdDetail.stage0Commands} Stage-0 command(s))`
            : `${stepLines.length} Ninja step(s) scheduled (closure: ${cmdDetail.totalCommands} command(s), ${cmdDetail.nativeCompiles} C compile(s), ${cmdDetail.stage0Commands} Stage-0 command(s))`,
        graphTotals: reachable,
        commandClosure: cmdDetail
    };
}

function buildPlanReport(workflowName, {
    root = ROOT,
    cacheRoot = path.join(root, CACHE_DIR_NAME),
    buildDir = '',
    targets = null,
    testRegex = '',
    offline = false,
    runTool = execFileSync
} = {}) {
    const wf = WORKFLOWS[workflowName];
    if (!wf) throw Error(`Unknown workflow: ${workflowName}`);
    const resolvedBuild = buildDir ? path.resolve(buildDir) : path.join(root, wf.buildDirName);
    const effectiveTargets = targets !== null ? targets : wf.defaultTargets;
    const hostSub = wf.hostVariant ? path.join(cacheRoot, wf.hostVariant) : null;

    let hostStatus = {state: 'SOURCE_DEFAULT', detail: 'Deliberate local source compiler build (no CREXX_BOOTSTRAP_DIR)'};
    if (wf.needsHostTools) {
        if (fs.existsSync(path.join(hostSub, 'bootstrap.manifest'))) {
            try {
                const expectedFmt = wf.hostVariant === 'current-stage1' ? 'FORMAT=4' : 'FORMAT=1';
                const v = verifyBootstrapPrefix(hostSub, {root, expectedFormat: expectedFmt, smokeExec: false, runTool});
                hostStatus = {
                    state: 'VERIFIED_HIT',
                    format: v.format,
                    abi: v.header.HOST_ABI,
                    manifestSha256: v.manifestSha256,
                    detail: `${v.format} verified (${v.fileCount} files, ABI=${v.header.HOST_ABI}${offline ? ', OFFLINE' : ''})`
                };
            } catch (err) {
                hostStatus = {state: 'INVALID_CACHE', detail: err.message};
            }
        } else {
            hostStatus = {
                state: 'MISSING_CACHE',
                detail: offline
                    ? 'OFFLINE and host cache missing (will refuse build without surprise compiler rebuild)'
                    : 'Host cache missing; run `node scripts/crexx-dev.cjs fetch-tools` first'
            };
        }
    }

    const dry = summarizeDryRunBuild(resolvedBuild, effectiveTargets, runTool);

    const testSummary = workflowName === 'docs'
        ? `Host tutorial & book output validation (rxbvm/rxtvm) + ctest --no-tests=error -R ${JSON.stringify(testRegex || wf.defaultTestRegex)}`
        : testRegex
            ? `ctest --test-dir ${resolvedBuild} --no-tests=error -R ${JSON.stringify(testRegex)} -j ${defaultJobs()}`
            : `Label '${wf.defaultTestLabel}' (--no-tests=error -j ${defaultJobs()} when --run-tests is requested)`;

    return {
        ok: hostStatus.state === 'VERIFIED_HIT' || hostStatus.state === 'SOURCE_DEFAULT',
        plan: true,
        workflow: workflowName,
        preset: wf.preset,
        offline,
        buildDir: resolvedBuild,
        sections: {
            downloadsAndHostTools: hostStatus,
            cmakeAndNinjaTargets: {
                preset: wf.preset,
                targets: effectiveTargets,
                ...dry
            },
            testsSelected: testSummary,
            leftUntouched: wf.untouched
        }
    };
}

function formatPlanText(report) {
    const s = report.sections;
    const lines = [
        `=== cREXX Developer Fast-Path Plan: ${report.workflow} (preset: ${report.preset}${report.offline ? ', OFFLINE' : ''}) ===`,
        `1. Downloads / Host Tools : [${s.downloadsAndHostTools.state}] ${s.downloadsAndHostTools.detail}`,
        `2. CMake & Ninja Targets  : buildDir=${report.buildDir} targets=[${s.cmakeAndNinjaTargets.targets.join(', ') || 'none'}] -> ${s.cmakeAndNinjaTargets.summary}`,
        `3. Tests Selected         : ${s.testsSelected}`,
        `4. Left Untouched         : ${s.leftUntouched.join(', ')}`,
        `CREXX_QA_SUMMARY_V1 ${JSON.stringify({
            workflow: report.workflow,
            hostState: s.downloadsAndHostTools.state,
            buildDir: report.buildDir,
            targets: s.cmakeAndNinjaTargets.targets,
            offline: report.offline
        })}`
    ];
    return lines.join('\n');
}

function executeWorkflow(workflowName, {
    root = ROOT,
    sourceDir = root,
    cacheRoot = path.join(root, CACHE_DIR_NAME),
    buildDir = '',
    targets = null,
    testRegex = '',
    runTests = false,
    offline = false,
    planOnly = false,
    smokeExec = true,
    extraCMakeArgs = [],
    runTool = execFileSync
} = {}) {
    if (planOnly) {
        return buildPlanReport(workflowName, {root, cacheRoot, buildDir, targets, testRegex, offline, runTool});
    }
    const wf = WORKFLOWS[workflowName];
    if (!wf) throw Error(`Unknown workflow: ${workflowName}`);
    const resolvedBuild = buildDir ? path.resolve(buildDir) : path.join(root, wf.buildDirName);

    let verifiedHost = null;
    if (wf.needsHostTools) {
        const hostDir = path.join(cacheRoot, wf.hostVariant);
        const expectedFmt = wf.hostVariant === 'current-stage1' ? 'FORMAT=4' : 'FORMAT=1';
        if (!fs.existsSync(path.join(hostDir, 'bootstrap.manifest'))) {
            throw Error(`Verified host tools missing at ${hostDir}. Run \`node scripts/crexx-dev.cjs fetch-tools\` first (refusing surprise source compiler rebuild).`);
        }
        verifiedHost = verifyBootstrapPrefix(hostDir, {root, expectedFormat: expectedFmt, smokeExec, runTool});
    }

    let docsVerification = null;
    if (workflowName === 'docs') {
        const work = fs.mkdtempSync(path.join(os.tmpdir(), 'crexx-dev-docs-'));
        try {
            docsVerification = verifyHostDocsSnippets(path.join(cacheRoot, 'current'), work, {root});
        } finally {
            fs.rmSync(work, {recursive: true});
        }
    }

    const effectiveTargets = targets !== null ? targets : wf.defaultTargets;
    const cmakeCacheFile = path.join(resolvedBuild, 'CMakeCache.txt');
    const buildNinjaFile = path.join(resolvedBuild, 'build.ninja');
    if (!fs.existsSync(cmakeCacheFile) || !fs.existsSync(buildNinjaFile)) {
        const cfgArgs = [
            '-S', sourceDir,
            '-B', resolvedBuild,
            '-G', 'Ninja',
            `-DCMAKE_BUILD_TYPE=${(workflowName === 'app-fast' || workflowName === 'docs') ? 'Release' : 'Debug'}`,
            '-DBUILD_TESTING=ON',
            '-DCREXX_BUILD_RESEARCH_COMPILERS=OFF',
            '-DENABLE_LLAMA=OFF'
        ];
        if (workflowName !== 'compiler-debug') {
            cfgArgs.push('-DENABLE_PARSER_MODE=OFF');
        }
        if (workflowName === 'app-fast') cfgArgs.push('-DCREXX_EXAMPLE_HOST_TOOLS=ON');
        if (workflowName === 'lib-dev') cfgArgs.push('-DCREXX_LIBRARY_HOST_TOOLS=ON');
        if (offline || workflowName !== 'compiler-debug') {
            cfgArgs.push('-DCREXX_ALLOW_NETWORK_DOWNLOADS=OFF');
        }
        if (verifiedHost) {
            cfgArgs.push(`-DCREXX_BOOTSTRAP_DIR=${verifiedHost.prefix.replaceAll('\\', '/')}`);
            const qaImp = path.join(cacheRoot, 'qa-import');
            if ((workflowName === 'app-fast' || workflowName === 'docs') && fs.existsSync(qaImp)) {
                cfgArgs.push(`-DCREXX_QA_IMPORT=${qaImp.replaceAll('\\', '/')}`);
            }
        }
        if (workflowName === 'compiler-debug') {
            cfgArgs.push(`-DCREXX_QA_CTEST_JOBS=${defaultJobs()}`);
        }
        cfgArgs.push(...extraCMakeArgs);
        runTool('cmake', cfgArgs, {stdio: 'inherit'});
        if (!fs.existsSync(buildNinjaFile)) {
            throw Error(`CMake configure did not produce build.ninja in ${resolvedBuild}`);
        }
    } else {
        // Ensure warm CMakeLists.txt / CONFIGURE_DEPENDS edits regenerate build.ninja
        // and CTestTestfile.cmake before auditing target commands or running CTest.
        runTool('ninja', ['-C', resolvedBuild, 'build.ninja'], {stdio: 'inherit'});
    }

    const commandAudit = auditFastPathNoCompilerBuilds(workflowName, resolvedBuild, effectiveTargets, runTool);

    // Record ninja log length before build to report exact executed producer counts
    const logPath = path.join(resolvedBuild, '.ninja_log');
    const readLogOutputs = () => fs.existsSync(logPath)
        ? fs.readFileSync(logPath, 'utf8').trim().split(/\r?\n/).slice(1).map(r => r.split('\t')[3]?.replaceAll('\\', '/')).filter(Boolean)
        : [];
    const beforeCount = readLogOutputs().length;
    if (effectiveTargets.length) {
        runTool('ninja', ['-C', resolvedBuild, '-j', String(defaultBuildJobs()), ...effectiveTargets], {stdio: 'inherit'});
    }
    const executedOutputs = readLogOutputs().slice(beforeCount);
    const g = fs.existsSync(path.join(resolvedBuild, 'build.ninja')) ? actions.graph(resolvedBuild) : null;
    const counts = {compiled: 0, archives: 0, links: 0, bytecode: 0, copies: 0};
    if (g) {
        const seenEdges = new Set();
        for (const out of executedOutputs) {
            const rel = actions.relToBuild(resolvedBuild, path.resolve(resolvedBuild, out));
            const edge = g.edges.get(rel) || g.edges.get(out);
            const key = edge ? edge.main : rel;
            if (seenEdges.has(key)) continue;
            seenEdges.add(key);
            if (edge) counts[actions.classifyEdge(edge, resolvedBuild, g)]++;
        }
    }

    let testExecuted = false;
    const effectiveTestRegex = testRegex || (workflowName === 'docs' ? wf.defaultTestRegex : '');
    if (runTests || Boolean(effectiveTestRegex) || wf.alwaysRunTests) {
        const ctestArgs = [
            '--test-dir', resolvedBuild,
            '--output-on-failure',
            '--no-tests=error',
            '-j', String(defaultJobs())
        ];
        if (effectiveTestRegex) ctestArgs.push('-R', effectiveTestRegex);
        else ctestArgs.push('-L', wf.defaultTestLabel);
        runTool('ctest', ctestArgs, {stdio: 'inherit'});
        testExecuted = true;
    }

    return {
        ok: true,
        workflow: workflowName,
        buildDir: resolvedBuild,
        targets: effectiveTargets,
        offline,
        counts,
        commandClosure: commandAudit,
        testExecuted,
        ...(docsVerification ? {
            compiledCompilers: 0,
            vmsTested: docsVerification.vmsTested,
            verifiedSnippets: docsVerification.verifiedSnippets
        } : {})
    };
}

function refreshWorkflow({
    root = ROOT,
    sourceDir = root,
    cacheRoot = path.join(root, CACHE_DIR_NAME),
    tools = false,
    fromSource = '',
    buildDir = '',
    fromBootstrap = '',
    fromPackages = '',
    fromBuild = '',
    offline = false,
    planOnly = false,
    smokeExec = true,
    runTool = execFileSync
} = {}) {
    if (tools || (!fromSource && (fromBootstrap || fromPackages || fromBuild))) {
        return fetchTools({
            root, cacheRoot, fromBootstrap, fromPackages, fromBuild, offline, planOnly, smokeExec, runTool
        });
    }
    if (fromSource) {
        const wf = WORKFLOWS[fromSource];
        if (!['app-fast', 'lib-dev'].includes(fromSource))
            throw Error(`Expected --from-source <app-fast|lib-dev>, got ${fromSource}`);
        const resolvedBuild = buildDir ? path.resolve(buildDir) : path.join(root, wf.buildDirName);
        if (planOnly) {
            return {
                ok: true,
                plan: true,
                action: 'refresh-from-source',
                workflow: fromSource,
                buildDir: resolvedBuild,
                detail: `Will reconfigure ${resolvedBuild} without CREXX_BOOTSTRAP_DIR / CREXX_QA_IMPORT`
            };
        }
        runTool('cmake', [
            '-S', sourceDir, '-B', resolvedBuild, '-G', 'Ninja',
            // Example and library tests can use imported executables only
            // while the verified host prefix is selected.
            '-UCREXX_BOOTSTRAP_DIR', '-UCREXX_QA_IMPORT',
            '-UCREXX_EXAMPLE_HOST_TOOLS', '-UCREXX_LIBRARY_HOST_TOOLS'
        ], {stdio: 'inherit'});
        return {ok: true, action: 'refresh-from-source', workflow: fromSource, buildDir: resolvedBuild};
    }
    throw Error('refresh requires --tools or --from-source <app-fast|lib-dev>');
}

function cleanSelected(selection, {root = ROOT, planOnly = false} = {}) {
    if (!Object.hasOwn(CLEAN_TARGETS, selection)) {
        throw Error(`Unknown clean target ${JSON.stringify(selection)}: expected one of ${Object.keys(CLEAN_TARGETS).join(', ')}`);
    }
    const resolvedRoot = fs.realpathSync.native(root);
    const dirs = CLEAN_TARGETS[selection].map(name => path.join(resolvedRoot, name));
    for (const d of dirs) {
        const rel = path.relative(resolvedRoot, d);
        if (!rel || rel.startsWith('..') || path.isAbsolute(rel) || !/^cmake-build-(?:host-cache|docs|app|lib|compiler)$/.test(rel)) {
            throw Error(`Refusing to clean path outside managed crexx-dev directories: ${d}`);
        }
    }
    const existing = dirs.filter(d => fs.existsSync(d));
    if (planOnly) {
        return {ok: true, plan: true, action: 'clean', selection, wouldRemove: existing};
    }
    for (const d of existing) {
        fs.rmSync(d, {recursive: true});
    }
    return {ok: true, action: 'clean', selection, removed: existing};
}

function main(argv = process.argv.slice(2)) {
    const {values, positionals} = parseArgs({
        args: argv,
        allowPositionals: true,
        options: {
            plan: {type: 'boolean', default: false},
            offline: {type: 'boolean', default: false},
            json: {type: 'boolean', default: false},
            help: {type: 'boolean', short: 'h', default: false},
            'from-bootstrap': {type: 'string', default: ''},
            'from-packages': {type: 'string', default: ''},
            'from-build': {type: 'string', default: ''},
            'from-source': {type: 'string', default: ''},
            tools: {type: 'boolean', default: false},
            commit: {type: 'string', default: ''},
            target: {type: 'string', multiple: true},
            test: {type: 'string', default: ''},
            'run-tests': {type: 'boolean', default: false},
            'build-dir': {type: 'string', default: ''},
            'cache-dir': {type: 'string', default: ''}
        }
    });

    if (values.help || !positionals.length) {
        console.log([
            'Build cREXX examples, libraries, documentation or compilers',
            '  node scripts/crexx-dev.cjs fetch-tools [--from-bootstrap <dir> | --from-build <dir> | --from-packages <dir>] [--offline] [--plan]',
            '  node scripts/crexx-dev.cjs <docs|app-fast|lib-dev|compiler-debug> [--target <t>...] [--run-tests | --test <regex>] [--offline] [--plan]',
            '  node scripts/crexx-dev.cjs refresh [--tools | --from-source <app-fast|lib-dev>] [--offline] [--plan]',
            '  node scripts/crexx-dev.cjs clean <cache|docs|app-fast|lib-dev|compiler-debug|all> [--plan]',
            '  node scripts/crexx-dev.cjs preflight [build-dir]',
            'See docs/qa-bootstrap.md for prerequisites, examples and what each preset builds.'
        ].join('\n'));
        return;
    }

    const cmd = positionals[0];
    const cacheRoot = values['cache-dir'] ? path.resolve(values['cache-dir']) : path.join(ROOT, CACHE_DIR_NAME);
    let result;
    if (cmd === 'fetch-tools') {
        result = fetchTools({
            cacheRoot,
            fromBootstrap: values['from-bootstrap'],
            fromPackages: values['from-packages'],
            fromBuild: values['from-build'],
            commit: values.commit,
            offline: values.offline,
            planOnly: values.plan
        });
    } else if (Object.hasOwn(WORKFLOWS, cmd)) {
        if (positionals.length > 1 && !values.target?.length) throw Error('Use --target to select build targets');
        result = executeWorkflow(cmd, {
            cacheRoot,
            buildDir: values['build-dir'],
            targets: values.target?.length ? [...values.target, ...positionals.slice(1)] : null,
            testRegex: values.test,
            runTests: values['run-tests'] || Boolean(values.test),
            offline: values.offline,
            planOnly: values.plan
        });
        if (values.plan && !values.json) {
            console.log(formatPlanText(result));
            return;
        }
    } else if (cmd === 'refresh') {
        result = refreshWorkflow({
            cacheRoot,
            tools: values.tools,
            fromSource: values['from-source'],
            buildDir: values['build-dir'],
            fromBootstrap: values['from-bootstrap'],
            fromPackages: values['from-packages'],
            fromBuild: values['from-build'],
            offline: values.offline,
            planOnly: values.plan
        });
    } else if (cmd === 'clean') {
        if (!positionals[1]) throw Error('clean requires a selection: cache, docs, app-fast, lib-dev, compiler-debug, or all');
        result = cleanSelected(positionals[1], {planOnly: values.plan});
    } else if (cmd === 'preflight') {
        result = preflight.runPreflight({buildDir: positionals[1] ? path.resolve(positionals[1]) : null});
    } else {
        throw Error(`Unknown subcommand: ${cmd}`);
    }

    if (values.json || cmd !== 'preflight') {
        console.log(JSON.stringify(result, null, 2));
    }
}

module.exports = {
    WORKFLOWS,
    CLEAN_TARGETS,
    detectLocalProfile,
    probeHostContract,
    parseBootstrapManifest,
    verifyBootstrapPrefix,
    populateHostCacheFromBootstrap,
    fetchTools,
    inspectTargetCommands,
    auditFastPathNoCompilerBuilds,
    verifyHostDocsSnippets,
    buildPlanReport,
    formatPlanText,
    executeWorkflow,
    refreshWorkflow,
    cleanSelected,
    main
};

if (require.main === module) {
    try { main(); }
    catch (err) {
        console.error('crexx-dev failed:', err.message);
        process.exitCode = 1;
    }
}
