'use strict';

// Versioned, sealed, portable RXBIN VM qualification suite (`vm-qual-rxbin-v1`, Stage M4).
//
// Contract:
// - Built ONCE by normal uninstrumented producers (`exportSuite`), scanning every
//   emitted `.rxbin` for `cReXx008` magic and zero embedded host build/source paths.
// - Bound to an independent handwritten oracle (`interpreter/tests/vm_qual/expected.json`)
//   plus `(RXBIN=008, catalogue SHA-256, rxfs & rxhash RXPA contract SHA-256s)`.
// - Consumed across all supported hosts and concrete VMs (`rxbvm` + `rxtvm` on
//   Linux/macOS/MinGW; `rxbvm` on MSVC; plus JIT & `rxforge` AOT where supported)
//   with ZERO Rexx compiler, assembler, or linker invocations on the receiver.

const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {createHash} = require('node:crypto');
const {spawnSync} = require('node:child_process');
const {isDeepStrictEqual, parseArgs} = require('node:util');

const ROOT = path.resolve(__dirname, '..');
const SUITE_ID = 'vm-qual-rxbin-v1';
const MANIFEST_NAME = 'vm-qual-manifest.json';
const SUITE_DIR = path.join(ROOT, 'interpreter/tests/vm_qual');
const ORACLE_PATH = path.join(SUITE_DIR, 'expected.json');

const SUITE_SOURCES = [
    {stem: 'vm_qual_opcodes_types', linkWithLibrary: true, keepUnlinked: true, plugins: []},
    {stem: 'vm_qual_memory_lifetime', linkWithLibrary: true, keepUnlinked: false, plugins: []},
    {stem: 'vm_qual_signals_unwind', linkWithLibrary: true, keepUnlinked: false, plugins: []},
    {stem: 'vm_qual_rxpa_address', linkWithLibrary: false, keepUnlinked: true, plugins: ['rxfs.rxplugin', 'rx_hash.rxplugin']}
];

const DONOR_FIXTURES = ['test_context_output.rxbin', 'test_initializer_lineage.rxbin'];
const REQUIRED_ENTRIES = [...DONOR_FIXTURES];
for (const item of SUITE_SOURCES) {
    if (item.keepUnlinked) REQUIRED_ENTRIES.push(item.stem + '.rxbin');
    if (item.linkWithLibrary) REQUIRED_ENTRIES.push(item.stem + '-linked.rxbin');
}
const REQUIRED_FILES = ['library.rxbin', ...REQUIRED_ENTRIES].sort();

const sha256 = bytes => createHash('sha256').update(bytes).digest('hex');
const exe = name => process.platform === 'win32' ? name + '.exe' : name;

function detectProfile(env = process.env) {
    if (env.CREXX_QA_PROFILE) return env.CREXX_QA_PROFILE;
    if (process.platform === 'darwin') return process.arch === 'arm64' ? 'macos-arm64' : 'macos-x86_64';
    if (process.platform === 'win32') return env.MSYSTEM ? 'windows-mingw' : 'windows-msvc';
    return 'linux-x86_64';
}

function concreteEngines(profile) {
    const map = {
        'linux-x86_64': 'linux-x64',
        'macos-arm64': 'darwin-arm64',
        'macos-x86_64': 'darwin-x64',
        'windows-msvc': 'win32-x64',
        'windows-mingw': 'win32-x64'
    };
    const hostKey = `${process.platform}-${process.arch}`;
    if (!map[profile]) throw Error(`Unknown QA profile: ${profile}`);
    if (map[profile] !== hostKey || os.endianness() !== 'LE') {
        throw Error(`Profile ${profile} incompatible with current little-endian host ${hostKey}`);
    }
    return profile === 'windows-msvc' ? ['rxbvm'] : ['rxbvm', 'rxtvm'];
}

function loadHandwrittenOracle(oraclePath = ORACLE_PATH) {
    // A Windows checkout may convert the same tracked oracle to CRLF.
    const raw = fs.readFileSync(oraclePath, 'utf8').replaceAll('\r\n', '\n');
    const data = JSON.parse(raw);
    if (data.schema !== 1 || data.suite !== SUITE_ID ||
        data.oraclePolicy !== 'handwritten-independent-contract-expectations' ||
        !Array.isArray(data.cases) ||
        !isDeepStrictEqual(data.cases.map(tc => tc.entry).sort(), [...REQUIRED_ENTRIES].sort()) ||
        new Set(data.cases.map(tc => tc.id)).size !== REQUIRED_ENTRIES.length ||
        data.cases.some(tc => !tc.id || !Array.isArray(tc.modules) ||
            tc.modules.some(name => name !== 'library.rxbin') || !Array.isArray(tc.plugins) ||
            typeof tc.stdout !== 'string' || typeof tc.stderr !== 'string' || !Number.isInteger(tc.exitCode)) ||
        !Array.isArray(data.forbiddenDiagnosticPatterns) || !data.forbiddenDiagnosticPatterns.length) {
        throw Error(`Malformed or unauthorized VM qualification oracle: ${oraclePath}`);
    }
    return {data, sha256: sha256(raw)};
}

function findPluginPath(prefixOrBuild, pluginFile) {
    const candidates = [
        path.join(prefixOrBuild, 'bin', pluginFile),
        path.join(prefixOrBuild, 'bin/providers', pluginFile)
    ];
    for (const c of candidates) {
        if (fs.statSync(c, {throwIfNoEntry: false})?.isFile()) return c;
    }
    return null;
}

function assertUninstrumentedProducer(producerDir) {
    const cfgPath = path.join(producerDir, 'qa-fixture-config.json');
    if (fs.existsSync(cfgPath)) {
        const cfg = JSON.parse(fs.readFileSync(cfgPath, 'utf8'));
        const flags = ['CMAKE_C_FLAGS', 'CMAKE_CXX_FLAGS', 'CMAKE_C_FLAGS_RELEASE', 'CMAKE_C_FLAGS_DEBUG']
            .map(k => cfg[k] || '').join(' ');
        if (flags.includes('-fsanitize=')) {
            throw Error('vm-qual-rxbin-v1 must be produced by normal uninstrumented producers, not an ASan tree');
        }
    }
}

function scanPortableRxbin(filePath, relName, forbiddenPrefixes = []) {
    const lst = fs.lstatSync(filePath, {throwIfNoEntry: false});
    if (!lst || !lst.isFile() || lst.isSymbolicLink()) {
        throw Error(`Portable VM suite member must be a regular non-symlink file: ${relName}`);
    }
    const bytes = fs.readFileSync(filePath);
    if (bytes.length < 16 || !bytes.subarray(0, 8).equals(Buffer.from('cReXx008'))) {
        throw Error(`Invalid or incompatible RXBIN008 header in ${relName}`);
    }
    const latin = bytes.toString('latin1');
    const fixedLeaks = ['/home/runner/', '/Users/', '/private/var/folders/', 'D:\\a\\', 'D:/a/', 'C:\\Users\\'];
    for (const needle of [...fixedLeaks, ...forbiddenPrefixes.filter(p => p && p.length >= 6)]) {
        if (latin.includes(needle)) {
            throw Error(`Non-portable embedded host path (${needle}) detected in ${relName}`);
        }
    }
    return sha256(bytes);
}

function suiteEnvironment(cwd, extra = {}) {
    const env = {...process.env, CREXX_HOME: cwd};
    for (const k of Object.keys(env)) {
        if (k.startsWith('RXCP_') || k.startsWith('CREXX_RXVM_JIT')) delete env[k];
    }
    return {...env, ...extra};
}

function runToolChecked(binDir, cwd, toolName, args, {envExtra = {}, runSpawn = spawnSync} = {}) {
    const env = suiteEnvironment(cwd, envExtra);
    const fullExe = path.join(binDir, exe(toolName));
    const res = runSpawn(fullExe, args, {cwd, env});
    if (res.error) throw res.error;
    if (res.status !== 0) {
        throw Error(`${toolName} ${args.join(' ')} failed (${res.status}): ${res.stdout?.toString() || ''}${res.stderr?.toString() || ''}`);
    }
    return res;
}

function computeSuiteContracts(catalogToolRootDir, contractToolRootDir, pluginRootDir, workDir, runSpawn = spawnSync) {
    const catOut = path.join(workDir, 'catalogue.crexx');
    runToolChecked(path.join(catalogToolRootDir, 'bin'), workDir, 'llrxascataloggen', [catOut], {runSpawn});
    const catalogue = sha256(fs.readFileSync(catOut));

    const contracts = {};
    const contractBin = path.join(contractToolRootDir, 'bin');
    for (const [providerId, pluginFile] of [['rxfs', 'rxfs.rxplugin'], ['rxhash', 'rx_hash.rxplugin']]) {
        const pluginPath = findPluginPath(pluginRootDir, pluginFile);
        if (!pluginPath) throw Error(`Missing required native plugin ${pluginFile} under ${pluginRootDir}`);
        const outBin = path.join(workDir, `${providerId}-contract.rxbin`);
        runToolChecked(contractBin, workDir, 'rxpa-contract', [
            '--rxbin', '--provider', providerId, pluginPath, '-o', outBin
        ], {runSpawn});
        contracts[providerId] = sha256(fs.readFileSync(outBin));
    }
    return {catalogue, contracts};
}

function exportSuite({
    producerDir,
    libraryDir = '',
    donorBuildDir = '',
    outputDir,
    oraclePath = ORACLE_PATH,
    sourceDir = SUITE_DIR,
    profile = detectProfile(),
    verifyAfterExport = true,
    runSpawn = spawnSync
} = {}) {
    if (!producerDir || !outputDir) {
        throw Error('exportSuite requires producerDir and outputDir');
    }
    const resolvedProducer = fs.realpathSync(producerDir);
    assertUninstrumentedProducer(resolvedProducer);
    const resolvedLibDir = libraryDir ? fs.realpathSync(libraryDir) : resolvedProducer;
    const resolvedDonor = donorBuildDir ? fs.realpathSync(donorBuildDir) : resolvedProducer;
    const resolvedOut = path.resolve(outputDir);
    if (fs.existsSync(resolvedOut)) {
        throw Error(`Output directory already exists: ${resolvedOut}`);
    }

    const oracle = loadHandwrittenOracle(oraclePath);
    const toolBin = path.join(resolvedProducer, 'bin');
    const libRxbin = path.join(resolvedLibDir, 'bin/library.rxbin');
    const exitsRxbin = path.join(resolvedLibDir, 'bin/rxcexits.rxbin');
    if (!fs.statSync(libRxbin, {throwIfNoEntry: false})?.isFile()) {
        throw Error(`Missing library.rxbin at ${libRxbin}`);
    }

    const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'crexx-vm-qual-build-'));
    try {
        const work = path.join(tmp, 'work');
        const stage = path.join(tmp, 'stage');
        fs.mkdirSync(work, {recursive: true});
        fs.mkdirSync(stage, {recursive: true});

        for (const name of DONOR_FIXTURES) {
            const candidate = path.join(resolvedDonor, 'interpreter', name);
            if (!fs.lstatSync(candidate, {throwIfNoEntry: false})?.isFile()) {
                throw Error(`Missing required VM donor fixture ${candidate}`);
            }
            fs.copyFileSync(candidate, path.join(stage, name));
        }

        // Stage clean relative import directory so compiled bytecode carries zero host paths
        fs.copyFileSync(libRxbin, path.join(work, 'library.rxbin'));
        if (fs.statSync(exitsRxbin, {throwIfNoEntry: false})?.isFile()) {
            fs.copyFileSync(exitsRxbin, path.join(work, 'rxcexits.rxbin'));
        }
        for (const pFile of ['rxfs.rxplugin', 'rx_hash.rxplugin']) {
            const pSrc = findPluginPath(resolvedProducer, pFile) || findPluginPath(resolvedDonor, pFile);
            if (!pSrc) throw Error(`Missing ${pFile} in producer ${resolvedProducer}`);
            fs.copyFileSync(pSrc, path.join(work, pFile));
        }

        // Copy library.rxbin into sealed suite for unlinked multi-module VM qualification
        fs.copyFileSync(libRxbin, path.join(stage, 'library.rxbin'));

        for (const item of SUITE_SOURCES) {
            const srcFile = path.join(sourceDir, item.stem + '.crexx');
            const localSrc = item.stem + '.crexx';
            fs.copyFileSync(srcFile, path.join(work, localSrc));
            runToolChecked(toolBin, work, 'rxc', [
                '--no-exe-import', '-i', '.', '-o', item.stem, localSrc
            ], {runSpawn});
            // Strip `.src` absolute file directives if any before assembly so sealed `.rxbin`
            // has zero host path strings while keeping line/column `.srcstep` provenance!
            const rxasPath = path.join(work, item.stem + '.rxas');
            const rxasClean = fs.readFileSync(rxasPath, 'utf8')
                .replace(/^(\s*\.src\s+").*([\\/])([^"\\/]+")/gm, '$1$3');
            fs.writeFileSync(rxasPath, rxasClean);
            runToolChecked(toolBin, work, 'rxas', ['-o', item.stem, item.stem], {runSpawn});

            if (item.keepUnlinked) {
                fs.copyFileSync(path.join(work, item.stem + '.rxbin'), path.join(stage, item.stem + '.rxbin'));
            }
            if (item.linkWithLibrary) {
                runToolChecked(toolBin, work, 'rxlink', [
                    '-s', '-o', item.stem + '-linked', item.stem + '.rxbin', 'library.rxbin'
                ], {runSpawn});
                fs.copyFileSync(
                    path.join(work, item.stem + '-linked.rxbin'),
                    path.join(stage, item.stem + '-linked.rxbin')
                );
            }
        }

        const contractWork = path.join(tmp, 'contracts');
        fs.mkdirSync(contractWork, {recursive: true});
        const {catalogue, contracts} = computeSuiteContracts(resolvedProducer, resolvedProducer, resolvedProducer, contractWork, runSpawn);

        const forbiddenPrefixes = [
            resolvedProducer,
            resolvedLibDir,
            resolvedDonor,
            ROOT,
            tmp,
            fs.realpathSync(os.tmpdir())
        ].flatMap(p => [p, p.replaceAll('\\', '/')]);

        const files = {};
        for (const entry of fs.readdirSync(stage).sort()) {
            const full = path.join(stage, entry);
            if (!entry.endsWith('.rxbin')) {
                throw Error(`Unexpected non-RXBIN member in portable VM suite: ${entry}`);
            }
            files[entry] = scanPortableRxbin(full, entry, forbiddenPrefixes);
        }

        const manifest = {
            schema: 1,
            suite: SUITE_ID,
            rxbin: '008',
            producerProfile: profile,
            oracleSha256: oracle.sha256,
            catalogue,
            contracts,
            files
        };
        const manifestBytes = Buffer.from(JSON.stringify(manifest, null, 2) + '\n', 'utf8');
        fs.writeFileSync(path.join(stage, MANIFEST_NAME), manifestBytes);
        const digest = sha256(manifestBytes);

        if (verifyAfterExport) {
            // A fixture donor may have built just one VM for another owner.
            // Only the producer supplies the promised engines and providers.
            verifySuite({
                suiteDir: stage,
                buildDir: resolvedProducer,
                contractToolsDir: resolvedProducer,
                digest,
                oraclePath,
                profile,
                runSpawn
            });
        }

        fs.mkdirSync(path.dirname(resolvedOut), {recursive: true});
        fs.cpSync(stage, resolvedOut, {recursive: true});
        return {ok: true, suite: SUITE_ID, outputDir: resolvedOut, digest, manifest};
    } finally {
        fs.rmSync(tmp, {recursive: true});
    }
}

function inspectSuite(suiteDir, {digest = '', oraclePath = ORACLE_PATH} = {}) {
    const resolvedSuite = path.resolve(suiteDir);
    const lst = fs.lstatSync(resolvedSuite, {throwIfNoEntry: false});
    if (!lst || !lst.isDirectory() || lst.isSymbolicLink()) {
        throw Error(`VM suite directory is missing or a symlink: ${resolvedSuite}`);
    }
    const manifestPath = path.join(resolvedSuite, MANIFEST_NAME);
    const mStat = fs.lstatSync(manifestPath, {throwIfNoEntry: false});
    if (!mStat || !mStat.isFile() || mStat.isSymbolicLink()) {
        throw Error(`Missing or symlinked ${MANIFEST_NAME} in ${resolvedSuite}`);
    }
    const rawManifest = fs.readFileSync(manifestPath);
    const actualDigest = sha256(rawManifest);
    if (digest && actualDigest !== digest) {
        throw Error(`Untrusted VM suite manifest digest: expected ${digest}, got ${actualDigest}`);
    }
    const manifest = JSON.parse(rawManifest.toString('utf8'));
    const oracle = loadHandwrittenOracle(oraclePath);
    if (manifest.schema !== 1 || manifest.suite !== SUITE_ID || manifest.rxbin !== '008') {
        throw Error(`Incompatible VM suite schema/version in ${manifestPath}`);
    }
    if (manifest.oracleSha256 !== oracle.sha256) {
        throw Error(`VM suite oracle mismatch: suite sealed for ${manifest.oracleSha256}, current handwritten oracle is ${oracle.sha256}`);
    }

    const diskEntries = fs.readdirSync(resolvedSuite).filter(n => n !== MANIFEST_NAME).sort();
    const expectedEntries = Object.keys(manifest.files || {}).sort();
    if (!isDeepStrictEqual(expectedEntries, REQUIRED_FILES)) {
        throw Error(`Incomplete or unexpected VM suite inventory: expected [${REQUIRED_FILES}], found [${expectedEntries}]`);
    }
    const isDigest = value => typeof value === 'string' && /^[0-9a-f]{64}$/.test(value);
    if (!isDigest(manifest.catalogue) || !isDeepStrictEqual(Object.keys(manifest.contracts || {}).sort(), ['rxfs', 'rxhash']) ||
        !Object.values(manifest.contracts).every(isDigest)) {
        throw Error('Missing or invalid catalogue or RXPA contracts in VM suite manifest');
    }
    if (!isDeepStrictEqual(diskEntries, expectedEntries)) {
        throw Error(`VM suite member mismatch: expected [${expectedEntries.join(', ')}], found [${diskEntries.join(', ')}]`);
    }
    for (const name of expectedEntries) {
        if (!name.endsWith('.rxbin')) throw Error(`Forbidden non-RXBIN file in VM suite: ${name}`);
        const actualSha = scanPortableRxbin(path.join(resolvedSuite, name), name);
        if (actualSha !== manifest.files[name]) {
            throw Error(`Corrupt VM suite member ${name}: expected ${manifest.files[name]}, got ${actualSha}`);
        }
    }
    return {manifest, digest: actualDigest, oracle: oracle.data};
}

function isAsanBuildTree(buildDir) {
    const cfgPath = path.join(buildDir, 'qa-fixture-config.json');
    if (fs.existsSync(cfgPath)) {
        const cfg = JSON.parse(fs.readFileSync(cfgPath, 'utf8'));
        const flags = ['CMAKE_C_FLAGS', 'CMAKE_CXX_FLAGS', 'CMAKE_C_FLAGS_DEBUG', 'CMAKE_EXE_LINKER_FLAGS']
            .map(k => cfg[k] || '').join(' ');
        if (flags.includes('-fsanitize=address')) return true;
    }
    for (const f of ['crexx_native_cflags', 'crexx_native_cflags_argv', 'crexx_native_ldflags', 'crexx_native_ldflags_argv']) {
        const p = path.join(buildDir, 'bin', f);
        if (fs.existsSync(p) && fs.readFileSync(p, 'utf8').includes('-fsanitize=address')) return true;
    }
    return false;
}

function hasJitBackend(rootDir) {
    const jitCandidates = ['librxvm_jit_orc.so', 'rxvm_jit_orc.so', 'librxvm_jit_orc.dylib', 'librxvm_jit_orc.dll', 'rxvm_jit_orc.dll'];
    return Boolean(rootDir) && jitCandidates.some(n => fs.statSync(path.join(rootDir, 'bin', n), {throwIfNoEntry: false})?.isFile());
}

function hasReceiverVmLinkArchives(buildDir) {
    const binDir = path.join(buildDir, 'bin');
    const unixReady = fs.statSync(path.join(binDir, 'librxvml.a'), {throwIfNoEntry: false})?.isFile() &&
        fs.statSync(path.join(binDir, 'librxpashim.a'), {throwIfNoEntry: false})?.isFile();
    const msvcReady = fs.statSync(path.join(binDir, 'rxvml.lib'), {throwIfNoEntry: false})?.isFile() &&
        fs.statSync(path.join(binDir, 'rxpashim.lib'), {throwIfNoEntry: false})?.isFile();
    return unixReady || msvcReady;
}

// The same linked workload must enter native procedures, even when a VM can
// transparently fall back to its interpreter. Only the stats line is exempt
// from the handwritten stderr comparison.
function checkExecution(result, tc, forbidden, label, mode = '') {
    if (result.error) throw result.error;
    const stdout = result.stdout.toString('utf8').replaceAll('\r\n', '\n');
    let stderr = result.stderr.toString('utf8').replaceAll('\r\n', '\n');
    for (const pattern of forbidden) {
        if (stdout.includes(pattern) || stderr.includes(pattern)) {
            throw Error(`Forbidden diagnostic '${pattern}' on ${label} case ${tc.id}: ${stderr.slice(0, 600)}`);
        }
    }

    let evidence;
    if (mode) {
        const line = stderr.match(/^\[rxvm_jit_auto\] ([^\n]+)\n/m);
        if (!line) throw Error(`No ${mode} execution statistics on ${label} case ${tc.id}: ${stderr.slice(0, 600)}`);
        const stats = Object.fromEntries(line[1].split(/\s+/).map(field => field.split('=')));
        const positive = key => /^[1-9]\d*$/.test(stats[key]);
        const entered = positive('root_calls') && stats.failed_batches === '0' &&
            (mode === 'JIT' ? positive('procs') && positive('batches') && stats.aot_procs === '0'
                            : positive('aot_procs') && stats.batches === '0');
        if (!entered) throw Error(`No successful ${mode} native entry on ${label} case ${tc.id}: ${line[1]}`);
        evidence = {case: tc.id, rootCalls: Number(stats.root_calls),
            procedures: Number(mode === 'JIT' ? stats.procs : stats.aot_procs), batches: Number(stats.batches)};
        stderr = stderr.replace(line[0], '');
    }
    if (result.status !== tc.exitCode || stdout !== tc.stdout || stderr !== tc.stderr) {
        throw Error(
            `Oracle mismatch on ${label} case ${tc.id}: status=${result.status} (expected ${tc.exitCode}), ` +
            `stdout=${JSON.stringify(stdout.slice(0, 300))} (expected ${JSON.stringify(tc.stdout)}), ` +
            `stderr=${JSON.stringify(stderr.slice(0, 300))} (expected ${JSON.stringify(tc.stderr)})`
        );
    }
    return evidence;
}

function verifyForgeAot(work, build, tc, forbidden, runSpawn) {
    const bin = path.join(build, 'bin');
    if (!fs.statSync(path.join(bin, exe('rxforge')), {throwIfNoEntry: false})?.isFile()) {
        throw Error('Missing required receiver rxforge executable');
    }
    if (!hasReceiverVmLinkArchives(build)) {
        throw Error('Missing required receiver VM static link archives (rxvml/rxpashim)');
    }
    // Use the receiver's own compiler backend and archive/link settings. In
    // particular, an ASan host cannot substitute a normal uninstrumented Forge.
    const outBin = path.join(work, exe('forge_qual_bin'));
    runToolChecked(bin, work, 'rxforge', ['-O2', '--no-stdlib', '-o', outBin, path.join(work, tc.entry)], {
        envExtra: {CREXX_HOME: build}, runSpawn
    });
    const env = suiteEnvironment(work, {CREXX_RXVM_JIT_AUTO_STATS: '1'});
    const result = runSpawn(outBin, [], {cwd: work, env});
    const evidence = checkExecution(result, tc, forbidden, 'rxforge', 'AOT');
    return {executed: true, asanInstrumented: isAsanBuildTree(build), linkedAgainstReceiverBin: bin, ...evidence};
}

function verifySuite({
    suiteDir,
    buildDir,
    contractToolsDir = '',
    digest = '',
    oraclePath = ORACLE_PATH,
    profile = detectProfile(),
    testJit = false,
    testForge = false,
    runSpawn = spawnSync
} = {}) {
    if (!digest) throw Error('VM suite verification requires the expected manifest digest');
    const {manifest, digest: verifiedDigest, oracle} = inspectSuite(suiteDir, {digest, oraclePath});
    const resolvedBuild = fs.realpathSync(buildDir);
    const engines = concreteEngines(profile);

    // Ensure concrete VM binaries exist and are distinct (rxbvm vs rxtvm)
    const vmDigests = engines.map(vm => {
        const p = path.join(resolvedBuild, 'bin', exe(vm));
        if (!fs.statSync(p, {throwIfNoEntry: false})?.isFile()) {
            throw Error(`Missing concrete VM binary ${p}`);
        }
        return sha256(fs.readFileSync(p));
    });
    if (new Set(vmDigests).size !== engines.length) {
        throw Error(`Expected distinct concrete VM binaries for [${engines.join(', ')}] in ${resolvedBuild}`);
    }

    const jitAvailable = hasJitBackend(resolvedBuild);
    const nativeCase = oracle.cases.find(tc => tc.forgeEligible && tc.mode === 'linked');
    if (testJit || testForge) {
        if (!jitAvailable) throw Error('Missing required receiver rxvm_jit_orc backend');
        if (!nativeCase) throw Error('Missing linked VM suite workload for JIT or Forge');
    }

    const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'crexx-vm-qual-run-'));
    try {
        const receiverIsAsan = isAsanBuildTree(resolvedBuild);
        const hasTool = (dir, name) => Boolean(dir) &&
            fs.statSync(path.join(dir, 'bin', exe(name)), {throwIfNoEntry: false})?.isFile();
        const fallbackTools = (!receiverIsAsan && contractToolsDir) ? fs.realpathSync(contractToolsDir) : '';

        // An ASan receiver tree MUST never load or dlopen via uninstrumented host tools or plugins.
        if (receiverIsAsan) {
            for (const reqPlugin of ['rxfs.rxplugin', 'rx_hash.rxplugin']) {
                if (!findPluginPath(resolvedBuild, reqPlugin)) {
                    throw Error(`ASan receiver build ${resolvedBuild} is missing instrumented ${reqPlugin} (normal plugin substitution is forbidden)`);
                }
            }
            for (const reqTool of ['llrxascataloggen', 'rxpa-contract']) {
                if (!hasTool(resolvedBuild, reqTool)) {
                    throw Error(`ASan receiver build ${resolvedBuild} is missing instrumented ${reqTool}`);
                }
            }
        }

        const catalogRoot = hasTool(resolvedBuild, 'llrxascataloggen')
            ? resolvedBuild
            : (hasTool(fallbackTools, 'llrxascataloggen') ? fallbackTools : '');
        const contractRoot = hasTool(resolvedBuild, 'rxpa-contract')
            ? resolvedBuild
            : (hasTool(fallbackTools, 'rxpa-contract') ? fallbackTools : '');

        if (!catalogRoot || !contractRoot) {
            throw Error('VM suite requires llrxascataloggen and rxpa-contract to verify receiver compatibility');
        }
        const cWork = path.join(tmp, 'contracts');
        fs.mkdirSync(cWork, {recursive: true});
        const liveContracts = computeSuiteContracts(catalogRoot, contractRoot, resolvedBuild, cWork, runSpawn);
        if (liveContracts.catalogue !== manifest.catalogue) {
            throw Error(`Incompatible RXAS catalogue contract: suite=${manifest.catalogue}, receiver=${liveContracts.catalogue}`);
        }
        for (const [prov, expectedHash] of Object.entries(manifest.contracts)) {
            if (liveContracts.contracts[prov] !== expectedHash) {
                throw Error(`Incompatible RXPA ${prov} contract: suite=${expectedHash}, receiver=${liveContracts.contracts[prov]}`);
            }
        }

        // Relocate sealed bytecode + receiver-owned native plugins into isolated scratch directory
        const runWork = path.join(tmp, 'receiver');
        fs.mkdirSync(runWork, {recursive: true});
        for (const name of Object.keys(manifest.files)) {
            fs.copyFileSync(path.join(suiteDir, name), path.join(runWork, name));
        }
        const stagedPlugins = {};
        for (const [logicalName, fileName] of [['rxfs', 'rxfs.rxplugin'], ['rx_hash', 'rx_hash.rxplugin']]) {
            const pSrc = findPluginPath(resolvedBuild, fileName);
            if (pSrc) {
                const dst = path.join(runWork, fileName);
                fs.copyFileSync(pSrc, dst);
                stagedPlugins[logicalName] = dst;
            }
        }

        const executedCases = [];
        const jit = {};
        const forbidden = oracle.forbiddenDiagnosticPatterns;
        for (const tc of oracle.cases) {
            const pluginArgs = tc.plugins.map(p => {
                if (!stagedPlugins[p]) throw Error(`Case ${tc.id} requires native plugin ${p} in receiver build`);
                return stagedPlugins[p];
            });
            const vmArgs = ['--no-autoload', tc.entry, ...tc.modules, ...pluginArgs];
            for (const vm of engines) {
                const engine = path.join(resolvedBuild, 'bin', exe(vm));
                const result = runSpawn(engine, ['--no-jit', ...vmArgs], {cwd: runWork, env: suiteEnvironment(runWork)});
                checkExecution(result, tc, forbidden, vm);
                if (testJit && tc === nativeCase) {
                    const env = suiteEnvironment(runWork, {
                        CREXX_RXVM_JIT_AUTO_STATS: '1', CREXX_RXVM_JIT_HOT_THRESHOLD: '1',
                        CREXX_RXVM_JIT_ASYNC: '0', CREXX_RXVM_JIT_CACHE: 'off'
                    });
                    const native = runSpawn(engine, ['--jit', ...vmArgs], {cwd: runWork, env});
                    jit[vm] = checkExecution(native, tc, forbidden, vm, 'JIT');
                }
            }
            executedCases.push(tc.id);
        }

        const forgeResult = testForge
            ? verifyForgeAot(runWork, resolvedBuild, nativeCase, forbidden, runSpawn)
            : {executed: false, reason: 'not requested'};

        return {
            ok: true,
            suite: SUITE_ID,
            profile,
            digest: verifiedDigest,
            engines,
            jitAvailable,
            jit,
            contractsVerified: true,
            compilerInvocationsOnConsumer: 0,
            executedCases,
            forgeAot: forgeResult
        };
    } finally {
        fs.rmSync(tmp, {recursive: true});
    }
}

function main(argv = process.argv.slice(2)) {
    const {values, positionals} = parseArgs({
        args: argv,
        allowPositionals: true,
        options: {
            producer: {type: 'string', default: ''},
            library: {type: 'string', default: ''},
            donor: {type: 'string', default: ''},
            build: {type: 'string', default: ''},
            'contract-tools': {type: 'string', default: ''},
            input: {type: 'string', default: ''},
            output: {type: 'string', default: ''},
            digest: {type: 'string', default: ''},
            oracle: {type: 'string', default: ORACLE_PATH},
            profile: {type: 'string', default: detectProfile()},
            'test-jit': {type: 'boolean', default: false},
            'test-forge': {type: 'boolean', default: false},
            'skip-self-verify': {type: 'boolean', default: false}
        }
    });

    const cmd = positionals[0];
    if (cmd === 'export' || cmd === 'build-suite') {
        const res = exportSuite({
            producerDir: values.producer || values.build,
            libraryDir: values.library,
            donorBuildDir: values.donor || values.build || values.producer,
            outputDir: values.output,
            oraclePath: values.oracle,
            profile: values.profile,
            verifyAfterExport: !values['skip-self-verify']
        });
        if (process.env.GITHUB_OUTPUT) {
            fs.appendFileSync(process.env.GITHUB_OUTPUT, `digest=${res.digest}\n`);
        }
        console.error('CREXX_QA_SUMMARY_V1 ' + JSON.stringify({
            kind: 'vm-qual-export',
            suite: res.suite,
            profile: values.profile,
            digest: res.digest,
            files: Object.keys(res.manifest.files).length
        }));
        console.log(JSON.stringify(res, null, 2));
        return;
    }
    if (cmd === 'inspect') {
        const res = inspectSuite(values.input, {digest: values.digest, oraclePath: values.oracle});
        console.log(JSON.stringify(res.manifest, null, 2));
        return;
    }
    if (cmd === 'verify' || cmd === 'run') {
        const res = verifySuite({
            suiteDir: values.input,
            buildDir: values.build,
            contractToolsDir: values['contract-tools'],
            digest: values.digest,
            oraclePath: values.oracle,
            profile: values.profile,
            testJit: values['test-jit'],
            testForge: values['test-forge']
        });
        console.error('CREXX_QA_SUMMARY_V1 ' + JSON.stringify({
            kind: 'vm-qual-verify',
            suite: res.suite,
            profile: res.profile,
            engines: res.engines,
            digest: res.digest,
            contractsVerified: res.contractsVerified,
            jit: res.jit,
            forgeAot: res.forgeAot.executed,
            executedCases: res.executedCases.length,
            compilerInvocationsOnConsumer: 0
        }));
        console.log(JSON.stringify(res, null, 2));
        return;
    }
    throw Error('Expected subcommand: export (build-suite), inspect, or verify (run)');
}

module.exports = {
    SUITE_ID,
    MANIFEST_NAME,
    ORACLE_PATH,
    SUITE_SOURCES,
    detectProfile,
    concreteEngines,
    loadHandwrittenOracle,
    scanPortableRxbin,
    exportSuite,
    inspectSuite,
    verifySuite,
    main
};

if (require.main === module) {
    try { main(); }
    catch (err) {
        console.error('qa-vm-suite failed:', err.message);
        process.exitCode = 1;
    }
}
